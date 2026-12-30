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

    // How much a plate grows while a pick is open: by scale in reach, else not at all. With no spell known (nullopt), a
    // name the game grew is in reach.
    float ReachGrowth(float scale, float gameGrown, std::optional<bool> inSpellReach);
    // How much the candidate of a pick grows: by scale when it is an enemy the game's arrow shows in range.
    float CandidateGrowth(float scale, const EntityState& candidate, bool inRange);
}
