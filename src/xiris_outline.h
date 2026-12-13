#pragma once

#include "argb.h"
#include "outline_math.h"
#include "settings.h"
#include "tracker.h"

#include <cstdint>
#include <vector>

// XIris's outlines for plugins (docs/PLUGINS.md in KraturLabs/XIris). It draws characters itself, so the mesh hook never
// sees them: it takes a list of who to outline instead, copies it, and drops it when two frames pass without a new one.
struct XIrisActorOutline
{
    uint32_t actor; // never read through
    uint32_t serverId;
    uint32_t argb; // its alpha is the opacity
    float pixels;
    uint32_t samples; // copies around the circle
};
static_assert(sizeof(XIrisActorOutline) == 20, "XIris reads this layout");

namespace headsup
{
    constexpr const char* kXIrisOutlinesExport = "XIrisSetActorOutlinesV1"; // of its d3d8.dll

    // What DrawOutlined would draw around each outlined actor.
    inline std::vector<XIrisActorOutline> XIrisOutlines(const Tracker& tracker, const Settings& settings)
    {
        std::vector<XIrisActorOutline> list;
        if (tracker.OutlinedCount() == 0) return list;
        for (const ActorPtr actor : tracker.Actors())
            if (const ActorInfo* info = tracker.Find(actor); info != nullptr && info->outline)
                list.push_back({actor, info->serverId, WithAlpha(Opaque(info->argb), info->outlineAlpha),
                    OutlinePixels(settings.outlineThickness), static_cast<uint32_t>(settings.smoothness)});
        return list;
    }
}
