#include "action_packet.h"
#include "exp_bonuses.h"
#include "test.h"

#include <cstdint>
#include <optional>
#include <vector>

using namespace headsup;
using test::ActionPacket;

// Phoenix's rules these follow:
//   An item's use (CCharEntity::OnItemFinish): category 5, the item's id as the action's.
//   Corsair's Roll (corsair.lua): ability 114, a result for each member it reaches, its value the roll's total.
//   Its powers by total 1 to 11: 10 11 11 12 20 13 15 16 8 17 24; a bust 6; each Phantom Roll+ adds 2; a Corsair under
//   your level gives ceil(power x their level / yours).
//   A kill pays floor(b) + min(floor(b x Dedication / 100), its cap left) + floor(b x the percents / 100), b being the
//   EXP before bonuses (xi.experiencePoints.calculate).

namespace
{
    constexpr uint32_t kYou = 65001, kCorsair = 65002, kOther = 65003; // server ids
    constexpr uint16_t kEmperorBand = 15763, kCapacityRing = 28546;     // Phoenix's sql/item_basic.sql
    constexpr uint32_t kItemCategory = 5, kAbilityCategory = 6, kRoll = 114, kNinjaRoll = 98;
    constexpr uint32_t kRollMain = 420, kRollSub = 421, kRollFail = 422, kDoubleUp = 424, kBust = 426;
    constexpr int kSeventyFive = 75;

    std::optional<BonusAction> Parse(const ActionPacket& p, uint32_t you = kYou)
    {
        return ParseBonusAction(p.bytes.data(), p.Size(), you);
    }

    std::vector<ActiveStatus> On(std::initializer_list<uint16_t> ids)
    {
        std::vector<ActiveStatus> statuses;
        for (const uint16_t id : ids)
            statuses.push_back(ActiveStatus{id, id == kDedicationEffect ? std::optional(9000.0) : std::nullopt});
        return statuses;
    }

    // You 28 with two others, Signet on, a level 34 mob: 106.2069 EXP before bonuses (test_exp.cpp).
    constexpr double kThreeWithSignet = 106.2069;

    void Gain(ExpBonuses& b, std::initializer_list<double> before, uint32_t reported, bool sure = true)
    {
        const std::vector<double> ends(before);
        b.Gained(ends, 0, reported, sure);
    }
}

TEST(using_a_ring_is_an_item_action_of_yours)
{
    const auto used = Parse(ActionPacket().Head(kYou, 1, kItemCategory, kEmperorBand).Target(kYou, 1).Result(0, 0));
    CHECK(used && used->kind == BonusAction::Kind::ItemUsed && used->item == kEmperorBand);
    CHECK(!Parse(ActionPacket().Head(kOther, 1, kItemCategory, kEmperorBand).Target(kOther, 1).Result(0, 0)));
}

TEST(a_corsairs_roll_reaching_you_gives_its_total)
{
    const auto other = Parse(ActionPacket().Head(kCorsair, 2, kAbilityCategory, kRoll).Target(kYou, 1).Result(5, kRollSub)
                                 .Target(kOther, 1).Result(5, kRollSub));
    CHECK(other && other->kind == BonusAction::Kind::Rolled && other->total == 5 && other->actor == kCorsair);
    const auto doubled = Parse(ActionPacket().Head(kYou, 1, kAbilityCategory, kRoll).Target(kYou, 1).Result(7, kDoubleUp));
    CHECK(doubled && doubled->kind == BonusAction::Kind::Rolled && doubled->total == 7);
    const auto own = Parse(ActionPacket().Head(kYou, 1, kAbilityCategory, kRoll).Target(kYou, 1).Result(4, kRollMain));
    CHECK(own && own->kind == BonusAction::Kind::Rolled && own->actor == kYou);
}

TEST(a_bust_a_lost_roll_and_other_rolls_or_no_effect)
{
    const auto bust = Parse(ActionPacket().Head(kYou, 1, kAbilityCategory, kRoll).Target(kYou, 1).Result(12, kBust));
    CHECK(bust && bust->kind == BonusAction::Kind::Bust);
    CHECK(!Parse(ActionPacket().Head(kCorsair, 1, kAbilityCategory, kNinjaRoll).Target(kYou, 1).Result(5, kRollSub)));
    CHECK(!Parse(ActionPacket().Head(kCorsair, 1, kAbilityCategory, kRoll).Target(kYou, 1).Result(5, kRollFail)));
    // A roll on others alone is not yours.
    CHECK(!Parse(ActionPacket().Head(kCorsair, 1, kAbilityCategory, kRoll).Target(kOther, 1).Result(5, kRollSub)));
}

TEST(a_rolls_power_follows_its_total_gear_and_the_corsairs_level)
{
    CHECK_EQ(RollPower(5, 0, 75, 75), 20);
    CHECK_EQ(RollPower(11, 0, 75, 75), 24);
    CHECK_EQ(RollPower(9, 0, 75, 75), 8);
    CHECK_EQ(RollPower(5, 0, 37, 75), 10); // 20 x 37 / 75 = 9.87, rounded up
    CHECK_EQ(RollPower(5, 7, 75, 75), 34); // 20 + 2 x 7
    CHECK_EQ(RollPower(12, 0, 75, 75), 6);
    CHECK_EQ(RollPower(5, 0, 75, 60), 20); // no cut from a Corsair above you
    const uint16_t worn[] = {0, 26038, 28547};
    CHECK_EQ(PhantomRollOf(worn), 7); // the largest, as getMaxGearMod takes it
}

TEST(the_dedication_rings_are_phoenixs)
{
    const DedicationItem* emperor = DedicationItemOf(kEmperorBand);
    CHECK(emperor && emperor->power == 50 && emperor->cap == 2000u && emperor->seconds == 12600u);
    CHECK(DedicationItemOf(kCapacityRing) == nullptr); // Commitment, not Dedication
}

TEST(dedication_adds_its_share_up_to_what_is_left)
{
    // Alone at 30 on a level 32 mob: 140 before bonuses; 50% is 70.
    ExpInputs in;
    in.level = in.ownLevel = in.highestLevel = 30;
    in.mobLevel                = 32;
    in.bonus.dedicationPower   = 50;
    in.bonus.dedicationLeft    = 2000;
    CHECK_EQ(ExpFor(in).exp, 210u);
    in.bonus.dedicationLeft = 30;
    CHECK_EQ(ExpFor(in).exp, 170u);
    in.bonus.dedicationLeft.reset(); // its cap unknown: taken as uncapped
    CHECK_EQ(ExpFor(in).exp, 210u);
}

TEST(a_ring_used_is_exact_and_each_kill_takes_from_its_cap)
{
    ExpBonuses b;
    b.ItemUsed(kEmperorBand);
    b.Seen(On({kDedicationEffect}), 0);
    Gain(b, {140.0}, 210); // 140 + 70
    ExpBonus now = b.Now(0);
    CHECK(now.dedicationPower == 50 && now.dedicationLeft == std::optional<uint32_t>(1930) && !now.unsized);
    b.Restore(DedicationSave{kEmperorBand, 30, 9000});
    Gain(b, {140.0}, 170); // 140 + the last 30
    CHECK(!b.Dedication() && b.Now(0).dedicationPower == 0);
}

TEST(your_own_roll_and_bust_are_exact)
{
    ExpBonuses b;
    b.Rolled(5, true, 0, kSeventyFive, kSeventyFive);
    CHECK(b.Now(0).percent == 20 && !b.Now(0).unsized);
    b.Bust(0, kSeventyFive, kSeventyFive);
    CHECK_EQ(b.Now(0).percent, -6);
}

TEST(anothers_roll_is_learned_from_a_kill)
{
    // Total 5 with Phantom Roll+ 0, 3, 5 or 7: 20, 26, 30 or 34%. 106 + floor(106.2069 x 20 / 100) = 127; the
    // others give 133, 137 and 142.
    ExpBonuses b;
    b.Rolled(5, false, 0, kSeventyFive, kSeventyFive);
    b.Seen(On({kCorsairsRollEffect}), 0);
    CHECK(b.Now(0).unsized);
    Gain(b, {kThreeWithSignet}, 127);
    CHECK(b.Now(0).percent == 20 && !b.Now(0).unsized);
}

TEST(a_kill_that_cannot_be_trusted_teaches_nothing)
{
    ExpBonuses b;
    b.Rolled(5, false, 0, kSeventyFive, kSeventyFive);
    Gain(b, {kThreeWithSignet}, 127, false);
    CHECK(b.Now(0).unsized);
}

TEST(a_roll_nobody_explained_is_learned_when_one_power_fits)
{
    // 13% gives 106 + 13 = 119; 12% gives 118 and 14% 120. 13 is total 6's.
    ExpBonuses b;
    b.Seen(On({kCorsairsRollEffect}), 0);
    CHECK(b.Now(0).unsized);
    Gain(b, {kThreeWithSignet}, 119);
    CHECK(b.Now(0).percent == 13 && !b.Now(0).unsized);
}

TEST(a_kill_too_small_to_tell_keeps_what_fits_until_a_bigger_one)
{
    // 40 x 10, 11 or 12% all floor to 4: 44. Then 140 x 11% = 15.4 gives 155; 10% gives 154 and 12% 156.
    ExpBonuses b;
    b.Seen(On({kCorsairsRollEffect}), 0);
    Gain(b, {40.0}, 44);
    CHECK(b.Now(0).unsized);
    Gain(b, {140.0}, 155);
    CHECK(b.Now(0).percent == 11 && !b.Now(0).unsized);
}

TEST(the_level_sync_penalty_is_learned_from_a_kill)
{
    // 45 levels under: rate 0 takes nothing; 15, 20 and 25 all reach the 50% most. 100 - 50 = 50.
    ExpBonuses b;
    b.Seen(On({kLevelSyncEffect}), 45);
    CHECK(b.Now(0).unsized);
    Gain(b, {100.0}, 50);
    CHECK(b.Now(0).percent == -50 && !b.Now(0).unsized);
    // Ten or fewer under takes nothing.
    ExpBonuses near;
    near.Seen(On({kLevelSyncEffect}), 10);
    CHECK(!near.Now(0).unsized && near.Now(0).percent == 0);
}

TEST(a_mob_of_two_possible_levels_still_teaches_when_one_end_alone_fits)
{
    // At 50: 60, 63, 65 or 67; at 140: 168, 176, 182 or 187. Only 140 with 20% gives 168.
    ExpBonuses b;
    b.Rolled(5, false, 0, kSeventyFive, kSeventyFive);
    Gain(b, {50.0, 140.0}, 168);
    CHECK(b.Now(0).percent == 20 && !b.Now(0).unsized);
}

TEST(two_unknowns_at_once_teach_nothing)
{
    ExpBonuses b;
    b.Seen(On({kDedicationEffect, kCorsairsRollEffect}), 0);
    Gain(b, {140.0}, 238); // 140 + 70 at 50% and 28 at 20%, or other pairs
    CHECK(b.Now(0).unsized);
}

TEST(a_kill_that_fits_nothing_known_makes_the_figure_rough_again)
{
    ExpBonuses b;
    b.Rolled(5, true, 0, kSeventyFive, kSeventyFive);
    b.Seen(On({kCorsairsRollEffect}), 0);
    Gain(b, {140.0}, 150); // 20% would give 168
    CHECK(b.Now(0).unsized);
}

TEST(a_status_worn_off_drops_its_bonus)
{
    ExpBonuses b;
    b.Rolled(5, true, 0, kSeventyFive, kSeventyFive);
    b.ItemUsed(kEmperorBand);
    b.Seen(On({kCorsairsRollEffect, kDedicationEffect}), 0);
    b.Seen(On({kDedicationEffect}), 0);
    CHECK(b.Now(0).percent == 0 && b.Now(0).dedicationPower == 50);
    b.Seen(On({}), 0);
    CHECK(b.Now(0).dedicationPower == 0 && !b.Dedication());
}

TEST(an_unexplained_dedication_is_exact_once_a_kill_gives_its_power_and_ends_when_one_pays_less)
{
    // 140 + 70: only 50% fits. Its cap stays unknown; a kill paying less than the whole share used the rest up.
    ExpBonuses b;
    b.Seen(On({kDedicationEffect}), 0);
    CHECK(b.Now(0).unsized);
    Gain(b, {140.0}, 210);
    ExpBonus now = b.Now(0);
    CHECK(now.dedicationPower == 50 && !now.dedicationLeft && !now.unsized);
    Gain(b, {140.0}, 160);
    CHECK_EQ(b.Now(0).dedicationPower, 0);
}

TEST(the_dedication_file_keeps_a_line_a_character)
{
    const DedicationFile file{{kYou, DedicationSave{kEmperorBand, 1930, 9000}}, {kOther, DedicationSave{15761, 500, 5400}}};
    CHECK(DedicationFileFrom(DedicationFileText(file)) == file);
    const DedicationFile kept = DedicationFileFrom("abc def\n65001 15763 1930\n65003 15761 500 5400\n");
    CHECK((kept == DedicationFile{{kOther, DedicationSave{15761, 500, 5400}}}));
}

TEST(a_save_holds_only_while_the_status_has_not_run_on_without_it)
{
    const DedicationSave save{kEmperorBand, 1930, 9000};
    CHECK(SaveHolds(save, 9000.0));
    CHECK(SaveHolds(save, 8990.0));  // ten seconds played since the save
    CHECK(!SaveHolds(save, 8900.0)); // a hundred seconds played unseen
    CHECK(!SaveHolds(save, 9100.0)); // a ring used again
    CHECK(!SaveHolds(DedicationSave{kCapacityRing, 1930, 9000}, 9000.0));
}
