#pragma once

#include "bar_layout.h"
#include "bar_theme.h"
#include "bar_widgets.h"
#include "function_ref.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace headsup
{
    enum class PopupFont : uint8_t
    {
        Title,   // TitleFont, larger than popupText
        Text,    // the detail font at popupText
        Heading, // TitleFont at heading size
        Pin,     // the pinned mark: a heading's font and size, set solid
    };

    constexpr const char* kCollapsedSign = "+";           // a collapsed card's chip
    constexpr const char* kOpenSign      = "\xE2\x80\x93"; // an open one's: an en dash
    constexpr float kCellBar = 5.0f, kCellBarHeight = 0.35f; // a cell's bar, in popupText

    struct PopupPiece
    {
        enum class Kind : uint8_t
        {
            Text,
            Icon,
            ImmuneMark, // a ×, its ink centered in the piece: inside an immune icon, at its bottom right
            Star,       // a starred or leading cell's star (its icon), after its text
            Rule,       // an ornate heading's fading line
            Tag,        // a tag's frame, under its text
            Card,       // a section's rounded ground, under its heading and rows
            Socket,     // the sunken ground under a tab's rows
            Tab,        // a card's tab's chip, under its name; open while picked
            Item,       // a game item's picture, which the plugin serves
            ScrollTrack, // a scrolling socket's scrollbar, in its right padding
            ScrollThumb, // and the part of it its shown lines are
            Picture,     // a picture from the game's files, as an icon is drawn
            PinChip,     // the pin's round chip, drawn as a tab's; open while pinned
            CogChip,     // the settings chip left of the pin, drawn as a tab's; open while the settings show
            ActionChip,  // the clone or remove chip left of the cog while the settings show, drawn as a tab's
            Cog,         // the cog on it
            Sign,        // a collapse chip's minus or plus (its span's text), drawn as bars centered in the piece
            Status,      // a status's icon, which the plugin serves, as an icon is drawn
            Bar,         // a cell's bar, drawn as the panel's
            Dot,         // a plot's point, round
            Segment,     // a plot's line from one dot to the next: a thin box turned by angle about its middle
        };
        Kind kind = Kind::Text;
        float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f; // from the popup's top-left corner
        Span span;                                             // Text
        PopupFont font = PopupFont::Text;
        Icon icon      = Icon::AggroNQ; // Icon, Star
        size_t line    = 0;             // in the layout's lines
        bool open      = false;         // Tab: picked
        ButtonLook look = ButtonLook::Plain; // Tag: its button's
        bool right     = false;         // Text: drawn against its box's right, as a pair's value is
        uint16_t item  = 0;             // Item
        GamePicture picture = GamePicture::None; // Picture
        StatusMark status{};                     // Status
        bool tinted = false; // Icon: one of HeadsUp's own white ones, drawn in its span's color
        InlineBar bar{};     // Bar, sized in pixels
        float angle = 0.0f;  // Segment: degrees, clockwise on the screen
    };

    // Where a card's tab is, from the popup's top-left corner, to click: its key the card's heading. Or a pressable
    // cell's, whose tab is what a press on it tells the plugin.
    struct PopupTabChip
    {
        std::string key;
        float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
        size_t line = 0;
        std::string tab;
        bool press    = false;
        bool fleeting = false; // its pick is forgotten once the popup closes
    };

    // A cell with a tip, from the popup's top-left corner: the pointer over it shows its lines (LayoutTip).
    struct PopupTip
    {
        float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
        size_t line = 0;
        std::vector<std::vector<Span>> lines;
    };

    // A socket that shows only some of its lines, from the popup's top-left corner, and how many lines it scrolls.
    struct PopupScroll
    {
        std::string key;
        float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
        size_t line = 0;
        size_t most = 0;
        BarRect grip{};      // the socket's right padding down its scrollbar's track, which a press drags
        float thumb = 0.0f;  // the thumb's length in it
    };

    // A text box, from the popup's top-left corner where its text goes: the key its text is kept by, and its hint.
    struct PopupInput
    {
        std::string key, hint;
        float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
        size_t line = 0;
    };

    // The title, or a section's card.
    struct PopupLine
    {
        float bottom = 0.0f; // from the popup's top
    };

    // The cards previewed beside the settings: drawn scaled about (padding, top), the title's foot, and shifted right
    // past the settings when they go right of them.
    struct PopupPreview
    {
        float scale = 1.0f, top = 0.0f, shift = 0.0f;
        bool operator==(const PopupPreview&) const = default;
    };

    struct PopupLayout
    {
        float width = 0.0f, height = 0.0f;
        std::vector<PopupPiece> pieces; // line by line
        std::vector<PopupLine> lines;   // top to bottom
        std::vector<PopupTabChip> chips;
        std::vector<PopupTip> tips;
        std::vector<PopupScroll> scrolls;
        std::optional<PopupInput> input; // its text box, in a socket of its own
        BarRect pin{}; // the pin chip, which a press pins or unpins the popup by; none in an empty popup
        BarRect cog{}; // the settings chip, which a press shows the widget's settings by, or its content again
        float titleRow = 0.0f; // the title row's height, by which a pinned popup is dragged
        BarRect body{}; // where the settings go while they show: under the title, as wide as the popup's inside
        std::optional<PopupPreview> preview; // its cards are a preview beside the settings body (SettingsPreview::Cards)
        BarRect view{}; // where its cards show while they scroll (ScrollPopup); none while they all fit
    };

    // What the settings body shows above itself: nothing, or the pop-out's own cards while its design is edited.
    enum class SettingsPreview : uint8_t { None, Cards };
    // The room the widget's settings take, as the settings window lays them out, which a popup showing them leaves
    // under its title in place of its sections. 0 tall before they were first laid out.
    struct SettingsRoom
    {
        float width = 0.0f, height = 0.0f;
        SettingsPreview preview = SettingsPreview::None;
        bool cardsLeft = false; // the previewed cards go left of the settings, toward the screen's middle; else right
        bool operator==(const SettingsRoom&) const = default;
    };

    struct TextSize
    {
        float width = 0.0f, height = 0.0f;     // the line box GDI draws
        float inkTop = 0.0f, inkBottom = 0.0f; // its font's ink in it, from its top: capitals and figures to descenders
        float overhang = 0.0f;                 // how far its ink reaches past width: a last letter can pass its advance
    };
    using SpanMeasure = FunctionRef<TextSize(const Span&, PopupFont)>;

    // The title, then each section as a card holding its heading and rows, down in rows: a section beside the one before
    // shares its row. A pair's value ends at its card's right edge. A card too tall for room has its long grids set
    // side by side, or goes on beside itself under its heading. The round pin chip sits at the title row's top right: an
    // empty pin, or lit with a filled one while pinned, with the settings chip left of it, lit while settings show. It
    // is never narrower than least, its cards widening to fill it. With settings, their room is left under the title in
    // place of the sections, no taller than room leaves; previewed, the cards go beside it at their own size, shrunk
    // only to the room under the title.
    PopupLayout LayoutPopup(const PopupContent& content, const BarMetrics& metrics, bool pinned,
                            SpanMeasure measure, float room = std::numeric_limits<float>::infinity(), float least = 0.0f,
                            std::optional<SettingsRoom> settings = std::nullopt);
    // A layout taller than room is that tall, its cards scrolled up under its title by scrolled lines of a row's pitch
    // (no further than their foot meets the view's), cut to the view and scrolled by key with a scrollbar down the
    // right padding, a text box gone while any of it is out of the view. With no room under the title, the title alone.
    // A preview is left as it is.
    void ScrollPopup(PopupLayout& layout, float room, const BarMetrics& metrics, size_t scrolled, std::string key);
    // A tip's box: its lines down from the padding, each in the popup's text, starting a column a padding further right
    // where the next would pass room.
    PopupLayout LayoutTip(const std::vector<std::vector<Span>>& lines, const BarMetrics& metrics, SpanMeasure measure, float room);

    // A popup's tips on the screen, the popup drawn at at: what the pointer is checked against.
    std::vector<BarTip> TipsOn(const PopupLayout& layout, const BarRect& at);
    // The layout and the metrics it was laid out with: smaller than its own where it would not fit across.
    struct FittedPopup
    {
        PopupLayout layout;
        BarMetrics metrics;
    };
    // A layout wider than across is laid out again with its text a whole pixel or more smaller and its spacing in
    // proportion, until it fits or its text is as small as the least Text Scale sets it.
    FittedPopup FitPopupAcross(const BarMetrics& metrics, float across, FunctionRef<PopupLayout(const BarMetrics&)> layOut);
}
