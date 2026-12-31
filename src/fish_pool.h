#pragma once

#include "bar_types.h"
#include "fish_catch.h"
#include "function_ref.h"
#include "magic_chance.h"
#include "vanadiel.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace headsup
{
    // What fishing can hand out, as Phoenix's server loads it.
    struct FishRecord
    {
        uint16_t item;
        uint8_t skill, size;
        bool isItem, legendary, shellfish, quest, questOnly;
        uint16_t rarity, keyItem;
        uint16_t sell; // what NPCs pay at standard fame; 0 for a catch they refuse
        uint8_t ranking; // how hard it pulls against a rod's max_rank
    };
    // Nothing for what no fishing hands out.
    const FishRecord* FishById(uint16_t item);

    constexpr int kRodSlot = kRangedSlot, kBaitSlot = 3; // equipment slots
    constexpr uint16_t kMoatCarp = 4401;

    // Where and with what you fish. x, y, z are the server's: y is height (the client keeps height in Z).
    struct Angler
    {
        uint16_t zone = 0;
        float x = 0, y = 0, z = 0;
        uint16_t rod = 0, bait = 0;
        int skill = 0;
        uint8_t moon = 0; // FishingMoon's phase
    };
    // fishingutils.cpp's GetMoonPhase: the moon's eight phases the server weighs a cast by, 0 new to 7 waning crescent.
    uint8_t FishingMoon(int percent, MoonDirection direction);
    struct PoolEntry
    {
        uint16_t item;
        uint16_t weight;
        bool operator==(const PoolEntry&) const = default;
    };

    // The area of the zone a point is in, as the server's GetFishingArea picks it; none outside every area.
    std::optional<uint8_t> FishingArea(uint16_t zone, float x, float y, float z);
    // What the spot can give with that bait, sorted by item: fish by hook chance, items by rarity. When the area or
    // the bait is not known, every catch of the zone at weight 1. Empty for a zone with no fishing.
    std::vector<PoolEntry> CatchPool(const Angler& angler, FunctionRef<bool(uint16_t)> hasKeyItem);

    struct FishBait
    {
        uint16_t item;
        uint8_t power; // over the fish, 1 to 3
        bool lure = false;
        bool operator==(const FishBait&) const = default;
    };
    // An item's prices from the last auction house price history you looked at, ready to show: its median, lowest and
    // highest sale and its sales a day, each a fish's when they came from stacks, and when it was checked as the
    // auction house window writes a date and time.
    struct ItemPrice
    {
        uint32_t median = 0, low = 0, high = 0, sales = 0;
        double perDay   = 0.0;
        bool fromStacks = false;
        std::string checked;
        bool operator==(const ItemPrice&) const = default;
    };
    // An item's ItemPrice; nothing for one never looked at.
    using PriceLookupFn = std::optional<ItemPrice> (*)(uint16_t item);

    // A catch: a fish out of reach while it is too far above your skill to bite, its skill-up chance, its baits
    // strongest first then its lures strongest first, each by id after, and its best rods (BestRods). An item has no
    // baits, rods or chance.
    struct FishRow
    {
        uint16_t item;
        uint8_t level;
        bool reach = true;
        int chance = 0;
        uint16_t sell = 0;
        std::vector<uint16_t> zones; // yours first, then by name
        std::vector<FishBait> baits;
        std::vector<uint16_t> rods;
        int others = 0; // the other fish its first bait hooks where it is: the fewest of any one area it is listed in
        std::vector<double> hooks; // beside zones: the chance a cast there hooks it, on its bait and rod at the moon; tied best first
        std::vector<uint16_t> safeRods; // every rod that never snaps or breaks on it, rods' first, then the most bites kept
        int score = 0; // a skill-up's worth, 0 to 100 against the best of its list (ScoreSkillUps)
        std::optional<ItemPrice> ah{}; // the pop-out's, while it has a PriceLookupFn
        bool operator==(const FishRow&) const = default;
    };
    // A Fishing widget's Bait and Rod: only the fish that bait hooks and that rod lands at your skill, each shown as
    // the fish's only bait and rod. 0 for Any.
    struct FishFilter
    {
        uint16_t bait = 0, rod = 0;
    };
    // Every bait and lure, and every rod, by id.
    std::vector<uint16_t> BaitIds();
    std::vector<uint16_t> RodIds();
    // The catches of the area you stand in, or of every area of the zone outside them all, by item: never a quest's,
    // one behind a key item only while you hold it, and no fish that no bait hooks. No zones.
    std::vector<FishRow> FishHere(const Angler& angler, bool capped, std::span<const uint16_t> ownedRods,
        FunctionRef<bool(uint16_t)> hasKeyItem, FishFilter filter = {});
    constexpr size_t kTopBaits = 3;
    // The baits and lures the Fishing widget's Baits setting lists: every one, those tied at the strongest, or the
    // first few, of the baits and of the lures each.
    std::vector<FishBait> BaitsShown(std::span<const FishBait> baits, FishBaits shown);
    // The bait or lure that hooks the fish most often: a lure adds a little less than a bait of its power, so it wins
    // only with more power than every bait.
    uint16_t BestBite(std::span<const FishBait> baits);

    // Every fish a bait hooks, from every zone, whose best skill-up chance is within kSkillUpRange points of the best
    // fish's, the highest chance first, then the highest price, then by item. Its zones are those that give the
    // chance; its rods as Fish in Current Zone's.
    std::vector<FishRow> SkillUpFish(const Angler& angler, bool capped, std::span<const uint16_t> ownedRods,
        FunctionRef<bool(uint16_t)> hasKeyItem, FishFilter filter = {});
    // Every fish a bait hooks in some zone that matches, by item, with its best chance and every zone it is in. A
    // fish behind a key item is found whether you hold it or not.
    std::vector<FishRow> FindFish(const Angler& angler, bool capped, std::span<const uint16_t> ownedRods,
        FunctionRef<bool(uint16_t)> matches, FishFilter filter = {});

    // The rows by each key in turn, a later one breaking the ties of those before it, and their order before where
    // all tie. An item, with no level or others, goes after every fish by those either way, and a row with no
    // auction sales after every priced one by its price.
    void SortFish(std::vector<FishRow>& rows, std::span<const FishSortKey> keys);
    // Scores skill-ups by their chance times the share of bites they are in their best zone, a little more for a better
    // price and fewer other fish on the bait, and sorts them best first, the item lowest first.
    void ScoreSkillUps(std::vector<FishRow>& rows);
    // Whether the key puts the smallest value first.
    constexpr bool Ascending(FishSortKey key)
    {
        return (key.column == FishColumn::Level || key.column == FishColumn::Others) != key.flipped;
    }

    // The rods to fish for it with at your level: the Halcyon Rod, unless an ordinary rod keeps more of its bites
    // (not lost, snapped or broken, as the server rolls them); then the one keeping most. Before it, the best
    // legendary rod you own that keeps as many and does not lower your skill-up chance.
    std::vector<uint16_t> BestRods(const FishRecord& fish, int skill, bool capped, std::span<const uint16_t> ownedRods);
    bool IsLegendaryRod(uint16_t item);

    // The percent chance a fish caught to the bag raises your fishing skill, as the server's FishingSkillup rolls it:
    // level is your real skill's whole level, with no gear in it. 0 when it cannot.
    int SkillUpChance(int fishLevel, int level, bool capped, uint16_t rod, bool city);

    // What a bite of that size could be, as the server picks a catch by its weight and the bite tells only its kind:
    // each fish or item of that kind in the pool, its share of their weights and a fish's skill-up chance, likeliest
    // first. Empty for a monster (MonstersHere) or with no bait known.
    struct HookOdds
    {
        uint16_t item;
        int odds;                    // percent
        std::optional<int> skillUp;  // percent; none for an item, which never raises skill
        bool operator==(const HookOdds&) const = default;
    };
    // shortcut: Lu Shang's and Ebisu's bonus to a fish well under your skill is left out; add it if odds look off with them.
    std::vector<HookOdds> HookedOdds(std::span<const PoolEntry> pool, FishSize size, const Angler& angler, bool capped);
    // The monsters a monster bite could be where you fish, as the server's mob pool takes them: every one of your area
    // (every area's outside them), and an NM only on its bait. The usual first, then the NMs, each by name. The server
    // also leaves out one already up, which HeadsUp cannot see.
    struct FishMonster
    {
        const char* name;
        bool nm, quest;
    };
    std::vector<FishMonster> MonstersHere(const Angler& angler);
}
