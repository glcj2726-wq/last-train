#include "menu_scene.h"
#include "app/brass.h"
#include "adventure/run.h"
#include "battle_scene.h"
#include "battle_cockpit.h"
#include "battle_inspection.h"
#include "adventure/adventure_scene.h"
#include "network/game_room.h"
#include "content/battle_adapter.h"

#include <array>
#include <map>
#include <utility>

namespace {
using namespace cocos2d;
using namespace railui;
using std::string;
using std::to_string;

const Color3B parchment{255,225,159}, brass{255,181,85}, ivory{255,239,210};
const Color4F gold{1.f,.74f,.32f,1}, steel{.032f,.106f,.113f,1};

// The painted controls use top-left coordinates in the 960 x 540 design space.
Vec2 at(float x, float top) { return {x,540-top}; }

void art(Node* parent, const string& file, Vec2 center, float w, float h) {
    auto* sprite = Sprite::create("train/menu/"+file+".png");
    const auto size = sprite->getContentSize();
    sprite->setScale(w/size.width,h/size.height);
    sprite->setPosition(center);
    parent->addChild(sprite);
}

void caption(Node* parent, const string& value, float x, float top, float size,
             Color3B color = parchment, bool left = false) {
    auto* label = Label::createWithSystemFont(value,"Microsoft YaHei",size);
    if (size>=17) label->enableBold();
    label->setColor(color);
    label->enableShadow(Color4B(15,8,4,210),Size(1,-2));
    if (left) label->setAnchorPoint({0,.5f});
    label->setPosition(at(x,top));
    parent->addChild(label);
}

// A painted sprite and its hit box move together, including in letterboxed windows.
class MenuControl final : public railui::Control {
public:
    static MenuControl* add(Node* parent, float x, float top, float w, float h, Click action) {
        auto* control = make<MenuControl>({w,h});
        control->setPosition(at(x,top));
        control->setCascadeColorEnabled(true);
        control->bind(std::move(action));
        parent->addChild(control);
        return control;
    }
private:
    void refresh() override {
        setScale(pressed_ ? .98f : hot_ ? 1.018f : 1.f);
        setColor(pressed_ ? Color3B(224,190,163) : Color3B::WHITE);
    }
};

void imageButton(Node* parent, const string& file, float x, float top, float w, float h, Click action) {
    auto* button = MenuControl::add(parent,x,top,w,h,std::move(action));
    art(button,file,{w/2,h/2},w,h);
}

// Bevelled carriage plates. Separate borders keep both portraits selectable.
std::array<Vec2,8> outline(float x, float top, float w, float h, float c) {
    return {at(x+c,top),at(x,top+c),at(x,top+h-c),at(x+c,top+h),
                           at(x+w-c,top+h),at(x+w,top+h-c),at(x+w,top+c),at(x+w-c,top)};
}

void plate(DrawNode* pen, float x, float top, float w, float h, float cut, Color4F fill) {
    const auto corners = outline(x,top,w,h,cut);
    pen->drawSolidPoly(corners.data(),8,fill);
}

void trim(DrawNode* pen, float x, float top, float w, float h, float c, float radius, Color4F color) {
    const auto points = outline(x,top,w,h,c);
    for (int i=0; i<8; ++i) pen->drawSegment(points[i],points[(i+1)%8],radius,color);
}

void plaque(Node* page,float x,float top,float w,float h) {
    auto* pen = DrawNode::create();
    page->addChild(pen);
    plate(pen,x-3,top-3,w+6,h+9,17,{.04f,.023f,.012f,.96f});
    plate(pen,x,top,w,h,15,steel);
    trim(pen,x,top,w,h,15,2,gold);
    trim(pen,x+5,top+5,w-10,h-10,12,.7f,{.7f,.42f,.18f,1});
    for (float i : {x+13,x+w-13}) for (float j : {top+14,top+h-14}) {
        pen->drawDot(at(i,j),3.4f,Color4F::BLACK);
        pen->drawDot(at(i,j),2.4f,gold);
    }
}

class MenuScene final : public Scene {
public:
    CREATE_FUNC(MenuScene);
    bool init() override {
        if (!Scene::init()) return false;
        auto* keys = EventListenerKeyboard::create();
        keys->onKeyReleased = [this](EventKeyboard::KeyCode key, Event*) {
            if (key == EventKeyboard::KeyCode::KEY_ESCAPE && back_) {
                auto action = back_;
                action();
            }
        };
        _eventDispatcher->addEventListenerWithSceneGraphPriority(keys,this);
        home();
        return true;
    }

private:
    battle::Id chosen_ = 1;
    Click back_;

    void page(const string& background, Click back = {}) {
        removeAllChildren();
        back_ = std::move(back);
        art(this,background,at(480,270),960,540);
        if (back_) imageButton(this,"back",73,31,128,45,back_);
    }

    void home() {
        page("title-bg");
        const Click actions[] = {
            [this]{ selectCrew(); }, [this]{ cooperation(); },
            [this]{ rules(); }, []{ Director::getInstance()->end(); }
        };
        for (int i=0; i<4; ++i) {
            auto* button = MenuControl::add(this,158,257+64.f*i,260,62,actions[i]);
            auto* sign = Sprite::create("train/menu/buttons.png",Rect(0,i*111.f,460,110));
            sign->setPosition(130,31);
            sign->setScale(960.f/1672);
            button->addChild(sign);
        }
    }

    static void launch(const LocalBattleOptions& options) {
        Director::getInstance()->replaceScene(createBattleScene(options));
    }

    void selectCrew() {
        page("depot",[this]{ home(); });
        art(this,"heading",at(480,46),500,74);
        auto* relics = GameButton::create({165,43},"遗物体验",[this]{ trial(); });
        relics->setPosition(at(838,46));
        addChild(relics);
        portrait(1,273,"engineer");
        portrait(2,687,"researcher");
        imageButton(this,"go",480,491,456,81,[this] { adventure::startEscort(chosen_); });
    }

    void portrait(battle::Id id, float x, const string& file) {
        const auto& member=content::catalog().characters.at(content::roleFromId(id));
        const bool selected=chosen_==id, engineer=id==1;
        auto* card=MenuControl::add(this,x,268,394,362,[this,id] {
            if (chosen_!=id) { chosen_=id; selectCrew(); }
        });
        auto* face=Node::create();
        face->setPosition(Vec2(197,181)-at(x,268));
        card->addChild(face);
        if (selected) {
            auto* glow=DrawNode::create();
            face->addChild(glow);
            trim(glow,x-198,86,396,364,11,6,{1,.43f,.04f,.64f});
        }
        brassui::plate(face,at(x,268),{396,364},selected);
        auto* texture=Director::getInstance()->getTextureCache()->addImage("train/menu/"+file+".png");
        if (texture) {
            const float w=texture->getContentSize().width;
            auto* hero=Sprite::createWithTexture(texture,{0,0,w,w*139/372});
            hero->setPosition(at(x,164));
            hero->setScale(372/w);
            face->addChild(hero);
        }
        auto* rim=DrawNode::create();
        face->addChild(rim);
        rim->drawSegment(at(x-188,234),at(x+188,234),1,gold);
        if (selected) art(face,"check",at(x+153,119),71,52);
        else {
            const Vec2 corner[]={at(x+111,94),at(x+186,151),at(x+186,94)};
            rim->drawSolidPoly(corner,3,{.13f,.085f,.03f,1});
            rim->drawPoly(corner,3,true,gold);
            rim->drawDot(at(x+169,108),4,gold);
        }
        caption(face,member.name,x-121,255,26);
        art(face,"heart",at(x-47,255),22,21);
        caption(face,to_string(member.health),x-17,255,21);
        const Color3B accent=engineer ? Color3B(96,232,233) : Color3B(198,237,98);
        caption(face,engineer ? "护车维修" : "施毒催化",x+100,255,22,accent);
        caption(face,engineer ? "每打出一张护车牌，得 1 个零件" : "敌人行动前，毒伤穿盾，随后减 1 层",
                x,286,18,ivory);
        caption(face,engineer ? "集满 3 个自动消耗，修复 4 点耐久" : "毒素催化清空毒层，每层 2 伤，可抵挡",
                x,309,18,ivory);
        brassui::plate(face,at(x,362),{356,67});
        auto relic=adventure::Run::startingRelic(id);
        auto* icon=Sprite::create(engineer?"train/cockpit/armor.png":"train/cockpit/amplifier.png");
        if (icon) {
            icon->setPosition(at(x-136,362));
            icon->setScale(45/icon->getContentSize().height);
            face->addChild(icon);
        }
        caption(face,"初始遗物   "+cockpit::relicName(static_cast<battle::Id>(relic)),x+20,350,19,brass);
        caption(face,engineer ? "每场开战时，车盾 +6" : "每张施毒牌额外施毒 1 层",x+20,375,17,accent);
        auto* book=GameButton::create({228,40},"查看初始牌组",[this,id]{ deck(id); });
        book->setPosition(at(x,419));
        face->addChild(book);
    }

    void deck(battle::Id role, int pageIndex = 0) {
        page("depot",[this]{ selectCrew(); });
        const auto& catalog = content::catalog();
        const auto& member = catalog.characters.at(content::roleFromId(role));
        std::map<battle::Id,int> counts;
        for (auto id : member.deck) ++counts[id];
        const bool showCatalyst = role == 2 && app::researcherHasCatalyst();
        plaque(this,155,12,650,86);
        caption(this,member.name+"    /    初始牌组   "+to_string(member.deck.size())+" 张",480,showCatalyst ? 30 : 37,23);
        caption(this,app::skillText(role),480,showCatalyst ? 57 : 72,17,ivory);
        if (showCatalyst)
            caption(this,"敌人出手前，剩余毒层会造成等量毒伤，无视护盾，随后减 1 层。",480,81,15,brass);
        constexpr int perPage = 6;
        const int pages = (static_cast<int>(counts.size())+perPage-1)/perPage;
        int index = 0;
        for (const auto& [id,count] : counts) {
            const int i = index++ - pageIndex*perPage;
            if (i<0 || i>=perPage) continue;
            const auto& card = catalog.definitions.at(id);
            const float x = 52.f+438.f*(i%2), top = 106.f+128.f*(i/2);
            plaque(this,x,top,418,116);
            const auto path = cockpit::cardArt(id);
            if (!path.empty()) {
                auto* image = Sprite::create(path);
                const auto size = image->getContentSize();
                image->setPosition(at(x+65,top+60));
                image->setScale(98/size.width,87/size.height);
                addChild(image);
            }
            caption(this,catalog.names.at(id),x+133,top+31,21,parchment,true);
            caption(this,"× "+to_string(count),x+262,top+31,18,brass);
            caption(this,to_string(card.cost)+" 能量",x+350,top+31,16,ivory);
            caption(this,app::cardRules(id),x+133,top+74,15,ivory,true);
        }
        if (pages==1) {
            caption(this,role==1 ? "护车牌包括加固车厢、掩护射击。满耐久也会消耗零件。" :
                    "毒伤无视护盾，敌人中毒身亡时取消本轮攻击。",480,509,16,ivory);
        } else {
            const auto turn = [this,role](float x,const string& title,int next) {
                auto* b = GameButton::create({134,38},title,[this,role,next]{deck(role,next);});
                b->setPosition(at(x,508));
                addChild(b);
            };
            if (pageIndex) turn(251,"上一页",pageIndex-1);
            caption(this,to_string(pageIndex+1)+" / "+to_string(pages),480,508,17);
            if (pageIndex+1<pages) turn(709,"下一页",pageIndex+1);
        }
    }

    void trial() {
        page("depot",[this]{ selectCrew(); });
        plaque(this,127,73,706,400);
        caption(this,"遗物体验  /  单场",480,118,27);
        caption(this,"可在战斗中点「战斗手册」查看遗物触发条件。体验装备仅此一场。",480,163,17,ivory);
        for (int id : {1,2}) {
            const float x = id==1 ? 313.f : 647.f;
            const auto role = content::roleLabel(content::roleFromId(id));
            caption(this,role.name,x,222,23,parchment);
            const auto relic = content::relicLabel(id==1 ? content::Relic::Armor : content::Relic::Amplifier);
            caption(this,relic.name+"   +   "+content::relicLabel(content::Relic::Battery).name,x,264,18,ivory);
            caption(this,id==1 ? "开局为列车加 6 盾" : "施毒牌多加 1 层毒",x,301,16,brass);
            auto* play = GameButton::create({198,50},"以"+role.name+"出发",[id] {
                LocalBattleOptions options;
                options.roleId = id;
                options.demoRelics = true;
                launch(options);
            });
            play->setPosition(at(x,370));
            addChild(play);
        }
        const auto battery = content::relicLabel(content::Relic::Battery);
        caption(this,battery.name+"  ·  "+battery.description,480,434,16);
    }

    void cooperation() {
        page("depot",[this]{ home(); });
        plaque(this,118,86,724,368);
        caption(this,"双人合作",480,139,29);
        const auto mode = [this](float x, const string& name, const string& detail, Click start) {
            caption(this,name,x,213,23,parchment);
            caption(this,detail,x,260,16,ivory);
            auto* button = GameButton::create({232,52},"开始"+name,std::move(start));
            button->setPosition(at(x,330));
            addChild(button);
        };
        mode(310,"局域网联机","创建房间，或输入房主 IPv4 地址",[]{
            Director::getInstance()->replaceScene(net::openRoom());
        });
        mode(650,"同机双人","在一台电脑上点击「换视角」轮流操作",[]{
            LocalBattleOptions options;
            options.coopDemo = true;
            launch(options);
        });
        caption(this,"工程师和研究员各自出牌，双方都结束回合后敌人才会行动。",480,410,17);
    }

    void rules() {
        page("depot",[this]{ home(); });
        plaque(this,120,68,720,404);
        caption(this,"游戏说明",480,114,30);
        const auto row = [this](float top,const string& heading,const string& detail) {
            caption(this,heading,207,top,20,brass);
            caption(this,detail,282,top,17,ivory,true);
        };
        row(179,"单人护送","连胜三战到站。前两战选牌进站，首胜自动装备应急电池。");
        row(232,"敌人预告","先看敌人要攻击谁、打多少，再决定给自己或列车加盾。");
        row(285,"出牌","选中攻击牌后点敌人出牌，点原牌取消。防御牌直接生效。");
        row(338,"结束回合","打完想出的牌，点击右侧拉杆。下回合恢复能量并抽牌。");
        row(391,"战斗记录","点右上角「日志」按回合回看。手册中可查护盾与遗物。");
        caption(this,"列车损毁或任一成员倒下即失败。双人演示在双方结束回合后结算。",480,439,15);
    }
};
} // namespace

cocos2d::Scene* createMenuScene() {
    return MenuScene::create();
}
