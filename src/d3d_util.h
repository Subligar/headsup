#pragma once

#include "Ashita.h"
#include "copy_state.h"
#include "tracker.h"

#include <cstdint>
#include <string>
#include <vector>

namespace headsup
{
    constexpr const char* kDirect3DModule = "d3d8.dll";

    bool IsDeclarationHandle(DWORD vertexShader);
    bool BoundFvf(IDirect3DDevice8* device, DWORD& fvf);
    // atom0s's Direct3D 9 proxy, whose GetTexture never lets go of the reference it takes.
    bool GetTextureLeaks();
    // The d3d8.dll's ProductName from its version info.
    std::string Direct3DProductName();

    CopyState ReadCopyState(IDirect3DDevice8* device);
    void RestoreCopyState(IDirect3DDevice8* device, const CopyState& state);

    // FindOwner over the current stack.
    const ActorInfo* FindOwnerOnStack(const Tracker& tracker);
#ifdef HEADSUP_DEV
    // Every entity FindOwnerOnStack's scan meets, nearest first: bytes above the game's return address it starts at,
    // and the game's return addresses passed on the way (frames). For the developer's draw dump.
    struct StackOwner
    {
        uint16_t index;
        uint32_t bytes, frames;
    };
    std::vector<StackOwner> OwnersOnStack(const Tracker& tracker);
#endif
}
