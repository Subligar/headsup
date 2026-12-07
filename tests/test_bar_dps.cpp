#include "bar_dps.h"
#include "test.h"

#include <string>
#include <vector>

using namespace headsup;

namespace
{
    constexpr uint32_t kYou = 1, kYourPet = 11, kBo = 2, kMob = 17000000;

    // You with your pet and Bo with none; you 100 at 0 s and 50 at 4 s, your pet 300 at 5 s, Bo 200 at 6 s, and a mob's
    // 999 at 6 s, which is no one's. The fight clock is 6 s.
    DamageMeter Fought()
    {
        DamageMeter meter;
        meter.SetFighters({{kYou, kYourPet, "You"}, {kBo, 0, "Bo"}}, false);
        meter.Add(0.0, kYou, 100);
        meter.Add(4.0, kYou, 50);
        meter.Add(5.0, kYourPet, 300);
        meter.Add(6.0, kBo, 200);
        meter.Add(6.0, kMob, 999);
        return meter;
    }

    std::string Joined(const std::vector<Span>& spans)
    {
        std::string text;
        for (const Span& s : spans)
            text += s.text;
        return text;
    }

    const std::vector<Span>& SpansOf(const std::vector<PartContent>& parts, WidgetPart part)
    {
        for (const PartContent& p : parts)
            if (p.part == part) return p.spans;
        static const std::vector<Span> none;
        return none;
    }
}

TEST(each_fighter_has_a_total_its_share_and_that_total_over_the_fight_clock_highest_first)
{
    const DamageMeter meter = Fought();
    CHECK(meter.Rows(true) ==
          (std::vector<DpsRow>{{"You", 450.0, 450.0 / 650.0, 450.0 / 6.0, true}, {"Bo", 200.0, 200.0 / 650.0, 200.0 / 6.0, false}}));
    // Without pets your 300 is out, and Bo is first.
    CHECK(meter.Rows(false) ==
          (std::vector<DpsRow>{{"Bo", 200.0, 200.0 / 350.0, 200.0 / 6.0, false}, {"You", 150.0, 150.0 / 350.0, 25.0, true}}));
}

TEST(totals_outlive_any_window_and_a_gap_over_the_idle_seconds_adds_no_time)
{
    DamageMeter meter = Fought();
    meter.Add(70.0, kYou, 100); // 64 s after Bo's hit: a new fight, and the clock stays 6 s
    CHECK(meter.Rows(true).at(0) == (DpsRow{"You", 550.0, 550.0 / 750.0, 550.0 / 6.0, true}));
    meter.Add(80.0, kYou, 50); // 10 s on
    CHECK(meter.Rows(true).at(0) == (DpsRow{"You", 600.0, 600.0 / 800.0, 600.0 / 16.0, true}));
    meter.Add(80.0 + kFightIdleSeconds, kBo, 100); // a gap of exactly the idle seconds still counts
    CHECK(meter.Rows(true).at(1) == (DpsRow{"Bo", 300.0, 300.0 / 900.0, 300.0 / (16.0 + kFightIdleSeconds), false}));
}

TEST(one_hit_alone_is_over_the_fewest_seconds)
{
    DamageMeter meter;
    meter.SetFighters({{kYou, 0, "You"}}, false);
    meter.Add(3.0, kYou, 90);
    CHECK(meter.Rows(true) == (std::vector<DpsRow>{{"You", 90.0, 1.0, 90.0 / kMinDpsSeconds, true}}));
}

TEST(a_reset_clears_the_totals_and_starts_the_clock_again)
{
    DamageMeter meter = Fought();
    meter.Reset();
    CHECK(meter.Rows(true).empty());
    meter.Add(10.0, kYou, 40);
    meter.Add(20.0, kYou, 40);
    CHECK(meter.Rows(true) == (std::vector<DpsRow>{{"You", 80.0, 1.0, 8.0, true}}));
}

TEST(a_fighter_who_left_keeps_their_row_and_no_one_elses_damage_counts)
{
    DamageMeter meter = Fought();
    meter.SetFighters({{kYou, 0, "You"}}, false); // your pet dismissed and Bo gone
    meter.Add(7.0, kYourPet, 1000);
    meter.Add(7.0, kBo, 1000);
    // Neither counts, nor moves the clock.
    CHECK(meter.Rows(true) ==
          (std::vector<DpsRow>{{"You", 450.0, 450.0 / 650.0, 450.0 / 6.0, true}, {"Bo", 200.0, 200.0 / 650.0, 200.0 / 6.0, false}}));
    // With no fighters, as while no DPS widget shows, nothing is kept.
    DamageMeter idle;
    idle.Add(1.0, kYou, 100);
    idle.SetFighters({{kYou, 0, "You"}}, false);
    CHECK(idle.Rows(true).empty());
}

TEST(the_meter_is_alone_in_a_party_or_in_an_alliance_by_its_fighters)
{
    DamageMeter meter;
    meter.SetFighters({{kYou, 0, "You"}}, false);
    CHECK(meter.Group() == DpsGroup::Alone);
    meter.SetFighters({{kYou, 0, "You"}, {kBo, 0, "Bo"}}, false);
    CHECK(meter.Group() == DpsGroup::Party);
    meter.SetFighters({{kYou, 0, "You"}, {kBo, 0, "Bo"}}, true);
    CHECK(meter.Group() == DpsGroup::Alliance);
}

TEST(the_dps_widget_shows_yours_over_the_groups_and_pops_out_each_fighter)
{
    const std::vector<DpsRow> rows = Fought().Rows(true);
    WidgetContent base;
    std::vector<PartContent> parts = DpsParts(rows, DpsGroup::Party, false, base);
    const std::vector<Span>& yours = SpansOf(parts, WidgetPart::DpsYou);
    CHECK_EQ(Joined(yours), "75 DPS");
    CHECK(yours.size() == 2 && yours[0].tone == Tone::Normal && yours[1].tone == Tone::Dim);
    const std::vector<Span>& party = SpansOf(parts, WidgetPart::DpsParty);
    CHECK_EQ(Joined(party), "Party 108"); // 650 over 6 s
    CHECK(party.size() == 2 && party[0].tone == Tone::Dim && party[1].tone == Tone::Normal);
    CHECK(base.figures && base.hasPopup);
    // Show Damage: the totals.
    parts = DpsParts(rows, DpsGroup::Party, true, base);
    CHECK_EQ(Joined(SpansOf(parts, WidgetPart::DpsYou)), "450 DMG");
    CHECK_EQ(Joined(SpansOf(parts, WidgetPart::DpsParty)), "Party 650");
    parts = DpsParts(rows, DpsGroup::Alliance, true, base);
    CHECK_EQ(Joined(SpansOf(parts, WidgetPart::DpsParty)), "Alliance 650");

    const PopupContent popup = DpsPopup(rows);
    CHECK_EQ(Joined(popup.title), "DPS");
    CHECK(popup.sections.size() == 1 && popup.sections[0].card == CardKind::DpsMembers);
    const PopupRow& grid = popup.sections[0].rows.at(0);
    CHECK(grid.header);
    std::vector<std::string> cells;
    for (size_t i = static_cast<size_t>(grid.columns); i < grid.cells.size(); ++i)
        cells.push_back(Joined(grid.cells[i].text));
    CHECK(cells == (std::vector<std::string>{"You", "450", "69%", "75", "Bo", "200", "31%", "33"}));

    // Alone, no group line; with no damage, no pop-out.
    WidgetContent alone;
    parts = DpsParts(rows, DpsGroup::Alone, false, alone);
    CHECK(SpansOf(parts, WidgetPart::DpsParty).empty());
    WidgetContent quiet;
    parts = DpsParts({}, DpsGroup::Party, false, quiet);
    CHECK_EQ(Joined(SpansOf(parts, WidgetPart::DpsYou)), "0 DPS");
    CHECK_EQ(Joined(SpansOf(parts, WidgetPart::DpsParty)), "Party 0");
    CHECK(!quiet.hasPopup && DpsPopup({}).sections.empty());
    // Figures are grouped, and only Bo's row is no reason to drop yours.
    WidgetContent big;
    parts = DpsParts({{"Bo", 12345.0, 1.0, 1234.4, false}}, DpsGroup::Party, true, big);
    CHECK_EQ(Joined(SpansOf(parts, WidgetPart::DpsYou)), "0 DMG");
    CHECK_EQ(Joined(SpansOf(parts, WidgetPart::DpsParty)), "Party 12,345");
}
