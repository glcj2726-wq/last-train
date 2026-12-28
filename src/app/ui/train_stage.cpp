#include "app/ui/train_stage.h"

#include <algorithm>
#include <cmath>

namespace railui {
using namespace cocos2d;

const EnemyArt* enemyArt(adventure::EnemyType type) {
    using adventure::EnemyType;
    static const EnemyArt raider{EnemyType::Raider, "掠夺者", "world/raider.png", 825.5f, 221, 103, {}, {0.15f,0.55f}};
    static const EnemyArt breaker{EnemyType::TrackBreaker, "破轨手", "world/track_breaker.png", 825, 222, 96, {641,0,342,342}, {0.06f,0.35f}};
    static const EnemyArt commander{EnemyType::ArmoredCommander, "装甲指挥官", "world/armored_commander.png", 809, 270, 59, {525,0,368,368}, {0.16f,0.46f}};
    switch (type) {
    case EnemyType::Raider: return &raider;
    case EnemyType::TrackBreaker: return &breaker;
    case EnemyType::ArmoredCommander: return &commander;
    }
    return nullptr;
}

// World layers use top-left coordinates in the 960 x 540 art layout.
Sprite* TrainStage::layer(const char* path, float left, float top, float width, Node* parent) {
    auto* sprite = Sprite::create(std::string("train/")+path);
    if (!sprite) return nullptr;
    sprite->setAnchorPoint({0,1});
    sprite->setPosition(left,540-top);
    sprite->setScale(width/sprite->getContentSize().width);
    (parent ? parent : this)->addChild(sprite);
    return sprite;
}

void TrainStage::text(const std::string& str, float x, float top, float px) {
    auto* title = Label::createWithSystemFont(str,skin_.font,px);
    title->enableBold();
    title->setColor({255,236,202});
    title->setPosition(x,540-top);
    hud_->addChild(title);
}

void TrainStage::plaque(float x, float top, float w, float h, bool enemy) {
    auto* d = DrawNode::create();
    hud_->addChild(d);
    d->setPosition(x,540-top-h);
    d->drawSolidRect({0,-2},{w,h},Color4F(0,0,0,0.5f));
    d->drawSolidRect({0,0},{w,h},Color4F(0.61f,0.46f,0.33f,1));
    d->drawSolidRect({2,2},{w-2,h-2},enemy ? Color4F(0.46f,0.15f,0.11f,1)
                                           : Color4F(0.10f,0.12f,0.13f,1));
}

bool TrainStage::init() { return buildStage(false); }
bool TrainStage::initCockpit() { return buildStage(true); }

bool TrainStage::initMovingBattle(const EnemyArt& art) { return buildStage(true,&art); }

bool TrainStage::buildStage(bool cockpit, const EnemyArt* opponent) {
    if (!Scene::init()) return false;
    skin_.compactCard = true;
    skin_.cardFrame = "train/ui/card-frame.png";
    skin_.buttonImage = "train/ui/action-button.png";
    if (opponent) {
        world_ = Node::create();
        addChild(world_);
        const auto tiles = [this](Tiles& out, const char* art, float top) {
            for (std::size_t i=0;i<out.size();++i) {
                out[i] = layer(art,960.f*static_cast<float>(i),top,960,world_);
                if (out[i] && i==1) out[i]->setFlippedX(true);
            }
        };
        tiles(skyline_,"world/dusk.png",-52);
        tiles(ruins_,"world/ruins.png",-19);
        tiles(track_,"world/track.png",59);
        train_ = Node::create();
        world_->addChild(train_);
        train_->setScale(.89f);
        for (auto& puff : puffs_) {
            puff = layer("fx/smoke.png",410,15,110,train_);
            if (puff) puff->setAnchorPoint({0.5f,0.5f});
        }
        engineer_ = layer("world/engineer.png",242,52,141,train_);
        researcher_ = layer("world/researcher.png",247,42,123,train_);
        setBattleCrew(false,false);
        layer("world/engine.png",13,81,607,train_);
        enemy_ = Node::create();
        world_->addChild(enemy_);
        const float width=opponent->type==adventure::EnemyType::ArmoredCommander ? 188.f :
                          opponent->type==adventure::EnemyType::TrackBreaker ? 195.f : opponent->width;
        enemySprite_ = layer(opponent->image,0,0,width,enemy_);
        if (!enemySprite_) return false;
        enemySprite_->setAnchorPoint({0.5f,0});
        enemySprite_->setPosition(opponent->centerX,540-285);

        const auto wheel = [this](Node* rig, Vec2 center, float radius) {
            auto* spokes = DrawNode::create();
            spokes->setPosition(center);
            for (int i=0;i<8;++i) {
                const float theta = static_cast<float>(i)*0.78539816f;
                const Vec2 d(std::cos(theta),std::sin(theta));
                spokes->drawSegment(d*(0.31f*radius),d*(0.89f*radius),1.05f,
                                    Color4F(0.61f,0.37f,0.20f,0.9f));
            }
            spokes->drawCircle(Vec2::ZERO,radius,0,32,false,Color4F(0.22f,0.14f,0.10f,0.84f));
            rig->addChild(spokes);
            wheels_.push_back(spokes);
        };
        for (float x : {289.f,405.f,518.f}) wheel(train_,{x,289},20);
        for (float x : {102.f,186.f}) wheel(train_,{x,283},12);
        if (opponent->type == adventure::EnemyType::Raider) {
            for (float x : {769.f,876.f}) wheel(enemy_,{x,275},12);
        }
        rods_ = DrawNode::create();
        train_->addChild(rods_);
    } else {
    layer("world/dusk.png",0,-52,960);
    layer("world/ruins.png",0,cockpit ? -19 : 10,960);
    layer("world/track.png",0,cockpit ? 89 : 142,960);
    if (!cockpit) layer("world/engineer.png",241,98,134);
    if (auto* smoke = layer("fx/smoke.png",cockpit ? 329 : 320,cockpit ? -38 : 20,cockpit ? 151 : 138)) {
        smoke->setFlippedX(true);
        smoke->setOpacity(217);
    }
    if (cockpit) layer("world/engineer.png",242,52,141);
    layer("world/engine.png",cockpit ? 13 : -12,cockpit ? 81 : 121,cockpit ? 607 : 650);
    layer("world/raider.png",715,cockpit ? 137 : 182,221);
    }

    if (cockpit) {
        auto* console = layer("cockpit/console.png",0,opponent ? 297 : 318,960);
        if (!console) return false;
        console->setScaleY((opponent ? 243.f : 222.f) / console->getContentSize().height);
    } else {
        auto* base = LayerGradient::create({38,43,46,255},{20,23,25,255});
        base->setContentSize({960,145});
        addChild(base);
        auto* rim = DrawNode::create();
        addChild(rim);
        rim->drawSolidRect({0,145},{960,151},Color4F(0.13f,0.12f,0.11f,1));
        rim->drawSolidRect({0,145},{960,148},Color4F(0.54f,0.41f,0.31f,1));
        if (auto* bolt = layer("icons/lightning-trio.png",25,444,34))
            bolt->setColor({255,244,154});
    }
    hud_ = Node::create();
    hud_->setContentSize(getContentSize());
    addChild(hud_);
    return true;
}
void TrainStage::setBattleCrew(bool engineer, bool researcher) {
    if (!train_) return;
    if (engineer_) {
        engineer_->setVisible(engineer);
        engineer_->setPosition(researcher ? Vec2(96,540-54) : Vec2(242,540-52));
        engineer_->setScale((researcher ? 136.f : 141.f)/engineer_->getContentSize().width);
    }
    if (researcher_) researcher_->setVisible(researcher);
}

void TrainStage::resetBattleMotion() {
    distance_ = clock_ = 0;
    speed_ = 1;
    advanceBattle(0,true,0,{});
}

void TrainStage::advanceBattle(float dt, bool running, float chase, Vec2 shake) {
    if (!world_) return;
    dt = std::clamp(dt,0.f,0.05f);
    speed_ = std::clamp(speed_ + (running ? 2.4f : -1.4f)*dt,0.f,1.f);
    distance_ += dt*speed_;
    clock_ += dt;
    world_->setPosition(shake);
    const auto scroll = [this](const Tiles& stripes, float rate) {
        const float x = std::fmod(distance_*rate,1920.f);
        for (std::size_t i=0;i<stripes.size();++i)
            if (stripes[i]) stripes[i]->setPositionX(960.f*static_cast<float>(i)-x);
    };
    scroll(skyline_,15);
    scroll(ruins_,42);
    scroll(track_,240);
    train_->setPosition({19,59.5f+1.45f*std::sin(distance_*13.f)*speed_});
    enemy_->setPosition({std::sin(distance_*2.f)*12.f*speed_-39.f*chase,
                         30.f+std::sin(distance_*16.f)*speed_});
    const float theta = distance_*920.f;
    for (auto* wheel : wheels_) wheel->setRotation(theta);
    const auto rad = theta*0.017453293f;
    const Vec2 peg(5.5f*std::cos(rad),-5.5f*std::sin(rad));
    rods_->clear();
    rods_->drawSegment(Vec2(289,289)+peg,Vec2(518,289)+peg,1.7f,Color4F(0.67f,0.42f,0.24f,1));
    for (float x : {289.f,405.f,518.f})
        rods_->drawDot(Vec2(x,289)+peg,2.1f,Color4F(0.88f,0.57f,0.29f,1));
    for (std::size_t i=0;i<puffs_.size();++i) {
        if (!puffs_[i]) continue;
        const float age = std::fmod(clock_*0.71f+static_cast<float>(i)*0.25f,1.f);
        puffs_[i]->setPosition({444.f-age*(speed_>0.05f ? 99.f : 33.f),452.f+age*102.f});
        puffs_[i]->setScale(0.23f+age*0.64f);
        puffs_[i]->setOpacity(static_cast<GLubyte>(170.f*(1.f-age)*(0.4f+0.6f*speed_)));
    }
}

} // namespace railui
