#include "network/wire.h"
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(bool ok) {
    if (!ok) throw std::runtime_error("network wire check failed");
}

std::string replaceToken(std::string line, std::size_t index, const std::string& value) {
    std::vector<std::string> tokens;
    std::istringstream input(line);
    for (std::string token; input >> token;) tokens.push_back(std::move(token));
    if (tokens.size() <= index) throw std::runtime_error("missing wire token");
    tokens[index] = value;
    std::string out;
    for (const auto& token : tokens) {
        if (!out.empty()) out += ' ';
        out += token;
    }
    return out;
}
}

int main() {
    const app::Request play{1, 42, 7, app::Play{3, battle::Actor{battle::Kind::Enemy, 9}}};
    const auto request = net::decodeRequest(net::encode(play));
    check(request && request->card && request->card->target == play.card->target);
    check(request->card->instance == 3 && request->requestId == 42 && request->expectedVersion == 7);
    for (auto invalid : {"", "1 2 3 0 extra", "-1 2 3 0", "1 2 3 2", "1 2 3 1 5 1 9 1",
                         "1 18446744073709551616 0 0"})
        check(!net::decodeRequest(invalid));

    std::vector<std::string> lines;
    app::BattleHost game([&](app::Update u) { lines.push_back(net::encode(u)); });
    check(game.start(11, {{11, 2}, {31, 1}}, 2026) == battle::Error::None);
    check(lines.size() == 2 && lines[0] != lines[1]);
    for (const auto& line : lines) {
        auto update = net::decodeUpdate(line);
        check(update && update->reply.state && net::encode(*update) == line);
        const auto& view = *update->reply.state;
        check(view.player.actor.id == update->recipient && !view.hand.empty());
        check(view.roleId == (update->recipient == 11 ? 2u : 1u));
        for (const auto& event : update->reply.events)
            if (event.type == battle::EventType::Drew && event.card)
                check(event.target.id == update->recipient);
        check(!net::decodeUpdate(line.substr(0, line.rfind(' '))));
        check(!net::decodeUpdate(line + " 0"));
    }
    app::Update finalUpdate{1, 11, 4, {}};
    finalUpdate.reply.result = battle::Result{1, battle::Outcome::Victory, 12, 5, {{11, 10}, {31, 12}}};
    auto result = net::decodeUpdate(net::encode(finalUpdate));
    check(result && result->reply.result &&
          result->reply.result->healthByPlayer == finalUpdate.reply.result->healthByPlayer);
    check(!net::decodeUpdate("1 11 4 0 0 999999999 0 0"));
    app::Update catalystPreview{2, 11, 5, {}};
    battle::View view{};
    view.battleId = 2;
    view.version = 7;
    view.phase = battle::Phase::Player;
    view.player = {{battle::Kind::Player, 11}, 14, 0, 0};
    view.enemy = {{battle::Kind::Enemy, 9}, 20, 0, 4};
    view.hand.push_back(battle::CardView{
        battle::Card{5, 8}, 1, {},
        {battle::Effect{battle::EffectType::Detonate, battle::Recipient::SelectedEnemy, 8}}});
    catalystPreview.reply.state = view;
    const auto previewLine = net::encode(catalystPreview);
    const auto preview = net::decodeUpdate(previewLine);
    check(preview && preview->reply.state && net::encode(*preview) == previewLine);
    check(preview->reply.state->hand.size() == 1 &&
          preview->reply.state->hand.front().effects.size() == 1);
    const auto& effect = preview->reply.state->hand.front().effects.front();
    check(effect.type == battle::EffectType::Detonate &&
          effect.recipient == battle::Recipient::SelectedEnemy && effect.amount == 8);
    const auto detonate = std::to_string(static_cast<unsigned>(battle::EffectType::Detonate));
    check(replaceToken(previewLine, 32, detonate) == previewLine);
    check(!net::decodeUpdate(replaceToken(previewLine, 32,
        std::to_string(static_cast<unsigned>(battle::EffectType::Detonate) + 1))));

    app::Update rejected{2, 11, 5, {}};
    rejected.reply.error = battle::Error::ConditionNotMet;
    const auto rejectedLine = net::encode(rejected);
    const auto receipt = net::decodeUpdate(rejectedLine);
    check(receipt && receipt->reply.error == battle::Error::ConditionNotMet &&
          !receipt->reply.state && net::encode(*receipt) == rejectedLine);
    const auto conditionNotMet = std::to_string(static_cast<unsigned>(battle::Error::ConditionNotMet));
    check(replaceToken(rejectedLine, 3, conditionNotMet) == rejectedLine);
    check(!net::decodeUpdate(replaceToken(rejectedLine, 3,
        std::to_string(static_cast<unsigned>(battle::Error::ConditionNotMet) + 1))));
}
