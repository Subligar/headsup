#pragma once

#include "entity_state.h"
#include "pose.h"

#include <cstdint>
#include <optional>

namespace headsup
{
    // A spell that lands on everyone in a circle around its target, as Phoenix's spell list has it: the circle's radius
    // in tenths of a yalm and its validTargets bits.
    struct SpellArea
    {
        uint16_t spell = 0, radius = 0, targets = 0;
    };
    // nullopt for a spell with no area or none Phoenix has.
    std::optional<SpellArea> SpellAreaOf(uint16_t spell);
    // The area of the spell being cast while the game picks its target, from the target system's action (ITarget's
    // ActionTargetActive, ActionType, ActionId); nullopt for any other action, whose id may be a spell's too.
    std::optional<SpellArea> PickedSpellArea(bool active, uint8_t type, uint32_t id);

    // Whether the spell, aimed at center, lands on who standing at feet: within its radius as the server measures it,
    // and on its side (you and your party for a spell aimed at your side, living mobs no one else holds for an enemy's).
    bool InSpellReach(const SpellArea& area, const WorldPoint& center, const WorldPoint& feet, const EntityState& who);

    // How much a plate grows while a pick is open: in reach by at least a quarter, or as much as the game grew its
    // name if that is more. With no spell known (nullopt), a name the game grew is in reach.
    float ReachGrowth(float gameGrown, std::optional<bool> inSpellReach);
}
