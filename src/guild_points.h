#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace headsup
{
    // Phoenix's daily guild point turn-ins, from its website's API. The server picks one of 8 patterns at random when
    // the day changes in Japan (guildutils.cpp UpdateGuildPointsPattern), so only the server or the site knows it.
    constexpr const wchar_t* kGuildPatternsHost = L"api.phoenix-xi.com";
    constexpr const wchar_t* kGuildPatternsPath = L"/api/v1/server/guild-patterns";
    // The craft guilds, by the site's guild id: Fishing to Cooking, whose craft skills are kFirstCraftSkill on.
    constexpr int kCraftGuilds = 9, kFirstCraftSkill = 48;
    constexpr const char* kCraftGuildNames[kCraftGuilds] = {"Fishing", "Woodworking", "Smithing", "Goldsmithing",
        "Clothcraft", "Leathercraft", "Bonecraft", "Alchemy", "Cooking"};
    // Phoenix keeps a daily turn-in for Novice to Veteran: a rank below asks as Novice, one above as Veteran.
    constexpr uint8_t kNovice = 3, kVeteran = 9, kExpert = 10;
    constexpr const char* kCraftRankNames[kExpert + 1] = {"Amateur", "Recruit", "Initiate", "Novice", "Apprentice",
        "Journeyman", "Craftsman", "Artisan", "Adept", "Veteran", "Expert"};

    constexpr uint16_t kSkillCapped = 0x8000; // the top bit of every skill word, craft or combat: the game's blue

    // Your rank (0 Amateur on) and whole skill level in a craft.
    struct CraftSkill
    {
        uint8_t rank   = 0;
        uint16_t level = 0;
        bool capped    = false; // the game's blue, which a specialization drop can leave a level under the cap
        bool operator==(const CraftSkill&) const = default;
    };
    using Crafts = std::array<CraftSkill, kCraftGuilds>; // by guild id
    // A Tracked Guild that follows your skills (AutoGuild) in place of a guild id.
    constexpr int kAutoGuild = -1;

    struct GuildTurnIn
    {
        uint8_t rank = 0;      // the site's: the rank of the guild's table, not of who is asked for it
        uint16_t item = 0;
        std::string itemName;  // empty when the site has none
        int points = 0, maxPoints = 0; // each, and the most a day
        bool operator==(const GuildTurnIn&) const = default;
    };
    struct GuildPatterns
    {
        int pattern = 0;
        std::array<std::vector<GuildTurnIn>, kCraftGuilds> guilds; // by guild id
        bool operator==(const GuildPatterns&) const = default;
    };

    // The guild the shops name "Fishing" ... "Cooking", and back.
    std::optional<int> CraftGuildNamed(std::string_view name);
    const char* CraftGuildName(int guild);
    // The guild of your nth highest craft by level (0 the highest), a tie going to the guild first in the list.
    int AutoGuild(const Crafts& crafts, int nth);
    // The site's answer, or nothing for any other: a guild whose name is not its id's is left out.
    std::optional<GuildPatterns> ReadGuildPatterns(std::string_view json);

    // The answer kept on disk: the day in Japan it is for (GuildPatternsDayOf), then the site's text as it came.
    struct SavedGuildPatterns
    {
        int64_t day = 0;
        std::string json;
    };
    std::string GuildPatternsFile(int64_t day, std::string_view json);
    std::optional<SavedGuildPatterns> ReadGuildPatternsFile(std::string_view text);
    // The table's rank the guild asks a crafter of this rank for today: Phoenix steps each rank's daily through the
    // ranks up to its own (guild.cpp updateGuildPointsPattern).
    uint8_t AskedRank(uint8_t craftRank, int64_t unixMs);
    // The server writes the day's pattern in its first tick after midnight in Japan, and the site's answers may be
    // cached for 5 minutes and served stale for 10 more, so until this long after midnight an answer can be yesterday's.
    constexpr int64_t kGuildPatternsSettleMs = 15 * 60'000;
    // The day in Japan an answer asked for at askedMs is for, or nothing while it can still be yesterday's: in the
    // settle, an answer is today's only once its pattern differs from yesterday's kept one.
    std::optional<int64_t> GuildPatternsDayOf(int pattern, int64_t askedMs, std::optional<int64_t> keptDay, int keptPattern);
    // Asked for on a day not kept: right after midnight when yesterday's is kept to tell them apart, else after the settle.
    bool GuildPatternsDue(std::optional<int64_t> keptDay, int64_t unixMs);
}
