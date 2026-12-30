#pragma once

#include "bar_document.h"
#include "bar_game_help.h"
#include "bar_layout.h"
#include "bar_look.h"
#include "bar_widgets.h"
#include "gpu.h"
#include "memo.h"
#include "rml_host.h"
#include "settings.h"

#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace headsup
{
    // The top bar as an RmlUi document: the widgets' content and the bar's layout are the bar's own (bar_widgets,
    // bar_layout), measured with RmlUi's fonts, and each widget is an element placed where the layout puts it.
    class RmlBar
    {
    public:
        // The room the settings window laid out the open popup's settings in last, while it shows them.
        std::optional<SettingsRoom> settingsRoom;

        // Each frame: lays out the bar, shows it in the host's bar context and tells input where everything is.
        // While the bar is off it closes its document. hidden: laid out, but not drawn. skin: the game's window art in
        // use, once it is read.
        void Update(RmlHost& host, const BarState& state, const Settings& settings, const GameSkinLook* skin,
            float screenWidth, float screenHeight, BarInput& input, bool hidden);
        // Closes the bar's document; before the host stops, and while another renderer draws the bar.
        void Close();
        void Release();
        // The most Game help's bar can cover while it is on, in back buffer pixels.
        std::optional<BarRect> HelpBarReach() const { return m_HelpReach; }
        // Where the top bar is on the screen, its under line counted, while it draws; empty while it does not.
        BarRect PanelNow() const { return m_Panel; }
        // Where the open popup's settings go on the screen while it shows them, in back buffer pixels.
        std::optional<BarRect> SettingsBody() const { return m_SettingsBody; }

    private:
        // The bar's text sizes and places follow its height, its text size setting and its shape and fonts.
        struct LinesKey
        {
            float height   = 0.0f;
            BarShape shape = BarShape::Ornate;
            float title = 0.0f, fontRatio = kDefaultFontRatio, lineSeparation = kDefaultLineSeparation;
            const char* titleFont  = nullptr; // interned by BarTitleFont and BarTextFont: one pointer per name
            const char* detailFont = nullptr;
            int helpText = kAutoBarTextSize;
            bool operator==(const LinesKey&) const = default;
        };
        struct Rows
        {
            TextRow lines;
            BarTextPlace place;
            float helpBarHeight = 0.0f; // fitted to its text, the same whatever it shows
        };
        // A widget's element and what it shows now.
        struct Shown
        {
            Rml::Element* element = nullptr;
            WidgetContent content; // as the widget gave it, which its natural width was measured from
            float natural = 0.0f; // what it shows, without its padding
            WidgetPads pads;      // the room from its edges to what it shows
            std::vector<float> columns; // a widget of cells', as measured
            bool measured = false;
            WidgetContent drawn; // as its markup was made from: the target's is cut to its room
            std::string markup;  // drawn's
            bool marked = false; // its markup is drawn's
            // The values RmlUi was last given, so each is given only when it changes.
            std::optional<float> left, width, marginLeft, marginRight, paddingLeft, paddingRight;
        };
        struct Divider
        {
            Rml::Element* element = nullptr;
            std::optional<float> left;
        };
        struct FitKey
        {
            std::string text;
            std::string_view font;
            int pixels = 0;
            long room  = 0; // in tenths of a pixel
            bool operator==(const FitKey&) const = default;
        };
        struct FaceDigit
        {
            std::string_view family;
            int pixels = 0;
            char digit = '0';
        };
        struct Widgets
        {
            std::array<WidgetContent, kPanelSlots> contents;
            std::array<bool, kPanelSlots> hasPopup{}; // a combined pill's first widget's when any of its widgets has one
            PanelGroups panel;                        // the panel as it is drawn, its widgets combined
            std::array<std::optional<WidgetText>, kPanelSlots> text; // a widget's own, where its fonts or sizes are
        };
        // The help bar's text follows the game's, its fonts and their sizes, and the room its lines and its caption
        // have beside the bag's count.
        struct HelpBarKey
        {
            StripText strip;
            std::string_view captionFont, lineFont;
            int captionPixels = 0, linePixels = 0;
            long room = 0, gap = 0; // in tenths of a pixel
            bool operator==(const HelpBarKey&) const = default;
        };
        // A popup's layout follows its content, its pin, the bar's height and its text size, which pick its sizes,
        // the room below the bar, which its cards scroll in, and the room across the screen, which shrinks it.
        struct HelpBarFit
        {
            HelpBarText text;
            float captionWidth = 0.0f, helpWidth = 0.0f;
        };
        struct PopupKey
        {
            PopupContent content;
            bool pinned     = false;
            float height    = 0.0f;
            float popupText = 0.0f;
            float room      = 0.0f;
            float least     = 0.0f;
            std::optional<SettingsRoom> settings;
            float across = 0.0f;
            size_t scrolled = 0; // the lines its cards are scrolled
            bool operator==(const PopupKey&) const = default;
        };
        // A font's line as GDI draws it, which the popups are laid out by (its height, and its ink's top and bottom
        // in it), and as RmlUi sets it: its line box's height, and how far under GDI's line top that box starts for
        // the two baselines to meet.
        struct FaceLine
        {
            std::string_view family;
            int pixels    = 0;
            float height  = 0.0f, inkTop = 0.0f, inkBottom = 0.0f;
            int rmlHeight = 0;
            float drop    = 0.0f;
        };

        const Rows& RowsFor(RmlHost& host, const BarMetrics& metrics, BarShape shape, float fontRatio, int helpText,
            const char* titleFont, const char* detailFont);
        Rows MakeRows(RmlHost& host, const BarMetrics& metrics, const char* titleFont, const char* detailFont,
            int helpText = kAutoBarTextSize);
        // The same for a widget's own text, kept for each one asked for while it is asked for.
        const Rows& OwnRowsFor(RmlHost& host, const BarMetrics& metrics, BarShape shape, float fontRatio,
            const char* titleFont, const char* detailFont);
        // The widgets with text of their own, as the document's rules, their content and their popups take it.
        void OwnText(RmlHost& host, const BarLook& look, Widgets& widgets);
        // The look a widget is measured and drawn in, and its pill's popup: the bar's, with its own text where it has some.
        static BarLook LookOf(const BarLook& look, const Widgets& widgets, int slot);
        BarLinePlace PlaceLine(RmlHost& host, const char* family, int pixels, const char* glyphs, float top);
        // Builds the document again when what it is made from changed. False when RmlUi refused it.
        bool Document(RmlHost& host, const BarLook& look, const BarTextPlace& place, const Widgets& widgets);
        BarLayout PlaceWidgets(RmlHost& host, const BarLook& look, const BarState& state, float screenWidth,
            std::optional<PanelWidget> settingsShown, Widgets& widgets);
        void ShowWidgets(const BarLook& look, const BarLayout& layout, const Widgets& widgets, const BarInput& input,
            float screenWidth);
        // Game help's own bar under the top bar, from top: where its box went (empty for none).
        // cut: its text was, so the bar has a popup with all of it.
        BarRect ShowHelpBar(RmlHost& host, const BarLook& look, const Rows& rows, const BarState& state, float top,
            float screenWidth, bool& cut);
        // Places each popup the input shows in the host's overlay, the last on top, and hides the others: where each
        // went, with its cards' tabs and the parts that scroll at their places on the screen.
        std::vector<PopupPlace> ShowPopups(RmlHost& host, const BarLook& look, const BarState& state,
            const BarLayout& layout, float screenWidth, float screenHeight, const BarInput& input, bool hidden,
            const Widgets& widgets);
        // One pill's popup, as ShowPopups places it, in its layer's document; nothing when its pill is not on the bar.
        std::optional<PopupPlace> ShowPopup(RmlHost& host, const BarLook& look, const BarState& state,
            const BarLayout& layout, float screenWidth, float screenHeight, const BarInput& input, bool hidden,
            const Widgets& widgets, PanelWidget open, PopupLayer layer);
        // The tip of the cell under the pointer (BarInput::Tip) over every popup, in its popup's look; hidden with none.
        void ShowTip(RmlHost& host, const BarLook& look, const Widgets& widgets, const BarInput& input, float screenWidth,
            float screenHeight, bool hidden);
        bool PopupDocumentFor(RmlHost& host, const BarLook& look, const Widgets& widgets);
        // A look's popup faces, as RmlUi sets them.
        PopupFaces FacesOf(RmlHost& host, const BarLook& look);
        void ClosePopup();
        // What was measured and marked in the look before, done again in the new one: its style was swapped in place.
        void ForgetLooks();
        const FaceLine& FaceLineOf(RmlHost& host, const char* family, int pixels);

        float Width(RmlHost& host, const std::string& text, const TextFace& face) const;
        float SpansWidth(RmlHost& host, const std::vector<Span>& spans, const TextFace& face) const;
        // The room a widget's line takes: its width with every figure as wide as the font's widest, so a clock or a
        // counter ticking does not move the widgets beside it.
        float SteadyWidth(RmlHost& host, std::vector<Span> spans, const TextFace& face);
        char WidestDigitOf(RmlHost& host, const TextFace& face);
        const std::string& Fitted(RmlHost& host, Memo<FitKey, std::string>& memo, std::string text, const TextFace& face,
            float room);

        GdiText m_Gdi; // the bar's text rows are sized by GDI's ink, as the bar drawn with it is
        Memo<LinesKey, Rows> m_Rows;
        std::vector<std::pair<LinesKey, Rows>> m_OwnRows, m_OwnRowsBefore; // this frame's, and the last frame's
        Rml::ElementDocument* m_Document = nullptr;
        std::string m_DocumentText, m_StyleText, m_StripSource; // the document's markup and style, and its strip image
        bool m_Visible = false;
        std::array<Shown, kPanelSlots> m_Shown;
        std::array<Divider, kDividerCount> m_Dividers;
        Rml::Element* m_RightCap = nullptr;
        std::optional<float> m_RightCapLeft;
        Rml::Element* m_PanelBox = nullptr;
        std::optional<float> m_PanelLeft, m_PanelTop, m_PanelWidth;
        Rml::Element* m_Help = nullptr;
        // What the help bar's markup was made from, with Background.
        std::optional<std::pair<HelpBarParts, bool>> m_HelpDrawn;
        Memo<HelpBarKey, HelpBarFit> m_HelpBar;
        // The popups' documents, by PopupLayer.
        std::array<Rml::ElementDocument*, kPopupLayers> m_PopupDocuments{};
        std::string m_PopupStyleText;
        // Each pill's popup, by its first widget's SlotOf.
        struct Popup
        {
            Rml::Element* element = nullptr;                   // the one of elements in use
            std::array<Rml::Element*, kPopupLayers> elements{}; // in each of m_PopupDocuments, made as needed
            bool marked = false; // its markup is the layout's
            std::optional<float> left, top, width, height;
            std::optional<bool> rises;
            Memo<PopupKey, FittedPopup> layout;
            BarMetrics sized{}; // the metrics layout was fitted at
            // The widest it has been since it opened, which it keeps as its text changes with the time; its content's,
            // its settings' (settings) or its preview's beside them (preview), apart.
            bool shown = false, settings = false;
            SettingsPreview preview = SettingsPreview::None;
            float widest = 0.0f;
            std::optional<float> keptX; // where across it opened under its widget, which it keeps while open
            // At each text size it was laid out at, each popup font's widths of the texts it measured, its figures at
            // the font's widest digit.
            std::map<float, std::array<std::unordered_map<std::string, float>, kPopupFontCount>> widths;
        };
        std::array<Popup, kPanelSlots> m_Popups;
        // A text measured in a popup's look, sized, with its cache: figures at the font's widest digit, so a popup does
        // not change its width as its times tick.
        TextSize MeasureIn(RmlHost& host, Popup& popup, const BarLook& sized, const Span& span, PopupFont font);
        // A tip follows its popup, its lines, its text size and the room down the screen, which it wraps in.
        struct TipKey
        {
            PanelWidget pill;
            std::vector<std::vector<Span>> lines;
            float popupText = 0.0f, room = 0.0f;
            bool operator==(const TipKey&) const = default;
        };
        struct Tip
        {
            Rml::Element* element = nullptr; // in the popups' document over the settings, made on first use
            Memo<TipKey, PopupLayout> layout;
            std::optional<float> left, top, width, height;
        };
        Tip m_Tip;
        std::vector<FaceLine> m_FaceLines;
        Memo<FitKey, std::string> m_TitleFit, m_SubtitleFit;
        std::vector<FaceDigit> m_WidestDigits;
        std::optional<BarRect> m_HelpReach;
        BarRect m_Panel;
        std::optional<BarRect> m_SettingsBody;
    };
}
