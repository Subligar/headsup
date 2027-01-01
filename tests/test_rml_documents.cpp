#include "bar_design.h"
#include "bar_layout.h"
#include "bar_document.h"
#include "bar_job.h"
#include "bar_widgets.h"
#include "menu_document.h"
#include "tracker.h"
#include "window_skin.h"
#include "rml_session.h"
#include "test.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

using namespace headsup;

namespace
{
    constexpr int kBarHeight = 45;

    BarLook LookOf(const BarPalette& p, const Settings& settings)
    {
        const BarMetrics m  = MetricsFor(kBarHeight, p.shape);
        return BarLook{p, settings, m, PillRow(m), TextRow{13, 11, 10.0f, 24.0f, 13, 12.0f},
            BarTitleFont(settings, p.shape), p.shape == BarShape::Ornate, BarTextFont(settings), std::nullopt};
    }

    // A text's width as RmlUi draws it in a face.
    float DrawnWidth(const std::string& text, const TextFace& face)
    {
        Rml::FontEngineInterface* engine = Rml::GetFontEngineInterface();
        const Rml::FontFaceHandle handle = engine->GetFontFaceHandle(Rml::StringUtilities::ToLower(face.family),
            Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, WholePixels(face.size));
        static const Rml::String kNoLanguage;
        const Rml::TextShapingContext shaping{kNoLanguage, Rml::Style::Direction::Auto, Rml::Style::FontKerning::Auto, 0.0f};
        return static_cast<float>(engine->GetStringWidth(handle, text, shaping));
    }

    // The rooms of a widget's ticking spans, measured as the bar measures them.
    void Steady(WidgetContent& c, const BarLook& look)
    {
        const auto steady = [](std::vector<Span>& line, const TextFace& face) {
            const char digit = WidestDigit([&](char d) { return DrawnWidth(std::string(1, d), face); });
            SteadyBoxes(line, DrawnWidth(std::string(1, digit), face), [&](const std::string& t) { return DrawnWidth(t, face); });
        };
        steady(c.title, look.TitleFace(c));
        steady(c.subtitle, look.DetailFace());
    }

    float LeftOf(Rml::Element* e) { return e->GetAbsoluteOffset(Rml::BoxArea::Border).x; }

    // Whether RmlUi will lay a document out again at its next update, which it keeps to itself.
    struct LayoutPeek : Rml::Element
    {
        static bool Due(Rml::Element* document) { return (document->*(&LayoutPeek::IsLayoutDirty))(); }
    };

    // An element's text without its markup: a figure is drawn in an element of its own.
    std::string Words(Rml::Element* e)
    {
        std::string words;
        bool tag = false;
        for (const char c : e->GetInnerRML())
        {
            if (c == '<' || c == '>') tag = c == '<';
            else if (!tag) words += c;
        }
        return words;
    }
}

TEST(rmlui_reads_every_themes_bar_and_popups_without_a_complaint)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    const PopupFaces faces = {PopupFace{"Barlow Condensed", 24, 29}, PopupFace{"Barlow Condensed", 18, 22},
        PopupFace{"Barlow Condensed", 15, 18}, PopupFace{"Barlow Condensed", 15, 18}};
    Settings settings;
    std::vector<BarPalette> palettes;
    for (int t = 0; t < kFixedThemeCount; ++t)
        palettes.push_back(PaletteOf(static_cast<BarTheme>(t)));
    for (const BarShape shape : {BarShape::Ornate, BarShape::Pills, BarShape::Glass})
    {
        BarPalette custom = settings.customPalette;
        custom.shape      = shape;
        custom.border     = 3;
        palettes.push_back(custom);
    }
    struct Drawn
    {
        BarPalette palette;
        std::optional<SkinFrame> skin;
    };
    std::vector<Drawn> drawn;
    for (const BarPalette& palette : palettes)
        drawn.push_back({palette, std::nullopt});
    // The game's art, its corners squeezed on a bar shorter than two of them.
    BarPalette window = settings.customPalette;
    window.shape      = BarShape::Window;
    drawn.push_back({window, std::nullopt});
    drawn.push_back({window, SkinFrame{0, 4.0f / 3.0f, 0.5f, 1.0f}});
    drawn.push_back({window, SkinFrame{7, 3.0f, 0.75f, 0.5f}});
    for (const Drawn& d : drawn)
    {
        BarLook look = LookOf(d.palette, settings);
        look.skin    = d.skin;
        test::RmlSession rml;
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
        CHECK(bar != nullptr && popups != nullptr);
        bar->Show();
        popups->Show();
        // A popup that opens: what a theme does as one opens is read only then.
        Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
        popup->SetClass(kPopupClass, true);
        CHECK(popup != nullptr);
        popup->SetClass(kOpenClass, true);
        rml.context->Update();
        rml.context->Render();
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(a_widgets_content_sits_in_the_middle_of_a_wider_box_with_its_lines_against_its_sections_side)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    for (const BarSection section : {BarSection::Left, BarSection::Center, BarSection::Right})
    {
        test::RmlSession rml;
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(LookOf(PaletteOf(BarTheme::UmbraDark), settings), place), "bar");
        bar->Show();
        Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Bags));
        widget->SetClass(kHiddenClass, false);
        widget->SetClass(SectionClass(section), true);
        widget->SetProperty(Rml::PropertyId::Width, Rml::Property(300.0f, Rml::Unit::PX));
        WidgetContent c;
        c.shown    = true;
        c.icons    = {Icon::Bag};
        c.title    = {Text("20 / 30")};
        c.subtitle = {Text("Inventory and more")};
        widget->SetInnerRML(WidgetRml(c, LookOf(PaletteOf(BarTheme::UmbraDark), settings), {}));
        rml.context->Update();
        Rml::ElementList icons, titles, details;
        widget->GetElementsByClassName(icons, "icon");
        widget->GetElementsByClassName(titles, "title");
        widget->GetElementsByClassName(details, "detail");
        const float boxLeft = widget->GetAbsoluteOffset(Rml::BoxArea::Content).x;
        const float boxRight = boxLeft + widget->GetBox().GetSize(Rml::BoxArea::Content).x;
        const float first = icons.front()->GetAbsoluteOffset(Rml::BoxArea::Border).x;
        const float title = titles.front()->GetAbsoluteOffset(Rml::BoxArea::Border).x + titles.front()->GetBox().GetSize(Rml::BoxArea::Border).x;
        const float detail = details.front()->GetAbsoluteOffset(Rml::BoxArea::Border).x + details.front()->GetBox().GetSize(Rml::BoxArea::Border).x;
        const float last = std::max(title, detail);
        // As much room before the icon as after the longer line, whatever the section.
        CHECK(std::fabs((first - boxLeft) - (boxRight - last)) <= 1.0f);
        CHECK(first - boxLeft > 20.0f);
        // The shorter title lines up with the detail line on the section's side: its left, its middle or its right.
        const float titleLeft = titles.front()->GetAbsoluteOffset(Rml::BoxArea::Border).x, detailLeft = details.front()->GetAbsoluteOffset(Rml::BoxArea::Border).x;
        Rml::Element* titleText = titles.front()->GetFirstChild();
        const float inkLeft = titleText->GetAbsoluteOffset(Rml::BoxArea::Border).x, inkRight = inkLeft + titleText->GetBox().GetSize(Rml::BoxArea::Border).x;
        CHECK(std::fabs(titleLeft - detailLeft) <= 1.0f);
        if (section == BarSection::Left) CHECK(std::fabs(inkLeft - detailLeft) <= 1.0f);
        if (section == BarSection::Right) CHECK(std::fabs(inkRight - detail) <= 1.0f);
        if (section == BarSection::Center) CHECK(std::fabs((inkLeft - detailLeft) - (detail - inkRight)) <= 1.0f);
        CHECK_EQ(rml.Said(), "");
    }
}

// The card "Center widget icons in some cases": a widget showing its icon alone has it in its middle, on either side.
TEST(a_widgets_icon_alone_sits_in_the_middle_of_its_box_whichever_side_its_icon_setting_puts_it)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    WidgetContent c;
    c.shown = true;
    c.icons = {Icon::Bag};
    for (const bool right : {false, true})
    {
        test::RmlSession rml;
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        bar->Show();
        Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Bags));
        widget->SetClass(kHiddenClass, false);
        widget->SetProperty(Rml::PropertyId::Width, Rml::Property(300.0f, Rml::Unit::PX));
        c.iconsRight = right;
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList icons;
        widget->GetElementsByClassName(icons, "icon");
        const float boxLeft  = widget->GetAbsoluteOffset(Rml::BoxArea::Border).x;
        const float boxRight = boxLeft + widget->GetBox().GetSize(Rml::BoxArea::Border).x;
        const float iconLeft = icons.front()->GetAbsoluteOffset(Rml::BoxArea::Border).x;
        const float iconRight = iconLeft + icons.front()->GetBox().GetSize(Rml::BoxArea::Border).x;
        CHECK(std::fabs((iconLeft - boxLeft) - (boxRight - iconRight)) <= 0.5f);
        CHECK_EQ(rml.Said(), "");
    }
}

// The card "Allow empty widgets": an empty widget draws as its box alone, as tall as one with text, with nothing in it.
TEST(an_empty_widget_draws_its_box_alone_as_tall_as_a_widget_with_text)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    test::RmlSession rml;
    const BarLook look        = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    WidgetContent text;
    text.shown = true;
    text.title = {Text("20 / 30")};
    WidgetContent empty;
    empty.shown = true;
    const auto show = [&](BarWidget kind, const WidgetContent& c) {
        Rml::Element* e = bar->GetElementById(WidgetId(kind));
        e->SetClass(kHiddenClass, false);
        e->SetProperty(Rml::PropertyId::Width, Rml::Property(look.Leading(c) + 2.0f * settings.barWidgetPadding, Rml::Unit::PX));
        e->SetInnerRML(WidgetRml(c, look, {}));
        return e;
    };
    Rml::Element* bags = show(BarWidget::Bags, text);
    Rml::Element* zone = show(BarWidget::Zone, empty);
    rml.context->Update();
    rml.context->Render();
    Rml::ElementList icons;
    zone->GetElementsByClassName(icons, "icon");
    CHECK(Words(zone).empty() && icons.empty());
    CHECK(std::fabs(zone->GetBox().GetSize(Rml::BoxArea::Border).y - bags->GetBox().GetSize(Rml::BoxArea::Border).y) < 0.01f);
    CHECK_EQ(rml.Said(), "");
}

TEST(a_currencys_amounts_line_up_on_the_right_when_one_ends_in_the_coin_and_the_other_in_your_nations_crest)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    BarLook look      = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    look.lines.detail = look.lines.title; // Uniform Font Size
    test::RmlSession rml;
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Currency));
    widget->SetClass(kHiddenClass, false);
    widget->SetClass(SectionClass(BarSection::Right), true);
    widget->SetProperty(Rml::PropertyId::Width, Rml::Property(200.0f, Rml::Unit::PX));
    const std::vector<PartContent> parts{{WidgetPart::Currency1Amount, {Text("17,553")}},
        {WidgetPart::Currency1Icon, {CurrencyMark(kGilCurrency, Nation::Windurst)}},
        {WidgetPart::Currency2Amount, {Text("3,046")}},
        {WidgetPart::Currency2Icon, {CurrencyMark(kYourConquestCurrency, Nation::Windurst)}}};
    WidgetContent c = ComposeContent(DesignFrom(BarWidget::Currency, "amount1 icon1 | amount2 icon2"), parts, WidgetContent{});
    c.shown = true;
    CHECK(c.subtitle.back().picture == GamePicture::WindurstCrest);
    Steady(c, look);
    widget->SetInnerRML(WidgetRml(c, look, {}));
    rml.context->Update();
    Rml::ElementList amounts;
    widget->GetElementsByClassName(amounts, "steady");
    CHECK(amounts.size() == 2);
    const auto rightOf = [](Rml::Element* e) { return LeftOf(e) + e->GetBox().GetSize(Rml::BoxArea::Border).x; };
    CHECK(std::fabs(rightOf(amounts[0]) - rightOf(amounts[1])) <= 0.5f);
    // Measured as it is drawn; a crest before more of its line keeps the picture's gap.
    const TextFace face = look.DetailFace();
    CHECK_EQ(MarkWidth(c.subtitle.back(), face, true), MarkWidth(c.title.back(), face, true));
    CHECK_EQ(MarkWidth(c.subtitle.back(), face, false), kPictureGap + LineIconSide(face.size, face.iconShare));
    CHECK_EQ(rml.Said(), "");
}

TEST(a_widgets_line_draws_a_span_of_spaces_alone_as_wide_as_it_is_measured)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::World));
    widget->SetClass(kHiddenClass, false);
    const auto width = [&](std::vector<Span> title) {
        WidgetContent c;
        c.shown = true;
        c.title = std::move(title);
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList lines;
        widget->GetElementsByClassName(lines, "t");
        return lines.front()->GetBox().GetSize(Rml::BoxArea::Border).x;
    };
    const float apart = width({Text("Bastok"), Text("    "), Text("Jeuno")}), together = width({Text("Bastok    Jeuno")});
    CHECK(together > width({Text("BastokJeuno")}) + 4.0f);
    CHECK(std::fabs(apart - together) <= 1.0f);
}

TEST(a_widgets_gap_after_an_icon_part_is_drawn_before_the_next_parts_icon)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::World));
    widget->SetClass(kHiddenClass, false);
    const auto mark = [](Icon icon) {
        Span s = Text("");
        s.icon = icon;
        return s;
    };
    // The line's width, and how far right of the first icon the last one starts.
    const auto drawn = [&](std::vector<Span> title) {
        WidgetContent c;
        c.shown = true;
        c.title = std::move(title);
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList lines, icons;
        widget->GetElementsByClassName(lines, "t");
        widget->GetElementsByClassName(icons, "line-icon");
        return std::pair{lines.front()->GetBox().GetSize(Rml::BoxArea::Border).x, LeftOf(icons.back()) - LeftOf(icons.front())};
    };
    WidgetContent face;
    face.title = {Text("x")};
    const float gap = DrawnWidth(std::string(kPartGap), look.TitleFace(face));
    CHECK(gap > 4.0f);
    for (const std::vector<Span>& second : {std::vector<Span>{mark(Icon::Sound)}, std::vector<Span>{mark(Icon::Sound), Text("Goblin")}})
    {
        std::vector<Span> together = {mark(Icon::Sight)}, parts;
        together.insert(together.end(), second.begin(), second.end());
        AddPart(parts, {mark(Icon::Sight)});
        AddPart(parts, second);
        const auto [width, apart]    = drawn(parts);
        const auto [tight, touching] = drawn(together);
        CHECK(std::fabs(width - (tight + gap)) <= 1.0f);
        CHECK(std::fabs(apart - (touching + gap)) <= 1.0f);
    }
    CHECK_EQ(rml.Said(), "");
}

TEST(the_target_widget_goes_back_to_breathing_after_its_popup_without_a_complaint)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    for (int t = 0; t < kFixedThemeCount; ++t)
    {
        test::RmlSession rml;
        Rml::ElementDocument* bar =
            rml.context->LoadDocumentFromMemory(BarDocument(LookOf(PaletteOf(static_cast<BarTheme>(t)), settings), place), "bar");
        bar->Show();
        Rml::Element* target = bar->GetElementById(WidgetId(BarWidget::Target));
        CHECK(target != nullptr);
        // The pointer comes onto the widget (its popup opens), then leaves it (the popup closes).
        for (const bool lit : {true, false})
        {
            target->SetClass(kLitClass, lit);
            for (int frame = 0; frame < 10; ++frame)
            {
                rml.complaints.seconds += 0.05;
                rml.context->Update();
                rml.context->Render();
            }
        }
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(every_widget_lit_has_the_same_corners_and_shows_its_background_unlit_only_with_show_widget_background)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    std::vector<BarPalette> palettes;
    for (int t = 0; t < kFixedThemeCount; ++t)
        palettes.push_back(PaletteOf(static_cast<BarTheme>(t)));
    for (const BarShape shape : {BarShape::Ornate, BarShape::Pills, BarShape::Glass})
    {
        BarPalette custom = settings.customPalette;
        custom.shape      = shape;
        palettes.push_back(custom);
    }
    for (const BarPalette& palette : palettes)
    {
        test::RmlSession rml;
        Rml::ElementDocument* bar = nullptr;
        // Each widget as the panel marks it, in the document its settings make.
        const auto drawn = [&](PanelWidget widget, bool lit, bool backed) -> const Rml::Style::ComputedValues& {
            settings.widgetBackground = backed;
            if (bar != nullptr) bar->Close();
            bar = rml.context->LoadDocumentFromMemory(BarDocument(LookOf(palette, settings), place), "bar");
            bar->Show();
            Rml::Element* element = bar->GetElementById(WidgetId(widget));
            CHECK(element != nullptr);
            element->SetClass(kHiddenClass, false);
            element->SetClass(kBackedClass, backed);
            element->SetClass(kLitClass, lit);
            for (int update = 0; update < 3; ++update)
            {
                rml.complaints.seconds += 1.0; // past every easing
                rml.context->Update();
            }
            return element->GetComputedValues();
        };
        std::optional<float> corners;
        for (const std::vector<PanelWidget>& section : settings.barSections)
            for (const PanelWidget widget : section)
            {
                if (widget.kind == BarWidget::Target) continue; // a frame of its own
                const float radius = drawn(widget, true, false).border_top_left_radius();
                if (!corners) corners = radius;
                if (radius != *corners)
                    throw test::Failure{std::string(BarWidgetName(widget.kind)) + " lit has corners of " +
                                        std::to_string(radius) + " px, the others " + std::to_string(*corners)};
                // Shown, it is the pill the theme gives its other widgets, or its tint where it gives them none.
                const int alpha = drawn(widget, false, true).background_color().alpha;
                if (palette.shape == BarShape::Pills ? alpha != static_cast<int>(palette.pill >> 24) : alpha == 0)
                    throw test::Failure{std::string(BarWidgetName(widget.kind)) + " shows no background"};
                if (drawn(widget, false, false).background_color().alpha != 0)
                    throw test::Failure{std::string(BarWidgetName(widget.kind)) + " shows a background with it off"};
            }
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(a_widget_shows_its_background_by_its_own_class_and_its_pill_is_rounded_by_its_first_widget)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    for (const BarTheme theme : {BarTheme::UmbraDark, BarTheme::PhoenixGold})
        for (const bool panelBackground : {false, true})
        {
            Settings settings;
            settings.widgetBackground = panelBackground;
            settings.widgetRounding   = 4;
            settings.Widget(BarWidget::Zone).combine     = PanelWidget{BarWidget::Weather};
            settings.Widget(BarWidget::Zone).rounding    = 12;
            settings.Widget(BarWidget::Weather).rounding = 1; // in Zone's pill, which is rounded by Zone's
            settings.Widget(BarWidget::Bags).rounding    = 0;
            const BarLook look = LookOf(PaletteOf(theme), settings);
            test::RmlSession rml;
            Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
            bar->Show();
            const auto shown = [&](BarWidget kind, std::initializer_list<const char*> classes) {
                Rml::Element* e = bar->GetElementById(WidgetId(kind));
                e->SetClass(kHiddenClass, false);
                e->SetProperty(Rml::PropertyId::Width, Rml::Property(100.0f, Rml::Unit::PX)); // wide enough for any corner
                for (const char* c : classes)
                    e->SetClass(c, true);
                return e;
            };
            Rml::Element* zone    = shown(BarWidget::Zone, {kBackedClass, kJoinAfterClass});
            Rml::Element* weather = shown(BarWidget::Weather, {kBackedClass, kJoinBeforeClass});
            Rml::Element* gil     = shown(BarWidget::Currency, {kLitClass});
            Rml::Element* bags    = shown(BarWidget::Bags, {kLitClass});
            Rml::Element* clock   = shown(BarWidget::EarthTime, {});
            for (int update = 0; update < 3; ++update)
            {
                rml.complaints.seconds += 1.0; // past every easing
                rml.context->Update();
            }
            const auto& z = zone->GetComputedValues();
            const auto& w = weather->GetComputedValues();
            CHECK(z.border_top_left_radius() == 12.0f && z.border_bottom_left_radius() == 12.0f);
            CHECK(z.border_top_right_radius() == 0.0f && z.border_bottom_right_radius() == 0.0f);
            CHECK(w.border_top_right_radius() == 12.0f && w.border_bottom_right_radius() == 12.0f);
            CHECK(w.border_top_left_radius() == 0.0f && w.border_bottom_left_radius() == 0.0f);
            CHECK(gil->GetComputedValues().border_top_left_radius() == 4.0f);
            CHECK_EQ(bags->GetComputedValues().border_top_left_radius(), 0.0f);
            // Its class alone shows it, whatever the Widget Panel's Show Background says.
            CHECK(z.background_color().alpha > 0 && clock->GetComputedValues().background_color().alpha == 0);
            CHECK_EQ(rml.Said(), "");
        }
}

TEST(a_widget_with_its_own_text_draws_its_lines_and_icons_at_its_sizes_and_the_others_at_the_panels)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    for (const BarShape shape : {BarShape::Ornate, BarShape::Pills})
    {
        BarPalette palette = settings.customPalette;
        palette.shape      = shape;
        const BarLook look = LookOf(palette, settings);
        // Weather's own: Marcellus SC 20 px over 10 px, and icons at 40% of the pill's inside.
        const BarMetrics own = MetricsFor(kBarHeight, shape, kDefaultFontRatio, kDefaultPopupScale, 40);
        const WidgetText weather{BarWidget::Weather, kMarcellusSC, kMarcellusSC, own, TextRow{20, 10, 6.0f, 26.0f, 20, 10.0f},
            BarTextPlace{BarLinePlace{24, 6.0f, 2.0f}, BarLinePlace{24, 6.0f, 2.0f}, BarLinePlace{24, 10.0f, 2.0f},
                BarLinePlace{24, 10.0f, 2.0f}, BarLinePlace{12, 26.0f, 1.0f}, {}, {}}};
        test::RmlSession rml;
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place, {weather}), "bar");
        bar->Show();
        WidgetContent c;
        c.shown    = true;
        c.icons    = {Icon::Gil};
        c.title    = {Text("Clear")};
        c.subtitle = {Text("Firesday")};
        struct Drawn
        {
            float title = 0.0f, detail = 0.0f, icon = 0.0f;
        };
        const auto drawn = [&](BarWidget kind) {
            Rml::Element* e = bar->GetElementById(WidgetId(kind));
            e->SetClass(kHiddenClass, false);
            e->SetInnerRML(WidgetRml(c, look, {}));
            rml.context->Update();
            Rml::ElementList icons, titles, details;
            e->GetElementsByClassName(icons, "icon");
            e->GetElementsByClassName(titles, "title");
            e->GetElementsByClassName(details, "detail");
            CHECK(!icons.empty() && !titles.empty() && !details.empty());
            return Drawn{titles.front()->GetComputedValues().font_size(), details.front()->GetComputedValues().font_size(),
                icons.front()->GetBox().GetSize(Rml::BoxArea::Content).x};
        };
        const Drawn zone = drawn(BarWidget::Zone), ownDrawn = drawn(BarWidget::Weather);
        CHECK(zone.title == 13.0f && zone.detail == 11.0f && std::fabs(zone.icon - look.metrics.icon) < 0.01f);
        CHECK(ownDrawn.title == 20.0f && ownDrawn.detail == 10.0f && std::fabs(ownDrawn.icon - own.icon) < 0.01f);
        CHECK(own.icon < look.metrics.icon);
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(a_pills_pop_out_draws_in_its_own_faces_and_every_other_in_the_panels)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    const PopupFaces panel = {PopupFace{"Barlow Condensed", 18, 22}, PopupFace{"Barlow Condensed", 14, 17},
        PopupFace{"Barlow Condensed", 16, 20}, PopupFace{"Barlow Condensed", 16, 20}};
    PopupFaces own = panel;
    for (PopupFace& face : own)
    {
        face.family = kMarcellusSC;
        face.pixels += 6;
        face.line += 7;
    }
    test::RmlSession rml;
    Rml::ElementDocument* popups =
        rml.context->LoadDocumentFromMemory(PopupDocument(look, panel, {PillFaces{BarWidget::Zone, own}}), "popups");
    popups->Show();
    const auto text = [&](PanelWidget pill) {
        Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
        popup->SetClass(kPopupClass, true);
        popup->SetClass(PopupScope(pill), true);
        popup->SetInnerRML("<div class=\"p f1\">Firesday</div>");
        rml.context->Update();
        return popup->GetFirstChild();
    };
    Rml::Element* zone = text(BarWidget::Zone);
    Rml::Element* weather = text(BarWidget::Weather);
    CHECK_EQ(zone->GetComputedValues().font_size(), 20.0f);
    CHECK_EQ(weather->GetComputedValues().font_size(), 14.0f);
    CHECK_EQ(rml.Said(), "");
}

TEST(a_widgets_own_text_takes_effect_when_the_bars_style_is_swapped_under_its_drawn_widgets)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    const BarLook look   = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    const BarMetrics own = MetricsFor(kBarHeight, look.palette.shape, kDefaultFontRatio, kDefaultPopupScale, 40);
    const WidgetText weather{BarWidget::Weather, kMarcellusSC, kMarcellusSC, own, TextRow{20, 10, 6.0f, 26.0f, 20, 10.0f},
        BarTextPlace{BarLinePlace{24, 6.0f, 2.0f}, BarLinePlace{24, 6.0f, 2.0f}, BarLinePlace{24, 10.0f, 2.0f},
            BarLinePlace{24, 10.0f, 2.0f}, BarLinePlace{12, 26.0f, 1.0f}, {}, {}}};
    test::RmlSession rml;
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    WidgetContent c;
    c.shown    = true;
    c.icons    = {Icon::Gil};
    c.title    = {Text("Clear")};
    c.subtitle = {Text("Firesday")};
    Rml::Element* e = bar->GetElementById(WidgetId(BarWidget::Weather));
    e->SetClass(kHiddenClass, false);
    e->SetInnerRML(WidgetRml(c, look, {}));
    rml.context->Update();
    Rml::ElementList icons, titles;
    e->GetElementsByClassName(icons, "icon");
    e->GetElementsByClassName(titles, "title");
    CHECK(!icons.empty() && !titles.empty());
    CHECK_EQ(titles.front()->GetComputedValues().font_size(), 13.0f);
    // The same elements, as a slider's step leaves them.
    bar->SetStyleSheetContainer(Rml::Factory::InstanceStyleSheetString(BarStyle(look, place, {weather})));
    rml.context->Update();
    CHECK_EQ(titles.front()->GetComputedValues().font_size(), 20.0f);
    CHECK(std::fabs(icons.front()->GetBox().GetSize(Rml::BoxArea::Content).x - own.icon) < 0.01f);
    CHECK_EQ(rml.Said(), "");
}

TEST(a_pop_outs_own_faces_take_effect_when_the_popups_style_is_swapped_and_it_does_not_drop_in_again)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    const PopupFaces panel = {PopupFace{"Barlow Condensed", 18, 22}, PopupFace{"Barlow Condensed", 14, 17},
        PopupFace{"Barlow Condensed", 16, 20}, PopupFace{"Barlow Condensed", 16, 20}};
    PopupFaces own = panel;
    for (PopupFace& face : own)
    {
        face.pixels += 6;
        face.line += 7;
    }
    test::RmlSession rml;
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, panel), "popups");
    popups->Show();
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetClass(PopupScope(BarWidget::Zone), true);
    popup->SetClass(kOpenClass, true);
    popup->SetInnerRML("<div class=\"p f1\">Firesday</div>");
    for (int update = 0; update < 3; ++update)
    {
        rml.complaints.seconds += 1.0; // past its drop-in
        rml.context->Update();
    }
    CHECK_EQ(popup->GetComputedValues().opacity(), 1.0f);
    CHECK_EQ(popup->GetFirstChild()->GetComputedValues().font_size(), 14.0f);
    popups->SetStyleSheetContainer(Rml::Factory::InstanceStyleSheetString(PopupStyle(look, panel, {PillFaces{BarWidget::Zone, own}})));
    rml.context->Update();
    rml.complaints.seconds += 0.05; // a quarter into a drop-in, were it played again
    rml.context->Update();
    CHECK_EQ(popup->GetFirstChild()->GetComputedValues().font_size(), 20.0f);
    CHECK_EQ(popup->GetComputedValues().opacity(), 1.0f);
    CHECK_EQ(rml.Said(), "");
}

TEST(a_widgets_content_stands_a_pixel_above_where_its_lines_are_placed_in_every_shape)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    for (const BarShape shape : {BarShape::Ornate, BarShape::Pills, BarShape::Glass, BarShape::Window})
    {
        BarPalette palette = settings.customPalette;
        palette.shape      = shape;
        const BarLook look = LookOf(palette, settings);
        test::RmlSession rml;
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        bar->Show();
        Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Weather));
        CHECK(widget != nullptr);
        WidgetContent c;
        c.shown    = true;
        c.title    = {Text("Clear")};
        c.subtitle = {Text("Firesday")};
        widget->SetClass(kHiddenClass, false);
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList titles;
        widget->GetElementsByClassName(titles, "title");
        CHECK(!titles.empty());
        CHECK_EQ(titles.front()->GetAbsoluteOffset(Rml::BoxArea::Border).y, std::round(place.title.top) - 1.0f);
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(a_target_without_its_background_looks_as_any_other_widget_lit_or_not)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    for (int t = 0; t < kFixedThemeCount; ++t)
    {
        const BarLook look = LookOf(PaletteOf(static_cast<BarTheme>(t)), settings);
        test::RmlSession rml;
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        bar->Show();
        Rml::Element* target  = bar->GetElementById(WidgetId(BarWidget::Target));
        Rml::Element* weather = bar->GetElementById(WidgetId(BarWidget::Weather));
        CHECK(target != nullptr && weather != nullptr);
        target->SetClass(kTargetClass, false); // Show Background off
        for (const bool lit : {false, true})
        {
            for (Rml::Element* widget : {target, weather})
            {
                widget->SetClass(kHiddenClass, false);
                widget->SetClass(kLitClass, lit);
            }
            for (int update = 0; update < 3; ++update)
            {
                rml.complaints.seconds += 1.0; // past every easing
                rml.context->Update();
            }
            const auto& a = target->GetComputedValues();
            const auto& b = weather->GetComputedValues();
            if (a.background_color() != b.background_color() || a.border_top_color() != b.border_top_color())
                throw test::Failure{"theme " + std::to_string(t) + (lit ? " lit" : "") + ": the target is drawn apart"};
        }
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(an_exp_bar_in_a_widgets_line_stands_on_its_texts_capitals_middle_with_its_own_text_on_the_lines_baseline)
{
    Settings settings;
    const BarLook look = LookOf(settings.customPalette, settings);
    test::RmlSession rml;
    Rml::FontEngineInterface* engine = Rml::GetFontEngineInterface();
    const auto metricsAt = [&](int pixels) -> const Rml::FontMetrics& {
        return engine->GetFontMetrics(engine->GetFontFaceHandle(Rml::StringUtilities::ToLower(look.detailFont),
            Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, pixels));
    };
    // Each line as RmlUi lays it out, its capitals' middle where the font's capital height puts it over the baseline.
    const auto placed = [&](int pixels, float top) {
        const Rml::FontMetrics& m = metricsAt(pixels);
        BarLinePlace line{static_cast<int>(std::lround(m.ascent + m.descent)), top, 1.0f};
        const float baseline = (static_cast<float>(line.height) - m.ascent - m.descent) / 2.0f + m.ascent;
        line.capsMiddle      = baseline - test::CapHeight(look.detailFont, static_cast<float>(pixels)) / 2.0f;
        return line;
    };
    BarTextPlace place;
    place.figures = placed(look.lines.title, 8.0f);
    place.detail  = placed(look.lines.detail, 23.0f);
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Job));
    widget->SetClass(kHiddenClass, false);
    const auto top = [](Rml::Element* e) { return e->GetAbsoluteOffset(Rml::BoxArea::Border).y; };
    // Where RmlUi puts the baseline of a line of text in an element: half its leading and its font's ascent down.
    const auto baselineOf = [&](Rml::Element* e, int pixels) {
        const Rml::FontMetrics& m = metricsAt(pixels);
        return top(e) + (e->GetLineHeight() - m.ascent - m.descent) / 2.0f + m.ascent;
    };
    for (const bool onTitle : {true, false})
        for (const Align align : {Align::Left, Align::Center, Align::Right})
        {
            WidgetContent c;
            c.shown    = true;
            c.figures  = true; // as the Job & EXP widget's are
            Span exp   = Text("");
            exp.bar    = InlineBar{0.25f, 120, 14, "25%", align};
            const std::vector<Span> line{Text("1,200 til next level"), Text("  "), exp};
            c.title    = onTitle ? line : ListOf(Text("WAR 30"));
            c.subtitle = onTitle ? ListOf(Text("WAR 30")) : line;
            Steady(c, look);
            widget->SetInnerRML(WidgetRml(c, look, {}));
            rml.context->Update();
            Rml::ElementList bars, tracks, fills, texts, lines;
            widget->GetElementsByClassName(bars, "ibar");
            widget->GetElementsByClassName(tracks, "track");
            widget->GetElementsByClassName(fills, "fill");
            widget->GetElementsByClassName(texts, "btext");
            widget->GetElementsByClassName(lines, "t");
            CHECK(bars.size() == 1 && tracks.size() == 1 && fills.size() == 1 && texts.size() == 1 && lines.size() == 2);
            const int pixels   = onTitle ? look.lines.title : look.lines.detail;
            Rml::Element* text = lines[onTitle ? 0 : 1];
            // As long and thick as the widget's settings say, filled a quarter.
            const Rml::Vector2f track = tracks.front()->GetBox().GetSize(Rml::BoxArea::Border);
            CHECK_EQ(track.x, 120.0f);
            CHECK_EQ(track.y, 14.0f);
            const Rml::Vector2f fill = fills.front()->GetBox().GetSize(Rml::BoxArea::Border);
            CHECK(std::abs(fill.x - track.x / 4.0f) < 1.0f && fill.y == track.y);
            // Its middle on the middle of the capitals and figures beside it (the card "Job and EXP Widget": it sat
            // on the lower case's middle, low of the figures).
            const float capsMiddle = baselineOf(text, pixels) - test::CapHeight(look.detailFont, static_cast<float>(pixels)) / 2.0f;
            CHECK(std::abs(top(tracks.front()) + track.y / 2.0f - capsMiddle) <= 0.5f);
            // Its text on the line's own baseline, across the bar's width, lined up as Bar Text Alignment says.
            Rml::Element* said = texts.front();
            CHECK(std::abs(baselineOf(said, pixels) - baselineOf(text, pixels)) <= 0.01f);
            CHECK_EQ(said->GetBox().GetSize(Rml::BoxArea::Border).x, track.x);
            CHECK(said->GetAbsoluteOffset(Rml::BoxArea::Border).x == tracks.front()->GetAbsoluteOffset(Rml::BoxArea::Border).x);
            const Rml::Style::TextAlign wanted = align == Align::Left ? Rml::Style::TextAlign::Left
                                                 : align == Align::Right ? Rml::Style::TextAlign::Right
                                                                         : Rml::Style::TextAlign::Center;
            CHECK(said->GetComputedValues().text_align() == wanted);
            CHECK_EQ(said->GetInnerRML(), "25%");
            // The bar takes no more height than its line had.
            CHECK_EQ(text->GetBox().GetSize(Rml::BoxArea::Border).y, text->GetLineHeight());
        }
    CHECK_EQ(rml.Said(), "");
}

TEST(a_pop_outs_title_card_heading_and_text_draw_at_18_16_and_14_px_and_a_heading_never_wider_than_its_title)
{
    // The user's sizes at a Text Scale of 1: the title 18 px, a card's heading 16 px, its text 14 px. Each word is
    // the same in all three, so the smaller size must draw it narrower.
    constexpr const char* kWord = "Conquest";
    Settings settings;
    for (const BarTheme theme : {BarTheme::UmbraDark, BarTheme::PhoenixGold})
    {
        test::RmlSession rml;
        const BarLook look = LookOf(PaletteOf(theme), settings);
        Rml::FontEngineInterface* engine = Rml::GetFontEngineInterface();
        PopupFaces faces;
        for (int f = 0; f < kPopupFontCount; ++f)
        {
            const TextFace face = look.FaceOf(static_cast<PopupFont>(f));
            const auto pixels   = static_cast<int>(std::lround(face.size));
            const Rml::FontMetrics& m = engine->GetFontMetrics(engine->GetFontFaceHandle(Rml::StringUtilities::ToLower(face.family),
                Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, pixels));
            faces[static_cast<size_t>(f)] = PopupFace{face.family, pixels, static_cast<int>(std::lround(m.ascent + m.descent)), 0.0f};
        }
        const auto measure = [&](const Span& s, PopupFont f) {
            const PopupFace& face = faces[static_cast<size_t>(f)];
            static const Rml::String kNoLanguage;
            const Rml::TextShapingContext shaping{kNoLanguage, Rml::Style::Direction::Auto, Rml::Style::FontKerning::Auto, 0.0f};
            const Rml::FontFaceHandle handle = engine->GetFontFaceHandle(Rml::StringUtilities::ToLower(face.family),
                Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, face.pixels);
            const auto line = static_cast<float>(face.line);
            return TextSize{static_cast<float>(engine->GetStringWidth(handle, s.text, shaping)), line, 0.2f * line, line};
        };
        PopupContent content;
        content.title = {Text(kWord)};
        content.sections.push_back(PopupSection{kWord, {PopupRow{RowKind::Line, 0, {PopupCell{std::nullopt, false, {Text(kWord)}}}}}});
        const PopupLayout layout = LayoutPopup(content, look.metrics, false, measure);
        Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
        popups->Show();
        Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
        popup->SetClass(kPopupClass, true);
        popup->SetInnerRML(PopupRml(layout, look, faces));
        rml.context->Update();
        struct Drawn
        {
            float pixels = 0.0f, width = 0.0f;
        };
        const auto drawn = [&](PopupFont font) {
            Rml::ElementList found;
            popup->GetElementsByClassName(found, "f" + std::to_string(static_cast<int>(font)));
            for (Rml::Element* e : found)
                if (e->GetInnerRML() == kWord)
                    return Drawn{e->GetComputedValues().font_size(), static_cast<float>(Rml::ElementUtilities::GetStringWidth(e, Rml::String(kWord)))};
            return Drawn{};
        };
        const Drawn title = drawn(PopupFont::Title), heading = drawn(PopupFont::Heading), text = drawn(PopupFont::Text);
        CHECK_EQ(title.pixels, 18.0f);
        CHECK_EQ(heading.pixels, 16.0f);
        CHECK_EQ(text.pixels, 14.0f);
        CHECK(text.width > 0.0f && text.width < heading.width && heading.width < title.width);
        CHECK_EQ(rml.Said(), "");
        // Previewed beside its settings, its cards are one box RmlUi reads a transform on.
        popup->SetInnerRML(PopupRml(LayoutPopup(content, look.metrics, false, measure, 2000.0f, 0.0f,
                                        SettingsRoom{200.0f, 100.0f, SettingsPreview::Cards}),
            look, faces));
        rml.context->Update();
        Rml::ElementList boxes;
        popup->GetElementsByClassName(boxes, kPreviewClass);
        CHECK(boxes.size() == 1 && boxes[0]->GetComputedValues().has_local_transform());
        CHECK_EQ(rml.Said(), "");
    }
}

// The popup document's face classes are the panel's sizes. A pop-out too wide for the screen is laid out smaller
// (FitPopupAcross), so its text must draw at that smaller size, or each piece runs over the next (the Weather pop-out,
// 2026-12-31).
TEST(a_pop_out_laid_out_smaller_draws_its_text_at_that_size)
{
    test::RmlSession rml;
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    const PopupFaces full = {PopupFace{"Barlow Condensed", 18, 22}, PopupFace{"Barlow Condensed", 14, 17},
        PopupFace{"Barlow Condensed", 16, 19}, PopupFace{"Barlow Condensed", 16, 19}};
    PopupFaces small = full;
    for (PopupFace& face : small)
        face.pixels = face.pixels * 9 / 14;
    PopupContent content;
    content.title = {Text("Weather")};
    content.sections.push_back(PopupSection{"Today", {PopupRow{RowKind::Line, 0, {PopupCell{std::nullopt, false, {Text("Clouds 02:05")}}}}}});
    const auto measure = [&](const Span& s, PopupFont f) {
        const auto pixels = static_cast<float>(small[static_cast<size_t>(f)].pixels);
        return TextSize{0.5f * pixels * static_cast<float>(s.text.size()), pixels, 0.2f * pixels, pixels};
    };
    const PopupLayout layout = LayoutPopup(content, look.metrics, false, measure);
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, full), "popups");
    popups->Show();
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetInnerRML(PopupRml(layout, look, small));
    rml.context->Update();
    Rml::ElementList found;
    popup->GetElementsByClassName(found, "f" + std::to_string(static_cast<int>(PopupFont::Text)));
    CHECK(!found.empty());
    for (Rml::Element* e : found)
        CHECK_EQ(e->GetComputedValues().font_size(), static_cast<float>(small[static_cast<size_t>(PopupFont::Text)].pixels));
    CHECK_EQ(rml.Said(), "");
}

// Where they all overlap, what the pointer finds on top is what is drawn on top. Round 22: "The popups should go above
// the headsup config menu", whenever the window opened.
TEST(every_popup_and_the_settings_it_shows_draw_over_the_settings_window)
{
    test::RmlSession rml;
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    const PopupFaces faces = {PopupFace{"Barlow Condensed", 18, 22}, PopupFace{"Barlow Condensed", 14, 17},
        PopupFace{"Barlow Condensed", 16, 19}, PopupFace{"Barlow Condensed", 16, 19}};
    const MenuLook menu{MenuTheme::Phoenix, kBarlowCondensed, kMarcellusSC, 16, 0, false, kPhoenixMenuColors, std::nullopt};
    // Each popup document as the bar makes it, a popup at the top left, and the settings view and window there too.
    const auto popups = [&](std::optional<int> z) {
        Rml::ElementDocument* d = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
        if (z) d->SetProperty(Rml::PropertyId::ZIndex, Rml::Property(static_cast<float>(*z), Rml::Unit::NUMBER));
        Rml::Element* popup = d->AppendChild(d->CreateElement("div"));
        popup->SetClass(kPopupClass, true);
        popup->SetAttribute("style", "left:0px;top:0px;width:200px;height:200px;");
        d->Show();
        return popup;
    };
    const auto shown = [&](Rml::ElementDocument* d) {
        d->SetProperty(Rml::PropertyId::Left, Rml::Property(0.0f, Rml::Unit::PX));
        d->SetProperty(Rml::PropertyId::Top, Rml::Property(0.0f, Rml::Unit::PX));
        d->Show();
    };
    const auto top = [&] {
        rml.context->Update();
        Rml::Element* hit = rml.context->GetElementAtPoint(Rml::Vector2f(100.0f, 100.0f));
        return hit == nullptr ? nullptr : hit->GetOwnerDocument();
    };
    Rml::Element* under = popups(std::nullopt);
    Rml::ElementDocument* view = rml.context->LoadDocumentFromMemory(MenuViewDocument(menu), "view");
    view->GetElementById(kMenuViewBodyId)->SetAttribute("style", "width:200px;height:200px;");
    shown(view);
    Rml::Element* overSettings = popups(kPopupsOverSettingsZ);
    // Opened after them all, the window still goes under them.
    Rml::ElementDocument* window = rml.context->LoadDocumentFromMemory(MenuDocument(menu), "window");
    shown(window);
    CHECK(top() == overSettings->GetOwnerDocument());
    overSettings->GetOwnerDocument()->Hide();
    CHECK(top() == view); // the settings over their popup
    view->Hide();
    CHECK(top() == under->GetOwnerDocument());
    under->GetOwnerDocument()->Hide();
    CHECK(top() == window);
}

// The card "Clicking through pop-outs onto the config menu": a pop-out over the settings window takes the pointer, so
// the window under it is neither hovered nor pressed, and the window beside the pop-out still is.
TEST(a_popup_over_the_settings_window_keeps_the_pointer_from_the_window_under_it)
{
    test::RmlSession rml;
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    const PopupFaces faces = {PopupFace{"Barlow Condensed", 18, 22}, PopupFace{"Barlow Condensed", 14, 17},
        PopupFace{"Barlow Condensed", 16, 19}, PopupFace{"Barlow Condensed", 16, 19}};
    const MenuLook menu{MenuTheme::Phoenix, kBarlowCondensed, kMarcellusSC, 16, 0, false, kPhoenixMenuColors, std::nullopt};
    Rml::ElementDocument* window = rml.context->LoadDocumentFromMemory(MenuDocument(menu), "window");
    window->SetProperty(Rml::PropertyId::Left, Rml::Property(0.0f, Rml::Unit::PX));
    window->SetProperty(Rml::PropertyId::Top, Rml::Property(0.0f, Rml::Unit::PX));
    window->SetProperty(Rml::PropertyId::Width, Rml::Property(600.0f, Rml::Unit::PX));
    window->SetProperty(Rml::PropertyId::Height, Rml::Property(600.0f, Rml::Unit::PX));
    window->Show();
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), kPopupDocumentName);
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetAttribute("style", "left:100px;top:100px;width:200px;height:200px;");
    popups->Show();
    rml.context->Update();
    int pressed = 0;
    struct Count : Rml::EventListener
    {
        int& n;
        explicit Count(int& n) : n(n) {}
        void ProcessEvent(Rml::Event&) override { ++n; }
    } count{pressed};
    window->AddEventListener(Rml::EventId::Mousedown, &count);
    // On the popup: the popup has it, the window under it nothing.
    rml.context->ProcessMouseMove(200, 200, 0);
    rml.context->Update();
    CHECK(rml.context->GetHoverElement() != nullptr && rml.context->GetHoverElement()->GetOwnerDocument() == popups);
    CHECK(popups->GetSourceURL() == kPopupDocumentName); // as the plugin tells the bar's pointer from the window's
    CHECK(!window->IsPseudoClassSet("hover"));
    rml.context->ProcessMouseButtonDown(0, 0);
    rml.context->ProcessMouseButtonUp(0, 0);
    CHECK_EQ(pressed, 0);
    // Beside it, on the window: the window's.
    rml.context->ProcessMouseMove(450, 450, 0);
    rml.context->Update();
    CHECK(window->IsPseudoClassSet("hover"));
    rml.context->ProcessMouseButtonDown(0, 0);
    rml.context->ProcessMouseButtonUp(0, 0);
    CHECK_EQ(pressed, 1);
    window->RemoveEventListener(Rml::EventId::Mousedown, &count);
}

// A pop-out's tip hangs over its popup and past it: the pointer goes through it to the popup's cells, or to the window
// or game under it.
TEST(a_pop_outs_tip_takes_no_pointer)
{
    test::RmlSession rml;
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    const PopupFaces faces = {PopupFace{"Barlow Condensed", 18, 22}, PopupFace{"Barlow Condensed", 14, 17},
        PopupFace{"Barlow Condensed", 16, 19}, PopupFace{"Barlow Condensed", 16, 19}};
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), kPopupDocumentName);
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetAttribute("style", "left:0px;top:0px;width:200px;height:200px;");
    Rml::Element* tip = popups->AppendChild(popups->CreateElement("div"));
    tip->SetClass(kTipClass, true);
    tip->SetAttribute("style", "left:50px;top:50px;width:300px;height:300px;");
    tip->SetInnerRML("<div id=\"panel\" style=\"width:300px;height:300px;\"></div>");
    popups->Show();
    rml.context->Update();
    const auto inTip = [&](float x, float y) {
        for (Rml::Element* e = rml.context->GetElementAtPoint(Rml::Vector2f(x, y)); e != nullptr; e = e->GetParentNode())
            if (e == tip) return true;
        return false;
    };
    CHECK(tip->GetAbsoluteOffset() == Rml::Vector2f(50.0f, 50.0f)); // placed where its style says
    CHECK(rml.context->GetElementAtPoint(Rml::Vector2f(100.0f, 100.0f)) == popup);
    CHECK(!inTip(100.0f, 100.0f) && !inTip(300.0f, 300.0f));
}

TEST(a_widgets_alignment_puts_its_content_and_its_lines_against_that_side_whatever_its_section)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    for (const WidgetAlign align : {WidgetAlign::Left, WidgetAlign::Center, WidgetAlign::Right})
    {
        test::RmlSession rml;
        const BarLook look        = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        bar->Show();
        Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Bags));
        widget->SetClass(kHiddenClass, false);
        // In the left section, which would put its lines against the left.
        widget->SetClass(SectionClass(BarSection::Left), true);
        widget->SetClass(AlignClass(align), true);
        widget->SetProperty(Rml::PropertyId::Width, Rml::Property(300.0f, Rml::Unit::PX));
        WidgetContent c;
        c.shown    = true;
        c.icons    = {Icon::Bag};
        c.title    = {Text("20 / 30")};
        c.subtitle = {Text("Inventory and more")};
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList icons, titles, details;
        widget->GetElementsByClassName(icons, "icon");
        widget->GetElementsByClassName(titles, "title");
        widget->GetElementsByClassName(details, "detail");
        const auto left  = [](Rml::Element* e) { return e->GetAbsoluteOffset(Rml::BoxArea::Border).x; };
        const auto right = [&](Rml::Element* e) { return left(e) + e->GetBox().GetSize(Rml::BoxArea::Border).x; };
        const float boxLeft = widget->GetAbsoluteOffset(Rml::BoxArea::Content).x;
        const float boxRight = boxLeft + widget->GetBox().GetSize(Rml::BoxArea::Content).x;
        Rml::Element* title = titles.front()->GetFirstChild();
        const float first = left(icons.front()), last = std::max(right(titles.front()), right(details.front()));
        if (align == WidgetAlign::Left)
            CHECK(std::fabs(first - boxLeft) <= 1.0f && std::fabs(left(title) - left(details.front())) <= 1.0f);
        if (align == WidgetAlign::Right)
            CHECK(std::fabs(last - boxRight) <= 1.0f && std::fabs(right(title) - right(details.front())) <= 1.0f);
        if (align == WidgetAlign::Center)
        {
            CHECK(std::fabs((first - boxLeft) - (boxRight - last)) <= 1.0f && first - boxLeft > 20.0f);
            CHECK(std::fabs((left(title) - left(details.front())) - (right(details.front()) - right(title))) <= 1.0f);
        }
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(two_neighbouring_widgets_are_drawn_the_widget_spacing_apart_in_every_shape)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    constexpr int kSpacing = 2;
    Settings settings;
    settings.panelSeparators  = 0;
    settings.barWidgetSpacing = kSpacing;
    const BarPlacement left{std::vector<PanelWidget>{BarWidget::Zone, BarWidget::Weather}, {}, {}};
    std::array<float, kPanelSlots> natural{};
    natural[SlotOf(BarWidget::Zone)]    = 100.0f;
    natural[SlotOf(BarWidget::Weather)] = 80.0f;
    std::array<float, kPanelSlots> spacing;
    spacing.fill(static_cast<float>(kSpacing));
    for (const BarTheme theme : {BarTheme::UmbraDark, BarTheme::Aurora, BarTheme::Vanilla, BarTheme::PhoenixGold})
    {
        test::RmlSession rml;
        const BarLook look        = LookOf(PaletteOf(theme), settings);
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        bar->Show();
        const BarLayout layout = LayoutBar(1920.0f, look.metrics, look.palette.shape, natural, 0.0f, left,
            settings.panelSeparators, spacing, AloneGroups());
        // Placed as the bar places them.
        const auto show = [&](BarWidget kind) {
            Rml::Element* e = bar->GetElementById(WidgetId(kind));
            e->SetClass(kHiddenClass, false);
            const BarRect& rect = *RectOf(layout, kind);
            const float padding = static_cast<float>(settings.barWidgetPadding);
            const WidgetSide side = SideOf(look, kind, padding, false);
            e->SetProperty(Rml::PropertyId::Left, Rml::Property(rect.x, Rml::Unit::PX));
            e->SetProperty(Rml::PropertyId::Width, Rml::Property(rect.width - 2.0f * side.margin, Rml::Unit::PX));
            for (const Rml::PropertyId id : {Rml::PropertyId::MarginLeft, Rml::PropertyId::MarginRight})
                e->SetProperty(id, Rml::Property(side.margin, Rml::Unit::PX));
            for (const Rml::PropertyId id : {Rml::PropertyId::PaddingLeft, Rml::PropertyId::PaddingRight})
                e->SetProperty(id, Rml::Property(side.padding, Rml::Unit::PX));
            return e;
        };
        Rml::Element* zone = show(BarWidget::Zone);
        Rml::Element* weather = show(BarWidget::Weather);
        rml.context->Update();
        const float zoneRight = LeftOf(zone) + zone->GetBox().GetSize(Rml::BoxArea::Border).x;
        CHECK(std::fabs(LeftOf(weather) - zoneRight - static_cast<float>(kSpacing)) < 0.01f);
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(an_adjusted_icon_draws_moved_or_sized_in_its_own_room_in_the_bar_and_the_pop_outs)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    // Where a point drawn at x, y of an element's box sits, as a share of its size from its top left corner.
    const auto drawnAt = [](Rml::Element* e, float x, float y) {
        const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border), size = e->GetBox().GetSize(Rml::BoxArea::Border);
        Rml::Vector2f point{at.x + x, at.y + y};
        CHECK(e->Project(point));
        return Rml::Vector2f{(point.x - at.x) / size.x, (point.y - at.y) / size.y};
    };
    const auto near = [](Rml::Vector2f a, float x, float y) { return std::fabs(a.x - x) < 0.01f && std::fabs(a.y - y) < 0.01f; };
    const auto size = [](Rml::Element* e) { return e->GetBox().GetSize(Rml::BoxArea::Border); };

    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Bags));
    widget->SetClass(kHiddenClass, false);
    WidgetContent c;
    c.shown   = true;
    c.picture = GamePicture::BastokCrest;
    c.icons   = {Icon::Bag, Icon::Clock, Icon::Star};
    c.title   = {Span{"", Tone::Normal, 0, GamePicture::WindurstCrest}, Text("20 / 30")};
    widget->SetInnerRML(WidgetRml(c, look, {}));
    // RmlUi works out a transform as it draws.
    rml.context->Update();
    rml.context->Render();
    Rml::ElementList icons, inline_;
    widget->GetElementsByClassName(icons, "icon");
    widget->GetElementsByClassName(inline_, "line-icon");
    CHECK_EQ(icons.size(), static_cast<size_t>(4));
    CHECK_EQ(inline_.size(), static_cast<size_t>(1));
    // The conquest crests at 85% of their room around its middle and a pixel down, wherever they are, as they read
    // larger than an icon.
    const Rml::Vector2f crest = size(icons[0]);
    CHECK(near(drawnAt(icons[0], crest.x * 0.075f, crest.y * 0.075f + 1.0f), 0.0f, 0.0f));
    const Rml::Vector2f windurst = size(inline_[0]);
    CHECK(near(drawnAt(inline_[0], windurst.x * 0.925f, windurst.y * 0.925f + 1.0f), 1.0f, 1.0f));
    // The bag a pixel down, at its size; the clock at 80% of its room; the star as it is.
    CHECK(near(drawnAt(icons[1], 0.0f, 1.0f), 0.0f, 0.0f));
    const Rml::Vector2f bag = size(icons[1]);
    CHECK(near(drawnAt(icons[1], bag.x, bag.y + 1.0f), 1.0f, 1.0f));
    const Rml::Vector2f clock = size(icons[2]);
    CHECK(near(drawnAt(icons[2], clock.x * 0.1f, clock.y * 0.1f), 0.0f, 0.0f));
    CHECK(near(drawnAt(icons[3], 0.0f, 0.0f), 0.0f, 0.0f));
    // Their rooms are an icon's, all alike.
    CHECK_EQ(crest.x, bag.x);
    CHECK_EQ(clock.x, bag.x);

    // A pop-out's the same way.
    PopupFaces faces;
    for (PopupFace& face : faces)
        face = PopupFace{look.detailFont, 14, 16, 0.0f};
    PopupLayout layout;
    layout.width  = 200.0f;
    layout.height = 100.0f;
    PopupPiece clockPiece{PopupPiece::Kind::Icon, 10.0f, 10.0f, 20.0f, 20.0f, {}};
    clockPiece.icon = Icon::Clock;
    PopupPiece crestPiece{PopupPiece::Kind::Picture, 40.0f, 10.0f, 20.0f, 20.0f, {}};
    crestPiece.picture = GamePicture::SanDoriaCrest;
    layout.pieces = {clockPiece, crestPiece};
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
    popups->Show();
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetInnerRML(PopupRml(layout, look, faces));
    rml.context->Update();
    rml.context->Render();
    Rml::ElementList pictures;
    popup->GetElementsByTagName(pictures, "img");
    CHECK_EQ(pictures.size(), static_cast<size_t>(2));
    CHECK(near(drawnAt(pictures[0], 2.0f, 2.0f), 0.0f, 0.0f));
    CHECK(near(drawnAt(pictures[1], 1.5f, 2.5f), 0.0f, 0.0f));
    CHECK_EQ(rml.Said(), "");
}

namespace
{
    // A two-line Status Timers widget, a status with its background on each line: each background stays inside the
    // widget, and the two keep apart.
    void CheckBackedStatusesInside(uint16_t top, uint16_t under)
    {
        Settings settings;
        const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
        const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
            BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
        test::RmlSession rml;
        const auto box = [](Rml::Element* e) {
            const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border), size = e->GetBox().GetSize(Rml::BoxArea::Border);
            return std::array<float, 4>{at.x, at.y, at.x + size.x, at.y + size.y};
        };
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        bar->Show();
        Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::StatusTimers));
        widget->SetClass(kHiddenClass, false);
        WidgetContent c;
        c.shown = true;
        Span first = Text(""), second = Text("");
        first.status  = StatusMark{top, 0, true};
        second.status = StatusMark{under, 0, true};
        c.title       = {first, Text(" One")};
        c.subtitle    = {second, Text(" Two")};
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList marks;
        widget->GetElementsByClassName(marks, "smark");
        CHECK_EQ(marks.size(), static_cast<size_t>(2));
        const auto [left, upper, right, lower] = box(widget);
        std::array<std::array<float, 4>, 2> backs{};
        for (size_t i = 0; i < backs.size(); ++i)
        {
            Rml::ElementList images;
            marks[i]->GetElementsByTagName(images, "img");
            CHECK_EQ(images.size(), static_cast<size_t>(2));
            backs[i] = box(images[0]);
            const auto [x0, y0, x1, y1] = backs[i];
            if (x0 < left || y0 < upper || x1 > right || y1 > lower)
                throw test::Failure{"line " + std::to_string(i) + "'s background " + std::to_string(y0) + " to " + std::to_string(y1) +
                                    " is out of the widget's " + std::to_string(upper) + " to " + std::to_string(lower)};
        }
        CHECK(backs[0][3] <= backs[1][1]);
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(a_backed_status_stays_inside_its_widgets_line)
{
    CheckBackedStatusesInside(40, 33); // Protect over Haste
}

TEST(a_backed_debuff_over_a_buff_stays_inside_its_widgets_line)
{
    CheckBackedStatusesInside(134, 33); // Dia over Haste: the debuff's frame hangs down, the buff's reaches up
}

TEST(a_status_background_fills_its_square_in_a_widgets_line_and_reaches_past_it_in_a_pop_out_the_icon_in_its_frames_middle)
{
    Settings settings;
    BarLook look           = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    look.metrics.iconShare = 1.0f; // icons in a line as tall as its letters
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    test::RmlSession rml;
    const auto box = [](Rml::Element* e) {
        const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border), size = e->GetBox().GetSize(Rml::BoxArea::Border);
        return std::array<float, 4>{at.x, at.y, size.x, size.y};
    };
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.05f; };
    // XIUI's party list: the background 1.1 icons wide and 1/0.75 of that tall. In a pop-out the icon fills its box as
    // it does with no background, and the background's picture is square, so it reaches past the box. In a widget's
    // line the background fills the square, and the icon is 0.75/1.1 of it. BuffIcon.png and
    // DebuffIcon.png are 15 by 20 shields squared on 20 px two pixels from the left; a buff's frame inside is columns
    // 1 to 13 and rows 5 to 18 under its point, a debuff's rows 1 to 14 over it: the icon's middle is the inside's.
    const float tall = 1.1f / 0.75f, insideX = (2.0f + 7.5f) / 20.0f, buffY = 12.0f / 20.0f, debuffY = 8.0f / 20.0f;
    const auto checkIn = [&](Rml::Element* square, const Rml::ElementList& images, bool debuff) {
        const auto [x, y, w, h] = box(square);
        CHECK(images.size() == 2 && w > 0.0f && near(w, h));
        const auto back = box(images[0]), shown = box(images[1]);
        CHECK(near(shown[0], x) && near(shown[1], y) && near(shown[2], w) && near(shown[3], h));
        CHECK(near(back[2], w * tall) && near(back[3], h * tall));
        CHECK(near(back[0] + back[2] * insideX, x + w / 2.0f) && near(back[1] + back[3] * (debuff ? debuffY : buffY), y + h / 2.0f));
        CHECK(images[0]->GetAttribute<Rml::String>("src", "") == IconSource(debuff ? Icon::DebuffBack : Icon::BuffBack));
    };
    const auto checkInLine = [&](Rml::Element* square, const Rml::ElementList& images, bool debuff) {
        const auto [x, y, w, h] = box(square);
        CHECK(images.size() == 2 && w > 0.0f && near(w, h));
        const auto back = box(images[0]), shown = box(images[1]);
        CHECK(near(back[0], x) && near(back[1], y) && near(back[2], w) && near(back[3], h));
        CHECK(near(shown[2], w / tall) && near(shown[3], h / tall));
        CHECK(near(shown[0] + shown[2] / 2.0f, x + w * insideX) && near(shown[1] + shown[3] / 2.0f, y + h * (debuff ? debuffY : buffY)));
        CHECK(images[0]->GetAttribute<Rml::String>("src", "") == IconSource(debuff ? Icon::DebuffBack : Icon::BuffBack));
    };

    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::StatusTimers));
    widget->SetClass(kHiddenClass, false);
    WidgetContent c;
    c.shown = true;
    Span protect = Text(""), dia = Text("");
    protect.status = StatusMark{40, 0, true};
    dia.status     = StatusMark{134, kVanillaStatusIcons, true};
    Span plain     = Text("");
    plain.status   = StatusMark{33, 1, false};
    c.title        = {protect, Text(" Protect"), Text("  "), dia, Text(" Dia")};
    c.subtitle     = {plain, Text(" Haste")};
    widget->SetInnerRML(WidgetRml(c, look, {}));
    rml.context->Update();
    Rml::ElementList marks, lines;
    widget->GetElementsByClassName(marks, "smark");
    widget->GetElementsByClassName(lines, "line-icon");
    CHECK(marks.size() == 3 && lines.size() == 3);
    for (size_t i = 0; i < 2; ++i)
    {
        Rml::ElementList images;
        marks[i]->GetElementsByTagName(images, "img");
        checkInLine(marks[i], images, i == 1);
        CHECK(images[1]->GetAttribute<Rml::String>("src", "") == StatusSource(i == 0 ? protect.status.value() : dia.status.value()));
    }
    // A mark is a line's icon square, the name after it.
    Rml::ElementList hasteImages;
    marks[2]->GetElementsByTagName(hasteImages, "img");
    const auto haste = box(marks[2]), hasteIcon = box(hasteImages.at(0));
    CHECK(hasteImages.size() == 1 && near(hasteIcon[0], haste[0]) && near(hasteIcon[2], haste[2]) && near(hasteIcon[3], haste[3]));
    CHECK(near(haste[3], static_cast<float>(look.lines.detail)));

    PopupFaces faces;
    for (PopupFace& face : faces)
        face = PopupFace{look.detailFont, 14, 16, 0.0f};
    PopupLayout layout;
    layout.width  = 200.0f;
    layout.height = 100.0f;
    PopupPiece piece{PopupPiece::Kind::Status, 10.0f, 10.0f, 22.0f, 22.0f, {}};
    piece.status = StatusMark{134, 2, true};
    PopupPiece bare = piece;
    bare.x       = 60.0f;
    bare.status  = StatusMark{134, 2, false};
    layout.pieces = {piece, bare};
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
    popups->Show();
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetInnerRML(PopupRml(layout, look, faces));
    rml.context->Update();
    Rml::ElementList pictures;
    popup->GetElementsByTagName(pictures, "img");
    Rml::Element* square = popups->AppendChild(popups->CreateElement("div")); // where the piece's box is
    square->SetProperty("position", "absolute");
    const Rml::Vector2f origin = popup->GetAbsoluteOffset(Rml::BoxArea::Border);
    square->SetProperty("left", Rml::ToString(origin.x + 10.0f) + "px");
    square->SetProperty("top", Rml::ToString(origin.y + 10.0f) + "px");
    square->SetProperty("width", "22px");
    square->SetProperty("height", "22px");
    rml.context->Update();
    CHECK_EQ(pictures.size(), static_cast<size_t>(3));
    pictures.pop_back();
    checkIn(square, pictures, true);
    // The same status with no background is drawn the same size.
    Rml::ElementList bareImages;
    popup->GetElementsByTagName(bareImages, "img");
    CHECK(near(box(bareImages[1])[2], box(bareImages[2])[2]) && near(box(bareImages[1])[3], box(bareImages[2])[3]));
    CHECK_EQ(rml.Said(), "");
}

TEST(icon_scale_sizes_the_icons_in_a_widgets_lines_on_each_lines_middle_as_the_bar_measures_them)
{
    Settings settings;
    const BarPalette& p = PaletteOf(BarTheme::UmbraDark);
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    test::RmlSession rml;
    struct Drawn
    {
        float top, height, width;
    };
    // A status on each of the Status Timers' lines, at the Widget Panel's Icon Scale or the widget's own.
    const auto drawn = [&](int barScale, std::optional<int> ownScale) {
        BarLook look = LookOf(p, settings);
        look.metrics = MetricsFor(kBarHeight, p.shape, kDefaultFontRatio, kDefaultPopupScale, barScale);
        BarLook widgetLook = look;
        std::vector<WidgetText> own;
        if (ownScale)
        {
            widgetLook.metrics = MetricsFor(kBarHeight, p.shape, kDefaultFontRatio, kDefaultPopupScale, *ownScale);
            own.push_back(WidgetText{BarWidget::StatusTimers, look.titleFont, look.detailFont, widgetLook.metrics, look.lines, place});
        }
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place, own), "bar");
        bar->Show();
        Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::StatusTimers));
        widget->SetClass(kHiddenClass, false);
        WidgetContent c;
        c.shown = true;
        Span top = Text(""), under = Text("");
        top.status   = StatusMark{40, 0, false};
        under.status = StatusMark{33, 1, false};
        c.title      = {top, Text(" Protect")};
        c.subtitle   = {under, Text(" Haste")};
        widget->SetInnerRML(WidgetRml(c, widgetLook, {}));
        rml.context->Update();
        Rml::ElementList marks;
        widget->GetElementsByClassName(marks, "smark");
        std::array<Drawn, 2> boxes{};
        CHECK_EQ(marks.size(), static_cast<size_t>(2));
        for (size_t i = 0; i < std::min(marks.size(), boxes.size()); ++i)
        {
            const Rml::Vector2f size = marks[i]->GetBox().GetSize(Rml::BoxArea::Border);
            boxes[i] = Drawn{marks[i]->GetAbsoluteOffset(Rml::BoxArea::Border).y, size.y, size.x};
        }
        // The bar makes room for each as it is drawn.
        CHECK_EQ(MarkWidth(top, widgetLook.TitleFace(c), false), kLineIconGap + boxes[0].width);
        CHECK_EQ(MarkWidth(under, widgetLook.DetailFace(), false), kLineIconGap + boxes[1].width);
        bar->Close();
        return boxes;
    };
    const std::array<Drawn, 2> whole = drawn(100, std::nullopt);
    const int sizes[] = {LookOf(p, settings).lines.title, LookOf(p, settings).lines.detail};
    for (size_t i = 0; i < whole.size(); ++i)
        CHECK_EQ(whole[i].height, static_cast<float>(sizes[i])); // at 100% an icon is as tall as its line
    for (const int scale : {50, 150})
    {
        for (const std::array<Drawn, 2>& at : {drawn(scale, std::nullopt), drawn(100, scale)})
            for (size_t i = 0; i < whole.size(); ++i)
            {
                CHECK_EQ(at[i].height, std::round(static_cast<float>(sizes[i]) * static_cast<float>(scale) / 100.0f));
                CHECK_EQ(at[i].width, at[i].height);
                // Still on its line's middle, to the half pixel its rounding leaves.
                CHECK(std::fabs(at[i].top + at[i].height / 2.0f - (whole[i].top + whole[i].height / 2.0f)) <= 0.5f);
            }
    }
    CHECK_EQ(rml.Said(), "");
}

TEST(a_targets_distance_keeps_its_room_as_it_changes_so_the_text_around_it_stands_still)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    settings.Widget(BarWidget::Target).design = DesignFrom(BarWidget::Target, "name distance player |");
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Target));
    widget->SetClass(kHiddenClass, false);
    widget->SetProperty(Rml::PropertyId::Width, Rml::Property(400.0f, Rml::Unit::PX));
    ActorInfo player;
    player.kind = player.state.kind = EntityKind::Player;
    std::snprintf(player.name, sizeof(player.name), "%s", "Tanyrus");
    player.jobs = PlayerJobs{3, 75, 4, 37};
    BarState state;
    state.target = &player;
    // Where the name, the distance's room and the jobs after it start, with this distance.
    const auto drawn = [&](float yalms) {
        state.targetDistance = yalms;
        WidgetContent c      = BarWidgetContent(BarWidget::Target, state, settings);
        Steady(c, look);
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList lines;
        widget->GetElementsByClassName(lines, "t");
        Rml::Element* line = lines.front();
        CHECK(line->GetNumChildren() == 3);
        if (line->GetNumChildren() != 3) return std::array<float, 3>{};
        return std::array{LeftOf(line->GetChild(0)), LeftOf(line->GetChild(1)), LeftOf(line->GetChild(2))};
    };
    const std::array<float, 3> first = drawn(1.1f);
    for (const float yalms : {8.8f, 11.1f, 44.4f, 99.9f, 0.0f, 17.5f})
        CHECK(drawn(yalms) == first);
    CHECK(first[2] > first[1] && first[1] > first[0]);
    CHECK_EQ(rml.Said(), "");
}

// A text set the usual way lays out RmlUi's whole document again, which a distance would every frame.
TEST(a_targets_distance_changing_sets_its_figures_in_place_without_laying_out_the_panel)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    settings.Widget(BarWidget::Target).design = DesignFrom(BarWidget::Target, "name distance | player");
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    // The panel, and one drawing each distance the usual way, as RmlUi lays it out.
    std::array<Rml::Element*, 2> widgets{};
    std::array<Rml::ElementDocument*, 2> bars{};
    for (size_t i = 0; i < bars.size(); ++i)
    {
        bars[i] = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        bars[i]->Show();
        widgets[i] = bars[i]->GetElementById(WidgetId(BarWidget::Target));
        widgets[i]->SetClass(kHiddenClass, false);
        widgets[i]->SetProperty(Rml::PropertyId::Width, Rml::Property(400.0f, Rml::Unit::PX));
    }
    Rml::Element* const widget = widgets[0];
    ActorInfo player;
    player.kind = player.state.kind = EntityKind::Player;
    std::snprintf(player.name, sizeof(player.name), "%s", "Tanyrus");
    player.jobs = PlayerJobs{3, 75, 4, 37};
    BarState state;
    state.target = &player;
    const auto markup = [&](float yalms) {
        state.targetDistance = yalms;
        WidgetContent c      = BarWidgetContent(BarWidget::Target, state, settings);
        Steady(c, look);
        return WidgetRml(c, look, {});
    };
    // Each text the widget draws, its lines and where it is.
    const auto drawn = [](Rml::Element* e) {
        std::vector<std::tuple<std::string, float, float>> texts;
        const auto walk = [&](const auto& self, Rml::Element* at) -> void {
            if (const auto* text = rmlui_dynamic_cast<Rml::ElementText*>(at))
            {
                std::string lines;
                for (const Rml::ElementText::Line& line : text->GetLines())
                    lines += line.text + "|";
                const Rml::Vector2f where = at->GetAbsoluteOffset(Rml::BoxArea::Border);
                texts.emplace_back(lines, where.x, where.y);
            }
            for (int i = 0; i < at->GetNumChildren(); ++i)
                self(self, at->GetChild(i));
        };
        walk(walk, e);
        return texts;
    };
    std::string was = markup(12.3f);
    for (Rml::Element* e : widgets)
        e->SetInnerRML(was);
    rml.context->Update();
    for (const float yalms : {12.4f, 13.9f, 47.0f, 99.9f, 10.0f, 11.1f})
    {
        const std::string now = markup(yalms);
        CHECK(SetFigures(widget, was, now));
        CHECK(!LayoutPeek::Due(bars[0]));
        widgets[1]->SetInnerRML(now);
        rml.context->Update();
        CHECK(Words(widget).find(DistanceText(yalms)) != std::string::npos);
        CHECK(drawn(widget) == drawn(widgets[1]));
        was = now;
    }
    // Another count of figures, or any other change, is the widget's to draw again.
    CHECK(!SetFigures(widget, was, markup(9.9f)));
    std::snprintf(player.name, sizeof(player.name), "%s", "Tanyrux");
    CHECK(!SetFigures(widget, was, markup(11.2f)));
    CHECK(Words(widget).find(DistanceText(11.1f)) != std::string::npos);
    // The texts set in place come out the same from a layout of RmlUi's own.
    for (Rml::Element* e : widgets)
        e->SetProperty(Rml::PropertyId::Width, Rml::Property(401.0f, Rml::Unit::PX));
    rml.context->Update();
    CHECK(drawn(widget) == drawn(widgets[1]));
    CHECK_EQ(rml.Said(), "");
}

TEST(a_clocks_times_keep_their_room_and_each_figure_its_place_as_the_seconds_tick)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    for (const bool twentyFour : {false, true})
        for (const bool seconds : {true, false})
        {
            Settings settings;
            WidgetOptions& o = settings.Widget(BarWidget::EarthTime);
            o.design         = DesignFrom(BarWidget::EarthTime, "time vana | -server -date");
            o.clock24        = twentyFour;
            o.clockSeconds   = seconds;
            const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
            test::RmlSession rml;
            Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
            bar->Show();
            Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::EarthTime));
            widget->SetClass(kHiddenClass, false);
            widget->SetProperty(Rml::PropertyId::Width, Rml::Property(400.0f, Rml::Unit::PX));
            BarState state;
            // Where the minutes' and seconds' figures start, then the Vana'diel time after the clock.
            const auto drawn = [&](int hour, int minute, int second) {
                state.earthHour = hour, state.earthMinute = minute, state.earthSecond = second;
                WidgetContent c = BarWidgetContent(BarWidget::EarthTime, state, settings);
                Steady(c, look);
                widget->SetInnerRML(WidgetRml(c, look, {}));
                rml.context->Update();
                Rml::ElementList rooms, figures;
                widget->GetElementsByClassName(rooms, "steady");
                CHECK(rooms.size() == (twentyFour ? 2u : 3u));
                if (rooms.empty()) return std::vector<float>{};
                rooms.front()->GetElementsByClassName(figures, "fig");
                const size_t kept = seconds ? 4 : 2;
                CHECK(figures.size() >= kept);
                if (figures.size() < kept) return std::vector<float>{};
                std::vector<float> at;
                for (size_t i = figures.size() - kept; i < figures.size(); ++i)
                    at.push_back(LeftOf(figures[i]));
                for (Rml::Element* room : rooms)
                    at.push_back(LeftOf(room));
                return at;
            };
            const std::vector<float> first = drawn(9, 5, 7);
            for (const auto& [hour, minute, second] :
                std::array{std::tuple{10, 11, 11}, std::tuple{12, 59, 58}, std::tuple{21, 40, 1}, std::tuple{0, 0, 0},
                    std::tuple{11, 11, 11}, std::tuple{23, 48, 44}})
                CHECK(drawn(hour, minute, second) == first);
            CHECK_EQ(rml.Said(), "");
        }
}

// The card "Improve all timer text": every timer reads as the clock does, each figure in its own place.
TEST(a_world_info_countdown_keeps_each_figure_and_what_follows_in_its_place_as_it_ticks)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    settings.Widget(BarWidget::World).on     = true;
    settings.Widget(BarWidget::World).design = DesignFrom(BarWidget::World, "ship |");
    settings.Widget(BarWidget::World).worldRoute = 0;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Target));
    widget->SetClass(kHiddenClass, false);
    widget->SetProperty(Rml::PropertyId::Width, Rml::Property(400.0f, Rml::Unit::PX));
    BarState state;
    // The line's text and the left of each of its elements, a second at a time.
    const auto drawn = [&](int64_t unixMs) {
        state.unixMs    = unixMs;
        WidgetContent c = BarWidgetContent(BarWidget::World, state, settings);
        Steady(c, look);
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        std::string text;
        for (const Span& s : c.title)
            text += s.text;
        Rml::ElementList lines;
        widget->GetElementsByClassName(lines, "t");
        std::vector<float> at;
        for (int i = 0; !lines.empty() && i < lines.front()->GetNumChildren(); ++i)
            at.push_back(LeftOf(lines.front()->GetChild(i)));
        return std::pair{text, at};
    };
    constexpr int64_t kSecond = 1000, kFrom = 1'763'000'000'000;
    const auto [firstText, first] = drawn(kFrom);
    CHECK(first.size() >= 3);
    int alike = 0;
    for (int64_t s = 1; s < 120; ++s)
    {
        const auto [text, at] = drawn(kFrom + s * kSecond);
        if (text.size() != firstText.size()) continue;
        ++alike;
        CHECK(at == first);
    }
    CHECK(alike > 60);
    CHECK_EQ(rml.Said(), "");
}

TEST(a_pop_outs_ticking_text_keeps_each_figure_in_its_place)
{
    test::RmlSession rml;
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    const TextFace face = look.FaceOf(PopupFont::Text);
    const char digit    = WidestDigit([&](char d) { return DrawnWidth(std::string(1, d), face); });
    PopupFaces faces;
    for (PopupFace& f : faces)
        f = PopupFace{face.family, WholePixels(face.size), 16, 0.0f, DrawnWidth(std::string(1, digit), face)};
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
    popups->Show();
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    // The left of each figure of a time set against the right of its piece, and of one from its left.
    const auto drawn = [&](const std::string& time) {
        PopupLayout layout;
        layout.width  = 300.0f;
        layout.height = 100.0f;
        PopupPiece right{PopupPiece::Kind::Text, 10.0f, 10.0f, 120.0f, 16.0f, Text(time)};
        right.right = true;
        PopupPiece left{PopupPiece::Kind::Text, 10.0f, 40.0f, 0.0f, 16.0f, Text("Tally in " + time + " left")};
        layout.pieces = {right, left};
        popup->SetInnerRML(PopupRml(layout, look, faces));
        rml.context->Update();
        Rml::ElementList figures;
        popup->GetElementsByClassName(figures, "fig");
        std::vector<float> at;
        for (Rml::Element* f : figures)
            at.push_back(LeftOf(f));
        Rml::ElementList texts;
        popup->GetElementsByClassName(texts, "p");
        at.push_back(LeftOf(texts.back()) + texts.back()->GetBox().GetSize(Rml::BoxArea::Border).x);
        return at;
    };
    const std::vector<float> first = drawn("1:11:11");
    CHECK_EQ(first.size(), static_cast<size_t>(11));
    for (const char* time : {"4:48:08", "9:00:00", "2:22:47"})
        CHECK(drawn(time) == first);
    CHECK_EQ(rml.Said(), "");
}

TEST(a_ticking_span_keeps_its_gap_to_an_icon_after_it)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Target));
    widget->SetClass(kHiddenClass, false);
    widget->SetProperty(Rml::PropertyId::Width, Rml::Property(400.0f, Rml::Unit::PX));
    // The icon's left, and the room's right, after a name and a distance.
    const auto drawn = [&](std::string far) {
        Span distance = Text(std::move(far));
        distance.room = {"(00.0)"};
        Span sight;
        sight.icon = Icon::Sight;
        WidgetContent c;
        c.shown = true;
        AddPart(c.title, {Text("Goblin")});
        AddPart(c.title, {distance});
        AddPart(c.title, {sight});
        Steady(c, look);
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList rooms, icons;
        widget->GetElementsByClassName(rooms, "steady");
        widget->GetElementsByClassName(icons, "line-icon");
        CHECK(rooms.size() == 1 && icons.size() == 1);
        if (rooms.empty() || icons.empty()) return std::pair{0.0f, 0.0f};
        return std::pair{icons.front()->GetAbsoluteOffset(Rml::BoxArea::Margin).x,
            LeftOf(rooms.front()) + rooms.front()->GetBox().GetSize(Rml::BoxArea::Border).x};
    };
    const auto [icon, room] = drawn("(5.2)");
    CHECK(drawn("(42.0)").first == icon);
    // Two spaces of the font apart, as the gap between any two parts.
    CHECK(std::fabs(icon - room - DrawnWidth("  ", look.TitleFace(WidgetContent{}))) <= 1.0f);
    CHECK_EQ(rml.Said(), "");
}

TEST(a_lines_runs_of_text_each_line_up_on_their_own_side_of_the_widgets_text_without_overlapping)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    test::RmlSession rml;
    const BarLook look        = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Job));
    widget->SetClass(kHiddenClass, false);
    widget->SetClass(SectionClass(BarSection::Center), true); // which would center a line
    const auto run = [](std::string text, Align align) {
        Span span  = Text(std::move(text));
        span.align = align;
        return span;
    };
    const auto left  = [](Rml::Element* e) { return e->GetAbsoluteOffset(Rml::BoxArea::Border).x; };
    const auto right = [&](Rml::Element* e) { return left(e) + e->GetBox().GetSize(Rml::BoxArea::Border).x; };
    // Each run's text as drawn, by its words.
    const auto drawn = [&](const char* words) {
        Rml::ElementList texts;
        widget->GetElementsByClassName(texts, "t");
        for (Rml::Element* t : texts)
            if (Words(t).find(words) != std::string::npos && t->GetComputedValues().visibility() == Rml::Style::Visibility::Visible)
                return t;
        return static_cast<Rml::Element*>(nullptr);
    };
    // A short top line under a long one: its runs at the text's left and right edges and its middle.
    WidgetContent c;
    c.shown    = true;
    c.title    = {run("WAR 30", Align::Left), run("  61%", Align::Right)};
    c.subtitle = {Text("12,345 / 20,000 EXP and a long way to go")};
    Steady(c, look);
    widget->SetInnerRML(WidgetRml(c, look, {}));
    rml.context->Update();
    Rml::ElementList texts;
    widget->GetElementsByClassName(texts, "text");
    Rml::Element* text = texts.front();
    Rml::Element *jobs = drawn("WAR 30"), *percent = drawn("61%"), *detail = drawn("long way");
    CHECK(jobs != nullptr && percent != nullptr && detail != nullptr);
    CHECK(std::fabs(left(jobs) - left(text)) <= 0.5f);
    CHECK(std::fabs(right(percent) - right(text)) <= 0.5f);
    CHECK(std::fabs(right(detail) - right(text)) <= 0.5f && std::fabs(left(detail) - left(text)) <= 0.5f);
    // Its gap is left off at the right: the percent ends at the edge as wide as its own text, two figures each as wide
    // as the font's widest.
    const TextFace titleFace = look.TitleFace(c);
    const float figure = DrawnWidth(std::string(1, WidestDigit([&](char d) { return DrawnWidth(std::string(1, d), titleFace); })), titleFace);
    CHECK(std::fabs(percent->GetBox().GetSize(Rml::BoxArea::Border).x - (2.0f * figure + DrawnWidth("%", titleFace))) <= 1.0f);
    // Drawn on the top line's own row.
    CHECK(std::fabs(jobs->GetAbsoluteOffset(Rml::BoxArea::Border).y - percent->GetAbsoluteOffset(Rml::BoxArea::Border).y) <= 0.01f);
    // A centered run in the middle of the text.
    c.title = {run("WAR 30", Align::Center)};
    Steady(c, look);
    widget->SetInnerRML(WidgetRml(c, look, {}));
    rml.context->Update();
    jobs = drawn("WAR 30");
    CHECK(std::fabs((left(jobs) - left(text)) - (right(text) - right(jobs))) <= 1.0f && left(jobs) - left(text) > 20.0f);
    // The longer line: the text is as wide as all its runs, so they never overlap, two spaces apart.
    c.title    = {run("12,345 / 20,000 EXP and a long way", Align::Left), run("  WAR 30 / NIN 15", Align::Right)};
    c.subtitle = {Text("61%")};
    Steady(c, look);
    widget->SetInnerRML(WidgetRml(c, look, {}));
    rml.context->Update();
    Rml::Element *exp = drawn("long way"), *both = drawn("NIN 15");
    CHECK(std::fabs(left(exp) - left(text)) <= 0.5f && std::fabs(right(both) - right(text)) <= 0.5f);
    CHECK(std::fabs(left(both) - right(exp) - DrawnWidth("  ", look.TitleFace(c))) <= 1.0f);
    CHECK_EQ(rml.Said(), "");
}

TEST(the_job_widgets_text_alignments_line_up_against_the_whole_width_of_both_its_lines)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    constexpr uint8_t kWar = 1, kNin = 13;
    JobSample sample;
    sample.mainJob   = kWar;
    sample.mainLevel = 30;
    sample.subJob    = kNin;
    sample.subLevel  = 15;
    sample.exp       = 12345;
    sample.expNeeded = 20000;
    const JobReport job{sample, std::nullopt};
    Settings settings;
    test::RmlSession rml;
    const BarLook look        = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Job));
    widget->SetClass(kHiddenClass, false);
    const auto left  = [](Rml::Element* e) { return e->GetAbsoluteOffset(Rml::BoxArea::Border).x; };
    const auto right = [&](Rml::Element* e) { return left(e) + e->GetBox().GetSize(Rml::BoxArea::Border).x; };
    const auto drawn = [&](const char* words) {
        Rml::ElementList texts;
        widget->GetElementsByClassName(texts, "t");
        for (Rml::Element* t : texts)
            if (Words(t).find(words) != std::string::npos && t->GetComputedValues().visibility() == Rml::Style::Visibility::Visible)
                return t;
        throw test::Failure{std::string("nothing drawn says ") + words};
    };
    // As the panel composes it, its lines of figures.
    const auto composed = [&](std::string_view design, const WidgetOptions& o) {
        WidgetContent base;
        base.shown                     = true;
        std::vector<PartContent> parts = JobParts(job, o, base);
        CHECK(base.figures);
        return ComposeContent(DesignFrom(BarWidget::Job, design), std::move(parts), base);
    };
    // The card's picture: a 250 px bar over the jobs and the EXP earned, far wider than they are.
    for (const WidgetAlign widgetAlign : {WidgetAlign::Left, WidgetAlign::Center, WidgetAlign::Right})
        for (const Align align : {Align::Left, Align::Center, Align::Right})
        {
            widget->SetClass(AlignClass(WidgetAlign::Left), widgetAlign == WidgetAlign::Left);
            widget->SetClass(AlignClass(WidgetAlign::Center), widgetAlign == WidgetAlign::Center);
            widget->SetClass(AlignClass(WidgetAlign::Right), widgetAlign == WidgetAlign::Right);
            WidgetOptions o;
            o.expBarWidth  = 250;
            o.earnedAlign  = align;
            WidgetContent c = composed("bar | earned", o);
            Steady(c, look);
            widget->SetInnerRML(WidgetRml(c, look, {}));
            rml.context->Update();
            Rml::ElementList tracks;
            widget->GetElementsByClassName(tracks, "track");
            CHECK(tracks.size() == 1);
            Rml::Element* earned = drawn("12,345 / 20,000 EXP");
            const float barLeft = left(tracks.front()), barRight = right(tracks.front());
            if (align == Align::Left) CHECK(std::fabs(left(earned) - barLeft) <= 0.5f);
            if (align == Align::Right) CHECK(std::fabs(right(earned) - barRight) <= 0.5f);
            if (align == Align::Center)
                CHECK(std::fabs((left(earned) - barLeft) - (barRight - right(earned))) <= 1.0f && left(earned) - barLeft > 20.0f);
        }
    // Jobs at the left and the EXP earned at the right, as in the picture: each at its own end of the bar.
    WidgetOptions o;
    o.expBarWidth  = 250;
    o.jobInfoAlign = Align::Left;
    o.earnedAlign  = Align::Right;
    WidgetContent c = composed("bar | jobs earned", o);
    Steady(c, look);
    widget->SetInnerRML(WidgetRml(c, look, {}));
    rml.context->Update();
    Rml::ElementList tracks;
    widget->GetElementsByClassName(tracks, "track");
    CHECK(std::fabs(left(drawn("WAR 30")) - left(tracks.front())) <= 0.5f);
    CHECK(std::fabs(right(drawn("12,345 / 20,000 EXP")) - right(tracks.front())) <= 0.5f);
    // The texts on top over a short bar: the bar line follows the widget's Alignment, the texts the whole width.
    o.expBarWidth  = 40;
    o.percentAlign = Align::Right;
    c = composed("jobs earned percent | bar", o);
    Steady(c, look);
    widget->SetInnerRML(WidgetRml(c, look, {}));
    rml.context->Update();
    Rml::ElementList texts;
    widget->GetElementsByClassName(texts, "text");
    CHECK(std::fabs(left(drawn("WAR 30")) - left(texts.front())) <= 0.5f);
    CHECK(std::fabs(right(drawn("61%")) - right(texts.front())) <= 0.5f);
    CHECK_EQ(rml.Said(), "");
}

TEST(an_exp_bar_draws_in_its_themes_colors_or_its_own)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    Settings settings;
    for (const BarTheme theme : {BarTheme::UmbraDark, BarTheme::Aurora})
    {
        test::RmlSession rml;
        const BarPalette& palette = PaletteOf(theme);
        const BarLook look        = LookOf(palette, settings);
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        bar->Show();
        Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Job));
        widget->SetClass(kHiddenClass, false);
        const auto drawn = [&](std::optional<uint32_t> back, std::optional<uint32_t> fill) {
            WidgetContent c;
            c.shown   = true;
            Span exp  = Text("");
            exp.bar   = InlineBar{0.5f, 100, 6, "", Align::Center, back, fill};
            c.title   = {exp};
            widget->SetInnerRML(WidgetRml(c, look, {}));
            rml.context->Update();
            Rml::ElementList tracks, fills;
            widget->GetElementsByClassName(tracks, "track");
            widget->GetElementsByClassName(fills, "fill");
            const Rml::Colourb track = tracks.front()->GetComputedValues().background_color();
            const auto& own = fills.front()->GetComputedValues();
            return std::tuple{static_cast<uint32_t>(track.alpha) << 24 | track.red << 16 | track.green << 8 | track.blue,
                own.background_color(), fills.front()->GetProperty(Rml::PropertyId::Decorator)->ToString()};
        };
        // The theme's: the divider, a glass of white in Glass, and the accent's gradient.
        const auto [themeBack, themeFill, themeDecorator] = drawn(std::nullopt, std::nullopt);
        CHECK_EQ(themeBack, theme == BarTheme::Aurora ? 0x1FFFFFFFu : palette.divider);
        CHECK(themeDecorator.find("horizontal-gradient") != std::string::npos);
        // Its own: the track in its color and the fill in one color of its own.
        const auto [ownBack, ownFill, ownDecorator] = drawn(0x80102030u, 0xFF20C040u);
        CHECK_EQ(ownBack, 0x80102030u);
        CHECK(ownFill == Rml::Colourb(0x20, 0xC0, 0x40, 0xFF) && ownDecorator.find("gradient") == std::string::npos);
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(a_pop_out_cells_bar_is_the_panels_bar_filled_as_far_as_its_share)
{
    Settings settings;
    const BarPalette& palette = PaletteOf(BarTheme::UmbraDark);
    const BarLook look        = LookOf(palette, settings);
    test::RmlSession rml;
    PopupFaces faces;
    for (PopupFace& face : faces)
        face = PopupFace{look.detailFont, 14, 16, 0.0f};
    PopupLayout layout;
    layout.width  = 200.0f;
    layout.height = 100.0f;
    PopupPiece piece{PopupPiece::Kind::Bar, 10.0f, 20.0f, 60.0f, 6.0f, {}};
    piece.bar     = InlineBar{0.3f, 60, 6, "", Align::Center, std::nullopt, std::nullopt};
    layout.pieces = {piece};
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
    popups->Show();
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetInnerRML(PopupRml(layout, look, faces));
    rml.context->Update();
    Rml::ElementList bars, tracks, fills;
    popup->GetElementsByClassName(bars, "ibar");
    popup->GetElementsByClassName(tracks, "track");
    popup->GetElementsByClassName(fills, "fill");
    CHECK(bars.size() == 1 && tracks.size() == 1 && fills.size() == 1);
    const Rml::Vector2f track = tracks.front()->GetBox().GetSize(Rml::BoxArea::Border);
    const Rml::Vector2f fill  = fills.front()->GetBox().GetSize(Rml::BoxArea::Border);
    CHECK_EQ(track.x, 60.0f);
    CHECK_EQ(track.y, 6.0f);
    CHECK(std::abs(fill.x - 0.3f * track.x) < 1.0f && fill.y == track.y);
    // Where the piece is, in the panel's bar colors and not the scrollbar's.
    const Rml::Vector2f at = tracks.front()->GetAbsoluteOffset(Rml::BoxArea::Border) - popup->GetAbsoluteOffset(Rml::BoxArea::Border);
    CHECK_EQ(at.x, 10.0f);
    CHECK_EQ(at.y, 20.0f);
    const Rml::Colourb back = tracks.front()->GetComputedValues().background_color();
    CHECK_EQ(static_cast<uint32_t>(back.alpha) << 24 | back.red << 16 | back.green << 8 | back.blue, ExpBarBack(palette));
    CHECK_EQ(rml.Said(), "");
}

namespace
{
    uint32_t ArgbOf(const Rml::Colourb& c) { return static_cast<uint32_t>(c.alpha) << 24 | c.red << 16 | c.green << 8 | c.blue; }

    // A Job widget showing only a 100 by 6 bar of 10 segments filled that share, laid out; of 0, a plain bar.
    Rml::ElementList SegmentsDrawn(test::RmlSession& rml, const BarLook& look, float done, Rml::ElementList& fills, int count = 10)
    {
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, {}), "bar");
        bar->Show();
        Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Job));
        widget->SetClass(kHiddenClass, false);
        WidgetContent c;
        c.shown  = true;
        Span exp = Text("");
        exp.bar  = InlineBar{done, 100, 6, "", Align::Center, std::nullopt, std::nullopt, count};
        c.title  = {exp};
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList segments;
        widget->GetElementsByClassName(segments, "seg");
        fills.clear();
        widget->GetElementsByClassName(fills, "fill");
        return segments;
    }
}

TEST(a_segmented_bar_fills_whole_segments_up_to_its_share)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    Rml::ElementList fills;
    const Rml::ElementList segments = SegmentsDrawn(rml, look, 0.35f, fills); // three and a half: three filled
    CHECK(segments.size() == 10);
    CHECK(fills.size() == 3);
    // Ten even boxes a gap apart across the bar's 100 pixels, the first three filled.
    float right = segments.front()->GetAbsoluteOffset(Rml::BoxArea::Border).x;
    const float left = right;
    for (size_t i = 0; i < segments.size(); ++i)
    {
        const Rml::Vector2f size = segments[i]->GetBox().GetSize(Rml::BoxArea::Border);
        const float x            = segments[i]->GetAbsoluteOffset(Rml::BoxArea::Border).x;
        CHECK(std::abs(size.x - segments.front()->GetBox().GetSize(Rml::BoxArea::Border).x) < 0.5f && size.y == 6.0f);
        CHECK(i == 0 || x > right);
        CHECK(segments[i]->IsClassSet("fill") == (i < 3));
        right = x + size.x;
    }
    CHECK(std::abs(right - left - 100.0f) < 0.5f);
    // Every tenth fills that many, never one more.
    for (int tenths = 0; tenths <= 10; ++tenths)
    {
        SegmentsDrawn(rml, look, static_cast<float>(tenths) / 10.0f, fills);
        CHECK_EQ(fills.size(), static_cast<size_t>(tenths));
    }
    CHECK_EQ(rml.Said(), "");
}

TEST(a_segmented_bars_filled_colors_run_from_the_accent_to_its_end)
{
    Settings settings;
    const BarPalette& palette = PaletteOf(BarTheme::UmbraDark);
    const BarLook look        = LookOf(palette, settings);
    test::RmlSession rml;
    Rml::ElementList fills;
    const Rml::ElementList segments = SegmentsDrawn(rml, look, 0.5f, fills);
    CHECK(segments.size() == 10 && fills.size() == 5);
    // Each filled one is flat, the gradient's color at its middle: a twentieth of the way for the first, three for the
    // second. The empty ones are the EXP bar's track.
    const auto at = [&](float t) {
        uint32_t color = 0;
        for (int shift = 0; shift < 32; shift += 8)
        {
            const float a = static_cast<float>((palette.accent >> shift) & 0xFF), b = static_cast<float>((palette.accentEnd >> shift) & 0xFF);
            color |= static_cast<uint32_t>(std::lround(a + (b - a) * t)) << shift;
        }
        return color;
    };
    for (size_t i = 0; i < fills.size(); ++i)
    {
        CHECK_EQ(ArgbOf(fills[i]->GetComputedValues().background_color()), at((static_cast<float>(i) + 0.5f) / 10.0f));
        CHECK(fills[i]->GetProperty(Rml::PropertyId::Decorator)->ToString().find("gradient") == std::string::npos);
    }
    CHECK(ArgbOf(fills.front()->GetComputedValues().background_color()) != ArgbOf(fills.back()->GetComputedValues().background_color()));
    CHECK_EQ(ArgbOf(segments.back()->GetComputedValues().background_color()), ExpBarBack(palette));
    CHECK_EQ(rml.Said(), "");
}

TEST(a_segmented_bars_filled_segments_are_steady_while_a_plain_bars_fill_pulses)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    Rml::ElementList fills;
    const auto later = [&] {
        rml.complaints.seconds += 0.3; // into the pulse, short of its full light
        rml.context->Update();
    };
    SegmentsDrawn(rml, look, 0.5f, fills);
    later();
    CHECK(fills.size() == 5);
    for (Rml::Element* fill : fills)
        CHECK_EQ(fill->GetComputedValues().opacity(), 1.0f);
    SegmentsDrawn(rml, look, 0.5f, fills, 0);
    later();
    CHECK(fills.size() == 1 && fills.front()->GetComputedValues().opacity() < 1.0f);
    CHECK_EQ(rml.Said(), "");
}

TEST(a_pop_out_cells_segmented_bar_has_its_segments)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    PopupFaces faces;
    for (PopupFace& face : faces)
        face = PopupFace{look.detailFont, 14, 16, 0.0f};
    const auto measure = [](const Span& s, PopupFont) { return TextSize{8.0f * static_cast<float>(s.text.size()), 16.0f, 3.0f, 16.0f}; };
    PopupCell cell{std::nullopt, false, {Text("Club")}};
    cell.bar         = 0.4f;
    cell.barSegments = 10;
    PopupContent content;
    content.title = {Text("Skills")};
    content.sections.push_back(PopupSection{"Skills", {PopupRow{RowKind::Line, 0, {cell}}}});
    const PopupLayout layout = LayoutPopup(content, look.metrics, false, measure);
    const auto bar = std::ranges::find(layout.pieces, PopupPiece::Kind::Bar, &PopupPiece::kind);
    CHECK(bar != layout.pieces.end() && bar->bar.segments == 10);
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
    popups->Show();
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetInnerRML(PopupRml(layout, look, faces));
    rml.context->Update();
    Rml::ElementList segments, fills;
    popup->GetElementsByClassName(segments, "seg");
    popup->GetElementsByClassName(fills, "fill");
    CHECK(segments.size() == 10 && fills.size() == 4);
    CHECK_EQ(rml.Said(), "");
}

namespace
{
    // The Skills widget showing one of a 75 PLD/WAR's skills, laid out on lines placed as a panel places them.
    struct SkillsLaid
    {
        Rml::Element* text   = nullptr; // both lines' box
        Rml::Element* segs   = nullptr; // the bar
        Rml::Element* sizer  = nullptr; // the name and level's line, as wide as its text
        Rml::Element* barLine = nullptr;
        Rml::Element* textLine = nullptr;
        WidgetContent content{};
    };
    SkillsLaid SkillsLaidOut(test::RmlSession& rml, const BarLook& look, int skill, bool barBottom = false)
    {
        Settings settings;
        WidgetOptions& o  = settings.Widget(BarWidget::Skills);
        o.on              = true;
        o.skill           = skill;
        o.skillBarBottom  = barBottom;
        BarState state;
        JobSample jobs;
        jobs.mainJob   = 7;
        jobs.subJob    = 1;
        jobs.mainLevel = jobs.syncedMainLevel = 75;
        jobs.subLevel = jobs.syncedSubLevel = 37;
        state.job    = JobReport{jobs, std::nullopt};
        state.skills = SkillReading{};
        state.skills->combat[static_cast<size_t>(skill)] = 252;
        WidgetContent c = BarWidgetContent(PanelWidget{BarWidget::Skills}, state, settings);
        Steady(c, look);
        BarTextPlace place;
        place.title  = BarLinePlace{22, 6.0f, 1.0f, 11.0f};
        place.detail = BarLinePlace{18, 30.0f, 1.0f, 9.0f};
        Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
        bar->Show();
        Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Skills));
        widget->SetClass(kHiddenClass, false);
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList texts, segs, sizers, titles, details;
        widget->GetElementsByClassName(texts, "text");
        widget->GetElementsByClassName(segs, "segs");
        widget->GetElementsByClassName(sizers, "sizer");
        widget->GetElementsByClassName(titles, "title");
        widget->GetElementsByClassName(details, "detail");
        if (texts.size() != 1 || segs.size() != 1 || sizers.size() != 1 || titles.size() != 1 || details.size() != 1) return {};
        return SkillsLaid{texts[0], segs[0], sizers[0], barBottom ? details[0] : titles[0], barBottom ? titles[0] : details[0], c};
    }
    float WidthOf(Rml::Element* e) { return e->GetBox().GetSize(Rml::BoxArea::Border).x; }
}

// Enhancing Magic (34) at "~252.0 / 230" is wider than the EXP bar's default of 100 pixels; Axe (5) is not: PLD has no
// Axe, so it reads kNoSkillMark.
TEST(a_skills_widgets_bar_is_as_wide_as_its_text_line)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    for (const bool bottom : {false, true})
    {
        test::RmlSession rml;
        const SkillsLaid laid = SkillsLaidOut(rml, look, 34, bottom);
        CHECK(laid.segs != nullptr);
        if (laid.segs == nullptr) continue;
        CHECK(WidthOf(laid.sizer) > static_cast<float>(kDefaultExpBarWidth));
        CHECK(std::abs(WidthOf(laid.segs) - WidthOf(laid.sizer)) < 0.5f);
        CHECK(std::abs(WidthOf(laid.text) - WidthOf(laid.sizer)) < 0.5f);
        CHECK(std::abs(LeftOf(laid.segs) - LeftOf(laid.sizer)) < 0.5f);
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(a_short_text_line_leaves_the_bar_at_the_exp_bars_default_width)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    test::RmlSession rml;
    const SkillsLaid laid = SkillsLaidOut(rml, look, 5);
    CHECK(laid.segs != nullptr);
    if (laid.segs == nullptr) return;
    CHECK(WidthOf(laid.sizer) < static_cast<float>(kDefaultExpBarWidth));
    CHECK(std::abs(WidthOf(laid.segs) - static_cast<float>(kDefaultExpBarWidth)) < 0.5f);
    CHECK(std::abs(WidthOf(laid.text) - static_cast<float>(kDefaultExpBarWidth)) < 0.5f);
    // The room the panel keeps for the widget is the room it is drawn in.
    CHECK(laid.content.title.size() == 1);
    CHECK_EQ(MarkWidth(laid.content.title[0], look.TitleFace(laid.content), true), WidthOf(laid.segs));
    CHECK_EQ(rml.Said(), "");
}

// A created widget can put the bar beside the name on one line, where it cannot stretch to the line: it is drawn inline
// at the EXP bar's default width, the width the panel counts for it.
TEST(a_created_widgets_skill_bar_beside_the_name_is_inline_at_the_exp_bars_width)
{
    test::RmlSession rml;
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    settings.Widget(BarWidget::Skills).skill = 11; // Club
    const PanelWidget made                    = *CreateWidget(settings);
    settings.Widget(made).design              = DesignFrom(BarWidget::Custom, "skills.name1 skills.bar |");
    BarState state;
    JobSample jobs;
    jobs.mainJob   = 7;
    jobs.mainLevel = jobs.syncedMainLevel = 75;
    state.job    = JobReport{jobs, std::nullopt};
    state.skills = SkillReading{};
    state.skills->combat[11] = 252;
    WidgetContent c = BarWidgetContent(made, state, settings);
    Steady(c, look);
    BarTextPlace place;
    place.title  = BarLinePlace{22, 6.0f, 1.0f, 11.0f};
    place.detail = BarLinePlace{18, 30.0f, 1.0f, 9.0f};
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::Skills));
    widget->SetClass(kHiddenClass, false);
    widget->SetInnerRML(WidgetRml(c, look, {}));
    rml.context->Update();
    Rml::ElementList bars;
    widget->GetElementsByClassName(bars, "ibar");
    CHECK(bars.size() == 2); // the line's and its hidden copy's, which sizes it
    for (Rml::Element* drawn : bars)
    {
        CHECK(drawn->GetDisplay() == Rml::Style::Display::InlineBlock);
        CHECK_EQ(WidthOf(drawn), static_cast<float>(kDefaultExpBarWidth));
    }
    CHECK_EQ(rml.Said(), "");
}

// The bar takes no room of its line, so the line must keep its own height or the text line rises into it.
TEST(a_line_with_only_a_bar_keeps_a_lines_height)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    for (const bool bottom : {false, true})
    {
        test::RmlSession rml;
        const SkillsLaid laid = SkillsLaidOut(rml, look, 11, bottom);
        CHECK(laid.barLine != nullptr);
        if (laid.barLine == nullptr) continue;
        CHECK_EQ(laid.barLine->GetBox().GetSize(Rml::BoxArea::Border).y, bottom ? 18.0f : 22.0f);
        CHECK_EQ(laid.textLine->GetBox().GetSize(Rml::BoxArea::Border).y, bottom ? 22.0f : 18.0f);
        // Each line's top where its place puts it: the title 6 down, the detail 30, after the title's 6 and 22.
        Rml::Element* title = bottom ? laid.textLine : laid.barLine;
        Rml::Element* detail = bottom ? laid.barLine : laid.textLine;
        CHECK_EQ(detail->GetAbsoluteOffset(Rml::BoxArea::Border).y - title->GetAbsoluteOffset(Rml::BoxArea::Border).y, 24.0f);
        // The bar's middle on its line's capitals' middle, as an EXP bar's.
        const float middle = laid.segs->GetAbsoluteOffset(Rml::BoxArea::Border).y + laid.segs->GetBox().GetSize(Rml::BoxArea::Border).y / 2.0f;
        CHECK(std::abs(middle - laid.barLine->GetAbsoluteOffset(Rml::BoxArea::Border).y - (bottom ? 9.0f : 11.0f)) <= 0.5f);
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(a_widgets_icon_stands_on_the_middle_of_its_lone_lines_figures_as_a_clock_ticks)
{
    // The user's profile when they saw the clock's icon off its time: a 45 px panel in the game's window art, icons at
    // 65%, a 24-hour clock of one line.
    Settings settings;
    settings.barFontRatio = 1.2f;
    settings.barIconScale = 65;
    WidgetOptions& o      = settings.Widget(BarWidget::EarthTime);
    o.design              = DesignFrom(BarWidget::EarthTime, "time | -server -vana -date");
    o.clock24             = true;
    o.clockSeconds        = false;
    o.iconSide            = IconSide::Left;
    const BarPalette& p   = PaletteOf(BarTheme::Vanilla);
    const BarMetrics m    = MetricsFor(kBarHeight, p.shape, settings.barFontRatio, kDefaultPopupScale, settings.barIconScale);
    const char* font      = BarTitleFont(settings, p.shape);
    test::RmlSession rml;
    const test::GlyphInk glyphs(font);
    const TextRow lines = FitTextRow(m, [&](bool title, int pixels) {
        return glyphs.LineInk(title ? kTitleGlyphs : kDetailGlyphs, pixels);
    });
    const BarLook look{p, settings, m, PillRow(m), lines, font, false, BarTextFont(settings), std::nullopt};
    Rml::FontEngineInterface* engine = Rml::GetFontEngineInterface();
    const Rml::FontMetrics& metrics  = engine->GetFontMetrics(engine->GetFontFaceHandle(Rml::StringUtilities::ToLower(font),
        Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, lines.alone));
    // The lone line as the plugin places it: RmlUi's baseline on the one the ink was fitted with.
    const float rmlBaseline = (std::round(metrics.ascent + metrics.descent) - metrics.ascent - metrics.descent) / 2.0f + metrics.ascent;
    BarTextPlace place;
    place.alone = BarLinePlace{WholePixels(metrics.ascent + metrics.descent),
        std::round(lines.aloneY) + glyphs.LineInk(kTitleGlyphs, lines.alone).baseline - rmlBaseline, 0.0f};
    Rml::ElementDocument* bar = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
    bar->Show();
    Rml::Element* widget = bar->GetElementById(WidgetId(BarWidget::EarthTime));
    widget->SetClass(kHiddenClass, false);
    const auto top = [](Rml::Element* e) { return e->GetAbsoluteOffset(Rml::BoxArea::Border).y; };
    const float figures = glyphs.Above("0123456789", lines.alone); // the digits' ink over their baseline
    BarState state;
    for (const auto& [hour, minute] : {std::pair{21, 7}, std::pair{0, 0}, std::pair{13, 48}})
    {
        state.earthHour = hour, state.earthMinute = minute;
        WidgetContent c = BarWidgetContent(BarWidget::EarthTime, state, settings);
        Steady(c, look);
        widget->SetInnerRML(WidgetRml(c, look, {}));
        rml.context->Update();
        Rml::ElementList icons, digits;
        widget->GetElementsByClassName(icons, "icon");
        widget->GetElementsByClassName(digits, "fig");
        CHECK(icons.size() == 1 && digits.size() == 4);
        if (icons.empty() || digits.empty()) return;
        const float icon = top(icons.front()) + icons.front()->GetBox().GetSize(Rml::BoxArea::Border).y / 2.0f;
        for (Rml::Element* digit : digits)
        {
            const float baseline = top(digit) + (digit->GetLineHeight() - metrics.ascent - metrics.descent) / 2.0f + metrics.ascent;
            CHECK(std::fabs(baseline - figures / 2.0f - icon) <= 0.5f);
        }
    }
    CHECK_EQ(rml.Said(), "");
}

// Round 22: "the naming for the widget cuts off the bottom of that text". A text box clips to its inside, and the
// 0.2 em padding over a font's own line (Segoe UI's is 1.33 em) pushed its descenders past the bottom.
TEST(a_text_box_holds_its_fonts_descenders_in_every_bundled_window_font)
{
    for (const char* font : {kBarlowCondensed, kMarcellusSC, kCinzel, kCormorantSC, kAtkinsonHyperlegible, kAtkinsonHyperlegibleNext})
        for (const int pixels : {12, 16, 18, 24})
        {
            test::RmlSession rml;
            const MenuLook menu{MenuTheme::Phoenix, font, kMarcellusSC, pixels, 0, false, kPhoenixMenuColors, std::nullopt};
            Rml::ElementDocument* window = rml.context->LoadDocumentFromMemory(MenuDocument(menu), "window");
            window->SetProperty(Rml::PropertyId::FontSize, Rml::Property(static_cast<float>(pixels), Rml::Unit::PX));
            Rml::Element* box = window->AppendChild(window->CreateElement("input"));
            box->SetAttribute("type", "text");
            box->SetClass("text", true);
            box->SetAttribute("value", "Gjpqy");
            window->Show();
            rml.context->Update();
            const Rml::Box& b         = box->GetBox();
            const float inside        = b.GetSize(Rml::BoxArea::Padding).y;
            const float above         = b.GetEdge(Rml::BoxArea::Padding, Rml::BoxEdge::Top);
            const float line          = box->GetComputedValues().line_height().value;
            Rml::FontEngineInterface* engine = Rml::GetFontEngineInterface();
            const Rml::FontMetrics& m = engine->GetFontMetrics(engine->GetFontFaceHandle(Rml::StringUtilities::ToLower(font),
                Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, pixels));
            // The line's glyphs sit in its middle: the descenders end half the line and half the glyphs below its top.
            const float bottom = above + (line + m.ascent + m.descent) / 2.0f;
            if (bottom > inside + 0.5f)
                throw test::Failure{std::string(font) + " at " + std::to_string(pixels) + " px: its descenders end at " +
                                    std::to_string(bottom) + " px of a box " + std::to_string(inside) + " px inside"};
        }
}

// A pop-out whose cards scroll: each card's piece is drawn where the layout put it in the popup, and cut to the view
// under the title, which itself is not.
TEST(a_scrolling_pop_outs_cards_are_drawn_in_place_and_cut_to_its_view)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    PopupFaces faces;
    for (PopupFace& face : faces)
        face = PopupFace{look.detailFont, 14, 16, 0.0f, 9.0f};
    PopupLayout layout;
    layout.width = 200.0f, layout.height = 120.0f;
    PopupPiece chip{PopupPiece::Kind::PinChip, 170.0f, 10.0f, 20.0f, 20.0f, {}};
    PopupPiece card{PopupPiece::Kind::Card, 10.0f, 30.0f, 180.0f, 80.0f, {}};
    card.line = 1;
    // A time, each digit in a cell of its own: on one line, as anywhere in a popup that does not scroll.
    PopupPiece time{PopupPiece::Kind::Text, 20.0f, 60.0f, 60.0f, 16.0f, {}};
    time.span = Text("1:35:59"), time.font = PopupFont::Text, time.line = 1;
    layout.pieces = {chip, card, time};
    layout.view   = BarRect{0.0f, 48.0f, 200.0f, 62.0f};
    test::RmlSession rml;
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
    popups->Show();
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetProperty("left", "100px");
    popup->SetProperty("top", "60px");
    popup->SetInnerRML(PopupRml(layout, look, faces));
    rml.context->Update();
    Rml::ElementList tabs, cards;
    popup->GetElementsByClassName(tabs, "tab");
    popup->GetElementsByClassName(cards, "card");
    CHECK(tabs.size() == 1 && cards.size() == 1);
    if (tabs.size() != 1 || cards.size() != 1) return;
    const Rml::Vector2f at = cards[0]->GetAbsoluteOffset(Rml::BoxArea::Border);
    CHECK(at.x == 110.0f && at.y == 90.0f);
    Rml::Rectanglei region;
    CHECK(Rml::ElementUtilities::GetClippingRegion(cards[0], region));
    CHECK(region.Left() == 100 && region.Top() == 108 && region.Width() == 200 && region.Height() == 62);
    CHECK(!Rml::ElementUtilities::GetClippingRegion(tabs[0], region));
    Rml::ElementList figures;
    popup->GetElementsByClassName(figures, "fig");
    CHECK(figures.size() == 5);
    for (Rml::Element* figure : figures)
        CHECK(figure->GetAbsoluteOffset(Rml::BoxArea::Border).y == figures[0]->GetAbsoluteOffset(Rml::BoxArea::Border).y);
    CHECK_EQ(rml.Said(), "");
}

TEST(the_exp_plots_dots_and_turned_lines_are_drawn_inside_their_card)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    PopupFaces faces;
    for (PopupFace& face : faces)
        face = PopupFace{look.detailFont, 14, 16, 0.0f, 9.0f};
    const auto measure = [](const Span& s, PopupFont) {
        return TextSize{7.0f * static_cast<float>(s.text.size()), 16.0f, 4.0f, 15.0f};
    };
    // A steep climb, a flat stretch and a last gain at the very end, from the first gain at the card's left.
    JobSample sample;
    sample.mainJob = 1, sample.mainLevel = 30, sample.exp = 12345, sample.expNeeded = 20000;
    const JobReport job{sample, 1840.4, std::nullopt,
        {PlotPoint{0.0f, 0.1f}, PlotPoint{0.05f, 0.8f}, PlotPoint{0.6f, 0.82f}, PlotPoint{1.0f, 1.0f}}};
    const PopupLayout layout = LayoutPopup(JobPopup(job), look.metrics, false, measure);
    test::RmlSession rml;
    Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
    popups->Show();
    Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    popup->SetInnerRML(PopupRml(layout, look, faces));
    // RmlUi works out a transform as it draws.
    rml.context->Update();
    rml.context->Render();
    Rml::ElementList cards, dots, segments;
    popup->GetElementsByClassName(cards, "card");
    popup->GetElementsByClassName(dots, kPlotDotClass);
    popup->GetElementsByClassName(segments, kPlotLineClass);
    CHECK(cards.size() == 2 && dots.size() == 4 && segments.size() == 3);
    if (cards.size() != 2) return;
    const Rml::Vector2f at = cards[1]->GetAbsoluteOffset(Rml::BoxArea::Border), size = cards[1]->GetBox().GetSize(Rml::BoxArea::Border);
    const auto inside = [&](Rml::Vector2f p) {
        return p.x >= at.x - 0.01f && p.x <= at.x + size.x + 0.01f && p.y >= at.y - 0.01f && p.y <= at.y + size.y + 0.01f;
    };
    for (Rml::Element* dot : dots)
    {
        const Rml::Vector2f from = dot->GetAbsoluteOffset(Rml::BoxArea::Border), across = dot->GetBox().GetSize(Rml::BoxArea::Border);
        CHECK(across.x > 0.0f && inside(from) && inside(from + across));
    }
    for (Rml::Element* segment : segments)
    {
        // Turned about its middle: the turn is read back from where a point a pixel right of the middle on the screen
        // falls in the box, and each corner turned by it.
        const Rml::Vector2f from = segment->GetAbsoluteOffset(Rml::BoxArea::Border), across = segment->GetBox().GetSize(Rml::BoxArea::Border);
        const Rml::Vector2f middle = from + across * 0.5f;
        Rml::Vector2f probe = middle + Rml::Vector2f{1.0f, 0.0f};
        CHECK(segment->Project(probe));
        const float cosine = probe.x - middle.x, sine = middle.y - probe.y;
        CHECK(std::fabs(cosine * cosine + sine * sine - 1.0f) < 0.01f && std::fabs(sine) > 0.01f);
        for (const float sx : {-0.5f, 0.5f})
            for (const float sy : {-0.5f, 0.5f})
            {
                const float dx = across.x * sx, dy = across.y * sy;
                CHECK(inside(middle + Rml::Vector2f{dx * cosine - dy * sine, dx * sine + dy * cosine}));
            }
    }
    CHECK_EQ(rml.Said(), "");
}

namespace
{
    // Whether RmlUi hands the renderer a mask of its box's round corners to cut what an element draws to.
    bool ClippedToCorners(Rml::Element* e)
    {
        Rml::Rectanglei region;
        Rml::ClipMaskGeometryList masks;
        Rml::ElementUtilities::GetClippingRegion(e, region, &masks);
        return !masks.empty();
    }

    // An element's art child, filling the inside of its border.
    Rml::Element* ArtOf(Rml::Element* box)
    {
        Rml::Element* art = box->GetNumChildren() > 0 ? box->GetChild(0) : nullptr;
        if (art == nullptr || !art->IsClassSet(kArtClass)) return nullptr;
        const Rml::Vector2f inside = box->GetBox().GetSize(Rml::BoxArea::Padding), size = art->GetBox().GetSize(Rml::BoxArea::Border);
        return std::abs(inside.x - size.x) < 0.5f && std::abs(inside.y - size.y) < 0.5f ? art : nullptr;
    }
}

// Round 23: "Pop-out Rounding setting does not affect pop-outs when using the Vanilla Window background style."
TEST(the_top_panel_a_pop_out_and_the_help_bar_clip_their_art_to_their_own_rounding)
{
    const BarTextPlace place{BarLinePlace{16, 9.0f, 2.0f}, BarLinePlace{17, 8.0f, 1.0f}, BarLinePlace{16, 14.0f, 2.0f},
        BarLinePlace{17, 13.0f, 1.0f}, BarLinePlace{14, 23.0f, 3.0f}, {}, {}};
    const PopupFaces faces = {PopupFace{"Barlow Condensed", 18, 22}, PopupFace{"Barlow Condensed", 14, 17},
        PopupFace{"Barlow Condensed", 16, 19}, PopupFace{"Barlow Condensed", 16, 19}};
    BarPalette window = Settings{}.customPalette;
    window.shape      = BarShape::Window;
    for (const std::optional<SkinFrame> skin : {std::optional<SkinFrame>(), std::optional(SkinFrame{0, 1.0f, 0.5f, 1.0f, 0xFF808080u})})
        for (const int rounding : {0, 12})
        {
            Settings settings;
            settings.barRounding     = rounding;
            settings.popupRounding   = rounding;
            settings.helpBarRounding = rounding;
            BarLook look = LookOf(skin ? window : PaletteOf(BarTheme::UmbraDark), settings);
            look.skin    = skin;
            test::RmlSession rml;
            Rml::ElementDocument* bar    = rml.context->LoadDocumentFromMemory(BarDocument(look, place), "bar");
            Rml::ElementDocument* popups = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), "popups");
            bar->Show();
            popups->Show();
            HelpBarParts help;
            help.row = HelpBarRow{BarRect{8.0f, 54.0f, 400.0f, 24.0f}, 23.0f, 120.0f, 180.0f};
            bar->GetElementById(kHelpId)->SetInnerRML(HelpBarRml(help, look, place));
            Rml::Element* popup = popups->AppendChild(popups->CreateElement("div"));
            popup->SetClass(kPopupClass, true);
            PopupLayout layout;
            layout.width  = 200.0f;
            layout.height = 100.0f;
            popup->SetInnerRML(PopupRml(layout, look, faces));
            rml.context->Update();
            // The strip's picture is in its art whatever the theme; the pop-out's and help bar's only in the game's.
            Rml::Element* strip = ArtOf(bar->GetElementById(kStripId));
            CHECK(strip != nullptr && ClippedToCorners(strip) == (rounding > 0));
            Rml::ElementList boxes;
            bar->GetElementsByClassName(boxes, "help-box");
            for (Rml::Element* box : {popups->GetElementById("panel"), boxes.empty() ? nullptr : boxes.front()})
            {
                CHECK(box != nullptr);
                if (box == nullptr) continue;
                CHECK_EQ(box->GetComputedValues().border_top_left_radius(), static_cast<float>(rounding));
                if (!skin) continue;
                Rml::Element* art = ArtOf(box);
                CHECK(art != nullptr && ClippedToCorners(art) == (rounding > 0));
            }
            CHECK_EQ(rml.Said(), "");
        }
}

TEST(a_control_is_never_rounded_past_half_its_height_so_a_pill_draws_whole)
{
    // Corners larger than half the height are scaled down to meet, and a gradient fill shows a line where they do.
    test::RmlSession rml;
    MenuLook menu{MenuTheme::Phoenix, kBarlowCondensed, kMarcellusSC, 16, 0, false, kPhoenixMenuColors, std::nullopt};
    menu.rounding        = 12;
    menu.sectionRounding = kMaxRounding;
    menu.contentRounding = kMaxRounding;
    Rml::ElementDocument* window = rml.context->LoadDocumentFromMemory(MenuDocument(menu), "menu");
    window->SetProperty(Rml::PropertyId::FontSize, Rml::Property(static_cast<float>(menu.fontPixels), Rml::Unit::PX));
    Rml::Element* page = window->GetElementById(kMenuPageId);
    page->SetInnerRML("<div class=\"btn\" id=\"button\">Go</div><div class=\"nav\" id=\"nav\">Page</div>"
                      "<input type=\"range\" id=\"slider\" min=\"0\" max=\"10\" value=\"5\"/>"
                      "<div class=\"" + std::string(kMenuFindClass) + "\"><input type=\"text\" id=\"find\"/></div>"
                      "<div class=\"linebox\"><div class=\"btn accent chip in\" id=\"chip\">Name</div></div>");
    window->Show();
    rml.context->Update();
    const auto pill = [](Rml::Element* e) {
        const float height = e->GetBox().GetSize(Rml::BoxArea::Border).y;
        return height > 0.0f && e->GetComputedValues().border_top_left_radius() <= height / 2.0f + 0.01f;
    };
    for (const char* id : {"button", "nav", "find", "chip"})
        CHECK(pill(window->GetElementById(id)));
    Rml::Element* slider = window->GetElementById("slider");
    Rml::Element* track  = nullptr;
    for (int i = 0; i < slider->GetNumChildren(true); ++i)
        if (slider->GetChild(i)->GetTagName() == "slidertrack") track = slider->GetChild(i);
    CHECK(track && track->GetNumChildren(true) == 1 && track->GetChild(0)->GetTagName() == "sliderprogress");
    CHECK(pill(track) && pill(track->GetChild(0)));
}

TEST(the_settings_windows_corners_are_window_rounding_its_sections_section_rounding_and_its_controls_content_rounding)
{
    const GameSkinLook art{SkinFrame{0, 1.0f, 0.5f, 1.0f, 0xFF808080u}, PaletteOf(BarTheme::UmbraDark), kPhoenixMenuColors};
    for (const bool skinned : {false, true})
    {
        test::RmlSession rml;
        MenuLook menu{skinned ? MenuTheme::GameWindow : MenuTheme::Phoenix, kBarlowCondensed, kMarcellusSC, 16, 0, false,
            kPhoenixMenuColors, skinned ? std::optional(art.frame) : std::nullopt};
        menu.rounding        = 12;
        menu.sectionRounding = 6;
        menu.contentRounding = 3;
        Rml::ElementDocument* window = rml.context->LoadDocumentFromMemory(MenuDocument(menu), "menu");
        Rml::Element* page = window->GetElementById(kMenuPageId);
        const auto add = [&](const char* classes) {
            Rml::Element* e = page->AppendChild(window->CreateElement("div"));
            e->SetClassNames(classes);
            return e;
        };
        Rml::Element *card = add(kMenuCardClass), *toggle = add("check"), *button = add("btn"), *swatch = add("swatch");
        add("")->SetInnerRML("<input type=\"text\" id=\"note\"/>");
        add(kMenuFindClass)->SetInnerRML("<input type=\"text\" id=\"find\"/>");
        window->Show();
        rml.context->Update();
        const auto corner = [](Rml::Element* e) { return e->GetComputedValues().border_top_left_radius(); };
        CHECK_EQ(corner(window), 12.0f);
        CHECK_EQ(corner(card), 6.0f);
        CHECK(corner(toggle) == 3.0f && corner(button) == 3.0f && corner(swatch) == 3.0f);
        // A search box is a section; any other text box a control.
        CHECK(corner(window->GetElementById("find")) == 6.0f && corner(window->GetElementById("note")) == 3.0f);
        Rml::Element* close = window->GetElementById(kMenuCloseId); // a circle
        CHECK(std::abs(corner(close) - close->GetBox().GetSize(Rml::BoxArea::Border).x / 2.0f) <= 1.0f);
        // The game's art draws the dropdown's list and the tip, and cannot round them.
        const float lists = skinned ? 0.0f : 6.0f;
        CHECK(corner(window->GetElementById(kMenuPopupId)) == lists && corner(window->GetElementById(kMenuTipId)) == lists);
        if (skinned)
        {
            Rml::Element* drawn = ArtOf(window->GetElementById(kMenuArtId));
            CHECK(drawn != nullptr && ClippedToCorners(drawn));
        }
        CHECK_EQ(rml.Said(), "");
    }
}

TEST(a_pop_outs_text_box_keeps_the_keyboard_and_its_text_while_the_pop_out_is_written_again)
{
    Settings settings;
    const BarLook look = LookOf(PaletteOf(BarTheme::UmbraDark), settings);
    const PopupFaces faces = {PopupFace{"Barlow Condensed", 24, 29}, PopupFace{"Barlow Condensed", 18, 22},
        PopupFace{"Barlow Condensed", 15, 18}, PopupFace{"Barlow Condensed", 15, 18}};
    test::RmlSession rml;
    Rml::ElementDocument* document = rml.context->LoadDocumentFromMemory(PopupDocument(look, faces), kPopupDocumentName);
    document->Show();
    Rml::Element* popup = document->AppendChild(document->CreateElement("div"));
    popup->SetClass(kPopupClass, true);
    const PopupInput box{"Fishing/Find", "Search fish", 20.0f, 40.0f, 200.0f, 14.0f, 1};
    SetPopupRml(popup, "<div class=\"p f1\">Find a Fish</div>");
    CHECK_EQ(ShowPopupBox(popup, box, faces[static_cast<size_t>(PopupFont::Text)]), "");
    rml.context->Update();
    Rml::Element* typing = rml.context->GetElementAtPoint(Rml::Vector2f{30.0f, 45.0f});
    CHECK(typing != nullptr && typing->GetAttribute<Rml::String>("placeholder", "") == "Search fish");
    CHECK(typing->Focus());
    rml.context->ProcessTextInput("carp");
    rml.context->Update();
    CHECK_EQ(ShowPopupBox(popup, box, faces[static_cast<size_t>(PopupFont::Text)]), "carp");
    // What it found is written in: the box still has the keyboard and its text.
    SetPopupRml(popup, "<div class=\"p f1\">Moat Carp</div>");
    rml.context->Update();
    CHECK(rml.context->GetFocusElement() == typing);
    rml.context->ProcessTextInput(" x");
    CHECK_EQ(ShowPopupBox(popup, box, faces[static_cast<size_t>(PopupFont::Text)]), "carp x");
    // The pop-out closed: the box hides, empty.
    CHECK_EQ(ShowPopupBox(popup, std::nullopt, {}), "");
    rml.context->Update();
    CHECK(!typing->IsVisible(true) && rmlui_dynamic_cast<Rml::ElementFormControlInput*>(typing)->GetValue().empty());
    CHECK_EQ(rml.Said(), "");
}
