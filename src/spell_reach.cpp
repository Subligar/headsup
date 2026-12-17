#include "spell_reach.h"

#include <algorithm>
#include <iterator>

namespace headsup
{
    namespace
    {
        constexpr SpellArea kSpellAreas[] = {
#include "generated/spell_areas.inc"
        };
        // validTargets' bits (Phoenix's TARGETTYPE). A spell aimed at your side lands on your party around the target.
        constexpr uint16_t kTargetSelf = 0x01, kTargetParty = 0x02, kTargetEnemy = 0x04, kTargetAlliance = 0x08;
        constexpr uint16_t kYourSide     = kTargetSelf | kTargetParty | kTargetAlliance;
        constexpr float kTenthsPerYalm   = 10.0f;
        // The high half of a pick's action type: 4 for every spell, 2 for a weapon skill, 1 for an ability.
        constexpr uint8_t kMagicKind = 0x40, kKindMask = 0xF0;
    }

    std::optional<SpellArea> SpellAreaOf(uint16_t spell)
    {
        const auto* it = std::ranges::lower_bound(kSpellAreas, spell, {}, &SpellArea::spell);
        if (it == std::end(kSpellAreas) || it->spell != spell) return std::nullopt;
        return *it;
    }

    std::optional<SpellArea> PickedSpellArea(bool active, uint8_t type, uint32_t id)
    {
        if (!active || (type & kKindMask) != kMagicKind || id > UINT16_MAX) return std::nullopt;
        return SpellAreaOf(static_cast<uint16_t>(id));
    }

    bool InSpellReach(const SpellArea& area, const WorldPoint& center, const WorldPoint& feet, const EntityState& who)
    {
        const bool yourSide = who.self || (who.kind == EntityKind::Player && who.playerRow == PlayerRow::PartyMember);
        const bool enemy    = who.kind == EntityKind::Mob && who.alive && who.claim != ClaimState::Others;
        const bool lands    = ((area.targets & kYourSide) != 0 && yourSide) || ((area.targets & kTargetEnemy) != 0 && enemy);
        return lands && Distance(center, feet) <= static_cast<float>(area.radius) / kTenthsPerYalm;
    }

    float ReachGrowth(float scale, float gameGrown, std::optional<bool> inSpellReach)
    {
        return inSpellReach.value_or(gameGrown > 1.0f) ? scale : 1.0f;
    }

    float CandidateGrowth(float scale, const EntityState& candidate, bool inRange)
    {
        return inRange && PlateKindOf(candidate) == PlateKind::Mobs ? scale : 1.0f;
    }
}
