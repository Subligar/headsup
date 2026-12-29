#pragma once

#include "bar_skills.h"
#include "function_ref.h"
#include "guild_points.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace headsup
{
    // A skill's level counts whole levels; the server keeps it in tenths and tells only of a change.
    constexpr int kTenthsPerLevel = 10, kLastTenth = 9;
    // Phoenix's msg_basic.h: a skill rises, reaches a level or drops. The first and last carry the tenths. A combat or
    // magic skill's level message carries its new level (charutils::TrySkillUP); a craft's after a drop counts the
    // level from the skill already lowered (synthutils.cpp).
    constexpr uint16_t kSkillGainMessage = 38, kSkillLevelMessage = 53, kSkillDropMessage = 310;

    enum class SkillChange : uint8_t
    {
        Gain,
        Drop,
        Level,
    };

    struct SkillChangeMessage
    {
        uint32_t target = 0;
        int skill       = 0; // by ID, one of Skills()
        SkillChange change = SkillChange::Gain;
        int value       = 0; // a gain's or drop's tenths, a level message's level
        bool operator==(const SkillChangeMessage&) const = default;
    };
    // An incoming 0x029 about a skill Skills() holds; nothing for any other.
    std::optional<SkillChangeMessage> ParseSkillMessage(const uint8_t* data, uint32_t size);

    // The tenths a skill may have past its level, exact when lowest is highest.
    struct SkillTenths
    {
        uint16_t level = 0;
        uint8_t lowest = 0, highest = kLastTenth;
        bool operator==(const SkillTenths&) const = default;
    };
    // A slot for each of Skills(): the crafts first by guild id, then the others in Skills()'s order.
    using SkillTenthsAll = std::array<SkillTenths, kSkillCount>;
    std::optional<size_t> TenthsSlot(int id);
    // config/headsup/craft_skills.txt: a line a character, its server id and then each skill's level, lowest and
    // highest tenths in slot order, a space apart.
    using SkillTenthsFile = std::map<uint32_t, SkillTenthsAll>;

    // Narrows each skill's tenths from the skill messages; a craft's against the levels the game's memory holds.
    class SkillTracker
    {
    public:
        SkillTracker() = default;
        explicit SkillTracker(const SkillTenthsAll& saved) : m_Tenths(saved) {}
        // Once the skills in memory are character's: kept while it is theirs already, else from their saved line.
        void For(uint32_t character, FunctionRef<SkillTenthsFile()> saved);
        uint32_t Of() const { return m_Character; } // the character it is for, 0 before one
        void Heard(const SkillChangeMessage& message);
        void Seen(const Crafts& crafts);
        const SkillTenthsAll& Tenths() const { return m_Tenths; }
        int Latest() const { return m_Latest; } // the last skill to rise, kSkillNone before one

    private:
        struct Last
        {
            int skill;
            SkillTenths before;
            int tenths;
            bool drop;
        };
        SkillTenthsAll m_Tenths{};
        std::optional<Last> m_Last; // the gain or drop a level message may follow
        int m_Latest = kSkillNone;
        uint32_t m_Character = 0;
    };

    // Whether the party list's id for you is the character the game state took you for (the last zone-in's, or the
    // party list's own once in game when the plugin loaded mid-game); 0 is no one.
    bool PartyReadsYou(uint32_t party, std::optional<uint32_t> you);

    std::string SkillTenthsFileText(const SkillTenthsFile& file);
    SkillTenthsFile SkillTenthsFileFrom(std::string_view text); // a line it cannot read is left out
}
