#include "menu_nav.h"
#include "test.h"

#include <optional>
#include <vector>

using namespace headsup;

namespace
{
    // A list of four entries (the last scrolled out of view), three buttons to its right, and a second list past them
    // whose first entry is scrolled out of view.
    enum : size_t
    {
        kEntry0,
        kEntry1,
        kEntry2,
        kEntry3,
        kButton0,
        kButton1,
        kButton2,
        kOtherHidden,
        kOtherShown,
    };
    const std::vector<NavBox> kWindow{
        {0, 0, 100, 20, 0},
        {0, 25, 100, 45, 0},
        {0, 50, 100, 70, 0},
        {0, 75, 100, 95, 0, false},
        {120, 0, 200, 20},
        {120, 30, 200, 50},
        {120, 68, 200, 88},
        {220, 0, 300, 20, 1, false},
        {220, 25, 300, 45, 1},
    };
}

TEST(down_and_up_step_through_a_list_and_stop_at_its_ends)
{
    CHECK(NextFocus(kWindow, kEntry0, MenuAction::Down) == kEntry1);
    CHECK(NextFocus(kWindow, kEntry1, MenuAction::Up) == kEntry0);
    // Its own entries scrolled out of view are still reached: the list scrolls to them.
    CHECK(NextFocus(kWindow, kEntry2, MenuAction::Down) == kEntry3);
    // Nothing is past its ends.
    CHECK(!NextFocus(kWindow, kEntry3, MenuAction::Down));
    CHECK(!NextFocus(kWindow, kEntry0, MenuAction::Up));
}

TEST(past_a_lists_end_the_move_goes_to_what_lies_past_the_list_itself)
{
    // A list from 0 to 200 of two entries, a button beside its second entry and one under the list.
    const std::vector<NavBox> boxes{{0, 0, 100, 20, 0, true, 0, 200}, {0, 25, 100, 45, 0, true, 0, 200}, {120, 50, 200, 70}, {0, 220, 100, 240},
        {0, -40, 100, -20}};
    CHECK(NextFocus(boxes, 1, MenuAction::Down) == size_t{3});
    CHECK(NextFocus(boxes, 0, MenuAction::Up) == size_t{4});
}

TEST(a_list_of_one_entry_moves_past_it_both_ways)
{
    const std::vector<NavBox> boxes{{0, 0, 100, 20, 0}, {0, 40, 100, 60}};
    CHECK(NextFocus(boxes, 0, MenuAction::Down) == size_t{1});
    CHECK(!NextFocus(boxes, 0, MenuAction::Up));
}

TEST(right_from_a_list_entry_picks_the_button_nearest_it_up_and_down)
{
    CHECK(NextFocus(kWindow, kEntry0, MenuAction::Right) == kButton0);
    // Entry 1's middle (35) is 25 from button 0's (10) and 5 from button 1's (40).
    CHECK(NextFocus(kWindow, kEntry1, MenuAction::Right) == kButton1);
    CHECK(NextFocus(kWindow, kEntry2, MenuAction::Right) == kButton2);
}

TEST(left_from_a_button_goes_back_into_the_list_beside_it)
{
    CHECK(NextFocus(kWindow, kButton0, MenuAction::Left) == kEntry0);
    CHECK(NextFocus(kWindow, kButton2, MenuAction::Left) == kEntry2);
}

TEST(another_lists_entries_out_of_view_are_skipped)
{
    // Button 0 lines up with the second list's first entry, which is scrolled away: its second entry is taken.
    CHECK(NextFocus(kWindow, kButton0, MenuAction::Right) == kOtherShown);
    // From button 2, the first list's last entry lines up best, but it is out of view.
    CHECK(NextFocus(kWindow, kButton2, MenuAction::Left) == kEntry2);
}

TEST(buttons_step_up_and_down_their_column)
{
    CHECK(NextFocus(kWindow, kButton0, MenuAction::Down) == kButton1);
    CHECK(NextFocus(kWindow, kButton2, MenuAction::Up) == kButton1);
}

TEST(nothing_that_way_moves_nowhere)
{
    CHECK(!NextFocus(kWindow, kButton0, MenuAction::Up));
    CHECK(!NextFocus(kWindow, kOtherShown, MenuAction::Right));
    CHECK(!NextFocus(kWindow, kEntry0, MenuAction::Left));
    CHECK(!NextFocus(kWindow, kEntry0, MenuAction::Confirm));
}

TEST(up_and_down_take_the_nearest_box_over_or_under_it_however_wide)
{
    // A search bar across the window just over a narrow list's entry, and a tab further up in line with the entry.
    const std::vector<NavBox> boxes{{0, 100, 50, 120}, {0, 60, 400, 80}, {0, 0, 60, 20}};
    CHECK(NextFocus(boxes, 0, MenuAction::Up) == size_t{1});
    // Of two as near that both reach over it, the one whose middle is nearer its own wins.
    const std::vector<NavBox> two{{100, 100, 150, 120}, {0, 60, 140, 80}, {110, 60, 400, 80}};
    CHECK(NextFocus(two, 0, MenuAction::Up) == size_t{1});
}

TEST(only_a_box_wholly_past_the_edge_counts)
{
    // The second box starts inside the first: it is not to its right.
    const std::vector<NavBox> boxes{{0, 0, 20, 20}, {10, 0, 40, 20}};
    CHECK(!NextFocus(boxes, 0, MenuAction::Right));
}

TEST(being_in_line_counts_for_more_than_being_near)
{
    // Lined up 80 px away, against 10 px away but 60 px off the line: lined up wins, as long as a pixel across counts
    // for more than 80 / 70 of one along.
    const std::vector<NavBox> boxes{{0, 0, 20, 20}, {100, 0, 120, 20}, {30, 60, 50, 80}};
    CHECK(NextFocus(boxes, 0, MenuAction::Right) == size_t{1});
    // Equally in line, the nearer wins.
    const std::vector<NavBox> row{{0, 0, 20, 20}, {100, 0, 120, 20}, {50, 0, 70, 20}};
    CHECK(NextFocus(row, 0, MenuAction::Right) == size_t{2});
}

namespace
{
    // As Ashita hands them over: Windows' virtual keys, XInput's button bits by their place (the d-pad 0 to 3, the
    // bumpers 8 and 9, A 12, B 13, X 14) and its left stick as 18 (across) and 19 (up), DirectInput's DIJOYSTATE
    // offsets (the hat at 32 in hundredths of a degree, centred 0xFFFF; button n at 48 + n, down 0x80).
    MenuEvent Key(uint32_t vk, bool down = true) { return {InputSource::Keyboard, vk, down ? 1 : 0}; }
    MenuEvent Pad(uint32_t button, int32_t state) { return {InputSource::XInput, button, state}; }
    MenuEvent Hat(int32_t hundredths) { return {InputSource::DirectInput, 32, hundredths}; }
    MenuEvent DirectButton(uint32_t n, bool down) { return {InputSource::DirectInput, 48 + n, down ? 0x80 : 0}; }
    constexpr int32_t kHatCentred = 0xFFFF;
}

TEST(the_arrows_enter_and_escape_are_the_windows_keys)
{
    MenuInput input;
    CHECK(input.Feed(Key(0x26), 0.0) == MenuAction::Up);
    CHECK(input.Feed(Key(0x28), 0.0) == MenuAction::Down);
    CHECK(input.Feed(Key(0x25), 0.0) == MenuAction::Left);
    CHECK(input.Feed(Key(0x27), 0.0) == MenuAction::Right);
    CHECK(input.Feed(Key(0x0D), 0.0) == MenuAction::Confirm);
    CHECK(input.Feed(Key(0x1B), 0.0) == MenuAction::Cancel);
    CHECK(input.Feed(Key(0x27, false), 0.0) == MenuAction::None);
    CHECK(input.Feed(Key('A'), 0.0) == MenuAction::None);
    CHECK(input.Due(10.0) == MenuAction::None);
}

namespace
{
    // Moves made over one second of holding a direction: what Feed gives for each of the events, sent every
    // eventEvery seconds from 0 (a key's Windows repeats, or one press), plus what Due gives each millisecond.
    int MovesInASecond(const MenuRepeat& repeat, const MenuEvent& event, double eventEvery)
    {
        MenuInput input;
        int moves         = 0;
        double nextEvent  = 0.0;
        for (int ms = 0; ms <= 950; ++ms)
        {
            const double now = ms / 1000.0;
            if (now >= nextEvent)
            {
                moves += input.Feed(event, now, repeat) != MenuAction::None;
                nextEvent += eventEvery;
            }
            moves += input.Due(now, repeat) != MenuAction::None;
        }
        return moves;
    }

    // The first move at once, then one at the delay and one every interval after it, within the 0.95 s held.
    int Expected(const MenuRepeat& repeat) { return 2 + static_cast<int>((0.95 - repeat.delay) / repeat.interval); }
}

TEST(a_held_arrow_key_moves_as_a_held_dpad_does_whatever_windows_repeats)
{
    const MenuRepeat standard;
    CHECK_EQ(MovesInASecond(standard, Key(0x28), 1.0 / 30.0), Expected(standard));
    CHECK_EQ(MovesInASecond(standard, Pad(1, 1), 10.0), Expected(standard));
    const MenuRepeat quick{0.25, 0.06};
    CHECK_EQ(MovesInASecond(quick, Key(0x28), 1.0 / 30.0), Expected(quick));
    CHECK_EQ(MovesInASecond(quick, Hat(18000), 10.0), Expected(quick));
}

TEST(a_second_arrow_key_takes_over_the_hold_and_letting_go_of_it_stops_it)
{
    MenuInput input;
    CHECK(input.Feed(Key(0x28), 0.0) == MenuAction::Down);
    CHECK(input.Feed(Key(0x28), 0.05) == MenuAction::None); // Windows' repeat
    CHECK(input.Feed(Key(0x26), 0.2) == MenuAction::Up);
    CHECK(input.Feed(Key(0x28, false), 0.3) == MenuAction::None);
    CHECK(input.Due(0.2 + kPadRepeatDelay) == MenuAction::Up);
    CHECK(input.Feed(Key(0x26, false), 0.7) == MenuAction::None);
    CHECK(input.Due(5.0) == MenuAction::None);
}

TEST(xinput_a_b_and_the_bumpers_confirm_cancel_and_change_tabs)
{
    MenuInput input;
    CHECK(input.Feed(Pad(12, 1), 0.0) == MenuAction::Confirm);
    CHECK(input.Feed(Pad(12, 0), 0.0) == MenuAction::None);
    CHECK(input.Feed(Pad(13, 1), 0.0) == MenuAction::Cancel);
    CHECK(input.Feed(Pad(8, 1), 0.0) == MenuAction::TabLeft);
    CHECK(input.Feed(Pad(9, 1), 0.0) == MenuAction::TabRight);
    CHECK(input.Feed(Pad(14, 1), 0.0) == MenuAction::None);
    CHECK(input.Due(10.0) == MenuAction::None);
}

// A trigger tells how far it is pulled at each change, 0 to 255; past 30 it is down. Held, it pages again at the page
// pace, not the arrows'.
TEST(a_held_trigger_pages_at_once_then_again_at_the_page_pace_until_let_go)
{
    MenuRepeat repeat;
    repeat.pageDelay    = 0.5;
    repeat.pageInterval = 0.25;
    MenuInput input;
    CHECK(input.Feed(Pad(16, 20), 0.0, repeat) == MenuAction::None);
    CHECK(input.Feed(Pad(16, 120), 0.0, repeat) == MenuAction::PageUp);
    CHECK(input.Feed(Pad(16, 255), 0.1, repeat) == MenuAction::None); // pulled further, still the same hold
    CHECK(input.Due(0.49, repeat) == MenuAction::None);
    CHECK(input.Due(0.5, repeat) == MenuAction::PageUp);
    CHECK(input.Due(0.74, repeat) == MenuAction::None);
    CHECK(input.Due(0.75, repeat) == MenuAction::PageUp);
    CHECK(input.Feed(Pad(16, 0), 0.8, repeat) == MenuAction::None);
    CHECK(input.Due(10.0, repeat) == MenuAction::None);
    CHECK(input.Feed(Pad(17, 255), 11.0, repeat) == MenuAction::PageDown);
    CHECK(input.Due(11.5, repeat) == MenuAction::PageDown);
    CHECK(input.Feed(Pad(17, 0), 11.6, repeat) == MenuAction::None);
    // A DirectInput pad's buttons 6 and 7, as its L2 and R2 are as a rule.
    CHECK(input.Feed(DirectButton(6, true), 20.0, repeat) == MenuAction::PageUp);
    CHECK(input.Due(20.5, repeat) == MenuAction::PageUp);
    CHECK(input.Feed(DirectButton(6, false), 20.6, repeat) == MenuAction::None);
    CHECK(input.Feed(DirectButton(7, true), 21.0, repeat) == MenuAction::PageDown);
    CHECK(input.Feed(DirectButton(7, false), 21.1, repeat) == MenuAction::None);
    CHECK(input.Due(30.0, repeat) == MenuAction::None);
}

TEST(a_page_moves_by_the_rows_shown_and_stops_at_the_lists_ends)
{
    CHECK_EQ(PagedTo(0, 30, 12, true), size_t{12});
    CHECK_EQ(PagedTo(12, 30, 12, true), size_t{24});
    CHECK_EQ(PagedTo(25, 30, 12, true), size_t{29});
    CHECK_EQ(PagedTo(29, 30, 12, true), size_t{29});
    CHECK_EQ(PagedTo(5, 30, 12, false), size_t{0});
    CHECK_EQ(PagedTo(20, 30, 12, false), size_t{8});
    CHECK_EQ(PagedTo(0, 3, 12, true), size_t{2});
    CHECK_EQ(PagedTo(2, 3, 12, false), size_t{0});
}

TEST(a_held_dpad_moves_at_once_then_repeats_after_the_delay)
{
    MenuInput input;
    CHECK(input.Feed(Pad(1, 1), 5.0) == MenuAction::Down);
    CHECK(input.Due(5.0) == MenuAction::None);
    CHECK(input.Due(5.0 + kPadRepeatDelay - 0.01) == MenuAction::None);
    const double first = 5.0 + kPadRepeatDelay;
    CHECK(input.Due(first) == MenuAction::Down);
    CHECK(input.Due(first) == MenuAction::None);
    CHECK(input.Due(first + kPadRepeatInterval - 0.01) == MenuAction::None);
    CHECK(input.Due(first + kPadRepeatInterval) == MenuAction::Down);
    // Let go, it stops.
    CHECK(input.Feed(Pad(1, 0), first + kPadRepeatInterval) == MenuAction::None);
    CHECK(input.Due(first + 10.0) == MenuAction::None);
}

TEST(the_last_dpad_direction_pressed_is_the_one_held)
{
    MenuInput input;
    CHECK(input.Feed(Pad(0, 1), 0.0) == MenuAction::Up);
    CHECK(input.Feed(Pad(3, 1), 0.2) == MenuAction::Right);
    // Up let go while Right is held: Right goes on, its delay counted from its own press.
    CHECK(input.Feed(Pad(0, 0), 0.3) == MenuAction::None);
    CHECK(input.Due(0.2 + kPadRepeatDelay) == MenuAction::Right);
    CHECK(input.Feed(Pad(3, 0), 1.0) == MenuAction::None);
    CHECK(input.Due(5.0) == MenuAction::None);
}

TEST(the_left_stick_moves_nothing_and_is_left_to_the_game)
{
    MenuInput input;
    CHECK(input.Feed(Pad(19, 32767), 0.0) == MenuAction::None);
    CHECK(input.Feed(Pad(18, -32768), 0.1) == MenuAction::None);
    CHECK(input.Due(10.0) == MenuAction::None);
    InputTaken taken;
    CHECK(!taken.Keep(Pad(18, 32767), true));
    CHECK(!taken.Keep(Pad(19, 0), true));
}

TEST(a_directinput_hat_moves_by_its_angle_and_a_diagonal_stops_it)
{
    MenuInput input;
    CHECK(input.Feed(Hat(0), 0.0) == MenuAction::Up);
    CHECK(input.Feed(Hat(0), 0.1) == MenuAction::None);
    CHECK(input.Feed(Hat(9000), 0.2) == MenuAction::Right);
    CHECK(input.Feed(Hat(4500), 0.3) == MenuAction::None);
    CHECK(input.Due(5.0) == MenuAction::None);
    CHECK(input.Feed(Hat(18000), 6.0) == MenuAction::Down);
    CHECK(input.Due(6.0 + kPadRepeatDelay) == MenuAction::Down);
    CHECK(input.Feed(Hat(kHatCentred), 7.0) == MenuAction::None);
    CHECK(input.Due(8.0) == MenuAction::None);
    // Some drivers give the centre as -1 in all 32 bits.
    CHECK(input.Feed(Hat(27000), 9.0) == MenuAction::Left);
    CHECK(input.Feed(Hat(-1), 9.1) == MenuAction::None);
    CHECK(input.Due(20.0) == MenuAction::None);
}

TEST(directinput_buttons_follow_the_games_own_defaults_until_the_player_sets_them)
{
    // The game's config tool sets DirectInput's Confirm to button 1 and Cancel to 2 (padsin000's slots 7 and 5).
    MenuInput input;
    CHECK(input.Feed(DirectButton(1, true), 0.0) == MenuAction::Confirm);
    CHECK(input.Feed(DirectButton(1, false), 0.0) == MenuAction::None);
    CHECK(input.Feed(DirectButton(2, true), 0.0) == MenuAction::Cancel);
    CHECK(input.Feed(DirectButton(4, true), 0.0) == MenuAction::TabLeft);
    CHECK(input.Feed(DirectButton(5, true), 0.0) == MenuAction::TabRight);
    CHECK(input.Feed(DirectButton(0, true), 0.0) == MenuAction::None);
}

namespace
{
    // padsin000 as the launcher writes it for an XInput pad: slot 5 (Cancel) the game's 0, its B; slot 7 (Confirm) 3,
    // its A. The game numbers XInput's buttons B 0, X 1, Y 2, A 3, LB 8, LT 9, RB 11, RT 12.
    constexpr const char* kXInputPadsin = "8,9,13,12,10,0,1,3,2,15,-1,-1,14,-33,-33,32,32,-36,-36,35,35,6,7,5,4,11,-1,-1,-1,-1,-1,-1";
    // The same with Confirm and Cancel swapped.
    constexpr const char* kSwappedPadsin = "8,9,13,12,10,3,1,0,2,15,-1,-1,14,-33,-33,32,32,-36,-36,35,35,6,7,5,4,11,-1,-1,-1,-1,-1,-1";
}

TEST(the_pads_confirm_and_cancel_are_the_buttons_the_player_set_for_the_game)
{
    MenuInput as(PadBindingsFrom(kXInputPadsin));
    CHECK(as.Feed(Pad(12, 1), 0.0) == MenuAction::Confirm);
    CHECK(as.Feed(Pad(13, 1), 0.0) == MenuAction::Cancel);
    MenuInput swapped(PadBindingsFrom(kSwappedPadsin));
    CHECK(swapped.Feed(Pad(13, 1), 0.0) == MenuAction::Confirm);
    CHECK(swapped.Feed(Pad(12, 1), 0.0) == MenuAction::Cancel);
    // A DirectInput pad's numbers are its buttons' own.
    MenuInput direct(PadBindingsFrom(kSwappedPadsin));
    CHECK(direct.Feed(DirectButton(0, true), 0.0) == MenuAction::Confirm);
    CHECK(direct.Feed(DirectButton(3, true), 0.0) == MenuAction::Cancel);
}

TEST(a_trigger_set_as_confirm_confirms_once_each_pull)
{
    // Confirm on RT (the game's 12), Ashita's 17, which gives how far it is pulled.
    MenuInput input(PadBindingsFrom("8,9,13,12,10,0,1,12,2,15"));
    CHECK(input.Feed(Pad(17, 10), 0.0) == MenuAction::None);
    CHECK(input.Feed(Pad(17, 120), 0.0) == MenuAction::Confirm);
    CHECK(input.Feed(Pad(17, 255), 0.0) == MenuAction::None);
    CHECK(input.Feed(Pad(17, 0), 0.0) == MenuAction::None);
    CHECK(input.Feed(Pad(17, 200), 0.0) == MenuAction::Confirm);
}

TEST(a_confirm_or_cancel_left_unset_is_no_button)
{
    MenuInput input(PadBindingsFrom("8,9,13,12,10,-1,1,-1,2,15"));
    CHECK(input.Feed(Pad(12, 1), 0.0) == MenuAction::None);
    CHECK(input.Feed(Pad(13, 1), 0.0) == MenuAction::None);
}

TEST(a_padsin_that_cannot_be_read_leaves_the_games_defaults)
{
    for (const char* padsin : {"", "8,9,13", "8,9,13,12,10,x,1,y"})
    {
        MenuInput input(PadBindingsFrom(padsin));
        CHECK(input.Feed(Pad(12, 1), 0.0) == MenuAction::Confirm);
        CHECK(input.Feed(Pad(13, 1), 0.0) == MenuAction::Cancel);
        CHECK(input.Feed(DirectButton(1, true), 0.0) == MenuAction::Confirm);
    }
}

TEST(reset_lets_go_of_every_hold)
{
    MenuInput input;
    CHECK(input.Feed(Pad(2, 1), 0.0) == MenuAction::Left);
    CHECK(input.Feed(Hat(0), 0.0) == MenuAction::Up);
    input.Reset();
    CHECK(input.Due(10.0) == MenuAction::None);
}

TEST(a_release_is_kept_from_the_game_only_when_its_press_was)
{
    InputTaken taken;
    CHECK(taken.Keep(Pad(12, 1), true));
    CHECK(taken.Keep(Pad(12, 0), false)); // the window closed between: the game never saw the press
    CHECK(!taken.Keep(Pad(13, 1), false));
    CHECK(!taken.Keep(Pad(13, 0), true)); // the window opened between: the game saw the press
    // Windows' repeats of a key held from before the window opened go on to the game, and so does its release.
    CHECK(!taken.Keep(Key(0x28), false));
    CHECK(!taken.Keep(Key(0x28), true));
    CHECK(!taken.Keep(Key(0x28, false), true));
    // A hat turned from one way to another is still the one press.
    CHECK(taken.Keep(Hat(0), true));
    CHECK(taken.Keep(Hat(9000), false));
    CHECK(taken.Keep(Hat(kHatCentred), false));
    CHECK(!taken.Keep(Hat(0), false));
}

// Ashita hands a pad's change on to every callback after HeadsUp's, an addon's among them, with only a flag saying it
// was blocked, which some addons never read: a change kept from the game reaches them as a release.
TEST(a_pad_change_the_windows_keep_reaches_whatever_reads_it_after_them_as_a_release)
{
    InputTaken taken;
    MenuEvent bumper = Pad(9, 1);
    CHECK(taken.Take(bumper, true));
    CHECK_EQ(bumper.value, 0);
    MenuEvent let = Pad(9, 0);
    CHECK(taken.Take(let, true));
    CHECK_EQ(let.value, 0);
    // DIDEVICEOBJECTDATA's dwData: a button is up with its top bit clear, a hat centred at -1.
    MenuEvent button = DirectButton(4, true);
    CHECK(taken.Take(button, true));
    CHECK_EQ(button.value, 0);
    MenuEvent hat = Hat(9000);
    CHECK(taken.Take(hat, true));
    CHECK_EQ(hat.value, -1);
    // With no window open, or for what the windows leave alone, it stays as it was.
    MenuEvent closed = Pad(8, 1);
    CHECK(!taken.Take(closed, false));
    CHECK_EQ(closed.value, 1);
    MenuEvent stick = Pad(18, 32767);
    CHECK(!taken.Take(stick, true));
    CHECK_EQ(stick.value, 32767);
}

TEST(a_trigger_pulled_while_a_window_is_open_is_kept_from_the_game_with_its_release)
{
    InputTaken taken;
    CHECK(!taken.Keep(Pad(17, 10), true)); // not pulled past its press yet
    CHECK(taken.Keep(Pad(17, 200), true));
    CHECK(taken.Keep(Pad(17, 255), true));
    CHECK(taken.Keep(Pad(17, 0), true));
    CHECK(!taken.Keep(Pad(16, 200), false));
    CHECK(!taken.Keep(Pad(16, 0), true));
}

TEST(a_key_let_go_while_its_release_went_elsewhere_is_forgotten_and_takes_nothing_with_no_window_open)
{
    InputTaken taken;
    CHECK(taken.Keep(Key(0x1B), true));
    CHECK(!taken.HoldsKeys([](uint32_t) { return false; }));
    CHECK(!taken.Keep(Key(0x1B), false));
}

TEST(the_keyboard_stays_held_from_the_game_while_a_key_kept_from_it_is_down)
{
    InputTaken taken;
    const auto allDown = [](uint32_t) { return true; };
    // Escape closed the last window as it went down: the game would read it held.
    CHECK(taken.Keep(Key(0x1B), true));
    CHECK(taken.HoldsKeys(allDown));
    CHECK(taken.Keep(Key(0x1B, false), false));
    CHECK(!taken.HoldsKeys(allDown));
    // A key the game saw go down, or a pad's button, holds nothing.
    CHECK(!taken.Keep(Key(0x0D), false));
    CHECK(taken.Keep(Pad(12, 1), true));
    CHECK(!taken.HoldsKeys(allDown));
}

TEST(while_a_window_is_open_every_pad_button_and_trigger_is_kept_but_the_sticks_and_other_keys_pass)
{
    InputTaken taken;
    for (const uint32_t button : {4u, 5u, 6u, 7u, 14u, 15u, 16u})
    {
        CHECK(taken.Keep(Pad(button, 200), true));
        CHECK(taken.Keep(Pad(button, 0), true));
    }
    CHECK(!taken.Keep(Pad(18, 32767), true)); // the left stick
    CHECK(!taken.Keep(Pad(21, -32768), true)); // the right stick
    CHECK(taken.Keep(DirectButton(3, true), true));
    CHECK(taken.Keep(DirectButton(9, true), true));
    CHECK(!taken.Keep({InputSource::DirectInput, 0, 100}, true)); // a DirectInput stick is left to the game
    CHECK(!taken.Keep(Key('A'), true)); // the keyboard is held from the game whole meanwhile
    CHECK(!taken.Keep(Pad(15, 1), false));
}

TEST(while_a_game_windows_text_box_has_the_keyboard_only_enter_and_escape_go_to_the_windows)
{
    constexpr uint32_t kEnter = 0x0D, kEscape = 0x1B, kLeft = 0x25, kDown = 0x28; // Windows' virtual keys
    for (const uint32_t key : {kEnter, kEscape, kLeft, kDown, uint32_t{'C'}})
    {
        CHECK(WindowsHearKey(key, false, false, false));  // no text box has it
        CHECK(!WindowsHearKey(key, true, false, false)); // the settings window's
        CHECK_EQ(WindowsHearKey(key, true, true, false), key == kEnter || key == kEscape);
    }
}

TEST(while_the_games_chat_line_is_open_every_key_goes_to_the_game_but_a_game_windows_box_keeps_enter_and_escape)
{
    constexpr uint32_t kEnter = 0x0D, kEscape = 0x1B, kLeft = 0x25, kDown = 0x28; // Windows' virtual keys
    for (const uint32_t key : {kEnter, kEscape, kLeft, kDown, uint32_t{'C'}})
    {
        CHECK(!WindowsHearKey(key, false, false, true));
        CHECK_EQ(WindowsHearKey(key, true, true, true), key == kEnter || key == kEscape); // clicked into after
    }
}

TEST(an_open_game_window_holds_the_keyboard_from_the_game_but_not_while_its_chat_line_is_open)
{
    CHECK(WindowsHoldKeyboard(true, false));
    CHECK(!WindowsHoldKeyboard(false, false));
    CHECK(!WindowsHoldKeyboard(true, true));
}

TEST(a_press_is_a_windows_key_or_a_pad_button_going_down_and_never_a_stick_or_a_letter)
{
    CHECK(MenuPress(Key(0x28)) && MenuPress(Key(0x0D)));
    CHECK(!MenuPress(Key(0x28, false)) && !MenuPress(Key('A')));
    CHECK(MenuPress(Pad(12, 1)) && !MenuPress(Pad(12, 0)));
    CHECK(!MenuPress(Pad(18, 32767)) && !MenuPress(Pad(19, -32768)));
    CHECK(MenuPress(Hat(9000)) && !MenuPress(Hat(kHatCentred)));
    CHECK(MenuPress(DirectButton(3, true)) && !MenuPress(DirectButton(3, false)));
}
