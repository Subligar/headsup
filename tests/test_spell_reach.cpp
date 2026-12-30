#include "spell_reach.h"
#include "test.h"

#include <cmath>

using namespace headsup;

namespace
{
    // Phoenix's spell_list: Cure (1) has no area; Curaga (7), Diaga (33) and Protectra (125) reach 10 yalms (100
    // tenths) around their target, Curaga's valid targets are self and party (3), Diaga's an enemy (4), Protectra's
    // self (1).
    constexpr uint16_t kCure = 1, kCuraga = 7, kDiaga = 33, kProtectra = 125;

    EntityState PartyMember()
    {
        EntityState s;
        s.kind      = EntityKind::Player;
        s.alive     = true;
        s.playerRow = PlayerRow::PartyMember;
        return s;
    }

    EntityState Stranger()
    {
        EntityState s = PartyMember();
        s.playerRow   = PlayerRow::Player;
        return s;
    }

    EntityState You()
    {
        EntityState s = PartyMember();
        s.self        = true;
        return s;
    }

    EntityState Mob(ClaimState claim = ClaimState::Unclaimed)
    {
        EntityState s;
        s.kind  = EntityKind::Mob;
        s.alive = true;
        s.claim = claim;
        return s;
    }

    const WorldPoint kTarget{100.0f, 5.0f, -40.0f};
    // 6 and 8 yalms across: 10 yalms off, the edge of a 10-yalm reach.
    const WorldPoint kAtEdge{106.0f, 5.0f, -32.0f};
    const WorldPoint kClose{101.0f, 5.0f, -40.0f};

    bool Reaches(uint16_t spell, const WorldPoint& feet, const EntityState& who)
    {
        const std::optional<SpellArea> area = SpellAreaOf(spell);
        return area && InSpellReach(*area, kTarget, feet, who);
    }
}

TEST(an_area_spell_has_phoenixs_radius_and_valid_targets)
{
    const std::optional<SpellArea> curaga = SpellAreaOf(kCuraga);
    CHECK(curaga.has_value());
    CHECK_EQ(curaga->radius, 100);
    CHECK_EQ(curaga->targets, 3);
    CHECK_EQ(SpellAreaOf(kDiaga)->targets, 4);
    CHECK(!SpellAreaOf(kCure).has_value());
    CHECK(!SpellAreaOf(0).has_value());
}

TEST(the_target_systems_action_is_a_spell_only_while_a_magic_pick_is_open)
{
    // ITarget's action as the test client held it during each pick (2026-11-30): Curaga on yourself is 0x42, Diaga on
    // a rabbit 0x47, Raise 0x48; Burning Blade and Circle Blade are weapon skills 33 and 38 (0x27), Provoke 547 (0x17).
    CHECK_EQ(PickedSpellArea(true, 0x42, kCuraga)->spell, kCuraga);
    CHECK_EQ(PickedSpellArea(true, 0x47, kDiaga)->spell, kDiaga);
    CHECK(!PickedSpellArea(true, 0x27, kDiaga).has_value());
    CHECK(!PickedSpellArea(true, 0x17, 547).has_value());
    CHECK(!PickedSpellArea(false, 0x42, kCuraga).has_value());
    CHECK(!PickedSpellArea(true, 0x42, kCure).has_value());
}

TEST(a_spell_reaches_its_radius_from_the_target_straight_through_height_too)
{
    CHECK(Reaches(kCuraga, kAtEdge, PartyMember()));
    CHECK(Reaches(kCuraga, kClose, PartyMember()));
    // The server measures from the target's feet in three dimensions: a tenth of a yalm up is past the edge.
    WorldPoint above = kAtEdge;
    above.y += 0.1f;
    CHECK(!Reaches(kCuraga, above, PartyMember()));
}

TEST(a_party_spell_reaches_you_and_your_party_and_not_others)
{
    CHECK(Reaches(kCuraga, kClose, You()));
    CHECK(!Reaches(kCuraga, kClose, Stranger()));
    CHECK(!Reaches(kCuraga, kClose, Mob()));
    // Protectra can only be aimed at you, and it lands on your party around you.
    CHECK(Reaches(kProtectra, kClose, PartyMember()));
}

TEST(an_enemy_spell_reaches_living_mobs_nobody_else_holds)
{
    CHECK(Reaches(kDiaga, kClose, Mob()));
    CHECK(Reaches(kDiaga, kClose, Mob(ClaimState::Yours)));
    CHECK(!Reaches(kDiaga, kClose, Mob(ClaimState::Others)));
    EntityState dead = Mob();
    dead.alive       = false;
    CHECK(!Reaches(kDiaga, kClose, dead));
    CHECK(!Reaches(kDiaga, kClose, PartyMember()));
    CHECK(!Reaches(kDiaga, kClose, You()));
}

TEST(a_name_in_reach_grows_by_show_spell_reach_alone)
{
    CHECK_EQ(ReachGrowth(1.5f, 1.0f, true), 1.5f);
    CHECK_EQ(ReachGrowth(1.5f, 80.0f / 30.0f, true), 1.5f);
    CHECK_EQ(ReachGrowth(1.5f, 80.0f / 30.0f, false), 1.0f);
    CHECK_EQ(ReachGrowth(1.5f, 1.0f, false), 1.0f);
}

TEST(a_picked_enemy_grows_by_show_spell_reach_while_the_game_shows_it_in_range)
{
    CHECK_EQ(CandidateGrowth(1.5f, Mob(), true), 1.5f);
    CHECK_EQ(CandidateGrowth(1.5f, Mob(), false), 1.0f);
}

TEST(a_picked_ally_or_pet_in_range_keeps_its_size)
{
    CHECK_EQ(CandidateGrowth(1.5f, PartyMember(), true), 1.0f);
    CHECK_EQ(CandidateGrowth(1.5f, You(), true), 1.0f);
    EntityState pet = Mob();
    pet.pet         = true;
    CHECK_EQ(CandidateGrowth(1.5f, pet, true), 1.0f);
}

TEST(with_no_spell_known_a_name_the_game_grew_is_in_reach)
{
    CHECK_EQ(ReachGrowth(1.5f, 80.0f / 30.0f, std::nullopt), 1.5f);
    CHECK_EQ(ReachGrowth(1.5f, 80.0f / 78.0f, std::nullopt), 1.5f);
    CHECK_EQ(ReachGrowth(1.5f, 1.0f, std::nullopt), 1.0f);
}
