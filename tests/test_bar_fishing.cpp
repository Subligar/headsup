#include "bar_fishing.h"
#include "bar_look.h"
#include "bar_widgets.h"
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
    constexpr int kSkillUpColumns = 8, kHereColumns = 7, kFindColumns = 8;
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
    const PopupRow& skillUps = CardOf(popup, CardKind::FishingSkillUp)->rows.at(0);
    CHECK(skillUps.header && skillUps.columns == kSkillUpColumns);
    // Moat Carp: level 11, 42%, 10 gil, no other fish on its bait in West Ronfaure. Its best of 17 zones, yours, and
    // the rest; Strongest shows its bait of power 3 and its one lure, the Robber Rig.
    const std::vector<std::string> best = LineOf(skillUps, "Moat Carp");
    CHECK(best[0] == "Moat Carp" && best[1] == "11" && best[2] == "42%" && best[3] == "10 gil" && best[4] == "0");
    // 42 x 120 / 169 x (1 + 0.15 x 10 / 100 + 0.10) = 33.3 against Hamsi's 40 x 120 / 163 x (1 + 0.15 x 7 / 100 +
    // 0.10) = 32.7: Moat Carp is the best.
    CHECK_EQ(best[5], "100");
    // Four zones tie at 120 / 169, 16998 hooking no other fish there, items and monsters beside it: yours, then by name.
    // The card shows the best; the rest are in its tip.
    CHECK_EQ(best[6], "West Ronfaure (71%) +16 more");
    CHECK_EQ(best[7], "Item 16998 +1 more");
    // The catch, its level, chance, price, bait then lure, and its best rod.
    const PopupRow& here = CardOf(popup, CardKind::FishingHere)->rows.at(0);
    CHECK(here.header && here.columns == kHereColumns);
    CHECK(LineOf(here, "Moat Carp") ==
          (std::vector<std::string>{"Moat Carp", "11", "42%", "10 gil", "0", "Item 17015", "Item 16998 +1 more"}));
    CHECK(LineOf(here, "Item 4469") ==
          (std::vector<std::string>{"Item 4469", "31", "17%", "100 gil", "0", "Item 17381", "Item 17400 +5 more"})); // its power 3 lure, 75 over the baits' 65
    // An item: the Rusty Bucket, 50 gil.
    CHECK(LineOf(here, "Item 90") == (std::vector<std::string>{"Item 90", "-", "-", "50 gil", "-", "Any rod", "Any bait"}));
    CHECK_EQ(here.cells.at(kHereColumns).item, 90); // its picture
}

TEST(each_zone_shows_its_hook_chance_and_every_zone_tied_for_the_best_is_gold)
{
    // Bastok Markets, Bibiki Bay and Davoi: 1/2, 1/2 and 1/4 of the bites. The card shows one zone, Find a Fish five.
    FishRow carp{kMoatCarp, 11, true, 42, 10, {235, 4, 149}, {{16998, 3}}, {}, 0, {0.5, 0.5, 0.25}, {}};
    const auto where = [&](std::vector<FishRow> rows) {
        const PopupContent popup = FishingPopup({}, std::move(rows), {}, "", FishBaits::Strongest, {}, 0, nullptr, {});
        return CardOf(popup, CardKind::FishingSkillUp)->rows.at(0).cells.at(2 * kSkillUpColumns - 2).text;
    };
    CHECK(where({carp}) == (std::vector<Span>{Colored("Bastok Markets (50%)", kStarColor), Text(" +2 more", Tone::Dim)}));
    // Ties past the most shown are counted with the rest, not shown.
    carp.zones = {235, 4, 149, 4, 149};
    carp.hooks = {0.5, 0.5, 0.5, 0.25, 0.004};
    CHECK(Joined(where({carp})) == "Bastok Markets (50%) +4 more");
    const auto found = [&](std::vector<FishRow> rows) {
        const PopupContent popup = FishingPopup({}, {}, std::move(rows), "carp", FishBaits::Strongest, {}, 0, nullptr, {});
        return CardOf(popup, CardKind::FishingFind)->rows.at(1).cells.at(2 * kFindColumns - 1).text;
    };
    CHECK(found({carp}) == (std::vector<Span>{Colored("Bastok Markets (50%)", kStarColor), Text(", ", Tone::Dim),
                               Colored("Bibiki Bay (50%)", kStarColor), Text(", ", Tone::Dim), Colored("Davoi (50%)", kStarColor),
                               Text(", Bibiki Bay (25%), Davoi (<1%)", Tone::Dim)}));
    // A share that rounds to none still shows.
    carp.hooks = {0.004, 0.003, 0.002, 0.002, 0.001};
    CHECK(Joined(where({carp})) == "Bastok Markets (<1%) +4 more");
}

TEST(a_where_cell_that_cut_its_zones_lists_them_all_in_its_tip_the_tied_best_in_gold)
{
    using Lines = std::vector<std::vector<Span>>;
    FishRow carp{kMoatCarp, 11, true, 42, 10, {235, 4, 149, 4, 149}, {{16998, 3}}, {}, 0, {0.5, 0.5, 0.25, 0.25, 0.004}, {}};
    const auto skillUpTip = [](const FishRow& row) {
        const PopupContent popup = FishingPopup({}, {row}, {}, "", FishBaits::Strongest, {}, 0, nullptr, {});
        return CardOf(popup, CardKind::FishingSkillUp)->rows.at(0).cells.at(2 * kSkillUpColumns - 2).tip;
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
    // Find a Fish shows five.
    const auto foundTip = [](const FishRow& row) {
        const PopupContent popup = FishingPopup({}, {}, {row}, "carp", FishBaits::Strongest, {}, 0, nullptr, {});
        return CardOf(popup, CardKind::FishingFind)->rows.at(1).cells.at(2 * kFindColumns - 1).tip;
    };
    CHECK(foundTip(carp).empty());
    carp.zones.push_back(235);
    carp.hooks.push_back(0.004);
    Lines six = every;
    six.push_back({Text("Bastok Markets (<1%)", Tone::Dim)});
    CHECK(foundTip(carp) == six);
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
    const auto tipOf = [&](size_t line) { return here.cells.at(line * kHereColumns + kHereColumns - 2).tip; };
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
    const PopupCell& rod     = CardOf(popup, CardKind::FishingHere)->rows.at(0).cells.at(2 * kHereColumns - 2);
    CHECK(rod.text == (std::vector<Span>{Text("Item 17011", Tone::Dim), Text(" +1 more", Tone::Dim)}));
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
    CHECK(bait.text == (std::vector<Span>{Colored("Item 16998", kStarColor), Text(" +1 more", Tone::Dim)}));
    // One a line: the baits in the theme's text color, then the lures in its heading color, the best in gold.
    CHECK(bait.tip == (std::vector<std::vector<Span>>{{Colored("Item 16998", kStarColor)}, {Text("Item 17002", Tone::Heading)}}));
    // A lone bait has no tip; an item, any bait, none.
    const FishRow lone{kMoatCarp, 11, true, 42, 10, {}, {{16998, 3}}, {}, 0, {}, {}};
    const FishRow bucket{90, 1, true, 0, 50, {}, {}, {}, 0, {}, {}};
    const PopupContent two = FishingPopup({lone, bucket}, {}, {}, "", FishBaits::Strongest, {}, 0, SomeNames, {});
    const PopupRow& rows   = CardOf(two, CardKind::FishingHere)->rows.at(0);
    CHECK(rows.cells.at(2 * kHereColumns - 1).text == ListOf(Colored("Item 16998", kStarColor)));
    CHECK(rows.cells.at(2 * kHereColumns - 1).tip.empty() && rows.cells.at(3 * kHereColumns - 1).tip.empty());
}

TEST(a_legendary_rod_you_own_comes_before_the_best_rod)
{
    Fishing f;
    f.state.legendaryRods = {kEbisu};
    CHECK_EQ(LineOf(CardOf(f.Popup(), CardKind::FishingHere)->rows.at(0), "Moat Carp").at(5), "Item 17011 +1 more");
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
    CHECK(rows.size() == 2 && rows[0].kind == RowKind::Input && rows[1].header && rows[1].columns == kFindColumns);
    const std::vector<std::vector<std::string>> lines = Lines(rows[1]);
    CHECK_EQ(lines.size(), 2u); // the header and Moat Carp: the others' stub names are "Item N"
    const std::vector<std::string>& carp = lines[1];
    CHECK(carp[0] == "Moat Carp" && carp[1] == "11" && carp[2] == "42%" && carp[3] == "10 gil" && carp[4] == "0" &&
          carp[5] == "Item 17015" && carp[6] == "Item 16998 +1 more");
    CHECK_EQ(carp[7], "West Ronfaure (71%), East Sarutabaruta (71%), Rolanberry Fields (71%), Temple of Uggalepih (71%), Al Zahbi (27%) +20 more"); // 25 zones, 5 shown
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
    CHECK_EQ(LineOf(here, "Moat Carp").at(6), "Item 16998 +2 more");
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
    const PopupCell& TitleOf(const PopupContent& popup, CardKind card, size_t column)
    {
        return CardOf(popup, card)->rows.back().cells.at(column);
    }
    // A press on the title of the card's column, as the widget's pop-out shows it now.
    bool PressTitle(Fishing& f, CardKind card, size_t column, PanelWidget widget = BarWidget::Fishing)
    {
        const std::string press = TitleOf(BarPopupContent(widget, f.state, f.settings), card, column).press;
        return ApplyPopupPress(f.settings, press, Nation::None);
    }
    constexpr size_t kLevel = 1, kChance = 2, kSell = 3;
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
    // Sells For, best first.
    CHECK(PressTitle(f, CardKind::FishingSkillUp, kSell));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) ==
          Named({kBibikibo, kCopperFrog, kMoatCarp, kCrayfish, kGreedie, kSardine, kHamsi}));
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kSell).text), std::string("Sells For 1") + kSortedDown);
    // Then Level breaks its ties, the lowest first.
    CHECK(PressTitle(f, CardKind::FishingSkillUp, kLevel));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) ==
          Named({kBibikibo, kCopperFrog, kCrayfish, kMoatCarp, kSardine, kGreedie, kHamsi}));
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kLevel).text), std::string("Level 2") + kSortedUp);
    // A second click on Sells For flips it, the cheapest first.
    CHECK(PressTitle(f, CardKind::FishingSkillUp, kSell));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) ==
          Named({kHamsi, kSardine, kGreedie, kCrayfish, kMoatCarp, kCopperFrog, kBibikibo}));
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kSell).text), std::string("Sells For 1") + kSortedUp);
    // A third takes it out, and Level leads, the score breaking its ties.
    CHECK(PressTitle(f, CardKind::FishingSkillUp, kSell));
    CHECK(FishOf(f.Popup(), CardKind::FishingSkillUp) ==
          Named({kCrayfish, kBibikibo, kHamsi, kSardine, kMoatCarp, kGreedie, kCopperFrog}));
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kSell).text), "Sells For");
    CHECK_EQ(Joined(TitleOf(f.Popup(), CardKind::FishingSkillUp, kLevel).text), std::string("Level 1") + kSortedUp);
    // The other cards keep their own order.
    CHECK(FishOf(f.Popup(), CardKind::FishingHere) == here);
    // Their own clicks sort them: Fish Here by its highest chance, Find a Fish too.
    CHECK(PressTitle(f, CardKind::FishingHere, kChance));
    CHECK_EQ(FishOf(f.Popup(), CardKind::FishingHere).front(), "Moat Carp");
    f.Search("i");
    CHECK(PressTitle(f, CardKind::FishingFind, kSell) && PressTitle(f, CardKind::FishingFind, kSell));
    const PopupContent found = f.Popup();
    CHECK_EQ(Joined(TitleOf(found, CardKind::FishingFind, kSell).text), std::string("Sells For 1") + kSortedUp);
    CHECK(f.Options().fishingSorts[static_cast<size_t>(FishCard::SkillUps)] == std::vector<FishSortKey>{{FishColumn::Level}});
    // The fish, rod, bait and zone titles take no press.
    CHECK(TitleOf(found, CardKind::FishingFind, 0).press.empty() && TitleOf(found, CardKind::FishingFind, 7).press.empty());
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
    const std::vector<Span>& where = (carp + 6)->text;
    const std::vector<Span>& bait  = (carp + 7)->text;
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
    CHECK(cells.at(cells.size() - 1).text == (std::vector<Span>{Colored("Item 17399", kStarColor), Text(" +1 more", Tone::Dim)}));
    CHECK(cells.at(cells.size() - 1).tip == (std::vector<std::vector<Span>>{{Text("Item 17395", Tone::Normal)},
                                                {Colored("Item 17399", kStarColor)}}));
}

TEST(best_skill_ups_has_a_score_column_its_best_100_and_the_widget_shows_the_best_scored)
{
    Fishing f;
    const PopupContent popup = f.Popup();
    const PopupRow& skillUps = CardOf(popup, CardKind::FishingSkillUp)->rows.at(0);
    const std::vector<std::vector<std::string>> lines = Lines(skillUps);
    CHECK_EQ(lines.at(0).at(5), "Score");
    CHECK_EQ(skillUps.cells.at(5).press, std::string(kFishSortPress) + std::to_string(SlotOf(BarWidget::Fishing)) + " " +
        std::to_string(static_cast<int>(FishCard::SkillUps)) + " " + std::to_string(static_cast<int>(FishColumn::Score)));
    CHECK_EQ(lines.at(1).at(5), "100"); // the card's own order is the score's
    CHECK(std::ranges::all_of(lines.begin() + 2, lines.end(), [](const std::vector<std::string>& line) { return std::stoi(line.at(5)) <= 100; }));
    CHECK(Joined(f.Widget().title).starts_with(lines.at(1).at(0) + " "));
    // The other cards' fifth column, Rod, sorts nothing.
    CHECK(CardOf(popup, CardKind::FishingHere)->rows.at(0).cells.at(5).press.empty());
}
