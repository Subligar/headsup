#include "game_font.h"
#include "layout_edit.h"
#include "menu_form.h"
#include "bar_document.h"
#include "bar_statuses.h"
#include "settings.h"
#include "test.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace headsup;

namespace
{
    bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

    struct Window
    {
        Settings settings;
        MenuReadings readings;
        MenuFormState state;
        std::vector<std::string> fonts = {"Arial", "Barlow Condensed"}, menuFonts = {"Segoe UI", "Barlow Condensed"};
        WindowLayout layout = kWindowLayout;

        Form Pass(std::vector<FormEvent> events = {})
        {
            Form form(std::move(events), state.form);
            BuildMenu(form, settings, readings, state, fonts, menuFonts, layout);
            BuildWidgetSettings(form, settings, readings, state, fonts, menuFonts, layout);
            return form;
        }
    };

    // The keys a save writes, with their values.
    class SavedKeys final : public SettingsStore
    {
    public:
        std::map<std::string, std::string> values;
        std::string GetString(const char*, const char* fallback) override { return fallback; }
        void Set(const char* key, const char* value) override { values[key] = value; }
    };
    // The saved keys whose values differ between two settings.
    std::vector<std::string> KeysChanged(const Settings& before, const Settings& after)
    {
        SavedKeys a, b;
        SaveSettings(before, a);
        SaveSettings(after, b);
        std::vector<std::string> changed;
        for (const auto& [key, value] : b.values)
            if (a.values[key] != value) changed.push_back(key);
        return changed;
    }
    // Where the first of these ids is in a block's markup, past the end when it is not.
    size_t At(const FormBlock* block, const std::string& id)
    {
        return block != nullptr ? block->rml.find("id=\"" + id + "\"") : std::string::npos;
    }

    const FormBlock* Block(const Form& form, const char* id)
    {
        const auto at = std::ranges::find(form.blocks, id, &FormBlock::id);
        return at != form.blocks.end() ? &*at : nullptr;
    }
    bool ClassOn(const Form& form, const char* id, const char* name)
    {
        for (const FormValue& v : form.values)
            if (v.id == id && v.kind == FormValueKind::Class && v.name == name) return v.on;
        return false;
    }
}

TEST(the_window_is_its_sidebar_and_the_open_pages_cards)
{
    Window w;
    const Form form = w.Pass();
    CHECK_EQ(form.blocks.front().id, kSidebarBlock);
    CHECK(Has(form.blocks.front().rml, "<div class=\"nav\" id=\"nav-entities\">") &&
          Has(form.blocks.front().rml, "<div class=\"nav child\" id=\"nav-mobs\">"));
    CHECK(ClassOn(form, "nav-entities", "picked") && !ClassOn(form, "nav-mobs", "picked"));
    CHECK(Block(form, "entities-nameplates") != nullptr && Block(form, "entities-outline-style") != nullptr);
}

TEST(a_page_with_a_description_says_it_on_the_page_above_its_first_card)
{
    Window w;
    w.state.page           = Page::VanillaUi;
    const char* described = w.layout.PageOf(Page::VanillaUi).description;
    CHECK(described != nullptr);
    const Form form = w.Pass();
    // After the sidebar and the title's switch.
    CHECK(form.blocks.size() > 3 && form.blocks[1].id == kPageSwitchBlock);
    CHECK(form.blocks[2].bare && Has(form.blocks[2].rml, described) && !form.blocks[3].bare);
    // A page without one starts with its first card.
    w.state.page = Page::Entities;
    CHECK(w.layout.PageOf(Page::Entities).description == nullptr && !w.Pass().blocks[2].bare);
}

TEST(added_pages_are_each_drawn_by_their_readings_alone_with_their_own_switch)
{
    Window w;
    std::vector<LayoutPage> owned;
    const PageName added[] = {{"added", "Added"}, {"second", "Second"}};
    w.layout = WithExtraPages(kWindowLayout, added, owned);
    std::vector<std::string> drawn, switched;
    bool on = false;
    w.readings.extraPage = [&](const std::string& key, Form& form) {
        drawn.push_back(key);
        if (!form.BeginCard("Added Card")) return;
        form.Note("Its own words.");
        form.EndCard();
    };
    w.readings.extraSwitch = [&](const std::string& key, Form& form) {
        switched.push_back(key);
        if (key == "second") form.PageSwitch("second-on", on);
    };
    CHECK(Has(w.Pass().blocks.front().rml, "<div class=\"nav child\" id=\"nav-added\">"));
    CHECK(drawn.empty() && switched.empty());
    const Form first = w.Pass({{"nav-added", kClickEvent, ""}});
    CHECK(w.state.page == Page::Extra && ClassOn(first, "nav-added", "picked") && !ClassOn(first, "nav-second", "picked"));
    CHECK(drawn == std::vector<std::string>{"added"} && switched == std::vector<std::string>{"added"});
    CHECK_EQ(first.CardsShown(), 1);
    const Form second = w.Pass({{"nav-second", kClickEvent, ""}});
    CHECK(ClassOn(second, "nav-second", "picked") && !ClassOn(second, "nav-added", "picked"));
    CHECK_EQ(drawn.back(), "second");
    CHECK(second.blocks[1].id == kPageSwitchBlock && Has(second.blocks[1].rml, "second-on"));
    w.Pass({{"second-on", kClickEvent, ""}});
    CHECK(on);
}

TEST(a_page_switch_carries_the_sends_packets_mark_and_uses_its_tip_up)
{
    Window w;
    std::vector<LayoutPage> owned;
    const PageName added[] = {{"added", "Added"}};
    w.layout = WithExtraPages(kWindowLayout, added, owned);
    bool on = false, other = false, sends = true;
    w.readings.extraPage = [&](const std::string&, Form& form) {
        if (!form.BeginCard("Added Card")) return;
        form.Switch("Other", other, "Its tip.");
        form.EndCard();
    };
    w.readings.extraSwitch = [&](const std::string&, Form& form) {
        if (sends) form.SendsPackets("Asks the server.");
        form.PageSwitch("added-on", on);
    };
    const std::string mark = std::string("class=\"") + kSendsPacketsClass + "\"";
    const Form marked = w.Pass({{"nav-added", kClickEvent, ""}});
    CHECK(Has(Block(marked, kPageSwitchBlock)->rml, mark.c_str()) && Has(Block(marked, kPageSwitchBlock)->rml, "Asks the server."));
    for (const FormBlock& block : marked.blocks)
        CHECK(block.id == kPageSwitchBlock || !Has(block.rml, "Asks the server."));
    sends = false;
    CHECK(!Has(Block(w.Pass(), kPageSwitchBlock)->rml, mark.c_str()));
}

TEST(the_credits_page_comes_after_feedback_and_shows_its_words_with_no_cards)
{
    Window w;
    const std::string side = w.Pass().blocks.front().rml;
    CHECK(Has(side, "<div class=\"nav\" id=\"nav-credits\">"));
    CHECK(side.find("id=\"nav-feedback\"") < side.find("id=\"nav-credits\""));
    const Form form = w.Pass({{"nav-credits", kClickEvent, ""}});
    CHECK(w.state.page == Page::Credits && ClassOn(form, "nav-credits", "picked"));
    const std::string_view words = w.layout.PageOf(Page::Credits).description;
    CHECK(words.find('\n') != std::string_view::npos);
    CHECK_EQ(form.blocks.size(), 3u); // the sidebar, the title's switch and the words
    CHECK(form.blocks[2].bare);
    // Each thanks is a bullet point.
    for (size_t start = 0; start <= words.size();)
    {
        const size_t end           = std::min(words.find('\n', start), words.size());
        const std::string_view one = words.substr(start, end - start);
        CHECK(one.starts_with("- "));
        CHECK(Has(form.blocks[2].rml,
            ("<div class=\"bullet\"><span class=\"dot\">•</span>" + std::string(one.substr(2)) + "</div>").c_str()));
        start = end + 1;
    }
}

TEST(the_palettes_are_on_their_own_colors_page_under_the_theme_above_the_config_page)
{
    Window w;
    const Form entities    = w.Pass();
    const std::string side = entities.blocks.front().rml;
    CHECK(Has(side, "<div class=\"nav\" id=\"nav-colors\">"));
    CHECK(side.find("id=\"nav-vanillaui\"") < side.find("id=\"nav-theme\"") &&
          side.find("id=\"nav-theme\"") < side.find("id=\"nav-colors\"") &&
          side.find("id=\"nav-colors\"") < side.find("id=\"nav-configmenu\""));
    const char* kPalettes[] = {
        "colors-aggression", "colors-toughness", "colors-claim-status", "colors-targeting", "colors-entity-type"};
    w.state.page      = Page::Colors;
    const Form colors = w.Pass();
    for (const char* card : kPalettes)
    {
        CHECK(Block(entities, (std::string("entities-") + card).c_str()) == nullptr);
        CHECK(Block(colors, (std::string("colors-") + card).c_str()) != nullptr);
    }
    // The combat popups' colors are on the Combat Text page, after its Appearance.
    CHECK(Block(colors, "colors-colors-combat-popups") == nullptr && Block(colors, "colors-combat-colors") == nullptr);
    w.state.page      = Page::CombatText;
    const Form combat = w.Pass();
    const auto at     = [&](const char* id) { return std::ranges::find(combat.blocks, std::string(id), &FormBlock::id); };
    CHECK(at("combattext-combat-colors") != combat.blocks.end() && at("combattext-combat-appearance") < at("combattext-combat-colors"));
}

TEST(the_kind_pages_leave_the_sidebar_while_nameplates_and_outlines_are_both_off)
{
    const char* kKindNavs[] = {"nav-mobs", "nav-players", "nav-self", "nav-npcs", "nav-pets"};
    Window w;
    w.settings.nameplates = false;
    w.settings.outlines   = false;
    const std::string side = w.Pass().blocks.front().rml;
    CHECK(Has(side, "nav-entities") && Has(side, "nav-toppanel"));
    for (const char* nav : kKindNavs)
        CHECK(!Has(side, nav));
    w.settings.outlines = true;
    for (const char* nav : kKindNavs)
        CHECK(Has(w.Pass().blocks.front().rml, nav));
    // A kind's page open as both go off gives way to Entities, where they are switched on again.
    w.state.page        = Page::Mobs;
    w.settings.outlines = false;
    const Form form     = w.Pass();
    CHECK(w.state.page == Page::Entities);
    CHECK(Block(form, "entities-nameplates") != nullptr && Block(form, "mobs-nameplate-design") == nullptr);
}

TEST(a_click_in_the_sidebar_opens_that_page_at_its_top)
{
    Window w;
    const Form form = w.Pass({{"nav-toppanel", kClickEvent, ""}});
    CHECK(w.state.page == Page::TopPanel && form.scrollToTop);
    CHECK(Block(form, "toppanel-top-panel") != nullptr && Block(form, "entities-nameplates") == nullptr);
    CHECK(ClassOn(form, "nav-toppanel", "picked"));
}

TEST(every_page_builds_its_cards_with_ids_of_their_own)
{
    Window w;
    for (const LayoutPage& info : kWindowLayout.pages)
    {
        w.state.page    = info.page;
        const Form form = w.Pass();
        CHECK(form.blocks.size() >= 2);
        std::vector<std::string> ids;
        for (const FormBlock& block : form.blocks)
        {
            CHECK(std::ranges::find(ids, block.id) == ids.end());
            ids.push_back(block.id);
            // Every card closes what it opens.
            size_t opened = 0, closed = 0;
            for (size_t at = 0; (at = block.rml.find("<div", at)) != std::string::npos; ++at)
                ++opened;
            for (size_t at = 0; (at = block.rml.find("</div>", at)) != std::string::npos; ++at)
                ++closed;
            CHECK_EQ(opened, closed);
        }
    }
}

TEST(a_pages_controls_change_the_settings_they_show)
{
    Window w;
    w.state.page = Page::TopPanel;
    CHECK(w.settings.showBar && w.settings.barHeight == 45);
    const Form form = w.Pass({{"toppanel-top-panel-height", kChangeEvent, "52"}});
    CHECK(form.changed && w.settings.barHeight == 52);
    // Show Separator picks one of Never, Between Widgets, At Ends and Both, and nothing else with it.
    const std::string separators = "toppanel-top-panel-show-separator";
    CHECK_EQ(w.settings.panelSeparators, kAllSeparators);
    const std::pair<int, int> picks[] = {{0, 0}, {2, SeparatorBit(Separator::EndCaps)}, {1, SeparatorBit(Separator::Between)},
        {3, kAllSeparators}};
    for (const auto& [option, separators_] : picks)
    {
        w.Pass({{separators, kClickEvent, ""}});
        w.Pass({{separators + "-o-" + std::to_string(option), kClickEvent, ""}});
        CHECK_EQ(w.settings.panelSeparators, separators_);
    }
    // With the panel switched off by its page's switch, its settings are faint and take nothing.
    const Form off = w.Pass({{"toppanel-on", kClickEvent, ""}, {"toppanel-top-panel-height", kChangeEvent, "30"}});
    CHECK(off.changed && !w.settings.showBar && w.settings.barHeight == 52);
    CHECK(ClassOn(off, "toppanel-top-panel-height-box", "off"));
    // The theme's dropdown, on its own page as it themes this window too, lists every theme, and a click on one picks
    // it while the panel is off.
    w.state.page = Page::Theme;
    w.Pass({{"theme-theme-look-theme", kClickEvent, ""}});
    w.Pass({{"theme-theme-look-theme-o-1", kClickEvent, ""}});
    CHECK(w.settings.barTheme == BarTheme::UmbraDark);
    w.state.page = Page::TopPanel;
    w.Pass({{"toppanel-on", kClickEvent, ""}});
    CHECK(w.settings.showBar);
}

// Round 23: "Move the top panel ON/OFF toggle to be on the same line as the 'Top Panel' header ... it is enabling/
// disabling the entire top panel, not just its appearance settings."
TEST(the_top_panels_switch_is_beside_its_pages_title_and_no_cards)
{
    Window w;
    w.state.page = Page::TopPanel;
    const Form form = w.Pass();
    const FormBlock* head = Block(form, kPageSwitchBlock);
    CHECK(head != nullptr && Has(head->rml, "id=\"toppanel-on\""));
    CHECK(ClassOn(form, "toppanel-on", "on"));
    for (const FormBlock& block : form.blocks)
        CHECK(block.id == kPageSwitchBlock || !Has(block.rml, "card-on"));
    // Another page's title has none.
    w.state.page = Page::Theme;
    const FormBlock* theme = Block(w.Pass(), kPageSwitchBlock);
    CHECK(theme != nullptr && theme->rml.empty());
}

// Round 23: "Ensure existing settings are properly transferred" from the list of checks to the one pick.
TEST(show_separators_list_opens_on_what_a_file_saved_by_its_checks_shows)
{
    // The checks saved their bits: none, Between Widgets', End Caps' or both.
    const std::pair<int, int> saved[] = {{0, 0}, {SeparatorBit(Separator::Between), 1}, {SeparatorBit(Separator::EndCaps), 2},
        {kAllSeparators, 3}};
    for (const auto& [bits, option] : saved)
    {
        Window w;
        w.settings.panelSeparators = bits;
        w.state.page               = Page::TopPanel;
        const std::string id = "toppanel-top-panel-show-separator";
        const Form open      = w.Pass({{id, kClickEvent, ""}});
        for (int o = 0; o < 4; ++o)
            CHECK_EQ(ClassOn(open, (id + "-o-" + std::to_string(o)).c_str(), "picked"), o == option);
    }
}

TEST(a_created_widget_goes_by_its_name_on_its_chip_in_link_widgets_list_and_over_its_settings)
{
    Window w;
    w.state.page = Page::TopPanel;
    const PanelWidget made = *CreateWidget(w.settings);
    w.settings.Widget(made).name = "Mule";
    CHECK(Has(Block(w.Pass(), "toppanel-layout")->rml, ">Mule</div>"));
    w.readings.settingsOf = {PanelWidget{BarWidget::Zone}};
    const Form open = w.Pass({{"toppanel-widgets-combine-zone", kClickEvent, ""}});
    CHECK(open.popup && Has(open.popup->rml, ">Mule</div>") && !Has(open.popup->rml, "Custom Widget"));
    w.settings.Widget(BarWidget::Zone).combine = made;
    w.readings.settingsOf = {PanelWidget{BarWidget::Zone}, made};
    CHECK(Has(Block(w.Pass(), "toppanel-widgets")->rml, ">Mule</div>"));
}

TEST(a_created_widget_takes_its_name_once_its_box_is_left_and_an_empty_one_is_the_default)
{
    Window w;
    const PanelWidget made = *CreateWidget(w.settings);
    w.readings.settingsOf  = {made};
    const std::string box  = "toppanel-widgets-name-custom";
    CHECK(Has(Block(w.Pass(), "toppanel-widgets")->rml, ("id=\"" + box + "\"").c_str()));
    CHECK(w.Pass({{box, kCommitEvent, "Mule"}}).changed);
    CHECK_EQ(w.settings.Widget(made).name, std::string("Mule"));
    w.Pass({{box, kCommitEvent, ""}});
    CHECK_EQ(w.settings.Widget(made).name, std::string(kCreatedWidgetName));
    // A built-in widget has no Name box.
    w.readings.settingsOf = {PanelWidget{BarWidget::Zone}};
    CHECK(!Has(Block(w.Pass(), "toppanel-widgets")->rml, "toppanel-widgets-name-zone"));
}

TEST(a_created_widgets_edit_choice_shows_its_widget_designer_or_its_pop_out_designer_and_is_no_setting)
{
    Window w;
    const PanelWidget made = *CreateWidget(w.settings);
    w.readings.settingsOf  = {made};
    const std::string slot = std::to_string(SlotOf(made)), edit = "toppanel-widgets-edit-custom";
    const auto rml   = [](const Form& f) { return Block(f, "toppanel-widgets")->rml; };
    const auto shown = [&](const Form& f, const std::string& id) { return Has(rml(f), ("id=\"" + id + "\"").c_str()); };
    const Form first = w.Pass();
    CHECK(shown(first, edit + "-s-0") && shown(first, edit + "-s-1"));
    CHECK(shown(first, "toppanel-widgets-part-" + slot + "-end-0") && !Has(rml(first), "-card-"));
    CHECK(shown(first, "toppanel-widgets-alignment-custom") && shown(first, "toppanel-widgets-name-custom"));
    // Pop-out: its designer alone under the choice, the Name after it, and no save for a choice of what to edit.
    const Form popup = w.Pass({{edit + "-s-1", kClickEvent, ""}});
    CHECK(w.state.editSide == EditSide::Popup && !popup.changed);
    CHECK(shown(popup, "toppanel-widgets-card-" + slot + "-end-0") && !Has(rml(popup), "-part-"));
    CHECK(!shown(popup, "toppanel-widgets-alignment-custom") && shown(popup, "toppanel-widgets-name-custom") &&
          shown(popup, edit + "-s-0"));
    // A built-in widget's pop-out is fixed: no choice, its rows as before, whatever the pick.
    w.readings.settingsOf = {PanelWidget{BarWidget::Zone}, made};
    const Form pill = w.Pass();
    CHECK(!Has(rml(pill), "toppanel-widgets-edit-zone") && shown(pill, "toppanel-widgets-alignment-zone") &&
          shown(pill, edit + "-s-1"));
    w.Pass({{edit + "-s-0", kClickEvent, ""}});
    CHECK(w.state.editSide == EditSide::Widget);
}

TEST(a_created_widget_shows_the_settings_of_the_widgets_it_borrows_from_and_they_set_those_widgets)
{
    Window w;
    const PanelWidget made = *CreateWidget(w.settings), dps{BarWidget::Dps};
    w.readings.settingsOf  = {made};
    const auto rml   = [](const Form& f) { return Block(f, "toppanel-widgets")->rml; };
    const auto shown = [&](const Form& f, const char* id) { return Has(rml(f), (std::string("id=\"") + id + "\"").c_str()); };
    const char* pets = "toppanel-widgets-include-pets-custom";
    const char* ship = "toppanel-widgets-ship-custom";
    // Nothing of DPS Meter's or World Info's yet: none of their settings.
    CHECK(!shown(w.Pass(), pets) && !shown(w.Pass(), ship));
    // DPS Meter's Members card in its pop-out: Include Pets, with its other settings, and a switch there sets the
    // DPS Meter's own, which the card shows by.
    w.settings.Widget(made).popup = PopupDesignFrom(BarWidget::Custom, "dps.members");
    const Form card = w.Pass();
    CHECK(shown(card, pets) && !shown(card, ship));
    CHECK(w.settings.Widget(dps).dpsPets);
    w.Pass({{pets, kClickEvent, ""}});
    CHECK(!w.settings.Widget(dps).dpsPets && w.settings.Widget(made).dpsPets);
    // Its Ship button on a line: Tracked Ship too, as World Info's own shows while its button is.
    w.settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | world.ship");
    CHECK(shown(w.Pass(), ship));
    // What is about the created widget itself stays its own: Zone's crest borrows no Show Zone ID in Header, as its
    // pop-out's title is its own, and no second Alignment or Show Icon.
    w.settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | zone.crest world.ship");
    const std::string zone = rml(w.Pass());
    CHECK(!Has(zone, "toppanel-widgets-show-zone-id-custom"));
    const std::string alignment = "id=\"toppanel-widgets-alignment-custom\"";
    CHECK(zone.find(alignment) != std::string::npos && zone.find(alignment) == zone.rfind(alignment));
    // Job & EXP's Bar Width shows by the EXP Bar on the created widget's own lines.
    const char* barWidth = "toppanel-widgets-bar-width-custom";
    w.settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | job.jobs job.bar");
    CHECK(shown(w.Pass(), barWidth));
    w.settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | job.jobs -job.bar");
    CHECK(!shown(w.Pass(), barWidth));
    // A Pinned Status button borrows Status Timers' Display with nothing pinned, as it shows once a status is.
    w.settings.statusPins.clear();
    w.settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | statusTimers.pin1");
    CHECK(shown(w.Pass(), "toppanel-widgets-status-display-custom"));
}

TEST(a_created_widgets_pop_out_designer_is_its_sections_title_then_its_rows_with_no_note_between)
{
    Window w;
    w.readings.settingsOf = {*CreateWidget(w.settings)};
    w.state.editSide      = EditSide::Popup;
    const std::string rml = Block(w.Pass(), "toppanel-widgets")->rml;
    const size_t rows     = rml.find("<div class=\"design\">");
    const size_t title    = rml.rfind("class=\"wsection-title\"", rows);
    CHECK(rows != std::string::npos && title != std::string::npos);
    CHECK(rml.find("class=\"note\"", title) > rows);
}

TEST(create_new_widget_adds_one_at_the_rights_end_on_with_its_settings_asked_until_every_one_is_made)
{
    Window w;
    w.state.page = Page::TopPanel;
    const std::string button = "toppanel-layout-create-widget";
    const Form first = w.Pass();
    CHECK(At(Block(first, "toppanel-layout"), button) != std::string::npos);
    CHECK(At(Block(first, "toppanel-layout"), button) > At(Block(first, "toppanel-layout"), "toppanel-layout-tray-end-2"));
    const Form made = w.Pass({{button, kClickEvent, ""}});
    const PanelWidget first1{BarWidget::Custom, 0};
    CHECK(made.changed && w.state.settingsAsked == first1 && Shows(w.settings, first1));
    CHECK(w.settings.barSections[static_cast<int>(BarSection::Right)].back() == first1);
    CHECK(Has(Block(w.Pass(), "toppanel-layout")->rml, (std::string(">") + kCreatedWidgetName + "</div>").c_str()));
    const std::string full = Filled(Said(w.layout.WordOf(WindowWord::CreateWidgetAllMade).name), kCountMark, std::to_string(kMostCreatedWidgets));
    CHECK(!Has(Block(made, "toppanel-layout")->rml, full.c_str()));
    for (int i = 1; i < kMostCreatedWidgets; ++i)
        w.Pass({{button, kClickEvent, ""}});
    const Form last = w.Pass({{button, kClickEvent, ""}});
    CHECK(!last.changed && Has(Block(last, "toppanel-layout")->rml, full.c_str()));
    int created = 0;
    for (const auto& section : w.settings.barSections)
        for (const PanelWidget p : section)
            created += p.kind == BarWidget::Custom;
    CHECK_EQ(created, kMostCreatedWidgets);
}

TEST(removing_a_created_widget_whose_settings_show_asks_the_plugin_to_close_them)
{
    Window w;
    w.state.page = Page::TopPanel;
    const PanelWidget made = *CreateWidget(w.settings);
    w.readings.settingsOf  = {made};
    const std::string chip = "toppanel-layout-chip-" + std::to_string(SlotOf(made));
    w.Pass({{chip + "-remove", kClickEvent, ""}});
    CHECK(!Placed(w.settings.barSections, made) && w.state.settingsAsked == made);
    // One whose settings do not show asks for nothing.
    const PanelWidget other = *CreateWidget(w.settings);
    w.readings.settingsOf  = {PanelWidget{BarWidget::Zone}};
    w.state.settingsAsked.reset();
    w.Pass({{"toppanel-layout-chip-" + std::to_string(SlotOf(other)) + "-remove", kClickEvent, ""}});
    CHECK(!Placed(w.settings.barSections, other) && !w.state.settingsAsked);
}

TEST(a_widgets_chip_dropped_on_another_goes_before_it)
{
    Window w;
    w.state.page = Page::TopPanel;
    const std::vector<PanelWidget> left = w.settings.barSections[static_cast<int>(BarSection::Left)];
    CHECK(left.size() >= 2);
    const std::string first  = "toppanel-layout-chip-" + std::to_string(SlotOf(left[0]));
    const std::string second = "toppanel-layout-chip-" + std::to_string(SlotOf(left[1]));
    const Form form = w.Pass({{first, kDropEvent, second}});
    const std::vector<PanelWidget>& now = w.settings.barSections[static_cast<int>(BarSection::Left)];
    CHECK(form.changed && now[0] == left[1] && now[1] == left[0]);
}

TEST(a_click_on_a_chip_that_is_on_asks_for_its_settings_and_one_on_its_toggle_or_that_is_off_does_not)
{
    Window w;
    w.state.page = Page::TopPanel;
    const std::vector<PanelWidget> left = w.settings.barSections[static_cast<int>(BarSection::Left)];
    const std::string chip = "toppanel-layout-chip-" + std::to_string(SlotOf(left[1]));
    const auto settings    = [](const Form& form) { return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id); };
    const Form form = w.Pass({{chip, kClickEvent, ""}});
    CHECK(w.state.settingsAsked == left[1] && !form.scrollToTop);
    CHECK(settings(form) == form.blocks.end()); // the page has none: the panel's popup shows them, once it does
    w.state.settingsAsked.reset();
    w.Pass({{chip + "-on", kClickEvent, ""}});
    CHECK(!w.settings.Widget(left[1]).on && !w.state.settingsAsked);
    w.Pass({{chip, kClickEvent, ""}});
    CHECK(!w.state.settingsAsked);
}

TEST(the_settings_the_panels_popup_shows_are_built_on_any_page_each_widget_under_its_name)
{
    Window w;
    w.state.page = Page::TopPanel;
    const std::vector<PanelWidget> left = w.settings.barSections[static_cast<int>(BarSection::Left)];
    const std::string chip = "toppanel-layout-chip-" + std::to_string(SlotOf(left[0]));
    const auto settings    = [](const Form& form) { return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id); };
    w.readings.settingsOf = {left[0]};
    const Form one        = w.Pass();
    CHECK(settings(one) != one.blocks.end() && settings(one)->popout);
    CHECK(ClassOn(one, chip.c_str(), "picked"));
    CHECK(!Has(settings(one)->rml, "widget-name") && !Has(settings(one)->rml, "class=\"tab"));
    // A combined pill's, on another page: each widget's settings under its name, in the pill's order.
    w.state.page          = Page::TopPanel;
    w.readings.settingsOf = {left[0], left[1]};
    const Form two        = w.Pass();
    CHECK(settings(two) != two.blocks.end());
    const std::string& rml = settings(two)->rml;
    const auto first = rml.find("part-" + std::to_string(SlotOf(left[0])) + "-");
    const auto second = rml.find("part-" + std::to_string(SlotOf(left[1])) + "-");
    CHECK(first != std::string::npos && second != std::string::npos && first < second);
    size_t names = 0;
    for (size_t at = 0; (at = rml.find("widget-name", at)) != std::string::npos; ++at)
        ++names;
    CHECK_EQ(names, static_cast<size_t>(2));
    // The settings have no Clone: the Layout card's chip has it, and a click on it asks for the clone's settings.
    CHECK(!Has(rml, "clone"));
    w.state.page = Page::TopPanel;
    w.Pass({{chip + "-clone", kClickEvent, ""}});
    CHECK(w.state.settingsAsked && w.state.settingsAsked->kind == left[0].kind && w.state.settingsAsked->copy == 1);
    CHECK(Placed(w.settings.barSections, *w.state.settingsAsked));
}

TEST(the_job_widgets_bar_rows_show_with_its_exp_bar_and_job_text_with_its_job_info)
{
    Window w;
    const PanelWidget job{BarWidget::Job};
    w.settings.Widget(job).on = true;
    w.readings.settingsOf     = {job};
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    w.settings.Widget(job).design = DesignFrom(BarWidget::Job, "jobs | tonext bar");
    std::string shown = rows();
    for (const char* key : {"bar-width", "bar-height", "bar-back", "bar-color", "bar-text", "job-text"})
        CHECK(Has(shown, key));
    CHECK(!Has(shown, "job-names")); // Job Text says it all
    w.settings.Widget(job).design = DesignFrom(BarWidget::Job, "-jobs | tonext -bar");
    shown = rows();
    for (const char* key : {"bar-width", "bar-height", "bar-back", "bar-color", "bar-text", "job-text"})
        CHECK(!Has(shown, key));
}

TEST(each_job_widget_texts_alignment_shows_while_its_button_is_on)
{
    Window w;
    const PanelWidget job{BarWidget::Job};
    w.settings.Widget(job).on = true;
    w.readings.settingsOf     = {job};
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    const std::pair<const char*, const char*> texts[] = {{"jobs", "job-text-align"}, {"earned", "earned-align"},
        {"tonext", "tnl-align"}, {"percent", "percent-align"}, {"perhour", "per-hour-align"},
        {"chain", "chain-align"}};
    for (const auto& [on, key] : texts)
    {
        w.settings.Widget(job).design = DesignFrom(BarWidget::Job, std::string(on) + " bar");
        const std::string shown = rows();
        for (const auto& [other, otherKey] : texts)
            CHECK(Has(shown, otherKey) == (other == on));
    }
    // Each sets its own text's alignment.
    w.settings.Widget(job).design = DesignFrom(BarWidget::Job, "percent bar");
    w.Pass({{"toppanel-widgets-percent-align-job-s-2", kClickEvent, ""}});
    const WidgetOptions& o = w.settings.Widget(job);
    CHECK(o.percentAlign == Align::Right && o.jobInfoAlign == Align::Left && o.expBarTextAlign == Align::Center);
}

TEST(use_synced_level_shows_while_job_text_does_and_switches_the_copys_levels)
{
    Window w;
    const PanelWidget job{BarWidget::Job};
    w.settings.Widget(job).on = true;
    w.readings.settingsOf     = {job};
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    w.settings.Widget(job).design = DesignFrom(BarWidget::Job, "-jobs | tonext bar");
    CHECK(!Has(rows(), "synced-level"));
    w.settings.Widget(job).expBarText = ExpText::Jobs;
    CHECK(Has(rows(), "synced-level"));
    w.settings.Widget(job).expBarText.reset();
    w.settings.Widget(job).design = DesignFrom(BarWidget::Job, "jobs | tonext bar");
    CHECK(Has(rows(), "synced-level"));
    CHECK(!w.settings.Widget(job).syncedLevel);
    w.Pass({{"toppanel-widgets-synced-level-job", kClickEvent, ""}});
    CHECK(w.settings.Widget(job).syncedLevel);
}

TEST(the_exp_bars_colors_are_the_themes_until_one_is_picked)
{
    Window w;
    const PanelWidget job{BarWidget::Job};
    w.settings.Widget(job).on     = true;
    w.settings.Widget(job).design = DesignFrom(BarWidget::Job, "jobs | bar");
    w.readings.settingsOf         = {job};
    w.Pass({{"toppanel-widgets-bar-color-job-s-1", kClickEvent, ""}});
    const WidgetOptions& o = w.settings.Widget(job);
    // Custom starts from the theme's accent, the start of its fill's gradient.
    CHECK(o.expBarFill == w.settings.customPalette.accent && !o.expBarBack);
    w.Pass({{"toppanel-widgets-bar-color-job-s-0", kClickEvent, ""}});
    CHECK(!o.expBarFill);
}

TEST(job_text_shows_for_a_bar_saying_the_jobs_without_job_info_and_comes_last)
{
    Window w;
    const PanelWidget job{BarWidget::Job};
    w.settings.Widget(job).on = true;
    w.readings.settingsOf     = {job};
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    w.settings.Widget(job).design = DesignFrom(BarWidget::Job, "-jobs | tonext bar");
    std::string shown = rows();
    CHECK(Has(shown, "bar-text-align") && !Has(shown, "job-text"));
    w.settings.Widget(job).expBarText = ExpText::Jobs;
    shown = rows();
    CHECK(Has(shown, "job-text"));
    // Job Text is the widget's last setting but its alignment, just after it.
    w.settings.Widget(job).design = DesignFrom(BarWidget::Job, "jobs earned percent | tonext bar");
    shown = rows();
    for (const char* key : {"bar-width", "bar-height", "bar-back", "bar-color", "bar-text", "bar-text-align", "earned-align",
             "tnl-align", "percent-align"})
        CHECK(shown.find(key) < shown.find("\"toppanel-widgets-job-text-job"));
    CHECK(shown.find("\"toppanel-widgets-job-text-job") < shown.find("job-text-align"));
    w.settings.Widget(job).design = DesignFrom(BarWidget::Job, "-jobs | tonext -bar");
    CHECK(!Has(rows(), "bar-text-align"));
}

TEST(the_clocks_zones_show_with_their_buttons_and_date_format_with_local_date_written_in_todays_date)
{
    Window w;
    const PanelWidget clock{BarWidget::EarthTime};
    w.settings.Widget(clock).on = true;
    w.readings.settingsOf       = {clock};
    w.readings.today            = CalendarDay{2026, 11, 7};
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    w.settings.Widget(clock).design = DesignFrom(BarWidget::EarthTime, "time | -server -date");
    std::string shown = rows();
    CHECK(Has(shown, "local-timezone") && !Has(shown, "secondary-timezone") && !Has(shown, "date-format"));
    w.settings.Widget(clock).design = DesignFrom(BarWidget::EarthTime, "-time | server date");
    shown = rows();
    CHECK(!Has(shown, "local-timezone") && Has(shown, "secondary-timezone") && Has(shown, "date-format"));
    // Each format is offered as today reads in it.
    const auto says = [&](const char* text) {
        return std::ranges::any_of(w.Pass().values, [&](const FormValue& v) { return v.kind == FormValueKind::Text && v.text == text; });
    };
    w.settings.Widget(clock).dateFormat = DateFormat::MonthDay;
    CHECK(says("November 7th"));
    w.settings.Widget(clock).dateFormat = DateFormat::DayMonthYear;
    CHECK(says("07/11/2026") && !says("November 7th"));
}

TEST(the_widget_layout_cards_reset_arrow_shows_once_it_was_changed_and_puts_every_widget_back)
{
    Window w;
    w.state.page = Page::TopPanel;
    const char* reset = "toppanel-layout-reset";
    const auto hidden = [&] { return ClassOn(w.Pass(), reset, kHiddenClass); };
    CHECK(hidden());
    MoveWidget(w.settings.barSections, BarSection::Center, 0, BarSection::Right, 0);
    CHECK(!hidden());
    w.Pass({{reset, kClickEvent, ""}});
    CHECK(w.settings.barSections == DefaultPlacement());
    // The card stays open: the arrow is no click on its head.
    CHECK(!w.state.form.collapsed.contains("toppanel-layout"));
}

TEST(the_reset_card_asks_twice)
{
    Window w;
    w.state.page         = Page::ConfigMenu;
    w.settings.barHeight = 60;
    w.Pass({{"configmenu-reset-reset-all-settings", kClickEvent, ""}});
    CHECK(w.state.confirmReset && w.settings.barHeight == 60);
    const Form form = w.Pass({{"configmenu-reset-reset-everything", kClickEvent, ""}});
    CHECK(form.changed && !w.state.confirmReset && w.settings.barHeight == DefaultSettings().barHeight);
    // It stands under the cards on its own, with no card around it.
    const FormBlock* reset = Block(form, "configmenu-reset");
    CHECK(reset != nullptr && reset->bare && !Has(reset->rml, "card-head"));
    CHECK(!Block(form, "configmenu-settings-window")->bare);
}

TEST(the_debug_mode_card_shows_its_switch_alone_until_debug_mode_is_on)
{
    Window w;
    w.state.page   = Page::ConfigMenu;
    const Form off = w.Pass();
    CHECK(ClassOn(off, "configmenu-debug-mode-debug-report", kOffClass));
    CHECK(ClassOn(off, "configmenu-debug-mode-mobs-outlined-label-row", kOffClass));
    w.Pass({{"configmenu-debug-mode-debug-report", kClickEvent, ""}});
    CHECK(!w.state.debugRequested);
    const Form on = w.Pass({{"configmenu-debug-mode-on", kClickEvent, ""}});
    CHECK(w.settings.debugMode && on.changed);
    CHECK(!ClassOn(on, "configmenu-debug-mode-mobs-outlined-label-row", kOffClass));
    const Form asked = w.Pass({{"configmenu-debug-mode-debug-report", kClickEvent, ""}});
    CHECK(w.state.debugRequested);
    // What this frame read comes after the buttons.
    const FormBlock* card = Block(asked, "configmenu-debug-mode");
    CHECK(At(card, "configmenu-debug-mode-debug-report") < At(card, "configmenu-debug-mode-mobs-outlined"));
}

TEST(a_build_that_watches_has_a_watch_button_and_the_card_says_where_the_last_report_went)
{
    Window w;
    w.state.page         = Page::ConfigMenu;
    w.settings.debugMode = true;
    const char* watch    = "configmenu-debug-mode-watch";
    CHECK(!Has(Block(w.Pass(), "configmenu-debug-mode")->rml, watch)); // a build with nothing to watch
    w.readings.watching = false;
    const std::string start = Block(w.Pass(), "configmenu-debug-mode")->rml;
    CHECK(Has(start, w.layout.WordOf(WindowWord::DebugReportWatch).name));
    w.Pass({{watch, kClickEvent, ""}});
    CHECK(w.state.watchRequested);
    w.readings.watching = true;
    CHECK(Has(Block(w.Pass(), "configmenu-debug-mode")->rml, w.layout.WordOf(WindowWord::DebugReportStop).name));
    // No report yet, no line for one; then the file's name.
    CHECK(!Has(start, "debug-20261015"));
    const std::string report = "C:\\PhoenixXI\\logs\\headsup\\debug-20261015-101500.txt";
    w.readings.lastReport    = &report;
    const std::string saved  = Block(w.Pass(), "configmenu-debug-mode")->rml;
    CHECK(Has(saved, "debug-20261015-101500.txt") && !Has(saved, "PhoenixXI"));
}

TEST(logging_is_a_switch_of_the_debug_mode_card_that_names_its_file)
{
    Window w;
    w.state.page       = Page::ConfigMenu;
    const char* toggle = "configmenu-debug-mode-logging";
    CHECK(ClassOn(w.Pass(), "configmenu-debug-mode-logging-label-row", kOffClass));
    w.Pass({{toggle, kClickEvent, ""}});
    CHECK(!w.settings.logging); // the card is its title alone
    w.settings.debugMode = true;
    const Form on        = w.Pass({{toggle, kClickEvent, ""}});
    CHECK(w.settings.logging && on.changed);
    const FormBlock* card = Block(on, "configmenu-debug-mode");
    CHECK(At(card, "configmenu-debug-mode-debug-report") < At(card, toggle));
    CHECK(At(card, toggle) < At(card, "configmenu-debug-mode-mobs-outlined"));
    // No file until a note opens one, then its name.
    CHECK(!Has(card->rml, "headsup-20261022"));
    const std::string file = "C:\\PhoenixXI\\logs\\headsup\\headsup-20261022-101500.txt";
    w.readings.logFile     = &file;
    const std::string named = Block(w.Pass(), "configmenu-debug-mode")->rml;
    CHECK(Has(named, "headsup-20261022-101500.txt") && !Has(named, "PhoenixXI"));
}

TEST(a_build_that_exports_its_layout_has_an_export_button_after_the_report_and_the_watch)
{
    Window w;
    w.state.page         = Page::ConfigMenu;
    w.settings.debugMode = true;
    const char* exporting = "configmenu-debug-mode-export";
    CHECK(!Has(Block(w.Pass(), "configmenu-debug-mode")->rml, exporting)); // a release build
    w.readings.watching   = false;
    w.readings.exportable = true;
    const Form exportable = w.Pass();
    const FormBlock* card = Block(exportable, "configmenu-debug-mode");
    CHECK(At(card, "configmenu-debug-mode-debug-report") < At(card, "configmenu-debug-mode-watch"));
    CHECK(At(card, "configmenu-debug-mode-watch") < At(card, exporting));
    w.Pass({{exporting, kClickEvent, ""}});
    CHECK(w.state.exportRequested);
    w.state.exportRequested = false;
    w.settings.debugMode    = false; // the card is its title alone
    w.Pass({{exporting, kClickEvent, ""}});
    CHECK(!w.state.exportRequested);
}

TEST(a_key_row_takes_the_next_key_pressed_that_was_not_held)
{
    Window w;
    w.state.page = Page::UserInterface;
    std::vector<uint8_t> down = {0x11}; // Ctrl is held as the button is clicked
    const auto pass = [&](std::vector<FormEvent> events) {
        Form form(std::move(events), w.state.form,
            [&](uint8_t vk) { return std::ranges::find(down, vk) != down.end(); });
        BuildMenu(form, w.settings, w.readings, w.state, w.fonts, w.menuFonts);
        return form.changed;
    };
    const size_t before = w.settings.keepPointerKeys.size();
    pass({{"userinterface-mouse-pointer-keep-pointer-add", kClickEvent, ""}});
    CHECK(w.state.keyCapture.on);
    pass({});
    CHECK(w.state.keyCapture.on && w.settings.keepPointerKeys.size() == before); // Ctrl was held already
    down.push_back(0x70); // F1
    const bool changed = pass({});
    CHECK(changed && !w.state.keyCapture.on && w.settings.keepPointerKeys.size() == before + 1);
    CHECK_EQ(w.settings.keepPointerKeys.back(), uint8_t{0x70});
}

TEST(only_the_lines_above_the_bottom_one_have_an_alignment)
{
    // The bottom line stays centered on the game's name and the others are set against it.
    Window w;
    w.state.page = Page::Mobs;
    for (int tab = 0; tab < kPlateLines; ++tab)
    {
        w.state.design.kind     = PlateKind::Mobs;
        w.state.design.styleTab = tab;
        w.settings.Kind(PlateKind::Mobs).lines[tab].syncWith = kNoSync;
        const Form form       = w.Pass();
        const FormBlock* card = Block(form, "mobs-line-style");
        const std::string line = "mobs" + std::to_string(tab);
        CHECK(card != nullptr && Has(card->rml, ("mobs-line-style-text-size-" + line).c_str()));
        CHECK_EQ(Has(card->rml, ("mobs-line-style-alignment-" + line).c_str()), tab < kPlateLines - 1);
    }
}

TEST(show_spell_reach_starts_at_a_quarter_more_and_its_slider_steps_by_a_twentieth)
{
    Window w;
    CHECK_EQ(w.settings.spellReachScale, 1.25f);
    CHECK(w.Pass({{"entities-nameplates-show-spell-reach", kChangeEvent, "15"}}).changed);
    CHECK_EQ(w.settings.spellReachScale, 1.75f);
    w.Pass({{"entities-nameplates-show-spell-reach", kChangeEvent, "0"}});
    CHECK_EQ(w.settings.spellReachScale, 1.0f);
}

TEST(snap_when_in_range_sits_under_show_spell_reach_and_fades_while_that_is_off)
{
    Window w;
    const char* row = "entities-nameplates-snap-in-range-label-row";
    const Form shown = w.Pass();
    CHECK(!ClassOn(shown, row, "off")); // Show Spell Reach starts on
    CHECK(Has(Block(shown, "entities-nameplates")->rml, (std::string("class=\"row indent\" id=\"") + row + "\"").c_str()));
    CHECK(w.Pass({{"entities-nameplates-snap-in-range", kClickEvent, ""}}).changed);
    CHECK(w.settings.snapInRange);
    w.Pass({{"entities-nameplates-show-spell-reach", kChangeEvent, "0"}});
    CHECK(ClassOn(w.Pass(), row, "off"));
}

TEST(show_line_to_entity_shows_under_stack_names_only_while_that_is_on)
{
    Window w;
    const char* row = "entities-nameplates-stack-line-to-entity-label-row";
    CHECK(ClassOn(w.Pass(), row, "off")); // Stack Names starts off
    w.settings.stackNames = true;
    const Form on         = w.Pass();
    CHECK(!ClassOn(on, row, "off"));
    CHECK(Has(Block(on, "entities-nameplates")->rml, (std::string("class=\"row indent\" id=\"") + row + "\"").c_str()));
    CHECK(w.Pass({{"entities-nameplates-stack-line-to-entity", kClickEvent, ""}}).changed);
    CHECK(!w.settings.stackLine);
}

TEST(force_vanilla_text_fades_the_text_sizes_and_each_kinds_name_line)
{
    Window w;
    const char* const rows[] = {"entities-nameplates-scale-with-distance-label-row", "entities-nameplates-min-size-label-row",
        "entities-nameplates-max-size-label-row"};
    const auto lineBox = [](Page page, int line) {
        return std::string(kWindowLayout.PageOf(page).key) + "-nameplate-design-design-" + KindKey(*KindOfPage(page)) + "-" +
               std::to_string(line);
    };
    const Page kindPages[] = {Page::Mobs, Page::Players, Page::Self, Page::Npcs, Page::Pets};
    const Form off = w.Pass();
    for (const char* row : rows)
        CHECK(!ClassOn(off, row, "off"));
    CHECK(w.Pass({{"entities-nameplates-force-vanilla-text", kClickEvent, ""}}).changed);
    CHECK(w.settings.forceVanillaText);
    const Form on = w.Pass();
    for (const char* row : rows)
        CHECK(ClassOn(on, row, "off"));
    for (const Page page : kindPages)
    {
        w.state.page = page;
        const Form design = w.Pass();
        CHECK(ClassOn(design, lineBox(page, kBottomLine).c_str(), "off"));
        CHECK(!ClassOn(design, lineBox(page, kTopLine).c_str(), "off"));
    }
}

TEST(badge_text_goes_with_the_nameplates)
{
    Window w;
    w.state.page = Page::Mobs;
    CHECK(!ClassOn(w.Pass(), "mobs-badges", "off"));
    w.settings.nameplates = false;
    const Form off        = w.Pass();
    CHECK(ClassOn(off, "mobs-badges", "off"));
    // Moved to a card that stays, the settings still go with the nameplates.
    test::EditedLayout edited;
    edited.MoveSetting("weak-color", "visibility", 0);
    w.layout = edited.Layout();
    CHECK(ClassOn(w.Pass(), "mobs-visibility-weak-color-label-row", "off"));
}

TEST(a_page_whose_cards_are_all_switched_off_says_what_switches_them_on)
{
    const auto shown = [](const Form& form) {
        std::vector<std::string> ids;
        for (const FormBlock& block : form.blocks)
            if (block.id != kSidebarBlock && block.id != kPageSwitchBlock && !ClassOn(form, block.id.c_str(), "off")) ids.push_back(block.id);
        return ids;
    };
    Window w;
    CHECK(shown(w.Pass()).size() > 1u);
    w.settings.enabled = false;
    const std::vector<std::string> off = shown(w.Pass());
    CHECK_EQ(off.size(), size_t{1}); // the one card that says HeadsUp is off
    // The HeadsUp Config page, which switches HeadsUp on, keeps its cards.
    w.state.page = Page::ConfigMenu;
    const Form config = w.Pass({{"configmenu-settings-window-enable-headsup", kClickEvent, ""}});
    CHECK(w.settings.enabled && config.changed);
    // With the widget panel off, its widgets' page has nothing to set either.
    w.settings.showBar = false;
    w.state.page       = Page::TopPanel;
    CHECK_EQ(shown(w.Pass()).size(), size_t{1});
    CHECK(shown(w.Pass()) != off);
    // The Combat Text page always has its Visibility card, whatever Combat Popups is.
    w.settings.combatPopupMode = PopupMode::Vanilla;
    w.state.page               = Page::CombatText;
    const std::vector<std::string> combat = shown(w.Pass());
    CHECK(combat.size() == 2 && combat.back() == "combattext-combat-visibility"); // after the page's description
}

TEST(the_cursor_style_list_has_headsups_styles_then_the_folders_files)
{
    Window w;
    w.state.page = Page::TargetCursor;
    const std::vector<std::string> files{"Gold Arrow", "sword"};
    w.readings.cursorFiles = &files;
    const char* list = "targetcursor-target-cursor-cursor-style";
    const Form open  = w.Pass({{list, kClickEvent, ""}});
    CHECK(open.popup && w.state.cursorsRequested); // opening it asks for the folder to be read again
    // Each of HeadsUp's own styles, then each file of the folder: six rows, the last the second file.
    CHECK(Has(open.popup->rml, "targetcursor-target-cursor-cursor-style-o-5") && !Has(open.popup->rml, "targetcursor-target-cursor-cursor-style-o-6"));
    CHECK(Has(open.popup->rml, ">Gold Arrow<") && Has(open.popup->rml, ">sword<"));
    CHECK(ClassOn(open, "targetcursor-target-cursor-cursor-style-o-0", "picked")); // the game's own, a new install's
    w.state.cursorsRequested = false;
    w.Pass();
    CHECK(!w.state.cursorsRequested); // once, when it opens: not every pass it stays open
    // A file is the File style with its name; HeadsUp's own styles have no file.
    CHECK(w.Pass({{"targetcursor-target-cursor-cursor-style-o-5", kClickEvent, ""}}).changed);
    CHECK(w.settings.cursorStyle == CursorStyle::File && w.settings.cursorFile == "sword");
    w.Pass({{list, kClickEvent, ""}});
    w.Pass({{"targetcursor-target-cursor-cursor-style-o-3", kClickEvent, ""}});
    CHECK(w.settings.cursorStyle == CursorStyle::Chocobo);
    // A file the folder no longer has stays chosen, and listed, until another is picked.
    w.settings.cursorStyle = CursorStyle::File;
    w.settings.cursorFile  = "gone";
    const Form kept = w.Pass({{list, kClickEvent, ""}});
    CHECK(Has(kept.popup->rml, ">gone<") && ClassOn(kept, "targetcursor-target-cursor-cursor-style-o-6", "picked"));
    CHECK(w.settings.cursorStyle == CursorStyle::File && w.settings.cursorFile == "gone");
}

TEST(the_cursor_icon_list_has_vanilla_the_chocobo_then_the_folders_files)
{
    Window w;
    const std::vector<std::string> files{"Gold Arrow", "sword"};
    w.readings.cursorFiles = &files;
    w.state.page           = Page::UserInterface;
    const std::string list = "userinterface-mouse-pointer-pointer-icon";
    const auto option      = [&](int n) { return list + "-o-" + std::to_string(n); };
    const Form open        = w.Pass({{list, kClickEvent, ""}});
    CHECK(open.popup && w.state.cursorsRequested); // opening it asks for the folder to be read again
    CHECK(Has(open.popup->rml, option(3).c_str()) && !Has(open.popup->rml, option(4).c_str()));
    CHECK(Has(open.popup->rml, ">Gold Arrow<") && Has(open.popup->rml, ">sword<"));
    CHECK(ClassOn(open, option(0).c_str(), "picked")); // the game's own, a new install's
    CHECK(w.Pass({{option(1), kClickEvent, ""}}).changed);
    CHECK(w.settings.pointerIcon == PointerIcon::Chocobo && w.settings.pointerFile.empty());
    w.Pass({{list, kClickEvent, ""}});
    w.Pass({{option(3), kClickEvent, ""}});
    CHECK(w.settings.pointerIcon == PointerIcon::File && w.settings.pointerFile == "sword");
    // The target cursor's pick is its own.
    CHECK(w.settings.cursorStyle == kDefaultCursorStyle && w.settings.cursorFile.empty());
    // A file the folder no longer has stays chosen, and listed, until another is picked.
    w.settings.pointerFile = "gone";
    const Form kept        = w.Pass({{list, kClickEvent, ""}});
    CHECK(Has(kept.popup->rml, ">gone<") && ClassOn(kept, option(4).c_str(), "picked"));
    w.Pass({{option(0), kClickEvent, ""}});
    CHECK(w.settings.pointerIcon == PointerIcon::Vanilla && w.settings.pointerFile.empty());
}

TEST(a_style_picked_comes_at_its_own_width_for_the_height_set)
{
    // The feather is slender, the triangle wide and a picture square: a style picked would otherwise be squeezed
    // into the width of the one before.
    Window w;
    w.state.page = Page::TargetCursor;
    const char* list = "targetcursor-target-cursor-cursor-style";
    w.settings.cursorHeight = 40;
    w.settings.cursorWidth  = 11;
    const auto pick = [&](int option) {
        w.Pass({{list, kClickEvent, ""}});
        w.Pass({{(std::string(list) + "-o-" + std::to_string(option)).c_str(), kClickEvent, ""}});
        return w.settings.cursorWidth;
    };
    CHECK_EQ(pick(1), 50); // the triangle, 0.8 as tall as wide
    CHECK_EQ(pick(3), 40); // the chocobo
    CHECK_EQ(pick(2), 19); // the feather, 2.155 times as tall as wide
    // The width is the player's from there: the same style picked again, or a pass with no pick, leaves it.
    w.settings.cursorWidth = 30;
    CHECK_EQ(pick(2), 30);
    w.Pass();
    CHECK_EQ(w.settings.cursorWidth, 30);
    // The game's own cursor has no width to set.
    CHECK_EQ(pick(0), 30);
}

TEST(the_games_own_cursor_has_no_settings_and_a_picture_no_color)
{
    Window w;
    w.state.page = Page::TargetCursor;
    const auto hidden = [&](const Form& form, const char* row) { return ClassOn(form, row, "off"); };
    w.settings.cursorStyle = CursorStyle::Feather;
    const Form feather     = w.Pass();
    CHECK(!hidden(feather, "targetcursor-target-cursor-width-label-row") && !hidden(feather, "targetcursor-target-cursor-color-label-row"));
    w.settings.cursorStyle = CursorStyle::Chocobo;
    const Form chocobo = w.Pass();
    CHECK(!hidden(chocobo, "targetcursor-target-cursor-width-label-row") && !hidden(chocobo, "targetcursor-target-cursor-edge-color-label-row"));
    CHECK(hidden(chocobo, "targetcursor-target-cursor-color-label-row")); // it keeps its own colors
    w.settings.cursorStyle = CursorStyle::Vanilla;
    const Form vanilla = w.Pass();
    for (const char* row : {"targetcursor-target-cursor-width-label-row", "targetcursor-target-cursor-float-label-row",
             "targetcursor-target-cursor-color-label-row", "targetcursor-target-cursor-edge-color-label-row"})
        CHECK(hidden(vanilla, row));
    CHECK(!hidden(vanilla, "targetcursor-target-cursor-cursor-style-label-row")); // the list stays, to pick another
}

TEST(one_nameplate_opacity_card_sits_under_nameplates_on_the_entities_page)
{
    const std::string card = "entities-nameplate-opacity";
    Window w;
    const Form form = w.Pass();
    const auto at   = [&](const char* id) {
        return std::ranges::find_if(form.blocks, [&](const FormBlock& b) { return b.id == id; }) - form.blocks.begin();
    };
    CHECK_EQ(at(card.c_str()), at("entities-nameplates") + 1);
    const FormBlock* block = Block(form, card.c_str());
    for (const char* control : {"-no-target", "-not-targeted", "-is-targeted", "-fade-in"})
        CHECK(Has(block->rml, (card + control).c_str()));
    // The range is the fade's own: it shows once Fade In is on.
    CHECK(ClassOn(form, (card + "-range-label-row").c_str(), "off"));
    const Form faded = w.Pass({{card + "-fade-in", kClickEvent, ""}});
    CHECK(faded.changed && w.settings.opacity.fadeIn);
    CHECK(!ClassOn(faded, (card + "-range-label-row").c_str(), "off"));
    w.Pass({{card + "-not-targeted", kChangeEvent, "35"}});
    CHECK_EQ(w.settings.opacity.notTargeted, 35);
    w.settings.nameplates = false;
    CHECK(ClassOn(w.Pass(), card.c_str(), "off"));
    w.settings.nameplates = true;
    for (const Page page : {Page::Mobs, Page::Players, Page::Npcs, Page::Pets, Page::Self})
    {
        w.state.page = page;
        CHECK(Block(w.Pass(), (std::string(kWindowLayout.PageOf(page).key) + "-nameplate-opacity").c_str()) == nullptr);
    }
}

TEST(the_fishing_bar_page_shows_its_bars_settings_only_for_headsups_fish_stamina_and_places_it_on_the_screen)
{
    Window w;
    w.state.page           = Page::FishingBar;
    w.readings.screenWidth = 1920;
    w.readings.screenHeight = 1080;
    w.settings.fishStamina = FishBarShown::Vanilla;
    const std::string card = "fishingbar-fishing-appearance", pick = card + "-fishing-bar", width = card + "-fishing-bar-width";
    CHECK(At(Block(w.Pass(), card.c_str()), width) == std::string::npos);
    CHECK(w.Pass({{pick, kClickEvent, ""}}).popup);
    CHECK(w.Pass({{pick + "-o-2", kClickEvent, ""}}).changed);
    CHECK(w.settings.fishStamina == FishBarShown::HeadsUp);
    CHECK(At(Block(w.Pass(), card.c_str()), width) != std::string::npos);
    w.Pass({{card + "-fishing-bar-x", kChangeEvent, "5000"}, {card + "-fishing-bar-y", kChangeEvent, "5000"}});
    CHECK(w.settings.fishBarX == 1920 && w.settings.fishBarY == 1080);
    // Right and low on the screen it grows to the left and up, its right end at 1,500 + 300 and its foot at 900 + 18.
    w.settings.fishBarX = 1500, w.settings.fishBarY = 900;
    w.Pass({{width, kChangeEvent, "400"}, {card + "-fishing-bar-height", kChangeEvent, "30"}});
    CHECK(w.settings.fishBarWidth == 400 && w.settings.fishBarX == 1400);
    CHECK(w.settings.fishBarHeight == 30 && w.settings.fishBarY == 888);
    w.Pass({{card + "-fishing-bar-spent-opacity", kChangeEvent, "35"}, {card + "-fishing-bar-background", kClickEvent, ""}});
    CHECK(w.settings.fishSpentOpacity == 35 && w.settings.fishBarBackground);
}

TEST(the_case_cards_buttons_ask_the_plugin_once)
{
    Window w;
    w.state.page           = Page::FishingBar;
    const std::string card = "fishingbar-fishing-case", test = card + "-case-test", move = card + "-case-move";
    // Switched off, its rows take no clicks.
    w.Pass({{test, kClickEvent, ""}, {move, kClickEvent, ""}});
    CHECK(!w.state.caseTestRequested && !w.state.caseMoveRequested);
    w.Pass({{card + "-on", kClickEvent, ""}});
    CHECK(w.settings.fishCase);
    w.Pass({{test, kClickEvent, ""}});
    CHECK(w.state.caseTestRequested && !w.state.caseMoveRequested);
    w.Pass({{move, kClickEvent, ""}});
    CHECK(w.state.caseMoveRequested);
    CHECK(w.Pass({{card + "-case-scale", kChangeEvent, "150"}}).changed);
    CHECK_EQ(w.settings.fishCaseScale, 150);
    w.Pass({{card + "-case-background", kClickEvent, ""}});
    CHECK(!w.settings.fishCaseBackground);
}

TEST(the_pages_of_the_kinds_with_status_icons_set_how_many_a_nameplate_shows)
{
    Window w;
    for (const Page page : {Page::Players, Page::Self})
    {
        w.state.page           = page;
        const std::string list = std::string(kWindowLayout.PageOf(page).key) + "-nameplate-design-max-icons-shown";
        CHECK(w.Pass({{list, kClickEvent, ""}}).popup);
        CHECK(w.Pass({{list + "-o-2", kClickEvent, ""}}).changed); // the list starts at one icon
        CHECK_EQ(w.settings.Kind(*KindOfPage(page)).maxIcons, 3);
    }
    CHECK_EQ(w.settings.Kind(PlateKind::Mobs).maxIcons, kCountedIcons);
    for (const Page page : {Page::Mobs, Page::Npcs, Page::Pets})
    {
        w.state.page          = page;
        const std::string card = std::string(kWindowLayout.PageOf(page).key) + "-nameplate-design";
        const Form form        = w.Pass();
        CHECK(!Has(Block(form, card.c_str())->rml, "max-icons-shown"));
    }
}

TEST(the_pages_of_the_kinds_with_an_hp_bar_switch_gray_out_name_by_hp)
{
    Window w;
    for (const Page page : {Page::Mobs, Page::Players, Page::Self, Page::Pets})
    {
        w.state.page            = page;
        const std::string flick = std::string(kWindowLayout.PageOf(page).key) + "-nameplate-design-gray-name-by-hp";
        CHECK(w.Pass({{flick, kClickEvent, ""}}).changed);
        CHECK(w.settings.Kind(*KindOfPage(page)).grayByHp);
    }
    w.state.page = Page::Npcs;
    const std::string card = std::string(kWindowLayout.PageOf(Page::Npcs).key) + "-nameplate-design";
    CHECK(!Has(Block(w.Pass(), card.c_str())->rml, "gray-name-by-hp"));
    CHECK(!w.settings.Kind(PlateKind::Npcs).grayByHp);
}

TEST(a_lines_padding_slides_below_zero_to_sink_it_into_the_line_under_it)
{
    Window w;
    w.state.page = Page::Mobs;
    CHECK(w.Pass({{"mobs-line-style-padding-mobs0", kChangeEvent, "-5"}}).changed);
    CHECK_EQ(w.settings.Kind(PlateKind::Mobs).lines[0].padding, -5);
    w.Pass({{"mobs-line-style-padding-mobs0", kChangeEvent, "-8"}});
    CHECK_EQ(w.settings.Kind(PlateKind::Mobs).lines[0].padding, kMinLinePadding);
}

TEST(a_lines_glow_can_be_switched_off_for_combat_once_it_has_a_glow)
{
    Window w;
    w.state.page = Page::Players;
    const char* row = "players-line-style-disable-glow-in-combat-players0-label-row";
    w.settings.Kind(PlateKind::Players).lines[0].glow = 0;
    CHECK(ClassOn(w.Pass(), row, "off")); // no glow, nothing to switch off
    w.settings.Kind(PlateKind::Players).lines[0].glow = 80;
    CHECK(!ClassOn(w.Pass(), row, "off"));
    CHECK(w.Pass({{"players-line-style-disable-glow-in-combat-players0", kClickEvent, ""}}).changed);
    CHECK(w.settings.Kind(PlateKind::Players).lines[0].glowOffInCombat);
}

TEST(a_color_off_its_default_has_an_arrow_that_puts_it_back)
{
    Window w;
    w.state.page      = Page::Colors;
    const char* arrow = "colors-colors-claim-status-claimed-yours-claim-colors-reset";
    const Color original = w.settings.palette.claim[static_cast<int>(ClaimState::Yours)];
    CHECK(ClassOn(w.Pass(), arrow, "hidden")); // nothing to put back
    w.settings.palette.claim[static_cast<int>(ClaimState::Yours)] = Color{{0.1f, 0.2f, 0.3f}};
    const Form moved = w.Pass();
    CHECK(!ClassOn(moved, arrow, "hidden"));
    CHECK(ClassOn(moved, "colors-colors-claim-status-unclaimed-claim-colors-reset", "hidden")); // each color its own
    w.settings.palette.claim[static_cast<int>(ClaimState::CalledForHelp)] = Color{{0.1f, 0.2f, 0.3f}};
    w.Pass({{"colors-colors-claim-status-called-for-help-claim-colors-reset", kClickEvent, ""}});
    CHECK(w.settings.palette.claim[static_cast<int>(ClaimState::CalledForHelp)] == Settings{}.palette.claim[static_cast<int>(ClaimState::CalledForHelp)]);
    const Form back = w.Pass({{arrow, kClickEvent, ""}});
    CHECK(back.changed && w.settings.palette.claim[static_cast<int>(ClaimState::Yours)] == original);
    CHECK(ClassOn(back, arrow, "hidden"));
    // A badge color has one too.
    w.state.page = Page::Mobs;
    w.settings.weakBadgeColor = Color{{0.0f, 0.0f, 0.0f}};
    w.Pass({{"mobs-badges-weak-color-reset", kClickEvent, ""}});
    CHECK(w.settings.weakBadgeColor == Settings{}.weakBadgeColor);
}

TEST(the_separator_style_is_picked_from_a_list_whose_first_row_is_none_and_is_the_themes)
{
    Window w;
    w.state.page     = Page::Theme;
    const char* list = "theme-theme-style-separator-style";
    const Form open  = w.Pass({{list, kClickEvent, ""}});
    CHECK(open.popup);
    CHECK(ClassOn(open, "theme-theme-style-separator-style-o-3", "picked")); // the diamond, Phoenix Gold's
    CHECK(w.Pass({{"theme-theme-style-separator-style-o-0", kClickEvent, ""}}).changed);
    CHECK(w.settings.barTheme == BarTheme::Custom && OwnPalette(w.settings).separator == DashMark::None);
}

TEST(a_page_moved_in_the_layout_moves_in_the_sidebar_and_opens_by_its_key)
{
    test::EditedLayout edited;
    edited.MovePage("configmenu", 0);
    Window w;
    w.layout              = edited.Layout();
    const Form form       = w.Pass();
    const FormBlock& side = form.blocks.front();
    CHECK(At(&side, "nav-configmenu") < At(&side, "nav-entities"));
    w.Pass({{"nav-configmenu", kClickEvent, ""}});
    CHECK(w.state.page == Page::ConfigMenu);
    CHECK(w.layout.PageNamed("configmenu") == Page::ConfigMenu);
    CHECK(!w.layout.PageNamed("debug"));
}

TEST(a_setting_is_indented_where_the_layout_says_so)
{
    const auto indented = [](const Form& form, const char* row) {
        return Has(Block(form, "entities-nameplates")->rml, (std::string("class=\"row indent\" id=\"") + row + "\"").c_str());
    };
    constexpr const char* kStack = "entities-nameplates-stack-names-label-row";
    constexpr const char* kMin   = "entities-nameplates-min-size-label-row";
    Window w;
    CHECK(indented(w.Pass(), kMin) && !indented(w.Pass(), kStack)); // the sizes under Scale with Distance
    test::EditedLayout edited;
    edited.SetIndent("stack-names", true);
    edited.SetIndent("min-size", false);
    w.layout        = edited.Layout();
    const Form form = w.Pass();
    CHECK(indented(form, kStack) && !indented(form, kMin));
    CHECK(!indented(form, "entities-nameplates-vertical-offset-label-row")); // the indent ends with its setting
}

TEST(renaming_a_page_a_card_and_a_setting_changes_no_control_id)
{
    test::EditedLayout edited;
    edited.RenamePage("userinterface", "Pointer");
    edited.RenameCard("mouse-pointer", "Mouse");
    edited.RenameSetting("pointer-fix", "a fix of the pointer"); // shown as written, small letters and all
    Window w;
    w.layout     = edited.Layout();
    w.state.page = Page::UserInterface;
    const Form form = w.Pass({{"userinterface-mouse-pointer-pointer-fix", kClickEvent, ""}});
    CHECK(form.changed && !w.settings.fixPointer);
    const FormBlock* card = Block(form, "userinterface-mouse-pointer");
    CHECK(card != nullptr && Has(card->rml, ">Mouse<") && Has(card->rml, ">a fix of the pointer<"));
    CHECK(Has(form.blocks.front().rml, ">Pointer<"));
}

TEST(a_setting_moved_to_another_card_works_there_and_sets_only_its_own_key)
{
    test::EditedLayout edited;
    edited.MoveSetting("pointer-fix", "settings-window", 0);
    Window w;
    w.layout              = edited.Layout();
    w.state.page          = Page::ConfigMenu;
    const Settings before = w.settings;
    const Form form       = w.Pass({{"configmenu-settings-window-pointer-fix", kClickEvent, ""}});
    CHECK(form.changed && !w.settings.fixPointer);
    CHECK_EQ(KeysChanged(before, w.settings).size(), size_t{1});
    // It comes first in its new card, and is gone from its old one.
    const FormBlock* card = Block(form, "configmenu-settings-window");
    CHECK(At(card, "configmenu-settings-window-pointer-fix") < At(card, "configmenu-settings-window-font"));
    w.state.page = Page::UserInterface;
    CHECK(At(Block(w.Pass(), "userinterface-mouse-pointer"), "userinterface-mouse-pointer-pointer-fix") == std::string::npos);
}

TEST(a_setting_moved_to_another_page_hides_as_it_would_at_home)
{
    test::EditedLayout edited;
    edited.MoveSetting("min-size", "debug-mode", 0);
    Window w;
    w.layout                     = edited.Layout();
    w.state.page                 = Page::ConfigMenu;
    w.settings.scaleWithDistance = false;
    CHECK(ClassOn(w.Pass(), "configmenu-debug-mode-min-size-label-row", kOffClass));
    w.settings.scaleWithDistance = true;
    const Form form = w.Pass({{"configmenu-debug-mode-min-size", kChangeEvent, "75"}});
    CHECK(!ClassOn(form, "configmenu-debug-mode-min-size-label-row", kOffClass));
    CHECK(form.changed && w.settings.scaleMin == 75);
}

TEST(a_card_moved_to_another_page_shows_there_with_its_settings)
{
    test::EditedLayout edited;
    edited.MoveCard("mouse-pointer", "configmenu", 0);
    Window w;
    w.layout     = edited.Layout();
    w.state.page = Page::ConfigMenu;
    const Form form = w.Pass({{"configmenu-mouse-pointer-pointer-fix", kClickEvent, ""}});
    CHECK(form.blocks.size() > 2 && form.blocks[2].id == "configmenu-mouse-pointer"); // after the sidebar and the title's switch
    CHECK(form.changed && !w.settings.fixPointer);
}

TEST(the_visibility_rows_come_in_the_layouts_order)
{
    test::EditedLayout edited;
    edited.SwapRows("visibility", 0, 1);
    Window w;
    w.state.page             = Page::Mobs;
    const auto order = [&](const Form& form) {
        const FormBlock* card = Block(form, "mobs-visibility");
        return At(card, "mobs-visibility-aggressive-label") < At(card, "mobs-visibility-passive-label");
    };
    CHECK(order(w.Pass()));
    w.layout = edited.Layout();
    CHECK(!order(w.Pass()));
}

TEST(a_palettes_rows_moved_in_the_layout_keep_their_own_colors)
{
    test::EditedLayout edited;
    edited.SwapRows("entity-type-colors", 0, 1);
    Window w;
    w.layout     = edited.Layout();
    w.state.page = Page::Colors;
    const char* mobArrow = "colors-colors-entity-type-mob-entity-type-colors-reset";
    const int mob        = static_cast<int>(TargetType::Mob);
    const Color original = w.settings.palette.type[mob];
    w.settings.palette.type[mob] = Color{{0.1f, 0.2f, 0.3f}};
    const Form moved             = w.Pass();
    CHECK(!ClassOn(moved, mobArrow, "hidden"));
    CHECK(ClassOn(moved, "colors-colors-entity-type-player-entity-type-colors-reset", "hidden"));
    const Form back = w.Pass({{mobArrow, kClickEvent, ""}});
    CHECK(back.changed && w.settings.palette.type[mob] == original);
}

TEST(a_status_rows_moved_in_the_layout_keep_their_own_switches)
{
    test::EditedLayout edited;
    edited.SwapRows("status-table", 0, 1);
    Window w;
    w.layout     = edited.Layout();
    w.state.page = Page::Mobs;
    w.settings.Kind(PlateKind::Mobs).lines[0].text = "$status";
    const StatusBadgeRule bind = w.settings.statusBadges[static_cast<int>(StatusTableRow::Bind)];
    const bool shown           = w.settings.statusBadges[static_cast<int>(StatusTableRow::Paralyze)].show;
    CHECK(w.Pass({{"mobs-statuses-status-paralyze", kClickEvent, ""}}).changed);
    CHECK(w.settings.statusBadges[static_cast<int>(StatusTableRow::Paralyze)].show != shown);
    CHECK(w.settings.statusBadges[static_cast<int>(StatusTableRow::Bind)] == bind);
}

TEST(a_card_kept_to_some_kinds_shows_on_their_pages_alone)
{
    test::EditedLayout edited;
    edited.SetKinds("placeholder-timers", KindBit(PlateKind::Mobs));
    Window w;
    w.layout     = edited.Layout();
    w.state.page = Page::Mobs;
    CHECK(Block(w.Pass(), "mobs-placeholder-timers") != nullptr);
    w.state.page = Page::Self;
    CHECK(Block(w.Pass(), "self-placeholder-timers") == nullptr);
}

TEST(the_timers_hidden_name_switches_change_only_while_respawn_timers_are_on)
{
    Window w;
    w.state.page      = Page::Self;
    w.settings.phTimers = false;
    const std::string card = "self-placeholder-timers", invisible = card + "-show-while-invisible",
                      hidden = card + "-show-with-name-hidden";
    w.Pass({{invisible, kClickEvent, ""}, {hidden, kClickEvent, ""}});
    CHECK(w.settings.phTimersInvisible && w.settings.phTimersNameHidden);
    w.Pass({{card + "-respawn-timers", kClickEvent, ""}});
    CHECK(w.settings.phTimers);
    CHECK(w.Pass({{invisible, kClickEvent, ""}}).changed);
    CHECK(!w.settings.phTimersInvisible && w.settings.phTimersNameHidden);
    CHECK(w.Pass({{hidden, kClickEvent, ""}}).changed);
    CHECK(!w.settings.phTimersNameHidden);
}

namespace
{
    // The text the window gives a control this pass.
    std::string ValueOn(const Form& form, const std::string& id)
    {
        for (const FormValue& v : form.values)
            if (v.id == id && v.kind == FormValueKind::Value) return v.text;
        return {};
    }
    // Status, whose highest window, the portrait, the game puts at 16.
    const std::string kStatusShift = "vanillaui-window-groups-status-shift";
    const std::string kStatusReset = "vanillaui-window-groups-status-reset";
    constexpr int kPortraitTop     = 16;
    constexpr auto kOn = static_cast<size_t>(HelpMode::On), kOff = static_cast<size_t>(HelpMode::Off);
}

TEST(a_views_shift_shows_its_default_until_one_is_typed_for_the_help_mode_shown_and_its_arrow_puts_it_back)
{
    Window w;
    w.state.page = Page::VanillaUi;
    const int on = w.settings.placedUnder[kOn], off = w.settings.placedUnder[kOff];
    CHECK(WindowHelpMode(w.settings) == HelpMode::On);
    CHECK_EQ(ValueOn(w.Pass(), kStatusShift), std::to_string(on - kPortraitTop));
    CHECK(ClassOn(w.Pass(), kStatusReset.c_str(), "hidden"));
    CHECK(w.Pass({{kStatusShift, kCommitEvent, "30"}}).changed);
    const std::vector<ViewShift> typed = {{"status", 30}};
    CHECK(w.settings.viewShifts[kOn] == typed && w.settings.viewShifts[kOff].empty());
    CHECK(!ClassOn(w.Pass(), kStatusReset.c_str(), "hidden"));
    // The other mode's shifts, picked by its button, are its own.
    w.Pass({{"vanillaui-window-groups-help-off", kClickEvent, ""}});
    CHECK_EQ(ValueOn(w.Pass(), kStatusShift), std::to_string(off - kPortraitTop));
    w.Pass({{"vanillaui-window-groups-help-on", kClickEvent, ""}});
    CHECK(w.Pass({{kStatusReset, kClickEvent, ""}}).changed);
    CHECK(w.settings.viewShifts[kOn].empty());
    // The default typed is no shift of the player's.
    w.Pass({{kStatusShift, kCommitEvent, "30"}});
    w.Pass({{kStatusShift, kCommitEvent, std::to_string(on - kPortraitTop)}});
    CHECK(w.settings.viewShifts[kOn].empty());
}

TEST(auto_adjust_places_the_views_under_the_line_the_windows_last_went_under)
{
    Window w;
    w.state.page = Page::VanillaUi;
    const char* button = "vanillaui-base-game-ui-auto-adjust";
    const Settings before = w.settings;
    w.Pass({{button, kClickEvent, ""}}); // no frame of windows placed yet
    CHECK(w.settings == before);
    w.readings.windowsBand = 80; // a taller panel's help line
    w.readings.barBand     = 50;
    w.settings.viewShifts[kOn] = {{"status", 3}};
    CHECK(w.Pass({{button, kClickEvent, ""}}).changed);
    CHECK(w.settings.placedUnder[kOn] == 80 && w.settings.placedUnder[kOff] == 50);
    CHECK(w.settings.viewShifts[kOn].empty());
    CHECK_EQ(ValueOn(w.Pass(), kStatusShift), std::to_string(80 - kPortraitTop));
}

TEST(a_window_shows_the_point_its_anchor_holds_and_a_new_anchor_keeps_it_where_it_stands)
{
    Window w;
    w.state.page = Page::VanillaUi;
    // The party list alone, where the game puts it on a 1920 x 1080 menu.
    const std::vector<WindowStand> now = {{"partywin", 1792, 1030, 112, 34}};
    w.readings.windowPlaces = &now;
    w.readings.menuRight    = 1920;
    w.readings.menuBottom   = 1080;
    const std::string id = "vanillaui-base-game-ui-", x = id + "x-partywin", y = id + "y-partywin",
                      anchor = id + "anchor-partywin", arrow = id + "place-partywin";
    const auto pick = [&](WindowAnchor a) {
        w.Pass({{anchor, kClickEvent, ""}});
        return w.Pass({{anchor + kOptionIdInfix + std::to_string(static_cast<int>(a)), kClickEvent, ""}}).changed;
    };
    const auto pinned = [&](WindowPlace place) { return w.settings.pinnedWindows == std::vector<WindowPlace>{place}; };
    // Unplaced, it shows its bottom right, the corner Auto holds it by.
    const Form shown = w.Pass();
    CHECK(ValueOn(shown, x) == "1904" && ValueOn(shown, y) == "1064");
    CHECK(ClassOn(shown, x.c_str(), "live") && ClassOn(shown, arrow.c_str(), "hidden"));
    // A typed number places it by Auto.
    CHECK(w.Pass({{x, kCommitEvent, "1800"}}).changed);
    CHECK(pinned({"partywin", 1800, 1064, WindowAnchor::Auto}));
    const Form placed = w.Pass();
    CHECK(!ClassOn(placed, x.c_str(), "live") && !ClassOn(placed, arrow.c_str(), "hidden"));
    CHECK(w.Pass({{arrow, kClickEvent, ""}}).changed);
    CHECK(w.settings.pinnedWindows.empty());
    // An anchor picked places it where it stands, by that point of it, and another keeps it there.
    CHECK(pick(WindowAnchor::TopLeft));
    CHECK(pinned({"partywin", 1792, 1030, WindowAnchor::TopLeft}));
    CHECK(ValueOn(w.Pass(), x) == "1792");
    CHECK(pick(WindowAnchor::BottomMiddle));
    CHECK(pinned({"partywin", 1848, 1064, WindowAnchor::BottomMiddle}));
    // A window not seen since HeadsUp loaded keeps its numbers.
    w.readings.windowPlaces = nullptr;
    CHECK(pick(WindowAnchor::Left));
    CHECK(pinned({"partywin", 1848, 1064, WindowAnchor::Left}));
}

TEST(hide_when_chat_expanded_is_a_top_panel_switch_on_by_default)
{
    Window w;
    w.state.page = Page::TopPanel;
    CHECK(w.Pass({{"toppanel-top-panel-hide-chat-expanded", kClickEvent, ""}}).changed);
    CHECK(!w.settings.hidePanelChatExpanded);
}

TEST(shift_vanilla_ui_is_the_top_panels_one_switch_and_off_leaves_auto_adjust_nothing_to_do)
{
    Window w;
    w.state.page = Page::TopPanel;
    CHECK(At(Block(w.Pass(), "toppanel-top-panel"), "toppanel-top-panel-shift-vanilla-ui") != std::string::npos);
    CHECK(w.Pass({{"toppanel-top-panel-shift-vanilla-ui", kClickEvent, ""}}).changed);
    CHECK(!w.settings.shiftVanillaUi);
    w.state.page           = Page::VanillaUi;
    w.readings.windowsBand = 80;
    w.readings.barBand     = 50;
    const Settings before  = w.settings;
    w.Pass({{"vanillaui-base-game-ui-auto-adjust", kClickEvent, ""}});
    CHECK(w.settings == before);
    const Form page = w.Pass();
    CHECK(At(Block(page, "vanillaui-base-game-ui"), "vanillaui-base-game-ui-move-windows") == std::string::npos);
    CHECK(At(Block(page, "vanillaui-base-game-ui"), "vanillaui-base-game-ui-keep-clear") == std::string::npos);
}

TEST(a_window_set_to_hide_goes_on_the_hidden_list_and_shows_no_place_until_kept_again)
{
    Window w;
    w.state.page     = Page::VanillaUi;
    const char* keep = "vanillaui-base-game-ui-keep-statcom";
    const auto place = [](const Form& form) {
        return At(Block(form, "vanillaui-base-game-ui"), "vanillaui-base-game-ui-x-statcom") != std::string::npos;
    };
    const Form kept = w.Pass();
    CHECK(ClassOn(kept, keep, "on") && place(kept));
    CHECK(w.Pass({{keep, kClickEvent, ""}}).changed);
    CHECK((w.settings.hiddenWindows == std::vector<std::string>{"statcom"}));
    const Form hidden = w.Pass();
    CHECK(!ClassOn(hidden, keep, "on") && !place(hidden));
    w.Pass({{keep, kClickEvent, ""}});
    CHECK(w.settings.hiddenWindows.empty() && place(w.Pass()));
}

// Nothing places the compass: it is drawn by its own routine, not as a window in the game's list.
TEST(the_compass_can_be_hidden_and_has_no_place_to_type)
{
    Window w;
    w.state.page      = Page::VanillaUi;
    const auto has = [](const Form& form, const char* id) { return At(Block(form, "vanillaui-base-game-ui"), id) != std::string::npos; };
    const Form first = w.Pass();
    CHECK(has(first, "vanillaui-base-game-ui-keep-compass") && !has(first, "vanillaui-base-game-ui-x-compass"));
    CHECK(has(first, "vanillaui-base-game-ui-x-statcom"));
    w.Pass({{"vanillaui-base-game-ui-keep-compass", kClickEvent, ""}});
    CHECK((w.settings.hiddenWindows == std::vector<std::string>{"compass"}));
}

TEST(an_edit_of_a_built_in_theme_makes_a_custom_copy_of_it_named_after_it)
{
    Window w;
    w.state.page        = Page::Theme;
    w.settings.barTheme = BarTheme::UmbraDark;
    const std::vector<std::string> files = {"umbra dark (custom)"}; // Windows tells no cases apart
    w.readings.themeFiles = &files;
    const std::string accent = "theme-theme-colors-accent-theme-palette";
    w.Pass({{accent, kClickEvent, ""}});
    CHECK(w.Pass({{accent + "-p-r", kChangeEvent, "1"}}).changed);
    BarPalette edited = PaletteOf(BarTheme::UmbraDark); // the theme shown, with the change
    edited.accent     = (edited.accent & 0xFF00FFFFu) | 0x00010000u;
    edited.parent     = BarTheme::UmbraDark; // which theme it came from
    CHECK(w.settings.barTheme == BarTheme::Custom && w.settings.customPalette == edited);
    CHECK_EQ(w.settings.customThemeName, std::string("Umbra Dark (custom 2)"));
    // Another change is the custom theme's own.
    w.Pass({{"theme-theme-style-theme-border-thickness", kChangeEvent, "3"}});
    CHECK(w.settings.customPalette.border == 3 && w.settings.customThemeName == "Umbra Dark (custom 2)");
    // The list: the built-in themes, then the custom ones, the one in use among them before the folder is read.
    const Form listed = w.Pass({{"theme-theme-look-theme", kClickEvent, ""}});
    CHECK(w.state.themesRequested && listed.popup && Has(listed.popup->rml, "Custom Themes"));
    CHECK(ClassOn(listed, "theme-theme-look-theme-o-6", "picked") && Has(listed.popup->rml, "Umbra Dark (custom 2)"));
    w.Pass({{"theme-theme-look-theme-o-3", kClickEvent, ""}});
    CHECK(w.settings.barTheme == BarTheme::Aurora && w.settings.customPalette.border == 3);
    // A custom one picked is read in by the plugin.
    w.Pass({{"theme-theme-look-theme", kClickEvent, ""}});
    w.Pass({{"theme-theme-look-theme-o-5", kClickEvent, ""}});
    CHECK(w.state.themeLoad == "umbra dark (custom)" && w.settings.barTheme == BarTheme::Aurora);
}

// Round 22: "The delete custom theme should just sit to the left of the dropdown so the window doesnt shift on making
// an edit" (an edit makes a custom copy).
TEST(delete_custom_theme_sits_left_of_the_theme_dropdown_for_a_custom_theme_and_goes_back_to_the_theme_it_was_copied_from)
{
    Window w;
    w.state.page = Page::Theme;
    const std::string button = "theme-theme-look-theme-delete", dropdown = "id=\"theme-theme-look-theme\"";
    const auto rows = [](const std::string& rml) {
        size_t n = 0;
        for (size_t at = rml.find("class=\"row"); at != std::string::npos; at = rml.find("class=\"row", at + 1)) ++n;
        return n;
    };
    const Form first           = w.Pass();
    const FormBlock* builtIn   = Block(first, "theme-theme-look");
    CHECK(builtIn != nullptr && At(builtIn, button) == std::string::npos);
    w.settings.barTheme             = BarTheme::Custom;
    w.settings.customThemeName      = "Dusk";
    w.settings.customPalette.parent = BarTheme::Aurora;
    const Form second          = w.Pass();
    const FormBlock* custom    = Block(second, "theme-theme-look");
    CHECK(custom != nullptr && At(custom, button) != std::string::npos && At(custom, button) < custom->rml.find(dropdown));
    CHECK_EQ(rows(custom->rml), rows(builtIn->rml));
    CHECK(w.Pass({{button, kClickEvent, ""}}).changed);
    CHECK(w.settings.barTheme == BarTheme::Aurora && w.state.themeDelete == "Dusk");
}

TEST(the_built_in_list_has_no_custom_heading_without_custom_themes)
{
    Window w;
    w.state.page      = Page::Theme;
    const Form listed = w.Pass({{"theme-theme-look-theme", kClickEvent, ""}});
    CHECK(listed.popup && Has(listed.popup->rml, "Built-in Themes") && !Has(listed.popup->rml, "Custom Themes"));
    CHECK(Has(listed.popup->rml, "Vanilla") && !Has(listed.popup->rml, ">Custom<"));
}

TEST(window_type_shows_on_the_games_art_and_picks_a_type_or_follows_the_game)
{
    Window w;
    w.state.page           = Page::Theme;
    const std::string type = "theme-theme-style-window-type";
    const auto shown = [&] { return At(Block(w.Pass(), "theme-theme-style"), type) != std::string::npos; };
    CHECK(!shown());
    w.Pass({{"theme-theme-look-theme", kClickEvent, ""}});
    w.Pass({{"theme-theme-look-theme-o-4", kClickEvent, ""}});
    CHECK(w.settings.barTheme == BarTheme::Vanilla && shown());
    CHECK(w.Pass({{type, kChangeEvent, "5"}}).changed);
    CHECK(w.settings.barTheme == BarTheme::Custom && w.settings.customThemeName == "Vanilla (custom)");
    CHECK_EQ(OwnPalette(w.settings).windowType, 5);
    w.Pass({{type, kChangeEvent, "0"}});
    CHECK_EQ(OwnPalette(w.settings).windowType, kFollowGameWindow);
}

TEST(the_background_style_shows_the_color_the_gradient_or_the_window_settings)
{
    Window w;
    w.state.page = Page::Theme;
    const auto shows = [&](const char* key) {
        const Form form = w.Pass();
        for (const char* card : {"theme-theme-style", "theme-theme-colors"})
            if (At(Block(form, card), std::string(card) + "-" + key) != std::string::npos) return true;
        return false;
    };
    BarPalette& p          = w.settings.customPalette;
    const BarPalette& gold = PaletteOf(BarTheme::PhoenixGold);
    // Phoenix Gold's strip is a gradient: its top and bottom show, and no one color or window.
    CHECK(shows("theme-top") && shows("theme-bottom") && !shows("theme-background"));
    CHECK(shows("border-color-theme-palette") && shows("background-opacity") && shows("popup-opacity"));
    CHECK(w.Pass({{"theme-theme-style-background-style-s-0", kClickEvent, ""}}).changed);
    CHECK(p.background == BarBackground::Plain && w.settings.barTheme == BarTheme::Custom);
    CHECK(!shows("theme-top") && !shows("theme-bottom") && shows("theme-background"));
    // Its stops are kept for the gradient's return, each its own: an edit of one leaves the others.
    w.Pass({{"theme-theme-style-background-style-s-1", kClickEvent, ""}});
    CHECK(p.background == BarBackground::Gradient && p.stripBottom == gold.stripBottom && shows("theme-top"));
    CHECK(shows("theme-middle"));
    w.Pass({{"theme-theme-colors-theme-top", kClickEvent, ""}});
    w.Pass({{"theme-theme-colors-theme-top-p-a", kChangeEvent, "0"}});
    CHECK(p.stripTop == (gold.stripTop & 0x00FFFFFFu) && p.stripMiddle == gold.stripMiddle);
    w.Pass({{"theme-theme-colors-theme-middle", kClickEvent, ""}});
    w.Pass({{"theme-theme-colors-theme-middle-p-a", kChangeEvent, "0"}});
    CHECK(p.stripMiddle == (gold.stripMiddle & 0x00FFFFFFu));
    w.Pass({{"theme-theme-style-background-style-s-2", kClickEvent, ""}});
    CHECK(p.background == BarBackground::Window && shows("window-type") && !shows("theme-top"));
    // The art's frame is Border Thickness's alone, in the window type's color: no Border Color, and no opacity.
    CHECK(shows("theme-border-thickness") && !shows("border-color-theme-palette"));
    CHECK(!shows("background-opacity") && !shows("popup-opacity"));
}

TEST(border_color_is_the_last_color_of_the_themes_second_column)
{
    Window w;
    w.state.page             = Page::Theme;
    const std::string border = "theme-theme-colors-border-color-theme-palette";
    const Form form          = w.Pass();
    const FormBlock* card    = Block(form, "theme-theme-colors");
    CHECK(At(card, "theme-theme-colors-highlight-theme-palette") < At(card, border));
    w.Pass({{border, kClickEvent, ""}});
    CHECK(w.Pass({{border + "-p-r", kChangeEvent, "1"}}).changed);
    CHECK_EQ(w.settings.customPalette.bottomLine, (PaletteOf(BarTheme::PhoenixGold).bottomLine & 0xFF00FFFFu) | 0x00010000u);
}

TEST(the_theme_page_is_its_description_then_appearance_style_and_colors_and_no_card_has_one)
{
    const std::vector<std::pair<std::string, std::vector<std::string>>> cards = {
        {"theme-theme-look", {"theme", "status-icons", "window-rounding", "section-rounding", "content-rounding"}},
        {"theme-theme-style", {"background-style", "background-opacity", "window-type", "separator-style", "theme-border-thickness", "popup-opacity"}},
        {"theme-theme-colors", {"theme-background", "theme-top", "theme-middle", "theme-bottom", "under-line-theme-palette", "border-color-theme-palette"}}};
    const auto id = [](const std::string& card, const std::string& key) {
        return card + "-" + key + (key.ends_with("-theme-palette") ? "" : "-label-row");
    };
    std::set<std::string> seen;
    Window w;
    w.state.page        = Page::Theme;
    w.settings.barTheme = BarTheme::Custom;
    // Each background shows its own strip colors or window type.
    for (const BarBackground background : {BarBackground::Plain, BarBackground::Gradient, BarBackground::Window})
    {
        w.settings.customPalette.background = background;
        const Form form = w.Pass();
        std::vector<std::string> order;
        for (const FormBlock& block : form.blocks)
            if (block.id != kSidebarBlock && block.id != kPageSwitchBlock) order.push_back(block.id);
        CHECK(order.size() == cards.size() + 1 && Has(Block(form, order.front().c_str())->rml, kPageNoteClass));
        for (size_t i = 0; i < cards.size(); ++i)
        {
            const auto& [card, keys] = cards[i];
            const FormBlock* block   = Block(form, card.c_str());
            CHECK(block != nullptr && order[i + 1] == card && !Has(block->rml, "class=\"note\""));
            size_t last = 0;
            for (const std::string& key : keys)
            {
                const size_t at = At(block, id(card, key));
                if (at == std::string::npos) continue;
                CHECK(at >= last);
                last = at;
                seen.insert(key);
            }
        }
    }
    for (const auto& [card, keys] : cards)
        for (const std::string& key : keys)
            CHECK(seen.contains(key));
    // The pop-outs' sections follow the theme's Section Rounding.
    w.state.page = Page::TopPanel;
    const FormBlock* popups = Block(w.Pass(), "toppanel-popup-appearance");
    CHECK(At(popups, "toppanel-popup-appearance-popup-rounding-label-row") != std::string::npos);
    CHECK(At(popups, "toppanel-popup-appearance-section-rounding-label-row") == std::string::npos);
}

TEST(the_window_section_and_content_roundings_change_no_theme_and_picking_a_theme_changes_none_of_the_four)
{
    Window w;
    w.settings.barTheme     = BarTheme::PhoenixGold;
    const BarPalette custom = w.settings.customPalette;
    w.state.page            = Page::Theme;
    const std::string card  = "theme-theme-look-";
    for (const auto& [key, rounding] : {std::pair{"window-rounding", &Settings::windowRounding},
             std::pair{"section-rounding", &Settings::themeSectionRounding}, std::pair{"content-rounding", &Settings::contentRounding}})
    {
        CHECK(w.Pass({{card + key, kChangeEvent, "6"}}).changed);
        CHECK_EQ(w.settings.*rounding, 6);
        CHECK(w.settings.barTheme == BarTheme::PhoenixGold && w.settings.customPalette == custom);
        // The step under none is Use Window Rounding, which Window Rounding itself has not.
        w.Pass({{card + key, kChangeEvent, "-1"}});
        CHECK_EQ(w.settings.*rounding, rounding == &Settings::windowRounding ? 0 : kUseWindowRounding);
    }
    w.settings.statusIcons          = kVanillaStatusIcons;
    w.settings.windowRounding       = 3;
    w.settings.themeSectionRounding = 5;
    w.settings.contentRounding      = 7;
    w.Pass({{"theme-theme-look-theme", kClickEvent, ""}});
    w.Pass({{"theme-theme-look-theme-o-1", kClickEvent, ""}});
    CHECK(w.settings.barTheme == BarTheme::UmbraDark);
    CHECK(w.settings.statusIcons == kVanillaStatusIcons && w.settings.windowRounding == 3);
    CHECK(w.settings.themeSectionRounding == 5 && w.settings.contentRounding == 7);
}

TEST(the_top_panel_the_widgets_and_the_pop_outs_take_a_rounding_of_none_up_and_no_theme_step)
{
    Window w;
    w.state.page = Page::TopPanel;
    for (const auto& [id, rounding] : {std::pair{"toppanel-top-panel-panel-rounding", &Settings::barRounding},
             std::pair{"toppanel-widget-appearance-corner-rounding", &Settings::widgetRounding},
             std::pair{"toppanel-popup-appearance-popup-rounding", &Settings::popupRounding}})
    {
        w.Pass({{id, kChangeEvent, "5"}});
        CHECK_EQ(w.settings.*rounding, 5);
        // The step under none, where Set by Theme was, is none.
        w.Pass({{id, kChangeEvent, "-1"}});
        CHECK_EQ(w.settings.*rounding, 0);
    }
}

TEST(the_themes_opacities_set_the_alpha_of_the_strip_and_of_the_pop_outs)
{
    Window w;
    w.state.page        = Page::Theme;
    w.settings.barTheme = BarTheme::Aurora; // a strip at 90% and pop-outs at 95%, which a percent cannot say exactly
    w.Pass();
    // As RmlUi says a slider's value each time it is set: its own value changes nothing.
    w.Pass({{"theme-theme-style-background-opacity", kChangeEvent, "90"}, {"theme-theme-style-popup-opacity", kChangeEvent, "95"}});
    CHECK(w.settings.barTheme == BarTheme::Aurora); // shown, not changed
    CHECK(w.Pass({{"theme-theme-style-background-opacity", kChangeEvent, "50"}}).changed);
    const BarPalette& aurora = PaletteOf(BarTheme::Aurora);
    const BarPalette& p      = w.settings.customPalette;
    const uint32_t half      = 0x80000000u; // 50% of 255, rounded
    CHECK(w.settings.barTheme == BarTheme::Custom && p.stripTop == ((aurora.stripTop & 0x00FFFFFFu) | half));
    CHECK(p.stripMiddle == ((aurora.stripMiddle & 0x00FFFFFFu) | half) && p.stripBottom == ((aurora.stripBottom & 0x00FFFFFFu) | half));
    CHECK(p.panelTop == aurora.panelTop);
    w.Pass({{"theme-theme-style-popup-opacity", kChangeEvent, "40"}});
    const uint32_t forty = 102u << 24; // 40% of 255
    CHECK(p.panelTop == ((aurora.panelTop & 0x00FFFFFFu) | forty) && p.panelBottom == ((aurora.panelBottom & 0x00FFFFFFu) | forty));
}

TEST(the_help_bar_has_a_corner_rounding_of_its_own)
{
    Window w;
    w.state.page = Page::HelpBar;
    CHECK(w.Pass({{"helpbar-help-bar-help-rounding", kChangeEvent, "8"}}).changed);
    CHECK_EQ(w.settings.helpBarRounding, 8);
}

// Round 22: "We should be able to rename the theme. Add a pencil icon to the left also. The delete should be more left
// of the pencil."
TEST(a_custom_themes_pencil_turns_its_dropdown_into_a_box_that_renames_it_once_left_unless_it_cannot_have_that_name)
{
    Window w;
    w.state.page               = Page::Theme;
    const std::string box = "theme-theme-look-theme-name", pencil = "theme-theme-look-theme-rename",
                      remove = "theme-theme-look-theme-delete", dropdown = "theme-theme-look-theme";
    const Form builtIn = w.Pass();
    CHECK(At(Block(builtIn, "theme-theme-look"), pencil) == std::string::npos); // a built-in theme keeps its name
    w.settings.barTheme        = BarTheme::Custom;
    w.settings.customThemeName = "Dusk";
    const std::vector<std::string> files = {"Dawn", "Dusk"};
    w.readings.themeFiles = &files;
    const Form shown       = w.Pass();
    const FormBlock* look  = Block(shown, "theme-theme-look");
    CHECK(At(look, remove) < At(look, pencil) && At(look, pencil) < At(look, dropdown) && At(look, box) == std::string::npos);
    const Form renaming = w.Pass({{pencil, kClickEvent, ""}});
    look                = Block(renaming, "theme-theme-look");
    CHECK(At(look, box) != std::string::npos && At(look, dropdown) == std::string::npos);
    CHECK(renaming.focus && renaming.focus->id == box); // it takes the keyboard
    CHECK_EQ(w.state.themeName, std::string("Dusk"));
    for (const char* refused : {"a/b", "dawn", ""})
    {
        w.Pass({{box, kCommitEvent, refused}});
        CHECK(!w.state.themeRename && w.state.themeName == "Dusk");
    }
    w.Pass({{box, kCommitEvent, "Night"}});
    CHECK(w.state.themeRename == "Night" && w.settings.customThemeName == "Dusk"); // the plugin renames its file
}

TEST(the_profiles_card_asks_the_plugin_to_use_make_rename_or_delete_a_profile)
{
    Window w;
    w.state.page = Page::ConfigMenu;
    const Settings before = w.settings;
    const std::vector<std::string> names = {"Carrott", "whatever"};
    const std::string inUse = "Carrott";
    w.readings.profiles = &names;
    w.readings.profile  = &inUse;
    const char* name = "configmenu-profiles-profile-name";
    // A name taken, or one no file can have, makes nothing.
    w.Pass({{name, kChangeEvent, "whatever"}, {"configmenu-profiles-create-profile", kClickEvent, ""}});
    w.Pass({{name, kChangeEvent, "a/b"}, {"configmenu-profiles-create-profile", kClickEvent, ""}});
    CHECK(!w.state.profileNew);
    w.Pass({{name, kChangeEvent, "Fishing"}, {"configmenu-profiles-create-profile", kClickEvent, ""}});
    CHECK(w.state.profileNew == "Fishing");
    w.Pass({{"configmenu-profiles-rename-profile", kClickEvent, ""}});
    CHECK(w.state.profileRename == "Fishing");
    // The one in use can be neither used again nor deleted.
    w.Pass({{"configmenu-profiles-use-profile", kClickEvent, ""}, {"configmenu-profiles-delete-profile", kClickEvent, ""}});
    CHECK(!w.state.profileUse && !w.state.profileDelete);
    w.Pass({{"configmenu-profiles-profile-file", kClickEvent, ""}});
    CHECK(w.state.profilesRequested);
    w.Pass({{"configmenu-profiles-profile-file-o-1", kClickEvent, ""}});
    w.Pass({{"configmenu-profiles-use-profile", kClickEvent, ""}});
    CHECK(w.state.profileUse == "whatever");
    w.Pass({{"configmenu-profiles-delete-profile", kClickEvent, ""}});
    CHECK(w.state.profileDelete == "whatever" && w.settings == before);
}

TEST(with_saving_by_hand_save_and_revert_ask_the_plugin_only_while_something_is_unsaved)
{
    Window w;
    w.state.page = Page::ConfigMenu;
    CHECK(w.settings.autoSave);
    w.readings.unsaved = true;
    // Saving by itself, there is nothing to press.
    w.Pass({{"configmenu-profiles-save-changes", kClickEvent, ""}, {"configmenu-profiles-revert-changes", kClickEvent, ""}});
    CHECK(!w.state.saveRequested && !w.state.revertRequested);
    w.Pass({{"configmenu-profiles-save-automatically", kClickEvent, ""}});
    CHECK(!w.settings.autoSave);
    w.Pass({{"configmenu-profiles-save-changes", kClickEvent, ""}});
    CHECK(w.state.saveRequested);
    w.Pass({{"configmenu-profiles-revert-changes", kClickEvent, ""}});
    CHECK(w.state.revertRequested);
    w.state.saveRequested = w.state.revertRequested = false;
    w.readings.unsaved = false;
    w.Pass({{"configmenu-profiles-save-changes", kClickEvent, ""}, {"configmenu-profiles-revert-changes", kClickEvent, ""}});
    CHECK(!w.state.saveRequested && !w.state.revertRequested);
}

TEST(the_nameplate_fonts_lead_with_the_games_font_and_the_top_panels_leave_it_out)
{
    Window w;
    w.state.page = Page::Entities;
    w.Pass({{"entities-nameplates-default-font", kClickEvent, ""}});
    w.Pass({{"entities-nameplates-default-font-o-0", kClickEvent, ""}});
    CHECK(w.settings.defaultFont == kGameFontName);
    w.Pass({{"entities-nameplates-default-font", kClickEvent, ""}});
    w.Pass({{"entities-nameplates-default-font-o-1", kClickEvent, ""}});
    CHECK(w.settings.defaultFont == kGameFontNarrowName);
    w.state.page = Page::TopPanel;
    const Form open = w.Pass({{"toppanel-widget-appearance-title-font", kClickEvent, ""}});
    CHECK(open.popup && Has(open.popup->rml, "Arial") && !Has(open.popup->rml, kGameFontName));
}

TEST(the_cursor_size_slider_sets_the_pointers_size)
{
    Window w;
    w.state.page = Page::UserInterface;
    CHECK(w.Pass({{"userinterface-mouse-pointer-pointer-size", kChangeEvent, "150"}}).changed);
    CHECK_EQ(w.settings.pointerSize, 150);
}

TEST(look_up_players_is_a_switch_beside_auto_check)
{
    Window w;
    w.state.page = Page::Entities;
    const Form page = w.Pass();
    const FormBlock* card = Block(page, "entities-nameplates");
    CHECK(At(card, "entities-nameplates-auto-check") < At(card, "entities-nameplates-look-up-players"));
    CHECK(w.Pass({{"entities-nameplates-look-up-players", kClickEvent, ""}}).changed);
    CHECK(w.settings.lookUpPlayers);
}

TEST(the_theme_is_never_faint_after_a_faint_setting)
{
    Window w;
    w.state.page = Page::Theme;
    test::EditedLayout edited;
    edited.MoveSetting("theme", "theme-style", 5); // after Border Thickness, which is faint with the panel off
    w.layout            = edited.Layout();
    w.settings.showBar  = false;
    const Form form     = w.Pass();
    CHECK(ClassOn(form, "theme-theme-style-theme-border-thickness-label-row", kOffClass));
    CHECK(!ClassOn(form, "theme-theme-style-theme-label-row", kOffClass));
}

TEST(a_widget_with_an_icon_has_a_row_putting_it_left_right_or_nowhere)
{
    Window w;
    const PanelWidget zone{BarWidget::Zone};
    w.readings.settingsOf = {zone};
    const std::string row = "toppanel-widgets-icon-zone";
    CHECK(Has(Block(w.Pass(), "toppanel-widgets")->rml, (row + "-s-2").c_str()));
    w.Pass({{row + "-s-2", kClickEvent, ""}});
    CHECK(w.settings.Widget(zone).iconSide == IconSide::Right);
    w.Pass({{row + "-s-0", kClickEvent, ""}});
    CHECK(w.settings.Widget(zone).iconSide == IconSide::Hide);
    // A widget without an icon has no such row.
    w.readings.settingsOf = {PanelWidget{BarWidget::Performance}};
    CHECK(!Has(Block(w.Pass(), "toppanel-widgets")->rml, "-icon-performance"));
}

TEST(a_widgets_own_top_panel_looks_start_at_the_top_panels_step_and_set_its_own)
{
    Window w;
    const PanelWidget zone{BarWidget::Zone}, weather{BarWidget::Weather};
    WidgetOptions& own    = w.settings.Widget(zone);
    w.readings.settingsOf = {zone};
    const auto id = [](const char* key, const char* widget = "zone") { return std::string("toppanel-widgets-") + key + "-" + widget; };
    // The overrides start folded away.
    CHECK(!Has(Block(w.Pass(), "toppanel-widgets")->rml, id("widget-spacing").c_str()));
    w.Pass({{id("own-looks") + "-fold", kClickEvent, ""}});
    w.Pass({{id("widget-spacing"), kChangeEvent, "10"}});
    CHECK(own.spacing == 10);
    w.Pass({{id("widget-spacing"), kChangeEvent, "-1"}}); // the step under 0 px
    CHECK(!own.spacing);
    w.Pass({{id("corner-rounding"), kChangeEvent, "0"}});
    CHECK(own.rounding == 0);
    w.Pass({{id("corner-rounding"), kChangeEvent, "-1"}}); // the Widget Panel's, where Set by Theme was before it
    CHECK(!own.rounding);
    w.Pass({{id("icon-scale"), kChangeEvent, "4"}}); // four steps of 5% over 20%
    CHECK(own.iconScale == 40);
    w.Pass({{id("popup-text-scale"), kChangeEvent, "13"}}); // thirteen tenths over 0.2x
    CHECK(own.popupTextScale && std::fabs(*own.popupTextScale - 1.5f) < 0.001f);
    w.Pass({{id("font-ratio"), kChangeEvent, std::to_string(kFontRatioSteps)}}); // the slider's middle, 1x
    CHECK(own.fontRatio && std::fabs(*own.fontRatio - 1.0f) < 0.001f);
    w.Pass({{id("font-ratio"), kChangeEvent, "-1"}});
    CHECK(!own.fontRatio);
    w.Pass({{id("font-size"), kChangeEvent, std::to_string(kMinWidgetFontSize + 4)}});
    CHECK(own.fontSize == kMinWidgetFontSize + 4);
    w.Pass({{id("font-size"), kChangeEvent, std::to_string(kMinWidgetFontSize - 1)}}); // the step under the least
    CHECK(!own.fontSize);
    w.Pass({{id("line-separation"), kChangeEvent, "15"}}); // fifteen tenths over 0.5x
    CHECK(own.lineSeparation && std::fabs(*own.lineSeparation - 2.0f) < 0.001f);
    w.Pass({{id("line-separation"), kChangeEvent, "-1"}});
    CHECK(!own.lineSeparation);
    w.Pass({{id("show-background") + "-s-2", kClickEvent, ""}});
    CHECK(own.background == false);
    w.Pass({{id("show-background") + "-s-0", kClickEvent, ""}});
    CHECK(!own.background);
    // Linked, the pill's spacing, background, rounding and pop-out are Zone's to set; Weather keeps its own text.
    own.combine           = weather;
    w.readings.settingsOf = {zone, weather};
    w.Pass({{id("own-looks", "weather") + "-fold", kClickEvent, ""}});
    const std::string rml = Block(w.Pass(), "toppanel-widgets")->rml;
    for (const char* key : {"widget-spacing", "show-background", "corner-rounding", "popup-text-scale"})
        CHECK(Has(rml, id(key).c_str()) && !Has(rml, id(key, "weather").c_str()));
    for (const char* key : {"widget-padding", "primary-font", "secondary-font", "font-size", "font-ratio", "line-separation", "icon-scale"})
        CHECK(Has(rml, id(key, "weather").c_str()));
}

TEST(uniform_font_size_hides_the_widgets_font_size_ratio)
{
    Window w;
    const PanelWidget zone{BarWidget::Zone};
    w.readings.settingsOf = {zone};
    const std::string row = "toppanel-widgets-uniform-font-zone";
    w.Pass({{"toppanel-widgets-own-looks-zone-fold", kClickEvent, ""}});
    CHECK(Has(Block(w.Pass(), "toppanel-widgets")->rml, "toppanel-widgets-font-ratio-zone"));
    w.Pass({{row, kClickEvent, ""}});
    CHECK(w.settings.Widget(zone).uniformFont);
    CHECK(!Has(Block(w.Pass(), "toppanel-widgets")->rml, "toppanel-widgets-font-ratio-zone"));
    w.Pass({{row, kClickEvent, ""}});
    CHECK(!w.settings.Widget(zone).uniformFont);
}

TEST(a_widget_on_one_line_has_no_font_size_ratio_or_uniform_font_size)
{
    Window w;
    const PanelWidget zone{BarWidget::Zone}, home{BarWidget::HomePoint};
    w.settings.Widget(home).on          = true;
    w.settings.Widget(home).uniformFont = false;
    for (const char* widget : {"zone", "homepoint"})
    {
        w.readings.settingsOf = {std::string(widget) == "zone" ? zone : home};
        w.Pass({{std::string("toppanel-widgets-own-looks-") + widget + "-fold", kClickEvent, ""}});
    }
    const auto shows = [&](const char* key, const char* widget) {
        w.readings.settingsOf = {std::string(widget) == "zone" ? zone : home};
        return Has(Block(w.Pass(), "toppanel-widgets")->rml, (std::string("toppanel-widgets-") + key + "-" + widget).c_str());
    };
    CHECK(shows("font-ratio", "zone") && shows("uniform-font", "zone") && shows("font-size", "zone"));
    CHECK(shows("font-ratio", "homepoint") && shows("uniform-font", "homepoint"));
    // Every part of Zone's second line off, and Home Point not wrapping its name.
    for (DesignChip& chip : w.settings.Widget(zone).design.lines[1])
        chip.on = false;
    w.settings.Widget(home).wrapText = false;
    CHECK(!shows("font-ratio", "zone") && !shows("uniform-font", "zone") && shows("font-size", "zone"));
    CHECK(!shows("font-ratio", "homepoint") && !shows("uniform-font", "homepoint") && shows("font-size", "homepoint"));
}

TEST(a_widgets_settings_are_its_designers_section_then_the_rest_then_its_overrides)
{
    Window w;
    // Where an id is in a widget's settings, past the end when it is not.
    const auto place = [&](PanelWidget widget) {
        w.readings.settingsOf = {widget};
        const std::string rml = Block(w.Pass(), "toppanel-widgets")->rml;
        return [rml](const std::string& id) { return rml.find("id=\"toppanel-widgets-" + id + "\""); };
    };
    const auto sections = [](const auto& at, const std::string& widget) {
        return std::tuple{at("design-" + widget + "-section"), at("settings-" + widget + "-section"), at("own-looks-" + widget + "-section")};
    };
    // Zone's designer, its Icon row and its overrides each in theirs, in that order.
    const PanelWidget zone{BarWidget::Zone};
    const auto inZone = place(zone);
    const auto [design, settings, overrides] = sections(inZone, "zone");
    const size_t chip = inZone("part-" + std::to_string(SlotOf(zone)) + "-" + std::to_string(static_cast<int>(WidgetPart::ZoneName)));
    const size_t icon = inZone("icon-zone-s-2");
    CHECK(design < chip && chip < settings && settings < icon && icon < overrides && overrides != std::string::npos);
    // The Status Timers' own designer is in its designer's section.
    const PanelWidget timers{BarWidget::StatusTimers};
    w.settings.statusPins = {40, 33};
    const auto inTimers = place(timers);
    const auto [timersDesign, timersSettings, timersOverrides] = sections(inTimers, "statustimers");
    const size_t pin = inTimers("pin-" + std::to_string(SlotOf(timers)) + "-40");
    CHECK(timersDesign < pin && pin < timersSettings && timersSettings < timersOverrides && timersOverrides != std::string::npos);
    // The Home Point has no designer, so no section for one.
    const auto [homeDesign, homeSettings, homeOverrides] = sections(place(PanelWidget{BarWidget::HomePoint}), "homepoint");
    CHECK(homeDesign == std::string::npos && homeSettings < homeOverrides && homeOverrides != std::string::npos);
}

TEST(an_override_left_unchanged_shows_the_top_panels_value_as_it_is_now)
{
    Window w;
    const PanelWidget zone{BarWidget::Zone};
    w.readings.settingsOf = {zone};
    const auto id = [](const char* key) { return std::string("toppanel-widgets-") + key + "-zone"; };
    w.Pass({{id("own-looks") + "-fold", kClickEvent, ""}});
    const auto shown = [&](const char* key) {
        const Form form = w.Pass();
        for (const FormValue& v : form.values)
            if (v.id == id(key) + "-val" && v.kind == FormValueKind::Text) return v.text;
        return std::string("<none>");
    };
    w.settings.barWidgetSpacing = 7;
    w.settings.barIconScale     = 85;
    w.settings.popupTextScale   = 1.3f;
    CHECK(shown("widget-spacing").ends_with("(7 px)"));
    CHECK(shown("icon-scale").ends_with("(85%)"));
    CHECK(shown("popup-text-scale").ends_with("(1.3x)"));
    w.settings.barWidgetSpacing = 12;
    CHECK(shown("widget-spacing").ends_with("(12 px)"));
    // Set to its own, it shows its own.
    w.settings.Widget(zone).spacing = 3;
    CHECK_EQ(shown("widget-spacing"), "3 px");
}

TEST(the_widget_designer_moves_and_toggles_its_parts_down_to_none_on)
{
    Window w;
    const PanelWidget zone{BarWidget::Zone};
    w.readings.settingsOf  = {zone};
    w.settings.Widget(zone).design = DesignFrom(BarWidget::Zone, "name | region nation -coordinates");
    const std::string base = "toppanel-widgets-part-" + std::to_string(SlotOf(zone)) + "-";
    const auto chip        = [&](WidgetPart part) { return base + std::to_string(static_cast<int>(part)); };
    const auto toggle      = [&](WidgetPart part) { return FormEvent{chip(part) + "-on", kClickEvent, ""}; };
    const auto rml         = [](const Form& form) { return Block(form, "toppanel-widgets")->rml; };
    const auto design      = [&] { return DesignText(BarWidget::Zone, w.settings.Widget(zone).design); };
    const Form first = w.Pass();
    CHECK(Has(rml(first), ("id=\"" + chip(WidgetPart::ZoneNation) + "\"").c_str()));
    CHECK(!Has(rml(first), ("id=\"" + chip(WidgetPart::ZoneCrest) + "\"").c_str())); // its Icon setting has it
    // A drop at a line's end moves the part there; on a chip, before it.
    w.Pass({{base + "end-0", kDropEvent, chip(WidgetPart::ZoneNation)}});
    CHECK_EQ(design(), "name nation | region -coordinates");
    w.Pass({{chip(WidgetPart::ZoneName), kDropEvent, chip(WidgetPart::ZoneNation)}});
    CHECK_EQ(design(), "nation name | region -coordinates");
    // Off one by one, the last too (the card "Allow empty widgets"), and on again.
    w.Pass({toggle(WidgetPart::ZoneNation), toggle(WidgetPart::ZoneRegion)});
    CHECK_EQ(design(), "-nation name | -region -coordinates");
    const Form empty = w.Pass({toggle(WidgetPart::ZoneName)});
    CHECK(empty.changed && !AnyPartOn(w.settings.Widget(zone).design));
    CHECK(!Has(rml(empty), "class=\"error\"") && !Has(rml(w.Pass()), "class=\"error\""));
    w.Pass({toggle(WidgetPart::ZoneName), toggle(WidgetPart::ZoneRegion)});
    CHECK_EQ(design(), "-nation name | region -coordinates");
    // Another widget's chip dropped here moves nothing.
    const std::string weather = "toppanel-widgets-part-" + std::to_string(SlotOf(PanelWidget{BarWidget::Weather})) + "-" +
                                std::to_string(static_cast<int>(WidgetPart::WeatherName));
    w.Pass({{base + "end-1", kDropEvent, weather}});
    CHECK_EQ(design(), "-nation name | region -coordinates");
}

TEST(a_created_widgets_designer_lists_the_picked_widgets_unplaced_buttons_and_puts_takes_and_names_them)
{
    Window w;
    const PanelWidget made = *CreateWidget(w.settings);
    w.readings.settingsOf  = {made};
    const std::string slot = std::to_string(SlotOf(made));
    const std::string base = "toppanel-widgets-part-" + slot + "-", lists = "toppanel-widgets-lpart-" + slot + "-";
    const std::string from = "toppanel-widgets-parts-from-" + slot;
    const auto chip   = [&](WidgetPart p) { return base + std::to_string(static_cast<int>(p)); };
    const auto listed = [&](WidgetPart p) { return lists + std::to_string(static_cast<int>(p)); };
    const auto rml    = [](const Form& f) { return Block(f, "toppanel-widgets")->rml; };
    const auto design = [&] { return DesignText(BarWidget::Custom, w.settings.Widget(made).design); };
    const auto shown  = [&](const Form& f, const std::string& id) { return Has(rml(f), ("id=\"" + id + "\"").c_str()); };
    const Form first = w.Pass();
    CHECK(shown(first, chip(WidgetPart::CustomName)) && !shown(first, listed(WidgetPart::CustomName)));
    // Under the lines, the unplaced buttons of the one widget picked to add from: Zone's at first.
    CHECK(shown(first, from) && shown(first, listed(WidgetPart::ZoneName)) && shown(first, listed(WidgetPart::ZoneCrest)) &&
          !shown(first, listed(WidgetPart::WorldBeastmen)));
    // Its own, then every widget with buttons: World Info is the twelfth. Picking it is no setting.
    w.Pass({{from, kClickEvent, ""}});
    const Form world = w.Pass({{from + "-o-11", kClickEvent, ""}});
    CHECK(!world.changed && shown(world, listed(WidgetPart::WorldBeastmen)) && !shown(world, listed(WidgetPart::ZoneName)));
    w.Pass({{from, kClickEvent, ""}});
    w.Pass({{from + "-o-1", kClickEvent, ""}});
    // A listed button dropped at a line's end goes there, on, and leaves the lists; on a chip, before it; it is
    // named after its widget on the line.
    w.Pass({{base + "end-1", kDropEvent, listed(WidgetPart::ZoneName)}});
    CHECK_EQ(design(), "name | zone.name");
    const Form placed = w.Pass({{chip(WidgetPart::ZoneName), kDropEvent, listed(WidgetPart::Bag1Count)}});
    CHECK_EQ(design(), "name | bags.count1 zone.name");
    CHECK(!shown(placed, listed(WidgetPart::ZoneName)) && Has(rml(placed), "Name (Zone)</div>"));
    // Let go off the lines, a button goes back to the lists, the last one on too.
    w.Pass({{chip(WidgetPart::ZoneName), kDragEndEvent, ""}});
    CHECK_EQ(design(), "name | bags.count1");
    CHECK(shown(w.Pass(), listed(WidgetPart::ZoneName)));
    w.Pass({{chip(WidgetPart::Bag1Count) + "-on", kClickEvent, ""}});
    CHECK_EQ(design(), "name | -bags.count1");
    const Form empty = w.Pass({{chip(WidgetPart::CustomName), kDragEndEvent, ""}});
    CHECK_EQ(design(), "| -bags.count1");
    CHECK(empty.changed && !Has(rml(empty), "class=\"error\""));
    // A drop ends the drag too: the button moves once and stays.
    w.Pass({{base + "end-0", kDropEvent, chip(WidgetPart::Bag1Count)}, {chip(WidgetPart::Bag1Count), kDragEndEvent, ""}});
    CHECK_EQ(design(), "-bags.count1 |");
    // A Pinned Status button has no switch here either: the pins turn it on.
    w.Pass({{base + "end-1", kDropEvent, listed(WidgetPart::StatusPin1)}});
    CHECK(!Has(rml(w.Pass()), (chip(WidgetPart::StatusPin1) + "-on").c_str()));
    // A built-in widget's designer has no lists.
    w.readings.settingsOf = {PanelWidget{BarWidget::Zone}};
    CHECK(!Has(rml(w.Pass()), "-lpart-"));
}

TEST(the_pop_out_designer_adds_moves_and_removes_cards_and_refuses_a_fourth_in_a_row)
{
    Window w;
    const PanelWidget zone = *CreateWidget(w.settings);
    w.readings.settingsOf  = {zone};
    w.state.editSide       = EditSide::Popup;
    const std::string slot = std::to_string(SlotOf(zone));
    const std::string base = "toppanel-widgets-card-" + slot + "-", palette = "toppanel-widgets-pcard-" + slot + "-";
    const auto card        = [&](CardKind c) { return base + std::to_string(static_cast<int>(c)); };
    const auto listed      = [&](CardKind c) { return palette + std::to_string(static_cast<int>(c)); };
    const auto rml         = [](const Form& form) { return Block(form, "toppanel-widgets")->rml; };
    const auto design      = [&] { return PopupDesignText(w.settings.Widget(zone).popup); };
    const auto shown       = [&](const Form& form, const std::string& id) { return Has(rml(form), ("id=\"" + id + "\"").c_str()); };
    const std::string from = "toppanel-widgets-cards-from-" + slot;
    const Form first = w.Pass();
    // A new widget's pop-out has no card; under the rows are the cards of the one widget picked to add from, Zone's
    // at first.
    CHECK(!shown(first, card(CardKind::ZoneInfluence)) && shown(first, listed(CardKind::ZoneInfluence)));
    CHECK(shown(first, from) && !shown(first, listed(CardKind::WeatherToday)) && !shown(first, listed(CardKind::WorldGuilds)));
    // Every widget with cards, Weather the second; picking it is no setting.
    w.Pass({{from, kClickEvent, ""}});
    const Form weather = w.Pass({{from + "-o-1", kClickEvent, ""}});
    CHECK(!weather.changed && shown(weather, listed(CardKind::WeatherToday)) && !shown(weather, listed(CardKind::ZoneInfluence)));
    CHECK(!shown(weather, listed(CardKind::WeatherToday) + "-2"));
    w.Pass({{from, kClickEvent, ""}});
    w.Pass({{from + "-o-0", kClickEvent, ""}});
    w.Pass({{base + "end-0", kDropEvent, listed(CardKind::ZoneInfluence)}});
    CHECK_EQ(design(), "zone.influence");
    CHECK(!shown(w.Pass(), listed(CardKind::ZoneInfluence)));
    // A card from the lists dropped on a row's card goes before it; on the empty row, in a row of its own.
    w.Pass({{card(CardKind::ZoneInfluence), kDropEvent, listed(CardKind::WeatherToday)}});
    CHECK_EQ(design(), "weather.today zone.influence");
    w.Pass({{base + "end-1", kDropEvent, card(CardKind::ZoneInfluence)}});
    CHECK_EQ(design(), "weather.today | zone.influence");
    w.Pass({{base + "end-0", kDropEvent, listed(CardKind::WeatherForecast)}});
    w.Pass({{base + "end-0", kDropEvent, listed(CardKind::WorldGuilds)}});
    CHECK_EQ(design(), "weather.today weather.forecast world.guilds | zone.influence");
    // A fourth in a full row is refused, and the designer says why until the next change.
    const Form refused = w.Pass({{card(CardKind::WeatherToday), kDropEvent, card(CardKind::ZoneInfluence)}});
    CHECK_EQ(design(), "weather.today weather.forecast world.guilds | zone.influence");
    CHECK(Has(rml(refused), "class=\"error\"") && Has(rml(w.Pass()), "class=\"error\""));
    w.Pass({{card(CardKind::WeatherToday), kDropEvent, card(CardKind::WorldGuilds)}});
    CHECK_EQ(design(), "world.guilds weather.today weather.forecast | zone.influence");
    CHECK(!Has(rml(w.Pass()), "class=\"error\""));
    // A row's card let go off every row leaves the pop-out, back into the lists.
    const Form removed = w.Pass({{card(CardKind::ZoneInfluence), kDragEndEvent, ""}});
    CHECK_EQ(design(), "world.guilds weather.today weather.forecast");
    CHECK(shown(w.Pass(), listed(CardKind::ZoneInfluence)));
    // Let go on a row, it moves and stays.
    w.Pass({{base + "end-1", kDropEvent, card(CardKind::WorldGuilds)}, {card(CardKind::WorldGuilds), kDragEndEvent, ""}});
    CHECK_EQ(design(), "weather.today weather.forecast | world.guilds");
    // Another widget's designer chips move nothing here.
    const std::string other = "toppanel-widgets-card-" + std::to_string(SlotOf(PanelWidget{BarWidget::Custom, 1})) + "-" +
                              std::to_string(static_cast<int>(CardKind::WeatherByElement));
    w.Pass({{base + "end-0", kDropEvent, other}});
    CHECK_EQ(design(), "weather.today weather.forecast | world.guilds");
}

TEST(only_a_created_widget_has_a_pop_out_designer)
{
    Window w;
    for (int kind = 0; kind < kBarWidgetCount; ++kind)
    {
        if (static_cast<BarWidget>(kind) == BarWidget::Custom) continue;
        w.readings.settingsOf = {PanelWidget{static_cast<BarWidget>(kind)}};
        const FormBlock* block = Block(w.Pass(), "toppanel-widgets");
        CHECK(block == nullptr || !Has(block->rml, "-card-"));
    }
    w.readings.settingsOf = {*CreateWidget(w.settings)};
    w.state.editSide      = EditSide::Popup;
    CHECK(Has(Block(w.Pass(), "toppanel-widgets")->rml, "-card-"));
}

TEST(the_status_timers_designer_has_a_button_named_after_each_pinned_status_which_moves_it)
{
    Window w;
    const PanelWidget timers{BarWidget::StatusTimers};
    w.readings.settingsOf = {timers};
    w.settings.statusPins = {40, 33};
    w.settings.Widget(timers).pinDesign = {std::vector<uint16_t>{40, 41}, {33}};
    w.settings.Widget(timers).statusActiveOnly = true; // a pin you do not have keeps its button
    const std::string base = "toppanel-widgets-pin-" + std::to_string(SlotOf(timers)) + "-";
    const auto chip   = [&](uint16_t status) { return base + std::to_string(status); };
    const auto rml    = [](const Form& f) { return Block(f, "toppanel-widgets")->rml; };
    const auto shown  = [&](const Form& f, uint16_t status) {
        return Has(rml(f), ("id=\"" + chip(status) + "\"").c_str()) && Has(rml(f), (std::string(">") + StatusName(status) + "</div>").c_str());
    };
    const Form first = w.Pass();
    CHECK(shown(first, 40) && shown(first, 33) && !shown(first, 41)); // only the pinned
    CHECK(!Has(rml(first), "-part-")); // and no Pinned Status #1 to #6
    // A button dropped on another goes before it, on a line's end to its end.
    const Form moved = w.Pass({{chip(40), kDropEvent, chip(33)}});
    CHECK(moved.changed && (w.settings.Widget(timers).pinDesign == StatusDesign{std::vector<uint16_t>{33, 40, 41}, {}}));
    w.Pass({{base + "end-1", kDropEvent, chip(40)}});
    CHECK((w.settings.Widget(timers).pinDesign == StatusDesign{std::vector<uint16_t>{33, 41}, {40}}));
    // A pin its design lacks shows, where a new pin goes, and moves from there.
    w.settings.statusPins = {40, 33, kSignetEffect};
    CHECK(shown(w.Pass(), kSignetEffect));
    w.Pass({{chip(33), kDropEvent, chip(kSignetEffect)}});
    CHECK((w.settings.Widget(timers).pinDesign == StatusDesign{std::vector<uint16_t>{kSignetEffect, 33, 41}, {40}}));
    // Fewer than two pins leave nothing to arrange: no designer.
    w.settings.statusPins = {40};
    const Form one = w.Pass();
    CHECK(!Has(rml(one), "-pin-") && !Has(rml(one), "class=\"design\""));
}

TEST(world_infos_designer_has_a_button_for_each_thing_it_can_tell_and_each_nation)
{
    Window w;
    const PanelWidget world{BarWidget::World};
    w.readings.settingsOf  = {world};
    const std::string chip = "id=\"toppanel-widgets-part-" + std::to_string(SlotOf(world)) + "-";
    const std::string rml  = Block(w.Pass(), "toppanel-widgets")->rml;
    for (const WidgetPart part : {WidgetPart::WorldShip, WidgetPart::WorldShop, WidgetPart::WorldTurnIn1, WidgetPart::WorldTurnIn2,
             WidgetPart::WorldSanDoria, WidgetPart::WorldBastok, WidgetPart::WorldWindurst, WidgetPart::WorldBeastmen, WidgetPart::WorldOres})
        CHECK(Has(rml, (chip + std::to_string(static_cast<int>(part)) + "\"").c_str()));
}

TEST(world_infos_tracked_ship_and_guild_show_only_with_their_buttons_on)
{
    Window w;
    const PanelWidget world{BarWidget::World};
    w.settings.Widget(world).on = true;
    w.readings.settingsOf       = {world};
    const auto rows = [&] { return Block(w.Pass(), "toppanel-widgets")->rml; };
    w.settings.Widget(world).design = DesignFrom(BarWidget::World, "ship | -shop");
    CHECK(Has(rows(), "toppanel-widgets-ship-world") && !Has(rows(), "toppanel-widgets-shop-world"));
    w.settings.Widget(world).design = DesignFrom(BarWidget::World, "shop | -ship");
    CHECK(!Has(rows(), "toppanel-widgets-ship-world") && Has(rows(), "toppanel-widgets-shop-world"));
}

TEST(world_infos_tracked_guilds_show_only_with_their_turn_in_buttons_on_and_pick_a_guild)
{
    Window w;
    const PanelWidget world{BarWidget::World};
    w.settings.Widget(world).on = true;
    w.readings.settingsOf       = {world};
    const auto rows = [&] { return Block(w.Pass(), "toppanel-widgets")->rml; };
    const std::string first = "toppanel-widgets-turn-in-1-world", second = "toppanel-widgets-turn-in-2-world";
    w.settings.Widget(world).design = DesignFrom(BarWidget::World, "ship | -turnin1 -turnin2");
    CHECK(!Has(rows(), first.c_str()) && !Has(rows(), second.c_str()));
    w.settings.Widget(world).design = DesignFrom(BarWidget::World, "turnin1 | -turnin2");
    CHECK(Has(rows(), first.c_str()) && !Has(rows(), second.c_str()));
    w.settings.Widget(world).design = DesignFrom(BarWidget::World, "turnin2 | -turnin1");
    CHECK(!Has(rows(), first.c_str()) && Has(rows(), second.c_str()));
    // Auto first, then the guilds Fishing to Cooking: the 9th option is Alchemy, guild 7.
    w.Pass({{second, kClickEvent, ""}});
    w.Pass({{second + kOptionIdInfix + "8", kClickEvent, ""}});
    CHECK((w.settings.Widget(world).worldTurnIns == std::array{kAutoGuild, 7}));
}

TEST(feedback_is_sent_only_once_its_fields_are_filled_and_the_card_says_how_it_went)
{
    Window w;
    w.state.page             = Page::Feedback;
    const std::string card   = "feedback-feedback-form";
    const std::string send   = card + "-send-feedback", text = card + "-feedback-text", topic = card + "-feedback-topic";
    const std::string other  = card + "-other";
    const auto says = [&](WindowWord word) { return Has(Block(w.Pass(), card.c_str())->rml, w.layout.WordOf(word).name); };
    const auto shows = [&](const std::string& id) { return At(Block(w.Pass(), card.c_str()), id) != std::string::npos; };

    w.Pass({{send, kClickEvent, ""}});
    CHECK(!w.state.feedbackRequested && w.state.feedbackStatus == FeedbackStatus::Missing);
    CHECK(says(WindowWord::SendFeedbackMissing));
    w.Pass({{text, kChangeEvent, "Names flicker."}});
    CHECK(w.state.feedback.text == "Names flicker." && !shows(other));
    // Other wants words of its own, in a box that only it shows.
    w.Pass({{topic, kClickEvent, ""}});
    w.Pass({{topic + "-o-5", kClickEvent, ""}});
    CHECK(w.state.feedback.topic == FeedbackTopic::Other && shows(other));
    w.Pass({{send, kClickEvent, ""}});
    CHECK(!w.state.feedbackRequested && w.state.feedbackStatus == FeedbackStatus::Missing);
    w.Pass({{other, kChangeEvent, "Fishing"}, {send, kClickEvent, ""}});
    CHECK(w.state.feedbackRequested && w.state.feedbackStatus == FeedbackStatus::Sending);
    CHECK(says(WindowWord::SendFeedbackSending) && !says(WindowWord::SendFeedbackMissing));
    // While it is on its way, another press sends nothing more.
    w.state.feedbackRequested = false;
    w.Pass({{send, kClickEvent, ""}});
    CHECK(!w.state.feedbackRequested);

    FeedbackAnswered(w.state, true);
    CHECK(says(WindowWord::SendFeedbackSent));
    CHECK(w.state.feedback.text.empty() && w.state.feedback.other.empty() && w.state.feedback.topic == FeedbackTopic::General);
}

TEST(feedback_the_service_did_not_take_is_kept_to_send_again)
{
    Window w;
    w.state.page   = Page::Feedback;
    w.state.feedback.text = "Names flicker.";
    w.Pass({{"feedback-feedback-form-send-feedback", kClickEvent, ""}});
    CHECK(w.state.feedbackRequested);
    w.state.feedbackRequested = false;
    FeedbackAnswered(w.state, false);
    CHECK(w.state.feedbackStatus == FeedbackStatus::Failed && w.state.feedback.text == "Names flicker.");
    CHECK(Has(Block(w.Pass(), "feedback-feedback-form")->rml, w.layout.WordOf(WindowWord::SendFeedbackFailed).name));
    w.Pass({{"feedback-feedback-form-send-feedback", kClickEvent, ""}});
    CHECK(w.state.feedbackRequested && w.state.feedbackStatus == FeedbackStatus::Sending);
}

TEST(a_designer_buttons_picture_is_drawn_with_its_icons_adjustment)
{
    Window w;
    const PanelWidget world{BarWidget::World};
    w.settings.Widget(world).on = true;
    w.readings.settingsOf       = {world};
    w.readings.partMarks[static_cast<size_t>(WidgetPart::WorldBastok)] = PartMark{std::nullopt, GamePicture::BastokCrest};
    w.readings.partMarks[static_cast<size_t>(WidgetPart::WorldShip)]   = PartMark{Icon::Star};
    const Form form = w.Pass();
    const std::string& rml = std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    // Bastok's crest a pixel down at 85% of its room, the star as it is.
    CHECK(Has(rml, ("<img class=\"dmark\" src=\"" + GamePictureSource(GamePicture::BastokCrest) +
                    "\" style=\"transform:translate(0px,1px) scale(0.85);\"/>").c_str()));
    CHECK(Has(rml, ("<img class=\"dmark\" src=\"" + IconSource(Icon::Star) + "\"/>").c_str()));
}

TEST(the_home_point_widgets_settings_have_no_designer_and_a_wrap_text_switch)
{
    Window w;
    const PanelWidget home{BarWidget::HomePoint}, zone{BarWidget::Zone};
    w.settings.Widget(home).on = w.settings.Widget(zone).on = true;
    const auto rows = [&](PanelWidget widget) {
        w.readings.settingsOf = {widget};
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    CHECK(Has(rows(zone), "class=\"design\"") && !Has(rows(zone), "wrap-text"));
    const std::string shown = rows(home);
    CHECK(!Has(shown, "class=\"design\"") && Has(shown, "wrap-text"));
    CHECK(w.settings.Widget(home).wrapText);
    w.Pass({{"toppanel-widgets-wrap-text-homepoint", kClickEvent, ""}});
    CHECK(!w.settings.Widget(home).wrapText);
}

TEST(the_dps_widgets_settings_have_no_designer_set_its_pets_and_damage_and_ask_for_a_reset)
{
    Window w;
    const PanelWidget dps{BarWidget::Dps}, zone{BarWidget::Zone};
    w.settings.Widget(dps).on = w.settings.Widget(zone).on = true;
    const auto rows = [&](PanelWidget widget) {
        w.readings.settingsOf = {widget};
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    const std::string other = rows(zone);
    CHECK(!Has(other, "include-pets") && !Has(other, "show-damage") && !Has(other, "reset-damage"));
    const std::string shown = rows(dps);
    CHECK(!Has(shown, "class=\"design\"") && Has(shown, "include-pets") && Has(shown, "show-damage"));
    w.Pass({{"toppanel-widgets-include-pets-dps", kClickEvent, ""}, {"toppanel-widgets-show-damage-dps", kClickEvent, ""}});
    CHECK(!w.settings.Widget(dps).dpsPets && w.settings.Widget(dps).dpsDamage);
    CHECK(!w.state.dpsResetRequested);
    CHECK(!w.Pass({{"toppanel-widgets-reset-damage-dps", kClickEvent, ""}}).changed);
    CHECK(w.state.dpsResetRequested);
}

TEST(a_dps_widgets_link_widget_row_comes_right_after_alignment)
{
    Window w;
    const PanelWidget dps{BarWidget::Dps}, zone{BarWidget::Zone};
    w.settings.Widget(dps).on = w.settings.Widget(zone).on = true;
    w.settings.Widget(dps).combine = zone;
    w.readings.settingsOf          = {dps};
    const FormBlock* rows          = Block(w.Pass(), "toppanel-widgets");
    const size_t alignment = At(rows, "toppanel-widgets-alignment-dps"), combine = At(rows, "toppanel-widgets-combine-dps"),
                 padding = At(rows, "toppanel-widgets-linked-padding-dps"), pets = At(rows, "toppanel-widgets-include-pets-dps");
    CHECK(alignment < combine && combine < padding && padding < pets && pets != std::string::npos);
}

TEST(show_mem_text_shows_with_the_performance_widgets_memory_button_and_switches_its_label)
{
    Window w;
    const PanelWidget performance{BarWidget::Performance};
    w.settings.Widget(performance).on = true;
    w.readings.settingsOf             = {performance};
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    w.settings.Widget(performance).design = DesignFrom(BarWidget::Performance, "fps -memory |");
    CHECK(!Has(rows(), "mem-text"));
    w.settings.Widget(performance).design = DesignFrom(BarWidget::Performance, "fps memory |");
    const std::string shown = rows();
    CHECK(Has(shown, "mem-text"));
    CHECK(!w.settings.Widget(performance).memText);
    w.Pass({{"toppanel-widgets-mem-text-performance", kClickEvent, ""}});
    CHECK(w.settings.Widget(performance).memText);
}

TEST(status_icons_offers_vanilla_then_each_pack_and_picking_one_leaves_the_theme_as_it_was)
{
    Window w;
    w.settings.barTheme      = BarTheme::PhoenixGold;
    const BarPalette custom  = w.settings.customPalette;
    w.state.page             = Page::Theme;
    const std::string icons  = "theme-theme-look-status-icons";
    const Form open = w.Pass({{icons, kClickEvent, ""}});
    CHECK(open.popup && Has(open.popup->rml, ">Vanilla<"));
    for (const std::string_view pack : kStatusPackNames)
        CHECK(Has(open.popup->rml, (">" + std::string(pack) + "<").c_str()));
    CHECK(!Has(open.popup->rml, (icons + "-o-" + std::to_string(kStatusPackCount + 1)).c_str()));
    // The second pack, after Vanilla and the first.
    CHECK(w.Pass({{icons + "-o-2", kClickEvent, ""}}).changed);
    CHECK_EQ(w.settings.statusIcons, 1);
    CHECK(w.settings.barTheme == BarTheme::PhoenixGold && w.settings.customPalette == custom);
}

TEST(display_shows_on_the_status_timers_widget_alone_and_picks_how_its_pins_show)
{
    Window w;
    const PanelWidget statuses{BarWidget::StatusTimers}, clock{BarWidget::EarthTime};
    w.settings.Widget(statuses).on = w.settings.Widget(clock).on = true;
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    w.readings.settingsOf = {clock};
    CHECK(!Has(rows(), "status-display"));
    w.readings.settingsOf = {statuses};
    CHECK(Has(rows(), "status-display"));
    const std::string list = "toppanel-widgets-status-display-statustimers";
    w.Pass({{list, kClickEvent, ""}});
    CHECK(w.Pass({{list + "-o-1", kClickEvent, ""}}).changed);
    CHECK(w.settings.Widget(statuses).statusDisplay == StatusDisplay::Icon);
}

TEST(active_statuses_only_shows_on_the_status_timers_widget_alone_and_switches_that_copy)
{
    Window w;
    const PanelWidget statuses{BarWidget::StatusTimers}, clock{BarWidget::EarthTime};
    w.settings.Widget(statuses).on = w.settings.Widget(clock).on = true;
    const std::optional<PanelWidget> copy = CloneWidget(w.settings, BarWidget::StatusTimers);
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    w.readings.settingsOf = {clock};
    CHECK(!Has(rows(), "active-only"));
    w.readings.settingsOf = {statuses};
    CHECK(Has(rows(), "active-only"));
    w.Pass({{"toppanel-widgets-active-only-statustimers", kClickEvent, ""}});
    CHECK(w.settings.Widget(statuses).statusActiveOnly && !w.settings.Widget(*copy).statusActiveOnly);
}

TEST(status_background_shows_on_the_status_timers_widget_alone_and_switches_that_copy)
{
    Window w;
    const PanelWidget statuses{BarWidget::StatusTimers}, clock{BarWidget::EarthTime};
    w.settings.Widget(statuses).on = w.settings.Widget(clock).on = true;
    const std::optional<PanelWidget> copy = CloneWidget(w.settings, BarWidget::StatusTimers);
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    w.readings.settingsOf = {clock};
    CHECK(!Has(rows(), "status-background"));
    w.readings.settingsOf = {statuses};
    CHECK(Has(rows(), "status-background"));
    w.Pass({{"toppanel-widgets-status-background-statustimers", kClickEvent, ""}});
    CHECK(w.settings.Widget(statuses).statusBackground && !w.settings.Widget(*copy).statusBackground);
}

TEST(timer_format_shows_on_the_status_timers_widget_alone_and_picks_how_its_times_read)
{
    Window w;
    const PanelWidget statuses{BarWidget::StatusTimers}, clock{BarWidget::EarthTime};
    w.settings.Widget(statuses).on = w.settings.Widget(clock).on = true;
    const auto rows = [&] {
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    w.readings.settingsOf = {clock};
    CHECK(!Has(rows(), "timer-format"));
    w.readings.settingsOf = {statuses};
    CHECK(Has(rows(), "timer-format"));
    const std::string list = "toppanel-widgets-timer-format-statustimers";
    w.Pass({{list, kClickEvent, ""}});
    CHECK(w.Pass({{list + "-o-2", kClickEvent, ""}}).changed);
    CHECK(w.settings.Widget(statuses).timerFormat == TimerFormat::Short);
}

TEST(the_fishing_widgets_settings_have_its_designer_and_pick_its_baits)
{
    Window w;
    const PanelWidget fishing{BarWidget::Fishing}, dps{BarWidget::Dps};
    w.settings.Widget(fishing).on = w.settings.Widget(dps).on = true;
    const auto rows = [&](PanelWidget widget) {
        w.readings.settingsOf = {widget};
        const Form form = w.Pass();
        return std::ranges::find(form.blocks, "toppanel-widgets", &FormBlock::id)->rml;
    };
    const std::string other = rows(dps);
    CHECK(!Has(other, "fishing-baits") && !Has(other, "class=\"design\""));
    const std::string shown = rows(fishing);
    CHECK(Has(shown, "class=\"design\"") && Has(shown, "fishing-baits"));
    const std::string baits = "toppanel-widgets-fishing-baits-fishing";
    w.Pass({{baits, kClickEvent, ""}});
    CHECK(w.Pass({{baits + "-o-0", kClickEvent, ""}}).changed);
    CHECK(w.settings.Widget(fishing).fishingBaits == FishBaits::All);
}

TEST(the_fishing_widgets_bait_and_rod_are_picked_by_name_after_any)
{
    Window w;
    const PanelWidget fishing{BarWidget::Fishing};
    w.settings.Widget(fishing).on = true;
    w.readings.settingsOf         = {fishing};
    // Every other is "Item N", which sorts after the Composite Fishing Rod and before the Little Worm.
    w.readings.itemName = [](uint16_t item) -> const char* {
        return item == 17396 ? "Little Worm" : item == 17381 ? "Composite Fishing Rod" : nullptr;
    };
    w.Pass();
    const std::string bait = "toppanel-widgets-fishing-bait-fishing", rod = "toppanel-widgets-fishing-rod-fishing";
    w.Pass({{bait, kClickEvent, ""}});
    CHECK(w.Pass({{bait + "-o-39", kClickEvent, ""}}).changed); // the last of 39
    w.Pass({{rod, kClickEvent, ""}});
    CHECK(w.Pass({{rod + "-o-1", kClickEvent, ""}}).changed);
    CHECK(w.settings.Widget(fishing).fishingBait == 17396 && w.settings.Widget(fishing).fishingRod == 17381);
    w.Pass({{rod, kClickEvent, ""}});
    CHECK(w.Pass({{rod + "-o-0", kClickEvent, ""}}).changed);
    CHECK_EQ(w.settings.Widget(fishing).fishingRod, 0);
}

// The card: the Icon, Alignment and Linked Padding tips are shared by every widget, and named one default for them
// all. Each widget's default, as default_settings.h has it (barBagsIcon=right, barGilIcon=hide, barTargetIcon=hide,
// barJobAlign=left, barZoneLinkPadding=19), or the struct's for a widget it leaves out and for a copy.
TEST(a_shared_widget_setting_names_that_widgets_own_default)
{
    const WindowLayout& layout = kWindowLayout;
    const auto side  = [&](IconSide s) { return std::string(layout.OptionsOf(WindowList::IconSides)[static_cast<size_t>(s)].name); };
    const auto align = [&](WidgetAlign a) { return std::string(layout.OptionsOf(WindowList::WidgetAligns)[static_cast<size_t>(a)].name); };
    CHECK_EQ(WidgetDefaultText(layout, WidgetTabsRow::Icon, BarWidget::Bags, {}), side(IconSide::Right));
    CHECK_EQ(WidgetDefaultText(layout, WidgetTabsRow::Icon, BarWidget::Currency, {}), side(IconSide::Hide));
    CHECK_EQ(WidgetDefaultText(layout, WidgetTabsRow::Icon, BarWidget::Target, {}), side(IconSide::Hide));
    CHECK_EQ(WidgetDefaultText(layout, WidgetTabsRow::Icon, BarWidget::Zone, {}), side(IconSide::Left));
    CHECK_EQ(WidgetDefaultText(layout, WidgetTabsRow::Icon, PanelWidget{BarWidget::Currency, 1}, {}), side(IconSide::Left));
    CHECK_EQ(WidgetDefaultText(layout, WidgetTabsRow::Alignment, BarWidget::Job, {}), align(WidgetAlign::Left));
    CHECK_EQ(WidgetDefaultText(layout, WidgetTabsRow::Alignment, BarWidget::Zone, {}), align(WidgetAlign::Location));
    CHECK(Has(WidgetDefaultText(layout, WidgetTabsRow::LinkedPadding, BarWidget::Zone, {}), "19"));
    CHECK(Has(WidgetDefaultText(layout, WidgetTabsRow::LinkedPadding, BarWidget::Target, {}), "0"));
}

// Every other tip that names a widget's own default fills it in the same way, as a copy gets the struct's defaults
// where default_settings.h sets the first widget's (barEarnedAlign=right, barExpBarText=percent, zoneId=false,
// statusDisplay=icon, clockDateFormat=monthDay).
TEST(a_widgets_tips_name_a_copys_own_defaults)
{
    const WindowLayout& layout = kWindowLayout;
    const CalendarDay day{2026, 11, 7};
    const auto named = [&](WidgetTabsRow row, BarWidget kind, int copy) { return WidgetDefaultText(layout, row, PanelWidget{kind, copy}, day); };
    const auto option = [&](WindowList list, size_t i) { return std::string(layout.OptionsOf(list)[i].name); };
    CHECK_EQ(named(WidgetTabsRow::EarnedAlign, BarWidget::Job, 0), option(WindowList::Align, static_cast<size_t>(Align::Right)));
    CHECK_EQ(named(WidgetTabsRow::EarnedAlign, BarWidget::Job, 1), option(WindowList::Align, static_cast<size_t>(Align::Left)));
    CHECK_EQ(named(WidgetTabsRow::BarTextAlign, BarWidget::Job, 1), option(WindowList::Align, static_cast<size_t>(Align::Center)));
    // The EXP Bar's text list starts with None.
    CHECK_EQ(named(WidgetTabsRow::BarText, BarWidget::Job, 0), option(WindowList::ExpBarText, static_cast<size_t>(ExpText::Percent) + 1));
    CHECK_EQ(named(WidgetTabsRow::BarText, BarWidget::Job, 1), option(WindowList::ExpBarText, 0));
    CHECK_EQ(named(WidgetTabsRow::JobText, BarWidget::Job, 1), option(WindowList::JobText, static_cast<size_t>(JobText::MainSub)));
    CHECK(Has(named(WidgetTabsRow::BarWidth, BarWidget::Job, 1), std::to_string(kDefaultExpBarWidth).c_str()));
    CHECK(Has(named(WidgetTabsRow::BarHeight, BarWidget::Job, 1), std::to_string(kDefaultExpBarHeight).c_str()));
    CHECK_EQ(named(WidgetTabsRow::ShowZoneId, BarWidget::Zone, 0), layout.WordOf(WindowWord::SwitchOff).name);
    CHECK_EQ(named(WidgetTabsRow::ShowZoneId, BarWidget::Zone, 1), layout.WordOf(WindowWord::SwitchOn).name);
    CHECK_EQ(named(WidgetTabsRow::MemText, BarWidget::Performance, 1), layout.WordOf(WindowWord::SwitchOff).name);
    CHECK_EQ(named(WidgetTabsRow::SyncedLevel, BarWidget::Job, 1), layout.WordOf(WindowWord::SwitchOff).name);
    CHECK_EQ(named(WidgetTabsRow::StatusDisplay, BarWidget::StatusTimers, 0), option(WindowList::StatusDisplay, static_cast<size_t>(StatusDisplay::Icon)));
    CHECK_EQ(named(WidgetTabsRow::StatusDisplay, BarWidget::StatusTimers, 1), option(WindowList::StatusDisplay, static_cast<size_t>(StatusDisplay::Both)));
    // A date format is named as the list shows it, by the day.
    CHECK_EQ(named(WidgetTabsRow::DateFormat, BarWidget::EarthTime, 0), "November 7th");
    CHECK_EQ(named(WidgetTabsRow::DateFormat, BarWidget::EarthTime, 1), "11/07/2026");
    CHECK_EQ(named(WidgetTabsRow::CustomIcons, BarWidget::Weather, 1), option(WindowList::CustomIcons, static_cast<size_t>(CustomIcons::Always)));
    CHECK_EQ(named(WidgetTabsRow::Bag1, BarWidget::Bags, 1), ContainerName(0));
    CHECK_EQ(named(WidgetTabsRow::Bag2, BarWidget::Bags, 1), ContainerName(kMogSatchel));
    // The tips themselves leave the default to the code.
    for (const LayoutRow& row : layout.RowsOf(*layout.SettingOf(SettingPiece::WidgetTabs)))
        if (!named(static_cast<WidgetTabsRow>(row.row), BarWidget::Job, 1).empty()) CHECK(Said(row.tip).find(kDefaultMark) != std::string_view::npos);
}

namespace
{
    const std::string kPopupMode = "combattext-combat-visibility-combat-popup-mode";
    void PickPopupMode(Window& w, PopupMode mode)
    {
        w.Pass({{kPopupMode, kClickEvent, ""}});
        w.Pass({{kPopupMode + "-o-" + std::to_string(static_cast<int>(mode)), kClickEvent, ""}});
    }
}

TEST(the_combat_text_page_takes_changes_only_while_combat_popups_are_headsups)
{
    Window w;
    w.state.page = Page::CombatText;
    const std::string card = "combattext-combat-appearance", size = card + "-combat-popup-size", font = card + "-combat-popup-font";
    CHECK(Block(w.Pass(), "combattext-on") == nullptr);
    for (const PopupMode mode : {PopupMode::Hidden, PopupMode::Vanilla})
    {
        PickPopupMode(w, mode);
        CHECK(w.settings.combatPopupMode == mode);
        const Form form = w.Pass();
        CHECK(ClassOn(form, card.c_str(), kOffClass) && ClassOn(form, (size + "-label-row").c_str(), kOffClass));
        CHECK(!ClassOn(form, "combattext-combat-visibility", kOffClass) && !ClassOn(form, (kPopupMode + "-label-row").c_str(), kOffClass));
        w.Pass({{size, kChangeEvent, "150"}});
        CHECK_EQ(w.settings.combatPopupSize, kDefaultCombatPopupSize);
    }
    PickPopupMode(w, PopupMode::HeadsUp);
    CHECK(w.settings.combatPopupMode == PopupMode::HeadsUp && !ClassOn(w.Pass(), card.c_str(), kOffClass));
    CHECK(w.Pass({{size, kChangeEvent, "60"}}).changed);
    CHECK_EQ(w.settings.combatPopupSize, 60);
    CHECK(w.Pass({{font, kClickEvent, ""}}).popup);
    // Default, then the game's two fonts, then the installed ones.
    w.Pass({{font + "-o-2", kClickEvent, ""}});
    CHECK(w.settings.combatPopupFont == kGameFontNarrowName);
    w.Pass({{font, kClickEvent, ""}});
    w.Pass({{font + "-o-3", kClickEvent, ""}});
    CHECK(w.settings.combatPopupFont == "Arial");
    w.Pass({{font, kClickEvent, ""}});
    w.Pass({{font + "-o-0", kClickEvent, ""}});
    CHECK(w.settings.combatPopupFont.empty());
}

TEST(a_combat_popup_types_color_is_picked_only_while_the_card_is_on)
{
    Window w;
    w.state.page            = Page::CombatText;
    w.settings.combatPopupMode = PopupMode::Vanilla;
    const std::string miss = "combattext-combat-colors-combat-popup-miss-color";
    const ColorPick& pick  = w.settings.combatPopupColors[static_cast<size_t>(PopupType::Miss)];
    w.Pass({{miss, kClickEvent, ""}});
    w.Pass({{miss + "-o-0", kClickEvent, ""}});
    CHECK(pick.source == ColorSource::Game);
    w.settings.combatPopupMode = PopupMode::HeadsUp;
    CHECK(w.Pass({{miss, kClickEvent, ""}}).popup);
    w.Pass({{miss + "-o-0", kClickEvent, ""}});
    CHECK(pick.source == ColorSource::Custom);
    CHECK(w.settings.combatPopupColors[static_cast<size_t>(PopupType::Critical)].source == ColorSource::Game);
}

TEST(with_custom_colors_off_the_combat_popup_color_picks_take_no_change)
{
    Window w;
    w.state.page = Page::CombatText;
    const std::string card = "combattext-combat-colors", miss = card + "-combat-popup-miss-color";
    const ColorPick& pick  = w.settings.combatPopupColors[static_cast<size_t>(PopupType::Miss)];
    w.Pass({{card + "-combat-popup-custom-colors", kClickEvent, ""}});
    CHECK(!w.settings.combatPopupCustomColors);
    w.Pass({{miss, kClickEvent, ""}});
    w.Pass({{miss + "-o-0", kClickEvent, ""}});
    CHECK(pick.source == ColorSource::Game);
}

TEST(only_the_skillchains_color_can_be_its_elements)
{
    Window w;
    w.state.page = Page::CombatText;
    const std::string card = "combattext-combat-colors";
    const auto pickLast    = [&](PopupType type, const std::string& key) {
        const std::string row = card + "-" + key;
        w.Pass({{row, kClickEvent, ""}});
        w.Pass({{row + "-o-2", kClickEvent, ""}});
        return w.settings.combatPopupColors[static_cast<size_t>(type)].source;
    };
    w.settings.combatPopupColors[static_cast<size_t>(PopupType::Skillchain)].source = ColorSource::Game;
    CHECK(pickLast(PopupType::Skillchain, "combat-popup-skillchain-color") == ColorSource::Element);
    CHECK(pickLast(PopupType::Critical, "combat-popup-critical-color") == ColorSource::Game);
}

TEST(the_damage_numbers_outline_takes_its_thickness_and_color_on_one_row_and_the_duration_and_fade_their_seconds)
{
    Window w;
    w.state.page = Page::CombatText;
    const std::string card = "combattext-combat-appearance", outline = card + "-combat-popup-outline";
    const Form form = w.Pass();
    const FormBlock* block = Block(form, card.c_str());
    CHECK(block != nullptr);
    // The swatch is on the slider's row, before the next row starts.
    const std::string& rml = block->rml;
    const size_t row = rml.find("id=\"" + outline + "-label-row\""), swatch = rml.find("id=\"" + outline + "-swatch\"");
    CHECK(row != std::string::npos && swatch != std::string::npos && swatch > row && rml.find("class=\"row", row + 1) > swatch);
    CHECK(w.Pass({{outline, kChangeEvent, "5"}}).changed);
    CHECK_EQ(w.settings.combatPopupOutline, 5);
    CHECK(w.Pass({{outline + "-swatch", kClickEvent, ""}}).popup);
    CHECK(w.Pass({{outline + "-swatch-p-r", kChangeEvent, "255"}}).changed);
    CHECK_EQ(ToArgb(w.settings.combatPopupOutlineColor), 0xFFFF0000u);
    CHECK(w.Pass({{card + "-combat-popup-fade", kChangeEvent, "1.3"}}).changed);
    CHECK_EQ(w.settings.combatPopupFade, 1.3f);
    CHECK(w.Pass({{card + "-combat-popup-duration", kChangeEvent, "2.5"}}).changed);
    CHECK_EQ(w.settings.combatPopupDuration, 2.5f);
    CHECK(w.Pass({{card + "-combat-popup-fade", kChangeEvent, "0"}}).changed);
    CHECK_EQ(w.settings.combatPopupFade, 0.0f);
}

TEST(popup_timing_is_vanilla_or_instant_and_instant_starts_them_early)
{
    Window w;
    w.state.page = Page::CombatText;
    const std::string timing = "combattext-combat-appearance-combat-popup-timing";
    CHECK(!w.settings.combatPopupRightAway);
    CHECK(w.Pass({{timing, kClickEvent, ""}}).popup);
    w.Pass({{timing + "-o-1", kClickEvent, ""}});
    CHECK(w.settings.combatPopupRightAway);
    w.Pass({{timing, kClickEvent, ""}});
    w.Pass({{timing + "-o-0", kClickEvent, ""}});
    CHECK(!w.settings.combatPopupRightAway);
}

TEST(popup_font_weight_picks_gdis_weight_thin_to_black)
{
    Window w;
    w.state.page = Page::CombatText;
    const std::string weight = "combattext-combat-appearance-combat-popup-font-weight";
    CHECK(w.Pass({{weight, kClickEvent, ""}}).popup);
    w.Pass({{weight + "-o-5", kClickEvent, ""}});
    CHECK_EQ(w.settings.combatPopupFontWeight, 700);
    w.Pass({{weight, kClickEvent, ""}});
    w.Pass({{weight + "-o-0", kClickEvent, ""}});
    CHECK_EQ(w.settings.combatPopupFontWeight, 100);
    w.Pass({{weight, kClickEvent, ""}});
    w.Pass({{weight + "-o-6", kClickEvent, ""}});
    CHECK_EQ(w.settings.combatPopupFontWeight, 900);
}

namespace
{
    const std::string kShowCard = "combattext-combat-show-";
    std::string ShowToggle(std::string_view row, int target) { return kShowCard + std::string(row) + "-combat-popup-show-s-" + std::to_string(target); }
}

TEST(the_show_cards_toggles_switch_where_each_kind_of_number_pops_and_whose_count_on_enemies)
{
    Window w;
    w.state.page     = Page::CombatText;
    const auto shown = [&](PopupShowRow row) { return w.settings.combatPopupFilter.shown[static_cast<size_t>(row)]; };
    CHECK(w.Pass({{ShowToggle("damage", 1), kClickEvent, ""}}).changed); // Party
    CHECK_EQ(shown(PopupShowRow::Damage), 0x0D);
    w.Pass({{ShowToggle("debuffs", 3), kClickEvent, ""}}); // Enemies
    w.Pass({{ShowToggle("debuffs", 0), kClickEvent, ""}}); // You
    CHECK_EQ(shown(PopupShowRow::Debuffs), 0x06);
    w.Pass({{ShowToggle("damage", 1), kClickEvent, ""}});
    CHECK_EQ(shown(PopupShowRow::Damage), 0x0F);
    for (const PopupShowRow untouched : {PopupShowRow::Critical, PopupShowRow::Burst, PopupShowRow::Skillchain,
             PopupShowRow::Spell, PopupShowRow::Miss, PopupShowRow::Recovery, PopupShowRow::Buffs})
        CHECK_EQ(shown(untouched), 0x0F);
    const std::string enemies = kShowCard + "combat-popup-on-enemies";
    CHECK(w.Pass({{enemies, kClickEvent, ""}}).popup);
    w.Pass({{enemies + "-o-0", kClickEvent, ""}});
    CHECK(w.settings.combatPopupFilter.onEnemies == PopupActors::Yours);
    w.Pass({{enemies, kClickEvent, ""}});
    w.Pass({{enemies + "-o-1", kClickEvent, ""}});
    CHECK(w.settings.combatPopupFilter.onEnemies == PopupActors::Party);
}

TEST(the_show_card_fades_while_headsup_does_not_draw_the_popups)
{
    Window w;
    w.state.page = Page::CombatText;
    const PopupFilter all;
    w.settings.combatPopupMode = PopupMode::Vanilla;
    for (const std::string_view row : {"damage", "buffs", "debuffs"})
        w.Pass({{ShowToggle(row, 0), kClickEvent, ""}});
    const std::string enemies = kShowCard + "combat-popup-on-enemies";
    CHECK(!w.Pass({{enemies, kClickEvent, ""}}).popup);
    CHECK(w.settings.combatPopupFilter == all);
    w.settings.combatPopupMode = PopupMode::HeadsUp;
    w.Pass({{ShowToggle("buffs", 0), kClickEvent, ""}});
    CHECK_EQ(w.settings.combatPopupFilter.shown[static_cast<size_t>(PopupShowRow::Buffs)], 0x0E);
}

namespace
{
    const std::string kPopupCard = "combattext-combat-placement";
    std::string KindChip(PopupType type)
    {
        return kPopupCard + "-popup-kind-" + std::to_string(static_cast<int>(type));
    }
    std::string ColumnEnd(PopupSide side)
    {
        return kPopupCard + "-popup-column-end-" + std::to_string(static_cast<int>(side));
    }
}

TEST(a_combat_popup_kind_dragged_to_a_column_goes_there_and_all_are_spread_and_nudged_only_while_they_are_on)
{
    Window w;
    w.state.page            = Page::CombatText;
    w.settings.combatPopupMode = PopupMode::Vanilla;
    const std::string look = "combattext-combat-appearance";
    const std::string x = look + "-combat-popup-spread", y = look + "-combat-popup-y", height = look + "-combat-popup-height";
    const PopupSide& spell    = w.settings.combatPopupPlacement.sides[static_cast<size_t>(PopupType::Spell)];
    const PopupSide& recovery = w.settings.combatPopupPlacement.sides[static_cast<size_t>(PopupType::Recovery)];
    w.Pass({{ColumnEnd(PopupSide::Middle), kDropEvent, KindChip(PopupType::Spell)}, {x, kChangeEvent, "40"}, {height, kChangeEvent, "50"}});
    CHECK(spell == PopupSide::Right && w.settings.combatPopupSpread == kDefaultCombatPopupSpread && w.settings.combatPopupHeight == 90);
    w.settings.combatPopupMode = PopupMode::HeadsUp;
    CHECK(w.Pass({{ColumnEnd(PopupSide::Middle), kDropEvent, KindChip(PopupType::Spell)}}).changed);
    CHECK(spell == PopupSide::Middle && w.settings.combatPopupPlacement.sides[static_cast<size_t>(PopupType::Dealt)] == PopupSide::Right);
    CHECK(w.Pass({{KindChip(PopupType::Spell), kDropEvent, KindChip(PopupType::Recovery)}}).changed);
    CHECK(recovery == PopupSide::Middle);
    CHECK(!w.Pass({{ColumnEnd(PopupSide::Middle), kDropEvent, KindChip(PopupType::Recovery)}}).changed);
    CHECK(w.Pass({{x, kChangeEvent, "40"}}).changed);
    CHECK(w.Pass({{y, kChangeEvent, "-25"}}).changed);
    CHECK(w.Pass({{height, kChangeEvent, "50"}}).changed);
    CHECK(w.settings.combatPopupSpread == 40 && w.settings.combatPopupY == -25 && w.settings.combatPopupHeight == 50);
}

TEST(a_combat_popup_kinds_check_switches_it_on_and_off_and_leaves_the_others)
{
    Window w;
    w.state.page             = Page::CombatText;
    const uint16_t& shown    = w.settings.combatPopupPlacement.shown;
    const std::string toggle = KindChip(PopupType::Miss) + "-on";
    CHECK(ClassOn(w.Pass(), KindChip(PopupType::Miss).c_str(), "on"));
    CHECK(w.Pass({{toggle, kClickEvent, ""}}).changed);
    CHECK_EQ(shown, 0x3F7);
    CHECK(!ClassOn(w.Pass(), KindChip(PopupType::Miss).c_str(), "on") && ClassOn(w.Pass(), KindChip(PopupType::Dealt).c_str(), "on"));
    CHECK(w.Pass({{ColumnEnd(PopupSide::Middle), kDropEvent, KindChip(PopupType::Miss)}}).changed);
    CHECK(w.settings.combatPopupPlacement.sides[static_cast<size_t>(PopupType::Miss)] == PopupSide::Middle && shown == 0x3F7);
    w.Pass({{toggle, kClickEvent, ""}});
    CHECK_EQ(shown, 0x3FF);
}

TEST(each_visibility_switch_flips_its_own_setting)
{
    Window w;
    w.state.page = Page::CombatText;
    using Toggle = bool PopupFilter::*;
    const std::pair<const char*, Toggle> switches[] = {{"on-self", &PopupFilter::onSelf}, {"on-mobs-by-you", &PopupFilter::onMobsByYou},
        {"on-mobs-by-others", &PopupFilter::onMobsByOthers}, {"on-players", &PopupFilter::onPlayers}};
    for (const auto& [key, field] : switches)
    {
        const PopupFilter before = w.settings.combatPopupFilter;
        CHECK(w.Pass({{std::string("combattext-combat-visibility-combat-popup-") + key, kClickEvent, ""}}).changed);
        PopupFilter want = before;
        want.*field      = !(before.*field);
        CHECK(w.settings.combatPopupFilter == want);
    }
    PickPopupMode(w, PopupMode::Vanilla);
    w.Pass({{"combattext-combat-visibility-combat-popup-on-self", kClickEvent, ""}});
    CHECK(!w.settings.combatPopupFilter.onSelf);
}

TEST(the_combat_text_page_has_one_placement_and_it_stays_while_only_mobs_or_players_pop)
{
    Window w;
    w.state.page   = Page::CombatText;
    PopupFilter& f = w.settings.combatPopupFilter;
    f.onSelf       = false;
    const Form form = w.Pass();
    CHECK(Block(form, kPopupCard.c_str()) != nullptr);
    CHECK(Block(form, "combattext-combat-placement-mobs") == nullptr && Block(form, "combattext-combat-placement-players") == nullptr);
}

TEST(the_notifications_page_sets_the_look_of_every_notification)
{
    Window w;
    w.state.page           = Page::Notifications;
    const std::string look = "notifications-notice-look";
    CHECK(w.Pass({{look + "-notice-width", kChangeEvent, "100"}}).changed);
    CHECK_EQ(w.settings.noticeWidth, kFlexibleNoticeWidth);
    CHECK(w.Pass({{look + "-notice-most", kChangeEvent, "3"}}).changed);
    CHECK_EQ(w.settings.noticeMost, 3);
    CHECK(w.Pass({{look + "-notice-master-volume", kChangeEvent, "40"}}).changed);
    CHECK_EQ(w.settings.noticeVolume, 40);
    CHECK(w.Pass({{look + "-notice-fit-s-1", kClickEvent, ""}}).changed);
    CHECK(w.settings.noticeFit == NoticeFit::Truncate);
    CHECK(w.Pass({{look + "-notice-align-s-2", kClickEvent, ""}}).changed);
    CHECK(w.settings.noticeAlign == HelpAnchor::Right);
    CHECK(w.Pass({{look + "-notice-bar", kClickEvent, ""}}).changed);
    CHECK(!w.settings.noticeBar);
    CHECK(w.Pass({{look + "-notice-fade", kChangeEvent, "0"}}).changed);
    CHECK_EQ(w.settings.noticeFade, 0.0f);
    // Fade Speed steps by 0.2 s.
    const Form form = w.Pass({{look + "-notice-fade", kChangeEvent, "1.4"}});
    CHECK(form.changed && w.settings.noticeFade == 1.4f);
    const std::string& rml = Block(form, look.c_str())->rml;
    const size_t fade      = rml.find("id=\"" + look + "-notice-fade\"");
    CHECK(fade != std::string::npos && rml.compare(rml.find("step=\"", fade), 10, "step=\"0.2\"") == 0);
    // Duration is the friends' own: an invite always stays its 90 seconds.
    CHECK(!Has(rml, "notice-seconds"));
    CHECK(w.Pass({{"notifications-notice-friends-notice-seconds", kChangeEvent, "12"}}).changed);
    CHECK_EQ(w.settings.noticeSeconds, 12);
}

TEST(changing_an_anchor_moves_the_spot_and_not_the_stack)
{
    Window w;
    w.state.page              = Page::Notifications;
    w.readings.noticeBounds   = NoticeRect{100.0f, 200.0f, 300.0f, 150.0f};
    w.readings.screenWidth    = 1000;
    w.readings.screenHeight   = 800;
    const std::string look    = "notifications-notice-look";
    CHECK(w.Pass({{look + "-notice-anchor-s-2", kClickEvent, ""}}).changed);
    CHECK(w.settings.noticeAnchor == HelpAnchor::Right);
    CHECK(w.settings.noticeAcross == 4000 && w.settings.noticeDown == 2500); // (400, 200) of 1000 by 800
    CHECK(w.Pass({{look + "-notice-edge-s-1", kClickEvent, ""}}).changed);
    CHECK(w.settings.noticeEdge == NoticeEdge::Bottom);
    CHECK(w.settings.noticeAcross == 4000 && w.settings.noticeDown == 4375); // its bottom edge, 350
    Window unseen;
    unseen.state.page = Page::Notifications;
    unseen.Pass({{look + "-notice-anchor-s-2", kClickEvent, ""}});
    CHECK(unseen.settings.noticeAnchor == HelpAnchor::Right && unseen.settings.noticeAcross == kFishBarUnplaced);
}

TEST(each_kind_picks_its_sound_from_the_list)
{
    Window w;
    w.state.page = Page::Notifications;
    const std::string offline = "notifications-notice-friends-friend-notice-offline-sound";
    w.Pass({{offline, kClickEvent, ""}});
    CHECK(w.Pass({{offline + "-o-2", kClickEvent, ""}}).changed);
    CHECK_EQ(w.settings.friendNoticeOfflineSound, kFirstCallChoice);
    CHECK(w.state.soundPicked == NoticeKind::Offline);
    w.state.soundPicked.reset();
    w.Pass();
    CHECK(!w.state.soundPicked); // once a pick
    const std::string party = "notifications-notice-party-party-notice-sound";
    w.Pass({{party, kClickEvent, ""}});
    w.Pass({{party + "-o-0", kClickEvent, ""}});
    CHECK_EQ(w.settings.partyNoticeSound, kNoSound);
    CHECK(w.state.soundPicked == NoticeKind::PartyInvite);
}

TEST(friends_included_asks_the_plugin_for_the_new_pick)
{
    Window w;
    w.state.page = Page::Notifications;
    const std::vector<FriendEntry> friends = {{1002, "Zed", "Zed", false}, {1001, "Amy", "", true}};
    FriendsIncluded included;
    w.readings.friends     = &friends;
    w.readings.included    = &included;
    const std::string list = "notifications-notice-friends-friends-included";
    w.Pass({{list, kClickEvent, ""}});
    CHECK(!w.Pass({{list + "-o-1", kClickEvent, ""}}).changed);
    CHECK((w.state.includedAsked == FriendsIncluded{true, {}}));
    w.state.includedAsked.reset();
    included = {true, {}};
    w.Pass({{list + "-o-2", kClickEvent, ""}}); // Amy, first by name
    CHECK((w.state.includedAsked == FriendsIncluded{false, {1002}}));
    w.state.includedAsked.reset();
    w.readings.friends = nullptr;
    const Form none    = w.Pass({{list + "-o-2", kClickEvent, ""}});
    CHECK(!w.state.includedAsked && none.popup && none.popup->rml.find(list + "-o-2") == std::string::npos);
}

TEST(the_test_button_asks_the_plugin)
{
    Window w;
    w.state.page = Page::Notifications;
    CHECK(!w.Pass({{"notifications-notice-look-notice-test", kClickEvent, ""}}).changed);
    CHECK(w.state.noticeTestRequested);
}

TEST(a_setting_of_a_kind_that_is_off_is_not_shown)
{
    Window w;
    w.state.page         = Page::Notifications;
    w.settings.partyNotice = false;
    w.Pass({{"notifications-notice-party-party-notice-buttons", kClickEvent, ""}});
    CHECK(w.settings.partyNoticeButtons);
    w.Pass({{"notifications-notice-party-party-notice-place-s-2", kClickEvent, ""}});
    CHECK(w.settings.partyNoticePlace == InvitePlace::Auto);
    w.settings.friendNoticeOnline = false;
    const std::string online = "notifications-notice-friends-friend-notice-online-sound";
    w.Pass({{online, kClickEvent, ""}});
    w.Pass({{online + "-o-5", kClickEvent, ""}});
    CHECK_EQ(w.settings.friendNoticeOnlineSound, kChimeSound);
}


namespace
{
    // Whether the element of this id holds a warning that HeadsUp sends packets, with a tip, before its next end.
    bool WarnsOfPackets(const FormBlock* block, const std::string& id, const char* inside)
    {
        const size_t at = At(block, id);
        if (at == std::string::npos) return false;
        const size_t from = block->rml.find(inside, at), end = block->rml.find("</div>", from);
        const size_t mark = block->rml.find(std::string("class=\"") + kSendsPacketsClass + "\"", from);
        return from != std::string::npos && mark < end && block->rml.find(std::string(kMenuTipAttribute) + "=\"", mark) < end;
    }
}

// "Put a warning next to every setting that makes HeadsUp ask the server for something, or makes it send a packet
// more often than a normal player would."
TEST(each_setting_that_makes_headsup_send_packets_warns_of_it_on_its_label)
{
    Window w;
    w.state.page          = Page::Entities;
    const FormBlock* card = Block(w.Pass(), "entities-nameplates");
    CHECK(WarnsOfPackets(card, "entities-nameplates-auto-check-label", ">"));
    CHECK(WarnsOfPackets(card, "entities-nameplates-look-up-players-label", ">"));
    CHECK(!WarnsOfPackets(card, "entities-nameplates-stack-names-label", ">"));
}

// Conquest standings and currencies are asked for while their widgets show, so the warning goes on their chips.
TEST(each_widget_that_makes_headsup_send_packets_warns_of_it_on_its_chip)
{
    Window w;
    w.state.page = Page::TopPanel;
    for (const BarWidget kind : {BarWidget::Zone, BarWidget::World, BarWidget::Currency, BarWidget::Bags, BarWidget::Update})
        if (!Placed(w.settings.barSections, PanelWidget{kind})) w.settings.barSections[0].push_back(PanelWidget{kind});
    const FormBlock* layout = Block(w.Pass(), "toppanel-layout");
    const auto chip         = [](BarWidget kind) { return "toppanel-layout-chip-" + std::to_string(SlotOf(PanelWidget{kind})); };
    for (const BarWidget kind : {BarWidget::Zone, BarWidget::World, BarWidget::Currency})
        CHECK(WarnsOfPackets(layout, chip(kind), "class=\"wname\""));
    CHECK(!WarnsOfPackets(layout, chip(BarWidget::Bags), "class=\"wname\""));
    CHECK(!WarnsOfPackets(layout, chip(BarWidget::Update), "class=\"wname\""));
    // World Info asks for the standings on its own, Zone widget or not, and also fetches the guilds' turn-ins from
    // Phoenix's website; the Zone widget does neither of World Info's.
    const auto chipSays = [&](BarWidget kind, WindowWord word)
    {
        const size_t at = At(layout, chip(kind)), name = layout->rml.find("class=\"wname\"", at);
        return layout->rml.substr(name, layout->rml.find("</div>", name) - name).find(EscapedRml(Said(w.layout.WordOf(word).tip))) !=
               std::string::npos;
    };
    CHECK(chipSays(BarWidget::World, WindowWord::SendsTurnIns));
    CHECK(chipSays(BarWidget::World, WindowWord::SendsWorldConquest) && !chipSays(BarWidget::World, WindowWord::SendsConquest));
    CHECK(chipSays(BarWidget::Zone, WindowWord::SendsConquest));
    CHECK(!chipSays(BarWidget::Zone, WindowWord::SendsTurnIns) && !chipSays(BarWidget::Zone, WindowWord::SendsWorldConquest));
}

TEST(the_style_picks_full_or_compact_and_compact_hides_width_and_height)
{
    Window w;
    w.state.page            = Page::Notifications;
    const std::string look  = "notifications-notice-look";
    const std::string style = look + "-notice-style-s-";
    const auto shows = [&](const Form& form, const std::string& id) {
        return Has(Block(form, look.c_str())->rml, ("id=\"" + look + "-" + id + "\"").c_str());
    };
    const Form full = w.Pass();
    CHECK(shows(full, "notice-width") && shows(full, "notice-height"));
    CHECK(w.Pass({{style + "1", kClickEvent, ""}}).changed);
    CHECK(w.settings.noticeStyle == NoticeStyle::Compact);
    const Form compact = w.Pass();
    CHECK(!shows(compact, "notice-width") && !shows(compact, "notice-height") && shows(compact, "notice-fit"));
    CHECK(w.Pass({{style + "0", kClickEvent, ""}}).changed);
    CHECK(w.settings.noticeStyle == NoticeStyle::Full);
}

TEST(invite_position_is_picked_from_its_three_segments)
{
    Window w;
    w.state.page = Page::Notifications;
    CHECK(w.Pass({{"notifications-notice-party-party-notice-place-s-2", kClickEvent, ""}}).changed);
    CHECK(w.settings.partyNoticePlace == InvitePlace::Bottom);
    CHECK(w.Pass({{"notifications-notice-party-party-notice-place-s-0", kClickEvent, ""}}).changed);
    CHECK(w.settings.partyNoticePlace == InvitePlace::Auto);
}

namespace
{
    constexpr uint16_t kCurseStatus = 9, kCurseIIStatus = 20; // a debuff nobody stars by default, and its name's second id
    const char* kPlayersStatuses = "players-plate-statuses";
    std::string StarOf(uint16_t id) { return std::string(kPlayersStatuses) + "-star-" + std::to_string(id); }
}

// John (2026-11-19): a "Buffs & Debuffs" section "only visible if either button is used".
TEST(the_buffs_and_debuffs_card_shows_once_a_line_uses_either_tag)
{
    Window w;
    w.state.page = Page::Players;
    CHECK(Block(w.Pass(), kPlayersStatuses) == nullptr);
    w.settings.Kind(PlateKind::Players).lines[0].text = "$debuffs";
    CHECK(Block(w.Pass(), kPlayersStatuses) != nullptr);
    w.settings.Kind(PlateKind::Players).lines[0].text = "${sync|buffs}";
    CHECK(Block(w.Pass(), kPlayersStatuses) != nullptr);
    for (const Page page : {Page::Npcs, Page::Pets})
    {
        w.state.page = page;
        for (PlateKind kind : {PlateKind::Npcs, PlateKind::Pets})
            w.settings.Kind(kind).lines[0].text = "$buffs $debuffs";
        const Form form = w.Pass();
        CHECK(std::ranges::none_of(form.blocks, [](const FormBlock& b) { return b.id.ends_with("plate-statuses"); }));
    }
}

TEST(a_click_on_a_star_stars_that_kinds_status_and_a_second_takes_it_off)
{
    Window w;
    w.state.page = Page::Players;
    w.settings.Kind(PlateKind::Players).lines[0].text = "$debuffs";
    const std::vector<uint16_t> self = w.settings.Kind(PlateKind::Self).shownStatuses;
    const Form form = w.Pass();
    CHECK(At(Block(form, kPlayersStatuses), StarOf(kCurseStatus)) != std::string::npos);
    CHECK(w.Pass({{StarOf(kCurseStatus), kClickEvent, ""}}).changed);
    CHECK(StarredByName(w.settings.Kind(PlateKind::Players).shownStatuses, kCurseStatus));
    CHECK(w.settings.Kind(PlateKind::Self).shownStatuses == self);
    w.settings.Kind(PlateKind::Players).shownStatuses.push_back(kCurseIIStatus); // the same name twice, by hand
    CHECK(w.Pass({{StarOf(kCurseStatus), kClickEvent, ""}}).changed);
    CHECK(!StarredByName(w.settings.Kind(PlateKind::Players).shownStatuses, kCurseStatus));
}

// "Only do this when loading in though so that they're not moving with every click."
TEST(a_starred_status_moves_up_only_when_the_page_opens_again)
{
    Window w;
    w.state.page = Page::Players;
    w.settings.Kind(PlateKind::Players).lines[0].text = "$debuffs";
    const auto place = [&](const Form& form) { return At(Block(form, kPlayersStatuses), StarOf(kCurseStatus)); };
    const Form first    = w.Pass();
    const size_t before = place(first);
    const size_t sleep  = At(Block(first, kPlayersStatuses), StarOf(2)); // starred by default, so near the top
    CHECK(sleep < before);
    w.Pass({{StarOf(kCurseStatus), kClickEvent, ""}});
    CHECK(place(w.Pass()) > sleep);
    w.Pass({{"nav-self", kClickEvent, ""}});
    w.Pass({{"nav-players", kClickEvent, ""}});
    const Form reopened = w.Pass();
    CHECK(place(reopened) < At(Block(reopened, kPlayersStatuses), StarOf(4))); // before Paralysis, by name
}

TEST(only_party_members_is_on_the_players_page_alone)
{
    Window w;
    for (PlateKind kind : {PlateKind::Players, PlateKind::Self, PlateKind::Mobs})
        w.settings.Kind(kind).lines[0].text = "$buffs";
    w.state.page = Page::Players;
    const std::string partyOnly = "players-plate-statuses-status-party-only";
    const Form players          = w.Pass();
    CHECK(At(Block(players, kPlayersStatuses), partyOnly) != std::string::npos);
    const bool changed = w.Pass({{partyOnly, kClickEvent, ""}}).changed;
    CHECK(changed && !w.settings.Kind(PlateKind::Players).statusPartyOnly);
    for (const Page page : {Page::Self, Page::Mobs})
    {
        w.state.page = page;
        const Form form = w.Pass();
        const auto card = std::ranges::find_if(form.blocks, [](const FormBlock& b) { return b.id.ends_with("plate-statuses"); });
        CHECK(card != form.blocks.end() && card->rml.find("status-party-only") == std::string::npos);
    }
}

TEST(the_status_rows_show_a_star_clicked_and_the_background_switched_at_once)
{
    Window w;
    w.state.page = Page::Players;
    w.settings.Kind(PlateKind::Players).lines[0].text = "$debuffs";
    const std::string star = "class=\"sstar dim\" id=\"" + StarOf(kCurseStatus) + "\"";
    const auto rows        = [&] { return Block(w.Pass(), kPlayersStatuses)->rml; };
    CHECK(Has(rows(), star.c_str()));
    w.Pass({{StarOf(kCurseStatus), kClickEvent, ""}});
    CHECK(!Has(rows(), star.c_str()) && Has(rows(), ("class=\"sstar\" id=\"" + StarOf(kCurseStatus) + "\"").c_str()));
    const std::string back = IconSource(Icon::DebuffBack);
    CHECK(!Has(rows(), back.c_str()));
    w.settings.Kind(PlateKind::Players).statusBack = true;
    CHECK(Has(rows(), back.c_str()));
}

TEST(the_hp_and_mp_bars_card_shows_once_a_line_uses_a_bar_and_sets_that_kinds_bars)
{
    Window w;
    w.state.page = Page::Mobs;
    const char* kCard  = "mobs-plate-bars";
    const char* kWidth = "mobs-plate-bars-bar-width-mobs-bars";
    CHECK(Block(w.Pass(), kCard) == nullptr);
    w.settings.Kind(PlateKind::Mobs).lines[0].text = "$hpbar";
    const Form mobs = w.Pass();
    CHECK(Block(mobs, kCard) != nullptr && Has(Block(mobs, kCard)->rml, kWidth));
    CHECK(!Has(Block(mobs, kCard)->rml, "mp-color")); // a mob has no MP the game tells
    const int players = w.settings.Kind(PlateKind::Players).bars.width;
    CHECK(w.Pass({{kWidth, kChangeEvent, "120"}}).changed);
    CHECK_EQ(w.settings.Kind(PlateKind::Mobs).bars.width, 120);
    CHECK_EQ(w.settings.Kind(PlateKind::Players).bars.width, players);
    w.state.page = Page::Self;
    w.settings.Kind(PlateKind::Self).lines[0].text = "$mpbar";
    const FormBlock* self = Block(w.Pass(), "self-plate-bars");
    CHECK(self != nullptr && Has(self->rml, "mp-color"));
    w.state.page = Page::Npcs;
    w.settings.Kind(PlateKind::Npcs).lines[0].text = "$hpbar";
    const Form npcs = w.Pass();
    CHECK(std::ranges::none_of(npcs.blocks, [](const FormBlock& b) { return b.id.ends_with("plate-bars"); }));
}

TEST(a_bars_padding_fades_until_its_position_takes_the_bars_out_of_their_line)
{
    Window w;
    w.state.page = Page::Mobs;
    w.settings.Kind(PlateKind::Mobs).lines[0].text = "$hpbar";
    const char* kPadding = "mobs-plate-bars-bar-padding-mobs-bars";
    PlateBarSettings& bars = w.settings.Kind(PlateKind::Mobs).bars;
    const auto faded = [&] { return ClassOn(w.Pass(), (std::string(kPadding) + "-label-row").c_str(), "off"); };
    CHECK(faded());
    bars.place = PlateBarPlace::Bottom;
    CHECK(!faded());
    CHECK(w.Pass({{kPadding, kChangeEvent, "12"}}).changed);
    CHECK_EQ(bars.padding, 12);
}

TEST(the_panels_position_shows_its_height_only_at_custom_and_hides_shift_vanilla_ui_there)
{
    Window w;
    w.state.page = Page::TopPanel;
    const std::string card = "toppanel-top-panel", position = card + "-panel-position";
    const auto shows = [&](const Form& form, const std::string& id) {
        return Has(Block(form, card.c_str())->rml, ("id=\"" + card + "-" + id + "\"").c_str());
    };
    const Form top = w.Pass();
    CHECK(!shows(top, "vertical-position") && shows(top, "shift-vanilla-ui"));
    w.Pass({{position, kClickEvent, ""}});
    CHECK(w.Pass({{position + "-o-2", kClickEvent, ""}}).changed);
    CHECK(w.settings.barPosition == BarPosition::Custom);
    const Form custom = w.Pass();
    CHECK(shows(custom, "vertical-position") && !shows(custom, "shift-vanilla-ui"));
    CHECK(w.Pass({{card + "-vertical-position", kCommitEvent, "300"}}).changed);
    CHECK_EQ(w.settings.barY, 300);
    w.Pass({{position, kClickEvent, ""}});
    w.Pass({{position + "-o-0", kClickEvent, ""}});
    CHECK(w.settings.barPosition == BarPosition::Top && w.settings.shiftVanillaUi);
    CHECK(shows(w.Pass(), "shift-vanilla-ui"));
}

TEST(the_panels_place_along_its_edge_fades_while_it_is_the_screens_width)
{
    Window w;
    w.state.page = Page::TopPanel;
    const char* across = "toppanel-top-panel-horizontal-position-label-row";
    CHECK(ClassOn(w.Pass(), across, kOffClass));
    w.settings.barWidth = 50;
    CHECK(!ClassOn(w.Pass(), across, kOffClass));
}

TEST(the_window_groups_and_auto_adjust_are_for_a_panel_at_the_top_and_fade_at_the_bottom)
{
    Window w;
    w.state.page = Page::VanillaUi;
    const char* startsAt = "vanillaui-window-groups-starts-at";
    CHECK(!ClassOn(w.Pass(), startsAt, kOffClass));
    w.settings.barPosition = BarPosition::Bottom;
    CHECK(ClassOn(w.Pass(), startsAt, kOffClass));
    w.readings.windowsBand = 80;
    w.readings.barBand     = 50;
    const Settings before  = w.settings;
    w.Pass({{"vanillaui-base-game-ui-auto-adjust", kClickEvent, ""}});
    CHECK(w.settings == before);
}
