#include "bar_skills.h"

#include "bar_job.h"
#include "game_packets.h"
#include "skill_tenths.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace headsup
{
    namespace
    {
        struct SkillRankRecord
        {
            uint8_t skill, job, rank; // rank 1 (A+) on, a column of kSkillCaps
        };
#include "generated/skill_caps.inc"

        constexpr SkillInfo kSkills[] = {
            {1, "Hand-to-Hand", "hand_to_hand", SkillGroup::Combat},
            {2, "Dagger", "dagger", SkillGroup::Combat},
            {3, "Sword", "sword", SkillGroup::Combat},
            {4, "Great Sword", "great_sword", SkillGroup::Combat},
            {5, "Axe", "axe", SkillGroup::Combat},
            {6, "Great Axe", "great_axe", SkillGroup::Combat},
            {7, "Scythe", "scythe", SkillGroup::Combat},
            {8, "Polearm", "polearm", SkillGroup::Combat},
            {9, "Katana", "katana", SkillGroup::Combat},
            {10, "Great Katana", "great_katana", SkillGroup::Combat},
            {11, "Club", "club", SkillGroup::Combat},
            {12, "Staff", "staff", SkillGroup::Combat},
            {25, "Archery", "archery", SkillGroup::Combat},
            {26, "Marksmanship", "marksmanship", SkillGroup::Combat},
            {27, "Throwing", "throwing", SkillGroup::Combat},
            {28, "Guarding", "guard", SkillGroup::Combat},
            {29, "Evasion", "evasion", SkillGroup::Combat},
            {30, "Shield", "shield", SkillGroup::Combat},
            {31, "Parrying", "parry", SkillGroup::Combat},
            {32, "Divine Magic", "divine_magic", SkillGroup::Magic},
            {33, "Healing Magic", "healing_magic", SkillGroup::Magic},
            {34, "Enhancing Magic", "enhancing_magic", SkillGroup::Magic},
            {35, "Enfeebling Magic", "enfeebling_magic", SkillGroup::Magic},
            {36, "Elemental Magic", "elemental_magic", SkillGroup::Magic},
            {37, "Dark Magic", "dark_magic", SkillGroup::Magic},
            {38, "Summoning Magic", "summoning_magic", SkillGroup::Magic},
            {39, "Ninjutsu", "ninjutsu", SkillGroup::Magic},
            {40, "Singing", "singing", SkillGroup::Magic},
            {41, "String Instrument", "string_instrument", SkillGroup::Magic},
            {42, "Wind Instrument", "wind_instrument", SkillGroup::Magic},
            {43, "Blue Magic", "blue_magic", SkillGroup::Magic},
            {44, "Geomancy", "geomancy", SkillGroup::Magic},
            {45, "Handbell", "handbell", SkillGroup::Magic},
            {48, kCraftGuildNames[0], "fishing", SkillGroup::Crafting},
            {49, kCraftGuildNames[1], "woodworking", SkillGroup::Crafting},
            {50, kCraftGuildNames[2], "smithing", SkillGroup::Crafting},
            {51, kCraftGuildNames[3], "goldsmithing", SkillGroup::Crafting},
            {52, kCraftGuildNames[4], "clothcraft", SkillGroup::Crafting},
            {53, kCraftGuildNames[5], "leathercraft", SkillGroup::Crafting},
            {54, kCraftGuildNames[6], "bonecraft", SkillGroup::Crafting},
            {55, kCraftGuildNames[7], "alchemy", SkillGroup::Crafting},
            {56, kCraftGuildNames[8], "cooking", SkillGroup::Crafting},
        };

        static_assert(std::size(kSkills) == kSkillCount);

        std::string TenthsText(uint16_t level, uint16_t cap, const SkillTenths& tenths)
        {
            return (tenths.lowest == tenths.highest ? "" : kRoughMark) + std::to_string(level) + "." +
                   std::to_string(tenths.lowest) + kOfCap + std::to_string(cap);
        }

        std::optional<uint8_t> RankOf(int skill, uint8_t job)
        {
            const auto byJob = [](const SkillRankRecord& r) { return std::pair<int, int>{r.skill, r.job}; };
            const auto* it   = std::ranges::lower_bound(kSkillRanks, std::pair<int, int>{skill, job}, {}, byJob);
            if (it == std::end(kSkillRanks) || it->skill != skill || it->job != job) return std::nullopt;
            return it->rank;
        }

        // battleutils::GetMaxSkill: the job's rank's cap at the level, levels past the table's capped at its last.
        std::optional<uint16_t> CapOf(int skill, uint8_t job, uint8_t level)
        {
            const std::optional<uint8_t> rank = RankOf(skill, job);
            if (!rank || level == 0) return std::nullopt;
            return kSkillCaps[std::min<size_t>(level, std::size(kSkillCaps)) - 1][*rank - 1];
        }
    }

    std::span<const SkillInfo> Skills() { return kSkills; }

    const SkillInfo* SkillInfoOf(int id)
    {
        const auto* it = std::ranges::lower_bound(kSkills, id, {}, &SkillInfo::id);
        return it != std::end(kSkills) && it->id == id ? it : nullptr;
    }

    const char* SkillKey(int pick)
    {
        if (pick == kSkillAuto) return kSkillAutoKey;
        if (pick == kMainWeapon) return kMainWeaponKey;
        const SkillInfo* skill = SkillInfoOf(pick);
        return skill != nullptr ? skill->key : nullptr;
    }

    std::optional<int> SkillNamed(std::string_view key)
    {
        if (key == kSkillAutoKey) return kSkillAuto;
        if (key == kMainWeaponKey) return kMainWeapon;
        const auto* it = std::ranges::find(kSkills, key, &SkillInfo::key);
        return it != std::end(kSkills) ? std::optional<int>(it->id) : std::nullopt;
    }

    std::optional<uint16_t> SkillCapOf(int id, const JobSample& jobs)
    {
        if (const std::optional<uint16_t> main = CapOf(id, jobs.mainJob, jobs.syncedMainLevel)) return main;
        return CapOf(id, jobs.subJob, SubLevelUnder(jobs.syncedMainLevel, jobs.syncedSubLevel));
    }

    std::optional<uint8_t> SkillRankOf(int id, const JobSample& jobs)
    {
        if (CapOf(id, jobs.mainJob, jobs.syncedMainLevel)) return RankOf(id, jobs.mainJob);
        if (CapOf(id, jobs.subJob, SubLevelUnder(jobs.syncedMainLevel, jobs.syncedSubLevel))) return RankOf(id, jobs.subJob);
        return std::nullopt;
    }

    std::optional<SkillNow> SkillOf(const SkillReading& reading, int id, const JobSample& jobs)
    {
        const SkillInfo* skill = SkillInfoOf(id);
        if (skill == nullptr) return std::nullopt;
        if (skill->group == SkillGroup::Crafting)
        {
            const CraftSkill craft = CraftSkillOf(reading.crafts[static_cast<size_t>(id - kFirstCraftSkill)]);
            return SkillNow{craft.level, CraftCap(craft.rank), craft.capped, craft.rank};
        }
        const std::optional<uint16_t> cap = SkillCapOf(id, jobs);
        if (!cap) return std::nullopt;
        const uint16_t word = reading.combat[static_cast<size_t>(id)];
        return SkillNow{static_cast<uint16_t>(word & kSkillValue), *cap, (word & kSkillCapped) != 0};
    }

    uint16_t CraftCap(uint8_t rank) { return static_cast<uint16_t>((rank + 1) * kCraftLevelsPerRank); }

    bool CraftAtCap(const CraftSkill& craft) { return craft.capped && craft.level == CraftCap(craft.rank); }

    std::string CraftLevelText(const CraftSkill& craft, const SkillTenths& tenths)
    {
        return TenthsText(craft.level, CraftCap(craft.rank), tenths.level == craft.level ? tenths : SkillTenths{});
    }

    std::string SkillLevelText(const SkillNow& skill, const SkillTenths& tenths)
    {
        return TenthsText(skill.level, skill.cap, skill.capped ? SkillTenths{skill.level, 0, 0} : tenths);
    }

    float SkillBarDone(const SkillNow& skill, const SkillTenths& tenths)
    {
        return skill.capped ? 1.0f : static_cast<float>(tenths.lowest) / kTenthsPerLevel;
    }

    float CraftBarDone(const CraftSkill& craft, const SkillTenths& tenths)
    {
        if (CraftAtCap(craft)) return 1.0f;
        return tenths.level == craft.level ? static_cast<float>(tenths.lowest) / kTenthsPerLevel : 0.0f;
    }
}
