#include "app/ui/components.h"

#include <algorithm>
#include <cmath>

namespace railui {
using namespace cocos2d;
namespace {
Color3B rgb(unsigned c) { return Color3B(c >> 16, (c >> 8) & 255, c & 255); }
Color4F tint(unsigned c, float alpha = 1) {
    auto color = Color4F(rgb(c));
    color.a = alpha;
    return color;
}

DrawNode* canvas(Node* parent, int order = 0) {
    auto* d = DrawNode::create();
    parent->addChild(d, order);
    return d;
}

// Clipped corners, with no dependency on packed textures.
void plate(DrawNode* d, float x, float y, float w, float h, unsigned color, float cut = 6) {
    Vec2 v[] = {{x+cut,y}, {x+w-cut,y}, {x+w,y+cut}, {x+w,y+h-cut},
                {x+w-cut,y+h}, {x+cut,y+h}, {x,y+h-cut}, {x,y+cut}};
    d->drawSolidPoly(v, 8, tint(color));
}

Label* label(Node* parent, const Skin& s, const std::string& str, float px,
             unsigned color, Vec2 center, Size box, bool bold = false, bool wrap = false) {
    auto* l = Label::createWithSystemFont(str, s.font, px, wrap ? Size(box.width,0) : Size::ZERO, TextHAlignment::CENTER,
                                         TextVAlignment::CENTER);
    if (bold) l->enableBold();
    l->setColor(rgb(color));
    const auto size = l->getContentSize();
    // Align unscaled glyphs to the pixel grid, including odd-sized text boxes.
    l->setPosition(std::round(center.x-size.width/2)+size.width/2,
                   std::round(center.y-size.height/2)+size.height/2);
    if (size.width > box.width || size.height > box.height)
        l->setScale((std::min)(box.width / size.width, box.height / size.height));
    parent->addChild(l);
    return l;
}

Sprite* picture(const std::string& path) {
    return !path.empty() && FileUtils::getInstance()->isFileExist(path)
        ? Sprite::create(path) : nullptr;
}

void fit(Node* parent, Node* art, Size size) {
    const auto src = art->getContentSize();
    art->setAnchorPoint({0.5f, 0.5f});
    art->setPosition(size.width/2, size.height/2);
    art->setScale((std::min)(size.width/src.width, size.height/src.height));
    parent->addChild(art);
}
} // namespace

GamePanel* GamePanel::create(Size size, const Skin& s) {
    auto* panel = make<GamePanel>(size);
    auto* d = canvas(panel);
    const float w = size.width, h = size.height;
    plate(d, 0,-4,w,h,0x101617,10);
    plate(d, 0,0,w,h,0x85755e,10);
    plate(d, 1,1,w-2,h-2,0x171d20,10);
    plate(d, 5,5,w-10,h-10,s.iron);
    d->drawSegment({12,h-6},{w-12,h-6},0.7f,tint(s.paper,0.28f));
    for (float x : {14.f, w-14}) for (float y : {14.f, h-14}) {
        d->drawDot({x,y-1}, 4, tint(0x101414));
        d->drawDot({x,y}, 3, tint(0x978469));
        d->drawSegment({x-2,y-1},{x+2,y+1},0.7f,tint(s.ink));
    }
    return panel;
}

bool Control::contains(Vec2 point) {
    for (Node* p = this; p; p = p->getParent()) if (!p->isVisible()) return false;
    return Rect(Vec2::ZERO, getContentSize()).containsPoint(convertToNodeSpace(point));
}

void Control::bind(Click action) {
    click_ = std::move(action);
    auto* touch = EventListenerTouchOneByOne::create();
    touch->setSwallowTouches(true);
    touch->onTouchBegan = [this](Touch* t, Event*) {
        if (!contains(t->getLocation())) return false;
        pressed_ = enabled_;
        refresh();
        return true;
    };
    touch->onTouchEnded = [this](Touch* t, Event*) {
        const bool fire = pressed_ && enabled_ && contains(t->getLocation());
        pressed_ = false;
        if (fire && !hover_) hot_ = false;
        refresh();
        if (fire && click_) {
            auto callback = click_;
            callback();
        }
    };
    touch->onTouchCancelled = [this](Touch*, Event*) { pressed_ = false; refresh(); };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(touch, this);
    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = [this](EventMouse* e) {
        const Vec2 p(e->getCursorX(), e->getCursorY());
        const bool inside = enabled_ && contains(p);
        const bool changed = inside != hot_;
        hot_ = inside;
        if (changed) refresh();
        if ((changed || inside) && hover_) hover_(inside, p);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, this);
}

void Control::setEnabled(bool enabled) {
    if (enabled_ == enabled) return;
    enabled_ = enabled;
    if (!enabled) {
        if (hot_ && hover_) hover_(false, Vec2::ZERO);
        hot_ = pressed_ = false;
    }
    refresh();
}

void Control::onExit() {
    pressed_ = hot_ = false;
    refresh();
    Widget::onExit();
}

GameButton* GameButton::create(Size size, const std::string& text, Click action, const Skin& s) {
    auto* button = make<GameButton>(size);
    button->skin_ = s;
    button->plate_ = canvas(button);
    if (auto* image = picture(s.buttonImage)) {
        button->background_ = image;
        // Transparent margins above and below the painted plate aren't clickable.
        const auto src = image->getContentSize();
        image->setScale(size.width/src.width, size.height/(src.height*0.72f));
        image->setPosition(size.width/2,size.height/2);
        button->addChild(image);
    }
    button->caption_ = label(button,s,text,20,s.ink,{size.width/2,size.height/2+1},
                             {size.width-18,size.height-10},true);
    button->bind(std::move(action));
    button->refresh();
    return button;
}

void GameButton::refresh() {
    const float w = getContentSize().width, h = getContentSize().height;
    const float y = pressed_ ? -2.f : 0.f;
    const auto color = !enabled_ ? 0x444b4b : pressed_ ? 0xc06938 : hot_ ? 0xffb56b : skin_.copper;
    plate_->clear();
    if (background_) {
        background_->setPositionY(h/2+y);
        background_->setColor(rgb(!enabled_ ? 0x696969 : pressed_ ? 0xba9170 :
                                  hot_ ? 0xffffff : 0xf4eee8));
        caption_->setPositionY(h/2+y);
        caption_->setColor(rgb(enabled_ ? skin_.text : 0xa19b92));
        return;
    }
    plate(plate_,0,-3,w,h,0x131919);
    plate(plate_,1,y,w-2,h,enabled_ ? 0x8e4a28 : 0x303537);
    plate(plate_,1,y+3,w-2,h-3,color);
    plate_->drawSegment({8,h-2+y},{w-8,h-2+y},1,tint(skin_.text,enabled_ ? 0.5f : 0.12f));
    caption_->setPositionY(h/2+1+y);
    caption_->setColor(rgb(enabled_ ? skin_.ink : 0xb1b7b1));
}

CardWidget* CardWidget::create(const CardData& data, Click action, const Skin& s) {
    auto* card = make<CardWidget>(s.compactCard ? Size(123,185) : Size(210,312));
    card->skin_ = s;
    card->face_ = Node::create();
    card->addChild(card->face_);
    auto* face = card->face_;
    card->rim_ = canvas(face);
    if (s.compactCard) {
        card->compactFace(data);
        card->bind(std::move(action));
        card->refresh();
        return card;
    }
    auto* paper = canvas(face);
    plate(paper,3,3,204,306,0x4a3627,10);
    plate(paper,6,6,198,300,s.paper,8);
    // Fixed speckles and hatch marks keep the placeholder independent of gameplay RNG.
    for (int i=1; i<=260; ++i) {
        float x = 12.f + (i*73)%185, y = 10.f + (i*i*11)%290;
        paper->drawSegment({x,y},{x+1+i%4,y+0.4f},0.55f,tint(0x8d4c28,0.14f));
    }
    plate(paper,12,132,186,138,s.ink,3);
    card->art_ = Node::create();
    card->art_->setPosition(15,135);
    card->art_->setContentSize({180,132});
    face->addChild(card->art_);
    auto* fallback = canvas(face);
    card->fallback_ = fallback;
    fallback->drawSolidRect({15,135},{195,267},tint(0x515d5a));
    for (int i=0; i<12; ++i)
        fallback->drawSegment({18.f+i*15,135},{18.f+i*15,267},0.5f,tint(s.paper,0.09f));
    fallback->drawSolidCircle({105,201},34,0,48,tint(s.ink));
    fallback->drawCircle({105,201},31,0,48,false,tint(s.paper));
    for (int sign : {-1,1})
        fallback->drawSegment({91,201.f+sign*14},{119,201.f-sign*14},3,tint(s.paper));
    card->setArtwork(picture(data.image));
    label(face,s,data.title,22,s.ink,{118,287},{138,30},true);
    auto* stamp = canvas(face);
    stamp->drawDot({29,284},22,tint(s.ink));
    stamp->drawDot({29,284},19,tint(0x9f4728));
    stamp->drawCircle({29,284},16,0,40,false,tint(s.paper));
    label(face,s,data.cost,23,s.text,{29,285},{27,27},true);
    label(face,s,data.target,s.rewardCard?18.f:15.f,0x853e25,{105,112},{178,22},true);
    paper->drawSegment({24,96},{186,96},0.65f,tint(s.ink,0.5f));
    label(face,s,data.effect,s.rewardCard?19.f:17.f,s.ink,{105,61},{181,65},s.rewardCard,true);
    for (float x : {86.f,105.f,124.f})
        paper->drawDot({x,20},x==105 ? 3.f : 1.4f,tint(0x95603c));
    auto* mark = canvas(face);
    card->mark_ = mark;
    plate(mark,145,237,50,30,s.jade,3);
    label(mark,s,"已选",15,s.ink,{170,252},{46,26},true);
    card->bind(std::move(action));
    card->refresh();
    return card;
}

void CardWidget::compactFace(const CardData& data) {
    const auto& s = skin_;
    auto* backing = canvas(face_);
    plate(backing,5,5,113,175,0x492c20);
    art_ = Node::create();
    art_->setPosition(6,69);
    art_->setContentSize({111,109});
    face_->addChild(art_);
    fallback_ = label(face_,s,"◇",38,s.paper,{61,123},{80,80});
    setArtwork(picture(data.image));
    if (auto* frame = picture(s.cardFrame)) {
        fit(face_,frame,getContentSize());
    } else {
        auto* edge = canvas(face_);
        edge->drawRect({5,5},{118,180},tint(s.copper));
        edge->drawSegment({5,69},{118,69},1,tint(s.copper));
    }
    auto* coin = canvas(face_);
    coin->drawDot({17,168},16,tint(s.paper));
    coin->drawDot({17,168},14,tint(0x163038));
    label(face_,s,data.cost,18,s.text,{17,168},{24,25},true);
    label(face_,s,data.title,17,s.text,{61,54},{109,22},true);
    const auto text = data.target.empty() ? data.effect : data.target+" · "+data.effect;
    label(face_,s,text,13,s.text,{61,27},{109,38},false,true);
    mark_ = label(face_,s,"✓",18,s.jade,{104,167},{20,24},true);
}

void CardWidget::setArtwork(Node* image) {
    art_->removeAllChildren();
    const bool valid = image && image->getContentSize().width > 0 && image->getContentSize().height > 0;
    fallback_->setVisible(!valid);
    if (valid) fit(art_, image, art_->getContentSize());
}

void CardWidget::setSelected(bool value) {
    selected_ = value;
    refresh();
}

void CardWidget::refresh() {
    face_->setPositionY(pressed_ ? 1.f : hot_ ? 9.f : selected_ ? 4.f : 0.f);
    rim_->clear();
    const auto size = getContentSize();
    plate(rim_,2,-2,size.width-4,size.height-2,0x101417,10);
    const auto color = !enabled_ ? 0x68665f : selected_ ? skin_.jade : hot_ ? skin_.copper : 0x99754f;
    if (!skin_.compactCard || selected_ || hot_)
        plate(rim_,-1,-1,size.width+2,size.height+2,color,11);
    mark_->setVisible(selected_);
    face_->setCascadeOpacityEnabled(true);
    face_->setOpacity(enabled_ ? 255 : 155);
}

StatusBar* StatusBar::create(float width, const std::string& title, const Skin& s) {
    auto* bar = make<StatusBar>({width,60});
    bar->track_ = canvas(bar);
    bar->tint_ = s.jade;
    auto* name = label(bar,s,title,17,s.text,{0,43},{width*0.55f,25},true);
    name->setAnchorPoint({0,0.5f});
    bar->value_ = label(bar,s,"0 / 0",20,s.jade,{width,43},{width*0.44f,25},true);
    bar->value_->setAnchorPoint({1,0.5f});
    bar->setValue(0,0);
    return bar;
}

void StatusBar::setValue(int current, int maximum) {
    const int limit = (std::max)(0,maximum);
    const int value = std::clamp(current,0,limit);
    const float w = getContentSize().width;
    value_->setString(std::to_string(value) + " / " + std::to_string(limit));
    value_->setScale((std::min)(1.f, w*0.44f/value_->getContentSize().width));
    track_->clear();
    plate(track_,0,0,w,22,0x151b1c,4);
    const float fill = limit ? (w-8)*value/limit : 0;
    if (fill > 0) {
        track_->drawSolidRect({4,4},{4+fill,18},tint(tint_));
        track_->drawSolidRect({4,15},{4+fill,18},tint(0xffffff,0.26f));
    }
    for (int i=1; i<12; ++i) {
        const float x = 4+(w-8)*i/12;
        track_->drawSolidRect({x-1,4},{x+1,18},tint(0x151b1c,0.85f));
    }
}

IconBadge* IconBadge::create(const std::string& symbol, const std::string& value,
                             const std::string& image, const Skin& s) {
    auto* badge = make<IconBadge>({96,42});
    auto* d = canvas(badge);
    plate(d,0,1,96,40,0x1b2223,9);
    d->drawDot({21,21},18,tint(s.copper));
    if (auto* sprite = picture(image)) {
        auto* slot = Node::create();
        slot->setPosition(9,9);
        badge->addChild(slot);
        fit(slot,sprite,{24,24});
    } else {
        label(badge,s,symbol,18,s.ink,{21,21},{26,24},true);
    }
    badge->value_ = label(badge,s,"0",19,s.text,{65,21},{48,30},true);
    badge->setValue(value);
    return badge;
}

void IconBadge::setValue(const std::string& value) {
    value_->setString(value);
    value_->setScale((std::min)(1.f,48.f/(std::max)(1.f,value_->getContentSize().width)));
}

Tooltip* Tooltip::create(const std::string& text, const Skin& s) {
    auto* tip = make<Tooltip>({246,76});
    tip->setAnchorPoint(Vec2::ZERO);
    auto* d = canvas(tip);
    plate(d,0,0,246,76,s.copper);
    plate(d,2,2,242,72,0x141b1d);
    label(tip,s,text,16,s.text,{123,38},{222,58});
    tip->hide();
    return tip;
}

void Tooltip::showAt(Vec2 world) {
    // Position in the overlay's coordinates, including at the four edges.
    auto* overlay = getParent();
    if (!overlay) return;
    const auto p = overlay->convertToNodeSpace(world);
    const auto bounds = overlay->getContentSize();
    const auto size = getContentSize();
    const float x = p.x + size.width + 20 > bounds.width ? p.x - size.width - 14 : p.x+14;
    const float y = p.y + size.height + 20 > bounds.height ? p.y - size.height - 14 : p.y+14;
    setPosition(std::clamp(x,6.f,(std::max)(6.f,bounds.width-size.width-6)),
                std::clamp(y,6.f,(std::max)(6.f,bounds.height-size.height-6)));
    setVisible(true);
}

Dialog* Dialog::create(Size viewport, const std::string& title, const std::string& text,
                       Click onClose, const Skin& s) {
    auto* dialog = make<Dialog>(viewport);
    dialog->setAnchorPoint(Vec2::ZERO);
    dialog->onClose_ = std::move(onClose);
    canvas(dialog)->drawSolidRect(Vec2::ZERO,{viewport.width,viewport.height},tint(0x080d10,0.76f));
    // Scene-graph priority lets the close button receive input before the shield.
    auto* shield = EventListenerTouchOneByOne::create();
    shield->setSwallowTouches(true);
    shield->onTouchBegan = [](Touch*,Event*) { return true; };
    dialog->_eventDispatcher->addEventListenerWithSceneGraphPriority(shield, dialog);
    auto* mouse = EventListenerMouse::create();
    mouse->onMouseMove = mouse->onMouseDown = mouse->onMouseUp = mouse->onMouseScroll =
        [](EventMouse* e) { e->stopPropagation(); };
    dialog->_eventDispatcher->addEventListenerWithSceneGraphPriority(mouse, dialog);
    auto* panel = GamePanel::create({398,238},s);
    dialog->addChild(panel);
    panel->setPosition(viewport.width/2,viewport.height/2);
    label(panel,s,title,25,s.copper,{199,193},{340,40},true);
    label(panel,s,text,19,s.text,{199,125},{340,84},false,true);
    auto* closeButton = GameButton::create({158,44},"关闭",[dialog] { dialog->close(); },s);
    panel->addChild(closeButton);
    closeButton->setPosition(199,48);
    return dialog;
}

void Dialog::close() {
    if (!getParent()) return;
    auto callback = std::move(onClose_);
    removeFromParent();
    if (callback) callback();
}
} // namespace railui
