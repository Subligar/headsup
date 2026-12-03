#include "exp.h"
#include "test.h"

#include <cmath>
#include <cstring>
#include <vector>

using namespace headsup;

// Expected values from live's tables: modules/era/lua/globals/toau_experience_points.lua puts its chain windows over
// scripts/globals/experience_points.lua's, by the mob's level with its level mod:
//   to 29: start 160, windows 150 120 90 60 30;  to 39: start 200, windows 200 170 130 80 40;
//   to 9:  start 80,  windows 80 60 40 30 15;    to 59 and above: start 300, windows 300 240 180 120 60.
// After "chain #N" the window is windows[min(N + 1, 5)], counted from 1 as Lua does; chain 0 (a plain gain) is start.

namespace
{
    // GP_SERV_COMMAND_BATTLE_MESSAGE2 (0x02D): the EXP at 0x10, the chain's number at 0x14, the message at 0x18.
    std::vector<uint8_t> Gain(uint32_t points, uint32_t chain, uint16_t message, size_t size = 0x1C)
    {
        std::vector<uint8_t> p(size);
        const auto put = [&](size_t at, const void* v, size_t n) {
            if (at + n <= p.size()) std::memcpy(p.data() + at, v, n);
        };
        put(0x10, &points, sizeof(points));
        put(0x14, &chain, sizeof(chain));
        put(0x18, &message, sizeof(message));
        return p;
    }

    std::optional<ExpGain> Parse(const std::vector<uint8_t>& p) { return ParseExpGain(p.data(), static_cast<uint32_t>(p.size())); }

    constexpr uint16_t kLevelUp = 9;
    constexpr MobExpLevel Level(int level) { return MobExpLevel{level, level}; }
    constexpr int kYou = 30; // alone, so the party's highest level
}

TEST(an_exp_gain_says_its_points_and_chain)
{
    CHECK((Parse(Gain(120, 3, kExpChainMessage)) == ExpGain{120, 3, true}));
    CHECK((Parse(Gain(120, 0, kExpGainedMessage)) == ExpGain{120, 0, false}));
    CHECK((Parse(Gain(80, 2, kLimitChainMessage)) == ExpGain{80, 2, true}));
    CHECK((Parse(Gain(80, 0, kLimitGainedMessage)) == ExpGain{80, 0, false}));
}

TEST(a_level_up_or_a_short_packet_is_no_exp_gain)
{
    CHECK(!Parse(Gain(31, 0, kLevelUp)));
    CHECK(!Parse(Gain(120, 3, kExpChainMessage, 0x19)));
    CHECK(!ParseExpGain(nullptr, 0x1C));
}

TEST(a_chain_window_is_its_brackets_start_then_one_window_a_step)
{
    CHECK_EQ(ChainWindow(33, 0), 200);
    CHECK_EQ(ChainWindow(33, 1), 170);
    CHECK_EQ(ChainWindow(33, 2), 130);
    CHECK_EQ(ChainWindow(33, 3), 80);
    CHECK_EQ(ChainWindow(33, 4), 40);
    CHECK_EQ(ChainWindow(33, 7), 40);
    CHECK_EQ(ChainWindow(75, 1), 240);
    // The "to 29" row's start and first window differ.
    CHECK_EQ(ChainWindow(25, 0), 160);
    CHECK_EQ(ChainWindow(25, 1), 120);
    CHECK_EQ(ChainWindow(0, 1), 60);
}

TEST(the_party_in_range_is_under_100_yalms_with_members_out_of_view_counted)
{
    const ExpMember members[] = {{30, 10.0f}, {32, 99.9f}, {35, 100.0f}, {28, std::nullopt}};
    const ExpParty party = PartyInRange(members);
    CHECK_EQ(party.members, 3);
    CHECK_EQ(party.highestLevel, 32);
}

TEST(a_plain_gain_from_an_even_match_starts_chain_0)
{
    // BaseExp(30, 30) is 100, an Even Match; level 30 is the "to 39" row, start 200.
    ChainTracker chain;
    chain.Gained(0, ExpGain{100, 0, false}, Level(30), kYou);
    CHECK((chain.Now(0) == ChainNow{0, 200, false}));
    CHECK((chain.Now(199.2) == ChainNow{0, 1, false}));
    CHECK(!chain.Now(200));
}

TEST(a_chained_gain_takes_the_next_window)
{
    ChainTracker chain;
    chain.Gained(0, ExpGain{100, 0, false}, Level(30), kYou);
    chain.Gained(100, ExpGain{180, 1, true}, Level(33), kYou);
    CHECK((chain.Now(100) == ChainNow{1, 170, false}));
}

TEST(a_plain_gain_from_a_weak_mob_leaves_a_live_chain_alone)
{
    // Chain #2 on level 33 is 130 s; BaseExp(30, 29) is 72, a Decent Challenge, which the server never chains.
    ChainTracker chain;
    chain.Gained(0, ExpGain{200, 2, true}, Level(33), kYou);
    chain.Gained(50, ExpGain{72, 0, false}, Level(29), kYou);
    CHECK((chain.Now(60) == ChainNow{2, 70, false}));
}

TEST(a_plain_gain_from_a_weak_or_unknown_mob_starts_no_chain)
{
    ChainTracker chain;
    chain.Gained(0, ExpGain{72, 0, false}, Level(29), kYou);
    CHECK(!chain.Now(0));
    chain.Gained(0, ExpGain{300, 0, false}, MobExpLevel{}, kYou);
    CHECK(!chain.Now(0));
    // A range's low end is judged: BaseExp(30, 28) is 50.
    chain.Gained(0, ExpGain{100, 0, false}, MobExpLevel{28, 32}, kYou);
    CHECK(!chain.Now(0));
}

TEST(a_chain_from_a_mob_of_unknown_level_is_rough)
{
    // No level reads the first row's second window, 60; levels 28 to 32 read the "to 29" row's, 120.
    ChainTracker chain;
    chain.Gained(0, ExpGain{120, 1, true}, MobExpLevel{}, kYou);
    CHECK((chain.Now(0) == ChainNow{1, 60, true}));
    chain.Gained(0, ExpGain{120, 1, true}, MobExpLevel{28, 32}, kYou);
    CHECK((chain.Now(0) == ChainNow{1, 120, true}));
}

TEST(a_zone_change_ends_the_chain)
{
    ChainTracker chain;
    chain.Gained(0, ExpGain{180, 1, true}, Level(33), kYou);
    chain.Reset();
    CHECK(!chain.Now(0));
}

TEST(the_first_strong_kill_after_login_takes_the_first_window)
{
    // The server starts a character's chain as live with number 0, so that kill says the plain message but reads
    // windows[1] (Lua's count): 150 for the "to 29" row, not its start, 160. A weak kill (level 1) changes nothing.
    ChainTracker chain;
    chain.LoggedOut();
    chain.Gained(0, ExpGain{1, 0, false}, Level(1), 25);
    CHECK(!chain.Now(0));
    chain.Gained(0, ExpGain{100, 0, false}, Level(25), 25);
    CHECK((chain.Now(0) == ChainNow{0, 150, false}));
    // Once past it, a chain starts at start again.
    chain.Gained(1000, ExpGain{100, 0, false}, Level(25), 25);
    CHECK((chain.Now(1000) == ChainNow{0, 160, false}));
    // A zone change keeps it for the next kill.
    chain.LoggedOut();
    chain.Reset();
    chain.Gained(2000, ExpGain{100, 0, false}, Level(25), 25);
    CHECK((chain.Now(2000) == ChainNow{0, 150, false}));
}

// Phoenix's xi.experiencePoints.calculate, with live's tables and the base table its map server loads (BaseExp):
//   TNL: level 28 needs 5,600, level 30 5,800. Caps: 200 to level 50, 250 to 60, 300 above. Shares by members in
//   range: 1.00 0.60 0.45 0.40 0.37 0.35, with Signet 1.00 0.75 0.55 0.45 0.39 0.35, past six 1.8 / members.
//   Multipliers after "chain #N": chain N + 1's of 1.0 1.2 1.25 1.3 1.4 1.5.
namespace
{
    ExpInputs Solo(int level, int mobLevel)
    {
        ExpInputs in;
        in.level = in.ownLevel = in.highestLevel = level;
        in.mobLevel = mobLevel;
        return in;
    }

    // You 28 with two others, the highest 30, Signet on, a level 34 mob.
    ExpInputs ThreeWithSignet()
    {
        ExpInputs in = Solo(28, 34);
        in.highestLevel = 30;
        in.members      = 3;
        in.signet       = true;
        return in;
    }

    bool Near(double a, double b) { return std::fabs(a - b) < 0.005; }
}

TEST(a_solo_kill_is_its_base_exp)
{
    // BaseExp(30, 32) is 140; alone the TNL ratio and the share are 1; under the cap of 200.
    ExpInputs in = Solo(30, 32);
    in.signet    = true;
    CHECK_EQ(ExpFor(in).exp, 140u);
}

TEST(a_lower_member_is_graded_by_the_exp_each_level_needs_and_shares_it)
{
    // BaseExp(30, 34) is 200. 30 is not above 50 nor above 28 + 7, so 200 x 5,600 / 5,800 = 193.103; x 0.55 = 106.207.
    const ExpSteps steps = ExpFor(ThreeWithSignet());
    CHECK(Near(steps.base, 200.0) && Near(steps.graded, 193.10) && Near(steps.shared, 106.21) && Near(steps.capped, 106.21));
    CHECK_EQ(steps.exp, 106u);
    // On chain 2 the kill is chain 3's: BaseExp(30, 34) of 200 is Very Tough, so x 1.3 = 138.069.
    ExpInputs chained = ThreeWithSignet();
    chained.chain     = 2;
    CHECK(Near(ExpFor(chained).chained, 138.07));
    CHECK_EQ(ExpFor(chained).exp, 138u);
}

TEST(the_cap_comes_before_the_chain)
{
    // BaseExp(75, 82) is 360, cut to the cap of 300; chain 4's next is 1.5: 450, and no more past chain 5.
    ExpInputs in = Solo(75, 82);
    CHECK_EQ(ExpFor(in).exp, 300u);
    in.chain = 4;
    CHECK_EQ(ExpFor(in).exp, 450u);
    in.chain = 9;
    CHECK_EQ(ExpFor(in).exp, 450u);
}

TEST(a_mobs_own_bonus_counts_under_the_cap)
{
    // BaseExp(75, 77) is 160; x 1.06 = 169.6.
    ExpInputs in = Solo(75, 77);
    in.mobBonus  = 6;
    CHECK_EQ(ExpFor(in).exp, 169u);
}

TEST(above_level_50_the_level_ratio_grades_and_a_full_party_shares_a_third)
{
    // BaseExp(75, 80) is 280; 75 is above 50, so 280 x 60 / 75 = 224; x 0.35 = 78.4, under level 60's cap of 250.
    ExpInputs in    = Solo(60, 80);
    in.highestLevel = 75;
    in.members      = 6;
    CHECK_EQ(ExpFor(in).exp, 78u);
    // An alliance of 12 at 75 on a level 82: 360 x 1.8 / 12 = 54.
    ExpInputs alliance = Solo(75, 82);
    alliance.members   = 12;
    CHECK_EQ(ExpFor(alliance).exp, 54u);
}

TEST(a_mob_too_weak_to_chain_takes_no_multiplier_and_a_too_weak_one_gives_nothing)
{
    // BaseExp(30, 28) is 50, a Decent Challenge.
    ExpInputs in = Solo(30, 28);
    in.chain     = 3;
    CHECK_EQ(ExpFor(in).exp, 50u);
    CHECK_EQ(ExpFor(Solo(75, 32)).exp, 0u);
}

TEST(your_bonuses_are_added_floored_as_lua_floors)
{
    // 140 + floor(140 x 30 / 100) = 182; a Bust's -6: 140 + floor(-8.4) = 131.
    ExpInputs in      = Solo(30, 32);
    in.bonus.percent  = 30;
    CHECK_EQ(ExpFor(in).exp, 182u);
    in.bonus.percent  = -6;
    CHECK_EQ(ExpFor(in).exp, 131u);
}

TEST(a_mob_that_gives_no_exp_never_gives_less_than_none)
{
    ExpInputs in = Solo(30, 32);
    in.mobBonus  = -100;
    CHECK_EQ(ExpFor(in).exp, 0u);
    in.mobBonus = -101;
    CHECK_EQ(ExpFor(in).exp, 0u);
}

TEST(a_level_capped_zone_grades_a_kill_again_at_your_own_level)
{
    // You 75 held to 30, alone, a level 32 mob: the held grade is 140, your own BaseExp(75, 32) is 0, and half of 140
    // is more than 0, so the base is halved: 70.
    ExpInputs held = Solo(30, 32);
    held.ownLevel  = 75;
    held.cappedZone = true;
    CHECK_EQ(ExpFor(held).exp, 70u);
    // You 33 held to 30: your own BaseExp(33, 32) is 72, at least 70, so the kill is graded at 33.
    held.ownLevel = 33;
    CHECK_EQ(ExpFor(held).exp, 72u);
    held.cappedZone = false;
    CHECK_EQ(ExpFor(held).exp, 140u);
}

TEST(the_capped_zones_are_promyvion_and_its_neighbours)
{
    for (uint16_t zone : {9, 16, 18, 20, 22, 27, 28, 29, 30})
        CHECK(LevelCappedZone(zone));
    CHECK(!LevelCappedZone(17)); // Spire of Holla
    CHECK(!LevelCappedZone(54)); // Arrapago Reef
}

TEST(exp_gear_adds_its_percent)
{
    const uint16_t worn[] = {27727, 0, 12345};
    CHECK_EQ(GearExpPercent(worn), 1);
    const uint16_t none[] = {0, 12345};
    CHECK_EQ(GearExpPercent(none), 0);
}

TEST(a_bonus_headsup_cannot_size_makes_the_figure_rough)
{
    const auto with = [](uint16_t status) {
        StatusList list;
        list.Add(status);
        return list;
    };
    CHECK(UnsizedBonus(with(kDedicationEffect), 30, 30));
    CHECK(UnsizedBonus(with(kCorsairsRollEffect), 30, 30));
    CHECK(UnsizedBonus(with(kBustEffect), 30, 30));
    // Level Sync takes a share off past 10 levels under your own.
    CHECK(UnsizedBonus(with(kLevelSyncEffect), 30, 41));
    CHECK(!UnsizedBonus(with(kLevelSyncEffect), 30, 40));
    constexpr uint16_t kSanction = 256, kSignet = 253; // Phoenix gives Sanction no bonus
    CHECK(!UnsizedBonus(with(kSanction), 30, 30));
    CHECK(!UnsizedBonus(with(kSignet), 30, 30));
}

TEST(the_figure_reads_exact_rough_or_as_a_range)
{
    ExpEstimate e;
    e.low.exp = e.high.exp = 180;
    CHECK_EQ(KillExpText(e), "180 EXP");
    e.in.bonus.unsized = true;
    CHECK_EQ(KillExpText(e), "~180 EXP");
    e.low.exp = 95, e.high.exp = 140;
    CHECK_EQ(KillExpText(e), "~95-140 EXP");
    e.in.bonus.unsized = false;
    CHECK_EQ(KillExpText(e), "95-140 EXP");
    e.low.exp = e.high.exp = 0;
    CHECK_EQ(KillExpText(e), "0 EXP");
}
