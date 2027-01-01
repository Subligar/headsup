#pragma once

#include "bar_types.h"
#include "figures.h"
#include "function_ref.h"
#include "icons.h"
#include "plate_settings.h"
#include "status_icons.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace headsup
{
    // How a piece of text is colored: by the theme, by its meaning (the badge colors in settings), or by its own color.
    enum class Tone : uint8_t
    {
        Normal,  // the bar's title color; a popup's text color
        Dim,     // the bar's subtitle color; quieter popup text
        Heading,
        Tag,     // a tag's word, in the tag's text color
        Neutral, // a value with no effect, #8d8d8d
        Weak,
        Resist,
        Immune,
        Own, // argb
    };

    // A picture read from the game's files at load, drawn in place of a span's text as tall as its letters.
    enum class GamePicture : uint8_t
    {
        None,
        PlayOnlineMail,
        PlayOnlineMessenger,
        SanDoriaCrest,
        BastokCrest,
        WindurstCrest,
        BeastmenCrest,
        JeunoCrest,
        AhtUrhganCrest,
    };

    // An EXP bar among a line's text: width by height pixels, filled to done of its width, its text across it. With
    // segments, that many boxes a gap apart, done filling whole ones in flat colors along the theme's gradient.
    struct InlineBar
    {
        float done = 0.0f;
        int width = 0, height = 0;
        std::string text;
        Align align = Align::Center; // its text's
        std::optional<uint32_t> back{}, fill{}; // ARGB; none for the theme's
        int segments = 0;
        int Least() const { return width > 0 ? width : kDefaultExpBarWidth; } // 0 wide spans its line alone on it, at least this, else is this
        bool operator==(const InlineBar&) const = default;
    };

    // A status's icon in Status Icons' pack, on its buff or debuff background when back is set.
    struct StatusMark
    {
        uint16_t id = 0;
        int pack    = kVanillaStatusIcons;
        bool back   = false;
        bool operator==(const StatusMark&) const = default;
    };

    // Some text, and before it at most one mark: a game picture, an icon, gil's or a status's icon as tall as its
    // letters, or an EXP bar.
    struct Span
    {
        std::string text;
        Tone tone           = Tone::Normal;
        uint32_t argb       = 0;
        GamePicture picture = GamePicture::None;
        std::optional<Icon> icon{};
        bool coin = false; // gil's picture (Icon::Gil) as a currency's mark: it stays on its line, where an icon leads
        std::optional<InlineBar> bar{};
        uint16_t item = 0; // a game item's picture
        std::optional<StatusMark> status{};
        // Each digit is drawn in a cell as wide as its font's widest (Ticks). A text that ticks (a time, a distance)
        // keeps the room of the widest of these too, its digits any digit, the text against the room's right, so
        // nothing after it moves.
        std::vector<std::string> room{};
        // That room's width with the text's spaces, its leading and trailing spaces' widths, and the widest digit's
        // (SteadyBoxes).
        float box = 0.0f, lead = 0.0f, trail = 0.0f, digit = 0.0f;
        // A widget line's run of text with an alignment of its own starts here and goes to the next span with one.
        std::optional<Align> align{};
        bool operator==(const Span&) const = default;
    };
    constexpr bool HasMark(const Span& s)
    {
        return s.picture != GamePicture::None || s.icon || s.coin || s.bar || s.item != 0 || s.status;
    }

    struct WidgetContent
    {
        bool shown = false;
        bool idle  = false; // nothing to show now: it takes room only while its settings show (TakesRoom)
        std::vector<Icon> icons; // before the text, beside both lines
        bool cog = false;        // the settings cog, alone: the Settings widget
        GamePicture picture = GamePicture::None; // a picture from the game's files there, as an icon is
        bool iconsRight = false; // those after the text instead
        std::vector<Span> title;
        std::vector<Span> subtitle; // empty: one line
        bool hasPopup = false;
        // The title holds figures, drawn in the detail font in every theme: an ornate title font's 0 reads as an O.
        bool figures = false;
        // Each span of either line is a cell, and the cells at one place of their lines a column, the columns a gap
        // apart: the Conquest widget's two by two.
        bool cells = false;
        bool wrap  = false; // its title, one span, breaks onto its second line where that is narrowest (WrapTitle)
        bool operator==(const WidgetContent&) const = default;
    };

    // A button's look under the pointer (PopupRow::buttons).
    enum class ButtonLook : uint8_t
    {
        Plain,
        Hovered,
        Held,
    };

    struct PopupCell
    {
        std::optional<Icon> icon;
        bool immune = false; // the icon carries a × in the immunity color
        std::vector<Span> text;
        bool star = false; // a star after the text: who holds what the cell's row is about
        bool leads = false; // an outlined star after it: who leads for the next tally
        uint16_t item = 0; // a game item's picture before the text, in place of an icon
        std::optional<StatusMark> status{}; // a status's icon there, in place of an icon
        Align align   = Align::Left; // in a grid, against its column's left, in its middle or against its right
        GamePicture picture = GamePicture::None; // a picture from the game's files before the text, as an icon is
        std::optional<Span> tint{}; // its icon, one of HeadsUp's own white ones, drawn in this span's color
        std::string press = {}; // a press on the cell tells the plugin this (ApplyPopupPress)
        std::optional<float> bar{}; // a bar after the text, filled this share
        uint8_t barSegments = 0;    // its InlineBar::segments
        std::vector<std::vector<Span>> tip{}; // hovered, a box beside the pop-out shows these lines
        ButtonLook look = ButtonLook::Plain;  // a button's
        bool operator==(const PopupCell&) const = default;
    };

    enum class RowKind : uint8_t
    {
        Line, // cells one after another
        Tags, // each cell framed as a tag
        Grid, // cells in columns
        Pair, // a label and its value, the value at the right edge
        Input, // a text box across the card, its one cell's text its hint
        Plot,  // its graph across the card
    };

    // Shares of a graph's width from the left and of its height from the bottom.
    struct PlotPoint
    {
        float x = 0.0f, y = 0.0f;
        bool operator==(const PlotPoint&) const = default;
    };
    struct GraphTick
    {
        float x = 0.0f;
        std::string label;
        bool operator==(const GraphTick&) const = default;
    };
    // Dots over a shaded range from low to high with a dashed line at its middle, and labels under it: every x a share
    // of its width.
    struct Graph
    {
        std::vector<PlotPoint> points{};
        std::vector<GraphTick> ticks{};
        float middle = 0.0f, low = 0.0f, high = 0.0f;
        bool operator==(const Graph&) const = default;
    };

    struct PopupRow
    {
        RowKind kind = RowKind::Line;
        int columns  = 0; // Grid
        std::vector<PopupCell> cells;
        bool nested = false; // set in a socket with the nested rows beside it, as a tab's rows are
        bool beside = false; // starts a column right of the card's rows before it, at their top
        bool header = false; // Grid: its first line heads its columns, and each group of them set side by side
        bool spread = false; // Grid: a right-aligned column at the card's right edge, a centered middle one right of middle
        bool trailing = false; // Grid: its columns after the first against the card's right edge, as they are to each other
        bool inset  = false; // in from the card's sides as far as a socket's rows, to line up with a socket under it
        bool roomy  = false; // Grid: its columns further apart
        bool stacked = false; // Grid in a socket: its lines scroll as one, those after the first set in, a gap above it after another
        // Tags: its cells are buttons that share the card's inside width evenly as its tabs do, their text centered,
        // each pressable all over.
        bool buttons = false;
        std::string roomFor{}; // a buttons row: each button is at least wide enough for this text too
        // A socket's first row: what its scrolling is kept by, and how many of its lines it is scrolled past.
        std::string scroll{};
        size_t scrolled = 0;
        size_t most     = 0; // the most of its socket's lines it shows; 0 for the usual
        std::string input{}; // Input: what its text is kept by
        Graph graph{}; // Plot
        bool operator==(const PopupRow&) const = default;
    };

    // One of a card's tabs: its name on its chip, and the rows it shows while picked.
    struct PopupTab
    {
        Span name;
        std::vector<PopupRow> rows;
        std::optional<Icon> icon{}; // before its name
        GamePicture picture = GamePicture::None; // or a picture from the game's files there
        bool operator==(const PopupTab&) const = default;
    };

    // Each card a widget's pop-out can show: the Pop-out Designer puts any of them in any widget's pop-out.
    enum class CardKind : uint8_t
    {
        ZoneInfluence, ZoneFriends, ZoneTravel, ZoneShops,
        WeatherToday, WeatherForecast, WeatherByElement,
        TargetOverview, TargetDamage, TargetElements, TargetStatuses, TargetImmune, TargetStats, TargetMoves, TargetSpells,
        TargetSpawn, TargetDrops, TargetSteal, TargetDespoil, TargetShop, TargetClick, TargetTrade, TargetPops,
        TargetGives, TargetKeyItems, TargetChecks, TargetQuests, TargetMissions, TargetBattlefields,
        CurrencyFavorites, CurrencyAll,
        BagsList,
        ClockServer,
        PerfConnection, PerfSession, PerfPlayOnline, PerfMemory, PerfProcessor, PerfLinuxXI, PerfLua,
        JobExp, JobEfficiency,
        PartyMembers,
        PartyControls,
        StatusFavorites, StatusBuffs, StatusDebuffs,
        WorldConquest, WorldTravel, WorldCalendar, WorldGuilds,
        DpsMembers,
        SkillsCombat, SkillsMagic, SkillsCrafts,
        FishingHere, FishingSkillUp, FishingFind,
    };
    constexpr int kCardKindCount = static_cast<int>(CardKind::FishingFind) + 1;

    struct PopupSection
    {
        std::string heading; // empty for the rows under the title
        std::vector<PopupRow> rows;
        std::vector<PopupTab> tabs{}; // under the heading, a click picking one, by the heading
        size_t tab = 0;               // the picked one, whose rows follow the section's own
        bool beside = false; // in one row with the card before it, the row's cards as tall as each other
        bool under  = false; // under the card before it, in its column of their row
        // A headed card's chip at its heading's right tells this when pressed, which collapses or opens it; none
        // without it. Collapsed, it shows its heading alone.
        std::string collapsePress{};
        bool collapsed = false;
        size_t tabsAcross = 0; // its tabs a row; 0 for as many as fit
        bool tabEachOpen  = false; // its tab is tab again each time the popup opens, until another is picked
        std::optional<CardKind> card{}; // which it is, for the Pop-out Designer; none for Game help's
        bool operator==(const PopupSection&) const = default;
    };

    struct PopupContent
    {
        std::optional<Icon> icon;
        std::vector<Span> title;
        std::vector<Span> subtitle; // a line right under the title, outside any card
        std::vector<PopupSection> sections;
        bool settings  = true;  // its widget's settings show in place of it behind a cog: Game help's are in their own card
        // While its settings show, what its title's clone and remove chips tell when pressed; empty for none.
        std::string clonePress{}, removePress{};
        // While it is somewhere the player dragged it, what its title's reset chip tells; empty for none.
        std::string resetPress{};
        bool operator==(const PopupContent&) const = default;
    };
    // The button that tells press reads as hovered, or as held down.
    void LightButton(PopupContent& content, std::string_view press, bool held);

    constexpr const char* kDot = " \xC2\xB7 "; // a middle dot between two parts of a line
    // What a card is kept by (its picked tab, its scrolling, whether it is collapsed): its heading without what is in
    // brackets, which can change while it shows, as the tally's countdown in the Conquest card's does.
    inline std::string_view CardKey(std::string_view heading) { return heading.substr(0, heading.find(" (")); }
    // Units of time, one place for every widget's clocks and spans.
    constexpr int64_t kMsPerSecond = 1000, kSecondsPerMinute = 60, kSecondsPerHour = 3600, kSecondsPerDay = 86400;
    constexpr int64_t kMsPerMinute = kMsPerSecond * kSecondsPerMinute, kMsPerHour = kMsPerSecond * kSecondsPerHour,
                      kMsPerDay = kMsPerSecond * kSecondsPerDay;

    // A whole number in a printf format: Printed("%02d", 7) is "07". A decimal goes through Decimal, as printf's
    // follows the C locale.
    template <typename Value>
        requires std::is_integral_v<Value>
    std::string Printed(const char* format, Value value)
    {
        char text[48];
        std::snprintf(text, sizeof(text), format, value);
        return text;
    }
    // "2d 8h", "8h 30m", "5m 09s", "9s": the two largest units, rounded up to the whole second.
    std::string SpanText(double seconds);

    // "21:07", or "9:07 PM" on a 12-hour clock.
    // second is shown when it is 0 or more: "21:07:05", "9:07:05 PM".
    std::string ClockText(int hour, int minute, bool twentyFour, int second = -1);
    // The same as spans that keep their room as it ticks: the time, then AM or PM in a room of its own.
    std::vector<Span> ClockSpans(int hour, int minute, bool twentyFour, int second = -1);
    // "09:05" in a span that keeps its room.
    Span HourMinuteSpan(int hour, int minute);
    // "09:05"
    std::string HourMinute(int hour, int minute);
    // A figure running low, and one gone wrong.
    constexpr uint32_t kWarningColor = 0xFFFFB347;
    constexpr uint32_t kAlarmColor   = 0xFFFF5A5A;

    // A braced list would copy its items: an initializer_list's elements are const.
    template <typename T, typename... More>
    std::vector<T> ListOf(T first, More... more)
    {
        std::vector<T> items;
        items.reserve(1 + sizeof...(more));
        items.push_back(std::move(first));
        (items.push_back(std::move(more)), ...);
        return items;
    }

    inline constexpr std::string_view kPartGap = "  ";
    // A part added to a line of parts, gap after the one before.
    void AddPart(std::vector<Span>& line, std::vector<Span> part, std::string_view gap = kPartGap);
    Span Text(std::string text, Tone tone = Tone::Normal);
    Span Colored(std::string text, uint32_t argb);
    PopupCell Cell(std::vector<Span> text, std::optional<Icon> icon = std::nullopt);
    PopupCell Cell(Span text, std::optional<Icon> icon = std::nullopt);
    // A card of a pop-out: which it is, its heading and its rows.
    PopupSection Section(CardKind card, std::string heading, std::vector<PopupRow> rows = {});
    PopupRow Line(PopupCell cell);
    PopupRow LineOf(std::string text, Tone tone = Tone::Normal);
    // "Label value", the label dim and the value at the right edge.
    PopupRow Labeled(std::string label, Span value);
    // The same with the label in its own tone or color.
    PopupRow Labeled(Span label, Span value);
    PopupRow Grid(int columns, size_t cells);
    // text with each of its digits replaced by digit. A line's room is measured from this, with its font's widest
    // digit, so figures that tick never change the room it takes.
    std::string SteadyFigures(std::string_view text, char digit);
    // The digit that measures widest, the lowest of those that tie.
    char WidestDigit(FunctionRef<float(char)> measure);
    constexpr bool IsDigit(char c) { return c >= '0' && c <= '9'; }
    // Drawn with each digit in its cell, so its width never changes as its figures do: a span with a room or a figure.
    bool Ticks(const Span& s);
    // Text of spaces alone, with no mark, which RmlUi's parser drops: Spans puts it on the text beside it.
    bool SpacesAlone(const Span& s);
    // text as a span that Ticks draws it: each digit alone, each run of other characters together.
    std::vector<std::string_view> FigurePieces(std::string_view text);
    // Sets box, lead, trail and digit of each span that Ticks on a line of one font: digit its widest digit's width, width a
    // text's. Spaces alone after one in its run go in its trail.
    void SteadyBoxes(std::vector<Span>& line, float digit, FunctionRef<float(const std::string&)> width);
}
