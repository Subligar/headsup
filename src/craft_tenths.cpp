#include "craft_tenths.h"

#include "bar_skills.h"
#include "check.h"

#include <algorithm>
#include <charconv>

namespace headsup
{
    namespace
    {
        constexpr int kFieldsPerCraft = 3, kFileFields = 1 + kFieldsPerCraft * kCraftGuilds;

        CraftTenths Unknown(uint16_t level) { return CraftTenths{level, 0, kLastTenth}; }

        // The tenths before that could take the change and stay a tenth of a level, moved by it.
        CraftTenths Changed(const CraftTenths& before, int tenths, bool drop, bool levelChange)
        {
            int shift = drop ? -tenths : tenths;
            int level = before.level;
            if (levelChange)
            {
                shift += drop ? kTenthsPerLevel : -kTenthsPerLevel;
                level += drop ? -1 : 1;
            }
            const int lowest = std::max(before.lowest + shift, 0), highest = std::min(before.highest + shift, kLastTenth);
            if (lowest > highest) return Unknown(static_cast<uint16_t>(level));
            return CraftTenths{static_cast<uint16_t>(level), static_cast<uint8_t>(lowest), static_cast<uint8_t>(highest)};
        }
    }

    std::optional<CraftSkillMessage> ParseCraftSkillMessage(const uint8_t* data, uint32_t size)
    {
        const std::optional<BasicMessage> m = ParseBasicMessage(data, size);
        if (!m || m->param < static_cast<uint32_t>(kFirstCraftSkill) ||
            m->param >= static_cast<uint32_t>(kFirstCraftSkill + kCraftGuilds))
            return std::nullopt;
        CraftChange change = CraftChange::Level;
        switch (m->message)
        {
        case kSkillGainMessage: change = CraftChange::Gain; break;
        case kSkillDropMessage: change = CraftChange::Drop; break;
        case kSkillLevelMessage: break;
        default: return std::nullopt;
        }
        // One message moves a craft a level at most.
        if (change != CraftChange::Level && (m->value == 0 || m->value > static_cast<uint32_t>(kLastTenth))) return std::nullopt;
        return CraftSkillMessage{m->target, static_cast<int>(m->param) - kFirstCraftSkill, change, static_cast<int>(m->value)};
    }

    void CraftTracker::Heard(const CraftSkillMessage& message)
    {
        CraftTenths& craft = m_Tenths[static_cast<size_t>(message.craft)];
        if (message.change == CraftChange::Level)
        {
            if (m_Last && m_Last->craft == message.craft)
            {
                craft = Changed(m_Last->before, m_Last->tenths, m_Last->drop, true);
                m_Last.reset();
            }
            return;
        }
        const bool drop = message.change == CraftChange::Drop;
        m_Last          = Last{message.craft, craft, message.tenths, drop};
        craft           = Changed(craft, message.tenths, drop, false);
    }

    void CraftTracker::Seen(const Crafts& crafts)
    {
        for (size_t c = 0; c < crafts.size(); ++c)
        {
            if (crafts[c].level != m_Tenths[c].level) m_Tenths[c] = Unknown(crafts[c].level);
            if (CraftAtCap(crafts[c])) m_Tenths[c] = CraftTenths{crafts[c].level, 0, 0};
        }
    }

    std::string CraftTenthsFileText(const CraftTenthsFile& file)
    {
        std::string text;
        for (const auto& [character, crafts] : file)
        {
            text += std::to_string(character);
            for (const CraftTenths& craft : crafts)
                text += " " + std::to_string(craft.level) + " " + std::to_string(craft.lowest) + " " +
                        std::to_string(craft.highest);
            text += "\n";
        }
        return text;
    }

    CraftTenthsFile CraftTenthsFileFrom(std::string_view text)
    {
        CraftTenthsFile file;
        while (!text.empty())
        {
            const size_t end            = text.find('\n');
            const std::string_view line = text.substr(0, end);
            text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
            uint32_t values[kFileFields] = {};
            const char* at               = line.data();
            const char* last             = line.data() + line.size();
            bool read                    = true;
            for (uint32_t& value : values)
            {
                while (at < last && *at == ' ')
                    ++at;
                const auto [next, problem] = std::from_chars(at, last, value);
                read = read && problem == std::errc{};
                at   = next;
            }
            CraftTenthsAll crafts{};
            for (size_t c = 0; read && c < crafts.size(); ++c)
            {
                const uint32_t* craft = values + 1 + kFieldsPerCraft * c;
                read = craft[0] <= UINT16_MAX && craft[1] <= craft[2] && craft[2] <= static_cast<uint32_t>(kLastTenth);
                crafts[c] = CraftTenths{static_cast<uint16_t>(craft[0]), static_cast<uint8_t>(craft[1]), static_cast<uint8_t>(craft[2])};
            }
            if (read && at == last) file[values[0]] = crafts;
        }
        return file;
    }
}
