#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <vector>

namespace battle {

using Id = std::uint32_t;
enum class Kind { System, Player, Train, Enemy };
struct Actor {
    Kind kind = Kind::System;
    Id id = 0;
};
inline bool operator==(Actor a, Actor b) {
    return a.kind == b.kind && a.id == b.id;
}

enum class EffectType { Damage, Shield, Poison, Detonate };
enum class Recipient { SelectedEnemy, Self, Train };
struct Effect {
    EffectType type;
    Recipient recipient;
    // Detonate: per stack in Definition, total before shields in previews and Played.
    int amount;
};
struct Definition {
    int cost = 0;
    std::vector<Effect> effects;
};
struct Card {
    Id definition;
    Id instance;
};
struct Unit {
    Actor actor;
    int health = 0;  // Train health represents durability.
    int shield = 0;
    int poison = 0;
};
struct Intent {
    Actor target;
    int damage;
};
struct IntentContext {
    std::uint64_t round;
    Unit player, train, enemy;  // player aliases the first configured unit by value.
    std::vector<Unit> players{};
};

class EnemyBehavior {
public:
    virtual ~EnemyBehavior() = default;
    // Stateless and deterministic. The context is valid only during this call.
    virtual Intent chooseIntent(const IntentContext& context) const = 0;
};

struct Event;
struct AbilityContext {
    Unit owner, train, enemy;
    int energy, maxTrainDurability, parts, pendingTrainShield;
    // Ordered effects of this play, empty for non-card events.
    std::vector<Effect> playedEffects;
};
enum class AbilityChange { TrainShield, Poison, Repair, ShieldAfterReset, Detonate };
struct AbilityRequest {
    AbilityChange change;
    Actor target;
    int amount;
    std::optional<Id> relicId{};  // Absent for a character ability.
};
struct AbilityPlan {
    int nextParts;
    std::vector<AbilityRequest> requests;
};
class PlayerAbility {
public:
    virtual ~PlayerAbility() = default;
    // Pure preflight on the acting player's loadout, after target and energy checks.
    // Single-effect card: {cost, {{EffectType::Detonate, Recipient::SelectedEnemy, 2}}}.
    // Map Loadout::catalyst to {AbilityChange::Detonate, enemy.actor, 2}, no relic.
    // Declining (or zero stacks) gives ConditionNotMet. Never issue this via onEvent.
    virtual std::optional<AbilityRequest> catalyst(const Unit&) const { return std::nullopt; }

    // Pure and deterministic. Called once per Started, Played and RoundEnded.
    virtual AbilityPlan onEvent(const AbilityContext& context, const Event& event) const = 0;
};

struct PlayerSetup {
    Unit unit;
    std::vector<Id> deck;
    std::optional<std::vector<Id>> preset;  // First entry is drawn first.
    std::optional<Id> roleId{};
    std::vector<Id> relicIds{};  // Equipment order.
    std::function<std::unique_ptr<PlayerAbility>()> makePlayerAbility{};
};

struct Setup {
    Id battleId = 0;
    std::vector<PlayerSetup> players;  // One or two distinct player IDs, in encounter order.
    Unit train, enemy;
    std::map<Id, Definition> definitions;
    std::vector<Intent> intents;
    std::uint32_t seed = 0;
    // Provide either a nonempty fixed cycle or a factory for a fresh behavior.
    std::function<std::unique_ptr<EnemyBehavior>()> makeEnemyBehavior{};
    std::optional<int> maxTrainDurability{};  // Defaults to starting durability.
};

enum class Phase { Idle, RoundStart, Player, Enemy, RoundEnd, Finished };
enum class Outcome { Victory, PlayerLost, TrainLost };
struct Result {
    Id battleId;
    Outcome outcome;
    int playerHealth;  // First configured player (legacy single-player field).
    int durability;
    std::map<Id, int> healthByPlayer{};
};

struct CardView {
    Card card;
    int cost;
    // Empty for automatic effects. Otherwise choose exactly one target.
    std::vector<Actor> choices;
    // Ordered preview by value, before mitigation or early battle termination.
    std::vector<Effect> effects;
};
struct PublicPlayer {
    Unit unit;
    std::optional<Id> roleId;
    int energy;
    bool ended;
    std::size_t handCount;
};
struct View {
    Id battleId;
    std::uint64_t version, round;
    Phase phase;
    Unit player, train, enemy;
    int energy;
    bool ended;
    std::vector<CardView> hand;
    std::size_t drawCount, discardCount;
    std::optional<Intent> intent;
    std::optional<Id> roleId{};
    std::vector<Id> relicIds{};
    int parts = 0, pendingTrainShield = 0, maxTrainDurability = 0;
    std::vector<PublicPlayer> players{};
};

enum class EventType {
    Started, PhaseChanged, Energy, Shuffled, Drew, Discarded, Announced,
    Shield, Health, Poison, Played, Ended, AttackCancelled, RoundEnded, Finished,
    PlayAccepted,  // First event of every valid play, including the winning play.
    Parts, PendingTrainShield  // Private to the owner.
};
struct Event {
    std::uint64_t sequence;
    EventType type;
    Actor source, target;  // PlayAccepted uses Actor{} when no target was selected.
    // Numeric changes, phase transitions, or the announced damage.
    int before, after;
    std::optional<Card> card;
    std::optional<Id> relicId{};  // Only sent to the holder.
};

enum class Error {
    None, AlreadyStarted, InvalidSetup, InvalidPreset, NotStarted, WrongBattle,
    WrongPlayer, Finished, WrongPhase, NotInHand, InsufficientEnergy, InvalidTarget,
    InvalidIntent, InvalidAbilityPlan, ConditionNotMet
};
struct Reply {
    Error error = Error::None;
    std::optional<View> state;
    std::vector<Event> events;
    std::optional<Result> result;  // Only the operation that ends the battle.
};
struct Action {
    Id battleId, playerId;
};

class Battle {
public:
    Reply start(const Setup& setup);
    std::optional<View> view(Action viewer) const;
    // Only the latest successful operation. Read both recipients before advancing.
    std::optional<Reply> replyFor(Action viewer, std::uint64_t version) const;
    Reply play(Action actor, Id instance, std::optional<Actor> target = std::nullopt);
    Reply endTurn(Action actor);

private:
    struct PlayerState {
        Unit unit{};
        std::mt19937 rng;
        int energy = 0;
        bool ended = false;
        std::vector<Card> draw, hand, discard;
        std::optional<Id> roleId;
        std::vector<Id> relicIds;
        std::shared_ptr<const PlayerAbility> ability;
        int parts = 0, pendingTrainShield = 0;
        std::vector<AbilityRequest> deferred;
    };
    Id id_ = 0;
    std::uint64_t version_ = 0, round_ = 0, sequence_ = 0;
    Phase phase_ = Phase::Idle;
    std::map<Id, PlayerState> players_;
    Unit train_{}, enemy_{};
    int maxTrainDurability_ = 0;
    std::map<Id, Definition> definitions_;
    std::vector<Intent> intents_;
    std::shared_ptr<const EnemyBehavior> behavior_;  // The pending turn reuses this battle's strategy.
    std::optional<Intent> announced_;
    std::vector<Id> order_;
    std::vector<Event> events_;

    Error check(Action actor) const;
    Reply reject(Error error) const;
    Reply accepted(const PlayerState& player);
    void emit(EventType type, Actor source = {}, Actor target = {},
              int before = 0, int after = 0, std::optional<Card> card = std::nullopt);
    void changePhase(Phase phase);
    void change(int& value, int next, EventType type, Actor source, Actor target,
                std::optional<Card> card = std::nullopt, std::optional<Id> relic = std::nullopt);
    void shuffle(PlayerState& player);
    Reply beginRound(const PlayerState& viewer);
    void drawHand(PlayerState& player);
    bool hasAbilities() const;
    bool dispatch(Event trigger, const std::vector<Effect>& effects = {});
    bool execute(PlayerState& owner, const AbilityRequest& request, EventType timing);
    Reply resolvePlay(Action actor, Id instance, std::optional<Actor> target);
    Reply resolveTurn(PlayerState& player);
    void apply(PlayerState& player, const Effect& effect, Card card);
    void damage(Unit& target, int amount, Actor source, std::optional<Card> card = std::nullopt);
    bool playerLost() const;
    bool finishIfNeeded();
};

}  // namespace battle
