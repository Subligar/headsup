#include "guild_points.h"

#include "bar_server_time.h"
#include "json_text.h"
#include "vanadiel.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>
#include <numeric>

namespace headsup
{
    namespace
    {
        // The site's names for the guilds, by id, and the shops' (Clothcraft is the site's weaving).
        constexpr const char* kPointsNames[kCraftGuilds] = {"guild_fishing", "guild_woodworking", "guild_smithing",
            "guild_goldsmithing", "guild_weaving", "guild_leathercraft", "guild_bonecraft", "guild_alchemy", "guild_cooking"};
        constexpr const char* kGuildNames[kCraftGuilds] = {"Fishing", "Woodworking", "Smithing", "Goldsmithing",
            "Clothcraft", "Leathercraft", "Bonecraft", "Alchemy", "Cooking"};

        std::optional<int> WholeNumber(const JsonValue* value)
        {
            if (value == nullptr || value->kind != JsonValue::Kind::Number || value->number != std::floor(value->number))
                return std::nullopt;
            return static_cast<int>(value->number);
        }

        std::string TextOf(const JsonValue* value)
        {
            return value != nullptr && value->kind == JsonValue::Kind::Text ? value->text : std::string();
        }

        bool Settled(int64_t unixMs) { return JstDay(unixMs - kGuildPatternsSettleMs) == JstDay(unixMs); }
    }

    std::optional<int> CraftGuildNamed(std::string_view name)
    {
        for (int g = 0; g < kCraftGuilds; ++g)
            if (name == kGuildNames[g]) return g;
        return std::nullopt;
    }

    const char* CraftGuildName(int guild) { return kGuildNames[guild]; }

    int AutoGuild(const Crafts& crafts, int nth)
    {
        std::array<int, kCraftGuilds> guilds{};
        std::iota(guilds.begin(), guilds.end(), 0);
        std::ranges::stable_sort(guilds, std::greater{}, [&](int g) { return crafts[static_cast<size_t>(g)].level; });
        return guilds[static_cast<size_t>(nth)];
    }

    std::optional<GuildPatterns> ReadGuildPatterns(std::string_view json)
    {
        std::string problem;
        const std::optional<JsonValue> root = ParseJson(json, problem);
        const JsonValue* data = root ? root->Field("data") : nullptr;
        const JsonValue* list = data != nullptr ? data->Field("guilds") : nullptr;
        const std::optional<int> pattern = data != nullptr ? WholeNumber(data->Field("pattern")) : std::nullopt;
        if (!pattern || list == nullptr || list->kind != JsonValue::Kind::List) return std::nullopt;
        GuildPatterns read;
        read.pattern = *pattern;
        for (const JsonValue& guild : list->items)
        {
            const std::optional<int> id = WholeNumber(guild.Field("guildId"));
            const JsonValue* ranks      = guild.Field("ranks");
            if (!id || *id < 0 || *id >= kCraftGuilds || TextOf(guild.Field("pointsName")) != kPointsNames[*id] ||
                ranks == nullptr || ranks->kind != JsonValue::Kind::List)
                continue;
            for (const JsonValue& rank : ranks->items)
            {
                const std::optional<int> level = WholeNumber(rank.Field("rank")), item = WholeNumber(rank.Field("itemId"));
                const std::optional<int> points = WholeNumber(rank.Field("points")), most = WholeNumber(rank.Field("maxPoints"));
                if (!level || !item || !points || !most || *level < 0 || *item <= 0 || *item > UINT16_MAX) continue;
                read.guilds[static_cast<size_t>(*id)].push_back(GuildTurnIn{static_cast<uint8_t>(*level),
                    static_cast<uint16_t>(*item), TextOf(rank.Field("itemName")), *points, *most});
            }
        }
        return read;
    }

    std::string GuildPatternsFile(int64_t day, std::string_view json) { return std::to_string(day) + "\n" + std::string(json); }

    std::optional<SavedGuildPatterns> ReadGuildPatternsFile(std::string_view text)
    {
        const size_t line = text.find('\n');
        if (line == std::string_view::npos) return std::nullopt;
        int64_t day = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + line, day);
        if (error != std::errc() || end != text.data() + line) return std::nullopt;
        return SavedGuildPatterns{day, std::string(text.substr(line + 1))};
    }

    uint8_t AskedRank(uint8_t craftRank, int64_t unixMs)
    {
        const int64_t day   = JstDay(unixMs) - JstDay(kVanaEpochUnixMs);
        const uint8_t stops = static_cast<uint8_t>(std::clamp(craftRank, kNovice, kVeteran) + 1);
        return static_cast<uint8_t>(day % stops);
    }

    std::optional<int64_t> GuildPatternsDayOf(int pattern, int64_t askedMs, std::optional<int64_t> keptDay, int keptPattern)
    {
        const int64_t day = JstDay(askedMs);
        if (Settled(askedMs) || (keptDay == day - 1 && pattern != keptPattern)) return day;
        return std::nullopt;
    }

    bool GuildPatternsDue(std::optional<int64_t> keptDay, int64_t unixMs)
    {
        const int64_t today = JstDay(unixMs);
        return keptDay != today && (Settled(unixMs) || keptDay == today - 1);
    }
}
