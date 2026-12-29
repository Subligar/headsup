#include "bar_skills.h"
#include "bar_job.h"
#include "game_packets.h"
#include "test.h"

#include <set>
#include <string>

using namespace headsup;

namespace
{
    // Phoenix's ids (data/enums): WAR 1, MNK 2, NIN 13; Sword 3, Great Axe 6, Katana 9, Evasion 29, Ninjutsu 39,
    // Fishing 48. The caps below are read from its data/skills.yaml.
    constexpr uint8_t kWar = 1, kMnk = 2, kNin = 13;
    constexpr int kSword = 3, kGreatAxe = 6, kKatana = 9, kEvasion = 29, kNinjutsu = 39, kFishing = 48;

    JobSample Jobs(uint8_t mainJob, uint8_t mainLevel, uint8_t subJob, uint8_t subLevel)
    {
        JobSample jobs;
        jobs.mainJob = mainJob;
        jobs.subJob  = subJob;
        jobs.mainLevel = jobs.syncedMainLevel = mainLevel;
        jobs.subLevel = jobs.syncedSubLevel = subLevel;
        return jobs;
    }
}

TEST(a_skills_cap_is_the_main_jobs_rank_at_the_main_level)
{
    const JobSample war = Jobs(kWar, 75, kNin, 37);
    CHECK_EQ(SkillCapOf(kSword, war).value_or(0), 250);    // WAR's B at 75
    CHECK_EQ(SkillCapOf(kGreatAxe, war).value_or(0), 276); // WAR's A+ at 75
    CHECK_EQ(SkillCapOf(kEvasion, war).value_or(0), 225);  // WAR's C at 75, over NIN's A at 37
}

TEST(a_skill_only_the_subjob_has_caps_at_the_subjobs_level)
{
    CHECK_EQ(SkillCapOf(kKatana, Jobs(kWar, 75, kNin, 37)).value_or(0), 114); // NIN's A+ at 37
}

TEST(a_synced_job_caps_at_the_level_it_is_held_to)
{
    JobSample war = Jobs(kWar, 75, kNin, 37);
    war.syncedMainLevel = 20;
    war.syncedSubLevel  = 10;
    CHECK_EQ(SkillCapOf(kSword, war).value_or(0), 60); // WAR's B at 20
}

TEST(a_skill_neither_job_has_has_no_cap_and_shows_nothing_whatever_its_gear_adds)
{
    const JobSample war = Jobs(kWar, 75, kMnk, 37);
    CHECK(!SkillCapOf(kNinjutsu, war).has_value());
    SkillReading reading;
    reading.combat[kNinjutsu] = 0x8000 | 5; // a +5 from gear
    CHECK(!SkillOf(reading, kNinjutsu, war).has_value());
}

TEST(a_combat_skills_word_is_its_level_with_the_cap_flag_on_top)
{
    const JobSample war = Jobs(kWar, 75, kNin, 37);
    SkillReading reading;
    reading.combat[kSword]    = 0x8000 | 93;
    reading.combat[kGreatAxe] = 80;
    CHECK(SkillOf(reading, kSword, war) == (SkillNow{93, 250, true}));
    CHECK(SkillOf(reading, kGreatAxe, war) == (SkillNow{80, 276, false}));
}

TEST(a_craft_word_is_its_rank_level_and_cap_flag)
{
    CHECK(CraftSkillOf((40 << 5) | 4) == (CraftSkill{4, 40, false}));
    CHECK(CraftSkillOf(0x8000 | (40 << 5) | 4) == (CraftSkill{4, 40, true}));
}

TEST(a_craft_caps_ten_levels_a_rank_and_is_never_lacked)
{
    CHECK_EQ(CraftCap(4), 50);
    const JobSample war = Jobs(kWar, 75, kNin, 37);
    SkillReading reading;
    reading.crafts[0] = (40 << 5) | 4; // Fishing
    CHECK(SkillOf(reading, kFishing, war) == (SkillNow{40, 50, false, 4}));
    reading.crafts[0] = 0;
    CHECK(SkillOf(reading, kFishing, war) == (SkillNow{0, 10, false, 0}));
    CHECK(CraftAtCap(CraftSkill{5, 60, true}));
    CHECK(!CraftAtCap(CraftSkill{7, 79, true})); // a specialization drop keeps the flag a level under the cap
}

TEST(every_skill_key_is_its_own_and_finds_its_id)
{
    std::set<std::string> keys;
    for (const SkillInfo& skill : Skills())
    {
        CHECK(keys.insert(skill.key).second);
        CHECK(SkillNamed(skill.key) == skill.id);
    }
    CHECK(SkillNamed("great_sword") == 4);
    CHECK(SkillNamed("cooking") == 56);
    CHECK(!SkillNamed("automaton_melee").has_value());
    CHECK(!SkillNamed("synergy").has_value());
}

namespace
{
    // WHM 3, BLM 4; Club 11, Staff 12, Healing Magic 33, Dark Magic 37. Ranks read from data/phoenix_skill_ranks.tsv:
    // WHM's Club 3, Staff 6 and Healing 1; BLM's Club 6 and Dark Magic 2; neither has Great Axe.
    constexpr uint8_t kWhm = 3, kBlm = 4;
    constexpr int kClub = 11, kStaff = 12, kHealing = 33, kDark = 37;

    std::string RankName(int id, const JobSample& jobs)
    {
        const std::optional<uint8_t> rank = SkillRankOf(id, jobs);
        return rank ? kSkillRankNames[*rank - 1] : "none";
    }
}

TEST(a_white_mages_club_is_b_plus_its_staff_c_plus_and_its_healing_a_plus)
{
    const JobSample whm = Jobs(kWhm, 75, kBlm, 37);
    CHECK_EQ(RankName(kClub, whm), "B+"); // BLM's C+ under it
    CHECK_EQ(RankName(kStaff, whm), "C+");
    CHECK_EQ(RankName(kHealing, whm), "A+");
}

TEST(a_skill_only_the_subjob_has_takes_the_subjobs_rank)
{
    CHECK_EQ(RankName(kDark, Jobs(kWhm, 75, kBlm, 37)), "A-");
}

TEST(a_skill_neither_job_has_has_no_rank)
{
    CHECK_EQ(RankName(kGreatAxe, Jobs(kWhm, 75, kBlm, 37)), "none");
}
