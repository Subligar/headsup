#include "menu_window.h"
#include "bar_document.h"
#include "fonts.h"
#include "markup.h"
#include "menu_sizes.h"
#include "rml_session.h"
#include "test.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace headsup;

namespace
{
    constexpr int kLeftButton = 0, kRightButton = 1; // RmlUi's
    const MenuLook kLook{MenuTheme::Phoenix, kBarlowCondensed, kMarcellusSC, 16, 0, false, kPhoenixMenuColors, std::nullopt};

    // A bag: a list of ten items with three buttons beside it, a tab of two buttons, and a tab of words alone.
    GameWindowSpec Bag()
    {
        std::vector<GameEntry> items;
        for (int i = 1; i <= 10; ++i)
            items.push_back({{"Item " + std::to_string(i)}});
        return {"bag", "Bag",
            {{"Items", GameRowRml(GameListRml("items", items) +
                                  GameColumnRml(GameButtonRml("use", "Use") + GameButtonRml("sort", "Sort") + GameButtonRml("drop", "Drop")))},
                {"Keys", GameRowRml(GameButtonRml("key-a", "Key A") + GameButtonRml("key-b", "Key B"))},
                {"Notes", GameTextRml("Nothing yet.")}},
            GameTextRml("", "foot"), "theme", "theme-look"};
    }

    GameWindowSpec Sure(const std::string& id)
    {
        return {id, "Sure?", {{"", GameRowRml(GameButtonRml(id + "-yes", "Yes") + GameButtonRml(id + "-no", "No"))}}, "", "", ""};
    }

    struct Windows
    {
        test::RmlSession rml; // first, so the windows go before RmlUi does
        GameWindows windows;

        Windows() { windows.Update(rml.context, kLook, {}); }

        Rml::Element* Element(const std::string& window, const std::string& id)
        {
            Rml::ElementDocument* document = windows.DocumentOf(window);
            CHECK(document != nullptr);
            Rml::Element* element = document->GetElementById(id);
            CHECK(element != nullptr);
            return element;
        }
        Rml::Vector2i PointAt(const std::string& window, const std::string& id)
        {
            rml.context->Update();
            Rml::Element* element = Element(window, id);
            const Rml::Vector2f middle = element->GetAbsoluteOffset(Rml::BoxArea::Border) + element->GetBox().GetSize(Rml::BoxArea::Border) / 2.0f;
            const Rml::Vector2i at{static_cast<int>(middle.x), static_cast<int>(middle.y)};
            rml.context->ProcessMouseMove(at.x, at.y, 0);
            return at;
        }
        void Click(const std::string& window, const std::string& id, int button = kLeftButton)
        {
            PointAt(window, id);
            rml.context->ProcessMouseButtonDown(button, 0);
            rml.context->ProcessMouseButtonUp(button, 0);
        }
        void Acts(MenuAction action, int times = 1)
        {
            for (int i = 0; i < times; ++i)
                CHECK(windows.Act(action));
        }
        bool Shown(const std::string& window, const std::string& id)
        {
            rml.context->Update();
            return Element(window, id)->IsVisible(true);
        }
        // Takes an element by its middle and lets it go moved by this many pixels.
        void Drag(const std::string& window, const std::string& id, int byX, int byY) { DragFrom(PointAt(window, id), byX, byY); }
        void DragFrom(Rml::Vector2i from, int byX, int byY)
        {
            rml.context->ProcessMouseMove(from.x, from.y, 0);
            rml.context->ProcessMouseButtonDown(kLeftButton, 0);
            rml.context->ProcessMouseMove(from.x + byX / 2, from.y + byY / 2, 0);
            rml.context->ProcessMouseMove(from.x + byX, from.y + byY, 0);
            rml.context->ProcessMouseButtonUp(kLeftButton, 0);
            rml.context->Update();
        }
        Rml::Vector2f Corner(const std::string& window)
        {
            rml.context->Update();
            return windows.DocumentOf(window)->GetAbsoluteOffset(Rml::BoxArea::Border);
        }
        // Updates as time passes, until every control has eased into its look, and draws it.
        void Settle()
        {
            for (int step = 0; step < 3; ++step)
            {
                rml.context->Update();
                rml.complaints.seconds += 1.0;
            }
            rml.context->Render();
        }
    };

    // The selection's ground: the soft accent laid over a control's own ground (Phoenix 0x352325 under 0x47C55151, Aurora
    // 0x1F2B40 under 0x385EE6FF), worked out by hand.
    constexpr uint32_t kPhoenixLit = 0xFF5D3031, kAuroraLit = 0xFF2D546A;
    constexpr uint32_t kPhoenixLabel = 0xFFD9C2BE;

    bool SameColor(Rml::Colourb color, uint32_t argb)
    {
        return color.red == (argb >> 16 & 0xFF) && color.green == (argb >> 8 & 0xFF) && color.blue == (argb & 0xFF) && color.alpha == argb >> 24;
    }

    // Whether the element is drawn larger than its box: the box's corner lands inside it.
    bool DrawnLarger(Rml::Element* element)
    {
        const Rml::Vector2f at = element->GetAbsoluteOffset(Rml::BoxArea::Border), size = element->GetBox().GetSize(Rml::BoxArea::Border);
        Rml::Vector2f corner = at + size;
        return element->Project(corner) && corner.x < at.x + size.x - 0.1f && corner.y < at.y + size.y - 0.1f;
    }

    // How much wider than its element's inside a ground stands, in pixels, checking it stands about the same middle.
    float Widened(Rml::Element* element, Rml::Element* ground)
    {
        const float own = element->GetBox().GetSize(Rml::BoxArea::Padding).x, wide = ground->GetBox().GetSize(Rml::BoxArea::Border).x;
        const float middle = element->GetAbsoluteOffset(Rml::BoxArea::Padding).x + own / 2.0f;
        CHECK(std::abs(ground->GetAbsoluteOffset(Rml::BoxArea::Border).x + wide / 2.0f - middle) < 0.5f);
        return wide - own;
    }

    // What lights a selectable element and is drawn larger behind its text.
    Rml::Element* GroundOf(Rml::Element* element)
    {
        Rml::Element* ground = element->QuerySelector(std::string(".") + kGameGroundClass);
        CHECK(ground != nullptr);
        return ground;
    }

    // Whether an entry lies inside its list's view, as far as the list's padding.
    bool InView(Rml::Element* entry, Rml::Element* list)
    {
        const float top    = entry->GetAbsoluteOffset(Rml::BoxArea::Border).y;
        const float bottom = top + entry->GetBox().GetSize(Rml::BoxArea::Border).y;
        const float from   = list->GetAbsoluteOffset(Rml::BoxArea::Padding).y;
        const float to     = from + list->GetBox().GetSize(Rml::BoxArea::Padding).y;
        return top >= from - 1.0f && bottom <= to + 1.0f;
    }
}

TEST(a_window_opens_on_its_left_most_tab_with_its_first_element_selected)
{
    Windows w;
    CHECK(w.windows.Open(Bag()));
    CHECK(w.windows.AnyOpen() && w.windows.IsOpen("bag"));
    CHECK_EQ(w.windows.TabShown("bag"), size_t{0});
    CHECK_EQ(w.windows.Selected(), std::string("items-0"));
    CHECK(w.Shown("bag", "items-0") && !w.Shown("bag", "key-a"));
    CHECK(w.Element("bag", "items-0")->IsClassSet(kGameSelClass));
    // Opened again while open, it is not opened twice.
    CHECK(!w.windows.Open(Bag()));
    CHECK_EQ(w.rml.Said(), "");
}

TEST(a_window_cannot_open_before_it_has_a_context_or_under_a_parent_not_open)
{
    test::RmlSession rml;
    GameWindows windows;
    CHECK(!windows.Open(Bag()));
    windows.Update(rml.context, kLook, {});
    CHECK(!windows.Open(Sure("sure"), "bag"));
    CHECK(!windows.AnyOpen());
}

TEST(clicking_a_tab_shows_it)
{
    Windows w;
    w.windows.Open(Bag());
    w.Click("bag", std::string(kGameTabId) + "1");
    CHECK_EQ(w.windows.TabShown("bag"), size_t{1});
    CHECK(w.Shown("bag", "key-a") && !w.Shown("bag", "items-0"));
    CHECK(w.windows.TakePressed().empty());
}

TEST(the_bumpers_step_through_the_tabs_and_stop_at_the_ends)
{
    Windows w;
    w.windows.Open(Bag());
    w.Acts(MenuAction::TabLeft);
    CHECK_EQ(w.windows.TabShown("bag"), size_t{0});
    w.Acts(MenuAction::TabRight);
    CHECK_EQ(w.windows.TabShown("bag"), size_t{1});
    CHECK_EQ(w.windows.Selected(), std::string("key-a"));
    w.Acts(MenuAction::TabRight, 2);
    CHECK_EQ(w.windows.TabShown("bag"), size_t{2});
    // A tab of nothing to select selects its own tab.
    CHECK_EQ(w.windows.Selected(), std::string(kGameTabId) + "2");
    w.Acts(MenuAction::TabLeft);
    CHECK_EQ(w.windows.TabShown("bag"), size_t{1});
}

TEST(hovering_an_element_selects_it)
{
    Windows w;
    w.windows.Open(Bag());
    w.PointAt("bag", "sort");
    CHECK_EQ(w.windows.Selected(), std::string("sort"));
    CHECK(w.Element("bag", "sort")->IsClassSet(kGameSelClass) && !w.Element("bag", "items-0")->IsClassSet(kGameSelClass));
    w.PointAt("bag", "items-3");
    CHECK_EQ(w.windows.Selected(), std::string("items-3"));
}

TEST(down_through_a_list_scrolls_it_and_stops_at_its_end_with_nothing_under_it)
{
    Windows w;
    w.windows.Open(Bag());
    Rml::Element* list = w.Element("bag", "items");
    w.Acts(MenuAction::Down, 7);
    CHECK_EQ(w.windows.Selected(), std::string("items-7"));
    w.rml.context->Update();
    CHECK(list->GetScrollTop() > 0.0f);
    CHECK(InView(w.Element("bag", "items-7"), list));
    w.Acts(MenuAction::Down, 3);
    CHECK_EQ(w.windows.Selected(), std::string("items-9"));
    w.rml.context->Update();
    CHECK(InView(w.Element("bag", "items-9"), list));
    // Up from its top is the tab over it.
    w.Acts(MenuAction::Up, 9);
    CHECK_EQ(w.windows.Selected(), std::string("items-0"));
    w.Acts(MenuAction::Up);
    CHECK(w.windows.Selected().starts_with(kGameTabId));
}

namespace
{
    // Where an entry stands in its list's view, in pixels from the view's top.
    float ShownAt(Rml::Element* entry, Rml::Element* list)
    {
        return entry->GetAbsoluteOffset(Rml::BoxArea::Border).y - list->GetAbsoluteOffset(Rml::BoxArea::Padding).y;
    }
}

TEST(the_triggers_page_a_list_by_its_rows_shown_and_do_nothing_off_a_list)
{
    Windows w;
    std::vector<GameEntry> items;
    for (int i = 0; i < 30; ++i)
        items.push_back({{"Item " + std::to_string(i)}});
    constexpr int kRows = 12;
    w.windows.Open({"long", "Long", {{"", GameRowRml(GameListRml("items", items, kRows) + GameButtonRml("use", "Use"))}}, "", "", ""});
    Rml::Element* list = w.Element("long", "items");
    w.windows.Select("long", "items-0");
    w.Acts(MenuAction::PageDown);
    CHECK_EQ(w.windows.Selected(), std::string("items-12"));
    w.rml.context->Update();
    CHECK(InView(w.Element("long", "items-12"), list));
    w.Acts(MenuAction::PageDown, 2);
    CHECK_EQ(w.windows.Selected(), std::string("items-29"));
    w.windows.Select("long", "items-5");
    w.Acts(MenuAction::PageUp);
    CHECK_EQ(w.windows.Selected(), std::string("items-0"));
    w.windows.Select("long", "use");
    w.Acts(MenuAction::PageDown);
    CHECK_EQ(w.windows.Selected(), std::string("use"));
}

TEST(a_page_leaves_the_new_selection_where_the_last_one_stood_in_the_view_till_the_list_can_scroll_no_further)
{
    Windows w;
    std::vector<GameEntry> items;
    for (int i = 0; i < 30; ++i)
        items.push_back({{"Item " + std::to_string(i)}});
    constexpr int kRows = 6;
    w.windows.Open({"long", "Long", {{"", GameListRml("items", items, kRows)}}, "", "", ""});
    Rml::Element* list = w.Element("long", "items");
    w.windows.Select("long", "items-3");
    w.rml.context->Update();
    const float third = ShownAt(w.Element("long", "items-3"), list);
    w.Acts(MenuAction::PageDown);
    CHECK_EQ(w.windows.Selected(), std::string("items-9"));
    w.rml.context->Update();
    CHECK(std::abs(ShownAt(w.Element("long", "items-9"), list) - third) < 0.5f);
    w.Acts(MenuAction::PageDown);
    w.rml.context->Update();
    CHECK(std::abs(ShownAt(w.Element("long", "items-15"), list) - third) < 0.5f);
    w.Acts(MenuAction::PageUp);
    w.rml.context->Update();
    CHECK(std::abs(ShownAt(w.Element("long", "items-9"), list) - third) < 0.5f);
    // Near the end the list stops at its last rows and the selection moves down the view instead.
    w.Acts(MenuAction::PageDown, 4);
    CHECK_EQ(w.windows.Selected(), std::string("items-29"));
    w.rml.context->Update();
    CHECK(InView(w.Element("long", "items-29"), list));
}

TEST(a_held_move_stops_at_a_lists_ends_and_only_a_new_press_goes_past_them)
{
    Windows w;
    w.windows.Open(Bag());
    w.windows.Select("bag", "items-1");
    w.Acts(MenuAction::Up);
    CHECK(w.windows.Act(MenuAction::Up, true));
    CHECK_EQ(w.windows.Selected(), std::string("items-0"));
    w.windows.Select("bag", "items-8");
    CHECK(w.windows.Act(MenuAction::Down, true));
    CHECK(w.windows.Act(MenuAction::Down, true));
    CHECK_EQ(w.windows.Selected(), std::string("items-9"));
    // Off a list a held move goes on as before.
    w.windows.Select("bag", "use");
    CHECK(w.windows.Act(MenuAction::Down, true));
    CHECK_EQ(w.windows.Selected(), std::string("sort"));
    w.windows.Select("bag", "items-0");
    w.Acts(MenuAction::Up);
    CHECK(w.windows.Selected().starts_with(kGameTabId));
}

TEST(down_past_a_lists_end_goes_to_the_button_under_the_list_not_one_beside_it)
{
    Windows w;
    std::vector<GameEntry> items{{{"One"}}, {{"Two"}}};
    w.windows.Open({"short", "Short", {{"", GameColumnRml(GameRowRml(GameListRml("items", items) + GameButtonRml("beside", "Beside")) +
                                                      GameButtonRml("under", "Under"))}}, "", "", ""});
    w.windows.Select("short", "items-0");
    w.Acts(MenuAction::Down, 2);
    CHECK_EQ(w.windows.Selected(), std::string("under"));
}

TEST(an_entry_selected_as_soon_as_its_list_is_set_scrolls_into_view)
{
    Windows w;
    w.windows.Open(Bag());
    std::vector<GameEntry> rings;
    for (int i = 1; i <= 10; ++i)
        rings.push_back({{"Ring " + std::to_string(i)}});
    w.windows.SetRml("bag", "items", GameEntriesRml("items", rings));
    w.windows.Select("bag", "items-8");
    w.rml.context->Update();
    CHECK(InView(w.Element("bag", "items-8"), w.Element("bag", "items")));
}

TEST(left_and_right_go_between_a_list_and_the_buttons_nearest_up_and_down)
{
    // Entries 1.8 em tall a quarter em apart, buttons 1.6 em tall half an em apart, both from the same top: entry 0's
    // middle is nearest Use's, entry 1's Sort's, and entry 2's and every one after Drop's.
    Windows w;
    w.windows.Open(Bag());
    w.Acts(MenuAction::Right);
    CHECK_EQ(w.windows.Selected(), std::string("use"));
    w.Acts(MenuAction::Down);
    CHECK_EQ(w.windows.Selected(), std::string("sort"));
    w.Acts(MenuAction::Left);
    CHECK_EQ(w.windows.Selected(), std::string("items-1"));
    w.Acts(MenuAction::Right);
    CHECK_EQ(w.windows.Selected(), std::string("sort"));
    w.Acts(MenuAction::Left);
    w.Acts(MenuAction::Down, 2);
    w.Acts(MenuAction::Right);
    CHECK_EQ(w.windows.Selected(), std::string("drop"));
    w.Acts(MenuAction::Left);
    CHECK_EQ(w.windows.Selected(), std::string("items-2"));
    // Nothing is right of the buttons.
    w.Acts(MenuAction::Right, 2);
    CHECK_EQ(w.windows.Selected(), std::string("drop"));
}

TEST(the_arrows_reach_the_tabs_the_cog_and_the_close_button)
{
    Windows w;
    w.windows.Open(Bag());
    w.Acts(MenuAction::Right);
    w.Acts(MenuAction::Up);
    CHECK(w.windows.Selected().starts_with(kGameTabId));
    w.Acts(MenuAction::Up);
    CHECK_EQ(w.windows.Selected(), std::string(kGameCogId));
    w.Acts(MenuAction::Right);
    CHECK_EQ(w.windows.Selected(), std::string(kMenuCloseId));
    w.Acts(MenuAction::Left);
    CHECK_EQ(w.windows.Selected(), std::string(kGameCogId));
    w.Acts(MenuAction::Down);
    CHECK(w.windows.Selected().starts_with(kGameTabId));
    // Confirm on a tab shows it.
    w.Acts(MenuAction::Left);
    const std::string tab = w.windows.Selected();
    w.Acts(MenuAction::Confirm);
    CHECK_EQ(std::string(kGameTabId) + std::to_string(w.windows.TabShown("bag")), tab);
}

TEST(a_click_and_confirm_press_a_button_once_each)
{
    Windows w;
    w.windows.Open(Bag());
    w.Click("bag", "sort");
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"sort"});
    CHECK(w.windows.TakePressed().empty());
    w.Acts(MenuAction::Confirm);
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"sort"});
    // A list's entry is pressed the same way.
    w.Click("bag", "items-4");
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"items-4"});
}

TEST(the_cog_asks_for_its_windows_settings_page)
{
    Windows w;
    w.windows.Open(Bag());
    w.Click("bag", kGameCogId);
    const auto asked = w.windows.TakeSettingsAsked();
    CHECK(asked && asked->first == "theme" && asked->second == "theme-look");
    CHECK(!w.windows.TakeSettingsAsked());
    CHECK(w.windows.IsOpen("bag") && w.windows.TakePressed().empty());
}

TEST(cancel_closes_a_sub_window_first_then_its_parent)
{
    Windows w;
    w.windows.Open(Bag());
    CHECK(w.windows.Open(Sure("sure"), "bag"));
    CHECK_EQ(w.windows.Selected(), std::string("sure-yes"));
    w.Acts(MenuAction::Cancel);
    CHECK(!w.windows.IsOpen("sure") && w.windows.IsOpen("bag"));
    CHECK_EQ(w.windows.Selected(), std::string("items-0"));
    w.Acts(MenuAction::Cancel);
    CHECK(!w.windows.AnyOpen());
    CHECK(!w.windows.Act(MenuAction::Cancel));
    CHECK(!w.windows.Act(MenuAction::Down));
}

TEST(a_held_enter_or_escape_acts_once_however_often_windows_repeats_it)
{
    constexpr uint32_t kEnter = 0x0D, kEscape = 0x1B; // Windows' virtual keys
    Windows w;
    MenuInput input;
    const auto key = [&](uint32_t vk, bool down) { w.windows.Act(input.Feed({InputSource::Keyboard, vk, down ? 1 : 0}, 0.0)); };
    w.windows.Open(Bag());
    w.PointAt("bag", "drop");
    key(kEnter, true);
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"drop"});
    CHECK(w.windows.Open(Sure("sure"), "bag"));
    key(kEnter, true);
    CHECK(w.windows.TakePressed().empty() && w.windows.IsOpen("sure"));
    key(kEnter, false);
    key(kEnter, true);
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"sure-yes"});
    key(kEscape, true);
    key(kEscape, true);
    CHECK(!w.windows.IsOpen("sure") && w.windows.IsOpen("bag"));
    key(kEscape, false);
    key(kEscape, true);
    CHECK(!w.windows.AnyOpen());
}

TEST(two_windows_close_the_later_first)
{
    Windows w;
    w.windows.Open(Bag());
    w.windows.Open(Sure("other"));
    w.Acts(MenuAction::Cancel);
    CHECK(w.windows.IsOpen("bag") && !w.windows.IsOpen("other"));
}

TEST(a_sub_window_takes_the_keys_and_keeps_the_mouse_from_its_parent)
{
    Windows w;
    w.windows.Open(Bag());
    w.windows.Open(Sure("sure"), "bag");
    // The sub-window is in the middle, over the parent's middle: the parent's tabs, along its top, are clear of it.
    const std::string tab = std::string(kGameTabId) + "1";
    w.Click("bag", tab);
    CHECK(w.rml.context->GetHoverElement() == w.Element("bag", tab));
    CHECK_EQ(w.windows.TabShown("bag"), size_t{0});
    CHECK_EQ(w.windows.Selected(), std::string("sure-yes"));
    CHECK(!w.Element("bag", tab)->IsClassSet(kGameSelClass));
    // The click brought the parent no higher than its sub-window.
    w.PointAt("sure", "sure-no");
    CHECK(w.rml.context->GetHoverElement() == w.Element("sure", "sure-no"));
    w.Acts(MenuAction::Right);
    w.Acts(MenuAction::Confirm);
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"sure-no"});
}

TEST(closing_a_window_closes_its_sub_windows_but_no_other)
{
    Windows w;
    w.windows.Open(Bag());
    w.windows.Open(Sure("sure"), "bag");
    w.windows.Open(Sure("other"));
    w.windows.Close("bag");
    CHECK(!w.windows.IsOpen("bag") && !w.windows.IsOpen("sure") && w.windows.IsOpen("other"));
    w.Click("other", kMenuCloseId);
    CHECK(!w.windows.AnyOpen());
}

TEST(a_right_click_over_a_window_cancels)
{
    Windows w;
    w.windows.Open(Bag());
    w.windows.Open(Sure("sure"), "bag");
    w.Click("bag", "drop", kRightButton);
    CHECK(!w.windows.IsOpen("sure") && w.windows.IsOpen("bag"));
    CHECK(w.windows.TakePressed().empty());
    w.Click("bag", "drop", kRightButton);
    CHECK(!w.windows.AnyOpen());
}

TEST(a_windows_lists_and_search_box_take_section_rounding_its_controls_content_rounding_and_its_icon_buttons_stay_round)
{
    Windows w;
    GameWindowSpec spec = Bag();
    spec.tabs[0].rml += GameTextBoxRml("find", "Find", true) + GameTextBoxRml("note", "Note") + "<div class=\"" + kGameRoundClass +
                        "\" id=\"own\"></div>";
    w.windows.Open(spec);
    MenuLook look        = kLook;
    look.rounding        = 12;
    look.sectionRounding = 6;
    look.contentRounding = 3;
    w.windows.Update(w.rml.context, look, {});
    w.Settle();
    const auto corner = [&](const char* id) { return w.Element("bag", id)->GetComputedValues().border_top_left_radius(); };
    const auto ground = [&](const char* id) {
        Rml::ElementList grounds;
        w.Element("bag", id)->GetElementsByClassName(grounds, kGameGroundClass);
        return grounds.front()->GetComputedValues().border_top_left_radius();
    };
    CHECK_EQ(w.windows.DocumentOf("bag")->GetComputedValues().border_top_left_radius(), 12.0f);
    CHECK(corner("items") == 6.0f && corner("find") == 6.0f);
    for (const char* id : {"use", "items-0", "note", "own", "tab-0"})
        CHECK_EQ(corner(id), 3.0f);
    CHECK(ground("use") == 3.0f && ground("items-0") == 3.0f && ground("tab-0") == 3.0f);
    // A tab stands square on its rule.
    CHECK_EQ(w.Element("bag", "tab-0")->GetComputedValues().border_bottom_left_radius(), 0.0f);
    CHECK_EQ(w.Element("bag", kGameBarId)->GetParentNode()->GetComputedValues().border_top_left_radius(), 12.0f);
    // The cog and close stay circles, whatever the roundings.
    for (const char* id : {kGameCogId, kMenuCloseId})
    {
        Rml::Element* round = w.Element("bag", id);
        const float half = round->GetBox().GetSize(Rml::BoxArea::Border).x / 2.0f;
        CHECK(std::abs(round->GetComputedValues().border_top_left_radius() - half) <= 1.0f && std::abs(ground(id) - half) <= 1.0f);
    }
}

TEST(a_windows_controls_are_never_rounded_past_half_their_height)
{
    Windows w;
    GameWindowSpec spec = Bag();
    spec.tabs[0].rml += GameTextBoxRml("find", "Find", true);
    w.windows.Open(spec);
    MenuLook look        = kLook;
    look.fontPixels      = 12; // small enough that even a tab is under twice the largest rounding
    look.sectionRounding = kMaxRounding;
    look.contentRounding = kMaxRounding;
    w.windows.Update(w.rml.context, look, {});
    w.Settle();
    CHECK(w.Element("bag", "tab-0")->GetBox().GetSize(Rml::BoxArea::Border).y < static_cast<float>(kMaxRounding));
    const auto fits = [](Rml::Element* e, float share) {
        const float height = e->GetBox().GetSize(Rml::BoxArea::Border).y;
        return height > 0.0f && e->GetComputedValues().border_top_left_radius() <= height * share + 0.01f;
    };
    const auto ground = [&](const char* id) {
        Rml::ElementList grounds;
        w.Element("bag", id)->GetElementsByClassName(grounds, kGameGroundClass);
        return grounds.front();
    };
    for (const char* id : {"items-0", "find"})
        CHECK(fits(w.Element("bag", id), 0.5f));
    CHECK(fits(ground("use"), 0.5f) && fits(ground("items-0"), 0.5f));
    // A tab rounds only its top: its corners may reach its whole height.
    CHECK(fits(ground("tab-0"), 1.0f));
}

TEST(a_windows_bar_stands_under_it_as_wide_as_it_while_it_holds_anything)
{
    Windows w;
    GameWindowSpec spec = Bag();
    spec.bar.clear();
    w.windows.Open(spec);
    CHECK(!w.Shown("bag", kGameBarId));
    w.windows.SetText("bag", kGameBarId, "Loading...");
    CHECK(w.Shown("bag", kGameBarId));
    Rml::ElementDocument* window = w.windows.DocumentOf("bag");
    Rml::Element* bar = w.Element("bag", kGameBarId)->GetParentNode(); // its box
    const Rml::Vector2f at = window->GetAbsoluteOffset(Rml::BoxArea::Border), size = window->GetBox().GetSize(Rml::BoxArea::Border);
    const Rml::Vector2f barAt = bar->GetAbsoluteOffset(Rml::BoxArea::Border), barSize = bar->GetBox().GetSize(Rml::BoxArea::Border);
    CHECK_EQ(barAt.x, at.x);
    CHECK_EQ(barSize.x, size.x);
    // Under it with a gap, in a box of the window's own ground.
    CHECK(barAt.y > at.y + size.y);
    CHECK(SameColor(bar->GetComputedValues().background_color(), kLook.colors.background));
    w.windows.SetText("bag", kGameBarId, "");
    CHECK(!w.Shown("bag", kGameBarId));
}

// "The new secondary windows should match the set theme properly ... However, also include an option with these
// secondary windows to have no window background at all."
TEST(a_windows_boxes_take_its_ground_edge_corners_and_art_in_every_theme_and_a_bare_one_has_none)
{
    const SkinFrame frame{0, 1.0f, 0.5f, 1.0f, 0xFF808080u};
    MenuLook aurora = kLook, skinned = kLook;
    aurora.theme  = MenuTheme::Aurora;
    aurora.colors = kAuroraMenuColors;
    skinned.theme = MenuTheme::GameWindow;
    skinned.skin  = frame;
    MenuLook rounded = skinned;
    rounded.rounding = 14;
    for (const MenuLook& look : {kLook, aurora, skinned, rounded})
    {
        Windows w;
        w.windows.Update(w.rml.context, look, {});
        const std::string aside = GameAsideRml(GameBoxRml(GameListRml("first", {{{"One"}}})) + GameBoxRml(GameListRml("second", {{{"Two"}}}), false));
        w.windows.Open({"bag", "Bag", {{"", GameRowRml(GameListRml("items", {{{"Ring"}}}) + aside)}}, "Loading...", "", ""});
        w.windows.Update(w.rml.context, look, {});
        w.Settle();
        Rml::ElementDocument* window = w.windows.DocumentOf("bag");
        const Rml::ComputedValues& own = window->GetComputedValues();
        Rml::Element* windowArt = window->GetElementById(kMenuArtId)->GetChild(0);
        for (Rml::Element* box : {w.Element("bag", "first")->GetParentNode(), w.Element("bag", kGameBarId)->GetParentNode()})
        {
            const Rml::ComputedValues& its = box->GetComputedValues();
            CHECK(its.background_color() == own.background_color());
            CHECK_EQ(its.border_top_width(), own.border_top_width());
            CHECK(its.border_top_color() == own.border_top_color());
            CHECK_EQ(its.border_top_left_radius(), own.border_top_left_radius());
            CHECK_EQ(its.has_decorator(), own.has_decorator());
            CHECK_EQ(its.padding_top().value, own.padding_top().value);
            Rml::ElementList arts;
            box->GetElementsByClassName(arts, kArtClass);
            CHECK_EQ(arts.size(), size_t{1});
            CHECK_EQ(arts.front()->GetComputedValues().has_decorator(), windowArt->GetComputedValues().has_decorator());
            CHECK_EQ(arts.front()->GetBox().GetSize(Rml::BoxArea::Border).x, box->GetBox().GetSize(Rml::BoxArea::Padding).x);
        }
        // The bar's box as wide as the window, its edges in line with the window's.
        Rml::Element* bar = w.Element("bag", kGameBarId)->GetParentNode();
        CHECK_EQ(bar->GetAbsoluteOffset(Rml::BoxArea::Border).x, window->GetAbsoluteOffset(Rml::BoxArea::Border).x);
        CHECK_EQ(bar->GetBox().GetSize(Rml::BoxArea::Border).x, window->GetBox().GetSize(Rml::BoxArea::Border).x);
        Rml::Element* bare = w.Element("bag", "second")->GetParentNode();
        const Rml::ComputedValues& its = bare->GetComputedValues();
        CHECK(its.background_color().alpha == 0 && its.border_top_width() == 0.0f && !its.has_decorator() && its.padding_top().value == 0.0f);
        Rml::ElementList arts;
        bare->GetElementsByClassName(arts, kArtClass);
        CHECK(arts.empty());
        CHECK_EQ(w.rml.Said(), "");
    }
}

TEST(a_windows_words_may_stand_bold_in_their_own_color)
{
    Windows w;
    w.windows.Open({"notes", "Notes", {{"", GameTextRml("Plain", "plain") + GameTextRml("Bold", "bold", true)}}, "", "", ""});
    w.Settle();
    const Rml::ComputedValues& plain = w.Element("notes", "plain")->GetComputedValues();
    const Rml::ComputedValues& bold  = w.Element("notes", "bold")->GetComputedValues();
    CHECK(!plain.has_font_effect() && bold.has_font_effect());
    CHECK(bold.color() == plain.color());
}

TEST(set_text_writes_into_a_windows_element)
{
    Windows w;
    w.windows.Open(Bag());
    w.windows.SetText("bag", "foot", "A < B");
    CHECK_EQ(w.Element("bag", "foot")->GetInnerRML(), EscapedRml("A < B"));
}

TEST(a_new_look_restyles_the_open_windows_and_keeps_where_they_are)
{
    for (const MenuTheme theme : {MenuTheme::Phoenix, MenuTheme::Aurora, MenuTheme::GameWindow})
    {
        Windows w;
        w.windows.Open(Bag());
        w.Acts(MenuAction::TabRight);
        const Rml::ElementDocument* before = w.windows.DocumentOf("bag");
        MenuLook look = kLook;
        look.theme    = theme;
        look.colors   = kAuroraMenuColors;
        if (theme == MenuTheme::GameWindow) look.skin = SkinFrame{0, 1.0f, 0.5f, 1.0f, 0xFF808080u};
        w.windows.Update(w.rml.context, look, {});
        // The controls ease from one look to the other: the update that sees the new look starts it, the next ends it.
        w.Settle();
        CHECK(w.windows.DocumentOf("bag") == before);
        CHECK_EQ(w.windows.TabShown("bag"), size_t{1});
        const std::string selected = w.windows.Selected();
        CHECK_EQ(selected, std::string("key-a"));
        CHECK(SameColor(GroundOf(w.Element("bag", selected))->GetComputedValues().background_color(), kAuroraLit));
        CHECK_EQ(w.rml.Said(), "");
    }
}

TEST(the_selection_follows_the_pointer_only_as_it_moves)
{
    // A list scrolled by the keys under a pointer at rest brings other entries under it: the keys' selection stays.
    Windows w;
    w.windows.Open(Bag());
    w.PointAt("bag", "items-2");
    CHECK_EQ(w.windows.Selected(), std::string("items-2"));
    w.Acts(MenuAction::Down, 6);
    for (int frame = 0; frame < 3; ++frame)
        w.rml.context->Update();
    CHECK(w.Element("bag", "items")->GetScrollTop() > 0.0f);
    CHECK_EQ(w.windows.Selected(), std::string("items-8"));
}

namespace
{
    struct Sides
    {
        float left, right;
    };
    Sides Across(Rml::Element* element)
    {
        const float left = element->GetAbsoluteOffset(Rml::BoxArea::Border).x;
        return {left, left + element->GetBox().GetSize(Rml::BoxArea::Border).x};
    }
}

TEST(tabs_in_the_title_bar_are_bold_and_a_little_larger_than_the_windows_text_as_tall_as_others)
{
    Windows w;
    w.windows.Open(Bag());
    GameWindowSpec spec = Bag();
    spec.id = "top";
    spec.title.clear();
    w.windows.Open(spec);
    w.Settle();
    const auto tab = [&](const std::string& window, int at) { return w.Element(window, kGameTabId + std::to_string(at)); };
    // The first is the one shown, the second another; the selection is in the tab's content.
    for (const int at : {0, 1})
    {
        const Rml::ComputedValues& top = tab("top", at)->GetComputedValues();
        CHECK(top.font_size() > static_cast<float>(kLook.fontPixels));
        CHECK(top.has_font_effect());
        CHECK(!tab("bag", at)->GetComputedValues().has_font_effect());
        CHECK(std::abs(tab("top", at)->GetBox().GetSize(Rml::BoxArea::Border).y - tab("bag", at)->GetBox().GetSize(Rml::BoxArea::Border).y) < 0.5f);
    }
}

TEST(a_window_with_no_title_shows_its_tabs_in_the_title_bar_left_of_the_cog)
{
    Windows w;
    GameWindowSpec spec = Bag();
    spec.title.clear();
    w.windows.Open(spec);
    w.rml.context->Update();
    const auto box = [&](const std::string& id) {
        Rml::Element* element = w.Element("bag", id);
        const Rml::Vector2f at = element->GetAbsoluteOffset(Rml::BoxArea::Border), size = element->GetBox().GetSize(Rml::BoxArea::Border);
        return std::pair(at, at + size);
    };
    const auto [cogTop, cogBottom] = box(kGameCogId);
    for (const std::string& tab : {std::string(kGameTabId) + "0", std::string(kGameTabId) + "2"})
    {
        const auto [top, bottom] = box(tab);
        // Level with the cog, and wholly left of it.
        CHECK(top.y < cogBottom.y && bottom.y > cogTop.y);
        CHECK(bottom.x <= cogTop.x);
    }
    // The tab's content starts under the title bar, as a titled window's does, the gap between a row's parts under the
    // tabs.
    w.Acts(MenuAction::Down);
    CHECK(box("items-0").first.y >= cogBottom.y);
    CHECK(std::abs(box("items").first.y - box(std::string(kGameTabId) + "0").second.y - kControlGap * static_cast<float>(kLook.fontPixels)) < 1.0f);
    // A click on a tab still shows it.
    w.Click("bag", std::string(kGameTabId) + "1");
    CHECK_EQ(w.windows.TabShown("bag"), size_t{1});
}

TEST(a_tabs_parts_stand_side_by_side_in_the_windows_middle)
{
    Windows w;
    w.windows.Open(Bag());
    const float gap = kControlGap * static_cast<float>(kLook.fontPixels);
    const auto check = [&](const std::string& first, const std::string& last) {
        w.rml.context->Update();
        Rml::ElementDocument* document = w.windows.DocumentOf("bag");
        const float from = document->GetAbsoluteOffset(Rml::BoxArea::Content).x;
        const float to   = from + document->GetBox().GetSize(Rml::BoxArea::Content).x;
        const Sides a = Across(w.Element("bag", first)), b = Across(w.Element("bag", last));
        CHECK(b.left - a.right <= gap + 0.5f);
        CHECK(std::abs((a.left - from) - (to - b.right)) <= 1.0f);
    };
    // The list and its column of buttons, then a row of two.
    check("items", "use");
    w.Acts(MenuAction::TabRight);
    check("key-a", "key-b");
}

TEST(a_windows_title_is_smaller_than_the_settings_windows_but_larger_than_its_text)
{
    Windows w;
    w.windows.Open(Bag());
    w.rml.context->Update();
    const float title = w.Element("bag", "title")->GetComputedValues().font_size();
    CHECK(title < kTitleScale * static_cast<float>(kLook.fontPixels));
    CHECK(title > static_cast<float>(kLook.fontPixels));
}

TEST(after_the_keys_choose_the_pointer_lights_nothing_until_it_moves)
{
    Windows w;
    w.windows.Open(Bag());
    const Rml::Vector2i at = w.PointAt("bag", "items-2");
    w.Acts(MenuAction::Down);
    w.Settle();
    CHECK_EQ(w.windows.Selected(), std::string("items-3"));
    Rml::Element* under = w.Element("bag", "items-2");
    CHECK(!under->IsPseudoClassSet("hover"));
    CHECK(SameColor(under->GetComputedValues().background_color(), kLook.colors.control));
    // Moved, it selects what it is over again.
    w.rml.context->ProcessMouseMove(at.x + 1, at.y, 0);
    CHECK_EQ(w.windows.Selected(), std::string("items-2"));
}

TEST(the_selection_lights_a_ground_eight_pixels_wider_and_bolds_its_text_without_moving_or_scaling_it)
{
    Windows w;
    w.windows.Open(Bag());
    w.Settle();
    for (const std::string& id : {std::string("use"), std::string("items-3")})
    {
        Rml::Element* element    = w.Element("bag", id);
        Rml::Element* ground     = GroundOf(element);
        const Rml::Vector2f text = element->GetAbsoluteOffset(Rml::BoxArea::Content);
        CHECK(!element->GetComputedValues().has_font_effect() && ground->GetComputedValues().background_color().alpha == 0);
        w.PointAt("bag", id);
        w.Settle();
        CHECK_EQ(w.windows.Selected(), id);
        CHECK(SameColor(ground->GetComputedValues().background_color(), kPhoenixLit));
        // Eight pixels wider however wide it is (the card's number), and no taller.
        CHECK(std::abs(Widened(element, ground) - 8.0f) < 0.01f);
        CHECK_EQ(ground->GetBox().GetSize(Rml::BoxArea::Border).y, element->GetBox().GetSize(Rml::BoxArea::Padding).y);
        CHECK(element->GetComputedValues().has_font_effect());
        // Its text stays where it was, at its own size: a text drawn larger is blurred.
        CHECK(element->GetAbsoluteOffset(Rml::BoxArea::Content) == text);
        CHECK(!DrawnLarger(element));
    }
    CHECK_EQ(w.rml.Said(), "");
}

// How much taller than its element's inside a ground stands, in pixels, checking it stands about the same middle.
namespace
{
    float Heightened(Rml::Element* element, Rml::Element* ground)
    {
        const float own = element->GetBox().GetSize(Rml::BoxArea::Padding).y, tall = ground->GetBox().GetSize(Rml::BoxArea::Border).y;
        const float middle = element->GetAbsoluteOffset(Rml::BoxArea::Padding).y + own / 2.0f;
        CHECK(std::abs(ground->GetAbsoluteOffset(Rml::BoxArea::Border).y + tall / 2.0f - middle) < 0.5f);
        return tall - own;
    }
}

// "Make it so the close and settings cog buttons do not change size when hovered or clicked."
TEST(a_selected_tab_cog_and_close_button_keep_their_size)
{
    Windows w;
    w.windows.Open(Bag());
    w.Settle();
    for (const std::string& id : {std::string(kGameTabId) + "1", std::string(kGameCogId), std::string(kMenuCloseId)})
    {
        Rml::Element* element = w.Element("bag", id);
        Rml::Element* ground  = GroundOf(element);
        w.PointAt("bag", id);
        w.Settle();
        CHECK_EQ(w.windows.Selected(), id);
        CHECK(SameColor(ground->GetComputedValues().background_color(), kPhoenixLit));
        CHECK(std::abs(Widened(element, ground)) < 0.01f);
        CHECK(std::abs(Heightened(element, ground)) < 0.01f);
    }
}

TEST(a_selected_entry_is_lit_by_its_ground_alone_so_a_faded_look_shows_one_ground)
{
    Windows w;
    GameEntry faded{{"Earring"}};
    faded.look = "faded";
    GameWindowSpec spec{"bag", "Bag", {{"", GameListRml("items", {{{"Ring"}}, faded})}}, "", "", ""};
    spec.style = ".faded{opacity:0.5;}";
    w.windows.Open(spec);
    for (const std::string& id : {std::string("items-0"), std::string("items-1")})
    {
        w.PointAt("bag", id);
        w.Settle();
        CHECK_EQ(w.Element("bag", id)->GetComputedValues().background_color().alpha, uint8_t{0});
        CHECK(SameColor(GroundOf(w.Element("bag", id))->GetComputedValues().background_color(), kPhoenixLit));
    }
}

// The selection's own text color hid a look's color on the entry the pointer was over.
TEST(an_entrys_look_colors_its_text_and_the_selections_bold_copy_of_it)
{
    constexpr uint32_t kGold = 0xFFFFE066;
    Windows w;
    GameEntry gold{{"Earring"}};
    gold.look = "gold";
    GameWindowSpec spec{"bag", "Bag", {{"", GameListRml("items", {{{"Ring"}}, gold})}}, "", "", ""};
    spec.style = GameLookStyle(gold.look, kGold);
    w.windows.Open(spec);
    w.PointAt("bag", "items-0");
    w.Settle();
    Rml::Element* text = w.Element("bag", "items-1")->GetLastChild(); // the cell holding its name
    CHECK_EQ(text->GetInnerRML(), std::string("Earring"));
    CHECK(SameColor(text->GetComputedValues().color(), kGold));
    w.PointAt("bag", "items-1");
    w.Settle();
    CHECK(SameColor(text->GetComputedValues().color(), kGold));
    const Rml::String bold = w.Element("bag", "items-1")->GetProperty("font-effect")->ToString();
    CHECK(bold.find(RcssColor(kGold)) != Rml::String::npos);
    // Picked, with the selection elsewhere, it keeps its color, and so does its bold copy.
    gold.picked = true;
    w.windows.SetRml("bag", "items", GameEntriesRml("items", {{{"Ring"}}, gold}));
    w.PointAt("bag", "items-0");
    w.Settle();
    Rml::Element* picked = w.Element("bag", "items-1");
    CHECK(SameColor(picked->GetLastChild()->GetComputedValues().color(), kGold));
    CHECK(picked->GetProperty("font-effect")->ToString().find(RcssColor(kGold)) != Rml::String::npos);
}

TEST(a_button_the_pointer_leaves_never_shows_through_as_it_eases_back)
{
    Windows w;
    w.windows.Open(Bag());
    w.Settle();
    for (const std::string& id : {std::string("use"), std::string("items-3")})
    {
        Rml::Element* element = w.Element("bag", id);
        w.PointAt("bag", id);
        w.Settle();
        w.PointAt("bag", "drop");
        for (int step = 0; step < 20; ++step)
        {
            w.rml.context->Update();
            const uint8_t own = element->GetComputedValues().background_color().alpha, lit = GroundOf(element)->GetComputedValues().background_color().alpha;
            CHECK_EQ(std::max(own, lit), uint8_t{255});
            w.rml.complaints.seconds += 0.02;
        }
    }
}

TEST(a_lists_entry_drawn_larger_stays_inside_its_list)
{
    Windows w;
    w.windows.Open(Bag());
    w.Settle();
    Rml::Element* list = w.Element("bag", "items");
    const float left   = list->GetAbsoluteOffset(Rml::BoxArea::Padding).x;
    const float right  = left + list->GetClientWidth();
    for (const std::string& id : {std::string("items-0"), std::string("items-1")})
    {
        w.PointAt("bag", id);
        w.Settle();
        Rml::Element* ground = GroundOf(w.Element("bag", id));
        const float at = ground->GetAbsoluteOffset(Rml::BoxArea::Border).x;
        CHECK(at >= left && at + ground->GetBox().GetSize(Rml::BoxArea::Border).x <= right);
    }
}

namespace
{
    // Every element's place and size in a window, as its layout left them.
    void Boxes(Rml::Element* element, std::vector<Rml::Vector2f>& boxes)
    {
        boxes.push_back(element->GetAbsoluteOffset(Rml::BoxArea::Border));
        boxes.push_back(element->GetBox().GetSize(Rml::BoxArea::Border));
        for (int i = 0; i < element->GetNumChildren(); ++i)
            Boxes(element->GetChild(i), boxes);
    }
}

// A long list laid out again for each row the pointer crossed made scrolling it as the pointer moved stutter.
TEST(a_new_selection_moves_and_sizes_nothing_so_the_window_is_not_laid_out_again)
{
    Windows w;
    w.windows.Open(Bag());
    std::vector<Rml::Vector2f> before;
    for (const std::string& id : {std::string("items-0"), std::string("items-1"), std::string("use")})
    {
        w.PointAt("bag", id);
        w.Settle();
        CHECK_EQ(w.windows.Selected(), id);
        std::vector<Rml::Vector2f> now;
        Boxes(w.windows.DocumentOf("bag"), now);
        CHECK(before.empty() || now == before);
        before = now;
    }
}

namespace
{
    // An entry left lit in its list: its background as the selection's, its text bold but not grown.
    bool KeptLit(Rml::Element* entry)
    {
        const Rml::Style::ComputedValues& look = entry->GetComputedValues();
        return SameColor(look.background_color(), kPhoenixLit) && look.has_font_effect() && !DrawnLarger(entry);
    }
}

TEST(an_entry_the_keys_leave_is_let_go_and_they_come_back_into_the_list_at_the_nearest_entry)
{
    // From Sort the nearest entry is items-1, though the keys left the list from items-2.
    Windows w;
    w.windows.Open(Bag());
    w.Acts(MenuAction::Down, 2);
    w.Acts(MenuAction::Right);
    CHECK_EQ(w.windows.Selected(), std::string("drop"));
    w.Settle();
    CHECK(SameColor(w.Element("bag", "items-2")->GetComputedValues().background_color(), kLook.colors.control));
    w.Acts(MenuAction::Up);
    CHECK_EQ(w.windows.Selected(), std::string("sort"));
    w.Acts(MenuAction::Left);
    CHECK_EQ(w.windows.Selected(), std::string("items-1"));
    CHECK_EQ(w.rml.Said(), "");
}

TEST(a_window_dragged_by_its_title_tells_where_it_was_let_go_and_opens_there_next_time)
{
    Windows w;
    w.windows.Open(Bag());
    const Rml::Vector2f from = w.Corner("bag");
    w.Drag("bag", "title", 40, -30);
    const Rml::Vector2f to = w.Corner("bag");
    CHECK(to == from + Rml::Vector2f(40.0f, -30.0f));
    const std::vector<WindowPlace> moved = w.windows.TakeMoved();
    CHECK((moved == std::vector<WindowPlace>{{"bag", static_cast<int>(to.x), static_cast<int>(to.y)}}));
    CHECK(w.windows.TakeMoved().empty());
    // Pressing a button is no move.
    w.Click("bag", "sort");
    CHECK(w.windows.TakeMoved().empty());
    w.windows.Close("bag");
    w.windows.Update(w.rml.context, kLook, moved);
    CHECK(w.windows.Open(Bag()));
    CHECK(w.Corner("bag") == to);
    // One never moved opens in the screen's middle.
    w.windows.Open(Sure("other"));
    const Rml::Vector2f size   = w.windows.DocumentOf("other")->GetBox().GetSize(Rml::BoxArea::Border);
    const Rml::Vector2i screen = w.rml.context->GetDimensions();
    CHECK(w.Corner("other") == Rml::Vector2f(std::round((static_cast<float>(screen.x) - size.x) / 2.0f),
                                    std::round((static_cast<float>(screen.y) - size.y) / 2.0f)));
}

TEST(a_window_with_its_tabs_in_the_title_bar_drags_by_the_bar_or_a_tab_and_its_aside_and_bar_go_with_it)
{
    Windows w;
    const std::string aside = GameAsideRml(GameBoxRml(GameListRml("side", {{{"One"}}})));
    GameWindowSpec spec{"bag", "", {{"Items", GameRowRml(GameListRml("items", {{{"Ring"}}}) + aside)}, {"Keys", GameButtonRml("key", "Key")}}, "Loading...", "", ""};
    w.windows.Open(spec);
    w.rml.context->Update();
    const auto place = [&](Rml::Element* element) { return element->GetAbsoluteOffset(Rml::BoxArea::Border) - w.Corner("bag"); };
    Rml::Element* side = w.Element("bag", "side");
    Rml::Element* bar  = w.Element("bag", kGameBarId);
    const Rml::Vector2f sideAt = place(side), barAt = place(bar);
    // A few pixels under the window's top, over the first tab: the edge of the bar, outside the tabs.
    constexpr int kUnderTop = 4;
    const Rml::Vector2f from = w.Corner("bag");
    w.DragFrom({static_cast<int>(w.PointAt("bag", std::string(kGameTabId) + "0").x), static_cast<int>(from.y) + kUnderTop}, 40, 30);
    CHECK(w.Corner("bag") == from + Rml::Vector2f(40.0f, 30.0f));
    CHECK(place(side) == sideAt);
    CHECK(place(bar) == barAt);
    const std::vector<WindowPlace> moved = w.windows.TakeMoved();
    CHECK((moved == std::vector<WindowPlace>{{"bag", static_cast<int>(from.x) + 40, static_cast<int>(from.y) + 30}}));
    // A tab taken and moved drags it too.
    w.Drag("bag", std::string(kGameTabId) + "0", -20, -10);
    CHECK(w.Corner("bag") == from + Rml::Vector2f(20.0f, 20.0f));
    CHECK_EQ(w.windows.TakeMoved().size(), size_t{1});
    // A click on a tab still shows it, and is no move.
    w.Click("bag", std::string(kGameTabId) + "1");
    CHECK_EQ(w.windows.TabShown("bag"), size_t{1});
    CHECK(w.windows.TakeMoved().empty());
    CHECK_EQ(w.rml.Said(), "");
}

TEST(a_window_left_past_a_smaller_screens_edge_opens_with_a_fifth_of_it_on)
{
    Windows w;
    const Rml::Vector2i screen = w.rml.context->GetDimensions();
    w.windows.Update(w.rml.context, kLook, {{"bag", screen.x * 3, screen.y * 3}, {"other", -screen.x * 3, -50}});
    w.windows.Open(Bag());
    w.windows.Open(Sure("other"));
    const Rml::Vector2f bag = w.windows.DocumentOf("bag")->GetBox().GetSize(Rml::BoxArea::Border);
    const Rml::Vector2f other = w.windows.DocumentOf("other")->GetBox().GetSize(Rml::BoxArea::Border);
    CHECK(w.Corner("bag") == Rml::Vector2f(static_cast<float>(screen.x) - std::round(bag.x / 5.0f),
                                  static_cast<float>(screen.y) - std::round(bag.y / 5.0f)));
    // And never above the top.
    CHECK(w.Corner("other") == Rml::Vector2f(std::round(other.x / 5.0f) - other.x, 0.0f));
}

TEST(a_windows_own_style_reaches_it_and_stays_through_a_new_look)
{
    constexpr float kWide = 20.0f; // ems
    Windows w;
    GameWindowSpec bag = Bag();
    bag.style          = "#items{width:" + std::to_string(kWide) + "em;}";
    w.windows.Open(bag);
    const auto width = [&] {
        w.rml.context->Update();
        return w.Element("bag", "items")->GetBox().GetSize(Rml::BoxArea::Border).x;
    };
    CHECK_EQ(width(), kWide * static_cast<float>(kLook.fontPixels));
    MenuLook look = kLook;
    look.colors   = kAuroraMenuColors;
    w.windows.Update(w.rml.context, look, {});
    CHECK_EQ(width(), kWide * static_cast<float>(kLook.fontPixels));
    CHECK_EQ(w.rml.Said(), "");
}

TEST(cancel_on_a_window_that_owns_it_is_a_press_and_closes_nothing)
{
    Windows w;
    GameWindowSpec bag = Bag();
    bag.ownsCancel     = true;
    w.windows.Open(bag);
    w.Acts(MenuAction::Cancel);
    CHECK(w.windows.IsOpen("bag"));
    CHECK(w.windows.TakePressed() == std::vector<std::string>{kGameCancelId});
    w.Click("bag", "drop", kRightButton);
    CHECK(w.windows.IsOpen("bag"));
    CHECK(w.windows.TakePressed() == std::vector<std::string>{kGameCancelId});
    // Its close button still closes it.
    w.Click("bag", kMenuCloseId);
    CHECK(!w.windows.AnyOpen());
}

TEST(show_tab_and_select_move_a_window_as_the_keys_would)
{
    Windows w;
    w.windows.Open(Bag());
    w.windows.ShowTab("bag", 1);
    CHECK_EQ(w.windows.TabShown("bag"), size_t{1});
    CHECK_EQ(w.windows.Selected(), std::string("key-a"));
    CHECK(w.Shown("bag", "key-a") && !w.Shown("bag", "items-0"));
    w.windows.Select("bag", "key-b");
    CHECK_EQ(w.windows.Selected(), std::string("key-b"));
    CHECK(w.windows.SelectedByKeys());
    w.PointAt("bag", "key-a");
    CHECK(!w.windows.SelectedByKeys());
    // A tab past the last is not shown.
    w.windows.ShowTab("bag", 3);
    CHECK_EQ(w.windows.TabShown("bag"), size_t{1});
}

TEST(set_rml_drops_a_selection_inside_what_it_replaces)
{
    Windows w;
    w.windows.Open(Bag());
    w.Acts(MenuAction::Down, 3);
    CHECK_EQ(w.windows.Selected(), std::string("items-3"));
    // Elsewhere, it keeps the selection.
    w.windows.SetRml("bag", "foot", GameTextRml("Two left"));
    CHECK_EQ(w.windows.Selected(), std::string("items-3"));
    w.windows.SetRml("bag", "items", GameEntriesRml("items", {{{"Ring"}}, {{"Earring"}}}));
    CHECK_EQ(w.windows.Selected(), std::string());
    w.Acts(MenuAction::Down);
    CHECK_EQ(w.windows.Selected(), std::string("items-0"));
    CHECK(w.Element("bag", "items-0")->GetInnerRML().find("Ring") != std::string::npos);
    w.Acts(MenuAction::Down, 2);
    CHECK_EQ(w.windows.Selected(), std::string("items-1"));
    CHECK_EQ(w.rml.Said(), "");
}

TEST(an_entrys_cells_stand_in_order_the_first_at_its_left_the_last_at_its_right)
{
    Windows w;
    w.windows.Open({"bag", "Bag", {{"", GameListRml("items", {{{"Ring", "Left", "3"}}})}}, "", "", ""});
    w.rml.context->Update();
    Rml::Element* entry = w.Element("bag", "items-0");
    std::vector<Rml::Element*> cells;
    for (int i = 0; i < entry->GetNumChildren(); ++i)
        if (!entry->GetChild(i)->IsClassSet(kGameGroundClass)) cells.push_back(entry->GetChild(i));
    CHECK_EQ(cells.size(), size_t{3});
    CHECK_EQ(cells[0]->GetInnerRML(), std::string("Ring"));
    CHECK_EQ(cells[1]->GetInnerRML(), std::string("Left"));
    CHECK_EQ(cells[2]->GetInnerRML(), std::string("3"));
    const float left = entry->GetAbsoluteOffset(Rml::BoxArea::Content).x, right = left + entry->GetBox().GetSize(Rml::BoxArea::Content).x;
    CHECK(std::abs(Across(cells[0]).left - left) <= 0.5f);
    CHECK(std::abs(Across(cells[2]).right - right) <= 0.5f);
    CHECK(Across(cells[0]).right <= Across(cells[1]).left && Across(cells[1]).right <= Across(cells[2]).left);
}

TEST(a_first_cell_too_long_for_its_entry_is_drawn_cut_short_inside_it)
{
    Windows w;
    w.windows.Open({"bag", "Bag", {{"", GameListRml("items", {{{"Windurstian Knife of a Name Far Too Long for Any List", "3"}}})}}, "", "", ""});
    w.Settle(); // the text's width is known once drawn
    Rml::Element* name = w.Element("bag", "items-0")->GetChild(1); // past its ground
    const auto* text = rmlui_dynamic_cast<Rml::ElementText*>(name->GetChild(0));
    CHECK(text != nullptr && text->GetLines().size() == 1u);
    CHECK(static_cast<float>(text->GetLines().front().width) <= name->GetClientWidth());
}

TEST(a_dim_entry_is_muted_and_a_picked_button_is_filled)
{
    Windows w;
    w.windows.Open({"bag", "Bag",
        {{"", GameRowRml(GameListRml("items", {{{"Broken"}, true}, {{"Whole"}}}) +
                         GameColumnRml(GameButtonRml("all", "All", true) + GameButtonRml("some", "Some")))}},
        "", "", ""});
    // Away from both, so neither is drawn as the selection.
    w.windows.Select("bag", "items-1");
    w.Settle();
    CHECK(SameColor(w.Element("bag", "items-0")->GetComputedValues().color(), kLook.colors.muted));
    CHECK(!SameColor(w.Element("bag", "items-1")->GetComputedValues().color(), kLook.colors.muted));
    CHECK(w.Element("bag", "all")->GetComputedValues().has_decorator());
    CHECK(!w.Element("bag", "some")->GetComputedValues().has_decorator());
}

// "Make it so dimmed items in any item list are much less dimmed when they are hovered."
TEST(a_dim_entry_under_the_pointer_or_selected_takes_the_label_color)
{
    Windows w;
    w.windows.Open({"finder", "Find",
        {{"", GameColumnRml(GameTextBoxRml("find", "Search") + GameListRml("found", {{{"Cesti"}, true}, {{"Lizard Cesti"}, true}}))}}, "", "", ""});
    const auto color = [&](const char* id) { return w.Element("finder", id)->GetComputedValues().color(); };
    // The pointer over one while the text box keeps the selection: hovered alone.
    w.PointAt("finder", "found-1");
    w.Settle();
    CHECK_EQ(w.windows.Selected(), std::string("find"));
    CHECK(SameColor(color("found-1"), kPhoenixLabel) && SameColor(color("found-0"), kLook.colors.muted));
    // Selected by the keys, with the pointer elsewhere.
    w.windows.Select("finder", "found-0");
    w.PointAt("finder", "find");
    w.Settle();
    CHECK(SameColor(color("found-0"), kPhoenixLabel) && SameColor(color("found-1"), kLook.colors.muted));
}

// "A category that is open, dimmed and under the pointer while you type in the search box stays muted."
TEST(a_picked_dim_entry_under_the_pointer_takes_the_label_color)
{
    GameEntry open{{"Cesti"}, true}, other{{"Lizard Cesti"}, true};
    open.picked = other.picked = true;
    Windows w;
    w.windows.Open({"finder", "Find", {{"", GameColumnRml(GameTextBoxRml("find", "Search") + GameListRml("found", {other, open}))}}, "", "", ""});
    const auto color = [&](const char* id) { return w.Element("finder", id)->GetComputedValues().color(); };
    const auto bold  = [&](const char* id, uint32_t argb) {
        return w.Element("finder", id)->GetProperty("font-effect")->ToString().find(RcssColor(argb)) != Rml::String::npos;
    };
    // The pointer over one while the text box keeps the selection: its bold copy follows its text.
    w.PointAt("finder", "found-1");
    w.Settle();
    CHECK_EQ(w.windows.Selected(), std::string("find"));
    CHECK(SameColor(color("found-1"), kPhoenixLabel));
    CHECK(bold("found-1", kPhoenixLabel));
    CHECK(SameColor(color("found-0"), kLook.colors.muted) && bold("found-0", kLook.colors.muted));
    // Selected by the keys, with the pointer elsewhere.
    w.windows.Select("finder", "found-0");
    w.PointAt("finder", "find");
    w.Settle();
    CHECK(SameColor(color("found-0"), kPhoenixLabel));
}

TEST(a_picked_entry_is_lit_while_the_selection_is_elsewhere)
{
    Windows w;
    GameEntry picked{{"Earring"}};
    picked.picked = true;
    w.windows.Open({"bag", "Bag",
        {{"", GameRowRml(GameListRml("items", {{{"Ring"}}, picked, {{"Necklace"}}}) + GameColumnRml(GameButtonRml("use", "Use")))}}, "", "", ""});
    w.windows.Select("bag", "use");
    w.Settle();
    CHECK(KeptLit(w.Element("bag", "items-1")));
    CHECK(SameColor(w.Element("bag", "items-2")->GetComputedValues().background_color(), kLook.colors.control));
}

namespace
{
    // A box to type in over a list, with nothing to cancel but the window.
    GameWindowSpec Finder(bool ownsCancel = false)
    {
        GameWindowSpec spec{"finder", "Find",
            {{"", GameColumnRml(GameTextBoxRml("find", "Search") + GameListRml("found", {{{"Cesti"}}, {{"Lizard Cesti"}}}))}}, "", "", ""};
        spec.ownsCancel = ownsCancel;
        return spec;
    }
}

TEST(a_selected_text_box_has_the_keyboard_and_loses_it_when_the_selection_leaves)
{
    Windows w;
    w.windows.Open(Finder());
    CHECK_EQ(w.windows.Selected(), std::string("find"));
    CHECK(w.rml.context->GetFocusElement() == w.Element("finder", "find"));
    w.Acts(MenuAction::Down);
    CHECK_EQ(w.windows.Selected(), std::string("found-0"));
    CHECK(w.rml.context->GetFocusElement() != w.Element("finder", "find"));
    w.windows.Select("finder", "find");
    CHECK(w.rml.context->GetFocusElement() == w.Element("finder", "find"));
}

TEST(a_text_box_keeps_the_keyboard_as_the_pointer_passes_over_the_window_until_a_click_elsewhere)
{
    Windows w;
    w.windows.Open(Finder());
    CHECK_EQ(w.windows.Selected(), std::string("find"));
    w.PointAt("finder", "found-1");
    CHECK_EQ(w.windows.Selected(), std::string("find"));
    w.rml.context->ProcessTextInput("ces");
    CHECK_EQ(w.windows.TextOf("finder", "find"), std::string("ces"));
    w.Click("finder", "found-1");
    CHECK_EQ(w.windows.Selected(), std::string("found-1"));
    CHECK(w.rml.context->GetFocusElement() != w.Element("finder", "find"));
}

TEST(the_pointer_passing_over_a_text_box_leaves_it_be_and_a_click_gives_it_the_keyboard)
{
    Windows w;
    w.windows.Open(Finder());
    w.windows.Select("finder", "found-1");
    w.PointAt("finder", "find");
    CHECK_EQ(w.windows.Selected(), std::string("found-1"));
    CHECK(!w.windows.Typing());
    w.Click("finder", "find");
    CHECK_EQ(w.windows.Selected(), std::string("find"));
    CHECK(w.windows.Typing());
}

TEST(a_clearable_text_boxs_cross_and_text_stand_in_its_middle)
{
    Windows w;
    MenuLook look = kLook;
    look.textLift = 3;
    w.windows.Update(w.rml.context, look, {});
    w.windows.Open({"finder", "Find", {{"", GameColumnRml(GameTextBoxRml("find", "Search", true))}}, "", "", ""});
    w.windows.SetValue("finder", "find", "cesti");
    w.windows.Update(w.rml.context, look, {});
    w.rml.context->Update();
    Rml::Element* box   = w.Element("finder", "find");
    Rml::Element* cross = box->GetParentNode()->GetChild(1);
    const auto middle = [](Rml::Element* e) { return e->GetAbsoluteOffset(Rml::BoxArea::Border).y + e->GetBox().GetSize(Rml::BoxArea::Border).y / 2.0f; };
    CHECK(std::abs(middle(cross) - middle(box)) < 0.5f);
    // Its line is shorter than its inside by twice the lift, so its capitals stand in the middle as a button's do.
    CHECK_EQ(box->GetLineHeight(), box->GetBox().GetSize(Rml::BoxArea::Content).y - 2.0f * static_cast<float>(look.textLift));
}

TEST(a_clearable_text_boxs_suffix_follows_its_hint_while_empty_and_stands_dimmed_right_after_its_text)
{
    Windows w;
    w.windows.Open({"finder", "Find", {{"", GameColumnRml(GameTextBoxRml("find", "Search", true))}}, "", "", ""});
    w.windows.SetSuffix("finder", "find", " (in Weapons)");
    w.windows.Update(w.rml.context, kLook, {});
    w.Settle();
    Rml::Element* box    = w.Element("finder", "find");
    Rml::Element* suffix = box->GetParentNode()->QuerySelector(std::string(".") + kGameSuffixClass);
    CHECK(suffix != nullptr);
    CHECK_EQ(box->GetAttribute<Rml::String>("placeholder", ""), std::string("Search (in Weapons)"));
    CHECK(!suffix->IsVisible(true));
    w.windows.SetValue("finder", "find", "sword");
    w.windows.Update(w.rml.context, kLook, {});
    w.Settle();
    CHECK_EQ(w.windows.TextOf("finder", "find"), std::string("sword"));
    CHECK(suffix->IsVisible(true));
    CHECK_EQ(suffix->GetInnerRML(), std::string(" (in Weapons)"));
    CHECK(SameColor(suffix->GetComputedValues().color(), kLook.colors.muted));
    // "Add a space before the (in X) text": it starts the suffix's line, where RmlUi drops a space it may wrap at.
    const auto* words = rmlui_dynamic_cast<Rml::ElementText*>(suffix->GetChild(0));
    CHECK(words != nullptr && words->GetLines().size() == 1u);
    CHECK_EQ(words->GetLines().front().width, Rml::ElementUtilities::GetStringWidth(suffix, " (in Weapons)"));
    const float textEnd = box->GetAbsoluteOffset(Rml::BoxArea::Content).x + static_cast<float>(Rml::ElementUtilities::GetStringWidth(box, "sword"));
    CHECK(std::abs(suffix->GetAbsoluteOffset(Rml::BoxArea::Border).x - textEnd) < 1.0f);
    // Longer text moves it along.
    w.windows.SetValue("finder", "find", "sword of");
    w.windows.Update(w.rml.context, kLook, {});
    w.Settle();
    CHECK(suffix->GetAbsoluteOffset(Rml::BoxArea::Border).x > textEnd + 1.0f);
    w.windows.SetSuffix("finder", "find", "");
    w.windows.Update(w.rml.context, kLook, {});
    w.Settle();
    CHECK_EQ(suffix->GetInnerRML(), std::string());
    w.windows.SetValue("finder", "find", "");
    w.Settle();
    CHECK_EQ(box->GetAttribute<Rml::String>("placeholder", ""), std::string("Search"));
}

TEST(what_is_typed_in_a_text_box_reads_back_and_set_value_replaces_it)
{
    Windows w;
    w.windows.Open(Finder());
    w.rml.context->ProcessTextInput("Cesti");
    CHECK_EQ(w.windows.TextOf("finder", "find"), std::string("Cesti"));
    w.windows.SetValue("finder", "find", "Lizard");
    CHECK_EQ(w.windows.TextOf("finder", "find"), std::string("Lizard"));
    CHECK_EQ(w.windows.TextOf("finder", "found"), std::string());
}

TEST(a_text_box_shows_its_hint_dimmed_while_it_is_empty)
{
    Windows w;
    w.windows.Open(Finder());
    w.Settle();
    CHECK(SameColor(w.Element("finder", "find")->GetComputedValues().color(), kLook.colors.muted));
    w.windows.SetValue("finder", "find", "Cesti");
    w.Settle();
    CHECK(SameColor(w.Element("finder", "find")->GetComputedValues().color(), kLook.colors.text));
}

TEST(in_a_text_box_confirm_presses_it_up_and_down_leave_it_and_cancel_cancels)
{
    for (const bool owns : {false, true})
    {
        Windows w;
        w.windows.Open(Finder(owns));
        // A click into it only takes the keyboard.
        w.Click("finder", "find");
        CHECK(w.windows.TakePressed().empty());
        w.Acts(MenuAction::Confirm);
        CHECK(w.windows.TakePressed() == std::vector<std::string>{"find"});
        w.rml.context->ProcessKeyDown(Rml::Input::KI_DOWN, 0);
        CHECK_EQ(w.windows.Selected(), std::string("found-0"));
        // Up from a list's top wraps to its bottom, so the box is reached again by Select.
        w.windows.Select("finder", "find");
        w.rml.context->ProcessKeyDown(Rml::Input::KI_UP, 0);
        CHECK(w.windows.Selected() != "find" && w.rml.context->GetFocusElement() != w.Element("finder", "find"));
        w.windows.Select("finder", "find");
        w.Acts(MenuAction::Cancel);
        CHECK_EQ(w.windows.IsOpen("finder"), owns);
        CHECK(w.windows.TakePressed() == (owns ? std::vector<std::string>{kGameCancelId} : std::vector<std::string>{}));
    }
}

TEST(a_held_enter_in_a_text_box_presses_it_once_and_its_repeats_once_the_box_lets_go_press_nothing)
{
    constexpr uint32_t kEnter = 0x0D; // Windows' virtual key
    Windows w;
    MenuInput input;
    // As the plugin's keyboard hook hands Enter on: to the windows' input, or to the text box with the keyboard.
    const auto enter = [&](bool down) {
        const bool typing = w.windows.Typing();
        if (WindowsHearKey(kEnter, typing, typing, false))
            w.windows.Act(input.Feed({InputSource::Keyboard, kEnter, down ? 1 : 0}, 0.0));
        else if (down)
            w.rml.context->ProcessKeyDown(Rml::Input::KI_RETURN, 0);
        else
            w.rml.context->ProcessKeyUp(Rml::Input::KI_RETURN, 0);
    };
    w.windows.Open(Finder());
    CHECK(w.windows.Typing());
    for (int repeat = 0; repeat < 3; ++repeat)
        enter(true);
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"find"});
    // Its owner takes the selection to a match, as a search does.
    w.windows.Select("finder", "found-0");
    CHECK(!w.windows.Typing());
    enter(true);
    CHECK(w.windows.TakePressed().empty());
    enter(false);
    enter(true);
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"found-0"});
}

namespace
{
    constexpr int kShelfItems = 800;
    constexpr std::string_view kPicturePrefix = "picture-";

    std::string PictureOf(int item) { return std::string(kPicturePrefix) + std::to_string(item); }
    GameEntry Pictured(const std::string& name, int item)
    {
        GameEntry entry{{name}};
        entry.picture = PictureOf(item);
        return entry;
    }

    // A list of many items from the first, each with its picture.
    std::vector<GameEntry> ShelfItems(int first)
    {
        std::vector<GameEntry> items;
        for (int i = 0; i < kShelfItems; ++i)
            items.push_back(Pictured("Item " + std::to_string(i), first + i));
        return items;
    }
    GameWindowSpec Shelf(const std::string& id = "shelf", int first = 1)
    {
        return {id, "Shelf", {{"", GameListRml("items", ShelfItems(first))}}, "", "", ""};
    }

    // A frame: the windows' update, then RmlUi's update and draw.
    void Frame(Windows& w)
    {
        w.windows.Update(w.rml.context, kLook, {});
        w.rml.context->Update();
        w.rml.context->Render();
    }

    bool IsPicture(const std::string& source) { return source.starts_with(kPicturePrefix); }
    size_t PicturesLoaded(const Windows& w)
    {
        return static_cast<size_t>(std::count_if(w.rml.Render().loads.begin(), w.rml.Render().loads.end(), IsPicture));
    }
    size_t PicturesHeld(const Windows& w)
    {
        return PicturesLoaded(w) - static_cast<size_t>(std::count_if(w.rml.Render().releases.begin(), w.rml.Render().releases.end(), IsPicture));
    }
    size_t LoadsOf(const Windows& w, const std::string& source)
    {
        return static_cast<size_t>(std::count(w.rml.Render().loads.begin(), w.rml.Render().loads.end(), source));
    }
    size_t ReleasesOf(const Windows& w, const std::string& source)
    {
        return static_cast<size_t>(std::count(w.rml.Render().releases.begin(), w.rml.Render().releases.end(), source));
    }
    // Where in the loads a picture's first is.
    size_t LoadedAt(const Windows& w, const std::string& source)
    {
        return static_cast<size_t>(std::find(w.rml.Render().loads.begin(), w.rml.Render().loads.end(), source) - w.rml.Render().loads.begin());
    }

    bool HasPicture(Windows& w, const std::string& window, const std::string& entry)
    {
        Rml::Element* picture = w.Element(window, entry)->QuerySelector(std::string(".") + kGamePictureClass);
        CHECK(picture != nullptr);
        return picture->GetComputedValues().has_decorator();
    }

    // Frames until one loads no picture; the most pictures one of them loaded.
    size_t Settle(Windows& w)
    {
        size_t most = 0;
        for (int frame = 0; frame < 2 * kShelfItems; ++frame)
        {
            const size_t before = PicturesLoaded(w);
            Frame(w);
            if (PicturesLoaded(w) == before) break;
            most = std::max(most, PicturesLoaded(w) - before);
        }
        return most;
    }

    void ScrollTo(Windows& w, const std::string& window, const std::string& entry)
    {
        w.Element(window, "items")->SetScrollTop(w.Element(window, entry)->GetOffsetTop());
    }

    // The most rows a list shows at once, part-shown ones too, from where its first two entries were laid out.
    size_t RowsInView(Windows& w, const std::string& window, const std::string& list)
    {
        const float pitch = w.Element(window, list + "-1")->GetAbsoluteOffset(Rml::BoxArea::Border).y -
                            w.Element(window, list + "-0")->GetAbsoluteOffset(Rml::BoxArea::Border).y;
        return static_cast<size_t>(std::ceil(w.Element(window, list)->GetClientHeight() / pitch));
    }
}

TEST(the_rows_in_view_get_their_pictures_at_once_and_a_row_scrolled_to_gets_its_own)
{
    Windows w;
    w.windows.Open(Shelf());
    Frame(w);
    CHECK(HasPicture(w, "shelf", "items-0") && !HasPicture(w, "shelf", "items-500"));
    CHECK_EQ(LoadsOf(w, PictureOf(1)), size_t{1});
    w.windows.Select("shelf", "items-500");
    Frame(w);
    CHECK_EQ(LoadsOf(w, PictureOf(501)), size_t{1});
    // Scrolled by the wheel, too.
    ScrollTo(w, "shelf", "items-300");
    Frame(w);
    CHECK_EQ(LoadsOf(w, PictureOf(301)), size_t{1});
    CHECK_EQ(w.rml.Said(), "");
}

TEST(the_rest_of_a_lists_pictures_load_a_few_a_frame_nearest_the_view_first)
{
    Windows w;
    w.windows.Open(Shelf());
    Frame(w);
    w.windows.Select("shelf", "items-400");
    Frame(w);
    const size_t most = Settle(w);
    CHECK(most > 0 && most <= RowsInView(w, "shelf", "items") + 1); // no frame loads more than a view of them
    for (int item = 1; item <= kShelfItems; ++item)
        CHECK_EQ(LoadsOf(w, PictureOf(item)), size_t{1});
    CHECK(LoadedAt(w, PictureOf(381)) < LoadedAt(w, PictureOf(101)));
    CHECK(LoadedAt(w, PictureOf(421)) < LoadedAt(w, PictureOf(701)));
    // Scrolled to, a row has its picture already.
    ScrollTo(w, "shelf", "items-700");
    Frame(w);
    CHECK_EQ(PicturesLoaded(w), size_t{kShelfItems});
}

TEST(a_row_scrolled_into_view_gets_its_picture_without_the_window_laid_out_again)
{
    Windows w;
    w.windows.Open(Shelf());
    Frame(w);
    // A box no layout gives it, which stays only while nothing is laid out again.
    const Rml::Box marked(Rml::Vector2f(1.0f, 1.0f));
    w.Element("shelf", "items-0")->SetBox(marked);
    ScrollTo(w, "shelf", "items-300");
    Frame(w);
    CHECK_EQ(LoadsOf(w, PictureOf(301)), size_t{1});
    CHECK(w.Element("shelf", "items-0")->GetBox() == marked);
}

TEST(entries_set_in_place_get_their_pictures_at_the_next_frame)
{
    Windows w;
    w.windows.Open(Shelf());
    Frame(w);
    w.windows.SetRml("shelf", "items", GameEntriesRml("items", {Pictured("Ring", 13495), Pictured("Earring", 13358)}));
    CHECK(!HasPicture(w, "shelf", "items-0"));
    Frame(w);
    CHECK_EQ(LoadsOf(w, PictureOf(13495)), size_t{1});
    CHECK_EQ(LoadsOf(w, PictureOf(13358)), size_t{1});
}

TEST(a_picture_stays_loaded_after_its_window_closes_and_shows_again_without_loading)
{
    Windows w;
    w.windows.Open(Shelf());
    Frame(w);
    w.windows.Close("shelf");
    w.windows.Open({"bag", "Bag", {{"", GameListRml("items", {Pictured("Item 0", 1)})}}, "", "", ""});
    Frame(w);
    CHECK(HasPicture(w, "bag", "items-0"));
    CHECK_EQ(LoadsOf(w, PictureOf(1)), size_t{1});
    CHECK_EQ(ReleasesOf(w, PictureOf(1)), size_t{0});
}

TEST(past_the_pictures_kept_the_least_recently_shown_are_let_go_and_not_loaded_again)
{
    Windows w;
    w.windows.Open(Shelf());
    Settle(w);
    ScrollTo(w, "shelf", "items-" + std::to_string(kShelfItems - 1));
    Frame(w);
    // Another window's lists fill what is kept, and its last rows come into view past it.
    w.windows.Open(Shelf("store", kShelfItems + 1));
    for (int list = 2; PicturesHeld(w) < kGamePicturesKept; ++list)
    {
        CHECK(list < 10);
        w.windows.SetRml("store", "items", GameEntriesRml("items", ShelfItems(list * kShelfItems + 1)));
        Settle(w);
    }
    ScrollTo(w, "store", "items-" + std::to_string(kShelfItems - 1));
    Settle(w);
    CHECK(PicturesHeld(w) <= kGamePicturesKept);
    CHECK(HasPicture(w, "store", "items-" + std::to_string(kShelfItems - 1)));
    // What goes was out of its window's view: it is drawn no more and so not loaded again.
    const std::vector<std::string>& gone = w.rml.Render().releases;
    CHECK(!gone.empty());
    for (int item = 1; item <= kShelfItems; ++item)
    {
        const std::string entry = "items-" + std::to_string(item - 1);
        if (std::find(gone.begin(), gone.end(), PictureOf(item)) == gone.end()) continue;
        CHECK(!InView(w.Element("shelf", entry), w.Element("shelf", "items")));
        CHECK(!HasPicture(w, "shelf", entry));
        CHECK_EQ(LoadsOf(w, PictureOf(item)), size_t{1});
    }
    CHECK_EQ(ReleasesOf(w, PictureOf(kShelfItems)), size_t{0});
}

TEST(closing_every_window_lets_go_of_every_picture)
{
    Windows w;
    w.windows.Open(Shelf());
    Frame(w);
    Frame(w);
    w.windows.Close();
    CHECK(PicturesLoaded(w) > 0);
    CHECK_EQ(PicturesHeld(w), size_t{0});
}

TEST(an_entry_without_a_picture_has_none_and_one_with_has_the_same_height)
{
    Windows w;
    w.windows.Open({"bag", "Bag", {{"", GameListRml("items", {{{"Ring"}}, Pictured("Earring", 13358)})}}, "", "", ""});
    Frame(w);
    CHECK(w.Element("bag", "items-0")->QuerySelector(std::string(".") + kGamePictureClass) == nullptr);
    const auto height = [&](const char* id) { return w.Element("bag", id)->GetBox().GetSize(Rml::BoxArea::Border).y; };
    CHECK_EQ(height("items-0"), height("items-1"));
    // The picture stands left of the name.
    Rml::Element* picture = w.Element("bag", "items-1")->QuerySelector(std::string(".") + kGamePictureClass);
    CHECK(Across(picture).right <= Across(w.Element("bag", "items-1")->GetChild(2)).left);
    CHECK_EQ(w.rml.Said(), "");
}

namespace
{
    // A list whose odd entries have no details; each other's names its entry in its one line.
    GameWindowSpec Notes()
    {
        std::vector<GameEntry> entries;
        for (int i = 0; i < 4; ++i)
        {
            GameEntry entry{{"Note " + std::to_string(i)}};
            if (i % 2 == 0) entry.details = GameTextRml("About note " + std::to_string(i), "about-" + std::to_string(i));
            entries.push_back(entry);
        }
        const std::string loose = "<div id=\"loose\"" + GameDetailsAttribute(GameTextRml("About the page", "about-page")) + ">" + GameTextRml("A page") + "</div>";
        return {"notes", "Notes", {{"", GameRowRml(GameListRml("notes", entries) + GameColumnRml(GameButtonRml("keep", "Keep") + loose))}}, "", "", ""};
    }

    // The details shown, by the id of what they hold; empty while none show.
    std::string TipHolds(Windows& w)
    {
        Frame(w);
        for (int i = 0; i < w.rml.context->GetNumDocuments(); ++i)
        {
            Rml::ElementDocument* document = w.rml.context->GetDocument(i);
            Rml::Element* tip = document->GetElementById(kMenuTipId);
            if (tip == nullptr || !tip->IsVisible(true) || tip->GetNumChildren() == 0) continue;
            return tip->GetChild(0)->GetId();
        }
        return "";
    }
    Rml::Element* Tip(Windows& w)
    {
        for (int i = 0; i < w.rml.context->GetNumDocuments(); ++i)
            if (Rml::Element* tip = w.rml.context->GetDocument(i)->GetElementById(kMenuTipId)) return tip;
        CHECK(false);
        return nullptr;
    }
    Rml::Rectanglef BoxOf(Rml::Element* element)
    {
        const Rml::Vector2f at = element->GetAbsoluteOffset(Rml::BoxArea::Border);
        return Rml::Rectanglef::FromPositionSize(at, element->GetBox().GetSize(Rml::BoxArea::Border));
    }
}

TEST(the_pointer_over_an_entry_with_details_shows_them_beside_it_until_it_leaves)
{
    Windows w;
    w.windows.Open(Notes());
    const Rml::Vector2i at = w.PointAt("notes", "notes-2");
    CHECK_EQ(TipHolds(w), std::string("about-2"));
    const Rml::Rectanglef tip = BoxOf(Tip(w));
    CHECK(!tip.Contains(Rml::Vector2f(static_cast<float>(at.x), static_cast<float>(at.y)))); // never under the pointer
    w.PointAt("notes", "notes-1");
    CHECK_EQ(TipHolds(w), std::string());
    w.PointAt("notes", "notes-0");
    CHECK_EQ(TipHolds(w), std::string("about-0"));
    w.rml.context->ProcessMouseMove(1, 1, 0); // off the window
    CHECK_EQ(TipHolds(w), std::string());
    CHECK_EQ(w.rml.Said(), "");
}

TEST(the_entry_the_keys_choose_shows_its_details_beside_it)
{
    Windows w;
    w.windows.Open(Notes());
    CHECK_EQ(w.windows.Selected(), std::string("notes-0"));
    CHECK_EQ(TipHolds(w), std::string("about-0"));
    const Rml::Rectanglef tip = BoxOf(Tip(w)), entry = BoxOf(w.Element("notes", "notes-0"));
    CHECK(tip.Left() >= entry.Right() || tip.Right() <= entry.Left());
    CHECK(tip.Top() < entry.Bottom() && tip.Bottom() > entry.Top());
    w.Acts(MenuAction::Down);
    CHECK_EQ(TipHolds(w), std::string());
    w.Acts(MenuAction::Down);
    CHECK_EQ(TipHolds(w), std::string("about-2"));
    w.Acts(MenuAction::Right); // the button has none
    CHECK_EQ(TipHolds(w), std::string());
}

TEST(the_details_of_what_the_keys_chose_stand_beside_its_window_over_none_of_its_buttons)
{
    Windows w;
    w.windows.Open(Notes());
    CHECK_EQ(TipHolds(w), std::string("about-0"));
    const Rml::Rectanglef tip = BoxOf(Tip(w)), window = BoxOf(w.windows.DocumentOf("notes"));
    CHECK(tip.Left() >= window.Right() || tip.Right() <= window.Left());
}

TEST(an_asides_boxes_stand_right_of_the_window_one_under_another_level_with_where_it_stands)
{
    Windows w;
    std::vector<GameEntry> items{{{"Ring"}, false, false, {}, "<div id=\"ring\">A ring.</div>"}, {{"Earring"}}};
    const std::string aside = GameAsideRml(GameBoxRml(GameListRml("first", {{{"One"}}})) + GameBoxRml(GameListRml("second", {{{"Two"}}})));
    w.windows.Open({"bag", "Bag", {{"", GameColumnRml(GameButtonRml("top", "Top") + GameRowRml(GameListRml("items", items) + aside))}}, "", "", ""});
    w.rml.context->Update();
    Rml::ElementDocument* window = w.windows.DocumentOf("bag");
    const float right = window->GetAbsoluteOffset(Rml::BoxArea::Border).x + window->GetBox().GetSize(Rml::BoxArea::Border).x;
    Rml::Element* first  = w.Element("bag", "first")->GetParentNode();
    Rml::Element* second = w.Element("bag", "second")->GetParentNode();
    CHECK(BoxOf(first).Left() > right);
    CHECK_EQ(BoxOf(first).Top(), BoxOf(w.Element("bag", "items")).Top());
    CHECK(BoxOf(second).Top() > BoxOf(first).Bottom());
    CHECK(SameColor(first->GetComputedValues().background_color(), kLook.colors.background));
    // The keys reach it from the list beside it.
    w.windows.Select("bag", "items-0");
    w.Acts(MenuAction::Right);
    CHECK_EQ(w.windows.Selected(), std::string("first-0"));
    // The details of what the keys chose stand clear of it.
    w.windows.Select("bag", "items-0");
    CHECK_EQ(TipHolds(w), std::string("ring"));
    const Rml::Rectanglef tip = BoxOf(Tip(w));
    for (Rml::Element* box : {first, second})
        CHECK(!tip.Intersects(BoxOf(box)));
}

TEST(closing_a_window_that_leaves_its_details_to_another_part_leaves_nothing_chosen)
{
    Windows w;
    GameWindowSpec spec = Notes();
    spec.detailsElsewhere = true;
    w.windows.Open(spec);
    Frame(w);
    CHECK(w.windows.Detailed().has_value());
    w.windows.Close("notes");
    CHECK(!w.windows.Detailed());
}

TEST(any_part_of_a_window_with_details_shows_them_under_the_pointer)
{
    Windows w;
    w.windows.Open(Notes());
    w.rml.context->Update();
    Rml::Element* words = w.Element("notes", "loose")->GetChild(0);
    const Rml::Vector2f middle = words->GetAbsoluteOffset(Rml::BoxArea::Border) + words->GetBox().GetSize(Rml::BoxArea::Border) / 2.0f;
    w.rml.context->ProcessMouseMove(static_cast<int>(middle.x), static_cast<int>(middle.y), 0);
    CHECK_EQ(TipHolds(w), std::string("about-page"));
}

TEST(a_window_that_leaves_its_details_to_another_part_shows_no_tip_and_says_what_was_chosen_and_how)
{
    Windows w;
    GameWindowSpec spec = Notes();
    spec.detailsElsewhere = true;
    w.windows.Open(spec);
    // The keys chose the first entry as it opened.
    CHECK_EQ(TipHolds(w), std::string());
    CHECK(w.windows.Detailed() && w.windows.Detailed()->details.find("about-0") != std::string::npos && !w.windows.Detailed()->byPointer);
    w.Acts(MenuAction::Down); // an entry with none
    Frame(w);
    CHECK(!w.windows.Detailed());
    w.PointAt("notes", "notes-2");
    CHECK_EQ(TipHolds(w), std::string());
    CHECK(w.windows.Detailed() && w.windows.Detailed()->details.find("about-2") != std::string::npos && w.windows.Detailed()->byPointer);
    // A window showing its own leaves nothing to another.
    w.windows.Close("notes");
    w.windows.Open(Notes());
    w.PointAt("notes", "notes-2");
    CHECK_EQ(TipHolds(w), std::string("about-2"));
    CHECK(!w.windows.Detailed());
}

TEST(closing_a_window_puts_its_details_away)
{
    Windows w;
    w.windows.Open(Notes());
    CHECK_EQ(TipHolds(w), std::string("about-0"));
    w.windows.Close("notes");
    w.rml.context->Update();
    CHECK(!Tip(w)->IsVisible(true));
}

TEST(a_windows_tip_scale_sizes_its_details_text_and_box_together_and_changes_while_it_is_open)
{
    constexpr float kLarger = 1.5f;
    Windows w;
    GameWindowSpec notes = Notes();
    notes.tipScale       = kLarger;
    w.windows.Open(notes);
    CHECK_EQ(TipHolds(w), std::string("about-0"));
    const auto text  = [&] { return Tip(w)->GetComputedValues().font_size(); };
    const auto width = [&] { return Tip(w)->GetBox().GetSize(Rml::BoxArea::Border).x; };
    CHECK_EQ(text(), kLarger * static_cast<float>(kLook.fontPixels));
    const float large = width();
    w.windows.SetTipScale("notes", 1.0f);
    CHECK_EQ(TipHolds(w), std::string("about-0"));
    CHECK_EQ(text(), static_cast<float>(kLook.fontPixels));
    constexpr float kPixels = 2.0f; // the box's edge and padding round apart
    CHECK(std::abs(large - kLarger * width()) < kPixels);
    CHECK_EQ(w.rml.Said(), "");
}

TEST(a_windows_scale_sizes_the_whole_of_it_keeps_through_a_new_look_and_changes_while_it_is_open)
{
    constexpr float kLarger = 1.5f, kPixels = 4.0f; // its edges and its list's stay a pixel wide
    Windows w;
    const auto size = [&](const std::string& id) {
        w.rml.context->Update();
        Rml::Element* element = id.empty() ? w.windows.DocumentOf("bag") : w.Element("bag", id);
        return element->GetBox().GetSize(Rml::BoxArea::Border);
    };
    w.windows.Open(Bag());
    const Rml::Vector2f window = size(""), entry = size("items-0"), button = size("use");
    w.windows.Close("bag");
    GameWindowSpec bag = Bag();
    bag.scale          = kLarger;
    w.windows.Open(bag);
    const auto scaled = [&](Rml::Vector2f was, const std::string& id) {
        const Rml::Vector2f now = size(id);
        return std::abs(now.x - kLarger * was.x) < kPixels && std::abs(now.y - kLarger * was.y) < kPixels;
    };
    CHECK(scaled(window, "") && scaled(entry, "items-0") && scaled(button, "use"));
    MenuLook look = kLook;
    look.colors   = kAuroraMenuColors;
    w.windows.Update(w.rml.context, look, {});
    CHECK(scaled(window, "") && scaled(entry, "items-0"));
    w.windows.SetScale("bag", 1.0f);
    CHECK(size("") == window && size("items-0") == entry);
    CHECK_EQ(w.rml.Said(), "");
}

TEST(a_scaled_windows_row_scrolled_into_view_gets_its_picture)
{
    Windows w;
    GameWindowSpec shelf = Shelf();
    shelf.scale          = 2.0f;
    w.windows.Open(shelf);
    Frame(w);
    ScrollTo(w, "shelf", "items-300");
    Frame(w);
    CHECK_EQ(LoadsOf(w, PictureOf(301)), size_t{1});
}

TEST(a_list_of_more_rows_shows_them_all_without_scrolling_at_any_scale)
{
    constexpr int kRows = 10;
    std::vector<GameEntry> items;
    for (int i = 0; i < kRows; ++i)
        items.push_back({{"Item " + std::to_string(i)}});
    for (const float scale : {1.0f, 1.5f})
    {
        Windows w;
        GameWindowSpec bag{"bag", "Bag", {{"", GameRowRml(GameListRml("short", items) + GameListRml("tall", items, kRows))}}, "", "", ""};
        bag.scale = scale;
        w.windows.Open(bag);
        w.rml.context->Update();
        const auto scrolls = [&](const char* list) { return w.Element("bag", list)->GetScrollHeight() > w.Element("bag", list)->GetClientHeight(); };
        CHECK(scrolls("short") && !scrolls("tall"));
        w.windows.SetRml("bag", "tall", GameEntriesRml("tall", items));
        w.windows.SetScale("bag", scale + 0.5f);
        w.rml.context->Update();
        CHECK(!scrolls("tall"));
    }
}

TEST(a_list_of_more_rows_gets_the_pictures_of_every_row_in_view_at_once)
{
    constexpr int kRows = 20;
    Windows w;
    w.windows.Open({"shelf", "Shelf", {{"", GameListRml("items", ShelfItems(1), kRows)}}, "", "", ""});
    Frame(w);
    CHECK(HasPicture(w, "shelf", "items-" + std::to_string(kRows - 1)));
}

TEST(the_pointer_over_a_settings_tip_such_as_a_sends_packets_mark_shows_its_title_and_text)
{
    constexpr std::string_view kTitle = "SENDS PACKETS", kSays = "Asks the server for the list.";
    const std::string marked = std::string("<span ") + kMenuTipAttribute + "=\"" + std::string(kSays) + "\" " + kMenuTipTitleAttribute + "=\"" +
                             std::string(kTitle) + "\">!</span>";
    Windows w;
    w.windows.Open({"notes", "Notes", {{"", GameRowRml(GameTextRml("List") + "<div id=\"mark\">" + marked + "</div>")}}, "", "", ""});
    w.rml.context->Update();
    Rml::Element* mark = w.Element("notes", "mark")->GetChild(0);
    const Rml::Vector2f middle = mark->GetAbsoluteOffset(Rml::BoxArea::Border) + mark->GetBox().GetSize(Rml::BoxArea::Border) / 2.0f;
    w.rml.context->ProcessMouseMove(static_cast<int>(middle.x), static_cast<int>(middle.y), 0);
    Frame(w);
    Rml::Element* tip = Tip(w);
    CHECK(tip->IsVisible(true) && tip->GetNumChildren() > 0);
    CHECK(tip->GetChild(0)->IsClassSet(kTipTitleClass) && tip->GetChild(0)->GetInnerRML().find(kTitle) != std::string::npos);
    CHECK(tip->GetInnerRML().find(kSays) != std::string::npos);
    w.rml.context->ProcessMouseMove(1, 1, 0);
    Frame(w);
    CHECK(!tip->IsVisible(true));
}

TEST(a_lead_stands_bold_before_the_picture_at_one_width_and_written_in_place_keeps_the_scroll_and_selection)
{
    Windows w;
    std::vector<GameEntry> items = ShelfItems(1);
    for (size_t i = 0; i < items.size(); ++i)
        items[i].lead = i == 0 ? std::string("1000") : std::to_string(i % 10);
    items[2].lead = "";
    w.windows.Open({"shelf", "Shelf", {{"", GameListRml("items", items)}}, "", "", ""});
    w.windows.Select("shelf", "items-30");
    Frame(w);
    Rml::Element* list = w.Element("shelf", "items");
    const float scroll = list->GetScrollTop();
    CHECK(scroll > 0.0f);
    const auto lead = [&](const char* id) {
        Rml::Element* entry = w.Element("shelf", id);
        Rml::Element* found = entry->GetChild(1); // after its ground
        CHECK(found->IsClassSet(kGameLeadClass) && entry->GetChild(2)->IsClassSet(kGamePictureClass));
        return found;
    };
    Rml::Element* entry = w.Element("shelf", "items-30");
    w.windows.SetLead("shelf", "items-30", "42");
    Frame(w);
    CHECK_EQ(lead("items-30")->GetInnerRML(), std::string("42"));
    CHECK(w.Element("shelf", "items-30") == entry && w.windows.Selected() == "items-30" && list->GetScrollTop() == scroll);
    w.windows.Select("shelf", "items-0");
    Frame(w);
    CHECK(lead("items-0")->GetComputedValues().has_font_effect() && lead("items-2")->GetComputedValues().has_font_effect());
    // Pictures line up behind leads of any length, an empty one too.
    const auto pictureAt = [&](const char* id) { return w.Element("shelf", id)->GetChild(2)->GetAbsoluteOffset(Rml::BoxArea::Border).x; };
    CHECK(pictureAt("items-0") == pictureAt("items-1") && pictureAt("items-2") == pictureAt("items-1"));
}

TEST(an_entry_without_a_lead_has_none_and_writing_one_in_place_does_nothing)
{
    Windows w;
    w.windows.Open(Shelf());
    w.windows.SetLead("shelf", "items-0", "5");
    CHECK(w.Element("shelf", "items-0")->QuerySelector(std::string(".") + kGameLeadClass) == nullptr);
}

TEST(an_entrys_look_is_a_class_of_its_windows_style_and_one_set_in_place_takes_the_last_ones_place)
{
    Windows w;
    GameEntry sold{{"Earring"}};
    sold.look = "sold";
    GameWindowSpec spec{"bag", "Bag", {{"", GameRowRml(GameListRml("items", {{{"Ring"}}, sold}) + GameButtonRml("use", "Use"))}}, "", "", ""};
    spec.style = ".sold{color:#FF0000;}.fresh{color:#00FF00;}";
    w.windows.Open(spec);
    w.windows.Select("bag", "use");
    w.Settle();
    const auto color = [&](const char* id) { return w.Element("bag", id)->GetComputedValues().color(); };
    CHECK(SameColor(color("items-1"), 0xFFFF0000u) && !SameColor(color("items-0"), 0xFFFF0000u));
    w.windows.SetLook("bag", "items-1", "fresh");
    w.windows.SetLook("bag", "items-0", "sold");
    w.Settle();
    CHECK(SameColor(color("items-1"), 0xFF00FF00u) && SameColor(color("items-0"), 0xFFFF0000u));
    w.windows.SetLook("bag", "items-1", "");
    w.Settle();
    CHECK(!w.Element("bag", "items-1")->IsClassSet("fresh") && !w.Element("bag", "items-1")->IsClassSet("sold"));
}

TEST(a_starred_entry_shows_its_star_at_its_right_filled_when_on_and_a_click_on_it_presses_the_star_not_the_entry)
{
    Windows w;
    GameEntry ring{{"Ring", "3"}}, earring{{"Earring"}};
    ring.star    = false;
    earring.star = true;
    w.windows.Open({"bag", "Bag", {{"", GameListRml("items", {ring, earring, {{"Necklace"}}})}}, "", "", ""});
    w.Settle();
    const auto star = [&](const char* id) { return w.Element("bag", id)->QuerySelector(std::string(".") + kGameStarClass); };
    CHECK(star("items-0") != nullptr && star("items-1") != nullptr && star("items-2") == nullptr);
    CHECK(!star("items-0")->IsClassSet(kGameStarOnClass) && star("items-1")->IsClassSet(kGameStarOnClass));
    CHECK(star("items-0")->GetAbsoluteOffset(Rml::BoxArea::Border).x > w.Element("bag", "items-0")->GetChild(2)->GetAbsoluteOffset(Rml::BoxArea::Border).x);
    const auto loaded = [&](DrawnMark mark, uint32_t color) {
        return LoadsOf(w, DrawnMarkSource(mark, color, static_cast<int>(std::lround(kGameMarkSide * static_cast<float>(kLook.fontPixels))))) > 0;
    };
    CHECK(loaded(DrawnMark::StarOutline, kLook.colors.muted) && loaded(DrawnMark::Star, kLook.colors.accent));
    // Under the pointer, on or off, it is filled in the text's color.
    CHECK(!loaded(DrawnMark::Star, kLook.colors.text));
    w.rml.context->Update();
    const Rml::Vector2f off = star("items-0")->GetAbsoluteOffset(Rml::BoxArea::Border) + star("items-0")->GetBox().GetSize(Rml::BoxArea::Border) / 2.0f;
    w.rml.context->ProcessMouseMove(static_cast<int>(off.x), static_cast<int>(off.y), 0);
    w.Settle();
    CHECK(loaded(DrawnMark::Star, kLook.colors.text));
    const auto drawn = [&](const char* id) { return star(id)->GetProperty("decorator")->ToString(); };
    const std::string hovered = drawn("items-0");
    w.rml.context->Update();
    Rml::Element* mark = star("items-1");
    const Rml::Vector2f middle = mark->GetAbsoluteOffset(Rml::BoxArea::Border) + mark->GetBox().GetSize(Rml::BoxArea::Border) / 2.0f;
    w.rml.context->ProcessMouseMove(static_cast<int>(middle.x), static_cast<int>(middle.y), 0);
    w.rml.context->ProcessMouseButtonDown(kLeftButton, 0);
    w.rml.context->ProcessMouseButtonUp(kLeftButton, 0);
    CHECK(w.windows.TakePressed() == std::vector<std::string>{StarPress("items-1")});
    w.Settle();
    CHECK_EQ(drawn("items-1"), hovered);
    CHECK(StarPress("items-1") != "items-1");
    w.Click("bag", "items-0");
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"items-0"});
}

TEST(a_drawn_mark_in_a_lead_takes_the_windows_text_color_at_its_size)
{
    Windows w;
    GameEntry checked{{"Stacks Only"}};
    checked.lead = GameMarkRml(DrawnMark::Check);
    w.windows.Open({"bag", "Bag", {{"", GameListRml("items", {checked})}}, "", "", ""});
    w.Settle();
    CHECK(LoadsOf(w, DrawnMarkSource(DrawnMark::Check, kLook.colors.text, static_cast<int>(std::lround(kGameMarkSide * static_cast<float>(kLook.fontPixels))))) > 0);
    CHECK_EQ(w.rml.Said(), "");
}

TEST(a_clearable_text_box_shows_a_cross_at_its_left_only_while_it_holds_text_and_a_click_on_it_empties_the_box)
{
    Windows w;
    w.windows.Open({"finder", "Find", {{"", GameColumnRml(GameTextBoxRml("find", "Search", true) + GameRowRml(GameTextBoxRml("plain", "Name")) +
                                                           GameButtonRml("ok", "OK"))}}, "", "", ""});
    Frame(w);
    const auto cross = [&](const char* box) { return w.Element("finder", box)->GetParentNode()->QuerySelector(std::string(".") + kGameClearClass); };
    CHECK(cross("find") != nullptr && cross("plain") == nullptr);
    CHECK(!cross("find")->IsVisible(true));
    w.windows.Select("finder", "find");
    w.rml.context->ProcessTextInput("ring");
    Frame(w);
    CHECK(cross("find")->IsVisible(true));
    CHECK(cross("find")->GetAbsoluteOffset(Rml::BoxArea::Border).x < w.Element("finder", "find")->GetAbsoluteOffset(Rml::BoxArea::Content).x);
    w.windows.Select("finder", "ok");
    w.rml.context->Update();
    Rml::Element* mark = cross("find");
    const Rml::Vector2f middle = mark->GetAbsoluteOffset(Rml::BoxArea::Border) + mark->GetBox().GetSize(Rml::BoxArea::Border) / 2.0f;
    w.rml.context->ProcessMouseMove(static_cast<int>(middle.x), static_cast<int>(middle.y), 0);
    w.rml.context->ProcessMouseButtonDown(kLeftButton, 0);
    w.rml.context->ProcessMouseButtonUp(kLeftButton, 0);
    CHECK_EQ(w.windows.TextOf("finder", "find"), std::string());
    CHECK(w.windows.TakePressed().empty());
    Frame(w);
    CHECK(!cross("find")->IsVisible(true));
    w.windows.SetValue("finder", "find", "earring");
    Frame(w);
    CHECK(cross("find")->IsVisible(true));
}

TEST(a_key_box_has_the_keyboard_while_selected_and_turns_digits_backspace_tab_space_and_the_arrows_into_presses_holding_no_text)
{
    Windows w;
    w.windows.Open({"price", "Price", {{"", GameColumnRml(GameKeysRml("digits") + GameButtonRml("ok", "OK"))}}, "", "", ""});
    w.windows.Select("price", "digits");
    CHECK(w.windows.Typing());
    const auto key = [&](Rml::Input::KeyIdentifier identifier, const char* typed = nullptr) {
        w.rml.context->ProcessKeyDown(identifier, 0);
        if (typed != nullptr) w.rml.context->ProcessTextInput(typed);
        w.rml.context->ProcessKeyUp(identifier, 0);
    };
    key(Rml::Input::KI_5, "5");
    key(Rml::Input::KI_BACK);
    key(Rml::Input::KI_TAB);
    key(Rml::Input::KI_SPACE, " ");
    key(Rml::Input::KI_NUMPAD7, "7");
    key(Rml::Input::KI_LEFT);
    key(Rml::Input::KI_UP);
    key(Rml::Input::KI_A, "a");
    CHECK(w.windows.TakePressed() == (std::vector<std::string>{TypedPress("digits", '5'), TypedPress("digits", kGameBackspace), TypedPress("digits", kGameTab),
                                         TypedPress("digits", ' '), TypedPress("digits", '7'), ArrowPress("digits", MenuAction::Left), ArrowPress("digits", MenuAction::Up)}));
    CHECK_EQ(w.windows.TextOf("price", "digits"), std::string());
    CHECK_EQ(w.windows.Selected(), std::string("digits"));
    // The pad's arrows, and Enter.
    w.Acts(MenuAction::Right);
    w.Acts(MenuAction::Confirm);
    CHECK(w.windows.TakePressed() == (std::vector<std::string>{ArrowPress("digits", MenuAction::Right), "digits"}));
    CHECK(TypedPress("digits", '5') != TypedPress("digits", '7') && TypedPress("digits", kGameTab) != ArrowPress("digits", MenuAction::Right));
    w.windows.Select("price", "ok");
    CHECK(!w.windows.Typing());
}

TEST(a_click_on_a_part_with_a_press_of_its_own_presses_that_and_not_what_holds_it)
{
    Windows w;
    const std::string part = "<div id=\"part\"" + GamePressAttribute("box:part") + ">P</div>";
    w.windows.Open({"bag", "Bag", {{"", GameColumnRml(GameKeysRml("box") + part + GameButtonRml("use", "Use"))}}, "", "", ""});
    w.Click("bag", "part");
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"box:part"});
    w.Click("bag", "use");
    CHECK(w.windows.TakePressed() == std::vector<std::string>{"use"});
}

TEST(a_key_box_with_the_keyboard_draws_no_caret_where_a_text_box_does)
{
    Windows w;
    w.windows.Open({"price", "Price", {{"", GameColumnRml(GameKeysRml("digits") + GameTextBoxRml("note", "Note"))}}, "", "", ""});
    // The caret RmlUi draws in a text box with the keyboard takes caret-color, else the text's color.
    const auto caretSeen = [&](const char* id) {
        w.windows.Select("price", id);
        w.rml.context->Update();
        Rml::Element* box          = w.Element("price", id);
        const Rml::Property* caret = box->GetProperty(Rml::PropertyId::CaretColor);
        const Rml::Colourb color   = caret != nullptr && caret->unit == Rml::Unit::COLOUR ? caret->Get<Rml::Colourb>() : box->GetComputedValues().color();
        return box->IsPseudoClassSet("focus") && color.alpha > 0;
    };
    CHECK(!caretSeen("digits"));
    CHECK(caretSeen("note"));
}

TEST(an_entry_selected_at_the_top_scrolls_its_list_to_stand_first_in_view)
{
    Windows w;
    w.windows.Open(Shelf());
    Frame(w);
    w.windows.Select("shelf", "items-40", true);
    Frame(w);
    Rml::Element* list = w.Element("shelf", "items");
    const float top = list->GetAbsoluteOffset(Rml::BoxArea::Padding).y;
    const float at  = w.Element("shelf", "items-40")->GetAbsoluteOffset(Rml::BoxArea::Border).y;
    CHECK(at >= top && at - top < w.Element("shelf", "items-40")->GetBox().GetSize(Rml::BoxArea::Border).y / 2.0f);
    CHECK(w.Element("shelf", "items-39")->GetAbsoluteOffset(Rml::BoxArea::Border).y < top);
    CHECK_EQ(w.windows.Selected(), std::string("items-40"));
}

TEST(a_titled_lists_title_stands_inside_its_lists_ground_over_its_entries)
{
    Windows w;
    w.windows.Open({"finder", "Find", {{"", GameColumnRml(GameTitledListRml("picks", "Filter by:", {{{"One"}}, {{"Two"}}}, 4))}}, "", "", ""});
    w.windows.Update(w.rml.context, kLook, {});
    w.Settle();
    Rml::Element* list   = w.Element("finder", "picks");
    Rml::Element* ground = list->GetParentNode();
    Rml::Element* title  = list->GetPreviousSibling();
    CHECK(title != nullptr && title->GetInnerRML() == "Filter by:");
    // The ground a bare list has, the list itself bare inside it.
    CHECK(SameColor(ground->GetComputedValues().background_color(), kLook.colors.inset) && ground->GetComputedValues().border_top_width() > 0.0f);
    CHECK(list->GetComputedValues().background_color().alpha == 0);
    const Rml::Rectanglef outer = BoxOf(ground), words = BoxOf(title), entries = BoxOf(list);
    CHECK(words.Top() >= outer.Top() && words.Bottom() <= entries.Top() + 0.5f && entries.Bottom() <= outer.Bottom() + 0.5f);
    // Its words start where the entries' do.
    Rml::Element* first = w.Element("finder", "picks-0");
    const float wordsLeft = title->GetAbsoluteOffset(Rml::BoxArea::Content).x, entryLeft = first->GetAbsoluteOffset(Rml::BoxArea::Content).x;
    CHECK(std::abs(wordsLeft - entryLeft) < 1.0f);
}
