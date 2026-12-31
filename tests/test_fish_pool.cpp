#include "fish_pool.h"
#include "test.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

using namespace headsup;

namespace
{
    // Every value below was worked by hand from Phoenix's SQL and fishingutils.cpp's CalculateHookChance.
    constexpr uint16_t kWestRonfaure = 100, kBibikiBay = 4, kCarpentersLanding = 2, kPhanauetChannel = 1, kEasternAltepa = 114;
    constexpr uint16_t kLittleWorm = 17396, kRobberRig = 17002, kWillowRod = 17391, kLufaiseFly = 17005;
    constexpr uint16_t kPortWindurst = 240, kKazham = 250;
    constexpr uint16_t kTricorn = 4319, kSandfish = 4291, kRippedCap = 591;
    constexpr uint16_t kTricornKey = 1976;
    constexpr uint8_t kFullMoon = 4; // FishingMoon's

    bool AnyKey(uint16_t) { return true; }
    bool NoKey(uint16_t) { return false; }

    std::optional<uint16_t> WeightOf(const std::vector<PoolEntry>& pool, uint16_t item)
    {
        const auto at = std::ranges::find(pool, item, &PoolEntry::item);
        return at == pool.end() ? std::nullopt : std::optional<uint16_t>(at->weight);
    }
}

TEST(a_spots_pool_is_its_fish_by_hook_chance_and_its_items_by_rarity)
{
    // Moat Carp 50 + 65 = 115. Giant Catfish 115 - floor(11 * 0.25) - 5 (a small rod) = 108, at rarity 900: 97.
    // Crayfish 115. Red Terrapin takes no Little Worm. Items: floor(100 * rarity / 1000).
    const std::vector<PoolEntry> pool = CatchPool(Angler{kWestRonfaure, 0, 0, 0, kWillowRod, kLittleWorm, 20}, AnyKey);
    CHECK(pool == (std::vector<PoolEntry>{{90, 90}, {688, 50}, {4401, 115}, {4469, 97}, {4472, 115}, {14117, 50}}));
}

TEST(skill_far_above_a_fish_lowers_its_chance)
{
    // 115 - floor((100 - 10 - 11) * 0.15) = 104
    CHECK(WeightOf(CatchPool(Angler{kWestRonfaure, 0, 0, 0, kWillowRod, kLittleWorm, 100}, AnyKey), 4401) == 104);
}

TEST(a_fish_over_a_hundred_levels_above_you_is_left_out)
{
    // Tricorn asks skill 128.
    CHECK(!WeightOf(CatchPool(Angler{kPhanauetChannel, 0, 0, 0, kWillowRod, kLufaiseFly, 0}, AnyKey), kTricorn));
    CHECK(WeightOf(CatchPool(Angler{kPhanauetChannel, 0, 0, 0, kWillowRod, kLufaiseFly, 28}, AnyKey), kTricorn));
}

TEST(a_fish_behind_a_key_item_needs_it)
{
    const Angler angler{kPhanauetChannel, 0, 0, 0, kWillowRod, kLufaiseFly, 128};
    CHECK(!WeightOf(CatchPool(angler, NoKey), kTricorn));
    CHECK(WeightOf(CatchPool(angler, [](uint16_t key) { return key == kTricornKey; }), kTricorn));
}

TEST(quest_items_stay_out_of_the_pool)
{
    // Port Windurst's and Kazham's whole-zone pools list the Ripped Cap, a quest's catch.
    for (const uint16_t zone : {kPortWindurst, kKazham})
    {
        CHECK(!WeightOf(CatchPool(Angler{zone, 0, 0, 0, kWillowRod, kLittleWorm, 50}, AnyKey), kRippedCap));
        CHECK(!WeightOf(CatchPool(Angler{zone, 0, 0, 0, kWillowRod, 0, 50}, AnyKey), kRippedCap));
        CHECK(!CatchPool(Angler{zone, 0, 0, 0, kWillowRod, 0, 50}, AnyKey).empty());
    }
}

TEST(a_lure_and_a_shellfish_bait_change_the_chance)
{
    // A lure at power 1 gives 30, not 35: Moat Carp 50 + 30 - floor(11 * 0.25) = 78. Sandfish is shellfish and the
    // Robber Rig pulls them: 50 + 30 - floor(50 * 0.25) + 50 = 118.
    const std::vector<PoolEntry> pool = CatchPool(Angler{kEasternAltepa, 0, 0, 0, kWillowRod, kRobberRig, 0}, AnyKey);
    CHECK(WeightOf(pool, 4401) == 78);
    CHECK(WeightOf(pool, kSandfish) == 118);
}

TEST(the_area_you_stand_in_picks_the_pool)
{
    // Bibiki Bay's area 1 is a polygon, x -450 to -260, z -980 to -860, 20 high around y 0.
    CHECK(FishingArea(kBibikiBay, -350, 0, -900) == std::optional<uint8_t>{1});
    CHECK(FishingArea(kBibikiBay, -350, 11, -900) != std::optional<uint8_t>{1});
    // Area 4 is a cylinder of radius 150 around (-110, -640), checked before the whole-zone area 6.
    CHECK(FishingArea(kBibikiBay, -110, 0, -500) == std::optional<uint8_t>{4});
    CHECK(FishingArea(kBibikiBay, -10, 0, -540) == std::optional<uint8_t>{4}); // 141 yalms out on the diagonal
    CHECK(FishingArea(kBibikiBay, -110, 0, -480) == std::optional<uint8_t>{6});
    // Carpenters' Landing has no whole-zone area.
    CHECK(!FishingArea(kCarpentersLanding, 9000, 0, 9000).has_value());
    CHECK(FishingArea(kWestRonfaure, 9000, 50, 9000) == std::optional<uint8_t>{1});
}

TEST(with_no_bait_the_strip_gets_the_zones_catches_and_outside_every_area_all_of_its_areas)
{
    CHECK(CatchPool(Angler{kWestRonfaure, 0, 0, 0, kWillowRod, 0, 20}, AnyKey) ==
          (std::vector<PoolEntry>{{90, 1}, {688, 1}, {4401, 1}, {4402, 1}, {4469, 1}, {4472, 1}, {14117, 1}}));
    // Outside every area the server still weighs the bait over every area's catches, as Phoenix Tracker does: the
    // Crayfish (group 28 and others) and the Giant Catfish (group 29 only) as at West Ronfaure, 115 and 97.
    const std::vector<PoolEntry> outside = CatchPool(Angler{kCarpentersLanding, 9000, 0, 9000, kWillowRod, kLittleWorm, 20}, AnyKey);
    CHECK(WeightOf(outside, 4472) == 115 && WeightOf(outside, 4469) == 97);
    CHECK(CatchPool(Angler{0, 0, 0, 0, 0, 0, 0}, AnyKey).empty());
}

namespace
{
    // Every chance below was worked by hand from fishingutils.cpp's FishingSkillup: maxChance / skillRoll.
    constexpr uint16_t kLuShang = 17386;
    constexpr int kMoatCarpLevel = 11;
}

TEST(a_fish_eleven_levels_up_gives_the_best_skill_up_chance)
{
    // maxChance 15 + 10 - 0 = 25; skillRoll 90 - 10 outside a city - 20 under level 50 = 60.
    CHECK_EQ(SkillUpChance(kMoatCarpLevel, 0, false, kWillowRod, false), 42);
    CHECK_EQ(SkillUpChance(kMoatCarpLevel, 0, false, kWillowRod, true), 36); // 25 / 70
    CHECK_EQ(SkillUpChance(kMoatCarpLevel, 0, false, kLuShang, false), 31);  // 25 / 80
    CHECK_EQ(SkillUpChance(21, 10, false, kWillowRod, false), 37);           // 23 / 63
    CHECK_EQ(SkillUpChance(60, 50, false, kWillowRod, false), 19);           // 15 / 80
    CHECK_EQ(SkillUpChance(60, 50, false, kLuShang, false), 19);             // no Lu Shang penalty from level 50
    CHECK_EQ(SkillUpChance(100, 90, false, kWillowRod, false), 9);           // max(4, 15 + 1 - 9) / 80
}

TEST(no_skill_up_from_a_fish_at_your_level_too_far_above_or_once_capped)
{
    CHECK_EQ(SkillUpChance(10, 10, false, kWillowRod, false), 0);
    CHECK_EQ(SkillUpChance(51, 0, false, kWillowRod, false), 0);
    CHECK_EQ(SkillUpChance(50, 0, false, kWillowRod, false), 17); // the bell gives 0: 10 / 60
    CHECK_EQ(SkillUpChance(kMoatCarpLevel, 0, true, kWillowRod, false), 0);
}

namespace
{
    // At level 0 outside a city the server's roll is 90 - 10 - 20 = 60 and the level adds 10 to the bell,
    // floor(15.96 * exp(-(gap - 11)^2 / 50)): gap 11 gives 15, 9 gives 14, 8 and 14 give 13, 7 gives 11, 16 gives 9, and
    // 5 or 17 give 7, 17 / 60 = 28, more than 10 under the best.
    constexpr uint16_t kSardine = 4360, kHamsi = 5449, kBibikibo = 4314, kGreedie = 4500, kCrayfish = 4472,
                       kCopperFrog = 4515, kGiantCatfish = 4469, kBibikiUrchin = 4318, kGugrusaurus = 5127, kSeaZombie = 4475;
    constexpr uint16_t kManaclipper = 3, kToSelbina = 227; // the ship bound for Selbina
    const Angler kNewAngler{kWestRonfaure, 0, 0, 0, 0, 0, 0, kFullMoon};

    std::vector<std::pair<uint16_t, int>> Chances(const std::vector<FishRow>& rows)
    {
        std::vector<std::pair<uint16_t, int>> chances;
        for (const FishRow& row : rows)
            chances.emplace_back(row.item, row.chance);
        return chances;
    }

    template <typename Row>
    const Row* RowOf(const std::vector<Row>& rows, uint16_t item)
    {
        const auto at = std::ranges::find(rows, item, &Row::item);
        return at == rows.end() ? nullptr : &*at;
    }

    std::vector<uint16_t> Items(const std::vector<FishRow>& rows)
    {
        std::vector<uint16_t> items;
        for (const FishRow& row : rows)
            items.push_back(row.item);
        return items;
    }

    std::vector<uint16_t> BaitItems(std::span<const FishBait> baits)
    {
        std::vector<uint16_t> items;
        for (const FishBait& bait : baits)
            items.push_back(bait.item);
        return items;
    }
}

TEST(the_best_skill_ups_are_the_fish_within_ten_points_of_the_best_by_chance_ranked_by_score)
{
    // Moat Carp 25 / 60, Sardine and Hamsi 24 / 60, Bibikibo and Greedie 23 / 60, Crayfish 21 / 60, Copper Frog 19 / 60.
    // The chance a cast hooks them in their best zone at the full moon: Crayfish 120 / 152 (Castle Oztroja: alone, no
    // item or monster), Hamsi 120 / 163, Moat Carp, Greedie and Copper Frog 120 / 169 (West Ronfaure: alone on 16998,
    // beside items and monsters), Bibikibo 47%, Sardine 25%; Bibikibo's 100 gil does not lift it.
    CHECK(Chances(SkillUpFish(kNewAngler, false, {}, NoKey)) ==
          (std::vector<std::pair<uint16_t, int>>{{kMoatCarp, 42}, {kHamsi, 40}, {kCrayfish, 35}, {kGreedie, 38},
              {kCopperFrog, 32}, {kBibikibo, 38}, {kSardine, 40}}));
}

TEST(sorted_by_a_column_the_skill_ups_keep_their_order_by_score_where_it_ties)
{
    // Sells for: Bibikibo 100, Copper Frog 20, Moat Carp and Crayfish 10, Sardine and Greedie 8, Hamsi 7. Levels:
    // Crayfish 7, Bibikibo 8, Sardine and Hamsi 9, Moat Carp 11, Greedie 14, Copper Frog 16.
    std::vector<FishRow> rows = SkillUpFish(kNewAngler, false, {}, NoKey);
    SortFish(rows, std::vector<FishSortKey>{{FishColumn::Sell}});
    CHECK(Items(rows) == (std::vector<uint16_t>{kBibikibo, kCopperFrog, kMoatCarp, kCrayfish, kGreedie, kSardine, kHamsi}));
    SortFish(rows, std::vector<FishSortKey>{{FishColumn::Sell, true}});
    CHECK(Items(rows) == (std::vector<uint16_t>{kHamsi, kGreedie, kSardine, kMoatCarp, kCrayfish, kCopperFrog, kBibikibo}));
    // The lowest level first, the cheaper breaking its ties.
    rows = SkillUpFish(kNewAngler, false, {}, NoKey);
    SortFish(rows, std::vector<FishSortKey>{{FishColumn::Level}, {FishColumn::Sell, true}});
    CHECK(Items(rows) == (std::vector<uint16_t>{kCrayfish, kBibikibo, kHamsi, kSardine, kMoatCarp, kGreedie, kCopperFrog}));
}

TEST(sorted_by_others_then_chance_then_price_the_pools_alone_come_first_and_an_item_last)
{
    const std::vector<FishBait> bait{{kLittleWorm, 1, false}};
    const FishRow a{101, 10, true, 40, 50, {}, bait, {}, 0, {}, {}}, b{102, 20, true, 40, 80, {}, bait, {}, 0, {}, {}},
        c{103, 5, true, 45, 900, {}, bait, {}, 2, {}, {}}, d{104, 30, true, 30, 999, {}, bait, {}, 0, {}, {}},
        bucket{90, 0, true, 0, 50, {}, {}, {}, 0, {}, {}}; // an item: no level or others
    const auto sorted = [&](std::vector<FishSortKey> keys) {
        std::vector<FishRow> rows{a, b, c, d, bucket};
        SortFish(rows, keys);
        return Items(rows);
    };
    CHECK(sorted({{FishColumn::Others}, {FishColumn::Chance}, {FishColumn::Sell}}) ==
          (std::vector<uint16_t>{102, 101, 104, 103, 90}));
    CHECK(sorted({{FishColumn::Others, true}}) == (std::vector<uint16_t>{103, 101, 102, 104, 90}));
    CHECK(sorted({{FishColumn::Level}}) == (std::vector<uint16_t>{103, 101, 102, 104, 90}));
    CHECK(sorted({{FishColumn::Level, true}}) == (std::vector<uint16_t>{104, 102, 101, 103, 90}));
}

TEST(a_skill_ups_zones_are_those_with_its_best_chance_the_best_first)
{
    const std::vector<FishRow> here = SkillUpFish(kNewAngler, false, {}, NoKey);
    // Bibiki Bay first, a cast there hooking Bibikibo 47% of the time to the Manaclipper's 7%, even aboard.
    CHECK(RowOf(here, kBibikibo)->zones == (std::vector<uint16_t>{kBibikiBay, kManaclipper}));
    const Angler aboard{kManaclipper, 0, 0, 0, 0, 0, 0, kFullMoon};
    CHECK(RowOf(SkillUpFish(aboard, false, {}, NoKey), kBibikibo)->zones ==
          (std::vector<uint16_t>{kBibikiBay, kManaclipper}));
    // Hamsi is in Aht Urhgan Whitegate, a city (24 / 70 = 34), and in three zones outside one.
    const FishRow* hamsi = RowOf(here, kHamsi);
    CHECK_EQ(hamsi->chance, 40);
    CHECK_EQ(hamsi->zones.size(), 3u);
    CHECK(std::ranges::find(hamsi->zones, 50) == hamsi->zones.end());
    // Moat Carp is in 25 zones, 8 of them cities.
    CHECK_EQ(RowOf(here, kMoatCarp)->zones.size(), 17u);
}

TEST(a_skill_ups_baits_are_strongest_first_then_its_lures_with_its_level)
{
    // Moat Carp is level 11 in phoenix_fish.tsv; the Robber Rig is a lure.
    const std::vector<FishRow> rows = SkillUpFish(kNewAngler, false, {}, NoKey);
    const FishRow* carp             = RowOf(rows, kMoatCarp);
    CHECK(carp->baits == (std::vector<FishBait>{{16998, 3, false}, {kLittleWorm, 2, false}, {kRobberRig, 1, true}}));
    CHECK_EQ(carp->level, kMoatCarpLevel);
}

TEST(lu_shangs_rod_lowers_the_skill_up_chance_and_capped_there_is_none)
{
    const Angler luShang{kWestRonfaure, 0, 0, 0, kLuShang, 0, 0};
    CHECK_EQ(RowOf(SkillUpFish(luShang, false, {}, NoKey), kMoatCarp)->chance, 31); // 25 / 80
    CHECK(SkillUpFish(kNewAngler, true, {}, NoKey).empty());
}

TEST(a_skill_up_behind_a_key_item_needs_it)
{
    // At level 100 every fish gives at least 4 / 80, so Tricorn's gap of 28 is in the list once its key item is held.
    const Angler master{kWestRonfaure, 0, 0, 0, 0, 0, 100};
    CHECK(RowOf(SkillUpFish(master, false, {}, NoKey), kTricorn) == nullptr);
    CHECK(RowOf(SkillUpFish(master, false, {}, [](uint16_t key) { return key == kTricornKey; }), kTricorn) != nullptr);
}

namespace
{
    constexpr uint16_t kHalcyon = 17015, kComposite = 17381, kEbisu = 17011;
    constexpr uint16_t kMonkeOnke = 4462, kIstavrit = 5136, kCoralButterfly = 4580;
    std::vector<FishRow> HereAtLevel0(std::span<const uint16_t> owned = {})
    {
        return FishHere(Angler{kWestRonfaure, 0, 0, 0, 0, 0, 0}, false, owned, AnyKey);
    }
}

TEST(the_fish_here_are_the_areas_catches_with_their_level_chance_price_baits_and_best_rod)
{
    const std::vector<FishRow> here = HereAtLevel0();
    CHECK(Items(here) == (std::vector<uint16_t>{90, 688, kMoatCarp, 4402, kGiantCatfish, kCrayfish, 14117}));
    // West Ronfaure is no city: Moat Carp 25 / 60, Crayfish (level 7) 21 / 60, Giant Catfish (31) the bell's 0 plus
    // 10, 10 / 60. Their prices are 10, 10 and 100 gil.
    const FishRow* carp = RowOf(here, kMoatCarp);
    CHECK(carp->level == kMoatCarpLevel && carp->chance == 42 && carp->sell == 10);
    CHECK(BaitItems(carp->baits) == (std::vector<uint16_t>{16998, kLittleWorm, kRobberRig}));
    CHECK(carp->rods == (std::vector<uint16_t>{kHalcyon}));
    const FishRow* crayfish = RowOf(here, kCrayfish);
    CHECK(crayfish->level == 7 && crayfish->chance == 35 && crayfish->sell == 10);
    const FishRow* catfish = RowOf(here, kGiantCatfish);
    CHECK(catfish->level == 31 && catfish->chance == 17 && catfish->sell == 100);
    CHECK(catfish->rods == (std::vector<uint16_t>{kComposite}));
    const FishRow* bucket = RowOf(here, 90);
    CHECK(bucket->baits.empty() && bucket->rods.empty() && bucket->reach && bucket->chance == 0);
}

TEST(in_an_area_the_fish_here_are_its_own_and_outside_every_area_the_zones)
{
    // Carpenters' Landing's area 1 is a cylinder around (172, -475); outside every area, all five of its groups.
    CHECK(Items(FishHere(Angler{kCarpentersLanding, 172, -2, -475, 0, 0, 0}, false, {}, AnyKey)) ==
          (std::vector<uint16_t>{90, 688, 4354, 4428, kCrayfish, 5126, 14117}));
    CHECK(Items(FishHere(Angler{kCarpentersLanding, 9000, 0, 9000, 0, 0, 0}, false, {}, AnyKey)) ==
          (std::vector<uint16_t>{90, 688, 4354, 4428, kGiantCatfish, kCrayfish, 5125, 5126, 14117}));
    CHECK(FishHere(Angler{}, false, {}, AnyKey).empty());
}

TEST(a_fish_no_bait_hooks_is_not_here)
{
    // Bibiki Bay's area 1 lists the Bibiki Urchin, which no bait has power over.
    const std::vector<FishRow> beach = FishHere(Angler{kBibikiBay, -350, 0, -900, 0, 0, 0}, false, {}, AnyKey);
    CHECK(RowOf(beach, kBibikiUrchin) == nullptr);
    CHECK(RowOf(beach, kBibikibo) != nullptr);
}

TEST(a_fish_too_far_above_you_is_here_out_of_reach_and_one_behind_a_key_item_only_with_it)
{
    // The Sea Zombie is level 101; the Gugrusaurus needs key item 1977.
    const Angler low{kToSelbina, 0, 0, 0, 0, 0, 0};
    CHECK(!RowOf(FishHere(low, false, {}, NoKey), kSeaZombie)->reach);
    CHECK(RowOf(FishHere(Angler{kToSelbina, 0, 0, 0, 0, 0, 1}, false, {}, NoKey), kSeaZombie)->reach);
    CHECK(RowOf(FishHere(low, false, {}, NoKey), kGugrusaurus) == nullptr);
    CHECK(RowOf(FishHere(low, false, {}, AnyKey), kGugrusaurus) != nullptr);
}

TEST(the_baits_shown_are_every_one_the_strongest_or_the_first_three_of_the_baits_and_of_the_lures_each)
{
    // Giant Catfish: baits 16996, 16999, 17392, 17396 at power 2, then lures 17400, 17407 (3), 17401, 17403 (2),
    // 17002, 17398 (1).
    const std::vector<FishBait> baits = RowOf(HereAtLevel0(), kGiantCatfish)->baits;
    CHECK(BaitItems(baits) == (std::vector<uint16_t>{16996, 16999, 17392, kLittleWorm, 17400, 17407, 17401, 17403, kRobberRig, 17398}));
    CHECK(BaitItems(BaitsShown(baits, FishBaits::All)) == BaitItems(baits));
    CHECK(BaitItems(BaitsShown(baits, FishBaits::Strongest)) ==
          (std::vector<uint16_t>{16996, 16999, 17392, kLittleWorm, 17400, 17407}));
    CHECK(BaitItems(BaitsShown(baits, FishBaits::Top3)) == (std::vector<uint16_t>{16996, 16999, 17392, 17400, 17407, 17401}));
    // The Rhinochimera takes lures only.
    const std::vector<FishBait> lures = RowOf(FindFish(kNewAngler, false, {}, [](uint16_t item) { return item == 5135; }), 5135)->baits;
    CHECK(BaitItems(BaitsShown(lures, FishBaits::Strongest)) == (std::vector<uint16_t>{17400}));
}

namespace
{
    std::vector<uint16_t> Rods(uint16_t fish, int skill, std::vector<uint16_t> owned = {})
    {
        return BestRods(*FishById(fish), skill, false, owned);
    }
}

// Each rod's Land is (100 - lost) * (100 - snapped) * (100 - broken), worked by hand from fishingutils.cpp's
// CalculateLoseChance, CalculateSnapChance and CalculateBreakChance with phoenix_fish.tsv's level and ranking and
// phoenix_fish_rods.tsv's max_rank.
TEST(the_best_rod_is_the_halcyon_rod_unless_another_lands_more)
{
    // Moat Carp (small, level 11, rank 7) at level 0: every small rod ranked 7 or more loses floor(4 * 0.8) = 3 to low
    // skill and nothing else, which none beats.
    CHECK(Rods(kMoatCarp, 0) == (std::vector<uint16_t>{kHalcyon}));
    // Giant Catfish (large, level 31, rank 19) at level 0. Halcyon: lost 50 (rank 19 over 18), snapped
    // min(55, (19 - 16) * 19) = 55, broken min(20, (1 + 2) * 10) = 20: 50 * 45 * 80. Composite: lost floor(24 * 0.8) = 19
    // and nothing else: 81 * 100 * 100.
    CHECK(Rods(kGiantCatfish, 0) == (std::vector<uint16_t>{kComposite}));
    // Monke-Onke (large, level 51, rank 18) at 51: Halcyon snaps (18 - 16) * 19 = 38. Mithran and Composite land every
    // bite; Composite's max_rank 24 beats Mithran's 18.
    CHECK(Rods(kMonkeOnke, 51) == (std::vector<uint16_t>{kComposite}));
    // Istavrit (large, level 18, rank 16) at 18: every rod lands it. A large rod bites better, but only Land counts.
    CHECK(Rods(kIstavrit, 18) == (std::vector<uint16_t>{kHalcyon}));
    // Coral Butterfly (small, level 40, rank 19) at level 0: Halcyon loses 26, snaps 19 and breaks 10, 74 * 81 * 90.
    // The Maze Monger rod (max_rank 25) would land 74 * 100 * 100, but nobody fishes with it.
    CHECK(Rods(kCoralButterfly, 0) == (std::vector<uint16_t>{kHalcyon}));
}

TEST(a_legendary_rod_you_own_goes_first_unless_it_lowers_your_skill_up)
{
    // Ebisu loses Moat Carp's 3 to low skill as the Halcyon does.
    CHECK(Rods(kMoatCarp, 0, {kEbisu}) == (std::vector<uint16_t>{kEbisu, kHalcyon}));
    // Lu Shang's makes the skill-up 25 / 80 = 31 against 42 under level 50.
    CHECK(Rods(kMoatCarp, 0, {kLuShang}) == (std::vector<uint16_t>{kHalcyon}));
    CHECK(Rods(kCoralButterfly, 0, {kLuShang}) == (std::vector<uint16_t>{kHalcyon}));
    // At 50 Moat Carp raises no skill with either.
    CHECK(Rods(kMoatCarp, 50, {kLuShang}) == (std::vector<uint16_t>{kLuShang, kHalcyon}));
    // Both: equal Land, so Ebisu's max_rank 30 beats Lu Shang's 28.
    CHECK(Rods(kMoatCarp, 50, {kLuShang, kEbisu}) == (std::vector<uint16_t>{kEbisu, kHalcyon}));
    CHECK(IsLegendaryRod(kEbisu) && IsLegendaryRod(kLuShang) && !IsLegendaryRod(kHalcyon) && !IsLegendaryRod(0));
}

// A rod is safe when the fish's ranking is no more than its snap durability and, breakable, its break limit, worked by
// hand from kRods' size, max_rank and breakable as the test above works them.
TEST(the_safe_rods_never_snap_or_break_the_cells_rods_first_then_by_bites_kept)
{
    constexpr uint16_t kLegendary40 = 17012, kSmall15 = 17014, kLarge18 = 17380, kLarge13 = 17382, kLarge12 = 17383,
                       kSmall13 = 17384, kSmall12 = 17385, kSmall9 = 17387, kSmall8 = 17388, kSmall7 = 17389,
                       kLegendary28 = 19320, kLegendary30 = 19321;
    // Moat Carp (small, rank 7) at 0: every rod but the two small ones ranked 6 and 5, which snap, and the two special.
    // The Halcyon Rod, the cell's, first; then the small rods and legendary ones, which lose 3 to low skill, by
    // max_rank; then the large ones, which lose 19 to a fish too small.
    CHECK(RowOf(HereAtLevel0(), kMoatCarp)->safeRods ==
          (std::vector<uint16_t>{kHalcyon, kLegendary40, kEbisu, kLegendary30, kLuShang, kLegendary28, kSmall15, kSmall13,
              kSmall12, kSmall9, kSmall8, kSmall7, kComposite, kLarge18, kLarge13, kLarge12}));
    const auto safe = [](int skill) {
        const Angler angler{kWestRonfaure, 0, 0, 0, 0, 0, skill};
        return FindFish(angler, false, {}, [](uint16_t item) { return item == kMonkeOnke; }).front().safeRods;
    };
    // Monke-Onke (large, rank 18) at 51: every small ordinary rod snaps, as do the large ones under 18; the Composite,
    // the cell's, first, then by max_rank.
    CHECK(safe(51) == (std::vector<uint16_t>{kComposite, kLegendary40, kEbisu, kLegendary30, kLuShang, kLegendary28, kLarge18}));
    // At 0 every rod loses it to low skill, which is no snap or break: the same rods, and the cell's Halcyon Rod, which
    // snaps, left out.
    CHECK(safe(0) == (std::vector<uint16_t>{kLegendary40, kEbisu, kLegendary30, kLuShang, kLegendary28, kComposite, kLarge18}));
    // An item takes any rod; a skill-up has the rods Fish in Current Zone gives it.
    CHECK(RowOf(HereAtLevel0(), 90)->safeRods.empty());
    const std::vector<FishRow> ups = SkillUpFish(kNewAngler, false, {}, NoKey);
    const FishRow& upCarp          = *RowOf(ups, kMoatCarp);
    CHECK(upCarp.rods == std::vector<uint16_t>{kHalcyon} && upCarp.safeRods == RowOf(HereAtLevel0(), kMoatCarp)->safeRods);
}

TEST(finding_a_fish_lists_its_level_best_chance_price_every_zone_baits_and_best_rod)
{
    const std::vector<FishRow> carp = FindFish(kNewAngler, false, {}, [](uint16_t item) { return item == kMoatCarp; });
    CHECK_EQ(carp.size(), 1u);
    CHECK(carp[0].level == kMoatCarpLevel && carp[0].chance == 42 && carp[0].sell == 10);
    // Its 25 zones, cities too, yours leading the four tied for the best.
    CHECK(carp[0].zones.size() == 25 && carp[0].zones.at(0) == kWestRonfaure);
    CHECK(carp[0].rods == (std::vector<uint16_t>{kHalcyon}));
    CHECK(FindFish(kNewAngler, false, {}, [](uint16_t) { return false; }).empty());
    // A lookup: Tricorn shows without its key item, and the Bibiki Urchin, which no bait hooks, never.
    const std::vector<FishRow> all = FindFish(kNewAngler, false, {}, [](uint16_t) { return true; });
    CHECK(RowOf(all, kTricorn) != nullptr && RowOf(all, kBibikiUrchin) == nullptr);
}

TEST(a_bite_lists_the_fish_of_its_size_by_their_share_of_the_hook_chances)
{
    // The server picks the fish by hook chance; the bite tells only its size. At level 0 outside a city: Moat Carp
    // (11) 25 / 60, Crayfish (7) 21 / 60, Giant Catfish (31) the bell's 0 plus 10, 10 / 60.
    const Angler angler{kWestRonfaure, 0, 0, 0, kWillowRod, kLittleWorm, 0};
    const std::vector<PoolEntry> pool{{90, 50}, {688, 150}, {kMoatCarp, 3}, {4469, 5}, {4472, 1}};
    CHECK(HookedOdds(pool, FishSize::Small, angler, false) ==
          (std::vector<HookOdds>{{kMoatCarp, 75, 42}, {4472, 25, 35}}));
    CHECK(HookedOdds(pool, FishSize::Large, angler, false) == (std::vector<HookOdds>{{4469, 100, 17}}));
    CHECK(HookedOdds(pool, FishSize::Small, angler, true) == (std::vector<HookOdds>{{kMoatCarp, 75, 0}, {4472, 25, 0}}));
    // Items share the items' weights, and never raise your skill.
    CHECK(HookedOdds(pool, FishSize::Item, angler, false) ==
          (std::vector<HookOdds>{{688, 75, std::nullopt}, {90, 25, std::nullopt}}));
    CHECK(HookedOdds(pool, FishSize::Monster, angler, false).empty());
    // With no bait known nothing can be weighed.
    CHECK(HookedOdds(pool, FishSize::Small, Angler{kWestRonfaure, 0, 0, 0, kWillowRod, 0, 0}, false).empty());
}

TEST(a_monster_bite_lists_the_monsters_of_the_spot_and_the_nms_that_take_your_bait)
{
    // Zone 46's whole-zone area 1: three monsters anywhere, and two NMs that take bait 17407 or 17400 only.
    constexpr uint16_t kZone46 = 46, kNmBait = 17407, kNmAltBait = 17400;
    const auto names = [](const std::vector<FishMonster>& monsters) {
        std::vector<std::string> out;
        for (const FishMonster& m : monsters) out.emplace_back(m.name);
        return out;
    };
    CHECK(names(MonstersHere(Angler{kZone46, 0, 0, 0, kWillowRod, kLittleWorm, 0})) ==
          (std::vector<std::string>{"Blanched Kraken", "Gugru Jagil", "Passage Crab"}));
    const std::vector<FishMonster> withNms = MonstersHere(Angler{kZone46, 0, 0, 0, kWillowRod, kNmAltBait, 0});
    CHECK(names(withNms) == (std::vector<std::string>{"Blanched Kraken", "Gugru Jagil", "Passage Crab", "Gugru Orobon", "Northern Piranu"}));
    CHECK(withNms[3].nm && !withNms[0].nm);
    CHECK(MonstersHere(Angler{kZone46, 0, 0, 0, kWillowRod, kNmBait, 0}).size() == 5);
    // An NM that takes any bait comes in with any: zone 1's Aipaloovik.
    CHECK(names(MonstersHere(Angler{kPhanauetChannel, 0, 0, 0, kWillowRod, kLittleWorm, 0})) ==
          (std::vector<std::string>{"Big Jaw", "Fishtrap", "Protozoan", "Snipper", "Aipaloovik"}));
    CHECK(MonstersHere(Angler{0, 0, 0, 0, kWillowRod, kLittleWorm, 0}).empty()); // no fishing
}

TEST(a_fish_heres_others_are_the_other_fish_its_first_bait_hooks_in_your_area_or_the_whole_zone_outside_them)
{
    // Outside every area of Carpenters' Landing, all five groups: Giant Catfish's 16996 also hooks 4354 and 4428,
    // Crayfish's 16994 only 4428, and 4428's 16996 hooks 4354 and Giant Catfish.
    const std::vector<FishRow> outside = FishHere(Angler{kCarpentersLanding, 9000, 0, 9000, 0, 0, 0}, false, {}, AnyKey);
    CHECK_EQ(RowOf(outside, kGiantCatfish)->others, 2);
    CHECK_EQ(RowOf(outside, kCrayfish)->others, 1);
    CHECK_EQ(RowOf(outside, 4428)->others, 2);
    // Area 1's group has no Giant Catfish.
    CHECK_EQ(RowOf(FishHere(Angler{kCarpentersLanding, 172, -2, -475, 0, 0, 0}, false, {}, AnyKey), 4428)->others, 1);
}

TEST(a_skill_ups_others_are_the_fewest_of_any_area_in_its_zones)
{
    // Bibikibo's 16992 hooks no other fish in Bibiki Bay, and four on the Manaclipper, whichever is listed first.
    CHECK_EQ(RowOf(SkillUpFish(kNewAngler, false, {}, NoKey), kBibikibo)->others, 0);
    CHECK_EQ(RowOf(SkillUpFish(Angler{kManaclipper, 0, 0, 0, 0, 0, 0}, false, {}, NoKey), kBibikibo)->others, 0);
    // Sardine's 17395 hooks four other fish on the Manaclipper and one at the fewest, in ten of its 21 zones.
    CHECK_EQ(RowOf(FindFish(kNewAngler, false, {}, [](uint16_t item) { return item == kSardine; }), kSardine)->others, 1);
}

TEST(a_bait_filter_keeps_the_fish_it_hooks_with_it_alone_and_no_item)
{
    // In West Ronfaure 16998 hooks only Moat Carp, at power 3.
    const std::vector<FishRow> here = FishHere(kNewAngler, false, {}, AnyKey, FishFilter{16998, 0});
    CHECK(Items(here) == (std::vector<uint16_t>{kMoatCarp}));
    CHECK(here.front().baits == (std::vector<FishBait>{{16998, 3, false}}));
    // 16996 hooks none of the best skill-ups at level 0: the filter picks before the best ten points are kept.
    const std::vector<FishRow> ups = SkillUpFish(kNewAngler, false, {}, NoKey, FishFilter{16996, 0});
    CHECK(RowOf(ups, kGiantCatfish) != nullptr);
    CHECK(std::ranges::all_of(ups, [](const FishRow& row) { return BaitItems(row.baits) == std::vector<uint16_t>{16996}; }));
    CHECK(FindFish(kNewAngler, false, {}, [](uint16_t item) { return item == kSardine; }, FishFilter{16998, 0}).empty());
}

TEST(a_rod_filter_keeps_the_fish_it_can_land_and_shows_that_rod)
{
    // At skill 0 on the ship bound for Selbina, every fish of level 50 and up is lost whatever the rod, and so is the item.
    const std::vector<FishRow> ship = FishHere(Angler{kToSelbina, 0, 0, 0, 0, 0, 0}, false, {}, AnyKey, FishFilter{0, kHalcyon});
    CHECK(Items(ship) == (std::vector<uint16_t>{kSardine, 4361, 4480, 4514, 5128}));
    CHECK(std::ranges::all_of(ship, [](const FishRow& row) { return row.rods == std::vector<uint16_t>{kHalcyon}; }));
    // In place of the Halcyon Rod, Moat Carp's best.
    CHECK(RowOf(FishHere(kNewAngler, false, {}, AnyKey, FishFilter{0, kComposite}), kMoatCarp)->rods ==
          (std::vector<uint16_t>{kComposite}));
    CHECK(FindFish(kNewAngler, false, {}, [](uint16_t item) { return item == kMoatCarp; }, FishFilter{0, kComposite}).front().rods ==
          (std::vector<uint16_t>{kComposite}));
}

TEST(the_filters_pick_from_every_bait_and_lure_and_every_rod)
{
    const std::vector<uint16_t> baits = BaitIds(), rods = RodIds();
    // 39 baits and lures in phoenix_fish_baits.tsv, the first 16992; 20 rods in phoenix_fish_rods.tsv, Ebisu first.
    CHECK(baits.size() == 39 && baits.front() == 16992 && std::ranges::is_sorted(baits));
    CHECK(rods.size() == 20 && rods.front() == kEbisu && std::ranges::find(rods, kComposite) != rods.end());
}

TEST(a_fishs_best_zone_comes_first_the_likeliest_to_hook_it_then_the_fewest_others)
{
    constexpr uint16_t kCrayfish = 4472, kCastleOztroja = 151;
    // Crayfish is alone in Castle Oztroja's, Phomiuna Aqueducts' and Ranguemont Pass's pools, with no item or monster
    // there, so a cast hooks it most often; the first of them by name leads, before your own zone.
    const std::vector<FishRow> found = FindFish(kNewAngler, false, {}, [](uint16_t item) { return item == kCrayfish; });
    CHECK_EQ(RowOf(found, kCrayfish)->zones.front(), kCastleOztroja);
}

TEST(each_zone_has_the_chance_a_cast_hooks_the_fish_and_those_tied_for_the_best_lead)
{
    constexpr uint16_t kCrayfish = 4472, kCastleOztroja = 151, kPhomiunaAqueducts = 27, kRanguemontPass = 166;
    // Group 72 holds only Crayfish and those three zones have no monster, so each hooks it on 120 / 152 of the casts at
    // the full moon (a_casts_chance_is_the_fish_weight_over_every_kinds_times_the_fishs_share_of_the_fish); they lead
    // by name. Yours follows, alone on 16994 beside items and monsters: 120 / (120 + 12 + 21 + 16).
    const std::vector<FishRow> found = FindFish(kNewAngler, false, {}, [](uint16_t item) { return item == kCrayfish; });
    const FishRow& crayfish = *RowOf(found, kCrayfish);
    CHECK_EQ(crayfish.hooks.size(), crayfish.zones.size());
    CHECK(std::vector(crayfish.zones.begin(), crayfish.zones.begin() + 3) ==
          (std::vector<uint16_t>{kCastleOztroja, kPhomiunaAqueducts, kRanguemontPass}));
    CHECK(std::vector(crayfish.hooks.begin(), crayfish.hooks.begin() + 3) == std::vector(3, crayfish.hooks.front()));
    CHECK(std::abs(crayfish.hooks.front() - 120.0 / 152) < 1e-9);
    CHECK_EQ(crayfish.zones.at(3), kWestRonfaure);
    CHECK(std::abs(crayfish.hooks.at(3) - 120.0 / 169) < 1e-9);
}

TEST(the_best_bite_is_the_bait_or_lure_with_the_highest_hook_bonus)
{
    const std::vector<FishRow> here = SkillUpFish(kNewAngler, false, {}, NoKey);
    // Hamsi: its bait of power 2 adds 65 to the hook chance, its lure of power 3 adds 75.
    constexpr uint16_t kHamsi = 5449, kHamsiLure = 17399, kMoatCarpBait = 16998;
    CHECK_EQ(BestBite(RowOf(here, kHamsi)->baits), kHamsiLure);
    // Moat Carp: its bait of power 3 adds 80, its lure of power 1 only 30.
    CHECK_EQ(BestBite(RowOf(here, kMoatCarp)->baits), kMoatCarpBait);
}

TEST(skill_ups_rank_by_chance_times_hook_with_a_little_for_price_and_being_alone)
{
    // 25% on 1 bite in 50 is 0.5 skill-ups a hundred bites; 15% on 1 in 3, 5: the rare one ranks last whatever else.
    const std::vector<FishBait> bait{{kLittleWorm, 1, false}};
    const FishRow rare{101, 10, true, 25, 100, {kWestRonfaure}, bait, {}, 0, {0.02}, {}},
        common{102, 10, true, 15, 0, {kWestRonfaure}, bait, {}, 3, {1.0 / 3}, {}},
        // The same chance and hook as common, but sold for the list's best price and alone on its bait.
        prized{103, 10, true, 15, 100, {kWestRonfaure}, bait, {}, 0, {1.0 / 3}, {}};
    std::vector<FishRow> rows{rare, common, prized};
    ScoreSkillUps(rows);
    CHECK(Items(rows) == (std::vector<uint16_t>{103, 102, 101}));
    // prized: 15 x 1/3 x (1 + 0.15 + 0.10) = 6.25; common: 5 x (1 + 0.10 / 4) = 5.125; rare: 0.5 x 1.25 = 0.625.
    CHECK(rows[0].score == 100 && rows[1].score == 82 && rows[2].score == 10);
}

TEST(the_fishing_moon_is_the_servers_eight_phases_by_percent_and_direction)
{
    // fishingutils.cpp's GetMoonPhase: 0 new, 1 waxing crescent, 2 first quarter, 3 waxing gibbous, 4 full, 5 waning
    // gibbous, 6 last quarter, 7 waning crescent; a percent it names no phase for is 0 too.
    using enum MoonDirection;
    CHECK_EQ(FishingMoon(0, None), 0);
    CHECK_EQ(FishingMoon(10, Waning), 0);
    CHECK_EQ(FishingMoon(11, Waning), 0);
    CHECK_EQ(FishingMoon(12, Waning), 7);
    CHECK_EQ(FishingMoon(7, Waxing), 1);
    CHECK_EQ(FishingMoon(40, Waxing), 2);
    CHECK_EQ(FishingMoon(88, Waxing), 3);
    CHECK_EQ(FishingMoon(90, Waxing), 4);
    CHECK_EQ(FishingMoon(100, None), 4);
    CHECK_EQ(FishingMoon(93, Waning), 5);
    CHECK_EQ(FishingMoon(60, Waning), 6);
}

namespace
{
    constexpr uint16_t kGhelsbaOutpost = 140, kCastleOztroja = 151, kDavoi = 149, kBastokMarkets = 235;
    constexpr double kSame = 1e-9;
    // The weights at the full moon outside a city: fish floor(25 x 0.9487) = 23, item 10 + floor(15 x 0.1796) = 12,
    // monster 15 + floor(15 x 3 / 7) = 21, nothing 15 + floor(20 x 0.0516) = 16. In a city: fish floor(15 x 0.9487) =
    // 14, item 25 + floor(20 x 0.1796) = 28, monster 0, nothing 30 + floor(15 x 0.0516) = 30.

    FishRow FoundCrayfish(const Angler& angler, FishFilter filter = {})
    {
        return FindFish(angler, false, {}, [](uint16_t item) { return item == kCrayfish; }, filter).at(0);
    }

    double HookIn(const FishRow& row, uint16_t zone)
    {
        return row.hooks.at(static_cast<size_t>(std::ranges::find(row.zones, zone) - row.zones.begin()));
    }
}

TEST(a_casts_chance_is_the_fish_weight_over_every_kinds_times_the_fishs_share_of_the_fish)
{
    // Crayfish on 16994 (power 3) at level 0 with the Halcyon Rod: 50 + 80 - floor(7 x 0.25) = 129, held to 120. In
    // Ghelsba Outpost's areas 1 and 2 (group 18: Crayfish, 4402 and 4469) 16994 hooks no other fish, so the fish are all
    // Crayfish and the fish weight is clamp(120 + 23, 10, 120) = 120. The group has no item, so the item's 12 goes half
    // to nothing; four pugils are the monsters, 21: 120 / (120 + 21 + 16 + 6).
    const FishRow crayfish = FoundCrayfish(kNewAngler);
    CHECK(std::abs(HookIn(crayfish, kGhelsbaOutpost) - 120.0 / 163) < kSame);
    // Castle Oztroja's group 72 holds only Crayfish and the zone has no monster either: 120 / (120 + 16 + 6 + 10).
    CHECK(std::abs(HookIn(crayfish, kCastleOztroja) - 120.0 / 152) < kSame);
    // Bastok Markets, a city (group 5: Crayfish the only fish on 16994, beside items): 120 / (120 + 28 + 0 + 30).
    CHECK(std::abs(HookIn(crayfish, kBastokMarkets) - 120.0 / 178) < kSame);
    // Davoi's difficulty 2 adds 2 x 20 to 2 x 29 to nothing, each as likely (group 31: Crayfish the only fish on 16994,
    // items, four monsters): the mean of 120 / (120 + 12 + 21 + 16 + 2d) for d 20 to 29, 0.550841.
    CHECK(std::abs(HookIn(crayfish, kDavoi) - 0.5508414184165571) < kSame);
}

TEST(a_poor_fish_bait_takes_a_quarter_off_the_fish_and_gives_the_items_the_fish_and_a_tenth)
{
    // The Robber Rig (flags 72) is a lure of power 1 over Crayfish: 50 + 30 - 1 = 79. In Ghelsba Outpost's group 18 it
    // also hooks Giant Catfish (4469, level 31, large, rarity 900): 80 - 7 - 5 for the small rod = 68, x 0.9 = 61.
    // Fish clamp(79 + 23) = 102, less floor(25.5) = 77; item 77 + floor(7.7) = 84, and with no item half of it, 42, goes
    // to nothing, 16 + floor(4) = 20: 77 / (77 + 21 + 62) of the casts, 79 / 140 of them Crayfish.
    const FishRow crayfish = FoundCrayfish(kNewAngler, FishFilter{kRobberRig, 0});
    CHECK(std::abs(HookIn(crayfish, kGhelsbaOutpost) - 77.0 / 160 * 79 / 140) < kSame);
}

TEST(lu_shangs_rod_and_ebisu_add_to_the_fish_weight_for_a_fish_well_under_your_skill)
{
    // At level 20 Lu Shang's (legendary, no size penalty) hooks Crayfish at 130 - floor(3 x 0.15), held to 120. 20 is
    // more than 7 + 7, so it adds 10 + 13 x (1 + 13 / 15) = 23: 143 / (143 + 21 + 22) in Ghelsba Outpost.
    const Angler twenty{kWestRonfaure, 0, 0, 0, 0, 0, 20, kFullMoon};
    CHECK(std::abs(HookIn(FoundCrayfish(twenty, FishFilter{0, kLuShang}), kGhelsbaOutpost) - 143.0 / 186) < kSame);
    // At level 100 Ebisu hooks it at 130 - floor(83 x 0.15) = 118, and adds 15 + 93 x (1 + 93 / 13) = 15 + 744, of
    // which the server keeps the low byte, 232: 367 / (367 + 21 + 22).
    const Angler hundred{kWestRonfaure, 0, 0, 0, 0, 0, 100, kFullMoon};
    CHECK(std::abs(HookIn(FoundCrayfish(hundred, FishFilter{0, kEbisu}), kGhelsbaOutpost) - 367.0 / 410) < kSame);
}
