#pragma once

#include "screen_box.h"

#include <array>
#include <cstdint>
#include <span>

namespace headsup
{
    // The name routine's stack frame at the hook (esp there): below its sub esp,0x6C4 and four pushes, so the caller's
    // return address and the routine's five arguments sit at its top.
    constexpr uint32_t kNameFrameBytes = 0x6EC;
    constexpr uint32_t kMaxNameBytes   = 36;
    // A name's box is its capitals': this many name units tall.
    constexpr float kLetterUnits = 10.0f;
    // Names are drawn through a texture stage that doubles the color and quadruples the alpha, so the frame's color
    // is half what shows, and the 0xC0 the game gives a name's alpha leaves only its letters' thinnest edges soft.
    constexpr uint32_t kNameModulate = 2;
    constexpr uint32_t kNameAlpha    = 0xC0;

    struct NameFrame
    {
        uint32_t caller = 0; // the return address
        uint32_t actor  = 0; // not in the frame: the name hook adds it
        uint32_t length = 0; // bytes of text
        float x = 0.0f, y = 0.0f, depth = 0.0f, scaleX = 0.0f, scaleY = 0.0f;
        float size = 0.0f; // the share of full size the game asked for
        uint32_t text  = 0; // where the game keeps the name's bytes
        uint32_t color = 0, shellColor = 0;
        float moved    = 0.0f; // how far down of y HeadsUp had the game draw it
        float units    = 0.0f; // the whole name's width in name units, which scaleX turns into pixels
    };
    // How far each character byte of a name moves the pen, in name units.
    using NameAdvances = std::array<uint8_t, 256>;
    // A name's width in name units: the game centers that much on the frame's x. On the game's stack.
    float NameUnits(const uint8_t* text, uint32_t length, const NameAdvances& advances);
    NameFrame ReadNameFrame(const uint8_t* frame);
    // Reads the frame, then has the routine draw the name moveY pixels lower: y stays where the game asked for it,
    // and moved says by how much it was moved. On the game's stack: it allocates nothing.
    NameFrame TakeName(uint8_t* frame, float moveY);

    // The game's name routine at work, called from where it always is with a name of a sensible length: only then may
    // anything the frame points at be read.
    bool FromNameRoutine(const NameFrame& frame, std::span<const uint32_t> callerReturns);
    // A size and a place to draw at.
    bool Placeable(const NameFrame& frame);

    // A name as the game was about to draw it, in back-buffer pixels. The box spans the letters from their top down
    // their height, and has no width: the frame's x is the center of the whole name, the game's icons included.
    struct DrawnName
    {
        ScreenBox box;
        float depth    = 0.0f;
        uint32_t color = 0; // as drawn, opaque
        float grown    = 1.0f; // the game's size for it over its depth's: more in an area spell's reach while a pick is open
        float width    = 0.0f; // of the whole name, the game's icons included; 0 when it is not known
        float moved    = 0.0f; // how far under the box HeadsUp had the game draw it
        float unitX = 0.0f, unitY = 0.0f; // a name unit, as the game sized this name
    };
    // The share of full size the game gives a name drawn at this depth, in the eightieths it steps by.
    float NameSizeAtDepth(float depth);
    // A name's yalms from the camera, which its depth gives; NaN for a depth outside 0 to 1.
    float YalmsAtDepth(float depth);
    float DepthAtYalms(float yalms);
    // toBackBuffer: back-buffer pixels per pixel of the image the game draws names into. The candidate of a sub-target
    // pick comes at full size, grown down from the same top: picked gives it the height its depth would, so its plate
    // stays where it was.
    DrawnName NameFromFrame(const NameFrame& frame, float toBackBufferX, float toBackBufferY, bool picked = false);

    // The game lays out a name with a line break itself, so HeadsUp leaves those to it.
    bool SingleLine(const uint8_t* text, uint32_t length);
}
