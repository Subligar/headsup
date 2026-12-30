#pragma once

#include "guild_points.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace headsup
{
    // A craft's level counts whole levels; the server keeps it in tenths and tells only of a change.
    constexpr int kTenthsPerLevel = 10, kLastTenth = 9;
    // Phoenix's msg_basic.h: a skill rises, reaches a level or drops. The first and last carry the tenths, and a level
    // message after a drop counts the level from the skill already lowered (synthutils.cpp).
    constexpr uint16_t kSkillGainMessage = 38, kSkillLevelMessage = 53, kSkillDropMessage = 310;

    enum class CraftChange : uint8_t
    {
        Gain,
        Drop,
        Level,
    };

    struct CraftSkillMessage
    {
        uint32_t target = 0;
        int craft       = 0; // by guild id, as Crafts is
        CraftChange change = CraftChange::Gain;
        int tenths      = 0;
        bool operator==(const CraftSkillMessage&) const = default;
    };
    // An incoming 0x029 about a craft skill; nothing for any other.
    std::optional<CraftSkillMessage> ParseCraftSkillMessage(const uint8_t* data, uint32_t size);

    // The tenths a craft may have past its level, exact when lowest is highest.
    struct CraftTenths
    {
        uint16_t level = 0;
        uint8_t lowest = 0, highest = kLastTenth;
        bool operator==(const CraftTenths&) const = default;
    };
    using CraftTenthsAll = std::array<CraftTenths, kCraftGuilds>;

    // Narrows each craft's tenths from the skill messages, against the levels the game's memory holds.
    class CraftTracker
    {
    public:
        CraftTracker() = default;
        explicit CraftTracker(const CraftTenthsAll& saved) : m_Tenths(saved) {}
        void Heard(const CraftSkillMessage& message);
        void Seen(const Crafts& crafts);
        const CraftTenthsAll& Tenths() const { return m_Tenths; }

    private:
        struct Last
        {
            int craft;
            CraftTenths before;
            int tenths;
            bool drop;
        };
        CraftTenthsAll m_Tenths{};
        std::optional<Last> m_Last; // the gain or drop a level message may follow
    };

    // config/headsup/craft_skills.txt: a line a character, its server id and then each craft's level, lowest and
    // highest tenths, a space apart.
    using CraftTenthsFile = std::map<uint32_t, CraftTenthsAll>;
    std::string CraftTenthsFileText(const CraftTenthsFile& file);
    CraftTenthsFile CraftTenthsFileFrom(std::string_view text); // a line it cannot read is left out
}
