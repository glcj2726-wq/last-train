#include "app/ui/components.h"

namespace {
using namespace cocos2d;
using namespace railui;

Color4F paint(unsigned c, float a=1) {
    return Color4F(((c>>16)&255)/255.f, ((c>>8)&255)/255.f, (c&255)/255.f, a);
}

Label* write(Node* n, const std::string& text, float size, Vec2 at, unsigned c, bool bold=false) {
    auto* l = Label::createWithSystemFont(text,"Microsoft YaHei",size);
    if (bold) l->enableBold();
    l->setColor(Color3B(paint(c)));
    l->setPosition(at);
    n->addChild(l);
    return l;
}

// Two temporary ink prints. The widgets know nothing about the artwork.
DrawNode* printArt(bool warm) {
    auto* d = DrawNode::create();
    d->setContentSize({180,132});
    const auto ink = paint(0x252b2b), light = paint(0xffedb9);
    const auto mid = paint(warm ? 0xa35434 : 0x347673);
    const auto horizon = paint(warm ? 0xd4824f : 0x689b8c);
    d->drawSolidRect({0,0},{180,132},paint(warm ? 0xf6be77 : 0xabc6aa));
    d->drawSolidCircle({warm ? 132.f : 62.f,90},29,0,52,light);
    for (int i=1; i<25; ++i) {
        float x = float(i*47%146), y = 65.f+i*31%65;
        d->drawSegment({x,y},{x+11+i%19,y+1},0.7f,paint(0xffedb9,0.55f));
    }
    for (int i=0; i<9; ++i) {
        const float x = i*17.f;
        d->drawTriangle({x,42},{x+17,64.f+(i*19)%33},{x+44,42},horizon);
    }
    d->drawSolidRect({0,0},{180,45},mid);
    for (int i=0; i<18; ++i) {
        const float x = i*10.f;
        d->drawSolidRect({x,42},{x+10,47.f+i*11%20},mid);
    }
    d->drawSolidRect({0,0},{180,23},ink);
    if (warm) {
        // Reinforced locomotive, wheels, windows and exhaust.
        for (int i=0; i<9; ++i)
            d->drawDot({105.f-i*10,90.f+i*4},7.f+i%4,paint(0x563d32,0.8f));
        d->drawSolidRect({14,39},{137,64},ink);
        d->drawSolidRect({31,59},{80,88},ink);
        d->drawSolidRect({25,86},{83,90},ink);
        d->drawSolidRect({102,61},{113,83},ink);
        d->drawSolidRect({98,81},{117,85},ink);
        d->drawTriangle({135,30},{135,57},{158,30},ink);
        for (float x : {38.f,58.f}) d->drawSolidRect({x,68},{x+14,81},light);
        d->drawSolidRect({17,49},{134,53},horizon);
        for (float x : {34.f,68.f,102.f}) {
            d->drawDot({x,33},14,ink);
            d->drawCircle({x,33},10,0,28,false,horizon);
            d->drawDot({x,33},4,mid);
        }
        d->drawSegment({34,33},{102,33},1.4f,light);
        d->drawDot({133,59},5,light);
        for (int i=0;i<4;++i)
            d->drawSegment({121.f+i*4,46},{114.f+i*4,39},1,horizon);
    } else {
        // A wind pump on the ridge.
        const Vec2 hub{110,84};
        for (float x : {91.f,129.f}) d->drawSegment({x,20},hub,2,ink);
        for (int i=0; i<4; ++i) {
            const float y = 24.f+i*12, w = 17.f-i*3.4f;
            d->drawSegment({110-w,y},{110+w,y},1.5f,ink);
            d->drawSegment({110-w,y},{107+w,y+12},1,ink);
        }
        for (int i=0; i<10; ++i) {
            const auto dir = Vec2::forAngle(i*0.62832f+0.2f);
            d->drawTriangle(hub+dir*5,hub+dir*38,hub+dir*34+dir.getPerp()*11,ink);
        }
        d->drawDot(hub,6,light);
        d->drawDot(hub,4,ink);
        for (float x : {24.f,60.f}) {
            d->drawSegment({x,20},{x,60},2,ink);
            d->drawSegment({x-8,55},{x+8,55},2,ink);
        }
        d->drawQuadBezier({0,53},{11,49},{24,55},12,ink);
        d->drawQuadBezier({24,55},{41,44},{60,55},12,ink);
        d->drawQuadBezier({60,55},{80,39},{110,55},12,ink);
    }
    for (int i=0; i<90; ++i) {
        float x = 1.f+(i*73)%161, y = 2.f+(i*43)%127;
        d->drawSegment({x,y},{x+3+i%14,y+1},0.45f,paint(0xffefd5,0.17f));
    }
    return d;
}

class Sample final : public Scene {
    CardWidget* cards_[2]{};
    GameButton* details_ = nullptr;
    Label* note_ = nullptr;
    StatusBar* bar_ = nullptr;
    IconBadge* badge_ = nullptr;
    int selected_ = -1;
    int step_ = 0;
    const CardData data_[2] = {
        {"加固车厢","1","目标  ·  列车","列车获得 6 点护盾。"},
        {"应急防御","1","目标  ·  自己","自己获得 5 点护盾。"}
    };

    void selectCard(int index) {
        selected_ = selected_ == index ? -1 : index;
        for (int i=0; i<2; ++i) cards_[i]->setSelected(i == selected_);
        details_->setEnabled(selected_ >= 0);
        note_->setString(selected_ < 0 ? "选择一张卡牌，查看详情" :
                         "已选中  ·  " + data_[selected_].title + "     再次点击取消");
    }

    void updateValues() {
        constexpr int samples[] = {8,12,0,5};
        const int value = samples[step_++ % 4];
        bar_->setValue(value,12);
        badge_->setValue(std::to_string(value));
    }

    void showDetails() {
        if (selected_ < 0) return;
        const auto& card = data_[selected_];
        addChild(Dialog::create(getContentSize(),card.title,
            "费用 " + card.cost + "    " + card.target + "\n" + card.effect),100);
    }

public:
    CREATE_FUNC(Sample);
    bool init() override {
        if (!Scene::init()) return false;
        Skin s;
        auto* bg = DrawNode::create();
        addChild(bg);
        bg->drawSolidRect({0,0},{960,540},paint(0x192124));
        for (int i=0;i<16;++i) {
            const float x = 67.f*i;
            bg->drawTriangle({x-125,0},{x+10,128.f+(i*71)%90},{x+125,0},paint(0x273032));
        }
        for (int i=0; i<900; ++i) {
            float x = float(i*89%960), y = float(i*i*7%541);
            bg->drawSegment({x,y},{x+4+i%27,y+1},0.5f,paint(s.paper,0.06f));
        }
        // Winged rail insignia.
        for (float sign : {-1.f,1.f}) for (int i=0; i<3; ++i)
            bg->drawSegment({83+sign*14,492.f-i*6},{83+sign*(38-i*6),492.f-i*6},1.6f,paint(s.copper));
        bg->drawDot({83,486},16,paint(s.copper));
        bg->drawDot({83,486},13,paint(s.ink));
        for(float sign : {-1.f,1.f})
            bg->drawSegment({83+sign*7,478},{83+sign*2,494},1.4f,paint(s.copper));
        for(int i=0;i<3;++i)
            bg->drawSegment({76.f+i,481.f+5*i},{90.f-i,481.f+5*i},1,paint(s.copper));
        write(this,"列车工坊",29,{200,487},s.text,true);
        write(this,"组件样例",16,{320,485},s.copper);
        bg->drawSegment({385,486},{857,486},0.7f,paint(0x715f4b));
        auto* tooltip = Tooltip::create("点击卡牌可选中或取消。\n切换数值可预览不同状态。");
        addChild(tooltip,50);
        auto* help = GameButton::create({46,42},"?",[this,tooltip] {
            tooltip->hide();
            addChild(Dialog::create(getContentSize(),"操作提示",
                "点击卡牌可选中或取消。\n切换数值可预览不同状态。"),100);
        });
        help->setPosition(894,486);
        addChild(help);
        help->setHoverHandler([tooltip](bool in,Vec2 p) {
            if (in) tooltip->showAt(p); else tooltip->hide();
        });

        for (int i=0; i<2; ++i) {
            cards_[i] = CardWidget::create(data_[i],[this,i]{ selectCard(i); });
            cards_[i]->setArtwork(printArt(i==0));
            cards_[i]->setPosition(152.f+i*238,265);
            addChild(cards_[i]);
        }
        auto* panel = GamePanel::create({378,312});
        panel->setPosition(725,265);
        addChild(panel);
        write(panel,"状态预览",22,{83,266},s.text,true);
        badge_ = IconBadge::create("件","0","icons/sample_missing.png");
        badge_->setPosition(293,266);
        panel->addChild(badge_);
        bar_ = StatusBar::create(302,"列车耐久");
        bar_->setPosition(189,194);
        panel->addChild(bar_);
        updateValues();
        auto* cycle = GameButton::create({302,49},"切换数值",[this] { updateValues(); });
        cycle->setPosition(189,108);
        panel->addChild(cycle);
        details_ = GameButton::create({302,49},"查看卡牌",[this] { showDetails(); });
        details_->setPosition(189,47);
        details_->setEnabled(false);
        panel->addChild(details_);

        bg->drawSegment({46,58},{302,58},0.75f,paint(0x715f4b));
        bg->drawSegment({658,58},{914,58},0.75f,paint(0x715f4b));
        note_ = write(this,"选择一张卡牌，查看详情",17,{480,58},s.text);
        return true;
    }
};

class SampleApplication final : public cocos2d::Application {
    void initGLContextAttrs() override {
        GLContextAttrs attrs{8,8,8,8,24,8,0};
        GLView::setGLContextAttrs(attrs);
    }
    bool applicationDidFinishLaunching() override {
        auto* view = GLViewImpl::createWithRect("Rail UI Sample", cocos2d::Rect(0,0,960,540));
        if (!view) return false;
        auto* director = Director::getInstance();
        director->setOpenGLView(view);
        view->setDesignResolutionSize(960,540,ResolutionPolicy::SHOW_ALL);
        director->setDisplayStats(false);
        director->runWithScene(Sample::create());
        return true;
    }
    void applicationDidEnterBackground() override { Director::getInstance()->stopAnimation(); }
    void applicationWillEnterForeground() override { Director::getInstance()->startAnimation(); }
};
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SampleApplication app;
    return app.run();
}
