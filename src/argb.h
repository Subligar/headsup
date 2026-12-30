#pragma once

#include <cmath>
#include <cstdint>

namespace headsup
{
    constexpr uint32_t kWhite     = 0xFFFFFFFF;
    constexpr uint32_t kBlack     = 0xFF000000;
    constexpr uint32_t kAlphaMask = 0xFF000000; // a D3DCOLOR's alpha byte
    constexpr uint32_t kBarGreen  = 0xFF6FE36F; // the bar's one green: wind, Windurst, a weapon skill's TP
    constexpr int kRedShift = 16, kGreenShift = 8, kBlueShift = 0, kAlphaShift = 24; // in a D3DCOLOR (A8R8G8B8)
    constexpr int kBytesPerPixel = 4; // A8R8G8B8 textures and GDI's 32-bit bitmaps

    constexpr uint32_t Argb(uint8_t a, uint8_t r, uint8_t g, uint8_t b)
    {
        return uint32_t{a} << kAlphaShift | uint32_t{r} << kRedShift | uint32_t{g} << kGreenShift | uint32_t{b} << kBlueShift;
    }

    constexpr uint32_t Opaque(uint8_t r, uint8_t g, uint8_t b) { return Argb(0xFF, r, g, b); }
    constexpr uint32_t Opaque(uint32_t argb) { return argb | kAlphaMask; }

    constexpr uint8_t Channel(uint32_t argb, int shift) { return static_cast<uint8_t>(argb >> shift); }
    constexpr uint32_t kOpaqueAlpha = 0xFF;
    // argb with its alpha scaled by alpha out of kOpaqueAlpha.
    constexpr uint32_t WithAlpha(uint32_t argb, uint32_t alpha)
    {
        const uint32_t scaled = (Channel(argb, kAlphaShift) * alpha + kOpaqueAlpha / 2) / kOpaqueAlpha;
        return (argb & ~kAlphaMask) | (scaled << kAlphaShift);
    }

    // Each channel t of the way from from to to.
    inline uint32_t MixedColor(uint32_t from, uint32_t to, float t)
    {
        uint32_t color = 0;
        for (int shift = 0; shift < 32; shift += 8)
        {
            const float a = static_cast<float>((from >> shift) & 0xFF), b = static_cast<float>((to >> shift) & 0xFF);
            color |= static_cast<uint32_t>(std::lround(a + (b - a) * t)) << shift;
        }
        return color;
    }

    // WCAG's relative luminance of an sRGB color, its red, green and blue from 0 to 1.
    inline float Luminance(float r, float g, float b)
    {
        const auto linear = [](float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * linear(r) + 0.7152f * linear(g) + 0.0722f * linear(b);
    }
    inline float Luminance(uint32_t argb)
    {
        const auto share = [&](int shift) { return static_cast<float>(Channel(argb, shift)) / static_cast<float>(kOpaqueAlpha); };
        return Luminance(share(kRedShift), share(kGreenShift), share(kBlueShift));
    }

    // Half way to white, opaque: the ornament's diamond against its hairline.
    constexpr uint32_t Lighter(uint32_t argb)
    {
        auto channel = [&](int shift) {
            const uint8_t c = Channel(argb, shift);
            return static_cast<uint8_t>(c + (0xFF - c) / 2);
        };
        return Opaque(channel(kRedShift), channel(kGreenShift), channel(kBlueShift));
    }

    // The vertex color that shows as this one through a modulate stage that multiplies by modulateScale, with the
    // alpha given.
    constexpr uint32_t DiffuseFor(uint32_t shown, uint32_t modulateScale, uint32_t alpha)
    {
        auto channel = [&](int shift) { return (Channel(shown, shift) + modulateScale / 2) / modulateScale; };
        return alpha << kAlphaShift | channel(kRedShift) << kRedShift | channel(kGreenShift) << kGreenShift |
               channel(kBlueShift) << kBlueShift;
    }

    // A vertex color as drawn with a modulate texture stage that multiplies by modulateScale, made opaque.
    constexpr uint32_t ShownColor(uint32_t diffuse, uint32_t modulateScale)
    {
        auto channel = [&](int shift) {
            const uint32_t scaled = Channel(diffuse, shift) * modulateScale;
            return static_cast<uint8_t>(scaled < 0xFF ? scaled : 0xFF);
        };
        return Opaque(channel(kRedShift), channel(kGreenShift), channel(kBlueShift));
    }
}
