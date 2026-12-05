#include "menu_window.h"

#include "argb.h"
#include "bar_document.h"
#include "form.h"
#include "markup.h"
#include "menu_sizes.h"
#include "rml_pure.h"

#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/StyleSheetContainer.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace headsup
{
    namespace
    {
        constexpr const char* kSource       = "game window";
        constexpr const char* kBodyId       = "game-window"; // whose rules outweigh the settings window's own on an id
        constexpr const char* kPaneId       = "pane-";
        // Classes of their own: the settings window's row and column spread their parts apart.
        constexpr const char* kRowClass     = "game-row";
        constexpr const char* kColumnClass  = "game-column";
        constexpr const char* kAsideClass   = "game-aside";
        constexpr const char* kBoxClass     = "game-box";
        constexpr const char* kBareClass    = "bare";    // a box with no ground or edge
        constexpr const char* kBoxArtClass  = "box-art"; // a box's art, as the window's kMenuArtId
        constexpr const char* kBarBoxId     = "game-bar-box";
        constexpr const char* kHeadId       = "game-head";
        constexpr const char* kTopTabsClass = "tabs"; // a title bar holding the tabs
        constexpr const char* kTitleId      = "title"; // the settings window's, whose look it takes
        constexpr const char* kCogPicture   = "cog-picture";
        constexpr const char* kTabAttribute = "tab";
        constexpr const char* kTabClass     = "tab";
        constexpr const char* kListClass    = "list";
        constexpr const char* kEntryClass   = "entry";
        constexpr const char* kTextClass    = "text";
        constexpr const char* kDimClass     = "dim";
        constexpr const char* kBoldClass    = "bold";
        constexpr const char* kFillClass    = "fill"; // an entry's first cell
        constexpr const char* kCellClass    = "cell"; // and the rest
        constexpr const char* kArrowsClass  = "arrows"; // a key box, which takes the arrows
        constexpr const char* kKeysClass    = "keys"; // a key box
        constexpr const char* kClearableClass = "clearable", *kFilledClass = "filled"; // around a clearable box, and while it holds text
        constexpr const char* kHintAttribute = "hint"; // a text box's own hint, before a suffix
        constexpr const char* kPictureAttribute = "picture"; // its source, drawn by a decorator once its row is near the view
        constexpr const char* kSourceAttribute  = "src";
        constexpr const char* kDetailsAttribute = "details";
        constexpr const char* kPressAttribute   = "press"; // what a click on it presses
        constexpr const char* kLookAttribute    = "look"; // an entry's look, which a new one replaces
        constexpr const char* kMarkClass        = "drawn"; // a drawn mark, and kMarkClass-<n> its kind
        constexpr const char* kStarWord         = "star";  // after a starred entry's id, its star's press
        constexpr const char* kRowsAttribute    = "rows"; // a list's, when not kGameListRows
        // In ems of the window's text.
        constexpr float kWidth       = 34.0f;
        constexpr float kHeadHeight  = 2.4f; // the title's row, with the cog and the close button in its corner
        constexpr float kTitleSize   = 1.3f; // smaller than the settings window's
        constexpr float kTopTabSize  = 1.1f; // a tab's text in the title bar, in a title's place
        constexpr float kListWidth   = 14.0f;
        constexpr float kEntryHeight = 1.8f;
        constexpr float kEntryGap    = 0.25f; // around a list's entries
        constexpr float kEntryPad    = 0.6f;  // an entry's text from its sides
        constexpr float kCogShare    = 0.7f;  // the cog's picture, of its button
        constexpr float kPictureSide = 1.5f;  // a square a little under the entry's height
        constexpr float kLeadWidth   = 2.2f;  // four digits
        constexpr float kClearSide   = 1.2f;  // a clearable box's cross, as wide as the room kept for it
        // The rows in view, part-shown ones too, and one more get their pictures at once; each frame gives as many more,
        // nearest them first, so textures never load in a burst. Drawn by a decorator: setting an <img>'s source lays the
        // whole window out again.
        constexpr int kRowsPictured  = 2; // past those a list shows
        constexpr int kPicturesAhead = kGameListRows + kRowsPictured;
        // The selection: its ground this many pixels wider whatever its width (a share of a wide button's ran past the
        // window), its text made bold by a copy of itself a pixel to the right, as each font is loaded in one weight.
        // Text drawn larger or edged by half a pixel is blurred.
        constexpr float kSelectedGrowth = 8.0f;
        constexpr int kBoldShift        = 1; // pixels

        // The selection's ground: the soft accent laid over a control's own, which the soft accent alone would darken.
        uint32_t LitGround(const MenuColors& c)
        {
            const float share = static_cast<float>(Channel(c.accentSoft, kAlphaShift)) / static_cast<float>(kOpaqueAlpha);
            const auto mixed  = [&](int shift) {
                const auto under = static_cast<float>(Channel(c.control, shift)), over = static_cast<float>(Channel(c.accentSoft, shift));
                return static_cast<uint8_t>(std::lround(under + (over - under) * share));
            };
            return Opaque(mixed(kRedShift), mixed(kGreenShift), mixed(kBlueShift));
        }

        // As tall as its rows and the gap above each, the last entry's own gap under it.
        float ListTall(int rows, int pixels)
        {
            return (kEntryGap + static_cast<float>(rows) * (kEntryHeight + kEntryGap)) * static_cast<float>(pixels) + 2.0f * kGameListEdge;
        }
        int RowsOf(const Rml::Element* list) { return list->GetAttribute<int>(kRowsAttribute, kGameListRows); }
        // The lists of other rows than the style's, inside an element.
        void SizeLists(Rml::Element* within, int pixels)
        {
            Rml::ElementList lists;
            within->GetElementsByClassName(lists, kListClass);
            for (Rml::Element* list : lists)
                if (list->HasAttribute(kRowsAttribute)) list->SetProperty(Rml::PropertyId::Height, Rml::Property(ListTall(RowsOf(list), pixels), Rml::Unit::PX));
        }

        std::string GroundRml() { return std::string("<div class=\"") + kGameGroundClass + "\"></div>"; }

        // An entry's picture, after its ground and its lead; none without one.
        Rml::Element* PictureIn(Rml::Element* entry)
        {
            for (int i = 1; i < std::min(entry->GetNumChildren(), 3); ++i)
                if (Rml::Element* child = entry->GetChild(i); child->IsClassSet(kGamePictureClass)) return child;
            return nullptr;
        }
        bool Drawn(Rml::Element* picture) { return picture->GetLocalProperty(Rml::PropertyId::Decorator) != nullptr; }

        // Text made bold by a copy of itself a pixel to the right, in its color.
        std::string Bold(uint32_t color) { return "font-effect:shadow(" + Px(static_cast<float>(kBoldShift)) + " 0px " + RcssColor(color) + ");"; }

        std::string CogFor(const MenuLook& look)
        {
            return CogSource(look.colors.muted, static_cast<int>(std::lround(kCogShare * kFrame * static_cast<float>(look.fontPixels))));
        }

        std::string GameWindowStyle(const MenuLook& look)
        {
            const MenuColors& c    = look.colors;
            const auto pixels      = static_cast<float>(look.fontPixels);
            const std::string close = std::string("#") + kMenuCloseId, cog = std::string("#") + kGameCogId;
            std::string css = MenuStyle(look);
            css += "body{width:" + Em(kWidth) + ";height:auto;min-width:0px;min-height:0px;padding:" + Em(kGutter) + ";font-size:" +
                   Px(pixels) + ";}";
            // The head reaches the window's top and sides, so the whole title bar but its controls drags it.
            css += std::string("#") + kHeadId + "{height:" + Em(kHeadHeight) + ";margin:" + Em(-kGutter) + " " + Em(-kGutter) + " 0px;padding:" + Em(kGutter) + " " +
                   Em(kGutter) + " 0px;}";
            css += std::string("#") + kTitleId + "{font-size:" + Em(kTitleSize) + ";}";
            // Tabs in the title bar stop short of the cog and the close button, and the content stands under them as a row's
            // parts stand apart. In a title's place, they are bold and a little larger, as tall as others.
            css += std::string("#") + kHeadId + " .tab-row{margin-right:" + Em(2.0f * (kFrame + kControlGap)) + ";}#" + kHeadId + " .tab-rule{margin-bottom:0px;}";
            css += std::string("#") + kHeadId + "." + kTopTabsClass + "{height:" + Em(kTabHeight + kControlGap) + ";}";
            const std::string topTab = std::string("#") + kHeadId + " ." + kTabClass;
            css += topTab + "{font-size:" + Em(kTopTabSize) + ";height:" + Em(kTabHeight / kTopTabSize) + ";" + Bold(c.muted) + "}" + topTab + "." + kPickedClass +
                   "{" + Bold(OnAccent(c)) + "}";
            css += cog + "{position:absolute;right:" + Em(kGutter + kFrame + kControlGap) + ";top:" + Em(kGutter) + ";width:" +
                   Em(kFrame) + ";height:" + Em(kFrame) + ";border-radius:" + Em(kFrame / 2.0f) + ";background-color:" +
                   RcssColor(c.control) + ";}";
            css += cog + ":hover{background-color:" + RcssColor(c.hover) + ";}";
            const float picture = kCogShare * kFrame;
            css += cog + " img{position:absolute;left:50%;top:50%;width:" + Em(picture) + ";height:" + Em(picture) + ";margin-left:" +
                   Em(-picture / 2.0f) + ";margin-top:" + Em(-picture / 2.0f) + ";}";
            // A tab's parts stand together in the middle.
            css += std::string(".") + kGamePaneClass + "{display:flex;flex-direction:column;align-items:center;}";
            css += std::string(".") + kGamePaneClass + "." + kHiddenClass + "{display:none;}";
            css += std::string(".") + kRowClass + "{display:flex;flex-direction:row;align-items:flex-start;gap:" + Em(kControlGap) + ";}";
            css += std::string(".") + kColumnClass + "{display:flex;flex-direction:column;gap:" + Em(kControlGap) + ";}";
            const float listTall = ListTall(kGameListRows, look.fontPixels);
            // Either side of a list's entries, the room a grown one takes.
            const std::string side = Px(kEntryGap * pixels + kSelectedGrowth / 2.0f);
            css += std::string(".") + kListClass + "{box-sizing:border-box;width:" + Px(kListWidth * pixels + kSelectedGrowth) + ";height:" +
                   Px(listTall) + ";max-height:none;overflow-y:auto;padding:" + Em(kEntryGap) + " " + side + " 0px " + side + ";background-color:" +
                   RcssColor(c.inset) + ";border:" + Px(kGameListEdge) + " " + RcssColor(c.border) + ";border-radius:" + Em(kRadius) + ";}";
            css += std::string(".") + kGameTitledClass + "{background-color:" + RcssColor(c.inset) + ";border:" + Px(kGameListEdge) + " " + RcssColor(c.border) +
                   ";border-radius:" + Em(kRadius) + ";}." + kGameTitledClass + " > ." + kListClass + "{background-color:transparent;border-color:transparent;}." +
                   kGameTitledClass + " > ." + kTextClass + "{padding:0px " + Px(kGameListEdge + kEntryGap * pixels + kSelectedGrowth / 2.0f + kEntryPad * pixels) + ";}";
            css += std::string(".") + kEntryClass + "{display:flex;box-sizing:border-box;height:" + Em(kEntryHeight) + ";margin-bottom:" + Em(kEntryGap) + ";padding:0px " +
                   Em(kEntryPad) + ";line-height:" + Em(kEntryHeight) + ";white-space:nowrap;border-radius:" + Em(kRadius) +
                   ";background-color:" + RcssColor(c.control) + ";}";
            css += std::string(".") + kEntryClass + ":hover{background-color:" + RcssColor(c.hover) + ";}";
            css += std::string(".") + kFillClass + "{flex:1 1 auto;overflow:hidden;text-overflow:ellipsis;}";
            css += std::string(".") + kCellClass + "{flex:0 0 auto;margin-left:" + Em(kControlGap) + ";}";
            css += std::string(".") + kGamePictureClass + "{flex:0 0 auto;align-self:center;width:" + Em(kPictureSide) + ";height:" + Em(kPictureSide) +
                   ";margin-right:" + Em(kControlGap) + ";}";
            css += std::string(".") + kGameLeadClass + "{flex:0 0 " + Em(kLeadWidth) + ";margin-right:" + Em(kControlGap) +
                   ";text-align:center;" + Bold(c.text) + "}";
            const int markPixels = static_cast<int>(std::lround(kGameMarkSide * pixels));
            const auto drawn = [&](DrawnMark mark, uint32_t color) { return "decorator:image(\"" + DrawnMarkSource(mark, color, markPixels) + "\");"; };
            const std::string markBox = "width:" + Em(kGameMarkSide) + ";height:" + Em(kGameMarkSide) + ";";
            css += std::string(".") + kMarkClass + "{display:inline-block;vertical-align:middle;" + markBox + "}";
            for (int mark = 0; mark < kDrawnMarkCount; ++mark)
                css += std::string(".") + kMarkClass + "-" + std::to_string(mark) + "{" + drawn(static_cast<DrawnMark>(mark), c.text) + "}";
            css += std::string(".") + kGameStarClass + "{flex:0 0 auto;align-self:center;margin-left:" + Em(kControlGap) + ";" + markBox +
                   drawn(DrawnMark::StarOutline, c.muted) + "}";
            css += std::string(".") + kGameStarClass + "." + kGameStarOnClass + "{" + drawn(DrawnMark::Star, c.accent) + "}";
            css += std::string(".") + kGameStarClass + ":hover{" + drawn(DrawnMark::Star, c.text) + "}";
            const std::string clear = std::string(".") + kClearableClass + " ." + kGameClearClass;
            css += std::string(".") + kClearableClass + "{position:relative;}." + kClearableClass + " input{display:block;padding-left:" + Em(kEntryPad + kClearSide) +
                   ";}";
            // A text box's line lifted as a button's is, so its capitals stand in its middle.
            const std::string textLine = Px(kFrame * pixels - 2.0f * (kTextBoxBorder + static_cast<float>(look.textLift)));
            css += std::string("#") + kBodyId + " input.text{line-height:" + textLine + ";}";
            css += clear + "{position:absolute;left:" + Em(kEntryPad / 2.0f) + ";top:50%;width:" + Em(kClearSide) + ";height:" + Em(kClearSide) +
                   ";margin-top:" + Em(-kClearSide / 2.0f) + ";visibility:hidden;}";
            css += std::string(".") + kClearableClass + "." + kFilledClass + " ." + kGameClearClass + "{visibility:visible;}";
            const std::string suffix = std::string(".") + kClearableClass + " ." + kGameSuffixClass;
            css += suffix + "{position:absolute;top:" + Px(kTextBoxBorder) + ";white-space:nowrap;overflow:hidden;pointer-events:none;visibility:hidden;color:" +
                   RcssColor(c.muted) + ";line-height:" + textLine + ";}";
            css += std::string(".") + kClearableClass + "." + kFilledClass + " ." + kGameSuffixClass + "{visibility:visible;}";
            css += clear + ":hover .cross{background-color:" + RcssColor(c.text) + ";}";
            css += std::string(".") + kKeysClass + "{caret-color:transparent;}";
            css += std::string(".") + kTextClass + "{color:" + RcssColor(c.label) + ";}." + kTextClass + "." + kBoldClass + "{" + Bold(c.label) + "}";
            // A box in the window's own look, as padded; a bare one is its parts alone.
            css += WindowFrameRules(look, std::string(".") + kBoxClass, std::string(".") + kBoxArtClass);
            css += std::string(".") + kBoxClass + "{position:relative;z-index:0;box-sizing:border-box;padding:" + Em(kGutter) + ";}." + kBoxClass + "." + kBareClass +
                   "{padding:0px;border-width:0px;background-color:transparent;decorator:none;}";
            // An aside stands where it would in the markup, but past the window's right edge.
            css += std::string(".") + kAsideClass + "{position:absolute;left:100%;margin-left:" + Em(kControlGap) + ";display:flex;flex-direction:column;gap:" +
                   Em(kControlGap) + ";}";
            // The bar: a box just under the window, its edges in line with the window's.
            const std::string edge = Px(-WindowEdgePixels(look));
            css += std::string("#") + kBarBoxId + "{position:absolute;left:" + edge + ";right:" + edge + ";top:100%;margin-top:" + Em(kControlGap) + ";}#" +
                   kGameBarId + "{line-height:" + Em(kFrame) + ";color:" + RcssColor(c.muted) + ";}";
            // Each selectable element stands over its ground, which takes its shape.
            const std::string ground = std::string(" > .") + kGameGroundClass;
            css += std::string(".") + kGameNavClass + "{position:relative;z-index:0;}";
            // Every ground is as wide as the selection's, which only lights it: sizing it on selection laid the whole window out again.
            const std::string grown = Px(-kSelectedGrowth / 2.0f);
            css += std::string(".") + kGameGroundClass + "{position:absolute;left:" + grown + ";right:" + grown + ";top:0px;height:100%;z-index:-1;pointer-events:none;}";
            css += std::string(".") + kTabClass + ground + "{left:0px;right:0px;}";
            css += cog + ground + "," + close + ground + "{top:" + grown + ";bottom:" + grown + ";height:auto;}";
            css += ".btn" + ground + "," + cog + ground + "," + close + ground + "{border-radius:" + Em(kFrame / 2.0f) + ";}";
            css += std::string(".") + kEntryClass + ground + "{border-radius:" + Em(kRadius) + ";}";
            css += std::string(".") + kTabClass + ground + "{border-radius:" + Em(kRadius) + " " + Em(kRadius) + " 0px 0px;}";
            // A text box is lit by its own look of having the keyboard, which it has while selected. Its own ground is lit
            // too, under the grown one: a transparent one would show through as it eases back to the control's.
            const std::string lit = RcssColor(LitGround(c)), selected = std::string("#") + kBodyId + " div." + kGameNavClass + "." + kGameSelClass;
            css += selected + "{background-color:" + lit + ";border-color:transparent;color:" + RcssColor(c.text) + ";" + Bold(c.text) + "}";
            css += std::string(".") + kEntryClass + "." + kDimClass + "{color:" + RcssColor(c.muted) + ";}";
            css += selected + "." + kDimClass + "{color:" + RcssColor(c.muted) + ";" + Bold(c.muted) + "}";
            css += selected + ground + "{background-color:" + lit + ";}";
            // An entry is lit by its ground alone: under a faded look its own would show as a second ground.
            css += selected + "." + kEntryClass + "{background-color:transparent;}";
            // A picked entry is lit and bold as the selection is, but not grown.
            const std::string picked = std::string("#") + kBodyId + " ." + kEntryClass + "." + kPickedClass;
            css += picked + "{background-color:" + lit + ";color:" + RcssColor(c.text) + ";" + Bold(c.text) + "}";
            css += picked + "." + kDimClass + "{color:" + RcssColor(c.muted) + ";" + Bold(c.muted) + "}";
            // Window Rounding, when set, rounds every control as it rounds the window.
            const std::string round = look.rounding ? Px(static_cast<float>(*look.rounding)) : Em(kRadius);
            css += std::string(".") + kGameRoundClass + "{border-radius:" + round + ";}";
            if (look.rounding)
            {
                std::string rounded;
                for (const std::string& part : {std::string(".btn"), std::string(".") + kEntryClass, cog, close})
                    rounded += part + "," + part + ground + ",";
                css += rounded + "." + kListClass + ",." + kGameTitledClass + ",#" + kBodyId + " input{border-radius:" + round + ";}";
                css += std::string(".") + kTabClass + ",." + kTabClass + ground + "{border-radius:" + round + " " + round + " 0px 0px;}";
            }
            return css;
        }

        // The look at a scale of its text.
        MenuLook Scaled(const MenuLook& look, float scale)
        {
            MenuLook scaled   = look;
            scaled.fontPixels = static_cast<int>(std::lround(static_cast<float>(look.fontPixels) * scale));
            scaled.textLift   = static_cast<int>(std::lround(static_cast<float>(look.textLift) * scale));
            return scaled;
        }

        // The settings window's tip in a document of its own: what it shows is laid out apart from the windows' lists.
        std::string TipStyle(const MenuLook& look)
        {
            return MenuViewStyle(look) + "body{pointer-events:none;font-size:" + Px(static_cast<float>(look.fontPixels)) + ";}#" + kMenuTipId +
                   "{position:static;}";
        }
        std::string TipRml(const MenuLook& look)
        {
            return "<rml><head><style>" + TipStyle(look) + "</style></head><body><div id=\"" + kMenuTipId + "\"></div></body></rml>";
        }

        // Where a tip goes beside what it is about: right of it with a gap, else left; from down, else ending at up.
        struct TipSides
        {
            float left, right, down, up;
        };
        Rml::Vector2f TipPlace(const TipSides& about, Rml::Vector2f size, Rml::Vector2i screen)
        {
            const float gap = kMenuTipDrop * 0.5f;
            const auto width = static_cast<float>(screen.x), height = static_cast<float>(screen.y);
            const float x = about.right + gap + size.x <= width ? about.right + gap : about.left - gap - size.x;
            const float y = about.down + size.y <= height ? about.down : about.up - size.y;
            return {std::round(std::clamp(x, 0.0f, std::max(0.0f, width - size.x))), std::round(std::clamp(y, 0.0f, std::max(0.0f, height - size.y)))};
        }

        std::string WindowRml(const GameWindowSpec& spec, const MenuLook& look)
        {
            const std::string nav = std::string(" class=\"") + kGameNavClass + "\"";
            std::string tabs;
            for (size_t i = 0; spec.tabs.size() > 1 && i < spec.tabs.size(); ++i)
                tabs += std::string("<div class=\"") + kTabClass + " " + kGameNavClass + "\" id=\"" + kGameTabId + std::to_string(i) + "\" " +
                        kTabAttribute + "=\"" + std::to_string(i) + "\">" + GroundRml() + EscapedRml(spec.tabs[i].name) + "</div>";
            if (!tabs.empty()) tabs = "<div class=\"tab-row\">" + tabs + "</div><div class=\"tab-rule\"></div>";
            // With no title, the tabs stand in the title bar in its place.
            const bool tabsOnTop = spec.title.empty();
            std::string rml = "<rml><head><style>" + GameWindowStyle(look) + spec.style + "</style></head><body id=\"" + kBodyId + "\"><div id=\"" +
                              kMenuArtId + "\">" + kArtRml + "</div><handle id=\"" + kHeadId + "\"" + (tabsOnTop ? std::string(" class=\"") + kTopTabsClass + "\" " : " ") +
                              MoveHandleAttributes() + ">" +
                              (tabsOnTop ? tabs : "<div id=\"" + std::string(kTitleId) + "\">" + EscapedRml(spec.title) + "</div>") + "</handle>";
            rml += std::string("<div id=\"") + kGameCogId + "\"" + nav + ">" + GroundRml() + "<img id=\"" + kCogPicture + "\" src=\"" +
                   CogFor(look) + "\"/></div>";
            rml += std::string("<div id=\"") + kMenuCloseId + "\"" + nav + ">" + GroundRml() +
                   "<div class=\"cross\"></div><div class=\"cross back\"></div></div>";
            if (!tabsOnTop) rml += tabs;
            for (size_t i = 0; i < spec.tabs.size(); ++i)
                rml += std::string("<div class=\"") + kGamePaneClass + "\" id=\"" + kPaneId + std::to_string(i) + "\">" + spec.tabs[i].rml + "</div>";
            rml += std::string("<div id=\"") + kBarBoxId + "\">" + GameBoxRml(std::string("<div id=\"") + kGameBarId + "\">" + spec.bar + "</div>") + "</div>";
            return rml + "</body></rml>";
        }

        // A move of the pointer, not a mouseover: one comes each update an element scrolls or opens under a pointer at rest.
        constexpr std::array kListened{Rml::EventId::Click, Rml::EventId::Mousemove, Rml::EventId::Mousedown, Rml::EventId::Dragend, Rml::EventId::Scroll};
        // A text box's keys: it keeps them from the document's bubbling listeners.
        constexpr bool kInCapture = true;

        bool IsTextBox(const Rml::Element* element) { return element != nullptr && element->GetTagName() == "input"; }

        Rml::Element* ListOf(Rml::Element* element)
        {
            for (Rml::Element* up = element->GetParentNode(); up != nullptr; up = up->GetParentNode())
                if (up->IsClassSet(kListClass)) return up;
            return nullptr;
        }

        // Scrolls the list as little as shows the entry whole, with the gap that is around each entry: the first at the
        // top shows the list's top.
        void ScrollToShow(Rml::Element* list, Rml::Element* entry)
        {
            const float gap    = entry->GetBox().GetEdge(Rml::BoxArea::Margin, Rml::BoxEdge::Bottom);
            const float scroll = list->GetScrollTop();
            const float top    = entry->GetAbsoluteOffset(Rml::BoxArea::Border).y - list->GetAbsoluteOffset(Rml::BoxArea::Padding).y + scroll;
            const float bottom = top + entry->GetBox().GetSize(Rml::BoxArea::Border).y;
            if (top - gap < scroll)
                list->SetScrollTop(top - gap);
            else if (bottom + gap > scroll + list->GetClientHeight())
                list->SetScrollTop(bottom + gap - list->GetClientHeight());
        }

        // The bar shows while it holds anything.
        void ShowBar(Rml::ElementDocument* window)
        {
            if (Rml::Element* bar = window->GetElementById(kGameBarId)) window->GetElementById(kBarBoxId)->SetClass(kHiddenClass, bar->GetNumChildren() == 0);
        }

        // A clearable box's suffix right after its text, cut off at the box's inside edge.
        void PlaceSuffix(Rml::Element* clearable, Rml::ElementFormControlInput* box)
        {
            Rml::Element* suffix = clearable->QuerySelector(std::string(".") + kGameSuffixClass);
            if (suffix == nullptr || box->GetValue().empty() || suffix->GetNumChildren() == 0) return;
            const float from  = clearable->GetAbsoluteOffset(Rml::BoxArea::Padding).x;
            const float left  = box->GetAbsoluteOffset(Rml::BoxArea::Content).x - from + static_cast<float>(Rml::ElementUtilities::GetStringWidth(box, box->GetValue()));
            const float right = box->GetAbsoluteOffset(Rml::BoxArea::Content).x - from + box->GetBox().GetSize(Rml::BoxArea::Content).x;
            const Rml::Property at(left, Rml::Unit::PX), wide(std::max(0.0f, right - left), Rml::Unit::PX);
            if (const Rml::Property* was = suffix->GetLocalProperty(Rml::PropertyId::Left); was == nullptr || *was != at)
                suffix->SetProperty(Rml::PropertyId::Left, at);
            if (const Rml::Property* was = suffix->GetLocalProperty(Rml::PropertyId::Width); was == nullptr || *was != wide)
                suffix->SetProperty(Rml::PropertyId::Width, wide);
        }

        std::vector<Rml::Element*> Selectable(Rml::Element* within)
        {
            Rml::ElementList all;
            within->QuerySelectorAll(all, std::string(".") + kGameNavClass);
            std::erase_if(all, [](Rml::Element* e) { return !e->IsVisible(true); });
            return all;
        }
    }

    std::string GameButtonRml(const std::string& id, const std::string& label, bool picked)
    {
        return std::string("<div class=\"") + kRaisedPill + " " + kGameNavClass + (picked ? std::string(" ") + kPickedClass : std::string()) +
               "\" id=\"" + id + "\">" + GroundRml() + EscapedRml(label) + "</div>";
    }

    std::string GameListRml(const std::string& id, const std::vector<GameEntry>& entries, int rows)
    {
        return std::string("<div class=\"") + kListClass + "\" id=\"" + id + "\"" +
               (rows == kGameListRows ? std::string() : std::string(" ") + kRowsAttribute + "=\"" + std::to_string(rows) + "\"") + ">" +
               GameEntriesRml(id, entries) + "</div>";
    }

    std::string GameTitledListRml(const std::string& id, const std::string& title, const std::vector<GameEntry>& entries, int rows)
    {
        return std::string("<div class=\"") + kGameTitledClass + "\">" + GameTextRml(title, {}, true) + GameListRml(id, entries, rows) + "</div>";
    }

    std::string GameEntriesRml(const std::string& listId, const std::vector<GameEntry>& entries)
    {
        std::string rml;
        for (size_t i = 0; i < entries.size(); ++i)
        {
            rml += std::string("<div class=\"") + kEntryClass + " " + kGameNavClass + (entries[i].dim ? std::string(" ") + kDimClass : std::string()) +
                   (entries[i].picked ? std::string(" ") + kPickedClass : std::string()) +
                   (entries[i].look.empty() ? std::string() : " " + entries[i].look) + "\" id=\"" + listId + "-" + std::to_string(i) + "\"" +
                   (entries[i].look.empty() ? std::string() : std::string(" ") + kLookAttribute + "=\"" + entries[i].look + "\"") +
                   (entries[i].details.empty() ? std::string() : GameDetailsAttribute(entries[i].details)) + ">" + GroundRml();
            if (entries[i].lead) rml += std::string("<div class=\"") + kGameLeadClass + "\">" + *entries[i].lead + "</div>";
            if (!entries[i].picture.empty())
                rml += std::string("<div class=\"") + kGamePictureClass + "\" " + kPictureAttribute + "=\"" + EscapedRml(entries[i].picture) + "\"></div>";
            for (size_t cell = 0; cell < entries[i].cells.size(); ++cell)
                rml += std::string("<div class=\"") + (cell == 0 ? kFillClass : kCellClass) + "\">" + EscapedRml(entries[i].cells[cell]) + "</div>";
            if (entries[i].star)
                rml += std::string("<div class=\"") + kGameStarClass + (*entries[i].star ? std::string(" ") + kGameStarOnClass : std::string()) + "\"></div>";
            rml += "</div>";
        }
        return rml;
    }

    std::string GameLookStyle(const std::string& look, uint32_t color)
    {
        // Over the selection's own text color and bold copy, as RCSS has no currentColor.
        return "." + look + "{color:" + RcssColor(color) + ";}#" + kBodyId + " div." + kGameNavClass + "." + kGameSelClass + "." + look + ",#" + kBodyId +
               " div." + kGameNavClass + "." + kPickedClass + "." + look + "{color:" + RcssColor(color) + ";" + Bold(color) + "}";
    }

    std::string GameTextBoxRml(const std::string& id, const std::string& hint, bool clearable)
    {
        const std::string box = std::string("<input type=\"text\" class=\"") + kGameNavClass + "\" id=\"" + id + "\" placeholder=\"" + EscapedRml(hint) +
                                "\" " + kHintAttribute + "=\"" + EscapedRml(hint) + "\"/>";
        // The cross and the suffix after the box, so they stand over it.
        return clearable ? std::string("<div class=\"") + kClearableClass + "\">" + box + "<div class=\"" + kGameClearClass +
                               "\"><div class=\"cross\"></div><div class=\"cross back\"></div></div><div class=\"" + kGameSuffixClass + "\"></div></div>"
                         : box;
    }

    std::string GameKeysRml(const std::string& id)
    {
        return std::string("<input type=\"text\" maxlength=\"0\" class=\"") + kGameNavClass + " " + kArrowsClass + " " + kKeysClass + "\" id=\"" + id + "\"/>";
    }

    std::string TypedPress(const std::string& id, char key)
    {
        return id + ":" + (key == kGameBackspace ? std::string("Backspace") : key == kGameTab ? std::string("Tab") : key == ' ' ? std::string("Space") : std::string(1, key));
    }

    std::string GameDetailsAttribute(const std::string& details)
    {
        return std::string(" ") + kDetailsAttribute + "=\"" + EscapedRml(details) + "\"";
    }

    std::string GamePressAttribute(const std::string& press) { return std::string(" ") + kPressAttribute + "=\"" + EscapedRml(press) + "\""; }

    std::string ArrowPress(const std::string& id, MenuAction arrow) { return id + ":" + MenuActionName(arrow); }
    std::string StarPress(const std::string& entry) { return entry + ":" + kStarWord; }
    std::string GameMarkRml(DrawnMark mark)
    {
        return std::string("<div class=\"") + kMarkClass + " " + kMarkClass + "-" + std::to_string(static_cast<int>(mark)) + "\"></div>";
    }

    std::string GameAsideRml(const std::string& rml) { return std::string("<div class=\"") + kAsideClass + "\">" + rml + "</div>"; }
    std::string GameBoxRml(const std::string& rml, bool ground)
    {
        if (!ground) return std::string("<div class=\"") + kBoxClass + " " + kBareClass + "\">" + rml + "</div>";
        return std::string("<div class=\"") + kBoxClass + "\"><div class=\"" + kBoxArtClass + "\">" + kArtRml + "</div>" + rml + "</div>";
    }
    std::string GameRowRml(const std::string& rml) { return std::string("<div class=\"") + kRowClass + "\">" + rml + "</div>"; }
    std::string GameColumnRml(const std::string& rml) { return std::string("<div class=\"") + kColumnClass + "\">" + rml + "</div>"; }
    std::string GameTextRml(const std::string& text, const std::string& id, bool bold)
    {
        return std::string("<div class=\"") + kTextClass + (bold ? std::string(" ") + kBoldClass : std::string()) + "\"" +
               (id.empty() ? std::string() : " id=\"" + id + "\"") + ">" + EscapedRml(text) + "</div>";
    }

    void GameWindows::Update(Rml::Context* context, const MenuLook& look, const std::vector<WindowPlace>& places)
    {
        // Another context: the one the windows were in is gone, and they with it.
        if (context != m_Context)
        {
            m_Open.clear();
            LetGoOfPictures();
            m_Tip = nullptr;
            m_TipShown.clear();
            m_TipUp = false;
        }
        m_Context = context;
        m_Places  = places;
        if (m_Look != look)
        {
            m_Look = look;
            for (Window& window : m_Open)
                Restyle(window);
            if (m_Tip != nullptr) m_Tip->SetStyleSheetContainer(Rml::Factory::InstanceStyleSheetString(TipStyle(Scaled(look, m_TipScale))));
        }
        int ahead = kPicturesAhead;
        for (Window& window : m_Open)
        {
            ShowPictures(window, ahead);
            Rml::ElementList clearables;
            window.document->GetElementsByClassName(clearables, kClearableClass);
            for (Rml::Element* clearable : clearables)
                if (auto* box = rmlui_dynamic_cast<Rml::ElementFormControlInput*>(clearable->GetChild(0)))
                {
                    clearable->SetClass(kFilledClass, !box->GetValue().empty());
                    PlaceSuffix(clearable, box);
                }
        }
        ShowTip();
    }

    void GameWindows::ShowTip()
    {
        // What the pointer is over first, then what the keys chose in the newest window.
        Rml::Element* over = m_Context->GetHoverElement();
        while (over != nullptr && !over->HasAttribute(kDetailsAttribute) && !over->HasAttribute(kMenuTipAttribute))
            over = over->GetParentNode();
        if (over != nullptr && std::none_of(m_Open.begin(), m_Open.end(), [&](const Window& w) { return w.document == over->GetOwnerDocument(); }))
            over = nullptr;
        Rml::Element* chosen = over == nullptr && !m_Open.empty() && m_Open.back().byKeys ? m_Open.back().selected : nullptr;
        Rml::Element* about  = over != nullptr ? over : chosen;
        const std::string details = about == nullptr                         ? std::string()
                                    : about->HasAttribute(kDetailsAttribute) ? about->GetAttribute<Rml::String>(kDetailsAttribute, "")
                                                                             : TipMarkup(about->GetAttribute<Rml::String>(kMenuTipTitleAttribute, ""),
                                                                                   about->GetAttribute<Rml::String>(kMenuTipAttribute, ""));
        m_Detailed.reset();
        if (details.empty()) return HideTip();
        const Window& window = *std::find_if(m_Open.begin(), m_Open.end(), [&](const Window& w) { return w.document == about->GetOwnerDocument(); });
        if (window.detailsElsewhere && about->HasAttribute(kDetailsAttribute))
        {
            m_Detailed = GameDetailed{details, over != nullptr};
            return HideTip();
        }
        const float scale = window.tipScale;
        if (m_Tip == nullptr && (m_Tip = m_Context->LoadDocumentFromMemory(TipRml(Scaled(*m_Look, scale)), kSource)) == nullptr) return;
        if (scale != std::exchange(m_TipScale, scale))
        {
            m_Tip->SetStyleSheetContainer(Rml::Factory::InstanceStyleSheetString(TipStyle(Scaled(*m_Look, scale))));
            m_TipShown.clear();
        }
        Rml::Element* tip = m_Tip->GetElementById(kMenuTipId);
        if (details != m_TipShown)
        {
            // Measured at the screen's corner, where it has all the room it may take.
            m_Tip->SetProperty(Rml::PropertyId::Left, Rml::Property(0.0f, Rml::Unit::PX));
            m_Tip->SetProperty(Rml::PropertyId::Top, Rml::Property(0.0f, Rml::Unit::PX));
            tip->SetInnerRML(details);
            m_Tip->UpdateDocument();
            m_TipShown = details;
            m_TipAt.reset();
        }
        TipSides sides{m_Pointer.x, m_Pointer.x, m_Pointer.y + kMenuTipDrop, m_Pointer.y - kMenuTipDrop * 0.5f};
        if (over == nullptr)
        {
            // Laid out where it stands now: a window placed this frame is laid out there only at the context's update.
            // Beside the window, level with what was chosen: beside the entry, it would cover the buttons next to its list.
            Rml::ElementDocument* window = chosen->GetOwnerDocument();
            window->UpdateDocument();
            const float y = chosen->GetAbsoluteOffset(Rml::BoxArea::Border).y, x = window->GetAbsoluteOffset(Rml::BoxArea::Border).x;
            sides = {x, x + window->GetBox().GetSize(Rml::BoxArea::Border).x, y, y + chosen->GetBox().GetSize(Rml::BoxArea::Border).y};
            Rml::ElementList asides; // past them too, as they stand beside it
            window->GetElementsByClassName(asides, kAsideClass);
            for (Rml::Element* aside : asides)
                if (aside->IsVisible(true))
                    sides.right = std::max(sides.right, aside->GetAbsoluteOffset(Rml::BoxArea::Border).x + aside->GetBox().GetSize(Rml::BoxArea::Border).x);
        }
        const Rml::Vector2f at = TipPlace(sides, tip->GetBox().GetSize(Rml::BoxArea::Border), m_Context->GetDimensions());
        if (at != m_TipAt)
        {
            m_Tip->SetProperty(Rml::PropertyId::Left, Rml::Property(at.x, Rml::Unit::PX));
            m_Tip->SetProperty(Rml::PropertyId::Top, Rml::Property(at.y, Rml::Unit::PX));
            m_TipAt = at;
        }
        if (!std::exchange(m_TipUp, true)) m_Tip->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    }

    void GameWindows::HideTip()
    {
        if (m_Tip != nullptr && std::exchange(m_TipUp, false)) m_Tip->Hide();
    }

    void GameWindows::Restyle(Window& window) const
    {
        const MenuLook look = Scaled(*m_Look, window.scale);
        window.document->SetStyleSheetContainer(Rml::Factory::InstanceStyleSheetString(GameWindowStyle(look) + window.style));
        if (Rml::Element* picture = window.document->GetElementById(kCogPicture)) picture->SetAttribute(kSourceAttribute, CogFor(look));
        SizeLists(window.document, look.fontPixels);
        window.picturesDue = true;
    }

    void GameWindows::ShowPictures(Window& window, int& ahead)
    {
        if (!std::exchange(window.picturesDue, false)) return;
        // Every entry stands at the same pitch from the list's top.
        const float pitch = (kEntryHeight + kEntryGap) * static_cast<float>(Scaled(*m_Look, window.scale).fontPixels);
        Rml::ElementList lists;
        window.document->GetElementsByClassName(lists, kListClass);
        const auto view = [&](Rml::Element* list) {
            const int first = std::min(static_cast<int>(list->GetScrollTop() / pitch), list->GetNumChildren());
            return std::pair(first, std::min(first + RowsOf(list) + kRowsPictured, list->GetNumChildren()));
        };
        for (Rml::Element* list : lists)
            for (auto [row, end] = view(list); row < end; ++row)
                if (Rml::Element* picture = PictureIn(list->GetChild(row))) Draw(picture);
        for (Rml::Element* list : lists)
        {
            const auto [first, end] = view(list);
            const int rows = list->GetNumChildren();
            for (int away = 0; end + away < rows || first - away > 0; ++away)
                for (const int row : {end + away, first - 1 - away})
                {
                    Rml::Element* picture = row >= 0 && row < rows ? PictureIn(list->GetChild(row)) : nullptr;
                    if (picture == nullptr || Drawn(picture)) continue;
                    // Ahead of the view only while there is room to keep them, or they would push out what is shown.
                    if (m_Pictures.size() >= kGamePicturesKept) return;
                    if (ahead == 0)
                    {
                        window.picturesDue = true;
                        return;
                    }
                    --ahead;
                    Draw(picture);
                }
        }
    }

    void GameWindows::Draw(Rml::Element* picture)
    {
        const std::string source = picture->GetAttribute<Rml::String>(kPictureAttribute, "");
        if (!Drawn(picture)) picture->SetProperty("decorator", "image(\"" + source + "\")");
        std::erase(m_Pictures, source);
        m_Pictures.push_back(source);
        if (m_Pictures.size() > kGamePicturesKept) LetGo(std::string(m_Pictures.front()));
    }

    void GameWindows::LetGo(const std::string& source)
    {
        // RmlUi would load it again for anything still drawing it.
        for (Window& window : m_Open)
        {
            Rml::ElementList pictures;
            window.document->GetElementsByClassName(pictures, kGamePictureClass);
            for (Rml::Element* picture : pictures)
                if (Drawn(picture) && picture->GetAttribute<Rml::String>(kPictureAttribute, "") == source)
                {
                    picture->RemoveProperty(Rml::PropertyId::Decorator);
                    window.picturesDue = true;
                }
        }
        Rml::ReleaseTexture(source);
        std::erase(m_Pictures, source);
    }

    void GameWindows::LetGoOfPictures()
    {
        for (const std::string& source : m_Pictures)
            Rml::ReleaseTexture(source);
        m_Pictures.clear();
    }

    bool GameWindows::Open(const GameWindowSpec& spec, const std::string& parent)
    {
        if (m_Context == nullptr || !m_Look || IsOpen(spec.id) || (!parent.empty() && !IsOpen(parent))) return false;
        Rml::ElementDocument* document = m_Context->LoadDocumentFromMemory(WindowRml(spec, Scaled(*m_Look, spec.scale)), kSource);
        if (document == nullptr) return false;
        SizeLists(document, Scaled(*m_Look, spec.scale).fontPixels);
        for (const Rml::EventId id : kListened)
            document->AddEventListener(id, this);
        document->AddEventListener(Rml::EventId::Keydown, this, kInCapture);
        ShowBar(document);
        document->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        m_Open.push_back({spec.id, parent, spec.settingsPage, spec.settingsCard, spec.style, document, spec.tabs.size(), 0, nullptr, false, spec.ownsCancel,
            true, spec.scale, spec.tipScale, spec.repeat, spec.detailsElsewhere});
        PullToFront();
        // Measured as it shows its first tab alone.
        ShowTab(m_Open.back(), 0, true);
        const Rml::Vector2f size   = document->GetBox().GetSize(Rml::BoxArea::Border);
        const Rml::Vector2i screen = m_Context->GetDimensions();
        Rml::Vector2f at{std::round((static_cast<float>(screen.x) - size.x) / 2.0f), std::round((static_cast<float>(screen.y) - size.y) / 2.0f)};
        const auto place = std::find_if(m_Places.begin(), m_Places.end(), [&](const WindowPlace& p) { return p.name == spec.id; });
        if (place != m_Places.end())
        {
            const auto [x, y] = KeptOnScreen(place->x, place->y, static_cast<int>(std::lround(size.x)), static_cast<int>(std::lround(size.y)),
                screen.x, screen.y);
            at = {static_cast<float>(x), static_cast<float>(y)};
        }
        document->SetProperty(Rml::PropertyId::Left, Rml::Property(at.x, Rml::Unit::PX));
        document->SetProperty(Rml::PropertyId::Top, Rml::Property(at.y, Rml::Unit::PX));
        return true;
    }

    void GameWindows::Close(const std::string& id)
    {
        // A sub-window opens after its parent, so one pass finds every window under this one.
        std::vector<std::string> closing{id};
        for (auto at = m_Open.begin(); at != m_Open.end();)
        {
            if (at->id != id && std::find(closing.begin(), closing.end(), at->parent) == closing.end())
            {
                ++at;
                continue;
            }
            closing.push_back(at->id);
            for (const Rml::EventId event : kListened)
                at->document->RemoveEventListener(event, this);
            at->document->RemoveEventListener(Rml::EventId::Keydown, this, kInCapture);
            at->document->Close();
            at = m_Open.erase(at);
        }
        HideTip();
    }

    void GameWindows::Close()
    {
        while (!m_Open.empty())
            Close(std::string(m_Open.front().id));
        LetGoOfPictures();
        if (m_Tip != nullptr) m_Tip->Close();
        m_Tip = nullptr;
        m_TipShown.clear();
        m_TipUp = false;
    }

    bool GameWindows::Act(MenuAction action, bool held)
    {
        if (m_Open.empty()) return false;
        Window& window = m_Open.back();
        switch (action)
        {
        case MenuAction::Up:
        case MenuAction::Down:
        case MenuAction::Left:
        case MenuAction::Right: Move(window, action, held); break;
        case MenuAction::Confirm:
            if (window.selected != nullptr) Activate(window, window.selected);
            break;
        case MenuAction::Cancel:
            if (window.ownsCancel)
                m_Pressed.push_back(kGameCancelId);
            else
                Close(std::string(window.id));
            break;
        case MenuAction::TabLeft:
            if (window.tab > 0) ShowTab(window, window.tab - 1, true);
            break;
        case MenuAction::TabRight:
            if (window.tab + 1 < window.tabs) ShowTab(window, window.tab + 1, true);
            break;
        case MenuAction::PageUp:
        case MenuAction::PageDown: Page(window, action == MenuAction::PageDown); break;
        case MenuAction::None: break;
        }
        return true;
    }

    // Out of line: GCC warns of the optional's string read uninitialized where this is inlined.
    std::optional<std::pair<std::string, std::string>> GameWindows::TakeSettingsAsked() { return std::exchange(m_SettingsAsked, std::nullopt); }

    bool GameWindows::IsOpen(const std::string& id) const { return Find(id) != nullptr; }

    void GameWindows::SetText(const std::string& window, const std::string& id, const std::string& text) { SetRml(window, id, EscapedRml(text)); }

    void GameWindows::SetRml(const std::string& window, const std::string& id, const std::string& rml)
    {
        Window* open          = Find(window);
        Rml::Element* element = open != nullptr ? open->document->GetElementById(id) : nullptr;
        if (element == nullptr) return;
        open->picturesDue = true;
        if (open->selected != nullptr && (open->selected == element || element->Contains(open->selected)))
        {
            if (IsTextBox(open->selected)) open->selected->Blur();
            open->selected = nullptr;
        }
        element->SetInnerRML(rml);
        SizeLists(element, Scaled(*m_Look, open->scale).fontPixels);
        if (id == kGameBarId) ShowBar(open->document);
    }

    void GameWindows::SetLead(const std::string& window, const std::string& entry, const std::string& rml)
    {
        const Window* open = Find(window);
        Rml::Element* element = open != nullptr ? open->document->GetElementById(entry) : nullptr;
        for (int i = 0; element != nullptr && i < element->GetNumChildren(); ++i)
            if (Rml::Element* child = element->GetChild(i); child->IsClassSet(kGameLeadClass)) return child->SetInnerRML(rml);
    }

    void GameWindows::SetLook(const std::string& window, const std::string& entry, const std::string& look)
    {
        const Window* open = Find(window);
        Rml::Element* element = open != nullptr ? open->document->GetElementById(entry) : nullptr;
        if (element == nullptr) return;
        if (const auto was = element->GetAttribute<Rml::String>(kLookAttribute, ""); !was.empty()) element->SetClass(was, false);
        if (!look.empty()) element->SetClass(look, true);
        element->SetAttribute(kLookAttribute, look);
    }

    std::string GameWindows::TextOf(const std::string& window, const std::string& id) const
    {
        const Window* open = Find(window);
        Rml::Element* element = open != nullptr ? open->document->GetElementById(id) : nullptr;
        const auto* box = IsTextBox(element) ? rmlui_dynamic_cast<Rml::ElementFormControlInput*>(element) : nullptr;
        return box != nullptr ? box->GetValue() : std::string();
    }

    void GameWindows::SetValue(const std::string& window, const std::string& id, const std::string& text)
    {
        const Window* open = Find(window);
        Rml::Element* element = open != nullptr ? open->document->GetElementById(id) : nullptr;
        if (auto* box = IsTextBox(element) ? rmlui_dynamic_cast<Rml::ElementFormControlInput*>(element) : nullptr) box->SetValue(text);
    }

    void GameWindows::SetSuffix(const std::string& window, const std::string& id, const std::string& text)
    {
        const Window* open    = Find(window);
        Rml::Element* element = open != nullptr ? open->document->GetElementById(id) : nullptr;
        if (!IsTextBox(element)) return;
        element->SetAttribute("placeholder", element->GetAttribute<Rml::String>(kHintAttribute, "") + text);
        if (Rml::Element* suffix = element->GetParentNode()->QuerySelector(std::string(".") + kGameSuffixClass)) suffix->SetInnerRML(EscapedRml(text));
    }

    void GameWindows::SetScale(const std::string& window, float scale)
    {
        Window* open = Find(window);
        if (open == nullptr || open->scale == scale) return;
        open->scale = scale;
        Restyle(*open);
    }

    void GameWindows::SetTipScale(const std::string& window, float scale)
    {
        if (Window* open = Find(window)) open->tipScale = scale;
    }

    void GameWindows::SetRepeat(const std::string& window, const MenuRepeat& repeat)
    {
        if (Window* open = Find(window)) open->repeat = repeat;
    }

    MenuRepeat GameWindows::Repeat() const { return m_Open.empty() ? MenuRepeat{} : m_Open.back().repeat; }

    void GameWindows::ShowTab(const std::string& window, size_t tab)
    {
        if (Window* open = Find(window)) ShowTab(*open, tab, true);
    }

    void GameWindows::Select(const std::string& window, const std::string& id, bool atTop)
    {
        Window* open = Find(window);
        if (Rml::Element* element = open != nullptr ? open->document->GetElementById(id) : nullptr) Select(*open, element, true, atTop);
    }

    bool GameWindows::SelectedByKeys() const { return !m_Open.empty() && m_Open.back().byKeys; }

    std::string GameWindows::Selected() const
    {
        return m_Open.empty() || m_Open.back().selected == nullptr ? std::string() : m_Open.back().selected->GetId();
    }

    size_t GameWindows::TabShown(const std::string& id) const
    {
        const Window* window = Find(id);
        return window != nullptr ? window->tab : 0;
    }

    Rml::ElementDocument* GameWindows::DocumentOf(const std::string& id) const
    {
        const Window* window = Find(id);
        return window != nullptr ? window->document : nullptr;
    }

    const GameWindows::Window* GameWindows::Find(const std::string& id) const
    {
        const auto at = std::find_if(m_Open.begin(), m_Open.end(), [&](const Window& w) { return w.id == id; });
        return at != m_Open.end() ? &*at : nullptr;
    }

    void GameWindows::Select(Window& window, Rml::Element* element, bool byKeys, bool atTop)
    {
        Rml::Element* list = ListOf(element);
        if (window.selected != element)
        {
            if (Rml::Element* was = window.selected)
            {
                was->SetClass(kGameSelClass, false);
                if (IsTextBox(was)) was->Blur();
            }
            window.selected = element;
            element->SetClass(kGameSelClass, true);
            if (IsTextBox(element)) element->Focus();
        }
        window.byKeys = byKeys;
        if (!byKeys) return;
        // The pointer lets go of what it is over, which would look selected too, until it moves.
        m_Context->ProcessMouseLeave();
        if (list == nullptr) return;
        window.document->UpdateDocument(); // an entry set since the last update has no place yet
        if (atTop)
            list->SetScrollTop(element->GetAbsoluteOffset(Rml::BoxArea::Border).y - list->GetAbsoluteOffset(Rml::BoxArea::Padding).y + list->GetScrollTop() -
                               element->GetBox().GetEdge(Rml::BoxArea::Margin, Rml::BoxEdge::Bottom));
        else
            ScrollToShow(list, element);
    }

    void GameWindows::Activate(Window& window, Rml::Element* element)
    {
        const std::string id = element->GetId();
        if (element->IsClassSet(kTabClass))
            ShowTab(window, static_cast<size_t>(std::max(0, element->GetAttribute<int>(kTabAttribute, 0))), false);
        else if (id == kMenuCloseId)
            Close(std::string(window.id));
        else if (id == kGameCogId)
            m_SettingsAsked = std::pair(window.settingsPage, window.settingsCard);
        else
            m_Pressed.push_back(id);
    }

    void GameWindows::ShowTab(Window& window, size_t tab, bool selectContent)
    {
        if (tab >= window.tabs) return;
        window.tab         = tab;
        window.picturesDue = true;
        for (size_t i = 0; i < window.tabs; ++i)
        {
            if (Rml::Element* name = window.document->GetElementById(kGameTabId + std::to_string(i))) name->SetClass(kPickedClass, i == tab);
            if (Rml::Element* pane = window.document->GetElementById(kPaneId + std::to_string(i))) pane->SetClass(kHiddenClass, i != tab);
        }
        if (selectContent) SelectFirst(window);
    }

    void GameWindows::SelectFirst(Window& window)
    {
        window.document->UpdateDocument();
        const std::vector<Rml::Element*> inside = Selectable(window.document->GetElementById(kPaneId + std::to_string(window.tab)));
        Rml::Element* first = !inside.empty() ? inside.front() : window.document->GetElementById(kGameTabId + std::to_string(window.tab));
        Select(window, first != nullptr ? first : window.document->GetElementById(kMenuCloseId), true);
    }

    void GameWindows::Move(Window& window, MenuAction move, bool held)
    {
        if (window.selected != nullptr && window.selected->IsClassSet(kArrowsClass))
        {
            m_Pressed.push_back(ArrowPress(window.selected->GetId(), move));
            return;
        }
        window.document->UpdateDocument();
        std::vector<Rml::Element*> elements = Selectable(window.document);
        // Left and right keep to the tab's own parts: past its edge is the title bar's cog, which they stand apart from.
        Rml::Element* pane = window.document->GetElementById(kPaneId + std::to_string(window.tab));
        if ((move == MenuAction::Left || move == MenuAction::Right) && pane != nullptr)
            if (std::vector<Rml::Element*> inside = Selectable(pane); std::find(inside.begin(), inside.end(), window.selected) != inside.end())
                elements = std::move(inside);
        std::vector<Rml::Element*> lists;
        std::vector<NavBox> boxes;
        size_t current = elements.size();
        for (size_t i = 0; i < elements.size(); ++i)
        {
            Rml::Element* element    = elements[i];
            const Rml::Vector2f at   = element->GetAbsoluteOffset(Rml::BoxArea::Border);
            const Rml::Vector2f size = element->GetBox().GetSize(Rml::BoxArea::Border);
            NavBox box{at.x, at.y, at.x + size.x, at.y + size.y};
            if (Rml::Element* list = ListOf(element))
            {
                const auto known = std::find(lists.begin(), lists.end(), list);
                box.list         = static_cast<int>(known - lists.begin());
                if (known == lists.end()) lists.push_back(list);
                const float top = list->GetAbsoluteOffset(Rml::BoxArea::Padding).y;
                box.shown       = box.bottom > top && box.top < top + list->GetBox().GetSize(Rml::BoxArea::Padding).y;
                box.listTop     = list->GetAbsoluteOffset(Rml::BoxArea::Border).y;
                box.listBottom  = box.listTop + list->GetBox().GetSize(Rml::BoxArea::Border).y;
            }
            boxes.push_back(box);
            if (element == window.selected) current = i;
        }
        if (current == elements.size())
        {
            SelectFirst(window);
            return;
        }
        const std::optional<size_t> next = NextFocus(boxes, current, move);
        if (!next) return;
        const bool vertical = move == MenuAction::Up || move == MenuAction::Down;
        if (held && vertical && boxes[current].list != kNoList && boxes[*next].list != boxes[current].list) return;
        Select(window, elements[*next], true);
    }

    void GameWindows::Page(Window& window, bool down)
    {
        Rml::Element* list = window.selected != nullptr ? ListOf(window.selected) : nullptr;
        if (list == nullptr) return;
        const std::vector<Rml::Element*> entries = Selectable(list);
        if (entries.empty()) return;
        const auto at = static_cast<size_t>(std::find(entries.begin(), entries.end(), window.selected) - entries.begin());
        Rml::Element* to = entries[PagedTo(at, entries.size(), static_cast<size_t>(RowsOf(list)), down)];
        window.document->UpdateDocument();
        const float top = list->GetAbsoluteOffset(Rml::BoxArea::Padding).y;
        const float shownAt = window.selected->GetAbsoluteOffset(Rml::BoxArea::Border).y - top;
        const float toInList = to->GetAbsoluteOffset(Rml::BoxArea::Border).y - top + list->GetScrollTop();
        Select(window, to, true);
        list->SetScrollTop(toInList - shownAt);
    }

    bool GameWindows::Typing() const
    {
        const Rml::Element* focus = m_Context != nullptr ? m_Context->GetFocusElement() : nullptr;
        return IsTextBox(focus) && std::any_of(m_Open.begin(), m_Open.end(), [&](const Window& w) { return w.document == focus->GetOwnerDocument(); });
    }

    void GameWindows::PullToFront() const
    {
        for (const Window& open : m_Open)
            open.document->PullToFront();
    }

    void GameWindows::ProcessEvent(Rml::Event& event)
    {
        Rml::Element* target                 = event.GetTargetElement();
        const Rml::ElementDocument* document = target != nullptr ? target->GetOwnerDocument() : nullptr;
        const auto window = std::find_if(m_Open.begin(), m_Open.end(), [&](const Window& w) { return w.document == document; });
        if (window == m_Open.end()) return;
        if (event.GetId() == Rml::EventId::Mousemove)
            m_Pointer = {event.GetParameter<float>("mouse_x", 0.0f), event.GetParameter<float>("mouse_y", 0.0f)};
        if (event.GetId() == Rml::EventId::Scroll)
        {
            window->picturesDue = true;
            return;
        }
        if (event.GetId() == Rml::EventId::Dragend)
        {
            // The handle has moved it, but it is laid out there only on the next update.
            window->document->UpdateDocument();
            const Rml::Vector2f at = window->document->GetAbsoluteOffset(Rml::BoxArea::Border);
            m_Moved.push_back({window->id, static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y))});
            return;
        }
        // The game's own cancel, over any of them.
        if (event.GetId() == Rml::EventId::Mousedown)
        {
            PullToFront();
            if (event.GetParameter<int>("button", 0) == kRmlRightButton) Act(MenuAction::Cancel);
            return;
        }
        if (event.GetId() == Rml::EventId::Keydown)
        {
            if (!IsTextBox(target) || target != window->selected) return;
            const auto key = static_cast<Rml::Input::KeyIdentifier>(event.GetParameter<int>("key_identifier", 0));
            if (target->IsClassSet(kKeysClass))
            {
                std::string press;
                if (key >= Rml::Input::KI_0 && key <= Rml::Input::KI_9) press = TypedPress(target->GetId(), static_cast<char>('0' + (key - Rml::Input::KI_0)));
                if (key >= Rml::Input::KI_NUMPAD0 && key <= Rml::Input::KI_NUMPAD9)
                    press = TypedPress(target->GetId(), static_cast<char>('0' + (key - Rml::Input::KI_NUMPAD0)));
                if (key == Rml::Input::KI_BACK) press = TypedPress(target->GetId(), kGameBackspace);
                if (key == Rml::Input::KI_TAB) press = TypedPress(target->GetId(), kGameTab);
                if (key == Rml::Input::KI_SPACE) press = TypedPress(target->GetId(), ' ');
                for (const auto [arrow, action] : {std::pair{Rml::Input::KI_LEFT, MenuAction::Left}, std::pair{Rml::Input::KI_RIGHT, MenuAction::Right},
                         std::pair{Rml::Input::KI_UP, MenuAction::Up}, std::pair{Rml::Input::KI_DOWN, MenuAction::Down}})
                    if (key == arrow) press = ArrowPress(target->GetId(), action);
                if (press.empty()) return;
                m_Pressed.push_back(press);
                event.StopPropagation(); // Tab would move the keyboard on
                return;
            }
            switch (key)
            {
            case Rml::Input::KI_UP: Move(*window, MenuAction::Up, false); break;
            case Rml::Input::KI_DOWN: Move(*window, MenuAction::Down, false); break;
            default: break;
            }
            return;
        }
        if (std::any_of(m_Open.begin(), m_Open.end(), [&](const Window& w) { return w.parent == window->id; })) return;
        for (Rml::Element* up = target; event.GetId() == Rml::EventId::Click && up != nullptr && up != document; up = up->GetParentNode())
            if (up->IsClassSet(kGameClearClass))
            {
                Rml::Element* box = up->GetParentNode()->GetChild(0);
                rmlui_dynamic_cast<Rml::ElementFormControlInput*>(box)->SetValue("");
                up->GetParentNode()->SetClass(kFilledClass, false);
                return Select(*window, box, false);
            }
        Rml::Element* nav = target;
        bool star          = false;
        std::string press;
        while (nav != nullptr && nav != document && !nav->IsClassSet(kGameNavClass))
        {
            star = star || nav->IsClassSet(kGameStarClass);
            if (press.empty()) press = nav->GetAttribute<Rml::String>(kPressAttribute, "");
            nav = nav->GetParentNode();
        }
        if (event.GetId() == Rml::EventId::Click && !press.empty()) return m_Pressed.push_back(press);
        if (nav == nullptr || nav == document) return;
        // A text box being typed in keeps the keyboard as the pointer passes; a click elsewhere takes it.
        if (event.GetId() != Rml::EventId::Click && IsTextBox(window->selected) && !window->selected->IsClassSet(kKeysClass) && nav != window->selected) return;
        // And one takes it only by a click: passed over, it is left be.
        if (event.GetId() != Rml::EventId::Click && IsTextBox(nav) && !nav->IsClassSet(kKeysClass) && nav != window->selected) return;
        Select(*window, nav, false);
        if (event.GetId() == Rml::EventId::Click && star) return m_Pressed.push_back(StarPress(nav->GetId()));
        // A click into a text box gives it the keyboard; only Enter presses it.
        if (event.GetId() == Rml::EventId::Click && !IsTextBox(nav)) Activate(*window, nav);
    }
}
