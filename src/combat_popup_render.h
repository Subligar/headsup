#pragma once

#include "Ashita.h"
#include "combat_popup.h"
#include "frame_cache.h"
#include "gpu.h"

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace headsup
{
    // Screen pixels between the Combat Text page's columns.
    constexpr float kPopupColumnGap = 2.0f;

    // The combat popups' words as GDI text inside an edge, in textures shared by every popup that shows the same
    // words in the same font, weight, color, height and edge, drawn at the game's depth. It is apart from NameplateRenderer, which lets
    // go of its textures while nameplates are off, so popups draw with nameplates off.
    class CombatPopupRender
    {
    public:
        // Into the scene image, toX by toY times the screen, inside the caller's saved states, in the font at a GDI
        // weight, the edge reaching edge screen pixels around the letters in outlineColor (opaque ARGB), over columns
        // in a faint white, grown to hold the words on you (FitColumns) until there are no columns.
        void Draw(IDirect3DDevice8* device, const std::vector<ShownCombatPopup>& popups, const std::string& font, int weight,
            int edge, uint32_t outlineColor, float toX, float toY, const std::vector<SquareQuad>& columns, uint32_t you);
        // Once GDI or Direct3D refused a texture: nothing more is drawn until HeadsUp reloads.
        bool Failed() const { return m_Failed; }
        // What was refused, once.
        std::string TakeFailure();
        void Release();
        void SetGameFont(std::optional<GameFontFace> face) { m_Text.SetGameFont(std::move(face)); }

    private:
        struct Texture
        {
            IDirect3DTexture8* texture = nullptr;
            float u = 0.0f, v = 0.0f; // the image's share of its power-of-two texture
            CombatTextSize size;
        };
        bool Prepare(IDirect3DDevice8* device, Texture& t, const std::string& words, uint32_t color, const std::string& font,
            int weight, int raster, int edge, uint32_t outlineColor);
        void Fail(std::string what);

        GdiText m_Text;
        // font, weight, words, color, raster, edge, the edge's color
        FrameCache<std::tuple<std::string, int, std::string, uint32_t, int, int, uint32_t>, Texture> m_Textures;
        IDirect3DTexture8* m_White = nullptr; // one opaque white pixel, under the columns' tint
        float m_WhiteU = 0.0f, m_WhiteV = 0.0f;
        ColumnGrowths m_Grown{};
        uint32_t m_Frame = 0;
        bool m_Failed    = false;
        std::string m_Failure;
    };
}
