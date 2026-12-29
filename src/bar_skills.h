#pragma once

#include "guild_points.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace headsup
{
    struct JobSample;
    struct SkillTenths;

    // Phoenix's skill IDs (data/enums/skill_type.yaml), 0 its own none. A pick of the main hand's skill is kMainWeapon.
    constexpr int kSkillNone = 0, kMainWeapon = -1, kEmptyHandSkill = 1; // an empty main hand fights Hand-to-Hand
    constexpr const char* kSkillNoneKey = "none";
    constexpr const char* kMainWeaponKey = "weapon";
    // Ashita's combat skills are in skill ID order; its craft skills start at Fishing.
    constexpr int kCombatSkillCount = 48, kCraftSkillCount = 16;
    // A combat or magic skill's word: its level, gear and merits in it, and the cap flag on top (the game's blue).
    constexpr uint16_t kSkillValue = 0x7FFF;
    // charutils::BuildingCharSkillsTable: a skill neither job has is sent as its gear bonus with the cap flag, so
    // this catches only one with no bonus; one never raised is a plain 0.
    constexpr uint16_t kJobLacksSkill = kSkillCapped;
    constexpr int kCraftLevelsPerRank = 10;
    constexpr const char* kOfCap = " / ", *kRoughMark = "~"; // "45 / 60", and before a level whose tenths are not known
    constexpr uint32_t kSkillCappedColor = 0xFF80C8FF; // a blue like the game's for a capped skill, not taken from it

    enum class SkillGroup : uint8_t
    {
        Combat,
        Magic,
        Crafting,
    };
    struct SkillInfo
    {
        int id;
        const char* name; // the game's
        const char* key;  // the server's, as settings save it
        SkillGroup group;
    };
    // Every skill a player can show, by ID: no automaton skills, Synergy, riding or digging.
    std::span<const SkillInfo> Skills();
    constexpr size_t kSkillCount = 42; // Skills()'s
    const SkillInfo* SkillInfoOf(int id); // nullptr for one Skills leaves out
    // A pick's saved key and back: kSkillNoneKey, kMainWeaponKey or a skill's. nullptr for no pick.
    const char* SkillKey(int pick);
    std::optional<int> SkillNamed(std::string_view key);

    // Your skill words as the game keeps them (Ashita's CombatSkills and CraftSkills).
    struct SkillReading
    {
        std::array<uint16_t, kCombatSkillCount> combat{};
        std::array<uint16_t, kCraftSkillCount> crafts{};
    };

    // A combat or magic skill's cap: the main job's rank at the main level you are held to, else the subjob's at its
    // level; nothing when neither job has a rank in it (charutils::BuildingCharSkillsTable).
    std::optional<uint16_t> SkillCapOf(int id, const JobSample& jobs);

    struct SkillNow
    {
        uint16_t level = 0, cap = 0;
        bool capped  = false; // the word's flag, never level >= cap
        uint8_t rank = 0;     // a craft's
        bool operator==(const SkillNow&) const = default;
    };
    // A skill's level and cap, or nothing for a combat or magic skill your jobs lack.
    std::optional<SkillNow> SkillOf(const SkillReading& reading, int id, const JobSample& jobs);

    uint16_t CraftCap(uint8_t rank);
    bool CraftAtCap(const CraftSkill& craft);
    // "45.3 / 60" from tenths at the craft's level, "~45.3 / 60" while they are not narrowed to one and "~45.0 / 60"
    // from tenths of another level.
    std::string CraftLevelText(const CraftSkill& craft, const SkillTenths& tenths);
    float CraftBarDone(const CraftSkill& craft, const SkillTenths& tenths); // full at the cap
}
