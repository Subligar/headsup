#pragma once

namespace headsup
{
    // Every size in ems, the font size the menu draws its text at, so it holds at any UI scale.
    constexpr float kTitleScale     = 1.55f; // the window's name
    constexpr float kPageTitleScale = 1.4f;
    constexpr float kCardTitleScale = 1.12f;
    constexpr float kWindowWidth    = 50.0f;
    constexpr float kWindowHeight   = 36.0f;
    constexpr float kMinWindowWidth  = 50.0f; // a game window's row on Vanilla UI: Keep, X, Y, Anchor
    constexpr float kMinWindowHeight = 16.0f;
    constexpr float kWindowKeptOn    = 0.2f; // a share of each side: dragged off the screen, this much stays on
    constexpr float kGutter         = 1.0f;  // around the window's parts and between cards
    constexpr float kScrollbar      = 0.7f;  // a scrollbar's width
    constexpr float kCardPad        = 0.9f;  // a card's content from its edges
    constexpr float kTextBoxBorder  = 1.0f;  // pixels
    constexpr float kPillEdge       = 1.0f;  // pixels: a pill's edge, inside its height
    constexpr float kToggleHeight   = 1.4f;
    constexpr float kToggleInset    = 0.2f;  // a toggle's peg from its track's edge
    constexpr float kTogglePeg      = 2.0f;  // the peg's width: a rectangle that slides from end to end
    constexpr float kToggleWidth    = 2.0f * kTogglePeg + 2.0f * kToggleInset; // a yes or no in a table: room to slide
    constexpr float kCardToggleWidth = 7.0f; // a card title's: OFF clears its peg in the widest font
    constexpr float kControlWidth   = 15.0f; // sliders and dropdowns
    constexpr float kKnob           = 0.35f; // a slider's knob: a bright bar as tall as its track
    // The widest a character of a slider's number can be: Montserrat's W, the widest of the bundled faces.
    constexpr float kWidestCharacter = 1.15f;
    constexpr float kFrame          = 1.6f;  // a control's height: a line of text and its padding above and below
    constexpr float kTallButton     = 2.0f;  // a page's own wide button, a little taller than a control
    constexpr float kControlGap     = 0.5f;  // between a row's controls
    constexpr float kPageTop        = 2.4f;  // where a page's cards start under its title
    constexpr float kCutoffWidth    = 5.2f;  // a status badge's cutoff dropdowns
    // A mode's dropdown, so "Vanilla Nameplate" shows whole: 17 letters, the frame's padding and its arrow.
    constexpr float kModeWidth      = 11.2f;
    constexpr float kNumberWidth    = 4.2f;  // a number to type
    constexpr float kNumberName     = 1.1f;  // the X or Y before it
    constexpr float kFilterWidth    = 12.0f;
    constexpr float kAnchorWidth    = 8.4f;  // a window's anchor: Bottom Middle
    constexpr float kChipHeight     = 1.9f;
    constexpr float kChipDot        = 0.5f;
    constexpr float kTickBox        = 0.9f; // the box before a row of a list of checks
    constexpr float kChipToggle     = 0.6f; // a widget chip's toggle, as a share of a table's
    constexpr float kChipClone      = 1.0f; // a widget chip's clone picture
    constexpr float kThemeIconGap   = 0.06f; // after each of the Theme row's delete and rename pictures
    constexpr float kChipLine       = 1.5f;  // each line of a tray's widget chip
    constexpr float kChipLinePad    = 0.25f; // above and below its lines
    constexpr float kBulletIndent   = 1.2f; // a description's bullet point: its text from the card's edge
    constexpr float kPageBulletGap  = 0.8f; // above each of a page's own bullet points, which stand apart
    constexpr float kTabHeight      = 2.0f;
    constexpr float kTabRule        = 0.12f; // the line a strip of tabs stands on
    constexpr float kTabGap         = 0.12f; // between two tabs, and two rows of them: a couple of pixels
    constexpr float kTabPadding     = 0.6f;  // either side of a name in tabs as wide as their names
    constexpr int kTabFillGrow      = 1000;  // the last row's filler grows this much faster than its tabs
    constexpr float kTipWidth       = 20.0f;
    constexpr float kSettingsWidth  = 30.0f; // a panel popup's settings: a label and a slider with room
    constexpr size_t kSettingsAcross = 3;    // a linked pill's widgets' settings side by side, each in a box
    constexpr float kSettingsBoxGap = 0.6f;  // between two of those boxes
    constexpr float kSettingsBoxPad = 0.5f;  // a box's settings from its edges
    constexpr float kHeaderRow      = 2.4f;  // a card's title row
    constexpr float kLineNameWidth  = 6.6f;  // "Middle Line", before its design box
    constexpr int kResetArrowPixels = 48;    // the reset arrow's picture, drawn smaller than it is
}
