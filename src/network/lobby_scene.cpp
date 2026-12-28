#include "network/lobby_scene.h"
#include "app/battle_inspection.h"
#include "app/ui/train_stage.h"
#include "ui/UIEditBox/UIEditBox.h"

namespace net {
namespace {
using namespace cocos2d;
const Color3B cream{255, 234, 196}, mint{119, 223, 195}, amber{255, 181, 107};

class Lobby final : public railui::TrainStage {
public:
    bool build(const LobbyView& v, const LobbyClick& click) {
        if (!initCockpit()) return false;
        auto* shade = LayerGradient::create({11, 14, 17, 160}, {11, 14, 17, 0});
        shade->setContentSize({960, 146});
        shade->setPosition(0, 394);
        hud_->addChild(shade);
        title("末日列车", 102, 52, 35, cream);
        title("双人阻击战", 254, 53, 20, amber);
        if (v.connected && v.host) {
            const auto count = v.hostAddresses.size();
            const float x = count > 1 ? 434.f : 489.f;
            const float width = count > 1 ? 232.f : 330.f;
            title(count ? v.hostAddresses[v.addressIndex] : "未找到可推荐的局域网 IPv4",
                  x, 39, 21, cream, width);
            title(count ? "请将同一局域网的地址发给队友" : "可手动输入已知地址，同机用 127.0.0.1",
                  x, 69, 16, mint, width);
            button("刷新地址", 741, 54, 112, 'f', click, true);
            if (count > 1) {
                button("换地址 " + std::to_string(v.addressIndex+1) + "/" + std::to_string(count),
                       618, 54, 116, 'i', click, true);
            }
        } else if (v.connected) {
            title("房主地址   " + v.address, 592, 54, 19, cream, 368);
        }
        auto* panel = railui::GamePanel::create({912, 200}, skin_);
        panel->setPosition(480, 124);
        hud_->addChild(panel);

        if (v.connected) {
            crew(v, Role::Engineer, 168, click);
            crew(v, Role::Researcher, 462, click);
            divider(315);
            divider(610);
            const Player& host = v.host ? v.local : v.other;
            const Player& guest = v.host ? v.other : v.local;
            status(365, v.host ? "房主 · 我" : "房主", host, true);
            status(405, v.host ? "队友" : "队友 · 我", guest, v.full);
            button(v.local.ready ? "取消准备" : "准备", 700, 462, 130, 'r', click,
                   !v.busy && v.local.role != Role::Empty);
            if (v.host) {
                button("开始战斗", 845, 462, 130, 's', click,
                       !v.busy && v.full && host.ready && guest.ready);
            } else {
                title("房主开战", 845, 462, 17, cream);
            }
        } else {
            divider(327);
            title("担任房主", 188, 362, 21, amber);
            button("创建房间", 188, 415, 204, 'h', click, !v.busy);
            title("等待队友通过局域网加入", 188, 468, 16, cream);
            title("加入队友的房间", 612, 362, 21, amber);
            plaque(357, 392, 238, 46);
            address_ = ui::EditBox::create({226, 40}, std::string{});
            if (!address_) return false;
            address_->setPosition({476, 125});
            address_->setInputMode(ui::EditBox::InputMode::SINGLE_LINE);
            address_->setMaxLength(15);
            address_->setFont("Arial", 22);
            address_->setFontColor(cream);
            address_->setTextHorizontalAlignment(TextHAlignment::CENTER);
            address_->setText(v.address.empty() ? "127.0.0.1" : v.address.c_str());
            address_->setEnabled(!v.busy);
            hud_->addChild(address_);
            button("加入房间", 722, 415, 196, 'j', click, !v.busy);
            title("输入房主的 IPv4 地址。两人在同一台电脑上可用 127.0.0.1", 624, 468, 16, cream);
        }
        button(v.connected ? "离开房间" : v.busy ? "取消连接" : "主菜单", 870, 54, 128, 'x', click, true);
        if (!v.message.empty() || v.busy) {
            plaque(190, 265, 580, 42);
            title(v.message.empty() ? "正在连接…" : v.message, 480, 286, 18, amber, 552);
        }
        return true;
    }

private:
    ui::EditBox* address_ = nullptr;

    void title(const std::string& value, float x, float top, float size,
               Color3B color, float maxWidth = 0) {
        auto* label = Label::createWithSystemFont(value, skin_.font, size);
        label->setColor(color);
        label->setPosition(x, 540-top);
        label->enableShadow({0,0,0,210}, {1,-2});
        if (size >= 20) label->enableBold();
        if (maxWidth && label->getContentSize().width > maxWidth)
            label->setScale(maxWidth / label->getContentSize().width);
        hud_->addChild(label);
    }

    void divider(float x) {
        auto* line = DrawNode::create();
        line->drawSegment({x, 48}, {x, 200}, 1, Color4F(0.65f, 0.52f, 0.38f, 0.65f));
        hud_->addChild(line);
    }

    void button(const std::string& caption, float x, float top, float width, char key,
                const LobbyClick& click, bool enabled) {
        auto* b = railui::GameButton::create({width, 44}, caption, [key, click, input=address_] {
            click(key, key == 'j' && input ? input->getText() : "");
        }, skin_);
        b->setEnabled(enabled);
        b->setPosition(x, 540-top);
        hud_->addChild(b);
    }

    void crew(const LobbyView& v, Role role, float x, const LobbyClick& click) {
        const bool engineer = role == Role::Engineer;
        const bool mine = v.local.role == role;
        const bool taken = v.other.role == role;
        auto* art = Sprite::create(engineer ? "train/cockpit/engineer.png" :
                                            "train/cockpit/researcher.png");
        if (art) {
            art->setPosition(x-62, 157);
            art->setScale(84.f / art->getContentSize().width);
            hud_->addChild(art);
        }
        title(engineer ? "工程师" : "研究员", x+48, 369, 23, mine ? mint : cream);
        const char* skill = engineer ? "维修列车" : (app::researcherHasCatalyst() ? "毒素催化" : "施加中毒");
        title(skill, x+48, 405, 16, amber);
        button(mine ? "取消选择" : taken ? "队友已选" : "选择角色", x, 462, 192,
               mine ? '0' : engineer ? '1' : '2', click, !taken && !v.busy);
    }

    void status(float top, const std::string& seat, const Player& player, bool present) {
        title(seat, 680, top, 17, cream);
        title(player.role == Role::Engineer ? "工程师" :
              player.role == Role::Researcher ? "研究员" : "—", 780, top, 17, cream);
        title(!present ? "待加入" : player.ready ? "已准备" : "未准备",
              868, top, 17, player.ready ? mint : amber);
    }
};
}

cocos2d::Scene* createLobbyScene(const LobbyView& view, LobbyClick click) {
    auto* scene = new Lobby;
    if (!scene->build(view, click)) {
        scene->release();
        return nullptr;
    }
    scene->autorelease();
    return scene;
}
}
