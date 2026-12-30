#include "name_frame.h"

#include "argb.h"
#include "bytes.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace headsup
{
    namespace
    {
        // Locals, set by the routine before the hook.
        constexpr uint32_t kFrameLength = 0x18;
        constexpr uint32_t kFrameX      = 0x30;
        constexpr uint32_t kFrameY      = 0x34;
        constexpr uint32_t kFrameDepth  = 0x48;
        constexpr uint32_t kFrameScaleX = 0x4C;
        constexpr uint32_t kFrameScaleY = 0x50;
        // The return address, then the arguments: the first is not read.
        constexpr uint32_t kFrameCaller     = 0x6D4;
        constexpr uint32_t kFrameText       = 0x6DC;
        constexpr uint32_t kFrameSize       = 0x6E0;
        constexpr uint32_t kFrameColor      = 0x6E4;
        constexpr uint32_t kFrameShellColor = 0x6E8;

        constexpr uint8_t kLineBreak = '\n';
        // The frame's scale is pixels per game unit, and the game's letters are 10 units tall (12 with a descender).
        // A name's depth is 1 - 0.1 / its yalms from the camera, and the game sizes it at 5.12 / yalms + 0.056 of full
        // size, to the nearest eightieth: 513 of 525 names in draw dumps exactly, the rest a step or two off.
        constexpr float kNearPlane = 0.1f, kSizePerYalm = 5.12f, kSizeFar = 0.056f, kSizeSteps = 80.0f;
        // A name more than that off its depth's size is in an area spell's reach.
        constexpr float kSizeSlack = 2.5f / kSizeSteps;
    }

    NameFrame ReadNameFrame(const uint8_t* frame)
    {
        NameFrame read;
        read.caller     = ReadAt<uint32_t>(frame, kFrameCaller);
        read.length     = ReadAt<uint32_t>(frame, kFrameLength);
        read.x          = ReadAt<float>(frame, kFrameX);
        read.y          = ReadAt<float>(frame, kFrameY);
        read.depth      = ReadAt<float>(frame, kFrameDepth);
        read.scaleX     = ReadAt<float>(frame, kFrameScaleX);
        read.scaleY     = ReadAt<float>(frame, kFrameScaleY);
        read.text       = ReadAt<uint32_t>(frame, kFrameText);
        read.size       = ReadAt<float>(frame, kFrameSize);
        read.color      = ReadAt<uint32_t>(frame, kFrameColor);
        read.shellColor = ReadAt<uint32_t>(frame, kFrameShellColor);
        return read;
    }

    float NameUnits(const uint8_t* text, uint32_t length, const NameAdvances& advances)
    {
        uint32_t units = 0;
        for (uint32_t i = 0; i < length; ++i)
            units += advances[text[i]];
        return static_cast<float>(units);
    }

    NameFrame TakeName(uint8_t* frame, float moveY)
    {
        NameFrame read   = ReadNameFrame(frame);
        read.moved       = moveY;
        const float drawn = read.y + moveY;
        std::memcpy(frame + kFrameY, &drawn, sizeof(drawn));
        return read;
    }

    bool FromNameRoutine(const NameFrame& frame, std::span<const uint32_t> callerReturns)
    {
        return std::find(callerReturns.begin(), callerReturns.end(), frame.caller) != callerReturns.end() &&
               frame.length > 0 && frame.length <= kMaxNameBytes;
    }

    bool Placeable(const NameFrame& frame)
    {
        // Not scale <= 0, so a NaN scale fails too.
        return frame.scaleX > 0.0f && frame.scaleY > 0.0f && std::isfinite(frame.x) && std::isfinite(frame.y) &&
               std::isfinite(frame.depth);
    }

    bool SingleLine(const uint8_t* text, uint32_t length)
    {
        return std::find(text, text + length, kLineBreak) == text + length;
    }

    float YalmsAtDepth(float depth)
    {
        return depth > 0.0f && depth < 1.0f ? kNearPlane / (1.0f - depth) : std::nanf("");
    }

    float DepthAtYalms(float yalms) { return 1.0f - kNearPlane / yalms; }

    float NameSizeAtDepth(float depth)
    {
        const float yalms = YalmsAtDepth(depth);
        if (std::isnan(yalms)) return 1.0f;
        return std::min(1.0f, std::round((kSizePerYalm / yalms + kSizeFar) * kSizeSteps) / kSizeSteps);
    }

    DrawnName NameFromFrame(const NameFrame& frame, float toBackBufferX, float toBackBufferY, bool picked)
    {
        DrawnName name;
        const float x = frame.x * toBackBufferX, top = frame.y * toBackBufferY;
        float height = kLetterUnits * frame.scaleY * toBackBufferY;
        const float atDepth = NameSizeAtDepth(frame.depth);
        if (picked && frame.size > 0.0f) height *= std::min(1.0f, atDepth / frame.size);
        else if (frame.size > atDepth + kSizeSlack) name.grown = frame.size / atDepth;
        name.box.Add(x, top);
        name.box.Add(x, top + height);
        name.depth = frame.depth;
        name.color = ShownColor(frame.color, kNameModulate);
        name.moved = frame.moved * toBackBufferY;
        name.unitX = frame.scaleX * toBackBufferX;
        name.unitY = frame.scaleY * toBackBufferY;
        name.width = frame.units * name.unitX;
        return name;
    }
}
