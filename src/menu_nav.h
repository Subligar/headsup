#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace headsup
{
    // What the player asked of HeadsUp's game windows, by key, pad or mouse.
    enum class MenuAction : uint8_t
    {
        None,
        Up,
        Down,
        Left,
        Right,
        Confirm,
        Cancel,
        TabLeft,
        TabRight,
        PageUp,
        PageDown,
    };

    constexpr int kNoList = -1;

    // A selectable element of a window, in the screen's pixels. list: which list it is an entry of, or kNoList; shown:
    // whether an entry is inside its list's scrolled view; listTop and listBottom: an entry's list's own edges, none
    // when both are 0.
    struct NavBox
    {
        float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
        int list   = kNoList;
        bool shown = true;
        float listTop = 0.0f, listBottom = 0.0f;
    };

    // The element a move goes to from current, by its index in boxes; none when nothing lies that way. Up and Down in a
    // list step through its entries in their order, and past its first or last go on from the list's own edge as from
    // any box. Anything else goes to the nearest box wholly past current's edge that way, the one nearest across
    // preferred, and never to another list's entry scrolled out of view.
    std::optional<size_t> NextFocus(std::span<const NavBox> boxes, size_t current, MenuAction move);
    // A list's entry a page from at, rows being what the list shows: held to its first and last of count.
    size_t PagedTo(size_t at, size_t count, size_t rows, bool down);

    // Where an input came from, as Ashita hands it over.
    enum class InputSource : uint8_t
    {
        Keyboard,
        XInput,
        DirectInput,
    };

    // One input: a key by its virtual-key code, value 1 down and 0 up; an XInput button or axis by Ashita's number for
    // it and its state; a DirectInput pad's offset in DIJOYSTATE and its data.
    struct MenuEvent
    {
        InputSource source = InputSource::Keyboard;
        uint32_t code      = 0;
        int32_t value      = 0;
    };

    // A held arrow or d-pad moves the selection once, then again after the delay and every interval after it, in seconds;
    // a held trigger pages so at its own pace.
    constexpr double kPadRepeatDelay    = 0.4;
    constexpr double kPadRepeatInterval = 0.1;
    constexpr double kPageRepeatDelay    = 0.4;
    constexpr double kPageRepeatInterval = 0.25;
    struct MenuRepeat
    {
        double delay = kPadRepeatDelay, interval = kPadRepeatInterval;
        double pageDelay = kPageRepeatDelay, pageInterval = kPageRepeatInterval;
    };

    // Ashita's numbers for XInput's A and B, and the DirectInput buttons the game's config tool sets for Confirm and
    // Cancel by default.
    constexpr uint32_t kPadA = 12, kPadB = 13, kDirectConfirm = 1, kDirectCancel = 2;

    // The pad buttons the player set for the game's Confirm and Cancel: an XInput button by Ashita's number for it, a
    // DirectInput button by its index; none for one left unset. By default the game's own (A and B; buttons 1 and 2).
    struct PadBindings
    {
        std::optional<uint32_t> confirm = kPadA, cancel = kPadB;
        std::optional<uint32_t> directConfirm = kDirectConfirm, directCancel = kDirectCancel;
    };
    // From padsin000, the game's pad settings in its registry key: a comma list of the button set for each of its
    // actions. A slot that cannot be read keeps its default.
    PadBindings PadBindingsFrom(std::string_view padsin);

    // A key the windows act on, a pad button or trigger, or the hat, going down: what tells the keys or the pad chose
    // something rather than the mouse.
    bool MenuPress(const MenuEvent& event);

    // What the windows keep from the game while one is open (the keys they act on, and every pad button and trigger, never
    // a stick): a key's or button's press, and its release only when its press was kept, so the game never misses the
    // release of a press it saw.
    class InputTaken
    {
    public:
        bool Keep(const MenuEvent& event, bool open);
        // Keep, and a pad's change it keeps turned into its release, as what reads it after the windows should see.
        bool Take(MenuEvent& event, bool open);
        // Forgets the keys let go whose release never came here, by whether each is down now (keyDown, by its virtual
        // key); true while a key whose press was kept is still down, as the game reads the keyboard past the callback.
        bool HoldsKeys(const std::function<bool(uint32_t)>& keyDown);

    private:
        std::map<std::pair<InputSource, uint32_t>, bool> m_Down; // the keys and buttons down: whether their press was kept
    };

    // Whether a key goes to the windows' input rather than to the text box that has the keyboard (typing) or the game's
    // chat line (chatOpen): Enter and Escape do in a game window's box (windowsBox), so they act once a press there too,
    // however long they are held.
    bool WindowsHearKey(uint32_t vk, bool typing, bool windowsBox, bool chatOpen);
    // Whether an open window holds the whole keyboard from the game's DirectInput: not while the game's chat line is
    // open, so a line begun before the window opened can be finished.
    bool WindowsHoldKeyboard(bool open, bool chatOpen);

    // The actions inputs ask for, a held arrow, d-pad or trigger repeating its move at repeat's pace, never at Windows' own.
    class MenuInput
    {
    public:
        explicit MenuInput(const PadBindings& pad = {}) : m_Bindings(pad) {}
        MenuAction Feed(const MenuEvent& event, double now, const MenuRepeat& repeat = {});
        // A held move due again by now; None when none is.
        MenuAction Due(double now, const MenuRepeat& repeat = {});
        // Lets go of every hold: no window is open to take them.
        void Reset();

    private:
        struct Hold
        {
            MenuAction move = MenuAction::None;
            double next     = 0.0;
        };
        // The move a hold makes as it changes to this one: none when it stays the same or is let go.
        static MenuAction Change(Hold& hold, MenuAction move, double now, const MenuRepeat& repeat);
        // A move or page pressed takes the hold; let go, it ends the hold if it has it.
        MenuAction Held(MenuAction action, bool down, double now, const MenuRepeat& repeat);
        // The action on a press of a code not held already, and none on its repeats or release.
        static MenuAction Once(std::set<uint32_t>& held, uint32_t code, bool down, MenuAction action);

        PadBindings m_Bindings;
        Hold m_Hold;
        std::set<uint32_t> m_Held; // XInput's buttons and triggers down, as a trigger tells how far it is pulled each change
        std::set<uint32_t> m_Keys; // Enter and Escape down
    };

    // An input as Ashita gave it and an action by name, for a developer to read.
    std::string MenuEventText(const MenuEvent& event);
    const char* MenuActionName(MenuAction action);
}
