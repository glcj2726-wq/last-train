#include "app/battle_inspection.h"
#include "content/battle_adapter.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace app {
using namespace battle;
using std::to_string;

void PersonalPiles::open(const std::vector<Id>& deck) {
    *this = {};
    for (const auto id : deck) ++deck_[id];
}

void PersonalPiles::observe(const View& view, const std::vector<Event>& events) {
    for (const auto& e : events) {
        if (!(e.target == view.player.actor)) continue;
        if (e.type == EventType::Shuffled) discard_.clear();
        if (e.type == EventType::Discarded && e.card) ++discard_[e.card->definition];
    }
    // The initial deck is a multiset. A stale refresh may lack discard events:
    // suppress both pile lists if the snapshot cannot be reconciled.
    complete_ = false;
    draw_ = deck_;
    const auto take = [this](Id id, int copies) {
        auto it = draw_.find(id);
        if (it == draw_.end() || it->second < copies) return false;
        if ((it->second -= copies) == 0) draw_.erase(it);
        return true;
    };
    for (const auto& item : view.hand)
        if (!take(item.card.definition,1)) return;
    std::size_t discarded = 0, drawn = 0;
    for (const auto& [id,n] : discard_) {
        if (!take(id,n)) return;
        discarded += n;
    }
    for (const auto& item : draw_) drawn += item.second;
    complete_ = drawn == view.drawCount && discarded == view.discardCount;
}

std::string cardRules(Id id) {
    const auto& card = content::catalog().definitions.at(id);
    auto text = content::cardLabel(id,card.effects).description;
    const auto comma = text.find("，");
    if (comma != std::string::npos) text.replace(comma,std::string("，").size(),"\n");
    const auto stop = text.find("。");
    if (stop != std::string::npos && stop+std::string("。").size()<text.size())
        text.insert(stop+std::string("。").size(),"\n");
    return text;
}

bool researcherHasCatalyst() {
    // The label and artwork may exist before the card joins the starter deck.
    const auto& catalog = content::catalog();
    const auto& deck = catalog.characters.at(content::Role::Researcher).deck;
    const auto card = catalog.definitions.find(content::catalystId);
    return card != catalog.definitions.end() && card->second.effects.size() == 1 &&
           card->second.effects.front().type == EffectType::Detonate &&
           std::find(deck.begin(), deck.end(), content::catalystId) != deck.end();
}

std::string skillText(Id role) {
    if (role == 1) return "每打出一张给列车加盾的牌得 1 个零件，集满 3 个自动消耗，修复 4 点耐久。";
    if (role == 2) return researcherHasCatalyst()
        ? "专属牌「毒素催化」清空毒层，每层 2 点普通伤害，可被盾抵挡。无毒不可用。"
        : "打出施毒牌积累毒层。敌人行动前，按毒层数扣血，再减少 1 层。";
    return "此角色暂无能力说明。";
}

// Share the real loadout rules with card labels and the damage forecast.
static content::Plan playedPlan(const CardView& card, const View& view, const Unit& enemy) {
    const content::Plan none{view.parts,{}};
    if (!view.roleId) return none;
    std::vector<content::Relic> equipment;
    for (Id id : view.relicIds) equipment.push_back(static_cast<content::Relic>(id));
    const auto owner = view.player.actor;
    const Event played{0, EventType::Played, owner, enemy.actor, 0, 0, card.card};
    const content::Context context{owner, view.train.actor, enemy.actor, view.parts, view.train.health,
        view.maxTrainDurability, std::max(0, view.energy - card.cost), card.effects};
    try {
        const content::Loadout kit(content::roleFromId(*view.roleId), std::move(equipment));
        return kit.onEvent(context, played);
    } catch (const std::invalid_argument&) { return none; }
}

bool acceptsTarget(const CardView& card, Actor actor) {
    return actor.kind == Kind::Enemy &&
           std::find(card.choices.begin(),card.choices.end(),actor) != card.choices.end();
}

Forecast forecast(const View& v, const CardView* card, const Unit* target) {
    Forecast f{v.player,v.train,target ? *target : v.enemy,{},v.parts};
    const auto add=[](int n,int by) { return n + std::min(by,(std::numeric_limits<int>::max)()-n); };
    if (card) {
        if (card->cost > v.energy || v.ended || v.phase != Phase::Player ||
            (!card->choices.empty() && !acceptsTarget(*card,f.enemy.actor)) || f.enemy.health<=0)
            return f;
        for (const auto& e : card->effects) {
            if (e.type==EffectType::Shield) {
                auto& unit=e.recipient==Recipient::Self ? f.self : f.train;
                unit.shield=add(unit.shield,e.amount);
            } else if (e.type==EffectType::Poison) {
                f.enemy.poison=add(f.enemy.poison,e.amount);
            } else {
                if (e.type==EffectType::Detonate) {
                    if (!f.enemy.poison) return f;
                    f.enemy.poison=0;
                }
                // CardView contains the total for this target, including detonation.
                const int blocked=std::min(f.enemy.shield,e.amount);
                const int loss=std::min(f.enemy.health,e.amount-blocked);
                f.enemy.shield-=blocked;
                f.shieldHit+=blocked;
                f.enemy.health-=loss;
                f.dealt+=loss;
                if (!f.enemy.health) break;
            }
        }
        // A lethal play has no Played trigger, even on a compound card.
        if (f.enemy.health) {
            const auto plan=playedPlan(*card,v,f.enemy);
            f.parts=plan.nextParts;
            for (const auto& req : plan.requests) {
                if (req.change==content::Change::Poison)
                    f.enemy.poison=add(f.enemy.poison,req.amount);
                if (req.change==content::Change::Repair) {
                    f.repair=req.amount;
                    f.train.health+=f.repair;
                }
            }
        }
    }
    f.valid=true;
    if (!v.intent) return f;
    if (v.intent->target==f.train.actor) f.threatened=f.train;
    else if (v.intent->target==f.self.actor) f.threatened=f.self;
    else for (const auto& peer:v.players)
        if (v.intent->target==peer.unit.actor) f.threatened=peer.unit;
    f.cancelled=f.enemy.poison>=f.enemy.health;
    if (!f.cancelled) {
        f.absorbed=std::min(v.intent->damage,f.threatened.shield);
        f.loss=std::min(f.threatened.health,v.intent->damage-f.absorbed);
    }
    return f;
}

CardInfo inspect(const CardView& card, const View& view) {
    CardInfo info;
    const auto id = card.card.definition;
    const auto& names = content::catalog().names;
    const auto name = names.find(id);
    info.name = id == content::catalystId ? content::catalystLabel().name :
                name == names.end() ? "卡牌 "+to_string(id) : name->second;
    int bonus = 0;
    for (const auto& req : playedPlan(card,view,view.enemy).requests)
        if (req.change==content::Change::Poison) bonus=req.amount;
    for (const auto& e : card.effects) {
        const auto n = to_string(e.amount);
        if (!info.compact.empty()) info.compact += "\n";
        if (!info.detail.empty()) info.detail += "，";
        if (e.type == EffectType::Detonate) {
            // CardView already holds the total, before shields, even on a lethal play.
            if (!view.enemy.poison) info.unavailable = "无毒，无法催化";
            info.compact = view.enemy.poison ? "清毒 · "+n+" 伤害" : "无毒 · 不可用";
            info.detail = view.enemy.poison ? "清空 "+to_string(view.enemy.poison)+" 层毒，抵盾前伤害 "+n
                                            : "先施毒，每层 2 点普通伤害";
            continue;
        }
        if (bonus && e.type == EffectType::Poison && e.amount > 0) {
            const auto total = to_string(static_cast<std::int64_t>(e.amount) + bonus);
            info.compact += "中毒 "+total;
            info.detail += "施毒 "+total+" 层 ("+n+"+"+to_string(bonus)+")";
            bonus = 0;
            continue;
        }
        const std::string who = e.recipient == Recipient::Train ? "列车" :
                                e.recipient == Recipient::Self ? "自己" : "敌人";
        const auto unit = e.type == EffectType::Shield ? " 盾" :
                          e.type == EffectType::Damage ? " 伤害" : " 层毒";
        info.compact += e.type==EffectType::Shield ? (e.recipient==Recipient::Train ? "车盾 +" : "自身盾 +")+n :
                        (e.type==EffectType::Damage ? "伤害 " : "中毒 ")+n;
        info.detail += who+(e.type == EffectType::Damage ? "抵盾前 " : "获得 ")+n+unit;
    }
    if (info.unavailable.empty() && card.cost>view.energy) info.unavailable = "能量不足";
    return info;
}
} // namespace app
