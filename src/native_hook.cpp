#include "native_hook.h"

#include "Ashita.h"
#include "bytes.h"
#include "name_frame.h"
#include "native_locate.h"
#include "pointer_keys.h"
#include "tracker.h"
#include "window_skin.h"

#ifdef HEADSUP_DEV
#include "namedump.h"
#include "popuplog.h"
#endif

#include <algorithm>
#include <cmath>
#include <climits>
#include <cstdio>
#include <array>
#include <cstring>
#include <utility>
#include <vector>

extern "C"
{
    uintptr_t g_HeadsUpNameResume = 0;
    uintptr_t g_HeadsUpNameExit   = 0;
    void HeadsUpNameGate();
    uint32_t g_HeadsUpNameActor        = 0;
    uintptr_t g_HeadsUpEntityNameDraw = 0;
    void HeadsUpEntityNameGate();
    __attribute__((used)) uint32_t HeadsUpOnName(uint32_t frame);
    uintptr_t g_HeadsUpModelDraw = 0;
    uint32_t g_HeadsUpModelDepth = 0;
    uint32_t g_HeadsUpModelActors[8]  = {};
    uint32_t g_HeadsUpModelReturns[8] = {};
    void HeadsUpModelGate();
    void HeadsUpModelBack();
    uintptr_t g_HeadsUpArrowDraw = 0;
    void HeadsUpArrowGate();
    __attribute__((used)) uint32_t HeadsUpOnArrow(const uint32_t* arguments, uint32_t returnAddress);
    uintptr_t g_HeadsUpWindowDraw = 0;
    void HeadsUpWindowGate();
    __attribute__((used)) uint32_t HeadsUpOnWindowDraw(uint32_t mcd);
    __attribute__((used)) void HeadsUpAfterWindowDraw();
    BOOL __stdcall HeadsUpWindowRect(HWND window, RECT* rect);
    uintptr_t g_HeadsUpMoveResume = 0;
    void HeadsUpMoveGate();
    __attribute__((used)) void HeadsUpOnGameMove(uint32_t mcd, uint32_t* frame);
    uintptr_t g_HeadsUpWindowBuild = 0;
    void HeadsUpBuildGate();
    __attribute__((used)) void HeadsUpOnBuilt(uint32_t mcd);
    uintptr_t g_HeadsUpCombatTextDraw = 0;
    void HeadsUpCombatTextGate();
    __attribute__((used)) uint32_t HeadsUpOnCombatText(const uint32_t* arguments);
    __attribute__((used)) void HeadsUpAfterCombatText();
    uintptr_t g_HeadsUpPopupColor = 0;
    void HeadsUpPopupStartGate();
    __attribute__((used)) void HeadsUpOnPopupStarted(uintptr_t task);
    int __stdcall HeadsUpSystemMetric(int index);
    float g_HeadsUpImGuiScale[2] = {1.0f, 1.0f}; // ImGui's pixels per client pixel, across and down
    uintptr_t g_HeadsUpAddMousePos = 0;
    void HeadsUpImGuiMouseGate();
    uintptr_t g_HeadsUpImGuiHover = 0;
    void HeadsUpImGuiHoverGate();
}

// Entered by a jump from MCD::MoveTo's start (thiscall: ecx the window, then x and y): HeadsUp may change where it goes
// before the game moves it, then the move runs from its sub esp,0Ch; mov ax,[esp+14h] (kMoveGateBytes).
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpMoveGate
_HeadsUpMoveGate:
    .intel_syntax noprefix
    pushfd
    pushad
    lea eax, [esp + 36]
    push eax
    push ecx
    call _HeadsUpOnGameMove
    add esp, 8
    popad
    popfd
    sub esp, 12
    mov ax, word ptr [esp + 20]
    jmp dword ptr [_g_HeadsUpMoveResume]
    .att_syntax prefix
)");

// In place of the call that builds a window from the menu catalog (thiscall: ecx the new window, its descriptor the
// one argument): builds it, then lets HeadsUp note where it goes before the game works out a place from it.
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpBuildGate
_HeadsUpBuildGate:
    .intel_syntax noprefix
    push ecx
    push dword ptr [esp + 8]
    call dword ptr [_g_HeadsUpWindowBuild]
    pop ecx
    pushad
    push ecx
    call _HeadsUpOnBuilt
    add esp, 4
    popad
    ret 4
    .att_syntax prefix
)");

// Entered by a jump from the routine's hook, so esp is the routine's frame once the flags and registers saved here are
// skipped. The game's x87 stack is not empty there and HeadsUp's code needs it empty, hence fxsave and fninit (keeping
// the game's control word). On 0 it runs the routine's own xor edx,edx; xor ebp,ebp; xor esi,esi (kNameHookBytes),
// which the jump replaced, before resuming.
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpNameGate
_HeadsUpNameGate:
    .intel_syntax noprefix
    pushfd
    pushad
    mov eax, esp
    lea ecx, [eax + 36]
    sub esp, 544
    and esp, 0xFFFFFFF0
    mov [esp + 512], eax
    fxsave [esp]
    fninit
    fldcw [esp]
    cld
    push ecx
    call _HeadsUpOnName
    add esp, 4
    mov [esp + 516], eax
    fxrstor [esp]
    mov eax, [esp + 516]
    mov esp, [esp + 512]
    test eax, eax
    jz .LHeadsUpNameResume
    popad
    popfd
    jmp dword ptr [_g_HeadsUpNameExit]
.LHeadsUpNameResume:
    popad
    popfd
    xor edx, edx
    xor ebp, ebp
    xor esi, esi
    jmp dword ptr [_g_HeadsUpNameResume]
    .att_syntax prefix
)");

// In place of the game's calls that draw one character's model, whose first argument is its actor. It notes the actor
// and swaps the return for HeadsUpModelBack, which forgets it. A model drawn inside another stacks, up to eight deep
// (the size of the arrays); one deeper goes through unnoted, its draws the next one out's.
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpModelGate
_HeadsUpModelGate:
    .intel_syntax noprefix
    push eax
    mov eax, dword ptr [_g_HeadsUpModelDepth]
    cmp eax, 8
    jae .LHeadsUpModelUnnoted
    push edx
    mov edx, dword ptr [esp + 8]
    mov dword ptr [_g_HeadsUpModelReturns + eax*4], edx
    mov edx, dword ptr [esp + 12]
    mov dword ptr [_g_HeadsUpModelActors + eax*4], edx
    inc eax
    mov dword ptr [_g_HeadsUpModelDepth], eax
    pop edx
    pop eax
    mov dword ptr [esp], offset _HeadsUpModelBack
    jmp dword ptr [_g_HeadsUpModelDraw]
.LHeadsUpModelUnnoted:
    pop eax
    jmp dword ptr [_g_HeadsUpModelDraw]
    .globl _HeadsUpModelBack
_HeadsUpModelBack:
    sub esp, 4
    push eax
    mov eax, dword ptr [_g_HeadsUpModelDepth]
    dec eax
    mov dword ptr [_g_HeadsUpModelDepth], eax
    mov eax, dword ptr [_g_HeadsUpModelReturns + eax*4]
    mov dword ptr [esp + 4], eax
    pop eax
    ret
    .att_syntax prefix
)");

// In place of the entity loop's call into the wrapper that draws an entity's name, which takes the actor in ecx and
// drops it before the routine runs. It goes on to whatever the call went to, the wrapper or another plugin's hook on it.
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpEntityNameGate
_HeadsUpEntityNameGate:
    .intel_syntax noprefix
    mov dword ptr [_g_HeadsUpNameActor], ecx
    jmp dword ptr [_g_HeadsUpEntityNameDraw]
    .att_syntax prefix
)");

// In place of Ashita's calls to ImGuiIO::AddMousePosEvent (ecx the io, x in xmm1, y in xmm2): the client position in
// ImGui's pixels, then on to the call's target. No mouse is -FLT_MAX, which scales to -inf, which ImGui takes the same.
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpImGuiMouseGate
_HeadsUpImGuiMouseGate:
    .intel_syntax noprefix
    mulss xmm1, dword ptr [_g_HeadsUpImGuiScale]
    mulss xmm2, dword ptr [_g_HeadsUpImGuiScale + 4]
    jmp dword ptr [_g_HeadsUpAddMousePos]
    .att_syntax prefix
)");

// In place of Ashita's call that updates ImGui's hovered window from a button press's client point, the ImVec2 at ecx
// on its stack: the point in ImGui's pixels, so the press goes to the window under it and not to the game.
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpImGuiHoverGate
_HeadsUpImGuiHoverGate:
    .intel_syntax noprefix
    movss xmm0, dword ptr [ecx]
    mulss xmm0, dword ptr [_g_HeadsUpImGuiScale]
    movss dword ptr [ecx], xmm0
    movss xmm0, dword ptr [ecx + 4]
    mulss xmm0, dword ptr [_g_HeadsUpImGuiScale + 4]
    movss dword ptr [ecx + 4], xmm0
    jmp dword ptr [_g_HeadsUpImGuiHover]
    .att_syntax prefix
)");

// Called in place of the shape draw, a thiscall: ecx is the arrow's shape and the stack holds the return address, then
// the eight arguments. A call boundary, so the x87 stack is empty. On 0 it jumps on to the shape draw with all of that
// as it was; otherwise it returns and pops the arguments as the shape draw would (kArrowArgumentBytes).
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpArrowGate
_HeadsUpArrowGate:
    .intel_syntax noprefix
    push ecx
    lea eax, [esp + 8]
    push dword ptr [esp + 4]
    push eax
    call _HeadsUpOnArrow
    add esp, 8
    pop ecx
    test eax, eax
    jnz .LHeadsUpArrowSkip
    jmp dword ptr [_g_HeadsUpArrowDraw]
.LHeadsUpArrowSkip:
    ret 32
    .att_syntax prefix
)");

// Called in place of the menu window draw, a thiscall with ecx the window's MCD and no stack arguments. On 0 it jumps
// on to the window draw with ecx as it was; on 1 it returns without drawing, with no arguments to pop; on 2 it calls
// the window draw and tells HeadsUp when it is back, which drops the draw calls made in between (kWindowSilent).
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpWindowGate
_HeadsUpWindowGate:
    .intel_syntax noprefix
    push ecx
    push ecx
    call _HeadsUpOnWindowDraw
    add esp, 4
    pop ecx
    cmp eax, 1
    je .LHeadsUpWindowSkip
    ja .LHeadsUpWindowSilent
    jmp dword ptr [_g_HeadsUpWindowDraw]
.LHeadsUpWindowSilent:
    call dword ptr [_g_HeadsUpWindowDraw]
    call _HeadsUpAfterWindowDraw
.LHeadsUpWindowSkip:
    ret
    .att_syntax prefix
)");

// Called in place of the combat popup's text draw, a cdecl of five arguments its caller pops. On 0 it jumps on to the
// draw with the stack as it was; otherwise it calls the draw with the same five arguments, then tells HeadsUp the draw
// is back, keeping the draw's eax for the caller.
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpCombatTextGate
_HeadsUpCombatTextGate:
    .intel_syntax noprefix
    lea eax, [esp + 4]
    push eax
    call _HeadsUpOnCombatText
    add esp, 4
    test eax, eax
    jnz .LHeadsUpCombatTextTaken
    jmp dword ptr [_g_HeadsUpCombatTextDraw]
.LHeadsUpCombatTextTaken:
    push dword ptr [esp + 20]
    push dword ptr [esp + 20]
    push dword ptr [esp + 20]
    push dword ptr [esp + 20]
    push dword ptr [esp + 20]
    call dword ptr [_g_HeadsUpCombatTextDraw]
    add esp, 20
    push eax
    call _HeadsUpAfterCombatText
    pop eax
    ret
    .att_syntax prefix
)");

// Called in place of the color call just after the game starts a popup's effect, its task in esi: tells HeadsUp of the
// task, then jumps on to the color routine with the stack as it was.
asm(R"(
    .text
    .p2align 4
    .globl _HeadsUpPopupStartGate
_HeadsUpPopupStartGate:
    .intel_syntax noprefix
    push esi
    call _HeadsUpOnPopupStarted
    add esp, 4
    jmp dword ptr [_g_HeadsUpPopupColor]
    .att_syntax prefix
)");

namespace headsup
{
    bool WriteCode(uint8_t* at, const uint8_t* bytes, size_t count)
    {
        DWORD old = 0;
        if (!VirtualProtect(at, count, PAGE_EXECUTE_READWRITE, &old)) return false;
        std::memcpy(at, bytes, count);
        FlushInstructionCache(GetCurrentProcess(), at, count);
        VirtualProtect(at, count, old, &old);
        return true;
    }

    namespace
    {
        constexpr char kCodeSection[]     = ".text";
        constexpr char kConstSection[]    = ".rdata";
        constexpr char kDataSection[]     = ".data";
        constexpr char kCodeNotRead[]     = "the client's code could not be read";
        constexpr char kCodeNotChanged[]  = "the client's code could not be changed";
        constexpr DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
            PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;

        template <typename T>
        uint32_t Address(T* at)
        {
            return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(at));
        }

        static_assert(sizeof(kNameHookBytes) == kBranchLength + 1, "the hook is a jump and one nop");
        static_assert(kArrowArgumentBytes == 32, "the arrow gate's ret 32");
        static_assert(kCombatTextArgumentBytes == 20, "the combat text gate's five pushes and add esp, 20");
        constexpr uint32_t kCombatTextArgument = 1; // the place, then the text
        static_assert(std::size(g_HeadsUpModelActors) == 8 && std::size(g_HeadsUpModelReturns) == 8,
            "the model gate's eight deep");
        constexpr uint32_t kArrowColorArgument = 4; // x, y, scale x, scale y, then the color

        // Written at Present and read by OnArrow, both on the render thread, so never at once.
        uint32_t g_PickedReturn = 0; // where the candidate's arrow call returns to
        bool g_HideArrows       = false;
        HiddenWindows g_HiddenWindows;
        // The gate's answers. A silenced window's draw runs, as it also counts down a closing window and marks its
        // greyed buttons, and the Direct3D calls made inside it are dropped.
        constexpr uint32_t kWindowDrawn = 0, kWindowSkipped = 1, kWindowSilent = 2;
        bool g_SilentDraw = false;  // inside a silenced window's draw
        // While the game's fish bar is hidden, the party window's draw keeps only what lands in its own rectangle.
        bool g_FishBarHidden = false, g_KeepInside = false;
        WindowRect g_KeptWindow{};
        WindowKeyList g_HiddenKeys; // the windows the player hides
        WindowKeyList g_ExtraKeys;  // and a developer build's extras
        uint8_t* g_CompassShown = nullptr; // LocateCompassShown's answer byte, while the window hook runs
        constexpr uint8_t kCompassHidden = 0;
        // The rectangles of those that drew, in menu pixels: this frame's as they come, and the last whole frame's.
        std::array<WindowRect, kMaxWindowKeys> g_HiddenRects{}, g_ShownHiddenRects{};
        size_t g_HiddenRectCount = 0, g_ShownHiddenRectCount = 0;
        std::optional<WindowPlacing> g_Placing; // windows are placed while it is set
        uint32_t g_TitleText = 0;           // the strip title's text object in its owner; 0 when it was not found
        PlacedText g_TitlePlace;
        WindowKeyList g_SeenWindows;        // those that opened since HeadsUp loaded
        std::vector<std::optional<int>> g_ViewShifts; // the player's, by view of WindowViews()
        struct KeyPlace
        {
            WindowKey key;
            int x, y;
            WindowAnchor anchor = WindowAnchor::TopLeft; // a pin's
            int width = 0, height = 0;                   // a window seen's
        };
        std::array<KeyPlace, kMaxWindowKeys> g_Pins{}; // the player's places, by window
        size_t g_PinCount = 0;
        std::array<KeyPlace, kMaxWindowKeys> g_LastPlaces{}; // where each window seen last stood
        size_t g_LastPlaceCount = 0;

        KeyPlace* PlaceIn(std::span<KeyPlace> places, const WindowKey& key)
        {
            const auto at = std::ranges::find(places, key, &KeyPlace::key);
            return at != places.end() ? &*at : nullptr;
        }
        // How far a pinned window width by height moves from origin to put its anchor's point at the player's place.
        WindowSpot PinMove(const KeyPlace& pin, WindowSpot origin, int width, int height, const HelpBand& band)
        {
            const WindowSpot corner =
                CornerOf(pin.anchor, WindowSpot{pin.x, pin.y}, width, height, band.screenRight, band.screenBottom);
            return WindowSpot{corner.left - origin.left, corner.top - origin.top};
        }
        WindowKeyList g_DrawnWindows; // those that drew since TakeOpen last ran
        WindowPlacements g_Placements;      // where each moved window came from and went
        uint32_t g_WindowFrame = 0;         // counts WindowHook::NewFrame
        uintptr_t g_WindowMoveTo = 0;       // MCD::MoveTo, or 0 when it was not found
        bool g_OwnMove           = false;   // while HeadsUp's own MoveTo runs, which the game's move leaves be
        constexpr uint32_t kMoveGateBytes = 8; // MoveTo's sub esp,0Ch; mov ax,[esp+14h], which its gate runs
        uint32_t g_WindowList    = 0;       // the list the game's window draw loop walks, or 0 when it was not found
        // The frame's windows from that list, read at its first window draw, and what they were found to need.
        std::array<OpenWindow, kMaxWindowKeys> g_OpenWindows{};
        std::array<FrameWindow, kMaxWindowKeys> g_FrameWindows{};
        std::array<ButtonSpot, kMaxListLinks> g_Buttons{}; // the buttons of the window MoveTo moves
        uint32_t g_PlannedFrame = 0;     // the frame whose first window draw placed its windows
        WindowKeyList g_PlannedKeys;     // the windows shown at the last Present's plan
        FrameShifts g_FrameShifts;
        int g_StripShift = 0, g_WindowsBand = 0;
        using WindowMoveToFn     = void(__attribute__((thiscall))*)(uintptr_t mcd, int x, int y);
        using WindowGetRectFn    = void(__attribute__((thiscall))*)(uintptr_t mcd, int16_t* place);
        uintptr_t g_WindowGetRect = 0;     // MCD::GetRect, or 0 when it was not found
        uintptr_t g_WindowEntryRect = 0;   // MCD::GetEntryRect, or 0 when it was not found
        uint32_t g_PickedColor  = 0;
        uintptr_t g_RangeColor  = 0; // the window's thiscall that picks the candidate arrow's color
        using RangeColorFn      = uint32_t(__attribute__((thiscall))*)(const void* window, uintptr_t you, uintptr_t candidate,
            uint32_t inRange, uint32_t outOfRange, uint32_t third);
        bool g_FixPointer       = false;
        uintptr_t g_ControllerGlobal = 0; // where the game keeps its mouse controller
        uintptr_t g_ShowPointer      = 0; // the controller's thiscall that shows (1) or hides (0) the pointer
        using ShowPointerFn          = void(__attribute__((thiscall))*)(uintptr_t controller, int shown);
        uintptr_t g_MouseUse         = 0; // the controller's thiscall that turns mouse use on (1) or off (0)
        using MouseUseFn             = void(__attribute__((thiscall))*)(uintptr_t controller, int on);
        std::vector<uint8_t> g_KeepKeys;

        // In place of the game's call that turns mouse use off after a key set off a command.
        __attribute__((thiscall)) void MouseOffUnlessKept(uintptr_t controller, int on)
        {
            const auto down = [](uint8_t vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
            if (on == 0 && !g_KeepKeys.empty() && KeepsPointer(down, g_KeepKeys)) return;
            reinterpret_cast<MouseUseFn>(g_MouseUse)(controller, on);
        }

        constexpr uint32_t kGuessBytes = 6; // a call through the import table, or a load from it into a register
        static_assert(kGuessBytes >= kBranchLength && kGuessBytes <= CodePatch::kMaxBytes &&
                          sizeof(kNameHookBytes) <= CodePatch::kMaxBytes,
            "each patch fits a CodePatch");

        // Return addresses of the calls into the routine, as loaded; set before the hook goes in and fixed while it is.
        std::vector<uint32_t> g_CallerReturns;
        uint32_t g_EntityCaller = 0; // the one of them entities' names come back to

        // Written at Present and read by OnName, both on the render thread, so never at once.
        IDirect3DDevice8* g_Device = nullptr;
        std::vector<NameOwner> g_Owners; // by actor
        NameAdvances g_NameAdvances{};   // all 0 until the game's font is read
        bool g_HideNames = false;        // every name goes, whatever its owner's action: a clean screenshot's frame
        NameFrame g_Drawn[kMaxEntities];
        uint32_t g_DrawnFrame[kMaxEntities] = {};
        uint32_t g_Frame                    = 1;
        NameStats g_Stats;
        // Held until the next frame: a Direct3D 9 layer frees its wrapper of the game's surface once the game moves on.
        IDirect3DSurface8* g_SceneTarget    = nullptr;
        IDirect3DSurface8* g_SceneDepth     = nullptr;

        // Written at Present and read by OnCombatText and the plugin's draw hook, all on the render thread.
        bool g_TakeCombatText = false;
        CombatPopupList g_CombatPopups;
        IDirect3DSurface8* g_CombatTarget = nullptr; // held, as the names'
        IDirect3DSurface8* g_CombatDepth  = nullptr;
        uint32_t g_CombatTargetWidth = 0, g_CombatTargetHeight = 0;
        // Written by the tie gates, on the game's thread, and read at the popup's draw.
        PopupTies g_PopupTies;
        EarlyPopups g_EarlyPopups;
        SentActions g_SentActions;
        uintptr_t g_PopupDecision = 0, g_PopupParticleBuild = 0, g_PopupParse = 0, g_PopupShow = 0;

        void LetGo(IDirect3DSurface8*& surface)
        {
            if (surface != nullptr) surface->Release();
            surface = nullptr;
        }

        using PopupParseFn = uint8_t*(__attribute__((thiscall))*)(uint8_t* action, const uint8_t* bits);
        using PopupShowFn  = void(__cdecl*)(uint8_t* action, uint32_t index, uint32_t slot);
        uint32_t TargetRecords(const uint8_t* record)
        {
            return static_cast<uint32_t>(std::max<int16_t>(ReadAt<int16_t>(record, kRecordTargetCount), 0));
        }
        using PopupDecisionFn = uint8_t(__cdecl*)(const uint32_t* actor, const uint32_t* target, uint32_t message,
            uint32_t popup, uint8_t* kind);
        using PopupParticleBuildFn = uint8_t*(__attribute__((thiscall))*)(uint8_t* particle, const uint8_t* generator);
        // The game's three popup effects' handles and their start, and the color class routine, for popups HeadsUp
        // starts itself; the start is 0 when they were not found.
        std::array<uint32_t, kPopupEffectCount> g_PopupEffects{};
        uintptr_t g_PopupEffectStart = 0, g_PopupColorClass = 0;

        // In place of the game's popup decision (LocatePopupTies), on its stack: nothing here may allocate, throw or
        // call Ashita, nor in PopupParticleBuild.
        // Also in place of the chat line's decision (popup 0) while the early calls are in.
        uint8_t __cdecl PopupDecision(const uint32_t* actor, const uint32_t* target, uint32_t message, uint32_t popup,
            uint8_t* kind)
        {
            if (const std::optional<uint8_t> early = g_EarlyPopups.Answer(popup != 0)) return *early;
            const uint8_t game = reinterpret_cast<PopupDecisionFn>(g_PopupDecision)(actor, target, message, popup, kind);
            if (popup == 0) return game;
            const uint8_t gameKind = *kind;
            uint8_t answer         = g_PopupTies.Decide(actor, target, message, actor[kPopupDecisionValue], game, *kind);
            if (answer == 0 && !g_PopupTies.Decided(PopupEvent{message, actor[0], target[0], *kind}))
            {
                answer = kPopupNo;
                *kind  = gameKind;
            }
#ifdef HEADSUP_DEV
            LogPopupDecision(message, actor[kPopupDecisionValue], actor, target, game, answer, *kind);
#endif
            return answer;
        }

        // The game's action and the mark of its target record index, or none when it has no such record.
        // The game's action's target record index, or none when it has no such record.
        uint8_t* TargetRecord(uint8_t* action, uint32_t index)
        {
            const uint8_t* record = ReadAt<const uint8_t*>(action, kActionRecord);
            if (record == nullptr || index >= std::min<uint32_t>(TargetRecords(record), kMostTargets)) return nullptr;
            uint8_t* targets = ReadAt<uint8_t*>(record, kRecordTargets);
            return targets != nullptr ? targets + index * kTargetSize : nullptr;
        }
        uint16_t* MarkOf(uint8_t* target) { return reinterpret_cast<uint16_t*>(target + kTargetEarlyMark); }
        uint32_t* MessageOf(uint8_t* target) { return reinterpret_cast<uint32_t*>(target + kTargetMessage); }

        // In place of the game's show of an action's next target record: skips the popup it started early, and gives
        // the start a status message an addon blanked.
        void __cdecl PopupShowNext(uint8_t* action, uint32_t index, uint32_t slot)
        {
            uint8_t* target = TargetRecord(action, index);
            g_EarlyPopups.Show(target != nullptr ? MarkOf(target) : nullptr, target != nullptr ? MessageOf(target) : nullptr);
#ifdef HEADSUP_DEV
            LogPopupShow(Address(action), index, g_EarlyPopups.Answer(true).has_value(), g_PopupShow);
#endif
            reinterpret_cast<PopupShowFn>(g_PopupShow)(action, index, slot);
            g_EarlyPopups.Shown();
        }

        // In place of the game's parse of an action packet: once it is parsed, each target record is marked with the
        // status message the server sent where an addon blanked it, and each one's popup starts now, through the
        // game's own start, as if its hit had landed. The chat line waits for the hit.
        __attribute__((thiscall)) uint8_t* PopupParse(uint8_t* action, const uint8_t* bits)
        {
            uint8_t* parsed = reinterpret_cast<PopupParseFn>(g_PopupParse)(action, bits);
            const uint8_t* record = parsed != nullptr ? ReadAt<const uint8_t*>(parsed, kActionRecord) : nullptr;
            if (record == nullptr) return parsed;
            const uint32_t records = std::min<uint32_t>(TargetRecords(record), kMostTargets);
            const std::optional<SentAction> sent = g_SentActions.Take(ReadAt<uint32_t>(record, kRecordActorId), static_cast<uint8_t>(records));
            for (uint32_t index = 0; index < records; ++index)
                if (uint8_t* target = TargetRecord(parsed, index))
                    g_EarlyPopups.Parsed(MarkOf(target), MessageOf(target), sent && index < sent->records ? sent->messages[index] : 0);
            if (!g_TakeCombatText) return parsed;
            constexpr uint32_t kFirstSlot = 0; // additional effects and spikes wait for the animation, as the game's do
            for (uint32_t index = 0; index < records; ++index)
            {
                uint8_t* target = TargetRecord(parsed, index);
                if (target == nullptr || !g_EarlyPopups.Begin(MarkOf(target), MessageOf(target))) break;
#ifdef HEADSUP_DEV
                LogPopupEarly(Address(parsed), index, g_PopupShow);
#endif
                reinterpret_cast<PopupShowFn>(g_PopupShow)(parsed, index, kFirstSlot);
                g_EarlyPopups.End();
            }
            return parsed;
        }

        __attribute__((thiscall)) uint8_t* PopupParticleBuild(uint8_t* particle, const uint8_t* generator)
        {
            uint8_t* built      = reinterpret_cast<PopupParticleBuildFn>(g_PopupParticleBuild)(particle, generator);
            const uint32_t task = generator != nullptr ? ReadAt<uint32_t>(generator, kPopupGeneratorTask) : 0;
            g_PopupTies.Built(Address(particle), task);
#ifdef HEADSUP_DEV
            LogPopupParticle(Address(particle), task, reinterpret_cast<const char*>(particle + kCombatTextOffset),
                g_PopupTies.Of(Address(particle)));
#endif
            return built;
        }

        // Popups go into target and depth, which are held, and the image's size.
        void HoldCombatTarget(IDirect3DSurface8* target, IDirect3DSurface8* depth)
        {
            D3DSURFACE_DESC desc{};
            g_CombatTarget = target;
            g_CombatDepth  = depth;
            if (FAILED(target->GetDesc(&desc)))
            {
                LetGo(g_CombatTarget);
                LetGo(g_CombatDepth);
                return;
            }
            g_CombatTargetWidth  = desc.Width;
            g_CombatTargetHeight = desc.Height;
        }

        // Where the game draws the frame's first popup: its image, depth buffer and the image's size.
        void NoteCombatTarget()
        {
            if (g_CombatTarget != nullptr || g_Device == nullptr) return;
            IDirect3DSurface8* target = nullptr;
            IDirect3DSurface8* depth  = nullptr;
            if (FAILED(g_Device->GetRenderTarget(&target)) || target == nullptr) return;
            if (FAILED(g_Device->GetDepthStencilSurface(&depth))) depth = nullptr;
            HoldCombatTarget(target, depth);
        }

        const NameOwner* FindOwner(uint32_t actor)
        {
            const auto it = std::lower_bound(g_Owners.begin(), g_Owners.end(), actor,
                [](const NameOwner& owner, uint32_t value) { return owner.actor < value; });
            return it != g_Owners.end() && it->actor == actor && it->index < kMaxEntities ? &*it : nullptr;
        }

        // Where the game is drawing names right now: the scene's image and depth buffer.
        void NoteScene()
        {
            if (g_SceneTarget != nullptr || g_Device == nullptr) return;
            IDirect3DSurface8* target = nullptr;
            IDirect3DSurface8* depth  = nullptr;
            if (FAILED(g_Device->GetRenderTarget(&target)) || target == nullptr) return;
            if (FAILED(g_Device->GetDepthStencilSurface(&depth))) depth = nullptr;
            g_SceneTarget = target;
            g_SceneDepth  = depth;
        }

        const uint8_t* Pointer(uint32_t address)
        {
            return reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(address));
        }

        bool FindSection(const uint8_t* base, const char* name, ImageSection& section)
        {
            const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
            if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
            if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
            const auto* header = IMAGE_FIRST_SECTION(nt);
            for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++header)
            {
                if (std::strncmp(reinterpret_cast<const char*>(header->Name), name, sizeof(header->Name)) != 0) continue;
                section = {header->VirtualAddress, base + header->VirtualAddress, header->Misc.VirtualSize};
                return Readable(section.bytes, section.size);
            }
            return false;
        }

        // A module's image, its code in text; nullptr, with why, when it is not loaded or its code cannot be read.
        uint8_t* ModuleCode(const char* module, ImageSection& text, std::string& why)
        {
            auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleA(module));
            if (base == nullptr) why = std::string(module) + " is not loaded";
            else if (!FindSection(base, kCodeSection, text)) why = kCodeNotRead;
            else return base;
            return nullptr;
        }

        uint8_t* GameCode(ImageSection& text, std::string& why) { return ModuleCode(kGameModule, text, why); }

        // Whether count bytes at at lie in the readable image at base, whose headers FindSection has checked.
        bool InImage(const uint8_t* base, const uint8_t* at, size_t count)
        {
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(
                base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
            return at >= base && at + count <= base + nt->OptionalHeader.SizeOfImage && Readable(at, count);
        }

        // A patch Stop could not take back, or another tool's patch over it that may call on into HeadsUp's gate,
        // would send the game into a freed DLL: the DLL stays loaded until the game closes, its gates passing all on.
        std::string KeptLoaded(std::string failure)
        {
            if (failure.empty()) return failure;
            HMODULE self = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&g_HiddenWindows), &self);
            return failure + "; HeadsUp stays in memory until the game closes";
        }

        // Puts the game's bytes back in what: why they did not all go back, or an empty string.
        std::string TakeOut(std::span<const CodePatch> patches, const char* what)
        {
            switch (Restore(patches, WriteCode))
            {
            case Restored::All: return "";
            case Restored::ChangedSince:
                return KeptLoaded(std::string("HeadsUp's hook in ") + what +
                                  " was written over by another tool, so it was left as it is");
            case Restored::NotWritten:
                return KeptLoaded(std::string("HeadsUp's hook in ") + what + " could not be taken out");
            }
            return "";
        }

        // Why the patches did not go in, or an empty string.
        std::string PutIn(std::span<CodePatch> patches)
        {
            switch (Apply(patches, WriteCode))
            {
            case Applied::All: return "";
            case Applied::None: return kCodeNotChanged;
            case Applied::Partly:
                return KeptLoaded(std::string(kCodeNotChanged) + ", and some of it could not be put back");
            }
            return "";
        }
    }

    bool Readable(const uint8_t* at, size_t bytes)
    {
        while (bytes > 0)
        {
            MEMORY_BASIC_INFORMATION info{};
            if (VirtualQuery(at, &info, sizeof(info)) != sizeof(info)) return false;
            if (info.State != MEM_COMMIT || (info.Protect & kReadable) == 0 || (info.Protect & PAGE_GUARD) != 0)
                return false;
            const auto* end   = static_cast<const uint8_t*>(info.BaseAddress) + info.RegionSize;
            const size_t step = std::min(bytes, static_cast<size_t>(end - at));
            at += step;
            bytes -= step;
        }
        return true;
    }

#ifdef HEADSUP_DEV
    std::span<const uint32_t> NameHook::CallerReturns() const { return g_CallerReturns; }
#endif

    void NameHook::SetDevice(IDirect3DDevice8* device) { g_Device = device; }

    void NameHook::NewFrame(std::vector<NameOwner> owners)
    {
        ++g_Frame;
        g_Stats = {};
        LetGo(g_SceneTarget);
        LetGo(g_SceneDepth);
        std::sort(owners.begin(), owners.end(), [](const NameOwner& a, const NameOwner& b) { return a.actor < b.actor; });
        g_Owners    = std::move(owners);
        g_HideNames = false;
    }

    void NameHook::HideAll() { g_HideNames = true; }

    void NameHook::SetNameAdvances(const NameAdvances& advances) { g_NameAdvances = advances; }

    const NameFrame* NameHook::Drawn(uint16_t index) const
    {
        return index < kMaxEntities && g_DrawnFrame[index] == g_Frame ? &g_Drawn[index] : nullptr;
    }

    NameStats NameHook::Stats() const { return g_Stats; }

    IDirect3DSurface8* NameHook::SceneTarget() const { return g_SceneTarget; }
    IDirect3DSurface8* NameHook::SceneDepth() const { return g_SceneDepth; }

    std::string NameHook::Start()
    {
        if (Running()) return "";
        ImageSection text{}, rdata{};
        std::string why;
        uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        if (!FindSection(base, kConstSection, rdata)) return kCodeNotRead;
        const uint32_t moduleBase  = Address(base);
        const NameRoutine routine = LocateNameRoutine(moduleBase, text, rdata);
        if (routine.problem != LocateProblem::None) return Describe(routine.problem);

        uint8_t* site = base + routine.hook;
        g_CallerReturns.clear();
        for (const uint32_t rva : routine.callerReturns)
            g_CallerReturns.push_back(moduleBase + rva);
        g_EntityCaller      = moduleBase + routine.entityCaller;
        g_HeadsUpNameResume = moduleBase + routine.resume;
        g_HeadsUpNameExit   = moduleBase + routine.exit;
        g_HeadsUpNameActor  = 0;
        g_HeadsUpEntityNameDraw = moduleBase + routine.entityDraw;

        std::vector<CodePatch> patches = {Instruction(site, sizeof(kNameHookBytes), kJumpOpcode,
            BranchOperand(Address(site), Address(&HeadsUpNameGate)))};
        uint8_t* call = base + routine.wrapperCall;
        patches.push_back(Retarget(call, Address(call), Address(&HeadsUpEntityNameGate)));
        if (const std::string failure = PutIn(patches); !failure.empty()) return failure;
        m_Patches = std::move(patches);
#ifdef HEADSUP_DEV
        m_ModuleBase = moduleBase;
#endif
        return "";
    }

    std::string NameHook::Stop()
    {
        LetGo(g_SceneTarget);
        LetGo(g_SceneDepth);
        if (!Running()) return "";
        const std::vector<CodePatch> patches = std::exchange(m_Patches, {});
        g_Owners.clear(); // the gate then resumes the routine for every name
        g_HideNames = false;
        return TakeOut(patches, "the game's name routine");
    }
}

namespace headsup
{
    std::string ArrowHook::Start()
    {
        if (Running()) return "";
        ImageSection text{};
        std::string why;
        uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        const ArrowCalls calls = LocateArrowCalls(text);
        if (calls.problem != LocateProblem::None) return Describe(calls.problem);
        const uint32_t moduleBase = Address(base), gate = Address(&HeadsUpArrowGate);
        uint8_t* target = base + calls.target;
        uint8_t* picked = base + calls.picked;
        std::array<CodePatch, 2> patches = {
            Retarget(target, Address(target), gate), Retarget(picked, Address(picked), gate)};
        g_HeadsUpArrowDraw = moduleBase + calls.draw;
        g_PickedReturn     = moduleBase + calls.picked + kBranchLength;
        const RangeColor range = LocateRangeColor(text);
        g_RangeColor           = range.problem == LocateProblem::None ? moduleBase + range.routine : 0;
        if (const std::string failure = PutIn(patches); !failure.empty()) return failure;
        m_Calls = patches;
        return "";
    }

    std::string ModelHook::Start()
    {
        if (Running()) return "";
        ImageSection text{};
        std::string why;
        uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        const ModelDraws draws = LocateModelDraws(text);
        if (draws.problem != LocateProblem::None) return Describe(draws.problem);
        std::vector<CodePatch> calls;
        for (const uint32_t rva : draws.calls)
            calls.push_back(Retarget(base + rva, Address(base + rva), Address(&HeadsUpModelGate)));
        g_HeadsUpModelDraw  = Address(base) + draws.draw;
        g_HeadsUpModelDepth = 0;
        if (const std::string failure = PutIn(calls); !failure.empty()) return failure;
        m_Calls = std::move(calls);
        return "";
    }

    std::string ModelHook::Stop()
    {
        if (!Running()) return "";
        const std::vector<CodePatch> calls = std::exchange(m_Calls, {});
        return TakeOut(calls, "the game's model draws");
    }

    void ModelHook::NewFrame() { g_HeadsUpModelDepth = 0; }

    uintptr_t ModelHook::Drawing() const
    {
        return g_HeadsUpModelDepth > 0 ? g_HeadsUpModelActors[g_HeadsUpModelDepth - 1] : 0;
    }

    std::string ArrowHook::Stop()
    {
        g_HideArrows = false; // also after a Start that left one of its calls behind
        if (!Running()) return "";
        const std::array<CodePatch, 2> calls = std::exchange(m_Calls, {});
        return TakeOut(calls, "the game's target arrows");
    }

    void ArrowHook::Hide(bool hide) { g_HideArrows = hide; }
    uint32_t ArrowHook::PickedColor() const { return g_PickedColor; }
    void ArrowHook::ForgetPicked() { g_PickedColor = 0; }

    uint32_t ArrowHook::CandidateColor(const void* window, uintptr_t yourActor, uintptr_t candidateActor) const
    {
        if (!Running() || g_RangeColor == 0 || window == nullptr || yourActor == 0 || candidateActor == 0) return 0;
        return reinterpret_cast<RangeColorFn>(g_RangeColor)(window, yourActor, candidateActor, kArrowInRange, kArrowOutOfRange,
            kArrowThird);
    }
}

namespace headsup
{
    void CombatTextHook::SetDevice(IDirect3DDevice8* device) { g_Device = device; }

    std::string CombatTextHook::Start()
    {
        if (Running()) return "";
        ImageSection text{};
        std::string why;
        uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        const CombatTextSite site = LocateCombatText(text);
        if (site.problem != LocateProblem::None) return Describe(site.problem);
        uint8_t* at            = base + site.call;
        CodePatch call         = Retarget(at, Address(at), Address(&HeadsUpCombatTextGate));
        g_HeadsUpCombatTextDraw = Address(base) + site.draw;
        if (const std::string failure = PutIn({&call, 1}); !failure.empty()) return failure;
        m_Call = call;
        // Without them every popup is still drawn, a miss as Miss. All are located before any goes in: a call located
        // after it is retargeted leads to HeadsUp's own gate.
        const PopupTieSites ties = LocatePopupTies(text);
        if (ties.problem != LocateProblem::None)
        {
            m_TieProblem = Describe(ties.problem);
            return "";
        }
        const PopupEffectSites effects = LocatePopupEffects(text);
        const PopupEarlySites early    = LocatePopupEarly(text, ties.decision);
        std::array<CodePatch, 3> patches = {
            Retarget(base + ties.decisionCall, Address(base + ties.decisionCall), Address(&PopupDecision)),
            Retarget(base + ties.colorCall, Address(base + ties.colorCall), Address(&HeadsUpPopupStartGate)),
            Retarget(base + ties.particleCall, Address(base + ties.particleCall), Address(&PopupParticleBuild))};
        g_PopupDecision      = Address(base) + ties.decision;
        g_HeadsUpPopupColor  = Address(base) + ties.color;
        g_PopupParticleBuild = Address(base) + ties.particleBuild;
        m_TieProblem         = PutIn(patches);
        if (!m_TieProblem.empty()) return "";
        m_Ties = patches;
        if (effects.problem == LocateProblem::None)
        {
            g_PopupEffects     = effects.handles;
            g_PopupEffectStart = Address(base) + effects.start;
            g_PopupColorClass  = Address(base) + ties.colorClass;
        }
        // Without them every popup waits for its hit, as the game's do.
        if (early.problem != LocateProblem::None)
        {
            m_EarlyProblem = Describe(early.problem);
            return "";
        }
        std::array<CodePatch, 3> calls = {
            Retarget(base + early.parseCall, Address(base + early.parseCall), Address(&PopupParse)),
            Retarget(base + early.lineCall, Address(base + early.lineCall), Address(&PopupDecision)),
            Retarget(base + early.showNextCall, Address(base + early.showNextCall), Address(&PopupShowNext))};
        g_PopupParse   = Address(base) + early.parse;
        g_PopupShow    = Address(base) + early.show;
        m_EarlyProblem = PutIn(calls);
        if (m_EarlyProblem.empty()) m_Early = calls;
        return "";
    }

    std::string CombatTextHook::Stop()
    {
        g_TakeCombatText = false; // a gate left in memory passes every popup on
        g_CombatPopups.End();
        LetGo(g_CombatTarget);
        LetGo(g_CombatDepth);
        if (!Running()) return "";
        const std::array<CodePatch, 3> early = std::exchange(m_Early, {});
        const std::string earlyBack = early[0].at != nullptr ? TakeOut(early, "the game's early combat popups") : "";
        const std::array<CodePatch, 3> ties = std::exchange(m_Ties, {});
        const std::string tiesBack  = ties[0].at != nullptr ? TakeOut(ties, "the game's combat popup starts") : "";
        const CodePatch call        = std::exchange(m_Call, {});
        const std::string drawBack  = TakeOut({&call, 1}, "the game's combat popups");
        return !drawBack.empty() ? drawBack : !tiesBack.empty() ? tiesBack : earlyBack;
    }

    void CombatTextHook::Take(bool take) { g_TakeCombatText = take && Running(); }

    void CombatTextHook::NewFrame(double now, bool keepImage)
    {
        g_PopupTies.SetNow(now);
        g_SentActions.Clear();
        g_CombatPopups.NewFrame();
        if (!keepImage) ForgetImage();
    }

    void CombatTextHook::ForgetImage()
    {
        LetGo(g_CombatTarget);
        LetGo(g_CombatDepth);
        g_CombatTargetWidth  = 0;
        g_CombatTargetHeight = 0;
    }

    void CombatTextHook::UseImage(IDirect3DSurface8* target, IDirect3DSurface8* depth)
    {
        if (g_CombatTarget != nullptr || target == nullptr) return;
        target->AddRef();
        if (depth != nullptr) depth->AddRef();
        HoldCombatTarget(target, depth);
    }

    void CombatTextHook::SetYou(uint32_t you, uint32_t pet, std::span<const uint32_t> party) { g_PopupTies.SetYou(you, pet, party); }
    void CombatTextHook::SetFilter(const PopupFilter& filter) { g_PopupTies.SetFilter(filter); }
    void CombatTextHook::SetRightAway(bool on)
    {
        g_EarlyPopups.SetOn(on);
        g_PopupTies.SetSpread(on);
    }
    void CombatTextHook::SetLife(double seconds) { g_PopupTies.SetLife(seconds); }
    void CombatTextHook::SetPlacements(const PopupPlacements& placements) { g_PopupTies.SetPlacements(placements); }
    void CombatTextHook::Sent(const SentAction& action) { g_SentActions.Put(action); }

    void CombatTextHook::SetStatuses(bool pop, std::span<const uint32_t> party)
    {
        g_EarlyPopups.SetRestore(pop);
        g_PopupTies.SetStatuses(pop);
        g_PopupTies.SetParty(party);
    }
    bool CombatTextHook::CanStartPopups() const { return Running() && m_Ties[0].at != nullptr && g_PopupEffectStart != 0; }

    std::string CombatTextHook::StartPopup(const PopupEvent& event, uint32_t value, uint32_t colorActor, uint32_t colorTarget,
        uintptr_t over)
    {
        if (!CanStartPopups()) return "the game's combat popup starts were not found";
        if (event.kind == 0 || event.kind > kPopupEffectCount) return "the game has no popup of that kind";
        if (!g_PopupTies.Shows(event)) return "the Combat Text page's Visibility, Placement or Show settings hide it";
        const auto* handle    = reinterpret_cast<const uint8_t*>(g_PopupEffects[event.kind - 1]);
        const uint8_t* holder = Readable(handle, sizeof(void*)) ? ReadAt<const uint8_t*>(handle, 0) : nullptr;
        if (holder == nullptr || !Readable(holder, sizeof(void*))) return "the game's popup effect is not loaded";
        using StartFn = uint8_t*(__attribute__((thiscall))*)(void* effect, uintptr_t actor, uintptr_t target, uint32_t, uint32_t);
        using ColorClassFn = uint32_t(__cdecl*)(uint32_t actor, uint32_t target, uint32_t message);
        using ColorFn      = uint32_t(__cdecl*)(uint32_t colorClass);
        uint8_t* task = reinterpret_cast<StartFn>(g_PopupEffectStart)(ReadAt<void*>(holder, 0), over, over, 0, 0);
        if (task == nullptr) return "the game started no effect";
        const uint32_t colorClass = reinterpret_cast<ColorClassFn>(g_PopupColorClass)(colorActor, colorTarget, event.message);
        const uint32_t color      = reinterpret_cast<ColorFn>(g_HeadsUpPopupColor)(colorClass) & ~kAlphaMask;
        std::memcpy(task + kPopupTaskValue, &value, sizeof(value));
        std::memcpy(task + kPopupTaskColor, &color, sizeof(color));
        g_PopupTies.Decided(event);
        g_PopupTies.Started(Address(task));
#ifdef HEADSUP_DEV
        LogPopupStart(Address(task));
#endif
        return "";
    }
    bool CombatTextHook::Open() { return g_CombatPopups.Open(); }
    void CombatTextHook::Add(const void* vertices, size_t count, size_t stride) { g_CombatPopups.Add(vertices, count, stride); }
    const std::vector<CombatPopup>& CombatTextHook::Popups() const { return g_CombatPopups.Popups(); }
    IDirect3DSurface8* CombatTextHook::Target() const { return g_CombatTarget; }
    IDirect3DSurface8* CombatTextHook::Depth() const { return g_CombatDepth; }
    uint32_t CombatTextHook::TargetWidth() const { return g_CombatTargetWidth; }
    uint32_t CombatTextHook::TargetHeight() const { return g_CombatTargetHeight; }
}

namespace headsup
{
    namespace
    {
        __attribute__((thiscall)) void ScanLabelRect(uintptr_t mcd, int16_t* place);
        __attribute__((thiscall)) void StripCountRect(uintptr_t mcd, int16_t* place);
    }

    std::string WindowHook::Start()
    {
        if (Running()) return "";
        ImageSection text{};
        std::string why;
        uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        const WindowDraw found = LocateWindowDraw(text);
        if (found.problem != LocateProblem::None) return Describe(found.problem);
        g_WindowList = found.list;
        // Without the strip's text objects its title stays where the game draws it when its window moves.
        ImageSection data{};
        const StripSites strip = FindSection(base, kDataSection, data) ? LocateStripText(text, data) : StripSites{};
        g_TitleText            = strip.problem == LocateProblem::None ? strip.titleText : 0;
        uint8_t* site       = base + found.call;
        CodePatch call      = Retarget(site, Address(site), Address(&HeadsUpWindowGate));
        g_HeadsUpWindowDraw = Address(base) + found.draw;
        if (const std::string failure = PutIn({&call, 1}); !failure.empty()) return failure;
        m_Call = call;
        if (const std::optional<uint32_t> at = LocateCompassShown(text)) g_CompassShown = base + *at;
        else m_CompassProblem = "the game's compass routine was not found";
        // Without the move the windows stay where the game puts them; hiding works either way.
        const WindowMoveSite move = LocateWindowMove(text);
        g_WindowMoveTo            = move.problem == LocateProblem::None ? Address(base) + move.moveTo : 0;
        g_WindowGetRect           = move.getRect != 0 ? Address(base) + move.getRect : 0;
        g_WindowEntryRect         = move.entryRect != 0 ? Address(base) + move.entryRect : 0;
        // Without it Wide Scan's grid label stays under the strip's title where the game put it.
        if (const TitleRectSite label = LocateScanLabel(text, move.getRect); label.problem == LocateProblem::None)
        {
            uint8_t* at         = base + label.call;
            CodePatch labelCall = Retarget(at, Address(at), Address(&ScanLabelRect));
            if (PutIn({&labelCall, 1}).empty()) m_LabelCall = labelCall;
        }
        // Without it an item list's count stays at the hidden strip's corner, under the panel.
        if (const TitleRectSite count = LocateStripCount(text, move.getRect); count.problem == LocateProblem::None)
        {
            uint8_t* at         = base + count.call;
            CodePatch countCall = Retarget(at, Address(at), Address(&StripCountRect));
            if (PutIn({&countCall, 1}).empty()) m_CountCall = countCall;
        }
        m_MoveProblem             = move.problem != LocateProblem::None ? Describe(move.problem)
                                    : g_WindowList == 0 ? "the game's list of open windows was not found" : "";
        if (g_WindowList == 0) g_WindowMoveTo = 0;
        // Without these a window the game moves is placed at its next draw, after its owner has read its place.
        if (g_WindowMoveTo != 0)
        {
            uint8_t* start      = base + move.moveTo;
            CodePatch gate      = Instruction(start, kMoveGateBytes, kJumpOpcode,
                     BranchOperand(Address(start), Address(&HeadsUpMoveGate)));
            g_HeadsUpMoveResume = Address(start) + kMoveGateBytes;
            if (PutIn({&gate, 1}).empty()) m_MoveStart = gate;
            if (const WindowBuildSite build = LocateWindowBuild(text); build.problem == LocateProblem::None)
            {
                uint8_t* at          = base + build.call;
                CodePatch buildCall  = Retarget(at, Address(at), Address(&HeadsUpBuildGate));
                g_HeadsUpWindowBuild = Address(base) + build.build;
                if (PutIn({&buildCall, 1}).empty()) m_BuildCall = buildCall;
            }
        }
        return "";
    }

    namespace
    {
        void PutWindowBack(const WindowPlacements::Placed& placed);
        size_t PlanFrame(bool present, const OpenWindow* building = nullptr);
        void PlaceListed(size_t count);
    }

    std::string WindowHook::Stop()
    {
        if (!Running()) return "";
        // Windows open now go back where the game put them; those closed since open there anyway.
        if (g_WindowMoveTo != 0)
            for (const WindowPlacements::Placed& placed : g_Placements.MovedSince(g_WindowFrame > 0 ? g_WindowFrame - 1 : 0))
                PutWindowBack(placed);
        g_Placements         = {};
        g_TitlePlace         = {};
        const CodePatch call = std::exchange(m_Call, {});
        g_HiddenWindows      = {};
        g_SilentDraw         = false;
        g_Placing.reset();
        g_PlannedFrame = 0;
        g_PlannedKeys.Clear();
        g_WindowsBand  = 0;
        PutCompassBack();
        g_CompassShown = nullptr;
        const auto takeOut = [](CodePatch& member, const char* what) {
            const CodePatch patch = std::exchange(member, {});
            return patch.at == nullptr ? std::string() : TakeOut({&patch, 1}, what);
        };
        const std::string countBack = takeOut(m_CountCall, "the item lists' count");
        const std::string labelBack = takeOut(m_LabelCall, "Wide Scan's grid label");
        const std::string buildBack = takeOut(m_BuildCall, "the game's window build");
        const std::string moveBack  = takeOut(m_MoveStart, "the game's window move");
        const std::string drawBack  = TakeOut({&call, 1}, "the game's window draw");
        for (const std::string* back : {&drawBack, &labelBack, &countBack, &buildBack})
            if (!back->empty()) return *back;
        return moveBack;
    }

    void WindowHook::Hide(HiddenWindows hidden) { g_HiddenWindows = hidden; }

    void WindowHook::HideWindows(const std::vector<std::string>& names, const std::vector<std::string>& extras)
    {
        g_ExtraKeys.Clear();
        for (const std::string& name : extras)
            if (const std::optional<WindowKey> key = KeyFromShortName(name)) g_ExtraKeys.Add(*key);
        g_HiddenKeys.Clear();
        bool compass = false;
        for (const std::string& name : names)
            if (const std::optional<WindowKey> key = KeyFromShortName(name))
            {
                g_HiddenKeys.Add(*key);
                compass = compass || CompassWindow(*key);
            }
        if (!compass) PutCompassBack();
        else if (m_Compass.at == nullptr && g_CompassShown != nullptr)
        {
            CodePatch answer{.at = g_CompassShown, .bytes = 1};
            answer.ours[0] = kCompassHidden;
            if (PutIn({&answer, 1}).empty()) m_Compass = answer;
        }
    }

    // Restore, not TakeOut: nothing jumps into HeadsUp from this byte, so another tool's byte over it is left alone.
    void WindowHook::PutCompassBack()
    {
        const CodePatch patch = std::exchange(m_Compass, {});
        if (patch.at != nullptr) Restore({&patch, 1}, WriteCode);
    }

    bool WindowHook::Silent() { return g_SilentDraw; }

    void WindowHook::HideFishBar(bool hide) { g_FishBarHidden = hide; }

    std::optional<WindowRect> WindowHook::KeptWindow() { return g_KeepInside ? std::optional<WindowRect>{g_KeptWindow} : std::nullopt; }

    std::span<const WindowRect> WindowHook::HiddenRects() { return {g_ShownHiddenRects.data(), g_ShownHiddenRectCount}; }

    void WindowHook::NewFrame()
    {
        g_ShownHiddenRects     = g_HiddenRects;
        g_ShownHiddenRectCount = std::exchange(g_HiddenRectCount, 0);
        g_Placements.SetFrame(++g_WindowFrame);
        if (!g_Placing || g_WindowMoveTo == 0) return;
        const size_t count = PlanFrame(true);
        g_PlannedKeys.Clear();
        for (size_t i = 0; i < count; ++i)
            if (!g_OpenWindows[i].hidden) g_PlannedKeys.Add(g_OpenWindows[i].key);
        PlaceListed(count);
    }

    void WindowHook::Place(std::optional<WindowPlacing> placing) { g_Placing = placing; }

    void WindowHook::Shift(const std::vector<ViewShift>& shifts)
    {
        const std::span<const WindowView> views = WindowViews();
        g_ViewShifts.assign(views.size(), std::nullopt);
        for (const ViewShift& s : shifts)
            for (size_t v = 0; v < views.size(); ++v)
                if (views[v].id == s.id) g_ViewShifts[v] = s.dy;
    }

    int WindowHook::WindowsBand() const { return g_WindowsBand; }

    void WindowHook::Pin(const std::vector<WindowPlace>& places)
    {
        g_PinCount = 0;
        for (const WindowPlace& p : places)
            if (const std::optional<WindowKey> key = KeyFromShortName(p.name); key && g_PinCount < g_Pins.size())
                g_Pins[g_PinCount++] = KeyPlace{*key, p.x, p.y, p.anchor};
    }

    std::vector<WindowStand> WindowHook::Places() const
    {
        std::vector<WindowStand> places;
        for (size_t i = 0; i < g_LastPlaceCount; ++i)
        {
            const KeyPlace& last = g_LastPlaces[i];
            places.push_back(WindowStand{ShortName(last.key), last.x, last.y, last.width, last.height});
        }
        return places;
    }

    std::vector<std::string> WindowHook::SeenWindows() const
    {
        std::vector<std::string> seen;
        for (size_t i = 0; i < g_SeenWindows.Size(); ++i)
            seen.push_back(ShortName(g_SeenWindows[i]));
        return seen;
    }

    size_t WindowHook::SeenCount() const { return g_SeenWindows.Size(); }

    std::vector<std::string> WindowHook::TakeOpen()
    {
        std::vector<std::string> open;
        for (size_t i = 0; i < g_DrawnWindows.Size(); ++i)
            open.push_back(ShortName(g_DrawnWindows[i]));
        g_DrawnWindows.Clear();
        std::ranges::sort(open);
        return open;
    }
}

namespace headsup
{
    namespace
    {
        // A global locate found in the game's code into global, once it is bytes inside the game's image: "" when
        // found, else why not (outside when it is not in the image).
        std::string FindGlobal(GlobalSite (*locate)(const ImageSection&), size_t bytes, const char* outside,
            uint32_t& global)
        {
            ImageSection text{};
            std::string why;
            const uint8_t* base = GameCode(text, why);
            if (base == nullptr) return why;
            const GlobalSite found = locate(text);
            if (found.problem != LocateProblem::None) return Describe(found.problem);
            // The image stays mapped while the game runs, so Read reads a global checked here without checking it
            // again.
            if (!InImage(base, Pointer(found.global), bytes)) return outside;
            global = found.global;
            return "";
        }
    }

    std::string NetStatsReader::Find()
    {
        return FindGlobal(LocateNetStats, sizeof(uint32_t), "their pointer is not in the game's image", m_Global);
    }

    std::string PlayOnlineReader::Find()
    {
        return FindGlobal(LocatePlayOnline, sizeof(uint32_t), "their pointer is not in the game's image", m_Global);
    }

    std::string WeatherReader::Find()
    {
        return FindGlobal(LocateWeather, sizeof(uint16_t), "the weather is not in the game's image", m_Global);
    }

    std::string FishReader::Find()
    {
        return FindGlobal(LocateFish, sizeof(uint32_t), "its pointer is not in the game's image", m_Global);
    }

    std::optional<FishStamina> FishReader::Read() const
    {
        if (m_Global == 0) return std::nullopt;
        const uint32_t fish = ReadAt<uint32_t>(Pointer(m_Global), 0);
        if (fish == 0 || !Readable(Pointer(fish), kFishDrawnStamina + sizeof(int32_t))) return std::nullopt;
        return FishStamina{ReadAt<int32_t>(Pointer(fish), kFishFullStamina), ReadAt<int32_t>(Pointer(fish), kFishStamina),
            ReadAt<int32_t>(Pointer(fish), kFishDrawnStamina)};
    }

    std::string SearchAddressReader::Find()
    {
        ImageSection text{};
        std::string why;
        const uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        const SearchAddressSite found = LocateSearchAddress(text);
        if (found.problem != LocateProblem::None) return Describe(found.problem);
        if (!InImage(base, Pointer(found.address), sizeof(uint32_t)) || !InImage(base, Pointer(found.port), sizeof(uint16_t)))
            return "the search server's address is not in the game's image";
        m_Address = found.address;
        m_Port    = found.port;
        return "";
    }

    std::optional<std::pair<uint32_t, uint16_t>> SearchAddressReader::Read() const
    {
        if (m_Address == 0) return std::nullopt;
        const auto address = ReadAt<uint32_t>(Pointer(m_Address), 0);
        const auto port    = ReadAt<uint16_t>(Pointer(m_Port), 0);
        if (address == 0 || port == 0) return std::nullopt;
        return std::pair{address, port};
    }

    std::string WindowTypeReader::Find()
    {
        ImageSection text{};
        std::string why;
        uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        const ConfigGetSite found = LocateConfigGet(text);
        if (found.problem != LocateProblem::None) return Describe(found.problem);
        m_Get = reinterpret_cast<int32_t(__cdecl*)(int32_t)>(base + found.entry);
        return "";
    }

    bool WindowTypeReader::DamagePopupsShown() const { return m_Get == nullptr || m_Get(kDamageDisplayConfig) != kDamageInLogOnly; }

    std::optional<int> WindowTypeReader::Read() const
    {
        if (m_Get == nullptr) return std::nullopt;
        const int32_t type = m_Get(kWindowTypeConfig);
        if (type < 0 || type >= kWindowTypes) return std::nullopt;
        return type;
    }

    std::string MapSquareReader::Find()
    {
        ImageSection text{};
        std::string why;
        uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        const PosTextSite found = LocatePosText(text);
        if (found.problem != LocateProblem::None) return Describe(found.problem);
        if (!InImage(base, Pointer(found.zoneMap), sizeof(uint32_t))) return "the zone's map is not in the game's image";
        m_PosText = reinterpret_cast<const char*(__cdecl*)(uint8_t)>(base + found.entry);
        m_ZoneMap = found.zoneMap;
        return "";
    }

    std::string MapSquareReader::Read() const
    {
        // The routine casts a ray at [zoneMap] without checking it: 0 between zones would crash the game.
        if (m_PosText == nullptr || ReadAt<uint32_t>(Pointer(m_ZoneMap), 0) == 0) return "";
        const char* text = m_PosText(0);
        return text != nullptr ? text : "";
    }

    const uint8_t* FriendListReader::Slots()
    {
        // Each search reads the whole of the game's data: after this many the client is taken to have no such list.
        constexpr int kSearches = 20;
        if (m_First == nullptr && m_Searches < kSearches)
        {
            ++m_Searches;
            const auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleA(kGameModule));
            ImageSection data{};
            if (base != nullptr && FindSection(base, kDataSection, data))
                if (const std::optional<uint32_t> first = LocateFriendList(data)) m_First = data.bytes + *first;
        }
        return m_First;
    }

    std::optional<Weather> WeatherReader::Read() const
    {
        if (m_Global == 0) return std::nullopt;
        return WeatherFromId(ReadAt<uint16_t>(Pointer(m_Global), 0));
    }

    std::optional<PlayOnlineCounts> PlayOnlineReader::Read() const
    {
        if (m_Global == 0) return std::nullopt;
        const uint32_t counts = ReadAt<uint32_t>(Pointer(m_Global), 0);
        if (counts == 0 || !Readable(Pointer(counts), kPlayOnlineMail + sizeof(uint16_t))) return std::nullopt;
        return PlayOnlineFrom(ReadAt<uint16_t>(Pointer(counts), kPlayOnlineMessages), ReadAt<uint16_t>(Pointer(counts), kPlayOnlineMail));
    }

    std::optional<NetCounters> NetStatsReader::Read() const
    {
        if (m_Global == 0) return std::nullopt;
        const uint32_t net = ReadAt<uint32_t>(Pointer(m_Global), 0);
        if (net == 0) return std::nullopt;
        // The client keeps them in NetCounters' order: received, sent, the meter.
        const uint8_t* counters = Pointer(net + kNetCounters);
        if (!Readable(counters, sizeof(NetCounters))) return std::nullopt;
        NetCounters raw;
        std::memcpy(&raw, counters, sizeof(raw));
        return CountersFrom(raw.received, raw.sent, raw.health);
    }
}

namespace headsup
{
    std::string StripTextReader::Find()
    {
        ImageSection text{}, data{};
        std::string why;
        const uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        if (!FindSection(base, kDataSection, data)) return kCodeNotRead;
        const StripSites found = LocateStripText(text, data);
        if (found.problem != LocateProblem::None) return Describe(found.problem);
        // The image stays mapped while the game runs, so the slots checked here are read without checking them again.
        if (!InImage(base, Pointer(found.helpSlot), sizeof(uint32_t)) ||
            !InImage(base, Pointer(found.titleSlot), sizeof(uint32_t)))
            return "their slots are not in the game's image";
        m_Sites = found;
        return "";
    }

    namespace
    {
        bool ProcessReadable(uint32_t at, size_t bytes) { return Readable(Pointer(at), bytes); }
        void ProcessCopy(uint32_t at, void* into, size_t bytes) { std::memcpy(into, Pointer(at), bytes); }
        // Functions, not lambdas: a FunctionRef keeps the address of what it was made from.
        const ProcessMemory kProcessMemory{ProcessReadable, ProcessCopy};
    }

#ifdef HEADSUP_DEV
    StripRead StripTextReader::Read(StripWindow window) const
    {
        const uint32_t slot   = window == StripWindow::Help ? m_Sites.helpSlot : m_Sites.titleSlot;
        const uint32_t textAt = window == StripWindow::Help ? m_Sites.helpText : m_Sites.titleText;
        if (slot == 0) return StripRead{0, 0, {}, "not found"};
        StripWindowReader reader;
        StripObject object;
        if (const char* why = reader.Read(slot, textAt, window, kProcessMemory, object); why != nullptr)
            return StripRead{reader.Owner(), 0, {}, why};
        return StripRead{reader.Owner(), reader.Owner() + textAt, {object.begin(), object.end()}, ""};
    }
#endif

    bool StripTextReader::Read(StripWindow window, StripObject& into)
    {
        const uint32_t slot   = window == StripWindow::Help ? m_Sites.helpSlot : m_Sites.titleSlot;
        const uint32_t textAt = window == StripWindow::Help ? m_Sites.helpText : m_Sites.titleText;
        return slot != 0 &&
               m_Readers[static_cast<int>(window)].Read(slot, textAt, window, kProcessMemory, into) == nullptr;
    }
}

namespace headsup
{
    std::string PointerFix::Start()
    {
        if (Running()) return "";
        ImageSection text{};
        std::string why;
        uint8_t* base = GameCode(text, why);
        if (base == nullptr) return why;
        const PointerMapping mapping = LocatePointerMapping(text);
        if (mapping.problem != LocateProblem::None) return Describe(mapping.problem);
        const PointerShow show = LocatePointerShow(text);
        if (show.problem != LocateProblem::None) return Describe(show.problem);
        // The image stays mapped while the game runs, so a mouse move reads the controller's global unchecked.
        if (!InImage(base, Pointer(show.controllerGlobal), sizeof(uintptr_t)))
            return "the mouse controller's pointer is not in the game's image";
        const KeyHide keyHide = LocateKeyHide(text);
        if (keyHide.problem != LocateProblem::None) return Describe(keyHide.problem);
        std::vector<CodePatch> patches;
        for (const WindowGuess& guess : mapping.guesses)
        {
            uint8_t* call = base + guess.windowRectCall;
            patches.push_back(
                Instruction(call, kGuessBytes, kCallOpcode, BranchOperand(Address(call), Address(&HeadsUpWindowRect))));
            patches.push_back(
                Instruction(base + guess.metricsLoad, kGuessBytes, guess.movImmediate, Address(&HeadsUpSystemMetric)));
        }
        uint8_t* keyCall = base + keyHide.offCall;
        patches.push_back(Instruction(keyCall, kBranchLength, kCallOpcode,
            BranchOperand(Address(keyCall), Address(&MouseOffUnlessKept))));
        // Ashita's ImGui is optional: without it (Signet, another Ashita) the game's part still goes in.
        m_ImGuiProblem.clear();
        ImageSection ashitaText{};
        std::string noAshita;
        if (uint8_t* ashita = ModuleCode(kAshitaModule, ashitaText, noAshita); ashita != nullptr)
        {
            const ImGuiMouseCalls imgui = LocateImGuiMouseCalls(ashitaText);
            if (imgui.problem != LocateProblem::None) m_ImGuiProblem = Describe(imgui.problem);
            else
            {
                g_HeadsUpAddMousePos = reinterpret_cast<uintptr_t>(ashita) + imgui.addMousePos;
                g_HeadsUpImGuiHover  = reinterpret_cast<uintptr_t>(ashita) + imgui.hoverUpdate;
                for (const uint32_t at : imgui.calls)
                {
                    uint8_t* call = ashita + at;
                    patches.push_back(Instruction(
                        call, kBranchLength, kCallOpcode, BranchOperand(Address(call), Address(&HeadsUpImGuiMouseGate))));
                }
                uint8_t* hover = ashita + imgui.hoverCall;
                patches.push_back(
                    Instruction(hover, kBranchLength, kCallOpcode, BranchOperand(Address(hover), Address(&HeadsUpImGuiHoverGate))));
            }
        }
        if (const std::string failure = PutIn(patches); !failure.empty()) return failure;
        m_Patches          = std::move(patches);
        g_ControllerGlobal = show.controllerGlobal;
        g_ShowPointer      = reinterpret_cast<uintptr_t>(base) + show.show;
        g_MouseUse         = reinterpret_cast<uintptr_t>(base) + keyHide.mouseUse;
        return "";
    }

    std::string PointerFix::Stop()
    {
        g_FixPointer = false;
        g_HeadsUpImGuiScale[0] = g_HeadsUpImGuiScale[1] = 1.0f;
        g_KeepKeys.clear();
        const std::string failure = TakeOut(m_Patches, "the game's reading of the mouse");
        m_Patches.clear();
        g_ControllerGlobal = g_ShowPointer = 0;
        return failure;
    }

    void PointerFix::Enable(bool on)
    {
        g_FixPointer = on;
        if (!on) g_HeadsUpImGuiScale[0] = g_HeadsUpImGuiScale[1] = 1.0f;
    }

    void PointerFix::ImGuiSize(float width, float height, int clientWidth, int clientHeight)
    {
        if (!g_FixPointer || width <= 0.0f || height <= 0.0f || clientWidth <= 0 || clientHeight <= 0) return;
        g_HeadsUpImGuiScale[0] = width / static_cast<float>(clientWidth);
        g_HeadsUpImGuiScale[1] = height / static_cast<float>(clientHeight);
    }

    void PointerFix::KeepPointerFor(const std::vector<uint8_t>& keys)
    {
        if (keys != g_KeepKeys) g_KeepKeys = keys;
    }

    void PointerFix::RevealUnderWindow()
    {
        if (!g_FixPointer || g_ControllerGlobal == 0 || g_ShowPointer == 0) return;
        const uintptr_t controller = *reinterpret_cast<const uintptr_t*>(g_ControllerGlobal);
        if (controller == 0 || *reinterpret_cast<const uint8_t*>(controller + kPointerShownOffset) != 0) return;
        reinterpret_cast<ShowPointerFn>(g_ShowPointer)(controller, 1);
    }
}

// In place of the game's GetWindowRect where it guesses its client area: the client area itself, in screen pixels.
extern "C" BOOL __stdcall HeadsUpWindowRect(HWND window, RECT* rect)
{
    RECT client{};
    if (!headsup::g_FixPointer || !GetClientRect(window, &client)) return GetWindowRect(window, rect);
    POINT corners[2] = {{client.left, client.top}, {client.right, client.bottom}};
    MapWindowPoints(window, nullptr, corners, 2);
    *rect = RECT{corners[0].x, corners[0].y, corners[1].x, corners[1].y};
    return TRUE;
}

// And in place of its GetSystemMetrics there, asked only for the borders and caption it then subtracts: none.
extern "C" int __stdcall HeadsUpSystemMetric(int index) { return headsup::g_FixPointer ? 0 : GetSystemMetrics(index); }

// On the game's stack, inside the target window's draw: nothing here may allocate, throw or call Ashita.
extern "C" uint32_t HeadsUpOnArrow(const uint32_t* arguments, uint32_t returnAddress)
{
    using namespace headsup;
    if (returnAddress == g_PickedReturn) g_PickedColor = arguments[kArrowColorArgument];
    return g_HideArrows ? 1 : 0;
}

namespace headsup
{
    namespace
    {
        const WindowKey g_EquipKey = *KeyFromShortName("equip");
        const WindowKey g_PartyKey = *KeyFromShortName("partywin");

        // The equipment window's figures, which its owner placed once, follow it from at to to.
        void MoveEquipNumbers(uint32_t owner, WindowSpot at, int width, int height, WindowSpot to)
        {
            if (owner == 0) return;
            for (const NumberRun& run : kEquipNumbers)
                for (uint32_t i = 0; i < run.count; ++i)
                {
                    auto* number = reinterpret_cast<int16_t*>(owner + run.at + i * kNumberStride);
                    const WindowSpot moved = MovedNumber(
                        WindowSpot{number[kNumberX / 2], number[kNumberY / 2]}, at, width, height, to);
                    number[kNumberX / 2] = static_cast<int16_t>(moved.left);
                    number[kNumberY / 2] = static_cast<int16_t>(moved.top);
                }
        }

        // An owner's class's layout code, kLayoutScanBytes of it, and where it starts; none when it cannot be read.
        std::optional<std::pair<std::span<const uint8_t>, uint32_t>> OwnerLayout(uint32_t owner)
        {
            const auto* object = reinterpret_cast<const uint8_t*>(owner);
            if (owner == 0 || !Readable(object, sizeof(uint32_t))) return std::nullopt;
            const auto* slot = reinterpret_cast<const uint8_t*>(ReadAt<uint32_t>(object, 0) + kOwnerLayoutSlot * sizeof(uint32_t));
            if (!Readable(slot, sizeof(uint32_t))) return std::nullopt;
            const uint32_t layout = ReadAt<uint32_t>(slot, 0);
            const auto* code      = reinterpret_cast<const uint8_t*>(layout);
            if (layout == 0 || !Readable(code, kLayoutScanBytes)) return std::nullopt;
            return std::pair{std::span<const uint8_t>(code, kLayoutScanBytes), layout};
        }

        // Where an owner keeps its copy of its window's place, read off its class's layout: none for a class that keeps
        // none, or when the code cannot be read.
        std::optional<uint32_t> PlaceCopyAt(uint32_t owner)
        {
            const auto layout = g_WindowGetRect != 0 ? OwnerLayout(owner) : std::nullopt;
            return layout ? PlaceCopyOffset(layout->first, layout->second, g_WindowGetRect) : std::nullopt;
        }

        // Where an owner keeps an entry's top left corner, read off its class's layout as PlaceCopyAt reads the
        // window's place: none for a class that keeps none.
        // A class built on another (the Linkshell menu on the Linkshell item) keeps it in its base's layout.
        std::optional<uint32_t> EntryPlaceAt(uint32_t owner)
        {
            const auto layout = g_WindowEntryRect != 0 ? OwnerLayout(owner) : std::nullopt;
            if (!layout) return std::nullopt;
            if (const std::optional<uint32_t> kept = EntryPlaceOffset(layout->first, layout->second, g_WindowEntryRect)) return kept;
            const std::optional<uintptr_t> base = BaseLayout(layout->first, layout->second);
            const auto* code = base ? reinterpret_cast<const uint8_t*>(*base) : nullptr;
            if (code == nullptr || !Readable(code, kLayoutScanBytes)) return std::nullopt;
            return EntryPlaceOffset(std::span<const uint8_t>(code, kLayoutScanBytes), *base, g_WindowEntryRect);
        }

        // The game's own move. An owner that keeps a copy of its window's place draws from it, and the move leaves it
        // where the window was: the copy is moved with it. Nothing else of the owner is touched.
        void MoveTo(uint32_t mcd, WindowSpot to)
        {
            WindowRect window{};
            std::memcpy(window.data(), reinterpret_cast<const void*>(mcd + kMcdRect), kWindowRectBytes);
            const uint32_t owner            = ReadAt<uint32_t>(reinterpret_cast<const uint8_t*>(mcd + kMcdOwner), 0);
            const std::optional<uint32_t> at = PlaceCopyAt(owner);
            // A class whose layout does not say may still keep the window's rectangle where most do.
            const PlaceMatch match          = at ? PlaceMatch::Edges : PlaceMatch::Exact;
            auto* copy                      = owner != 0 ? reinterpret_cast<uint8_t*>(owner + at.value_or(kUsualPlaceCopy)) : nullptr;
            const bool readable             = copy != nullptr && Readable(copy, kWindowRectBytes);
            WindowRect kept{};
            if (readable) std::memcpy(kept.data(), copy, kWindowRectBytes);
            const size_t buttons = ButtonSpots(mcd, kProcessMemory, g_Buttons);
            for (const ButtonSpot& button : std::span(g_Buttons).first(buttons))
                if (const auto place = PlaceKept(button, window[0], window[1]);
                    place && Readable(Pointer(button.node + kNodePlace), sizeof(*place)))
                    std::memcpy(reinterpret_cast<void*>(button.node + kNodePlace), place->data(), sizeof(*place));
            g_OwnMove = true;
            reinterpret_cast<WindowMoveToFn>(g_WindowMoveTo)(mcd, to.left, to.top);
            g_OwnMove = false;
            // An entry's corner the owner draws a picture at stays where it was: it moves too, while inside the window.
            if (const std::optional<uint32_t> entry = EntryPlaceAt(owner))
                if (auto* corner = reinterpret_cast<int16_t*>(owner + *entry);
                    Readable(reinterpret_cast<const uint8_t*>(corner), 2 * sizeof(int16_t)))
                    if (const std::optional<WindowSpot> moved = MovedEntryPlace(WindowSpot{corner[0], corner[1]}, window,
                            to.left - window[0], to.top - window[1]))
                    {
                        corner[0] = static_cast<int16_t>(moved->left);
                        corner[1] = static_cast<int16_t>(moved->top);
                    }
            if (!readable) return;
            if (const std::optional<WindowRect> moved = MovedPlaceCopy(kept, window, to.left - window[0], to.top - window[1], match))
                std::memcpy(copy, moved->data(), kWindowRectBytes);
        }

        // In place of the call through which Wide Scan's grid label asks for the strip title's rectangle, inside the
        // game's draw: the label sat over the list where the game put both, and goes where the list went.
        __attribute__((thiscall)) void ScanLabelRect(uintptr_t mcd, int16_t* place)
        {
            reinterpret_cast<WindowGetRectFn>(g_WindowGetRect)(mcd, place);
            if (!g_Placing || g_WindowMoveTo == 0) return;
            const uint32_t descriptor = ReadAt<uint32_t>(reinterpret_cast<const uint8_t*>(mcd + kWindowDescriptor), 0);
            const std::optional<WindowKey> key =
                descriptor != 0 ? WindowKeyOf(reinterpret_cast<const char*>(descriptor + kDescriptorName)) : std::nullopt;
            if (!key) return;
            const auto* rect = reinterpret_cast<const int16_t*>(mcd + kMcdRect);
            const WindowSpot now{rect[0], rect[1]};
            LabelPlace(std::span<int16_t, 4>(place, 4), g_FrameShifts.left.shift,
                now.top - g_Placements.OriginOf(mcd, *key, now).top);
        }

        // In place of the call through which an item list's count asks for the strip title's rectangle: while the strip
        // is hidden the count goes with it, off the screen, as the panel's help line says it.
        __attribute__((thiscall)) void StripCountRect(uintptr_t mcd, int16_t* place)
        {
            reinterpret_cast<WindowGetRectFn>(g_WindowGetRect)(mcd, place);
            if (!g_HiddenWindows.helpBar) return;
            constexpr int16_t kOffScreen = -0x4000; // far above the screen, with room under the int16's floor
            place[1] = place[3] = kOffScreen;
        }

        // HeadsUp's own move of a window. One whose owner puts it back each frame keeps the spot its owner last asked
        // for, so the owner's check passes and the window stays.
        void MoveWindow(uint32_t mcd, const WindowKey& key, WindowSpot to)
        {
            auto* asked     = reinterpret_cast<int16_t*>(mcd + kMcdAsked);
            const int16_t x = asked[0], y = asked[1];
            MoveTo(mcd, to);
            if (!g_Placements.PutsItselfBack(key)) return;
            asked[0] = x;
            asked[1] = y;
        }

        // A window HeadsUp moved, back where the game put it while it is still open and where HeadsUp left it.
        void PutWindowBack(const WindowPlacements::Placed& placed)
        {
            const auto* mcd = reinterpret_cast<const uint8_t*>(placed.mcd);
            if (!Readable(mcd, kMcdVirtual + 1)) return;
            const uint32_t owner = ReadAt<uint32_t>(mcd + kMcdOwner, 0);
            if (owner == 0 || !Readable(reinterpret_cast<const uint8_t*>(owner), kOwnerMcd + sizeof(uint32_t)) ||
                ReadAt<uint32_t>(reinterpret_cast<const uint8_t*>(owner) + kOwnerMcd, 0) != placed.mcd ||
                ReadAt<uint32_t>(mcd + kMcdType, 0) == kWindowOpening || mcd[kMcdVirtual] != 0 ||
                MoveUnderWay(ReadAt<int32_t>(mcd + kMcdMove, 0)))
                return;
            const auto edge = [&](int side) { return static_cast<int>(ReadAt<int16_t>(mcd + kMcdRect, 2 * side)); };
            const WindowSpot now{edge(0), edge(1)};
            if (now != placed.to) return; // moved since, by the game or the player
            MoveTo(placed.mcd, placed.from);
            if (placed.key == g_EquipKey) MoveEquipNumbers(owner, now, edge(2) - edge(0), edge(3) - edge(1), placed.from);
            if (TitleWindow(placed.key) && g_TitleText != 0 &&
                Readable(reinterpret_cast<const uint8_t*>(owner) + g_TitleText + kStripTextSpot, 2 * sizeof(int32_t)))
            {
                auto* spot = reinterpret_cast<int32_t*>(owner + g_TitleText + kStripTextSpot);
                const WindowSpot home = g_TitlePlace.Natural(WindowSpot{spot[0], spot[1]});
                spot[0] = home.left;
                spot[1] = home.top;
            }
        }

        // The strip's title is drawn where its text object says, and the game sets that as if the window were where
        // it put it: the text goes where the window went.
        void FollowTitle(uint32_t owner, WindowSpot origin, WindowSpot at)
        {
            if (owner == 0 || g_TitleText == 0) return;
            auto* spot = reinterpret_cast<int32_t*>(owner + g_TitleText + kStripTextSpot);
            const WindowSpot seen{spot[0], spot[1]}, want = g_TitlePlace.Follow(seen, origin, at);
            if (want == seen) return;
            spot[0] = want.left;
            spot[1] = want.top;
        }

        // How far down this frame's plan takes a window the game put at origin, width by height: a bottom one goes up
        // only over a panel at the bottom.
        int ShiftFor(const WindowKey& key, WindowSpot origin, int width, int height)
        {
            const HelpBand& band = g_Placing->band;
            if (HangsFromTop(key, origin.top, band.screenBottom))
                return g_FrameShifts.For(origin.left, origin.left + width, band.screenRight);
            return g_Placing->shift ? BottomShift(origin.top + height, band.fromBottom, band.screenBottom) : 0;
        }

        void PlaceWindow(uint32_t mcd, const WindowKey& key);

        // A window just built whose owner copies its place in the layout that runs right after the build goes where
        // it was noted to go now, before that layout: the owner may work spots of its own out of the copy once
        // (delivery's Sender panel, its labels at owner +0x14 and +0x1C), which a later move would leave behind. So
        // does one the game picks a row in from where it was built (MovesWhenBuilt).
        void MoveBuilt(uint32_t mcd, const WindowKey& key)
        {
            const uint32_t owner = ReadAt<uint32_t>(reinterpret_cast<const uint8_t*>(mcd + kMcdOwner), 0);
            if (owner == 0 || (!MovesWhenBuilt(key) && !PlaceCopyAt(owner))) return;
            auto* rect = reinterpret_cast<int16_t*>(mcd + kMcdRect);
            const WindowSpot now{rect[0], rect[1]};
            const WindowSpot to = g_Placements.CourseOf(mcd, key, now).to;
            if (to == now) return;
            // A move under way would lay every button out again from its catalog place.
            auto* countdown       = reinterpret_cast<int32_t*>(mcd + kMcdMove);
            const int32_t resting = *countdown;
            MoveTo(mcd, to);
            *countdown = resting;
            auto* home = reinterpret_cast<int16_t*>(mcd + kMcdHome);
            for (int side = 0; side < 4; ++side)
                home[side] = static_cast<int16_t>(home[side] + (side % 2 == 0 ? to.left - now.left : to.top - now.top));
        }

        // The frame's windows from the game's list into g_OpenWindows, and how many. At Present, and at the first
        // window draw when a window opened since, it works out again the strip's shift, the line the windows go under
        // and the view's shift. A window being built is counted, so a place the game works out from it before its
        // first draw is known.
        size_t PlanFrame(bool present, const OpenWindow* building)
        {
            const WindowPlacing& placing = *g_Placing;
            size_t count                 = ReadWindowList(g_WindowList, kProcessMemory, g_OpenWindows);
            // A window being built may not be in the list yet, and its view's shift needs it.
            if (building != nullptr && count < g_OpenWindows.size() &&
                std::none_of(g_OpenWindows.begin(), g_OpenWindows.begin() + count,
                    [&](const OpenWindow& w) { return w.mcd == building->mcd; }))
                g_OpenWindows[count++] = *building;
            std::optional<StripRows> strip;
            bool opened = false;
            for (size_t i = 0; i < count; ++i)
            {
                const OpenWindow& w     = g_OpenWindows[i];
                const WindowSpot origin = g_Placements.OriginOf(w.mcd, w.key, WindowSpot{w.left, w.top});
                g_FrameWindows[i] =
                    FrameWindow{w.key, origin.left, origin.top, origin.left + (w.right - w.left), w.hidden};
                opened |= !w.hidden && !g_PlannedKeys.Has(w.key);
                if (HelpStripWindow(w.key) && !w.hidden && !g_HiddenWindows.helpBar)
                {
                    const int bottom = origin.top + (w.bottom - w.top);
                    strip = StripRows{std::min(strip ? strip->top : origin.top, origin.top),
                        std::max(strip ? strip->bottom : bottom, bottom)};
                }
            }
            if (present || opened)
            {
                g_FrameShifts = {};
                const StripPlace placed =
                    PlaceStrip(placing.band.bottom, strip, placing.moveGameHelp, placing.band.clearance);
                g_StripShift  = placed.shift;
                g_WindowsBand = placed.band;
                const std::span<const FrameWindow> frame(g_FrameWindows.data(), count);
                const std::optional<int> top = FrameTop(frame, placing.band.screenBottom);
                if (placing.shift && placed.band != 0 && top)
                {
                    const FramePlan plan = PlanOf(WindowViews(), frame, g_ViewShifts, placing.placedUnder);
                    g_FrameShifts = ShiftsOf(frame, plan.chosen, plan.placedUnder, placed.band, placing.band.screenRight,
                        placing.band.screenBottom);
                }
            }
            return count;
        }

        // Every window PlanFrame listed, those its parent draws too (the job level and skill lists, which the list
        // marks to skip while it draws): at Present, and at the first window draw so one opening is placed before it
        // is first drawn.
        void PlaceListed(size_t count)
        {
            for (size_t i = 0; i < count; ++i)
                PlaceWindow(g_OpenWindows[i].mcd, g_OpenWindows[i].key);
        }

        // Before the window draws. The strip's own windows say where the game's strip ends. Any other idle, laid out
        // window in the game's menu space is noted; one the player picked goes down by the shift from that strip to
        // under the help bar, and one they gave an offset moves by it, through the game's own move.
        void PlaceWindow(uint32_t mcd, const WindowKey& key)
        {
            const auto field = [mcd](uint32_t at) { return reinterpret_cast<const uint8_t*>(mcd + at); };
            if (ReadAt<uint32_t>(field(kMcdOwner), 0) == 0 || ReadAt<uint32_t>(field(kMcdType), 0) == kWindowOpening ||
                *field(kMcdVirtual) != 0 || MoveUnderWay(ReadAt<int32_t>(field(kMcdMove), 0)))
                return;
            const auto edge = [&](int side) { return static_cast<int>(ReadAt<int16_t>(field(kMcdRect), 2 * side)); };
            const int left = edge(0), top = edge(1), right = edge(2), bottom = edge(3);
            const HelpBand& band = g_Placing->band;
            const WindowSpot now{left, top};
            const WindowSpot origin = g_Placements.OriginOf(mcd, key, now);
            if (!MovableWindow(key))
            {
                WindowSpot at = now;
                if (FollowsHelpStrip(key))
                    if (const std::optional<WindowSpot> to = g_Placements.PlaceFor(mcd, key, now, right - left,
                            bottom - top, 0, g_StripShift, band.screenRight, band.screenBottom))
                    {
                        MoveWindow(mcd, key, *to);
                        at = *to;
                    }
                if (TitleWindow(key)) FollowTitle(ReadAt<uint32_t>(field(kMcdOwner), 0), origin, at);
                return;
            }
            g_SeenWindows.Add(key);
            g_DrawnWindows.Add(key);
            // A window the player put somewhere goes there, and the view's shift leaves it be.
            const KeyPlace* pin   = PlaceIn({g_Pins.data(), g_PinCount}, key);
            const WindowSpot move = pin != nullptr ? PinMove(*pin, origin, right - left, bottom - top, band)
                                                   : WindowSpot{0, ShiftFor(key, origin, right - left, bottom - top)};
            WindowSpot at = now;
            if (const std::optional<WindowSpot> to = g_Placements.PlaceFor(mcd, key, now, right - left, bottom - top,
                    move.left, move.top, band.screenRight, band.screenBottom))
            {
                MoveWindow(mcd, key, *to);
                if (key == g_EquipKey) MoveEquipNumbers(ReadAt<uint32_t>(field(kMcdOwner), 0), now, right - left,
                                           bottom - top, *to);
                at = *to;
            }
            const KeyPlace stood{key, at.left, at.top, WindowAnchor::TopLeft, right - left, bottom - top};
            if (KeyPlace* last = PlaceIn({g_LastPlaces.data(), g_LastPlaceCount}, key))
                *last = stood;
            else if (g_LastPlaceCount < g_LastPlaces.size())
                g_LastPlaces[g_LastPlaceCount++] = stood;
        }
    }

    std::string ModuleFolder(const char* module)
    {
        const HMODULE handle = GetModuleHandleA(module);
        char path[MAX_PATH]{};
        if (handle == nullptr || GetModuleFileNameA(handle, path, MAX_PATH) == 0) return {};
        const std::string file(path);
        const size_t slash = file.find_last_of("\\/");
        return slash == std::string::npos ? std::string() : file.substr(0, slash);
    }
}

// On the game's stack, inside its draw loop: nothing here may allocate, throw or call Ashita.
extern "C" uint32_t HeadsUpOnWindowDraw(uint32_t mcd)
{
    using namespace headsup;
    if ((!g_HiddenWindows.Any() && !g_Placing && g_HiddenKeys.Size() == 0 && g_ExtraKeys.Size() == 0 && !g_FishBarHidden) || mcd == 0)
        return kWindowDrawn;
    const uint32_t descriptor = *reinterpret_cast<const uint32_t*>(mcd + kWindowDescriptor);
    if (descriptor == 0) return kWindowDrawn;
    const auto* name = reinterpret_cast<const char*>(descriptor + kDescriptorName);
    if (g_Placing && g_WindowMoveTo != 0 && std::exchange(g_PlannedFrame, g_WindowFrame) != g_WindowFrame)
        PlaceListed(PlanFrame(false));
    if (SkipsWindow(name, g_HiddenWindows)) return kWindowSkipped;
    const std::optional<WindowKey> key = WindowKeyOf(name);
    if (!key) return kWindowDrawn;
    if (g_FishBarHidden && *key == g_PartyKey && !g_HiddenKeys.Has(*key))
    {
        std::memcpy(g_KeptWindow.data(), reinterpret_cast<const void*>(mcd + kMcdRect), kWindowRectBytes);
        g_KeepInside = true;
        return kWindowSilent;
    }
    if (g_ExtraKeys.Has(*key) && !g_HiddenKeys.Has(*key))
    {
        g_SilentDraw = true;
        return kWindowSilent;
    }
    if (!g_HiddenKeys.Has(*key)) return kWindowDrawn;
    if (g_HiddenRectCount < g_HiddenRects.size())
        std::memcpy(g_HiddenRects[g_HiddenRectCount++].data(), reinterpret_cast<const void*>(mcd + kMcdRect), kWindowRectBytes);
    g_SilentDraw = true;
    return kWindowSilent;
}

extern "C" void HeadsUpAfterWindowDraw()
{
    headsup::g_SilentDraw = false;
    headsup::g_KeepInside = false;
}

// On the game's stack, inside a combat popup's particle draw: nothing here may allocate, throw or call Ashita.
extern "C" uint32_t HeadsUpOnCombatText(const uint32_t* arguments)
{
    using namespace headsup;
    if (!g_TakeCombatText) return 0;
    NoteCombatTarget();
    const uintptr_t text = arguments[kCombatTextArgument];
    g_CombatPopups.Begin(reinterpret_cast<const char*>(text), text - kCombatTextOffset, g_PopupTies.Of(text - kCombatTextOffset));
    return 1;
}

extern "C" void HeadsUpOnPopupStarted(uintptr_t task)
{
    headsup::g_PopupTies.Started(task);
    headsup::g_EarlyPopups.Started();
#ifdef HEADSUP_DEV
    headsup::LogPopupStart(task);
#endif
}

extern "C" void HeadsUpAfterCombatText() { headsup::g_CombatPopups.End(); }

// On the game's stack, inside its name routine: nothing here may allocate, throw or call Ashita.
extern "C" uint32_t HeadsUpOnName(uint32_t frame)
{
    using namespace headsup;
    auto* bytes                = reinterpret_cast<uint8_t*>(frame);
    NameFrame name             = ReadNameFrame(bytes);
    const bool fromRoutine = FromNameRoutine(name, g_CallerReturns);
    const auto* text       = fromRoutine ? reinterpret_cast<const uint8_t*>(name.text) : nullptr;
    // The other caller draws world labels, which have no actor.
    if (name.caller == g_EntityCaller) name.actor = g_HeadsUpNameActor;
#ifdef HEADSUP_DEV
    CaptureNameCall(bytes, name.actor, text, name.length);
#endif
    if (!fromRoutine || name.caller != g_EntityCaller || !Placeable(name) || !SingleLine(text, name.length)) return 0;
    const NameOwner* owner = FindOwner(name.actor);
    if (owner == nullptr) return 0;
    NoteScene();
    const bool kept = owner->action == HookAction::Keep && !g_HideNames;
    name.units      = NameUnits(text, name.length, g_NameAdvances);
    // A kept name is the game's to draw, where HeadsUp's plate around it needs it.
    if (kept && owner->moveY != 0.0f && std::isfinite(owner->moveY)) name.moved = TakeName(bytes, owner->moveY).moved;
    g_Drawn[owner->index]      = name;
    g_DrawnFrame[owner->index] = g_Frame;
    ++g_Stats.names;
    if (g_HideNames)
    {
        ++g_Stats.hidden;
        return 1;
    }
    if (kept) return 0;
    if (owner->action == HookAction::Hide) ++g_Stats.hidden;
    else ++g_Stats.replaced;
    return 1;
}

// On the game's stack, inside its MCD::MoveTo with x and y at frame[1] and frame[2]: nothing here may allocate, throw
// or call Ashita. A window the game moves itself goes where HeadsUp would put it, before its owner reads its place.
extern "C" void HeadsUpOnGameMove(uint32_t mcd, uint32_t* frame)
{
    using namespace headsup;
    if (g_OwnMove || !g_Placing || mcd == 0) return;
    const uint32_t descriptor = *reinterpret_cast<const uint32_t*>(mcd + kWindowDescriptor);
    const std::optional<WindowKey> key =
        descriptor != 0 ? WindowKeyOf(reinterpret_cast<const char*>(descriptor + kDescriptorName)) : std::nullopt;
    // The strip has a rule of its own, and a pinned window goes where the player put it: the frame's pass has both.
    if (!key || !MovableWindow(*key) || PlaceIn({g_Pins.data(), g_PinCount}, *key) != nullptr) return;
    const auto* rect = reinterpret_cast<const int16_t*>(mcd + kMcdRect);
    const WindowSpot now{rect[0], rect[1]};
    const int width = rect[2] - rect[0], height = rect[3] - rect[1];
    const WindowSpot asked{static_cast<int16_t>(frame[1]), static_cast<int16_t>(frame[2])};
    const WindowCourse course = g_Placements.CourseOf(mcd, *key, now);
    const WindowSpot meant    = GameMeant(asked, course.to, course.origin);
    const HelpBand& band      = g_Placing->band;
    const WindowSpot to       = g_Placements.Moved(mcd, *key, meant, width, height, 0, ShiftFor(*key, meant, width, height),
              band.screenRight, band.screenBottom);
    frame[1] = static_cast<uint32_t>(to.left);
    frame[2] = static_cast<uint32_t>(to.top);
}

// On the game's stack, right after it built a window from its catalog: nothing here may allocate, throw or call
// Ashita. Where it goes is noted now; it moves at its first draw, once its owner has laid out what it draws, unless
// its owner lays out from a copy of its place or the game picks a row in it from there (MoveBuilt).
extern "C" void HeadsUpOnBuilt(uint32_t mcd)
{
    using namespace headsup;
    OpenWindow built;
    if (!g_Placing || g_WindowMoveTo == 0 || mcd == 0 || !ReadWindow(kProcessMemory, mcd, built) ||
        !MovableWindow(built.key))
        return;
    PlanFrame(false, &built);
    const int width = built.right - built.left, height = built.bottom - built.top;
    const WindowSpot at{built.left, built.top};
    const KeyPlace* pin   = PlaceIn({g_Pins.data(), g_PinCount}, built.key);
    const HelpBand& band  = g_Placing->band;
    const WindowSpot move = pin != nullptr ? PinMove(*pin, at, width, height, band) : WindowSpot{0, ShiftFor(built.key, at, width, height)};
    g_Placements.Moved(mcd, built.key, at, width, height, move.left, move.top, band.screenRight, band.screenBottom);
    MoveBuilt(mcd, built.key);
}

namespace headsup
{
    std::optional<ImageSection> GameCodeSection()
    {
        ImageSection text{};
        std::string why;
        return GameCode(text, why) != nullptr ? std::optional(text) : std::nullopt;
    }

    std::vector<OpenWindow> WindowHook::Listed()
    {
        if (g_WindowList == 0) return {};
        std::array<OpenWindow, kMaxWindowKeys> windows{};
        const size_t count = ReadWindowList(g_WindowList, kProcessMemory, windows);
        return {windows.begin(), windows.begin() + static_cast<ptrdiff_t>(count)};
    }
}

#ifdef HEADSUP_DEV
namespace headsup
{
    std::string CombatTextHook::TestPopup(uint32_t message, uint32_t value, uint32_t you, uint32_t yourId, uintptr_t yourActor)
    {
        if (!CanStartPopups()) return "the game's combat popup starts were not found";
        // As the game decides for a message you did to yourself: its chat filters and Damage Display count.
        constexpr uint32_t kPopupNotChat = 1;
        const uint32_t who[] = {you, yourId};
        uint8_t kind         = 0;
        char said[128];
        if (reinterpret_cast<PopupDecisionFn>(g_PopupDecision)(who, who, message, kPopupNotChat, &kind) != 0)
        {
            std::snprintf(said, sizeof(said), "the game would not pop message %u on you (kind %u)", message, kind);
            return said;
        }
        if (const std::string failure = StartPopup(PopupEvent{message, you, you, kind}, value, you, you, yourActor); !failure.empty())
            return failure;
        std::snprintf(said, sizeof(said), "started message %u with %u on you: kind %u", message, value, kind);
        return said;
    }

    std::string WindowHook::OwnersReport()
    {
        if (g_WindowList == 0) return "the game's list of open windows was not found\n";
        std::array<OpenWindow, kMaxWindowKeys> windows{};
        const size_t count = ReadWindowList(g_WindowList, kProcessMemory, windows);
        const auto base    = reinterpret_cast<uint32_t>(GetModuleHandleA(kGameModule));
        const auto rva     = [&](uint32_t at) { return at >= base ? at - base : 0u; };
        const auto offset  = [](std::optional<uint32_t> at) { return at ? std::to_string(*at) : std::string("none"); };
        std::string out;
        for (size_t i = 0; i < count; ++i)
        {
            const OpenWindow& w  = windows[i];
            const auto* record   = reinterpret_cast<const uint8_t*>(w.mcd + kMcdOwner);
            const uint32_t owner = Readable(record, sizeof(uint32_t)) ? ReadAt<uint32_t>(record, 0) : 0;
            const auto* object   = reinterpret_cast<const uint8_t*>(owner);
            const uint32_t vtable = owner != 0 && Readable(object, sizeof(uint32_t)) ? ReadAt<uint32_t>(object, 0) : 0;
            const auto layout     = vtable != 0 ? OwnerLayout(owner) : std::nullopt;
            char line[256];
            std::snprintf(line, sizeof(line), "%.*s mcd %08X rect %d,%d,%d,%d%s owner %08X class %06X layout %06X place %s entry %s\n",
                static_cast<int>(kWindowKeyLength), w.key.data(), w.mcd, w.left, w.top, w.right, w.bottom,
                w.hidden ? " hidden" : "", owner, rva(vtable), layout ? rva(layout->second) : 0u,
                offset(vtable != 0 ? PlaceCopyAt(owner) : std::nullopt).c_str(),
                offset(vtable != 0 ? EntryPlaceAt(owner) : std::nullopt).c_str());
            out += line;
            if (!layout) continue;
            for (size_t b = 0; b < layout->first.size(); ++b)
            {
                char hex[4];
                std::snprintf(hex, sizeof(hex), "%02x", layout->first[b]);
                out += (b % 32 == 0 ? "    " : "") + std::string(hex) + (b % 32 == 31 ? "\n" : "");
            }
            out += "\n";
        }
        return out;
    }
}
#endif
