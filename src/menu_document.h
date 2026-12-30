#pragma once

#include "skin_frame.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace headsup
{
    // The settings window's looks: Phoenix's own, Aurora's glass and switches, and the game's window art. All move
    // alike.
    enum class MenuTheme : uint8_t
    {
        Phoenix,
        Aurora,
        GameWindow,
    };

    // The settings window's colors (ARGB): a page, the cards on it, the controls on those, each a step lighter, and
    // the trays a step below the page.
    struct MenuColors
    {
        uint32_t background, card, control, hover, inset;
        uint32_t border, raisedEdge; // a card's edge, and a chip's, lighter
        uint32_t text, heading, label, muted;
        uint32_t accent, accentHover, accentSoft; // accentSoft: the picked page, a hovered row
        uint32_t accentEnd;                       // what the accent runs into where it is a gradient
        bool operator==(const MenuColors&) const = default;
    };
    // The Phoenix palette of phoenix-xi.com, which the bar's Phoenix themes share: its red runs into its ember.
    constexpr MenuColors kPhoenixMenuColors{0xF7150C0C, 0xFF24181A, 0xFF352325, 0xFF452D2F, 0xFF0F0808, 0x24D2ABAB,
        0x3DD2ABAB, 0xFFFFF4F0, 0xFFE7C9A9, 0xFFD9C2BE, 0xFF8C7270, 0xFFC55151, 0xFFE06F5E, 0x47C55151, 0xFFE06F5E};

    // Aurora: slate glass with a cyan accent that runs into violet, as the bar's theme of that name.
    constexpr MenuColors kAuroraMenuColors{0xEB0B111B, 0xB3162031, 0xFF1F2B40, 0xFF2A3A55, 0xFF080C13, 0x2EB8D8FF,
        0x4DB8D8FF, 0xFFEAF2FF, 0xFFEAF2FF, 0xFFC2D0E6, 0xFF7F92AE, 0xFF5EE6FF, 0xFF9AF0FF, 0x385EE6FF, 0xFFB48CFF};

    // The text on the accent's gradient: a picked choice or tab, and an accent button.
    uint32_t OnAccent(const MenuColors& c);

    struct MenuLook
    {
        MenuTheme theme = MenuTheme::Phoenix;
        std::string textFont, titleFont;
        int fontPixels = 0; // the window's text
        int textLift   = 0; // pixels its capitals stand under the middle of their line, which a line in a box is lifted by
        bool developer = false; // a developer's build: its frame has the layout file's Reload and Export
        MenuColors colors = kPhoenixMenuColors;
        std::optional<SkinFrame> skin; // the game's art the window is drawn in, for its Game Window theme
        int rounding = 0, sectionRounding = 0, contentRounding = 0; // pixels: Window, Section and Content Rounding
        bool operator==(const MenuLook&) const = default;
        // The same but for the text's size, the colors and the art: the style changes and the document stays.
        bool SameFrame(const MenuLook& other) const
        {
            return theme == other.theme && textFont == other.textFont && titleFont == other.titleFont && developer == other.developer;
        }
    };
    // RmlUi gives a font's ascent and descent but no cap height: the bundled fonts and Segoe UI stand their capitals
    // 0.7 of their size over the baseline.
    constexpr float kCapHeightShare = 0.7f;
    // How far under the middle of its line a line of capitals stands, from the font's ascent and descent as RmlUi lays
    // the line out: in whole pixels, as RmlUi puts each glyph on a whole pixel.
    int TextLift(float ascent, float descent, int fontPixels);

    // The window's ids, which its owner finds its parts by.
    constexpr const char* kMenuSidebarId   = "sidebar";
    constexpr const char* kMenuPageId      = "page";
    constexpr const char* kMenuPageTitleId = "page-title";
    constexpr const char* kMenuVersionId   = "version";
    constexpr const char* kMenuCloseId     = "close";
    constexpr const char* kMenuReloadId    = "reload";
    constexpr const char* kMenuPopupId     = "popup";
    constexpr const char* kMenuTipId       = "tip";
    constexpr const char* kMenuViewBodyId  = "view-body"; // the settings the panel's popup shows, in their own document
    constexpr const char* kMenuArtId       = "window-art"; // under everything in the window: its art, clipped to its corners
    // Bottom to top: the window, the popups, the settings one shows, and the popups shown after it.
    constexpr int kMenuWindowZ         = 5;
    constexpr int kPopupsZ             = 10;
    constexpr int kMenuViewZ           = 11;
    constexpr int kPopupsOverSettingsZ = 12;
    constexpr const char* kMenuCardClass   = "card";
    constexpr const char* kMenuFindClass   = "find"; // around a text box that finds, rounded as a section
    constexpr const char* kThemeIconClass = "theme-icon"; // the delete and rename pictures left of the Theme dropdown
    constexpr const char* kMenuFootClass   = "foot"; // a block under the cards with no card around it
    constexpr const char* kSetupPreviewClass = "setup-preview"; // Setup's picture, as wide as its card
    constexpr const char* kPageNoteClass   = "page-note"; // a page's own words over its cards
    constexpr const char* kMenuTipAttribute = "tip";
    constexpr const char* kMenuTipTitleAttribute = "tip-title"; // a tip's title, drawn over it after a SENDS PACKETS mark
    constexpr const char* kTipTitleClass         = "tip-title";
    constexpr float kMenuTipDrop = 18.0f; // pixels from the pointer down to its tip, and twice what stands it off

    // A window's title handle's attributes: it moves the window, which it lets off the screen but for kWindowKeptOn of
    // it, and never off the top.
    std::string MoveHandleAttributes();
    // A window's place as that handle keeps it, by its top-left corner: one from a larger screen comes back with the
    // same share on.
    std::pair<int, int> KeptOnScreen(int x, int y, int width, int height, int screenWidth, int screenHeight);

    // The settings window's document: its frame, the sidebar and page to fill, the popup and the tip, and its style.
    std::string MenuDocument(const MenuLook& look);
    // The settings the panel's open popup shows, over its ground, in the window's style, with a popup and tip of their own.
    std::string MenuViewDocument(const MenuLook& look);
    std::string MenuViewStyle(const MenuLook& look);
    // The style of every control the kit writes, sized in ems of the window's text.
    std::string MenuStyle(const MenuLook& look);
    // The window's own fill, edge and corners for a box, in every look: Aurora's glass, and the game's art drawn in
    // art, a child of the box whose own child is kArtRml.
    std::string WindowFrameRules(const MenuLook& look, const std::string& box, const std::string& art);
    float WindowEdgePixels(const MenuLook& look); // that edge's width
    // RmlUi shrinks corners past half a side until they meet, and a gradient fill shows a line where they do.
    std::string RoundingUpTo(int rounding, float tall); // tall in pixels
}
