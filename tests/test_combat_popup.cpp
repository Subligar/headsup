#include "action_packet.h"
#include "boxes.h"
#include "bar_widgets.h"
#include "combat_popup.h"
#include "screen_vertex.h"
#include "test.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace headsup;
using test::ActionPacket;
using test::Near;

namespace
{
    // A popup quad as the game sends it: a triangle strip of four corners at one depth, every corner the same color.
    std::array<ScreenVertex, 4> Quad(float x0, float y0, float x1, float y1, float depth, uint32_t color)
    {
        return {{{x0, y0, depth, 1.0f, color, 0.0f, 0.0f}, {x1, y0, depth, 1.0f, color, 1.0f, 0.0f},
            {x0, y1, depth, 1.0f, color, 0.0f, 1.0f}, {x1, y1, depth, 1.0f, color, 1.0f, 1.0f}}};
    }

    void Add(CombatPopupList& list, const std::array<ScreenVertex, 4>& quad)
    {
        list.Add(quad.data(), quad.size(), sizeof(ScreenVertex));
    }

    // The two quads of a "Miss" in the test client at 3840x2160 (draws1.json, draws 3044 and 3045), and a single figure
    // (draws7.json, draw 3032).
    constexpr float kMissLeft = 1874.5444f, kMissRight = 1973.5444f;
    constexpr float kMissTop1 = 181.98697f, kMissBottom1 = 262.98697f, kMissTop2 = 181.99231f, kMissBottom2 = 262.99231f;
    constexpr float kFigureLeft = 1892.5444f, kFigureWidth = 54.0f, kFigureTop = 181.98697f, kFigureHeight = 81.0f;

    // Messages from the server's msg_basic.h: a hit, a miss, a cure; the actor and target are entity indexes.
    // As the ties keep them, with no one yours: 0x0B2 is a mob's index, 0x400 a player's.
    constexpr PopupEvent kHit{1, 0x400, 0x0B2, 0, std::nullopt, PopupLanding::Mobs},
        kMiss{15, 0x0B2, 0x400, 0, std::nullopt, PopupLanding::Players}, kCure{7, 0x400, 0x400, 0, std::nullopt, PopupLanding::Players};
    constexpr uintptr_t kTask1 = 0x1000, kTask2 = 0x2000, kParticle1 = 0x9000, kParticle2 = 0xA000;

    std::array<ColorPick, kPopupTypeCount> Picks(const ColorPick& each)
    {
        std::array<ColorPick, kPopupTypeCount> picks{};
        picks.fill(each);
        return picks;
    }
    const std::array<ColorPick, kPopupTypeCount> kGamePicks = Picks(ColorPick{ColorSource::Game});
    PopupSides Each(PopupSide side)
    {
        PopupSides sides{};
        sides.fill(side);
        return sides;
    }
    // Every place's columns these sides, every kind shown.
    PopupPlacements Everywhere(const PopupSides& sides)
    {
        PopupPlacements placements{};
        for (PopupPlacement& p : placements)
            p.sides = sides;
        return placements;
    }
    const PopupPlacing kOnTarget{Everywhere(Each(PopupSide::Middle)), 0.0f, 0.0f, 0.0f, {}};
}

TEST(every_quad_inside_a_popups_draw_widens_its_box_and_the_last_gives_its_depth_and_color)
{
    CombatPopupList list;
    list.Begin(":", kParticle1, kMiss);
    CHECK(list.Open());
    Add(list, Quad(kMissLeft, kMissTop1, kMissRight, kMissBottom1, 0.25f, 0x40000000));
    Add(list, Quad(kMissLeft, kMissTop2, kMissRight, kMissBottom2, 0.5f, 0x80404040));
    list.End();
    CHECK(!list.Open());
    CHECK_EQ(list.Popups().size(), size_t{1});
    const CombatPopup& miss = list.Popups().front();
    CHECK(std::string_view(miss.text) == ":");
    CHECK(Near(miss.box.minX, kMissLeft) && Near(miss.box.maxX, kMissRight));
    CHECK(Near(miss.box.minY, kMissTop1) && Near(miss.box.maxY, kMissBottom2));
    CHECK_EQ(miss.depth, 0.5f);
    CHECK_EQ(miss.color, 0x80404040u);
    CHECK(miss.particle == kParticle1 && miss.event == kMiss);
}

TEST(three_figures_side_by_side_are_one_popup_as_wide_as_all_three)
{
    CombatPopupList list;
    list.Begin("123", {}, {});
    for (int i = 0; i < 3; ++i)
    {
        const float left = kFigureLeft + kFigureWidth * static_cast<float>(i);
        Add(list, Quad(left, kFigureTop, left + kFigureWidth, kFigureTop + kFigureHeight, 0.5f, 0x80404040));
    }
    list.End();
    CHECK_EQ(list.Popups().size(), size_t{1});
    CHECK(Near(list.Popups().front().box.Width(), 3 * kFigureWidth));
    CHECK(Near(list.Popups().front().box.Height(), kFigureHeight));
}

TEST(a_popup_that_sent_no_quad_is_dropped_and_a_quad_outside_a_popup_is_ignored)
{
    CombatPopupList list;
    list.Begin("12", {}, {});
    list.End();
    Add(list, Quad(kMissLeft, kMissTop1, kMissRight, kMissBottom1, 0.5f, 0x80404040));
    CHECK(list.Popups().empty());
}

TEST(a_popup_keeps_at_most_the_games_sixteen_bytes_of_text)
{
    CombatPopupList list;
    list.Begin("12345678901234567890", {}, {});
    Add(list, Quad(kMissLeft, kMissTop1, kMissRight, kMissBottom1, 0.5f, 0x80404040));
    list.End();
    CHECK(list.Popups().size() == 1 && std::string_view(list.Popups().front().text) == "1234567890123456");
}

TEST(a_new_frame_forgets_every_popup_and_closes_an_open_one)
{
    CombatPopupList list;
    list.Begin("7", {}, {});
    Add(list, Quad(kMissLeft, kMissTop1, kMissRight, kMissBottom1, 0.5f, 0x80404040));
    list.NewFrame();
    CHECK(list.Popups().empty() && !list.Open());
    Add(list, Quad(kMissLeft, kMissTop1, kMissRight, kMissBottom1, 0.5f, 0x80404040));
    CHECK(list.Popups().empty());
}

namespace
{
    CombatPopup Popup(std::string_view text, float x0, float y0, float x1, float y1, uint32_t color, float depth,
        std::optional<PopupEvent> event = std::nullopt)
    {
        CombatPopup popup;
        popup.event = event;
        text.copy(popup.text, kMaxCombatPopupText);
        popup.box   = test::Box(x0, y0, x1, y1);
        popup.color = color;
        popup.depth = depth;
        return popup;
    }

    // The measured "Miss" came as two calls of one frame on boxes 0.005 px apart: here the first is faint and black.
    const std::vector<CombatPopup> kMissTwins = {Popup(":", kMissLeft, kMissTop1, kMissRight, kMissBottom1, 0x40000000, 0.25f),
        Popup(":", kMissLeft, kMissTop2, kMissRight, kMissBottom2, 0x80404040, 0.5f)};
}

TEST(the_games_two_calls_for_one_miss_are_one_word_where_the_later_was_as_tall_as_its_box)
{
    const std::vector<ShownCombatPopup> shown = ShownCombatPopups(kMissTwins, 1.0f, kGamePicks, kOnTarget);
    CHECK_EQ(shown.size(), size_t{1});
    CHECK(shown[0].words == "Miss");
    CHECK_EQ(shown[0].color, 0xFF808080u);
    CHECK_EQ(shown[0].alpha, 0xFFu);
    CHECK(Near(shown[0].center.x, 1924.0444f) && Near(shown[0].center.y, 222.49231f));
    CHECK_EQ(shown[0].depth, 0.5f);
    CHECK(Near(shown[0].lineHeight, 81.0f)); // its box's height, at a scale of 1
}

TEST(popups_with_the_same_text_far_apart_or_other_texts_on_one_box_stay_apart)
{
    const std::vector<CombatPopup> apart = {Popup("12", 1000, 200, 1108, 281, 0x80404040, 0.5f),
        Popup("12", 1200, 200, 1308, 281, 0x80404040, 0.5f)};
    CHECK_EQ(ShownCombatPopups(apart, 1.0f, kGamePicks, kOnTarget).size(), size_t{2});
    const std::vector<CombatPopup> others = {Popup("12", 1000, 200, 1108, 281, 0x80404040, 0.5f),
        Popup("21", 1000, 200, 1108, 281, 0x80404040, 0.5f)};
    const std::vector<ShownCombatPopup> shown = ShownCombatPopups(others, 1.0f, kGamePicks, kOnTarget);
    CHECK(shown.size() == 2 && shown[0].words == "12" && shown[1].words == "21");
}

TEST(a_popups_color_shows_twice_as_bright_and_its_alpha_twice_as_strong_up_to_opaque)
{
    const std::vector<ShownCombatPopup> half = ShownCombatPopups({Popup("7", 0, 0, 54, 81, 0x40404040, 0.5f)}, 1.0f, kGamePicks, kOnTarget);
    CHECK(half.size() == 1 && half[0].color == 0xFF808080u && half[0].alpha == 0x80u);
    CHECK_EQ(ShownCombatPopups({Popup("7", 0, 0, 54, 81, 0xFF404040, 0.5f)}, 1.0f, kGamePicks, kOnTarget)[0].alpha, 0xFFu);
}

TEST(a_miss_says_what_happened_by_its_message)
{
    const auto words = [](uint32_t message) { return CombatPopupWords(":", PopupEvent{message, 0, 0}); };
    CHECK(words(15) == "Miss");
    CHECK(words(282) == "Evade");
    CHECK(words(32) == "Evade");
    CHECK(words(70) == "Parry");
    CHECK(words(31) == "Shadow");
    CHECK(words(85) == "Resist");
    CHECK(words(75) == "No Effect");
    CHECK(words(30) == "Anticipate");
    CHECK(words(114) == "Fail");
    CHECK(words(63) == "Miss");
    CHECK(CombatPopupWords(":", std::nullopt) == "Miss");
}

TEST(with_words_off_every_miss_is_the_games_plain_miss)
{
    PopupSwitches off;
    off.words = false;
    for (const uint32_t message : {15u, 282u, 70u, 31u, 85u, 75u, 114u})
        CHECK(CombatPopupWords(":", PopupEvent{message, 0, 0}, off) == "Miss");
}

TEST(a_number_keeps_its_figures_whatever_its_message)
{
    CHECK(CombatPopupWords("1234", kHit) == "1234");
    CHECK(CombatPopupWords("1234", PopupEvent{70, 0, 0}) == "1234");
}

TEST(an_amount_of_mp_or_tp_and_a_drain_say_what_they_are_and_hp_stays_a_number)
{
    const auto words = [](std::string_view text, uint32_t message) { return CombatPopupWords(text, PopupEvent{message, 0, 0}); };
    CHECK_EQ(words("20", 25), std::string("20 MP"));
    CHECK_EQ(words("300", 452), std::string("300 TP"));
    CHECK_EQ(words("55", 227), std::string("Drain 55"));
    CHECK_EQ(words("12", 228), std::string("Drain 12 MP"));
    CHECK_EQ(words("100", 165), std::string("Drain 100 TP"));
    CHECK_EQ(words("34", 7), std::string("34"));
    CHECK_EQ(words("128", 1), std::string("128"));
    CHECK_EQ(CombatPopupWords("20", std::nullopt), std::string("20"));
}

TEST(with_labels_off_an_amount_or_a_drain_is_the_games_bare_number)
{
    PopupSwitches off;
    off.labels = false;
    CHECK_EQ(CombatPopupWords("20", PopupEvent{25, 0, 0}, off), std::string("20"));
    CHECK_EQ(CombatPopupWords("55", PopupEvent{227, 0, 0}, off), std::string("55"));
    CHECK_EQ(CombatPopupWords("100", PopupEvent{165, 0, 0}, off), std::string("100"));
    CHECK_EQ(CombatPopupWords(":", PopupEvent{70, 0, 0}, off), std::string("Parry"));
}

TEST(a_shown_miss_has_its_messages_word)
{
    const CombatPopup parry = Popup(":", kMissLeft, kMissTop1, kMissRight, kMissBottom1, 0x80404040, 0.5f, PopupEvent{70, 0, 0});
    CHECK(ShownCombatPopups({parry}, 1.0f, kGamePicks, kOnTarget)[0].words == "Parry");
}

TEST(a_popups_text_is_centered_across_with_its_capitals_middle_on_the_popups_middle)
{
    // Drawn 24 px tall in a 40 x 30 image with a 3 px halo, its capitals from row 5 to row 19 under the halo. Shown in a
    // 48 px line each texture pixel is 2 image pixels, so the capitals' middle, 3 + 12 rows down, is 30 pixels down.
    const CombatTextSize text{40.0f, 30.0f, 3.0f, 5.0f, 19.0f, 24};
    const ScreenPoint center{100.4f, 200.6f};
    CHECK(PlaceCombatPopupText(center, 48.0f, text, 1.0f, 0.5f) == (SquareQuad{60.0f, 171.0f, 80.0f, 60.0f}));
    CHECK(PlaceCombatPopupText(center, 48.0f, text, 2.0f, 0.5f) == (SquareQuad{20.0f, 171.0f, 160.0f, 60.0f}));
}

TEST(the_draw_dump_lines_hold_a_popups_text_color_place_and_depth)
{
    const CombatPopup miss = Popup(":", kMissLeft, kMissTop1, kMissRight, kMissBottom1, 0x80404040, 0.99876f);
    CHECK_EQ(DescribeCombatPopup(miss), std::string(": | 80404040 | 1874.54,181.99 to 1973.54,262.99 | 0.99876 | message -"));
    const CombatPopup parry = Popup(":", kMissLeft, kMissTop1, kMissRight, kMissBottom1, 0x80404040, 0.99876f, PopupEvent{70, 0, 0});
    CHECK_EQ(DescribeCombatPopup(parry), std::string(": | 80404040 | 1874.54,181.99 to 1973.54,262.99 | 0.99876 | message 70"));
    const ShownCombatPopup shown = ShownCombatPopups({miss}, 1.0f, kGamePicks, kOnTarget)[0];
    CHECK_EQ(DescribeCombatPopup(shown), std::string("Miss | FF808080 alpha 255 | 1924.04,222.49 line 81.00 | 0.99876"));
}

TEST(each_started_popup_takes_the_decision_before_it_and_its_particles_take_the_starts)
{
    PopupTies ties;
    ties.Decided(kHit);
    ties.Started(kTask1);
    ties.Decided(kMiss);
    ties.Started(kTask2);
    ties.Built(kParticle1, kTask2);
    ties.Built(kParticle2, kTask1);
    CHECK(ties.Of(kParticle1) == kMiss);
    CHECK(ties.Of(kParticle2) == kHit);
}

TEST(a_start_takes_only_the_last_decision_and_a_second_start_takes_none)
{
    PopupTies ties;
    ties.Decided(kHit);
    ties.Decided(kMiss);
    ties.Started(kTask1);
    ties.Started(kTask2);
    ties.Built(kParticle1, kTask1);
    ties.Built(kParticle2, kTask2);
    CHECK(ties.Of(kParticle1) == kMiss);
    CHECK(!ties.Of(kParticle2));
}

TEST(a_particle_of_a_task_nobody_started_has_no_message)
{
    PopupTies ties;
    ties.Built(kParticle1, kTask1);
    CHECK(!ties.Of(kParticle1));
    CHECK(!ties.Of(kParticle2));
}

TEST(a_particle_built_again_at_its_address_takes_the_new_tasks_message_or_none)
{
    PopupTies ties;
    ties.Decided(kHit);
    ties.Started(kTask1);
    ties.Decided(kCure);
    ties.Started(kTask2);
    ties.Built(kParticle1, kTask1);
    ties.Built(kParticle1, kTask2);
    CHECK(ties.Of(kParticle1) == kCure);
    ties.Built(kParticle1, 0x3000);
    CHECK(!ties.Of(kParticle1));
}

TEST(the_ties_keep_the_last_64_starts)
{
    PopupTies ties;
    for (uint32_t i = 1; i <= 65; ++i)
    {
        ties.Decided(PopupEvent{i, 0, 0});
        ties.Started(kTask1 * i);
    }
    ties.Built(kParticle1, kTask1);
    ties.Built(kParticle2, kTask1 * 2);
    ties.Built(kParticle2 + 1, kTask1 * 65);
    CHECK(!ties.Of(kParticle1));
    CHECK(ties.Of(kParticle2) && ties.Of(kParticle2)->message == 2);
    CHECK(ties.Of(kParticle2 + 1) && ties.Of(kParticle2 + 1)->message == 65);
}

namespace
{
    // The kinds are the client's own (its byte table at 0x35CAE0): 1 damage, 2 recovery, 3 miss.
    constexpr uint8_t kDamageKind = 1, kRecoveryKind = 2, kMissKind = 3;
    constexpr uint32_t kYou = 0x400, kYourPet = 0x701, kMob = 0x0B2, kPartyMember = 0x405;

    // The type the ties give a popup the game decided on for event, after the ones decided before it.
    std::optional<PopupType> TypeOf(PopupTies& ties, const PopupEvent& event)
    {
        ties.Decided(event);
        ties.Started(kTask1);
        ties.Built(kParticle1, kTask1);
        return ties.Of(kParticle1)->type;
    }

    std::optional<PopupType> TypeOf(const PopupEvent& event)
    {
        PopupTies ties;
        ties.SetYou(kYou, kYourPet);
        return TypeOf(ties, event);
    }
}

TEST(a_popup_is_typed_by_what_happened_and_plain_damage_by_whether_it_is_yours)
{
    CHECK(TypeOf(PopupEvent{67, kYou, kMob, kDamageKind}) == PopupType::Critical);
    CHECK(TypeOf(PopupEvent{67, kMob, kYou, kDamageKind}) == PopupType::Critical);
    CHECK(TypeOf(PopupEvent{353, kPartyMember, kMob, kDamageKind}) == PopupType::Critical);
    CHECK(TypeOf(PopupEvent{1, kYou, kMob, kDamageKind}) == PopupType::Dealt);
    CHECK(TypeOf(PopupEvent{1, kYourPet, kMob, kDamageKind}) == PopupType::Dealt);
    CHECK(TypeOf(PopupEvent{1, kMob, kYou, kDamageKind}) == PopupType::Taken);
    CHECK(TypeOf(PopupEvent{1, kMob, kYourPet, kDamageKind}) == PopupType::Taken);
    CHECK(!TypeOf(PopupEvent{1, kPartyMember, kMob, kDamageKind}));
    CHECK(!TypeOf(PopupEvent{1, kMob, kPartyMember, kDamageKind}));
    CHECK(TypeOf(PopupEvent{2, kPartyMember, kMob, kDamageKind}) == PopupType::Spell);
    CHECK(TypeOf(PopupEvent{252, kYou, kMob, kDamageKind}) == PopupType::Burst);
    CHECK(TypeOf(PopupEvent{7, kPartyMember, kPartyMember, kRecoveryKind}) == PopupType::Recovery);
    CHECK(TypeOf(PopupEvent{25, kYou, kYou, kRecoveryKind}) == PopupType::Recovery);
    CHECK(TypeOf(PopupEvent{15, kMob, kYou, kMissKind}) == PopupType::Miss);
    CHECK(TypeOf(PopupEvent{70, kYou, kMob, kMissKind}) == PopupType::Miss);
}

TEST(no_pet_is_not_an_entity_at_index_0)
{
    PopupTies ties;
    ties.SetYou(kYou, 0);
    CHECK(!TypeOf(ties, PopupEvent{1, 0, kMob, kDamageKind}));
}

TEST(damage_to_the_next_target_of_a_spell_is_the_spells_and_only_after_that_actors_spell)
{
    PopupTies ties;
    ties.SetYou(kYou, kYourPet);
    TypeOf(ties, PopupEvent{2, kPartyMember, kMob, kDamageKind});
    CHECK(TypeOf(ties, PopupEvent{264, kPartyMember, kMob + 1, kDamageKind}) == PopupType::Spell);
    CHECK(TypeOf(ties, PopupEvent{264, kPartyMember, kMob + 2, kDamageKind}) == PopupType::Spell);
    TypeOf(ties, PopupEvent{252, kPartyMember, kMob, kDamageKind});
    CHECK(TypeOf(ties, PopupEvent{264, kPartyMember, kMob + 1, kDamageKind}) == PopupType::Spell);
    TypeOf(ties, PopupEvent{185, kPartyMember, kMob, kDamageKind});
    CHECK(!TypeOf(ties, PopupEvent{264, kPartyMember, kMob + 1, kDamageKind}));
    TypeOf(ties, PopupEvent{2, kYou, kMob, kDamageKind});
    CHECK(!TypeOf(ties, PopupEvent{264, kPartyMember, kMob + 1, kDamageKind}));
}

namespace
{
    constexpr uint32_t kPartyPet = 0x702, kStranger = 0x500, kStrangerPet = 0x703, kCharmed = 0x0C0;
    constexpr uint8_t kOnYou = 1, kOnParty = 2, kOnOthers = 4, kOnEnemies = 8, kEverywhere = 0x0F;

    PopupTies FilterTies(const PopupFilter& filter, uint32_t pet = kYourPet)
    {
        PopupTies ties;
        const uint32_t party[] = {kYou, kYourPet, kPartyMember, kPartyPet};
        ties.SetYou(kYou, pet, party);
        ties.SetFilter(filter);
        return ties;
    }

    PopupFilter Only(PopupShowRow row, uint8_t bits, PopupActors actors = PopupActors::Everyone)
    {
        PopupFilter filter;
        filter.shown[static_cast<size_t>(row)] = bits;
        filter.onEnemies                       = actors;
        return filter;
    }

    PopupEvent Hit(uint32_t actor, uint32_t target) { return PopupEvent{1, actor, target, kDamageKind}; }
}

TEST(nothing_is_hidden_until_a_row_is_switched_off)
{
    const PopupTies fresh;
    CHECK(fresh.Shows(Hit(kStranger, kMob)) && fresh.Shows(Hit(kMob, kStranger)));
    const PopupTies ties = FilterTies(PopupFilter{});
    for (const uint32_t target : {kYou, kYourPet, kPartyMember, kPartyPet, kStranger, kStrangerPet, kMob})
        CHECK(ties.Shows(Hit(kMob + 1, target)));
}

TEST(a_rows_toggle_hides_its_numbers_by_where_they_land)
{
    const auto lands = [](uint8_t bits, uint32_t target) {
        return FilterTies(Only(PopupShowRow::Damage, bits)).Shows(Hit(kMob + 1, target));
    };
    for (const uint32_t yours : {kYou, kYourPet})
        CHECK(lands(kOnYou, yours) && !lands(kEverywhere & ~kOnYou, yours));
    for (const uint32_t partys : {kPartyMember, kPartyPet})
        CHECK(lands(kOnParty, partys) && !lands(kEverywhere & ~kOnParty, partys));
    for (const uint32_t others : {kStranger, kStrangerPet})
        CHECK(lands(kOnOthers, others) && !lands(kEverywhere & ~kOnOthers, others));
    CHECK(lands(kOnEnemies, kMob) && !lands(kEverywhere & ~kOnEnemies, kMob));
}

TEST(no_entity_at_index_0_is_in_your_party)
{
    CHECK(!FilterTies(Only(PopupShowRow::Damage, kOnParty)).Shows(Hit(kMob, 0)));
    CHECK(!FilterTies(Only(PopupShowRow::Damage, kEverywhere, PopupActors::Party)).Shows(Hit(0, kMob)));
    CHECK(!FilterTies(Only(PopupShowRow::Damage, kOnYou), 0).Shows(Hit(kMob, 0))); // no pet out
}

TEST(a_pet_with_a_mobs_index_is_yours_and_not_an_enemy)
{
    const PopupTies ties = FilterTies(Only(PopupShowRow::Damage, kOnYou, PopupActors::Yours), kCharmed);
    CHECK(ties.Shows(Hit(kMob, kCharmed)));
    const PopupTies enemies = FilterTies(Only(PopupShowRow::Damage, kOnEnemies, PopupActors::Yours), kCharmed);
    CHECK(!enemies.Shows(Hit(kMob, kCharmed)) && enemies.Shows(Hit(kCharmed, kMob)));
}

TEST(a_number_on_an_enemy_shows_only_from_those_on_enemies_names)
{
    const auto from = [](PopupActors actors, uint32_t actor) {
        return FilterTies(Only(PopupShowRow::Damage, kEverywhere, actors)).Shows(Hit(actor, kMob));
    };
    for (const uint32_t yours : {kYou, kYourPet})
        CHECK(from(PopupActors::Yours, yours) && from(PopupActors::Party, yours) && from(PopupActors::Everyone, yours));
    for (const uint32_t partys : {kPartyMember, kPartyPet})
        CHECK(!from(PopupActors::Yours, partys) && from(PopupActors::Party, partys) && from(PopupActors::Everyone, partys));
    for (const uint32_t others : {kStranger, kStrangerPet, kMob + 1})
        CHECK(!from(PopupActors::Yours, others) && !from(PopupActors::Party, others) && from(PopupActors::Everyone, others));
    // Off an enemy the choice changes nothing.
    CHECK(FilterTies(Only(PopupShowRow::Damage, kEverywhere, PopupActors::Yours)).Shows(Hit(kStranger, kStranger + 1)));
}

TEST(each_row_hides_its_own_kind_of_number_and_no_other)
{
    // By msg_basic's ids: one of each row, landing on you. 293 is Fusion (287 + 6); 230 gains and 236 is, statuses.
    const std::pair<PopupShowRow, PopupEvent> kinds[] = {{PopupShowRow::Damage, {1, kMob, kYou, kDamageKind}},
        {PopupShowRow::Damage, {1, kYou, kYou, kDamageKind}}, {PopupShowRow::Critical, {67, kMob, kYou, kDamageKind}},
        {PopupShowRow::Burst, {252, kMob, kYou, kDamageKind}}, {PopupShowRow::Skillchain, {293, kMob, kYou, kDamageKind}},
        {PopupShowRow::Spell, {2, kMob, kYou, kDamageKind}}, {PopupShowRow::Miss, {15, kMob, kYou, kMissKind}},
        {PopupShowRow::Recovery, {7, kPartyMember, kYou, kRecoveryKind}},
        {PopupShowRow::Buffs, {230, kYou, kYou, kRecoveryKind}}, {PopupShowRow::Debuffs, {236, kMob, kYou, kDamageKind}}};
    for (int row = 0; row < kPopupRowCount; ++row)
    {
        const PopupTies ties = FilterTies(Only(static_cast<PopupShowRow>(row), 0));
        for (const auto& [its, event] : kinds)
            CHECK_EQ(ties.Shows(event), its != static_cast<PopupShowRow>(row));
    }
    // Plain damage between others has no type and is Damage.
    CHECK(!FilterTies(Only(PopupShowRow::Damage, 0)).Shows(Hit(kStranger, kStranger + 1)));
}

TEST(a_hidden_number_is_tied_to_nothing_and_takes_no_line)
{
    PopupTies ties = FilterTies(Only(PopupShowRow::Damage, kEverywhere & ~kOnParty));
    CHECK(!ties.Decided(Hit(kMob, kPartyMember)));
    ties.Started(kTask1);
    ties.Built(kParticle1, kTask1);
    CHECK(!ties.Of(kParticle1));
    CHECK(ties.Decided(Hit(kMob, kYou)));
    ties.Started(kTask2);
    ties.Built(kParticle2, kTask2);
    CHECK(ties.Of(kParticle2) && ties.Of(kParticle2)->line == 0);
}

TEST(a_hidden_spell_still_makes_its_next_targets_damage_the_spells)
{
    PopupTies ties = FilterTies(Only(PopupShowRow::Spell, kEverywhere & ~kOnParty));
    CHECK(!ties.Decided(PopupEvent{2, kMob, kPartyMember, kDamageKind}));
    CHECK(TypeOf(ties, PopupEvent{264, kMob, kYou, kDamageKind}) == PopupType::Spell);
}

TEST(the_samples_all_land_on_you_so_a_row_with_you_off_skips_its_own)
{
    PopupTestRun run;
    run.Start(0.0);
    const PopupTies ties = FilterTies(Only(PopupShowRow::Critical, kEverywhere & ~kOnYou, PopupActors::Yours));
    int shown = 0, hidden = 0;
    while (const std::optional<PopupSample> sample = run.Next(1000.0))
        (ties.Shows(SampleEvent(*sample, kYou, kMob)) ? shown : hidden) += 1;
    CHECK_EQ(hidden, 1); // the one Critical of the twelve
    CHECK_EQ(shown, 11);
}

namespace
{
    enum class Toggle { OnSelf, OnMobsByYou, OnMobsByOthers, OnPlayers };
    PopupTies VisibleTies(std::optional<Toggle> off, uint32_t pet = kYourPet)
    {
        PopupFilter filter;
        filter.onSelf         = off != Toggle::OnSelf;
        filter.onMobsByYou    = off != Toggle::OnMobsByYou;
        filter.onMobsByOthers = off != Toggle::OnMobsByOthers;
        filter.onPlayers      = off != Toggle::OnPlayers;
        return FilterTies(filter, pet);
    }

    // Placements showing every kind but type in place.
    PopupPlacements Without(PopupLanding place, PopupType type)
    {
        PopupPlacements placements{};
        placements[static_cast<size_t>(place)].shown &= static_cast<uint16_t>(~(1u << static_cast<unsigned>(type)));
        return placements;
    }

    PopupTies KindTies(const PopupPlacements& placements)
    {
        PopupTies ties = FilterTies(PopupFilter{});
        ties.SetPlacements(placements);
        return ties;
    }
}

// The card: On Self is what is done to you, On Mobs by You what you do to an enemy, On Mobs by Others what others do
// to one, and On Players what is done to other players by anyone. Your pet counts as you.
TEST(each_visibility_toggle_hides_only_what_it_names)
{
    const std::pair<PopupEvent, Toggle> cases[] = {{Hit(kYou, kMob), Toggle::OnMobsByYou},
        {Hit(kYourPet, kMob), Toggle::OnMobsByYou}, {Hit(kStranger, kMob), Toggle::OnMobsByOthers},
        {Hit(kPartyMember, kMob), Toggle::OnMobsByOthers}, {Hit(kMob + 1, kMob), Toggle::OnMobsByOthers},
        {Hit(kMob, kYou), Toggle::OnSelf}, {Hit(kMob, kYourPet), Toggle::OnSelf}, {Hit(kYou, kYou), Toggle::OnSelf},
        {Hit(kMob, kStranger), Toggle::OnPlayers}, {Hit(kMob, kPartyMember), Toggle::OnPlayers},
        {Hit(kStranger, kStranger + 1), Toggle::OnPlayers}, {Hit(kYou, kStrangerPet), Toggle::OnPlayers}};
    for (const Toggle off : {Toggle::OnSelf, Toggle::OnMobsByYou, Toggle::OnMobsByOthers, Toggle::OnPlayers})
    {
        const PopupTies ties = VisibleTies(off);
        for (const auto& [event, toggle] : cases)
            CHECK_EQ(ties.Shows(event), toggle != off);
    }
    for (const auto& [event, toggle] : cases)
        CHECK(VisibleTies(std::nullopt).Shows(event));
}

TEST(your_charmed_pet_is_you_whether_it_takes_a_hit_or_deals_one)
{
    CHECK(!VisibleTies(Toggle::OnSelf, kCharmed).Shows(Hit(kMob, kCharmed)));
    CHECK(VisibleTies(Toggle::OnMobsByYou, kCharmed).Shows(Hit(kMob, kCharmed)));
    CHECK(VisibleTies(Toggle::OnMobsByOthers, kCharmed).Shows(Hit(kMob, kCharmed)));
    CHECK(!VisibleTies(Toggle::OnMobsByYou, kCharmed).Shows(Hit(kCharmed, kMob)));
    CHECK(VisibleTies(Toggle::OnMobsByOthers, kCharmed).Shows(Hit(kCharmed, kMob)));
}

TEST(each_kind_switched_off_in_a_placement_hides_only_that_kind_where_it_lands)
{
    // By PopupType, one of each, landing on you. 293 is Fusion (287 + 6); 230 gains and 236 is, statuses.
    const PopupEvent kinds[kPopupTypeCount] = {{1, kYou, kYou, kDamageKind}, {1, kMob, kYou, kDamageKind},
        {7, kPartyMember, kYou, kRecoveryKind}, {15, kMob, kYou, kMissKind}, {67, kMob, kYou, kDamageKind},
        {252, kMob, kYou, kDamageKind}, {293, kMob, kYou, kDamageKind}, {2, kMob, kYou, kDamageKind},
        {230, kYou, kYou, kRecoveryKind}, {236, kMob, kYou, kDamageKind}};
    for (int type = 0; type < kPopupTypeCount; ++type)
    {
        const PopupTies ties = KindTies(Without(PopupLanding::Self, static_cast<PopupType>(type)));
        for (int other = 0; other < kPopupTypeCount; ++other)
            CHECK_EQ(ties.Shows(kinds[other]), other != type);
    }
    const PopupTies noMiss = KindTies(Without(PopupLanding::Self, PopupType::Miss));
    CHECK(noMiss.Shows(PopupEvent{15, kYou, kMob, kMissKind}) && noMiss.Shows(PopupEvent{15, kMob, kStranger, kMissKind}));
    const PopupTies noMobMiss = KindTies(Without(PopupLanding::Mobs, PopupType::Miss));
    CHECK(!noMobMiss.Shows(PopupEvent{15, kYou, kMob, kMissKind}) && noMobMiss.Shows(PopupEvent{15, kMob, kYou, kMissKind}));
}

// Plain damage between others is no kind of its own: it counts as Damage You Deal on a mob and Damage You Take on
// anyone else, as its column does.
TEST(plain_damage_between_others_counts_as_damage_dealt_on_a_mob_and_damage_taken_on_a_player)
{
    const PopupTies mobs = KindTies(Without(PopupLanding::Mobs, PopupType::Dealt));
    CHECK(!mobs.Shows(Hit(kStranger, kMob)) && mobs.Shows(Hit(kMob, kStranger)));
    const PopupTies players = KindTies(Without(PopupLanding::Players, PopupType::Taken));
    CHECK(!players.Shows(Hit(kMob, kStranger)) && players.Shows(Hit(kStranger, kMob)));
}

TEST(popups_on_you_mobs_and_players_all_take_the_one_placement)
{
    Settings s;
    s.combatPopupPlacement = PopupPlacement{Each(PopupSide::Left), 0x0F0};
    const PopupPlacements placed = PopupPlacementsOf(s);
    CHECK(placed[0] == s.combatPopupPlacement && placed[1] == s.combatPopupPlacement && placed[2] == s.combatPopupPlacement);
}

TEST(the_samples_all_land_on_you_so_on_self_off_hides_them_all_and_a_kind_off_its_own)
{
    const auto shown = [](const PopupTies& ties) {
        PopupTestRun run;
        run.Start(0.0);
        int count = 0;
        while (const std::optional<PopupSample> sample = run.Next(1000.0))
            count += ties.Shows(SampleEvent(*sample, kYou, kMob)) ? 1 : 0;
        return count;
    };
    CHECK_EQ(shown(VisibleTies(std::nullopt)), 12);
    CHECK_EQ(shown(VisibleTies(Toggle::OnSelf)), 0);
    PopupPlacements placements = Without(PopupLanding::Self, PopupType::Buff);
    placements[0].shown &= static_cast<uint16_t>(~(1u << static_cast<unsigned>(PopupType::Debuff)));
    CHECK_EQ(shown(KindTies(placements)), 10); // Protect and Paralysis
}

TEST(a_popup_of_a_type_picked_custom_takes_that_color_at_the_games_alpha)
{
    const PopupEvent critical{67, kYou, kMob, kDamageKind, PopupType::Critical};
    const CombatPopup popup = Popup("210", 0, 0, 54, 81, 0x40404040, 0.5f, critical);
    std::array<ColorPick, kPopupTypeCount> picks{};
    picks[static_cast<size_t>(PopupType::Critical)] = ColorPick{ColorSource::Custom, ColorFromRgb(0xFF0000)};
    const ShownCombatPopup custom = ShownCombatPopups({popup}, 1.0f, picks, kOnTarget)[0];
    CHECK_EQ(custom.color, 0xFFFF0000u);
    CHECK_EQ(custom.alpha, 0x80u);
    picks[static_cast<size_t>(PopupType::Critical)].source = ColorSource::Game;
    CHECK_EQ(ShownCombatPopups({popup}, 1.0f, picks, kOnTarget)[0].color, 0xFF808080u);
}

TEST(a_popup_with_no_type_keeps_the_games_color_whatever_is_picked)
{
    const auto shown = [](std::optional<PopupEvent> event) {
        return ShownCombatPopups({Popup("128", 0, 0, 54, 81, 0x40404040, 0.5f, event)}, 1.0f, Picks(ColorPick{ColorSource::Custom, ColorFromRgb(0x00FF00)}), kOnTarget)[0].color;
    };
    CHECK_EQ(shown(PopupEvent{1, kPartyMember, kMob, kDamageKind}), 0xFF808080u);
    CHECK_EQ(shown(std::nullopt), 0xFF808080u);
    CHECK_EQ(shown(PopupEvent{1, kYou, kMob, kDamageKind, PopupType::Dealt}), 0xFF00FF00u);
}

TEST(combat_popups_say_whether_headsup_takes_the_games_draws_its_own_filters_them_and_pops_statuses)
{
    Settings s;
    const auto run = [&](PopupMode mode, bool failed = false, bool damageShown = true) {
        s.combatPopupMode = mode;
        return PopupRunOf(s, failed, damageShown);
    };
    // take, draw, filter, statuses
    CHECK(run(PopupMode::HeadsUp) == (PopupRun{true, true, true, true}));
    CHECK(run(PopupMode::HeadsUp, false, false) == (PopupRun{true, true, true, false})); // the game's Damage Display is log only
    CHECK(run(PopupMode::HeadsUp, true) == (PopupRun{false, true, true, true}));          // the game's are back
    CHECK(run(PopupMode::Vanilla) == PopupRun{});
    CHECK(run(PopupMode::Hidden) == (PopupRun{true, false, false, false}));
    CHECK(run(PopupMode::Hidden, true) == (PopupRun{true, false, false, false})); // HeadsUp's own draw is not needed to hide
    s.enabled = false;
    for (const PopupMode mode : {PopupMode::Hidden, PopupMode::Vanilla, PopupMode::HeadsUp})
        CHECK(run(mode) == PopupRun{});
}

TEST(with_custom_colors_off_every_popup_keeps_the_games_color)
{
    PopupSwitches off;
    off.colors = false;
    const PopupEvent critical{67, kYou, kMob, kDamageKind, PopupType::Critical};
    std::array<ColorPick, kPopupTypeCount> picks = Picks(ColorPick{ColorSource::Custom, ColorFromRgb(0xFF0000)});
    const CombatPopup popup = Popup("210", 0, 0, 54, 81, 0x40404040, 0.5f, critical);
    CHECK_EQ(ShownCombatPopups({popup}, 1.0f, picks, kOnTarget, off)[0].color, 0xFF808080u);
    CHECK_EQ(ShownCombatPopups({popup}, 1.0f, picks, kOnTarget)[0].color, 0xFFFF0000u);
}

TEST(a_skillchain_says_its_name_by_the_servers_number_for_it)
{
    // The server sends 287 + n for a skillchain's damage and 384 + n for what it heals, n by its ActionProcSkillChain.
    const auto words = [](std::string_view text, uint32_t message) { return CombatPopupWords(text, PopupEvent{message, 0, 0}); };
    CHECK_EQ(words("412", 287 + 6), std::string("Fusion 412"));
    CHECK_EQ(words("412", 384 + 6), std::string("Fusion 412"));
    CHECK_EQ(words("300", 287 + 1), std::string("Light 300"));
    CHECK_EQ(words("57", 287 + 8), std::string("Liquefaction 57"));
    CHECK_EQ(words("88", 287 + 14), std::string("Impaction 88"));
    CHECK_EQ(words("900", 287 + 15), std::string("Radiance 900"));
    CHECK_EQ(words("900", 767), std::string("Radiance 900"));
    CHECK_EQ(words("900", 768), std::string("Umbra 900"));
    CHECK_EQ(words("900", 770), std::string("Umbra 900"));
}

TEST(a_skillchain_is_its_own_type_whether_it_hurts_or_heals)
{
    CHECK(TypeOf(PopupEvent{287 + 6, kPartyMember, kMob, kDamageKind}) == PopupType::Skillchain);
    CHECK(TypeOf(PopupEvent{384 + 6, kMob, kMob, kRecoveryKind}) == PopupType::Skillchain);
    CHECK(TypeOf(PopupEvent{767, kYou, kMob, kDamageKind}) == PopupType::Skillchain);
}

TEST(a_skillchain_on_element_takes_its_elements_color_and_on_custom_the_custom_one)
{
    const auto shown = [](uint32_t message, const ColorPick& pick) {
        std::array<ColorPick, kPopupTypeCount> picks = kGamePicks;
        picks[static_cast<size_t>(PopupType::Skillchain)] = pick;
        const PopupEvent skillchain{message, kYou, kMob, kDamageKind, PopupType::Skillchain};
        return ShownCombatPopups({Popup("412", 0, 0, 54, 81, 0x40404040, 0.5f, skillchain)}, 1.0f, picks, kOnTarget)[0].color;
    };
    CHECK_EQ(shown(287 + 6, ColorPick{ColorSource::Element}), ElementColor(Element::Fire));
    CHECK_EQ(shown(287 + 14, ColorPick{ColorSource::Element}), ElementColor(Element::Lightning));
    CHECK_EQ(shown(287 + 3, ColorPick{ColorSource::Element}), ElementColor(Element::Earth));
    CHECK_EQ(shown(768, ColorPick{ColorSource::Element}), ElementColor(Element::Dark));
    CHECK_EQ(shown(287 + 6, ColorPick{ColorSource::Custom, ColorFromRgb(0x123456)}), 0xFF123456u);
    CHECK_EQ(shown(287 + 6, ColorPick{ColorSource::Game}), 0xFF808080u);
}

TEST(with_skillchain_names_off_a_skillchain_is_the_games_plain_number)
{
    PopupSwitches off;
    off.skillchainNames = false;
    CHECK_EQ(CombatPopupWords("412", PopupEvent{287 + 6, 0, 0}, off), std::string("412"));
    CHECK_EQ(CombatPopupWords("900", PopupEvent{767, 0, 0}, off), std::string("900"));
}

TEST(the_test_run_gives_its_samples_one_at_a_time_350_ms_apart_and_starts_over_when_started_again)
{
    PopupTestRun run;
    CHECK(!run.Next(1.0));
    run.Start(1.0);
    const std::optional<PopupSample> first = run.Next(1.0);
    CHECK(first.has_value());
    CHECK(!run.Next(1.0));
    CHECK(!run.Next(1.349));
    const std::optional<PopupSample> second = run.Next(1.35);
    CHECK(second && second->value != first->value);
    run.Start(1.5);
    const std::optional<PopupSample> again = run.Next(1.5);
    CHECK(again && again->message == first->message && again->value == first->value);
}

TEST(the_test_run_ends_after_its_last_sample)
{
    PopupTestRun run;
    run.Start(0.0);
    size_t samples = 0;
    while (run.Next(1000.0)) ++samples;
    CHECK(samples > 0);
    CHECK(!run.Next(2000.0));
    // The next run starts a gap after the last sample, so the samples keep their pace from one run to the next.
    run.Start(10.0);
    const double last = 10.0 + static_cast<double>(samples - 1) * PopupTestRun::kTestGap;
    CHECK(!run.Over(last));
    CHECK(!run.Over(last + PopupTestRun::kTestGap - 0.001));
    CHECK(run.Over(last + PopupTestRun::kTestGap));
}

TEST(the_test_runs_samples_have_every_type_with_a_color_pick)
{
    PopupTestRun run;
    run.Start(0.0);
    PopupTies ties;
    ties.SetYou(kYou, 0);
    std::array<bool, kPopupTypeCount> seen{};
    while (const std::optional<PopupSample> sample = run.Next(1000.0))
        if (const std::optional<PopupType> type = TypeOf(ties, SampleEvent(*sample, kYou, kMob)))
            seen[static_cast<size_t>(*type)] = true;
    for (int t = 0; t < kPopupTypeCount; ++t)
        CHECK(seen[static_cast<size_t>(t)]);
}

TEST(a_sample_stands_over_you_done_by_you_or_by_another)
{
    const PopupSample yours{1, 128, kDamageKind, true}, theirs{1, 64, kDamageKind, false};
    PopupEvent mine{1, kYou, kYou, kDamageKind}, others{1, kMob, kYou, kDamageKind};
    mine.sample = others.sample = true;
    CHECK(SampleEvent(yours, kYou, kMob) == mine);
    CHECK(SampleEvent(theirs, kYou, kMob) == others);
}

namespace
{
    // The line a popup the game starts on target at now is moved down by, after the ones started before it.
    uint8_t LineOf(PopupTies& ties, const PopupEvent& event, double now, uintptr_t task)
    {
        ties.SetNow(now);
        ties.Decided(event);
        ties.Started(task);
        ties.Built(task + 1, task);
        return ties.Of(task + 1)->line;
    }

    uint8_t LineOf(PopupTies& ties, uint32_t target, double now, uintptr_t task)
    {
        return LineOf(ties, PopupEvent{1, kMob, target, kDamageKind}, now, task);
    }
}

TEST(popups_started_together_on_one_target_each_take_the_next_free_line)
{
    PopupTies ties;
    CHECK_EQ(LineOf(ties, kYou, 10.0, 0x1000), 0);
    CHECK_EQ(LineOf(ties, kYou, 10.0, 0x2000), 1);
    CHECK_EQ(LineOf(ties, kYou, 10.2, 0x3000), 2);
    CHECK_EQ(LineOf(ties, kMob, 10.2, 0x4000), 0);
}

TEST(popups_on_different_sides_of_one_target_spread_in_stacks_of_their_own)
{
    PopupTies ties;
    ties.SetYou(kYou, 0);
    PopupSides sides = Each(PopupSide::Right);
    sides[static_cast<size_t>(PopupType::Recovery)] = PopupSide::Left;
    ties.SetPlacements(Everywhere(sides));
    const PopupEvent hit{1, kMob, kYou, kDamageKind}, cure{7, kYou, kYou, kRecoveryKind};
    CHECK_EQ(LineOf(ties, hit, 10.0, 0x1000), 0);
    CHECK_EQ(LineOf(ties, cure, 10.0, 0x2000), 0);
    CHECK_EQ(LineOf(ties, hit, 10.1, 0x3000), 1);
    CHECK_EQ(LineOf(ties, cure, 10.1, 0x4000), 1);
    ties.SetPlacements(Everywhere(Each(PopupSide::Middle)));
    CHECK_EQ(LineOf(ties, cure, 10.2, 0x5000), 2);
}

TEST(a_popups_line_is_free_again_once_the_popup_on_it_is_gone)
{
    PopupTies ties;
    // A line is held as long as HeadsUp shows its popup: Duration and then Fade Speed.
    constexpr double kLife = 1.5;
    ties.SetLife(kLife);
    CHECK_EQ(LineOf(ties, kYou, 10.0, 0x1000), 0);
    CHECK_EQ(LineOf(ties, kYou, 11.0, 0x2000), 1);
    CHECK_EQ(LineOf(ties, kYou, 10.0 + kLife, 0x3000), 0);
    CHECK_EQ(LineOf(ties, kYou, 11.0 + kLife, 0x4000), 1);
}

TEST(a_popup_on_a_later_line_is_drawn_that_many_lines_lower)
{
    PopupEvent event{1, kMob, kYou, kDamageKind, PopupType::Taken};
    event.line = 2;
    const ShownCombatPopup shown = ShownCombatPopups({Popup("64", 100, 200, 154, 281, 0x80404040, 0.5f, event)}, 0.5f, kGamePicks, kOnTarget)[0];
    CHECK(Near(shown.center.x, 127.0f));
    CHECK(Near(shown.center.y, 240.5f + 2 * 40.5f));
}

TEST(an_early_call_says_no_to_the_chat_line_and_asks_the_game_about_the_popup)
{
    EarlyPopups early;
    uint16_t mark    = 0xFFFF;
    uint32_t message = 1;
    early.Begin(&mark, &message);
    CHECK_EQ(mark, 0);
    CHECK(early.Answer(false) == kPopupNo);
    CHECK(!early.Answer(true));
    early.End();
    CHECK(!early.Answer(false) && !early.Answer(true));
}

TEST(a_record_popped_early_skips_the_games_popup_once_and_keeps_its_line)
{
    EarlyPopups early;
    uint16_t popped = 0, missed = 0;
    uint32_t message = 1;
    early.Begin(&popped, &message);
    early.Started();
    early.End();
    early.Begin(&missed, &message);
    early.End();
    early.Started(); // a popup the game starts later, outside an early call, marks nothing
    CHECK_EQ(missed, 0);
    early.Show(&popped, &message);
    CHECK(early.Answer(true) == kPopupNo);
    CHECK(!early.Answer(false));
    early.Shown();
    CHECK(!early.Answer(true));
    early.Show(&popped, &message);
    CHECK(!early.Answer(true));
    early.Shown();
    early.Show(&missed, &message);
    CHECK(!early.Answer(true));
}

TEST(a_record_parsed_before_headsup_came_pops_as_the_game_pops_it)
{
    EarlyPopups early;
    for (uint16_t garbage : {uint16_t{0x0002}, uint16_t{0xFFFF}, uint16_t{0x5A58}})
    {
        uint16_t mark    = garbage;
        uint32_t message = 0;
        early.Show(&mark, &message);
        CHECK(!early.Answer(true));
        CHECK_EQ(mark, garbage);
        early.Shown();
    }
    early.Show(nullptr, nullptr);
    CHECK(!early.Answer(true));
}

TEST(with_show_right_away_off_nothing_starts_early_and_the_chat_line_is_the_games)
{
    EarlyPopups early;
    early.SetOn(false);
    uint16_t mark    = 0x1234;
    uint32_t message = 1;
    CHECK(!early.Begin(&mark, &message));
    CHECK_EQ(mark, 0x1234);
    CHECK(!early.Answer(false) && !early.Answer(true));
    early.SetOn(true);
    CHECK(early.Begin(&mark, &message));
    CHECK(early.Answer(false) == kPopupNo);
}

TEST(with_show_right_away_off_popups_started_together_keep_the_games_one_place)
{
    PopupTies ties;
    ties.SetSpread(false);
    CHECK_EQ(LineOf(ties, kYou, 10.0, 0x1000), 0);
    CHECK_EQ(LineOf(ties, kYou, 10.0, 0x2000), 0);
}

namespace
{
    // A popup the game draws 54 x 81 with its middle at 127,240.5, over a body whose game name's bottom is at row 140
    // and whose feet are at row 540: 400 pixels tall. Popups beside it start 90% of the way up from its feet, at row 180.
    constexpr PopupEvent kOnMob{1, kYou, kMob, kDamageKind, PopupType::Dealt};
    constexpr PopupBody kMobBody{140.0f, 540.0f};
    constexpr float kHeadHeight = 0.9f, kHeadRow = 180.0f;

    PopupPlacing Placing(const PopupSides& sides, std::optional<PopupBody> body, float spread = 0.0f, float nudge = 0.0f,
        float height = kHeadHeight)
    {
        return PopupPlacing{Everywhere(sides), height, spread, nudge, [body](uint32_t) { return body; }};
    }

    ShownCombatPopup Placed(PopupSide side, std::optional<PopupBody> body, uint8_t line = 0, float spread = 0.0f, float nudge = 0.0f)
    {
        PopupEvent event = kOnMob;
        event.line       = line;
        return ShownCombatPopups({Popup("128", 100, 200, 154, 281, 0x80404040, 0.5f, event)}, 1.0f, kGamePicks,
            Placing(Each(side), body, spread, nudge))[0];
    }
}

TEST(a_popup_to_the_right_starts_a_quarter_of_its_bodys_height_right_of_the_games_place)
{
    const ShownCombatPopup right = Placed(PopupSide::Right, kMobBody);
    CHECK(Near(right.center.x, 127.0f + 100.0f) && Near(right.center.y, kHeadRow));
    CHECK_EQ(right.across, 0.0f);
    const ShownCombatPopup left = Placed(PopupSide::Left, kMobBody);
    CHECK(Near(left.center.x, 127.0f - 100.0f) && Near(left.center.y, kHeadRow));
    CHECK_EQ(left.across, 1.0f);
}

TEST(a_popup_beside_its_target_starts_at_its_share_of_the_body_up_from_the_feet_and_later_lines_go_down)
{
    const auto row = [](PopupSide side, float height, uint8_t line) {
        PopupEvent event = kOnMob;
        event.line       = line;
        return ShownCombatPopups({Popup("128", 100, 200, 154, 281, 0x80404040, 0.5f, event)}, 1.0f, kGamePicks,
            Placing(Each(side), kMobBody, 0.0f, 0.0f, height))[0].center.y;
    };
    CHECK(Near(row(PopupSide::Right, 0.0f, 0), 540.0f));
    CHECK(Near(row(PopupSide::Left, 1.0f, 0), 140.0f));
    CHECK(Near(row(PopupSide::Right, 0.25f, 2), 440.0f + 2 * 81.0f));
    CHECK(Near(Placed(PopupSide::Left, PopupBody{140.0f, std::nullopt}).center.y, 240.5f));
}

TEST(each_kind_of_popup_goes_to_the_side_picked_for_it)
{
    PopupSides sides = Each(PopupSide::Middle);
    sides[static_cast<size_t>(PopupType::Dealt)]    = PopupSide::Right;
    sides[static_cast<size_t>(PopupType::Recovery)] = PopupSide::Left;
    const PopupEvent cure{7, kYou, kMob, kRecoveryKind, PopupType::Recovery}, miss{15, kYou, kMob, kMissKind, PopupType::Miss};
    const std::vector<ShownCombatPopup> shown = ShownCombatPopups({Popup("128", 100, 200, 154, 281, 0x80404040, 0.5f, kOnMob),
        Popup("34", 100, 200, 154, 281, 0x80404040, 0.5f, cure), Popup(":", 100, 200, 154, 281, 0x80404040, 0.5f, miss)},
        1.0f, kGamePicks, Placing(sides, kMobBody));
    CHECK_EQ(shown.size(), size_t{3});
    CHECK(Near(shown[0].center.x, 227.0f) && shown[0].across == 0.0f);
    CHECK(Near(shown[1].center.x, 27.0f) && shown[1].across == 1.0f);
    CHECK(Near(shown[2].center.x, 127.0f) && Near(shown[2].center.y, kHeadRow) && shown[2].across == 0.5f);
}

TEST(plain_damage_between_others_goes_where_yours_dealt_goes_on_a_mob_and_where_yours_taken_goes_on_a_player)
{
    PopupSides sides = Each(PopupSide::Middle);
    sides[static_cast<size_t>(PopupType::Dealt)] = PopupSide::Right;
    sides[static_cast<size_t>(PopupType::Taken)] = PopupSide::Left;
    const auto across = [&](std::optional<PopupEvent> event) {
        return ShownCombatPopups({Popup("128", 100, 200, 154, 281, 0x80404040, 0.5f, event)}, 1.0f, kGamePicks,
            Placing(sides, kMobBody))[0].across;
    };
    CHECK_EQ(across(PopupEvent{1, kPartyMember, kMob, kDamageKind}), 0.0f);
    CHECK_EQ(across(PopupEvent{1, kMob, kPartyMember, kDamageKind}), 1.0f);
    CHECK_EQ(across(PopupEvent{1, kMob, kYourPet, kDamageKind}), 1.0f);
    CHECK_EQ(across(std::nullopt), 0.0f);
}

TEST(popups_on_a_mob_spread_by_the_mobs_columns)
{
    PopupTies ties;
    ties.SetYou(kYou, 0);
    PopupPlacements placements = Everywhere(Each(PopupSide::Right));
    const PopupEvent hit{1, kYou, kMob, kDamageKind}, miss{15, kYou, kMob, kMissKind};
    ties.SetPlacements(placements);
    CHECK_EQ(LineOf(ties, hit, 10.0, 0x1000), 0);
    CHECK_EQ(LineOf(ties, miss, 10.0, 0x2000), 1);
    placements[static_cast<size_t>(PopupLanding::Mobs)].sides[static_cast<size_t>(PopupType::Miss)] = PopupSide::Left;
    ties.SetPlacements(placements);
    CHECK_EQ(LineOf(ties, hit, 11.0, 0x3000), 0);
    CHECK_EQ(LineOf(ties, miss, 11.0, 0x4000), 0);
}

TEST(a_popup_goes_in_the_column_its_place_picks_for_its_kind)
{
    PopupPlacements placements = Everywhere(Each(PopupSide::Right));
    placements[static_cast<size_t>(PopupLanding::Mobs)].sides = Each(PopupSide::Left);
    PopupEvent onMob = kOnMob, onYou{1, kMob, kYou, kDamageKind, PopupType::Dealt};
    onMob.landing = PopupLanding::Mobs;
    const std::vector<ShownCombatPopup> shown =
        ShownCombatPopups({Popup("128", 100, 200, 154, 281, 0x80404040, 0.5f, onMob), Popup("64", 400, 200, 454, 281, 0x80404040, 0.5f, onYou)},
            1.0f, kGamePicks, PopupPlacing{placements, kHeadHeight, 0.0f, 0.0f, [](uint32_t) { return kMobBody; }});
    CHECK(shown.size() == 2 && shown[0].across == 1.0f && shown[1].across == 0.0f);
}

TEST(a_popup_beside_a_body_whose_feet_are_not_known_clears_it_by_a_line)
{
    const ShownCombatPopup right = Placed(PopupSide::Right, PopupBody{140.0f, std::nullopt});
    CHECK(Near(right.center.x, 127.0f + 81.0f));
    CHECK(Near(Placed(PopupSide::Right, std::nullopt).center.x, 127.0f + 81.0f));
}

TEST(a_popup_in_the_middle_is_centered_on_its_target_at_the_start_height_and_later_lines_go_down)
{
    const ShownCombatPopup middle = Placed(PopupSide::Middle, kMobBody);
    CHECK(Near(middle.center.x, 127.0f) && Near(middle.center.y, kHeadRow));
    CHECK_EQ(middle.across, 0.5f);
    CHECK(Near(Placed(PopupSide::Middle, kMobBody, 2).center.y, kHeadRow + 2 * 81.0f));
    CHECK(Near(Placed(PopupSide::Middle, std::nullopt, 1).center.y, 240.5f + 81.0f));
}

TEST(the_spread_moves_the_side_columns_out_from_the_body_and_leaves_the_middle)
{
    CHECK(Near(Placed(PopupSide::Right, kMobBody, 0, 20.0f).center.x, 127.0f + 100.0f + 20.0f));
    CHECK(Near(Placed(PopupSide::Left, kMobBody, 0, 20.0f).center.x, 127.0f - 100.0f - 20.0f));
    CHECK(Near(Placed(PopupSide::Right, std::nullopt, 0, 20.0f).center.x, 127.0f + 81.0f + 20.0f));
    CHECK(Near(Placed(PopupSide::Middle, kMobBody, 0, 20.0f).center.x, 127.0f));
}

TEST(a_nudge_moves_a_popup_up_or_down_from_its_place)
{
    const ShownCombatPopup nudged = Placed(PopupSide::Right, kMobBody, 0, 0.0f, -20.0f);
    CHECK(Near(nudged.center.x, 227.0f) && Near(nudged.center.y, kHeadRow - 20.0f));
}

TEST(a_popups_text_starts_or_ends_on_its_place_when_it_is_beside_its_target)
{
    const CombatTextSize text{40.0f, 30.0f, 3.0f, 5.0f, 19.0f, 24};
    const ScreenPoint center{100.4f, 200.6f};
    CHECK(PlaceCombatPopupText(center, 48.0f, text, 1.0f, 0.0f) == (SquareQuad{100.0f, 171.0f, 80.0f, 60.0f}));
    CHECK(PlaceCombatPopupText(center, 48.0f, text, 2.0f, 1.0f) == (SquareQuad{-60.0f, 171.0f, 160.0f, 60.0f}));
}

namespace
{
    // Statuses by Phoenix's ids (data/phoenix_statuses.tsv): Paralysis and Slow are debuffs, Protect a buff. Messages
    // by the server's msg.lua: 230 gains, 236 is, 237 receives.
    constexpr uint32_t kParalysis = 4, kSlow = 13, kProtect = 40, kNoStatus = 9999;
    constexpr uint32_t kYourId = 65001, kPartyMemberId = 65002, kStrangerId = 65003, kMobId = 17000000;

    // HeadsUp's answer and the kind it leaves to the game's decision for message with value from actor to target, each
    // an index then an id, after the game answered answer with kind.
    std::pair<uint8_t, uint8_t> Decision(const PopupTies& ties, std::array<uint32_t, 2> actor, std::array<uint32_t, 2> target,
        uint32_t message, uint32_t value, uint8_t answer = kPopupNo, uint8_t kind = 0)
    {
        const uint8_t said = ties.Decide(actor.data(), target.data(), message, value, answer, kind);
        return {said, kind};
    }

    PopupTies StatusTies()
    {
        PopupTies ties;
        ties.SetYou(kYou, kYourPet);
        const uint32_t party[] = {kYourId, kPartyMemberId};
        ties.SetParty(party);
        ties.SetStatuses(true);
        return ties;
    }
}

TEST(a_status_message_pops_a_debuff_as_damage_and_a_buff_as_recovery)
{
    CHECK_EQ(StatusPopupKind(236, kParalysis), kDamageKind);
    CHECK_EQ(StatusPopupKind(237, kSlow), kDamageKind);
    CHECK_EQ(StatusPopupKind(230, kProtect), kRecoveryKind);
    CHECK_EQ(StatusPopupKind(236, kNoStatus), 0);
    CHECK_EQ(StatusPopupKind(1, kParalysis), 0);
}

TEST(a_status_the_game_would_not_pop_pops_when_you_or_your_party_are_in_it)
{
    const PopupTies ties = StatusTies();
    const std::pair<uint8_t, uint8_t> pop{0, kDamageKind};
    CHECK(Decision(ties, {kPartyMember, kPartyMemberId}, {kMob, kMobId}, 236, kParalysis) == pop);
    CHECK(Decision(ties, {kMob, kMobId}, {kYou, kYourId}, 236, kParalysis) == pop);
    CHECK(Decision(ties, {kYourPet, 17000001}, {kMob, kMobId}, 236, kParalysis) == pop);
    CHECK(Decision(ties, {kYou, kYourId}, {kYou, kYourId}, 230, kProtect) == (std::pair<uint8_t, uint8_t>{0, kRecoveryKind}));
    const std::pair<uint8_t, uint8_t> no{kPopupNo, 0};
    CHECK(Decision(ties, {0x500, kStrangerId}, {kMob, kMobId}, 236, kParalysis) == no);
    CHECK(Decision(ties, {kPartyMember, kPartyMemberId}, {kMob, kMobId}, 236, kNoStatus) == no);
}

TEST(the_games_own_answer_stands_for_anything_but_a_status)
{
    const PopupTies ties = StatusTies();
    CHECK(Decision(ties, {kYou, kYourId}, {kMob, kMobId}, 1, 128, 0, kDamageKind) == (std::pair<uint8_t, uint8_t>{0, kDamageKind}));
    // Damage Display set to the log only: the game says no with the kind it would have popped.
    CHECK(Decision(ties, {kYou, kYourId}, {kMob, kMobId}, 1, 128, kPopupNo, kDamageKind) ==
          (std::pair<uint8_t, uint8_t>{kPopupNo, kDamageKind}));
    PopupTies off = StatusTies();
    off.SetStatuses(false);
    CHECK(Decision(off, {kYou, kYourId}, {kMob, kMobId}, 236, kParalysis) == (std::pair<uint8_t, uint8_t>{kPopupNo, 0}));
}

TEST(a_status_popup_says_the_statuss_name_and_is_a_buff_or_a_debuff)
{
    CHECK_EQ(CombatPopupWords("4", PopupEvent{236, kMob, kYou}), std::string("Paralysis"));
    CHECK_EQ(CombatPopupWords("40", PopupEvent{230, kYou, kYou}), std::string("Protect"));
    CHECK_EQ(CombatPopupWords("9999", PopupEvent{236, kMob, kYou}), std::string("9999"));
    CHECK_EQ(CombatPopupWords("40", PopupEvent{1, kYou, kMob}), std::string("40"));
    CHECK(TypeOf(PopupEvent{236, kYou, kMob, kDamageKind}) == PopupType::Debuff);
    CHECK(TypeOf(PopupEvent{230, kMob, kMob, kRecoveryKind}) == PopupType::Buff);
}

namespace
{
    // A target record as the game parsed it after an addon (SimpleLog) blanked its message, which the server sent as 230,
    // "gains the effect of", or as 327, "starts casting".
    constexpr uint32_t kGainsEffect = 230, kStartsCasting = 327;
}

TEST(a_status_message_an_addon_blanked_is_back_in_its_record_only_while_the_game_starts_its_popup)
{
    EarlyPopups early;
    early.SetRestore(true);
    uint16_t mark    = 0xFFFF;
    uint32_t message = 0;
    early.Parsed(&mark, &message, kGainsEffect);
    CHECK_EQ(message, 0u);
    CHECK(early.Begin(&mark, &message));
    CHECK_EQ(message, kGainsEffect);
    CHECK(early.Answer(false) == kPopupNo);
    CHECK(!early.Answer(true));
    early.End();
    CHECK_EQ(message, 0u);
    CHECK(!early.Answer(false));
}

TEST(with_show_right_away_off_the_games_own_start_gets_the_blanked_status_message_and_no_chat_line)
{
    EarlyPopups early;
    early.SetOn(false);
    early.SetRestore(true);
    uint16_t mark    = 0;
    uint32_t message = 0;
    early.Parsed(&mark, &message, kGainsEffect);
    CHECK(!early.Begin(&mark, &message));
    early.Show(&mark, &message);
    CHECK_EQ(message, kGainsEffect);
    CHECK(early.Answer(false) == kPopupNo);
    CHECK(!early.Answer(true));
    early.Shown();
    CHECK_EQ(message, 0u);
    CHECK(!early.Answer(false));
}

TEST(only_a_blanked_status_message_comes_back_and_only_while_statuses_pop)
{
    const auto restored = [](bool restore, uint32_t inRecord, uint32_t sent) {
        EarlyPopups early;
        early.SetOn(false);
        early.SetRestore(restore);
        uint16_t mark    = 0xFFFF;
        uint32_t message = inRecord;
        early.Parsed(&mark, &message, sent);
        early.Show(&mark, &message);
        const uint32_t during = message;
        early.Shown();
        CHECK_EQ(message, inRecord);
        return during;
    };
    CHECK_EQ(restored(true, 0, kGainsEffect), kGainsEffect);
    CHECK_EQ(restored(true, kGainsEffect, kGainsEffect), kGainsEffect); // no addon: the game's own message stands
    CHECK_EQ(restored(true, 0, kStartsCasting), 0u);
    CHECK_EQ(restored(true, 0, 0), 0u);
    CHECK_EQ(restored(false, 0, kGainsEffect), 0u);
}

TEST(a_restored_status_that_popped_early_is_skipped_at_the_hit_without_coming_back)
{
    EarlyPopups early;
    early.SetRestore(true);
    uint16_t mark    = 0;
    uint32_t message = 0;
    early.Parsed(&mark, &message, kGainsEffect);
    early.Begin(&mark, &message);
    early.Started();
    early.End();
    early.Show(&mark, &message);
    CHECK(early.Answer(true) == kPopupNo);
    CHECK_EQ(message, 0u);
    early.Shown();
}

TEST(a_sent_action_has_a_message_for_each_result_of_a_lone_target)
{
    ActionPacket p;
    p.Head(65001, 1).Target(65001, 3).Result(40, 230, true).Result(12, 1).Result(0, 15);
    const std::optional<SentAction> sent = ParseSentAction(p.bytes.data(), p.Size());
    CHECK(sent && sent->actor == 65001 && sent->records == 3);
    CHECK(sent->messages[0] == 230 && sent->messages[1] == 1 && sent->messages[2] == 15);
    // The additional effect's 5 (163) and the hit's 12 (1); not the status, the spikes or the miss.
    CHECK_EQ(sent->damage, 17u);
}

TEST(a_sent_action_on_several_targets_has_each_ones_first_message)
{
    ActionPacket p;
    p.Head(65001, 2).Target(17000000, 2).Result(4, 236, true).Result(1, 1).Target(17000001, 1).Result(13, 237);
    const std::optional<SentAction> sent = ParseSentAction(p.bytes.data(), p.Size());
    CHECK(sent && sent->records == 2 && sent->messages[0] == 236 && sent->messages[1] == 237);
    // The first target's second result counts too, though no record keeps its message.
    CHECK_EQ(sent->damage, 6u);
}

TEST(a_sent_actions_damage_has_a_skillchains_but_not_what_it_heals)
{
    ActionPacket fusion; // 287 + 6
    fusion.Head(65001, 1).Target(17000000, 1).Added(350, 185, 120, 293);
    std::optional<SentAction> sent = ParseSentAction(fusion.bytes.data(), fusion.Size());
    CHECK(sent && sent->damage == 470);
    ActionPacket healing; // 384 + 6
    healing.Head(65001, 1).Target(17000000, 1).Added(350, 185, 120, 390);
    sent = ParseSentAction(healing.bytes.data(), healing.Size());
    CHECK(sent && sent->damage == 350);
}

TEST(a_sent_actions_damage_leaves_out_counters_and_drains_of_mp)
{
    ActionPacket p;
    p.Head(65001, 2).Target(17000000, 1).Result(30, 33).Target(17000001, 1).Result(25, 225);
    const std::optional<SentAction> sent = ParseSentAction(p.bytes.data(), p.Size());
    CHECK(sent && sent->damage == 0);
}

TEST(spikes_counters_and_retaliation_are_damage_the_target_dealt_back_to_the_actor)
{
    constexpr uint32_t kMob = 17000000, kBo = 65002;
    for (const uint32_t message : {44u, 132u, 33u, 536u}) // spikes, draining spikes, a counter, retaliation
    {
        ActionPacket p;
        p.Head(kMob, 1, 1).Target(kBo, 2).Spiked(30, 1, 12, message).Spiked(20, 1, 0, 0);
        const std::optional<SentAction> sent = ParseSentAction(p.bytes.data(), p.Size());
        CHECK(sent && sent->actor == kMob && sent->damage == 50);
        CHECK(sent->returnedBy == kBo && sent->returned == 12);
    }
    // Spikes that heal the attacker, or a status from them, are no damage.
    for (const uint32_t message : {383u, 374u})
    {
        ActionPacket p;
        p.Head(kMob, 1, 1).Target(kBo, 1).Spiked(30, 1, 12, message);
        const std::optional<SentAction> sent = ParseSentAction(p.bytes.data(), p.Size());
        CHECK(sent && sent->damage == 30 && sent->returned == 0);
    }
}

// Action packets the local test server sent the Headsup character (65001) fighting a Land Crab (17186819), as
// Linkpearl recorded them from Ashita's header on. The chat log read "2 hit", "Stone", "48 Stone" and the crab's
// "5 critical hit".
TEST(a_sent_actions_damage_is_what_the_chat_log_said_of_real_packets)
{
    struct Real
    {
        std::vector<uint8_t> bytes;
        uint32_t actor, damage;
    };
    const Real packets[] = {
        {{0x28, 0x12, 0xCE, 0x00, 0x23, 0xE9, 0xFD, 0x00, 0x00, 0x01, 0x44, 0x18, 0xDD, 0x1A, 0x0C, 0x00,
          0x00, 0x00, 0xC0, 0x00, 0x90, 0x41, 0x40, 0x20, 0x00, 0x00, 0x41, 0x00, 0x40, 0x00, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x00},
            65001, 2},
        {{0x28, 0x12, 0xF3, 0x00, 0x23, 0xE9, 0xFD, 0x00, 0x00, 0x01, 0xE0, 0x58, 0x98, 0xD8, 0x1A, 0x00,
          0x00, 0x00, 0xC0, 0x00, 0x90, 0x41, 0x40, 0x00, 0x00, 0x00, 0xE0, 0x13, 0xC0, 0x51, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x00},
            65001, 0}, // the cast's start
        {{0x28, 0x12, 0xF7, 0x00, 0x23, 0xE9, 0xFD, 0x00, 0x00, 0x01, 0xD0, 0x27, 0x00, 0x00, 0x80, 0x01,
          0x00, 0x00, 0xC0, 0x00, 0x90, 0x41, 0x40, 0x80, 0x4F, 0x00, 0x00, 0x06, 0x80, 0x00, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x00},
            65001, 48},
        {{0x28, 0x12, 0xFD, 0x00, 0x23, 0x03, 0x40, 0x06, 0x01, 0x01, 0x44, 0x18, 0xDD, 0x1A, 0x0C, 0x00,
          0x00, 0x00, 0x40, 0x7A, 0x3F, 0x00, 0x40, 0x20, 0x00, 0x10, 0xA1, 0x00, 0xC0, 0x10, 0x00, 0x00,
          0x00, 0x00, 0x00, 0x00},
            17186819, 5},
    };
    for (const Real& real : packets)
    {
        const std::optional<SentAction> sent = ParseSentAction(real.bytes.data(), static_cast<uint32_t>(real.bytes.size()));
        CHECK(sent && sent->actor == real.actor && sent->damage == real.damage);
    }
}

TEST(a_sent_action_cut_short_is_none)
{
    ActionPacket p;
    p.Head(65001, 1).Target(65001, 2).Result(40, 230);
    CHECK(!ParseSentAction(p.bytes.data(), p.Size()));
    CHECK(!ParseSentAction(p.bytes.data(), 6));
}

TEST(the_sent_actions_go_to_their_parses_oldest_first_by_actor_and_records)
{
    SentActions sent;
    sent.Put(SentAction{65001, 1, {230}});
    sent.Put(SentAction{65002, 1, {236}});
    sent.Put(SentAction{65001, 1, {237}});
    CHECK(!sent.Take(65001, 2));
    std::optional<SentAction> first = sent.Take(65001, 1);
    CHECK(first && first->messages[0] == 230);
    std::optional<SentAction> second = sent.Take(65001, 1);
    CHECK(second && second->messages[0] == 237);
    CHECK(!sent.Take(65001, 1));
    sent.Clear();
    CHECK(!sent.Take(65002, 1));
}

namespace
{
    CombatPopup Drawn(std::string_view text, uintptr_t particle, float x, uint32_t color = 0x20404040)
    {
        CombatPopup popup = Popup(text, x, 200, x + 54, 281, color, 0.5f);
        popup.particle    = particle;
        return popup;
    }
    // The alpha HeadsUp draws a kept popup at, out of 255.
    uint32_t ShownAlpha(const CombatPopup& popup) { return ShownCombatPopups({popup}, 1.0f, kGamePicks, kOnTarget)[0].alpha; }
}

TEST(a_popup_stays_whole_for_its_duration_then_fades_to_clear_over_the_fade_after_the_game_ends_it)
{
    HeldPopups held;
    constexpr double kDuration = 1.0, kFade = 0.5;
    // The game's own alpha, faint here, is not HeadsUp's.
    const std::vector<CombatPopup>* shown = &held.Update({Drawn("128", 1, 100)}, 10.0, kDuration, kFade, true);
    CHECK(shown->size() == 1 && ShownAlpha((*shown)[0]) == 0xFFu);
    shown = &held.Update({}, 10.9, kDuration, kFade, true); // the game is done with it
    CHECK(shown->size() == 1 && ShownAlpha((*shown)[0]) == 0xFFu && (*shown)[0].text == std::string_view("128"));
    shown = &held.Update({}, 11.25, kDuration, kFade, true);
    CHECK(shown->size() == 1 && ShownAlpha((*shown)[0]) == 128u); // half way to clear
    CHECK(held.Update({}, 11.5, kDuration, kFade, true).empty());
}

TEST(with_no_fade_a_popup_is_whole_until_its_duration_ends_and_then_gone)
{
    HeldPopups held;
    constexpr double kDuration = 0.5, kFade = 0.0;
    CHECK(ShownAlpha(held.Update({Drawn("128", 1, 100)}, 10.0, kDuration, kFade, true)[0]) == 0xFFu);
    const std::vector<CombatPopup>& half = held.Update({}, 10.25, kDuration, kFade, true);
    CHECK(half.size() == 1 && ShownAlpha(half[0]) == 0xFFu);
    CHECK(held.Update({}, 10.5, kDuration, kFade, true).empty());
}

TEST(the_pages_samples_go_at_once_when_it_closes_and_other_popups_stay)
{
    HeldPopups held;
    CombatPopup sample = Drawn("128", 1, 100), plain = Drawn("64", 2, 300);
    sample.event       = SampleEvent(PopupSample{1, 128, 1, true}, 0x400, 0x0B2);
    plain.event        = PopupEvent{1, 0x0B2, 0x400, 1};
    CHECK_EQ(held.Update({sample, plain}, 10.0, 1.0, 0.5, true).size(), size_t{2});
    // The game still draws both: the sample is dropped from what it draws too.
    const std::vector<CombatPopup>& shut = held.Update({sample, plain}, 10.1, 1.0, 0.5, false);
    CHECK(shut.size() == 1 && shut[0].text == std::string_view("64"));
    CHECK_EQ(held.Update({}, 10.2, 1.0, 0.5, false).size(), size_t{1});
}

TEST(a_popup_the_game_keeps_drawing_follows_its_box_and_keeps_its_first_frames_time)
{
    HeldPopups held;
    held.Update({Drawn("128", 1, 100)}, 10.0, 1.0, 0.5, true);
    const std::vector<CombatPopup>& moved = held.Update({Drawn("128", 1, 120)}, 10.1, 1.0, 0.5, true);
    CHECK(moved.size() == 1 && Near(moved[0].box.minX, 120.0f));
    const std::vector<CombatPopup>& fading = held.Update({}, 11.25, 1.0, 0.5, true);
    CHECK(fading.size() == 1 && ShownAlpha(fading[0]) == 128u && Near(fading[0].box.minX, 120.0f));
}

TEST(a_particle_drawn_again_after_a_gap_or_with_other_text_is_a_new_popup)
{
    HeldPopups held;
    held.Update({Drawn("12", 1, 100)}, 10.0, 1.0, 0.5, true);
    held.Update({}, 10.1, 1.0, 0.5, true);
    CHECK_EQ(held.Update({Drawn("12", 1, 300)}, 10.2, 1.0, 0.5, true).size(), size_t{2});
    CHECK_EQ(held.Update({Drawn("40", 1, 500)}, 10.3, 1.0, 0.5, true).size(), size_t{3});
    // Each keeps its own clock: the first goes first.
    CHECK_EQ(held.Update({}, 11.6, 1.0, 0.5, true).size(), size_t{2});
}

// The game's number close up (about 4 yalms) is 81 rows of a 2160-row scene image, 54 of the 1440-row screen it is
// copied to: there the text is Text Size tall, and it shrinks with the game's box as the target gets farther.
TEST(a_popup_is_text_size_tall_where_the_games_is_close_up_and_shrinks_with_it)
{
    constexpr float kScreenRows = 1440.0f, kToY = 2160.0f / 1440.0f;
    const float scale = CombatPopupScale(43, kScreenRows);
    const auto tall   = [&](float boxRows) {
        return ShownCombatPopups({Popup("7", 0, 0, 54, boxRows, 0x40404040, 0.5f)}, scale, kGamePicks, kOnTarget)[0].lineHeight / kToY;
    };
    CHECK(Near(tall(81.0f), 43.0f));
    CHECK(Near(tall(40.5f), 21.5f));
    // On a smaller screen the game's number is smaller too, and so the same Text Size takes the same share of it.
    CHECK(Near(CombatPopupScale(43, 720.0f), 2.0f * scale));
}

namespace
{
    // kMobBody with the game's name centered on x 127, where the game puts the popup Placed draws.
    constexpr PopupBody kYourBody{140.0f, 540.0f, 127.0f};
    constexpr float kLine = 81.0f;

    // Whether there are three columns, each with these left and right edges and top and bottom rows.
    bool Spans(const std::vector<SquareQuad>& columns, const std::array<std::array<float, 4>, kPopupSideCount>& want)
    {
        if (columns.size() != want.size()) return false;
        for (size_t i = 0; i < want.size(); ++i)
        {
            const SquareQuad& q = columns[i];
            if (!Near(q.x, want[i][0]) || !Near(q.x + q.width, want[i][1]) || !Near(q.y, want[i][2]) ||
                !Near(q.y + q.height, want[i][3]))
                return false;
        }
        return true;
    }

    std::vector<SquareQuad> YourColumns(float spread = 0.0f, float nudge = 0.0f, float height = kHeadHeight, float gap = 0.0f)
    {
        return PopupColumns(kYourBody, kLine, Placing(Each(PopupSide::Middle), kYourBody, spread, nudge, height), gap);
    }
}

// While the Combat Text page is open, the three columns show where each kind of popup goes. The middle reaches a
// quarter of the 400-row body to each side of the name's middle, and Left and Right are as wide again beside it; each
// runs from half a line above the start row (180) down to the feet.
TEST(the_three_columns_tile_from_half_a_line_over_the_start_row_down_to_the_feet)
{
    CHECK(Spans(YourColumns(), {{{-173.0f, 27.0f, 139.5f, 540.0f}, {27.0f, 227.0f, 139.5f, 540.0f}, {227.0f, 427.0f, 139.5f, 540.0f}}}));
}

TEST(the_spread_widens_the_middle_column_and_the_nudge_moves_all_three)
{
    CHECK(Spans(YourColumns(20.0f), {{{-233.0f, 7.0f, 139.5f, 540.0f}, {7.0f, 247.0f, 139.5f, 540.0f}, {247.0f, 487.0f, 139.5f, 540.0f}}}));
    CHECK(Spans(YourColumns(0.0f, -20.0f),
        {{{-173.0f, 27.0f, 119.5f, 520.0f}, {27.0f, 227.0f, 119.5f, 520.0f}, {227.0f, 427.0f, 119.5f, 520.0f}}}));
}

TEST(columns_starting_at_the_feet_are_one_line_tall)
{
    CHECK(Spans(YourColumns(0.0f, 0.0f, 0.0f),
        {{{-173.0f, 27.0f, 499.5f, 580.5f}, {27.0f, 227.0f, 499.5f, 580.5f}, {227.0f, 427.0f, 499.5f, 580.5f}}}));
}

TEST(the_gap_between_columns_is_split_between_their_sides)
{
    CHECK(Spans(YourColumns(0.0f, 0.0f, kHeadHeight, 4.0f),
        {{{-171.0f, 25.0f, 139.5f, 540.0f}, {29.0f, 225.0f, 139.5f, 540.0f}, {229.0f, 425.0f, 139.5f, 540.0f}}}));
}

TEST(a_body_whose_feet_are_not_known_has_no_columns)
{
    const PopupBody body{140.0f, std::nullopt, 127.0f};
    CHECK(PopupColumns(body, kLine, Placing(Each(PopupSide::Middle), body), 0.0f).empty());
}

TEST(popups_beside_your_body_start_and_end_where_the_columns_do)
{
    const std::vector<SquareQuad> columns = YourColumns();
    CHECK_EQ(columns.size(), size_t{kPopupSideCount});
    if (columns.size() != kPopupSideCount) return;
    CHECK(Near(Placed(PopupSide::Right, kYourBody).center.x, columns[2].x));
    CHECK(Near(Placed(PopupSide::Left, kYourBody).center.x, columns[0].x + columns[0].width));
}

namespace
{
    ShownCombatPopup OnYour(PopupSide side, uint32_t target = kYou)
    {
        ShownCombatPopup popup;
        popup.side   = side;
        popup.target = target;
        return popup;
    }
}

// The columns are as YourColumns draws them: Left from -173 to 27, Middle to 227, Right to 427, rows 139.5 to 540.
TEST(a_word_too_long_for_its_column_widens_it_and_the_column_stays_that_wide)
{
    ColumnGrowths grown{};
    const std::vector<ShownCombatPopup> popups = {OnYour(PopupSide::Left), OnYour(PopupSide::Middle), OnYour(PopupSide::Right, kMob)};
    const std::vector<SquareQuad> quads = {{-200.0f, 150.0f, 200.0f, 40.0f}, {0.0f, 520.0f, 254.0f, 40.0f}, {500.0f, 150.0f, 300.0f, 40.0f}};
    const std::vector<SquareQuad> wide = FitColumns(YourColumns(), popups, quads, kYou, grown);
    CHECK(Spans(wide, {{{-200.0f, 27.0f, 139.5f, 540.0f}, {0.0f, 254.0f, 139.5f, 560.0f}, {227.0f, 427.0f, 139.5f, 540.0f}}}));
    CHECK(FitColumns(YourColumns(), {}, {}, kYou, grown) == wide);
    ColumnGrowths fresh{};
    CHECK(FitColumns(YourColumns(), {}, {}, kYou, fresh) == YourColumns());
}
