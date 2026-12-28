#include "battle.h"

#include <algorithm>
#include <limits>
#include <set>
#include <utility>

namespace battle {
namespace {

bool needsTarget(const Definition& def) {
    return std::any_of(def.effects.begin(), def.effects.end(), [](const Effect& e) {
        return e.recipient == Recipient::SelectedEnemy;
    });
}

bool valid(const Effect& e) {
    if (e.amount <= 0) return false;
    switch (e.type) {
    case EffectType::Damage:
    case EffectType::Poison:
    case EffectType::Detonate:
        return e.recipient == Recipient::SelectedEnemy;
    case EffectType::Shield:
        return e.recipient == Recipient::Self || e.recipient == Recipient::Train;
    }
    return false;
}

bool validIntent(const Intent& intent, const std::vector<Unit>& players, Actor train) {
    return intent.damage >= 0 && (intent.target == train ||
        std::any_of(players.begin(), players.end(), [&](const Unit& p) { return intent.target == p.actor; }));
}

bool validSetup(const Setup& s) {
    const auto unitOk = [](const Unit& unit, Kind kind) {
        return unit.actor.kind == kind && unit.actor.id != 0 && unit.health > 0 &&
               unit.shield >= 0 && unit.poison == 0;
    };
    if (s.players.empty() || s.players.size() > 2 || !s.battleId ||
        !unitOk(s.train, Kind::Train) || !unitOk(s.enemy, Kind::Enemy)) return false;
    if (s.maxTrainDurability && *s.maxTrainDurability < s.train.health) return false;
    std::vector<Unit> units;
    std::size_t cards = 0;
    for (const auto& player : s.players) {
        if (!unitOk(player.unit, Kind::Player) || player.deck.empty() || player.roleId == 0 ||
            (!units.empty() && units.front().actor == player.unit.actor)) return false;
        units.push_back(player.unit);
        std::set<Id> equipped;
        for (Id id : player.relicIds) {
            if (!id || !equipped.insert(id).second) return false;
        }
        if (player.deck.size() > std::numeric_limits<Id>::max() - cards) return false;
        cards += player.deck.size();
        for (Id id : player.deck) if (!s.definitions.count(id)) return false;
    }
    const bool fixed = !s.intents.empty();
    if (fixed == static_cast<bool>(s.makeEnemyBehavior)) return false;
    for (const auto& intent : s.intents) {
        if (!validIntent(intent, units, s.train.actor)) return false;
    }
    for (const auto& [id, def] : s.definitions) {
        if (!id || def.cost < 0 || def.effects.empty() ||
            !std::all_of(def.effects.begin(), def.effects.end(), valid)) return false;
        // Preflight must see exactly the stacks this atomic effect will consume.
        if (def.effects.size() > 1 && std::any_of(def.effects.begin(), def.effects.end(),
                [](const Effect& e) { return e.type == EffectType::Detonate; })) return false;
    }
    return true;
}

std::vector<Effect> resolvedEffects(const Definition& def, int poison) {
    auto effects = def.effects;
    auto& first = effects.front();
    if (first.type == EffectType::Detonate) {
        const int limit = (std::numeric_limits<int>::max)();
        first.amount = poison > limit / first.amount ? limit : poison * first.amount;
    }
    return effects;
}

int increase(int value, int amount) {
    return value + std::min(amount, std::numeric_limits<int>::max() - value);
}

}  // namespace

Reply Battle::start(const Setup& setup) {
    if (phase_ != Phase::Idle) return reject(Error::AlreadyStarted);
    if (!validSetup(setup)) return reject(Error::InvalidSetup);

    for (const auto& config : setup.players) {
        if (!config.preset) continue;
        auto deck = config.deck;
        auto preset = *config.preset;
        std::sort(deck.begin(), deck.end());
        std::sort(preset.begin(), preset.end());
        if (deck != preset) return reject(Error::InvalidPreset);
    }

    // Keep this battle idle until the first announcement succeeds.
    Battle next;
    if (setup.makeEnemyBehavior) {
        next.behavior_ = setup.makeEnemyBehavior();
        if (!next.behavior_) return reject(Error::InvalidSetup);
    }
    next.id_ = setup.battleId;
    next.train_ = setup.train;
    next.maxTrainDurability_ = setup.maxTrainDurability.value_or(setup.train.health);
    next.enemy_ = setup.enemy;
    next.definitions_ = setup.definitions;
    next.intents_ = setup.intents;
    Id offset = 0;
    for (const auto& config : setup.players) {
        const auto id = config.unit.actor.id;
        auto& player = next.players_[id];
        player.unit = config.unit;
        player.roleId = config.roleId;
        player.relicIds = config.relicIds;
        if (config.makePlayerAbility) {
            try {
                player.ability = config.makePlayerAbility();
            } catch (...) {
                return reject(Error::InvalidSetup);
            }
            if (!player.ability) return reject(Error::InvalidSetup);
        }
        player.rng.seed(setup.seed + static_cast<Id>(next.order_.size()));
        next.order_.push_back(id);
        // Disjoint instance ranges prevent playing a teammate's card by accident.
        const auto& order = config.preset ? *config.preset : config.deck;
        for (std::size_t i = order.size(); i > 0; --i)
            player.draw.push_back({order[i - 1], offset + static_cast<Id>(i)});
        offset += static_cast<Id>(order.size());
    }
    next.emit(EventType::Started);
    if (!next.dispatch(next.events_.back())) return reject(Error::InvalidAbilityPlan);
    for (const auto& config : setup.players) {
        if (!config.preset) next.shuffle(next.players_.at(config.unit.actor.id));
    }
    auto reply = next.beginRound(next.players_.at(next.order_.front()));
    if (reply.error == Error::None) *this = std::move(next);
    return reply;
}

std::optional<View> Battle::view(Action viewer) const {
    if (phase_ == Phase::Idle || viewer.battleId != id_) return std::nullopt;
    const auto it = players_.find(viewer.playerId);
    if (it == players_.end()) return std::nullopt;
    const auto& player = it->second;

    View snapshot{id_, version_, round_, phase_, player.unit, train_, enemy_,
                  player.energy, player.ended, {}, player.draw.size(),
                  player.discard.size(), announced_, player.roleId, player.relicIds,
                  player.parts, player.pendingTrainShield, maxTrainDurability_};
    for (Id id : order_) {
        const auto& p = players_.at(id);
        snapshot.players.push_back({p.unit, p.roleId, p.energy, p.ended, p.hand.size()});
    }
    for (Card card : player.hand) {
        const auto& def = definitions_.at(card.definition);
        CardView item{card, def.cost, {}, resolvedEffects(def, enemy_.poison)};
        if (phase_ == Phase::Player && !player.ended && needsTarget(def)) {
            item.choices.push_back(enemy_.actor);
        }
        snapshot.hand.push_back(std::move(item));
    }
    return snapshot;
}

Error Battle::check(Action actor) const {
    if (phase_ == Phase::Idle) return Error::NotStarted;
    if (actor.battleId != id_) return Error::WrongBattle;
    const auto it = players_.find(actor.playerId);
    if (it == players_.end()) return Error::WrongPlayer;
    if (phase_ == Phase::Finished) return Error::Finished;
    if (phase_ != Phase::Player || it->second.ended) return Error::WrongPhase;
    return Error::None;
}

Reply Battle::reject(Error error) const {
    Reply reply;
    reply.error = error;
    return reply;
}

Reply Battle::accepted(const PlayerState& player) {
    ++version_;
    return replyFor({id_, player.unit.actor.id}, version_).value();
}

std::optional<Reply> Battle::replyFor(Action viewer, std::uint64_t version) const {
    if (version != version_) return std::nullopt;
    Reply reply;
    reply.state = view(viewer);
    if (!reply.state) return std::nullopt;
    const auto owner = reply.state->player.actor;
    for (auto event : events_) {
        // Draw and discard belong to the target (draws have a system source).
        if (event.type == EventType::Drew || event.type == EventType::Discarded ||
            event.type == EventType::Shuffled) {
            if (!(event.target == owner)) continue;
        } else if (event.card && !(event.source == owner)) {
            event.card->instance = 0;  // Public play and effect, never a usable instance.
        }
        if (!(event.source == owner)) {
            if (event.type == EventType::Parts || event.type == EventType::PendingTrainShield) continue;
            event.relicId.reset();
        }
        reply.events.push_back(event);
    }
    if (phase_ == Phase::Finished) {
        const auto outcome = playerLost() ? Outcome::PlayerLost :
                             train_.health == 0 ? Outcome::TrainLost : Outcome::Victory;
        reply.result = Result{id_, outcome, players_.at(order_.front()).unit.health, train_.health};
        for (Id id : order_) reply.result->healthByPlayer[id] = players_.at(id).unit.health;
    }
    return reply;
}

void Battle::emit(EventType type, Actor source, Actor target, int before, int after,
                  std::optional<Card> card) {
    events_.push_back({++sequence_, type, source, target, before, after, card});
}

void Battle::changePhase(Phase next) {
    emit(EventType::PhaseChanged, {}, {}, static_cast<int>(phase_), static_cast<int>(next));
    phase_ = next;
}

void Battle::change(int& value, int next, EventType type, Actor source, Actor target,
                    std::optional<Card> card, std::optional<Id> relic) {
    if (value == next) return;
    emit(type, source, target, value, next, card);
    events_.back().relicId = relic;
    value = next;
}

void Battle::shuffle(PlayerState& player) {
    std::shuffle(player.draw.begin(), player.draw.end(), player.rng);
    emit(EventType::Shuffled, {}, player.unit.actor);
}

void Battle::drawHand(PlayerState& player) {
    player.ended = false;
    change(player.energy, 3, EventType::Energy, {}, player.unit.actor);
    for (int i = 0; i < 4; ++i) {
        if (player.draw.empty()) {
            if (player.discard.empty()) break;
            player.draw.swap(player.discard);
            shuffle(player);
        }
        const Card card = player.draw.back();
        player.draw.pop_back();
        player.hand.push_back(card);
        emit(EventType::Drew, {}, player.unit.actor, 0, 0, card);
    }
}

Reply Battle::beginRound(const PlayerState& viewer) {
    changePhase(Phase::RoundStart);
    if (++round_ > 1) {
        for (Id id : order_) {
            auto& unit = players_.at(id).unit;
            change(unit.shield, 0, EventType::Shield, {}, unit.actor);
        }
        change(train_.shield, 0, EventType::Shield, {}, train_.actor);
        for (Id id : order_) {
            auto& p = players_.at(id);
            change(p.pendingTrainShield, 0, EventType::PendingTrainShield, p.unit.actor, train_.actor);
            for (const auto& grant : p.deferred) {
                change(train_.shield, increase(train_.shield, grant.amount), EventType::Shield,
                       p.unit.actor, train_.actor, std::nullopt, grant.relicId);
            }
            p.deferred.clear();
        }
    }
    IntentContext context{round_, players_.at(order_.front()).unit, train_, enemy_};
    for (Id id : order_) {
        auto& player = players_.at(id);
        drawHand(player);
        context.players.push_back(player.unit);
    }
    const Intent intent = behavior_ ? behavior_->chooseIntent(context)
                                    : intents_[(round_ - 1) % intents_.size()];
    if (!validIntent(intent, context.players, train_.actor)) return reject(Error::InvalidIntent);
    announced_ = intent;
    emit(EventType::Announced, enemy_.actor, announced_->target, 0, announced_->damage);
    changePhase(Phase::Player);
    return accepted(viewer);
}

void Battle::damage(Unit& target, int amount, Actor source, std::optional<Card> card) {
    const int absorbed = std::min(amount, target.shield);
    change(target.shield, target.shield - absorbed, EventType::Shield, source, target.actor, card);
    change(target.health, std::max(0, target.health - (amount - absorbed)),
           EventType::Health, source, target.actor, card);
}

void Battle::apply(PlayerState& player, const Effect& effect, Card card) {
    const auto source = player.unit.actor;
    switch (effect.type) {
    case EffectType::Damage:
        damage(enemy_, effect.amount, source, card);
        break;
    case EffectType::Shield: {
        auto& target = effect.recipient == Recipient::Self ? player.unit : train_;
        change(target.shield, increase(target.shield, effect.amount),
               EventType::Shield, source, target.actor, card);
        break;
    }
    case EffectType::Detonate:
        change(enemy_.poison, 0, EventType::Poison, source, enemy_.actor, card);
        damage(enemy_, effect.amount, source, card);
        break;
    case EffectType::Poison:
        change(enemy_.poison, increase(enemy_.poison, effect.amount),
               EventType::Poison, source, enemy_.actor, card);
        break;
    }
}

bool Battle::hasAbilities() const {
    return std::any_of(players_.begin(), players_.end(),
                       [](const auto& entry) { return entry.second.ability != nullptr; });
}

// Copy the triggering event: applying a plan can reallocate events_.
bool Battle::dispatch(Event trigger, const std::vector<Effect>& effects) {
    for (Id id : order_) {
        auto& p = players_.at(id);
        if (!p.ability) continue;
        const auto owner = p.unit.actor;
        const AbilityContext context{p.unit, train_, enemy_, p.energy, maxTrainDurability_,
                                     p.parts, p.pendingTrainShield, effects};
        auto visible = trigger;
        if (visible.card && !(visible.source == owner)) visible.card->instance = 0;
        AbilityPlan plan{};
        try {
            plan = p.ability->onEvent(context, visible);
        } catch (...) {
            return false;
        }
        if (plan.nextParts < 0) return false;
        change(p.parts, plan.nextParts, EventType::Parts, owner, owner);

        // The adapter supplies role requests first, then equipment in slot order.
        bool equipment = false;
        auto slot = p.relicIds.begin();
        for (const auto& request : plan.requests) {
            if (request.relicId) {
                equipment = true;
                slot = std::find(slot, p.relicIds.end(), *request.relicId);
                if (slot == p.relicIds.end()) return false;
            } else if (equipment) {
                return false;
            }
            if (!execute(p, request, trigger.type)) return false;
            if (finishIfNeeded()) return true;
        }
    }
    return true;
}

bool Battle::execute(PlayerState& owner, const AbilityRequest& request, EventType timing) {
    const auto source = owner.unit.actor;
    const auto target = request.target;
    const int amount = request.amount;
    // Detonate is exclusive to the preflighted card, never a passive or deferred request.
    if (amount <= 0 || request.change == AbilityChange::Detonate) return false;
    const bool poison = request.change == AbilityChange::Poison;
    if (!(target == (poison ? enemy_.actor : train_.actor))) return false;
    const auto applyChange = [&](int& value, EventType type, int limit) {
        change(value, std::min(increase(value, amount), limit), type, source, target,
               std::nullopt, request.relicId);
    };
    switch (request.change) {
    case AbilityChange::TrainShield:
        applyChange(train_.shield, EventType::Shield, std::numeric_limits<int>::max());
        break;
    case AbilityChange::Poison:
        applyChange(enemy_.poison, EventType::Poison, std::numeric_limits<int>::max());
        break;
    case AbilityChange::Repair:
        applyChange(train_.health, EventType::Health, maxTrainDurability_);
        break;
    case AbilityChange::ShieldAfterReset:
        if (timing != EventType::RoundEnded ||
            amount > std::numeric_limits<int>::max() - owner.pendingTrainShield) return false;
        owner.deferred.push_back(request);
        applyChange(owner.pendingTrainShield, EventType::PendingTrainShield, std::numeric_limits<int>::max());
        break;
    default:
        return false;
    }
    return true;
}

bool Battle::playerLost() const {
    return std::any_of(players_.begin(), players_.end(),
                       [](const auto& entry) { return entry.second.unit.health == 0; });
}

bool Battle::finishIfNeeded() {
    if (!playerLost() && train_.health && enemy_.health) return false;
    announced_.reset();
    changePhase(Phase::Finished);
    emit(EventType::Finished);
    return true;
}

Reply Battle::play(Action actor, Id instance, std::optional<Actor> target) {
    const Error error = check(actor);
    if (error != Error::None) return reject(error);
    if (!hasAbilities()) return resolvePlay(actor, instance, target);
    Battle next = *this;
    auto reply = next.resolvePlay(actor, instance, target);
    if (reply.error == Error::None) *this = std::move(next);
    return reply;
}

Reply Battle::resolvePlay(Action actor, Id instance, std::optional<Actor> target) {
    auto& player = players_.at(actor.playerId);
    auto& hand = player.hand;
    const auto it = std::find_if(hand.begin(), hand.end(), [instance](Card c) {
        return c.instance == instance;
    });
    if (it == hand.end()) return reject(Error::NotInHand);
    const Card card = *it;
    const auto& def = definitions_.at(card.definition);
    if (player.energy < def.cost) return reject(Error::InsufficientEnergy);
    if (needsTarget(def) != target.has_value() ||
        (target && !(*target == enemy_.actor && enemy_.health > 0))) {
        return reject(Error::InvalidTarget);
    }

    const auto& first = def.effects.front();
    std::vector<Effect> resolved;
    if (first.type == EffectType::Detonate) {
        if (!player.ability || !enemy_.poison) return reject(Error::ConditionNotMet);
        std::optional<AbilityRequest> request;
        try {
            request = player.ability->catalyst(enemy_);
        } catch (...) {
            return reject(Error::InvalidAbilityPlan);
        }
        if (!request) return reject(Error::ConditionNotMet);
        if (request->change != AbilityChange::Detonate || !(request->target == enemy_.actor) ||
            request->amount != first.amount || request->relicId) return reject(Error::InvalidAbilityPlan);

        // Snapshot damage before consuming the stacks. Ordinary plays reuse their definitions.
        resolved = resolvedEffects(def, enemy_.poison);
    }
    const auto& effects = resolved.empty() ? def.effects : resolved;

    const Actor source = player.unit.actor;
    events_.clear();
    emit(EventType::PlayAccepted, source, target.value_or(Actor{}), 0, 0, card);
    change(player.energy, player.energy - def.cost, EventType::Energy, source, source, card);
    hand.erase(it);
    player.discard.push_back(card);
    emit(EventType::Discarded, source, source, 0, 0, card);
    for (const Effect& effect : effects) {
        apply(player, effect, card);
        if (finishIfNeeded()) return accepted(player);
    }
    const Actor automatic = first.recipient == Recipient::Train ? train_.actor : source;
    emit(EventType::Played, source, target.value_or(automatic), 0, 0, card);
    if (!dispatch(events_.back(), effects)) return reject(Error::InvalidAbilityPlan);
    return accepted(player);
}

Reply Battle::endTurn(Action actor) {
    const Error error = check(actor);
    if (error != Error::None) return reject(error);
    if (!behavior_ && !hasAbilities()) return resolveTurn(players_.at(actor.playerId));

    // A plan or a dynamic choice can fail after earlier effects have run.
    Battle next = *this;
    auto reply = next.resolveTurn(next.players_.at(actor.playerId));
    if (reply.error == Error::None) *this = std::move(next);
    return reply;
}

Reply Battle::resolveTurn(PlayerState& player) {
    events_.clear();
    player.ended = true;
    emit(EventType::Ended, player.unit.actor);
    for (Id id : order_) if (!players_.at(id).ended) return accepted(player);
    for (Id id : order_) {
        auto& p = players_.at(id);
        for (Card card : p.hand) {
            p.discard.push_back(card);
            emit(EventType::Discarded, p.unit.actor, p.unit.actor, 0, 0, card);
        }
        p.hand.clear();
    }

    changePhase(Phase::Enemy);
    const Intent action = *announced_;
    announced_.reset();
    change(enemy_.shield, 0, EventType::Shield, {}, enemy_.actor);
    if (enemy_.poison > 0) {
        // Shared poison is not attributable to the player who ended last.
        const Actor source = order_.size() == 1 ? player.unit.actor : Actor{};
        change(enemy_.health, std::max(0, enemy_.health - enemy_.poison),
               EventType::Health, source, enemy_.actor);
        change(enemy_.poison, enemy_.poison - 1, EventType::Poison, source, enemy_.actor);
        if (enemy_.health == 0) {
            emit(EventType::AttackCancelled, enemy_.actor, action.target);
            finishIfNeeded();
            return accepted(player);
        }
    }
    Unit& target = action.target == train_.actor ? train_ : players_.at(action.target.id).unit;
    damage(target, action.damage, enemy_.actor);
    if (finishIfNeeded()) return accepted(player);

    changePhase(Phase::RoundEnd);
    emit(EventType::RoundEnded);
    if (!dispatch(events_.back())) return reject(Error::InvalidAbilityPlan);
    if (phase_ == Phase::Finished) return accepted(player);
    return beginRound(player);
}

}  // namespace battle
