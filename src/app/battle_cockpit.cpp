#include "app/battle_cockpit.h"
#include "app/brass.h"
#include "app/battle_inspection.h"
#include "content/battle_adapter.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace cockpit {
namespace {
using namespace cocos2d;
using namespace battle;
using namespace railui;
using std::string;
using std::to_string;

const Color3B cream{255,236,197};
const Color3B ink{53,32,19};
const Color3B muted{192,168,132};
const Color3B green{207,231,82};

Vec2 at(float x, float top) { return {x,540-top}; }

Label* write(Node* parent, const Skin& skin, const string& value, Vec2 position,
             float size, Color3B color = cream, float maxWidth = 0) {
    auto* label = Label::createWithSystemFont(value,skin.font,size);
    if (size >= 16) label->enableBold();
    label->setColor(color);
    const auto natural = label->getContentSize();
    const float scale = maxWidth > 0 && natural.width > maxWidth ? maxWidth/natural.width : 1.f;
    label->setScale(scale);
    const Vec2 half(natural.width*scale*0.5f,natural.height*scale*0.5f);
    label->setPosition(std::round(position.x-half.x)+half.x,std::round(position.y-half.y)+half.y);
    parent->addChild(label);
    return label;
}

Sprite* picture(Node* parent, const string& path, Vec2 position, Size size) {
    if (!FileUtils::getInstance()->isFileExist(path)) return nullptr;
    auto* image = Sprite::create(path);
    if (!image) return nullptr;
    const auto source = image->getContentSize();
    image->setScale(size.width/source.width,size.height/source.height);
    image->setPosition(position);
    parent->addChild(image);
    return image;
}

Sprite* asset(Node* parent, const string& name, Vec2 position, Size size) {
    return picture(parent,"train/cockpit/"+name+".png",position,size);
}

void bar(DrawNode* canvas, float x, float y, float width, int current, int max,
         int prior, bool enemy = false) {
    const auto a = at(x,y+6);
    canvas->drawSolidRect(a,a+Vec2(width,7),Color4F(0.68f,0.48f,0.25f,1));
    canvas->drawSolidRect(a+Vec2(1,1),a+Vec2(width-1,6),Color4F(0.08f,0.15f,0.16f,1));
    if (max<=0) return;
    const auto ratio=[max](int hp){return std::clamp(static_cast<float>(hp)/max,0.f,1.f);};
    auto* fill=DrawNode::create();
    fill->drawSolidRect({0,0},{width-4,4},
        enemy ? Color4F(0.91f,0.33f,0.18f,1) : Color4F(0.28f,0.84f,0.72f,1));
    fill->setPosition(a+Vec2(2,1.5f));
    fill->setScaleX(ratio(prior));
    canvas->addChild(fill);
    if (prior!=current) fill->runAction(EaseOut::create(ScaleTo::create(0.34f,ratio(current),1),2.5f));
}

int roleHealth(std::optional<Id> role, int current) {
    if (role == 1 || role == 2)
        return (std::max)(current,content::catalog().characters.at(content::roleFromId(*role)).health);
    return (std::max)(1,current);
}

std::pair<const char*,Size> relicTile(Id id) {
    switch (static_cast<content::Relic>(id)) {
    case content::Relic::Armor: return {"armor",{17,20}};
    case content::Relic::Amplifier: return {"amplifier",{17,19}};
    case content::Relic::Battery: return {"battery",{16,19}};
    }
    return {"",{0,0}};
}

class PaintedControl final : public Control {
public:
    static PaintedControl* create(Size size, Click action) {
        auto* control = make<PaintedControl>(size);
        control->rim_ = DrawNode::create();
        control->addChild(control->rim_, 2);
        control->bind(std::move(action));
        return control;
    }

    void setFace(Sprite* face) { face_ = face; }
    void frameCards(bool selected) { card_ = true; selected_ = selected; refresh(); }

private:
    void refresh() override {
        if (face_) {
            const GLubyte tone = !enabled_ ? 143 : pressed_ ? 204 : 255;
            face_->setColor({tone,tone,tone});
        }
        rim_->clear();
        if (card_ && getParent()) {
            const float zoom=enabled_ && hot_ && !selected_ ? 1.085f : 1.f;
            if (zoom!=zoom_) {
                zoom_=zoom;
                stopActionByTag(171);
                auto* hover=EaseOut::create(ScaleTo::create(0.11f,zoom),2.f);
                hover->setTag(171);
                runAction(hover);
            }
            setLocalZOrder(selected_ ? 3 : zoom>1.f ? 2 : 1);
        }
        if (card_ && !enabled_)
            rim_->drawSolidRect({2,2},{getContentSize().width-2,getContentSize().height-2},Color4F(0,0,0,0.38f));
        if (card_ && (selected_ || (enabled_ && hot_))) {
            const auto size = getContentSize();
            rim_->drawRect({2,2},{size.width-2,size.height-2},
                           selected_ ? Color4F(1,0.76f,0.23f,1) : Color4F(1,0.83f,0.45f,0.68f));
        }
    }

    Sprite* face_ = nullptr;
    DrawNode* rim_ = nullptr;
    bool card_ = false;
    bool selected_ = false;
    float zoom_ = 1;
};

void plate(Node* parent, Vec2 center, Size size) {
    auto* draw = DrawNode::create();
    const Vec2 low(center.x-size.width/2,center.y-size.height/2);
    const Vec2 hi(center.x+size.width/2,center.y+size.height/2);
    draw->drawSolidRect(low,hi,Color4F(0.58f,0.36f,0.14f,1));
    draw->drawSolidRect(low+Vec2(1.5f,1.5f),hi-Vec2(1.5f,1.5f),Color4F(0.08f,0.13f,0.14f,1));
    parent->addChild(draw);
}

void croppedArt(Node* parent, const string& path, Vec2 center, Size size) {
    if (!FileUtils::getInstance()->isFileExist(path)) return;
    auto* texture = Director::getInstance()->getTextureCache()->addImage(path);
    if (!texture) return;
    const auto source = texture->getContentSize();
    const float zoom = (std::max)(size.width/source.width,size.height/source.height);
    const auto w = size.width/zoom, h = size.height/zoom;
    auto* sprite = Sprite::createWithTexture(texture,{(source.width-w)/2,(source.height-h)*0.36f,w,h});
    sprite->setScale(zoom);
    sprite->setPosition(center);
    parent->addChild(sprite);
}
} // namespace

std::string cardArt(battle::Id id) {
    static const char* files[] = {"", "01-shot", "02-cannon", "03-guard",
                                  "04-brace", "05-gas", "06-cover", "07-corrosion", "08-catalyst"};
    if (!id || id >= std::size(files)) return {};
    return std::string("train/cards/")+files[id]+".png";
}

std::string roleName(std::optional<battle::Id> role) {
    if (role == 1 || role == 2) return content::roleLabel(content::roleFromId(*role)).name;
    return "玩家";
}

std::string actorName(const battle::View& view, battle::Actor actor, const string& enemyName) {
    switch (actor.kind) {
    case Kind::Player:
        for (const auto& player : view.players)
            if (player.unit.actor == actor) return roleName(player.roleId);
        return "玩家";
    case Kind::Train: return "列车";
    case Kind::Enemy: return enemyName;
    default: return "系统";
    }
}

std::string relicName(battle::Id id) {
    if (*relicTile(id).first) return content::relicLabel(static_cast<content::Relic>(id)).name;
    return "遗物 "+to_string(id);
}

void status(Node* hud, const Skin& skin, const View& v,
            const EnemyArt& enemy, int enemyMax, const View* before) {
    const bool coop=v.players.size()>1;
    const Color3B blue(98,234,255);
    const auto trainW=coop ? 217.f : 284.f;
    const auto playerW=coop ? 256.f : 364.f;
    const auto enemyX=coop ? 686.f : 648.f;
    auto* draw=DrawNode::create();
    hud->addChild(draw);
    const auto section=[&](float left,float width) {
        brassui::plate(draw,at(left+width/2,305),{width,72});
    };
    section(0,trainW);
    section(trainW,playerW);
    section(enemyX,960-enemyX);
    // Bars go on top of the opaque metal frames.
    auto* meters=DrawNode::create();
    hud->addChild(meters);
    write(hud,skin,"列车 "+to_string(v.train.health)+"/"+to_string(v.maxTrainDurability),
          at(trainW*.34f,294),23,v.train.health<=4 ? Color3B(255,138,85) : cream,trainW*.59f);
    write(hud,skin,"车盾 "+to_string(v.train.shield),at(trainW*.79f,294),22,blue,trainW*.35f);
    bar(meters,20,317,trainW-40,v.train.health,v.maxTrainDurability,
        before?before->train.health:v.train.health,v.train.health<=4);
    const auto hp=[](std::optional<Id> role,int n){return to_string(n)+"/"+to_string(roleHealth(role,n));};
    const float left=trainW+(coop?15.f:69.f);
    if (!coop) asset(hud,v.roleId==2?"researcher":"engineer",at(trainW+36,305),{52,52});
    write(hud,skin,roleName(v.roleId)+" "+hp(v.roleId,v.player.health),
          at(left+68,291),21,cream,131);
    write(hud,skin,"自身盾 "+to_string(v.player.shield),at(left+182,291),18,blue,89);
    const bool compact=coop && !v.relicIds.empty();
    const float track=v.roleId==1 ? (compact?56.f:100.f) : (compact?142.f:213.f);
    bar(meters,left+3,317,track,v.player.health,roleHealth(v.roleId,v.player.health),
        before?before->player.health:v.player.health);
    if (v.roleId==1) {
        for (int i=0;i<3;++i) asset(hud,i<v.parts?"nut":"socket",at(left+(compact?72.f:116.f)+21*i,319),{19,18});
        write(hud,skin,to_string(v.parts)+"/3",at(left+(compact?143.f:193.f),318),17);
    }
    for (std::size_t i=0;i<v.relicIds.size();++i) {
        const auto id=v.relicIds[i];
        const auto [name,size]=relicTile(id);
        const float step=coop ? 24.f : 29.f;
        const auto pos=coop ? at(left+201.f-step*static_cast<float>(i),319)
                            : at(left+264.f-step*static_cast<float>(i),305);
        auto* badge=PaintedControl::create({step,coop?23.f:38.f},{});
        badge->setPosition(pos);
        hud->addChild(badge);
        const auto center=Vec2(step/2,coop?11.5f:19.f);
        plate(badge,center,badge->getContentSize());
        if (*name) asset(badge,name,center,size*(coop?1.f:1.38f));
        auto* tip=Tooltip::create(relicName(id),skin);
        hud->addChild(tip,5);
        badge->setHoverHandler([tip,pos](bool inside,Vec2) {
            if (inside) tip->showAt(pos); else tip->hide();
        });
    }
    for (const auto& peer:v.players) {
        if (peer.unit.actor==v.player.actor) continue;
        section(trainW+playerW,enemyX-trainW-playerW);
        write(hud,skin,roleName(peer.roleId)+" "+hp(peer.roleId,peer.unit.health)+"  盾 "+to_string(peer.unit.shield),
              at(580,291),18,cream,181);
        write(hud,skin,"能 "+to_string(peer.energy)+"   牌 "+to_string(peer.handCount)+
              (v.phase==Phase::Finished?"":peer.ended?"   已结束":"   行动中"),at(580,318),16,blue,181);
    }
    const auto center=at(enemyX+38,305);
    if (enemy.type==adventure::EnemyType::Raider) asset(hud,"raider",center,{50,50});
    else if (auto* face=Sprite::create(string("train/")+enemy.image,enemy.portrait)) {
        face->setScale(50/face->getContentSize().width);
        face->setPosition(center);
        hud->addChild(face);
    }
    const float mid=(960+enemyX+51)/2;
    write(hud,skin,enemy.name+" "+to_string(v.enemy.health)+"/"+to_string(enemyMax),
          at(mid-30,290),20,cream,coop?135.f:168.f);
    write(hud,skin,"盾 "+to_string(v.enemy.shield),at(919,290),18,blue,56);
    bar(meters,enemyX+70,317,769-enemyX,v.enemy.health,enemyMax,
        before?before->enemy.health:v.enemy.health,true);
    write(hud,skin,"中毒 "+to_string(v.enemy.poison),at(896,318),18,v.enemy.poison?green:muted,91);
    asset(hud,"round",at(480,26),{179,52});
    write(hud,skin,"第 "+to_string(v.round)+" 回合",at(480,26),20,cream,127);
}

Vec2 slotPoint(std::size_t index,std::size_t count,bool selected) {
    const float slot=static_cast<float>(index)-(static_cast<float>(count)-1)*.5f;
    return at(490+slot*124,selected?433.f:438.f);
}

void preview(Node* hud,const Skin& skin,const View& v,const EnemyArt& enemy,const Rect& bounds,
             const CardView* card,bool selected) {
    if (v.phase==Phase::Finished) return;
    const auto p=app::forecast(v,card);
    const auto now=app::forecast(v);
    const Color3B blue(105,238,255), danger(255,150,98);
    const auto risk=[](const app::Forecast& f) -> string {
        if (f.cancelled) return f.enemy.health ? "毒伤致命 · 取消攻击" : "击毁 · 取消攻击";
        const bool train=f.threatened.actor.kind==Kind::Train;
        const auto remaining=f.threatened.health-f.loss;
        const auto block="盾挡 "+to_string(f.absorbed)+" · ";
        if (!f.loss) return block+(train?"耐久不变":"生命不变");
        return block+(remaining ? (train?"耐久":"生命")+string(" -")+to_string(f.loss)
                                : (train?"耐久 -":"生命 -")+to_string(f.loss)+"  致命");
    };
    if (v.intent) {
        brassui::plate(hud,at(814,81),{265,61},true,now.loss>0);
        write(hud,skin,"预告  攻击"+actorName(v,v.intent->target,enemy.name)+"  "+to_string(v.intent->damage),
              at(814,68),19,cream,240);
        write(hud,skin,risk(now),at(814,93),18,now.loss?danger:blue,240);
    }
    if (!card) return;
    auto* d=DrawNode::create();
    hud->addChild(d);
    const auto glow=[&](float x,float y,float w,float h,bool hostile=false) {
        auto c=hostile ? Color4F(1,.46f,.12f,1) : Color4F(.15f,.88f,1,1);
        const Vec2 corners[]={at(x,y),at(x+w,y),at(x+w,y+h),at(x,y+h)};
        for (int i=0;i<4;++i) {
            auto a=corners[i],b=corners[(i+1)%4];
            d->drawSegment(a,b,5,{c.r,c.g,c.b,.17f});
            d->drawSegment(a,b,1.45f,c);
        }
    };
    const bool guard=p.self.shield>v.player.shield, brace=p.train.shield>v.train.shield;
    const bool coop=v.players.size()>1;
    string effect;
    if (!p.valid) {
        effect=app::inspect(*card,v).unavailable;
        if (effect.empty()) effect="当前不可出牌";
    } else {
        const auto delta=[](int a,int b){return to_string(a)+" → "+to_string(b);};
        if (guard) {
            glow(coop?220.f:287.f,272,coop?250.f:358.f,66);
            effect="自身盾 "+delta(v.player.shield,p.self.shield)+"  ·  不护车";
        }
        if (brace) {
            glow(4,272,coop?209.f:276.f,66);
            effect="车盾 "+delta(v.train.shield,p.train.shield);
            if (v.roleId==1) effect+=v.parts==2 && !p.parts ?
                "  ·  修复 "+to_string(p.repair)+"，耐久 "+to_string(p.train.health) :
                "  ·  零件 "+to_string(p.parts)+"/3";
        }
        if (!card->choices.empty()) {
            glow(bounds.getMinX(),540-bounds.getMaxY(),bounds.size.width,bounds.size.height,true);
            if (!effect.empty()) effect+="  /  ";
            if (v.enemy.poison && !p.enemy.poison) effect+="清毒 "+to_string(v.enemy.poison)+"  ";
            if (p.dealt || p.shieldHit)
                effect+="敌盾挡 "+to_string(p.shieldHit)+"  实伤 "+to_string(p.dealt)+"  ";
            if (p.enemy.poison>v.enemy.poison) effect+="毒层 "+delta(v.enemy.poison,p.enemy.poison);
        }
    }
    brassui::plate(hud,at(346,232),{552,64},true,!p.valid);
    write(hud,skin,(selected?"已选  ":"预览  ")+effect,at(346,219),19,p.valid?cream:danger,515);
    if (p.valid && v.intent)
        write(hud,skin,"出牌后预计  "+risk(p),at(346,244),17,p.loss?danger:blue,518);
    else write(hud,skin,"查看战斗手册了解条件",at(346,244),16);
}

void instruments(Node* hud, const Skin& skin, const View& v,const View* before) {
    asset(hud,"dial",at(86,443),{140,141});
    const Vec2 axle = at(86-70+191.f*140/382,443-70.5f+275.f*141/386);
    auto* needle = DrawNode::create();
    hud->addChild(needle);
    const auto ray = [](float amount, float r) {
        constexpr float pi = 3.14159265f;
        const float t = (145.f-110.f*amount/3.f)*pi/180.f;
        return Vec2(std::cos(t)*r,std::sin(t)*r);
    };
    for (int value=0;value<=3;++value)
        write(hud,skin,to_string(value),axle+ray(static_cast<float>(value),41),14,ink);
    needle->setPosition(axle);
    const Vec2 tip = ray(static_cast<float>(std::clamp(v.energy,0,3)),54);
    const Vec2 side = tip.getNormalized().getPerp()*2.8f;
    const Vec2 poly[] = {side, tip, -side};
    if (before && before->energy!=v.energy) {
        needle->setRotation(36.67f*static_cast<float>(before->energy-v.energy));
        needle->runAction(EaseOut::create(RotateTo::create(0.28f,0),2.f));
    }
    needle->drawSolidPoly(poly,3,Color4F(0.78f,0.29f,0.09f,1));
    needle->drawDot(Vec2::ZERO,4.f,Color4F(0.38f,0.20f,0.08f,1));
    needle->drawDot(Vec2::ZERO,2.f,Color4F(1,0.71f,0.24f,1));
    plate(hud,at(86,516),{109,27});
    write(hud,skin,"能量 "+to_string(v.energy)+"/3",at(86,515),18);
}

Control* handCard(Node* hud, const Skin& skin, const CardData& data, Vec2 center,
              float angle, bool enabled, bool selected, Click click) {
    const Size size(118,171);
    auto* card = PaintedControl::create(size,std::move(click));
    card->setPosition(center);
    card->setRotation(angle);
    hud->addChild(card,selected ? 2 : 1);
    if (auto* face=asset(card,"paper",{59,85.5f},size)) card->setFace(face);
    else plate(card,{59,85.5f},size);
    croppedArt(card,data.image,{59,115},{106,96});
    auto* badge=DrawNode::create();
    card->addChild(badge);
    badge->drawDot({15,155},16,Color4F(.9f,.65f,.31f,1));
    badge->drawDot({15,155},14,Color4F(.05f,.14f,.16f,1));
    write(card,skin,data.cost,{15,155},19);
    write(card,skin,data.title,{59,51},20,ink,106);
    string line=data.effect;
    const auto split=line.find('\n');
    if (split!=string::npos) {
        line.replace(split,1," · ");
        if (line.find("伤害 ")==0) line.erase(string("伤").size(),string("害 ").size());
        const auto poison=line.find("中毒 ");
        if (poison!=string::npos) line.erase(poison,string("中").size());
    }
    write(card,skin,line,{59,24},17,ink,107);
    card->frameCards(selected);
    card->setEnabled(enabled);
    return card;
}

void lever(Node* hud, const Skin& skin, const string& caption, bool enabled, Click click) {
    auto* control = PaintedControl::create({175,98},std::move(click));
    control->setPosition(at(856,475));
    hud->addChild(control);
    control->setFace(asset(control,"lever",{87.5f,57},{175,124}));
    if (!enabled) control->setEnabled(false);
    write(control,skin,caption,{87.5f,37},19,cream,140);
}

void hint(Node* hud, const Skin& skin, const string& message) {
    write(hud,skin,message,at(860,377),17,cream,174);
}

void logButton(Node* hud, const Skin& skin, Click click) {
    auto* control = PaintedControl::create({94,34},std::move(click));
    control->setPosition(at(900,25));
    hud->addChild(control);
    plate(control,{47,17},{94,33});
    control->setFace(asset(control,"book",{21,17},{34,27}));
    write(control,skin,"日志",{62,17},16);
}
} // namespace cockpit
