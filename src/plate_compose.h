#pragma once

#include "argb.h"
#include "generated/icon_ids.h"
#include "plate_settings.h"
#include "settings.h"
#include "tracker.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace headsup
{
    struct IconDraw
    {
        Icon icon          = Icon::AggroNQ;
        std::optional<uint32_t> paint{}; // the color the icon is painted in, the linkshell's; none as it is drawn
        std::string badge{};
        uint32_t badgeColor = 0;
        std::optional<uint16_t> status{}; // a status's icon in the theme's status icons, in place of icon
        bool back = false;                // with the status's background behind it
        bool operator==(const IconDraw&) const = default;
    };
    inline bool HasBadge(const IconDraw& icon) { return !icon.badge.empty(); }
    enum class ItemKind : uint8_t { Text, Icons, Space, Bar, GameName };
    // Text: a run of letters drawn as one texture. Icons: a run of icons, a badge group's or other icons' and never
    // both, as the two wrap apart. Space: a gap of this many spaces between an icon run or bar and its neighbor.
    // Bar: an HP or MP bar, fill (0 to 1) of it in barColor. GameName: the room of the name the game draws itself
    // under Force Vanilla Text, alone on its line.
    // name: a Text run that holds the entity's name, which the debug report and the developer's watch follow.
    struct PlateItem
    {
        ItemKind kind = ItemKind::Text;
        std::string text{};
        std::vector<IconDraw> icons{};
        int spaces = 0;
        bool name  = false;
        float fill = 0.0f;
        uint32_t barColor = 0;
        bool operator==(const PlateItem&) const = default;
    };
    // A line's style with every pick resolved and every percent applied to the base size: sizes in pixels before the
    // distance scale.
    struct LineLook
    {
        std::string font;
        uint8_t style    = 0; // FontStyle bits
        float textSize   = 0.0f, iconSize = 0.0f;
        float barWidth   = 0.0f, barHeight = 0.0f; // the kind's bars'
        float padding    = 0.0f;
        float offset     = 0.0f;
        uint32_t color   = 0;
        float shadow     = 0.0f;
        uint32_t shadowColor = 0;
        float glow       = 0.0f, glowSize = 0.0f;
        uint32_t glowColor = 0;
        Align align      = Align::Center;
        bool operator==(const LineLook&) const = default;
    };
    struct ComposedLine
    {
        int source = 0; // the design line, 0 to 2
        std::vector<PlateItem> items;
        LineLook look;
        int row      = 0;    // of its design line's rows that show, which a break in its text starts
        bool lastRow = true;
        bool bar     = false; // a bar out of its line, row of those together, with the source and look of a line beside it
    };
    // ornament: where the kind's ornament goes, while the plate's lines allow it.
    struct ComposedPlate
    {
        std::vector<ComposedLine> lines;
        OrnamentPlace ornament = OrnamentPlace::Disabled;
        uint32_t ornamentColor = 0;
    };
    constexpr uint32_t kDeadTextArgb = 0xFF585858; // the dark grey of a dead mob's or player's every line
    constexpr int kNoOrnament = -1;
    // The line of a plate its ornament goes with, over it or under it: the first for Top, the last for Bottom, and
    // the lower of the two it sits between. No line while those two do not both show, or the plate has none.
    struct OrnamentAt
    {
        int line   = kNoOrnament;
        bool under = false;
    };
    OrnamentAt OrnamentLineOf(const ComposedPlate& plate);

    // Screenshot mode hides names first, even after /hu off; then the game's stay while HeadsUp or its nameplates are
    // off, and the row decides the rest (a GM always has a plate): a name HeadsUp cannot draw (namesFailed) is the
    // game's, a hidden one hidden.
    HookAction HookActionFor(const ActorInfo& info, const Settings& settings, const PlayerState& player, bool screenshot,
        bool namesFailed);
    // The lines this entity shows now, with every tag rendered; empty for a mode that shows nothing.
    ComposedPlate ComposePlate(const ActorInfo& info, const PlayerState& player, const Settings& settings, uint32_t gameArgb);
    // A plate as it is drawn once Direct3D could not make an icon: its icon runs and their gaps go, and so do the
    // lines left empty.
    void DropIcons(ComposedPlate& plate);
    // The same for its bars, once Direct3D could not make the white pixel they are drawn with.
    void DropBars(ComposedPlate& plate);
    // A plate without the texts whose image fits no texture: leftOut holds a flag for each Text item in the plate's
    // order. Their items go, with the gaps that set them apart and the lines left empty.
    void DropTexts(ComposedPlate& plate, std::span<const uint8_t> leftOut);
    // Your placeholder timers' lines: the default font and an untouched line's shadow, white, at the timers' size.
    LineLook TimerLook(const Settings& settings);
    // text becomes the line's text runs joined by spaces, as the debug report names the line.
    void JoinTexts(const ComposedLine& line, std::string& text);
}
