#include "bar_widgets.h"
#include "exp.h"
#include "argb.h"
#include "bar_server_time.h"
#include "ph_timers.h"
#include "labels.h"
#include "popup_layout.h"
#include "status_ids.h"
#include "test.h"
#include "vanadiel.h"
#include "weather.h"
#include "world_info.h"

#include <cmath>

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <span>
#include <string>
#include <utility>

using namespace headsup;

namespace
{
    WidgetContent Content(PanelWidget widget, const BarState& state, const Settings& settings)
    {
        return BarWidgetContent(widget, state, settings);
    }

    // Gil's picture leads the widget, beside both lines.
    bool LeadsWithGil(const WidgetContent& w) { return std::ranges::find(w.icons, Icon::Gil) != w.icons.end(); }

    constexpr uint32_t kBountyHunter = 17199648; // Goblin Bounty Hunter, zone 103: light -3, dark 0, the rest -2

    ActorInfo Goblin()
    {
        ActorInfo info;
        info.kind     = EntityKind::Mob;
        info.alive    = true;
        info.serverId = kBountyHunter;
        info.index    = kBountyHunter & 0xFFF;
        info.mob      = MobById(kBountyHunter);
        info.level    = MakeLabel(info.mob, nullptr, 20);
        info.state.kind       = EntityKind::Mob;
        info.state.alive      = true;
        info.state.nature     = Nature::Aggressive;
        info.state.classified = Category::WillAttack;
        info.state.row        = Category::WillAttack;
        info.state.toughness  = info.level.shade;
        std::snprintf(info.name, sizeof(info.name), "%s", "Goblin Bounty Hunter");
        return info;
    }

    std::vector<Icon> EveryIcon(const ActorInfo& mob)
    {
        const IconSet icons = IconsFor(mob.mob, kAllDetection);
        return std::vector<Icon>(icons.icons, icons.icons + icons.count);
    }

    std::string Joined(const std::vector<Span>& spans)
    {
        std::string text;
        for (const Span& s : spans)
            text += s.text;
        return text;
    }

    const PopupSection* Section(const PopupContent& popup, const std::string& heading)
    {
        for (const PopupSection& s : popup.sections)
            if (s.heading == heading) return &s;
        return nullptr;
    }

    // Each row of a section as one line of text: its cells' text joined.
    std::vector<std::string> Lines(const PopupSection& section)
    {
        std::vector<std::string> lines;
        for (const PopupRow& row : section.rows)
        {
            std::string line;
            for (const PopupCell& cell : row.cells)
                line += Joined(cell.text);
            lines.push_back(line);
        }
        return lines;
    }

    // World Info's Conquest card, and the lines of its picked tab.
    PopupSection ConquestCard(const PopupContent& popup)
    {
        return *std::ranges::find_if(popup.sections, [](const PopupSection& s) { return CardKey(s.heading) == "Conquest"; });
    }
    std::vector<std::string> TabLines(const PopupSection& card)
    {
        return Lines(PopupSection{"", card.tabs.at(card.tab).rows});
    }

    std::vector<std::string> TagsOf(const PopupContent& popup)
    {
        std::vector<std::string> tags;
        for (const PopupRow& row : popup.sections[0].rows)
            if (row.kind == RowKind::Tags)
                for (const PopupCell& cell : row.cells)
                    tags.push_back(Joined(cell.text));
        return tags;
    }

    ActorInfo MobTarget(uint32_t serverId)
    {
        ActorInfo target = Goblin();
        target.mob       = MobById(serverId);
        target.serverId  = serverId;
        return target;
    }
}

TEST(the_target_widget_shows_name_level_and_con_in_their_colors)
{
    // The Aggressive row's outline pick is the Aggression palette's; at 20 a 17-20 mob's harder end is an Even Match.
    Settings settings;
    settings.palette.aggression[static_cast<int>(Nature::Aggressive)] = ColorFromRgb(0x112233);
    settings.palette.toughness[static_cast<int>(LabelShade::EvenMatch)] = ColorFromRgb(0x445566);
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target          = &goblin;
    const WidgetContent w = Content(BarWidget::Target, state, settings);
    CHECK(w.shown && w.hasPopup);
    CHECK(w.icons == std::vector<Icon>{Icon::AggroNQ});
    CHECK(w.title == (std::vector<Span>{{"Goblin Bounty Hunter", Tone::Own, 0xFF112233u}}));
    CHECK(w.subtitle == (std::vector<Span>{{"Lv 17-20 EP-EM", Tone::Own, 0xFF445566u}}));
}

namespace
{
    // You 28 with two others, the highest 30, Signet on, the next kill chain 3's: 138 EXP (test_exp.cpp works it out).
    ExpEstimate ChainedParty()
    {
        ExpInputs in;
        in.level = in.ownLevel = 28;
        in.highestLevel = 30;
        in.members      = 3;
        in.mobLevel     = 34;
        in.signet       = true;
        in.chain        = 2;
        return ExpEstimate{in, ExpFor(in), ExpFor(in)};
    }

    // A level 32 mob alone at 30: 140 EXP, with nothing to cap, chain or add.
    ExpEstimate Solo140()
    {
        ExpInputs in;
        in.level = in.ownLevel = in.highestLevel = 30;
        in.mobLevel = 32;
        return ExpEstimate{in, ExpFor(in), ExpFor(in)};
    }
}

TEST(the_target_widgets_exp_part_shows_a_kills_exp_once_its_figure_is_known)
{
    Settings settings;
    settings.Widget(BarWidget::Target).design = DesignFrom(BarWidget::Target, "name | level exp");
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target    = &goblin;
    state.targetExp = ChainedParty();
    CHECK(Joined(Content(BarWidget::Target, state, settings).subtitle).find("138 EXP") != std::string::npos);
    // No figure, no part: never a "0 EXP" for a mob HeadsUp knows nothing of.
    state.targetExp.reset();
    CHECK(Joined(Content(BarWidget::Target, state, settings).subtitle).find("EXP") == std::string::npos);
    // Off by default.
    state.targetExp = ChainedParty();
    settings.Widget(BarWidget::Target).design = DefaultDesign(BarWidget::Target);
    CHECK(Joined(Content(BarWidget::Target, state, settings).subtitle).find("EXP") == std::string::npos);
}

TEST(a_player_target_shows_no_exp)
{
    Settings settings;
    settings.Widget(BarWidget::Target).design = DesignFrom(BarWidget::Target, "name | level player exp");
    ActorInfo player = Goblin();
    player.kind = player.state.kind = EntityKind::Player;
    player.mob  = nullptr;
    BarState state;
    state.target    = &player;
    state.targetExp = ChainedParty();
    const WidgetContent w = Content(BarWidget::Target, state, settings);
    CHECK((Joined(w.title) + Joined(w.subtitle)).find("EXP") == std::string::npos);
}

TEST(the_target_pop_out_lists_the_exps_steps_that_changed_it)
{
    Settings settings;
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target = &goblin;
    const auto lines = [&] { return Lines(BarPopupContent(BarWidget::Target, state, settings).sections[0]); };
    const size_t plain = lines().size();
    // Base, level scale, party share, the chain's multiplier and the EXP: 200 first, 138 last.
    state.targetExp = ChainedParty();
    std::vector<std::string> said = lines();
    CHECK_EQ(said.size(), plain + 5);
    CHECK(said[plain].ends_with(" 200"));
    CHECK(said.back().ends_with("138 EXP"));
    // Alone with nothing capped, chained or added: base, level scale, party share and the EXP.
    state.targetExp = Solo140();
    said = lines();
    CHECK_EQ(said.size(), plain + 4);
    CHECK(said.back().ends_with("140 EXP"));
    // A level known only as a range: the figure alone.
    ExpEstimate range = Solo140();
    range.low.exp     = 95;
    state.targetExp   = range;
    said = lines();
    CHECK_EQ(said.size(), plain + 1);
    CHECK(said.back().ends_with("95-140 EXP"));
}

TEST(the_target_pop_out_names_a_dedication_and_what_is_left_of_its_cap)
{
    Settings settings;
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target    = &goblin;
    state.targetExp = Solo140();
    const auto lines = [&] { return Lines(BarPopupContent(BarWidget::Target, state, settings).sections[0]); };
    const size_t plain = lines().size();
    // 140 + 70 at 50%, 1,930 of its cap left.
    ExpEstimate dedicated              = Solo140();
    dedicated.in.bonus.dedicationPower = 50;
    dedicated.in.bonus.dedicationLeft  = 1930;
    dedicated.low = dedicated.high = ExpFor(dedicated.in);
    state.targetExp                    = dedicated;
    std::vector<std::string> said      = lines();
    CHECK_EQ(said.size(), plain + 1);
    CHECK(said[said.size() - 2].find("1,930") != std::string::npos);
    CHECK(said.back().ends_with("210 EXP"));
}

TEST(the_targets_exp_is_worked_out_only_while_a_shown_target_widget_shows_it)
{
    Settings settings;
    CHECK(!NeedsOf(settings, {}).targetExp);
    settings.Widget(BarWidget::Target).design = DesignFrom(BarWidget::Target, "name | level exp");
    CHECK(NeedsOf(settings, {}).targetExp);
    settings.Widget(BarWidget::Target).on = false;
    CHECK(!NeedsOf(settings, {}).targetExp);
}

TEST(a_mobs_aggression_is_the_targets_icon_and_detection_and_weaknesses_are_parts_of_its_design)
{
    Settings settings;
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target     = &goblin;
    WidgetOptions& o = settings.Widget(BarWidget::Target);
    const auto icons = [](const std::vector<Span>& line) {
        std::vector<Icon> out;
        for (const Span& s : line)
            if (s.icon) out.push_back(*s.icon);
        return out;
    };
    WidgetContent w = Content(BarWidget::Target, state, settings);
    CHECK(w.icons == std::vector<Icon>{Icon::AggroNQ} && icons(w.title).empty() && icons(w.subtitle).empty()); // as new
    o.design          = DesignFrom(BarWidget::Target, "name detection distance | level weak player");
    o.targetDetection = kAllDetection;
    w                 = Content(BarWidget::Target, state, settings);
    std::vector<Icon> rest = EveryIcon(goblin);
    rest.erase(rest.begin()); // the aggression icon comes first
    CHECK(w.icons == std::vector<Icon>{Icon::AggroNQ} && rest.size() > 1 && icons(w.title) == rest);
    std::vector<Icon> weak;
    const InfoIconSet all = InfoIconsFor(&ResistancesOf(*goblin.mob), BadgeRules{});
    for (int i = 0; i < all.count; ++i)
        if (all.icons[i].badge == BadgeKind::Weak || all.icons[i].badge == BadgeKind::WeakRank)
            weak.push_back(all.icons[i].icon);
    CHECK(!weak.empty() && icons(w.subtitle) == weak);
    o.targetDetection = DetectionBit(DetectionIcon::Link);
    o.design          = DesignFrom(BarWidget::Target, "name detection | level");
    o.iconSide        = IconSide::Hide;
    w                 = Content(BarWidget::Target, state, settings);
    CHECK(w.icons.empty() && icons(w.title) == std::vector<Icon>{Icon::Link} && icons(w.subtitle).empty());
}

TEST(show_mob_level_off_leaves_out_a_mobs_level_and_con)
{
    Settings settings;
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target = &goblin;
    settings.Widget(BarWidget::Target).design = DesignFrom(BarWidget::Target, "aggro name distance | -level player -weak");
    const WidgetContent w = Content(BarWidget::Target, state, settings);
    CHECK(w.shown && w.subtitle.empty() && Joined(w.title) == "Goblin Bounty Hunter");
}

TEST(visibility_hides_the_target_widget_for_each_kind_of_target_left_out)
{
    Settings settings;
    const ActorInfo goblin = Goblin();
    ActorInfo player, npc, pet;
    player.kind = player.state.kind = EntityKind::Player;
    npc.kind = npc.state.kind = EntityKind::Npc;
    pet.kind = pet.state.kind = EntityKind::Npc;
    pet.state.pet             = true;
    const std::pair<TargetShow, const ActorInfo*> kinds[] = {{TargetShow::NpcsObjects, &npc}, {TargetShow::Players, &player},
        {TargetShow::Mobs, &goblin}, {TargetShow::Pets, &pet}, {TargetShow::NoTarget, nullptr}};
    BarState state;
    for (const auto& [left, _] : kinds)
    {
        settings.Widget(BarWidget::Target).targetShows = static_cast<uint8_t>(kAllTargetShows & ~TargetShowBit(left));
        for (const auto& [kind, target] : kinds)
        {
            state.target = target;
            const WidgetContent w = Content(BarWidget::Target, state, settings);
            CHECK_EQ(TakesRoom(w, BarWidget::Target, std::nullopt), kind != left);
            // Hidden, it still shows while its settings are open, or No Target could never be checked again.
            CHECK(TakesRoom(w, BarWidget::Target, BarWidget::Target) && !w.title.empty());
        }
    }
    // The same with parts on that have nothing to say.
    settings.Widget(BarWidget::Target).design      = DesignFrom(BarWidget::Target, "-name distance |");
    settings.Widget(BarWidget::Target).targetShows = static_cast<uint8_t>(kAllTargetShows & ~TargetShowBit(TargetShow::NoTarget));
    state.target                                   = nullptr;
    CHECK(!TakesRoom(Content(BarWidget::Target, state, settings), BarWidget::Target, std::nullopt));
}

TEST(a_player_npc_or_pets_name_takes_its_entity_type_color)
{
    Settings settings;
    settings.palette.type[static_cast<int>(TargetType::Player)] = ColorFromRgb(0x112233);
    settings.palette.type[static_cast<int>(TargetType::Npc)]    = ColorFromRgb(0x445566);
    settings.palette.type[static_cast<int>(TargetType::Pet)]    = ColorFromRgb(0x778899);
    ActorInfo player, npc, pet;
    player.kind = player.state.kind = EntityKind::Player;
    npc.kind = npc.state.kind = EntityKind::Npc;
    pet.kind = pet.state.kind = EntityKind::Npc;
    pet.state.pet             = true;
    BarState state;
    for (const auto& [target, argb] : {std::pair{&player, 0xFF112233u}, {&npc, 0xFF445566u}, {&pet, 0xFF778899u}})
    {
        std::snprintf(target->name, sizeof(target->name), "%s", "Someone");
        state.target = target;
        CHECK(Content(BarWidget::Target, state, settings).title == (std::vector<Span>{{"Someone", Tone::Own, argb}}));
    }
}

TEST(no_target_reads_no_target_and_a_player_gets_only_a_name)
{
    Settings settings;
    BarState state;
    CHECK(Content(BarWidget::Target, state, settings).title == (std::vector<Span>{{"No Target", Tone::Dim}}));
    CHECK(!Content(BarWidget::Target, state, settings).hasPopup);
    CHECK(BarPopupContent(BarWidget::Target, state, settings).title == (std::vector<Span>{{"No Target", Tone::Dim}}));
    ActorInfo player;
    player.kind = EntityKind::Player;
    std::snprintf(player.name, sizeof(player.name), "%s", "Zinnia");
    state.target          = &player;
    const WidgetContent w = Content(BarWidget::Target, state, settings);
    CHECK(Joined(w.title) == "Zinnia" && w.subtitle.empty() && w.icons.empty() && !w.hasPopup);
    ActorInfo stranger = Goblin(); // a mob the Phoenix data does not have
    stranger.mob       = nullptr;
    stranger.level     = MakeLabel(nullptr, nullptr, 20);
    state.target       = &stranger;
    const WidgetContent s = Content(BarWidget::Target, state, settings);
    CHECK(Joined(s.title) == "Goblin Bounty Hunter" && Joined(s.subtitle) == stranger.level.text && !s.hasPopup);
    CHECK(s.icons.empty());
}

TEST(a_dead_mob_with_data_keeps_its_aggro_icon_and_popup_but_has_no_level)
{
    Settings settings;
    ActorInfo dead = Goblin(); // the tracker fills the level only for a living mob
    dead.alive = dead.state.alive = false;
    dead.level                    = Label{};
    dead.state.toughness          = LabelShade::Unknown;
    BarState state;
    state.target          = &dead;
    const WidgetContent w = Content(BarWidget::Target, state, settings);
    CHECK(w.icons == std::vector<Icon>{Icon::AggroNQ});
    const uint32_t nameColor = ToArgb(settings.palette.aggression[static_cast<int>(Nature::Aggressive)]);
    CHECK(w.title == (std::vector<Span>{{"Goblin Bounty Hunter", Tone::Own, nameColor}}));
    CHECK(w.subtitle.empty());
    CHECK(w.hasPopup);
    const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(popup.icon == Icon::AggroNQ);
    CHECK(popup.title == (std::vector<Span>{{"Goblin Bounty Hunter", Tone::Own, nameColor}, {" ID 220", Tone::Dim}}));
    const PopupRow& top = popup.sections[0].rows[0];
    CHECK(top.cells.size() == 1 && Joined(top.cells[0].text) == "WAR"); // WAR/WAR as its job alone
    CHECK(Section(popup, "Spawn") != nullptr);
}

TEST(the_target_popup_has_every_element_and_status_with_its_percent)
{
    Settings settings;
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target             = &goblin;
    const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
    std::vector<std::string> headings;
    for (const PopupSection& s : popup.sections)
        headings.push_back(s.heading);
    CHECK(headings == (std::vector<std::string>{"", "Damage Taken", "Elements", "Statuses", "Immune", "Stats at Level 20",
                                                "TP Moves", "Spawn"}));
    const PopupRow& elements = Section(popup, "Elements")->rows[0];
    CHECK(elements.kind == RowKind::Grid && elements.columns == 4 && elements.cells.size() == 8);
    CHECK(elements.cells[6].icon == Icon::Light);
    // Unchecked, at the top of its range: magic evasion 58 at 20 (rank C+, Phoenix's sql/skill_caps.sql), light -3
    // takes floor(58 * 0.95) = 55 off it, fire -2 floor(58 * 0.96019) = 55; dark is 0.
    CHECK(elements.cells[6].text == (std::vector<Span>{{"+3%", Tone::Weak}}));
    CHECK(elements.cells[7].text == (std::vector<Span>{{"0%", Tone::Neutral}}));
    CHECK(elements.cells[0].text == (std::vector<Span>{{"+3%", Tone::Weak}}));
    // Its combat stats at 20 from data/phoenix_mob_info.tsv, then STR to CHR and its magic evasion.
    // Each stat's name against the right of its column and its value against the left of the next.
    const PopupRow& combat = Section(popup, "Stats at Level 20")->rows[0];
    CHECK(combat.kind == RowKind::Grid && combat.columns == 8 && combat.cells.size() == 12);
    const std::vector<Span> hp{{"HP", Tone::Dim}}, value{{"414", Tone::Normal}};
    CHECK(combat.cells[0].text == hp && combat.cells[0].align == Align::Right);
    CHECK(combat.cells[1].text == value && combat.cells[1].align == Align::Left);
    CHECK(Joined(combat.cells[6].text) == "DEF" && Joined(combat.cells[7].text) == "85");
    const PopupRow& stats = Section(popup, "Stats at Level 20")->rows[1];
    CHECK(stats.kind == RowKind::Grid && stats.cells.size() == 16);
    CHECK(Joined(stats.cells[14].text) == "MEva" && Joined(stats.cells[15].text) == "58");
    const PopupRow& moves = Section(popup, "TP Moves")->rows[0];
    CHECK(moves.kind == RowKind::Grid && moves.columns == 3 && moves.cells.size() == 3);
    CHECK(Joined(moves.cells[0].text) == "Goblin Rush" && Joined(moves.cells[2].text) == "Bomb Toss Suicide");
    const PopupRow& statuses = Section(popup, "Statuses")->rows[0];
    CHECK(statuses.columns == 5 && statuses.cells.size() == 10);
    // Each status in Status Icons' pack by its id, but light and dark sleep, which share one, in MobDB's pictures.
    const StatusMark paralysis{test::StatusIdNamed("Paralysis"), settings.statusIcons, false};
    CHECK(statuses.cells[0].status == paralysis && !statuses.cells[0].icon);
    CHECK(statuses.cells[5].icon == Icon::LightSleep && !statuses.cells[5].status);
    CHECK(statuses.cells[6].icon == Icon::DarkSleep && !statuses.cells[6].status);
    settings.statusIcons = kVanillaStatusIcons;
    CHECK(Section(BarPopupContent(BarWidget::Target, state, settings), "Statuses")->rows[0].cells[0].status ==
          (StatusMark{paralysis.id, kVanillaStatusIcons, false}));
    settings.statusIcons = kHdStatusIcons;
    CHECK(Section(popup, "Immune")->rows[0].cells[0].text == (std::vector<Span>{{"None", Tone::Neutral}}));
    CHECK(Joined(Section(popup, "Spawn")->rows[0].cells[0].text) == "Respawn 5:00");
    // Its level, job and con said in full, in the con's color; its ID after its name (17199648 is 0x1067220).
    const uint32_t shade = ToArgb(settings.palette.toughness[static_cast<int>(goblin.level.shade)]);
    CHECK(popup.sections[0].rows[0].cells[0].text == (std::vector<Span>{{"Level 17-20", Tone::Own, shade}}));
    CHECK(Joined(popup.sections[0].rows[0].cells[1].text) == "WAR");
    CHECK(popup.sections[0].rows[0].cells[2].text == (std::vector<Span>{{"(Easy Prey to Even Match)", Tone::Own, shade}}));
    CHECK(Joined(popup.title) == "Goblin Bounty Hunter ID 220");
    settings.rankDisplay = RankDisplay::Rank;
    CHECK(Section(BarPopupContent(BarWidget::Target, state, settings), "Elements")->rows[0].cells[6].text ==
          (std::vector<Span>{{"-3", Tone::Weak}}));
}

namespace
{
    bool KnowsMetallicBody(uint16_t spell) { return spell == 517; }

    const PopupCell* MoveCell(const PopupContent& popup, const char* name)
    {
        const PopupSection* moves = Section(popup, "TP Moves");
        if (moves == nullptr) return nullptr;
        for (const PopupCell& cell : moves->rows[0].cells)
            if (Joined(cell.text) == name) return &cell;
        return nullptr;
    }
}

TEST(tp_moves_a_blue_mage_can_learn_are_blue_and_learned_ones_marked)
{
    // Qufim Island's Clipper: Metallic Body teaches blue magic 517, Big Scissors nothing.
    Settings settings;
    ActorInfo crab = Goblin();
    crab.mob       = MobById(17293331);
    BarState state;
    state.target = &crab;
    const std::vector<Span> blue{{"Metallic Body", Tone::Own, ToArgb(settings.blueMagicColor)}};
    const std::vector<Span> plain{{"Metallic Body", Tone::Normal}}, scissors{{"Big Scissors", Tone::Normal}};
    const auto shown = [&](const char* name) {
        const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
        const PopupCell* cell    = MoveCell(popup, name);
        return cell != nullptr ? std::optional<PopupCell>(*cell) : std::nullopt;
    };
    CHECK(shown("Metallic Body")->text == blue && !shown("Metallic Body")->star);
    CHECK(shown("Big Scissors")->text == scissors);
    // Learned, it keeps its blue and takes a star, or goes back to plain text.
    state.knowsSpell = KnowsMetallicBody;
    CHECK(shown("Metallic Body")->text == blue && shown("Metallic Body")->star);
    settings.blueMagicLearned = BlueLearned::Plain;
    CHECK(shown("Metallic Body")->text == plain && !shown("Metallic Body")->star);
    // Off, every move is plain.
    settings.blueMagic        = false;
    settings.blueMagicLearned = BlueLearned::Star;
    CHECK(shown("Metallic Body")->text == plain && !shown("Metallic Body")->star);
}

TEST(a_placeholder_names_its_nm_and_counts_down)
{
    // East Ronfaure: two Carrion Worms are Bigmouth Billy's placeholders (data/phoenix_mobs.tsv).
    Settings settings;
    ActorInfo target = Goblin();
    target.mob       = MobById(17191194);
    target.serverId  = 17191194;
    BarState state;
    state.target          = &target;
    state.targetPhSeconds = 299.0;
    const PopupContent popup  = BarPopupContent(BarWidget::Target, state, settings);
    const PopupSection* spawn = Section(popup, "Spawn");
    CHECK(Joined(spawn->rows[1].cells[0].text) == "Placeholder for Bigmouth Billy (15%)"); // his slot's chance
    CHECK(Joined(spawn->rows[2].cells[0].text) == "Back in 4:59");
    target.mob      = MobById(17191196);
    target.serverId = 17191196;
    const PopupContent nmPopup = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Joined(Section(nmPopup, "Spawn")->rows.back().cells[0].text) == "2 placeholders in this zone");
}

TEST(a_placeholders_last_second_reads_as_the_nameplates_timer_does)
{
    Settings settings;
    ActorInfo target = Goblin();
    target.mob       = MobById(17191194); // a Carrion Worm, Bigmouth Billy's placeholder
    target.serverId  = 17191194;
    BarState state;
    state.target          = &target;
    state.targetPhSeconds = 0.4;
    const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Joined(Section(popup, "Spawn")->rows[2].cells[0].text) == "Back in 0:01"); // never 0:00 before it is due
}

TEST(the_tags_say_how_a_mob_aggros_links_and_detects)
{
    // data/phoenix_mobs.tsv: the Goblin Bounty Hunter has flags 33 (aggressive, links) and detects 1 (sight); the
    // Brontotaur, 16797799, flags 97 (aggressive, links, true detection) and detects 1, which true sight replaces.
    Settings settings;
    ActorInfo target = Goblin();
    BarState state;
    state.target              = &target;
    const PopupContent goblin = BarPopupContent(BarWidget::Target, state, settings);
    // Its aggression is the icon before its name, so the tags leave it out; each sense has its own icon.
    CHECK(TagsOf(goblin) == (std::vector<std::string>{"Links", "Sight 15y"}));
    const std::vector<PopupCell>& cells = goblin.sections[0].rows[1].cells;
    CHECK(cells[0].icon == std::optional<Icon>(Icon::Link) && cells[1].icon == std::optional<Icon>(Icon::Sight));
    target                        = MobTarget(16797799);
    const PopupContent brontotaur = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(TagsOf(brontotaur) == (std::vector<std::string>{"Links", "True sight 15y", "Counter"}));
    // Qufim Island's Clipper, a crab: it hears from 8 yalms and a beastmaster can charm it.
    target = MobTarget(17293331);
    CHECK(TagsOf(BarPopupContent(BarWidget::Target, state, settings)) == (std::vector<std::string>{"Sound 8y", "Charmable"}));
}

TEST(a_tags_words_take_the_tag_tone_and_nothing_else_in_the_popup_does)
{
    // The words sit in their frames, drawn in the tag's text color; the rows after keep theirs.
    // data/phoenix_mobs.tsv: the Brontotaur, 16797799, has two tags (Links, True sight) and counters (a third,
    // data/phoenix_mob_info.tsv); Bloodtear Baldurf, 17195318, flags 11 and detects 257, three (Sight, Scent, NM).
    // Neither's aggression is a tag: it is the icon before the name.
    Settings settings;
    for (const auto& [id, tags] : {std::pair{16797799u, size_t{3}}, {17195318u, size_t{3}}})
    {
        ActorInfo target = MobTarget(id);
        BarState state;
        state.target             = &target;
        const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
        size_t tagged = 0, others = 0;
        for (const PopupSection& section : popup.sections)
            for (const PopupRow& row : section.rows)
                for (const PopupCell& cell : row.cells)
                    for (const Span& span : cell.text)
                    {
                        const bool tag = row.kind == RowKind::Tags;
                        CHECK((span.tone == Tone::Tag) == tag);
                        ++(tag ? tagged : others);
                    }
        CHECK(tagged == tags && others > 0);
    }
}

namespace
{
    const char* SpellNumber(uint16_t spell)
    {
        static std::map<uint16_t, std::string> names;
        return names.try_emplace(spell, "S" + std::to_string(spell)).first->second.c_str();
    }
}

TEST(a_lottery_nm_shows_its_jobs_window_chance_and_cooldown_and_its_placeholder_its_chance)
{
    // Attohwa Chasm (data/zones/attohwa_chasm/mobs.yaml): Citipati is THF/BLM, out from 20:00 to 04:00, 15% from his
    // slot with three hours out after his kill, and takes a quarter less magic damage and half breath damage; the
    // Corse is his placeholder.
    Settings settings;
    BarState state;
    const ActorInfo citipati = MobTarget(16806162);
    state.target             = &citipati;
    const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Joined(popup.sections[0].rows[0].cells[1].text) == "THF/BLM");
    CHECK(Lines(*Section(popup, "Spawn")) == (std::vector<std::string>{"Respawn 5:00", "Spawns 20:00 to 04:00",
                                                 "15% pop chance", "3:00:00 cooldown after its kill",
                                                 "1 placeholder in this zone"}));
    const PopupRow& kinds = Section(popup, "Damage Taken")->rows[1];
    CHECK(kinds.cells.size() == 2);
    CHECK(kinds.cells[0].text == (std::vector<Span>{{"Magic", Tone::Dim}, {" ", Tone::Normal}, {"-25%", Tone::Resist}}));
    CHECK(kinds.cells[1].text == (std::vector<Span>{{"Breath", Tone::Dim}, {" ", Tone::Normal}, {"-50%", Tone::Resist}}));
    const ActorInfo corse = MobTarget(16806161);
    state.target          = &corse;
    CHECK(Lines(*Section(BarPopupContent(BarWidget::Target, state, settings), "Spawn"))[1] ==
          "Placeholder for Citipati (15%)");
    // A mob with no other kind of damage taken has only its SDT row.
    const ActorInfo goblin = Goblin();
    state.target           = &goblin;
    CHECK(Section(BarPopupContent(BarWidget::Target, state, settings), "Damage Taken")->rows.size() == 1);
}

TEST(a_casters_spells_are_the_ones_it_casts_at_its_level)
{
    // The Corse's list (data/phoenix_spells.tsv, list 8), at 67, the top of its range: each spell whose levels
    // hold 67, in the list's order.
    Settings settings;
    BarState state;
    const ActorInfo corse = MobTarget(16806161);
    state.target          = &corse;
    state.spellName       = SpellNumber;
    std::vector<std::string> expected;
    for (const int spell : {254, 258, 245, 250, 253, 216, 225, 247, 231, 259, 252, 206, 210, 274, 146, 191, 151, 166, 186})
        expected.push_back("S" + std::to_string(spell));
    const PopupContent popup   = BarPopupContent(BarWidget::Target, state, settings);
    const PopupSection* spells = Section(popup, "Spells");
    CHECK(spells != nullptr);
    if (spells == nullptr) return;
    CHECK(spells->rows[0].kind == RowKind::Grid && spells->rows[0].columns == 3);
    std::vector<std::string> names;
    for (const PopupCell& cell : spells->rows[0].cells)
        names.push_back(Joined(cell.text));
    CHECK(names == expected);
    state.spellName = nullptr; // without the game's names there is nothing to list
    CHECK(Section(BarPopupContent(BarWidget::Target, state, settings), "Spells") == nullptr);
}

TEST(an_element_it_absorbs_and_what_it_does_by_itself)
{
    // data/phoenix_mob_info.tsv: Puk WW (Windurst Waters' Puk, 16986223) absorbs wind; the Stubborn Dredvodd,
    // 16781327, regenerates; a Water Elemental of zone 37, 16928885, poisons with its hits.
    Settings settings;
    BarState state;
    const ActorInfo puk = MobTarget(16986223);
    state.target        = &puk;
    const PopupContent pukPopup = BarPopupContent(BarWidget::Target, state, settings);
    const PopupRow& elements    = Section(pukPopup, "Elements")->rows[0];
    CHECK(elements.cells[static_cast<int>(Element::Wind)].text == (std::vector<Span>{{"Absorbs", Tone::Immune}}));
    const ActorInfo dredvodd = MobTarget(16781327);
    state.target             = &dredvodd;
    CHECK(Lines(BarPopupContent(BarWidget::Target, state, settings).sections[0]).back() == "Regen");
    const ActorInfo elemental = MobTarget(16928885);
    state.target              = &elemental;
    CHECK(Lines(BarPopupContent(BarWidget::Target, state, settings).sections[0]).back() == "Additional Effect: Poison");
}

TEST(a_resisted_damage_type_shows_its_percent_in_the_resist_tone)
{
    // Protozoan, 16781317: slashing and piercing sdt -5000, impact and hand-to-hand -7500 (data/phoenix_mobs.tsv).
    Settings settings;
    const ActorInfo target = MobTarget(16781317);
    BarState state;
    state.target             = &target;
    const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
    const PopupRow& damage   = Section(popup, "Damage Taken")->rows[0];
    CHECK(damage.cells[0].icon == Icon::Slashing);
    CHECK(damage.cells[0].text == (std::vector<Span>{{"-50%", Tone::Resist}}));
    CHECK(damage.cells[3].text == (std::vector<Span>{{"-75%", Tone::Resist}}));
}

TEST(the_spawn_section_says_when_there_is_no_timer_no_placeholder_or_one_is_due)
{
    Settings settings;
    BarState state;
    const ActorInfo goblin = Goblin(); // respawn 300, no placeholder of an NM, no placeholders of its own
    state.target           = &goblin;
    const PopupContent goblinPopup = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Lines(*Section(goblinPopup, "Spawn")) == (std::vector<std::string>{"Respawn 5:00", "Track Respawn"}));
    const ActorInfo snipper = MobTarget(16781313); // respawn 0
    state.target            = &snipper;
    const PopupContent snipperPopup = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Lines(*Section(snipperPopup, "Spawn")).front() == "No Respawn Timer");
    const ActorInfo worm  = MobTarget(17191194); // Bigmouth Billy's placeholder
    state.target          = &worm;
    state.targetPhSeconds = 0.0;
    const PopupContent wormPopup = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Section(wormPopup, "Spawn")->rows[2].cells[0].text == (std::vector<Span>{{"Due Now", Tone::Weak}}));
}

TEST(a_regular_mobs_spawn_card_tracks_every_spawn_of_its_kind_by_a_press_and_shows_its_timer)
{
    // Stroper Chyme in Ordelle's Caves, 17567860 and 17567946, respawn 720 (data/phoenix_mobs.tsv).
    constexpr uint32_t kStroper = 17567860, kOtherStroper = 17567946;
    Settings settings;
    BarState state;
    ActorInfo target = MobTarget(kStroper);
    state.target     = &target;
    const auto trackCell = [&] {
        const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
        return Section(popup, "Spawn")->rows.back().cells[0];
    };
    PopupCell cell = trackCell();
    CHECK(Joined(cell.text) == "Track Respawn" && cell.icon == Icon::StarEmpty && !cell.press.empty());
    CHECK(ApplyPopupPress(settings, cell.press, Nation::None));
    CHECK((settings.respawnTracked == std::vector<uint32_t>{kStroper}));
    target = MobTarget(kOtherStroper); // the same kind reads as tracked, and a press untracks the whole kind
    cell   = trackCell();
    CHECK(cell.icon == Icon::Star);
    settings.respawnTracked.push_back(kOtherStroper);
    CHECK(ApplyPopupPress(settings, cell.press, Nation::None));
    CHECK(settings.respawnTracked.empty());
    CHECK(ApplyPopupPress(settings, cell.press, Nation::None));
    CHECK((settings.respawnTracked == std::vector<uint32_t>{kOtherStroper}));
    state.targetPhSeconds = 299.0;
    CHECK((Lines(*Section(BarPopupContent(BarWidget::Target, state, settings), "Spawn")) ==
           std::vector<std::string>{"Respawn 12:00", "Back in 4:59", "Track Respawn"}));
    // A placeholder, an NM, a mob on no timer, an unknown id and a word have no row, and their presses do nothing.
    const std::string trackPress = cell.press.substr(0, cell.press.size() - std::to_string(kOtherStroper).size());
    for (const uint32_t id : {17191194u, 16797969u, 16781313u})
    {
        target                   = MobTarget(id);
        const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
        for (const PopupRow& row : Section(popup, "Spawn")->rows)
            CHECK(row.cells[0].press.empty());
        CHECK(!ApplyPopupPress(settings, trackPress + std::to_string(id), Nation::None));
    }
    CHECK(!ApplyPopupPress(settings, trackPress + "1", Nation::None) && !ApplyPopupPress(settings, trackPress + "x", Nation::None));
    CHECK((settings.respawnTracked == std::vector<uint32_t>{kOtherStroper}));
}

TEST(an_immunity_shows_a_cross_in_its_status_and_an_icon_under_immune)
{
    Settings settings;
    const MobRecord* mob = nullptr;
    for (uint32_t id = 0x1000000; id < 0x1200000 && mob == nullptr; ++id)
    {
        const MobRecord* m = MobById(id);
        if (m != nullptr && (ResistancesOf(*m).immunity & kImmuneParalyze) != 0) mob = m;
    }
    CHECK(mob != nullptr);
    ActorInfo target = Goblin();
    target.mob       = mob;
    target.serverId  = mob->id;
    BarState state;
    state.target             = &target;
    const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Section(popup, "Statuses")->rows[0].cells[0].text == (std::vector<Span>{{"\xC3\x97", Tone::Immune}}));
    const PopupRow& immune = Section(popup, "Immune")->rows[0];
    const uint16_t paralysis = test::StatusIdNamed("Paralysis");
    CHECK(std::ranges::any_of(immune.cells, [&](const PopupCell& cell) { return cell.status && cell.status->id == paralysis; }));
    // Each a status in Status Icons' pack, or light or dark sleep alone in MobDB's picture, with the × over it.
    for (const PopupCell& cell : immune.cells)
    {
        CHECK(cell.immune && cell.text.empty());
        CHECK(cell.status ? !cell.icon && cell.status->pack == settings.statusIcons && !cell.status->back
                          : cell.icon == Icon::LightSleep || cell.icon == Icon::DarkSleep);
    }
}

TEST(the_forecast_shows_vanadiels_date_day_time_and_moon_as_its_design_sets)
{
    Settings settings;
    BarState state;
    state.unixMs = 1791417600000LL; // Darksday 1514/03/20 09:00, 64% waxing; no zone, so no weather
    WidgetOptions& o = settings.Widget(BarWidget::Weather);
    const auto shown = [&] { return Content(BarWidget::Weather, state, settings); };
    const WidgetContent w = shown(); // icon weather | day time: no weather, so its line gives way to the next
    CHECK(w.shown && w.hasPopup && w.icons.empty() && w.subtitle.empty());
    CHECK(w.title.size() == 2 && w.title[0] == (Span{"Darksday", Tone::Own, ElementColor(Element::Dark)}));
    CHECK(w.title[1].text == "  09:00" && w.title[1].tone == Tone::Normal && !w.title[1].room.empty());
    o.design = DesignFrom(BarWidget::Weather, "day time | date moon");
    CHECK(shown().subtitle == (std::vector<Span>{{"1514/03/20", Tone::Dim}, {"  Waxing Gibbous 64%", Tone::Dim}}));
    o.design = DesignFrom(BarWidget::Weather, "season | time");
    CHECK(shown().title == (std::vector<Span>{{"Spring", Tone::Normal}}));
    o.design = DesignFrom(BarWidget::Weather, "moon | time");
    CHECK(shown().title == (std::vector<Span>{{"Waxing Gibbous 64%", Tone::Normal}}));
    CHECK(Joined(shown().subtitle) == "09:00" && shown().subtitle.front().tone == Tone::Dim);
    // Its pop-out's Today card has the date in its heading, the rest in its rows with what comes next beside each.
    const PopupContent popup  = BarPopupContent(BarWidget::Weather, state, settings);
    const PopupSection* today = Section(popup, "Today (1514/03/20)");
    CHECK(today != nullptr);
    std::string all;
    for (const PopupRow& row : today->rows)
        for (const PopupCell& cell : row.cells)
            all += Joined(cell.text) + "|";
    CHECK(all == "Darksday 09:00 (Next Day in 36:00)|Waxing Gibbous, 64% (Next Phase in 10:12:00)|Spring (Summer in 67:48:00)|");
    CHECK(today->rows[0].cells[0].text.back().tone == Tone::Dim && today->rows[1].cells[0].text.back().tone == Tone::Dim &&
          today->rows[2].cells[0].text.back().tone == Tone::Dim);
}

TEST(the_zone_widget_names_the_zone_and_its_region)
{
    Settings settings;
    BarState state;
    state.zone = 103;
    WidgetContent w = Content(BarWidget::Zone, state, settings);
    CHECK(Joined(w.title) == "Valkurm Dunes" && Joined(w.subtitle) == "Zulkheim" && w.hasPopup);
    state.zone = 999;
    w          = Content(BarWidget::Zone, state, settings);
    CHECK(Joined(w.title) == "Zone 999" && w.subtitle.empty());
    state.zone = 0;
    w          = Content(BarWidget::Zone, state, settings);
    CHECK(Joined(w.title) == "-" && !w.hasPopup);
}

TEST(the_zone_widget_shows_the_games_map_square_only_where_the_zone_has_a_map)
{
    Settings settings;
    BarState state;
    state.zone      = 246;
    state.mapSquare = "(H-8)";
    settings.Widget(BarWidget::Zone).design = DesignFrom(BarWidget::Zone, "name coordinates | region");
    WidgetContent w = Content(BarWidget::Zone, state, settings);
    // One space after the name, and no room kept for a wider square, which would pad it on the left.
    CHECK(w.title.back().text == " (H-8)" && w.title.back().tone == Tone::Dim && w.title.back().room.empty());
    const std::string name = Joined(w.title).substr(0, Joined(w.title).size() - w.title.back().text.size());
    settings.Widget(BarWidget::Zone).design = DesignFrom(BarWidget::Zone, "coordinates name | region");
    CHECK(Joined(Content(BarWidget::Zone, state, settings).title).starts_with("(H-8)  "));
    settings.Widget(BarWidget::Zone).design = DesignFrom(BarWidget::Zone, "name coordinates | region");
    // The game's "(?-?)" where the zone has no map, and nothing while zoning: the name alone.
    for (const char* none : {"", "(?-?)"})
    {
        state.mapSquare = none;
        CHECK_EQ(Joined(Content(BarWidget::Zone, state, settings).title), name);
    }
    state.mapSquare = "(H-8)";
    settings.Widget(BarWidget::Zone).design = DesignFrom(BarWidget::Zone, "name -coordinates | region");
    CHECK_EQ(Joined(Content(BarWidget::Zone, state, settings).title), name);
}

TEST(the_map_square_is_read_only_while_a_shown_widget_shows_it)
{
    Settings settings;
    settings.Widget(BarWidget::Zone).design = DesignFrom(BarWidget::Zone, "name -coordinates | region");
    CHECK(!NeedsOf(settings, {}).mapSquare);
    settings.Widget(BarWidget::Zone).design = DesignFrom(BarWidget::Zone, "name coordinates | region");
    CHECK(NeedsOf(settings, {}).mapSquare);
    settings.Widget(BarWidget::Zone).on = false;
    CHECK(!NeedsOf(settings, {}).mapSquare);
    settings.Widget(BarWidget::Zone).design = DesignFrom(BarWidget::Zone, "name -coordinates | region");
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name zone.coordinates |");
    CHECK(NeedsOf(settings, {}).mapSquare);
    settings.Widget(made).on = false;
    CHECK(!NeedsOf(settings, {}).mapSquare);
}

TEST(gil_bags_and_earth_time)
{
    Settings settings;
    BarState state;
    CHECK(Joined(Content(BarWidget::Currency, state, settings).title) == "-");
    state.gil             = 1234567;
    const WidgetContent g = Content(BarWidget::Currency, state, settings);
    CHECK(LeadsWithGil(g) && Joined(g.title) == "1,234,567" && g.hasPopup);
    state.bags[0]         = BagCount{45, 80};
    state.bags[5]         = BagCount{30, 30}; // a full satchel
    const WidgetContent b = Content(BarWidget::Bags, state, settings);
    CHECK(Joined(b.title) == "45 / 80" && Joined(b.subtitle) == "Inventory" && b.hasPopup);
    CHECK(b.icons.size() == 1 && b.icons[0] == Icon::Bag); // its bag leads both lines
    const PopupContent bagsPopup = BarPopupContent(BarWidget::Bags, state, settings);
    CHECK(Joined(bagsPopup.title) == "Inventory");
    const PopupRow& rows         = bagsPopup.sections[0].rows[0];
    CHECK(rows.kind == RowKind::Grid && rows.columns == 2 && rows.cells.size() == 6 && rows.roomy); // Storage too, with no room
    CHECK(Joined(rows.cells[2].text) == "Storage");
    CHECK(Joined(rows.cells[4].text) == "Satchel");
    CHECK(rows.cells[5].text == (std::vector<Span>{{"30 / 30", Tone::Resist}}));
    state.earthHour   = 21;
    state.earthMinute = 7;
    state.earthYear   = 2026;
    state.earthMonth  = 10;
    state.earthDay    = 8;
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).title) == "21:07");
    CHECK(Joined(BarPopupContent(BarWidget::EarthTime, state, settings).title) == "October 8th, 2026 - 21:07");
}

// As Ashita reports the inventory: gil is item 0xFFFF in its first slot, and a bag the character cannot use has no
// room.
TEST(gil_is_only_the_gil_item_and_a_bag_without_room_is_none)
{
    CHECK(GilOf(0xFFFF, 1234567) == 1234567u);
    CHECK(GilOf(0xFFFF, 0) == 0u);
    CHECK(!GilOf(4096, 12).has_value()); // a stack of fire crystals
    CHECK(!GilOf(0, 0).has_value());     // nothing there yet
    const std::optional<BagCount> satchel = BagOf(30, 80);
    CHECK(satchel.has_value() && satchel->used == 30 && satchel->max == 80);
    CHECK(BagOf(0, 30).has_value()); // empty, with room
    CHECK(!BagOf(0, 0).has_value()); // locked
}

// While you change zones the game empties your job, gil and status icons and refills the bags one item at a time.
TEST(while_your_data_loads_the_panel_keeps_what_it_last_read_and_the_status_timers_run_on)
{
    Settings settings;
    JobSample war;
    war.mainJob = 1, war.mainLevel = 30, war.subJob = 13, war.subLevel = 15;
    BarState loaded;
    loaded.unixMs     = 1'800'000'000'000;
    loaded.zone       = 103;
    loaded.weather    = Weather::Rain;
    loaded.gil        = 1234567;
    loaded.bags[0]    = BagCount{45, 80};
    loaded.job        = JobReport{war, std::nullopt};
    loaded.statuses   = {{33, 120.0}, {40, std::nullopt}}; // Haste with two minutes left, and Protect untimed
    loaded.homePoint  = 230;
    CharacterReadings held;
    BarState first = loaded;
    HoldWhileLoading(first, held, true, true);
    CHECK(Joined(Content(BarWidget::Currency, first, settings).title) == "1,234,567");

    BarState zoning;
    zoning.unixMs  = loaded.unixMs + 5'000;
    zoning.bags[0] = BagCount{3, 80}; // the first items back
    HoldWhileLoading(zoning, held, false, false);
    CHECK(Joined(Content(BarWidget::Currency, zoning, settings).title) == "1,234,567");
    CHECK(Joined(Content(BarWidget::Bags, zoning, settings).title) == "45 / 80");
    CHECK(Joined(Content(BarWidget::Job, zoning, settings).title) == "WAR 30 / NIN 15");
    CHECK(zoning.zone == 103 && zoning.weather == Weather::Rain && zoning.homePoint == 230);
    CHECK(zoning.statuses == (std::vector<ActiveStatus>{{33, 115.0}, {40, std::nullopt}}));
    CHECK(zoning.unixMs == loaded.unixMs + 5'000); // the clock is not held

    BarState arrived;
    arrived.unixMs  = zoning.unixMs + 1'000;
    arrived.zone    = 104;
    arrived.gil     = 1234000;
    arrived.bags[0] = BagCount{44, 80};
    HoldWhileLoading(arrived, held, true, true);
    CHECK(Joined(Content(BarWidget::Bags, arrived, settings).title) == "44 / 80");
    BarState again;
    HoldWhileLoading(again, held, false, false);
    CHECK(again.zone == 104 && again.gil == 1234000u && !again.job.has_value()); // held from the newest loaded frame
}

namespace
{
    constexpr uint16_t kWestRonfaure = 100, kEastRonfaure = 101, kLuShangs = 17386;
    constexpr int kSkill30 = 30, kSkill31 = 31;
    constexpr uint8_t kFullMoon = 4;
    // You fishing in West Ronfaure at 30.0 with Lu Shang's, as the evidence's runs began.
    BarState Fishing30()
    {
        BarState state;
        state.unixMs        = 1'800'000'000'000;
        state.angler        = Angler{kWestRonfaure, 0, 0, 0, kLuShangs, 0, kSkill30, kFullMoon};
        state.legendaryRods = {kLuShangs};
        return state;
    }
}

// The game reads your fishing skill 0 from the first zoning frame until the server sends your skills, and your rod,
// bait and legendary rods 0 for the first second of loading (2026-12-28, zonelog.txt).
TEST(a_loading_zone_keeps_the_fishing_lists_it_had)
{
    Settings settings;
    settings.Widget(BarWidget::Fishing).on = true;
    BarState loaded = Fishing30();
    loaded.fishingCapped = true;
    CharacterReadings held;
    HoldWhileLoading(loaded, held, true, true);
    loaded.fishingCapped = false;
    const std::string best = Joined(Content(BarWidget::Fishing, loaded, settings).title);
    CHECK(best.ends_with(" 20%")); // Zafmlug Bass, where skill 0's best is Moat Carp at 42%
    BarState zoning;
    zoning.unixMs = loaded.unixMs + 5'000;
    zoning.angler = Angler{kEastRonfaure, 0, 0, 0, 0, 0, 0, kFullMoon};
    HoldWhileLoading(zoning, held, false, false);
    CHECK(zoning.angler && zoning.angler->zone == kWestRonfaure && zoning.angler->skill == kSkill30 && zoning.angler->rod == kLuShangs);
    CHECK(zoning.legendaryRods == std::vector<uint16_t>{kLuShangs} && zoning.fishingCapped);
    zoning.fishingCapped = false;
    CHECK_EQ(Joined(Content(BarWidget::Fishing, zoning, settings).title), best);
}

// The zone-out reads no rod, bait or legendary rod about 3 s before loading starts, while you still count as loaded.
TEST(a_loading_zone_keeps_the_rod_and_bait_from_before_the_zone_out)
{
    Settings settings;
    settings.Widget(BarWidget::Fishing).on = true;
    constexpr uint16_t kLittleWorm = 17396;
    BarState fishing = Fishing30();
    fishing.angler->bait = kLittleWorm;
    CharacterReadings held;
    HoldWhileLoading(fishing, held, true, true);
    const std::string best = Joined(Content(BarWidget::Fishing, fishing, settings).title);
    BarState zoneOut = Fishing30();
    zoneOut.unixMs += 1'300;
    zoneOut.angler->rod = zoneOut.angler->bait = 0;
    zoneOut.legendaryRods.clear();
    HoldWhileLoading(zoneOut, held, true, true);
    BarState zoning;
    zoning.unixMs = zoneOut.unixMs + 3'200;
    zoning.angler = Angler{kWestRonfaure, 0, 0, 0, 0, 0, 0, kFullMoon};
    HoldWhileLoading(zoning, held, false, false);
    CHECK(zoning.angler && zoning.angler->rod == kLuShangs && zoning.angler->bait == kLittleWorm);
    CHECK(zoning.legendaryRods == std::vector<uint16_t>{kLuShangs});
    CHECK_EQ(Joined(Content(BarWidget::Fishing, zoning, settings).title), best);
}

TEST(the_fishing_skill_is_kept_until_the_server_sends_skills_again)
{
    BarState loaded = Fishing30();
    loaded.fishingCapped = true;
    CharacterReadings held;
    HoldWhileLoading(loaded, held, true, true);
    // Loaded in East Ronfaure, the bags back and the skills not yet.
    for (int frame = 0; frame < 2; ++frame)
    {
        BarState arrived = Fishing30();
        arrived.angler->zone = kEastRonfaure;
        arrived.angler->skill = 0;
        HoldWhileLoading(arrived, held, true, false);
        CHECK(arrived.angler->zone == kEastRonfaure && arrived.angler->skill == kSkill30 && arrived.fishingCapped);
    }
    BarState sent = Fishing30();
    sent.angler->skill = kSkill31;
    HoldWhileLoading(sent, held, true, true);
    CHECK(sent.angler->skill == kSkill31 && !sent.fishingCapped);
}

// Measured on the test server: for about 3 s before a zone change the game still reads loaded and your main job, but
// that job's own level as 0 (RDM 75 / NIN 10 read own 0, synced 75, EXP 43,999 of 44,000).
TEST(a_job_level_read_as_none_keeps_the_held_job)
{
    Settings settings;
    const auto title = [&](const BarState& state) { return Joined(Content(BarWidget::Job, state, settings).title); };
    const auto frame = [](const JobSample& sample) {
        BarState state;
        state.job = JobReport{sample, std::nullopt};
        return state;
    };
    JobSample rdm;
    rdm.mainJob = 5, rdm.mainLevel = 75, rdm.subJob = 13, rdm.subLevel = 10;
    rdm.syncedMainLevel = 75, rdm.syncedSubLevel = 10, rdm.exp = 43999, rdm.expNeeded = 44000;
    JobSample zoneOut = rdm;
    zoneOut.mainLevel = 0, zoneOut.subLevel = 0;

    CharacterReadings held;
    BarState first = frame(rdm);
    HoldWhileLoading(first, held, true, true);
    BarState leaving = frame(zoneOut);
    HoldWhileLoading(leaving, held, true, true);
    CHECK(title(leaving) == "RDM 75 / NIN 10");
    CHECK(leaving.job == first.job);
    BarState zoning;
    HoldWhileLoading(zoning, held, false, true);
    CHECK(zoning.job == first.job);

    JobSample unsynced = rdm;
    unsynced.syncedMainLevel = 0;
    BarState noSync = frame(unsynced);
    HoldWhileLoading(noSync, held, true, true);
    CHECK(noSync.job == first.job);

    JobSample next = rdm;
    next.exp = 100;
    BarState arrived = frame(next);
    HoldWhileLoading(arrived, held, true, true);
    CHECK(arrived.job->sample.exp == 100u); // a job with its levels is taken as read
    BarState after;
    HoldWhileLoading(after, held, false, true);
    CHECK(after.job->sample.exp == 100u);

    JobSample thief;
    thief.mainJob = 6;
    BarState changed = frame(thief);
    HoldWhileLoading(changed, held, true, true);
    CHECK(title(changed) == "THF 0"); // another job is never covered by the old one

    CharacterReadings none;
    BarState alone = frame(zoneOut);
    HoldWhileLoading(alone, none, true, true);
    CHECK(alone.job->sample.mainLevel == 0);
}

TEST(each_widget_follows_its_switch_and_a_switched_off_one_builds_nothing)
{
    Settings settings;
    BarState state;
    state.zone = 103;
    CHECK(Content(BarWidget::Currency, state, settings).shown);
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    for (int i = 0; i < kBarWidgetCount; ++i)
    {
        const WidgetContent w = Content(static_cast<BarWidget>(i), state, settings);
        CHECK(!w.shown && w.title.empty() && w.subtitle.empty() && w.icons.empty() && !w.hasPopup);
    }
}

namespace
{
    constexpr uint16_t kDunes = 103; // Valkurm Dunes
    constexpr int64_t kMorning = 1791417600000LL; // Darksday 1514/03/20 09:00

    // Vana'diel's clock at a Unix time, 25 times as fast as Earth's from the epoch: "06:42".
    std::string VanaClock(int64_t unixMs)
    {
        const int64_t minutes = (unixMs - kVanaEpochUnixMs) * 25 / 60000;
        char text[8];
        std::snprintf(text, sizeof(text), "%02d:%02d", static_cast<int>(minutes / 60 % 24), static_cast<int>(minutes % 60));
        return text;
    }

    // "Rain 06:42".
    std::string Starting(const TimedWeather& w) { return std::string(WeatherName(w.weather)) + " " + VanaClock(w.startMs); }

    // The Dunes' weather on the day of a Unix time, by Vana'diel's midnights.
    std::vector<TimedWeather> DunesOn(int64_t unixMs, uint32_t daysAhead = 0)
    {
        const uint32_t day = VanaAt(unixMs).day + daysAhead;
        return WeatherBetween(*ZoneById(kDunes), DayStartMs(day), DayStartMs(day + 1));
    }

    // The Dunes' weather from a Unix time to the end of the next day.
    std::vector<TimedWeather> DunesAhead(int64_t unixMs)
    {
        return WeatherBetween(*ZoneById(kDunes), unixMs, DayStartMs(VanaAt(unixMs).day + 2));
    }
}

TEST(before_a_weather_is_known_the_widget_shows_the_zones_weather_now_and_when_it_ends)
{
    Settings settings;
    BarState state;
    state.zone   = kDunes;
    state.unixMs = kMorning;
    const std::vector<TimedWeather> ahead = DunesAhead(kMorning);
    CHECK(ahead.size() > 1);
    const WidgetContent w = Content(BarWidget::Weather, state, settings);
    CHECK(w.shown && w.hasPopup && w.icons == WeatherIcons(ahead[0].weather, CustomIcons::Always));
    // By Vana'diel's clock, which the weather's own runs some minutes behind by now.
    CHECK_EQ(Joined(w.title), std::string(WeatherName(ahead[0].weather)) + " until " + VanaClock(ahead[1].startMs));
}

TEST(use_custom_icons_picks_headsups_pictures_or_the_games_element_icons)
{
    // Always: HeadsUp's own, one for a double weather too.
    CHECK(WeatherIcons(Weather::DustStorm, CustomIcons::Always) == (std::vector<Icon>{Icon::WeatherDustStorm}));
    CHECK(WeatherIcons(Weather::SandStorm, CustomIcons::Always) == (std::vector<Icon>{Icon::WeatherDustStorm}));
    CHECK(WeatherIcons(Weather::None, CustomIcons::Always) == (std::vector<Icon>{Icon::WeatherFair}));
    CHECK(WeatherIcons(Weather::Darkness, CustomIcons::Always) == (std::vector<Icon>{Icon::WeatherGloom}));
    // Never: the game's element, twice for a double weather, and nothing for a weather of no element.
    CHECK(WeatherIcons(Weather::DustStorm, CustomIcons::Never) == (std::vector<Icon>{Icon::Earth}));
    CHECK(WeatherIcons(Weather::SandStorm, CustomIcons::Never) == (std::vector<Icon>{Icon::Earth, Icon::Earth}));
    CHECK(WeatherIcons(Weather::Sunshine, CustomIcons::Never).empty());
    // When No Vanilla Icon: the element where there is one.
    CHECK(WeatherIcons(Weather::Rain, CustomIcons::NoVanilla) == (std::vector<Icon>{Icon::Water}));
    CHECK(WeatherIcons(Weather::Clouds, CustomIcons::NoVanilla) == (std::vector<Icon>{Icon::WeatherCloudy}));
    // Each weather has its own picture by the card's names.
    for (int w = 0; w < kWeatherCount; ++w)
        CHECK_EQ(WeatherIcons(static_cast<Weather>(w), CustomIcons::Always).size(), static_cast<size_t>(1));
    // The widget and its pop-out follow the setting.
    Settings settings;
    BarState state;
    state.zone    = 103;
    state.unixMs  = kVanaEpochUnixMs;
    state.weather = Weather::SandStorm;
    settings.Widget(BarWidget::Weather).weatherIcons = CustomIcons::Never;
    CHECK(Content(BarWidget::Weather, state, settings).icons == (std::vector<Icon>{Icon::Earth, Icon::Earth}));
    CHECK(BarPopupContent(BarWidget::Weather, state, settings).icon == std::optional<Icon>(Icon::Earth));
}

TEST(the_forecast_pop_out_has_the_weather_for_a_title_today_beside_the_next_four_days)
{
    Settings settings;
    BarState state;
    state.zone   = kDunes;
    state.unixMs = kMorning;
    const std::vector<TimedWeather> ahead = DunesAhead(kMorning);
    const PopupContent popup = BarPopupContent(BarWidget::Weather, state, settings);
    CHECK_EQ(Joined(popup.title), std::string(WeatherName(ahead[0].weather)) + " until " + VanaClock(ahead[1].startMs));
    CHECK(popup.icon == std::optional<Icon>(WeatherIcons(ahead[0].weather, CustomIcons::Always).front()));
    // Today first, the forecast, then the elements.
    const PopupSection* today    = &popup.sections[0];
    const PopupSection* forecast = Section(popup, "Weather Forecast (Valkurm Dunes)");
    CHECK(today->heading.starts_with("Today (") && forecast == &popup.sections[1]);
    // Today's weathers in order between the day and time and the moon, each with when it starts, the one carried over
    // from yesterday at midnight, three to a line with a slash between them.
    const std::vector<TimedWeather> day = DunesOn(kMorning);
    CHECK(day.size() > 3 && VanaClock(day[0].startMs) == "00:00");
    const size_t lines = (day.size() + 2) / 3;
    CHECK_EQ(today->rows.size(), lines + 3);
    for (size_t i = 0; i < day.size(); ++i)
    {
        const std::vector<PopupCell>& line = today->rows[1 + i / 3].cells;
        CHECK_EQ(line.size(), 2 * std::min<size_t>(3, day.size() - i / 3 * 3) - 1);
        CHECK_EQ(Joined(line[2 * (i % 3)].text), Starting(day[i]));
        CHECK(line[2 * (i % 3)].icon == std::optional<Icon>(WeatherIcons(day[i].weather, CustomIcons::Always).front()));
        if (i % 3 > 0) CHECK_EQ(Joined(line[2 * (i % 3) - 1].text), std::string("/"));
    }
    CHECK(Joined(today->rows[1 + lines].cells[0].text).starts_with(Joined(ListOf(Text(MoonPhaseName(VanaAt(state.unixMs).moonPercent,
        VanaAt(state.unixMs).moonDirection))))));
    // Each day from tomorrow, named on its first line, its weathers in order with when each starts, three to a line, and
    // no notes.
    CHECK(forecast->rows[0].kind == RowKind::Grid && forecast->rows[0].columns == 4);
    const std::vector<PopupCell>& cells = forecast->rows[0].cells;
    size_t at = 0;
    for (uint32_t d = 1; d < 5; ++d)
    {
        const std::vector<TimedWeather> later = DunesOn(kMorning, d);
        for (size_t first = 0; first == 0 || first < later.size(); first += 3, at += 4)
        {
            // The day against its column's right, the weathers against their columns' left.
            CHECK(cells[at].align == Align::Right && cells[at].text.empty() == (first > 0));
            for (size_t c = 0; c < 3; ++c)
            {
                CHECK(cells[at + 1 + c].align == Align::Left);
                CHECK_EQ(Joined(cells[at + 1 + c].text), first + c < later.size() ? Starting(later[first + c]) : std::string());
            }
        }
    }
    CHECK_EQ(cells.size(), at);
    CHECK(Joined(cells[0].text) == "Firesday (Tomorrow)");
}

TEST(each_headed_card_of_a_pop_out_collapses_by_its_press_and_stays_collapsed_across_days)
{
    Settings settings;
    BarState state;
    state.zone   = 103;
    state.unixMs = kVanaEpochUnixMs;
    PopupContent popup = PanelPopupContent(BarWidget::Weather, state, settings);
    const PopupSection& today = popup.sections[0];
    CHECK(!today.collapsePress.empty() && !today.collapsed);
    for (const PopupSection& section : popup.sections)
        CHECK(section.heading.empty() || !section.collapsePress.empty());
    const std::string press = today.collapsePress;
    CHECK(ApplyPopupPress(settings, press, Nation::None));
    popup = PanelPopupContent(BarWidget::Weather, state, settings);
    CHECK(popup.sections[0].collapsed && !popup.sections[1].collapsed);
    // The next day's Today card, under another date, is the same card.
    state.unixMs += kMsPerDay;
    popup = PanelPopupContent(BarWidget::Weather, state, settings);
    CHECK(popup.sections[0].collapsed && popup.sections[0].collapsePress == press);
    // Pressed again, it opens.
    CHECK(ApplyPopupPress(settings, press, Nation::None));
    CHECK(!PanelPopupContent(BarWidget::Weather, state, settings).sections[0].collapsed);
}

TEST(a_pop_out_moved_from_its_place_offers_its_reset_which_puts_it_back)
{
    Settings settings;
    BarState state;
    CHECK(PanelPopupContent(BarWidget::Bags, state, settings).resetPress.empty());
    settings.Widget(BarWidget::Bags).popupSpot = PopupSpot{10, 20, false, false};
    const std::string press = PanelPopupContent(BarWidget::Bags, state, settings).resetPress;
    CHECK(!press.empty());
    CHECK(ApplyPopupPress(settings, press, Nation::None));
    CHECK(!settings.Widget(BarWidget::Bags).popupSpot);
    CHECK(PanelPopupContent(BarWidget::Bags, state, settings).resetPress.empty());
}

TEST(the_forecast_names_the_weekdays_past_the_weeks_end)
{
    Settings settings;
    BarState state;
    state.zone   = 103;
    state.unixMs = 1009831536000LL; // epoch day 6, a Lightsday: the epoch and six days of 3456 Earth seconds
    const PopupContent popup = BarPopupContent(BarWidget::Weather, state, settings);
    std::vector<std::string> days;
    const std::vector<PopupCell>& cells = Section(popup, "Weather Forecast (Valkurm Dunes)")->rows[0].cells;
    for (size_t i = 0; i < cells.size(); i += 4) // each day's first line of four starts with its name
        if (!cells[i].text.empty()) days.push_back(Joined(cells[i].text));
    CHECK(days == (std::vector<std::string>{"Darksday (Tomorrow)", "Firesday", "Earthsday", "Watersday"}));
}

TEST(a_zone_without_a_weather_pool_or_weather_shows_vanadiels_time_alone)
{
    Settings settings;
    BarState state;
    state.zone   = 999;
    state.unixMs = kVanaEpochUnixMs;
    const WidgetContent w = Content(BarWidget::Weather, state, settings);
    CHECK(w.shown && w.icons.empty() && Joined(w.title) == "Firesday  00:00");
    const PopupContent popup = BarPopupContent(BarWidget::Weather, state, settings);
    CHECK(popup.title.empty() && !popup.icon && popup.sections[0].heading.starts_with("Today ("));
}

TEST(an_unknown_zone_has_no_weather_of_its_own)
{
    Settings settings;
    BarState state;
    state.zone   = 0; // the data gives zone 0 Ronfaure's weather pool
    state.unixMs = kVanaEpochUnixMs;
    CHECK(Content(BarWidget::Weather, state, settings).icons.empty());
    state.weather = Weather::DustStorm;
    const WidgetContent w = Content(BarWidget::Weather, state, settings);
    CHECK(w.shown && Joined(w.title) == "Dust Storm" && w.icons == (std::vector<Icon>{Icon::WeatherDustStorm}));
    const PopupContent popup     = BarPopupContent(BarWidget::Weather, state, settings);
    const PopupSection* forecast = Section(popup, "Weather Forecast");
    CHECK(forecast != nullptr && Joined(popup.title) == "Dust Storm"); // no end of it to give
    const std::vector<PopupCell>& cells = forecast->rows[0].cells;
    CHECK(cells.size() == 16);
    for (size_t i = 0; i < cells.size(); ++i)
        CHECK(cells[i].text.empty() == (i % 4 != 0)); // the days alone
}

TEST(a_live_weather_the_zone_does_not_roll_still_shows_until_the_zones_next_change)
{
    Settings settings;
    BarState state;
    state.zone    = kDunes;
    state.unixMs  = kMorning;
    state.weather = Weather::Darkness; // set by hand: the Dunes never roll it
    const std::vector<TimedWeather> ahead = DunesAhead(kMorning);
    const std::string until = "Darkness until " + VanaClock(ahead[1].startMs);
    const WidgetContent w = Content(BarWidget::Weather, state, settings);
    CHECK_EQ(Joined(w.title), until);
    CHECK(w.icons == (std::vector<Icon>{Icon::WeatherGloom}));
    const PopupContent popup = BarPopupContent(BarWidget::Weather, state, settings);
    CHECK_EQ(Joined(popup.title), until);
    CHECK_EQ(Joined(popup.sections[0].rows[1].cells[0].text), Starting(DunesOn(kMorning)[0]));
}

TEST(the_weather_popup_has_a_tab_for_each_element_of_the_zones_that_can_roll_it_today_and_tomorrow)
{
    Settings settings;
    BarState state;
    state.zone   = 103;
    state.unixMs = kVanaEpochUnixMs + 777LL * 3456 * 1000; // day 777
    const uint32_t today = 777;
    const auto byElement = [&] { return *Section(BarPopupContent(BarWidget::Weather, state, settings), "By Element"); };
    const PopupSection fire = byElement();
    CHECK_EQ(fire.tabs.size(), static_cast<size_t>(kElementCount));
    CHECK(fire.tab == 0);
    for (int e = 0; e < kElementCount; ++e)
    {
        const auto element = static_cast<Element>(e);
        CHECK(fire.tabs[e].name == Colored(ElementName(element), ElementColor(element))); // in its element's color
        CHECK(fire.tabs[e].icon.has_value());                                            // after its element's icon
        CHECK_EQ(fire.tabs[e].rows.size(), static_cast<size_t>(1));                     // its table alone
    }
    CHECK(fire.tabs[0].icon != fire.tabs[1].icon);
    // Then a grid of the zones that can roll it either day, today's likeliest first, then tomorrow's.
    const std::map<std::string, std::string> pickedIce{{"By Element", "Ice"}};
    state.pickedTabs = &pickedIce;
    const PopupSection ice = byElement();
    CHECK_EQ(ice.tab, static_cast<size_t>(Element::Ice));
    const PopupRow& grid = ice.tabs[ice.tab].rows.back();
    CHECK(grid.nested && grid.header && grid.kind == RowKind::Grid && grid.columns == 3);
    std::map<uint16_t, std::pair<int64_t, int64_t>> lasts; // today's and tomorrow's
    for (const ZoneRoll& roll : ZonesRolling(Element::Ice, today))
        lasts[roll.zone].first = roll.lastsMs;
    for (const ZoneRoll& roll : ZonesRolling(Element::Ice, today + 1))
        lasts[roll.zone].second = roll.lastsMs;
    std::vector<uint16_t> order;
    for (const auto& [zone, how] : lasts)
        order.push_back(zone);
    std::ranges::stable_sort(order, [&](uint16_t a, uint16_t b) { return lasts[a] > lasts[b]; });
    CHECK_EQ(grid.cells.size(), 3 * (order.size() + 1));
    // Its heads count the zones it lists, and those that can roll it today and tomorrow.
    CHECK_EQ(Joined(grid.cells[0].text), "Zone (" + std::to_string(order.size()) + ")");
    CHECK_EQ(Joined(grid.cells[1].text), "Today (" + std::to_string(ZonesRolling(Element::Ice, today).size()) + ")");
    CHECK_EQ(Joined(grid.cells[2].text), "Tomorrow (" + std::to_string(ZonesRolling(Element::Ice, today + 1).size()) + ")");
    CHECK_EQ(grid.scroll, "By Element/Ice"); // it keeps its own scrolling
    for (size_t i = 0; i < order.size(); ++i)
    {
        CHECK_EQ(Joined(grid.cells[3 * (i + 1)].text), ZoneById(order[i])->name);
        // A day the zone cannot roll it reads as a dash.
        if (lasts[order[i]].second == 0) CHECK_EQ(Joined(grid.cells[3 * (i + 1) + 2].text), "-");
    }
    // The zone that gets it most often today: its first weather, how many more, and all of them in its tip.
    const std::vector<ZoneRoll> rolls = ZonesRolling(Element::Ice, today);
    const ZoneRoll top = *std::ranges::max_element(rolls, {}, [](const ZoneRoll& r) { return r.weathers.size(); });
    CHECK(top.weathers.size() > 1);
    const size_t row = static_cast<size_t>(std::ranges::find(order, top.zone) - order.begin());
    CHECK(row < order.size());
    const PopupCell& cell = grid.cells[3 * (row + 1) + 1];
    CHECK_EQ(Joined(cell.text), Starting(top.weathers.front()) + " (+" + std::to_string(top.weathers.size() - 1) + " more)");
    CHECK_EQ(cell.tip.size(), top.weathers.size());
    for (size_t i = 0; i < top.weathers.size(); ++i)
        CHECK_EQ(Joined(cell.tip[i]), Starting(top.weathers[i]));
    // One that gets it once reads it alone, with no tip.
    const auto once = std::ranges::find_if(rolls, [](const ZoneRoll& r) { return r.weathers.size() == 1; });
    CHECK(once != rolls.end());
    const size_t onceRow = static_cast<size_t>(std::ranges::find(order, once->zone) - order.begin());
    CHECK_EQ(Joined(grid.cells[3 * (onceRow + 1) + 1].text), Starting(once->weathers.front()));
    CHECK(grid.cells[3 * (onceRow + 1) + 1].tip.empty());
}

TEST(the_weather_popups_longest_element_fits_a_1080_screen_and_scrolls_through_its_zones)
{
    // The element that most zones can roll, picked: its zones scroll in their socket, and nothing is cut.
    Settings settings;
    BarState state;
    state.zone   = 103;
    state.unixMs = kVanaEpochUnixMs + 777LL * 3456 * 1000;
    Element most = Element::Fire;
    for (int e = 0; e < kElementCount; ++e)
        if (ZonesRolling(static_cast<Element>(e), 777).size() > ZonesRolling(most, 777).size()) most = static_cast<Element>(e);
    const std::map<std::string, std::string> picked{{"By Element", ElementName(most)}};
    state.pickedTabs = &picked;
    const BarMetrics m = MetricsFor(45, BarShape::Pills);
    const auto measure = [](const Span& span, PopupFont font) {
        const float height = font == PopupFont::Title ? 24.0f : 18.0f;
        return TextSize{8.0f * static_cast<float>(span.text.size()), height, 0.3f * height, height - 1.0f};
    };
    const float room = 1080.0f - 45.0f - 2.0f * m.gap;
    const auto shows = [&](const PopupLayout& l, const std::string& text) {
        return std::ranges::any_of(l.pieces, [&](const PopupPiece& p) { return p.span.text == text; });
    };
    const std::string key = std::string("By Element/") + ElementName(most);
    PopupLayout l = LayoutPopup(BarPopupContent(BarWidget::Weather, state, settings), m, false, measure, room);
    const size_t all = l.pieces.size();
    ScrollPopup(l, room, m, 0, "body/of-weather");
    CHECK(l.height <= room + 0.01f && l.pieces.size() == all);
    // Across too, on every element's tab: wider, it would be shrunk to fit. Reisenjima gets Hot Spells all day.
    for (int e = 0; e < kElementCount; ++e)
    {
        const std::map<std::string, std::string> each{{"By Element", ElementName(static_cast<Element>(e))}};
        state.pickedTabs = &each;
        CHECK(LayoutPopup(BarPopupContent(BarWidget::Weather, state, settings), m, false, measure, room).width <= 1920.0f);
    }
    state.pickedTabs = &picked;
    CHECK(l.scrolls.size() == 1 && l.scrolls.front().key == key);
    // Scrolled to its end, its last zone shows.
    const PopupContent first = BarPopupContent(BarWidget::Weather, state, settings);
    const PopupRow& grid     = Section(first, "By Element")->tabs[Section(first, "By Element")->tab].rows.back();
    const std::string last   = Joined(grid.cells[grid.cells.size() - 3].text);
    CHECK(!shows(l, last));
    const std::map<std::string, size_t> scrolled{{key, l.scrolls.front().most}};
    state.scrolled = &scrolled;
    const PopupLayout end = LayoutPopup(BarPopupContent(BarWidget::Weather, state, settings), m, false, measure, room);
    CHECK(shows(end, last) && end.height <= room + 0.01f);
}

TEST(the_zone_says_who_holds_its_region_once_known)
{
    Settings settings;
    BarState state;
    state.zone = 103; // Valkurm Dunes, Zulkheim (region 1)
    CHECK(Joined(Content(BarWidget::Zone, state, settings).subtitle) == "Zulkheim");
    RegionOwners owners{};
    owners[1]    = Nation::Bastok;
    state.owners = owners;
    const WidgetContent w = Content(BarWidget::Zone, state, settings);
    // Its name after the region, as the default design has it, and its crest for the widget's icon.
    CHECK(w.subtitle == (std::vector<Span>{{"Zulkheim", Tone::Dim}, {"  Bastok", Tone::Own, NationColor(Nation::Bastok)}}));
    CHECK(w.picture == GamePicture::BastokCrest);
    state.zone = 230; // Southern San d'Oria: a city region, not in the conquest packet, with its nation's crest
    CHECK(Joined(Content(BarWidget::Zone, state, settings).subtitle) == "San d'Oria");
    CHECK(Content(BarWidget::Zone, state, settings).picture == GamePicture::SanDoriaCrest);
}

TEST(a_widgets_icon_shows_on_the_side_its_setting_picks_or_not_at_all_and_the_clocks_starts_hidden)
{
    Settings settings;
    BarState state;
    state.zone = 103;
    RegionOwners owners{};
    owners[1]    = Nation::Bastok;
    state.owners = owners;
    WidgetOptions& zone = settings.Widget(BarWidget::Zone);
    CHECK(zone.iconSide == IconSide::Left);
    WidgetContent w = Content(BarWidget::Zone, state, settings);
    CHECK(w.picture == GamePicture::BastokCrest && !w.iconsRight);
    zone.iconSide = IconSide::Right;
    w = Content(BarWidget::Zone, state, settings);
    CHECK(w.picture == GamePicture::BastokCrest && w.iconsRight);
    zone.iconSide = IconSide::Hide;
    CHECK(Content(BarWidget::Zone, state, settings).picture == GamePicture::None);
    // The bag's icon and gil's the same way.
    WidgetOptions& bags = settings.Widget(BarWidget::Bags);
    CHECK(Content(BarWidget::Bags, state, settings).icons == std::vector<Icon>{Icon::Bag});
    bags.iconSide = IconSide::Hide;
    CHECK(Content(BarWidget::Bags, state, settings).icons.empty());
    // The party's person, solo too.
    WidgetOptions& party = settings.Widget(BarWidget::Party);
    party.on = true;
    CHECK(Content(BarWidget::Party, state, settings).icons == std::vector<Icon>{Icon::Person});
    party.iconSide = IconSide::Right;
    CHECK(Content(BarWidget::Party, state, settings).iconsRight);
    party.iconSide = IconSide::Hide;
    CHECK(Content(BarWidget::Party, state, settings).icons.empty());
    // And the clock's.
    WidgetOptions& clock = settings.Widget(BarWidget::EarthTime);
    clock.on = true;
    CHECK(Content(BarWidget::EarthTime, state, settings).icons.empty());
    clock.iconSide = IconSide::Left;
    CHECK(Content(BarWidget::EarthTime, state, settings).icons == std::vector<Icon>{Icon::Clock});
    clock.iconSide = IconSide::Right;
    CHECK(Content(BarWidget::EarthTime, state, settings).iconsRight);
    clock.iconSide = IconSide::Hide;
    CHECK(Content(BarWidget::EarthTime, state, settings).icons.empty());
    WidgetOptions& gil = settings.Widget(BarWidget::Currency);
    state.gil = 1200;
    CHECK(LeadsWithGil(Content(BarWidget::Currency, state, settings)));
    gil.iconSide = IconSide::Right;
    CHECK(LeadsWithGil(Content(BarWidget::Currency, state, settings)) && Content(BarWidget::Currency, state, settings).iconsRight);
    gil.iconSide = IconSide::Hide;
    CHECK(!LeadsWithGil(Content(BarWidget::Currency, state, settings)));
}

TEST(the_zones_design_puts_the_holders_name_before_or_after_the_zone_or_below_it)
{
    Settings settings;
    WidgetOptions& o = settings.Widget(BarWidget::Zone);
    BarState state;
    state.zone = 103; // Valkurm Dunes, Zulkheim (region 1)
    RegionOwners owners{};
    owners[1]    = Nation::Bastok;
    state.owners = owners;
    const Span dunes{"Valkurm Dunes"}, region{"Zulkheim", Tone::Dim};
    const auto shown = [&](std::string_view design) {
        o.design = DesignFrom(BarWidget::Zone, design);
        return Content(BarWidget::Zone, state, settings);
    };
    CHECK(shown("nation name | region").title ==
          (std::vector<Span>{{"Bastok", Tone::Own, NationColor(Nation::Bastok)}, Text("  Valkurm Dunes")}));
    CHECK(shown("nation name | region").subtitle == std::vector<Span>{region});
    CHECK(shown("name nation | region").title == (std::vector<Span>{dunes, {"  Bastok", Tone::Own, NationColor(Nation::Bastok)}}));
    CHECK(shown("name -nation | region").title == std::vector<Span>{dunes});
    CHECK(shown("name | -region -nation").subtitle.empty());
    // The Beastmen's crest, as the conquest map shows it.
    owners[1]    = Nation::Beastmen;
    state.owners = owners;
    CHECK(shown("name | region").picture == GamePicture::BeastmenCrest);
    // Jeuno's crest in Jeuno, and Aht Urhgan's in its Besieged regions: a crest alone, with no nation named.
    state.zone = 244; // Upper Jeuno
    CHECK(shown("name | region nation").picture == GamePicture::JeunoCrest && shown("name | region nation").subtitle.size() == 1);
    state.zone = 50; // Aht Urhgan Whitegate, West Aht Urhgan
    CHECK(shown("name | region").picture == GamePicture::AhtUrhganCrest);
    // A nation's own city its crest, as no conquest holds it, whoever holds the regions around it.
    owners.fill(Nation::Beastmen);
    state.owners = owners;
    for (const auto& [zone, crest] : {std::pair{230, GamePicture::SanDoriaCrest}, std::pair{233, GamePicture::SanDoriaCrest},
             std::pair{234, GamePicture::BastokCrest}, std::pair{237, GamePicture::BastokCrest},
             std::pair{238, GamePicture::WindurstCrest}, std::pair{242, GamePicture::WindurstCrest},
             std::pair{243, GamePicture::JeunoCrest}})
    {
        state.zone = static_cast<uint16_t>(zone); // Southern San d'Oria, Chateau d'Oraguille, Bastok Mines, Metalworks, ...
        CHECK(shown("name | region nation").picture == crest && shown("name | region nation").subtitle.size() == 1);
    }
    // Before any conquest update too.
    state.owners.reset();
    state.zone = 236; // Port Bastok
    CHECK(shown("name | region").picture == GamePicture::BastokCrest);
    // Nothing outside a region.
    state.zone = 280; // Mog Garden
    CHECK(shown("name | region").picture == GamePicture::None);
}

TEST(the_zone_popup_has_the_zones_number_beside_its_name_over_its_region)
{
    Settings settings;
    BarState state;
    state.zone = 103; // Valkurm Dunes, Zulkheim (region 1)
    const PopupContent dunes = BarPopupContent(BarWidget::Zone, state, settings);
    CHECK(dunes.title == ListOf(Text("Valkurm Dunes"), Text(" (Zone #103)", Tone::Dim)));
    // Its region by name alone, dim, right under the title rather than in a card.
    CHECK(dunes.subtitle == ListOf(Text("Zulkheim", Tone::Dim)) && !Section(dunes, "Influence"));
    RegionOwners owners{};
    owners[1]    = Nation::Bastok;
    state.owners = owners; // who holds it is on the bar, and in the popup only beside its share
    CHECK(BarPopupContent(BarWidget::Zone, state, settings) == dunes);
    state.zone = 230; // Southern San d'Oria: a city region, outside the conquest
    const PopupContent city = BarPopupContent(BarWidget::Zone, state, settings);
    CHECK(Joined(city.title) == "Southern San d'Oria (Zone #230)");
    CHECK(Joined(city.subtitle) == "San d'Oria" && !Section(city, "Influence"));
    state.zone = 999; // past the data: its number is its title already, and it has no region
    const PopupContent unknown = BarPopupContent(BarWidget::Zone, state, settings);
    CHECK(Joined(unknown.title) == "Zone 999" && unknown.subtitle.empty() && unknown.sections.empty());
    // Show Zone ID in Header off: the name alone.
    settings.Widget(BarWidget::Zone).zoneId = false;
    state.zone = 103;
    CHECK(BarPopupContent(BarWidget::Zone, state, settings).title == ListOf(Text("Valkurm Dunes")));
    CHECK(Settings{}.Widget(BarWidget::Zone).zoneId);
}

namespace
{
    // A card's grid, each of its rows' cells joined, a row a line.
    std::vector<std::string> GridLines(const PopupSection& section)
    {
        std::vector<std::string> lines;
        for (const PopupRow& row : section.rows)
            for (size_t i = 0; row.kind == RowKind::Grid && i < row.cells.size(); i += static_cast<size_t>(row.columns))
            {
                std::string line;
                for (size_t c = i; c < i + static_cast<size_t>(row.columns); ++c)
                    line += (c == i ? "" : "|") + Joined(row.cells[c].text);
                lines.push_back(line);
            }
        return lines;
    }
    std::vector<std::string> FirstColumn(const PopupSection& section)
    {
        std::vector<std::string> first;
        for (const std::string& line : GridLines(section))
            first.push_back(line.substr(0, line.find('|')));
        return first;
    }
    std::vector<std::string> LastColumn(const PopupSection& section)
    {
        std::vector<std::string> last;
        for (const std::string& line : GridLines(section))
            last.push_back(line.substr(line.rfind('|') + 1));
        return last;
    }
}

TEST(the_zone_popups_travel_is_every_route_leaving_its_region_by_how_it_is_taken_and_where_to)
{
    // From data/phoenix_travel.tsv and data/phoenix_zones.tsv by hand.
    Settings settings;
    BarState state;
    state.zone = 245; // Lower Jeuno: Jeuno's airships leave from Port Jeuno, in its region
    const PopupContent jeuno = BarPopupContent(BarWidget::Zone, state, settings);
    const PopupSection* travel = Section(jeuno, "Travel");
    CHECK(travel != nullptr && travel->tabs.empty());
    CHECK((FirstColumn(*travel) ==
           std::vector<std::string>{"Airship to Bastok", "Airship to Kazham", "Airship to San d'Oria", "Airship to Windurst"}));
    // Each zone's card, the pop-out kept while it is read.
    const auto card = [&](uint16_t zone, const char* heading) {
        state.zone = zone;
        const PopupContent popup = BarPopupContent(BarWidget::Zone, state, settings);
        const PopupSection* found = Section(popup, heading);
        return found != nullptr ? std::optional<PopupSection>(*found) : std::nullopt;
    };
    // Carpenters' Landing: the barge between its landings, two to Central Landing by their names.
    CHECK((FirstColumn(*card(2, "Travel")) ==
           std::vector<std::string>{"Barge to South Landing", "Barge: North to Central Landing", "Barge: South to Central Landing",
               "Barge to North Landing"}));
    // Bibiki Bay: Kolshushu's, so Mhaura's boats, then the manaclipper both ways and its tour.
    CHECK((FirstColumn(*card(4, "Travel")) == std::vector<std::string>{"Boat to Selbina", "Boat to Whitegate",
               "Manaclipper to Purgonorgo Isle", "Manaclipper tour", "Manaclipper to Bibiki Bay"}));
    CHECK(!card(100, "Travel")); // West Ronfaure: no route leaves Ronfaure
    state.zone = 220; // a ship is in no region, nor are the others
    CHECK(BarPopupContent(BarWidget::Zone, state, settings).sections.empty());
}

TEST(the_zone_popups_shop_hours_are_every_guild_shop_in_its_region_with_its_guild)
{
    Settings settings;
    BarState state;
    state.zone   = 236;           // Port Bastok, Bastok's region with the Mines, the Markets and the Metalworks
    state.unixMs = 1791527400000;
    const PopupContent bastok = BarPopupContent(BarWidget::Zone, state, settings);
    const PopupSection* shops = Section(bastok, "Shop Hours");
    CHECK(shops != nullptr && shops->tabs.empty());
    CHECK((LastColumn(*shops) == std::vector<std::string>{"Alchemy" + std::string(kDot) + "Maymunah, Bastok Mines",
               "Goldsmithing" + std::string(kDot) + "Visala, Bastok Markets", "Smithing" + std::string(kDot) + "Amulya, Metalworks",
               "Tenshodo" + std::string(kDot) + "Jabbar, Port Bastok", "Tenshodo" + std::string(kDot) + "Silver Owl, Port Bastok",
               "Linkshell" + std::string(kDot) + "Ilita, Port Bastok"}));
    // Each open or closed against when that changes, as World Info's Guilds have it.
    const GuildShop& maymunah = *std::ranges::find(GuildShops(), std::string_view("Maymunah"), [](const GuildShop& g) { return std::string_view(g.shops); });
    const GuildHours hours = GuildAt(maymunah, state.unixMs);
    CHECK(GridLines(*shops).front().starts_with(std::string(hours.open ? "Open" : hours.holiday ? "Holiday" : "Closed") + "|"));
    state.zone = 245; // Lower Jeuno: no guild shop in Jeuno
    CHECK(!Section(BarPopupContent(BarWidget::Zone, state, settings), "Shop Hours"));
}

TEST(the_zone_popups_nearby_friends_are_your_friends_playing_in_its_region)
{
    Settings settings;
    BarState state;
    state.zone = 246; // Port Jeuno
    std::vector<FriendEntry> friends{{1001, "Zed", "Zed", true, 245}, {1002, "Bee", "Bee", true, 236},
        {1003, "Cee", "Cee", false, 246}, {1004, "Dee", "Dee", true, 0}, {1005, "Abe", "Abe", true, 246}};
    state.friends = &friends;
    const PopupContent jeuno    = BarPopupContent(BarWidget::Zone, state, settings);
    const PopupSection* players = Section(jeuno, "Nearby Friends");
    CHECK(players != nullptr && players->card == std::optional(CardKind::ZoneFriends));
    // Playing in Jeuno's zones, by name, each with the zone they are in: not Bee in Bastok, Cee offline or Dee unknown.
    CHECK((GridLines(*players) == std::vector<std::string>{"Abe|Port Jeuno", "Zed|Lower Jeuno"}));
    friends = {friends[1], friends[2]};
    CHECK(!Section(BarPopupContent(BarWidget::Zone, state, settings), "Nearby Friends"));
    state.friends = nullptr;
    CHECK(!Section(BarPopupContent(BarWidget::Zone, state, settings), "Nearby Friends"));
}

TEST(the_zone_popup_ranks_the_influence_in_its_region_and_stars_who_holds_it_and_who_leads)
{
    Settings settings;
    BarState state;
    state.zone   = 100;           // West Ronfaure, Ronfaure (region 0)
    state.unixMs = 1791527400000; // Friday 15:30 JST: 203,400 s to Monday 00:00 JST
    RegionOwners owners{};
    owners[0]    = Nation::SanDoria;
    state.owners = owners;
    CHECK(Section(BarPopupContent(BarWidget::Zone, state, settings), "Influence") == nullptr); // not known yet
    state.shares =
        RegionShares{{{Nation::SanDoria, 61}, {Nation::Bastok, 21}, {Nation::Windurst, 11}, {Nation::Beastmen, 5}}};
    const PopupContent popup       = BarPopupContent(BarWidget::Zone, state, settings);
    const PopupSection* influence = Section(popup, "Influence");
    CHECK(influence != nullptr);
    CHECK(Joined(popup.subtitle) == "Ronfaure");
    CHECK(Lines(*influence) == (std::vector<std::string>{"San d'Oria 61%", "Bastok 21%", "Windurst 11%", "Beastmen 5%",
                                   "Tally in 2d 8h"}));
    for (const PopupRow& row : influence->rows)
        CHECK(row.kind == RowKind::Pair); // each figure at the right edge
    CHECK(influence->rows[1].cells[0].text == ListOf(Colored("Bastok ", NationColor(Nation::Bastok))));
    // Each nation's crest before its name.
    CHECK(influence->rows[0].cells[0].picture == GamePicture::SanDoriaCrest &&
          influence->rows[1].cells[0].picture == GamePicture::BastokCrest &&
          influence->rows[2].cells[0].picture == GamePicture::WindurstCrest &&
          influence->rows[3].cells[0].picture == GamePicture::BeastmenCrest);
    // Which lines carry the holder's star, top to bottom.
    const auto starred = [&] {
        std::vector<bool> stars;
        const PopupContent now = BarPopupContent(BarWidget::Zone, state, settings); // named: the loop reads its rows
        for (const PopupRow& row : Section(now, "Influence")->rows)
            stars.push_back(row.cells[0].star);
        return stars;
    };
    // Which lines carry the outlined star of who leads for the next tally, and how many lines each one's tip has.
    const auto leading = [&] {
        std::vector<bool> leads;
        const PopupContent now = BarPopupContent(BarWidget::Zone, state, settings);
        for (const PopupRow& row : Section(now, "Influence")->rows)
            leads.push_back(row.cells[0].leads);
        return leads;
    };
    const auto tipLines = [&] {
        std::vector<size_t> lines;
        const PopupContent now = BarPopupContent(BarWidget::Zone, state, settings);
        for (const PopupRow& row : Section(now, "Influence")->rows)
            lines.push_back(row.cells[0].tip.size());
        return lines;
    };
    // The holder leading: both marks on its row, a tip line for each.
    CHECK(starred() == (std::vector<bool>{true, false, false, false, false}));
    CHECK(leading() == (std::vector<bool>{true, false, false, false, false}));
    CHECK(tipLines() == (std::vector<size_t>{2, 0, 0, 0, 0}));
    (*state.owners)[0] = Nation::Beastmen; // a holder behind in the race keeps its place in it
    CHECK(starred() == (std::vector<bool>{false, false, false, true, false}));
    CHECK(leading() == (std::vector<bool>{true, false, false, false, false}));
    CHECK(tipLines() == (std::vector<size_t>{1, 0, 0, 1, 0}));
    (*state.owners)[0] = Nation::None; // no one holds it
    CHECK(starred() == (std::vector<bool>{false, false, false, false, false}));
    CHECK(leading() == (std::vector<bool>{true, false, false, false, false}));
    // The second in the race holding it: the leader has only the outlined star, the holder only the filled one.
    (*state.owners)[0] = Nation::SanDoria;
    state.shares =
        RegionShares{{{Nation::Bastok, 40}, {Nation::SanDoria, 35}, {Nation::Windurst, 20}, {Nation::Beastmen, 5}}};
    CHECK(starred() == (std::vector<bool>{false, true, false, false, false}));
    CHECK(leading() == (std::vector<bool>{true, false, false, false, false}));
    CHECK(tipLines() == (std::vector<size_t>{1, 1, 0, 0, 0}));
    // Beastmen ahead lead as a nation does.
    state.shares =
        RegionShares{{{Nation::Beastmen, 50}, {Nation::SanDoria, 30}, {Nation::Bastok, 20}, {Nation::Windurst, 0}}};
    CHECK(Lines(*Section(BarPopupContent(BarWidget::Zone, state, settings), "Influence")).front() == "Beastmen 50%");
    CHECK(leading() == (std::vector<bool>{true, false, false, false, false}));
    // A tie for the most: the server gives the region to nobody, and rounded figures can hide who is ahead.
    state.shares =
        RegionShares{{{Nation::Bastok, 40}, {Nation::Windurst, 40}, {Nation::SanDoria, 20}, {Nation::Beastmen, 0}}};
    CHECK(leading() == (std::vector<bool>{false, false, false, false, false}));
    CHECK(tipLines() == (std::vector<size_t>{0, 0, 1, 0, 0}));
    (*state.owners)[0] = Nation::Windurst; // a new week: no influence yet, in the nations' order
    state.shares =
        RegionShares{{{Nation::SanDoria, 0}, {Nation::Bastok, 0}, {Nation::Windurst, 0}, {Nation::Beastmen, 0}}};
    CHECK(Lines(*Section(BarPopupContent(BarWidget::Zone, state, settings), "Influence")) ==
          (std::vector<std::string>{"San d'Oria 0%", "Bastok 0%", "Windurst 0%", "Beastmen 0%", "Tally in 2d 8h"}));
    CHECK(starred() == (std::vector<bool>{false, false, true, false, false}));
    CHECK(leading() == (std::vector<bool>{false, false, false, false, false}));
    state.zone = 230; // Southern San d'Oria: a city region, outside the conquest
    CHECK(Section(BarPopupContent(BarWidget::Zone, state, settings), "Influence") == nullptr);
}

namespace
{
    // You, a healer low on HP and MP, a red mage, and a black mage in Aht Urhgan Whitegate.
    Party FourMembers()
    {
        Party p{};
        p[0] = PartyMember{"Tanyrus", 1, 75, 13, 37, 1800, 0, 1200, 90, 0, 103, true, 2000, 0};
        p[1] = PartyMember{"Healer", 3, 75, 4, 37, 520, 180, 0, 42, 18, 103, true, 1238, 1000};
        p[2] = PartyMember{"Redmage", 5, 75, 3, 37, 1000, 600, 300, 100, 60, 103, true};
        p[3] = PartyMember{"Away", 4, 75, 3, 37, 100, 50, 0, 10, 5, 50, false};
        return p;
    }

    std::string CellText(const PopupCell& cell) { return Joined(cell.text); }

    ConnectionReport SteadyLink()
    {
        ConnectionReport r;
        r.counters       = NetCounters{227, 175, 100};
        r.silence        = 0.3;
        r.receivedBytes  = 35328.0;
        r.sentBytes      = 1258291.0;
        r.countedSeconds = 4320.0;
        return r;
    }

    // Every part of the bar's state set, each to something its widgets show.
    struct FullState
    {
        ActorInfo target = Goblin();
        DamageMeter damage;
        BarState state;
        FullState()
        {
            damage.SetFighters({{1, 0, "You"}, {2, 0, "Bo"}}, false);
            damage.Add(100.0, 1, 300);
            damage.Add(101.0, 2, 120);
            state.damage       = &damage;
            state.nearestRoute = 0;
            // East Ronfaure's Carrion Worm, one of Bigmouth Billy's placeholders: its popup counts down.
            target.mob      = MobById(17191194);
            target.serverId = 17191194;
            state.unixMs    = 1791533220000; // 2026-10-09 08:07 UTC, a day Valkurm Dunes may have clouds
            state.earthYear = 2026, state.earthMonth = 10, state.earthDay = 8;
            state.earthHour = 23, state.earthMinute = 7;
            state.zone            = 103; // Valkurm Dunes, Zulkheim
            state.target          = &target;
            state.targetPhSeconds = 299.0;
            state.targetDistance  = 8.5f;
            state.gil             = 1234567;
            for (int c = 0; c < kContainerCount; ++c)
                state.bags[c] = BagCount{static_cast<uint32_t>(c + 1), 80};
            RegionOwners owners{};
            owners[1]     = Nation::Bastok;
            state.owners  = owners;
            state.shares =
                RegionShares{{{Nation::Bastok, 52}, {Nation::SanDoria, 30}, {Nation::Windurst, 10}, {Nation::Beastmen, 8}}};
            // No weather yet: the Forecast shows the zone's likeliest, so it reads the zone.
            state.weather.reset();
            state.strip    = StripText{"Mog Wardrobe 8", "Help on the selected item"};
            state.stripBag = BagCount{3, 80};
            state.frames   = FrameReport{1000.0 / 30.0, 120.0};
            JobSample job;
            job.mainJob = 1, job.mainLevel = 30, job.subJob = 13, job.subLevel = 15;
            job.syncedMainLevel = 30, job.syncedSubLevel = 15;
            job.exp = 4140, job.expNeeded = 7600;
            state.job = JobReport{job, std::nullopt, {{18000.0, 1.0}, {17000.0, 1.0}, {16000.0, 0.8}}};
            state.skills = SkillReading{};
            state.skills->combat[3] = 88; // Sword, the main hand's
            state.mainWeaponSkill   = 3;
            state.connection = SteadyLink();
            state.party      = FourMembers();
            state.partyLeads = true; // so its pop-out's controls for a target show
            state.statuses   = {ActiveStatus{kSignetEffect, 6130.0}};
            state.homePoint  = 230; // Southern San d'Oria
            state.memory     = MemoryReport{1532, 2563, 4095};
            state.cpuPercent = 18.0;
            LinuxXIReport report;
            report.flags      = kPoolHooked | kPoolOn | kGraceActive | kGraceOn;
            report.copiesHeld = 588;
            report.addonCount = 1;
            report.lua[0]     = LinuxXIAddon{"xiui", 41250};
            state.linuxxi.report = report;
            state.angler         = Angler{100, 0, 0, 0, 0, 0, 0}; // West Ronfaure, with its Moat Carp
        }
    };

    // What the plugin gathers for needs: the rest stays as a BarState starts.
    BarState Gathered(const BarState& full, const BarNeeds& needs)
    {
        BarState s;
        s.weather = full.weather;
        s.owners  = full.owners;
        s.shares   = full.shares;
        s.homePoint = full.homePoint;
        if (needs.unixTime) s.unixMs = full.unixMs;
        if (needs.localTime)
        {
            s.earthYear   = full.earthYear;
            s.earthMonth  = full.earthMonth;
            s.earthDay    = full.earthDay;
            s.earthHour   = full.earthHour;
            s.earthMinute = full.earthMinute;
        }
        if (needs.zone) s.zone = full.zone;
        if (needs.nearestShip) s.nearestRoute = full.nearestRoute;
        if (needs.target)
        {
            s.target          = full.target;
            s.targetPhSeconds = full.targetPhSeconds;
            s.targetDistance  = full.targetDistance;
            s.targetCheck     = full.targetCheck;
        }
        if (needs.gil) s.gil = full.gil;
        for (int c = 0; c < needs.containers; ++c)
            s.bags[c] = full.bags[c];
        if (needs.strip)
        {
            s.strip    = full.strip;
            s.stripBag = full.stripBag;
        }
        if (needs.frames) s.frames = full.frames;
        if (needs.job) s.job = full.job;
        if (needs.connection) s.connection = full.connection;
        if (needs.party)
        {
            s.party      = full.party;
            s.partyLeads = full.partyLeads;
        }
        if (needs.statuses) s.statuses = full.statuses;
        if (needs.memory) s.memory = full.memory;
        if (needs.cpu) s.cpuPercent = full.cpuPercent;
        if (needs.linuxxi) s.linuxxi = full.linuxxi;
        if (needs.dps) s.damage = full.damage;
        if (needs.skills)
        {
            s.skills          = full.skills;
            s.mainWeaponSkill = full.mainWeaponSkill;
        }
        if (needs.fishing)
        {
            s.angler        = full.angler;
            s.fishingCapped = full.fishingCapped;
            s.hasKeyItem    = full.hasKeyItem;
            s.itemName      = full.itemName;
        }
        return s;
    }

    // needs with one of its parts taken away, for each part it has.
    std::vector<BarNeeds> EachOneLess(const BarNeeds& needs)
    {
        std::vector<BarNeeds> less;
        for (bool BarNeeds::*part :
            {&BarNeeds::unixTime, &BarNeeds::localTime, &BarNeeds::zone, &BarNeeds::nearestShip, &BarNeeds::target, &BarNeeds::gil,
            &BarNeeds::strip, &BarNeeds::frames, &BarNeeds::job, &BarNeeds::connection,
            &BarNeeds::party, &BarNeeds::statuses, &BarNeeds::memory, &BarNeeds::cpu, &BarNeeds::linuxxi, &BarNeeds::dps,
            &BarNeeds::skills, &BarNeeds::fishing})
            if (needs.*part)
            {
                less.push_back(needs);
                less.back().*part = false;
            }
        if (needs.containers > 0)
        {
            less.push_back(needs);
            less.back().containers = needs.containers == kContainerCount ? 1 : 0;
        }
        return less;
    }

    // What the bar shows of widget from state: the widget, or Game help's own bar, and its popup when open.
    bool SameShown(BarWidget widget, std::optional<PanelWidget> open, const BarState& a, const BarState& b,
        const Settings& settings)
    {
        const bool helpBar = widget != BarWidget::GameHelp || (a.strip == b.strip && StripBagFill(a) == StripBagFill(b));
        return helpBar && Content(widget, a, settings) == Content(widget, b, settings) &&
               (!open || BarPopupContent(*open, a, settings) == BarPopupContent(*open, b, settings));
    }
}

TEST(the_bar_gathers_what_each_shown_widget_and_open_popup_reads_and_nothing_more)
{
    const FullState full;
    for (int i = 0; i < kBarWidgetCount; ++i)
    {
        const auto widget = static_cast<BarWidget>(i);
        Settings settings;
        for (WidgetOptions& each : settings.widgets)
            each.on = false;
        settings.Widget(widget).on = true;
        const bool hasPopup = Content(widget, full.state, settings).hasPopup;
        for (const std::optional<PanelWidget> open : {std::optional<PanelWidget>(), std::optional<PanelWidget>(widget)})
        {
            if (open && !hasPopup) continue;
            const BarNeeds needs = NeedsOf(settings, open ? std::vector<PanelWidget>{*open} : std::vector<PanelWidget>{});
            CHECK(SameShown(widget, open, full.state, Gathered(full.state, needs), settings));
            for (const BarNeeds& less : EachOneLess(needs))
                CHECK(!SameShown(widget, open, full.state, Gathered(full.state, less), settings));
        }
    }
}

TEST(the_fishing_widget_reads_your_fishing_only_while_it_shows_or_its_pop_out_is_open)
{
    Settings settings;
    CHECK(!NeedsOf(settings, {}).fishing); // off on a new install
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).popup = PopupDesign{{{CardKind::FishingSkillUp}}};
    CHECK(!NeedsOf(settings, {}).fishing);
    CHECK(NeedsOf(settings, {made}).fishing);
    settings.Widget(BarWidget::Fishing).on = true;
    CHECK(NeedsOf(settings, {}).fishing);
}

TEST(the_other_bags_are_gathered_only_while_their_popup_is_open)
{
    Settings settings;
    CHECK(NeedsOf(settings, {}).containers == 1);
    CHECK(NeedsOf(settings, {BarWidget::Target}).containers == 1);
    CHECK(NeedsOf(settings, {BarWidget::Bags}).containers == kContainerCount);
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    const BarNeeds none = NeedsOf(settings, {BarWidget::Bags}); // a popup open as its widget is switched off
    CHECK(!none.unixTime && !none.localTime && !none.zone && !none.target && !none.gil && none.containers == 0);
}

TEST(a_caption_names_a_bag_only_when_it_is_that_bags_name)
{
    CHECK(ContainerNamed("Inventory") == 0 && ContainerNamed("Mog Wardrobe 8") == 16);
    CHECK(ContainerNamed("Items") == 0); // the Items menu as it opens: its list is the inventory's
    // The Mog House's own short captions for some of them.
    CHECK(ContainerNamed("Locker") == 4 && ContainerNamed("M.Ward.") == 8 && ContainerNamed("M.Ward. 2") == 10);
    CHECK(ContainerNamed("M.Ward. 8") == 16 && !ContainerNamed("M.Ward. 9").has_value());
    CHECK(ContainerNamed("Satchel") == 5 && ContainerNamed("Mog Sack") == 6); // as View House's lists title them
    CHECK(!ContainerNamed("Inventory 1/30").has_value()); // the game's own count, if it is there, stays the game's
    CHECK(!ContainerNamed("Commands").has_value() && !ContainerNamed("").has_value());
}

TEST(game_help_is_never_on_the_bar_and_its_popup_has_the_caption_over_the_help)
{
    Settings settings;
    BarState state;
    state.strip = StripText{"Commands", "Select a target to auto-attack."};
    CHECK(!Content(BarWidget::GameHelp, state, settings).shown); // it has its own bar
    const PopupContent p = BarPopupContent(BarWidget::GameHelp, state, settings);
    CHECK(Joined(p.title) == "Commands" && Lines(p.sections[0]) == (std::vector<std::string>{"Select a target to auto-attack."}));
    CHECK(!p.settings); // no cog: its settings are the Help Bar card's
}

TEST(a_bag_caption_gains_that_bags_count)
{
    Settings settings;
    BarState state;
    state.strip    = StripText{"Inventory", "Bronze Sword"};
    state.stripBag = BagCount{12, 30};
    CHECK(StripBagFill(state) && StripBagFill(state)->text == "12 / 30");
    CHECK(Lines(BarPopupContent(BarWidget::GameHelp, state, settings).sections[0]) ==
          (std::vector<std::string>{"Bronze Sword", "Items 12 / 30"}));
}

TEST(a_help_line_without_a_caption_wraps_in_the_popup_under_a_fixed_title)
{
    Settings settings;
    BarState state;
    const std::string help = "Select a target to auto-attack, or choose an ally to cast on, then confirm with the enter key "
                             "to begin. Press cancel to return to the previous menu.";
    state.strip = StripText{"", help};
    const PopupContent p = BarPopupContent(BarWidget::GameHelp, state, settings);
    CHECK(Joined(p.title) == "Game Help");
    const std::vector<std::string> lines = Lines(p.sections[0]);
    CHECK(lines.size() == 2);
    for (const std::string& line : lines)
        CHECK(line.size() <= 80);
    CHECK(lines[0] + " " + lines[1] == help);
}

TEST(the_clock_can_stack_the_servers_time_under_its_own_and_its_popup_has_the_resets)
{
    Settings settings;
    BarState state;
    state.unixMs    = 1791527400000 + 42000; // Friday 15:30:42 JST, Thursday 23:30:42 on the US Pacific coast
    state.earthYear = 2026, state.earthMonth = 10, state.earthDay = 9; // the computer's own: 08:30:42 in Berlin
    state.earthHour = 8, state.earthMinute = 30, state.earthSecond = 42;
    WidgetContent w = Content(BarWidget::EarthTime, state, settings);
    CHECK(w.shown && w.hasPopup && Joined(w.title) == "08:30" && w.subtitle.empty()); // not stacked unless asked
    settings.Widget(BarWidget::EarthTime).design = DesignFrom(BarWidget::EarthTime, "time | server");
    w                        = Content(BarWidget::EarthTime, state, settings);
    CHECK(Joined(w.title) == "08:30" && Joined(w.subtitle) == "JST 15:30" && w.subtitle.back().tone == Tone::Dim);
    settings.Widget(BarWidget::EarthTime).clockSeconds = true; // the seconds are the upper line's
    settings.Widget(BarWidget::EarthTime).clock24      = false;
    w                     = Content(BarWidget::EarthTime, state, settings);
    CHECK(Joined(w.title) == "8:30:42 AM" && Joined(w.subtitle) == "JST 3:30 PM");
    settings.Widget(BarWidget::EarthTime).clockZone = ClockZone::UsPacific;
    w                  = Content(BarWidget::EarthTime, state, settings);
    CHECK(Joined(w.title) == "PDT 11:30:42 PM" && Joined(w.subtitle) == "JST 3:30 PM");
    // The popup has the server's clock and its resets whether stacked or not: 8h 29m 18s to Saturday 00:00 JST.
    for (const bool stacked : {true, false})
    {
        settings.Widget(BarWidget::EarthTime).design = DesignFrom(BarWidget::EarthTime, stacked ? "time | server" : "time | -server");
        const PopupContent p     = BarPopupContent(BarWidget::EarthTime, state, settings);
        CHECK(Joined(p.title) == "October 8th, 2026 - 11:30:42pm"); // the Pacific coast's date
        CHECK(p.sections.size() == 1 && Lines(p.sections[0]) == (std::vector<std::string>{"Server Time Friday 15:30 JST",
                                                                    "Daily Reset in 8h 29m", "Conquest Tally in 2d 8h"}));
    }
}

TEST(the_performance_widget_shows_frames_a_second_and_its_popup_the_frame_times)
{
    Settings settings;
    settings.Widget(BarWidget::Performance).design = DesignFrom(BarWidget::Performance, "fps |");
    BarState state;
    CHECK(Joined(Content(BarWidget::Performance, state, settings).title) == "-");
    state.frames = FrameReport{1000.0 / 30.0, 120.0};
    const WidgetContent w = Content(BarWidget::Performance, state, settings);
    CHECK(w.shown && w.hasPopup && w.figures && Joined(w.title) == "30 fps" && w.subtitle.empty());
    const PopupContent p = BarPopupContent(BarWidget::Performance, state, settings);
    CHECK(Joined(p.title) == "Performance");
    const auto processor = std::ranges::find(p.sections, std::string("Processor"), &PopupSection::heading);
    CHECK(processor != p.sections.end() &&
          Lines(*processor) == (std::vector<std::string>{"Frame Rate 30 fps", "Frame Time 33.3 ms", "Slowest Frame 120.0 ms"}));
}

TEST(the_performance_widget_puts_each_part_picked_on_one_line_and_reads_only_those)
{
    Settings settings;
    BarState state;
    state.frames     = FrameReport{1000.0 / 30.0, 120.0};
    state.connection = SteadyLink();
    state.memory     = MemoryReport{1532, 2563, 4095};
    WidgetOptions& o = settings.Widget(BarWidget::Performance);
    // By default the rates, the game's meter and PlayOnline's messages, as the Connection widget showed.
    CHECK(Joined(Content(BarWidget::Performance, state, settings).title) == "S 175  R 227  100%");
    o.design = DesignFrom(BarWidget::Performance, "fps received memory |");
    o.memText = true;
    const std::string line = Joined(Content(BarWidget::Performance, state, settings).title);
    CHECK(line.starts_with("30 fps  R 227  Mem ") && line.find("S ") == std::string::npos);
    // Without Show Mem Text, the memory's figures alone.
    o.memText = false;
    const std::string bare = Joined(Content(BarWidget::Performance, state, settings).title);
    std::string unlabeled = line;
    unlabeled.erase(unlabeled.find("Mem "), std::string_view("Mem ").size());
    CHECK_EQ(bare, unlabeled);
    // In the design's order, on either line.
    o.design = DesignFrom(BarWidget::Performance, "received | fps");
    CHECK(Joined(Content(BarWidget::Performance, state, settings).title) == "R 227");
    CHECK(Joined(Content(BarWidget::Performance, state, settings).subtitle) == "30 fps");
    o.design = DesignFrom(BarWidget::Performance, "fps received memory |");
    CHECK(NeedsOf(settings, {}).frames && NeedsOf(settings, {}).connection &&
          NeedsOf(settings, {}).memory && !NeedsOf(settings, {}).cpu);
    o.design = DesignFrom(BarWidget::Performance, "fps |");
    CHECK(!NeedsOf(settings, {}).connection && !NeedsOf(settings, {}).memory);
    // Its popup reads everything.
    const BarNeeds open = NeedsOf(settings, {PanelWidget{BarWidget::Performance}});
    CHECK(open.connection && open.memory && open.cpu && open.linuxxi);
}

TEST(the_performance_widgets_memory_turns_amber_then_red_as_the_space_left_runs_low)
{
    Settings settings;
    settings.Widget(BarWidget::Performance).design = DesignFrom(BarWidget::Performance, "memory |");
    BarState state;
    const auto used = [&](uint32_t leftMb) {
        constexpr uint32_t kCeilingMb = 4095;
        state.memory = MemoryReport{kCeilingMb - leftMb, leftMb, kCeilingMb};
        return Content(BarWidget::Performance, state, settings).title.back();
    };
    CHECK(used(kLowLeftMb).tone == Tone::Normal);
    CHECK(used(kLowLeftMb - 1) == Colored("3,584 MB", kWarningColor)); // 4,095 - 511
    CHECK(used(kCriticalLeftMb - 1) == Colored("3,840 MB", kAlarmColor));
}

TEST(the_job_widget_shows_jobs_and_exp_to_next_or_merits_at_the_cap_over_a_bar_of_either)
{
    Settings settings;
    BarState state;
    CHECK(Joined(Content(BarWidget::Job, state, settings).title) == "-"); // no job: the title screen
    JobSample s;
    s.mainJob = 1, s.mainLevel = 30, s.subJob = 13, s.subLevel = 15;
    s.exp = 4140, s.expNeeded = 7600;
    state.job = JobReport{s, std::nullopt, {{18000.0, 1.0}}};
    const WidgetContent w = Content(BarWidget::Job, state, settings);
    CHECK(w.shown && w.hasPopup && w.figures && Joined(w.title) == "WAR 30 / NIN 15" &&
          Joined(w.subtitle) == "3,460 til next level  ");
    CHECK(w.subtitle.back().bar && std::fabs(w.subtitle.back().bar->done - 4140.0f / 7600.0f) < 1e-6f); // the bar after it
    CHECK(Joined(BarPopupContent(BarWidget::Job, state, settings).title) == "Job and EXP"); // words: the title font
    CHECK(Lines(BarPopupContent(BarWidget::Job, state, settings).sections[0]) ==
          (std::vector<std::string>{"Earned EXP 4,140 / 7,600", "Til Next Level 3,460", "Next Level in 11m 32s",
              "Limit Points 0 / 10,000"})); // 7,600 - 4,140 = 3,460; at 18,000 an hour that is 692 s
    CHECK(Lines(BarPopupContent(BarWidget::Job, state, settings).sections[1]) ==
          (std::vector<std::string>{"EXP Per Hour 14.4k - 21.6k", "Chain -"}));

    s.mainLevel = 75, s.subLevel = 37, s.merits = 7, s.meritsMax = 10, s.limitPoints = 4210;
    state.job = JobReport{s, std::nullopt};
    CHECK(Content(BarWidget::Job, state, settings).subtitle.front().text == "7 merits");
    CHECK(Content(BarWidget::Job, state, settings).subtitle.back().bar->done == 0.421f); // limit points to the next merit
    CHECK(Lines(BarPopupContent(BarWidget::Job, state, settings).sections[0]) ==
          (std::vector<std::string>{"Merits 7 / 10", "Limit Points 4,210 / 10,000",
              "Limit Mode is off, so EXP does not become merits."}));
    CHECK(Lines(BarPopupContent(BarWidget::Job, state, settings).sections[1]) == (std::vector<std::string>{"Per Hour -", "Chain -"}));
}

TEST(the_job_widget_says_one_merit_and_promises_no_merit_without_limit_mode)
{
    Settings settings;
    BarState state;
    JobSample s;
    s.mainJob = 1, s.mainLevel = 75, s.merits = 1, s.meritsMax = 10, s.limitPoints = 100;
    state.job = JobReport{s, std::nullopt, {{5000.0, 1.0}}};
    CHECK(Content(BarWidget::Job, state, settings).subtitle.front().text == "1 merit");
    for (const std::string& line : Lines(BarPopupContent(BarWidget::Job, state, settings).sections[0]))
        CHECK(line.find("Next merit") == std::string::npos); // Limit Mode is off
    state.job->sample.limitMode = true;
    const auto lines = Lines(BarPopupContent(BarWidget::Job, state, settings).sections[0]);
    CHECK(std::any_of(lines.begin(), lines.end(), [](const std::string& l) { return l.find("Next Merit in") == 0; }));
}

// Round 22: "If there are no messages and its the only thing selected for Performance it should just hide itself".
TEST(the_performance_widget_hides_while_messages_alone_are_on_and_none_wait)
{
    Settings settings;
    settings.Widget(BarWidget::Performance).design = DesignFrom(BarWidget::Performance, "messages |");
    BarState state;
    state.connection = SteadyLink();
    const PanelWidget performance{BarWidget::Performance};
    const auto room = [&](std::optional<PanelWidget> settingsShown) {
        return TakesRoom(Content(BarWidget::Performance, state, settings), performance, settingsShown);
    };
    CHECK(!room(std::nullopt));
    state.connection->playOnline = PlayOnlineCounts{0, 0};
    CHECK(!room(std::nullopt) && !room(PanelWidget{BarWidget::Zone}));
    // The user: "since Performance is hidden because of no message, I can't open the edit for it".
    CHECK(room(performance) && Joined(Content(BarWidget::Performance, state, settings).title) == "-");
    state.connection->playOnline = PlayOnlineCounts{0, 2};
    const WidgetContent mail     = Content(BarWidget::Performance, state, settings);
    CHECK(TakesRoom(mail, performance, std::nullopt) && !mail.title.empty());
}

// The card "Allow empty widgets": "If empty, a widget should still be visible in the top panel but its contents
// should be empty." The user, of one linked into a pill: "Always a box."
TEST(a_widget_with_every_part_off_shows_an_empty_box_in_a_pill_too_and_one_with_nothing_to_say_shows_a_dash)
{
    Settings settings;
    settings.Widget(BarWidget::Zone).design = DesignFrom(BarWidget::Zone, "-name -region -nation |");
    BarState state;
    const WidgetContent empty = Content(BarWidget::Zone, state, settings);
    CHECK(TakesRoom(empty, BarWidget::Zone, std::nullopt) && empty.title.empty() && empty.subtitle.empty());
    const PanelWidget clock{BarWidget::EarthTime};
    settings.Widget(BarWidget::Zone).combine = clock;
    CHECK(TakesRoom(Content(BarWidget::Zone, state, settings), clock, std::nullopt));
    // Linked into Performance with Messages alone on and none waiting, it is the pill's one box.
    const PanelWidget performance{BarWidget::Performance};
    settings.Widget(BarWidget::Zone).combine = performance;
    settings.Widget(performance).design      = DesignFrom(BarWidget::Performance, "messages |");
    state.connection                         = SteadyLink();
    CHECK(!TakesRoom(Content(performance, state, settings), performance, std::nullopt));
    CHECK(TakesRoom(Content(BarWidget::Zone, state, settings), performance, std::nullopt));
    settings.Widget(BarWidget::Bags).design = DesignFrom(BarWidget::Bags, "count1 |");
    CHECK(Joined(Content(BarWidget::Bags, state, settings).title) == "-");
    CHECK(TakesRoom(Content(BarWidget::Bags, state, settings), BarWidget::Bags, std::nullopt));
}

TEST(the_performance_widget_shows_the_games_rates_on_one_line_and_turns_amber_then_red)
{
    Settings settings;
    BarState state;
    state.connection = SteadyLink();
    WidgetContent w  = Content(BarWidget::Performance, state, settings);
    CHECK(w.shown && w.hasPopup && w.figures && Joined(w.title) == "S 175  R 227  100%" && w.subtitle.empty());
    CHECK(w.title[1] == Text("175"));

    state.connection->silence = 3.0;
    w = Content(BarWidget::Performance, state, settings);
    CHECK(w.title[1] == Text("175")); // the game's counters still see data arrive
    state.connection->counters->received = 0;
    w = Content(BarWidget::Performance, state, settings);
    CHECK(w.title[1] == Colored("175", kWarningColor) && w.title[3] == Colored("0", kWarningColor));

    state.connection->silence          = 13.0;
    state.connection->counters->health = 94;
    w = Content(BarWidget::Performance, state, settings);
    CHECK(w.title[1] == Colored("175", kAlarmColor) && w.subtitle.empty());

    state.connection->counters.reset(); // the chain could not be read
    state.connection->silence = 0.3;
    CHECK(Joined(Content(BarWidget::Performance, state, settings).title) == "S -  R -");
}

TEST(the_performance_popup_gives_the_rates_last_data_and_session_totals)
{
    Settings settings;
    BarState state;
    state.connection     = SteadyLink();
    const PopupContent p = BarPopupContent(BarWidget::Performance, state, settings);
    CHECK(Joined(p.title) == "Performance" && p.sections.size() == 2 && p.sections[0].heading == "Connection");
    // Short lines only: no sentence on where S and R come from (the menu tip says it).
    CHECK(Lines(p.sections[0]) ==
          (std::vector<std::string>{"Sent 175 B/s", "Received 227 B/s", "Last Server Data 1s"})); // 0.3 s, rounded up
    CHECK(p.sections[0].rows[2] == Labeled("Last Server Data", Text("1s")));
    CHECK(p.sections[1].heading == "This Session");
    CHECK(Lines(p.sections[1]) == (std::vector<std::string>{"Sent 1.2 MB", "Received 34.5 KB", "Over 1h 12m"}));
}

TEST(the_performance_popup_colors_the_last_server_data_as_the_bar_and_names_the_meter_only_under_100)
{
    Settings settings;
    BarState state;
    state.connection          = SteadyLink();
    state.connection->silence = 17.4;
    state.connection->counters->received = 0;
    PopupContent p            = BarPopupContent(BarWidget::Performance, state, settings);
    CHECK(p.sections[0].rows[2] ==
          Line(Cell(ListOf(Colored("Last Server Data ", kWarningColor), Colored("18s", kWarningColor)))));
    CHECK(p.sections[0].rows.size() == 3); // the meter is still full

    state.connection->counters->health = 94;
    p = BarPopupContent(BarWidget::Performance, state, settings);
    CHECK(p.sections[0].rows[2] ==
          Line(Cell(ListOf(Colored("Last Server Data ", kAlarmColor), Colored("18s", kAlarmColor)))));
    CHECK(Lines(p.sections[0]).back() == "The game's own meter is at 94%: it falls once 10 s pass without server data.");

    state.connection->zoning = true; // no color while zoning; the meter line stays while the meter is under 100
    p = BarPopupContent(BarWidget::Performance, state, settings);
    CHECK(p.sections[0].rows[2] == Labeled("Last Server Data", Text("18s")) && p.sections[0].rows.size() == 4);
}

TEST(the_party_widget_counts_members_and_shows_the_lowest_hp_and_mp_in_your_zone)
{
    Settings settings;
    settings.Widget(BarWidget::Party).on = true;
    BarState state;
    state.party           = FourMembers();
    const WidgetContent w = Content(BarWidget::Party, state, settings);
    CHECK(w.shown && w.hasPopup && w.figures && Joined(w.title) == "Party 4" &&
          Joined(w.subtitle) == "HP 42% \xC2\xB7 MP 18%");
    CHECK(w.subtitle[1] == Colored("42%", kWarningColor) && w.subtitle[4] == Colored("18%", kAlarmColor));

    state.party[1] = PartyMember{"Samurai", 12, 75, 1, 37, 1500, 0, 0, 100, 0, 103, true};
    state.party[2].reset();
    state.party[3].reset();
    CHECK(Joined(Content(BarWidget::Party, state, settings).subtitle) == "HP 90%"); // no MP among them

    state.party[1].reset();
    const WidgetContent solo = Content(BarWidget::Party, state, settings);
    CHECK(Joined(solo.title) == "Solo" && solo.subtitle.empty() && solo.hasPopup);
}

namespace
{
    // Each pressable cell of a pop-out, row by row.
    std::vector<std::vector<std::string>> Presses(const PopupContent& p)
    {
        std::vector<std::vector<std::string>> rows;
        for (const PopupSection& section : p.sections)
            for (const PopupRow& row : section.rows)
            {
                std::vector<std::string> presses;
                for (const PopupCell& cell : row.cells)
                    if (!cell.press.empty()) presses.push_back(cell.press);
                if (!presses.empty()) rows.push_back(std::move(presses));
            }
        return rows;
    }
}

TEST(solo_the_party_popup_lists_you_alone_and_offers_invite_only_with_a_target)
{
    Settings settings;
    BarState state;
    state.party[0]       = FourMembers()[0];
    state.partyLeads     = false; // the game may not mark you as leading a party of one
    const PopupContent p = BarPopupContent(BarWidget::Party, state, settings);
    CHECK(p.sections[0].rows[0].cells.size() == 10); // the headings, then your row
    CHECK(CellText(p.sections[0].rows[0].cells[5]) == "Tanyrus");
    CHECK(p.sections.size() == 1 && Presses(p).empty());
    const ActorInfo goblin  = Goblin();
    state.target            = &goblin;
    const PopupContent with = BarPopupContent(BarWidget::Party, state, settings);
    CHECK(with.sections.size() == 2 && with.sections[1].card == CardKind::PartyControls);
    CHECK(Presses(with) == std::vector<std::vector<std::string>>{{kPartyInvitePress}});
}

TEST(the_party_popups_controls_are_leave_for_a_member_and_for_the_leader_all_four_with_a_target)
{
    Settings settings;
    BarState state;
    state.party            = FourMembers();
    const ActorInfo goblin = Goblin();
    const std::vector<std::vector<std::string>> leave{{kPartyLeavePress}};
    CHECK(Presses(BarPopupContent(BarWidget::Party, state, settings)) == leave);
    state.target = &goblin;
    CHECK(Presses(BarPopupContent(BarWidget::Party, state, settings)) == leave);
    state.partyLeads = true;
    const PopupContent p = BarPopupContent(BarWidget::Party, state, settings);
    CHECK(Presses(p) == (std::vector<std::vector<std::string>>{
                            {kPartyInvitePress, kPartyLeavePress}, {kPartyLeaderPress, kPartyDisbandPress}}));
    CHECK(p.sections.size() == 2 && p.sections[1].card == CardKind::PartyControls && p.sections[1].heading.empty());
    for (const PopupRow& row : p.sections[0].rows)
        for (const PopupCell& cell : row.cells)
            CHECK(cell.press.empty());
    state.target = nullptr;
    CHECK(Presses(BarPopupContent(BarWidget::Party, state, settings)) ==
          (std::vector<std::vector<std::string>>{{kPartyLeavePress, kPartyDisbandPress}}));
}

TEST(a_party_control_waiting_for_its_second_press_reads_differently)
{
    Settings settings;
    BarState state;
    state.party             = FourMembers();
    state.partyLeads        = true;
    const ActorInfo goblin  = Goblin();
    state.target            = &goblin;
    const PopupContent was  = BarPopupContent(BarWidget::Party, state, settings);
    state.partyArmed        = kPartyDisbandPress;
    const PopupContent now  = BarPopupContent(BarWidget::Party, state, settings);
    const PopupCell& before = was.sections[1].rows[1].cells[1];
    const PopupCell& after  = now.sections[1].rows[1].cells[1];
    CHECK(after.press == before.press && after.text != before.text);
    CHECK(now.sections[1].rows[0].cells == was.sections[1].rows[0].cells &&
          now.sections[1].rows[1].cells[0] == was.sections[1].rows[1].cells[0]);
}

TEST(the_party_popup_is_as_wide_while_a_control_waits_as_before)
{
    // A small party: its members' card is narrower than two buttons that read the question.
    Settings settings;
    BarState state;
    state.party[0]   = PartyMember{"Abc", 1, 1, 0, 0, 30, 0, 0, 100, 0, 103, true, 30, 0};
    state.party[1]   = PartyMember{"Xyz", 1, 1, 0, 0, 0, 0, 0, 0, 0, 50, false};
    state.partyLeads = true;
    const BarMetrics m = MetricsFor(36, BarShape::Pills);
    const auto measure = [](const Span& span, PopupFont) {
        return TextSize{8.0f * static_cast<float>(span.text.size()), 18.0f, 5.0f, 17.0f};
    };
    const float before = LayoutPopup(BarPopupContent(BarWidget::Party, state, settings), m, false, measure, 1000.0f).width;
    state.partyArmed   = kPartyDisbandPress;
    const PopupContent armed = BarPopupContent(BarWidget::Party, state, settings);
    CHECK(Presses(armed) == (std::vector<std::vector<std::string>>{{kPartyLeavePress, kPartyDisbandPress}}));
    CHECK_EQ(LayoutPopup(armed, m, false, measure, 1000.0f).width, before);
}

TEST(a_card_shows_only_while_a_shown_pop_out_holds_it)
{
    Settings settings;
    CHECK(!CardShows(settings, {}, CardKind::PartyControls));
    settings.Widget(BarWidget::Party).on = true;
    CHECK(CardShows(settings, {BarWidget::Party}, CardKind::PartyControls));
    CHECK(!CardShows(settings, {BarWidget::Job}, CardKind::PartyControls));
    const PanelWidget made      = *CreateWidget(settings);
    settings.Widget(made).popup = PopupDesign{{{CardKind::PartyMembers}}};
    CHECK(!CardShows(settings, {made}, CardKind::PartyControls));
    settings.Widget(made).popup = PopupDesign{{{CardKind::PartyMembers}, {CardKind::PartyControls}}};
    CHECK(CardShows(settings, {made}, CardKind::PartyControls));
    CHECK(!CardShows(settings, {}, CardKind::PartyControls));
}

TEST(the_target_is_read_while_a_shown_pop_out_holds_the_party_controls)
{
    Settings settings;
    for (int w = 0; w < kBarWidgetCount; ++w)
        settings.Widget(static_cast<BarWidget>(w)).on = false;
    const PanelWidget made      = *CreateWidget(settings);
    settings.Widget(made).popup = PopupDesign{{{CardKind::PartyControls}}};
    CHECK(!NeedsOf(settings, {}).target);
    CHECK(NeedsOf(settings, {made}).target);
    settings.Widget(made).popup = PopupDesign{{{CardKind::PartyMembers}}};
    CHECK(!NeedsOf(settings, {made}).target);
}

TEST(the_party_popup_lists_each_member_here_and_gives_one_elsewhere_a_row_of_its_own)
{
    Settings settings;
    BarState state;
    state.party          = FourMembers();
    const PopupContent p = BarPopupContent(BarWidget::Party, state, settings);
    CHECK(Joined(p.title) == "Party" && p.sections[0].rows.size() == 2); // the grid, the member away
    const PopupRow& grid = p.sections[0].rows[0];
    CHECK(grid.kind == RowKind::Grid && grid.columns == 5 && grid.cells.size() == 20); // a heading row, then three
    CHECK(CellText(grid.cells[0]) == "Name" && CellText(grid.cells[1]) == "Job & Level");
    CHECK(CellText(grid.cells[2]) == "HP" && CellText(grid.cells[4]) == "TP");
    CHECK(CellText(grid.cells[5]) == "Tanyrus" && CellText(grid.cells[6]) == "WAR 75 / NIN 37");
    CHECK(CellText(grid.cells[7]) == "1,800/2,000");
    CHECK(grid.cells[8].text == ListOf(Text("-", Tone::Dim)));          // a warrior has no MP
    CHECK(grid.cells[9].text == ListOf(Colored("1,200", kReadyColor))); // TP enough for a weapon skill
    CHECK(grid.cells[12].text == ListOf(Colored("520/1,238", kWarningColor))); // the healer's HP at 42%
    CHECK(grid.cells[13].text == ListOf(Colored("180/1,000", kAlarmColor)));   // and MP at 18%
    CHECK(CellText(grid.cells[15]) == "Redmage" && CellText(grid.cells[17]) == "1,000"); // no max known yet
    // The member elsewhere: their name, and their zone against the card's right edge, after the grid, their stale
    // figures left out.
    const PopupRow& away = p.sections[0].rows[1];
    CHECK(away.kind == RowKind::Pair && away.cells.size() == 2);
    CHECK(away.cells[0].text == ListOf(Text("Away")) &&
          away.cells[1].text == ListOf(Text("Aht Urhgan Whitegate", Tone::Dim)));
}

TEST(a_member_zoning_or_in_another_zone_never_counts_toward_the_lowest_figures)
{
    Settings settings;
    settings.Widget(BarWidget::Party).on = true;
    BarState state;
    state.party[0] = PartyMember{"Tanyrus", 4, 75, 3, 37, 1800, 900, 0, 80, 70, 103, true};
    state.party[1] = PartyMember{"Zoning", 3, 75, 4, 37, 0, 0, 0, 0, 0, 0, false};
    state.party[2] = PartyMember{"Away", 3, 75, 4, 37, 10, 10, 0, 1, 1, 50, false};
    const WidgetContent w = Content(BarWidget::Party, state, settings);
    CHECK(Joined(w.title) == "Party 3" && Joined(w.subtitle) == "HP 80% \xC2\xB7 MP 70%");
    PopupContent popup     = BarPopupContent(BarWidget::Party, state, settings);
    const PopupRow& zoning = popup.sections[0].rows[1];
    CHECK(zoning.cells[0].text == ListOf(Text("Zoning")) && zoning.cells[1].text == ListOf(Text("Zoning", Tone::Dim)));
    state.party[1]->zone = 9999; // a zone the tables lack
    popup = BarPopupContent(BarWidget::Party, state, settings);
    const PopupRow& unknown = popup.sections[0].rows[1];
    CHECK(unknown.cells[1].text == ListOf(Text("Zone 9999", Tone::Dim)));
}

TEST(a_dead_member_counts_and_turns_the_face_red)
{
    Settings settings;
    settings.Widget(BarWidget::Party).on = true;
    BarState state;
    state.party[0] = PartyMember{"Tanyrus", 4, 75, 3, 37, 1800, 900, 0, 80, 70, 103, true};
    state.party[1] = PartyMember{"Dead", 1, 75, 0, 0, 0, 0, 0, 0, 0, 103, true};
    const WidgetContent w = Content(BarWidget::Party, state, settings);
    CHECK(Joined(w.subtitle) == "HP 0% \xC2\xB7 MP 70%" && w.subtitle[1] == Colored("0%", kAlarmColor));
}

TEST(the_figures_turn_amber_below_half_and_red_below_a_quarter)
{
    Settings settings;
    settings.Widget(BarWidget::Party).on = true;
    BarState state;
    state.party[0] = PartyMember{"Tanyrus", 4, 75, 3, 37, 1, 1, 0, 50, 25, 103, true};
    state.party[1] = PartyMember{"Other", 4, 75, 3, 37, 1, 1, 0, 100, 100, 103, true};
    WidgetContent w = Content(BarWidget::Party, state, settings);
    CHECK(w.subtitle[1] == Text("50%") && w.subtitle[4] == Colored("25%", kWarningColor));
    state.party[0]->hpPercent = 49, state.party[0]->mpPercent = 24;
    w = Content(BarWidget::Party, state, settings);
    CHECK(w.subtitle[1] == Colored("49%", kWarningColor) && w.subtitle[4] == Colored("24%", kAlarmColor));
}

TEST(a_party_with_everyone_else_away_shows_only_your_own_figures)
{
    Settings settings;
    settings.Widget(BarWidget::Party).on = true;
    BarState state;
    state.party[0] = PartyMember{"Tanyrus", 1, 75, 13, 37, 1800, 0, 0, 90, 0, 103, true};
    state.party[1] = PartyMember{"Away", 4, 75, 3, 37, 100, 50, 0, 10, 5, 50, false};
    const WidgetContent w = Content(BarWidget::Party, state, settings);
    CHECK(Joined(w.title) == "Party 2" && Joined(w.subtitle) == "HP 90%");
}

TEST(a_member_whose_data_has_not_arrived_is_left_out_of_the_lowest_and_shows_dashes)
{
    Settings settings;
    settings.Widget(BarWidget::Party).on = true;
    BarState state;
    state.party[0] = PartyMember{"Tanyrus", 4, 75, 3, 37, 1800, 900, 0, 80, 70, 103, true};
    state.party[1] = PartyMember{"New", 0, 0, 0, 0, 0, 0, 0, 0, 0, 103, true}; // no job yet
    const WidgetContent w = Content(BarWidget::Party, state, settings);
    CHECK(Joined(w.title) == "Party 2" && Joined(w.subtitle) == "HP 80% \xC2\xB7 MP 70%");
    const PopupContent p = BarPopupContent(BarWidget::Party, state, settings);
    const PopupRow& grid = p.sections[0].rows[0];
    CHECK(grid.cells.size() == 15 && CellText(grid.cells[10]) == "New");
    for (int c = 11; c < 15; ++c)
        CHECK(grid.cells[c].text == ListOf(Text("-", Tone::Dim)));
}

TEST(a_checked_player_shows_their_jobs_and_a_popup_of_the_check)
{
    Settings settings;
    BarState state;
    ActorInfo player;
    player.kind     = EntityKind::Player;
    player.serverId = 0x01006A2B;
    std::snprintf(player.name, sizeof(player.name), "%s", "Tanyrus");
    state.target    = &player;
    WidgetContent w = Content(BarWidget::Target, state, settings);
    CHECK(Joined(w.title) == "Tanyrus" && w.subtitle.empty() && !w.hasPopup); // never checked: as before
    PlayerCheck check{InspectGeneral{0x01006A2B, 0x410, "Phoenix", 1, 13, 75, 37, 0}, InspectMessage{"Tanyrus", 206}};
    state.targetCheck = check;
    w = Content(BarWidget::Target, state, settings);
    CHECK(Joined(w.subtitle) == "WAR 75 / NIN 37" && w.hasPopup);
    CHECK(Lines(BarPopupContent(BarWidget::Target, state, settings).sections[0]) ==
          (std::vector<std::string>{"Jobs WAR 75 / NIN 37", "Linkshell Phoenix", "Title New Adventurer",
              "As of Your Check"}));
    check.general.masterLevel = 5;
    check.general.linkshell.clear();
    state.targetCheck = check;
    CHECK(Lines(BarPopupContent(BarWidget::Target, state, settings).sections[0]) ==
          (std::vector<std::string>{"Jobs WAR 75 / NIN 37", "Master Level 5", "Title New Adventurer",
              "As of Your Check"}));
    check.general.mainJob = check.general.subJob = check.general.mainLevel = check.general.subLevel = 0;
    state.targetCheck = check; // anonymous
    CHECK(Joined(Content(BarWidget::Target, state, settings).subtitle) == "? ? ?");
}

TEST(a_checked_players_title_shows_its_number_when_the_list_lacks_it_and_not_at_all_when_none)
{
    Settings settings;
    BarState state;
    ActorInfo player;
    player.kind     = EntityKind::Player;
    player.serverId = 0x01006A2B;
    state.target    = &player;
    state.targetCheck = PlayerCheck{InspectGeneral{0x01006A2B, 0x410, "", 1, 13, 75, 37, 0}, InspectMessage{"", 99999}};
    CHECK(Lines(BarPopupContent(BarWidget::Target, state, settings).sections[0]) ==
          (std::vector<std::string>{"Jobs WAR 75 / NIN 37", "Title #99999", "As of Your Check"}));
    state.targetCheck->message.title = 0;
    CHECK(Lines(BarPopupContent(BarWidget::Target, state, settings).sections[0]) ==
          (std::vector<std::string>{"Jobs WAR 75 / NIN 37", "As of Your Check"}));
}

TEST(the_status_timers_widget_shows_its_pins_and_reads_your_statuses_only_while_shown)
{
    Settings settings;
    BarState state;
    state.statuses = {ActiveStatus{kSignetEffect, 6130.0}};
    CHECK(!NeedsOf(settings, {}).statuses); // off on a new install
    settings.Widget(BarWidget::StatusTimers).on = true;
    CHECK(NeedsOf(settings, {}).statuses); // Signet is pinned
    settings.statusPins.clear();
    CHECK(!NeedsOf(settings, {}).statuses); // nothing pinned to show
    CHECK(NeedsOf(settings, {PanelWidget{BarWidget::StatusTimers}}).statuses);
    settings.statusPins = {kSignetEffect};
    // Its icon, then its name, as new.
    const WidgetContent shown = Content(BarWidget::StatusTimers, state, settings);
    CHECK(shown.title[0].status && shown.title[0].status->id == kSignetEffect && Joined(shown.title) == " Signet 1h 42m");
    // Its popup's favorites are the settings', Signet and Sanction on a new install.
    const PopupContent p = BarPopupContent(BarWidget::StatusTimers, state, settings);
    CHECK(Joined(p.sections[0].rows[0].cells[2].text) == "Signet" && Joined(p.sections[0].rows[0].cells[6].text) == "Sanction");
}

TEST(each_status_timers_copy_and_its_pop_out_draw_the_status_icons_on_its_own_background_switch)
{
    Settings settings;
    BarState state;
    state.statuses = {ActiveStatus{kSignetEffect, 6130.0}};
    const PanelWidget first{BarWidget::StatusTimers};
    settings.Widget(first).on = true;
    const PanelWidget second = *CloneWidget(settings, first);
    settings.Widget(second).statusBackground = true;
    settings.statusIcons = 2;
    for (const PanelWidget w : {first, second})
    {
        const StatusMark mark{kSignetEffect, 2, w == second};
        CHECK(Content(w, state, settings).title[0].status == mark);
        CHECK(BarPopupContent(w, state, settings).sections[0].rows[0].cells[2].status == mark);
    }
}

TEST(a_statuss_star_and_pin_add_it_and_take_it_off_and_its_star_takes_its_pin_too)
{
    Settings s;
    CHECK((s.statusPins == std::vector<uint16_t>{kSignetEffect})); // Signet is pinned on a new install
    const auto press = [&](const char* kind, uint16_t id) {
        return ApplyPopupPress(s, std::string(kind) + std::to_string(id), Nation::None);
    };
    CHECK(press(kStatusFavoritePress, 40));
    CHECK((s.statusFavorites == std::vector<uint16_t>{kSignetEffect, kSanctionEffect, 40}));
    CHECK(press(kStatusPinPress, 40));
    CHECK((s.statusPins == std::vector<uint16_t>{kSignetEffect, 40}));
    CHECK(press(kStatusPinPress, kSignetEffect));
    CHECK((s.statusPins == std::vector<uint16_t>{40}));
    // The last pin comes off as any other, by its pin or by its star.
    CHECK(press(kStatusPinPress, 40) && s.statusPins.empty());
    CHECK(press(kStatusPinPress, 40));
    CHECK(press(kStatusFavoritePress, 40));
    CHECK((s.statusFavorites == std::vector<uint16_t>{kSignetEffect, kSanctionEffect}) && s.statusPins.empty());
    for (const char* bad : {"status favorite ", "status favorite 4x", "status pin 65000", "status pin 99999999"})
        CHECK(!ApplyPopupPress(s, bad, Nation::None));
}

TEST(a_new_pin_takes_its_place_in_every_status_timers_copy_and_an_unpinned_one_keeps_its_own)
{
    Settings s;
    const PanelWidget first{BarWidget::StatusTimers};
    const PanelWidget second = *CloneWidget(s, first);
    s.Widget(first).pinDesign  = {std::vector<uint16_t>{kSignetEffect}, {}};
    s.Widget(second).pinDesign = {std::vector<uint16_t>{}, {kSignetEffect}};
    const auto press = [&](uint16_t id) { return ApplyPopupPress(s, std::string(kStatusPinPress) + std::to_string(id), Nation::None); };
    CHECK(press(40));
    CHECK((s.Widget(first).pinDesign == StatusDesign{std::vector<uint16_t>{kSignetEffect}, {40}}));
    CHECK((s.Widget(second).pinDesign == StatusDesign{std::vector<uint16_t>{40}, {kSignetEffect}}));
    // Unpinned, it stays in each design, so its next pin finds it where it was moved.
    CHECK(MoveStatus(s.Widget(first).pinDesign, 40, 0, kSignetEffect));
    CHECK(press(40) && (s.statusPins == std::vector<uint16_t>{kSignetEffect}));
    CHECK(press(40));
    CHECK((s.Widget(first).pinDesign == StatusDesign{std::vector<uint16_t>{40, kSignetEffect}, {}}));
    CHECK((s.Widget(second).pinDesign == StatusDesign{std::vector<uint16_t>{40}, {kSignetEffect}}));
    // A pin a copy's design lacks keeps the place it showed at when another goes.
    s.statusPins = {kSignetEffect, 40, 33};
    s.Widget(second).pinDesign = {};
    CHECK(press(kSignetEffect));
    CHECK((s.Widget(second).pinDesign == StatusDesign{std::vector<uint16_t>{kSignetEffect, 33}, {40}}));
    // There is no most there can be.
    s.statusPins = {kSignetEffect, 40, 33, 41, 42, 43};
    CHECK(press(116) && s.statusPins.size() == 7);
}

TEST(the_status_timers_widget_shows_each_pinned_status_where_its_design_puts_it)
{
    Settings settings;
    BarState state;
    state.statuses = {{40, 1800.0}, {33, 90.0}};
    settings.Widget(BarWidget::StatusTimers).on            = true;
    settings.Widget(BarWidget::StatusTimers).statusDisplay = StatusDisplay::Name;
    settings.statusPins = {40, 33, kSignetEffect};
    // Placed as pinned, the line with fewer pins first: Protect and Signet over Haste.
    WidgetContent w = Content(BarWidget::StatusTimers, state, settings);
    CHECK(Joined(w.title) == "Protect 30m 0s  Signet -" && Joined(w.subtitle) == "Haste 1m 30s");
    // Its design decides, and a status in it that is not pinned takes no room.
    settings.Widget(BarWidget::StatusTimers).pinDesign = {std::vector<uint16_t>{33, 41}, {kSignetEffect, 40}};
    w = Content(BarWidget::StatusTimers, state, settings);
    CHECK(Joined(w.title) == "Haste 1m 30s" && Joined(w.subtitle) == "Signet -  Protect 30m 0s");
    // Every pin shows, past the six Pinned Status buttons there were.
    settings.statusPins = {40, 33, kSignetEffect, 41, 42, 43, 116};
    w = Content(BarWidget::StatusTimers, state, settings);
    CHECK(Joined(w.title) == "Haste 1m 30s  Shell -  Regen -  Phalanx -" &&
          Joined(w.subtitle) == "Signet -  Protect 30m 0s  Refresh -");
    // A second line alone draws as the first.
    settings.statusPins = {kSignetEffect};
    CHECK(Joined(Content(BarWidget::StatusTimers, state, settings).title) == "Signet -");
    // Its Timer Format writes each time left.
    settings.statusPins = {40, 33};
    settings.Widget(BarWidget::StatusTimers).timerFormat = TimerFormat::Short;
    w = Content(BarWidget::StatusTimers, state, settings);
    CHECK(Joined(w.title) == "Haste 1.5m" && Joined(w.subtitle) == "Protect 30m");
    // None pinned: an empty box.
    settings.statusPins.clear();
    w = Content(BarWidget::StatusTimers, state, settings);
    CHECK(w.title.empty() && w.subtitle.empty() && TakesRoom(w, BarWidget::StatusTimers, std::nullopt));
    // In a pill too.
    settings.Widget(BarWidget::StatusTimers).combine = PanelWidget{BarWidget::EarthTime};
    CHECK(TakesRoom(Content(BarWidget::StatusTimers, state, settings), BarWidget::EarthTime, std::nullopt));
}

TEST(active_statuses_only_shows_a_pinned_status_on_the_widget_only_while_you_have_it)
{
    Settings settings;
    BarState state;
    state.statuses = {{40, 1800.0}, {33, 90.0}};
    WidgetOptions& o    = settings.Widget(BarWidget::StatusTimers);
    o.on                = true;
    o.statusDisplay     = StatusDisplay::Name;
    o.statusActiveOnly  = true;
    settings.statusPins = {40, 33, kSignetEffect};
    WidgetContent w = Content(BarWidget::StatusTimers, state, settings);
    CHECK(Joined(w.title) == "Protect 30m 0s" && Joined(w.subtitle) == "Haste 1m 30s");
    // A top line of statuses you do not have: the second line draws as the first.
    o.pinDesign = {std::vector<uint16_t>{kSignetEffect}, {40, 33}};
    w = Content(BarWidget::StatusTimers, state, settings);
    CHECK(Joined(w.title) == "Protect 30m 0s  Haste 1m 30s" && w.subtitle.empty());
    // A created widget's Pinned Status buttons follow the first copy's switch.
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "statusTimers.pin3 statusTimers.pin1");
    CHECK(Joined(Content(made, state, settings).title) == "Protect 30m 0s");
    // None active: the empty box, and its pop-out still lists Signet among the favorites.
    state.statuses.clear();
    w = Content(BarWidget::StatusTimers, state, settings);
    CHECK(w.title.empty() && w.subtitle.empty() && TakesRoom(w, BarWidget::StatusTimers, std::nullopt));
    const PopupContent popup = PanelPopupContent(BarWidget::StatusTimers, state, settings);
    CHECK(std::ranges::any_of(popup.sections[0].rows[0].cells, [](const PopupCell& cell) { return Joined(cell.text) == "Signet"; }));
}

TEST(a_created_widget_borrows_the_pinned_statuses_by_the_order_they_were_pinned)
{
    Settings settings;
    BarState state;
    state.statuses = {{40, 1800.0}, {33, 90.0}};
    settings.Widget(BarWidget::StatusTimers).statusDisplay = StatusDisplay::Name;
    settings.statusPins = {40, 33};
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "statusTimers.pin2 statusTimers.pin3 | statusTimers.pin1");
    const WidgetContent w = Content(made, state, settings);
    CHECK(Joined(w.title) == "Haste 1m 30s" && Joined(w.subtitle) == "Protect 30m 0s");
}

TEST(a_widgets_clone_and_remove_presses_clone_it_or_take_the_copy_off_and_name_whose_settings_show_next)
{
    Settings s;
    const PanelWidget zone{BarWidget::Zone};
    const PopupContent first = PanelPopupContent(zone, BarState{}, s);
    CHECK(first.removePress.empty() && !first.clonePress.empty()); // the first copy is never taken off
    const std::optional<PanelWidget> copy = ApplyWidgetPress(s, first.clonePress);
    CHECK(copy && copy->kind == BarWidget::Zone && copy->copy == 1 && Placed(s.barSections, *copy) && s.Widget(*copy).on);
    const PopupContent second = PanelPopupContent(*copy, BarState{}, s);
    CHECK(ApplyWidgetPress(s, second.removePress) == zone && !Placed(s.barSections, *copy));
    CHECK(!ApplyWidgetPress(s, "widget remove 999") && !ApplyWidgetPress(s, "widget clone x") && !ApplyWidgetPress(s, "status pin 40"));
    // The game's help has no copies.
    CHECK(PanelPopupContent(BarWidget::GameHelp, BarState{}, s).clonePress.empty());
}

TEST(the_currency_popup_lists_your_favorites_then_every_currency_by_amount_or_by_name)
{
    // A grid's lines, its cells' texts a space apart.
    const auto gridLines = [](const PopupRow& grid) {
        std::vector<std::string> lines;
        for (size_t i = 0; i < grid.cells.size(); i += static_cast<size_t>(grid.columns))
        {
            std::string line;
            for (size_t c = i; c < i + static_cast<size_t>(grid.columns); ++c)
                if (const std::string text = Joined(grid.cells[c].text); !text.empty()) line += (line.empty() ? "" : " ") + text;
            lines.push_back(line);
        }
        return lines;
    };
    Settings settings;
    BarState state;
    state.gil    = 4751;
    state.nation = Nation::Bastok;
    PopupContent p = BarPopupContent(BarWidget::Currency, state, settings);
    CHECK(Joined(p.title) == "Currencies" && p.sections.size() == 2 && p.sections[0].heading == "Favorites");
    // By default gil and your nation's conquest points, each starred; a star's press takes it off.
    const PopupRow& top = p.sections[0].rows[0];
    CHECK((gridLines(top) == std::vector<std::string>{"Gil 4,751", "Conquest Points (Bastok) -"}));
    CHECK(top.cells[0].icon == Icon::Star && top.cells[0].press == "favorite gil" && top.cells[3].align == Align::Right);
    // Each currency's picture in a column of its own after its star: gil's, a nation's crest.
    CHECK(top.columns == 4 && top.cells[1].icon == Icon::Gil && top.cells[1].text.empty() && top.cells[5].picture == GamePicture::BastokCrest);
    // In a socket that scrolls, as All Currencies' are, their amounts at its right.
    CHECK(top.nested && top.scroll == "Favorites" && top.spread);
    const PopupSection& all = p.sections[1];
    CHECK(all.tabs.size() == 2 && all.tabs[0].name.text == "By Amount" && all.tabs[1].name.text == "Alphabetically");
    CHECK((Lines(all) == std::vector<std::string>{"Their amounts show once the server sends them."}));
    const int notes = *CurrencyOfKey("allied_notes"), sparks = *CurrencyOfKey("sparks");
    for (std::optional<uint32_t>& amount : state.currencies)
        amount = 0; // the server sent them all, most at none
    state.currencies[notes]  = 12000;
    state.currencies[sparks] = 350;
    p = BarPopupContent(BarWidget::Currency, state, settings);
    // Most first, those held alike by name; every currency is listed, unstarred unless a favorite.
    const PopupRow& byAmount = p.sections[1].tabs[0].rows[0];
    std::vector<std::string> lines = gridLines(byAmount);
    CHECK(lines.size() == static_cast<size_t>(kCurrencyCount) && byAmount.nested && !byAmount.scroll.empty());
    CHECK((std::vector<std::string>(lines.begin(), lines.begin() + 4) ==
           std::vector<std::string>{"Allied Notes 12,000", "Gil 4,751", "Sparks of Eminence 350", "Ancient Beastcoins 0"}));
    CHECK(byAmount.cells[0].icon == Icon::StarEmpty && byAmount.cells[4].icon == Icon::Star); // Gil's
    CHECK(byAmount.spread && byAmount.cells[5].icon == Icon::Gil);
    // A currency with no picture leaves its place in the column empty.
    CHECK(byAmount.cells[1] == PopupCell{});
    const auto row = std::ranges::find_if(byAmount.cells, [](const PopupCell& c) { return Joined(c.text) == "Beastmen's Seals"; });
    CHECK(row != byAmount.cells.end() && (row - 1)->item == 1126); // the Beastmen's Seal item, by item_basic.sql
    const std::map<std::string, std::string> picked{{"All Currencies", "Alphabetically"}};
    state.pickedTabs = &picked;
    p = BarPopupContent(BarWidget::Currency, state, settings);
    CHECK(p.sections[1].tab == 1);
    lines = gridLines(p.sections[1].tabs[1].rows[0]);
    CHECK(lines[0] == "Allied Notes 12,000" && lines[1] == "Ancient Beastcoins 0");
}

TEST(a_currencys_star_adds_it_to_the_favorites_and_takes_it_off)
{
    Settings s;
    CHECK(ApplyPopupPress(s, "favorite sparks", Nation::Bastok));
    CHECK((s.currencyFavorites == std::vector<std::string>{"gil", "cp_bastok", "sparks"}));
    CHECK(ApplyPopupPress(s, "favorite cp_bastok", Nation::Bastok));
    CHECK((s.currencyFavorites == std::vector<std::string>{"gil", "sparks"}));
    CHECK(!ApplyPopupPress(s, "favorite nothing", Nation::Bastok) && !ApplyPopupPress(s, "something else", Nation::Bastok));
    CHECK((s.currencyFavorites == std::vector<std::string>{"gil", "sparks"}));
    // Before your nation is known, its points stay yours, whichever nation that turns out to be.
    Settings early;
    CHECK(ApplyPopupPress(early, "favorite sparks", Nation::None));
    CHECK((early.currencyFavorites == std::vector<std::string>{"gil", kYourConquestPoints, "sparks"}));
}

TEST(the_currency_widget_shows_two_currencies_and_your_nations_points_without_its_name)
{
    Settings settings;
    BarState state;
    state.gil    = 4751;
    state.nation = Nation::Bastok;
    WidgetOptions& o = settings.Widget(BarWidget::Currency);
    CHECK(o.currency == kGilCurrency && o.secondCurrency == kYourConquestCurrency);
    o.design        = DesignFrom(BarWidget::Currency, "amount1 name1 | amount2 name2");
    WidgetContent w = Content(BarWidget::Currency, state, settings);
    CHECK(Joined(w.title) == "4,751  Gil" && Joined(w.subtitle) == "-  Conquest Points"); // not sent yet
    for (std::optional<uint32_t>& amount : state.currencies)
        amount = 0; // the server sent them all, most at none
    state.currencies[*CurrencyOfKey("cp_bastok")] = 350;
    CHECK(Joined(Content(BarWidget::Currency, state, settings).subtitle) == "350  Conquest Points");
    o.secondCurrency = *CurrencyOfKey("cp_sandoria");
    CHECK(Joined(Content(BarWidget::Currency, state, settings).subtitle) == "0  Conquest Points (San d'Oria)");
    // Gil's picture leads whatever the currencies are.
    const int notes = *CurrencyOfKey("allied_notes");
    o.currency      = notes;
    state.currencies[notes] = 12000;
    w = Content(BarWidget::Currency, state, settings);
    CHECK(LeadsWithGil(w) && Joined(w.title) == "12,000  Allied Notes" && w.hasPopup);
    // Each currency's icon is the game's own picture of it, where it has one.
    o.design         = DesignFrom(BarWidget::Currency, "icon1 | icon2");
    o.currency       = *CurrencyOfKey("beastmen_seals");
    o.secondCurrency = kYourConquestCurrency;
    w                = Content(BarWidget::Currency, state, settings);
    CHECK(w.title.size() == 1 && w.title[0].item == 1126); // the Beastmen's Seal item, by item_basic.sql
    CHECK(w.subtitle.size() == 1 && w.subtitle[0].picture == GamePicture::BastokCrest);
    // Gil's is the Coin Icon's picture, on its own line wherever it is, and apart from the Coin Icon: either, both or none.
    o.currency = kGilCurrency;
    for (const IconSide side : {IconSide::Left, IconSide::Hide})
    {
        o.iconSide = side;
        w          = Content(BarWidget::Currency, state, settings);
        CHECK(LeadsWithGil(w) == (side == IconSide::Left) && w.title.size() == 1 && w.title[0].coin);
    }
    o.currency = notes;
    w          = Content(BarWidget::Currency, state, settings);
    CHECK(!LeadsWithGil(w) && std::ranges::none_of(w.title, [](const Span& s) { return s.item != 0; }));
}

TEST(the_currency_choices_put_your_nations_points_after_gil_and_before_the_others)
{
    const int sandoria = *CurrencyOfKey("cp_sandoria"), bastok = *CurrencyOfKey("cp_bastok"),
              windurst = *CurrencyOfKey("cp_windurst");
    const std::vector<int> bastokan = CurrencyChoices(Nation::Bastok);
    CHECK(bastokan.size() == static_cast<size_t>(kCurrencyCount));
    CHECK((std::vector<int>(bastokan.begin(), bastokan.begin() + 4) ==
           std::vector<int>{kGilCurrency, kYourConquestCurrency, sandoria, windurst}));
    CHECK(std::ranges::find(bastokan, bastok) == bastokan.end());
    const std::vector<int> unknown = CurrencyChoices(Nation::None);
    CHECK(unknown.size() == static_cast<size_t>(kCurrencyCount) + 1 && unknown[1] == kYourConquestCurrency &&
          unknown[2] == sandoria);
    CHECK(CurrencyName(kYourConquestCurrency, Nation::Bastok) == "Conquest Points");
    CHECK(CurrencyName(bastok, Nation::Bastok) == "Conquest Points");
    CHECK(CurrencyName(bastok, Nation::Windurst) == "Conquest Points (Bastok)");
}

TEST(a_created_widget_of_the_targets_distance_alone_says_it_plainly_and_takes_no_room_with_nothing_to_say)
{
    Settings settings;
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "target.distance |");
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target         = &goblin;
    state.targetDistance = 12.34f;
    const WidgetContent far = Content(made, state, settings);
    CHECK(far.title.size() == 1 && far.title[0].text == "12.3" && far.title[0].tone == Tone::Normal);
    // It keeps the room of the farthest it reads, 99.9.
    CHECK((far.title[0].room == std::vector<std::string>{"99.9"}));
    CHECK(TakesRoom(far, made, std::nullopt));
    // A kind the Target's Visibility hides, and no target, leave it nothing: it goes, but for its settings.
    settings.Widget(BarWidget::Target).targetShows = static_cast<uint8_t>(kAllTargetShows & ~TargetShowBit(TargetShow::Mobs));
    CHECK(!TakesRoom(Content(made, state, settings), made, std::nullopt));
    settings.Widget(BarWidget::Target).targetShows = kAllTargetShows;
    state.target = nullptr;
    state.targetDistance.reset();
    CHECK(!TakesRoom(Content(made, state, settings), made, std::nullopt));
    CHECK(TakesRoom(Content(made, state, settings), made, made));
    // With every part off it is the empty box it was.
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "-target.distance |");
    const WidgetContent off = Content(made, state, settings);
    CHECK(TakesRoom(off, made, std::nullopt) && off.title.empty());
}

TEST(a_target_design_with_every_part_on_the_top_line_is_one_row)
{
    Settings settings;
    settings.Widget(BarWidget::Target).design = DesignFrom(BarWidget::Target, "name level player distance | -detection -weak -exp");
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target         = &goblin;
    state.targetDistance = 12.34f;
    const WidgetContent w  = Content(BarWidget::Target, state, settings);
    const std::string line = Joined(w.title);
    const size_t name = line.find(goblin.name), level = line.find(goblin.level.text), far = line.find("(12.3)");
    CHECK(name == 0 && level != std::string::npos && far != std::string::npos && name < level && level < far);
    CHECK(w.subtitle.empty());
}

TEST(the_target_says_how_far_it_is_after_its_name_unless_its_distance_is_off)
{
    Settings settings;
    const ActorInfo goblin = Goblin();
    BarState state;
    state.target         = &goblin;
    state.targetDistance = 12.34f;
    const std::string name = Joined(Content(BarWidget::Target, state, Settings{}).title);
    WidgetContent w = Content(BarWidget::Target, state, settings);
    CHECK(w.title.back().text == "  (12.3)" && w.title.back().tone == Tone::Dim);
    // It keeps the room of the farthest it reads, 99.9.
    CHECK((w.title.back().room == std::vector<std::string>{"(99.9)"}));
    settings.Widget(BarWidget::Target).design = DesignFrom(BarWidget::Target, "aggro name -distance | level player");
    w = Content(BarWidget::Target, state, settings);
    CHECK(Joined(w.title) + "  (12.3)" == name);
    // Without a target, or a distance, there is nothing to measure.
    settings.Widget(BarWidget::Target).design = DefaultDesign(BarWidget::Target);
    state.targetDistance.reset();
    CHECK(Joined(Content(BarWidget::Target, state, settings).title) + "  (12.3)" == name);
    state.target         = nullptr;
    state.targetDistance = 5.0f;
    CHECK(Joined(Content(BarWidget::Target, state, settings).title) == "No Target");
}

TEST(each_widget_can_drop_its_second_line_or_its_icons)
{
    Settings settings;
    BarState state;
    state.unixMs  = kVanaEpochUnixMs;
    state.weather = Weather::DustStorm;
    state.gil     = 100;
    settings.Widget(BarWidget::Weather).design = DesignFrom(BarWidget::Weather, "weather | -day -time");
    WidgetContent w = Content(BarWidget::Weather, state, settings);
    CHECK(w.subtitle.empty() && !w.icons.empty() && Joined(w.title) == "Dust Storm");
    settings.Widget(BarWidget::Weather).iconSide = IconSide::Hide;
    CHECK(Content(BarWidget::Weather, state, settings).icons.empty());
    settings.Widget(BarWidget::Currency).iconSide = IconSide::Hide;
    w = Content(BarWidget::Currency, state, settings);
    CHECK(!LeadsWithGil(w) && Joined(w.title) == "100");
}

TEST(the_job_widgets_design_places_its_exp_bar_anywhere)
{
    Settings settings;
    BarState state;
    JobSample s;
    s.mainJob = 1, s.mainLevel = 30, s.subJob = 13, s.subLevel = 15;
    s.exp = 3800, s.expNeeded = 7600;
    state.job = JobReport{s, std::nullopt};
    WidgetOptions& o = settings.Widget(BarWidget::Job);
    o.design        = DesignFrom(BarWidget::Job, "jobs bar | tonext");
    WidgetContent w = Content(BarWidget::Job, state, settings);
    CHECK(w.title.back().bar->done == 0.5f && Joined(w.subtitle) == "3,800 til next level");
    o.design = DesignFrom(BarWidget::Job, "jobs | tonext -bar");
    w        = Content(BarWidget::Job, state, settings);
    CHECK(std::ranges::none_of(w.subtitle, [](const Span& span) { return span.bar.has_value(); }));
    s.subJob  = 0, s.subLevel = 0; // no support job yet
    state.job = JobReport{s, std::nullopt};
    CHECK(Joined(Content(BarWidget::Job, state, settings).title) == "WAR 30");
}

TEST(the_job_widgets_design_can_put_its_exp_first_or_show_it_alone)
{
    Settings settings;
    BarState state;
    JobSample s;
    s.mainJob = 1, s.mainLevel = 30, s.subJob = 13, s.subLevel = 15;
    s.exp = 4140, s.expNeeded = 7600;
    state.job        = JobReport{s, std::nullopt};
    WidgetOptions& o = settings.Widget(BarWidget::Job);
    o.design         = DesignFrom(BarWidget::Job, "tonext | jobs -bar");
    WidgetContent w  = Content(BarWidget::Job, state, settings);
    // Each text a run of its own alignment, at the left by default.
    const auto left = [](Span span) {
        span.align = Align::Left;
        return ListOf(std::move(span));
    };
    CHECK(w.title == left(Text("3,460 til next level"))); // the larger line, in the title's own tone
    CHECK(w.subtitle == left(Text("WAR 30 / NIN 15", Tone::Dim)));
    CHECK(w.figures && w.hasPopup);
    o.design = DesignFrom(BarWidget::Job, "-jobs tonext | -bar");
    w        = Content(BarWidget::Job, state, settings);
    CHECK(Joined(w.title) == "3,460 til next level" && w.subtitle.empty());
    s.mainLevel = 75, s.subLevel = 37, s.merits = 7, s.meritsMax = 10, s.limitPoints = 4210;
    state.job = JobReport{s, std::nullopt};
    w         = Content(BarWidget::Job, state, settings);
    CHECK(w.title == left(Text("7 merits")) && w.subtitle.empty());
    state.job.reset(); // the title screen
    w = Content(BarWidget::Job, state, settings);
    CHECK(Joined(w.title) == "-" && w.subtitle.empty());
}

// 2026-10-09 06:30:42 UTC is Friday 15:30:42 in Japan and still Thursday 23:30:42 on the US Pacific coast, on daylight
// time.
TEST(the_clock_reads_in_the_zone_picked_for_it_with_that_zones_date_in_its_popup)
{
    Settings settings;
    BarState state;
    state.unixMs    = 1791527400000 + 42000;
    state.earthYear = 2026, state.earthMonth = 10, state.earthDay = 9; // the computer's own: 08:30:42 in Berlin
    state.earthHour = 8, state.earthMinute = 30, state.earthSecond = 42;
    CHECK(!settings.Widget(BarWidget::EarthTime).clockZone.has_value());
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).title) == "08:30");
    CHECK(Joined(BarPopupContent(BarWidget::EarthTime, state, settings).title) == "October 9th, 2026 - 08:30");
    settings.Widget(BarWidget::EarthTime).clockZone = ClockZone::UsPacific;
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).title) == "PDT 23:30");
    CHECK(Joined(BarPopupContent(BarWidget::EarthTime, state, settings).title) == "October 8th, 2026 - 23:30");
    settings.Widget(BarWidget::EarthTime).clockZone    = ClockZone::Japan;
    settings.Widget(BarWidget::EarthTime).clock24      = false;
    settings.Widget(BarWidget::EarthTime).clockSeconds = true;
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).title) == "JST 3:30:42 PM");
    CHECK(Joined(BarPopupContent(BarWidget::EarthTime, state, settings).title) == "October 9th, 2026 - 3:30:42pm");
}

TEST(a_clock_in_a_picked_zone_is_read_from_the_time_alone_and_the_computers_from_its_own)
{
    Settings settings;
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    settings.Widget(BarWidget::EarthTime).on = true;
    const BarNeeds own = NeedsOf(settings, {});
    CHECK(own.localTime && !own.unixTime);
    settings.Widget(BarWidget::EarthTime).clockZone   = ClockZone::Utc;
    const BarNeeds zoned = NeedsOf(settings, {});
    CHECK(zoned.unixTime && !zoned.localTime);
    settings.Widget(BarWidget::EarthTime).clockZone.reset();
    settings.Widget(BarWidget::EarthTime).design = DesignFrom(BarWidget::EarthTime, "time | server"); // the server's line goes by the time, the computer's by its own
    const BarNeeds stacked   = NeedsOf(settings, {});
    CHECK(stacked.unixTime && stacked.localTime);
    settings.Widget(BarWidget::EarthTime).design = DesignFrom(BarWidget::EarthTime, "time | -server");
    const BarNeeds opened    = NeedsOf(settings, {BarWidget::EarthTime}); // the popup counts down to the resets
    CHECK(opened.unixTime && opened.localTime);
}

TEST(the_clocks_secondary_line_reads_in_its_own_zone_and_vanadiels_time_is_a_part_too)
{
    Settings settings;
    BarState state;
    state.unixMs    = 1791527400000 + 42000; // Friday 15:30:42 JST
    state.earthYear = 2026, state.earthMonth = 10, state.earthDay = 9; // the computer's own: 08:30:42 in Berlin
    state.earthHour = 8, state.earthMinute = 30, state.earthSecond = 42;
    WidgetOptions& o = settings.Widget(BarWidget::EarthTime);
    CHECK(o.clockSecondZone == ClockZone::Japan);
    o.design        = DesignFrom(BarWidget::EarthTime, "time | server");
    o.clockSecondZone = ClockZone::UsPacific;
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).subtitle) == "PDT 23:30");
    o.clockSecondZone.reset(); // Automatic: the computer's, named
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).subtitle) == "CEST 08:30");
    o.design = DesignFrom(BarWidget::EarthTime, "time vana | -server");
    const VanaTime t       = VanaAt(state.unixMs);
    const std::string both = Joined(Content(BarWidget::EarthTime, state, settings).title);
    CHECK(both.starts_with("08:30") && both.ends_with(" " + Printed("%02d", t.hour) + ":" + Printed("%02d", t.minute)));
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    o.on = true;
    o.design = DesignFrom(BarWidget::EarthTime, "-time vana | -server");
    CHECK(NeedsOf(settings, {}).unixTime);
}

TEST(the_clocks_read_on_a_twelve_hour_clock_when_asked)
{
    CHECK(ClockText(21, 7, true) == "21:07" && ClockText(21, 7, false) == "9:07 PM");
    CHECK(ClockText(0, 5, false) == "12:05 AM" && ClockText(12, 0, false) == "12:00 PM");
    Settings settings;
    settings.Widget(BarWidget::EarthTime).clock24 = false;
    BarState state;
    state.earthHour = 9, state.earthMinute = 30;
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).title) == "9:30 AM");
}

TEST(the_clocks_add_seconds_when_asked)
{
    CHECK(ClockText(21, 7, true, 5) == "21:07:05" && ClockText(22, 13, false, 24) == "10:13:24 PM");
    Settings settings;
    BarState state;
    state.earthHour = 9, state.earthMinute = 30, state.earthSecond = 7;
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).title) == "09:30");
    settings.Widget(BarWidget::EarthTime).clockSeconds = true;
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).title) == "09:30:07");
}

TEST(the_clocks_local_date_says_the_computers_date_as_date_format_writes_it)
{
    const CalendarDay day{2026, 11, 7};
    CHECK_EQ(DateText(DateFormat::YearMonthDay, day), "2026/11/07");
    CHECK_EQ(DateText(DateFormat::MonthDayYear, day), "11/07/2026");
    CHECK_EQ(DateText(DateFormat::DayMonthYear, day), "07/11/2026");
    CHECK_EQ(DateText(DateFormat::MonthDay, day), "November 7th");
    CHECK_EQ(DateText(DateFormat::Iso, day), "2026-11-07");
    CHECK_EQ(DateText(DateFormat::MonthDayCommaYear, day), "November 7th, 2026");
    CHECK_EQ(DateText(DateFormat::ShortMonthDay, day), "Nov 7");
    // English ordinals, the teens included.
    const std::pair<int, const char*> ordinals[] = {{1, "January 1st"}, {2, "January 2nd"}, {3, "January 3rd"},
        {4, "January 4th"}, {11, "January 11th"}, {12, "January 12th"}, {13, "January 13th"}, {21, "January 21st"},
        {22, "January 22nd"}, {23, "January 23rd"}, {30, "January 30th"}, {31, "January 31st"}};
    for (const auto& [d, said] : ordinals)
        CHECK_EQ(DateText(DateFormat::MonthDay, CalendarDay{2026, 1, d}), said);
    Settings settings;
    BarState state;
    state.unixMs    = 1791527400000 + 42000; // still Thursday the 8th on the US Pacific coast
    state.earthYear = 2026, state.earthMonth = 10, state.earthDay = 9;
    state.earthHour = 8, state.earthMinute = 30;
    WidgetOptions& o = settings.Widget(BarWidget::EarthTime);
    CHECK(o.dateFormat == DateFormat::MonthDayYear);
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).subtitle).empty()); // off until asked
    o.design = DesignFrom(BarWidget::EarthTime, "time | date");
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).subtitle) == "10/09/2026");
    o.dateFormat = DateFormat::MonthDay;
    o.clockZone  = ClockZone::UsPacific; // Local Timezone moves the time, never the computer's date
    CHECK(Joined(Content(BarWidget::EarthTime, state, settings).subtitle) == "October 9th");
    // It needs the computer's date even while the time is another zone's.
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    o.on = true;
    CHECK(NeedsOf(settings, {}).localTime);
    o.design = DesignFrom(BarWidget::EarthTime, "time | -date");
    CHECK(!NeedsOf(settings, {}).localTime);
}

TEST(the_clocks_popup_is_headed_by_the_date_in_words_and_the_time_as_24_hour_and_seconds_say)
{
    CHECK_EQ(DateTimeTitle(CalendarDay{1999, 9, 1}, 12, 0, -1, false), "September 1st, 1999 - 12:00pm");
    CHECK_EQ(DateTimeTitle(CalendarDay{1999, 9, 1}, 0, 5, -1, false), "September 1st, 1999 - 12:05am");
    CHECK_EQ(DateTimeTitle(CalendarDay{1999, 9, 1}, 13, 4, 9, false), "September 1st, 1999 - 1:04:09pm");
    CHECK_EQ(DateTimeTitle(CalendarDay{1999, 9, 1}, 13, 4, 9, true), "September 1st, 1999 - 13:04:09");
    Settings settings;
    BarState state;
    state.unixMs    = 1791527400000 + 42000; // Thursday 23:30:42 on the US Pacific coast
    state.earthYear = 2026, state.earthMonth = 10, state.earthDay = 9;
    state.earthHour = 8, state.earthMinute = 30, state.earthSecond = 42;
    WidgetOptions& o = settings.Widget(BarWidget::EarthTime);
    o.clock24 = true, o.clockSeconds = false;
    CHECK(Joined(BarPopupContent(BarWidget::EarthTime, state, settings).title) == "October 9th, 2026 - 08:30");
    o.clock24 = false, o.clockSeconds = true;
    CHECK(Joined(BarPopupContent(BarWidget::EarthTime, state, settings).title) == "October 9th, 2026 - 8:30:42am");
    o.clockZone = ClockZone::UsPacific; // the Local Time's zone, date and time
    CHECK(Joined(BarPopupContent(BarWidget::EarthTime, state, settings).title) == "October 8th, 2026 - 11:30:42pm");
}

TEST(the_performance_widget_has_no_ping_to_offer)
{
    const auto parts = PartsOf(BarWidget::Performance);
    CHECK(std::ranges::none_of(parts, [](WidgetPart part) { return std::string(PartFileName(part)) == "ping"; }));
}

TEST(a_mobs_popup_lists_what_it_drops_at_its_treasure_hunter_0_chance_and_what_can_be_stolen)
{
    Settings settings;
    ActorInfo billy = Goblin();
    billy.serverId  = 17191196; // Bigmouth Billy: iron and mythril ore very common, gold ore to steal
    billy.mob       = MobById(billy.serverId);
    BarState state;
    state.target   = &billy;
    state.itemName = [](uint16_t item) -> const char* {
        switch (item)
        {
        case 643: return "Iron Ore";
        case 644: return "Mythril Ore";
        case 737: return "Gold Ore";
        default: return nullptr; // an item the game has no name for is left out
        }
    };
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    const PopupSection* drops = Section(p, "Drops");
    CHECK(drops != nullptr);
    if (drops != nullptr)
    {
        const std::vector<std::string> lines = Lines(*drops);
        CHECK(std::ranges::find(lines, "Iron Ore 24%") != lines.end());
        CHECK(std::ranges::find(lines, "Mythril Ore 24%") != lines.end());
    }
    const PopupSection* steal = Section(p, "Steal");
    CHECK(steal != nullptr && Lines(*steal) == (std::vector<std::string>{"Gold Ore"}));
    state.itemName = nullptr; // no names: no lists
    CHECK(Section(BarPopupContent(BarWidget::Target, state, settings), "Drops") == nullptr);
}

TEST(a_mobs_drops_show_the_treasure_hunter_knowns_chance_beside_their_own_in_its_place_or_every_levels)
{
    // Very common (24% at TH0) per Phoenix's treasure_hunter.lua: 48, 56, 60, 64, 66.66, 68, 69 and 70.5% at TH1 to TH8.
    Settings settings;
    ActorInfo billy = Goblin();
    billy.serverId  = 17191196; // Bigmouth Billy: iron and mythril ore very common
    billy.mob       = MobById(billy.serverId);
    BarState state;
    state.target         = &billy;
    state.itemName       = [](uint16_t item) -> const char* {
        return item == 643 ? "Iron Ore" : item == 644 ? "Mythril Ore" : nullptr;
    };
    const auto drops = [&](const std::string& heading) {
        const PopupContent popup = BarPopupContent(BarWidget::Target, state, settings);
        const PopupSection* card = Section(popup, heading);
        return card != nullptr ? *card : PopupSection{};
    };
    const auto chance = [](const PopupSection& card) { return card.rows.at(0).cells.at(1).text; };

    CHECK(Lines(drops("Drops")) == (std::vector<std::string>{"Iron Ore 24%", "Mythril Ore 24%"}));
    state.treasureHunter = 2;
    CHECK(Section(BarPopupContent(BarWidget::Target, state, settings), "Drops") == nullptr);
    CHECK(Lines(drops("Drops (TH 2)")) == (std::vector<std::string>{"Iron Ore 24% (56%)", "Mythril Ore 24% (56%)"}));
    CHECK(chance(drops("Drops (TH 2)")) == (std::vector<Span>{{"24%"}, {" (56%)", Tone::Dim}}));

    settings.dropRatesTh = DropRatesTh::Replace;
    CHECK(chance(drops("Drops (TH 2)")) == (std::vector<Span>{{"56%", Tone::Weak}, {" (TH2)", Tone::Dim}}));
    state.treasureHunter = 0;
    CHECK(chance(drops("Drops")) == (std::vector<Span>{{"24%"}}));

    settings.dropRatesTh = DropRatesTh::AllLevels;
    CHECK(Lines(drops("Drops")) == (std::vector<std::string>{"Iron Ore 24% (48%, 56%, 60%, 64%)",
                                       "Mythril Ore 24% (48%, 56%, 60%, 64%)"}));
    settings.thLevelsListed = ThLevelsListed::Eight;
    CHECK(Lines(drops("Drops")).at(0) == "Iron Ore 24% (48%, 56%, 60%, 64%, 66.66%, 68%, 69%, 70.5%)");
}

TEST(a_groups_members_share_the_groups_chance_at_the_treasure_hunter_known)
{
    // Dea (Bhaflau Thickets, data/zones/bhaflau_thickets/mobs.yaml): Dea's Horn always; Fire Grip and Dark Grip
    // uncommon (100 per mille); one of Cletine, Enkidu's Subligar and Oracle's Pigaches always, and one of them
    // uncommon. At TH0 uncommon is 10% and a third of it 3.33%; at TH2 15% and 5%; always stays 100% and 33.33%.
    Settings settings;
    ActorInfo dea = Goblin();
    dea.serverId  = 16990507;
    dea.mob       = MobById(dea.serverId);
    BarState state;
    state.target   = &dea;
    state.itemName = [](uint16_t item) -> const char* {
        switch (item)
        {
        case 2612: return "Dea's Horn";
        case 19031: return "Fire Grip";
        case 19038: return "Dark Grip";
        case 18125: return "Cletine";
        case 16343: return "Enkidu's Subligar";
        case 11377: return "Oracle's Pigaches";
        default: return nullptr;
        }
    };
    const auto lines = [&](const std::string& heading) {
        const PopupContent popup  = BarPopupContent(BarWidget::Target, state, settings);
        const PopupSection* drops = Section(popup, heading);
        std::vector<std::string> sorted = drops != nullptr ? Lines(*drops) : std::vector<std::string>{};
        std::ranges::sort(sorted);
        return sorted;
    };
    CHECK(lines("Drops") == (std::vector<std::string>{"Cletine 3.33%", "Cletine 33.33%", "Dark Grip 10%",
                                "Dea's Horn 100%", "Enkidu's Subligar 3.33%", "Enkidu's Subligar 33.33%", "Fire Grip 10%",
                                "Oracle's Pigaches 3.33%", "Oracle's Pigaches 33.33%"}));
    state.treasureHunter = 2;
    settings.dropRatesTh = DropRatesTh::Replace;
    CHECK(lines("Drops (TH 2)") == (std::vector<std::string>{"Cletine 33.33%", "Cletine 5% (TH2)", "Dark Grip 15% (TH2)",
                                       "Dea's Horn 100%", "Enkidu's Subligar 33.33%", "Enkidu's Subligar 5% (TH2)",
                                       "Fire Grip 15% (TH2)", "Oracle's Pigaches 33.33%", "Oracle's Pigaches 5% (TH2)"}));
    settings.dropRatesTh = DropRatesTh::Beside;
    CHECK(lines("Drops (TH 2)") == (std::vector<std::string>{"Cletine 3.33% (5%)", "Cletine 33.33%", "Dark Grip 10% (15%)",
                                       "Dea's Horn 100%", "Enkidu's Subligar 3.33% (5%)", "Enkidu's Subligar 33.33%",
                                       "Fire Grip 10% (15%)", "Oracle's Pigaches 3.33% (5%)", "Oracle's Pigaches 33.33%"}));
}

namespace
{
    ActorInfo NpcTarget(uint32_t serverId, const char* name)
    {
        ActorInfo npc;
        npc.kind     = EntityKind::Npc;
        npc.serverId = serverId;
        npc.index    = serverId & 0xFFF;
        std::snprintf(npc.name, sizeof(npc.name), "%s", name);
        return npc;
    }

    const char* NpcItemName(uint16_t item)
    {
        switch (item)
        {
        case 4373: return "Woozyshroom";
        case 4374: return "Sleepshroom";
        case 4375: return "Danceshroom";
        case 1823: return "Shrimp Lantern";
        case 4389: return "San d'Orian Carrot";
        case 4112: return "Potion";
        case 4128: return "Ether";
        case 4148: return "Antidote";
        case 4150: return "Eye Drops";
        case 4151: return "Echo Drops";
        case 17389: return "Bamboo Fishing Rod";
        case 17390: return "Yew Fishing Rod";
        case 17391: return "Willow Fishing Rod";
        case 17395: return "Lugworm";
        case 17396: return "Little Worm";
        case 5066: return "Scroll of Lightning Threnody";
        case 5068: return "Scroll of Light Threnody";
        default: return nullptr; // left out, as a drop the game has no name for is
        }
    }

    // A section's lines; none when the popup has no such section.
    std::vector<std::string> SectionLines(const PopupContent& popup, const std::string& heading)
    {
        const PopupSection* section = Section(popup, heading);
        return section != nullptr ? Lines(*section) : std::vector<std::string>{"(no " + heading + ")"};
    }

    std::vector<std::string> Headings(const PopupContent& popup)
    {
        std::vector<std::string> headings;
        for (const PopupSection& s : popup.sections)
            headings.push_back(s.heading);
        return headings;
    }
}

TEST(a_qms_popup_says_what_to_trade_it_and_what_that_pops)
{
    // Carpenters' Landing's qm_mycophile (its script): a Woozyshroom, Sleepshroom or Danceshroom pops Mycophile.
    Settings settings;
    const ActorInfo qm = NpcTarget(16785729, "???");
    BarState state;
    state.target   = &qm;
    state.itemName = NpcItemName;
    CHECK(Content(BarWidget::Target, state, settings).hasPopup);
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Joined(p.title) == "???");
    CHECK(Headings(p) == (std::vector<std::string>{"", "Click", "Trade", "Pops"}));
    CHECK(SectionLines(p, "") == (std::vector<std::string>{"ID 141"}));
    // Its hint in the game's words, and the three mushrooms as one trade, as the probe saw on the server.
    CHECK(SectionLines(p, "Click") ==
          (std::vector<std::string>{"There is a rotten mushroom here. There are 3", "openings in its cap."}));
    CHECK(SectionLines(p, "Trade") ==
          (std::vector<std::string>{"Woozyshroom + Sleepshroom + Danceshroom", "\xE2\x86\x92 Pops Mycophile"}));
    CHECK(SectionLines(p, "Pops") == (std::vector<std::string>{"Mycophile"}));
}

TEST(a_qm_that_pops_two_of_one_nm_names_it_once)
{
    // Al'Taieu's qm_jailer_of_prudence spawns both Jailers of Prudence, 16912846 and 16912847.
    Settings settings;
    const ActorInfo qm = NpcTarget(16912886, "???");
    BarState state;
    state.target = &qm;
    CHECK(SectionLines(BarPopupContent(BarWidget::Target, state, settings), "Pops") ==
          (std::vector<std::string>{"Jailer of Prudence"}));
}

TEST(a_spot_whose_script_works_out_what_it_pops_says_so)
{
    // Uleguerand Range's Rabbit Footprint takes a San d'Orian Carrot and pops a coney the moon picks.
    Settings settings;
    const ActorInfo footprint = NpcTarget(16798100, "Rabbit Footprint");
    BarState state;
    state.target   = &footprint;
    state.itemName = NpcItemName;
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(SectionLines(p, "Trade") == (std::vector<std::string>{"San d'Orian Carrot"}));
    CHECK(SectionLines(p, "Pops") == (std::vector<std::string>{"Worked out by its script"}));
    if (const PopupSection* pops = Section(p, "Pops")) CHECK(pops->rows[0].cells[0].text[0].tone == Tone::Dim);
}

TEST(a_qm_shows_the_nm_the_probe_saw_it_pop_and_what_it_says)
{
    // Bibiki Bay's qm_shen, as the probe saw it on the server: its click's shrimp shells line, and a Shrimp Lantern's
    // skimming line and Shen, the words from its IDs.lua wrapped at 44 characters, the lantern in its <item>.
    Settings settings;
    const ActorInfo qm = NpcTarget(16793970, "???");
    BarState state;
    state.target   = &qm;
    state.itemName = NpcItemName;
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(SectionLines(p, "Click") ==
          (std::vector<std::string>{"Innumerable shrimp shells are floating in", "the water here."}));
    CHECK(SectionLines(p, "Trade") ==
          (std::vector<std::string>{"Shrimp Lantern", "The Shrimp Lantern begins skimming quietly",
              "across the surface of the water. ...What's", "this!? An enormous creature is chasing after",
              "it from below!!!", "\xE2\x86\x92 Pops Shen"}));
    CHECK(SectionLines(p, "Pops") == (std::vector<std::string>{"Shen"}));
}

TEST(a_hidden_qm_says_when_it_appears_and_what_a_readied_one_does)
{
    // Carpenters' Landing's Hercules Beetle tree: its zone shows it at 22:00 and hides it at 07:00, and once honeyed
    // and ready it pops the Hercules Beetle (globals.lua and qm_hercules_beetle.lua).
    Settings settings;
    const ActorInfo tree = NpcTarget(16785730, "???");
    BarState state;
    state.target         = &tree;
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(SectionLines(p, "") == (std::vector<std::string>{"ID 142", "Appears at 22:00, gone at 07:00"}));
    CHECK(SectionLines(p, "Click") == (std::vector<std::string>{"Once readied", "\xE2\x86\x92 Pops Hercules Beetle"}));
    if (const PopupSection* click = Section(p, "Click")) CHECK(click->rows[0].cells[0].text[0].tone == Tone::Dim);
}

TEST(a_quest_steps_acts_name_the_quest_its_step_and_what_it_needs)
{
    // Batallia Downs' qm_chocobotale: a click finds nothing; at step 4 of A Chocobo's Tale it calls Badshah's pack, and
    // once the NM is down it gives the Silver Comet's Collar (quests/jeuno/A_Chocobos_Tale.lua).
    Settings settings;
    const ActorInfo qm = NpcTarget(17207853, "???");
    BarState state;
    state.target = &qm;
    CHECK(SectionLines(BarPopupContent(BarWidget::Target, state, settings), "Click") ==
          (std::vector<std::string>{"You find nothing.", "In A Chocobos Tale, step 4", "You are being attacked!",
              "\xE2\x86\x92 Pops Badshah", "In A Chocobos Tale, step 4, after its NM falls",
              "\xE2\x86\x92 Gives key item Silver Comets Collar"}));
}

TEST(an_npcs_popup_names_the_key_items_it_gives_and_checks_for)
{
    // Carpenters' Landing's qm_para: with the Antique Amulet it pops Para, and it gives the Cathedral Medallion, for
    // the quest Elderly Pursuits (quests/otherAreas).
    Settings settings;
    const ActorInfo qm = NpcTarget(16785781, "???");
    BarState state;
    state.target         = &qm;
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Headings(p) == (std::vector<std::string>{"", "Click", "Pops", "Key Items", "Checks for", "Quests"}));
    CHECK(SectionLines(p, "Click") ==
          (std::vector<std::string>{"There is nothing out of the ordinary here.", "In Elderly Pursuits, step 1",
              "You are overwhelmed by the putrid stench of", "decay!", "\xE2\x86\x92 Pops Para",
              "In Elderly Pursuits, step 2, holding its key items", "You polish the Antique Amulet with the",
              "glowing mushroom spores!", "Obtained key item: Cathedral Medallion.",
              "\xE2\x86\x92 Gives key item Cathedral Medallion"}));
    CHECK(SectionLines(p, "Quests") == (std::vector<std::string>{"Elderly Pursuits Other Areas"}));
    CHECK(SectionLines(p, "Pops") == (std::vector<std::string>{"Para"}));
    CHECK(SectionLines(p, "Key Items") == (std::vector<std::string>{"Cathedral Medallion"}));
    CHECK(SectionLines(p, "Checks for") == (std::vector<std::string>{"Antique Amulet"}));
}

TEST(a_trade_of_gil_reads_gil_and_an_item_without_a_name_is_left_out)
{
    // Whitegate's Cacaroon takes an Imperial Bronze Piece (2184, which NpcItemName cannot name) and gil.
    Settings settings;
    const ActorInfo cacaroon = NpcTarget(16982252, "Cacaroon");
    BarState state;
    state.target   = &cacaroon;
    state.itemName = NpcItemName;
    CHECK(SectionLines(BarPopupContent(BarWidget::Target, state, settings), "Trade") == (std::vector<std::string>{"Gil"}));
}

TEST(an_npc_the_data_has_nothing_of_gets_only_its_name)
{
    Settings settings;
    const ActorInfo blank = NpcTarget(16781329, "Door");
    BarState state;
    state.target = &blank;
    const WidgetContent w = Content(BarWidget::Target, state, settings);
    CHECK(Joined(w.title) == "Door" && !w.hasPopup);
    CHECK(BarPopupContent(BarWidget::Target, state, settings).sections.empty());
}

TEST(a_shops_popup_lists_its_stock_with_prices)
{
    // Maera's stock, aboard the ship to Selbina (her script), at prices fame does not move.
    Settings settings;
    const ActorInfo maera = NpcTarget(17678362, "Maera");
    BarState state;
    state.target   = &maera;
    state.itemName = NpcItemName;
    CHECK(Content(BarWidget::Target, state, settings).hasPopup);
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Headings(p) == (std::vector<std::string>{"", "Shop"}));
    CHECK(SectionLines(p, "Shop") == (std::vector<std::string>{"Potion 910 gil", "Ether 4,832 gil", "Antidote 316 gil",
                                         "Eye Drops 2,595 gil", "Echo Drops 800 gil"}));
}

TEST(a_nation_shop_puts_what_conquest_holds_back_under_its_place_and_says_fame_moves_its_prices)
{
    // Southern San d'Oria's Lusiane, by xi.shop.nation: rank 3 always, 2 while San d'Oria is 1st or 2nd, 1 while it is
    // 1st and only to its citizens.
    Settings settings;
    const ActorInfo lusiane = NpcTarget(17719350, "Lusiane");
    BarState state;
    state.target   = &lusiane;
    state.itemName = NpcItemName;
    CHECK(SectionLines(BarPopupContent(BarWidget::Target, state, settings), "Shop") ==
          (std::vector<std::string>{"Little Worm 4 gil", "Willow Fishing Rod 72 gil", "Scroll of Light Threnody 120 gil",
              "Scroll of Lightning Threnody 1,376 gil", "When its nation is 1st or 2nd in conquest", "Lugworm 12 gil",
              "Yew Fishing Rod 236 gil", "When its nation is 1st in conquest, to its citizens",
              "Bamboo Fishing Rod 540 gil", "Prices before fame, which moves them up to 10% either way"}));
    // The items in the normal tone, so the dim lines naming a place read as headings over them.
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    if (const PopupSection* shop = Section(p, "Shop"))
        CHECK(shop->rows[0].cells[0].text[0].tone == Tone::Normal && shop->rows[4].cells[0].text[0].tone == Tone::Dim);
}

TEST(a_shop_whose_stock_its_script_works_out_says_so)
{
    Settings settings;
    const ActorInfo dabih = NpcTarget(17772597, "Dabih Jajalioh"); // Ru'Lude Gardens: the stock follows the season
    BarState state;
    state.target   = &dabih;
    state.itemName = NpcItemName;
    CHECK(SectionLines(BarPopupContent(BarWidget::Target, state, settings), "Shop") ==
          (std::vector<std::string>{"Worked out by its script"}));
}

TEST(an_npcs_popup_lists_its_quests_and_missions_with_their_logs)
{
    // The Gate of the Gods (quests/jeuno/Apocalypse_Nigh, missions/cop/8_1 and 8_2).
    Settings settings;
    const ActorInfo gate = NpcTarget(16916828, "Gate of the Gods");
    BarState state;
    state.target = &gate;
    CHECK(Content(BarWidget::Target, state, settings).hasPopup);
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Headings(p) == (std::vector<std::string>{"", "Quests", "Missions"}));
    CHECK(SectionLines(p, "Quests") == (std::vector<std::string>{"Apocalypse Nigh Jeuno"}));
    CHECK(SectionLines(p, "Missions") == (std::vector<std::string>{"Garden of Antiquity CoP", "A Fate Decided CoP"}));
    if (const PopupSection* quests = Section(p, "Quests"))
        CHECK(quests->rows[0].kind == RowKind::Pair && quests->rows[0].cells[0].text[0].tone == Tone::Normal &&
              quests->rows[0].cells[1].text[0].tone == Tone::Dim);
}

TEST(battlefields_and_hidden_quests_have_sections_and_what_live_has_off_is_left_out)
{
    Settings settings;
    BarState state;
    const ActorInfo circle = NpcTarget(16818249, "Memento Circle"); // battlefields/The_Shrouded_Maw
    state.target           = &circle;
    CHECK(SectionLines(BarPopupContent(BarWidget::Target, state, settings), "Battlefields") ==
          (std::vector<std::string>{"Darkness Named", "Test Your Mite", "Waking Dreams"}));
    const ActorInfo luminant = NpcTarget(16806290, "Luminant"); // quests/hiddenQuests/Mimeo_Stone
    state.target             = &luminant;
    CHECK(SectionLines(BarPopupContent(BarWidget::Target, state, settings), "Quests") ==
          (std::vector<std::string>{"Mimeo Stone Hidden"}));
    // Misareaux Coast's Dilapidated Gate: three CoP missions, the three mobs of one's fight, and a trust quest live
    // has off.
    const ActorInfo gate = NpcTarget(16879936, "Dilapidated Gate");
    state.target         = &gate;
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(Headings(p) == (std::vector<std::string>{"", "Pops", "Missions"}));
    CHECK(SectionLines(p, "Missions").size() == 3);
    const ActorInfo retriever = NpcTarget(17105705, "Mystic Retriever"); // only in an RoV mission
    state.target              = &retriever;
    CHECK(!Content(BarWidget::Target, state, settings).hasPopup);
}

TEST(what_an_npc_is_for_shows_as_tags_under_its_id)
{
    // Oldton Movalpolos' Twinkbrix takes a trade and teleports to the Mineshaft (its script).
    Settings settings;
    const ActorInfo twinkbrix = NpcTarget(16822535, "Twinkbrix");
    BarState state;
    state.target         = &twinkbrix;
    const PopupContent p = BarPopupContent(BarWidget::Target, state, settings);
    CHECK(!p.sections.empty() && p.sections[0].heading.empty());
    if (p.sections.empty()) return;
    const std::vector<PopupRow>& rows = p.sections[0].rows;
    CHECK(rows.size() == 2 && rows.back().kind == RowKind::Tags);
    if (rows.size() != 2) return;
    CHECK(Joined(rows[1].cells[0].text) == "Teleports to Mineshaft" && rows[1].cells[0].text[0].tone == Tone::Tag);
}

TEST(each_copy_of_a_widget_shows_by_its_own_settings)
{
    Settings settings;
    BarState state;
    state.gil = 1234;
    state.currencies[3] = 50;
    const std::optional<PanelWidget> copy = CloneWidget(settings, BarWidget::Currency);
    CHECK(copy.has_value());
    settings.Widget(*copy).currency = 3;
    const WidgetContent first = Content(BarWidget::Currency, state, settings), second = Content(*copy, state, settings);
    CHECK(LeadsWithGil(first) && LeadsWithGil(second) && second.title.front().text == "50");
    // A copy not on the panel shows nothing, whatever it was set to.
    RemoveWidgetCopy(settings, *copy);
    settings.Widget(*copy).on = true;
    CHECK(!Content(*copy, state, settings).shown);
}

TEST(what_the_plugin_gathers_follows_every_copy)
{
    Settings settings;
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    const std::optional<PanelWidget> clock = CloneWidget(settings, BarWidget::EarthTime);
    CHECK(clock.has_value());
    settings.Widget(*clock).clockZone = ClockZone::Utc;
    const BarNeeds needs = NeedsOf(settings, {});
    CHECK(needs.unixTime && !needs.localTime); // only the copy shows, in a zone of its own
    settings.Widget(BarWidget::EarthTime).on = true;
    CHECK(NeedsOf(settings, {}).localTime);
    CHECK(NeedsOf(settings, {PanelWidget{BarWidget::Bags, 2}}).containers == 0); // Bags is off, any copy of it
}

TEST(the_bags_popup_lists_mog_safe_2_only_once_it_holds_something)
{
    // The server gives Mog Safe 2 its room before the second floor is open, so its room says nothing of whether
    // it can be used; what is in it does.
    Settings settings;
    BarState state;
    state.bags[0] = BagCount{26, 30};
    state.bags[kMogSafe2] = BagCount{0, 50};
    const auto listed = [&](const char* name) {
        for (const PopupSection& section : BarPopupContent(BarWidget::Bags, state, settings).sections)
            for (const PopupRow& row : section.rows)
                for (const PopupCell& cell : row.cells)
                    for (const Span& span : cell.text)
                        if (span.text == name) return true;
        return false;
    };
    CHECK(listed("Inventory") && !listed("Safe (2)"));
    state.bags[kMogSafe2] = BagCount{3, 50};
    CHECK(listed("Safe (2)"));
}

TEST(the_bags_widget_shows_the_bag_picked_for_it_and_the_plugin_reads_that_far)
{
    Settings settings;
    BarState state;
    state.bags[0] = BagCount{26, 30};
    state.bags[5] = BagCount{12, 80}; // the satchel
    CHECK_EQ(Content(BarWidget::Bags, state, settings).title.front().text, "26 / 30");
    settings.Widget(BarWidget::Bags).bag = 5;
    settings.Widget(BarWidget::Bags).design = DesignFrom(BarWidget::Bags, "count1 | name1");
    const WidgetContent satchel = Content(BarWidget::Bags, state, settings);
    CHECK(satchel.title.front().text == "12 / 80" && satchel.subtitle.front().text == "Satchel");
    CHECK_EQ(NeedsOf(settings, {}).containers, 6);
    // A bag the character has no room in reads as nothing yet.
    settings.Widget(BarWidget::Bags).bag = 6;
    CHECK_EQ(Content(BarWidget::Bags, state, settings).title.front().text, "-");
}

TEST(the_bags_widget_shows_two_bags_at_once_each_by_its_own_buttons)
{
    Settings settings;
    BarState state;
    state.bags[0]  = BagCount{26, 30};
    state.bags[11] = BagCount{40, 80}; // the third wardrobe
    WidgetOptions& o = settings.Widget(BarWidget::Bags);
    o.bag            = 0;
    o.secondBag      = 11;
    o.design         = DesignFrom(BarWidget::Bags, "name1 count1 | name2 count2");
    const WidgetContent both = Content(BarWidget::Bags, state, settings);
    CHECK_EQ(Joined(both.title), "Inventory  26 / 30");
    CHECK_EQ(Joined(both.subtitle), "Wardrobe (3)  40 / 80");
    // The plugin counts the second bag only while its count shows.
    CHECK_EQ(NeedsOf(settings, {}).containers, 12);
    o.design = DesignFrom(BarWidget::Bags, "name1 count1 | name2 -count2");
    CHECK_EQ(NeedsOf(settings, {}).containers, 1);
    // A bag of its own each: the second picked alone moves nothing of the first.
    o.design    = DesignFrom(BarWidget::Bags, "count2 | count1");
    o.secondBag = 5;
    const WidgetContent swapped = Content(BarWidget::Bags, state, settings);
    CHECK(Joined(swapped.title) == "-" && Joined(swapped.subtitle) == "26 / 30");
}

TEST(a_bag_is_named_without_mog_and_its_number_in_brackets)
{
    CHECK_EQ(ContainerName(0), "Inventory");
    CHECK_EQ(ContainerName(1), "Safe");
    CHECK_EQ(ContainerName(2), "Storage");
    CHECK_EQ(ContainerName(5), "Satchel");
    CHECK_EQ(ContainerName(8), "Wardrobe");
    CHECK_EQ(ContainerName(9), "Safe (2)");
    CHECK_EQ(ContainerName(11), "Wardrobe (3)");
    CHECK_EQ(ContainerName(16), "Wardrobe (8)");
}

TEST(the_bags_to_pick_start_with_the_inventory_storage_and_both_safes)
{
    // Then the rest in Ashita's order, the temporary items left out.
    CHECK(BagChoices() == (std::vector<int>{0, 2, 1, 9, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 15, 16}));
}

// The user: "Use short name everywhere", as the widget and its Bag dropdowns write them.
TEST(the_bags_popup_lists_the_bags_in_ashitas_order_by_their_short_names)
{
    Settings settings;
    BarState state;
    for (int c = 0; c < kContainerCount; ++c)
        state.bags[static_cast<size_t>(c)] = BagCount{1, 80};
    std::vector<std::string> names;
    for (const PopupSection& section : BarPopupContent(BarWidget::Bags, state, settings).sections)
        for (const PopupRow& row : section.rows)
            for (size_t i = 0; i < row.cells.size(); i += 2)
                names.push_back(row.cells[i].text.front().text);
    CHECK(names == (std::vector<std::string>{"Inventory", "Safe", "Storage", "Locker", "Satchel", "Sack", "Case", "Wardrobe",
                       "Safe (2)", "Wardrobe (2)", "Wardrobe (3)", "Wardrobe (4)", "Wardrobe (5)", "Wardrobe (6)",
                       "Wardrobe (7)", "Wardrobe (8)"}));
}

TEST(a_targeted_players_jobs_show_from_whatever_knows_them_unless_switched_off)
{
    Settings settings;
    BarState state;
    ActorInfo player;
    player.kind = EntityKind::Player;
    std::snprintf(player.name, sizeof(player.name), "%s", "Tanyrus");
    state.target = &player;
    CHECK(Content(BarWidget::Target, state, settings).subtitle.empty()); // nothing known of them yet
    player.jobs = PlayerJobs{1, 75, 13, 37}; // from a lookup, the party list or a check
    CHECK_EQ(Content(BarWidget::Target, state, settings).subtitle.front().text, "WAR 75 / NIN 37");
    settings.Widget(BarWidget::Target).design = DesignFrom(BarWidget::Target, "name | -player");
    CHECK(Content(BarWidget::Target, state, settings).subtitle.empty());
    // An anonymous player's are the game's question marks.
    settings.Widget(BarWidget::Target).design = DefaultDesign(BarWidget::Target);
    player.jobs.reset();
    player.status = PlayerStatus{};
    player.status->anonymous = true;
    CHECK_EQ(Content(BarWidget::Target, state, settings).subtitle.front().text, "? ? ?");
}

TEST(world_infos_nation_buttons_show_each_crest_and_the_regions_it_holds_and_its_popup_names_them)
{
    Settings settings;
    BarState state;
    WidgetOptions& o = settings.Widget(BarWidget::World);
    o.on             = true;
    o.design         = DesignFrom(BarWidget::World, "sandoria bastok windurst beastmen | -ship -shop");
    CHECK_EQ(Joined(Content(BarWidget::World, state, settings).title), "-"); // before the standings come
    RegionOwners owners{};
    owners.fill(Nation::Beastmen);
    owners[0] = Nation::SanDoria;                         // Ronfaure
    owners[3] = owners[4] = Nation::Bastok;               // Gustaberg and Derfland
    owners[5] = Nation::Windurst;
    owners[18] = Nation::None;
    state.owners = owners;
    // Each its crest and count, in its color, on the line the design puts it.
    std::vector<Span> counts;
    for (const Span& span : Content(BarWidget::World, state, settings).title)
        if (span.picture != GamePicture::None) counts.push_back(span);
    CHECK(counts.size() == 4);
    CHECK(counts[0].text == " 1" && counts[1].text == " 2" && counts[2].text == " 1" && counts[3].text == " 14");
    CHECK(counts[0].picture == GamePicture::SanDoriaCrest && counts[1].picture == GamePicture::BastokCrest &&
          counts[2].picture == GamePicture::WindurstCrest && counts[3].picture == GamePicture::BeastmenCrest);
    CHECK(counts[1].argb == NationColor(Nation::Bastok));
    // Bastok alone.
    o.design = DesignFrom(BarWidget::World, "bastok | -ship -shop -sandoria -windurst -beastmen");
    const WidgetContent bastok = Content(BarWidget::World, state, settings);
    CHECK(bastok.title.size() == 1 && bastok.title[0].text == " 2" && bastok.hasPopup);
    // The popup has every nation's regions, a tab each.
    const PopupSection card = ConquestCard(BarPopupContent(BarWidget::World, state, settings));
    CHECK(card.tabs.size() == 4 && card.tabs[1].name.text == "Bastok");
    std::map<std::string, std::string> picked{{"Conquest", "Bastok"}};
    state.pickedTabs = &picked;
    CHECK(TabLines(ConquestCard(BarPopupContent(BarWidget::World, state, settings))) ==
          (std::vector<std::string>{"Gustaberg", "Derfland"}));
}

TEST(the_bags_popup_always_lists_storage_and_never_the_temporary_items)
{
    // Storage (the Mog House's furniture storage) is listed even with no room yet, dim, and the Temporary Items bag is
    // not listed.
    Settings settings;
    BarState state;
    state.bags[0] = BagCount{26, 30};
    state.bags[3] = BagCount{0, 50}; // the temporary items
    const auto cell = [&](const char* name) -> std::optional<Span> {
        for (const PopupSection& section : BarPopupContent(BarWidget::Bags, state, settings).sections)
            for (const PopupRow& row : section.rows)
                for (size_t i = 0; i + 1 < row.cells.size(); i += 2)
                    if (!row.cells[i].text.empty() && row.cells[i].text.front().text == name) return row.cells[i + 1].text.front();
        return std::nullopt;
    };
    const std::optional<Span> storage = cell("Storage");
    CHECK(storage && storage->text == "0 / 0" && storage->tone == Tone::Dim);
    CHECK(!cell("Temporary").has_value());
    state.bags[2] = BagCount{12, 80};
    CHECK(cell("Storage")->text == "12 / 80" && cell("Storage")->tone == Tone::Normal);
    // Nor can the widget be set to show it.
    for (int choice = 0; choice < static_cast<int>(BagChoices().size()); ++choice)
        CHECK(BagChoices()[static_cast<size_t>(choice)] != 3);
}

namespace
{
    // A flag drawn in a color whose channels at more are each over twice those at less.
    bool FlagTinted(const PopupCell& flag, std::initializer_list<int> more, std::initializer_list<int> less)
    {
        if (flag.icon != Icon::Flag || !flag.tint || flag.tint->tone != Tone::Own) return false;
        for (const int high : more)
            for (const int low : less)
                if (Channel(flag.tint->argb, high) <= 2 * Channel(flag.tint->argb, low)) return false;
        return true;
    }
}

TEST(world_infos_conquest_card_says_your_nations_supply_runs_are_available_with_a_yellow_flag_or_complete_with_a_green_one)
{
    Settings settings;
    settings.Widget(BarWidget::World).on = true;
    BarState state;
    RegionOwners owners{};
    owners[3] = owners[4] = Nation::Bastok; // Gustaberg and Derfland
    state.owners = owners;
    state.nation = Nation::Bastok;
    // A grid of each region and its supply run under their heads, two cells a line: the run's flag and word in one.
    const auto lines = [](const PopupSection& card) {
        const PopupRow& grid = card.tabs.at(card.tab).rows.at(0);
        std::vector<std::vector<PopupCell>> out;
        for (size_t i = grid.header ? 2 : 0; i + 2 <= grid.cells.size(); i += 2)
            out.emplace_back(grid.cells.begin() + static_cast<std::ptrdiff_t>(i), grid.cells.begin() + static_cast<std::ptrdiff_t>(i) + 2);
        return std::pair{grid, out};
    };
    // Before an overseer has told: neither run is known, so neither has a flag, and one line says how to learn them.
    OutpostRuns runs;
    state.outposts = &runs;
    const PopupSection before = ConquestCard(BarPopupContent(BarWidget::World, state, settings));
    const auto [unknownGrid, unknown] = lines(before);
    CHECK(unknownGrid.kind == RowKind::Grid && unknownGrid.columns == 2 && unknownGrid.header && unknown.size() == 2);
    CHECK(CellText(unknownGrid.cells[0]) == "Region" && CellText(unknownGrid.cells[1]) == "Supply Run");
    CHECK(CellText(unknown[0][0]) == "Gustaberg" && unknown[0][1].text.empty() && !unknown[0][1].icon);
    const std::vector<PopupRow>& beforeRows = before.tabs.at(before.tab).rows;
    CHECK(beforeRows.size() == 2 && Lines(PopupSection{"", {beforeRows[1]}})[0].find("overseer") != std::string::npos);
    // Told by Bastok's overseer that Gustaberg's was run: Gustaberg's is Complete, dim, with a green flag, and
    // Derfland's Available with a yellow one.
    runs.Heard(GuardEvent{Nation::Bastok, {1, 0, 0, 0, 1 << (3 + 5), 0, 0, 0}}, 20);
    const PopupContent popup = BarPopupContent(BarWidget::World, state, settings);
    const PopupSection told  = ConquestCard(popup);
    const auto [grid, known] = lines(told);
    CHECK(told.tabs.at(told.tab).rows.size() == 1 && known.size() == 2);
    CHECK(CellText(known[0][0]) == "Gustaberg" && known[0][1].text == ListOf(Text("Complete", Tone::Dim)));
    CHECK(FlagTinted(known[0][1], {kGreenShift}, {kRedShift, kBlueShift}));
    CHECK(CellText(known[1][0]) == "Derfland" && known[1][1].text == ListOf(Text("Available")));
    CHECK(FlagTinted(known[1][1], {kRedShift, kGreenShift}, {kBlueShift}));
    const BarMetrics m = MetricsFor(45, BarShape::Pills);
    const auto measure = [](const Span& span, PopupFont font) {
        const float height = font == PopupFont::Title ? 24.0f : 18.0f;
        return TextSize{8.0f * static_cast<float>(span.text.size()), height, 0.3f * height, height - 1.0f};
    };
    const PopupLayout l = LayoutPopup(popup, m, false, measure, 1000.0f);
    const auto piece  = [&](auto is) { return std::ranges::find_if(l.pieces, is); };
    const auto named  = [&](const char* text) { return piece([&](const PopupPiece& p) { return p.span.text == text; }); };
    const auto isFlag = [](const PopupPiece& p) { return p.kind == PopupPiece::Kind::Icon && p.icon == Icon::Flag; };
    const auto green = piece(isFlag), name = named("Derfland"), ran = named("Gustaberg"), head = named("Supply Run");
    const auto said = named("Available"), done = named("Complete");
    CHECK(green != l.pieces.end() && name != l.pieces.end() && ran != l.pieces.end() && head != l.pieces.end());
    const auto yellow = std::find_if(std::next(green), l.pieces.end(), isFlag); // Derfland's, after Gustaberg's
    CHECK(yellow != l.pieces.end() && said != l.pieces.end() && done != l.pieces.end());
    // Each flag starts under the run's head after the names, and its word follows it after no more than a space.
    const float space = measure(Text(" "), PopupFont::Text).width, gap = said->x - (yellow->x + yellow->width);
    CHECK(head->x > name->x + name->width && green->x == head->x && yellow->x == head->x);
    CHECK(gap > 0.0f && gap <= space && done->x == said->x);
    CHECK(std::fabs((yellow->y + yellow->height / 2.0f) - (name->y + name->height / 2.0f)) < name->height / 2.0f);
    CHECK_EQ(ran->x, name->x);
    // Another nation's regions are not yours to run supplies to.
    owners[0] = Nation::SanDoria;
    state.owners = owners;
    const PopupSection all = ConquestCard(BarPopupContent(BarWidget::World, state, settings));
    CHECK(all.tabs.size() == 4 && all.tabs[1].name.text == "San d'Oria");
    CHECK((Lines(PopupSection{"", all.tabs[1].rows}) == std::vector<std::string>{"Ronfaure"}));
}

TEST(world_infos_conquest_card_says_tulia_and_movalpolos_are_unavailable_with_a_red_flag)
{
    Settings settings;
    settings.Widget(BarWidget::World).on = true;
    BarState state;
    RegionOwners owners{};
    owners[16] = owners[17] = Nation::Bastok; // Tu'Lia and Movalpolos: no overseer takes supplies there
    state.owners = owners;
    state.nation = Nation::Bastok;
    OutpostRuns runs;
    state.outposts = &runs;
    const auto rows = [&] {
        const PopupSection card = ConquestCard(BarPopupContent(BarWidget::World, state, settings));
        return card.tabs.at(card.tab).rows;
    };
    const auto noOutpost = [](const std::vector<PopupRow>& r) {
        bool all = r.size() == 1 && r[0].header && r[0].cells.size() == 6;
        for (size_t line = 1; all && line < 3; ++line)
            all = r[0].cells[line * 2 + 1].text == ListOf(Text("Unavailable", Tone::Dim)) &&
                  FlagTinted(r[0].cells[line * 2 + 1], {kRedShift}, {kGreenShift, kBlueShift});
        return all && CellText(r[0].cells[2]) == "Tu'Lia" && CellText(r[0].cells[4]) == "Movalpolos";
    };
    // Before any overseer has told, neither asks you to go and ask one.
    CHECK(noOutpost(rows()));
    // Told by Bastok's overseer that no run was made: still neither is Available.
    runs.Heard(GuardEvent{Nation::Bastok, {1, 0, 0, 0, 0, 0, 0, 0}}, 20);
    CHECK(noOutpost(rows()));
}

TEST(world_infos_conquest_card_has_your_nation_first_picked_anew_each_time_and_its_tabs_two_by_two)
{
    Settings settings;
    settings.Widget(BarWidget::World).on = true;
    BarState state;
    state.unixMs = kVanaEpochUnixMs;
    RegionOwners owners{};
    state.owners = owners;
    const auto card = [&] { return ConquestCard(BarPopupContent(BarWidget::World, state, settings)); };
    const auto names = [](const PopupSection& c) {
        std::vector<std::string> out;
        for (const PopupTab& tab : c.tabs)
            out.push_back(tab.name.text);
        return out;
    };
    CHECK((names(card()) == std::vector<std::string>{"San d'Oria", "Bastok", "Windurst", "Beastmen"})); // no nation known
    CHECK_EQ(card().tab, static_cast<size_t>(0));
    state.nation = Nation::Windurst;
    const PopupSection yours = card();
    CHECK((names(yours) == std::vector<std::string>{"Windurst", "San d'Oria", "Bastok", "Beastmen"}));
    // Each tab with its nation's crest before its name.
    CHECK(yours.tabs[0].picture == GamePicture::WindurstCrest && yours.tabs[3].picture == GamePicture::BeastmenCrest);
    CHECK(yours.tab == 0 && yours.tabsAcross == 2 && yours.tabEachOpen);
    // Its heading counts down to the tally, which the card and its picks are kept by without.
    CHECK_EQ(yours.heading, "Conquest (Next Tally in " + Countdown(SecondsToTally(state.unixMs)) + ")");
    std::map<std::string, std::string> picked{{"Conquest", "Bastok"}};
    state.pickedTabs = &picked;
    const PopupSection other = card();
    CHECK_EQ(other.tabs.at(other.tab).name.text, "Bastok");
}

namespace
{
    // Day 9, an Earthsday, at 10:00: 576 s into the airships' 864 s cycle.
    constexpr int64_t kEarthsdayTen = kVanaEpochUnixMs + (9LL * 3456 + 10 * 144) * 1000;
    template <typename T>
    int IndexOf(std::span<const T> items, const char* name, const char* T::*field)
    {
        for (size_t i = 0; i < items.size(); ++i)
            if (std::string(items[i].*field) == name) return static_cast<int>(i);
        return -1;
    }
    Settings WorldShowing(std::string_view design)
    {
        Settings settings;
        WidgetOptions& o = settings.Widget(BarWidget::World);
        o.on             = true;
        o.design         = DesignFrom(BarWidget::World, design);
        o.worldRoute     = IndexOf(TravelRoutes(), "Jeuno to San d'Oria", &TravelRoute::name);
        o.worldShop      = IndexOf(GuildShops(), "Chaupire", &GuildShop::shops);
        return settings;
    }
}

TEST(world_infos_ship_button_follows_the_nearest_ship_while_it_tracks_the_nearest)
{
    Settings settings = WorldShowing("ship |");
    BarState state;
    state.unixMs       = kEarthsdayTen;
    state.nearestRoute = static_cast<size_t>(IndexOf(TravelRoutes(), "Jeuno to Bastok", &TravelRoute::name));
    const auto shown   = [&] { return Joined(Content(BarWidget::World, state, settings).title); };
    // A picked ship stays whatever is near.
    CHECK(shown().starts_with("Jeuno to San d'Oria ("));
    settings.Widget(BarWidget::World).worldRoute = kNearestRoute;
    CHECK(shown().starts_with("Jeuno to Bastok ("));
    // The same countdown a picked ship has: its door opens at 28 s into the next cycle, 864 - 576 + 28 s from now.
    state.nearestRoute = static_cast<size_t>(IndexOf(TravelRoutes(), "Jeuno to San d'Oria", &TravelRoute::name));
    CHECK_EQ(shown(), "Jeuno to San d'Oria (Boarding in 5:16)");
    // None found yet: the button has nothing to tell, and a widget of nothing else shows its dash.
    state.nearestRoute.reset();
    CHECK_EQ(shown(), "-");
}

TEST(the_nearest_ship_is_looked_for_only_while_a_shown_ship_button_tracks_it)
{
    Settings settings = WorldShowing("ship |");
    CHECK(!NeedsOf(settings, {}).nearestShip);
    settings.Widget(BarWidget::World).worldRoute = kNearestRoute;
    CHECK(NeedsOf(settings, {}).nearestShip);
    settings.Widget(BarWidget::World).design = DesignFrom(BarWidget::World, "shop | -ship");
    CHECK(!NeedsOf(settings, {}).nearestShip);
    settings.Widget(BarWidget::World).design = DesignFrom(BarWidget::World, "ship |");
    settings.Widget(BarWidget::World).on     = false;
    CHECK(!NeedsOf(settings, {}).nearestShip);
    // A created widget with World Info's Ship button goes by World Info's Tracked Ship, and the time is read for it
    // too: which of two ships at one dock leaves next.
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | world.ship");
    CHECK(NeedsOf(settings, {}).nearestShip && NeedsOf(settings, {}).unixTime);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | world.shop");
    CHECK(!NeedsOf(settings, {}).nearestShip);
}

TEST(world_infos_buttons_each_tell_their_name_and_then_its_countdown_dim_in_parentheses)
{
    BarState state;
    state.unixMs = kEarthsdayTen;
    const auto shown = [&](std::string_view part) {
        const WidgetContent w = Content(BarWidget::World, state, WorldShowing(std::string(part) + " |"));
        return Joined(w.title);
    };
    // The airship's door opens at 28 s into the next cycle: 864 - 576 + 28 s from now.
    CHECK_EQ(shown("ship"), "Jeuno to San d'Oria (Boarding in 5:16)");
    // 100 s into a cycle its door is open, and it says when it leaves.
    state.unixMs = kVanaEpochUnixMs + 864LL * 1000 + 100 * 1000;
    CHECK_EQ(shown("ship"), "Jeuno to San d'Oria (Departing in 1:22)");
    state.unixMs = kEarthsdayTen;
    // Open until 21:00, 11 Vana'diel hours away: it says when it closes, and not that it is open.
    CHECK_EQ(shown("shop"), "Woodworking (Closes in 26:24)");
    // Closed, it says when it opens.
    state.unixMs = kEarthsdayTen + static_cast<int64_t>(27 * 60 * 1000);
    CHECK(shown("shop").starts_with("Woodworking (Opens in "));
    state.unixMs = kEarthsdayTen;
    // The RSE and the moon are the pop-out's alone.
    CHECK(std::ranges::find(PartsOf(BarWidget::World), WidgetPart::WorldShip) != PartsOf(BarWidget::World).end());
    CHECK(PartsOf(BarWidget::World).size() == 9);
    // Day 9 is day 47 of the moon's cycle, in the ores' days 45 to 51: they close at day 14, 5 days less 10 hours away.
    CHECK_EQ(shown("ores"), "Ores (Closes in 4:24:00)");
    // 2026-10-08 09:00 is day 69, 60 days before the next day 45, less 9 hours of today.
    state.unixMs = 1791417600000LL;
    CHECK_EQ(shown("ores"), "Ores (Opens in 57:14:24)");
    state.unixMs = kEarthsdayTen;
    // The name in the line's tone, the countdown dim.
    const WidgetContent ship = Content(BarWidget::World, state, WorldShowing("ship |"));
    CHECK(ship.title.front().tone == Tone::Normal && ship.title.back().tone == Tone::Dim);
    // Two on the panel at once, a line each.
    const WidgetContent both = Content(BarWidget::World, state, WorldShowing("ship | shop"));
    CHECK(Joined(both.title).starts_with("Jeuno") && Joined(both.subtitle).starts_with("Woodworking"));
}

TEST(the_world_info_popup_has_conquest_beside_travel_over_the_calendar_and_guilds_under_them)
{
    BarState state;
    state.unixMs = kEarthsdayTen;
    state.zone   = 79;
    const Settings settings = WorldShowing("ship |");
    const PopupContent all  = PanelPopupContent(BarWidget::World, state, settings);
    std::vector<std::string> headings;
    for (const PopupSection& section : all.sections)
        headings.push_back(std::string(CardKey(section.heading)));
    CHECK((headings == std::vector<std::string>{"Conquest", "Travel", "Calendar", "Guilds"}));
    CHECK(!all.sections[0].beside && all.sections[1].beside && !all.sections[1].under && all.sections[2].under &&
          !all.sections[2].beside && !all.sections[3].beside && !all.sections[3].under);
    const std::vector<std::string> lines = Lines(all.sections[2]);
    // Who, then where and when on the right, the time last and alone; the tally is in the Conquest card's heading.
    CHECK_EQ(lines.size(), static_cast<size_t>(11));
    CHECK_EQ(lines[0], "RSE Hume Female Gusgen Mines");
    CHECK_EQ(lines[1], std::string("Next RSE Elvaan Male ") + RseAt(kEarthsdayTen, 1).place + kDot + "6:19:12");
    // Day 9 is day 47 of the moon's cycle, 10 hours (1440 s) in: each line counts to the day its phase starts, by the
    // cycle days of the facts (Waxing Crescent 45 to 58, First Quarter from 59, Waxing Gibbous 66, Full 80, Waning
    // Gibbous 3, Last Quarter 17, Waning Crescent 25, New 38), and the ores to day 52, where they end.
    const auto in = [](int days) { return Countdown(days * 3456.0 - 1440.0); };
    CHECK_EQ(lines[2], "Elemental Ores Closes in " + in(5));
    CHECK_EQ(lines[3], "Waxing Crescent Ends in " + in(12));
    CHECK_EQ(lines[4], "First Quarter In " + in(12));
    CHECK_EQ(lines[5], "Waxing Gibbous In " + in(19));
    CHECK_EQ(lines[6], "Full Moon In " + in(33));
    CHECK_EQ(lines[7], "Waning Gibbous In " + in(40));
    CHECK_EQ(lines[8], "Last Quarter In " + in(54));
    CHECK_EQ(lines[9], "Waning Crescent In " + in(62));
    CHECK_EQ(lines[10], "New Moon In " + in(75));
    for (const PopupRow& row : all.sections[2].rows)
    {
        CHECK(row.kind == RowKind::Pair);
        CHECK(row.cells[0].text.front().tone == Tone::Dim); // the line's name
    }
    CHECK_EQ(all.sections[2].rows[1].cells[1].text.back().text, "6:19:12");
    // At 2026-10-08 09:00, day 69 (64% waxing gibbous): the ores open on the next day 45, 60 days less 9 hours on,
    // and the phase now ends at day 80, eleven days less 9 hours on.
    state.unixMs = 1791417600000LL;
    const std::vector<std::string> later = Lines(PanelPopupContent(BarWidget::World, state, settings).sections[2]);
    CHECK_EQ(later[2], "Elemental Ores Opens in " + Countdown(60 * 3456.0 - 9 * 144.0));
    CHECK_EQ(later[3], "Waxing Gibbous Ends in " + Countdown(11 * 3456.0 - 9 * 144.0));
    CHECK_EQ(later[4], "Full Moon In " + Countdown(11 * 3456.0 - 9 * 144.0));
}

TEST(each_kind_of_ship_has_a_tab_of_its_routes)
{
    BarState state;
    state.unixMs = kEarthsdayTen;
    const Settings settings = WorldShowing("ship |");
    const auto travel = [&] { return BarPopupContent(BarWidget::World, state, settings).sections.at(1); };
    // A tab a kind, the first picked until another is.
    const PopupSection first = travel();
    CHECK_EQ(first.heading, "Travel");
    std::vector<std::string> kinds;
    for (const PopupTab& tab : first.tabs)
        kinds.push_back(tab.name.text);
    CHECK((kinds == std::vector<std::string>{"Airships", "Boats", "Manaclipper", "Barge"}));
    CHECK(first.tab == 0 && first.rows.empty());
    // Each tab lists its kind's routes, set in, in three columns: the route, whether the ship boards or departs
    // next against its right, and how long until it does, centered.
    const auto airships = std::ranges::count_if(TravelRoutes(), [](const TravelRoute& r) { return std::string(r.group) == "Airships"; });
    const auto rows = [](const PopupTab& tab) {
        CHECK(tab.rows.size() == 1 && tab.rows[0].kind == RowKind::Grid && tab.rows[0].columns == 3 && tab.rows[0].nested &&
              !tab.rows[0].spread && tab.rows[0].trailing); // the stage and time against the card's right
        std::vector<std::array<std::string, 3>> out;
        const std::vector<PopupCell>& cells = tab.rows[0].cells;
        for (size_t i = 0; i + 2 < cells.size(); i += 3)
        {
            CHECK(cells[i + 1].align == Align::Right && cells[i + 2].align == Align::Center && cells[i + 2].text.size() == 1);
            out.push_back({Joined(cells[i].text), Joined(cells[i + 1].text), Joined(cells[i + 2].text)});
        }
        return out;
    };
    const auto route = [&](const PopupTab& tab, const char* name) {
        for (const std::array<std::string, 3>& r : rows(tab))
            if (r[0] == name) return r;
        return std::array<std::string, 3>{};
    };
    CHECK_EQ(rows(first.tabs[0]).size(), static_cast<size_t>(airships));
    CHECK((route(first.tabs[0], "Jeuno to San d'Oria") == std::array<std::string, 3>{"Jeuno to San d'Oria", "Boarding in", "5:16"}));
    // Picking Boats picks its tab.
    std::map<std::string, std::string> picked{{"Travel", "Boats"}};
    state.pickedTabs = &picked;
    CHECK_EQ(travel().tab, static_cast<size_t>(1));
    picked["Travel"] = "Airships";
    state.unixMs = kVanaEpochUnixMs + 864LL * 1000 + 100 * 1000; // 100 s into a cycle: its door opened at 28 s
    CHECK((route(travel().tabs[0], "Jeuno to San d'Oria") == std::array<std::string, 3>{"Jeuno to San d'Oria", "Departing in", "1:22"}));
}

TEST(the_guilds_card_shows_the_saved_guild_whatever_was_picked_before_and_its_first_for_a_guild_it_lacks)
{
    BarState state;
    state.unixMs      = kEarthsdayTen;
    Settings settings = WorldShowing("ship |");
    const auto shown  = [&] {
        const PopupSection guilds = BarPopupContent(BarWidget::World, state, settings).sections.at(3);
        return guilds.tabs[guilds.tab].name.text;
    };
    const std::string first = GuildShops().front().guild, last = GuildShops().back().guild;
    CHECK(first != last);
    settings.guildTab = last; // after a reload, nothing picked since
    CHECK_EQ(shown(), last);
    // A pick goes into the settings at once, so one picked before a Revert or a profile switch shows no more.
    const std::map<std::string, std::string> picked{{kGuildsCard, first}};
    state.pickedTabs = &picked;
    CHECK_EQ(shown(), last);
    settings.guildTab = "Chips";
    CHECK_EQ(shown(), first);
}

TEST(each_guild_has_a_tab_of_its_shops_each_on_two_lines_who_and_where_then_its_hours)
{
    BarState state;
    state.unixMs = kEarthsdayTen;
    Settings settings = WorldShowing("ship |");
    const auto guilds = [&] { return BarPopupContent(BarWidget::World, state, settings).sections.at(3); };
    // A tab a guild, in the shops' order; no goblins selling chips among them.
    std::vector<std::string> names;
    std::map<std::string, int> count; // each guild's shops
    for (const GuildShop& shop : GuildShops())
    {
        if (names.empty() || names.back() != shop.guild) names.push_back(shop.guild);
        ++count[shop.guild];
    }
    CHECK(std::ranges::find(names, "Chips") == names.end());
    const PopupSection section = guilds();
    CHECK_EQ(section.heading, "Guilds");
    CHECK_EQ(section.tabs.size(), names.size());
    for (size_t i = 0; i < names.size(); ++i)
    {
        const PopupTab& tab = section.tabs[i];
        CHECK(tab.name == Text(names[i])); // every tab in one color
        // A title over the box of hours, with no count of the open ones.
        CHECK(!tab.rows[0].nested && tab.rows[0].cells[0].text == ListOf(Text("Shop Hours", Tone::Heading)));
    }
    // Each shop a row of its own in one socket, stacked: who and where, then under it open or closed and when that
    // changes, in parentheses.
    settings.guildTab = "Woodworking";
    const PopupSection woodworking = guilds();
    const std::vector<PopupRow>& rows = woodworking.tabs[woodworking.tab].rows;
    CHECK(woodworking.tabs[woodworking.tab].name.text == "Woodworking");
    const auto shops = std::ranges::find_if(rows, [](const PopupRow& r) { return r.beside; }); // the turn-ins' title
    CHECK_EQ(static_cast<size_t>(shops - rows.begin()), static_cast<size_t>(1 + count["Woodworking"]));
    for (auto row = rows.begin() + 1; row != shops; ++row)
        CHECK(row->nested && row->stacked && row->kind == RowKind::Grid && row->columns == 1 && row->cells.size() == 2);
    CHECK_EQ(rows[1].scroll, "Guilds/Woodworking");
    const auto at = std::ranges::find_if(rows.begin() + 1, shops, [](const PopupRow& r) {
        return Joined(r.cells[0].text) == "Chaupire, Northern San d'Oria";
    });
    CHECK(at != shops);
    // Open until 21:00, 11 Vana'diel hours away.
    CHECK_EQ(Joined(at->cells[1].text), "Open (closes in 26:24)");
    CHECK(at->cells[1].text.back().tone == Tone::Dim && at->cells[0].text.front().tone == Tone::Normal);
}

TEST(todays_turn_ins_say_when_they_reset_amber_under_two_hours_and_red_under_one)
{
    // 1970-01-01 to 2026-12-03: 56 years with 14 leap days, then January to November and 2 days more. The day resets
    // at midnight in Japan, 15:00 UTC.
    constexpr int64_t kDays    = 56 * 365 + 14 + 334 + 2;
    constexpr int64_t kResetMs = (kDays * 86'400 + 15 * 3'600) * 1000;
    constexpr int64_t kHourMs = 3'600'000, kSecondMs = 1000;
    Settings settings = WorldShowing("ship |");
    settings.guildTab = "Fishing";
    BarState state;
    const auto heading = [&](int64_t before) {
        state.unixMs              = kResetMs - before;
        const PopupSection guilds = BarPopupContent(BarWidget::World, state, settings).sections.at(3);
        const std::vector<PopupRow>& rows = guilds.tabs[guilds.tab].rows;
        return std::ranges::find_if(rows, &PopupRow::beside)->cells.at(0).text;
    };
    const std::vector<Span> three = heading(3 * kHourMs);
    CHECK(three.size() == 2 && three[0] == Text("Today's Turn-ins", Tone::Heading));
    CHECK(three[1] == Text(" (resets in 3:00:00)", Tone::Heading));
    CHECK(heading(2 * kHourMs)[1].tone == Tone::Heading); // less than 2 hours, not 2 hours
    CHECK(heading(2 * kHourMs - kSecondMs)[1] == Colored(" (resets in 1:59:59)", kWarningColor));
    CHECK(heading(kHourMs)[1] == Colored(" (resets in 1:00:00)", kWarningColor));
    CHECK(heading(kHourMs - kSecondMs)[1] == Colored(" (resets in 59:59)", kAlarmColor));
}

TEST(a_guilds_shops_scroll_beside_its_turn_ins_so_fishing_is_no_taller_than_cooking)
{
    BarState state;
    state.unixMs = kVanaEpochUnixMs;
    GuildPatterns today; // day 0: every rank asks for the table's first, so each table has all 8 ranks
    for (std::vector<GuildTurnIn>& guild : today.guilds)
        guild = {GuildTurnIn{0, 16, "Flute", 12, 1120}, GuildTurnIn{0, 17, "Flute +1", 14, 1120}};
    state.turnIns = &today;
    Settings settings = WorldShowing("ship |");
    const BarMetrics m = MetricsFor(45, BarShape::Pills);
    const auto measure = [](const Span& span, PopupFont font) {
        const float height = font == PopupFont::Title ? 24.0f : 18.0f;
        return TextSize{8.0f * static_cast<float>(span.text.size()), height, 0.3f * height, height - 1.0f};
    };
    const auto laid = [&](const char* guild) {
        settings.guildTab = guild;
        PopupContent alone;
        alone.sections = {BarPopupContent(BarWidget::World, state, settings).sections.at(3)};
        return LayoutPopup(alone, m, false, measure, 1000.0f);
    };
    std::map<std::string, size_t> count;
    for (const GuildShop& shop : GuildShops())
        ++count[shop.guild];
    const auto card = [](const PopupLayout& l) { return *std::ranges::find(l.pieces, PopupPiece::Kind::Card, &PopupPiece::kind); };
    const PopupLayout fishing = laid("Fishing"), cooking = laid("Cooking"), smithing = laid("Smithing");
    CHECK(count["Fishing"] > 4 && count["Cooking"] == 1 && count["Smithing"] == 4);
    // Fishing's shops scroll, 4 at a time; Smithing's 4 fit.
    CHECK(fishing.scrolls.size() == 1 && fishing.scrolls.front().key == "Guilds/Fishing" &&
          fishing.scrolls.front().most == count["Fishing"] - 4);
    CHECK(smithing.scrolls.empty());
    // The shops' socket ends where the turn-ins' does, and the card is no taller than one with a single shop.
    std::vector<const PopupPiece*> sockets;
    for (const PopupPiece& p : fishing.pieces)
        if (p.kind == PopupPiece::Kind::Socket) sockets.push_back(&p);
    CHECK_EQ(sockets.size(), 2u);
    CHECK(std::fabs(sockets[0]->y + sockets[0]->height - (sockets[1]->y + sockets[1]->height)) < 0.01f);
    CHECK(card(fishing).height <= card(cooking).height);
    CHECK(card(smithing).height <= card(cooking).height);
}

TEST(a_guild_turn_in_button_shows_the_item_your_rank_is_asked_for_today_and_its_points)
{
    BarState state;
    state.unixMs = kVanaEpochUnixMs;
    GuildPatterns today;
    today.guilds[0] = {GuildTurnIn{0, 17, "Flute +1", 14, 1120}, GuildTurnIn{0, 16, "Flute", 12, 1120},
        GuildTurnIn{2, 30, "Darksteel Cuisses", 6500, 7400}, GuildTurnIn{2, 31, "Dst. Cuisses +1", 7150, 7040},
        GuildTurnIn{3, 40, "", 90, 2000}};
    today.guilds[4] = {GuildTurnIn{0, 50, "Linen Robe", 120, 1500}};
    Crafts crafts{};
    crafts[0] = CraftSkill{1, 23}; // Fishing, the highest
    crafts[4] = CraftSkill{0, 10}; // Clothcraft, the second
    std::array<int, 2> picks{kAutoGuild, kAutoGuild};
    const auto shown = [&](const char* part) {
        Settings settings = WorldShowing(std::string(part) + " |");
        settings.Widget(BarWidget::World).worldTurnIns = picks;
        return Content(BarWidget::World, state, settings).title;
    };
    // Nothing until both the day's table and your skills are in: the widget's dash, as with nothing on it.
    CHECK_EQ(Joined(shown("turnin1")), "-");
    state.turnIns = &today;
    CHECK_EQ(Joined(shown("turnin1")), "-");
    state.crafts  = crafts;
    state.turnIns = nullptr;
    CHECK_EQ(Joined(shown("turnin1")), "-");
    state.turnIns = &today;
    // Day 0, a Recruit asks as a Novice for the table's first rank: its picture, a space, the NQ name, then NQ/HQ points.
    const std::vector<Span> fishing = shown("turnin1");
    CHECK_EQ(Joined(fishing), " Flute (12/14)");
    CHECK_EQ(fishing.front().item, 16);
    // Auto on the second button is your second highest craft.
    CHECK_EQ(Joined(shown("turnin2")), " Linen Robe (120)");
    // A guild picked by name, whatever your levels.
    picks = {4, 0}; // Clothcraft, Fishing
    CHECK(Joined(shown("turnin1")) == " Linen Robe (120)" && Joined(shown("turnin2")) == " Flute (12/14)");
    // One with no turn-in today: nothing.
    picks[0] = 8; // Cooking
    CHECK_EQ(Joined(shown("turnin1")), "-");
    picks = {kAutoGuild, kAutoGuild};
    // Day 2: the third rank, its points grouped.
    constexpr int64_t kDayMs = 86'400'000;
    state.unixMs = kVanaEpochUnixMs + 2 * kDayMs;
    CHECK_EQ(Joined(shown("turnin1")), " Darksteel Cuisses (6,500/7,150)");
    // Day 3 as a Novice: 3 % 4, one item with no name from the site and no high quality.
    (*state.crafts)[0].rank = kNovice;
    state.unixMs            = kVanaEpochUnixMs + 3 * kDayMs;
    CHECK_EQ(Joined(shown("turnin1")), " Item 40 (90)");
}

TEST(a_craft_guilds_tab_lists_todays_turn_ins_apart_from_its_shops_with_yours_lit)
{
    BarState state;
    state.unixMs = kEarthsdayTen;
    Settings settings = WorldShowing("ship |");
    settings.guildTab = "Fishing";
    const auto fishing = [&] {
        const PopupSection guilds = BarPopupContent(BarWidget::World, state, settings).sections.at(3);
        return guilds.tabs[guilds.tab].rows;
    };
    // The shops in one socket under their title, the turn-ins beside them under a line of their own in another.
    std::vector<PopupRow> rows = fishing();
    const size_t title = static_cast<size_t>(std::ranges::find_if(rows, &PopupRow::beside) - rows.begin());
    CHECK(rows.size() == title + 2 && !rows[0].nested && rows[1].nested && rows[title - 1].nested);
    CHECK(!rows[title].nested && rows[title + 1].nested && !rows[title + 1].beside);
    CHECK(Lines(PopupSection{"", {rows[title]}}).front().starts_with("Today's Turn-ins (resets in "));
    // Not fetched yet, it says so.
    CHECK_EQ(Lines(PopupSection{"", {rows[title + 1]}}).front(), "They come from phoenix-xi.com");
    state.turnInsFailed = true;
    CHECK_EQ(Lines(PopupSection{"", {fishing()[title + 1]}}).front(), "phoenix-xi.com did not answer; trying again soon");
    // A rank's item and its high quality on one row, the high quality in brackets: the +1, or else the one worth more,
    // or else the second; the most a day once, or both where they differ.
    GuildPatterns today;
    today.guilds[0] = {GuildTurnIn{0, 17, "Flute +1", 14, 1120}, GuildTurnIn{0, 16, "Flute", 12, 1120},
        GuildTurnIn{1, 20, "Roasted Corn", 31, 1280}, GuildTurnIn{1, 21, "Grilled Corn", 37, 1280},
        GuildTurnIn{2, 30, "Darksteel Cuisses", 6500, 7400}, GuildTurnIn{2, 31, "Dst. Cuisses +1", 7150, 7040},
        GuildTurnIn{3, 40, "", 90, 2000}, GuildTurnIn{4, 16928, "Hellfire Sword", 3488, 7000},
        GuildTurnIn{4, 16594, "Inferno Sword", 3488, 7000}};
    state.turnIns = &today;
    state.crafts  = Crafts{CraftSkill{1}};
    const auto grid = [&] { return fishing().back(); };
    const auto text = [](const PopupRow& g, size_t row, size_t column) { return Joined(g.cells[6 * row + column].text); };
    // Day 0 of Phoenix's epoch: Novice to Expert are each asked for the table's first; a Recruit asks as a Novice, so
    // that row is yours, starred and lit.
    PopupRow day = grid();
    CHECK(day.kind == RowKind::Grid && day.columns == 6 && day.nested && day.header && day.scroll == "Guilds/Fishing/Turn-ins");
    CHECK(day.roomy); // its columns further apart than the shops'

    CHECK_EQ(day.cells.size(), static_cast<size_t>(6 * 9));
    CHECK(text(day, 0, 0) == "Rank" && text(day, 0, 1) == "NQ Item" && text(day, 0, 2) == "Points" &&
          text(day, 0, 3) == "HQ Item" && text(day, 0, 4) == "Points" && text(day, 0, 5) == "Max Points");
    // Each rank's item and its high quality in columns of their own, each with its picture.
    CHECK(text(day, 1, 0) == "Novice" && text(day, 1, 1) == "Flute" && day.cells[7].item == 16 && text(day, 1, 2) == "12" &&
          text(day, 1, 3) == "Flute +1" && day.cells[9].item == 17 && text(day, 1, 4) == "14" && text(day, 1, 5) == "1,120");
    CHECK(day.cells[6].star && day.cells[7].text.front().tone == Tone::Heading && day.cells[9].text.front().tone == Tone::Heading);
    CHECK(text(day, 2, 0) == "Apprentice" && !day.cells[12].star && day.cells[13].text.front().tone == Tone::Normal);
    CHECK(text(day, 8, 0) == "Expert" && text(day, 8, 1) == "Flute");
    // An Expert's own row is Expert's.
    state.crafts = Crafts{CraftSkill{10}};
    day          = grid();
    CHECK(!day.cells[6].star && day.cells[6 * 8].star);
    // Day 2: every rank is asked for the third; both most-a-days where they differ.
    constexpr int64_t kDayMs = 86'400'000;
    state.unixMs = kVanaEpochUnixMs + 2 * kDayMs;
    day          = grid();
    CHECK(text(day, 1, 1) == "Darksteel Cuisses" && text(day, 1, 3) == "Dst. Cuisses +1" && text(day, 1, 5) == "7,400 [7,040]");
    // Day 13: Novice 13 % 4, Apprentice 13 % 5, Journeyman 13 % 6, Craftsman 13 % 7 and Artisan 13 % 8 (none in this
    // table, so left out), Adept 13 % 9, Veteran and Expert 13 % 10.
    state.unixMs = kVanaEpochUnixMs + 13 * kDayMs;
    day          = grid();
    CHECK_EQ(day.cells.size(), static_cast<size_t>(6 * 7));
    CHECK(text(day, 1, 0) == "Novice" && text(day, 1, 1) == "Roasted Corn" && text(day, 1, 3) == "Grilled Corn" &&
          text(day, 1, 2) == "31" && text(day, 1, 4) == "37");
    // One item, no name from the site: no high quality, its cells left empty.
    CHECK(text(day, 2, 0) == "Apprentice" && text(day, 2, 1) == "Item 40" && text(day, 2, 2) == "90" && text(day, 2, 3).empty() &&
          day.cells[6 * 2 + 3].item == 0 && text(day, 2, 4).empty());
    CHECK(text(day, 3, 0) == "Journeyman" && text(day, 3, 1) == "Roasted Corn");
    // Worth the same and neither a +1, listed high quality first: Phoenix's recipes say which is which.
    CHECK(text(day, 4, 0) == "Adept" && text(day, 4, 1) == "Inferno Sword" && day.cells[6 * 4 + 1].item == 16594 &&
          text(day, 4, 3) == "Hellfire Sword" && text(day, 4, 4) == "3,488");
    CHECK(text(day, 5, 0) == "Veteran" && text(day, 5, 1) == "Item 40" && text(day, 6, 0) == "Expert" && text(day, 6, 1) == "Item 40");
    // A guild that takes no turn-ins has none.
    settings.guildTab = "Tenshodo";
    const PopupSection guilds = BarPopupContent(BarWidget::World, state, settings).sections.at(3);
    CHECK(guilds.tabs[guilds.tab].name.text == "Tenshodo" && std::ranges::none_of(guilds.tabs[guilds.tab].rows, &PopupRow::beside));
}

TEST(the_forecast_pop_out_puts_today_beside_the_forecast_over_the_elements)
{
    Settings settings;
    BarState state;
    state.zone   = 103;
    state.unixMs = kVanaEpochUnixMs + 777LL * 3456 * 1000;
    const PopupContent popup = PanelPopupContent(BarWidget::Weather, state, settings);
    const BarMetrics m = MetricsFor(45, BarShape::Pills);
    const auto measure = [](const Span& span, PopupFont font) {
        const float height = font == PopupFont::Title ? 24.0f : 18.0f;
        return TextSize{8.0f * static_cast<float>(span.text.size()), height, 0.3f * height, height - 1.0f};
    };
    std::vector<const PopupPiece*> cards;
    const PopupLayout l = LayoutPopup(popup, m, false, measure, 1000.0f);
    for (const PopupPiece& p : l.pieces)
        if (p.kind == PopupPiece::Kind::Card) cards.push_back(&p);
    CHECK_EQ(cards.size(), static_cast<size_t>(3));
    CHECK(cards[0]->y == cards[1]->y && cards[1]->x > cards[0]->x + cards[0]->width && cards[0]->height == cards[1]->height);
    CHECK(cards[2]->y > cards[0]->y + cards[0]->height && cards[2]->x == cards[0]->x &&
          cards[2]->width > cards[0]->width + cards[1]->width);
}

TEST(a_combined_pills_popup_joins_the_titles_and_cards_of_each_widget_shown_with_one)
{
    Settings settings;
    BarState state;
    settings.Widget(BarWidget::Bags).combine = PanelWidget{BarWidget::Currency};
    settings.Widget(BarWidget::Currency).combine  = PanelWidget{BarWidget::EarthTime};
    settings.Widget(BarWidget::EarthTime).on = false; // in the pill, but shown nowhere
    const PopupContent bags = BarPopupContent(BarWidget::Bags, state, settings);
    const PopupContent gil  = BarPopupContent(BarWidget::Currency, state, settings);
    const PopupContent both = PanelPopupContent(BarWidget::Bags, state, settings);
    std::vector<Span> title = bags.title;
    title.push_back(Span{kDot, Tone::Dim});
    title.insert(title.end(), gil.title.begin(), gil.title.end());
    CHECK(both.title == title);
    std::vector<PopupSection> sections = bags.sections;
    sections.insert(sections.end(), gil.sections.begin(), gil.sections.end());
    // Each headed card collapses under the pill's first widget's name.
    for (PopupSection& section : sections)
        if (!section.heading.empty()) section.collapsePress = kCollapsePress + CollapseKey(BarWidget::Bags, section.heading);
    CHECK(both.sections == sections);
    // A widget alone has its own popup, with its clone chip.
    PopupContent alone = BarPopupContent(BarWidget::EarthTime, state, settings);
    alone.clonePress   = std::string(kWidgetClonePress) + std::to_string(SlotOf(BarWidget::EarthTime));
    for (PopupSection& section : alone.sections)
        if (!section.heading.empty()) section.collapsePress = kCollapsePress + CollapseKey(BarWidget::EarthTime, section.heading);
    CHECK(PanelPopupContent(BarWidget::EarthTime, state, settings) == alone);
    // A combined pill whose first widget is switched off has its partner's popup alone.
    settings.Widget(BarWidget::Bags).on = false;
    PopupContent partner = gil;
    partner.clonePress   = std::string(kWidgetClonePress) + std::to_string(SlotOf(BarWidget::Bags)); // the pill's
    for (PopupSection& section : partner.sections)
        if (!section.heading.empty()) section.collapsePress = kCollapsePress + CollapseKey(BarWidget::Bags, section.heading);
    CHECK(PanelPopupContent(BarWidget::Bags, state, settings) == partner);
}

TEST(two_linked_copies_of_a_widget_show_its_title_and_cards_once)
{
    // Zone linked with a second Zone: the same zone, region and influence.
    Settings settings;
    BarState state;
    state.zone = 103;
    const PopupContent zone = PanelPopupContent(BarWidget::Zone, state, settings);
    CHECK(!zone.sections.empty()); // Zulkheim's boat and Selbina's shops
    const PanelWidget second{BarWidget::Zone, 1};
    settings.barSections[0].push_back(second);
    settings.Widget(second).on               = true;
    settings.Widget(BarWidget::Zone).combine = second;
    const PopupContent linked = PanelPopupContent(BarWidget::Zone, state, settings);
    CHECK(linked.title == zone.title && linked.sections == zone.sections);
    CHECK(Content(second, state, settings).shown); // on the panel, beside the first
    // Two widgets of a kind with different cards keep both.
    settings.Widget(BarWidget::Currency).combine = PanelWidget{BarWidget::Bags};
    const PopupContent gilBags = PanelPopupContent(BarWidget::Currency, state, settings);
    CHECK(gilBags.sections.size() == BarPopupContent(BarWidget::Currency, state, settings).sections.size() +
                                         BarPopupContent(BarWidget::Bags, state, settings).sections.size());
}

TEST(a_link_puts_the_linked_widget_just_after_its_own_in_the_saved_layout)
{
    Settings s;
    s.Widget(BarWidget::Zone).combine = PanelWidget{BarWidget::Currency}; // Gil sits on the right
    const Settings clamped = Clamp(s);
    CHECK(clamped.barSections == Panel(s).placement);
    const std::vector<PanelWidget>& left = clamped.barSections[static_cast<int>(BarSection::Left)];
    const auto zone = std::ranges::find(left, PanelWidget{BarWidget::Zone});
    CHECK(zone != left.end() && zone + 1 != left.end() && *(zone + 1) == PanelWidget{BarWidget::Currency});
}

TEST(a_linked_pills_settings_are_its_widgets_that_are_on)
{
    Settings s;
    s.Widget(BarWidget::Bags).combine     = PanelWidget{BarWidget::Currency};
    s.Widget(BarWidget::Currency).combine = PanelWidget{BarWidget::EarthTime};
    CHECK((PillSettings(s, BarWidget::Bags) == std::vector<PanelWidget>{BarWidget::Bags, BarWidget::Currency, BarWidget::EarthTime}));
    s.Widget(BarWidget::Currency).on = false;
    CHECK((PillSettings(s, BarWidget::Bags) == std::vector<PanelWidget>{BarWidget::Bags, BarWidget::EarthTime}));
    s.Widget(BarWidget::EarthTime).on = false; // one left on: as a widget alone
    CHECK((PillSettings(s, BarWidget::Bags) == std::vector<PanelWidget>{BarWidget::Bags}));
    s.Widget(BarWidget::Bags).on = false; // none on: the pill's own
    CHECK((PillSettings(s, BarWidget::Bags) == std::vector<PanelWidget>{BarWidget::Bags}));
}

TEST(a_combined_pills_open_popup_gathers_what_each_of_its_widgets_needs)
{
    Settings settings;
    settings.Widget(BarWidget::Zone).on       = true;
    settings.Widget(BarWidget::World).on      = true;
    settings.Widget(BarWidget::Zone).combine  = PanelWidget{BarWidget::World};
    settings.Widget(BarWidget::Currency).combine   = PanelWidget{BarWidget::Bags};
    CHECK(NeedsOf(settings, {BarWidget::Zone}).conquest);
    CHECK(NeedsOf(settings, {BarWidget::Currency}).containers == kContainerCount);
    CHECK(!NeedsOf(settings, {BarWidget::Weather}).conquest);
}

TEST(the_standings_are_asked_for_while_the_zone_or_a_world_info_showing_a_nation_is_on_the_panel)
{
    Settings settings;
    settings.Widget(BarWidget::Zone).on  = false;
    settings.Widget(BarWidget::World).on = true;
    CHECK(!StandingsShown(settings, {})); // its next ship
    settings.Widget(BarWidget::World).design = DesignFrom(BarWidget::World, "ship | windurst");
    CHECK(StandingsShown(settings, {}));
    settings.Widget(BarWidget::World).on = false;
    CHECK(!StandingsShown(settings, {}));
    settings.Widget(BarWidget::Zone).on = true;
    CHECK(StandingsShown(settings, {}));
}

TEST(the_turn_ins_are_fetched_while_world_info_its_pop_out_or_a_created_widget_with_a_turn_in_button_shows)
{
    Settings settings;
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | world.ship");
    CHECK(!TurnInsShown(settings, {}));
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | world.turnin2");
    CHECK(TurnInsShown(settings, {}));
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | world.turnin1");
    CHECK(TurnInsShown(settings, {}));
    settings.Widget(made).on = false;
    CHECK(!TurnInsShown(settings, {}));
    settings.Widget(BarWidget::World).on = true;
    CHECK(TurnInsShown(settings, {}));
}

TEST(a_designer_chip_shows_its_parts_picture_as_the_game_is_now_or_a_stand_in)
{
    Settings settings;
    BarState state;
    state.unixMs  = kVanaEpochUnixMs;
    state.weather = Weather::DustStorm;
    const auto mark = [](const std::array<PartMark, kWidgetPartCount>& marks, WidgetPart part) {
        return marks[static_cast<size_t>(part)];
    };
    // The Weather's settings open: its icon is the dust storm's; the Target's, with no target, its stand-ins.
    const auto marks = PartMarksNow({PanelWidget{BarWidget::Weather}, PanelWidget{BarWidget::Target}}, state, settings);
    const std::vector<Icon> storm = Content(BarWidget::Weather, state, settings).icons; // the icon it leads with
    CHECK(!storm.empty() && mark(marks, WidgetPart::WeatherIcon) == PartMark{storm.front()});
    CHECK(mark(marks, WidgetPart::WeatherIcon) != DefaultMark(WidgetPart::WeatherIcon));
    CHECK(mark(marks, WidgetPart::TargetAggro) == DefaultMark(WidgetPart::TargetAggro));
    CHECK(mark(marks, WidgetPart::CurrencyCoin).icon == Icon::Gil);
    CHECK(mark(marks, WidgetPart::WeatherName) == PartMark{});
    // A mob targeted: its own aggression icon.
    const ActorInfo goblin = Goblin();
    state.target = &goblin;
    CHECK(mark(PartMarksNow({PanelWidget{BarWidget::Target}}, state, settings), WidgetPart::TargetAggro) ==
          PartMark{Icon::AggroNQ});
}

TEST(the_settings_widget_is_its_cog_alone_with_no_popup_copies_or_alignment)
{
    Settings settings;
    BarState state;
    CHECK(!Content(BarWidget::Settings, state, settings).shown); // off on a new install
    settings.Widget(BarWidget::Settings).on = true;
    const WidgetContent w = Content(BarWidget::Settings, state, settings);
    CHECK(w.shown && w.cog && !w.hasPopup && w.title.empty() && w.subtitle.empty() && w.icons.empty());
    CHECK(BarPopupContent(BarWidget::Settings, state, settings).sections.empty());
    CHECK(!CloneWidget(settings, BarWidget::Settings) && !HasCopies(BarWidget::Settings) && !Combines(BarWidget::Settings));
    CHECK(!Aligns(BarWidget::Settings) && !Aligns(BarWidget::GameHelp) && Aligns(BarWidget::Currency));
}

namespace
{
    // Each card's heading without its brackets, and whether it joins the row of the one before.
    std::vector<std::pair<std::string, bool>> Rows(const PopupContent& popup)
    {
        std::vector<std::pair<std::string, bool>> rows;
        for (const PopupSection& s : popup.sections)
            rows.emplace_back(std::string(CardKey(s.heading)), s.beside);
        return rows;
    }

    // The Zone in West Ronfaure with its influence known.
    BarState RonfaureState()
    {
        BarState state;
        state.zone   = 100;
        state.unixMs = 1791527400000;
        RegionOwners owners{};
        owners[0]    = Nation::SanDoria;
        state.owners = owners;
        state.shares =
            RegionShares{{{Nation::SanDoria, 61}, {Nation::Bastok, 21}, {Nation::Windurst, 11}, {Nation::Beastmen, 5}}};
        return state;
    }
}

TEST(a_pop_out_shows_any_widgets_cards_in_its_designs_rows_each_from_its_own_widget)
{
    Settings settings;
    const BarState state = RonfaureState();
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).popup = PopupDesign{{{CardKind::ZoneInfluence, CardKind::WeatherToday},
        {CardKind::CurrencyFavorites}}};
    const PopupContent zone = PanelPopupContent(made, state, settings);
    CHECK((Rows(zone) == std::vector<std::pair<std::string, bool>>{{"Influence", false}, {"Today", true}, {"Favorites", false}}));
    CHECK(Joined(zone.title) == "Custom Widget"); // a created widget's pop-out goes by its Name
    // Each card as its own widget's pop-out has it, collapsing under this pill's name.
    PopupSection today = *Section(BarPopupContent(BarWidget::Weather, state, settings), zone.sections[1].heading);
    today.beside        = true;
    today.collapsePress = kCollapsePress + CollapseKey(made, today.heading);
    CHECK(zone.sections[1] == today);
    CHECK(zone.sections[2].rows == Section(BarPopupContent(BarWidget::Currency, state, settings), "Favorites")->rows);
    // A card the design leaves out is not shown, and the Forecast card without its own Today has the rest.
    settings.Widget(made).popup = PopupDesign{{{CardKind::WeatherForecast}}};
    CHECK((Rows(PanelPopupContent(made, state, settings)) ==
           std::vector<std::pair<std::string, bool>>{{"Weather Forecast", false}}));
}

TEST(a_card_with_nothing_to_show_drops_out_of_its_row_and_the_rest_take_its_place)
{
    Settings settings;
    BarState state = RonfaureState();
    state.shares.reset(); // no influence known yet
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).popup = PopupDesign{{{CardKind::ZoneInfluence, CardKind::WeatherToday},
        {CardKind::TargetDamage, CardKind::ZoneInfluence}}};
    // Nothing targeted: the Target's cards have nothing to show, and their row goes.
    CHECK((Rows(PanelPopupContent(made, state, settings)) == std::vector<std::pair<std::string, bool>>{{"Today", false}}));
}

TEST(a_previewed_pop_outs_target_cards_show_a_made_up_mob_while_nothing_is_targeted_and_the_target_once_one_is)
{
    Settings settings;
    BarState state  = RonfaureState();
    state.spellName = SpellNumber;
    state.itemName  = [](uint16_t) { return "Item"; };
    const PanelWidget made      = *CreateWidget(settings);
    settings.Widget(made).popup = PopupDesign{{{CardKind::TargetSpells, CardKind::TargetMoves}, {CardKind::TargetDrops},
        {CardKind::TargetSpawn, CardKind::ZoneInfluence}}};
    // Nothing targeted, the pop-out itself has no Target card.
    CHECK((Rows(PanelPopupContent(made, state, settings)) == std::vector<std::pair<std::string, bool>>{{"Influence", false}}));
    // Its preview has Yagudo Acolyte's (data/phoenix_mobs.tsv 17371176, Giddeus, level 5 to 7): at 7, the spells of
    // its list 14 (data/phoenix_spells.tsv) whose levels hold 7, and the moves of its list 183 (phoenix_skills.tsv).
    const PopupContent preview = PreviewPopupContent(made, state, settings);
    CHECK((Rows(preview) == std::vector<std::pair<std::string, bool>>{{"Spells", false}, {"TP Moves", true}, {"Drops", false},
                                {"Spawn", false}, {"Influence", true}}));
    std::vector<std::string> spells;
    for (const PopupCell& cell : preview.sections[0].rows[0].cells)
        spells.push_back(Joined(cell.text));
    CHECK((spells == std::vector<std::string>{"S1", "S23", "S58", "S28", "S14", "S43"}));
    CHECK(Joined(preview.sections[1].rows[0].cells[0].text) == "Feather Storm");
    CHECK(Joined(preview.title) == "Custom Widget"); // the created widget's, not the mob's
    // A target of its own is shown as the pop-out shows it.
    const ActorInfo goblin = Goblin();
    state.target           = &goblin;
    CHECK(PreviewPopupContent(made, state, settings) == PanelPopupContent(made, state, settings));
    CHECK(Rows(PanelPopupContent(made, state, settings)).size() == 4); // the goblin casts nothing
}

TEST(another_widgets_card_takes_that_widgets_first_copys_settings)
{
    Settings settings;
    BarState state = RonfaureState();
    state.unixMs   = kVanaEpochUnixMs;
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).popup = PopupDesign{{{CardKind::WeatherToday}}};
    const auto todayIcon = [&] { return PanelPopupContent(made, state, settings).sections.at(0).rows.at(1).cells.at(0).icon; };
    settings.Widget(BarWidget::Weather).weatherIcons = CustomIcons::Always;
    const std::optional<Icon> custom = todayIcon();
    settings.Widget(BarWidget::Weather).weatherIcons = CustomIcons::Never;
    CHECK(custom.has_value() && todayIcon() != custom);
    // A second Forecast's own settings do not reach it.
    const PanelWidget second = *CloneWidget(settings, BarWidget::Weather);
    settings.Widget(second).weatherIcons = CustomIcons::Always;
    CHECK(todayIcon() != custom);
}

TEST(a_linked_pill_shows_each_widgets_rows_in_turn_without_repeating_a_card)
{
    Settings settings;
    const BarState state = RonfaureState();
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).combine = PanelWidget{BarWidget::Weather};
    settings.Widget(made).popup   = PopupDesign{{{CardKind::WeatherByElement, CardKind::ZoneInfluence}}};
    const PopupContent pill = PanelPopupContent(made, state, settings);
    // The created widget's row, then the Forecast's own rows but By Element, which that row has already.
    CHECK((Rows(pill) == std::vector<std::pair<std::string, bool>>{
                             {"By Element", false}, {"Influence", true}, {"Today", false}, {"Weather Forecast", true}}));
}

TEST(a_card_placed_in_another_widgets_pop_out_has_its_widgets_data_gathered_while_that_pop_out_shows)
{
    Settings settings;
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).popup = PopupDesign{{{CardKind::TargetOverview, CardKind::BagsList},
        {CardKind::JobExp, CardKind::PartyMembers, CardKind::CurrencyFavorites}}};
    const BarNeeds closed = NeedsOf(settings, {}), open = NeedsOf(settings, {made});
    CHECK(!closed.target && !closed.job && !closed.party && !closed.gil && closed.containers == 0);
    CHECK(open.target && open.job && open.party && open.gil && open.containers == kContainerCount);
    CHECK(PopupShows(settings, {made}, BarWidget::Target) && !PopupShows(settings, {made}, BarWidget::World));
    // Status Timers' cards there read the statuses while it shows, as its own pop-out does.
    settings.Widget(made).popup = PopupDesign{{{CardKind::StatusBuffs}}};
    CHECK(NeedsOf(settings, {made}).statuses && !NeedsOf(settings, {}).statuses);
    // The conquest standings for World Info's Conquest card, with World Info off.
    settings.Widget(made).popup = PopupDesign{{{CardKind::WorldConquest}}};
    CHECK(StandingsShown(settings, {made}) && !StandingsShown(settings, {}));
    CHECK(NeedsOf(settings, {made}).conquest);
}

TEST(every_card_a_widget_builds_is_one_of_its_own_and_its_default_pop_out_shows_them_all)
{
    const FullState full;
    BarState state = full.state;
    state.itemName = NpcItemName;
    std::vector<ActorInfo> targets{full.target};
    for (const uint32_t npc : {16785729u, 16912886u, 16798100u, 16793970u, 16785730u, 17207853u, 16785781u, 16982252u,
             17678362u, 17719350u, 17772597u, 16916828u, 16818249u, 16806290u, 16879936u, 17105705u, 16822535u})
        targets.push_back(NpcTarget(npc, "NPC"));
    std::set<CardKind> built;
    const Settings settings;
    for (const ActorInfo& target : targets)
    {
        state.target = &target;
        for (int k = 0; k < kBarWidgetCount; ++k)
        {
            const auto kind = static_cast<BarWidget>(k);
            const PopupContent own = BarPopupContent(kind, state, settings);
            if (!own.settings || !Content(kind, state, settings).hasPopup) continue;
            std::vector<std::string> made, shown;
            for (const PopupSection& section : own.sections)
            {
                CHECK(section.card.has_value() && WidgetOfCard(*section.card) == kind);
                if (section.card) built.insert(*section.card);
                made.push_back(section.heading);
            }
            for (const PopupSection& section : PanelPopupContent(kind, state, settings).sections)
                shown.push_back(section.heading);
            std::ranges::sort(made);
            std::ranges::sort(shown);
            CHECK(made == shown);
        }
    }
    CHECK(built.size() >= static_cast<size_t>(kCardKindCount) / 2); // the fixtures reach most of them
}

TEST(a_created_widget_shows_its_name_and_any_widgets_parts_each_as_that_widgets_first_copy_has_them)
{
    Settings settings;
    BarState state = RonfaureState();
    state.bags[static_cast<size_t>(kMogSatchel)] = BagCount{3, 30};
    const PanelWidget made = *CreateWidget(settings);
    WidgetContent w = Content(made, state, settings);
    CHECK(w.shown && Joined(w.title) == "Custom Widget" && w.subtitle.empty() && !w.hasPopup);
    // The Zone's name beside it and the first Inventory's Bag 1 under it, that widget's bag as its settings pick it.
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name zone.name | bags.count1");
    settings.Widget(BarWidget::Bags).bag = kMogSatchel;
    w = Content(made, state, settings);
    CHECK_EQ(Joined(w.title), "Custom Widget  " + std::string(KnownZone(state.zone)->name));
    CHECK_EQ(Joined(w.subtitle), "3 / 30");
    settings.Widget(made).name = "Mule";
    CHECK(Joined(Content(made, state, settings).title).starts_with("Mule  "));
    // A widget's icon leads at the start of the first line, as an icon part does.
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "bags.icon name |");
    w = Content(made, state, settings);
    CHECK(w.icons == std::vector{Icon::Bag} && Joined(w.title) == "Mule");
    // Its pop-out is its name over the cards its design rows, any widget's.
    settings.Widget(made).popup = PopupDesign{{{CardKind::ZoneInfluence}}};
    CHECK(Content(made, state, settings).hasPopup);
    const PopupContent popup = PanelPopupContent(made, state, settings);
    CHECK(Joined(popup.title) == "Mule" && Rows(popup) == (std::vector<std::pair<std::string, bool>>{{"Influence", false}}));
    CHECK(!popup.removePress.empty() && !popup.clonePress.empty());
    // Its designer's chips show what each widget shows now.
    state.weather = Weather::DustStorm;
    const auto marks = PartMarksNow({made}, state, settings);
    CHECK(marks[static_cast<size_t>(WidgetPart::WeatherIcon)] == PartMark{Content(BarWidget::Weather, state, settings).icons.front()});
}

TEST(a_created_widgets_parts_have_their_widgets_data_gathered_while_it_shows)
{
    Settings settings;
    for (WidgetOptions& each : settings.widgets)
        each.on = false;
    const PanelWidget made = *CreateWidget(settings);
    const auto needs = [&](const char* design) {
        settings.Widget(made).design = DesignFrom(BarWidget::Custom, design);
        return NeedsOf(settings, {});
    };
    const BarNeeds name = needs("name |");
    CHECK(!name.frames && !name.gil && !name.statuses && !name.localTime && name.containers == 0 && !name.zone);
    CHECK(needs("name | performance.fps").frames && !needs("name | -performance.fps").frames);
    CHECK(needs("gil.amount1 |").gil && WidgetShown(settings, BarWidget::Currency) && !AnyCopyShown(settings, BarWidget::Currency));
    CHECK(needs("statusTimers.pin1 |").statuses && needs("earthTime.date |").localTime);
    // A Pinned Status button shows by the pins, so its switch, which the Widget Designer wrote while none was
    // pinned, does not stop your statuses being read.
    CHECK(needs("name | -statusTimers.pin1").statuses);
    settings.Widget(BarWidget::Bags).secondBag = kMogSatchel;
    CHECK_EQ(needs("bags.count2 |").containers, kMogSatchel + 1);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name | world.windurst");
    CHECK(StandingsShown(settings, {}));
    settings.Widget(made).on = false;
    CHECK(!StandingsShown(settings, {}) && !WidgetShown(settings, BarWidget::World));
}

// Zone 103 is Valkurm Dunes and 230 Southern San d'Oria (Phoenix's zone ids).
TEST(the_home_point_widget_is_its_icon_and_the_name_of_your_home_points_zone_with_no_popup)
{
    Settings settings;
    BarState state;
    state.zone      = 103;
    state.homePoint = 230;
    CHECK(!Content(BarWidget::HomePoint, state, settings).shown); // off on a new install
    settings.Widget(BarWidget::HomePoint).on = true;
    WidgetContent w = Content(BarWidget::HomePoint, state, settings);
    CHECK_EQ(Joined(w.title), "Southern San d'Oria"); // not the zone you are in
    CHECK(w.shown && w.subtitle.empty() && !w.hasPopup && !w.iconsRight);
    CHECK(w.icons == std::vector<Icon>{Icon::HomePoint});
    CHECK(BarPopupContent(BarWidget::HomePoint, state, settings).sections.empty());
    state.homePoint = 0; // not known yet
    CHECK_EQ(Joined(Content(BarWidget::HomePoint, state, settings).title), "-");
    state.homePoint = 9999;
    CHECK_EQ(Joined(Content(BarWidget::HomePoint, state, settings).title), "Zone 9999");
    state.homePoint = 230;
    settings.Widget(BarWidget::HomePoint).iconSide = IconSide::Right;
    w = Content(BarWidget::HomePoint, state, settings);
    CHECK(w.iconsRight && w.icons == std::vector<Icon>{Icon::HomePoint});
    settings.Widget(BarWidget::HomePoint).iconSide = IconSide::Hide;
    w = Content(BarWidget::HomePoint, state, settings);
    CHECK(w.icons.empty() && Joined(w.title) == "Southern San d'Oria");
    CHECK(HasCopies(BarWidget::HomePoint) && Combines(BarWidget::HomePoint) && Aligns(BarWidget::HomePoint));
    // Its name wraps onto two lines unless Wrap Text is off.
    CHECK(w.wrap);
    settings.Widget(BarWidget::HomePoint).wrapText = false;
    CHECK(!Content(BarWidget::HomePoint, state, settings).wrap);
    // Its settings pop-out has a title.
    CHECK_EQ(Joined(BarPopupContent(BarWidget::HomePoint, state, settings).title), "Home Point");
    // A created widget can show it too.
    const PanelWidget made       = *CreateWidget(settings);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "homePoint.name |");
    CHECK_EQ(Joined(Content(made, state, settings).title), "Southern San d'Oria");
}

TEST(the_placeholder_timers_widget_shows_your_timers_on_two_lines_and_takes_no_room_without_any)
{
    Settings settings;
    BarState state;
    const PanelWidget timers{BarWidget::PhTimers};
    CHECK(!Content(timers, state, settings).shown); // off on a new install
    settings.Widget(timers).on = true;
    WidgetContent w = Content(timers, state, settings);
    CHECK(w.shown && w.idle && !w.hasPopup);
    CHECK(!TakesRoom(w, timers, std::nullopt) && TakesRoom(w, timers, timers)); // only while its settings show
    // The nameplate's lines, soonest first: the first, third and so on on top, the others under them.
    state.phTimers = {{"Leaping Lizzy (123) UP", true}, {"Valkurm Emperor (456) 4:56", false},
        {"Bloodtear Baldurf (789) 1:02:03", false}};
    w = Content(timers, state, settings);
    CHECK(!w.idle);
    CHECK_EQ(Joined(w.title), "Leaping Lizzy (123) UP  Bloodtear Baldurf (789) 1:02:03");
    CHECK_EQ(Joined(w.subtitle), "Valkurm Emperor (456) 4:56");
    // One that is up in the placeholder color, as over your name.
    CHECK(w.title[0].argb == ToArgb(settings.palette.aggression[static_cast<int>(Nature::Placeholder)]));
    CHECK(w.title[1].argb == 0 && w.subtitle[0].argb == 0);
    CHECK(BarPopupContent(timers, state, settings).sections.empty());
    state.phTimers.resize(1);
    CHECK(Content(timers, state, settings).subtitle.empty());
    CHECK(HasCopies(BarWidget::PhTimers) && Combines(BarWidget::PhTimers) && Aligns(BarWidget::PhTimers));
}

TEST(the_update_widget_shows_a_newer_releases_version_beside_its_icon_and_takes_no_room_without_one)
{
    Settings settings;
    BarState state;
    const PanelWidget update{BarWidget::Update};
    WidgetContent w = Content(update, state, settings);
    CHECK(w.shown && w.idle && !w.hasPopup); // on on a new install
    CHECK(!TakesRoom(w, update, std::nullopt) && TakesRoom(w, update, update)); // only while its settings show
    state.update = "0.6.1";
    w = Content(update, state, settings);
    CHECK(!w.idle && !w.hasPopup && TakesRoom(w, update, std::nullopt));
    CHECK(w.icons == std::vector<Icon>{Icon::Update});
    CHECK_EQ(Joined(w.title), "0.6.1");
    CHECK(w.subtitle.empty());
    CHECK(BarPopupContent(update, state, settings).sections.empty());
    CHECK(HasCopies(BarWidget::Update) && Combines(BarWidget::Update) && Aligns(BarWidget::Update));
}

TEST(the_dps_widget_shows_your_dps_over_your_alliances_with_each_member_in_its_pop_out)
{
    Settings settings;
    DamageMeter damage;
    // Cy is in another party of your alliance.
    damage.SetFighters({{1, 11, "You"}, {2, 0, "Bo"}, {30, 0, "Cy"}}, true);
    damage.Add(0.0, 1, 100);
    damage.Add(5.0, 11, 300); // your pet
    damage.Add(6.0, 2, 200);
    damage.Add(10.0, 30, 400);
    BarState state;
    state.damage = &damage;
    const PanelWidget dps{BarWidget::Dps};
    CHECK(!Content(dps, state, settings).shown); // off on a new install
    settings.Widget(dps).on = true;
    WidgetContent w = Content(dps, state, settings);
    CHECK_EQ(Joined(w.title), "40 DPS"); // 400 over the 10 s clock
    CHECK_EQ(Joined(w.subtitle), "Alliance 100");
    CHECK(w.hasPopup && w.figures);
    // Under its column heads, each fighter's damage, share and DPS; You and Cy tie, and You hit first.
    CHECK(Lines(BarPopupContent(dps, state, settings).sections.at(0)).at(0).ends_with("You40040%40Cy40040%40Bo20020%20"));
    // Each copy by its own pets and Show Damage.
    settings.Widget(dps).dpsPets   = false;
    settings.Widget(dps).dpsDamage = true;
    w = Content(dps, state, settings);
    CHECK_EQ(Joined(w.title), "100 DMG");
    CHECK_EQ(Joined(w.subtitle), "Alliance 700");
    CHECK(HasCopies(BarWidget::Dps) && Combines(BarWidget::Dps) && Aligns(BarWidget::Dps));
}

namespace
{
    // Phoenix's ids (data/enums): WAR 1, MNK 2, WHM 3, BLM 4, THF 6, PLD 7; Hand-to-Hand 1, Sword 3, Great Axe 6, Club 11, Evasion 29,
    // Ninjutsu 39. Caps from its data/skills.yaml at 75: WAR's Sword (B) 250, THF's Hand-to-Hand (E) 200, PLD's Club
    // (A-) 269.
    constexpr uint8_t kWarJob = 1, kMnkJob = 2, kWhmJob = 3, kBlmJob = 4, kThfJob = 6, kPldJob = 7;
    constexpr int kHandToHandSkill = 1, kSwordSkill = 3, kGreatAxeSkill = 6, kClubSkill = 11, kNinjutsuSkill = 39,
                  kSmithingCraft = 50;
    // A combat skill's slot in the tenths: after the nine crafts, Sword the third and Club the eleventh of Skills().
    constexpr size_t kSwordTenths = 9 + 2, kClubTenths = 9 + 10;

    BarState SkillsState(uint8_t mainJob, uint8_t subJob)
    {
        BarState state;
        JobSample jobs;
        jobs.mainJob = mainJob;
        jobs.subJob  = subJob;
        jobs.mainLevel = jobs.syncedMainLevel = 75;
        jobs.subLevel = jobs.syncedSubLevel = 37;
        state.job    = JobReport{jobs, std::nullopt};
        state.skills = SkillReading{};
        return state;
    }

    const PopupSection* CardOf(const PopupContent& popup, CardKind card)
    {
        const auto at = std::ranges::find(popup.sections, std::optional(card), &PopupSection::card);
        return at != popup.sections.end() ? &*at : nullptr;
    }

    WidgetContent SkillsWidget(const BarState& state, int pick = kSkillAuto, bool barBottom = false)
    {
        Settings settings;
        const PanelWidget skills{BarWidget::Skills};
        settings.Widget(skills).on             = true;
        settings.Widget(skills).skill          = pick;
        settings.Widget(skills).skillBarBottom = barBottom;
        return Content(skills, state, settings);
    }
    // Its name and level, under its bar.
    std::string SkillShown(const BarState& state, int pick = kSkillAuto) { return Joined(SkillsWidget(state, pick).subtitle); }
    // How far its bar is filled.
    std::optional<float> SkillBar(const BarState& state, int pick = kSkillAuto)
    {
        const WidgetContent w = SkillsWidget(state, pick);
        if (w.title.size() != 1 || !w.title[0].bar) return std::nullopt;
        return w.title[0].bar->done;
    }
}

TEST(the_skills_widget_shows_its_pick_as_its_level_over_its_cap)
{
    BarState state = SkillsState(kWarJob, kMnkJob);
    state.skills->combat[kSwordSkill] = 93;
    state.skillTenths[kSwordTenths]   = SkillTenths{93, 4, 4};
    CHECK_EQ(SkillShown(state, kSwordSkill), "Sword  93.4 / 250");
    const WidgetContent w = SkillsWidget(state, kSwordSkill);
    CHECK(std::ranges::none_of(w.subtitle, [](const Span& s) { return s.tone == Tone::Own; }));
}

TEST(a_capped_skill_shows_in_the_capped_color_even_over_its_cap)
{
    BarState state = SkillsState(kThfJob, kMnkJob);
    state.skills->combat[kHandToHandSkill] = 0x8000 | 205; // gear past THF's E cap of 200
    CHECK_EQ(SkillShown(state, kHandToHandSkill), "Hand-to-Hand  205.0 / 200");
    const WidgetContent w = SkillsWidget(state, kHandToHandSkill);
    CHECK(w.subtitle.back().tone == Tone::Own && w.subtitle.back().argb == kSkillCappedColor); // the level
}

TEST(a_new_skills_widget_shows_the_latest_skill_to_rise)
{
    BarState state = SkillsState(kWarJob, kMnkJob);
    state.mainWeaponSkill = kGreatAxeSkill;
    state.latestSkill     = kSwordSkill;
    state.skills->combat[kSwordSkill] = 93;
    CHECK_EQ(SkillShown(state), "Sword  ~93.0 / 250");
    state.latestSkill = kSmithingCraft; // a craft is always yours
    CHECK(SkillShown(state).starts_with("Smithing  "));
}

TEST(auto_shows_the_main_weapons_skill_until_one_rises)
{
    BarState state = SkillsState(kWarJob, kMnkJob);
    state.mainWeaponSkill = kSwordSkill;
    state.skills->combat[kSwordSkill] = 93;
    CHECK_EQ(SkillShown(state), "Sword  ~93.0 / 250");
    state.mainWeaponSkill = 0; // an empty hand fights Hand-to-Hand
    CHECK_EQ(SkillShown(state), "Hand-to-Hand  ~0.0 / 210"); // WAR's D at 75
    CHECK_EQ(SkillShown(state, kMainWeapon), "Hand-to-Hand  ~0.0 / 210");
}

TEST(auto_leaves_a_skill_your_jobs_lack_for_the_main_weapons)
{
    BarState state = SkillsState(kWarJob, kMnkJob);
    state.mainWeaponSkill = kSwordSkill;
    state.latestSkill     = kNinjutsuSkill; // raised as a ninja, now a warrior
    CHECK(SkillShown(state).starts_with("Sword  "));
}

TEST(a_combat_skill_with_gear_on_still_shows_its_tenths_on_the_level_in_memory)
{
    BarState state = SkillsState(kPldJob, kWarJob);
    state.skills->combat[kClubSkill] = 252; // 250 and +2 from gear
    state.skillTenths[kClubTenths]   = SkillTenths{250, 3, 3};
    CHECK_EQ(SkillShown(state, kClubSkill), "Club  252.3 / 269");
}

TEST(a_combat_skill_with_no_skill_up_seen_reads_rough_with_an_empty_bar)
{
    BarState state = SkillsState(kPldJob, kWarJob);
    state.skills->combat[kClubSkill] = 252;
    CHECK_EQ(SkillShown(state, kClubSkill), "Club  ~252.0 / 269");
    CHECK(SkillBar(state, kClubSkill) == 0.0f);
}

TEST(the_widget_is_a_bar_over_the_name_and_level)
{
    BarState state = SkillsState(kPldJob, kWarJob);
    state.skills->combat[kClubSkill] = 252;
    state.skillTenths[kClubTenths]   = SkillTenths{250, 3, 3};
    const WidgetContent w = SkillsWidget(state, kClubSkill);
    CHECK(w.title.size() == 1 && w.title[0].bar.has_value());
    const InlineBar& bar = *w.title[0].bar;
    CHECK(bar.segments == 10 && bar.width == 0 && bar.height == kDefaultExpBarHeight); // 0: the whole line
    CHECK_EQ(Joined(w.subtitle), "Club  252.3 / 269");
    CHECK(w.subtitle.front().align == Align::Left && w.subtitle.back().align == Align::Right);
}

TEST(bar_position_bottom_puts_the_bar_under_them)
{
    BarState state = SkillsState(kPldJob, kWarJob);
    state.skills->combat[kClubSkill] = 252;
    const WidgetContent w = SkillsWidget(state, kClubSkill, true);
    CHECK_EQ(Joined(w.title), "Club  ~252.0 / 269");
    CHECK(w.subtitle.size() == 1 && w.subtitle[0].bar.has_value());
}

TEST(the_bar_is_empty_until_a_skill_up_is_seen_and_full_at_the_cap)
{
    BarState state = SkillsState(kPldJob, kWarJob);
    state.skills->combat[kClubSkill] = 252;
    CHECK(SkillBar(state, kClubSkill) == 0.0f);
    state.skillTenths[kClubTenths] = SkillTenths{250, 3, 9}; // three tenths at least
    CHECK(SkillBar(state, kClubSkill) == 0.3f);
    state.skillTenths[kClubTenths] = SkillTenths{250, 7, 7};
    CHECK(SkillBar(state, kClubSkill) == 0.7f);
    state.skills->combat[kClubSkill] = 0x8000 | 269;
    CHECK(SkillBar(state, kClubSkill) == 1.0f);
}

TEST(the_name_and_level_are_not_dimmed_on_either_line)
{
    BarState state = SkillsState(kPldJob, kWarJob);
    state.skills->combat[kClubSkill] = 252;
    for (const bool bottom : {false, true})
    {
        const WidgetContent w = SkillsWidget(state, kClubSkill, bottom);
        for (const std::vector<Span>* line : {&w.title, &w.subtitle})
            CHECK(std::ranges::none_of(*line, [](const Span& s) { return s.tone == Tone::Dim; }));
    }
}

// The game reads every skill 0 from the first zoning frame until the server sends your skills (2026-12-28, zonelog.txt).
TEST(the_skills_widget_keeps_its_levels_until_the_server_sends_skills_again)
{
    BarState loaded = SkillsState(kWarJob, kMnkJob);
    loaded.skills->combat[kSwordSkill] = 93;
    CharacterReadings held;
    HoldWhileLoading(loaded, held, true, true);
    BarState arrived = SkillsState(kWarJob, kMnkJob); // loaded, the skills not sent yet
    HoldWhileLoading(arrived, held, true, false);
    CHECK_EQ(SkillShown(arrived, kSwordSkill), "Sword  ~93.0 / 250");
    BarState sent = SkillsState(kWarJob, kMnkJob);
    sent.skills->combat[kSwordSkill] = 94;
    HoldWhileLoading(sent, held, true, true);
    CHECK_EQ(SkillShown(sent, kSwordSkill), "Sword  ~94.0 / 250");
}

// Measured in game: after a zone-in the jobs and skills read 0 for about 6 s, until the server sends the skills.
TEST(auto_keeps_a_combat_skill_while_the_jobs_read_none_until_the_skills_come)
{
    BarState loaded = SkillsState(kPldJob, kWarJob);
    loaded.skills->combat[kClubSkill] = 200;
    loaded.latestSkill                = kClubSkill;
    CharacterReadings held;
    HoldWhileLoading(loaded, held, true, true);
    CHECK(SkillShown(loaded).starts_with("Club  "));
    BarState arrived;                   // loaded, the jobs read none and the skills not sent yet
    arrived.skills      = SkillReading{};
    arrived.latestSkill = kClubSkill;
    HoldWhileLoading(arrived, held, true, false);
    CHECK(SkillShown(arrived).starts_with("Club  "));
    CHECK(arrived.job && arrived.job->sample.mainJob == kPldJob);
    BarState early = SkillsState(kWarJob, kMnkJob); // a job read before the skills is shown at once
    HoldWhileLoading(early, held, true, false);
    CHECK(early.job->sample.mainJob == kWarJob);
    BarState sent = SkillsState(kWarJob, kMnkJob); // a job read once the skills come is the one shown
    sent.latestSkill = kClubSkill;
    HoldWhileLoading(sent, held, true, true);
    CHECK(sent.job->sample.mainJob == kWarJob);
}

TEST(a_skill_your_jobs_cant_use_shows_the_pop_outs_dash_for_its_level)
{
    const BarState state = SkillsState(kWarJob, kMnkJob);
    CHECK_EQ(SkillShown(state, kNinjutsuSkill), std::string("Ninjutsu  ") + kNoSkillMark);
}

TEST(a_skills_widget_shows_its_own_icon_when_turned_on)
{
    BarState state = SkillsState(kWarJob, kMnkJob);
    CHECK(SkillsWidget(state).icons.empty()); // hidden until you turn it on
    Settings settings;
    settings.Widget(BarWidget::Skills).on       = true;
    settings.Widget(BarWidget::Skills).iconSide = IconSide::Left;
    CHECK(Content(BarWidget::Skills, state, settings).icons == std::vector<Icon>{Icon::Skill});
    CHECK(DefaultMark(WidgetPart::SkillsIcon) == PartMark{Icon::Skill});
}

TEST(relevant_only_leaves_out_what_your_jobs_lack_and_a_card_with_nothing)
{
    Settings settings;
    const PanelWidget skills{BarWidget::Skills};
    settings.Widget(skills).on = true;
    BarState state = SkillsState(kWarJob, kMnkJob);
    state.skills->combat[kNinjutsuSkill] = 0x8000 | 5; // a +5 from gear, with no NIN
    state.skills->combat[kSwordSkill]    = 0x8000 | 250;
    settings.Widget(skills).skillOrder = SkillOrder::RelevantOnly;
    const PopupContent popup = BarPopupContent(skills, state, settings);
    CHECK(CardOf(popup, CardKind::SkillsMagic) == nullptr); // WAR/MNK has no magic
    const PopupSection* combat = CardOf(popup, CardKind::SkillsCombat);
    CHECK(combat != nullptr && CardOf(popup, CardKind::SkillsCrafts) == nullptr); // no craft has a level yet
    const std::vector<std::string> lines = Lines(*combat);
    CHECK(std::ranges::none_of(lines, [](const std::string& l) { return l.find("Ninjutsu") != std::string::npos; }));
    // The capped Sword's level is in the capped color there too.
    const auto sword = std::ranges::find_if(combat->rows[0].cells, [](const PopupCell& c) { return Joined(c.text) == "Sword"; });
    CHECK(sword != combat->rows[0].cells.end());
    const PopupCell& level = *(sword + 2);
    CHECK(Joined(level.text) == "250.0 / 250" && level.text[0].argb == kSkillCappedColor);
}

TEST(every_skills_row_has_a_rank_a_level_and_a_segmented_bar)
{
    Settings settings;
    BarState state = SkillsState(kWhmJob, kBlmJob);
    state.skills->combat[kClubSkill] = 200;
    state.skillTenths[kClubTenths]   = SkillTenths{200, 4, 4};
    const PopupContent popup = BarPopupContent(PanelWidget{BarWidget::Skills}, state, settings);
    for (const CardKind card : {CardKind::SkillsCombat, CardKind::SkillsMagic, CardKind::SkillsCrafts})
    {
        const PopupSection* section = CardOf(popup, card);
        CHECK(section != nullptr && section->rows.size() == 1 && section->rows[0].columns == 4);
        const std::vector<PopupCell>& cells = section->rows[0].cells;
        CHECK(!cells.empty() && cells.size() % 4 == 0);
        for (size_t row = 0; row < cells.size(); row += 4)
        {
            CHECK(!Joined(cells[row + 1].text).empty());
            CHECK(!Joined(cells[row + 2].text).empty());
            CHECK(cells[row + 3].bar.has_value() && cells[row + 3].barSegments == kSkillBarSegments);
        }
    }
    // WHM's Club (B+, 256 at 75) as the Club row reads it.
    const std::vector<PopupCell>& combat = CardOf(popup, CardKind::SkillsCombat)->rows[0].cells;
    const auto club = std::ranges::find_if(combat, [](const PopupCell& c) { return Joined(c.text) == "Club"; });
    CHECK(club != combat.end());
    CHECK_EQ(Joined((club + 1)->text), "B+");
    CHECK_EQ(Joined((club + 2)->text), "200.4 / 256");
    CHECK(std::fabs(*(club + 3)->bar - 0.4f) < 0.001f);
}

namespace
{
    // A 75 WHM/BLM 37: Dagger and Scythe from BLM, Club, Staff, Throwing, Evasion and Shield; Divine to Dark Magic;
    // Smithing at 45 and Cooking's first tenths. Ranks and skills from data/phoenix_skill_ranks.tsv.
    BarState WhiteMage()
    {
        BarState state = SkillsState(kWhmJob, kBlmJob);
        state.skills->combat[2]  = 100; // Dagger
        state.skills->combat[11] = 100; // Club
        state.skills->combat[12] = 150; // Staff
        state.skills->combat[29] = 120; // Evasion
        state.skills->crafts[2]  = (45 << 5) | 5; // Smithing
        state.skillTenths[8]     = SkillTenths{0, 3, 3}; // Cooking
        return state;
    }

    PopupContent SkillsPopOut(const BarState& state, SkillOrder order, bool showMagic = true)
    {
        Settings settings;
        settings.Widget(BarWidget::Skills).skillOrder      = order;
        settings.Widget(BarWidget::Skills).skillsShowMagic = showMagic;
        return BarPopupContent(PanelWidget{BarWidget::Skills}, state, settings);
    }

    // Each row's name, in the card's order.
    std::vector<std::string> SkillNames(const PopupContent& popup, CardKind card)
    {
        const PopupSection* section = CardOf(popup, card);
        std::vector<std::string> names;
        if (section == nullptr || section->rows.empty()) return names;
        const std::vector<PopupCell>& cells = section->rows[0].cells;
        for (size_t at = 0; at < cells.size(); at += 4)
            names.push_back(Joined(cells[at].text));
        return names;
    }
}

TEST(basic_lists_every_skill_in_the_games_order_with_dashes_for_ones_you_cannot_use)
{
    const PopupContent popup = SkillsPopOut(WhiteMage(), SkillOrder::Basic);
    CHECK((SkillNames(popup, CardKind::SkillsCombat) ==
           std::vector<std::string>{"Hand-to-Hand", "Dagger", "Sword", "Great Sword", "Axe", "Great Axe", "Scythe", "Polearm",
               "Katana", "Great Katana", "Club", "Staff", "Archery", "Marksmanship", "Throwing", "Guarding", "Evasion", "Shield",
               "Parrying"}));
    CHECK(SkillNames(popup, CardKind::SkillsMagic).size() == 14 && SkillNames(popup, CardKind::SkillsCrafts).size() == 9);
    const std::vector<PopupCell>& combat = CardOf(popup, CardKind::SkillsCombat)->rows[0].cells;
    // Great Axe, the sixth: a dash for its rank and level, no cap, an empty bar.
    CHECK_EQ(Joined(combat[5 * 4 + 1].text), "\u2014");
    CHECK_EQ(Joined(combat[5 * 4 + 2].text), "\u2014");
    CHECK(combat[5 * 4 + 3].bar == 0.0f && combat[5 * 4 + 3].barSegments == kSkillBarSegments);
    CHECK_EQ(Joined(combat[10 * 4 + 1].text), "B+"); // Club
}

TEST(relevant_first_sorts_by_rank_then_level_and_keeps_ties_and_unusable_skills_in_the_games_order)
{
    // Club's B+ over Staff's higher level; of the two Ds and of the Es, the raised one first; Scythe and Throwing,
    // both E and 0, as the game lists them.
    CHECK((SkillNames(SkillsPopOut(WhiteMage(), SkillOrder::RelevantFirst), CardKind::SkillsCombat) ==
           std::vector<std::string>{"Club", "Staff", "Dagger", "Shield", "Evasion", "Scythe", "Throwing", "Hand-to-Hand", "Sword",
               "Great Sword", "Axe", "Great Axe", "Polearm", "Katana", "Great Katana", "Archery", "Marksmanship", "Guarding",
               "Parrying"}));
}

TEST(relevant_only_leaves_out_unusable_skills_and_untouched_crafts)
{
    const PopupContent popup = SkillsPopOut(WhiteMage(), SkillOrder::RelevantOnly);
    CHECK((SkillNames(popup, CardKind::SkillsCombat) ==
           std::vector<std::string>{"Club", "Staff", "Dagger", "Shield", "Evasion", "Scythe", "Throwing"}));
    CHECK((SkillNames(popup, CardKind::SkillsMagic) ==
           std::vector<std::string>{"Healing Magic", "Elemental Magic", "Divine Magic", "Dark Magic", "Enhancing Magic", "Enfeebling Magic"}));
    CHECK((SkillNames(popup, CardKind::SkillsCrafts) == std::vector<std::string>{"Smithing", "Cooking"}));
    // Fishing at 48 goes under Smithing at 45, a rank higher, though it is the higher level and the game's first.
    BarState fisher          = WhiteMage();
    fisher.skills->crafts[0] = (48 << 5) | 4;
    CHECK((SkillNames(SkillsPopOut(fisher, SkillOrder::RelevantOnly), CardKind::SkillsCrafts) ==
           std::vector<std::string>{"Smithing", "Fishing", "Cooking"}));
}

TEST(condensed_puts_them_in_one_section_where_the_first_skills_card_sits)
{
    const PopupContent popup = SkillsPopOut(WhiteMage(), SkillOrder::Condensed);
    CHECK(popup.sections.size() == 1 && popup.sections[0].card == CardKind::SkillsCombat); // the first in its design
    CHECK((SkillNames(popup, CardKind::SkillsCombat) ==
           std::vector<std::string>{"Healing Magic", "Elemental Magic", "Divine Magic", "Dark Magic", "Club", "Staff",
               "Enhancing Magic", "Enfeebling Magic", "Dagger", "Shield", "Evasion", "Scythe", "Throwing", "Smithing", "Cooking"}));
    CHECK(popup.sections[0].rows[0].columns == 4);
    // Combat and magic are one list: Enhancing Magic, C+ as Staff is, goes over it once it is the higher.
    BarState enhancer           = WhiteMage();
    enhancer.skills->combat[34] = 200;
    CHECK((SkillNames(SkillsPopOut(enhancer, SkillOrder::Condensed), CardKind::SkillsCombat) ==
           std::vector<std::string>{"Healing Magic", "Elemental Magic", "Divine Magic", "Dark Magic", "Club", "Enhancing Magic",
               "Staff", "Enfeebling Magic", "Dagger", "Shield", "Evasion", "Scythe", "Throwing", "Smithing", "Cooking"}));
    Settings settings;
    settings.Widget(BarWidget::Skills).skillOrder = SkillOrder::Condensed;
    settings.Widget(BarWidget::Skills).popup      = PopupDesignFrom(BarWidget::Skills, "skills.crafts | skills.combat");
    const PopupContent moved = BarPopupContent(PanelWidget{BarWidget::Skills}, WhiteMage(), settings);
    CHECK(moved.sections.size() == 1 && moved.sections[0].card == CardKind::SkillsCrafts);
}

TEST(condenseds_card_has_no_heading_and_cannot_be_minimized)
{
    Settings settings;
    const PanelWidget skills{BarWidget::Skills};
    settings.Widget(skills).skillOrder = SkillOrder::Condensed;
    settings.collapsedSections.push_back(CollapseKey(skills, "Skills")); // minimized while it had its heading
    const PopupContent condensed = PanelPopupContent(skills, WhiteMage(), settings);
    CHECK(condensed.sections.size() == 1);
    CHECK(condensed.sections[0].heading.empty() && condensed.sections[0].collapsePress.empty() && !condensed.sections[0].collapsed);
    settings.Widget(skills).skillOrder = SkillOrder::RelevantOnly;
    const PopupContent cards = PanelPopupContent(skills, WhiteMage(), settings);
    CHECK(cards.sections.size() == 3);
    for (const PopupSection& section : cards.sections)
        CHECK(!section.heading.empty() && !section.collapsePress.empty());
}

TEST(always_show_magic_off_hides_the_magic_card_from_a_warrior_monk)
{
    const BarState warrior = SkillsState(kWarJob, kMnkJob);
    for (const SkillOrder order : {SkillOrder::Basic, SkillOrder::RelevantFirst})
    {
        CHECK(SkillNames(SkillsPopOut(warrior, order), CardKind::SkillsMagic).size() == 14);
        CHECK(CardOf(SkillsPopOut(warrior, order, false), CardKind::SkillsMagic) == nullptr);
        CHECK(SkillNames(SkillsPopOut(WhiteMage(), order, false), CardKind::SkillsMagic).size() == 14); // a WHM keeps it
    }
}

TEST(the_skills_are_read_while_a_created_widget_borrows_a_skills_part)
{
    Settings settings;
    CHECK(!NeedsOf(settings, {}).skills); // off on a new install
    const PanelWidget made = *CreateWidget(settings);
    settings.Widget(made).design = DesignFrom(BarWidget::Custom, "name skills.level1 |");
    CHECK(NeedsOf(settings, {}).skills);
    settings.Widget(made).on = false;
    CHECK(!NeedsOf(settings, {}).skills);
}

namespace
{
    // Smithing is skill 50, the crafts' third word; at 45 in rank 5, Journeyman, it caps at 60 ((5 + 1) x 10).
    constexpr int kSmithingWord = 2;
    constexpr uint16_t kSmithing45 = (45 << 5) | 5;

    BarState SmithingState(uint16_t word, SkillTenths tenths)
    {
        BarState state                    = SkillsState(kWarJob, kMnkJob);
        state.skills->crafts[kSmithingWord] = word;
        state.skillTenths[kSmithingWord]    = tenths;
        return state;
    }

    // The Crafting card's Smithing row: its name, rank, level and bar.
    std::vector<PopupCell> SmithingRow(const BarState& state)
    {
        Settings settings;
        const PopupContent popup = BarPopupContent(PanelWidget{BarWidget::Skills}, state, settings);
        const PopupSection* crafts = CardOf(popup, CardKind::SkillsCrafts);
        if (crafts == nullptr) return {};
        const std::vector<PopupCell>& cells = crafts->rows[0].cells;
        const auto name = std::ranges::find_if(cells, [](const PopupCell& c) { return Joined(c.text) == "Smithing"; });
        return name == cells.end() || cells.end() - name < 4 ? std::vector<PopupCell>{} : std::vector<PopupCell>(name, name + 4);
    }
}

TEST(a_crafts_known_tenths_show_after_its_level_and_fill_its_bar)
{
    const std::vector<PopupCell> row = SmithingRow(SmithingState(kSmithing45, SkillTenths{45, 3, 3}));
    CHECK(row.size() == 4);
    CHECK_EQ(Joined(row[2].text), "45.3 / 60");
    CHECK(row[3].bar.has_value() && std::fabs(*row[3].bar - 0.3f) < 0.001f);
}

TEST(a_crafts_tenths_not_yet_narrowed_to_one_show_their_least_marked_rough)
{
    const std::vector<PopupCell> row = SmithingRow(SmithingState(kSmithing45, SkillTenths{45, 3, 9}));
    CHECK(row.size() == 4);
    CHECK_EQ(Joined(row[2].text), "~45.3 / 60");
}

TEST(tenths_of_another_level_than_the_memorys_are_not_shown)
{
    const std::vector<PopupCell> row = SmithingRow(SmithingState(kSmithing45, SkillTenths{44, 3, 3}));
    CHECK(row.size() == 4);
    CHECK_EQ(Joined(row[2].text), "~45.0 / 60");
    CHECK(row[3].bar.has_value() && *row[3].bar == 0.0f);
}

TEST(a_craft_at_its_cap_shows_its_level_whole_in_the_capped_color_with_a_full_bar)
{
    const std::vector<PopupCell> row = SmithingRow(SmithingState(0x8000 | (60 << 5) | 5, SkillTenths{60, 0, 0}));
    CHECK(row.size() == 4);
    CHECK_EQ(Joined(row[2].text), "60.0 / 60");
    CHECK(row[2].text.front().argb == kSkillCappedColor);
    CHECK(row[3].bar.has_value() && *row[3].bar == 1.0f);
}

TEST(a_craft_picked_for_the_panel_shows_its_tenths_on_its_bar)
{
    Settings settings;
    const PanelWidget skills{BarWidget::Skills};
    settings.Widget(skills).on    = true;
    settings.Widget(skills).skill = kSmithingCraft;
    const WidgetContent w = Content(skills, SmithingState(kSmithing45, SkillTenths{45, 3, 3}), settings);
    CHECK_EQ(Joined(w.subtitle), "Smithing  45.3 / 60");
    CHECK(w.title.size() == 1 && w.title[0].bar && std::fabs(w.title[0].bar->done - 0.3f) < 0.001f);
}

TEST(a_fishing_widget_shows_its_icon_on_the_left_and_none_when_hidden)
{
    Settings settings;
    settings.Widget(BarWidget::Fishing).on = true;
    BarState state;
    state.angler = Angler{100, 0, 0, 0, 0, 0, 0, 4}; // West Ronfaure at level 0, the full moon
    WidgetContent w = Content(BarWidget::Fishing, state, settings);
    CHECK(w.icons == std::vector<Icon>{Icon::Fish} && !w.iconsRight);
    CHECK(Joined(w.title).ends_with(" 42%"));
    settings.Widget(BarWidget::Fishing).iconSide = IconSide::Hide;
    w = Content(BarWidget::Fishing, state, settings);
    CHECK(w.icons.empty() && Joined(w.title).ends_with(" 42%"));
}
