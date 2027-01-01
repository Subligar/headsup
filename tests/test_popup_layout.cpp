#include "bar_statuses.h"
#include "currencies.h"
#include "popup_layout.h"
#include "status_ids.h"
#include "test.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <tuple>

using namespace headsup;

namespace
{
    bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }

    // 7 px a character; lines 14 px (text), 18 px (title), 12 px (heading and pinned mark). Like GDI's, a line is
    // taller than its ink: leading above the capitals, and the descenders end a pixel above the line's bottom.
    TextSize Fake(const Span& span, PopupFont font)
    {
        const bool small   = font == PopupFont::Heading || font == PopupFont::Pin;
        const float height = font == PopupFont::Title ? 18.0f : small ? 12.0f : 14.0f;
        return TextSize{7.0f * static_cast<float>(span.text.size()), height, 0.3f * height, height - 1.0f};
    }

    // The pieces of a kind, but the pin chip's own picture.
    std::vector<const PopupPiece*> Of(const PopupLayout& l, PopupPiece::Kind kind)
    {
        std::vector<const PopupPiece*> out;
        for (const PopupPiece& p : l.pieces)
            if (p.kind == kind && !p.tinted) out.push_back(&p);
        return out;
    }

    // An immunity's cell: its status from the Status Icons pack, with the × over it.
    PopupCell ImmuneTo(const char* status)
    {
        PopupCell cell{std::nullopt, true, {}};
        cell.status = StatusMark{test::StatusIdNamed(status), kHdStatusIcons, false};
        return cell;
    }

    PopupContent Sample()
    {
        PopupContent c;
        c.icon  = Icon::AggroNQ;
        c.title = {{"Goblin", Tone::Normal}};
        PopupRow grid{RowKind::Grid, 2, {}};
        grid.cells.push_back(PopupCell{Icon::Fire, false, {{"+30%", Tone::Weak}}});
        grid.cells.push_back(PopupCell{Icon::Ice, false, {{"+100%", Tone::Weak}}});
        grid.cells.push_back(PopupCell{Icon::Wind, false, {{"0%", Tone::Neutral}}});
        c.sections.push_back(PopupSection{"Elements", {grid}});
        PopupRow immune{RowKind::Line, 0, {ImmuneTo("Bind")}};
        c.sections.push_back(PopupSection{"Immune", {immune}});
        return c;
    }

    const PopupPiece* Find(const PopupLayout& l, const std::string& text)
    {
        for (const PopupPiece& p : l.pieces)
            if (p.span.text == text) return &p;
        return nullptr;
    }

    PopupCell Word(const char* text) { return PopupCell{std::nullopt, false, {{text, Tone::Normal}}}; }

    PopupContent OneRow(PopupRow row)
    {
        PopupContent c;
        c.title = {{"Mob", Tone::Normal}};
        c.sections.push_back(PopupSection{"", {row}});
        return c;
    }

    bool Holds(const PopupPiece& frame, float x0, float y0, float x1, float y1, float sideways, float vertical)
    {
        return x0 >= frame.x + sideways - 0.01f && x1 <= frame.x + frame.width - sideways + 0.01f &&
               y0 >= frame.y + vertical - 0.01f && y1 <= frame.y + frame.height - vertical + 0.01f;
    }

    // Every piece lies inside the popup's padding; a tag's text, by its ink, inside its frame with clear space on
    // every side (sideways 0.15 H as along the bar, above and below 2 px and room for the text's shadow, both inside
    // the frame's 1 px border); an immune mark inside its icon or status picture, so inside its row; a heading's rule 3 px or
    // more after the heading, as two clear pixels still read as touching.
    bool AllInside(const PopupLayout& l, const BarMetrics& m)
    {
        const PopupPiece* tag     = nullptr;
        const PopupPiece* icon    = nullptr;
        const PopupPiece* heading = nullptr;
        for (const PopupPiece& p : l.pieces)
        {
            if (p.x < m.popupPadding - 0.01f || p.x + p.width > l.width - m.popupPadding + 0.01f ||
                p.y + p.height > l.height + 0.01f)
                return false;
            const TextSize t = Fake(p.span, p.font);
            if (p.kind == PopupPiece::Kind::Tag) tag = &p;
            if (p.kind == PopupPiece::Kind::Icon || p.kind == PopupPiece::Kind::Status) icon = &p;
            if (p.kind == PopupPiece::Kind::Text && p.font == PopupFont::Heading) heading = &p;
            if (p.kind == PopupPiece::Kind::Rule &&
                (heading == nullptr || p.x < heading->x + heading->width + 3.0f - 0.01f))
                return false;
            const bool tagged =
                tag != nullptr && p.x >= tag->x && p.x < tag->x + tag->width && p.y < tag->y + tag->height;
            if (p.kind == PopupPiece::Kind::Text && tagged &&
                !Holds(*tag, p.x, p.y + t.inkTop, p.x + p.width, p.y + t.inkBottom, 0.15f * m.popupText / 0.39f + 1.0f, 3.5f))
                return false;
            if (p.kind == PopupPiece::Kind::ImmuneMark &&
                (icon == nullptr || !Holds(*icon, p.x, p.y, p.x + p.width, p.y + p.height, 0.0f, 0.0f)))
                return false;
        }
        return true;
    }
}

TEST(the_title_sits_beside_its_icon_inside_the_padding)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Ornate);
    const PopupLayout l = LayoutPopup(Sample(), m, false, Fake);
    const PopupPiece* icon  = Of(l, PopupPiece::Kind::Icon).front();
    CHECK(Near(icon->x, m.popupPadding) && Near(icon->y, m.popupPadding));
    const PopupPiece& title = l.pieces[1];
    CHECK(title.kind == PopupPiece::Kind::Text && title.font == PopupFont::Title && title.span.text == "Goblin");
    CHECK(title.x > icon->x + icon->width);
}

TEST(a_subtitle_sits_under_the_title_outside_any_card_and_above_the_cards)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    PopupContent content = Sample();
    content.subtitle     = {{"Zulkheim", Tone::Dim}};
    const PopupLayout l  = LayoutPopup(content, m, false, Fake);
    const auto sub = std::ranges::find_if(l.pieces, [](const PopupPiece& p) { return p.span.text == "Zulkheim"; });
    CHECK(sub != l.pieces.end() && sub->font == PopupFont::Text && Near(sub->x, m.popupPadding));
    CHECK(sub->y >= l.lines[0].bottom);
    for (const PopupPiece& p : l.pieces)
    {
        if (p.kind == PopupPiece::Kind::Card) CHECK(p.y >= sub->y + sub->height); // the cards start below it
    }
    const PopupLayout plain = LayoutPopup(Sample(), m, false, Fake);
    CHECK(l.height > plain.height);
}

// The card "Pop-out repositioning bugs": a moved pop-out offers its reset while it only hovers too.
TEST(a_popup_moved_from_its_place_has_a_reset_chip_left_of_its_cog_pinned_or_not)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent content = Sample();
    content.resetPress   = "popup reset 2";
    const auto pressed = [](const PopupLayout& l) -> const PopupTabChip* {
        for (const PopupTabChip& chip : l.chips)
            if (chip.press && chip.tab == "popup reset 2") return &chip;
        return nullptr;
    };
    const float gap = 0.25f * m.popupText;
    for (const bool pinned : {true, false})
    {
        const PopupLayout l       = LayoutPopup(content, m, pinned, Fake);
        const PopupTabChip* reset = pressed(l);
        CHECK(reset != nullptr);
        CHECK(Near(reset->width, l.cog.width) && Near(reset->y, l.cog.y) && Near(reset->x + reset->width + gap, l.cog.x));
        // Its icon alone in it.
        CHECK(std::ranges::any_of(l.pieces, [](const PopupPiece& p) { return p.kind == PopupPiece::Kind::Icon && p.icon == Icon::Reset; }));
        // Not in its place.
        CHECK(pressed(LayoutPopup(Sample(), m, pinned, Fake)) == nullptr);
    }
}

TEST(a_headed_card_has_a_collapse_chip_at_its_right_and_collapsed_shows_its_heading_alone)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent content = Sample();
    content.sections[0].collapsePress = "collapse weather.elements";
    const auto pressed = [](const PopupLayout& l) -> const PopupTabChip* {
        for (const PopupTabChip& chip : l.chips)
            if (chip.press && chip.tab == "collapse weather.elements") return &chip;
        return nullptr;
    };
    const PopupLayout open = LayoutPopup(content, m, false, Fake);
    const PopupTabChip* chip = pressed(open);
    CHECK(chip != nullptr);
    const PopupPiece& card = *Of(open, PopupPiece::Kind::Card).front();
    const PopupPiece& heading = *Find(open, "Elements");
    // On the heading's line, against the card's right padding, showing a minus while open.
    CHECK(Near(chip->x + chip->width, card.x + card.width - 0.4f * m.popupText) || chip->x + chip->width <= card.x + card.width);
    CHECK(chip->x > heading.x + heading.width && chip->y < heading.y + heading.height && chip->y + chip->height > heading.y);
    CHECK(Find(open, "\xE2\x80\x93") != nullptr && Find(open, "+30%") != nullptr);
    // The sign is drawn in the chip's own box, so it sits in its middle whatever the font.
    const PopupPiece& sign = *Find(open, "\xE2\x80\x93");
    CHECK(sign.kind == PopupPiece::Kind::Sign && Near(sign.x, chip->x) && Near(sign.y, chip->y) &&
          Near(sign.width, chip->width) && Near(sign.height, chip->height));
    // Collapsed: the heading and a plus, none of its rows, and a shorter card.
    content.sections[0].collapsed = true;
    const PopupLayout shut = LayoutPopup(content, m, false, Fake);
    CHECK(pressed(shut) != nullptr && Find(shut, "+") != nullptr && Find(shut, "+30%") == nullptr);
    CHECK(Find(shut, "Elements") != nullptr);
    CHECK(Of(shut, PopupPiece::Kind::Card).front()->height < card.height);
    CHECK(AllInside(shut, m));
    // A card without a press has no chip.
    CHECK(pressed(LayoutPopup(Sample(), m, false, Fake)) == nullptr);
}

TEST(grid_columns_line_up_and_the_popup_wraps_its_contents)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Ornate);
    const PopupLayout l = LayoutPopup(Sample(), m, false, Fake);
    std::vector<const PopupPiece*> texts;
    for (const PopupPiece& p : l.pieces)
        if (p.kind == PopupPiece::Kind::Text && p.font == PopupFont::Text) texts.push_back(&p);
    CHECK(texts.size() == 3);
    CHECK(Near(texts[0]->x, texts[2]->x)); // +30% and 0% share the first column
    CHECK(texts[1]->x > texts[0]->x + texts[0]->width && Near(texts[0]->y, texts[1]->y));
    CHECK(texts[2]->y > texts[0]->y);
    for (const PopupPiece& p : l.pieces)
        CHECK(p.x + p.width <= l.width - m.popupPadding + 0.01f && p.y + p.height <= l.height + 0.01f);
}

TEST(a_graph_has_a_dot_an_estimate_over_a_shaded_range_a_dashed_middle_and_labels_under_its_line)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    PopupRow plot{RowKind::Plot, 0, {}};
    // The first two are nearly the same amount, a weight apart.
    plot.graph = Graph{{PlotPoint{0.5f, 1.0f}, PlotPoint{0.5001f, 0.5f}, PlotPoint{0.1f, 0.0f}},
        {GraphTick{0.0f, "4k"}, GraphTick{0.5f, "5k"}, GraphTick{1.0f, "6k"}}, 0.4f, 0.25f, 0.75f};
    PopupContent c;
    c.sections.push_back(Section(CardKind::JobEfficiency, "EXP Efficiency", ListOf(Labeled("EXP Per Hour", Text("4k - 5k")), plot)));
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    const auto dots = Of(l, PopupPiece::Kind::Dot), boxes = Of(l, PopupPiece::Kind::Box);
    const PopupPiece &card = *Of(l, PopupPiece::Kind::Card).front(), &rate = *Find(l, "4k - 5k");
    CHECK_EQ(dots.size(), static_cast<size_t>(3));
    CHECK(boxes.size() > 4);
    const auto across = [](const PopupPiece* p) { return p->x + p->width / 2.0f; };
    const auto down   = [](const PopupPiece* p) { return p->y + p->height / 2.0f; };
    // The range first, under all the rest, then the line along the foot, then the dashes, all one over the other.
    const PopupPiece *range = boxes[0], *foot = boxes[1];
    CHECK(Near(range->height, foot->y - range->y) && foot->width > foot->height);
    CHECK(Near(down(dots[1]), (down(dots[0]) + down(dots[2])) / 2.0f) && down(dots[0]) < down(dots[2]));
    CHECK(dots[0]->y >= range->y - 0.01f && dots[2]->y + dots[2]->height <= foot->y + 0.01f);
    // What a share of the width is, from two of the dots.
    const float whole = (across(dots[0]) - across(dots[2])) / 0.4f, left = across(dots[2]) - 0.1f * whole;
    CHECK(whole > card.width / 2.0f && Near(range->x, left + 0.25f * whole) && Near(range->width, 0.5f * whole));
    for (size_t i = 2; i < boxes.size(); ++i)
    {
        CHECK(Near(across(boxes[i]), left + 0.4f * whole) && boxes[i]->height > boxes[i]->width);
        CHECK(boxes[i]->y >= range->y && boxes[i]->y + boxes[i]->height <= foot->y + 0.01f);
        if (i > 2) CHECK(boxes[i]->y > boxes[i - 1]->y + boxes[i - 1]->height);
    }
    const PopupPiece *first = Find(l, "4k"), *middle = Find(l, "5k"), *last = Find(l, "6k");
    CHECK(Near(across(middle), left + 0.5f * whole) && middle->y >= foot->y + foot->height);
    // The ones at its ends are kept inside the card.
    CHECK(first->x >= card.x + 1.0f && last->x + last->width <= card.x + card.width - 1.0f);
    for (const PopupPiece& p : l.pieces)
        if (&p != &card && p.line == card.line) CHECK(p.x >= card.x && p.x + p.width <= card.x + card.width && p.y + p.height <= card.y + card.height);
    CHECK(range->y > rate.y + rate.height);
}

TEST(a_graph_leaves_out_a_label_with_no_room_beside_the_one_before_it)
{
    PopupRow plot{RowKind::Plot, 0, {}};
    plot.graph.points = {PlotPoint{0.5f, 1.0f}};
    plot.graph.ticks  = {GraphTick{0.0f, "10.1k"}, GraphTick{0.1f, "10.2k"}, GraphTick{0.6f, "10.3k"}};
    PopupContent c;
    c.sections.push_back(Section(CardKind::JobEfficiency, "EXP Efficiency", ListOf(plot)));
    const PopupLayout l = LayoutPopup(c, MetricsFor(36, BarShape::Ornate), false, Fake);
    CHECK(Find(l, "10.1k") != nullptr && Find(l, "10.2k") == nullptr && Find(l, "10.3k") != nullptr);
}

TEST(each_heading_gets_a_card_holding_its_rows_and_goes_uppercase_as_pills)
{
    for (const BarShape shape : {BarShape::Ornate, BarShape::Pills})
    {
        const BarMetrics m  = MetricsFor(36, shape);
        const PopupLayout l = LayoutPopup(Sample(), m, false, Fake);
        const auto cards    = Of(l, PopupPiece::Kind::Card);
        CHECK(cards.size() == 2 && Of(l, PopupPiece::Kind::Rule).empty());
        // Elements' heading and grid inside its card, clear of its edges; the Immune icon inside the next.
        for (const PopupPiece& p : l.pieces)
        {
            if (p.kind == PopupPiece::Kind::Card || p.font == PopupFont::Title || p.line == 0) continue;
            const PopupPiece& card = *cards[p.line - 1];
            CHECK(p.x > card.x && p.x + p.width < card.x + card.width && p.y > card.y &&
                  p.y + p.height < card.y + card.height);
        }
        // Cards one under the other, the full width inside the padding.
        CHECK(Near(cards[0]->x, m.popupPadding) && Near(cards[0]->width, l.width - 2.0f * m.popupPadding));
        CHECK(cards[1]->y > cards[0]->y + cards[0]->height);
        // A heading as typed in every shape: capitals read larger than the title's own letters.
        CHECK(std::ranges::any_of(l.pieces, [](const PopupPiece& p) { return p.font == PopupFont::Heading && p.span.text == "Elements"; }));
    }
}

TEST(a_starred_cell_has_a_star_after_its_text_from_the_top_of_the_texts_ink)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const auto laid = [&](bool starred) {
        PopupRow held = Labeled(Text("San d'Oria and its two allies"), Text("61%"));
        held.cells[0].star = starred;
        PopupContent c;
        c.title = {{"Zone", Tone::Normal}};
        c.sections.push_back(PopupSection{"Influence", {held, Labeled(Text("Bastok"), Text("21%"))}});
        return LayoutPopup(c, m, false, Fake);
    };
    const PopupLayout l = laid(true), bare = laid(false);
    CHECK(Of(bare, PopupPiece::Kind::Star).empty());
    const std::vector<const PopupPiece*> stars = Of(l, PopupPiece::Kind::Star);
    CHECK_EQ(stars.size(), 1u);
    if (stars.empty()) return;
    const PopupPiece& star = *stars.front(), &name = *Find(l, "San d'Oria and its two allies ");
    CHECK(Near(star.width, star.height) && star.width > 0.5f * m.popupText && star.width <= m.popupText);
    const float gap = star.x - (name.x + name.width);
    CHECK(gap > 0.0f && gap < m.popupText);
    CHECK(Near(star.y, name.y + 0.3f * 14.0f)); // Fake's ink starts 30% down its 14 px line
    CHECK(star.line == name.line && star.x + star.width < Find(l, "61%")->x);
    CHECK(Near(l.width - bare.width, gap + star.width)); // the widest row is as much wider
    CHECK(Near(Find(l, "61%")->x + Find(l, "61%")->width, Find(l, "21%")->x + Find(l, "21%")->width));
    CHECK(star.icon == Icon::Star);
}

TEST(a_leading_cell_has_an_outlined_star_after_its_text_and_after_a_filled_one)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const auto laid = [&](bool starred, bool leads) {
        PopupRow held = Labeled(Text("Bastok and its two allies"), Text("45%")); // the widest row
        held.cells[0].star  = starred;
        held.cells[0].leads = leads;
        PopupContent c;
        c.title = {{"Zone", Tone::Normal}};
        c.sections.push_back(PopupSection{"Influence", {held}});
        return LayoutPopup(c, m, false, Fake);
    };
    const PopupLayout both = laid(true, true), leader = laid(false, true), holder = laid(true, false);
    const std::vector<const PopupPiece*> alone = Of(leader, PopupPiece::Kind::Star);
    CHECK(alone.size() == 1u && alone.front()->icon == Icon::StarEmpty);
    const std::vector<const PopupPiece*> stars = Of(both, PopupPiece::Kind::Star);
    CHECK_EQ(stars.size(), 2u);
    if (stars.size() != 2u) return;
    const PopupPiece &filled = *stars[0], &outlined = *stars[1];
    CHECK(filled.icon == Icon::Star && outlined.icon == Icon::StarEmpty);
    // After the filled one by an icon's gap, as big and as high, and inside the card, short of the share.
    const float gap = outlined.x - (filled.x + filled.width);
    CHECK(gap > 0.0f && gap < m.popupText);
    CHECK(Near(outlined.width, filled.width) && Near(outlined.y, filled.y) && outlined.line == filled.line);
    const PopupPiece& card = *Of(both, PopupPiece::Kind::Card).front();
    CHECK(outlined.x + outlined.width < Find(both, "45%")->x && outlined.x + outlined.width < card.x + card.width);
    CHECK(Near(both.width - holder.width, gap + outlined.width)); // the row is as much wider
}

namespace
{
    // Travel's tabs: two airship routes, and boats with a long route name and more of them.
    PopupSection Travel(size_t picked)
    {
        PopupSection s{"Travel", {}};
        PopupTab airships{Text("Airships"), {}};
        for (const char* route : {"Jeuno to Bastok", "Bastok to Jeuno"})
            airships.rows.push_back(Labeled(route, Text("Boards in 1:24")));
        PopupTab boats{Text("Boats"), {}};
        for (const char* route : {"Selbina to Mhaura, the long way round", "Mhaura to Selbina", "Whitegate to Nashmau",
                 "Nashmau to Whitegate"})
            boats.rows.push_back(Labeled(route, Text("Boards in 2:23")));
        s.tabs = {airships, boats};
        s.tab  = picked;
        return s;
    }
}

TEST(a_card_with_tabs_shows_the_picked_ones_rows_under_its_tabs_at_one_width)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    std::vector<float> widths, heights;
    for (const size_t picked : {0u, 1u})
    {
        PopupContent c;
        c.title = {{"World Info", Tone::Normal}};
        c.sections.push_back(Travel(picked));
        const PopupLayout l = LayoutPopup(c, m, false, Fake);
        CHECK(AllInside(l, m));
        const std::vector<const PopupPiece*> tabs = Of(l, PopupPiece::Kind::Tab);
        CHECK_EQ(tabs.size(), static_cast<size_t>(2));
        CHECK(tabs[picked]->open && !tabs[1 - picked]->open);
        // Each tab is a place to click, by the card's heading and the tab's name, over its frame.
        CHECK_EQ(l.chips.size(), static_cast<size_t>(2));
        for (size_t i = 0; i < 2; ++i)
            CHECK(l.chips[i].key == "Travel" && l.chips[i].tab == (i == 0 ? "Airships" : "Boats") &&
                  Near(l.chips[i].x, tabs[i]->x) && Near(l.chips[i].y, tabs[i]->y) && Near(l.chips[i].width, tabs[i]->width));
        // Only the picked tab's rows, under the tabs.
        CHECK((Find(l, "Jeuno to Bastok ") != nullptr) == (picked == 0));
        CHECK((Find(l, "Mhaura to Selbina ") != nullptr) == (picked == 1));
        const PopupPiece& row = *Find(l, picked == 0 ? "Jeuno to Bastok " : "Mhaura to Selbina ");
        CHECK(row.y > tabs[0]->y + tabs[0]->height);
        widths.push_back(Of(l, PopupPiece::Kind::Card).front()->width);
        heights.push_back(l.height);
    }
    // As wide for either tab, the widest; as tall as the picked one's rows.
    CHECK(Near(widths[0], widths[1]) && heights[1] > heights[0]);
}

namespace
{
    // A tab's rows: a count, then a table of 30 zones under its heads.
    PopupContent Zones(size_t scrolled)
    {
        PopupContent c;
        c.title = {{"Weather", Tone::Normal}};
        PopupSection s{"By Element", {}};
        PopupTab dark{Text("Dark"), {}};
        PopupRow count = Labeled("Zones", Text("30 today"));
        count.nested   = true;
        count.scroll   = "By Element/Dark";
        count.scrolled = scrolled;
        PopupRow grid{RowKind::Grid, 2, {Word("Zone"), Word("Today")}};
        grid.header = true;
        grid.nested = true;
        for (int i = 0; i < 30; ++i)
        {
            grid.cells.push_back(Word(("Zone " + std::to_string(i)).c_str()));
            grid.cells.push_back(Word("Gloom 50%"));
        }
        dark.rows = {count, grid};
        s.tabs    = {dark};
        c.sections.push_back(s);
        return c;
    }
}

TEST(a_socket_longer_than_ten_lines_shows_ten_and_scrolls_under_its_heads)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const PopupLayout top = LayoutPopup(Zones(0), m, false, Fake);
    // The count and nine zones make ten lines; the table's heads stay.
    CHECK(Find(top, "Zones ") && Find(top, "Zone") && Find(top, "Zone 8") && !Find(top, "Zone 9"));
    CHECK_EQ(top.scrolls.size(), static_cast<size_t>(1));
    const PopupScroll& area = top.scrolls.front();
    const PopupPiece& socket = *Of(top, PopupPiece::Kind::Socket).front();
    CHECK(area.key == "By Element/Dark" && area.most == 21 && Near(area.x, socket.x) && Near(area.y, socket.y) &&
          Near(area.width, socket.width) && Near(area.height, socket.height));
    // Scrolled five lines: the heads stay, the count and the first four zones are gone, as tall as before.
    const PopupLayout down = LayoutPopup(Zones(5), m, false, Fake);
    CHECK(Find(down, "Zone") && !Find(down, "Zones ") && !Find(down, "Zone 3") && Find(down, "Zone 4") &&
          Find(down, "Zone 13") && !Find(down, "Zone 14"));
    CHECK(Near(down.height, top.height) && Near(down.width, top.width));
    CHECK(Find(down, "Zone")->y < Find(down, "Zone 4")->y);
    // Past the end, it stops at the last ten.
    const PopupLayout end = LayoutPopup(Zones(100), m, false, Fake);
    CHECK(Find(end, "Zone 29") && Find(end, "Zone 20") && !Find(end, "Zone 19"));
}

TEST(a_scrolling_socket_has_a_scrollbar_in_its_right_padding_showing_where_it_is)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    std::vector<std::pair<float, float>> thumbs; // its top and bottom, from the track's top, as a share of the track
    for (const size_t scrolled : {0u, 5u, 100u})
    {
        const PopupLayout l = LayoutPopup(Zones(scrolled), m, false, Fake);
        const std::vector<const PopupPiece*> tracks = Of(l, PopupPiece::Kind::ScrollTrack), bars = Of(l, PopupPiece::Kind::ScrollThumb);
        CHECK(tracks.size() == 1 && bars.size() == 1);
        const PopupPiece& track = *tracks.front(), &thumb = *bars.front();
        const PopupPiece& sock  = *Of(l, PopupPiece::Kind::Socket).front();
        const PopupPiece& name  = *Find(l, "Zone"); // the table's heads, which stay
        // In the socket's right padding, clear of its rows, from its first row's top to its last's bottom.
        if (const PopupPiece* value = Find(l, "30 today")) CHECK(track.x >= value->x + value->width);
        CHECK(track.x + track.width <= sock.x + sock.width);
        CHECK(Near(track.x + track.width / 2.0f, sock.x + sock.width - (name.x - sock.x) / 2.0f));
        CHECK(track.y > sock.y && track.y + track.height < sock.y + sock.height);
        // The thumb in the track, as long as the share of lines shown.
        CHECK(Near(thumb.x, track.x) && Near(thumb.width, track.width));
        CHECK(thumb.y >= track.y - 0.01f && thumb.y + thumb.height <= track.y + track.height + 0.01f);
        CHECK(Near(thumb.height, track.height * 10.0f / 31.0f));
        // Its grip, to drag, is the socket's right padding down the track; the thumb's length goes with it.
        const PopupScroll& area = l.scrolls.front();
        CHECK(Near(area.grip.x, sock.x + sock.width - (name.x - sock.x)) && Near(area.grip.x + area.grip.width, sock.x + sock.width));
        CHECK(Near(area.grip.y, track.y) && Near(area.grip.height, track.height) && Near(area.thumb, thumb.height));
        thumbs.emplace_back((thumb.y - track.y) / track.height, (thumb.y + thumb.height - track.y) / track.height);
    }
    // At the top, five lines down of 21, and at the end.
    CHECK(Near(thumbs[0].first, 0.0f) && Near(thumbs[2].second, 1.0f));
    CHECK(Near(thumbs[1].first, (1.0f - 10.0f / 31.0f) * 5.0f / 21.0f));
    // A socket that shows all its lines has none.
    PopupContent fits;
    fits.title = {{"World Info", Tone::Normal}};
    fits.sections.push_back(Travel(0));
    CHECK(Of(LayoutPopup(fits, m, false, Fake), PopupPiece::Kind::ScrollTrack).empty());
}

TEST(a_sockets_rows_keep_as_much_room_on_their_right_as_on_their_left)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const PopupLayout l    = LayoutPopup(Zones(0), m, false, Fake);
    const PopupPiece& sock = *Of(l, PopupPiece::Kind::Socket).front();
    const PopupPiece& name = *Find(l, "Zones "), &value = *Find(l, "30 today");
    CHECK(Near(sock.x + sock.width - (value.x + value.width), name.x - sock.x));
    // And the widest line of the table fits inside the same room.
    for (const PopupPiece& p : l.pieces)
        if (p.kind == PopupPiece::Kind::Text && p.y > sock.y && p.y < sock.y + sock.height)
            CHECK(p.x + p.width <= sock.x + sock.width - (name.x - sock.x) + 0.01f);
}

TEST(a_card_beside_another_shares_its_row_at_one_height_and_one_alone_fills_the_width)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    std::vector<std::vector<const PopupPiece*>> layouts;
    std::vector<PopupLayout> keep;
    for (const size_t picked : {0u, 1u})
    {
        PopupContent c;
        c.title = {{"World Info", Tone::Normal}};
        c.sections.push_back(Travel(picked));
        PopupSection calendar{"Calendar", {Labeled("RSE", Text("Mithra")), Labeled("Full Moon", Text("in 2:00:00"))}};
        calendar.beside = true;
        c.sections.push_back(calendar);
        PopupSection guilds{"Guilds", {}};
        guilds.rows.push_back(Labeled("A guild with a name far longer than the cards above it", Text("Open")));
        c.sections.push_back(guilds);
        keep.push_back(LayoutPopup(c, m, false, Fake));
        CHECK(AllInside(keep.back(), m));
        layouts.push_back(Of(keep.back(), PopupPiece::Kind::Card));
    }
    for (const std::vector<const PopupPiece*>& cards : layouts)
    {
        CHECK_EQ(cards.size(), static_cast<size_t>(3));
        const PopupPiece &travel = *cards[0], &calendar = *cards[1], &guilds = *cards[2];
        // Travel and Calendar side by side, as tall as each other.
        CHECK(Near(travel.y, calendar.y) && calendar.x > travel.x + travel.width);
        CHECK(Near(travel.height, calendar.height));
        // Guilds under both, from the first's left to the second's right.
        CHECK(guilds.y >= travel.y + travel.height && Near(guilds.x, travel.x) &&
              Near(guilds.x + guilds.width, calendar.x + calendar.width));
    }
    // The longer tab picked moves nothing: the row is as tall as its tallest tab either way.
    for (size_t i = 0; i < 3; ++i)
        CHECK(Near(layouts[0][i]->x, layouts[1][i]->x) && Near(layouts[0][i]->y, layouts[1][i]->y) &&
              Near(layouts[0][i]->width, layouts[1][i]->width));
    CHECK(Near(layouts[0][0]->height, layouts[1][0]->height));
}

TEST(cards_in_a_row_share_what_their_own_widths_leave_of_it_evenly)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"Sunshine", Tone::Normal}};
    c.sections.push_back(PopupSection{"Today", {Labeled("Firesday at noon in the dunes", Text("12:00"))}});
    PopupSection forecast{"Weather Forecast", {Labeled("A day with a far longer forecast than today has", Text("50%"))}};
    forecast.beside = true;
    c.sections.push_back(forecast);
    // As wide as the row alone needs, each card at its own width.
    const PopupLayout own = LayoutPopup(c, m, false, Fake);
    const std::vector<const PopupPiece*> was = Of(own, PopupPiece::Kind::Card);
    CHECK_EQ(was.size(), static_cast<size_t>(2));
    // Under a far wider card, the two take the rest of the width half each.
    c.sections.push_back(PopupSection{"Guilds", {Labeled(std::string(140, 'w'), Text("Open"))}});
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    const std::vector<const PopupPiece*> cards = Of(l, PopupPiece::Kind::Card);
    CHECK_EQ(cards.size(), static_cast<size_t>(3));
    const PopupPiece &today = *cards[0], &later = *cards[1];
    const float more = today.width - was[0]->width;
    CHECK(more > 0.0f && Near(later.width - was[1]->width, more) && Near(today.height, later.height));
    CHECK(Near(later.x + later.width, l.width - m.popupPadding)); // to the popup's right padding
    CHECK(AllInside(l, m));
}

TEST(a_collapsed_card_keeps_its_width_and_is_only_as_tall_as_its_heading_beside_a_taller_card)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const auto popup = [&](bool collapsed) {
        PopupContent c;
        c.title = {{"Sunshine", Tone::Normal}};
        PopupSection today{"Today", {Labeled("Firesday the long", Text("12:00"))}};
        today.collapsePress = "collapse today";
        today.collapsed     = collapsed;
        c.sections.push_back(today);
        PopupSection forecast{"Weather Forecast", {}};
        for (int i = 0; i < 8; ++i)
            forecast.rows.push_back(Labeled("A day", Text("50%")));
        forecast.beside = true;
        c.sections.push_back(forecast);
        return LayoutPopup(c, m, false, Fake);
    };
    const PopupLayout open = popup(false), shut = popup(true);
    const std::vector<const PopupPiece*> was = Of(open, PopupPiece::Kind::Card), now = Of(shut, PopupPiece::Kind::Card);
    // Neither card moves or changes width, and the collapsed one leaves room under it.
    CHECK(Near(now[0]->x, was[0]->x) && Near(now[0]->width, was[0]->width));
    CHECK(Near(now[1]->x, was[1]->x) && Near(now[1]->width, was[1]->width) && Near(now[1]->height, was[1]->height));
    CHECK(now[0]->height < now[1]->height / 2.0f);
    CHECK(AllInside(shut, m));
}

TEST(the_pop_out_width_and_height_scale_each_card_and_leave_its_text_alone)
{
    const BarMetrics one = MetricsFor(36, BarShape::Pills);
    const BarMetrics big = MetricsFor(36, BarShape::Pills, kDefaultFontRatio, kDefaultPopupScale, kDefaultIconScale, 2.0f, 1.5f);
    PopupContent c;
    c.title = {{"Zone", Tone::Normal}}; // narrower than its cards
    c.sections.push_back(PopupSection{"Elements", {Labeled("A row far wider than the title", Text("+30%"))}});
    c.sections.push_back(PopupSection{"Immune", {Labeled("Another wide row of its own", Text("Bind"))}});
    const PopupLayout a = LayoutPopup(c, one, false, Fake), b = LayoutPopup(c, big, false, Fake);
    const std::vector<const PopupPiece*> was = Of(a, PopupPiece::Kind::Card), now = Of(b, PopupPiece::Kind::Card);
    CHECK(was.size() == now.size() && !was.empty());
    for (size_t i = 0; i < was.size(); ++i)
        CHECK(Near(now[i]->width, 2.0f * was[i]->width) && Near(now[i]->height, 1.5f * was[i]->height));
    CHECK(b.width > a.width && b.height > a.height);
    const PopupPiece &t0 = *Find(a, "+30%"), &t1 = *Find(b, "+30%");
    CHECK(Near(t0.width, t1.width) && Near(t0.height, t1.height));
}

TEST(a_collapsed_card_alone_in_its_row_keeps_its_width)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const auto popup = [&](bool collapsed) {
        PopupContent c;
        c.title = {{"Zone", Tone::Normal}};
        c.sections.push_back(PopupSection{"Region", {Labeled("Zulkheim", Text(""))}});
        PopupSection wide{"Influence", {Labeled("A nation with a name far longer than the other card", Text("0%"))}};
        wide.collapsePress = "collapse influence";
        wide.collapsed     = collapsed;
        c.sections.push_back(wide);
        return LayoutPopup(c, m, false, Fake);
    };
    const PopupLayout open = popup(false), shut = popup(true);
    CHECK(Near(shut.width, open.width));
    CHECK(Near(Of(shut, PopupPiece::Kind::Card)[1]->width, Of(open, PopupPiece::Kind::Card)[1]->width));
}

TEST(cards_under_the_one_beside_another_make_a_column_as_tall_as_the_card_beside_it)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const auto lines = [](size_t count) {
        std::vector<PopupRow> rows;
        for (size_t i = 0; i < count; ++i)
            rows.push_back(Labeled("Region", Text(std::to_string(i))));
        return rows;
    };
    for (const size_t tall : {12u, 1u}) // the card beside the column taller, then the column
    {
        PopupContent c;
        c.title = {{"World Info", Tone::Normal}};
        c.sections.push_back(PopupSection{"Conquest", lines(tall)});
        PopupSection travel{"Travel", lines(3)};
        travel.beside = true;
        PopupSection calendar{"Calendar", lines(2)};
        calendar.under = true;
        c.sections.push_back(travel);
        c.sections.push_back(calendar);
        c.sections.push_back(PopupSection{"Guilds", lines(1)});
        const PopupLayout l = LayoutPopup(c, m, false, Fake);
        CHECK(AllInside(l, m));
        const std::vector<const PopupPiece*> cards = Of(l, PopupPiece::Kind::Card);
        CHECK_EQ(cards.size(), static_cast<size_t>(4));
        const PopupPiece &conquest = *cards[0], &shipCard = *cards[1], &days = *cards[2], &guilds = *cards[3];
        // Travel beside Conquest, the Calendar under it in its column, the column's bottom at Conquest's.
        CHECK(shipCard.x > conquest.x + conquest.width && Near(shipCard.y, conquest.y));
        CHECK(Near(days.x, shipCard.x) && Near(days.width, shipCard.width) && days.y > shipCard.y + shipCard.height);
        CHECK(Near(days.y + days.height, conquest.y + conquest.height));
        // Guilds under them all, across the row.
        CHECK(guilds.y > conquest.y + conquest.height && Near(guilds.x + guilds.width, shipCard.x + shipCard.width));
    }
}

TEST(a_card_can_put_its_tabs_two_to_a_row)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"World Info", Tone::Normal}};
    PopupSection conquest{"Conquest", {}};
    for (const char* name : {"Windurst", "San d'Oria", "Bastok", "Beastmen"})
        conquest.tabs.push_back(PopupTab{Text(name), {LineOf("Region")}});
    conquest.tabsAcross = 2;
    c.sections.push_back(conquest);
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    std::vector<const PopupTabChip*> chips;
    for (const PopupTabChip& chip : l.chips)
        if (!chip.press) chips.push_back(&chip);
    CHECK_EQ(chips.size(), static_cast<size_t>(4));
    CHECK(Near(chips[0]->y, chips[1]->y) && chips[2]->y > chips[0]->y && Near(chips[2]->y, chips[3]->y));
    CHECK(Near(chips[0]->x, chips[2]->x) && chips[0]->key == "Conquest" && chips[0]->tab == "Windurst");
}

TEST(tabs_are_one_width_spread_across_the_card_in_one_row_or_two)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const auto layout = [&](std::vector<const char*> names) {
        PopupContent c;
        c.title = {{"World Info", Tone::Normal}};
        PopupSection s{"Guilds", {}};
        // A row wider than all the tabs side by side, so they have room to spread into.
        const std::string wide(130, 'w');
        for (const char* name : names)
            s.tabs.push_back(PopupTab{Text(name), {Labeled("Open", Text("1 of 2")), LineOf(wide)}});
        c.sections.push_back(s);
        return LayoutPopup(c, m, false, Fake);
    };
    // Four fit in one row; eleven go in two, six over five, the card widened for them.
    for (const std::vector<const char*>& names :
         {std::vector<const char*>{"Airships", "Boats", "Manaclipper", "Barge"},
          std::vector<const char*>{"Alchemy", "Bonecraft", "Clothcraft", "Cooking", "Fishing", "Goldsmithing", "Leathercraft",
              "Smithing", "Woodworking", "Tenshodo", "Linkshell"}})
    {
        const PopupLayout l = layout(names);
        CHECK(AllInside(l, m));
        const std::vector<const PopupPiece*> chips = Of(l, PopupPiece::Kind::Tab);
        const PopupPiece& card = *Of(l, PopupPiece::Kind::Card).front();
        const PopupPiece& name = *Find(l, "Guilds");
        const size_t across    = names.size() <= 4 ? names.size() : (names.size() + 1) / 2;
        CHECK_EQ(chips.size(), names.size());
        for (size_t i = 0; i < chips.size(); ++i)
        {
            const PopupPiece& chip = *chips[i];
            // One width, a step apart; the first row from the card's padding to its other side, and a shorter row
            // under it in the card's middle.
            const size_t first = i - i % across, inRow = std::min(across, names.size() - first);
            const float step   = chips[1]->x - chips[0]->x;
            CHECK(Near(chip.width, chips[0]->width) && Near(chip.height, chips[0]->height));
            CHECK(Near(chip.x, chips[first]->x + static_cast<float>(i % across) * step) && Near(chip.y, chips[first]->y));
            if (i == 0) CHECK(Near(chip.x, name.x));
            if (i == across - 1) CHECK(Near(chip.x + chip.width, card.x + card.width - (name.x - card.x)));
            if (i == first + inRow - 1)
                CHECK(Near((chips[first]->x + chip.x + chip.width) / 2.0f, card.x + card.width / 2.0f));
            // Its name in its middle, and the place to click it over it.
            const PopupPiece& text = *Find(l, names[i]);
            CHECK(Near(text.x + text.width / 2.0f, chip.x + chip.width / 2.0f));
            CHECK(Near(l.chips[i].x, chip.x) && Near(l.chips[i].width, chip.width));
        }
        CHECK((names.size() <= 4) == Near(chips.back()->y, chips.front()->y));
    }
}

TEST(a_popup_is_never_narrower_than_it_is_asked_to_be)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"Gil", Tone::Normal}};
    c.sections.push_back(PopupSection{"Currencies", {Labeled("Gil", Text("4,751"))}});
    const PopupLayout narrow = LayoutPopup(c, m, false, Fake);
    const PopupLayout wide   = LayoutPopup(c, m, false, Fake, 10000.0f, narrow.width + 100.0f);
    CHECK(Near(wide.width, narrow.width + 100.0f));
    // Its cards fill it, a value at the right edge of its card.
    const PopupPiece& card = *Of(wide, PopupPiece::Kind::Card).front();
    CHECK(Near(card.x + card.width, wide.width - m.popupPadding));
    CHECK(Find(wide, "4,751")->x + Find(wide, "4,751")->width > card.x + card.width - m.popupText);
    // Narrower than it needs, it takes what it needs.
    CHECK(Near(LayoutPopup(c, m, false, Fake, 10000.0f, 10.0f).width, narrow.width));
}

TEST(a_cell_of_an_item_has_its_picture_before_its_text_as_an_icon_would)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"Guilds", Tone::Normal}};
    PopupCell jellyfish = Word("Cobalt Jellyfish");
    jellyfish.item      = 4443;
    PopupCell icon      = Word("Fire");
    icon.icon           = Icon::Fire;
    c.sections.push_back(PopupSection{"Turn-ins", {PopupRow{RowKind::Line, 0, {jellyfish}}, PopupRow{RowKind::Line, 0, {icon}}}});
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    const std::vector<const PopupPiece*> items = Of(l, PopupPiece::Kind::Item), icons = Of(l, PopupPiece::Kind::Icon);
    CHECK(items.size() == 1 && icons.size() == 1 && items.front()->item == 4443);
    CHECK(Near(items.front()->width, icons.front()->width) && Near(items.front()->height, icons.front()->height));
    CHECK(Near(Find(l, "Cobalt Jellyfish")->x, Find(l, "Fire")->x));
}

TEST(a_pairs_value_ends_at_its_cards_right_edge_and_its_label_at_the_left)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"Gil", Tone::Normal}};
    c.sections.push_back(PopupSection{"Currencies", {Labeled("Gil", Text("4,751")),
                                                        Labeled("Imperial Standing", Text("12"))}});
    const PopupLayout l    = LayoutPopup(c, m, false, Fake);
    const PopupPiece& card = *Of(l, PopupPiece::Kind::Card).front();
    const PopupPiece& gil = *Find(l, "4,751"), &standing = *Find(l, "12");
    CHECK(Near(gil.x + gil.width, standing.x + standing.width)); // the values line up at their right
    CHECK(gil.x + gil.width < card.x + card.width && gil.x + gil.width > card.x + card.width - m.popupText);
    CHECK(Near(Find(l, "Gil ")->x, Find(l, "Imperial Standing ")->x)); // the labels at their left
    CHECK(standing.x > Find(l, "Imperial Standing ")->x + Find(l, "Imperial Standing ")->width);
    // A value is drawn against the right of its box, so values that tick stay lined up at their right edge.
    CHECK(gil.right && standing.right && !Find(l, "Gil ")->right);
}

TEST(cards_not_beside_another_go_down_a_row_each_however_tall_and_three_beside_share_one)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"Mob", Tone::Normal}};
    for (const char* heading : {"One", "Two", "Three", "Four", "Five", "Six"})
    {
        PopupSection s{heading, {}};
        for (int i = 0; i < 4; ++i)
            s.rows.push_back(PopupRow{RowKind::Line, 0, {Word("row")}});
        c.sections.push_back(s);
    }
    const PopupLayout down = LayoutPopup(c, m, false, Fake);
    const auto stacked     = Of(down, PopupPiece::Kind::Card);
    CHECK(stacked.size() == 6);
    for (size_t i = 1; i < stacked.size(); ++i)
        CHECK(Near(stacked[i]->x, stacked[0]->x) && stacked[i]->y >= stacked[i - 1]->y + stacked[i - 1]->height);
    // Two to Four in a row, in their order left to right; Five and Six each a row under it.
    c.sections[2].beside = c.sections[3].beside = true;
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    const auto cards    = Of(l, PopupPiece::Kind::Card);
    CHECK(Near(cards[1]->y, cards[2]->y) && Near(cards[2]->y, cards[3]->y));
    CHECK(cards[2]->x > cards[1]->x + cards[1]->width && cards[3]->x > cards[2]->x + cards[2]->width);
    CHECK(Near(cards[3]->x + cards[3]->width, l.width - m.popupPadding));
    CHECK(cards[4]->y >= cards[1]->y + cards[1]->height && Near(cards[4]->x, cards[0]->x));
    CHECK(AllInside(l, m));
}

TEST(a_table_taller_than_the_room_sets_its_lines_side_by_side_in_its_card_and_drops_nothing)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"Weather", Tone::Normal}};
    c.sections.push_back(PopupSection{"Forecast", {PopupRow{RowKind::Line, 0, {Word("Today")}}}});
    PopupRow grid{RowKind::Grid, 2, {Word("Zone"), Word("Today")}};
    grid.header = true;
    for (int i = 0; i < 60; ++i)
    {
        grid.cells.push_back(Word(("Zone " + std::to_string(i)).c_str()));
        grid.cells.push_back(Word(i % 3 == 0 ? "Snow 50% wide" : "-"));
    }
    c.sections.push_back(PopupSection{"By Element", {grid}});
    c.sections.back().beside = true; // in the forecast's row, as the room there is what the table has to fit
    const PopupLayout whole = LayoutPopup(c, m, false, Fake);
    const float room        = whole.height / 3.0f;
    const PopupLayout l     = LayoutPopup(c, m, false, Fake, room);
    CHECK(l.height <= room + 0.01f && l.width > whole.width);
    CHECK(AllInside(l, m));
    // Still its own card, once, wider: its lines in groups side by side, each under the table's heads, in order down
    // each group before the next.
    CHECK_EQ(Of(l, PopupPiece::Kind::Card).size(), static_cast<size_t>(2));
    size_t headings = 0, heads = 0;
    for (const PopupPiece& p : l.pieces)
    {
        headings += p.span.text == "By Element"; // as typed, in every shape
        heads += p.span.text == "Zone";
    }
    CHECK(headings == 1 && heads >= 2);
    std::map<int, std::set<int>> chanceX; // by the zones' x, in whole pixels
    for (int i = 0; i < 60; ++i)
    {
        const PopupPiece* zone = Find(l, "Zone " + std::to_string(i));
        CHECK(zone != nullptr);
        const PopupPiece* chance = nullptr;
        for (const PopupPiece& p : l.pieces)
            if (&p != zone && Near(p.y, zone->y) && p.x > zone->x && (chance == nullptr || p.x < chance->x)) chance = &p;
        CHECK(chance != nullptr && chance->span.text == (i % 3 == 0 ? "Snow 50% wide" : "-"));
        chanceX[static_cast<int>(std::lround(zone->x))].insert(static_cast<int>(std::lround(chance->x)));
        if (i > 0)
        {
            const PopupPiece* before = Find(l, "Zone " + std::to_string(i - 1));
            CHECK(Near(before->x, zone->x) ? before->y < zone->y : before->x < zone->x);
        }
    }
    CHECK(chanceX.size() >= 2);
    for (const auto& [x, at] : chanceX)
        CHECK_EQ(at.size(), static_cast<size_t>(1));
    // With room for it whole, it stays one group.
    const PopupLayout roomy = LayoutPopup(c, m, false, Fake, 10000.0f);
    CHECK(Near(roomy.width, whole.width) && Near(roomy.height, whole.height));
}

TEST(a_card_too_tall_for_the_room_without_a_table_goes_on_beside_itself_in_its_row)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"Gil", Tone::Normal}};
    PopupSection currencies{"Currencies", {}};
    for (int i = 0; i < 40; ++i)
        currencies.rows.push_back(PopupRow{RowKind::Line, 0, {Word(("Currency " + std::to_string(i)).c_str())}});
    c.sections.push_back(currencies);
    c.sections.push_back(PopupSection{"Note", {PopupRow{RowKind::Line, 0, {Word("Under them")}}}});
    const float room    = LayoutPopup(c, m, false, Fake).height / 2.5f;
    const PopupLayout l = LayoutPopup(c, m, false, Fake, room);
    const auto cards    = Of(l, PopupPiece::Kind::Card);
    CHECK(l.height <= room + 0.01f && cards.size() >= 4);
    for (size_t i = 1; i + 1 < cards.size(); ++i)
        CHECK(Near(cards[i]->y, cards[0]->y) && cards[i]->x > cards[i - 1]->x);
    CHECK(cards.back()->y > cards[0]->y);
    for (int i = 0; i < 40; ++i)
        CHECK(Find(l, "Currency " + std::to_string(i)) != nullptr);
}

TEST(immune_icons_get_their_mark)
{
    const PopupLayout l = LayoutPopup(Sample(), MetricsFor(36, BarShape::Pills), true, Fake);
    CHECK(Of(l, PopupPiece::Kind::ImmuneMark).size() == 1);
}

TEST(a_titled_popup_has_a_round_pin_chip_at_the_top_right_with_its_pin_alone_filled_only_while_pinned)
{
    for (const BarShape shape : {BarShape::Pills, BarShape::Ornate})
    {
        const BarMetrics m = MetricsFor(36, shape);
        const PopupLayout pinned = LayoutPopup(Sample(), m, true, Fake);
        const PopupLayout loose  = LayoutPopup(Sample(), m, false, Fake);
        for (const auto& [l, lit] : {std::pair{&pinned, true}, std::pair{&loose, false}})
        {
            const PopupPiece* chip = nullptr;
            const PopupPiece* mark = nullptr;
            for (const PopupPiece& p : l->pieces)
            {
                if (p.kind == PopupPiece::Kind::PinChip && Near(p.x, l->pin.x) && Near(p.y, l->pin.y)) chip = &p;
                if (p.kind == PopupPiece::Kind::Icon && p.tinted) mark = &p;
                CHECK(p.font != PopupFont::Pin || p.kind != PopupPiece::Kind::Text); // no word on it
            }
            CHECK(chip != nullptr && mark != nullptr && chip->open == lit);
            CHECK(Near(l->pin.width, l->pin.height)); // round
            CHECK(Near(l->pin.x + l->pin.width, l->width - m.popupPadding) && Near(l->pin.y, m.popupPadding));
            // The pin, grayed until pinned, in the middle of the chip.
            CHECK(mark->icon == Icon::Pinned && mark->span.tone == (lit ? Tone::Heading : Tone::Dim));
            CHECK(Near(mark->x - chip->x, chip->x + chip->width - mark->x - mark->width) &&
                  Near(mark->y - chip->y, chip->y + chip->height - mark->y - mark->height) && mark->width < chip->width);
        }
        CHECK(Near(pinned.width, loose.width)); // pinning never changes the popup's width
    }
    CHECK(LayoutPopup(PopupContent{}, MetricsFor(36, BarShape::Pills), false, Fake).pin.width == 0.0f);
}

TEST(the_cog_chip_sits_left_of_the_pin_and_settings_take_the_room_they_ask_in_place_of_the_sections)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Pills);
    const float pad     = m.popupPadding;
    const PopupLayout l = LayoutPopup(Sample(), m, false, Fake);
    // A round chip as tall as the pin's, beside it, its cog inside it; not lit.
    CHECK(l.cog.width > 0.0f && Near(l.cog.width, l.cog.height) && Near(l.cog.height, l.pin.height) && Near(l.cog.y, l.pin.y));
    CHECK(Near(l.cog.x + l.cog.width + 0.25f * m.popupText, l.pin.x)); // a quarter of a line apart: less than cells
    const std::vector<const PopupPiece*> chips = Of(l, PopupPiece::Kind::CogChip), cogs = Of(l, PopupPiece::Kind::Cog);
    CHECK(chips.size() == 1 && cogs.size() == 1 && !chips[0]->open);
    CHECK(cogs[0]->x > l.cog.x && cogs[0]->x + cogs[0]->width < l.cog.x + l.cog.width);
    CHECK(l.body.width == 0.0f && !Of(l, PopupPiece::Kind::Card).empty());

    const PopupLayout set = LayoutPopup(Sample(), m, true, Fake, 2000.0f, 0.0f, SettingsRoom{100.0f, 200.0f});
    CHECK(Of(set, PopupPiece::Kind::CogChip)[0]->open && Of(set, PopupPiece::Kind::Card).empty());
    CHECK(Near(set.body.x, pad) && set.body.y >= set.pin.y + set.pin.height && Near(set.body.height, 200.0f));
    CHECK(Near(set.body.width, set.width - 2.0f * pad) && Near(set.height, set.body.y + 200.0f + pad));
    // Wider settings widen the popup; a short room cuts them, as they scroll; not yet laid out, the title alone.
    CHECK(Near(LayoutPopup(Sample(), m, true, Fake, 2000.0f, 0.0f, SettingsRoom{900.0f, 200.0f}).width,
        900.0f + 2.0f * pad));
    const PopupLayout cut = LayoutPopup(Sample(), m, true, Fake, set.body.y + 50.0f + pad, 0.0f, SettingsRoom{100.0f, 200.0f});
    CHECK(Near(cut.body.height, 50.0f) && Near(cut.height, set.body.y + 50.0f + pad));
    const PopupLayout early = LayoutPopup(Sample(), m, true, Fake, 2000.0f, 0.0f, SettingsRoom{100.0f, 0.0f});
    CHECK(Near(early.height, early.lines[0].bottom + pad) && early.body.height == 0.0f);
    // A popup with nothing of its own still has its chips over the settings.
    const PopupLayout bare = LayoutPopup(PopupContent{}, m, true, Fake, 2000.0f, 0.0f, SettingsRoom{100.0f, 80.0f});
    CHECK(bare.pin.width > 0.0f && bare.cog.width > 0.0f && Near(bare.body.height, 80.0f));
    // One whose settings are somewhere else has its pin alone.
    PopupContent elsewhere = Sample();
    elsewhere.settings     = false;
    const PopupLayout alone = LayoutPopup(elsewhere, m, false, Fake);
    CHECK(alone.pin.width > 0.0f && alone.cog.width == 0.0f && Of(alone, PopupPiece::Kind::CogChip).empty());
}

TEST(a_pop_out_being_designed_shows_its_cards_beside_its_settings_at_their_own_size_shrunk_only_to_the_room_as_a_picture)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const float pad    = m.popupPadding;
    PopupContent content = Sample();
    content.sections[0].collapsePress = "collapse elements"; // a card chip, which a picture of the cards has not
    const PopupLayout real = LayoutPopup(content, m, true, Fake, 2000.0f, 0.0f, std::nullopt);
    const std::vector<const PopupPiece*> stacked = Of(real, PopupPiece::Kind::Card);
    CHECK(stacked.size() == 2);
    if (stacked.size() != 2) return;
    // The gap between two cards, which the cards keep from the settings too.
    const float gap = stacked[1]->y - (stacked[0]->y + stacked[0]->height);
    const SettingsRoom right{300.0f, 200.0f, SettingsPreview::Cards};
    SettingsRoom left = right;
    left.cardsLeft    = true;
    const PopupLayout l = LayoutPopup(content, m, true, Fake, 2000.0f, 0.0f, right);
    const float top     = l.lines[0].bottom + m.rowGap; // under the title, as the cards start
    const float cardsBottom = real.lines.back().bottom, cardsWidth = real.width - 2.0f * pad, cardsHeight = cardsBottom - top;
    // The same cards where the real pop-out has them, unscaled in the layout (RmlUi scales and moves them).
    const auto cards = [](const PopupLayout& p) {
        std::vector<std::tuple<float, float, float, float>> out;
        for (const PopupPiece* c : Of(p, PopupPiece::Kind::Card)) out.emplace_back(c->x, c->y, c->width, c->height);
        return out;
    };
    CHECK(gap > 0.0f && cards(l) == cards(real));
    // The settings at their own width and height under the title, the cards at their own size right of them.
    CHECK(l.preview && Near(l.preview->scale, 1.0f) && Near(l.preview->top, top) && Near(l.preview->shift, 300.0f + gap));
    CHECK(Near(l.body.x, pad) && Near(l.body.y, top) && Near(l.body.width, 300.0f) && Near(l.body.height, 200.0f));
    CHECK(Near(l.width, 300.0f + gap + cardsWidth + 2.0f * pad) && Near(l.height, std::max(top + 200.0f, cardsBottom) + pad));
    // Toward the middle of a screen on their left, the cards go first and the settings after them.
    const PopupLayout toLeft = LayoutPopup(content, m, true, Fake, 2000.0f, 0.0f, left);
    CHECK(cards(toLeft) == cards(real) && Near(toLeft.preview->shift, 0.0f) && Near(toLeft.body.x, pad + cardsWidth + gap));
    CHECK(Near(toLeft.width, l.width) && Near(toLeft.body.width, 300.0f));
    // A picture: no chip or scroll of a card; the title's pin and cog kept.
    CHECK(l.chips.empty() && l.scrolls.empty() && l.pin.width > 0.0f && l.cog.width > 0.0f);
    CHECK(real.chips.size() == 1); // the collapse chip was there to drop
    // The popup kept as wide as it has been (least) widens the popup, not the cards or the settings.
    const PopupLayout kept = LayoutPopup(content, m, true, Fake, 2000.0f, 1000.0f, right);
    CHECK(cards(kept) == cards(real) && Near(kept.width, 1000.0f) && Near(kept.body.width, 300.0f));
    // Taller than the room under the title, they shrink to it: the room of the taller card alone, which no card
    // outgrows, so none goes on beside itself. The settings are cut to it and scroll.
    const float under = std::max(stacked[0]->height, stacked[1]->height), room = top + under + pad;
    const PopupLayout small = LayoutPopup(content, m, true, Fake, room, 0.0f, right);
    CHECK(cards(small) == cards(real) && Near(small.preview->scale, under / cardsHeight));
    CHECK(Near(small.lines.back().bottom, top + under) && Near(small.body.y, top) && Near(small.body.height, under));
    CHECK(Near(small.width, 300.0f + gap + cardsWidth * under / cardsHeight + 2.0f * pad) && Near(small.height, room));
    // Not yet laid out, the title and the cards alone; a pop-out of no cards has the settings alone under the title.
    const PopupLayout early = LayoutPopup(content, m, true, Fake, 2000.0f, 0.0f, SettingsRoom{100.0f, 0.0f, SettingsPreview::Cards});
    CHECK(Near(early.height, cardsBottom + pad) && early.body.height == 0.0f);
    for (const bool side : {false, true})
    {
        const PopupLayout bare =
            LayoutPopup(PopupContent{}, m, true, Fake, 2000.0f, 0.0f, SettingsRoom{100.0f, 80.0f, SettingsPreview::Cards, side});
        CHECK(Of(bare, PopupPiece::Kind::Card).empty() && Near(bare.body.x, pad) && Near(bare.body.y, bare.lines[0].bottom + m.rowGap));
        CHECK(Near(bare.body.height, 80.0f) && Near(bare.height, bare.body.y + 80.0f + pad) && bare.preview);
    }
    // Without the preview, as before: no cards.
    CHECK(Of(LayoutPopup(content, m, true, Fake, 2000.0f, 0.0f, SettingsRoom{100.0f, 200.0f}), PopupPiece::Kind::Card).empty());
}

TEST(an_empty_popup_is_just_its_padding_and_minimum_width)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Pills);
    const PopupLayout l = LayoutPopup(PopupContent{}, m, false, Fake);
    CHECK(l.pieces.empty());
    CHECK(Near(l.width, m.popupText * 12.0f + 2.0f * m.popupPadding));
    CHECK(Near(l.height, 2.0f * m.popupPadding));
}

TEST(every_section_is_a_card_with_or_without_a_heading)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    const PopupLayout l = LayoutPopup(OneRow(PopupRow{RowKind::Line, 0, {Word("Zulkheim")}}), m, false, Fake);
    const std::vector<const PopupPiece*> cards = Of(l, PopupPiece::Kind::Card);
    const PopupPiece* word = Find(l, "Zulkheim");
    CHECK(cards.size() == 1 && word != nullptr);
    CHECK(word->x > cards[0]->x && word->y > cards[0]->y && word->x + word->width < cards[0]->x + cards[0]->width);
    CHECK(Of(l, PopupPiece::Kind::Text).size() == 2); // the title and the word: no heading
}

TEST(rows_without_cells_add_no_pieces_and_a_grid_without_cells_does_not_divide_by_zero)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    PopupContent c     = OneRow(PopupRow{RowKind::Grid, 3, {}});
    c.sections[0].rows.push_back(PopupRow{RowKind::Line, 0, {}});
    c.sections[0].rows.push_back(PopupRow{RowKind::Tags, 0, {}});
    c.sections[0].rows.push_back(PopupRow{RowKind::Grid, 0, {}});
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    CHECK_EQ(l.pieces.size(), static_cast<size_t>(5)); // the title, the pin's chip and picture, and the cog's chip and cog
    CHECK(AllInside(l, m));
}

TEST(a_grid_without_columns_is_one_line_of_cells)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    for (const int columns : {0, -2})
    {
        const PopupLayout l =
            LayoutPopup(OneRow(PopupRow{RowKind::Grid, columns, {Word("aa"), Word("bbbb"), Word("c")}}), m, false, Fake);
        std::vector<const PopupPiece*> words;
        for (const PopupPiece& p : l.pieces)
            if (p.kind == PopupPiece::Kind::Text && p.font == PopupFont::Text) words.push_back(&p);
        CHECK_EQ(words.size(), static_cast<size_t>(3));
        CHECK(Near(words[0]->y, words[1]->y) && Near(words[1]->y, words[2]->y));
        CHECK(words[1]->x > words[0]->x + words[0]->width && words[2]->x > words[1]->x + words[1]->width);
    }
}

TEST(a_grid_wider_than_its_cells_stays_on_one_line_and_a_short_last_line_keeps_the_columns)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    const PopupLayout wide =
        LayoutPopup(OneRow(PopupRow{RowKind::Grid, 4, {Word("aa"), Word("bb")}}), m, false, Fake);
    CHECK(Near(Of(wide, PopupPiece::Kind::Text)[1]->y, Of(wide, PopupPiece::Kind::Text)[2]->y));

    const PopupLayout wrapped = LayoutPopup(
        OneRow(PopupRow{RowKind::Grid, 2, {Word("a"), Word("bbb"), Word("cc"), Word("d"), Word("eeeee")}}), m, false, Fake);
    const std::vector<const PopupPiece*> t = Of(wrapped, PopupPiece::Kind::Text); // [0] is the title
    CHECK_EQ(t.size(), static_cast<size_t>(6));
    CHECK(Near(t[1]->x, t[3]->x) && Near(t[3]->x, t[5]->x));
    CHECK(Near(t[2]->x, t[4]->x));
    CHECK(t[3]->y > t[1]->y && t[5]->y > t[3]->y && Near(t[1]->y, t[2]->y));
    CHECK(AllInside(wrapped, m));
}

TEST(each_tag_gets_a_frame_around_its_text)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Pills);
    const PopupLayout l = LayoutPopup(OneRow(PopupRow{RowKind::Tags, 0, {Word("Fire"), Word("Ice")}}), m, false, Fake);
    const std::vector<const PopupPiece*> tags = Of(l, PopupPiece::Kind::Tag);
    CHECK_EQ(tags.size(), static_cast<size_t>(2));
    const std::vector<const PopupPiece*> texts = Of(l, PopupPiece::Kind::Text); // [0] is the title
    for (size_t i = 0; i < 2; ++i)
    {
        const PopupPiece& tag = *tags[i];
        const PopupPiece& txt = *texts[i + 1];
        const TextSize ink    = Fake(txt.span, txt.font);
        CHECK(txt.x > tag.x && txt.x + txt.width < tag.x + tag.width);
        // Centered by its ink: as much room above its capitals as below its descenders.
        const float above = txt.y + ink.inkTop - tag.y, below = tag.y + tag.height - (txt.y + ink.inkBottom);
        CHECK(above > 0.0f && Near(above, below));
    }
    CHECK(tags[1]->x > tags[0]->x + tags[0]->width);
    CHECK(AllInside(l, m));
}

TEST(tags_and_immune_marks_keep_inside_their_frames_and_rows_at_every_pop_out_scale)
{
    PopupContent c = Sample();
    c.sections.front().rows.push_back(PopupRow{RowKind::Tags, 0, {Word("Aggressive"), Word("NM")}});
    PopupRow immune{RowKind::Line, 0, {ImmuneTo("Bind"), PopupCell{Icon::LightSleep, true, {}}}};
    c.sections.push_back(PopupSection{"Spawn", {immune}});
    for (const float scale : {0.8f, 1.2f, 2.0f}) // the fake text is 14 px whatever the size
        for (const BarShape shape : {BarShape::Pills, BarShape::Ornate})
        {
            const BarMetrics m  = MetricsFor(45, shape, kDefaultFontRatio, scale);
            const PopupLayout l = LayoutPopup(c, m, true, Fake);
            CHECK(Of(l, PopupPiece::Kind::ImmuneMark).size() == 3 && Of(l, PopupPiece::Kind::Tag).size() == 2);
            CHECK(Of(l, PopupPiece::Kind::Card).size() == 3);
            CHECK(AllInside(l, m));
        }
}

TEST(a_heading_wider_than_the_rows_widens_its_card_and_the_popup)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    PopupContent c     = OneRow(PopupRow{RowKind::Line, 0, {Word("short")}});
    c.sections[0].heading   = std::string(60, 'h');
    const PopupLayout l     = LayoutPopup(c, m, false, Fake);
    const PopupPiece& card  = *Of(l, PopupPiece::Kind::Card).front();
    const PopupPiece& title = *Find(l, std::string(60, 'h'));
    CHECK(card.width > title.width + 2.0f * (title.x - card.x) - 0.01f);
    CHECK(Near(l.width, card.width + 2.0f * m.popupPadding));
    CHECK(AllInside(l, m));
}

TEST(a_section_without_a_heading_has_no_rule)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Ornate);
    const PopupLayout l =
        LayoutPopup(OneRow(PopupRow{RowKind::Line, 0, {Word("x")}}), m, false, Fake);
    CHECK(Of(l, PopupPiece::Kind::Rule).empty());
}

TEST(a_pinned_popup_with_a_long_title_keeps_the_mark_clear_of_the_title)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    PopupContent c;
    c.icon  = Icon::AggroNQ;
    c.title = {{"A very long mob name that is wider than the minimum", Tone::Normal}};
    const PopupLayout l = LayoutPopup(c, m, true, Fake);
    const PopupPiece& title = l.pieces[1];
    CHECK(l.pin.x > title.x + title.width);
    CHECK(AllInside(l, m));
}

namespace
{
    // A title with the pin mark, an untitled section with a line and tags, a two-line grid, immune icons and a
    // three-line section: every kind of piece, and headings with rows of each kind under them.
    PopupContent Tall()
    {
        PopupContent c = Sample();
        c.sections.insert(c.sections.begin(),
            PopupSection{"", {PopupRow{RowKind::Line, 0, {Word("ID 220")}},
                                 PopupRow{RowKind::Tags, 0, {Word("Aggressive"), Word("Links"), Word("NM")}}}});
        c.sections.push_back(PopupSection{"Spawn", {PopupRow{RowKind::Line, 0, {Word("Respawn 5:00")}},
                                                       PopupRow{RowKind::Line, 0, {Word("Placeholder for Billy")}},
                                                       PopupRow{RowKind::Line, 0, {Word("Back in 4:59")}}}});
        return c;
    }

    bool SamePiece(const PopupPiece& a, const PopupPiece& b)
    {
        return a.kind == b.kind && a.x == b.x && a.y == b.y && a.width == b.width && a.span.text == b.span.text;
    }

    float Bottom(const PopupPiece& p) { return p.y + p.height; }

    // The title's line: its icon and the name beside it.
    float TitleBottom(const PopupLayout& l)
    {
        return std::max(Bottom(*Of(l, PopupPiece::Kind::Icon).front()), Bottom(*Find(l, "Goblin")));
    }

    constexpr const char* kBodyKey = "body/of-target";

    // The body's own scrollbar is on the title's line, which no card's is.
    bool BodyBar(const PopupPiece& p)
    {
        return p.line == 0 && (p.kind == PopupPiece::Kind::ScrollTrack || p.kind == PopupPiece::Kind::ScrollThumb);
    }

    std::vector<PopupPiece> WithoutBodyBar(const PopupLayout& l)
    {
        std::vector<PopupPiece> out;
        for (const PopupPiece& p : l.pieces)
            if (!BodyBar(p)) out.push_back(p);
        return out;
    }

    // A row's pitch in whole pixels: the line the body scrolls by.
    float Step(const BarMetrics& m) { return std::round(m.popupText + m.rowGap); }

    // Where the cards start, in whole pixels: the top of the body that scrolls.
    float CardsTop(const PopupLayout& l)
    {
        float top = l.height;
        for (const PopupPiece& p : l.pieces)
            if (p.line > 0) top = std::min(top, p.y);
        return std::round(top);
    }

    bool NearRect(const BarRect& a, const BarRect& b)
    {
        return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.width, b.width) && Near(a.height, b.height);
    }
}

TEST(a_popup_that_fits_does_not_scroll)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Ornate);
    const PopupLayout l = LayoutPopup(Tall(), m, true, Fake);
    for (const float room : {l.height, l.height + 100.0f})
    {
        PopupLayout s = l;
        ScrollPopup(s, room, m, 3, kBodyKey);
        CHECK(Near(s.height, l.height) && Near(s.width, l.width) && s.pieces.size() == l.pieces.size());
        CHECK(s.scrolls.empty() && s.view == BarRect{});
        for (size_t i = 0; i < l.pieces.size(); ++i)
            CHECK(SamePiece(s.pieces[i], l.pieces[i]));
    }
}

// A popup taller than the room under the panel is that tall: its title stays, and its cards scroll under it by a
// row's pitch a line, with a scrollbar down its right padding the view's share of the cards long.
TEST(a_popup_taller_than_its_room_scrolls_its_cards_under_its_title)
{
    constexpr float kOver = 100.0f;
    for (const int h : {24, 36, 64})
        for (const BarShape shape : {BarShape::Pills, BarShape::Ornate})
        {
            const BarMetrics m  = MetricsFor(h, shape);
            const PopupLayout l = LayoutPopup(Tall(), m, true, Fake);
            const float room = l.height - kOver, step = Step(m), top = CardsTop(l);
            const float tall = room - m.popupPadding - top;
            const auto most  = static_cast<size_t>(std::ceil(kOver / step));
            CHECK(top > TitleBottom(l) && tall > 0.0f);
            for (size_t scrolled = 0; scrolled <= most + 1; ++scrolled)
            {
                PopupLayout s = l;
                ScrollPopup(s, room, m, scrolled, kBodyKey);
                CHECK(Near(s.height, room) && Near(s.width, l.width));
                CHECK(NearRect(s.view, BarRect{0.0f, top, l.width, tall}));
                CHECK(s.pin == l.pin && s.cog == l.cog);
                // Every piece kept: the title's where they were, the cards' up as far as the lines scrolled, and no
                // further than the room is short.
                const float offset = std::min(static_cast<float>(scrolled) * step, kOver);
                const std::vector<PopupPiece> kept = WithoutBodyBar(s);
                CHECK_EQ(kept.size(), l.pieces.size());
                for (size_t i = 0; i < kept.size() && i < l.pieces.size(); ++i)
                {
                    const PopupPiece& was = l.pieces[i];
                    CHECK(kept[i].kind == was.kind && kept[i].span.text == was.span.text && kept[i].x == was.x &&
                          Near(kept[i].y, was.line > 0 ? was.y - offset : was.y) && kept[i].height == was.height);
                }
                CHECK_EQ(s.scrolls.size(), static_cast<size_t>(1));
                if (s.scrolls.empty()) continue;
                const PopupScroll& body = s.scrolls.back();
                CHECK(body.key == kBodyKey && body.most == most);
                CHECK(NearRect(BarRect{body.x, body.y, body.width, body.height}, s.view));
                CHECK(NearRect(body.grip, BarRect{l.width - m.popupPadding, top, m.popupPadding, tall}));
                std::vector<const PopupPiece*> bar;
                for (const PopupPiece& p : s.pieces)
                    if (BodyBar(p)) bar.push_back(&p);
                CHECK_EQ(bar.size(), static_cast<size_t>(2));
                if (bar.size() != 2) continue;
                const PopupPiece &track = *bar[0], &thumb = *bar[1];
                CHECK(track.kind == PopupPiece::Kind::ScrollTrack && thumb.kind == PopupPiece::Kind::ScrollThumb);
                CHECK(Near(track.y, top) && Near(track.height, tall));
                CHECK(track.x > l.width - m.popupPadding && track.x + track.width < l.width && thumb.x == track.x);
                CHECK(Near(thumb.height, tall * tall / (tall + kOver)) && Near(body.thumb, thumb.height));
                CHECK(Near(thumb.y, top + (tall - thumb.height) * offset / kOver));
                if (scrolled == 0) CHECK(Near(thumb.y, track.y));
                if (scrolled < most) continue;
                // At its end the thumb is at the track's foot, and the last card's foot at the view's.
                CHECK(Near(Bottom(thumb), Bottom(track)));
                float lowest = 0.0f;
                for (const PopupPiece* card : Of(s, PopupPiece::Kind::Card))
                    lowest = std::max(lowest, Bottom(*card));
                CHECK(Near(lowest, top + tall));
            }
        }
}

// A tab or a socket scrolled partly out of the view takes presses and the wheel only where it shows, and none once it
// is wholly under the title; a socket's scrollbar keeps its whole track to drag along.
TEST(what_scrolls_out_of_the_view_takes_presses_only_where_it_shows)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Pills);
    const PopupLayout l = LayoutPopup(Zones(0), m, false, Fake);
    CHECK(l.chips.size() == 1 && l.scrolls.size() == 1);
    if (l.chips.size() != 1 || l.scrolls.size() != 1) return;
    const PopupTabChip tab   = l.chips.front();
    const PopupScroll socket = l.scrolls.front();
    const float top = CardsTop(l), step = Step(m), tabFoot = tab.y + tab.height, socketFoot = socket.y + socket.height;
    {
        // The room short by the tab and a pixel more.
        const float over = tabFoot - top + 1.0f, room = l.height - over, foot = room - m.popupPadding;
        const auto most  = static_cast<size_t>(std::ceil(over / step));
        // A line's scroll that puts the tab's top under the title and leaves its foot in view, and the socket's
        // top in view and its foot under the view's.
        const auto half      = static_cast<size_t>(std::ceil((tab.y - top + 1.0f) / step));
        const float halfDown = static_cast<float>(half) * step;
        CHECK(halfDown < tabFoot - top && tabFoot - halfDown < foot && socket.y - halfDown > top &&
              socketFoot - halfDown > foot);
        PopupLayout s = l;
        ScrollPopup(s, room, m, half, kBodyKey);
        CHECK_EQ(s.chips.size(), static_cast<size_t>(1));
        if (!s.chips.empty())
        {
            const PopupTabChip& cut = s.chips.front();
            CHECK(cut.key == tab.key && cut.tab == tab.tab && cut.x == tab.x && cut.width == tab.width);
            CHECK(Near(cut.y, top) && Near(cut.height, tabFoot - halfDown - top));
        }
        // The socket moved up, cut at the view's foot; the body's scroll after it, so the wheel finds the socket first.
        CHECK(s.scrolls.size() == 2 && s.scrolls.back().key == kBodyKey);
        const PopupScroll& moved = s.scrolls.front();
        CHECK(moved.key == socket.key && Near(moved.y, socket.y - halfDown) && Near(moved.y + moved.height, foot));
        CHECK(NearRect(moved.grip, BarRect{socket.grip.x, socket.grip.y - halfDown, socket.grip.width, socket.grip.height}));
        // At the end, the tab is wholly under the title.
        s = l;
        ScrollPopup(s, room, m, most, kBodyKey);
        CHECK(s.chips.empty());
    }
    // The room short by all of the socket but its last pixel: at the end it shows that pixel, its track as it was,
    // moved.
    const float over = socketFoot - top - 1.0f, room = l.height - over;
    const auto most  = static_cast<size_t>(std::ceil(over / step));
    PopupLayout s    = l;
    ScrollPopup(s, room, m, most, kBodyKey);
    CHECK(s.scrolls.size() == 2 && s.scrolls.front().key == socket.key);
    const PopupScroll& end = s.scrolls.front();
    CHECK(Near(end.y, top) && Near(end.height, 1.0f) && Near(end.x, socket.x) && Near(end.width, socket.width));
    CHECK(NearRect(end.grip, BarRect{socket.grip.x, socket.grip.y - over, socket.grip.width, socket.grip.height}));
    // Two pixels shorter, the socket is wholly under the title: gone.
    s = l;
    ScrollPopup(s, room - 2.0f, m, most + 1, kBodyKey);
    CHECK(s.scrolls.size() == 1 && s.scrolls.front().key == kBodyKey);
}

TEST(a_popup_with_no_room_under_its_title_keeps_the_title_alone)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Ornate);
    const PopupLayout l = LayoutPopup(Tall(), m, true, Fake);
    PopupLayout s       = l;
    ScrollPopup(s, CardsTop(l) + m.popupPadding - 0.5f, m, 0, kBodyKey);
    CHECK_EQ(s.pieces.size(), static_cast<size_t>(6)); // the icon, the name, the pin's chip and picture, the cog's chip and cog
    CHECK(Find(s, "Goblin") != nullptr && Of(s, PopupPiece::Kind::PinChip).size() == 1);
    CHECK(s.chips.empty() && s.scrolls.empty() && s.view == BarRect{});
    CHECK(Near(s.height, TitleBottom(l) + m.popupPadding));
}

TEST(a_grid_cell_sits_against_its_columns_left_middle_or_right_as_it_asks)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupCell left = Word("ab"), middle = Word("cd"), right = Word("ef");
    middle.align = Align::Center;
    right.align  = Align::Right;
    // One column of three lines under a wide head: each short cell where its alignment puts it in the head's width.
    PopupRow grid{RowKind::Grid, 1, {Word("a long head"), left, middle, right}};
    const PopupLayout l = LayoutPopup(OneRow(grid), m, false, Fake);
    const PopupPiece* head = Find(l, "a long head");
    const PopupPiece *a = Find(l, "ab"), *c = Find(l, "cd"), *e = Find(l, "ef");
    CHECK(head && a && c && e);
    CHECK(Near(a->x, head->x));
    CHECK(Near(c->x + c->width / 2.0f, head->x + head->width / 2.0f));
    CHECK(Near(e->x + e->width, head->x + head->width));
}

TEST(a_pressable_cell_is_a_chip_over_it_that_tells_its_press_and_its_tinted_icon_takes_its_color)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupCell star;
    star.icon  = Icon::StarEmpty;
    star.tint  = Text("", Tone::Dim);
    star.press = "favorite gil";
    const PopupLayout l = LayoutPopup(OneRow(PopupRow{RowKind::Line, 0, {star, Word("Gil")}}), m, false, Fake);
    const auto chip = std::ranges::find_if(l.chips, [](const PopupTabChip& c) { return c.press; });
    CHECK(chip != l.chips.end() && chip->tab == "favorite gil");
    const auto icon = std::ranges::find_if(l.pieces, [](const PopupPiece& p) { return p.kind == PopupPiece::Kind::Icon && p.icon == Icon::StarEmpty; });
    CHECK(icon != l.pieces.end() && icon->tinted && icon->span.tone == Tone::Dim);
    CHECK(Near(chip->x, icon->x) && Near(chip->y, icon->y) && chip->width >= icon->width && chip->height >= icon->height);
    CHECK(chip->x + chip->width < Find(l, "Gil")->x + 0.01f); // the star's cell alone
}

namespace
{
    // A card of a long line, then rows of buttons: the line makes the card wider than its buttons need.
    PopupLayout Buttons(std::vector<std::vector<PopupCell>> rows, const BarMetrics& m)
    {
        PopupContent c;
        c.title = {{"Mob", Tone::Normal}};
        PopupSection section{"", {PopupRow{RowKind::Line, 0, {Word("A line much longer than any of the buttons under it")}}}};
        for (std::vector<PopupCell>& cells : rows)
        {
            PopupRow row{RowKind::Tags, 0, std::move(cells)};
            row.buttons = true;
            section.rows.push_back(std::move(row));
        }
        c.sections.push_back(std::move(section));
        return LayoutPopup(c, m, false, Fake);
    }

    PopupCell Button(const char* text)
    {
        PopupCell cell = Word(text);
        cell.press     = text;
        return cell;
    }

    const PopupTabChip* PressOf(const PopupLayout& l, const std::string& tells)
    {
        for (const PopupTabChip& chip : l.chips)
            if (chip.press && chip.tab == tells) return &chip;
        return nullptr;
    }
}

TEST(a_rows_buttons_share_the_cards_inside_evenly_with_their_text_centered_and_press_all_over)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const PopupLayout l = Buttons({{Button("Go"), Button("Disband Party")}, {Button("Leave")}}, m);
    const PopupPiece& card = *Of(l, PopupPiece::Kind::Card)[0];
    const PopupPiece& line = *Find(l, "A line much longer than any of the buttons under it");
    const float left = line.x, right = card.x + card.width - (line.x - card.x);
    const std::vector<const PopupPiece*> tags = Of(l, PopupPiece::Kind::Tag);
    CHECK(tags.size() == 3);
    // Two a row: equally wide, from the inside's left to its right, as far apart as two ordinary tags.
    CHECK(Near(tags[0]->x, left) && Near(tags[1]->x + tags[1]->width, right) && Near(tags[0]->width, tags[1]->width));
    const PopupLayout plain = LayoutPopup(OneRow(PopupRow{RowKind::Tags, 0, {Word("Go"), Word("Disband Party")}}), m, false, Fake);
    const std::vector<const PopupPiece*> usual = Of(plain, PopupPiece::Kind::Tag);
    CHECK(Near(tags[1]->x - tags[0]->x - tags[0]->width, usual[1]->x - usual[0]->x - usual[0]->width));
    CHECK(tags[0]->width > usual[1]->width + 1.0f); // wider than its longest label needs
    // One alone fills the inside.
    CHECK(Near(tags[2]->x, left) && Near(tags[2]->x + tags[2]->width, right));
    const char* labels[] = {"Go", "Disband Party", "Leave"};
    for (size_t i = 0; i < 3; ++i)
    {
        const PopupPiece& text = *Find(l, labels[i]);
        CHECK(Near(text.x + text.width / 2.0f, tags[i]->x + tags[i]->width / 2.0f));
        CHECK(text.y > tags[i]->y && text.y + text.height < tags[i]->y + tags[i]->height + 2.0f);
        const PopupTabChip* chip = PressOf(l, labels[i]);
        CHECK(chip != nullptr && Near(chip->x, tags[i]->x) && Near(chip->y, tags[i]->y) &&
              Near(chip->width, tags[i]->width) && Near(chip->height, tags[i]->height));
    }
    CHECK(std::ranges::count_if(l.chips, [](const PopupTabChip& c) { return c.press; }) == 3);
}

TEST(a_buttons_look_goes_onto_its_tag)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupCell lit = Button("Leave");
    lit.look      = ButtonLook::Hovered;
    const PopupLayout l = Buttons({{Button("Go"), lit}}, m);
    const std::vector<const PopupPiece*> tags = Of(l, PopupPiece::Kind::Tag);
    CHECK(tags.size() == 2 && tags[0]->look == ButtonLook::Plain && tags[1]->look == ButtonLook::Hovered);
}

TEST(a_row_of_buttons_keeps_room_for_the_text_it_names_so_a_longer_label_does_not_widen_the_card)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    // Labels long enough that the pop-out's least width plays no part.
    const char *label = "Disband the Whole Party", *longer = "A text much longer than either of the labels";
    const auto laid = [&](const char* second, bool room) {
        PopupRow row{RowKind::Tags, 0, {Button("Set Target as Leader"), Button(second)}};
        row.buttons = true;
        if (room) row.roomFor = longer;
        return LayoutPopup(OneRow(row), m, false, Fake);
    };
    const float measured = Fake(Span{longer}, PopupFont::Text).width - Fake(Span{label}, PopupFont::Text).width;
    CHECK(Near(laid(label, true).width - laid(label, false).width, 2.0f * measured));
    CHECK(Near(laid(label, true).width, laid(longer, true).width));
}

TEST(a_tabs_icon_goes_before_its_name_inside_its_chip)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"Weather", Tone::Normal}};
    PopupSection section{"By Element", {}};
    section.tabs = {PopupTab{{"Fire", Tone::Normal}, {PopupRow{RowKind::Line, 0, {Word("x")}}}, Icon::Fire},
        PopupTab{{"Ice", Tone::Normal}, {PopupRow{RowKind::Line, 0, {Word("y")}}}, Icon::Ice}};
    c.sections.push_back(section);
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    for (const PopupTabChip& chip : l.chips)
    {
        const PopupPiece* name = Find(l, chip.tab);
        const PopupPiece* icon = nullptr;
        for (const PopupPiece& p : l.pieces)
            if (p.kind == PopupPiece::Kind::Icon && p.x >= chip.x && p.x < chip.x + chip.width && p.y >= chip.y &&
                p.y + p.height <= chip.y + chip.height)
                icon = &p;
        CHECK(icon != nullptr);
        CHECK(icon->x + icon->width < name->x && name->x + name->width <= chip.x + chip.width);
        CHECK(Near(icon->x - chip.x, chip.x + chip.width - (name->x + name->width))); // the two centered in it
    }
}

TEST(a_tabs_game_picture_goes_before_its_name_inside_its_chip)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"World Info", Tone::Normal}};
    PopupSection section{"Conquest", {}};
    PopupTab sandy{{"San d'Oria", Tone::Normal}, {LineOf("Ronfaure")}};
    sandy.picture = GamePicture::SanDoriaCrest;
    PopupTab bastok{{"Bastok", Tone::Normal}, {LineOf("Gustaberg")}};
    bastok.picture = GamePicture::BastokCrest;
    section.tabs = {sandy, bastok};
    c.sections.push_back(section);
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    for (const PopupTabChip& chip : l.chips)
    {
        const PopupPiece* name    = Find(l, chip.tab);
        const PopupPiece* picture = nullptr;
        for (const PopupPiece& p : l.pieces)
            if (p.kind == PopupPiece::Kind::Picture && p.x >= chip.x && p.x < chip.x + chip.width) picture = &p;
        CHECK(picture != nullptr && picture->picture == (chip.tab == "Bastok" ? GamePicture::BastokCrest : GamePicture::SanDoriaCrest));
        CHECK(picture->x + picture->width < name->x && name->x + name->width <= chip.x + chip.width);
    }
}

TEST(a_tabs_list_reaches_the_bottom_of_a_card_made_taller_by_the_one_beside_it)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"World Info", Tone::Normal}};
    PopupSection conquest{"Conquest", {}};
    for (const char* name : {"Windurst", "Bastok"})
    {
        PopupRow region = LineOf("Region");
        region.nested   = true;
        conquest.tabs.push_back(PopupTab{Text(name), {region}});
    }
    c.sections.push_back(conquest);
    PopupSection travel{"Travel", {}};
    for (int i = 0; i < 12; ++i)
        travel.rows.push_back(Labeled("Route", Text("5:16")));
    travel.beside = true;
    c.sections.push_back(travel);
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    const PopupPiece& card   = *Of(l, PopupPiece::Kind::Card).at(0);
    const PopupPiece& socket = *Of(l, PopupPiece::Kind::Socket).at(0);
    CHECK(card.height > 2.0f * (socket.y - card.y)); // made much taller than its own rows
    CHECK(Near(card.y + card.height - (socket.y + socket.height), socket.x - card.x)); // its padding below, as at its side
}

TEST(a_popup_without_a_title_has_its_pin_alone_at_its_top_right)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.sections.push_back(PopupSection{"Forecast", {PopupRow{RowKind::Line, 0, {Word("Sunny")}}}});
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    CHECK(l.pin.width > 0.0f && Near(l.pin.y, m.popupPadding) && Near(l.pin.x + l.pin.width, l.width - m.popupPadding));
    for (const PopupPiece& p : l.pieces)
        if (p.kind == PopupPiece::Kind::Card) CHECK(p.y >= l.pin.y + l.pin.height); // the cards under it
}

TEST(a_cells_game_picture_goes_before_its_text_as_an_icon_does)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupCell pictured = Word("Bastok"), iconed = Word("Bastok");
    pictured.picture   = GamePicture::BastokCrest;
    iconed.icon        = Icon::Fire;
    const PopupLayout a = LayoutPopup(OneRow(PopupRow{RowKind::Line, 0, {pictured}}), m, false, Fake);
    const PopupLayout b = LayoutPopup(OneRow(PopupRow{RowKind::Line, 0, {iconed}}), m, false, Fake);
    const auto first = [](const PopupLayout& l, PopupPiece::Kind kind) {
        return std::ranges::find_if(l.pieces, [kind](const PopupPiece& p) { return p.kind == kind && !p.tinted; });
    };
    const auto picture = first(a, PopupPiece::Kind::Picture), icon = first(b, PopupPiece::Kind::Icon);
    CHECK(picture != a.pieces.end() && picture->picture == GamePicture::BastokCrest);
    CHECK(Near(picture->x, icon->x) && Near(picture->width, icon->width) && Near(Find(a, "Bastok")->x, Find(b, "Bastok")->x));
}

TEST(a_crests_name_value_and_star_are_centered_on_the_crest)
{
    // The zone popup's Influence: the holder's crest, its name, its star, and its share.
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupCell nation = Word("Bastok");
    nation.picture   = GamePicture::BastokCrest;
    nation.star      = true;
    const PopupLayout l =
        LayoutPopup(OneRow(PopupRow{RowKind::Pair, 0, {nation, Word("45%")}}), m, false, Fake);
    const auto first = [&](PopupPiece::Kind kind) { return *std::ranges::find(l.pieces, kind, &PopupPiece::kind); };
    const PopupPiece crest = first(PopupPiece::Kind::Picture), star = first(PopupPiece::Kind::Star);
    const float middle = crest.y + crest.height / 2.0f;
    const TextSize text = Fake(Span{"Bastok", Tone::Normal, 0}, PopupFont::Text);
    const PopupPiece* name = Find(l, "Bastok");
    CHECK(Near(name->y + (text.inkTop + text.inkBottom) / 2.0f, middle));
    CHECK(Near(star.y + star.height / 2.0f, middle));
    CHECK(Near(Find(l, "45%")->y, name->y));
}

TEST(a_trailing_grids_columns_after_the_first_sit_against_the_cards_right_as_one_block)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    for (const bool nested : {false, true})
    {
        PopupRow grid{RowKind::Grid, 3, {}};
        grid.trailing = true;
        grid.nested   = nested;
        for (const char* route : {"Jeuno to Bastok", "Kazham to Jeuno"})
        {
            PopupCell stage = Word("Arrives in");
            stage.align     = Align::Right;
            grid.cells.push_back(Word(route));
            grid.cells.push_back(std::move(stage));
            grid.cells.push_back(Word("5:16"));
        }
        PopupContent c;
        c.title = {{"World Info", Tone::Normal}};
        c.sections.push_back(PopupSection{"Travel", {grid}});
        // A wide card under it, so the travel card is wider than its rows.
        c.sections.push_back(PopupSection{"Guilds", {Labeled("A guild with a name far longer than any route above it", Text("Open"))}});
        const PopupLayout l    = LayoutPopup(c, m, false, Fake);
        const PopupPiece& card = *Of(l, PopupPiece::Kind::Card).at(0);
        const PopupPiece& from = *Find(l, "Jeuno to Bastok");
        const PopupPiece& said = *Find(l, "Arrives in");
        const PopupPiece& time = *Find(l, "5:16");
        // The time ends as far in from the card's right as the route starts from its left; the route stays put.
        CHECK(Near(card.x + card.width - (time.x + time.width), from.x - card.x));
        // Its column's gap kept: the stage ends a column gap before the time.
        CHECK(time.x - (said.x + said.width) > 0.0f && time.x - (said.x + said.width) < 2.0f * m.popupText);
        CHECK(said.x > from.x + from.width + 3.0f * m.popupText);
        CHECK(AllInside(l, m));
    }
}

TEST(a_spread_grid_keeps_its_right_column_at_the_cards_edge_and_its_centered_one_in_its_middle)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const auto layout = [&](const char* name, const char* status, bool nested) {
        PopupRow grid{RowKind::Grid, 3, {}};
        grid.spread = true;
        grid.nested = nested;
        for (const char* route : {name, "Jeuno to Bastok"})
        {
            PopupCell middle = Word(status), left = Word("5:16");
            middle.align     = Align::Center;
            left.align       = Align::Right;
            grid.cells.push_back(Word(route));
            grid.cells.push_back(std::move(middle));
            grid.cells.push_back(std::move(left));
        }
        PopupContent c;
        c.title = {{"World Info", Tone::Normal}};
        c.sections.push_back(PopupSection{"Travel", {grid}});
        return LayoutPopup(c, m, false, Fake);
    };
    for (const bool nested : {false, true})
        for (const auto& [name, status] : {std::pair{"Jeuno to San d'Oria", "Arrives"}, std::pair{"Jeuno to Kazham", "Departs"},
                 std::pair{"A much longer route's name than the others", "Arrives"}})
        {
            const PopupLayout l    = layout(name, status, nested);
            const PopupPiece& card = *Of(l, PopupPiece::Kind::Card).at(0);
            const PopupPiece& time = *Find(l, "5:16");
            const PopupPiece& said = *Find(l, status);
            const PopupPiece& from = *Find(l, name);
            // The time ends as far in from the card's right as the route starts from its left.
            CHECK(Near(card.x + card.width - (time.x + time.width), from.x - card.x));
            // The status sits a text size right of the card's middle, clear of the route.
            CHECK(Near(said.x + said.width / 2.0f, card.x + card.width / 2.0f + m.popupText));
            CHECK(said.x > from.x + from.width && said.x + said.width < time.x);
        }
}

TEST(status_timers_favorites_time_lines_up_with_the_lists_and_their_pin_sits_close_to_its_star)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    const std::vector<ActiveStatus> active{{40, 1800.0}, {33, 90.0}}; // Protect and Haste
    const PopupLayout l =
        LayoutPopup(StatusTimersPopup(active, {kSignetEffect, 40}, {40}, kHdStatusIcons, false, 0, 0), m, false, Fake);
    const PopupPiece *favorite = Find(l, "30m 00s"), *listed = Find(l, "1m 30s");
    CHECK(favorite != nullptr && listed != nullptr);
    CHECK(Near(favorite->x + favorite->width, listed->x + listed->width));
    // Signet's pin and star, then its name.
    std::vector<const PopupPiece*> icons;
    for (const PopupPiece& p : l.pieces)
        if (p.kind == PopupPiece::Kind::Icon && p.tinted && (p.icon == Icon::Pinned || p.icon == Icon::Star) && p.y > l.pin.y + l.pin.height)
            icons.push_back(&p);
    const PopupPiece* signet = Find(l, "Signet");
    CHECK(icons.size() >= 2 && signet != nullptr && icons[0]->icon == Icon::Pinned && icons[1]->icon == Icon::Star);
    const float pinToStar = icons[1]->x - icons[0]->x - icons[0]->width, starToName = signet->x - icons[1]->x - icons[1]->width;
    CHECK(pinToStar > 0.0f && pinToStar < starToName / 2.0f);
}

TEST(each_status_in_the_popup_has_its_icon_left_of_its_name_as_big_as_the_pins_and_the_names_line_up)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const std::vector<ActiveStatus> active{{33, 90.0}, {134, 30.0}}; // Haste, Dia
    const PopupLayout l =
        LayoutPopup(StatusTimersPopup(active, {40}, {40}, kHdStatusIcons, false, 0, 0), m, false, Fake);
    const PopupPiece *protect = Find(l, "Protect"), *haste = Find(l, "Haste"), *dia = Find(l, "Dia");
    CHECK(protect != nullptr && haste != nullptr && dia != nullptr);
    std::vector<const PopupPiece*> marks;
    for (const PopupPiece& p : l.pieces)
        if (p.kind == PopupPiece::Kind::Status) marks.push_back(&p);
    const auto markOf = [&](uint16_t id) {
        const auto at = std::ranges::find_if(marks, [&](const PopupPiece* p) { return p->status.id == id; });
        return at == marks.end() ? nullptr : *at;
    };
    const PopupPiece *protectMark = markOf(40), *hasteMark = markOf(33), *diaMark = markOf(134);
    CHECK(protectMark != nullptr && hasteMark != nullptr && diaMark != nullptr);
    const PopupPiece* pin = nullptr;
    for (const PopupPiece& p : l.pieces)
        if (p.kind == PopupPiece::Kind::Icon && p.icon == Icon::Pinned) pin = &p;
    CHECK(pin != nullptr && Near(protectMark->width, pin->width) && Near(protectMark->width, protectMark->height));
    for (const auto& [mark, name] : {std::pair{protectMark, protect}, std::pair{hasteMark, haste}, std::pair{diaMark, dia}})
        CHECK(mark->x + mark->width < name->x && name->x - (mark->x + mark->width) < mark->width / 2.0f);
    CHECK(Near(haste->x, dia->x) && Near(hasteMark->x, diaMark->x));
    // The debuffs' list sits under the buffs'.
    CHECK(dia->y > haste->y);
}

TEST(while_its_settings_show_a_widgets_clone_and_remove_chips_sit_left_of_the_cog_and_press_what_they_say)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent content = Sample();
    content.clonePress   = "widget clone 4";
    content.removePress  = "widget remove 17";
    const auto pressed = [](const PopupLayout& l, const std::string& tells) -> const PopupTabChip* {
        for (const PopupTabChip& chip : l.chips)
            if (chip.press && chip.tab == tells) return &chip;
        return nullptr;
    };
    // Only while the settings show.
    const PopupLayout shut = LayoutPopup(content, m, false, Fake);
    CHECK(pressed(shut, "widget clone 4") == nullptr && pressed(shut, "widget remove 17") == nullptr);
    const PopupLayout set = LayoutPopup(content, m, true, Fake, 2000.0f, 0.0f, SettingsRoom{100.0f, 200.0f});
    const PopupTabChip *clone = pressed(set, "widget clone 4"), *remove = pressed(set, "widget remove 17");
    CHECK(clone != nullptr && remove != nullptr);
    // Round, as tall as the cog's, a cell's gap apart in a row: remove, clone, cog, pin.
    const float gap = 0.25f * m.popupText;
    CHECK(Near(clone->width, set.cog.width) && Near(clone->height, set.cog.height) && Near(clone->y, set.cog.y));
    CHECK(Near(clone->x + clone->width + gap, set.cog.x) && Near(remove->x + remove->width + gap, clone->x));
    std::vector<const PopupPiece*> on;
    for (const PopupPiece& p : set.pieces)
        if (p.kind == PopupPiece::Kind::Icon && p.tinted && p.x > remove->x && p.x + p.width < clone->x + clone->width)
            on.push_back(&p);
    std::ranges::sort(on, {}, &PopupPiece::x);
    std::vector<Icon> marks;
    for (const PopupPiece* p : on)
        marks.push_back(p->icon);
    CHECK((marks == std::vector<Icon>{Icon::Delete, Icon::Clone}));
    // The first copy of a widget has no remove chip.
    content.removePress.clear();
    const PopupLayout first = LayoutPopup(content, m, true, Fake, 2000.0f, 0.0f, SettingsRoom{100.0f, 200.0f});
    CHECK(pressed(first, "widget clone 4") != nullptr && first.chips.size() == 1);
}

TEST(the_currency_popups_favorites_scroll_as_all_currencies_do_with_amounts_at_the_right_and_icons_in_a_column)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    Settings settings;
    BarState state;
    state.gil    = 4751;
    state.nation = Nation::Bastok;
    for (std::optional<uint32_t>& amount : state.currencies)
        amount = 0;
    state.currencies[*CurrencyOfKey("cp_bastok")] = 350;
    const PopupLayout l = LayoutPopup(BarPopupContent(BarWidget::Currency, state, settings), m, false, Fake);
    // Each list in a socket of its own.
    const std::vector<const PopupPiece*> sockets = Of(l, PopupPiece::Kind::Socket);
    CHECK_EQ(sockets.size(), static_cast<size_t>(2));
    // Gil and Bastok's points in both lists, their amounts against the same right edge, their names in one column.
    std::vector<const PopupPiece*> gil, points, gilName, notesName;
    for (const PopupPiece& p : l.pieces)
    {
        if (p.span.text == "4,751") gil.push_back(&p);
        if (p.span.text == "350") points.push_back(&p);
        if (p.span.text == "Gil") gilName.push_back(&p);
        if (p.span.text == "Allied Notes") notesName.push_back(&p);
    }
    CHECK(gil.size() == 2 && points.size() == 2 && gilName.size() == 2 && notesName.size() == 1);
    for (const std::vector<const PopupPiece*>& amounts : {gil, points})
    {
        const float favorites = amounts[0]->x + amounts[0]->width, all = amounts[1]->x + amounts[1]->width;
        CHECK(Near(favorites, all) && amounts[0]->right && amounts[1]->right);
    }
    CHECK(Near(gilName[0]->x, gilName[1]->x) && Near(gilName[1]->x, notesName[0]->x));
    // The pictures sit left of the names, between the stars and them: gil's, untinted, and Bastok's crest.
    std::vector<const PopupPiece*> coins;
    for (const PopupPiece* p : Of(l, PopupPiece::Kind::Icon))
        if (p->icon == Icon::Gil && !p->tinted) coins.push_back(p);
    const std::vector<const PopupPiece*> crests = Of(l, PopupPiece::Kind::Picture);
    CHECK(coins.size() == 2 && !crests.empty());
    CHECK(coins[0]->x + coins[0]->width < gilName[0]->x && coins[0]->x > sockets[0]->x);
}

TEST(a_cards_rows_start_a_few_pixels_further_under_its_heading_than_they_are_apart_more_at_a_larger_text_scale)
{
    PopupContent c;
    c.title = {{"Zone", Tone::Normal}};
    c.sections.push_back(PopupSection{"Elements", {LineOf("Fire"), LineOf("Ice")}});
    // How much more room the heading has under it than a row has.
    const auto extra = [&](float textScale) {
        const BarMetrics m  = MetricsFor(36, BarShape::Pills, kDefaultFontRatio, textScale);
        const PopupLayout l = LayoutPopup(c, m, false, Fake);
        const PopupPiece &heading = *Find(l, "Elements"), &fire = *Find(l, "Fire"), &ice = *Find(l, "Ice");
        return (fire.y - heading.y - heading.height) - (ice.y - fire.y - fire.height);
    };
    CHECK(extra(1.0f) >= 2.0f && extra(1.0f) <= 4.0f);
    CHECK(std::fabs(extra(2.0f) - 2.0f * extra(1.0f)) <= 1.0f);
    // Collapsed, the card is its heading inside its padding alone.
    c.sections[0].collapsePress = "collapse zone.elements";
    c.sections[0].collapsed     = true;
    const PopupLayout shut = LayoutPopup(c, MetricsFor(36, BarShape::Pills), false, Fake);
    const PopupPiece &card = *Of(shut, PopupPiece::Kind::Card).front(), &heading = *Find(shut, "Elements");
    CHECK(Near(card.y + card.height - heading.y - heading.height, heading.y - card.y));
}

namespace
{
    // A guild's tab as World Info builds it: its shops' hours in a socket under a title, then today's turn-ins, a
    // header and a line a rank, in another under theirs; set beside the shops, or under them.
    PopupTab GuildTab(const char* name, size_t shops, bool beside)
    {
        PopupTab tab{Text(name), {LineOf("Shop Hours", Tone::Heading)}};
        PopupRow hours = Grid(3, 0);
        hours.nested   = true;
        for (size_t i = 0; i < shops; ++i)
            for (const char* cell : {"Open", "closes in 2:00", "A shop, Somewhere"})
                hours.cells.push_back(Word(cell));
        tab.rows.push_back(hours);
        PopupRow title = LineOf("Today's Turn-ins", Tone::Heading);
        title.beside   = beside;
        tab.rows.push_back(title);
        PopupRow ranks = Grid(6, 0);
        ranks.nested = ranks.header = true;
        for (size_t i = 0; i < 9 * 6; ++i)
            ranks.cells.push_back(Word("Item"));
        tab.rows.push_back(ranks);
        return tab;
    }

    PopupContent Guilds(size_t picked, bool beside)
    {
        PopupContent c;
        c.title = {{"World Info", Tone::Normal}};
        PopupSection guilds{"Guilds", {}};
        guilds.tabs = {GuildTab("Smithing", 4, beside), GuildTab("Fishing", 10, beside)};
        guilds.tab  = picked;
        c.sections.push_back(guilds);
        return c;
    }
}

// Stacked, Fishing's 10 shops over its turn-ins run past a screen Smithing fits.
TEST(a_guilds_turn_ins_sit_beside_its_shops_so_fishing_is_no_taller_than_a_guild_that_fit_before)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Pills);
    constexpr size_t kSmithing = 0, kFishing = 1;
    const auto cardHeight = [](const PopupLayout& l) { return Of(l, PopupPiece::Kind::Card).front()->height; };
    const PopupLayout fishing = LayoutPopup(Guilds(kFishing, true), m, false, Fake);
    CHECK(AllInside(fishing, m));
    // By hand, from the layout's sizes: a text line 14 px (Fake), a socket's rows 0.35 popupText in from its top and
    // bottom, rows a rowGap apart. A title and a socket of n lines take 14 + rowGap + 2 socketPad + 14 n + (n - 1)
    // rowGap, and a rowGap under it.
    const float line = 14.0f, gap = m.rowGap, socketPad = std::round(m.popupText * 0.35f);
    const auto titled = [&](float lines) { return line + gap + 2.0f * socketPad + lines * line + (lines - 1.0f) * gap + gap; };
    // Stacked, Fishing is its 10 shops' and its 9 turn-in lines'; beside them, its shops' alone, the taller column.
    const PopupLayout stacked = LayoutPopup(Guilds(kFishing, false), m, false, Fake);
    CHECK(Near(cardHeight(stacked) - cardHeight(fishing), titled(9.0f)));
    // Smithing's 4 shops over its turn-ins fit: Fishing beside is shorter by 6 lines and a title less 4 lines.
    const PopupLayout smithingBefore = LayoutPopup(Guilds(kSmithing, false), m, false, Fake);
    CHECK(Near(cardHeight(smithingBefore) - cardHeight(fishing), titled(4.0f) + titled(9.0f) - titled(10.0f)));
    CHECK(cardHeight(fishing) < cardHeight(smithingBefore));
    // The two sockets side by side from one top to one bottom, a card's gap apart, the turn-ins' to the card's right
    // padding; each title over its own.
    const std::vector<const PopupPiece*> sockets = Of(fishing, PopupPiece::Kind::Socket);
    const PopupPiece& card = *Of(fishing, PopupPiece::Kind::Card).front();
    CHECK_EQ(sockets.size(), 2u);
    const PopupPiece &shops = *sockets[0], &turnIns = *sockets[1];
    CHECK(Near(shops.y, turnIns.y) && Near(shops.height, turnIns.height));
    CHECK(Near(turnIns.x - (shops.x + shops.width), std::round(m.popupText * 0.45f)));
    CHECK(Near(shops.x - card.x, card.x + card.width - (turnIns.x + turnIns.width)));
    CHECK(Near(Find(fishing, "Shop Hours")->x, shops.x) && Near(Find(fishing, "Today's Turn-ins")->x, turnIns.x));
    CHECK(Near(Find(fishing, "Shop Hours")->y, Find(fishing, "Today's Turn-ins")->y));
    // The shops' socket as wide as its rows and their inset; nothing of the shops past it.
    const PopupPiece& place = *Find(fishing, "A shop, Somewhere");
    CHECK(place.x + place.width <= shops.x + shops.width - std::round(m.popupText * 0.9f) + 0.01f);
}

namespace
{
    // Shops as World Info's Guilds card lists them: a row each of a name and, under it, its hours, in one socket that
    // shows the first row's most of them.
    PopupContent Shops(size_t most, size_t scrolled, bool stacked)
    {
        PopupContent c;
        c.title = {{"World Info", Tone::Normal}};
        PopupSection s{"Guilds", {}};
        for (const char* shop : {"Shop 0", "Shop 1", "Shop 2"})
        {
            PopupRow row = Grid(1, 0);
            row.nested   = true;
            row.stacked  = stacked;
            row.cells    = {Word(shop), Word((std::string("Open ") + std::string(shop).back()).c_str())};
            s.rows.push_back(row);
        }
        s.rows.front().most     = most;
        s.rows.front().scroll   = "Guilds/Shops";
        s.rows.front().scrolled = scrolled;
        c.sections.push_back(s);
        return c;
    }
}

TEST(a_stacked_rows_lines_scroll_as_one_its_second_set_in_and_a_gap_over_each_after_the_first)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const float line   = 14.0f; // Fake's
    const PopupLayout flat = LayoutPopup(Shops(0, 0, false), m, false, Fake);
    const PopupLayout top  = LayoutPopup(Shops(2, 0, true), m, false, Fake);
    // Unstacked, a row's two lines and the next row's are a rowGap apart and start at one x.
    CHECK(Near(Find(flat, "Open 0")->x, Find(flat, "Shop 0")->x));
    CHECK(Near(Find(flat, "Shop 1")->y, Find(flat, "Open 0")->y + line + m.rowGap));
    // Stacked, the second line is set in, and a row after the first starts further down than a rowGap.
    CHECK(Find(top, "Open 0")->x > Find(top, "Shop 0")->x);
    CHECK(Near(Find(top, "Open 0")->y, Find(top, "Shop 0")->y + line + m.rowGap));
    const float gap = Find(top, "Shop 1")->y - (Find(top, "Open 0")->y + line + m.rowGap);
    CHECK(gap > 0.0f && gap < line);
    // Two of the three show, so it scrolls by one row; its socket fits them, the second line's indent counted.
    CHECK(Find(top, "Open 1") && !Find(top, "Shop 2"));
    CHECK(top.scrolls.size() == 1 && top.scrolls.front().most == 1);
    const PopupPiece& socket = *Of(top, PopupPiece::Kind::Socket).front();
    CHECK(Find(top, "Open 1")->x + Find(top, "Open 1")->width <= socket.x + socket.width - (Find(top, "Shop 0")->x - socket.x) + 0.01f);
    // Scrolled by one, the second row is the first shown, whole and where the first was; no row is cut in half.
    const PopupLayout down = LayoutPopup(Shops(2, 1, true), m, false, Fake);
    CHECK(!Find(down, "Shop 0") && !Find(down, "Open 0") && Find(down, "Open 2"));
    CHECK(Near(Find(down, "Shop 1")->y, Find(top, "Shop 0")->y) && Near(down.height, top.height));
}

TEST(a_tab_that_starts_with_a_title_has_it_further_under_the_tabs_than_one_that_starts_with_a_socket)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const auto laid = [&](bool titled) {
        PopupContent c;
        c.title = {{"World Info", Tone::Normal}};
        PopupRow first = LineOf("Shop Hours", Tone::Heading);
        first.nested   = !titled;
        PopupSection s{"Guilds", {}};
        s.tabs = {PopupTab{Text("Fishing"), {first}}, PopupTab{Text("Smithing"), {first}}};
        c.sections.push_back(s);
        return LayoutPopup(c, m, false, Fake);
    };
    const auto chipFoot = [](const PopupLayout& l) {
        const PopupPiece& chip = *Of(l, PopupPiece::Kind::Tab).front();
        return chip.y + chip.height;
    };
    const PopupLayout socket = laid(false), titled = laid(true);
    // A socket starts a rowGap under the tabs; a title a gap more.
    CHECK(Near(Of(socket, PopupPiece::Kind::Socket).front()->y - chipFoot(socket), m.rowGap));
    const float under = Find(titled, "Shop Hours")->y - chipFoot(titled);
    CHECK(under > m.rowGap + 0.5f);
}

TEST(a_pop_out_wider_than_the_screen_shrinks_to_fit_and_one_that_fits_keeps_its_size)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const PopupContent c = Guilds(1, true);
    // Fake's sizes at 14 px text, in proportion at any other.
    const auto layOut = [&](const BarMetrics& at) {
        const float k = at.popupText / 14.0f;
        return LayoutPopup(c, at, false, [k](const Span& s, PopupFont f) {
            const TextSize t = Fake(s, f);
            return TextSize{t.width * k, t.height * k, t.inkTop * k, t.inkBottom * k};
        });
    };
    const PopupLayout whole = layOut(m);
    const FittedPopup fits  = FitPopupAcross(m, whole.width, layOut);
    CHECK(fits.metrics == m && Near(fits.layout.width, whole.width) && Near(fits.layout.height, whole.height));
    // At 0.7 of its width, its 14 px text goes to the whole pixels under 14 times 0.7, its spacing with it.
    const float across       = whole.width * 0.7f;
    const FittedPopup shrunk = FitPopupAcross(m, across, layOut);
    CHECK(shrunk.layout.width <= across);
    CHECK(Near(shrunk.metrics.popupText, 9.0f));
    CHECK(Near(shrunk.metrics.popupPadding, m.popupPadding * 9.0f / 14.0f));
    CHECK(Near(Find(shrunk.layout, "Shop Hours")->height, Find(whole, "Shop Hours")->height * 9.0f / 14.0f));
}

TEST(a_column_beside_another_scrolls_in_its_own_socket)
{
    // 12 shops, past the 10 lines a socket shows: the shops' scroll and its bar are their socket's, not the card's.
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupContent c;
    c.title = {{"World Info", Tone::Normal}};
    PopupSection guilds{"Guilds", {}};
    guilds.tabs = {GuildTab("Fishing", 12, true)};
    guilds.tabs[0].rows[1].scroll = "Guilds/Fishing";
    c.sections.push_back(guilds);
    const PopupLayout l = LayoutPopup(c, m, false, Fake);
    CHECK(AllInside(l, m));
    const PopupPiece& shops = *Of(l, PopupPiece::Kind::Socket).front();
    const PopupPiece& track = *Of(l, PopupPiece::Kind::ScrollTrack).front();
    CHECK_EQ(l.scrolls.size(), 1u);
    const PopupScroll& scroll = l.scrolls.front();
    CHECK(Near(scroll.x, shops.x) && Near(scroll.width, shops.width) && scroll.most == 2);
    CHECK(Near(scroll.grip.x + scroll.grip.width, shops.x + shops.width));
    CHECK(track.x > shops.x + shops.width - scroll.grip.width - 0.01f && track.x + track.width < shops.x + shops.width);
}

TEST(a_cells_bar_follows_its_text_and_the_next_cell_starts_past_it)
{
    const BarMetrics m = MetricsFor(36, BarShape::Ornate);
    PopupCell level    = Word("45.3 / 60");
    level.bar          = 0.3f;
    PopupRow grid{RowKind::Grid, 4, {}};
    grid.cells = {Word("Smithing"), Word("Artisan"), level, Word("next")};
    const PopupLayout l = LayoutPopup(OneRow(grid), m, false, Fake);
    const auto bars     = Of(l, PopupPiece::Kind::Bar);
    CHECK(bars.size() == 1);
    const PopupPiece& bar = *bars.front();
    CHECK(Near(bar.bar.done, 0.3f) && Near(bar.width, m.popupText * kCellBar));
    const PopupPiece* text = Find(l, "45.3 / 60");
    CHECK(text != nullptr && bar.x >= text->x + text->width);
    // On the text's line: its middle within the figures' ink.
    const TextSize figures = Fake(Span{"0"}, PopupFont::Text);
    const float middle     = bar.y + bar.height / 2.0f;
    CHECK(middle > text->y + figures.inkTop && middle < text->y + figures.inkBottom);
    CHECK(Find(l, "next")->x > bar.x + bar.width);
}

namespace
{
    // The Find a Fish card: its search box over a long line, then enough lines to scroll.
    PopupContent Searching(size_t lines)
    {
        PopupRow box{RowKind::Input, 0, {Word("Search fish")}};
        box.input = "Fishing/Find";
        PopupContent c;
        c.title = {{"Fishing", Tone::Normal}};
        c.sections.push_back(PopupSection{"Find a Fish", {box, PopupRow{RowKind::Line, 0, {Word("A line longer than its hint")}}}});
        for (size_t i = 0; i < lines; ++i)
            c.sections.back().rows.push_back(PopupRow{RowKind::Line, 0, {Word("Moat Carp")}});
        return c;
    }
}

TEST(a_text_box_row_takes_a_line_across_its_card_and_is_reported_with_its_key)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Pills);
    const PopupLayout l = LayoutPopup(Searching(0), m, false, Fake);
    CHECK(l.input && l.input->key == "Fishing/Find" && l.input->hint == "Search fish" && l.input->line == 1);
    CHECK(Find(l, "Search fish") == nullptr); // the box shows its hint itself
    // A text line tall, in a socket that reaches across the card past the longer line under it.
    const PopupPiece& ground = *Of(l, PopupPiece::Kind::Socket).front();
    const PopupPiece& under  = *Find(l, "A line longer than its hint");
    CHECK(Near(l.input->height, 14.0f));
    CHECK(Holds(ground, l.input->x, l.input->y, l.input->x + l.input->width, l.input->y + l.input->height, 1.0f, 1.0f));
    CHECK(ground.x + ground.width >= under.x + under.width - 0.01f && under.y > ground.y + ground.height);
}

TEST(a_text_box_scrolls_with_its_card_and_goes_once_any_of_it_leaves_the_view)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Pills);
    const PopupLayout l = LayoutPopup(Searching(30), m, true, Fake);
    const float room    = l.height - 100.0f;
    PopupLayout top = l;
    ScrollPopup(top, room, m, 0, kBodyKey);
    CHECK(top.input && Near(top.input->y, l.input->y));
    // A line down it is a row's pitch higher; three, its top is past the view's.
    PopupLayout line = l;
    ScrollPopup(line, room, m, 1, kBodyKey);
    CHECK(line.input && Near(line.input->y, l.input->y - Step(m)) && line.input->y > line.view.y);
    PopupLayout down = l;
    ScrollPopup(down, room, m, 3, kBodyKey);
    CHECK(!down.input);
    // A preview of the cards beside the settings takes no typing.
    CHECK(!LayoutPopup(Searching(0), m, true, Fake, std::numeric_limits<float>::infinity(), 0.0f,
               SettingsRoom{200.0f, 100.0f, SettingsPreview::Cards}).input);
}

namespace
{
    using TipLines = std::vector<std::vector<Span>>;
    const TipLines kTip{{Text("Bastok Markets (50%)")}, {Text("Davoi"), Text(" (25%)", Tone::Dim)}};

    // Zones' socket with a tip on each of its lines' first cells, their own names their tips' one line.
    PopupContent TippedZones(size_t scrolled)
    {
        PopupContent c = Zones(scrolled);
        for (PopupCell& cell : c.sections[0].tabs[0].rows[1].cells)
            if (cell.text[0].text.starts_with("Zone ")) cell.tip = {cell.text};
        return c;
    }
}

TEST(a_cell_with_a_tip_has_its_rect_over_its_column_and_carries_its_lines)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupCell tipped = Word("Rod");
    tipped.tip       = kTip;
    PopupRow grid{RowKind::Grid, 2, {tipped, Word("x"), Word("A longer line"), Word("y")}};
    const PopupLayout plain = LayoutPopup(OneRow(PopupRow{RowKind::Grid, 2, {Word("Rod"), Word("x"), Word("A longer line"), Word("y")}}),
        m, false, Fake);
    const PopupLayout l = LayoutPopup(OneRow(grid), m, false, Fake);
    CHECK_EQ(l.tips.size(), static_cast<size_t>(1));
    if (l.tips.empty()) return;
    const PopupTip& tip = l.tips.front();
    const PopupPiece& rod = *Find(l, "Rod");
    CHECK(Near(tip.x, rod.x) && Near(tip.y, rod.y) && Near(tip.height, rod.height) && tip.line == rod.line);
    CHECK(Near(tip.width, Find(l, "A longer line")->width)); // its column's, past its own text
    CHECK(tip.lines == kTip);
    CHECK(l.chips.size() == plain.chips.size()); // no press
}

TEST(a_popups_tips_go_on_the_screen_where_the_popup_is_drawn_for_the_pointer_to_find)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    PopupCell tipped   = Word("Rod");
    tipped.tip         = kTip;
    const PopupLayout l = LayoutPopup(OneRow(PopupRow{RowKind::Grid, 2, {tipped, Word("x"), Word("A longer line"), Word("y")}}), m, false, Fake);
    CHECK_EQ(l.tips.size(), static_cast<size_t>(1));
    if (l.tips.empty()) return;
    const PopupTip& tip               = l.tips.front();
    const std::vector<BarTip> onScreen = TipsOn(l, BarRect{700.0f, 40.0f, l.width, l.height});
    CHECK_EQ(onScreen.size(), static_cast<size_t>(1));
    if (onScreen.empty()) return;
    CHECK(onScreen.front().rect == (BarRect{700.0f + tip.x, 40.0f + tip.y, tip.width, tip.height}));
    CHECK(onScreen.front().lines == kTip);
}

TEST(a_tipped_cell_on_a_line_its_socket_scrolled_past_has_no_tip)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Pills);
    const PopupLayout l = LayoutPopup(TippedZones(5), m, false, Fake);
    // Scrolled past the count and four zones, Zone 4 to Zone 13 show.
    CHECK_EQ(l.tips.size(), static_cast<size_t>(10));
    if (l.tips.empty()) return;
    CHECK(l.tips.front().lines == (TipLines{{Text("Zone 4")}}) && l.tips.back().lines == (TipLines{{Text("Zone 13")}}));
    const PopupPiece& zone = *Find(l, "Zone 4");
    CHECK(Near(l.tips.front().y, zone.y) && Near(l.tips.front().x, zone.x));
}

TEST(a_tip_the_view_cuts_is_cut_with_it_and_one_under_the_title_is_gone)
{
    const BarMetrics m  = MetricsFor(36, BarShape::Pills);
    const PopupLayout l = LayoutPopup(TippedZones(0), m, false, Fake);
    CHECK(!l.tips.empty());
    if (l.tips.empty()) return;
    const PopupTip first = l.tips.front();
    // The view's foot halfway down the first tip.
    PopupLayout cut = l;
    ScrollPopup(cut, first.y + first.height / 2.0f + m.popupPadding, m, 0, kBodyKey);
    CHECK_EQ(cut.tips.size(), static_cast<size_t>(1));
    if (!cut.tips.empty()) CHECK(Near(cut.tips.front().y, first.y) && Near(cut.tips.front().height, first.height / 2.0f));
    // A view a pixel tall, scrolled until the first tip is wholly under the title.
    const float top = CardsTop(l);
    PopupLayout up  = l;
    ScrollPopup(up, top + m.popupPadding + 1.0f, m, static_cast<size_t>(std::ceil((first.y + first.height - top) / Step(m))), kBodyKey);
    CHECK(std::ranges::none_of(up.tips, [&](const PopupTip& t) { return t.lines == first.lines; }));
    // No room under the title: none.
    PopupLayout none = l;
    ScrollPopup(none, top, m, 0, kBodyKey);
    CHECK(none.tips.empty());
}

TEST(previewed_cards_carry_no_tips)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    CHECK(LayoutPopup(TippedZones(0), m, true, Fake, std::numeric_limits<float>::infinity(), 0.0f,
              SettingsRoom{200.0f, 100.0f, SettingsPreview::Cards}).tips.empty());
}

TEST(a_tips_box_holds_its_lines_down_from_the_padding_and_starts_a_column_where_the_room_ends)
{
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const float pad = m.popupPadding, line = 14.0f, gap = m.rowGap; // Fake's text line
    const TipLines lines{{Text("aaaa")}, {Text("bb"), Text("cccc", Tone::Dim)}, {Text("d")}, {Text("eeeeeeeeee")}, {Text("ff")}};
    const PopupLayout one = LayoutTip(lines, m, Fake, std::numeric_limits<float>::infinity());
    CHECK(Near(one.height, 2.0f * pad + 5.0f * line + 4.0f * gap) && Near(one.width, 2.0f * pad + 70.0f));
    const PopupPiece& c = *Find(one, "cccc");
    CHECK(Near(Find(one, "bb")->x, pad) && Near(c.x, pad + 14.0f) && Near(c.y, pad + line + gap) && c.span.tone == Tone::Dim);
    CHECK(std::ranges::all_of(one.pieces, [](const PopupPiece& p) { return p.kind == PopupPiece::Kind::Text && p.line == 0; }));
    // Room for three: the last two in a column of their own, a padding right of the first's widest, "bbcccc".
    const PopupLayout two = LayoutTip(lines, m, Fake, 2.0f * pad + 3.0f * line + 2.0f * gap + 0.5f);
    CHECK(Near(Find(two, "eeeeeeeeee")->x, 2.0f * pad + 42.0f) && Near(Find(two, "eeeeeeeeee")->y, pad));
    CHECK(Near(Find(two, "ff")->y, pad + line + gap) && Near(Find(two, "d")->x, pad));
    CHECK(Near(two.width, 3.0f * pad + 42.0f + 70.0f) && Near(two.height, 2.0f * pad + 3.0f * line + 2.0f * gap));
}
