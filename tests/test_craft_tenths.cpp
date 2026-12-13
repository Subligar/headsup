#include "craft_tenths.h"
#include "test.h"

using namespace headsup;

namespace
{
    // By guild id, the server's skill id less 48 (data/enums/skill_type.yaml): smithing 50, cooking 56.
    constexpr int kSmithing = 2, kCooking = 8;
    constexpr uint32_t kYou = 1001;

    CraftTracker Tracked(CraftTenths smithing = {40, 0, 9}) // Smithing at 40, its tenths unknown unless given
    {
        CraftTenthsAll saved{};
        saved[kSmithing] = smithing;
        return CraftTracker(saved);
    }
    void Gain(CraftTracker& t, int tenths) { t.Heard({kYou, kSmithing, CraftChange::Gain, tenths}); }
    void Drop(CraftTracker& t, int tenths) { t.Heard({kYou, kSmithing, CraftChange::Drop, tenths}); }
    // The level the server names is never read.
    void Level(CraftTracker& t, int level, int craft = kSmithing) { t.Heard({kYou, craft, CraftChange::Level, level}); }
    Crafts SmithingAt(uint16_t level, uint8_t rank = 4, bool capped = false)
    {
        Crafts crafts{};
        crafts[kSmithing] = CraftSkill{rank, level, capped};
        return crafts;
    }
    bool Is(const CraftTracker& t, uint16_t level, uint8_t lowest, uint8_t highest)
    {
        return t.Tenths()[kSmithing] == CraftTenths{level, lowest, highest};
    }
}

TEST(a_gain_that_levels_up_starts_the_new_level_at_its_spare_tenths)
{
    CraftTracker t = Tracked();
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
    CraftTracker t = Tracked();
    for (int i = 0; i < 4; ++i)
        Gain(t, 1);
    CHECK(Is(t, 40, 4, 9));
    for (int i = 0; i < 5; ++i)
        Gain(t, 1);
    CHECK(Is(t, 40, 9, 9));
}

TEST(a_gain_the_tenths_cannot_hold_without_a_level_up_makes_them_unknown)
{
    CraftTracker t = Tracked({40, 9, 9});
    Gain(t, 1);
    CHECK(Is(t, 40, 0, 9));
}

TEST(a_known_craft_stays_exact_through_gains_and_level_ups)
{
    CraftTracker t = Tracked({40, 9, 9});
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
    CraftTracker t = Tracked({40, 1, 1});
    Drop(t, 1);
    CHECK(Is(t, 40, 0, 0));
    Drop(t, 1);
    Level(t, 39);
    CHECK(Is(t, 39, 9, 9));
}

TEST(a_craft_at_its_cap_is_exactly_its_level)
{
    CraftTracker t = Tracked();
    t.Seen(SmithingAt(60, 5, true)); // rank 5, Journeyman, caps at 60
    CHECK(Is(t, 60, 0, 0));
}

TEST(a_level_the_memory_does_not_share_makes_the_tenths_unknown)
{
    CraftTracker t = Tracked({40, 3, 3});
    t.Seen(SmithingAt(42));
    CHECK(Is(t, 42, 0, 9));
}

TEST(the_skills_packet_between_a_gain_and_its_level_message_keeps_the_gain)
{
    CraftTracker t = Tracked();
    Gain(t, 1);
    t.Seen(SmithingAt(41)); // the server sends 0x062 before the level message
    Level(t, 41);
    CHECK(Is(t, 41, 0, 0));
}

TEST(a_drop_under_the_cap_leaves_the_flag_on_and_the_craft_off_its_cap)
{
    CraftTracker t = Tracked({80, 0, 0});
    Drop(t, 1);
    Level(t, 79);
    t.Seen(SmithingAt(79, 7, true)); // rank 7, Artisan, caps at 80
    CHECK(Is(t, 79, 9, 9));
}

TEST(a_level_message_for_another_craft_or_with_nothing_before_it_changes_nothing)
{
    CraftTenthsAll saved{};
    saved[kSmithing] = {40, 0, 9};
    saved[kCooking]  = {30, 5, 5};
    CraftTracker t(saved);
    Gain(t, 2);
    Level(t, 31, kCooking);
    CHECK(t.Tenths()[kCooking] == (CraftTenths{30, 5, 5}));
    CHECK(Is(t, 40, 2, 9));
    CraftTracker quiet = Tracked({40, 4, 4});
    Level(quiet, 41);
    CHECK(Is(quiet, 40, 4, 4));
}

TEST(the_craft_skills_file_keeps_a_line_a_character)
{
    CraftTenthsAll mine{}, theirs{};
    mine[kSmithing]  = {45, 3, 3};
    theirs[kCooking] = {70, 0, 9};
    const CraftTenthsFile file{{kYou, mine}, {2002, theirs}};
    CHECK(CraftTenthsFileFrom(CraftTenthsFileText(file)) == file);

    const std::string good = "2002 0 0 9 0 0 9 45 3 3 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9\n";
    const std::string text = "abc\n"
                             "2003 0 0 9 0 0 9 45 3 3 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0\n" // 27 numbers
                             "2004 0 0 9 0 0 9 45 5 2 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9\n" // lowest over highest
                             "2005 0 0 9 0 0 9 45 3 10 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9 0 0 9\n" + // a tenth of 10
                             good;
    CraftTenthsAll kept{};
    kept[kSmithing] = {45, 3, 3};
    CHECK((CraftTenthsFileFrom(text) == CraftTenthsFile{{2002, kept}}));
}
