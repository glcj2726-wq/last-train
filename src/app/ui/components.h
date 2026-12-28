#pragma once

#include "cocos2d.h"
#include <functional>
#include <string>
#include <utility>

namespace railui {

struct Skin {
    std::string font = "Microsoft YaHei";
    unsigned iron = 0x303638, paper = 0xedd4a0, copper = 0xe99150, jade = 0x67c9b5;
    unsigned ink = 0x201e1b, text = 0xffeac4;
    std::string buttonImage{}, cardFrame{};
    bool compactCard = false;
    bool rewardCard = false;
};

using Click = std::function<void()>;
using Hover = std::function<void(bool, cocos2d::Vec2)>; // World position, also sent on move.

class Widget : public cocos2d::Node {
protected:
    template<class T> static T* make(cocos2d::Size size) {
        auto* node = new T();
        if (!node->init()) {
            node->release();
            return nullptr;
        }
        node->autorelease();
        node->setContentSize(size);
        node->setAnchorPoint({0.5f, 0.5f});
        return node;
    }
};

class GamePanel : public Widget {
public:
    static GamePanel* create(cocos2d::Size size, const Skin& skin = {});
};

class Control : public Widget {
public:
    void setEnabled(bool value);
    bool isEnabled() const { return enabled_; }
    void setHoverHandler(Hover handler) { hover_ = std::move(handler); }
    void onExit() override;
protected:
    void bind(Click action);
    virtual void refresh() = 0;
    bool enabled_ = true, hot_ = false, pressed_ = false;
private:
    bool contains(cocos2d::Vec2 world);
    Click click_;
    Hover hover_;
};

class GameButton final : public Control {
public:
    static GameButton* create(cocos2d::Size size, const std::string& text, Click action,
                              const Skin& skin = {});
private:
    void refresh() override;
    Skin skin_;
    cocos2d::DrawNode* plate_;
    cocos2d::Sprite* background_ = nullptr;
    cocos2d::Label* caption_;
};

struct CardData {
    std::string title, cost, target, effect;
    std::string image{}; // Optional file path, independent of the text.
};

class CardWidget final : public Control {
public:
    static CardWidget* create(const CardData& data, Click action, const Skin& skin = {});
    void setSelected(bool value);
    bool isSelected() const { return selected_; }
    void setArtwork(cocos2d::Node* image); // Unparented, with a content size. Null restores fallback.
private:
    void compactFace(const CardData& data);
    void refresh() override;
    bool selected_ = false;
    cocos2d::Node *face_, *art_, *fallback_, *mark_;
    cocos2d::DrawNode* rim_;
    Skin skin_;
};

class StatusBar final : public Widget {
public:
    static StatusBar* create(float width, const std::string& title, const Skin& skin = {});
    void setValue(int current, int maximum);
private:
    cocos2d::Label* value_;
    cocos2d::DrawNode* track_;
    unsigned tint_;
};

class IconBadge final : public Widget {
public:
    static IconBadge* create(const std::string& symbol, const std::string& value,
                             const std::string& image = {}, const Skin& skin = {});
    void setValue(const std::string& value);
private:
    cocos2d::Label* value_;
};

class Tooltip final : public Widget {
public:
    static Tooltip* create(const std::string& text, const Skin& skin = {});
    void showAt(cocos2d::Vec2 world);
    void hide() { setVisible(false); }
};

class Dialog final : public Widget {
public:
    // Attach to a full-size overlay, above all other controls.
    static Dialog* create(cocos2d::Size viewport, const std::string& title,
                          const std::string& text, Click onClose = {}, const Skin& skin = {});
    void close();
private:
    Click onClose_;
};

} // namespace railui
