#pragma once
#include <cstdint>

// XIris 1.0.16 copies a complete snapshot per source. Count zero clears
// just that source. Actor is an opaque 32-bit identity, never dereferenced.
struct XIrisActorOutline {
    uint32_t actor, serverId, argb;
    float pixels;
    uint32_t samples;
};
static_assert(sizeof(XIrisActorOutline) == 20);
using XIrisSetOutlines = void (__cdecl *)(const char* source, const XIrisActorOutline* entries, uint32_t count);
