#include "guild_points.h"
#include "bar_server_time.h"
#include "test.h"
#include "vanadiel.h"

#include <string>

using namespace headsup;

namespace
{
    // The site's answer, cut down: Fishing with two ranks, Clothcraft (its "weaving") with an item and its +1 of one
    // rank, and a guild of an id past the crafts.
    constexpr const char* kAnswer =
        R"({"data":{"pattern":7,"guilds":[)"
        R"({"guildId":0,"pointsName":"guild_fishing","ranks":[)"
        R"({"rank":0,"rankName":"Amateur","itemId":4443,"itemName":"Cobalt Jellyfish","itemIconUrl":"x","points":24,"maxPoints":1200},)"
        R"({"rank":1,"rankName":"Recruit","itemId":4403,"itemName":"Yellow Globe","itemIconUrl":"x","points":60,"maxPoints":1680}]},)"
        R"({"guildId":4,"pointsName":"guild_weaving","ranks":[)"
        R"({"rank":0,"rankName":"Amateur","itemId":12,"itemName":"Nomad's Hose","itemIconUrl":"x","points":118,"maxPoints":1680},)"
        R"({"rank":0,"rankName":"Amateur","itemId":13,"itemName":null,"itemIconUrl":"x","points":110,"maxPoints":1680}]},)"
        R"({"guildId":9,"pointsName":"guild_tenshodo","ranks":[]}]}})";
}

TEST(the_sites_answer_reads_as_each_craft_guilds_turn_ins_by_rank)
{
    const std::optional<GuildPatterns> read = ReadGuildPatterns(kAnswer);
    CHECK(read.has_value());
    CHECK_EQ(read->pattern, 7);
    const std::vector<GuildTurnIn>& fishing = read->guilds[0];
    CHECK_EQ(fishing.size(), static_cast<size_t>(2));
    CHECK(fishing[0].rank == 0 && fishing[0].item == 4443 &&
          fishing[0].itemName == "Cobalt Jellyfish" && fishing[0].points == 24 && fishing[0].maxPoints == 1200);
    CHECK(fishing[1].rank == 1 && fishing[1].item == 4403);
    // The site's weaving is Clothcraft; an item it has no name for keeps its id.
    const std::vector<GuildTurnIn>& cloth = read->guilds[4];
    CHECK(cloth.size() == 2 && cloth[1].item == 13 && cloth[1].itemName.empty());
    CHECK(read->guilds[1].empty());
    CHECK(CraftGuildNamed("Clothcraft") == 4 && CraftGuildNamed("Cooking") == 8 && !CraftGuildNamed("Tenshodo"));
}

TEST(an_answer_that_is_not_the_sites_reads_as_nothing)
{
    CHECK(!ReadGuildPatterns("<!DOCTYPE html><html></html>"));
    CHECK(!ReadGuildPatterns(R"({"error":"WORLD_INFO_ENABLED is off"})"));
    CHECK(!ReadGuildPatterns(R"({"data":{"guilds":[]}})")); // no pattern
    // A guild whose name is not the one its id stands for is left out rather than put in the wrong tab.
    const std::optional<GuildPatterns> moved = ReadGuildPatterns(
        R"({"data":{"pattern":1,"guilds":[{"guildId":0,"pointsName":"guild_cooking","ranks":[{"rank":0,"rankName":"Amateur","itemId":1,"itemName":"A","points":1,"maxPoints":2}]}]}})");
    CHECK(moved && moved->guilds[0].empty());
}

TEST(the_saved_answer_keeps_the_pattern_day_it_was_asked_on_and_is_due_again_the_next)
{
    const std::string file = GuildPatternsFile(20787, kAnswer);
    const std::optional<SavedGuildPatterns> saved = ReadGuildPatternsFile(file);
    CHECK(saved && saved->day == 20787 && saved->json == kAnswer);
    CHECK(GuildPatternsDue(std::nullopt, 0));
    CHECK(!ReadGuildPatternsFile("not a day\n{}"));
    CHECK(!ReadGuildPatternsFile(""));
}

TEST(an_answer_just_after_midnight_in_japan_is_todays_once_its_pattern_moves_on_from_yesterdays)
{
    // 2026-11-30 15:00:00 UTC is midnight of 2026-12-01 in Japan, day 20788 from the epoch there. The server writes the
    // new pattern in its first tick after midnight and the site may serve a cached answer for 15 minutes after.
    constexpr int64_t kMidnight = 1796050800000LL, kSettle = 15 * 60'000;
    CHECK_EQ(JstDay(kMidnight), 20788);
    // Kept from yesterday (pattern 2): asked again right after midnight, and today's once the site's pattern differs.
    CHECK(!GuildPatternsDue(20787, kMidnight - 1));
    CHECK(GuildPatternsDue(20787, kMidnight));
    CHECK(!GuildPatternsDayOf(2, kMidnight + 2'000, 20787, 2));
    CHECK(GuildPatternsDayOf(6, kMidnight + 2'000, 20787, 2) == 20788);
    // Today's pattern can be yesterday's again: that shows once the settle is over.
    CHECK(!GuildPatternsDayOf(2, kMidnight + kSettle - 1, 20787, 2));
    CHECK(GuildPatternsDayOf(2, kMidnight + kSettle, 20787, 2) == 20788);
    // Without yesterday's to tell them apart, asked for only after the settle.
    CHECK(!GuildPatternsDue(std::nullopt, kMidnight + kSettle / 2));
    CHECK(!GuildPatternsDue(20786, kMidnight + kSettle / 2));
    CHECK(!GuildPatternsDayOf(6, kMidnight + kSettle / 2, 20786, 2));
    CHECK(!GuildPatternsDayOf(6, kMidnight + kSettle / 2, std::nullopt, 0));
    CHECK(GuildPatternsDue(20786, kMidnight + kSettle));
    // Before midnight an answer is that day's, and today's is not asked for again.
    CHECK(GuildPatternsDayOf(2, kMidnight - 1, 20786, 2) == 20787);
    CHECK(!GuildPatternsDue(20788, kMidnight + kSettle));
}

TEST(the_guild_asks_each_rank_for_a_rank_that_turns_daily_through_those_up_to_its_own)
{
    // Phoenix's guild.cpp: Novice to Veteran each hold a rank that steps once a day, wrapping past their own; below
    // Novice counts as Novice and above Veteran as Veteran. 2026-11-04 in Japan is day 9073 from the epoch, worked out from the server's own sums:
    // Novice 9073 % 4, Apprentice % 5, Journeyman % 6, Craftsman % 7, Artisan % 8, Adept % 9, Veteran % 10.
    constexpr int64_t kDayMs = 86'400'000;
    constexpr int64_t kNov4  = kVanaEpochUnixMs + 9073 * kDayMs + 3 * 3'600'000;
    const uint8_t nov4[kExpert + 1] = {1, 1, 1, 1, 3, 1, 1, 1, 1, 3, 3};
    const uint8_t nov5[kExpert + 1] = {2, 2, 2, 2, 4, 2, 2, 2, 2, 4, 4};
    for (uint8_t rank = 0; rank <= kExpert; ++rank)
    {
        CHECK_EQ(AskedRank(rank, kNov4), nov4[rank]);
        CHECK_EQ(AskedRank(rank, kNov4 + kDayMs), nov5[rank]);
    }
    // The day turns at midnight in Japan, as the server's does.
    const int64_t lastOfNov4 = kVanaEpochUnixMs + 9074 * kDayMs - 1;
    CHECK(AskedRank(4, lastOfNov4) == 3 && AskedRank(4, lastOfNov4 + 1) == 4);
}

TEST(auto_picks_the_guild_of_your_nth_highest_craft_and_a_tie_goes_by_the_guilds_order)
{
    // Guild ids by the header's order, Fishing to Cooking.
    constexpr int kFishing = 0, kWoodworking = 1, kSmithing = 2, kClothcraft = 4, kAlchemy = 7, kCooking = 8;
    Crafts crafts{};
    crafts[kFishing].level    = 23;
    crafts[kClothcraft].level = 100;
    crafts[kCooking].level    = 60;
    CHECK(AutoGuild(crafts, 0) == kClothcraft && AutoGuild(crafts, 1) == kCooking && AutoGuild(crafts, 2) == kFishing);
    // Every level 0: the first guilds in the list.
    CHECK(AutoGuild(Crafts{}, 0) == kFishing && AutoGuild(Crafts{}, 1) == kWoodworking);
    Crafts tied{};
    tied[kAlchemy].level = tied[kSmithing].level = 50;
    CHECK(AutoGuild(tied, 0) == kSmithing && AutoGuild(tied, 1) == kAlchemy);
    for (int g = 0; g < kCraftGuilds; ++g)
        CHECK(CraftGuildNamed(CraftGuildName(g)) == g);
}
