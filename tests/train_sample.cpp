#include "app/ui/train_stage.h"

namespace {
using namespace cocos2d;
using namespace railui;

// Fixed display copy only. No commands or gameplay state.
struct Example {
    CardData card;
    const char* detail;
};
const Example examples[] = {
    {{"射击","1","敌人","5 伤害","train/cards/01-shot.png"},"对选中的敌人造成 5 点伤害。"},
    {{"重炮","2","敌人","12 伤害","train/cards/02-cannon.png"},"对选中的敌人造成 12 点伤害。"},
    {{"防御","1","自己","+5 盾","train/cards/03-guard.png"},"自己获得 5 点护盾。"},
    {{"加固车厢","1","列车","+6 盾","train/cards/04-brace.png"},"列车获得 6 点护盾。"},
    {{"毒气弹","1","敌人","4 层毒","train/cards/05-gas.png"},"给选中的敌人施加 4 层中毒。"},
    {{"掩护射击","2","","列车获得 6 护盾\n敌人受到 6 伤害","train/cards/06-cover.png"},
        "列车获得 6 点护盾。\n随后对选中的敌人造成 6 点伤害。"},
    {{"腐蚀弹","2","","敌人受到6点伤害再附加3层中毒","train/cards/07-corrosion.png"},
        "对选中的敌人造成 6 点伤害。\n随后对该敌人施加 3 层中毒。"}
};

class TrainScene final : public TrainStage {
    Node* hand_ = nullptr;
    Tooltip* tip_ = nullptr;
    bool alternate_ = false;

    void status(const char* name, const char* value, float top) {
        plaque(14,top,230,33);
        text(name,45,top+16,15);
        text(value,101,top+16,15);
        auto* fill = DrawNode::create();
        addChild(fill);
        fill->setPosition(132,540-top-22);
        for (int i=0;i<5;++i) {
            const float x = i*19.f;
            Vec2 bar[] = {{x,0},{x+16,0},{x+19,11},{x+3,11}};
            fill->drawSolidPoly(bar,4,Color4F(0.46f,0.84f,0.76f,1));
        }
    }

    void showHand() {
        hand_->removeAllChildren();
        const int groups[][4] = {{0,2,3,4},{1,5,6,0}};
        int slot = 0;
        for (int index : groups[alternate_ ? 1 : 0]) {
            const auto& entry = examples[index];
            auto* card = CardWidget::create(entry.card,[this,index] {
                const auto& item = examples[index];
                addChild(Dialog::create(getContentSize(),item.card.title+"   ·   "+item.card.cost+" 能量",
                                        item.detail,{},skin_),100);
            },skin_);
            card->setPosition(280.5f+133*slot++,99.5f);
            hand_->addChild(card);
        }
    }

public:
    CREATE_FUNC(TrainScene);
    bool init() override {
        if (!TrainStage::init()) return false;
        status("列车","12 / 12",12);
        status("玩家","14 / 14",50);
        plaque(438,12,98,34);
        text("第 1 回合",487,29,16);
        plaque(791,104,131,34,true);
        text("攻击列车    10",856,121,16);
        plaque(781,142,126,22,true);
        text("28 / 28",844,153,14);
        text("3 / 3",103,463,31);

        hand_ = Node::create();
        addChild(hand_);
        showHand();
        tip_ = Tooltip::create("仅切换两组示例牌\n点击卡牌查看完整效果");
        addChild(tip_,50);
        auto* next = GameButton::create({200,54},"结束回合",[this] {
            tip_->hide();
            alternate_ = !alternate_;
            showHand();
        },skin_);
        next->setPosition(851,82);
        next->setHoverHandler([this](bool in,Vec2) {
            // Above the hand, clear of the raised card and button at every cursor position.
            if (in) tip_->showAt(convertToWorldSpace({951,198}));
            else tip_->hide();
        });
        addChild(next);
        return true;
    }
};

class TrainApplication final : public Application {
public:
    explicit TrainApplication(bool large) : large_(large) {}
private:
    bool large_;
    void initGLContextAttrs() override {
        GLContextAttrs attrs{8,8,8,8,24,8,0};
        GLView::setGLContextAttrs(attrs);
    }
    bool applicationDidFinishLaunching() override {
        auto* view = GLViewImpl::createWithRect("Train Art Sample",
            large_ ? Rect(0,0,1200,720) : Rect(0,0,960,540));
        auto* director = Director::getInstance();
        director->setOpenGLView(view);
        view->setDesignResolutionSize(960,540,ResolutionPolicy::SHOW_ALL);
        director->setDisplayStats(false);
        director->runWithScene(TrainScene::create());
        return true;
    }
    void applicationDidEnterBackground() override { Director::getInstance()->stopAnimation(); }
    void applicationWillEnterForeground() override { Director::getInstance()->startAnimation(); }
};
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
    TrainApplication app(std::wstring(args) == L"--large");
    return app.run();
}
