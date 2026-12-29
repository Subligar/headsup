#pragma once

#include "settings.h"
#include "tracker.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace headsup
{
    // What the debug report says of the outlines, as the plugin reads it.
    struct OutlineFacts
    {
        uint32_t toOutline  = 0; // mobs the tracker outlines
        uint32_t meshes     = 0; // meshes outlined last frame
        uint32_t bodyDraws  = 0; // the game's character draws last frame that HeadsUp put an owner to
        bool stencilTried   = false; // a mesh has been outlined at least once, so the stencil was looked at
        bool stencil        = false; // and it had stencil bits
        bool modelHook      = false;
        bool proxy          = false; // the d3d8.dll is atom0s's Direct3D 9 proxy
        std::string direct3d;        // the d3d8.dll's ProductName; never its path, which can hold the player's name
        bool xiris          = false; // XIris's outline export is there, and HeadsUp hands the outlines to it
        bool hiddenInEvent  = false;
    };

    std::string OutlineReport(const OutlineFacts& facts, const Settings& settings);
    // Why an actor has no outline, naming the row whose Outline decided when that is the reason; empty when it has one.
    std::string NoOutlineText(const ActorInfo& info);

    // The ProductName of a version resource's block, as Windows lays out its strings; empty without one.
    std::string ProductNameIn(std::u16string_view block);

    constexpr int kNoOutlineSeconds = 10;

    // Once a session: mobs were to be outlined on every frame for kNoOutlineSeconds and no mesh was.
    class NoOutlineWatch
    {
    public:
        bool Seen(double now, bool wanted, uint32_t meshes);

    private:
        std::optional<double> m_Since;
        bool m_Spoken = false;
    };
}
