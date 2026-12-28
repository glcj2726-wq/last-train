#pragma once

#include "app/battle_inspection.h"
#include "app/ui/components.h"

namespace cockpit {
enum class Page { Hand, Draw, Discard, Status, Pause, Quit };
using Navigate = std::function<void(Page,int)>;

// The caller supplies exactly one private view and its matching pile counts.
void book(cocos2d::Node* layer, const railui::Skin& skin, const battle::View& view,
          const app::PersonalPiles& piles, Page tab, int page, bool online,
          Navigate open, railui::Click close, railui::Click quit);
} // namespace cockpit
