#include "content/catalog.h"
#include <stdexcept>

namespace content {
namespace {
Catalog buildCatalog() {
    Catalog data;
    // IDs 1..5 match the original battle fixture. Order is not a preset.
    data.characters = {
        {Role::Engineer, {"工程师", 14, {6, 1, 1, 2, 3, 3, 4, 4, 4, 5}}},
        {Role::Researcher, {"研究员", 14, {7, 1, 8, 2, 3, 3, 4, 5, 5, 5}}}
    };
    auto add = [&](battle::Id id, const char* name, battle::Definition def) {
        if (!data.names.emplace(id, name).second)
            throw std::logic_error("Duplicate card ID");
        data.definitions.emplace(id, std::move(def));
    };
#include "cards.inc"
    for (const auto& entry : data.characters)
        for (auto id : entry.second.deck)
            if (!data.definitions.count(id))
                throw std::logic_error("Unknown starter card");
    return data;
}
} // namespace

const Catalog& catalog() {
    static const Catalog data = buildCatalog();
    return data;
}

battle::PlayerSetup Catalog::starter(Role role, battle::Id playerId) const {
    if (!playerId) throw std::invalid_argument("Player ID must be nonzero");
    const auto& c = characters.at(role);
    return {{{battle::Kind::Player, playerId}, c.health}, c.deck, std::nullopt};
}
} // namespace content
