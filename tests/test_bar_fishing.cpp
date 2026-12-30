#include "bar_fishing.h"
#include "bar_look.h"
#include "bar_widgets.h"
#include "popup_layout.h"
#include "test.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

using namespace headsup;

namespace
{
    // The chances and lists here were worked by hand in test_fish_pool.cpp: at level 0 in West Ronfaure, Moat Carp is the
    // best skill-up at 42%, Bibikibo sells highest at 100 gil, and the zone's area has 7 catches.
    constexpr uint16_t kWestRonfaure = 100, kNoZone = 0, kBibikibo = 4314, kSalamander = 5126;
    constexpr uint16_t kEbisu = 17011;
    constexpr uint8_t kFullMoon = 4; // FishingMoon's

    const char* SomeNames(uint16_t item)
    {
        switch (item)
        {
        case kMoatCarp: return "Moat Carp";
        case kBibikibo: return "Bibikibo";
        default: return nullptr; // "Item N"
        }
    }

    struct Fishing
    {
        Settings settings;
        BarState state;
        Fishing(uint16_t zone = kWestRonfaure, int skill = 0)
        {
            settings.Widget(BarWidget::Fishing).on = true;
            state.angler   = Angler{zone, 0, 0, 0, 0, 0, skill, kFullMoon};
            state.itemName = SomeNames;
        }
        WidgetOptions& Options() { return settings.Widget(BarWidget::Fishing); }
        WidgetContent Widget() const { return BarWidgetContent(BarWidget::Fishing, state, settings); }
        std::map<std::string, std::string> typed;
        PopupContent Search(std::string text)
        {
            typed[kFindFishKey] = std::move(text);
            state.typed         = &typed;
            return Popup();
        }
        PopupContent Popup() const { return BarPopupContent(BarWidget::Fishing, state, settings); }
    };

    std::string Joined(const std::vector<Span>& spans)
    {
        std::string text;
        for (const Span& s : spans)
            text += s.text;
        return text;
    }

    const PopupSection* CardOf(const PopupContent& popup, CardKind card)
    {
        for (const PopupSection& section : popup.sections)
            if (section.card == card) return &section;
        return nullptr;
    }

    // Each line of a grid as its cells' text.
    std::vector<std::vector<std::string>> Lines(const PopupRow& grid)
    {
        std::vector<std::vector<std::string>> lines;
        for (size_t c = 0; c < grid.cells.size(); ++c)
        {
            if (c % static_cast<size_t>(grid.columns) == 0) lines.emplace_back();
            lines.back().push_back(Joined(grid.cells[c].text));
        }
        return lines;
    }

    std::vector<std::string> LineOf(const PopupRow& grid, const std::string& first)
    {
        for (const std::vector<std::string>& line : Lines(grid))
            if (line.front() == first) return line;
        return {};
    }

    // The column under the heading: a header's words serve only to find it.
    size_t ColumnOf(const PopupRow& grid, std::string_view heading)
    {
        for (size_t c = 0; c < static_cast<size_t>(grid.columns); ++c)
            if (Joined(grid.cells.at(c).text).starts_with(heading)) return c;
        throw test::Failure{"no column headed " + std::string(heading)};
    }

    // The cell under the heading on a grid's line, 0 being its heads.
    const PopupCell& CellOf(const PopupRow& grid, size_t line, std::string_view heading)
    {
        return grid.cells.at(line * static_cast<size_t>(grid.columns) + ColumnOf(grid, heading));
    }
}

TEST(the_fishing_widget_shows_the_best_skill_up_with_its_picture_and_the_count_here_once_its_design_has_it)
{
    Fishing f;
    WidgetContent w = f.Widget();
    // Moat Carp's 42% on 71% of the casts in its best zone outscores Hamsi's 40% on 74%.
    CHECK_EQ(Joined(w.title), "Moat Carp 42%");
    CHECK_EQ(w.title.front().item, kMoatCarp);
    CHECK(w.subtitle.empty() && !w.idle && w.hasPopup);
    f.Options().design = DesignFrom(BarWidget::Fishing, "best | here");
    CHECK_EQ(Joined(f.Widget().subtitle), "7 here");
}

TEST(the_fishing_pop_out_lists_the_fish_here_and_the_best_skill_ups_by_score)
{
    const PopupContent popup = Fishing().Popup();
    CHECK_EQ(Joined(popup.title), "Fishing");
    CHECK(popup.sections.size() == 3 && popup.sections[0].card == CardKind::FishingFind &&
          popup.sections[1].card == CardKind::FishingHere && popup.sections[2].card == CardKind::FishingSkillUp);
    CHECK_EQ(popup.sections[1].heading, "Fish in Current Zone");
    CHECK(CardOf(popup, CardKind::FishingSkillUp)->rows.at(0).header);
    // The catch, its level, chance, price, bait then lure, and its best rod.
    const PopupRow& here = CardOf(popup, CardKind::FishingHere)->rows.at(0);
    CHECK(here.header);
    CHECK(LineOf(here, "Moat Carp") ==
          (std::vector<std::string>{"Moat Carp", "11", "42%", "10 gil", "0", "Item 17015", "Item 16998 +1"}));
    CHECK(LineOf(here, "Item 4469") ==
          (std::vector<std::string>{"Item 4469", "31", "17%", "100 gil", "0", "Item 17381", "Item 17400 +5"})); // its power 3 lure, 75 over the baits' 65
    // An item: the Rusty Bucket, 50 gil.
    CHECK(LineOf(here, "Item 90") == (std::vector<std::string>{"Item 90", "-", "-", "50 gil", "-", "Any", "Any bait"}));
    CHECK_EQ(here.cells.at(static_cast<size_t>(here.columns)).item, 90); // its picture
}

TEST(each_zone_shows_its_hook_chance_and_every_zone_tied_for_the_best_is_gold)
{
    // Bastok Markets, Bibiki Bay and Davoi: 1/2, 1/2 and 1/4 of the bites. The card shows one zone.
    FishRow carp{kMoatCarp, 11, true, 42, 10, {235, 4, 149}, {{16998, 3}}, {}, 0, {0.5, 0.5, 0.25}, {}};
    const auto where = [&](std::vector<FishRow> rows) {
        const PopupContent popup = FishingPopup({}, std::move(rows), {}, "", FishBaits::Strongest, {}, 0, nullptr, {});
        return CellOf(CardOf(popup, CardKind::FishingSkillUp)->rows.at(0), 1, "Where").text;
    };
    CHECK(where({carp}) == (std::vector<Span>{Colored("Bastok Markets (50%)", kStarColor), Text(" +2", Tone::Dim)}));
    // Ties past the most shown are counted with the rest, not shown.
    carp.zones = {235, 4, 149, 4, 149};
    carp.hooks = {0.5, 0.5, 0.5, 0.25, 0.004};
    CHECK(Joined(where({carp})) == "Bastok Markets (50%) +4");
    // A share that rounds to none still shows.
    carp.hooks = {0.004, 0.003, 0.002, 0.002, 0.001};
    CHECK(Joined(where({carp})) == "Bastok Markets (<1%) +4");
}

TEST(a_where_cell_that_cut_its_zones_lists_them_all_in_its_tip_the_tied_best_in_gold)
{
    using Lines = std::vector<std::vector<Span>>;
    FishRow carp{kMoatCarp, 11, true, 42, 10, {235, 4, 149, 4, 149}, {{16998, 3}}, {}, 0, {0.5, 0.5, 0.25, 0.25, 0.004}, {}};
    const auto skillUpTip = [](const FishRow& row) {
        const PopupContent popup = FishingPopup({}, {row}, {}, "", FishBaits::Strongest, {}, 0, nullptr, {});
        return CellOf(CardOf(popup, CardKind::FishingSkillUp)->rows.at(0), 1, "Where").tip;
    };
    const Lines every{{Colored("Bastok Markets (50%)", kStarColor)}, {Colored("Bibiki Bay (50%)", kStarColor)},
        {Text("Davoi (25%)", Tone::Dim)}, {Text("Bibiki Bay (25%)", Tone::Dim)}, {Text("Davoi (<1%)", Tone::Dim)}};
    CHECK(skillUpTip(carp) == every);
    // A cell that shows every zone has none; two tied for the best show one, so they have one.
    FishRow shown = carp;
    shown.zones.resize(1);
    shown.hooks.resize(1);
    CHECK(skillUpTip(shown).empty());
    shown.zones = {235, 4};
    shown.hooks = {0.5, 0.5};
    CHECK(skillUpTip(shown) == (Lines{{Colored("Bastok Markets (50%)", kStarColor)}, {Colored("Bibiki Bay (50%)", kStarColor)}}));
    // Find a Fish shows one too.
    const PopupContent found = FishingPopup({}, {}, {carp}, "carp", FishBaits::Strongest, {}, 0, nullptr, {});
    CHECK(CellOf(CardOf(found, CardKind::FishingFind)->rows.at(1), 1, "Where").tip == every);
}

TEST(a_rod_cells_tip_lists_every_rod_that_never_snaps_or_breaks_the_cells_own_in_gold)
{
    constexpr uint16_t kHalcyon = 17015, kComposite = 17381;
    const FishRow carp{kMoatCarp, 11, true, 42, 10, {}, {{16998, 3}}, {kHalcyon}, 0, {}, {kHalcyon, kEbisu, kComposite}};
    FishRow risky = carp;
    risky.item     = kBibikibo;
    risky.safeRods = {};
    const FishRow bucket{90, 1, true, 0, 50, {}, {}, {}, 0, {}, {}};
    const PopupContent popup = FishingPopup({carp, risky, bucket}, {}, {}, "", FishBaits::Strongest, {}, 0, SomeNames, {});
    const PopupRow& here = CardOf(popup, CardKind::FishingHere)->rows.at(0);
    const auto tipOf = [&](size_t line) { return CellOf(here, line, "Rod").tip; };
    CHECK(tipOf(1) == (std::vector<std::vector<Span>>{{Colored("Item 17015", kStarColor)}, {Text("Item 17011", Tone::Dim)},
                          {Text("Item 17381", Tone::Dim)}}));
    // No rod is safe: the best in gold, then one dim line. An item takes any rod: none.
    CHECK(tipOf(2).size() == 2 && tipOf(2)[0] == ListOf(Colored("Item 17015", kStarColor)) && tipOf(2)[1].size() == 1 &&
          tipOf(2)[1][0].tone == Tone::Dim);
    CHECK(tipOf(3).empty());
}

TEST(a_rod_cell_shows_the_best_rod_and_counts_the_rest_its_tip_lists_them_all_in_gold)
{
    constexpr uint16_t kHalcyon = 17015, kComposite = 17381;
    const FishRow carp{kMoatCarp, 11, true, 42, 10, {}, {{16998, 3}}, {kEbisu, kHalcyon}, 0, {}, {kHalcyon, kComposite}};
    const PopupContent popup = FishingPopup({carp}, {}, {}, "", FishBaits::Strongest, {}, 0, SomeNames, {});
    const PopupCell& rod     = CellOf(CardOf(popup, CardKind::FishingHere)->rows.at(0), 1, "Rod");
    CHECK(rod.text == (std::vector<Span>{Text("Item 17011", Tone::Dim), Text(" +1", Tone::Dim)}));
    // Every best rod in gold, safe or not, then the other safe ones.
    CHECK(rod.tip == (std::vector<std::vector<Span>>{{Colored("Item 17011", kStarColor)}, {Colored("Item 17015", kStarColor)},
                         {Text("Item 17381", Tone::Dim)}}));
}

TEST(a_bait_cell_shows_the_best_bait_and_counts_the_rest_its_tip_lists_baits_then_lures)
{
    const PopupContent popup = Fishing().Popup();
    const PopupRow& here     = CardOf(popup, CardKind::FishingHere)->rows.at(0);
    const auto carp = std::ranges::find_if(here.cells, [](const PopupCell& c) { return Joined(c.text) == "Moat Carp"; });
    const PopupCell& bait = *(carp + 6);
    CHECK(bait.text == (std::vector<Span>{Colored("Item 16998", kStarColor), Text(" +1", Tone::Dim)}));
    // One a line: the baits in the theme's text color, then the lures in its heading color, the best in gold.
    CHECK(bait.tip == (std::vector<std::vector<Span>>{{Colored("Item 16998", kStarColor)}, {Text("Item 17002", Tone::Heading)}}));
    // A lone bait has no tip; an item, any bait, none.
    const FishRow lone{kMoatCarp, 11, true, 42, 10, {}, {{16998, 3}}, {}, 0, {}, {}};
    const FishRow bucket{90, 1, true, 0, 50, {}, {}, {}, 0, {}, {}};
    const PopupContent two = FishingPopup({lone, bucket}, {}, {}, "", FishBaits::Strongest, {}, 0, SomeNames, {});
    const PopupRow& rows   = CardOf(two, CardKind::FishingHere)->rows.at(0);
    CHECK(CellOf(rows, 1, "Bait").text == ListOf(Colored("Item 16998", kStarColor)));
    CHECK(CellOf(rows, 1, "Bait").tip.empty() && CellOf(rows, 2, "Bait").tip.empty());
}

TEST(a_legendary_rod_you_own_comes_before_the_best_rod)
{
    Fishing f;
    f.state.legendaryRods = {kEbisu};
    CHECK_EQ(LineOf(CardOf(f.Popup(), CardKind::FishingHere)->rows.at(0), "Moat Carp").at(5), "Item 17011 +1");
}

TEST(finding_a_fish_lists_those_whose_names_hold_the_text_whatever_the_case)
{
    Fishing f;
    // With nothing typed the card is its search box alone.
    const PopupContent blank           = f.Popup();
    const std::vector<PopupRow>& empty = CardOf(blank, CardKind::FishingFind)->rows;
    CHECK(empty.size() == 1 && empty[0].kind == RowKind::Input && empty[0].input == kFindFishKey);
    const PopupContent popup = f.Search("CaRp");
    const std::vector<PopupRow>& rows = CardOf(popup, CardKind::FishingFind)->rows;
    CHECK(rows.size() == 2 && rows[0].kind == RowKind::Input && rows[1].header);
    CHECK_EQ(Lines(rows[1]).size(), 2u); // the header and Moat Carp: the others' stub names are "Item N"
    // Nothing by that name: one line.
    const PopupContent nothing        = f.Search("zzz");
    const std::vector<PopupRow>& none = CardOf(nothing, CardKind::FishingFind)->rows;
    CHECK(none.size() == 2 && none[1].kind == RowKind::Line);
}

TEST(the_fishing_setting_lists_every_bait)
{
    Fishing f;
    f.Options().fishingBaits = FishBaits::All;
    const PopupContent popup = f.Popup();
    const PopupRow& here     = CardOf(popup, CardKind::FishingHere)->rows.at(0);
    CHECK_EQ(LineOf(here, "Moat Carp").at(6), "Item 16998 +2");
    const auto carp = std::ranges::find_if(here.cells, [](const PopupCell& c) { return Joined(c.text) == "Moat Carp"; });
    CHECK((carp + 6)->tip == (std::vector<std::vector<Span>>{{Colored("Item 16998", kStarColor)}, {Text("Item 17396", Tone::Normal)},
                                {Text("Item 17002", Tone::Heading)}}));
}

namespace
{
    constexpr uint16_t kSardine = 4360, kHamsi = 5449, kGreedie = 4500, kCrayfish = 4472, kCopperFrog = 4515;

    // The fish of a card's grid, top to bottom.
    std::vector<std::string> FishOf(const PopupContent& popup, CardKind card)
    {
        std::vector<std::string> fish;
        for (const std::vector<std::string>& line : Lines(CardOf(popup, card)->rows.back()))
            fish.push_back(line.front());
        fish.erase(fish.begin()); // its titles
        return fish;
    }
    std::vector<std::string> Named(std::initializer_list<uint16_t> items)
    {
        std::vector<std::string> names;
        for (const uint16_t item : items)
            names.push_back(CatchName(SomeNames, item));
        return names;
    }
    const PopupCell& TitleOf(const PopupContent& popup, CardKind card, std::string_view heading)
    {
        return CellOf(CardOf(popup, card)->rows.back(), 0, heading);
    }
    // A press on the title of the card's column, as the widget's pop-out shows it now.
    bool PressTitle(Fishing& f, CardKind card, std::string_view heading, PanelWidget widget = BarWidget::Fishing)
    {
        const std::string press = TitleOf(BarPopupContent(widget, f.state, f.settings), card, heading).press;
        return ApplyPopupPress(f.settings, press, Nation::None);
    }
    constexpr const char* kLevel = "Level", *kChance = "Skill-Up", *kSell = "Vendor";
}

TEST(clicking_a_cards_column_titles_sorts_it_by_them_in_the_order_clicked)
{
    // At level 0 the best skill-ups sell for: Bibikibo 100, Copper Frog 20, Moat Carp and Crayfish 10, Sardine and
    // Greedie 8, Hamsi 7. Their levels: Crayfish 7, Bibikibo 8, Sardine and Hamsi 9, Moat Carp 11, Greedie 14,
    // Copper Frog 16. With nothing clicked: by score, ties by it too.
    Fishing f;
    const std::vector<std::string> here = FishOf(f.Popup(), CardKind::FishingHere);
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) ==
          Named({kMoatCarp, kHamsi, kCrayfish, kGreedie, kCopperFrog, kBibikibo, kSardine}));
    // Vendor, best first.
    CHECK(PressTitle(f, CardKind::FishingSkillUp, kSell));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) ==
          Named({kBibikibo, kCopperFrog, kMoatCarp, kCrayfish, kGreedie, kSardine, kHamsi}));
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kSell).text), std::string("Vendor 1") + kSortedDown);
    // Then Level breaks its ties, the lowest first.
    CHECK(PressTitle(f, CardKind::FishingSkillUp, kLevel));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) ==
          Named({kBibikibo, kCopperFrog, kCrayfish, kMoatCarp, kSardine, kGreedie, kHamsi}));
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kLevel).text), std::string("Level 2") + kSortedUp);
    // A second click on Vendor flips it, the cheapest first.
    CHECK(PressTitle(f, CardKind::FishingSkillUp, kSell));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) ==
          Named({kHamsi, kSardine, kGreedie, kCrayfish, kMoatCarp, kCopperFrog, kBibikibo}));
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kSell).text), std::string("Vendor 1") + kSortedUp);
    // A third takes it out, and Level leads, the score breaking its ties.
    CHECK(PressTitle(f, CardKind::FishingSkillUp, kSell));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) ==
          Named({kCrayfish, kBibikibo, kHamsi, kSardine, kMoatCarp, kGreedie, kCopperFrog}));
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kSell).text), "Vendor");
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kLevel).text), std::string("Level 1") + kSortedUp);
    // The other cards keep their own order.
    CHECK(FishOf(f.Popup(), CardKind::FishingHere) == here);
    // Their own clicks sort them: Fish in Current Zone by its highest chance, Find a Fish too.
    CHECK(PressTitle(f, CardKind::FishingHere, kChance));
    CHECK_EQ(FishOf(f.Popup(), CardKind::FishingHere).front(), "Moat Carp");
    f.Search("i");
    CHECK(PressTitle(f, CardKind::FishingFind, kSell) && PressTitle(f, CardKind::FishingFind, kSell));
    const PopupContent found = f.Popup();
    CHECK_EQ(Joined(TitleOf(found, CardKind::FishingFind, kSell).text), std::string("Vendor 1") + kSortedUp);
    CHECK(f.Options().fishingSorts[static_cast<size_t>(FishCard::SkillUps)] == std::vector<FishSortKey>{{FishColumn::Level}});
    // The name, zone, rod and bait titles take no press.
    for (const char* heading : {"Name", "Where", "Rod", "Bait"})
        CHECK(TitleOf(found, CardKind::FishingFind, heading).press.empty());
}

TEST(each_fishing_widget_copy_keeps_its_own_sort)
{
    Fishing f;
    const PanelWidget copy = *CloneWidget(f.settings, BarWidget::Fishing);
    f.settings.Widget(copy).on = true;
    CHECK(PressTitle(f, CardKind::FishingSkillUp, kSell, copy));
    CHECK(f.Options().fishingSorts == WidgetOptions{}.fishingSorts);
    CHECK(f.settings.Widget(copy).fishingSorts[static_cast<size_t>(FishCard::SkillUps)] ==
          std::vector<FishSortKey>{{FishColumn::Sell}});
    // A press naming no Fishing widget, card or column changes nothing.
    const std::string fishing = std::string(kFishSortPress) + std::to_string(SlotOf(BarWidget::Fishing));
    CHECK(ApplyPopupPress(f.settings, fishing + " 0 1", Nation::None));
    for (const std::string& press : {std::string(kFishSortPress) + "0 0 1", std::string(kFishSortPress) + "999 0 1",
             fishing + " 3 1", fishing + " 0 5", fishing + " 0 1x", fishing + " 0"})
        CHECK(!ApplyPopupPress(f.settings, press, Nation::None));
}

TEST(a_fish_the_npcs_will_not_buy_shows_no_price)
{
    // At level 7 the level 18 fish are the best, one of them sold to no NPC.
    const PopupContent popup = Fishing(kWestRonfaure, 7).Popup();
    CHECK_EQ(LineOf(CardOf(popup, CardKind::FishingSkillUp)->rows.at(0), "Item " + std::to_string(kSalamander)).at(3), "-");
}

TEST(capped_the_fishing_widget_has_no_skill_up_and_takes_no_room_where_there_is_no_fishing)
{
    Fishing capped;
    capped.Options().design    = DesignFrom(BarWidget::Fishing, "best | here");
    capped.state.fishingCapped = true;
    CHECK_EQ(Joined(capped.Widget().title), "7 here"); // the count moves up
    const PopupContent popup     = capped.Popup();
    const PopupSection* skillUps = CardOf(popup, CardKind::FishingSkillUp);
    CHECK(skillUps->rows.size() == 1 && skillUps->rows[0].kind == RowKind::Line);
    CHECK(!capped.Widget().idle);

    Fishing dry(kNoZone); // no zone, so no fishing
    CHECK(CardOf(dry.Popup(), CardKind::FishingHere) == nullptr);
    CHECK(!dry.Widget().idle);
    dry.state.fishingCapped = true;
    CHECK(dry.Widget().idle);
}

TEST(with_a_bait_and_a_rod_picked_the_fishing_lists_keep_what_they_catch_and_show_them)
{
    // In West Ronfaure 16998 hooks only Moat Carp; the Composite Fishing Rod stands in for its Halcyon Rod.
    Fishing f;
    f.Options().fishingBait = 16998;
    f.Options().fishingRod  = 17381;
    f.Options().design      = DesignFrom(BarWidget::Fishing, "best | here");
    const PopupContent popup = f.Popup();
    const PopupRow& here     = CardOf(popup, CardKind::FishingHere)->rows.at(0);
    CHECK_EQ(Lines(here).size(), 2u);
    CHECK(LineOf(here, "Moat Carp") == (std::vector<std::string>{"Moat Carp", "11", "42%", "10 gil", "0", "Item 17381", "Item 16998"}));
    CHECK_EQ(Joined(f.Widget().subtitle), "1 here");
}

TEST(the_best_zone_and_the_best_bait_show_in_gold)
{
    const PopupContent popup = Fishing().Popup();
    const PopupRow& skillUps = CardOf(popup, CardKind::FishingSkillUp)->rows.at(0);
    const auto carp = std::ranges::find_if(skillUps.cells, [](const PopupCell& c) { return Joined(c.text) == "Moat Carp"; });
    const size_t line = static_cast<size_t>(carp - skillUps.cells.begin()) / static_cast<size_t>(skillUps.columns);
    const std::vector<Span>& where = CellOf(skillUps, line, "Where").text;
    const std::vector<Span>& bait  = CellOf(skillUps, line, "Bait").text;
    const auto gold = [](const Span& span) { return span.tone == Tone::Own && span.argb == kStarColor; };
    CHECK(gold(where.front()) && !gold(where.back()));
    CHECK(gold(bait.front()) && bait.front().text == "Item 16998" && !gold(bait.back()));
}

TEST(a_lure_that_beats_every_bait_is_the_gold_one)
{
    constexpr uint16_t kBait = 17395, kLure = 17399;
    const FishRow hamsi{5449, 9, true, 40, 10, {kWestRonfaure}, {{kBait, 2, false}, {kLure, 3, true}}, {}, 0, {1.0}, {}};
    const PopupContent popup = FishingPopup({}, {hamsi}, {}, "", FishBaits::All, {}, SlotOf(BarWidget::Fishing), SomeNames, {});
    const std::vector<PopupCell>& cells = CardOf(popup, CardKind::FishingSkillUp)->rows.at(0).cells;
    CHECK(cells.at(cells.size() - 1).text == (std::vector<Span>{Colored("Item 17399", kStarColor), Text(" +1", Tone::Dim)}));
    CHECK(cells.at(cells.size() - 1).tip == (std::vector<std::vector<Span>>{{Text("Item 17395", Tone::Normal)},
                                                {Colored("Item 17399", kStarColor)}}));
}

TEST(best_skill_ups_has_no_score_cell_and_still_lists_the_best_score_first)
{
    Fishing f;
    const PopupContent popup = f.Popup();
    const PopupRow& skillUps = CardOf(popup, CardKind::FishingSkillUp)->rows.at(0);
    // 42 x 120 / 169 x (1 + 0.15 x 10 / 100 + 0.10) = 33.3 against Hamsi's 40 x 120 / 163 x (1 + 0.15 x 7 / 100 +
    // 0.10) = 32.7: Moat Carp leads the card's own order and the widget's line.
    const std::vector<std::vector<std::string>> lines = Lines(skillUps);
    CHECK_EQ(lines.at(1).at(0), "Moat Carp");
    CHECK(Joined(f.Widget().title).starts_with("Moat Carp "));
    for (const std::vector<std::string>& line : lines)
        CHECK(std::ranges::none_of(line, [](const std::string& cell) { return cell.starts_with("Score") || cell == "100"; }));
}

TEST(find_a_fish_lists_name_level_skill_up_vendor_others_where_rod_bait)
{
    // Moat Carp: level 11, 42%, 10 gil, no other fish on its bait; its zones, the Halcyon Rod, its bait and lure.
    const std::vector<std::string> carp = Lines(CardOf(Fishing().Search("carp"), CardKind::FishingFind)->rows.at(1)).at(1);
    CHECK_EQ(carp.size(), 8u);
    CHECK(std::vector<std::string>(carp.begin(), carp.begin() + 5) == (std::vector<std::string>{"Moat Carp", "11", "42%", "10 gil", "0"}));
    CHECK(carp[5].starts_with("West Ronfaure (71%)"));
    CHECK(carp[6] == "Item 17015" && carp[7] == "Item 16998 +1");
}

TEST(fish_here_lists_name_level_skill_up_vendor_others_rod_bait)
{
    const PopupContent popup = Fishing().Popup();
    CHECK(LineOf(CardOf(popup, CardKind::FishingHere)->rows.at(0), "Moat Carp") ==
          (std::vector<std::string>{"Moat Carp", "11", "42%", "10 gil", "0", "Item 17015", "Item 16998 +1"}));
}

TEST(best_skill_ups_lists_name_level_skill_up_vendor_others_where_rod_bait)
{
    // Four zones tie at 120 / 169, 16998 hooking no other fish there, items and monsters beside it: yours shows.
    const PopupContent popup = Fishing().Popup();
    CHECK(LineOf(CardOf(popup, CardKind::FishingSkillUp)->rows.at(0), "Moat Carp") ==
          (std::vector<std::string>{"Moat Carp", "11", "42%", "10 gil", "0", "West Ronfaure (71%) +16", "Item 17015", "Item 16998 +1"}));
}

TEST(find_a_fish_shows_one_zone_and_counts_the_rest_with_every_zone_in_its_tip)
{
    // Moat Carp is in 25 zones, four of them tied for the best at 71%: yours shows, a count with no word after it.
    const PopupContent popup = Fishing().Search("carp");
    const PopupCell& where   = CellOf(CardOf(popup, CardKind::FishingFind)->rows.at(1), 1, "Where");
    CHECK_EQ(Joined(where.text), "West Ronfaure (71%) +24");
    CHECK_EQ(where.tip.size(), 25u);
    CHECK(where.tip[0] == ListOf(Colored("West Ronfaure (71%)", kStarColor)) && where.tip[3].front().argb == kStarColor &&
          where.tip[4].front().tone == Tone::Dim);
}

namespace
{
    // The rods' names as the client's item files spell them.
    const char* RodNames(uint16_t item)
    {
        switch (item)
        {
        case 17011: return "Ebisu Fishing Rod";
        case 17015: return "Halcyon Rod";
        case 17381: return "Comp. Fishing Rod";
        default: return nullptr;
        }
    }
}

TEST(a_rods_name_drops_rod_and_the_games_short_forms_of_it)
{
    const std::pair<const char*, const char*> rods[] = {{"Ebisu Fishing Rod", "Ebisu"}, {"Judge's Rod", "Judge's"},
        {"Goldfish Basket", "Goldfish Basket"}, {"Hume Fishing Rod", "Hume"}, {"Halcyon Rod", "Halcyon"},
        {"Mithran Fish. Rod", "Mithran"}, {"Comp. Fishing Rod", "Comp."}, {"S.H. Fishing Rod", "S.H."},
        {"Clothespole", "Clothespole"}, {"Carbon Fish. Rod", "Carbon"}, {"Glass Fiber F. Rod", "Glass Fiber"},
        {"Lu Shang's F. Rod", "Lu Shang's"}, {"Tarutaru F. Rod", "Tarutaru"}, {"Fastwater F. Rod", "Fastwater"},
        {"Bamboo Fish. Rod", "Bamboo"}, {"Yew Fishing Rod", "Yew"}, {"Willow Fish. Rod", "Willow"},
        {"MMM Fishing Rod", "MMM"}, {"Lu Sh. F. Rod +1", "Lu Sh. +1"}, {"Ebisu F. Rod +1", "Ebisu +1"}};
    for (const auto& [name, shown] : rods)
        CHECK_EQ(ShortRod(name), shown);
    // The cell and its tip show the short names.
    const FishRow carp{kMoatCarp, 11, true, 42, 10, {}, {{16998, 3}}, {17015}, 0, {}, {17015, 17011, 17381}};
    const PopupContent popup = FishingPopup({carp}, {}, {}, "", FishBaits::Strongest, {}, 0, RodNames, {});
    const PopupCell& rod     = CellOf(CardOf(popup, CardKind::FishingHere)->rows.at(0), 1, "Rod");
    CHECK_EQ(Joined(rod.text), "Halcyon");
    CHECK(rod.tip == (std::vector<std::vector<Span>>{{Colored("Halcyon", kStarColor)}, {Text("Ebisu", Tone::Dim)}, {Text("Comp.", Tone::Dim)}}));
}

namespace
{
    // Fish numbered from 4400 up, which no test names, so each shows as "Item N".
    constexpr uint16_t kFirstFish = 4400;
    std::vector<FishRow> ManyFish(uint16_t count)
    {
        std::vector<FishRow> rows;
        for (uint16_t i = 0; i < count; ++i)
            rows.push_back(FishRow{static_cast<uint16_t>(kFirstFish + i), 11, true, 42, 10, {kWestRonfaure}, {{16998, 3}}, {}, 0, {1.0}, {}});
        return rows;
    }
    PopupLayout LaidOut(const PopupContent& popup, float room)
    {
        const auto measure = [](const Span& span, PopupFont font) {
            const float height = font == PopupFont::Title ? 24.0f : 18.0f;
            return TextSize{8.0f * static_cast<float>(span.text.size()), height, 0.3f * height, height - 1.0f};
        };
        return LayoutPopup(popup, MetricsFor(45, BarShape::Pills), false, measure, room);
    }
    // How many times the text is drawn.
    size_t Shown(const PopupLayout& l, const std::string& text)
    {
        return static_cast<size_t>(std::ranges::count_if(l.pieces, [&](const PopupPiece& p) { return p.span.text == text; }));
    }
    constexpr float kTallRoom = 1000.0f, kShortRoom = 500.0f; // the short one too low for a card of 20 lines
    std::array<size_t, kFishCardCount> ScrolledPast(FishCard card, size_t lines)
    {
        std::array<size_t, kFishCardCount> scrolled{};
        scrolled[static_cast<size_t>(card)] = lines;
        return scrolled;
    }
}

TEST(best_skill_ups_shows_eight_fish_and_scrolls_the_rest)
{
    const PopupLayout l = LaidOut(FishingPopup({}, ManyFish(14), {}, "", FishBaits::Strongest, {}, 0, nullptr, {}), kTallRoom);
    // The heads stay over the first eight fish; the last six wait under the scroll.
    CHECK(Shown(l, "Name") == 1 && Shown(l, "Item 4400") == 1 && Shown(l, "Item 4407") == 1 && Shown(l, "Item 4408") == 0 &&
          Shown(l, "Item 4413") == 0);
    CHECK(l.scrolls.size() == 1 && l.scrolls.front().key == kSkillUpsKey && l.scrolls.front().most == 6);
}

TEST(fish_here_shows_eight_and_scrolls_the_rest)
{
    // No skill-ups, so the only scroll is the catches'.
    const PopupLayout l = LaidOut(FishingPopup(ManyFish(12), {}, {}, "", FishBaits::Strongest, {}, 0, nullptr, {}), kTallRoom);
    CHECK(Shown(l, "Item 4400") == 1 && Shown(l, "Item 4407") == 1 && Shown(l, "Item 4408") == 0);
    CHECK(l.scrolls.size() == 1 && l.scrolls.front().key == kFishHereKey && l.scrolls.front().most == 4);
    const PopupLayout down = LaidOut(
        FishingPopup(ManyFish(12), {}, {}, "", FishBaits::Strongest, {}, 0, nullptr, ScrolledPast(FishCard::Here, 2)), kTallRoom);
    CHECK(Shown(down, "Item 4401") == 0 && Shown(down, "Item 4402") == 1 && Shown(down, "Item 4409") == 1 && Shown(down, "Item 4410") == 0);
}

TEST(find_a_fish_scrolls_one_fish_a_row)
{
    // Too short a room for 20 lines: without the scroll they would be set side by side, a heading over each group.
    const PopupLayout l = LaidOut(FishingPopup({}, {}, ManyFish(20), "item", FishBaits::Strongest, {}, 0, nullptr, {}), kShortRoom);
    CHECK(Shown(l, "Name") == 1 && Shown(l, "Item 4400") == 1 && Shown(l, "Item 4407") == 1 && Shown(l, "Item 4408") == 0);
    CHECK(l.scrolls.size() == 1 && l.scrolls.front().key == FoundFishKey("item") && l.scrolls.front().most == 12);
    const PopupLayout down = LaidOut(
        FishingPopup({}, {}, ManyFish(20), "item", FishBaits::Strongest, {}, 0, nullptr, ScrolledPast(FishCard::Find, 3)), kShortRoom);
    CHECK(Shown(down, "Item 4402") == 0 && Shown(down, "Item 4403") == 1 && Shown(down, "Item 4410") == 1 && Shown(down, "Item 4411") == 0);
}

TEST(fishing_lists_of_eight_show_whole_without_a_scroll)
{
    const PopupLayout l =
        LaidOut(FishingPopup(ManyFish(8), ManyFish(8), ManyFish(8), "item", FishBaits::Strongest, {}, 0, nullptr, {}), kTallRoom);
    CHECK(Shown(l, "Item 4400") == 3 && Shown(l, "Item 4407") == 3 && l.scrolls.empty());
}

TEST(each_fishing_list_is_scrolled_by_its_own_key)
{
    Fishing f;
    const std::map<std::string, size_t> scrolled{{FoundFishKey("i"), 1}, {kFishHereKey, 2}, {kSkillUpsKey, 3}};
    f.state.scrolled         = &scrolled;
    const PopupContent popup = f.Search("i");
    const PopupRow& found = CardOf(popup, CardKind::FishingFind)->rows.at(1), &here = CardOf(popup, CardKind::FishingHere)->rows.at(0),
                   &best = CardOf(popup, CardKind::FishingSkillUp)->rows.at(0);
    CHECK(found.scroll == FoundFishKey("i") && found.scrolled == 1);
    CHECK(here.scroll == kFishHereKey && here.scrolled == 2);
    CHECK(best.scroll == kSkillUpsKey && best.scrolled == 3);
    // Another search is scrolled by itself: one not scrolled yet starts at the top.
    CHECK(CardOf(f.Search("o"), CardKind::FishingFind)->rows.at(1).scrolled == 0);
}

namespace
{
    // Each card's grid, Find a Fish's once something is typed.
    std::vector<const PopupRow*> Grids(const PopupContent& popup)
    {
        return {&CardOf(popup, CardKind::FishingFind)->rows.at(1), &CardOf(popup, CardKind::FishingHere)->rows.at(0),
            &CardOf(popup, CardKind::FishingSkillUp)->rows.at(0)};
    }
}


namespace
{
    // What the auction house's price histories said, as the extras hand it: Moat Carp's sales a day as a test sets
    // them, Sardine looked at and never sold, the rest never looked at.
    double carpPerDay = 4.0;
    std::optional<ItemPrice> SomePrices(uint16_t item)
    {
        switch (item)
        {
        case kMoatCarp: return ItemPrice{300, 200, 450, 12, carpPerDay, true, "12/28 15:04"};
        case kBibikibo: return ItemPrice{1500, 1500, 1500, 1, 0.5, false, "12/27 09:30"};
        case kHamsi: return ItemPrice{100, 90, 110, 3, 1.0, false, "12/27 09:31"};
        case kSardine: return ItemPrice{0, 0, 0, 0, 0.0, false, "12/26 10:00"};
        default: return std::nullopt;
        }
    }
    Fishing Priced()
    {
        Fishing f;
        f.state.ahPrice = SomePrices;
        return f;
    }
}

TEST(pressing_a_sorted_heading_sorts_by_its_own_column_whatever_columns_stand_before_it)
{
    Fishing f = Priced();
    f.Search("i");
    const std::pair<const char*, FishColumn> sorted[] = {{"Level", FishColumn::Level}, {"Skill-Up", FishColumn::Chance},
        {"Vendor", FishColumn::Sell}, {"AH", FishColumn::Ah}, {"Others", FishColumn::Others}};
    for (const auto& [card, kind] : {std::pair{CardKind::FishingFind, FishCard::Find}, std::pair{CardKind::FishingHere, FishCard::Here},
             std::pair{CardKind::FishingSkillUp, FishCard::SkillUps}})
        for (const auto& [heading, column] : sorted)
        {
            CHECK(PressTitle(f, card, heading));
            CHECK(f.Options().fishingSorts[static_cast<size_t>(kind)] == std::vector<FishSortKey>{{column}});
            CHECK(PressTitle(f, card, heading) && PressTitle(f, card, heading)); // flipped, then gone
        }
}

TEST(the_level_skill_up_vendor_ah_and_others_columns_are_centered_heading_and_cells)
{
    Fishing f = Priced();
    const PopupContent popup = f.Search("i");
    for (const PopupRow* grid : Grids(popup))
        for (size_t c = 0; c < grid->cells.size(); ++c)
        {
            const std::string heading = Joined(grid->cells.at(c % static_cast<size_t>(grid->columns)).text);
            const bool centered = heading == "Level" || heading == "Skill-Up" || heading == "Vendor" || heading == "AH" || heading == "Others";
            CHECK(grid->cells[c].align == (centered ? Align::Center : Align::Left));
        }
}

TEST(the_level_skill_up_vendor_and_ah_headings_carry_a_tip_and_name_and_others_carry_none)
{
    Fishing f = Priced();
    const PopupContent popup = f.Search("i");
    for (const PopupRow* grid : Grids(popup))
    {
        for (const char* heading : {"Level", "Skill-Up", "Vendor", "AH"})
            CHECK(!CellOf(*grid, 0, heading).tip.empty());
        for (const char* heading : {"Name", "Others"})
            CHECK(CellOf(*grid, 0, heading).tip.empty());
    }
}

TEST(the_auction_column_stands_between_vendor_and_others_on_every_card)
{
    Fishing f = Priced();
    const PopupContent popup = f.Search("i");
    for (const PopupRow* grid : Grids(popup))
        CHECK(ColumnOf(*grid, "AH") == ColumnOf(*grid, "Vendor") + 1 && ColumnOf(*grid, "Others") == ColumnOf(*grid, "AH") + 1);
}

TEST(with_no_price_lookup_there_is_no_auction_column)
{
    Fishing f;
    const PopupContent popup = f.Search("i");
    for (const PopupRow* grid : Grids(popup))
        for (int c = 0; c < grid->columns; ++c)
            CHECK(Joined(grid->cells.at(static_cast<size_t>(c)).text) != "AH");
}

TEST(a_fish_with_no_price_shows_a_question_mark)
{
    // Item 4469 was never looked at; Sardine was, and its history had no sales.
    const PopupContent popup = Priced().Popup();
    const PopupRow& here     = CardOf(popup, CardKind::FishingHere)->rows.at(0);
    const PopupRow& skillUps = CardOf(popup, CardKind::FishingSkillUp)->rows.at(0);
    const auto line = [](const PopupRow& grid, const std::string& name) {
        const std::vector<std::vector<std::string>> lines = Lines(grid);
        return static_cast<size_t>(std::ranges::find(lines, name, [](const auto& l) { return l.front(); }) - lines.begin());
    };
    for (const PopupCell* cell : {&CellOf(here, line(here, "Item 4469"), "AH"),
             &CellOf(skillUps, line(skillUps, CatchName(SomeNames, kSardine)), "AH")})
        CHECK(cell->text == ListOf(Text("?", Tone::Dim)));
}

TEST(a_price_is_gold_at_four_sales_a_day_blue_at_one_and_red_under_it)
{
    // Moat Carp's median, 300 gil, a fish from its stacks' sales.
    const std::pair<double, uint32_t> colors[] = {{4.0, kStarColor}, {3.99, kAhDailyColor}, {1.0, kAhDailyColor}, {0.99, kAhRareColor}};
    for (const auto& [perDay, argb] : colors)
    {
        carpPerDay               = perDay;
        const PopupContent popup = Priced().Popup();
        const PopupRow& here     = CardOf(popup, CardKind::FishingHere)->rows.at(0);
        const size_t carp = static_cast<size_t>(std::ranges::find_if(here.cells, [](const PopupCell& c) { return Joined(c.text) == "Moat Carp"; }) -
                                                here.cells.begin()) / static_cast<size_t>(here.columns);
        CHECK(CellOf(here, carp, "AH").text == ListOf(Colored("~300", argb)));
    }
    carpPerDay = 4.0;
}

TEST(sorting_by_the_auction_price_puts_unknown_prices_last_both_ways)
{
    // Bibikibo 1,500, Moat Carp 300 and Hamsi 100; Sardine never sold and the rest never looked at, in the score's order.
    Fishing f = Priced();
    CHECK(PressTitle(f, CardKind::FishingSkillUp, "AH"));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) == Named({kBibikibo, kMoatCarp, kHamsi, kCrayfish, kGreedie, kCopperFrog, kSardine}));
    CHECK(PressTitle(f, CardKind::FishingSkillUp, "AH"));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) == Named({kHamsi, kMoatCarp, kBibikibo, kCrayfish, kGreedie, kCopperFrog, kSardine}));
}

TEST(the_auction_cell_has_a_tip_whether_or_not_it_has_a_price)
{
    const PopupContent popup = Priced().Popup();
    const PopupRow& skillUps = CardOf(popup, CardKind::FishingSkillUp)->rows.at(0);
    const std::vector<std::vector<std::string>> lines = Lines(skillUps);
    const auto tipOf = [&](uint16_t item) -> const std::vector<std::vector<Span>>& {
        const auto at = std::ranges::find(lines, CatchName(SomeNames, item), [](const auto& l) { return l.front(); });
        return CellOf(skillUps, static_cast<size_t>(at - lines.begin()), "AH").tip;
    };
    std::string carp;
    for (const std::vector<Span>& tipLine : tipOf(kMoatCarp))
        carp += Joined(tipLine) + "\n";
    // Its lowest and highest sale and when it was checked; one never sold, when; one never looked at, a line.
    CHECK(carp.find("200") != std::string::npos && carp.find("450") != std::string::npos && carp.find("12/28 15:04") != std::string::npos);
    CHECK(!tipOf(kSardine).empty() && !tipOf(kCrayfish).empty());
}

TEST(a_price_whose_lowest_and_highest_sale_are_the_same_shows_it_once)
{
    const PopupContent popup = Priced().Popup();
    const PopupRow& skillUps = CardOf(popup, CardKind::FishingSkillUp)->rows.at(0);
    const std::vector<std::vector<std::string>> lines = Lines(skillUps);
    const auto at = std::ranges::find(lines, CatchName(SomeNames, kBibikibo), [](const auto& l) { return l.front(); });
    CHECK_EQ(Joined(CellOf(skillUps, static_cast<size_t>(at - lines.begin()), "AH").tip.at(0)), std::string("1,500 gil"));
}
