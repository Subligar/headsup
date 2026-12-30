#include "skill_tenths.h"

#include "bar_skills.h"
#include "check.h"

#include <algorithm>
#include <charconv>

namespace headsup
{
    namespace
    {
        constexpr int kFieldsPerSkill = 3, kCraftFields = 1 + kFieldsPerSkill * kCraftGuilds,
                      kFileFields = 1 + kFieldsPerSkill * static_cast<int>(kSkillCount);

        SkillTenths Unknown(uint16_t level) { return SkillTenths{level, 0, kLastTenth}; }

        // The tenths before that could take the change and stay a tenth of a level, moved by it.
        SkillTenths Changed(const SkillTenths& before, int tenths, bool drop, bool levelChange)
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
            return SkillTenths{static_cast<uint16_t>(level), static_cast<uint8_t>(lowest), static_cast<uint8_t>(highest)};
        }
    }

    std::optional<SkillChangeMessage> ParseSkillMessage(const uint8_t* data, uint32_t size)
    {
        const std::optional<BasicMessage> m = ParseBasicMessage(data, size);
        if (!m || SkillInfoOf(static_cast<int>(m->param)) == nullptr) return std::nullopt;
        SkillChange change = SkillChange::Level;
        switch (m->message)
        {
        case kSkillGainMessage: change = SkillChange::Gain; break;
        case kSkillDropMessage: change = SkillChange::Drop; break;
        case kSkillLevelMessage: break;
        default: return std::nullopt;
        }
        // One message moves a skill a level at most.
        if (change != SkillChange::Level && (m->value == 0 || m->value > static_cast<uint32_t>(kLastTenth))) return std::nullopt;
        if (m->value > UINT16_MAX) return std::nullopt; // no level
        return SkillChangeMessage{m->target, static_cast<int>(m->param), change, static_cast<int>(m->value)};
    }

    std::optional<size_t> TenthsSlot(int id)
    {
        const SkillInfo* skill = SkillInfoOf(id);
        if (skill == nullptr) return std::nullopt;
        if (skill->group == SkillGroup::Crafting) return static_cast<size_t>(id - kFirstCraftSkill);
        return kCraftGuilds + static_cast<size_t>(skill - Skills().data());
    }

    void SkillTracker::Heard(const SkillChangeMessage& message)
    {
        const std::optional<size_t> slot = TenthsSlot(message.skill);
        if (!slot) return;
        SkillTenths& skill = m_Tenths[*slot];
        if (message.change == SkillChange::Gain) m_Latest = message.skill;
        if (message.change == SkillChange::Level)
        {
            const bool craft   = *slot < static_cast<size_t>(kCraftGuilds);
            const bool follows = m_Last && m_Last->skill == message.skill;
            if (!follows || !m_Last->drop) m_Latest = message.skill;
            if (follows && (craft || m_Last->before.level + 1 == message.value))
                skill = Changed(m_Last->before, m_Last->tenths, m_Last->drop, true);
            else if (!craft)
                skill = Unknown(static_cast<uint16_t>(message.value));
            if (follows) m_Last.reset();
            return;
        }
        const bool drop = message.change == SkillChange::Drop;
        m_Last          = Last{message.skill, skill, message.value, drop};
        skill           = Changed(skill, message.value, drop, false);
    }

    void SkillTracker::Seen(const Crafts& crafts)
    {
        for (size_t c = 0; c < crafts.size(); ++c)
        {
            if (crafts[c].level != m_Tenths[c].level) m_Tenths[c] = Unknown(crafts[c].level);
            if (CraftAtCap(crafts[c])) m_Tenths[c] = SkillTenths{crafts[c].level, 0, 0};
        }
    }

    bool PartyReadsYou(uint32_t party, std::optional<uint32_t> you) { return party != 0 && you == party; }

    void SkillTracker::For(uint32_t character, FunctionRef<SkillTenthsFile()> saved)
    {
        if (character == m_Character) return;
        const SkillTenthsFile file = saved();
        const auto line            = file.find(character);
        *this                      = line != file.end() ? SkillTracker(line->second) : SkillTracker();
        m_Character                = character;
    }

    std::string SkillTenthsFileText(const SkillTenthsFile& file)
    {
        std::string text;
        for (const auto& [character, skills] : file)
        {
            text += std::to_string(character);
            for (const SkillTenths& skill : skills)
                text += " " + std::to_string(skill.level) + " " + std::to_string(skill.lowest) + " " +
                        std::to_string(skill.highest);
            text += "\n";
        }
        return text;
    }

    SkillTenthsFile SkillTenthsFileFrom(std::string_view text)
    {
        SkillTenthsFile file;
        while (!text.empty())
        {
            const size_t end            = text.find('\n');
            const std::string_view line = text.substr(0, end);
            text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
            std::array<uint32_t, kFileFields> values{};
            const char* at   = line.data();
            const char* last = line.data() + line.size();
            bool read        = true;
            int count        = 0;
            for (; read && at < last && count < kFileFields; ++count)
            {
                while (at < last && *at == ' ')
                    ++at;
                const auto [next, problem] = std::from_chars(at, last, values[static_cast<size_t>(count)]);
                read = problem == std::errc{};
                at   = next;
            }
            read = read && at == last && (count == kCraftFields || count == kFileFields);
            SkillTenthsAll skills{};
            for (size_t c = 0; read && c < static_cast<size_t>(count / kFieldsPerSkill); ++c)
            {
                const uint32_t* skill = values.data() + 1 + kFieldsPerSkill * c;
                read = skill[0] <= UINT16_MAX && skill[1] <= skill[2] && skill[2] <= static_cast<uint32_t>(kLastTenth);
                skills[c] = SkillTenths{static_cast<uint16_t>(skill[0]), static_cast<uint8_t>(skill[1]), static_cast<uint8_t>(skill[2])};
            }
            if (read) file[values[0]] = skills;
        }
        return file;
    }
}
