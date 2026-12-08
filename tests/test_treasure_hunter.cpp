#include "action_bits.h"
#include "action_packet.h"
#include "test.h"
#include "treasure_hunter.h"

#include <cstdint>
#include <optional>

using namespace headsup;
using test::ActionPacket;

// Phoenix's rules these follow:
//   xi.combat.treasureHunter.getDropRate (scripts/combat/basic/treasure_hunter.lua): 100% and 0% stay; any other rate
//   rolls as its bracket's column of the mob's Treasure Hunter row, 0 to 14, in per ten thousand.
//   Traits (sql/traits.sql): Treasure Hunter at THF 15 and Treasure Hunter II at THF 45, +1 each, a subjob's too.
//   Gear (sql/item_mods.sql, mod 303): Thief's Knife 16480 +1, Assassin's Armlets +1 14914 +1, 23358 and 23537 +4.
//   The cap (enmity_container.cpp): 8 for a THF main, 4 for anyone else.
//   A proc (battleutils.cpp): additional effect message 603 with the mob's new level as its value.

namespace
{
    constexpr uint8_t kWar = 1, kThf = 6, kNin = 13;
    constexpr uint16_t kThiefsKnife = 16480, kAssassinsArmlets = 14914, kPlusFourA = 23358, kPlusFourB = 23537;
    constexpr uint32_t kThief = 65001, kMob = 17191196; // server ids
    constexpr uint32_t kMeleeCategory = 1, kHitMessage = 1, kEnspellMessage = 163;
}

TEST(drop_rates_at_treasure_hunter_0_are_the_tiers_themselves)
{
    CHECK(DropRateAt(240, 0) == 2400);
    CHECK(DropRateAt(150, 0) == 1500);
    CHECK(DropRateAt(100, 0) == 1000);
    CHECK(DropRateAt(50, 0) == 500);
    CHECK(DropRateAt(10, 0) == 100);
    CHECK(DropRateAt(5, 0) == 50);
    CHECK(DropRateAt(1, 0) == 10);
}

TEST(always_and_never_stay_at_every_level)
{
    for (const int level : {0, 5, 14, 20})
    {
        CHECK(DropRateAt(1000, level) == 10000);
        CHECK(DropRateAt(0, level) == 0);
    }
}

TEST(a_rate_rolls_as_its_brackets_column_of_the_levels_row)
{
    CHECK(DropRateAt(240, 1) == 4800);
    CHECK(DropRateAt(240, 4) == 6400);
    CHECK(DropRateAt(150, 3) == 4250);
    CHECK(DropRateAt(1, 3) == 35);
    CHECK(DropRateAt(999, 1) == 4800); // anything from very common up to just under always rolls as very common
    CHECK(DropRateAt(240, 20) == 8000); // past 14 reads row 14
}

TEST(your_treasure_hunter_is_the_trait_and_your_gear_under_the_cap)
{
    CHECK(TreasureHunterOf(kThf, 14, kWar, 7, {}) == 0);
    CHECK(TreasureHunterOf(kThf, 15, kWar, 7, {}) == 1);
    CHECK(TreasureHunterOf(kThf, 44, kWar, 22, {}) == 1);
    CHECK(TreasureHunterOf(kThf, 45, kWar, 22, {}) == 2);
    CHECK(TreasureHunterOf(kWar, 30, kThf, 15, {}) == 1);
    CHECK(TreasureHunterOf(kWar, 28, kThf, 14, {}) == 0);
    const uint16_t thief[] = {kThiefsKnife, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, kAssassinsArmlets, 0, 0};
    CHECK(TreasureHunterOf(kThf, 75, kNin, 37, thief) == 4);
    const uint16_t five[] = {kThiefsKnife, kPlusFourA};
    CHECK(TreasureHunterOf(kWar, 75, kNin, 37, five) == 4);
    const uint16_t ten[] = {kPlusFourA, kPlusFourB};
    CHECK(TreasureHunterOf(kThf, 75, kNin, 37, ten) == 8);
}

TEST(a_procs_additional_effect_gives_the_mob_and_its_new_level)
{
    ActionPacket proc;
    proc.Head(kThief, 1, kMeleeCategory, 0).Target(kMob, 1).Added(30, kHitMessage, 5, kTreasureHunterProcMessage);
    const std::optional<ParsedAction> hit = ParseAction(proc.bytes.data(), proc.Size());
    CHECK(hit.has_value());
    const std::optional<MobTreasureHunter> learned = hit ? TreasureHunterProcOf(*hit) : std::nullopt;
    CHECK(learned.has_value() && learned->mob == kMob && learned->level == 5);

    ActionPacket enspell;
    enspell.Head(kThief, 1, kMeleeCategory, 0).Target(kMob, 1).Added(30, kHitMessage, 12, kEnspellMessage);
    const std::optional<ParsedAction> enspelled = ParseAction(enspell.bytes.data(), enspell.Size());
    CHECK(enspelled.has_value() && !TreasureHunterProcOf(*enspelled));

    ActionPacket plain;
    plain.Head(kThief, 1, kMeleeCategory, 0).Target(kMob, 1).Result(30, kHitMessage);
    const std::optional<ParsedAction> hitOnly = ParseAction(plain.bytes.data(), plain.Size());
    CHECK(hitOnly.has_value() && !TreasureHunterProcOf(*hitOnly));
}

TEST(a_th_answer_gives_its_level)
{
    // Phoenix's modules/phoenix/lua/commands/th.lua: the mob's name, then its level.
    CHECK(TreasureHunterAnswerOf("Bigmouth_Billy: Treasure Hunter 3") == std::optional(3));
    CHECK(TreasureHunterAnswerOf("Bigmouth_Billy: Treasure Hunter 12") == std::optional(12));
    CHECK(!TreasureHunterAnswerOf("Target a living mob to check its Treasure Hunter level."));
    CHECK(!TreasureHunterAnswerOf("Bigmouth_Billy: Treasure Hunter "));
    CHECK(!TreasureHunterAnswerOf("Bigmouth_Billy: Treasure Hunter 3 please"));
    // The game's line may carry color codes and the end-of-line code; a player saying the words is not the answer.
    CHECK(TreasureHunterAnswerOf("\x1E\x01Bigmouth_Billy: Treasure Hunter 3\x7F\x31") == std::optional(3));
    CHECK(!TreasureHunterAnswerOf("Headsup : Bigmouth_Billy: Treasure Hunter 3"));
    CHECK(!TreasureHunterAnswerOf(": Treasure Hunter 3"));
}

TEST(a_mobs_level_is_kept_until_it_dies_stops_fighting_or_you_zone)
{
    MobTreasureHunters known;
    CHECK(known.Of(kMob) == 0);
    known.Learned(kMob, 2);
    CHECK(known.Of(kMob) == 2);
    known.Learned(kMob, 3); // a later proc
    CHECK(known.Of(kMob) == 3);
    known.Engaged(kMob, false); // !th can ask about a mob before it fights
    CHECK(known.Of(kMob) == 3);
    known.Engaged(kMob, true);
    known.Engaged(kMob, false); // the server sets it back when the mob stops fighting
    CHECK(known.Of(kMob) == 0);
    known.Learned(kMob, 4);
    known.Forget(kMob);
    CHECK(known.Of(kMob) == 0);
    known.Learned(kMob, 4);
    known.Clear();
    CHECK(known.Of(kMob) == 0);
}
