#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace headsup
{
    // A section of the client's image as loaded: the code exists only in memory, as FFXiMain.dll's .text is unpacked
    // at load.
    struct ImageSection
    {
        uint32_t rva;
        const uint8_t* bytes;
        uint32_t size;
    };

    // A byte pattern's byte that matches anything.
    constexpr int16_t kAnyByte = -1;
    // Offsets into the section where the pattern matches.
    std::vector<uint32_t> Find(std::span<const int16_t> pattern, const ImageSection& section);

    // The game's name routine overwritten at hook, a whole number of instructions the gate runs again on its way to
    // resume.
    constexpr uint8_t kNameHookBytes[] = {0x33, 0xD2, 0x33, 0xED, 0x33, 0xF6}; // xor edx,edx; xor ebp,ebp; xor esi,esi

    enum class LocateProblem : uint8_t
    {
        None,
        NoIconTables,
        NoTableReads,
        AmbiguousTableReads,
        UnexpectedPrologue,
        PatchSiteChanged,
        UnexpectedExit,
        NoCallers,
        NoEntityCaller,
        EntityWrapperChanged,
        NoEntityWrapperCalls,
        AmbiguousEntityWrapperCalls,
        NoModelDraws,
        ModelDrawsDiffer,
        NoArrowDraws,
        AmbiguousArrowDraws,
        ArrowDrawsDiffer,
        NoRangeColor,
        AmbiguousRangeColor,
        NoPointerMapping,
        AmbiguousPointerMapping,
        PointerMappingDiffers,
        NoPointerShow,
        AmbiguousPointerShow,
        PointerShowChanged,
        NoKeyHide,
        AmbiguousKeyHide,
        KeyHideDiffers,
        NoImGuiMouse,
        AmbiguousImGuiMouse,
        NoWindowDraw,
        AmbiguousWindowDraw,
        WindowDrawChanged,
        NoStripText,
        AmbiguousStripText,
        StripTextChanged,
        NoNetStats,
        NoPlayOnline,
        AmbiguousPlayOnline,
        AmbiguousNetStats,
        NetStatsChanged,
        NoWindowMove,
        AmbiguousWindowMove,
        NoWindowBuild,
        AmbiguousWindowBuild,
        NoScanLabel,
        AmbiguousScanLabel,
        ScanLabelChanged,
        NoStripCount,
        AmbiguousStripCount,
        StripCountChanged,
        NoWeather,
        AmbiguousWeather,
        NoConfigGet,
        NoPosText,
        AmbiguousPosText,
        PosTextChanged,
        NoSearchAddress,
        NoFish,
        AmbiguousFish,
        NoCombatText,
        AmbiguousCombatText,
        NoPopupTies,
        AmbiguousPopupTies,
        NoPopupEffects,
        AmbiguousPopupEffects,
        NoPopupEarly,
        AmbiguousPopupEarly,
    };
    const char* Describe(LocateProblem problem);

    // RVAs.
    struct NameRoutine
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t entry = 0, hook = 0, resume = 0, exit = 0;
        std::vector<uint32_t> callerReturns;
        uint32_t entityCaller = 0; // the one of those that entities' names come back to
        uint32_t wrapperCall = 0; // the name method's call into the wrapper that one is in, which takes the actor in ecx
        uint32_t entityDraw  = 0; // where that call goes: the wrapper, or another plugin's hook on it
    };

    // Found by the two icon tables it reads (from .rdata, which is in the file) rather than by its own bytes, so it
    // does not depend on where the client was loaded or on a committed copy of the game's code.
    NameRoutine LocateNameRoutine(uint32_t moduleBase, const ImageSection& text, const ImageSection& rdata);

    // RVAs of the calls at the end of the target window's draw that draw its arrows, each a five-byte call: over the
    // target at (m_AnkX, m_AnkY), and over the candidate while a sub-target is picked at (m_SubAnkX, m_SubAnkY). Both go
    // to one shape draw, a thiscall that takes x, y, scale x, scale y, color and three zeros and pops them.
    struct ArrowCalls
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t target = 0, picked = 0, draw = 0;
    };
    constexpr uint32_t kArrowArgumentBytes = 32;

    ArrowCalls LocateArrowCalls(const ImageSection& text);

    // The routine the target window's draw asks for the color of its arrow over the candidate being picked: a thiscall
    // on the window taking your actor, the candidate's and the colors for in range, out of range and the third, and
    // answering with one of them. It only reads.
    struct RangeColor
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t routine      = 0; // RVA
    };
    RangeColor LocateRangeColor(const ImageSection& text);

    // Where the game guesses its window's client area as GetWindowRect less two SM_CXFRAME across and two SM_CYFRAME
    // and SM_CYCAPTION down (the borders zeroed only in window mode 3): when it reads a mouse message's position, when
    // it moves Windows' pointer to its own, and when the pointer at its area's edge pans the camera. Each is a call to
    // GetWindowRect through the import table and a load of GetSystemMetrics from it into a register, six bytes each.
    struct WindowGuess
    {
        uint32_t windowRectCall = 0, metricsLoad = 0; // RVAs
        uint8_t movImmediate = 0;                     // the opcode of mov reg, imm32 into the register metricsLoad fills
    };
    struct PointerMapping
    {
        LocateProblem problem = LocateProblem::None;
        std::vector<WindowGuess> guesses;
    };
    PointerMapping LocatePointerMapping(const ImageSection& text);

    // The game's mouse controller and its routine that shows or hides the pointer (a thiscall taking 1 to show and
    // popping it), found through the game's own call to it on a mouse move. The controller is a global whose address
    // the code holds; its byte at kPointerShownOffset is 1 while the pointer shows.
    struct PointerShow
    {
        LocateProblem problem   = LocateProblem::None;
        uint32_t controllerGlobal = 0; // the global's address in the running client, as the code holds it
        uint32_t show             = 0; // RVA
    };
    constexpr uint32_t kPointerShownOffset = 0x4E;
    PointerShow LocatePointerShow(const ImageSection& text);

    // Ashita's ImGui backend (Ashita.dll) hands ImGui the mouse in the game window's client pixels, which ImGui lays
    // out in the viewport's: its poll after ScreenToClient, its WM_MOUSEMOVE and its WM_MOUSELEAVE each call
    // ImGuiIO::AddMousePosEvent with the io in ecx, x in xmm1 and y in xmm2. RVAs of every five-byte call to it, found
    // through the poll's. A button press also updates ImGui's hovered window at once from the raw client point, an
    // ImVec2 on the stack whose address is in ecx: the RVAs of that call and of the update. Found both or neither.
    struct ImGuiMouseCalls
    {
        LocateProblem problem = LocateProblem::None;
        std::vector<uint32_t> calls;
        uint32_t addMousePos = 0;
        uint32_t hoverCall = 0, hoverUpdate = 0;
    };
    ImGuiMouseCalls LocateImGuiMouseCalls(const ImageSection& text);

    // The game's command check ends by turning mouse use on (1) for a few mouse commands and off (0) for the rest, which
    // hides the pointer whenever a key sets off a command: two thiscalls into one routine on the mouse controller.
    struct KeyHide
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t offCall = 0, mouseUse = 0; // RVAs: the five-byte call with 0, and the routine
    };
    KeyHide LocateKeyHide(const ImageSection& text);

    // The draw loop's call to the menu window draw: a thiscall on the window's MCD with no stack arguments. RVAs of the
    // five-byte call and of the routine, and the address of the window list the loop walks (0 where it is not found).
    struct WindowDraw
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t call = 0, draw = 0;
        uint32_t list = 0;
    };
    WindowDraw LocateWindowDraw(const ImageSection& text);

    // RVAs of the calls that draw one character's model, each a five-byte thiscall whose first argument is the
    // character's actor, and of the routine they call.
    struct ModelDraws
    {
        LocateProblem problem = LocateProblem::None;
        std::vector<uint32_t> calls;
        uint32_t draw = 0;
    };
    ModelDraws LocateModelDraws(const ImageSection& text);
    // The one call that builds a window from the menu catalog (thiscall on the new window's MCD, its descriptor the
    // one argument): RVAs of the five-byte call and of the builder.
    struct WindowBuildSite
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t call = 0, build = 0;
    };
    WindowBuildSite LocateWindowBuild(const ImageSection& text);
    struct TitleRectSite
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t call = 0; // RVA of the call to MCD::GetRect for the strip title's rectangle
    };
    // Where Wide Scan's grid label asks for the strip title window's rectangle, which it is drawn under; `getRect` is
    // MCD::GetRect's RVA, and the call must go there.
    TitleRectSite LocateScanLabel(const ImageSection& text, uint32_t getRect);
    // Where an item list's count (used / most) asks for the strip title's rectangle, at whose corner it is drawn
    // inside the list's own draw (RVA 0x1CB5CA in the client of 2026-10-19); the call must go to `getRect`.
    TitleRectSite LocateStripCount(const ImageSection& text, uint32_t getRect);

    // A window's MCD holds its descriptor at +0x04, whose 16-byte name is at +0x46, and its owner at +0x0C; the owner
    // holds its MCD at +0x08.
    constexpr uint32_t kWindowDescriptor = 0x04, kDescriptorName = 0x46, kMcdOwner = 0x0C, kOwnerMcd = 0x08;
    constexpr size_t kWindowNameLength = 16;
    // The game's windows HeadsUp keeps from being drawn.
    struct HiddenWindows
    {
        bool helpBar = false; // the title and help windows
        bool netstat = false; // the connection readout
        bool Any() const { return helpBar || netstat; }
    };
    // Whether the window with this 16-byte name is one of those hidden.
    bool SkipsWindow(const char* name, HiddenWindows hidden);

    // The game's own move of a window, MCD::MoveTo(int16 x, int16 y) (RVA 0x119110 in the client of 2026-10-07): a
    // thiscall on the MCD that pops its two arguments. It moves the frame and every entry, so drawing and the mouse's
    // hit tests follow, then has the owner lay out its own content again.
    struct WindowMoveSite
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t moveTo  = 0; // RVA
        uint32_t getRect = 0; // RVA of MCD::GetRect, 0 when it was not found once
        uint32_t entryRect = 0; // RVA of MCD::GetEntryRect, the same way
    };
    WindowMoveSite LocateWindowMove(const ImageSection& text);
    // MCD::GetRect(int16* place) (RVA 0x118F70 in the client of 2026-10-13): a thiscall on the MCD that pops its one
    // argument and writes the window's rectangle there. Many owners keep such a copy of their window's place and draw
    // their values from it (the Level box's figures, the Profile window's values, Font Colors' sample, the skill
    // lists' rows), refreshing it only when they lay the window out themselves.
    constexpr size_t kWindowRectBytes = 4 * sizeof(int16_t);
    using WindowRect                   = std::array<int16_t, 4>; // left, top, right, bottom
    // An owner's copy, moved as its window moves by dx, dy: when it has the window's left, top and right (its bottom
    // may reach further, as the craft skill list's covers the whole list), or with Exact when it is the window's
    // rectangle itself, for a copy kept where the class's layout did not say. None when it is no such copy.
    enum class PlaceMatch : uint8_t
    {
        Edges,
        Exact,
    };
    std::optional<WindowRect> MovedPlaceCopy(const WindowRect& copy, const WindowRect& window, int dx, int dy,
        PlaceMatch match);
    constexpr uint32_t kUsualPlaceCopy = 0x14; // where most owners keep it
    // Where an owner keeps that copy, from the start of its class's layout (vtable slot kOwnerLayoutSlot), at at: the
    // displacement of `lea r, [base + disp8]` whose register it pushes for its call of MCD::GetRect, at getRect, with
    // at most a `mov ecx, [r + 8]` (the MCD) between. None when the layout makes no such call: the class keeps none
    // (the Level box and the craft skill list keep it at +0x14, the combat and magic skill lists at +0x18). An
    // `add r, imm8` before the push counts as the lea does (Font Colors' sample).
    constexpr uint32_t kOwnerLayoutSlot = 1;
    constexpr size_t kLayoutScanBytes   = 0x200;
    std::optional<uint32_t> PlaceCopyOffset(std::span<const uint8_t> layout, uintptr_t at, uintptr_t getRect);
    // MCD::GetEntryRect(int16* out, index, lit, pressed) (RVA 0x118900 in the client of 2026-10-19) writes an entry's
    // rectangle. Some owners keep an entry's top left corner from it and draw a picture there (the Linkshell item's
    // middle button, at +0x18): where, from a call to it in the class's layout at at and, after it, an int16 kept at
    // [base + disp8] and the next at the same base 2 further. None for a class that keeps none.
    std::optional<uint32_t> EntryPlaceOffset(std::span<const uint8_t> layout, uintptr_t at, uintptr_t entryRect);
    // A class built on another lays its base out first: a layout at at that opens with pushes and keeping `this` in a
    // register (mov esi/edi, ecx), then calls a routine, names that routine, where what the base keeps is laid out (the
    // Linkshell menu's owner calls the Linkshell item's). None for a layout that starts with anything else.
    std::optional<uintptr_t> BaseLayout(std::span<const uint8_t> layout, uintptr_t at);
    // An MCD's rectangle in the game's menu resolution: int16 left, top, right and bottom from +0x3A. +0x94 is a move's
    // countdown (MoveUnderWay); +0x99 is set for windows kept in a 640 x 480 space instead; +0x10 is
    // kWindowOpening while the window has no owner to lay out yet.
    constexpr uint32_t kMcdType = 0x10, kMcdRect = 0x3A, kMcdMove = 0x94, kMcdVirtual = 0x99;
    // Set on the one window that has the keyboard (and +0x6D with it).
    constexpr uint32_t kMcdKeyboard = 0x6C;
    // The place the window was built at (int16 left, top, right, bottom), from its catalog's frame.
    constexpr uint32_t kMcdHome = 0x42;
    // Where the window was last moved to (int16 x, y), which its move routine writes before it lays the window out.
    // The owners of the game's timer bars (the cast bar's update at RVA 0x12C410, and its neighbours') compare it
    // with their own spot every frame and move the window back when it differs.
    constexpr uint32_t kMcdAsked = 0x52;
    constexpr int32_t kMoveIdle      = -999;
    // Whether the game is moving the window: its countdown above 0. Its layout sets 0 (RVA 0x11A6AE), which the next
    // update turns into kMoveIdle (0x11774F), so a window drawn for the first time, opening, still shows 0.
    bool MoveUnderWay(int32_t move);
    constexpr uint32_t kWindowOpening = 0x0E;
    // A menu window's name past its "menu    ", padded with spaces as the game's 16-byte names are: "equip   ".
    constexpr size_t kWindowKeyLength = 8;
    using WindowKey = std::array<char, kWindowKeyLength>;
    // The key of the window with this 16-byte name; none for a name that is not a menu window's.
    std::optional<WindowKey> WindowKeyOf(const char* name);
    // As the settings and the menu write it, without its padding; a key from those, none for one no window could have.
    std::string ShortName(const WindowKey& key);
    std::optional<WindowKey> KeyFromShortName(std::string_view name);
    // Every window HeadsUp may move but the strip's own: the title, help and connection readout windows.
    bool MovableWindow(const WindowKey& key);
    // Windows the game builds again when a controller backs out to them (the auction list from Price History, the
    // Commands menu from Party), then picks the row under the cursor's spot from the build: they move when built. Not
    // every window can: Quests' rows stay where it was built.
    bool MovesWhenBuilt(const WindowKey& key);
    // Window keys without allocating, for the game's draw loop: at most kMaxWindowKeys, each once.
    constexpr size_t kMaxWindowKeys = 128;
    class WindowKeyList
    {
    public:
        bool Has(const WindowKey& key) const;
        // False when it is there already or the list is full.
        bool Add(const WindowKey& key);
        void Clear() { m_Count = 0; }
        size_t Size() const { return m_Count; }
        const WindowKey& operator[](size_t i) const { return m_Keys[i]; }

    private:
        std::array<WindowKey, kMaxWindowKeys> m_Keys{};
        size_t m_Count = 0;
    };
    // The point of a window its place names, so the window grows away from it. Auto takes the corner on the side of
    // the screen the place is on.
    enum class WindowAnchor { Auto, TopLeft, TopMiddle, TopRight, Right, BottomRight, BottomMiddle, BottomLeft, Left };
    constexpr int kWindowAnchorCount = 9;
    // Where a window stands in the game's menu resolution: the anchor's point of it.
    struct WindowPlace
    {
        std::string name; // its short name
        int x = 0, y = 0;
        WindowAnchor anchor = WindowAnchor::TopLeft; // what a place saved without one meant
        bool operator==(const WindowPlace&) const = default;
    };
    // Where a window stood last, in the game's menu resolution.
    struct WindowStand
    {
        std::string name; // its short name
        int left = 0, top = 0, width = 0, height = 0;
    };
    constexpr int kMaxWindowOffset = 2000;
    constexpr int kMaxWindowPlace  = 16384; // past any menu's right edge
    // The game anchors a window starting past the middle of its menu to the right: the command menus are there.
    constexpr bool OnLeftSide(int windowLeft, int screenRight) { return windowLeft < screenRight / 2; }
    // Whether a window the game put at top hangs from the screen's top (above its middle), and so goes with its view;
    // one lower is placed from the bottom, as the chat log and what sits on it.
    constexpr bool HangsFromTop(int top, int screenBottom) { return top < screenBottom / 2; }
    // The same for a window by its key: never the alliance's two, which the game puts over the party list from the
    // screen's bottom, past the middle of a menu under 800 high.
    bool HangsFromTop(const WindowKey& key, int top, int screenBottom);
    // The text up to the first separator, which is taken off text with it.
    std::string_view NextField(std::string_view& text, char separator);
    // Places from a settings file's "equip:100,200 partywin:1904,1064,auto": a name named refuses, an anchor no one
    // has, a repeat and any past kMaxWindowKeys go; x and y are held to low to high.
    std::vector<WindowPlace> PlacesFrom(std::string_view text, bool (*named)(std::string_view name), int low, int high);
    // The places the player puts the game's windows at: a name no window could have and a strip window go too; places
    // are held to 0 to kMaxWindowPlace.
    std::vector<WindowPlace> WindowPlacesFrom(std::string_view text);
    std::string WindowPlaceText(const std::vector<WindowPlace>& places);
    // The windows the player hides, by short name, from the settings file's "statcom inventor": a name no window
    // could have, a strip window, a repeat and any past kMaxWindowKeys go.
    std::vector<std::string> HiddenWindowsFrom(std::string_view text);
    std::string HiddenWindowsText(const std::vector<std::string>& names);

    // Every window HeadsUp can move, by short name: those it has a name for first, then the rest of the client's.
    const std::vector<std::string>& AllWindows();
    // What the player knows a window as, for those HeadsUp has a name for; nullptr for the rest.
    const char* WindowLabel(std::string_view shortName);
    // In the menu resolution: the line the game's windows go under (0 while the panel is off), what is kept between
    // it and a window, and the screen's right and bottom.
    struct HelpBand
    {
        int bottom = 0, clearance = 0, screenRight = 0, screenBottom = 0;
        int topBar = 0; // the top bar's lowest reach, the help bar's not counted; 0 without the bar
        int fromBottom = 0; // with the panel at the bottom: how far up from the screen's bottom the windows there go
    };
    // The game's own help bar's windows: its title and help.
    bool HelpStripWindow(const WindowKey& key);
    // Those, and the connection readout beside them, which moves with them when the help bar goes under the panel.
    bool FollowsHelpStrip(const WindowKey& key);
    // The title alone.
    bool TitleWindow(const WindowKey& key);
    // The compass: no window of the game's list, so it can be hidden (LocateCompassShown) and nothing places it.
    bool CompassWindow(const WindowKey& key);
    // The RVA of the byte that is the answer of the routine saying whether the zone shows the compass (1, or 0 to
    // hide it, as HUDBeGone writes); none unless found exactly once.
    std::optional<uint32_t> LocateCompassShown(const ImageSection& text);
    struct WindowSpot
    {
        int left = 0, top = 0;
        bool operator==(const WindowSpot&) const = default;
    };
    // The corner of the side of the screen point is on.
    WindowAnchor AutoAnchor(WindowSpot point, int screenRight, int screenBottom);
    // The top left that puts the anchor's point of a window width by height at point.
    WindowSpot CornerOf(WindowAnchor anchor, WindowSpot point, int width, int height, int screenRight, int screenBottom);
    // The anchor's point of a window at corner; Auto's is the corner on the side of the screen its middle is on, which
    // CornerOf finds from that point again.
    WindowSpot PointOf(WindowAnchor anchor, WindowSpot corner, int width, int height, int screenRight, int screenBottom);
    // Such a corner moved with its window by dx, dy: only one inside the window, as an entry's is.
    std::optional<WindowSpot> MovedEntryPlace(WindowSpot point, const WindowRect& window, int dx, int dy);
    // A text the game places once, where its window then was, kept with a window HeadsUp moves: the strip's title,
    // whose text object holds where it is drawn (kStripTextX) and is not told when its window moves.
    class PlacedText
    {
    public:
        // Where the text belongs now. seen: where it is; origin: where the game put its window; at: where the window
        // is. A place other than the one last given back is the game's own, placed for the window at origin.
        WindowSpot Follow(WindowSpot seen, WindowSpot origin, WindowSpot at);
        // Where the game had it, for putting it back: seen itself unless it is where Follow last put it.
        WindowSpot Natural(WindowSpot seen) const;

    private:
        WindowSpot m_Natural{}, m_Given{};
        bool m_Moved = false;
    };

    // The equipment window's owner (ctor RVA 0x131940, draw 0x132F60) places its figures once, as number objects of
    // kNumberStride bytes with an int16 x at +4 and y at +6: Attack, Defense and the 8 resistances at +0x88, and the
    // 16 slots' counts at +0x1CC. Its layout is the base one, so a move leaves them where they were.
    struct NumberRun
    {
        uint32_t at;
        uint32_t count;
    };
    inline constexpr NumberRun kEquipNumbers[] = {{0x88, 10}, {0x1CC, 16}};
    constexpr uint32_t kNumberStride = 0x20, kNumberX = 4, kNumberY = 6;
    // A number at x, y that is still in the window's old place, from at for width by height, moves with it to to;
    // one the game already placed elsewhere, or never placed (at 0, 0), stays.
    WindowSpot MovedNumber(WindowSpot number, WindowSpot at, int width, int height, WindowSpot to);
    // Where the game had a window and where HeadsUp puts it.
    struct WindowCourse
    {
        WindowSpot origin, to;
        bool operator==(const WindowCourse&) const = default;
    };
    // Where each moved window came from and went, so every one moves by the same amount and keeps its place beside
    // the others: a window that is not where HeadsUp put it was put there by the game, and moves from there. At most
    // kMaxWindowKeys windows, the oldest forgotten first; nothing is allocated.
    class WindowPlacements
    {
    public:
        // Where to move the window at mcd, now at now and width by height, or none when it is where it should be: dx
        // over and dy down (up when negative) from where the game put it, kept on the screen. A window moved down
        // never goes up, however tall it is.
        std::optional<WindowSpot> PlaceFor(uint32_t mcd, const WindowKey& key, WindowSpot now, int width, int height,
            int dx, int dy, int screenRight, int screenBottom);
        // The game moved the window at mcd to from and HeadsUp moves it on, dx over and dy down, as PlaceFor would:
        // where it goes.
        WindowSpot Moved(uint32_t mcd, const WindowKey& key, WindowSpot from, int width, int height, int dx, int dy,
            int screenRight, int screenBottom);
        // Where the game put the window at mcd, now at now: where HeadsUp moved it from, or now when it is not.
        WindowSpot OriginOf(uint32_t mcd, const WindowKey& key, WindowSpot now) const;
        // The course of the window at mcd, now at now: its last while it stands at either end (moved, or not moved
        // yet), else now for both.
        WindowCourse CourseOf(uint32_t mcd, const WindowKey& key, WindowSpot now) const;
        // The frame PlaceFor stamps the windows it sees with from now on.
        void SetFrame(uint32_t frame);
        // Whether this window's owner places it itself: it was back where the game had it right after HeadsUp moved
        // it, kBounces times with at most kBounceFrames between, as no page change or relayout does. HeadsUp's move
        // of such a window must leave kMcdAsked as the owner set it, or the two move it back and forth for good.
        bool PutsItselfBack(const WindowKey& key) const { return m_SelfPlaced.Has(key); }
        static constexpr int kBounces           = 3;
        static constexpr uint32_t kBounceFrames = 2;

        struct Placed
        {
            uint32_t mcd = 0;
            WindowKey key{};
            WindowSpot from{}, to{};
            uint32_t frame = 0; // the last frame PlaceFor saw it
            uint32_t undone = 0; // the last frame it was found back where the game had it
            int bounces     = 0; // how many times running
        };
        // The windows HeadsUp moved that drew at frame since or later: to put back from to to from.
        std::vector<Placed> MovedSince(uint32_t since) const;

    private:
        // The window's slot, and whether it is new: a new one takes the oldest's, with from and to at now.
        std::pair<Placed*, bool> Slot(uint32_t mcd, const WindowKey& key, WindowSpot now);
        WindowSpot Place(Placed& placed, int width, int height, int dx, int dy, int screenRight, int screenBottom);

        std::array<Placed, kMaxWindowKeys> m_Placed{};
        size_t m_Next    = 0; // the slot a new window takes
        uint32_t m_Frame = 0;
        WindowKeyList m_SelfPlaced;
    };

    // Where the game meant a window it moves to go: asked, but for the top HeadsUp put it at or means to (placed), which
    // was worked out from there (a slide sideways, or a place beside a window already moved) and so is origin's.
    WindowSpot GameMeant(WindowSpot asked, WindowSpot placed, WindowSpot origin);

    // The game's top strip keeps its two strings in one text class (constructor RVA 0x220FD0): four levels of buffer,
    // the highest non-empty one shown. kStripShown points into the shown buffer, 0 while nothing is shown; kStripBusy is
    // non-zero while the help window shows its busy shape instead of text; kStripLevel is the shown level.
    constexpr uint32_t kStripShown = 0x48, kStripBusy = 0x64, kStripLevel = 0x70;
    // Where the text is drawn, in the menu's resolution: two int32s, x then y. The help line's follows its window; the
    // title's is set without regard to where its window is (seen 2026-10-12: at 20, 24 with the window moved down).
    constexpr uint32_t kStripTextSpot = 0x58;
    constexpr uint32_t kStripBuffers = 0x74, kStripStride = 0xCB, kStripBufferBytes = 0xCA, kStripLevels = 4;
    constexpr uint32_t kStripObjectBytes = kStripBuffers + kStripLevels * kStripStride; // where the scroll state starts

    enum class StripWindow : uint8_t
    {
        Help,  // "menu    helpwind": the help line
        Title, // "menu    titlewin": the caption
    };
    struct StripSites
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t helpSlot = 0, titleSlot = 0; // where each owner's address is kept, as the running client holds them
        uint32_t helpText = 0, titleText = 0; // the text object's offset in its owner
    };
    // From the menu catalog's records in data and the setters in text, each checked against the other.
    StripSites LocateStripText(const ImageSection& text, const ImageSection& data);
    // Whether a window's 16-byte name is that strip window's.
    bool IsStripWindow(const char* name, StripWindow window);
    // The client's connection readout reads three int32s at kNetCounters in its network object, a global pointer
    // that is 0 until a session starts: bytes received a second and bytes sent a second, each averaged over the last
    // 3 seconds, and a meter from 0 to 100 that stays full while anything arrives within 10 seconds.
    constexpr uint32_t kNetCounters = 0x4638;
    // A global found in the client's code: its address in the running client, as the code holds it.
    struct GlobalSite
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t global       = 0;
    };
    GlobalSite LocateNetStats(const ImageSection& text);

    // The client keeps the zone's weather as a uint16 Weather id in a global, which its weather effects read with
    // mov ax,[global]; cmp ax,4; jb; cmp ax,20.
    GlobalSite LocateWeather(const ImageSection& text);

    // The client's getter of its config values (int32_t __cdecl get(int32_t key), -1 for none), as Ashita's config
    // addon finds it: the first of the two routines of its bytes. Key 18 is Config > Windows > Shared > Window Type.
    struct ConfigGetSite
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t entry        = 0; // RVA
    };
    ConfigGetSite LocateConfigGet(const ImageSection& text);
    constexpr int32_t kWindowTypeConfig = 18;
    // Key 19 is Config > Damage Display: 0 in the log only, 1 popups and the log, 2 popups only.
    constexpr int32_t kDamageDisplayConfig = 19, kDamageInLogOnly = 0;

    // The routine behind <pos> (const char* __cdecl (uint8_t checked), pass 0): "(H-8)", "(?-?)" without a map, or null
    // with no zone or actor. It calls the floor routine on [zoneMap] without checking it for null.
    struct PosTextSite
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t entry        = 0; // RVA
        uint32_t zoneMap      = 0; // the zone map global's address, as the code holds it
    };
    PosTextSite LocatePosText(const ImageSection& text);

    // Where the client keeps the search server's address (4 bytes as they go on the wire) and its uint16 port, filled
    // in at login from the lobby: the two its search client's setup clears, side by side.
    struct SearchAddressSite
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t address = 0, port = 0; // in the running client, as the code holds them
    };
    SearchAddressSite LocateSearchAddress(const ImageSection& text);

    struct NetCounters
    {
        int32_t received = 0, sent = 0, health = 0;
        bool operator==(const NetCounters&) const = default;
    };
    constexpr int32_t kFullHealth = 100;
    constexpr int32_t kMaxRate    = 1000000; // bytes a second, far past what the game sends
    // The three as read; nothing when they cannot be the client's, as when the object is not what HeadsUp expects.
    std::optional<NetCounters> CountersFrom(int32_t received, int32_t sent, int32_t health);

    // While either is above 0 the game's Network window takes turns between its readout and PlayOnline's envelope and
    // messenger, each with its count beside it. They are uint16s in an object a global points to (0 before a
    // session): the messenger's (messages and friend requests waiting) at +0x0A, the envelope's at +0x0E.
    constexpr uint32_t kPlayOnlineMessages = 0x0A, kPlayOnlineMail = 0x0E;
    constexpr int kMostPlayOnlineMessages  = 200; // the most the window shows
    struct PlayOnlineCounts
    {
        int messages = 0, mail = 0;
        bool operator==(const PlayOnlineCounts&) const = default;
    };
    PlayOnlineCounts PlayOnlineFrom(uint16_t messages, uint16_t mail);
    // From the window's getters of the two: mov eax,[global]; test eax,eax; je; mov ax,[eax+0Eh] (and +0Ah).
    GlobalSite LocatePlayOnline(const ImageSection& text);

    // The fish packet (0x115) makes two records the first time and keeps their pointers in two globals, which the fight
    // frees and zeroes a few seconds after it ends: the global of the second, the fish's. Its stamina when full, now
    // and as its bar draws it are dwords at kFishFullStamina, kFishStamina and kFishDrawnStamina.
    GlobalSite LocateFish(const ImageSection& text);
    constexpr uint32_t kFishFullStamina = 0x00, kFishStamina = 0x04, kFishDrawnStamina = 0x08;

    // The one call that draws a combat popup's text (a damage or recovery number, or ':' for the Miss picture) from
    // its particle's draw: cdecl (place, text, ARGB color, float scale[2], 0.1f), popped by the caller. The text is
    // the particle's own, at kCombatTextOffset. RVAs of the five-byte call and of the routine.
    struct CombatTextSite
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t call = 0, draw = 0;
    };
    constexpr uint32_t kCombatTextOffset = 0x198, kCombatTextArgumentBytes = 20;
    CombatTextSite LocateCombatText(const ImageSection& text);

    // The three calls in a combat popup's start (0x9E090, once per message as its hit lands) that tie each popup to
    // its message, RVAs of each five-byte call and of its routine. The decision: cdecl (actor, target, message, 1,
    // uint8_t* kind), the actor and target each an index then an id, returning 0 to pop. The color: cdecl (class),
    // called once the effect is started, with the new task in esi, and its class from cdecl (actor index, target
    // index, message) just before; the start then puts the value at kPopupTaskValue in the task and the color, with
    // no alpha, at kPopupTaskColor. The particle's build: thiscall (particle, generator), whose task is at
    // kPopupGeneratorTask.
    struct PopupTieSites
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t decisionCall = 0, decision = 0, colorCall = 0, color = 0, colorClass = 0, particleCall = 0, particleBuild = 0;
    };
    constexpr uint32_t kPopupGeneratorTask = 0x64, kPopupTaskValue = 0xA8, kPopupTaskColor = 0xA4;
    // The popup's start keeps the message's value in its frame four words past the actor's index and id it passes the
    // decision (0x9E1A1 to 0x9E1CA).
    constexpr size_t kPopupDecisionValue = 4;
    PopupTieSites LocatePopupTies(const ImageSection& text);

    // The game's three popup effects, by the kind its decision writes less one: damage, recovery and Miss. Each
    // handle is the address, in the running client as the code holds it, of a pointer to a pointer to the effect;
    // the start, an RVA, is thiscall (effect, actor, target, 0, 0) with the actor's and target's objects (Ashita's
    // actor pointers), returning the new task.
    constexpr size_t kPopupEffectCount = 3;
    struct PopupEffectSites
    {
        LocateProblem problem = LocateProblem::None;
        std::array<uint32_t, kPopupEffectCount> handles{};
        uint32_t start = 0;
    };
    PopupEffectSites LocatePopupEffects(const ImageSection& text);

    // The three calls that start each popup as soon as its action is parsed, RVAs of each five-byte call and of its
    // routine. The parse of the action packet (0x028): thiscall (action, packet bits), returning the action or 0, its
    // record at kActionRecord. The chat line's decision in a popup's start: the routine decision is, cdecl, with 0 for
    // the line. The show of an action's next target record: cdecl (action, record number, slot 0), the popup's start.
    // In the record, kRecordTargetCount (a signed word) target records of kTargetSize bytes start at the pointer at
    // kRecordTargets; nothing of the game reads or writes the two bytes at kTargetEarlyMark in each. The game shows at
    // most kMostTargets of them.
    struct PopupEarlySites
    {
        LocateProblem problem = LocateProblem::None;
        uint32_t parseCall = 0, parse = 0, lineCall = 0, showNextCall = 0, show = 0;
    };
    constexpr uint32_t kActionRecord = 0x0C, kRecordTargetCount = 0x1C, kRecordTargets = 0x20, kTargetSize = 0x34,
                       kTargetEarlyMark = 0x32, kMostTargets = 0x40;
    // The record's actor's server id (0x18C8A8 checks it), and a target record's slot 0 message, as parsed (0x9E1D1).
    constexpr uint32_t kRecordActorId = 0x08, kTargetMessage = 0x18;
    PopupEarlySites LocatePopupEarly(const ImageSection& text, uint32_t decision);
}
