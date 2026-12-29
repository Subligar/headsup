#include "skill_tenths.h"
#include "test.h"

#include <algorithm>

using namespace headsup;

namespace
{
    // A craft's slot is its guild id, the server's skill id less 48 (data/enums/skill_type.yaml): smithing 50, cooking 56.
    constexpr int kSmithing = 2, kCooking = 8, kSmithingSkill = 50, kCookingSkill = 56;
    // Sword is skill 3, the third combat skill, so the third slot after the nine crafts; Club is 11.
    constexpr int kSword = 3, kClub = 11;
    constexpr size_t kSwordSlot = 9 + 2;
    constexpr uint32_t kYou = 1001;

    SkillTracker Tracked(SkillTenths smithing = {40, 0, 9}) // Smithing at 40, its tenths unknown unless given
    {
        SkillTenthsAll saved{};
        saved[kSmithing] = smithing;
        return SkillTracker(saved);
    }
    SkillTracker SwordAt(SkillTenths sword)
    {
        SkillTenthsAll saved{};
        saved[kSwordSlot] = sword;
        return SkillTracker(saved);
    }
    void Gain(SkillTracker& t, int tenths, int skill = kSmithingSkill) { t.Heard({kYou, skill, SkillChange::Gain, tenths}); }
    void Drop(SkillTracker& t, int tenths) { t.Heard({kYou, kSmithingSkill, SkillChange::Drop, tenths}); }
    // The level a craft's message names is never read.
    void Level(SkillTracker& t, int level, int skill = kSmithingSkill) { t.Heard({kYou, skill, SkillChange::Level, level}); }
    Crafts SmithingAt(uint16_t level, uint8_t rank = 4, bool capped = false)
    {
        Crafts crafts{};
        crafts[kSmithing] = CraftSkill{rank, level, capped};
        return crafts;
    }
    bool Is(const SkillTracker& t, uint16_t level, uint8_t lowest, uint8_t highest)
    {
        return t.Tenths()[kSmithing] == SkillTenths{level, lowest, highest};
    }
    bool SwordIs(const SkillTracker& t, uint16_t level, uint8_t lowest, uint8_t highest)
    {
        return t.Tenths()[kSwordSlot] == SkillTenths{level, lowest, highest};
    }
}

TEST(a_gain_that_levels_up_starts_the_new_level_at_its_spare_tenths)
{
    SkillTracker t = Tracked();
    Gain(t, 1);
    Level(t, 41);
    CHECK(Is(t, 41, 0, 0));
    t = Tracked();
    Gain(t, 3);
    Level(t, 41);
    CHECK(Is(t, 41, 0, 2));
}

TEST(gains_without_a_level_up_raise_the_floor_until_it_is_exact)
{
    SkillTracker t = Tracked();
    for (int i = 0; i < 4; ++i)
        Gain(t, 1);
    CHECK(Is(t, 40, 4, 9));
    for (int i = 0; i < 5; ++i)
        Gain(t, 1);
    CHECK(Is(t, 40, 9, 9));
}

TEST(a_gain_the_tenths_cannot_hold_without_a_level_up_makes_them_unknown)
{
    SkillTracker t = Tracked({40, 9, 9});
    Gain(t, 1);
    CHECK(Is(t, 40, 0, 9));
}

TEST(a_known_craft_stays_exact_through_gains_and_level_ups)
{
    SkillTracker t = Tracked({40, 9, 9});
    Gain(t, 3);
    Level(t, 41);
    CHECK(Is(t, 41, 2, 2));
    t = Tracked({40, 8, 8});
    Gain(t, 1);
    CHECK(Is(t, 40, 9, 9));
    Gain(t, 1);
    Level(t, 41);
    CHECK(Is(t, 41, 0, 0));
}

TEST(a_drop_lowers_the_tenths_and_one_past_the_level_takes_it_down)
{
    SkillTracker t = Tracked({40, 1, 1});
    Drop(t, 1);
    CHECK(Is(t, 40, 0, 0));
    Drop(t, 1);
    Level(t, 39);
    CHECK(Is(t, 39, 9, 9));
}

TEST(a_craft_at_its_cap_is_exactly_its_level)
{
    SkillTracker t = Tracked();
    t.Seen(SmithingAt(60, 5, true)); // rank 5, Journeyman, caps at 60
    CHECK(Is(t, 60, 0, 0));
}

TEST(a_level_the_memory_does_not_share_makes_the_tenths_unknown)
{
    SkillTracker t = Tracked({40, 3, 3});
    t.Seen(SmithingAt(42));
    CHECK(Is(t, 42, 0, 9));
}

TEST(the_skills_packet_between_a_gain_and_its_level_message_keeps_the_gain)
{
    SkillTracker t = Tracked();
    Gain(t, 1);
    t.Seen(SmithingAt(41)); // the server sends 0x062 before the level message
    Level(t, 41);
    CHECK(Is(t, 41, 0, 0));
}

TEST(a_drop_under_the_cap_leaves_the_flag_on_and_the_craft_off_its_cap)
{
    SkillTracker t = Tracked({80, 0, 0});
    Drop(t, 1);
    Level(t, 79);
    t.Seen(SmithingAt(79, 7, true)); // rank 7, Artisan, caps at 80
    CHECK(Is(t, 79, 9, 9));
}

TEST(a_level_message_for_another_craft_or_with_nothing_before_it_changes_nothing)
{
    SkillTenthsAll saved{};
    saved[kSmithing] = {40, 0, 9};
    saved[kCooking]  = {30, 5, 5};
    SkillTracker t(saved);
    Gain(t, 2);
    Level(t, 31, kCookingSkill);
    CHECK(t.Tenths()[kCooking] == (SkillTenths{30, 5, 5}));
    CHECK(Is(t, 40, 2, 9));
    SkillTracker quiet = Tracked({40, 4, 4});
    Level(quiet, 41);
    CHECK(Is(quiet, 40, 4, 4));
}

TEST(the_craft_skills_file_keeps_a_line_a_character)
{
    SkillTenthsAll mine{}, theirs{};
    mine[kSmithing]  = {45, 3, 3};
    theirs[kCooking] = {70, 0, 9};
    const SkillTenthsFile file{{kYou, mine}, {2002, theirs}};
    CHECK(SkillTenthsFileFrom(SkillTenthsFileText(file)) == file);

    const std::string good = "2002 0 0 9 0 0 9 45 3 3 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9\n";
    const std::string text = "abc\n"
                             "2003 0 0 9 0 0 9 45 3 3 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0\n" // 27 numbers
                             "2004 0 0 9 0 0 9 45 5 2 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9\n" // lowest over highest
                             "2005 0 0 9 0 0 9 45 3 10 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9\n" + // a tenth of 10
                             good;
    SkillTenthsAll kept{};
    kept[kSmithing] = {45, 3, 3};
    CHECK((SkillTenthsFileFrom(text) == SkillTenthsFile{{2002, kept}}));
}

TEST(a_combat_skills_tenths_narrow_from_its_gains)
{
    SkillTracker t = SwordAt({250, 0, 9});
    Gain(t, 3, kSword);
    CHECK(SwordIs(t, 250, 3, 9));
    Gain(t, 5, kSword);
    CHECK(SwordIs(t, 250, 8, 9));
    CHECK(Is(t, 0, 0, 9)); // Smithing untouched
}

TEST(a_level_message_sets_a_combat_skills_level_from_its_value)
{
    SkillTracker t = SwordAt({250, 7, 7});
    Gain(t, 5, kSword);
    Level(t, 251, kSword);
    CHECK(SwordIs(t, 251, 2, 2));
    t = SwordAt({250, 0, 9});
    Gain(t, 3, kSword);
    Level(t, 251, kSword);
    CHECK(SwordIs(t, 251, 0, 2));
}

// Skill-ups while HeadsUp was unloaded leave the tracked level behind; the server's level message puts it right.
TEST(a_level_message_not_one_above_a_known_level_forgets_the_tenths_and_a_fresh_skill_just_takes_it)
{
    SkillTracker t = SwordAt({250, 3, 3});
    Gain(t, 9, kSword);
    Level(t, 253, kSword);
    CHECK(SwordIs(t, 253, 0, 9));
    SkillTracker fresh;
    Gain(fresh, 2, kSword);
    Level(fresh, 251, kSword);
    CHECK(SwordIs(fresh, 251, 0, 9));
}

TEST(the_latest_skill_is_the_last_to_rise)
{
    SkillTracker t;
    CHECK(t.Latest() == 0);
    Gain(t, 1, kSword);
    CHECK(t.Latest() == kSword);
    Gain(t, 2, kClub);
    Level(t, 101, kClub);
    CHECK(t.Latest() == kClub);
    Gain(t, 1);
    CHECK(t.Latest() == kSmithingSkill);
    Drop(t, 1);
    Gain(t, 1, kSword);
    Drop(t, 1);
    CHECK(t.Latest() == kSword);
    // A failed synth that drops Smithing below a whole level: the level message after the drop is no rise.
    Drop(t, 4);
    Level(t, 44);
    CHECK(t.Latest() == kSword);
}

// As measured in game (2026-12-28, !zone 101): the login status reads 1 for about 3 s from the zone-out while your id
// stays the same, and the plugin stops tracking until the skills are yours again; then it asks for the same character.
TEST(the_party_list_reads_you_only_as_the_character_you_zoned_in_as)
{
    constexpr uint32_t kOther = 1002;
    CHECK(PartyReadsYou(kYou, kYou)); // through a zone change the id stays the same
    CHECK(!PartyReadsYou(kYou, kOther)); // its slot still on the last character after another logs in
    CHECK(!PartyReadsYou(kYou, std::nullopt)); // no zone-in seen yet, nor the plugin's first read in game
    CHECK(!PartyReadsYou(0, kYou));
}

TEST(the_same_character_after_a_zone_change_keeps_its_tracker_and_another_starts_from_its_own_line)
{
    constexpr uint32_t kOther = 1002;
    SkillTenthsFile file;
    file[kYou][kSmithing]   = {40, 0, 9};
    file[kOther][kSmithing] = {12, 4, 4};
    int reads       = 0;
    const auto read = [&] {
        ++reads;
        return file;
    };
    SkillTracker t;
    t.For(kYou, read);
    CHECK(t.Of() == kYou && reads == 1 && Is(t, 40, 0, 9));
    Gain(t, 3, kSword);
    CHECK(t.Latest() == kSword);
    t.For(kYou, read); // in game again after the zone-in
    CHECK(reads == 1 && t.Latest() == kSword && t.Tenths() != SkillTracker(file[kYou]).Tenths());
    t.For(kOther, read);
    CHECK(t.Of() == kOther && reads == 2 && t.Latest() == kSkillNone && t.Tenths() == SkillTracker(file[kOther]).Tenths());
    t.For(kYou, read); // back to you: your saved line, your latest skill gone with the tracker
    CHECK(t.Of() == kYou && t.Latest() == kSkillNone && Is(t, 40, 0, 9));
    t.For(3003, read); // a character with no line
    CHECK(t.Tenths() == SkillTenthsAll{} && t.Latest() == kSkillNone);
}

TEST(a_line_with_only_crafts_still_reads_and_the_other_skills_are_unknown)
{
    const std::string crafts = "2002 0 0 9 0 0 9 45 3 3 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9\n";
    const SkillTenthsFile file = SkillTenthsFileFrom(crafts);
    CHECK(file.size() == 1);
    SkillTenthsAll kept{};
    kept[kSmithing] = {45, 3, 3};
    CHECK(file.at(2002) == kept);
    CHECK(kept[kSwordSlot] == (SkillTenths{0, 0, 9}));
}

TEST(the_file_reads_back_every_skills_tenths)
{
    SkillTenthsAll mine{};
    mine[kSmithing]  = {45, 3, 3};
    mine[kSwordSlot] = {251, 2, 2};
    const SkillTenthsFile file{{kYou, mine}};
    const std::string text = SkillTenthsFileText(file);
    CHECK(SkillTenthsFileFrom(text) == file);
    // The nine crafts' triples, then Hand-to-Hand's, Dagger's and Sword's.
    CHECK(text.starts_with("1001 0 0 9 0 0 9 45 3 3 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 251 2 2 "));
    CHECK(std::ranges::count(text, ' ') == 3 * 42);
}
