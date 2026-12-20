#include "bar_look.h"
#include "bar_placement.h"
#include "test.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

using namespace headsup;

namespace
{
    bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }

    BarLook LookOf(const BarPalette& p, const Settings& settings, TextRow lines = {}, int height = 45,
        float popupScale = kDefaultPopupScale)
    {
        const BarMetrics m = MetricsFor(height, p.shape, kDefaultFontRatio, popupScale);
        return BarLook{p, settings, m, PillRow(m), lines, BarTitleFont(settings, p.shape), p.shape == BarShape::Ornate,
            BarTextFont(settings), std::nullopt};
    }

    BarLook LookOf(BarTheme theme, const Settings& settings, TextRow lines = {}, int height = 45,
        float popupScale = kDefaultPopupScale)
    {
        return LookOf(PaletteOf(theme), settings, lines, height, popupScale);
    }

    bool Family(const TextFace& face, const char* family) { return std::string(face.family) == family; }

    // A widget with both its lines: its title is in the two-line size.
    WidgetContent TwoLines()
    {
        WidgetContent content;
        content.title    = {Span{"Bags"}};
        content.subtitle = {Span{"27/30"}};
        return content;
    }
}

TEST(the_custom_theme_takes_the_settings_palette_and_starts_as_phoenix_gold)
{
    Settings s;
    CHECK(PaletteFor(s, nullptr) == PaletteOf(BarTheme::PhoenixGold) && s.customPalette == PaletteOf(BarTheme::PhoenixGold));
    s.customPalette.accent = 0xFF00FF00;
    CHECK(PaletteFor(s, nullptr) == PaletteOf(BarTheme::PhoenixGold)); // kept for when Custom is picked
    s.barTheme = BarTheme::Custom;
    CHECK(PaletteFor(s, nullptr).accent == 0xFF00FF00u && PaletteFor(s, nullptr).stripTop == PaletteOf(BarTheme::PhoenixGold).stripTop);
    s.barTheme = BarTheme::UmbraDark;
    CHECK(PaletteFor(s, nullptr) == PaletteOf(BarTheme::UmbraDark));
}

TEST(each_tone_takes_its_color_on_the_bar_and_in_a_popup)
{
    // Spec, Palettes: the bar's title and subtitle text, the popups' text, headings and tag text by theme; values take
    // the badge colors from settings, and neutral ones #8d8d8d.
    Settings settings;
    settings.weakBadgeColor   = ColorFromRgb(0x112233);
    settings.resistBadgeColor = ColorFromRgb(0x445566);
    settings.immuneBadgeColor = ColorFromRgb(0x778899);
    for (int theme = 0; theme < kFixedThemeCount; ++theme)
    {
        const BarLook look  = LookOf(static_cast<BarTheme>(theme), settings);
        const BarPalette& p = look.palette;
        auto bar   = [&](Tone tone) { return look.BarColor(Span{"x", tone, 0xFF010203}); };
        auto popup = [&](Tone tone) { return look.PopupColor(Span{"x", tone, 0xFF010203}); };
        CHECK(bar(Tone::Normal) == p.title && popup(Tone::Normal) == p.text);
        CHECK(bar(Tone::Dim) == p.subtitle && popup(Tone::Dim) == p.subtitle);
        CHECK(popup(Tone::Heading) == p.heading && popup(Tone::Tag) == p.tagText);
        CHECK_EQ(popup(Tone::Neutral), 0xFF8D8D8Du);
        CHECK(popup(Tone::Weak) == 0xFF112233u && popup(Tone::Resist) == 0xFF445566u &&
              popup(Tone::Immune) == 0xFF778899u);
        CHECK(bar(Tone::Own) == 0xFF010203u && popup(Tone::Own) == 0xFF010203u);
    }
}

TEST(ornate_popups_head_their_sections_in_the_title_font_and_pills_popups_in_the_detail_font)
{
    // Spec, Shapes: ornate titles and headings in Marcellus SC, the rest in Barlow Condensed; pills all in Barlow.
    Settings settings;
    const BarLook ornate = LookOf(BarTheme::PhoenixGold, settings, TextRow{14, 11, true});
    const BarLook pills  = LookOf(BarTheme::UmbraDark, settings, TextRow{13, 11, true});
    CHECK(Family(ornate.FaceOf(PopupFont::Title), "Marcellus SC") &&
          Family(ornate.FaceOf(PopupFont::Heading), "Marcellus SC") &&
          Family(ornate.FaceOf(PopupFont::Text), "Barlow Condensed"));
    for (const PopupFont font : {PopupFont::Title, PopupFont::Text, PopupFont::Heading})
        CHECK(Family(pills.FaceOf(font), "Barlow Condensed"));
    // A pop-out's text 14 px, its card headings 16 px and its title 18 px at a Pop-out Scale of 1.
    CHECK(Near(ornate.FaceOf(PopupFont::Text).size, 14.0f) && Near(ornate.FaceOf(PopupFont::Heading).size, 16.0f) &&
          Near(ornate.FaceOf(PopupFont::Title).size, 18.0f));
    // A widget's title in the shape's title font, its detail line in Barlow, at the sizes their row fitted.
    CHECK(Family(ornate.TitleFace(TwoLines()), "Marcellus SC") && ornate.TitleFace(TwoLines()).size == 14.0f);
    CHECK(Family(pills.TitleFace(TwoLines()), "Barlow Condensed") && pills.TitleFace(TwoLines()).size == 13.0f);
    CHECK(Family(ornate.DetailFace(), "Barlow Condensed") && ornate.DetailFace().size == 11.0f);
}

TEST(the_pinned_mark_takes_the_headings_family_and_size)
{
    Settings settings;
    const BarLook pills = LookOf(BarTheme::UmbraDark, settings, {}, 45, 1.5f), ornate = LookOf(BarTheme::PhoenixGold, settings);
    for (const BarLook* look : {&pills, &ornate})
        CHECK(look->FaceOf(PopupFont::Pin).family == look->FaceOf(PopupFont::Heading).family &&
              look->FaceOf(PopupFont::Pin).size == look->FaceOf(PopupFont::Heading).size);
}

TEST(a_widgets_text_starts_after_its_icons_and_coin_each_with_a_gap)
{
    Settings settings;
    const BarLook look = LookOf(BarTheme::PhoenixGold, settings);
    WidgetContent weather;
    weather.icons = {Icon::Lightning, Icon::Lightning};
    CHECK(Near(look.Leading(weather), 2.0f * (0.85f * 34.0f + 7.65f))); // icons 85% of the pill's 34 px inside, gaps 0.17 H
    // An empty widget keeps one icon's room, as the Settings widget's cog alone, so it still draws a box.
    CHECK(Near(look.Leading(WidgetContent{}), 0.85f * 34.0f));
    // Gil's picture has an icon's room, as every icon.
    WidgetContent gil;
    gil.icons = {Icon::Gil};
    CHECK(Near(look.Leading(gil), 0.85f * 34.0f + 7.65f));
    // A zone's crest has an icon's room (its adjustment draws it smaller inside it).
    WidgetContent zone;
    zone.picture = GamePicture::BastokCrest;
    CHECK(Near(look.Leading(zone), 0.85f * 34.0f + 7.65f));
}

TEST(the_ornate_target_is_framed_and_a_lit_widget_tinted)
{
    Settings settings;
    const BarLook look  = LookOf(BarTheme::PhoenixGold, settings);
    const BarPalette& p = look.palette;
    CHECK(!look.BoxOf(BarWidget::Weather, false, false).has_value());
    const std::optional<BoxStyle> tint = look.BoxOf(BarWidget::Weather, true, false);
    CHECK(tint.has_value() && tint->top == p.highlight && tint->bottom == p.highlight && tint->border == 0u);
    const std::optional<BoxStyle> frame = look.BoxOf(BarWidget::Target, false, false);
    CHECK(frame.has_value() && frame->top == p.highlight && frame->border == p.accent);
    // The frame always has the hover tint, so hovering the target doubles it: 0x1A, 10%, to 0x34.
    const std::optional<BoxStyle> hovered = look.BoxOf(BarWidget::Target, true, false);
    CHECK(hovered.has_value() && hovered->border == p.accent);
    CHECK(hovered->top == 0x34C9A24Au && hovered->bottom == 0x34C9A24Au);
}

// Round 22: with Show Widget Background off the Zone and Clock were flat and every other widget still framed.
TEST(pills_frame_every_widget_while_unlit_only_with_show_widget_background)
{
    Settings settings;
    const BarLook look  = LookOf(BarTheme::UmbraDark, settings);
    const BarPalette& p = look.palette;
    for (const BarWidget widget : {BarWidget::Zone, BarWidget::EarthTime, BarWidget::Bags, BarWidget::Job, BarWidget::Target})
    {
        CHECK(!look.BoxOf(widget, false, false).has_value());
        const std::optional<BoxStyle> lit = look.BoxOf(widget, true, false);
        CHECK(lit.has_value() && lit->top == p.highlight && lit->border == p.accent);
    }
    for (const BarWidget widget : {BarWidget::Zone, BarWidget::EarthTime, BarWidget::Bags})
    {
        const std::optional<BoxStyle> box = look.BoxOf(widget, false, true);
        CHECK(box.has_value() && box->top == p.pill && box->border == p.pillBorder);
        CHECK(Near(box->radius, static_cast<float>(kDefaultWidgetRounding)));
    }
    const std::optional<BoxStyle> target = look.BoxOf(BarWidget::Target, false, true);
    CHECK(target.has_value() && target->top == p.pill && target->border == p.accent);
}

TEST(a_widgets_own_sizes_and_fonts_take_the_place_of_the_top_panels_where_it_set_them)
{
    Settings s;
    s.barIconScale = 80;
    s.barTitleFont = "Georgia";
    s.barLineSeparation = 0.7f;
    WidgetOptions own;
    const BarMetrics panel = MetricsOf(s, BarShape::Pills, BarWidget::Zone, own);
    CHECK(panel == MetricsFor(s.barHeight, BarShape::Pills, s.barFontRatio, s.popupTextScale, s.barIconScale,
                       s.popupWidthScale, s.popupHeightScale, s.barLineSeparation));
    CHECK(Near(panel.lineSeparation, 0.7f));
    CHECK(std::string(WidgetTitleFont(s, BarShape::Pills, own)) == "Georgia");
    CHECK(WidgetTextFont(s, own) == BarTextFont(s));
    own.fontRatio      = 2.0f;
    own.iconScale      = 40;
    own.popupTextScale = 1.5f;
    own.lineSeparation = 1.6f;
    own.titleFont      = "Verdana";
    own.textFont       = "Arial";
    const BarMetrics m = MetricsOf(s, BarShape::Pills, BarWidget::Zone, own);
    CHECK(Near(m.title, panel.title) && Near(m.subtitle, m.title / 2.0f) && Near(m.icon, panel.icon / 2.0f));
    CHECK(Near(m.popupText, 1.5f * kPopupTextPixels) && Near(m.popupWidth, panel.popupWidth) && Near(m.lineSeparation, 1.6f));
    CHECK(std::string(WidgetTitleFont(s, BarShape::Pills, own)) == "Verdana");
    CHECK(std::string(WidgetTextFont(s, own)) == "Arial");
    CHECK(WidgetTextFont(s, own) == WidgetTextFont(s, own)); // one pointer per name, as the panel's
}

TEST(uniform_font_size_puts_both_lines_at_one_size_whatever_the_ratio)
{
    Settings s;
    s.barFontRatio = 1.6f;
    WidgetOptions own;
    own.fontRatio = 0.5f;
    const BarMetrics apart = MetricsOf(s, BarShape::Pills, BarWidget::Zone, own);
    CHECK(Near(apart.subtitle, apart.title * 2.0f));
    own.uniformFont = true;
    const BarMetrics uniform = MetricsOf(s, BarShape::Pills, BarWidget::Zone, own);
    CHECK(Near(uniform.subtitle, uniform.title) && Near(uniform.title, apart.title));
}

TEST(a_widgets_font_size_sets_its_main_line_and_the_ratio_sizes_its_second_against_it)
{
    Settings s;
    s.barHeight    = 40;
    s.barFontRatio = 1.6f;
    WidgetOptions own;
    // Unchanged is the size the panel's height gives: 40% of 40 px.
    CHECK(Near(MetricsOf(s, BarShape::Pills, BarWidget::Zone, own).title, 16.0f));
    own.fontSize = 12;
    const BarMetrics sized = MetricsOf(s, BarShape::Pills, BarWidget::Zone, own);
    CHECK(Near(sized.title, 12.0f) && Near(sized.subtitle, 12.0f / 1.6f));
    own.fontRatio = 0.5f;
    CHECK(Near(MetricsOf(s, BarShape::Pills, BarWidget::Zone, own).subtitle, 24.0f));
    own.uniformFont = true;
    const BarMetrics uniform = MetricsOf(s, BarShape::Pills, BarWidget::Zone, own);
    CHECK(Near(uniform.title, 12.0f) && Near(uniform.subtitle, 12.0f));
}

TEST(home_point_and_status_timers_set_their_lines_closer_and_the_timers_draw_their_icons_larger)
{
    Settings s;
    s.barLineSeparation = 1.5f;
    s.barIconScale      = 60;
    const WidgetOptions own;
    const BarMetrics zone = MetricsOf(s, BarShape::Pills, BarWidget::Zone, own);
    CHECK(Near(zone.lineSeparation, 1.5f) && Near(zone.iconShare, 0.6f));
    const BarMetrics home = MetricsOf(s, BarShape::Pills, BarWidget::HomePoint, own);
    CHECK(Near(home.lineSeparation, 1.2f) && Near(home.iconShare, 0.6f));
    const BarMetrics timers = MetricsOf(s, BarShape::Pills, BarWidget::StatusTimers, own);
    CHECK(Near(timers.lineSeparation, 1.2f) && Near(timers.iconShare, 0.87f) && Near(timers.icon, zone.icon * 1.45f));
    // On a widget's own value too.
    WidgetOptions closer;
    closer.lineSeparation = 2.0f;
    closer.iconScale      = 100;
    const BarMetrics mine = MetricsOf(s, BarShape::Pills, BarWidget::StatusTimers, closer);
    CHECK(Near(mine.lineSeparation, 1.6f) && Near(mine.iconShare, 1.45f));
}

TEST(a_widget_of_figures_draws_its_title_in_the_detail_font_in_every_theme)
{
    // Marcellus SC's 0 reads as an O and its small caps turn "2d 8h" into capitals: figures take Barlow Condensed at
    // the title's size, and a title of words keeps the shape's title font.
    Settings settings;
    WidgetContent figures, words;
    figures.figures = true;
    for (int theme = 0; theme < kFixedThemeCount; ++theme)
    {
        const BarLook look = LookOf(static_cast<BarTheme>(theme), settings, TextRow{.title = 14, .detail = 11, .alone = 17});
        CHECK(Family(look.TitleFace(figures), "Barlow Condensed") && look.TitleFace(figures).size == 17.0f);
        // Alone, a title takes the size of a line alone; over a second line, the two-line size.
        CHECK(Family(look.TitleFace(words), look.TitleFace(TwoLines()).family) && look.TitleFace(words).size == 17.0f);
        CHECK_EQ(look.TitleFace(TwoLines()).size, 14.0f);
    }
    CHECK(Family(LookOf(BarTheme::PhoenixGold, settings).TitleFace(words), "Marcellus SC"));
}

TEST(the_bar_takes_the_players_fonts_or_its_themes)
{
    Settings settings;
    CHECK(std::string(BarTitleFont(settings, BarShape::Ornate)) == TitleFont(BarShape::Ornate));
    CHECK(std::string(BarTextFont(settings)) == kDetailFont);
    settings.barTitleFont = "Cinzel";
    settings.barTextFont  = "Verdana";
    const char* title     = BarTitleFont(settings, BarShape::Ornate);
    CHECK(std::string(title) == "Cinzel" && std::string(BarTextFont(settings)) == "Verdana");
    settings.barTitleFont = "Georgia";
    BarTitleFont(settings, BarShape::Ornate);
    CHECK(std::string(title) == "Cinzel"); // an earlier name stays where caches keep it
    const BarLook look = LookOf(BarTheme::PhoenixGold, settings);
    CHECK(std::string(look.DetailFace().family) == "Verdana" && std::string(look.TitleFace(TwoLines()).family) == "Georgia");
}

TEST(the_games_art_is_in_use_for_vanilla_or_a_custom_theme_with_its_background)
{
    Settings s;
    CHECK(!UsesGameArt(s));
    s.barTheme = BarTheme::Vanilla;
    CHECK(UsesGameArt(s));
    s.barTheme = BarTheme::Custom;
    CHECK(!UsesGameArt(s));
    s.customPalette.shape = BarShape::Window; // the shape alone is not the art
    CHECK(!UsesGameArt(s));
    s.customPalette.background = BarBackground::Window;
    CHECK(UsesGameArt(s));
    s.barTheme = BarTheme::Aurora;
    CHECK(!UsesGameArt(s));
}

TEST(vanilla_without_the_games_art_is_phoenix_golds_colors_and_with_it_the_arts)
{
    Settings s;
    s.barTheme = BarTheme::Vanilla;
    CHECK(PaletteFor(s, nullptr) == PaletteOf(BarTheme::Vanilla));
    CHECK_EQ(PaletteFor(s, nullptr).accent, PaletteOf(BarTheme::PhoenixGold).accent);
    const GameSkinLook skin{SkinFrame{2, 1.0f, 0.5f, 1.0f}, PaletteOf(BarTheme::UmbraDark), kAuroraMenuColors};
    CHECK(PaletteFor(s, &skin) == PaletteOf(BarTheme::UmbraDark));
}

namespace
{
    double Linear(uint32_t argb, int shift)
    {
        const double c = static_cast<double>(argb >> shift & 0xFF) / 255.0;
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    }
    // WCAG's contrast ratio of two opaque colors.
    double Contrast(uint32_t a, uint32_t b)
    {
        const auto luminance = [](uint32_t c) { return 0.2126 * Linear(c, 16) + 0.7152 * Linear(c, 8) + 0.0722 * Linear(c, 0); };
        const double la = luminance(a), lb = luminance(b);
        return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
    }
    int Brightness(uint32_t argb) { return static_cast<int>((argb >> 16 & 0xFF) + (argb >> 8 & 0xFF) + (argb & 0xFF)); }
}

TEST(a_copy_of_a_built_in_theme_looks_as_it_does_until_a_change_and_then_changes_only_that)
{
    for (const BarTheme theme : {BarTheme::PhoenixGold, BarTheme::UmbraDark, BarTheme::PhoenixRed, BarTheme::Aurora})
    {
        Settings built;
        built.barTheme = theme;
        Settings copy;
        copy.barTheme             = BarTheme::Custom;
        copy.customPalette        = PaletteOf(theme);
        copy.customPalette.parent = theme;
        CHECK(MenuThemeFor(copy, nullptr) == MenuThemeFor(built, nullptr));
        CHECK(MenuColorsFor(copy, nullptr) == MenuColorsFor(built, nullptr));
        CHECK(PaletteFor(copy, nullptr) == PaletteFor(built, nullptr));
        // A new accent changes the window's accent, and its background stays the theme's.
        copy.customPalette.accent = 0xFF12AB34;
        const MenuColors was = MenuColorsFor(built, nullptr), now = MenuColorsFor(copy, nullptr);
        CHECK(now.accent == 0xFF12AB34u && now.background == was.background && now.card == was.card && now.text == was.text);
    }
}

TEST(the_settings_window_takes_the_top_panels_theme)
{
    Settings s;
    // Phoenix Gold, the default, gives a window lit in its gold.
    CHECK(MenuThemeFor(s, nullptr) == MenuTheme::Phoenix);
    CHECK_EQ(MenuColorsFor(s, nullptr).accent, PaletteOf(BarTheme::PhoenixGold).accent);
    // Phoenix Red keeps the window drawn from phoenix-xi.com's palette, and Aurora its glass.
    s.barTheme = BarTheme::PhoenixRed;
    CHECK(MenuColorsFor(s, nullptr) == kPhoenixMenuColors);
    s.barTheme = BarTheme::Aurora;
    CHECK(MenuThemeFor(s, nullptr) == MenuTheme::Aurora && MenuColorsFor(s, nullptr) == kAuroraMenuColors);
    // Custom's own colors.
    s.barTheme             = BarTheme::Custom;
    s.customPalette.accent = 0xFF12AB34;
    CHECK_EQ(MenuColorsFor(s, nullptr).accent, 0xFF12AB34u);
    // The game's art, once read, for Vanilla and a Custom theme on its art; Phoenix Gold's colors until then.
    const GameSkinLook skin{SkinFrame{2, 1.0f, 0.5f, 1.0f}, PaletteOf(BarTheme::UmbraDark), kAuroraMenuColors};
    s.customPalette.background = BarBackground::Window;
    CHECK(MenuThemeFor(s, &skin) == MenuTheme::GameWindow && MenuColorsFor(s, &skin) == kAuroraMenuColors);
    s.barTheme = BarTheme::Vanilla;
    CHECK(MenuThemeFor(s, &skin) == MenuTheme::GameWindow);
    CHECK(MenuThemeFor(s, nullptr) == MenuTheme::Phoenix);
    CHECK_EQ(MenuColorsFor(s, nullptr).accent, PaletteOf(BarTheme::PhoenixGold).accent);
}

TEST(a_window_from_a_panels_colors_reads_well_and_steps_up_from_its_page)
{
    for (int t = 0; t < kFixedThemeCount; ++t)
    {
        const MenuColors c = MenuColorsFrom(PaletteOf(static_cast<BarTheme>(t)));
        const uint32_t page = c.background | 0xFF000000u;
        CHECK(Contrast(c.text, page) >= 7.0 && Contrast(c.heading, page) >= 7.0 && Contrast(c.label, page) >= 4.5);
        // Cards, controls and a hovered control each a step lighter than the page, and the trays darker.
        CHECK(Brightness(page) < Brightness(c.card) && Brightness(c.card) < Brightness(c.control) &&
              Brightness(c.control) < Brightness(c.hover) && Brightness(c.inset) < Brightness(page));
        CHECK(c.accent == PaletteOf(static_cast<BarTheme>(t)).accent);
    }
}

TEST(widgets_and_pop_outs_are_rounded_as_set_whatever_the_theme_and_their_sections_and_tags_as_the_windows_are)
{
    Settings settings;
    for (const BarLook& own : {LookOf(BarTheme::PhoenixGold, settings), LookOf(BarTheme::UmbraDark, settings)})
    {
        // 8 and 0 px by default, the ornate target's frame too; sections and tags on Window Rounding's 8.
        CHECK(Near(own.BoxOf(BarWidget::Target, true, false)->radius, 8.0f) && Near(own.BoxOf(BarWidget::Bags, true, false)->radius, 8.0f));
        CHECK(Near(PopupPanel(own).radius, 0.0f) && Near(PopupCard(own).radius, 8.0f) && Near(PopupTag(own).radius, 8.0f));
    }
    settings.widgetRounding       = 11;
    settings.popupRounding        = 3;
    settings.windowRounding       = 12;
    settings.themeSectionRounding = 6;
    settings.contentRounding      = 4;
    const BarLook rounded = LookOf(BarTheme::PhoenixGold, settings);
    CHECK(Near(rounded.BoxOf(BarWidget::Target, true, false)->radius, 11.0f) && Near(rounded.BoxOf(BarWidget::Bags, true, false)->radius, 11.0f));
    CHECK(Near(PopupPanel(rounded).radius, 3.0f) && Near(PopupCard(rounded).radius, 6.0f) && Near(PopupTag(rounded).radius, 4.0f));
    settings.themeSectionRounding = kUseWindowRounding;
    CHECK(Near(PopupCard(LookOf(BarTheme::PhoenixGold, settings)).radius, 12.0f));
}

TEST(the_help_bar_is_rounded_as_set_or_as_its_themes_shape_does)
{
    Settings settings;
    CHECK_EQ(settings.helpBarRounding, kThemeRounding);
    const BarLook own = LookOf(BarTheme::UmbraDark, settings);
    CHECK(Near(HelpBarPanel(own).radius, own.metrics.panelRadius));
    // Window Rounding is the windows' alone.
    settings.windowRounding = 7;
    CHECK(Near(HelpBarPanel(LookOf(BarTheme::UmbraDark, settings)).radius, own.metrics.panelRadius));
    settings.helpBarRounding = 9;
    CHECK(Near(HelpBarPanel(LookOf(BarTheme::UmbraDark, settings)).radius, 9.0f));
}

TEST(the_help_bar_takes_its_set_width_text_size_and_height)
{
    Settings settings;
    TextRow lines;
    lines.title = 16;
    CHECK_EQ(HelpFace(LookOf(BarTheme::PhoenixGold, settings, lines)).size, 16.0f);
    CHECK_EQ(HelpCaptionFace(LookOf(BarTheme::PhoenixGold, settings, lines)).size, 16.0f);
    settings.helpBarTextSize = 21;
    const BarLook look = LookOf(BarTheme::PhoenixGold, settings, lines);
    CHECK_EQ(HelpFace(look).size, 21.0f);
    CHECK_EQ(HelpCaptionFace(look).size, 21.0f);
    CHECK(Family(HelpCaptionFace(look), look.titleFont) && Family(HelpFace(look), look.detailFont));
    CHECK_EQ(HelpBarHeight(kAutoHelpBarHeight, 24.0f), 24.0f);
    CHECK_EQ(HelpBarHeight(40, 24.0f), 40.0f);
}

TEST(the_fishing_bars_font_is_its_own_or_the_panels_text_font)
{
    Settings settings;
    CHECK(std::string(FishBarFont(settings)) == kDetailFont);
    settings.barTextFont = "Georgia";
    CHECK(std::string(FishBarFont(settings)) == "Georgia");
    settings.fishBarFont = "Verdana";
    CHECK(std::string(FishBarFont(settings)) == "Verdana");
}

TEST(the_panels_fonts_are_the_players_where_they_load_and_the_themes_where_they_do_not)
{
    Settings s;
    s.barTitleFont = "Bahnschrift";
    s.barTextFont  = "Tahoma";
    const BarShape shape = PaletteOf(BarTheme::PhoenixGold).shape;
    const PanelFonts all = PanelFontsOf(s, shape, [](const std::string&) { return true; });
    CHECK_EQ(std::string(all.title), "Bahnschrift");
    CHECK_EQ(std::string(all.text), "Tahoma");
    const PanelFonts noTitle = PanelFontsOf(s, shape, [](const std::string& font) { return font != "Bahnschrift"; });
    CHECK_EQ(std::string(noTitle.title), TitleFont(shape));
    CHECK_EQ(std::string(noTitle.text), "Tahoma");
    const PanelFonts none = PanelFontsOf(s, shape, [](const std::string&) { return false; });
    CHECK_EQ(std::string(none.text), kDetailFont);
}

TEST(the_panel_sits_at_the_top_the_bottom_or_its_own_height_held_on_the_screen)
{
    constexpr float W = 1920.0f, H = 1080.0f, tall = 46.0f;
    Settings s;
    CHECK(PanelRect(s, tall, W, H) == (BarRect{0.0f, 0.0f, W, tall}));
    s.barPosition = BarPosition::Bottom;
    CHECK(PanelRect(s, tall, W, H) == (BarRect{0.0f, 1034.0f, W, tall})); // 1080 - 46
    s.barPosition = BarPosition::Custom;
    s.barY        = 500;
    CHECK(PanelRect(s, tall, W, H).y == 500.0f);
    s.barY = 5000;
    CHECK(PanelRect(s, tall, W, H).y == 1034.0f);
}

TEST(a_narrow_panel_sits_along_its_edge_by_its_share_of_the_room_it_leaves)
{
    constexpr float W = 1920.0f, H = 1080.0f, tall = 46.0f;
    Settings s;
    s.barWidth = 50;
    CHECK(PanelRect(s, tall, W, H) == (BarRect{480.0f, 0.0f, 960.0f, tall}));
    s.barX = 0;
    CHECK(PanelRect(s, tall, W, H).x == 0.0f);
    s.barX = 100;
    CHECK(PanelRect(s, tall, W, H).x == 960.0f);
    s.barPosition = BarPosition::Bottom;
    CHECK(PanelRect(s, tall, W, H) == (BarRect{960.0f, 1034.0f, 960.0f, tall}));
    s.barWidth = 100;
    CHECK(PanelRect(s, tall, W, H).x == 0.0f);
}

TEST(popups_open_under_a_panel_in_the_screens_upper_half_and_over_one_in_its_lower_half)
{
    constexpr float W = 1920.0f, H = 1080.0f, tall = 46.0f;
    CHECK(PanelSide(BarRect{0.0f, 0.0f, W, tall}, H) == (PanelRoom{tall, H, false}));
    CHECK(PanelSide(BarRect{0.0f, 1034.0f, W, tall}, H) == (PanelRoom{0.0f, 1034.0f, true}));
    // Its middle at 539 and 541 against the screen's 540.
    CHECK(PanelSide(BarRect{0.0f, 516.0f, W, tall}, H) == (PanelRoom{562.0f, H, false}));
    CHECK(PanelSide(BarRect{0.0f, 518.0f, W, tall}, H) == (PanelRoom{0.0f, 518.0f, true}));
}

TEST(the_help_bar_sits_a_gap_under_a_panel_that_opens_down_and_at_the_screens_top_else)
{
    constexpr float W = 1920.0f, H = 1080.0f, tall = 46.0f;
    BarMetrics m{};
    m.gap = 4.0f;
    CHECK(HelpBarTop(BarRect{0.0f, 0.0f, W, tall}, m, H) == 50.0f);
    CHECK(HelpBarTop(BarRect{0.0f, 1034.0f, W, tall}, m, H) == 4.0f);
    CHECK(HelpBarTop(BarRect{0.0f, 200.0f, W, tall}, m, H) == 250.0f);
    CHECK(HelpBarTop(BarRect{0.0f, 800.0f, W, tall}, m, H) == 4.0f);
}
