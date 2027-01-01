#pragma once

#include "function_ref.h"

#include "bar_content.h"
#include "bar_game_help.h"
#include "bar_look.h"
#include "bar_theme.h"
#include "bar_types.h"
#include "game_font.h"
#include "icons.h"
#include "markup.h"
#include "plate_image.h"
#include "popup_layout.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Rml
{
    class Element;
}

namespace headsup
{
    // The images the bar's documents name, drawn by the bar's own image code when RmlUi asks for them: an icon by
    // its number, a theme's strip column (its rows and the rows fading below), a diamond by its pixels.
    constexpr std::string_view kHostSource = "hu:";
    std::string IconSource(Icon icon);
    std::string StripSource(const BarPalette& palette, int rows, int belowRows);
    std::string SeparatorSource(DashMark mark, uint32_t argb, int pixels);
    // A game item's picture, which only the plugin can make (from the game's resources), and the item a name is.
    std::string ItemSource(uint16_t item);
    std::optional<uint16_t> ItemOfSource(std::string_view name);
    // A status's icon from its pack, or from the game's resources when the pack has none or it is the game's own, which
    // only the plugin can read; the status a name is, with no background (that is an icon of its own).
    std::string StatusSource(const StatusMark& mark);
    std::optional<StatusMark> StatusOfSource(std::string_view name);
    // A status name's icon: its pack's, else the game's (nothing from game when it has none), else XIView's
    // unknown.png; nothing for a name that is no status.
    std::optional<Image> StatusImage(std::string_view name, FunctionRef<std::optional<Image>(uint16_t)> game);
    // A status's icon filling a square box of side at x, y in unit, each moved and sized by its own icon adjustment, as
    // images of class "p" to place absolutely. With its background, that is drawn under it, larger than the box.
    std::string StatusPictures(const StatusMark& mark, float x, float y, float side, const char* unit);
    std::string ResetSource(uint32_t argb, int pixels); // the circular arrow that puts a color back
    std::string CogSource(uint32_t argb, int pixels);   // the cog on a popup's settings chip
    std::string DrawnMarkSource(DrawnMark mark, uint32_t argb, int pixels);
    // The image a name stands for; nothing for a name that is none of the above.
    std::optional<Image> HostImage(std::string_view name);
    // A picture of the game's, from what was read of its files at load: nothing for another name, or when it was not read.
    std::string GamePictureSource(GamePicture picture);
    std::optional<Image> GamePictureImage(const std::optional<PlayOnlineIcons>& icons, const std::optional<NationCrests>& crests,
        std::string_view name);
    // A picture read from the game's files as RmlUi takes it.
    Image ImageOf(const ColorPicture& picture);

    // A line of a widget as RmlUi lays it out: its line box's height, where its top goes from the strip's top, how
    // far under that top the icons after its text start, and how far its capitals' middle is, where an EXP bar's goes.
    struct BarLinePlace
    {
        int height       = 0;
        float top        = 0.0f;
        float iconDrop   = 0.0f;
        float capsMiddle = 0.0f;
        bool operator==(const BarLinePlace&) const = default;
    };
    // Where the widgets' lines go so their ink lands on the rows the bar's text row gives: a title in the title
    // font and a title of figures in the detail font, over a detail line and alone, and a detail line.
    struct BarTextPlace
    {
        BarLinePlace title, figures, alone, figuresAlone, detail;
        BarLinePlace helpCaption, help; // the help bar's, at its own text size
        bool operator==(const BarTextPlace&) const = default;
    };

    // A widget's own text, where its fonts or sizes are not the bar's: those fonts, its sizes, and the text row and
    // places they come to.
    struct WidgetText
    {
        PanelWidget widget;
        const char* titleFont  = nullptr; // interned, as the bar's are
        const char* detailFont = nullptr;
        BarMetrics metrics{};
        TextRow lines;
        BarTextPlace place;
    };

    // The bar's markup and style: the strip across the screen, the end caps when the settings show them, a divider
    // for each pair of neighbours and every placed widget's element, all sized from the look, with own's text rules
    // and icon sizes under each one's widget. The widgets and dividers carry the hidden class and no place: the plugin
    // shows and places them. Its style and its markup apart: a widget's own looks are all style, swapped in place.
    std::string BarDocument(const BarLook& look, const BarTextPlace& place, const std::vector<WidgetText>& own = {});
    std::string BarStyle(const BarLook& look, const BarTextPlace& place, const std::vector<WidgetText>& own = {});
    std::string BarMarkup(const BarLook& look);
    std::string WidgetId(PanelWidget widget);
    // A widget's margin and padding on one side as its element takes them, for a room from its edge to what it
    // shows: inside a pill's or a frame's border, or past a plain ornate widget's margin. A side it shares in a
    // combined pill has neither there, so all of the room is padding.
    struct WidgetSide
    {
        float margin = 0.0f, padding = 0.0f;
    };
    WidgetSide SideOf(const BarLook& look, PanelWidget widget, float room, bool shared);
    std::string DividerId(int divider);
    constexpr int kDividerCount       = kMostPlaced - 1;
    // What the panel draws, placed as one where it is on the screen; the help bar is apart from it.
    constexpr const char* kPanelBoxId = "panel-box";
    constexpr const char* kStripId    = "strip";
    constexpr const char* kStripGlowId = "strip-glow"; // what fades out under it, apart from its round corners
    // A box's fill that it rounds: RmlUi rounds no picture to a box's corners, so the picture goes in a child of
    // kArtClass that the box clips to them. ArtRules: the box's rules for it, the child's art its RCSS.
    constexpr const char* kArtClass = "art";
    constexpr const char* kArtRml   = "<div class=\"art\"></div>";
    std::string ArtRules(const std::string& box, float radius, const std::string& art);
    // A box in the theme's background and border, or in the game's window art, whose box holds kArtRml.
    std::string ThemedBoxRules(const std::string& box, const BarPalette& palette, float radius, const std::optional<SkinFrame>& skin);
    constexpr const char* kRightCapId = "cap-right";
    constexpr const char* kHiddenClass = "hidden";
    constexpr const char* kLitClass    = "lit"; // hovered or open, with a popup; a picked tab, a button held down
    constexpr const char* kHoverClass  = "over"; // a pop-out's button under the pointer
    constexpr const char* kTargetClass     = "target"; // the target's own frame and tint: off with Show Background off
    constexpr const char* kBackedClass     = "backed"; // showing its pill or tint while not lit (Show Background)
    // Shares its pill with the widget before it, or after it, and has no edge or round corners on that side.
    constexpr const char* kJoinBeforeClass = "join-before";
    constexpr const char* kJoinAfterClass  = "join-after";
    // A widget's class for the section it is in, whose side of the panel its content lines up with.
    const char* SectionClass(BarSection section);
    // The track an EXP bar's fill runs along, in a theme: its color while Set by Theme. Its fill is the accent's gradient.
    uint32_t ExpBarBack(const BarPalette& palette);
    // A widget's class for its Alignment, which wins over its section's; empty for Set by Location.
    const char* AlignClass(WidgetAlign align);
    // A widget's inner markup: its icons, title and detail lines in their colors, and its progress bar.
    // columns: a widget of cells' column widths (CellColumns).
    std::string WidgetRml(const WidgetContent& content, const BarLook& look, const std::vector<float>& columns);
    // Puts a widget's new figures into the cells it has, where its markup (WidgetRml) went from was to now only in them.
    // False, and nothing changed, for any other change.
    bool SetFigures(Rml::Element* widget, const std::string& was, const std::string& now);
    // A widget of cells' columns: each as wide as its widest cell, which width measures (title: on the first line).
    std::vector<float> CellColumns(const WidgetContent& content, FunctionRef<float(bool title, const Span&)> width);
    float CellsWidth(const std::vector<float>& columns, float gap);
    // A wrapping widget's title broken at the space that leaves the wider of its two lines narrowest, as width
    // measures them (title: on the first line). One with no space, or on two lines already, stays as it is.
    void WrapTitle(WidgetContent& content, FunctionRef<float(bool title, const std::string&)> width);

    // Game help's own bar under the top bar: its box when it has a background, and its caption, the bag's count and
    // its help where the row puts them, each centered on the row. Nothing for a row with no box.
    struct HelpBarParts
    {
        HelpBarRow row;
        std::string caption, help;
        std::optional<Span> bag;
        bool operator==(const HelpBarParts&) const = default;
    };
    std::string HelpBarRml(const HelpBarParts& parts, const BarLook& look, const BarTextPlace& place);
    constexpr const char* kHelpId = "help";

    // A popup's text faces, by PopupFont, as RmlUi sets them: the look's faces in whole pixels, each with the
    // height of its line box and how far under a laid out line's top that box starts, so its baseline is the
    // layout's, and its widest digit's width, the cell each figure is drawn in.
    struct PopupFace
    {
        std::string family;
        int pixels = 0, line = 0;
        float drop = 0.0f, digit = 0.0f;
        bool operator==(const PopupFace&) const = default;
    };
    constexpr float kPercentWhole = 100.0f; // a share's whole, as RCSS percentages count it
    constexpr int kPopupFontCount = static_cast<int>(PopupFont::Pin) + 1;
    using PopupFaces = std::array<PopupFace, kPopupFontCount>;
    // A pill's popup's own faces, by the pill's first widget, where its fonts or Pop-out Text Scale are its own.
    struct PillFaces
    {
        PanelWidget pill;
        PopupFaces faces;
    };
    // The class of a pill's popup's element, which its own faces are under.
    std::string PopupScope(PanelWidget pill);
    // The popups' document: an empty popup over the whole screen that takes no clicks, styled from the look, its text
    // in faces but where a pill's popup has its own. Its markup is the same for every look: only its style changes.
    std::string PopupDocument(const BarLook& look, const PopupFaces& faces, const std::vector<PillFaces>& own = {});
    std::string PopupStyle(const BarLook& look, const PopupFaces& faces, const std::vector<PillFaces>& own = {});
    // Sunk into what holds it: darker, its upper edges in shadow and its lower ones lit.
    std::string SocketRules(float radius);
    // The panel's text shadow as a font effect, for text of that many pixels.
    std::string ShadowEffect(int pixels);
    constexpr const char* kOpenClass = "open"; // on a popup while it shows, so what it does as it opens plays each time
    constexpr const char* kPopupClass = "popup"; // each pill's popup's element
    constexpr const char* kRisesClass = "rises"; // on a popup that opens upward, over the panel
    constexpr const char* kTipClass = "tip"; // the one tip, over the popups, which takes no pointer
    constexpr const char* kPreviewClass = "preview"; // the box a pop-out's previewed cards are drawn scaled in
    constexpr const char* kPlotDotClass = "plot-dot", *kPlotBoxClass = "plot-box"; // a graph's dots and the boxes of its range and lines
    // The source the overlay loads the popups' documents from: the pointer over them is the bar's.
    constexpr const char* kPopupDocumentName = "top panel popup";
    // A laid out popup's markup, from its top left corner: its panel, then each piece where the layout put it.
    std::string PopupRml(const PopupLayout& layout, const BarLook& look, const PopupFaces& faces);
    constexpr const char* kSearchClass = "search"; // a pop-out's text box
    // A pop-out's element holds its markup in its first child, which this writes, and its text box in its second, which
    // writing the markup again leaves with the keyboard and its text.
    void SetPopupRml(Rml::Element* popup, const std::string& rml);
    // Its text box over its row in the face, with its hint: what it holds. With none, the box hidden and emptied.
    std::string ShowPopupBox(Rml::Element* popup, const std::optional<PopupInput>& input, const PopupFace& face);
}
