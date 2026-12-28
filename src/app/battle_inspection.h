#pragma once
#include "core/battle.h"

#include <map>
#include <string>

namespace app {
using CardCounts = std::map<battle::Id, int>;

// Derived from one endpoint's own events. Never retain instances or draw order.
class PersonalPiles {
public:
    void open(const std::vector<battle::Id>& deck);
    void observe(const battle::View& view, const std::vector<battle::Event>& events);
    const CardCounts& draw() const { return draw_; }
    const CardCounts& discard() const { return discard_; }
    bool initialized() const { return !deck_.empty(); }
    bool complete() const { return complete_; }
private:
    CardCounts deck_, draw_, discard_;
    bool complete_ = false;
};

// A projection of one legal card followed by the announced attack. Never sent to the host.
struct Forecast {
    battle::Unit self, train, enemy, threatened;
    int parts = 0, repair = 0, absorbed = 0, loss = 0, dealt = 0, shieldHit = 0;
    bool cancelled = false, valid = false;
};
Forecast forecast(const battle::View& view, const battle::CardView* card = nullptr,
                  const battle::Unit* target = nullptr);
bool acceptsTarget(const battle::CardView& card, battle::Actor actor);

struct CardInfo {
    std::string name, compact, detail, unavailable;
};
CardInfo inspect(const battle::CardView& card, const battle::View& view);
std::string cardRules(battle::Id id);
bool researcherHasCatalyst();
std::string skillText(battle::Id role);
} // namespace app
