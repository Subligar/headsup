#include "exp.h"
#include "test.h"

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
