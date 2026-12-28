#include "wire.h"
#include <charconv>
#include <string_view>
#include <type_traits>

namespace net {
namespace {
// Both directions share the field order. Each number is a decimal token,
// independent of compiler padding, byte order and stream locale.
class Wire {
    bool reading = false;
    std::string_view input;
    std::string output;
    struct Invalid {};

    template<class T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
    void field(T& value) {
        if (!reading) {
            if (!output.empty()) output += ' ';
            output += std::to_string(value);
            return;
        }
        if (input.empty()) throw Invalid{};
        const auto end = input.data() + input.size();
        const auto parsed = std::from_chars(input.data(), end, value);
        if (parsed.ec != std::errc{}) throw Invalid{};
        if (parsed.ptr == end) input = {};
        else {
            if (*parsed.ptr != ' ' || parsed.ptr + 1 == end) throw Invalid{};
            input.remove_prefix(parsed.ptr - input.data() + 1);
        }
    }

    void field(bool& value) {
        unsigned flag = value;
        field(flag);
        if (flag > 1) throw Invalid{};
        value = flag != 0;
    }

    template<class T>
    void enumeration(T& value, T last) {
        unsigned index = static_cast<unsigned>(value);
        field(index);
        if (index > static_cast<unsigned>(last)) throw Invalid{};
        value = static_cast<T>(index);
    }

    template<class T>
    void field(std::optional<T>& value) {
        bool present = value.has_value();
        field(present);
        if (present) {
            if (reading) value.emplace();
            field(*value);
        }
    }

    template<class T>
    void field(std::vector<T>& items) {
        auto count = items.size();
        field(count);
        if (reading) {
            if (count > input.size()) throw Invalid{};
            for (std::size_t i = 0; i < count; ++i) {
                items.emplace_back();
                field(items.back());
            }
        } else {
            for (auto& item : items) field(item);
        }
    }

    template<class... T>
    void fields(T&... values) { (field(values), ...); }

    void field(battle::Actor& a) {
        enumeration(a.kind, battle::Kind::Enemy);
        field(a.id);
    }
    void field(app::Play& p) { fields(p.instance, p.target); }
    void field(app::Request& r) { fields(r.battleId, r.requestId, r.expectedVersion, r.card); }
    void field(battle::Unit& u) { fields(u.actor, u.health, u.shield, u.poison); }
    void field(battle::Card& c) { fields(c.definition, c.instance); }
    void field(battle::Effect& e) {
        enumeration(e.type, battle::EffectType::Detonate);
        enumeration(e.recipient, battle::Recipient::Train);
        field(e.amount);
    }
    void field(battle::CardView& c) { fields(c.card, c.cost, c.choices, c.effects); }
    void field(battle::Intent& i) { fields(i.target, i.damage); }
    void field(battle::PublicPlayer& p) {
        fields(p.unit, p.roleId, p.energy, p.ended, p.handCount);
    }
    void field(battle::View& v) {
        fields(v.battleId, v.version, v.round);
        enumeration(v.phase, battle::Phase::Finished);
        fields(v.player, v.train, v.enemy, v.energy, v.ended, v.hand, v.drawCount,
               v.discardCount, v.intent, v.roleId, v.relicIds, v.parts,
               v.pendingTrainShield, v.maxTrainDurability, v.players);
    }
    void field(battle::Event& e) {
        field(e.sequence);
        enumeration(e.type, battle::EventType::PendingTrainShield);
        fields(e.source, e.target, e.before, e.after, e.card, e.relicId);
    }
    void field(battle::Result& r) {
        field(r.battleId);
        enumeration(r.outcome, battle::Outcome::TrainLost);
        auto count = r.healthByPlayer.size();
        fields(r.playerHealth, r.durability, count);
        if (count > 2) throw Invalid{};
        if (reading) {
            for (std::size_t i = 0; i < count; ++i) {
                battle::Id id{};
                int health{};
                fields(id, health);
                if (!r.healthByPlayer.emplace(id, health).second) throw Invalid{};
            }
        } else {
            for (auto& pair : r.healthByPlayer) {
                auto id = pair.first;
                fields(id, pair.second);
            }
        }
    }
    void field(app::Update& u) {
        fields(u.battleId, u.recipient, u.requestId);
        enumeration(u.reply.error, battle::Error::ConditionNotMet);
        fields(u.reply.state, u.reply.events, u.reply.result, u.reselect);
    }

public:
    template<class T>
    std::string write(T value) {
        field(value);
        return std::move(output);
    }

    template<class T>
    std::optional<T> read(std::string_view line) {
        reading = true;
        input = line;
        T value{};
        try {
            field(value);
        } catch (Invalid&) {
            return std::nullopt;
        }
        if (!input.empty()) return std::nullopt;
        return value;
    }
};
}

std::string encode(const app::Request& r) { return Wire{}.write(r); }
std::string encode(const app::Update& u) { return Wire{}.write(u); }
std::optional<app::Request> decodeRequest(const std::string& line) {
    return Wire{}.read<app::Request>(line);
}
std::optional<app::Update> decodeUpdate(const std::string& line) {
    return Wire{}.read<app::Update>(line);
}
}
