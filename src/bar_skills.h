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

    // Phoenix's skill IDs (data/enums/skill_type.yaml), 0 its own none. A pick of the main hand's skill is kMainWeapon,
    // of the last skill to rise kSkillAuto.
    constexpr int kSkillNone = 0, kMainWeapon = -1, kSkillAuto = -2, kEmptyHandSkill = 1; // an empty hand fights Hand-to-Hand
    constexpr const char* kMainWeaponKey = "weapon";
    constexpr const char* kSkillAutoKey  = "auto";
    // Ashita's combat skills are in skill ID order; its craft skills start at Fishing.
    constexpr int kCombatSkillCount = 48, kCraftSkillCount = 16;
    // A combat or magic skill's word: its level, gear and merits in it, and the cap flag on top (the game's blue).
    constexpr uint16_t kSkillValue = 0x7FFF;
    // charutils::BuildingCharSkillsTable: a skill neither job has is sent as its gear bonus with the cap flag, so
    // this catches only one with no bonus; one never raised is a plain 0.
    constexpr uint16_t kJobLacksSkill = kSkillCapped;
    constexpr int kCraftLevelsPerRank = 10;
    constexpr int kSkillBarSegments = 10; // a tenth of a level each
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
    // A pick's saved key and back: kSkillAutoKey, kMainWeaponKey or a skill's. nullptr for no pick.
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
    // Phoenix's ranks 1 to 12, rank 2 as players name it: its own table calls it "a".
    constexpr const char* kSkillRankNames[] = {"A+", "A-", "B+", "B", "B-", "C+", "C", "C-", "D", "E", "F", "G"};
    // The rank and level of a skill your jobs can't use.
    constexpr const char* kNoSkillMark = "\u2014";
    // The rank of the job whose cap SkillCapOf takes, from 1; nothing when neither job has the skill.
    std::optional<uint8_t> SkillRankOf(int id, const JobSample& jobs);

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
    // A combat or magic skill's level in memory, gear and merits in it, with the tenths of its base level, which no
    // level in memory can check: "252.3 / 269", rough as a craft's while not narrowed to one, whole while capped.
    std::string SkillLevelText(const SkillNow& skill, const SkillTenths& tenths);
    float SkillBarDone(const SkillNow& skill, const SkillTenths& tenths); // full while capped
    float CraftBarDone(const CraftSkill& craft, const SkillTenths& tenths); // full at the cap
}
