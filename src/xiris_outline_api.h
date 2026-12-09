#pragma once
#include <cstdint>

// XIrisSubmitActorOutlinesV1 copies a complete snapshot. A null pointer with
// count zero clears it. Actor is an opaque 32-bit identity, never dereferenced.
struct XIrisActorOutline {
    uint32_t actor, serverId, argb;
    float pixels;
    uint32_t samples;
};
static_assert(sizeof(XIrisActorOutline) == 20);
using XIrisSubmitOutlines = void (__cdecl *)(const XIrisActorOutline*, uint32_t);
