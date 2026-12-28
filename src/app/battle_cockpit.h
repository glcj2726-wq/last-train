#pragma once

#include "app/ui/components.h"
#include "app/ui/enemy_art.h"
#include "core/battle.h"

namespace cockpit {
std::string cardArt(battle::Id id);
std::string roleName(std::optional<battle::Id> role);
std::string actorName(const battle::View& view, battle::Actor actor, const std::string& enemyName);
std::string relicName(battle::Id id);

void status(cocos2d::Node* hud, const railui::Skin& skin, const battle::View& view,
            const railui::EnemyArt& enemy, int enemyMax, const battle::View* previous = nullptr);
void preview(cocos2d::Node* hud, const railui::Skin& skin, const battle::View& view,
             const railui::EnemyArt& enemy, const cocos2d::Rect& bounds,
             const battle::CardView* card, bool selected);
cocos2d::Vec2 slotPoint(std::size_t index, std::size_t count, bool selected=false);
void instruments(cocos2d::Node* hud, const railui::Skin& skin, const battle::View& view,
                 const battle::View* previous = nullptr);
railui::Control* handCard(cocos2d::Node* hud, const railui::Skin& skin, const railui::CardData& card,
              cocos2d::Vec2 center, float angle, bool enabled, bool selected, railui::Click click);
void lever(cocos2d::Node* hud, const railui::Skin& skin, const std::string& caption,
           bool enabled, railui::Click click);
void hint(cocos2d::Node* hud, const railui::Skin& skin, const std::string& message);
void logButton(cocos2d::Node* hud, const railui::Skin& skin, railui::Click click);
} // namespace cockpit
