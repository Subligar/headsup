#include "fish_pool.h"

#include "zones.h"

#include <algorithm>
#include <array>
#include <functional>
#include <string_view>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <tuple>
#include <utility>

namespace headsup
{
    namespace
    {
        struct FishAreaRow
        {
            uint16_t zone;
            uint8_t area, type, height, radius, difficulty; // difficulty: the zone's, which makes nothing likelier
            float x, y, z;
            uint16_t group, firstPoint, points;
        };
        struct AreaPoint
        {
            float x, z;
        };
        struct GroupFishRow
        {
            uint16_t group, item;
        };
        struct BaitRow
        {
            uint16_t bait;
            bool lure, shellfish, poor; // poor: BAITFLAG_POOR_FISH
            uint16_t firstAffinity, affinities;
        };
        struct AffinityRow
        {
            uint16_t item;
            uint8_t power;
        };
        struct FishMobRow
        {
            uint16_t zone;
            uint8_t area;
            bool nm, quest;
            uint16_t bait, altBait; // an NM's; 0 for any
            const char* name;
        };
        struct RodRow
        {
            uint16_t rod;
            uint8_t size;
            bool legendary;
            uint8_t maxRank;
            bool breakable;
            bool special; // nobody fishes with it: the Goldfish Basket and the Maze Monger rod
        };
#include "generated/fishing.inc"

        enum AreaType : uint8_t { kWholeZone, kCylinder, kPolygon };
        constexpr size_t kMinPolygonPoints = 3;
        // isInsidePoly's ray runs to this x and to z 0, not straight along x: the server's own quirk, kept.
        constexpr AreaPoint kRayEnd{10000.0f, 0.0f};
        // Phoenix never loads a fish's hour, moon and month patterns, so each takes pattern 0's modifiers:
        // floor(25 * (1.25 * 3 + 0.75 * 2 + 0.75) / 3).
        constexpr int kBaseHookChance = 50;
        constexpr int kBaitBonus[] = {0, 35, 65, 80}; // by the bait's power over the fish
        constexpr int kLureBonus[] = {0, 30, 60, 75};
        constexpr double kUnderSkillShare = 0.25, kOverSkillShare = 0.15;
        constexpr int kOverSkillSlack = 10;
        constexpr int kSmallerFishPenalty = 3, kLargerFishPenalty = 5;
        constexpr int kShellfishBonus = 50;
        constexpr int kFullRarity = 1000;
        constexpr int kMinHookChance = 20, kMaxHookChance = 120;
        constexpr int kSkillReach = 100; // a fish further above your skill than this never bites
        constexpr int kSkillUpRange = 10; // percentage points under the best skill-up that the list keeps
        constexpr int kItemChance = 100;
        constexpr uint16_t kOnlyWeight = 1;

        // fishingutils.cpp's FishingSkillup.
        constexpr int kSkillUpRoll = 90, kLuShangPenalty = 20, kOutsideCityBonus = 10, kLowSkill = 50, kLowSkillBonus = 20,
                      kLowSkillStep = 3, kMinSkillUp = 4, kBestGap = 11, kMaxGap = 50, kSkillTens = 10, kFullSkill = 100;
        constexpr int kPercent = 100;
        constexpr double kGapDeviation = 5.0, kBellHeight = 200.0;
        constexpr uint16_t kLuShang = 17386;

        // fishingutils.cpp's CalculateLoseChance, CalculateSnapChance and CalculateBreakChance, in its float math.
        constexpr int kTooBigLoss = 50, kTooSmallMost = 90, kLowSkillSlack = 7, kHopelessGap = 50;
        constexpr float kTooSmallPerLevel = 1.8f, kLowSkillShare = 0.8f;
        constexpr int kSnapPerRank = 19, kSnapMost = 55, kBreakPerRank = 10, kBreakMost = 20;
        constexpr int kSmallRodPenalty = 2, kOrdinaryRodSnapPenalty = 3, kOrdinaryRodBreakPenalty = 5;
        constexpr int kLegendaryRodRank = 1; // a legendary rod's against a legendary fish's snap and a large fish's break
        constexpr uint8_t kLargeFish = 1;
        constexpr uint16_t kHalcyonRod = 17015;

        // GetMoonPhase's tests in its order: the percents a phase takes and the direction it needs (none for either).
        struct FishingMoonSpan
        {
            uint8_t phase;
            int least, most;
            std::optional<MoonDirection> direction;
        };
        constexpr FishingMoonSpan kFishingMoonSpans[] = {{0, 0, 5, {}}, {0, 0, 10, MoonDirection::Waning}, {1, 7, 38, MoonDirection::Waxing},
            {2, 40, 55, MoonDirection::Waxing}, {3, 57, 88, MoonDirection::Waxing}, {4, 95, 100, {}}, {4, 90, 100, MoonDirection::Waxing},
            {5, 62, 93, MoonDirection::Waning}, {6, 45, 60, MoonDirection::Waning}, {7, 12, 42, MoonDirection::Waning}};
        constexpr uint8_t kNoFishingMoonSpan = 0; // GetMoonPhase's answer for a percent no span holds

        // FishingCheck's weight of each kind of catch, part of it by the moon (fishingutils.h's MOONPATTERN_4 for fish,
        // _2 for items, _3 for monsters, _5 for nothing), outside a city and in one.
        struct MoonWave
        {
            float rate, shift;
        };
        constexpr MoonWave kFishWave{0.90f, 3.14f}, kItemWave{1.75f, 3.30f}, kNothingWave{0.90f, 0.00f};
        constexpr float kWaveHalf = 0.5f; // a wave runs 0 to 1: half its cosine plus a half
        constexpr float kLastMoon = 7.0f; // MOONPATTERN_3 falls from 1 at the new moon to 0 at the waning crescent
        struct CatchWeights
        {
            int fishMoon, itemBase, itemMoon, mobBase, mobMoon, nothingBase, nothingMoon;
        };
        constexpr CatchWeights kOutsideWeights{25, 10, 15, 15, 15, 15, 20}, kCityWeights{15, 25, 20, 0, 0, 30, 15};
        constexpr int kMinFishWeight = 10, kMaxFishWeight = 120;
        constexpr int kLeastDifficultyDraw = 20, kDifficultyDraws = 10; // a zone's difficulty times 20 to 29, each as likely
        constexpr float kPoorFishCut = 0.25f, kPoorFishItems = 0.10f, kPoorFishNothing = 0.25f;
        constexpr int kEmptyKindShare = 2; // a kind with nothing to catch gives this share of its weight to nothing
        constexpr int kRodBonusGap = 7; // Lu Shang's and Ebisu add to the fish weight for a fish more than this under you
        constexpr int kLuShangBonus = 10, kLuShangStep = 15, kEbisuBonus = 15, kEbisuStep = 13;
        constexpr uint16_t kEbisu = 17011;

        template <typename Row, typename Key, typename Projection>
        std::span<const Row> RowsOf(std::span<const Row> rows, Key key, Projection by)
        {
            const auto found = std::ranges::equal_range(rows, key, {}, by);
            return {found.begin(), found.end()};
        }

        std::span<const FishAreaRow> AreasOf(uint16_t zone) { return RowsOf<FishAreaRow>(kFishAreas, zone, &FishAreaRow::zone); }

        bool WithinHeight(const FishAreaRow& area, float y)
        {
            const int half = area.height / 2;
            return y >= area.y - half && y <= area.y + half;
        }

        bool OnSegment(AreaPoint p, AreaPoint q, AreaPoint r)
        {
            return q.x <= std::max(p.x, r.x) && q.x >= std::min(p.x, r.x) && q.z <= std::max(p.z, r.z) && q.z >= std::min(p.z, r.z);
        }

        int Orientation(AreaPoint p, AreaPoint q, AreaPoint r)
        {
            // The server rounds the first difference only.
            const float value = std::round(q.z - p.z) * (r.x - q.x) - (q.x - p.x) * (r.z - q.z);
            return value == 0 ? 0 : value > 0 ? 1 : 2;
        }

        bool Intersect(AreaPoint p1, AreaPoint q1, AreaPoint p2, AreaPoint q2)
        {
            const int o1 = Orientation(p1, q1, p2), o2 = Orientation(p1, q1, q2), o3 = Orientation(p2, q2, p1),
                      o4 = Orientation(p2, q2, q1);
            return (o1 != o2 && o3 != o4) || (o1 == 0 && OnSegment(p1, p2, q1)) || (o2 == 0 && OnSegment(p1, q2, q1)) ||
                   (o3 == 0 && OnSegment(p2, p1, q2)) || (o4 == 0 && OnSegment(p2, q1, q2));
        }

        bool InsidePolygon(const FishAreaRow& area, AreaPoint p)
        {
            const std::span<const AreaPoint> points(kAreaPoints + area.firstPoint, area.points);
            if (points.size() < kMinPolygonPoints) return false;
            int crossings = 0;
            for (size_t i = 0; i < points.size(); ++i)
            {
                const AreaPoint a = points[i], b = points[(i + 1) % points.size()];
                if (!Intersect(a, b, p, kRayEnd)) continue;
                if (Orientation(a, p, b) == 0) return OnSegment(a, p, b);
                ++crossings;
            }
            return crossings % 2 == 1;
        }

        bool InsideCylinder(const FishAreaRow& area, AreaPoint p)
        {
            const float dx = std::abs(p.x - area.x), dz = std::abs(p.z - area.z), r = area.radius;
            if (dx > r || dz > r) return false;
            return dx + dz <= r || dx * dx + dz * dz <= r * r;
        }

        template <typename Row>
        const Row* ById(std::span<const Row> rows, uint16_t id, uint16_t Row::*key)
        {
            const auto found = RowsOf<Row>(rows, id, key);
            return found.empty() ? nullptr : &found.front();
        }

        int PowerOver(const BaitRow& bait, uint16_t item)
        {
            const std::span<const AffinityRow> all(kAffinities + bait.firstAffinity, bait.affinities);
            const AffinityRow* row = ById<AffinityRow>(all, item, &AffinityRow::item);
            return row == nullptr ? 0 : row->power;
        }

        // What an ordinary rod takes off the hook chance of a fish of another size.
        int HookPenalty(const FishRecord& fish, const RodRow& rod)
        {
            if (rod.legendary) return 0;
            return fish.size < rod.size ? kSmallerFishPenalty : rod.size < fish.size ? kLargerFishPenalty : 0;
        }

        // fishingutils.cpp's CalculateHookChance.
        int HookChance(const FishRecord& fish, const BaitRow& bait, int power, const RodRow* rod, int skill)
        {
            int chance = kBaseHookChance + (bait.lure ? kLureBonus : kBaitBonus)[power];
            if (fish.skill > skill) chance -= std::min(static_cast<int>(std::floor((fish.skill - skill) * kUnderSkillShare)), chance);
            if (skill - kOverSkillSlack > fish.skill)
                chance -= std::min(static_cast<int>(std::floor((skill - kOverSkillSlack - fish.skill) * kOverSkillShare)), chance);
            if (rod != nullptr) chance -= std::min(HookPenalty(fish, *rod), chance);
            if (bait.shellfish && fish.shellfish) chance += kShellfishBonus;
            if (fish.rarity < kFullRarity)
                chance = static_cast<int>(std::floor(static_cast<float>(chance) * (static_cast<float>(fish.rarity) / kFullRarity)));
            return std::clamp(chance, kMinHookChance, kMaxHookChance);
        }

        int LoseChance(const FishRecord& fish, const RodRow& rod, int skill)
        {
            int tooBig = 0, tooSmall = 0, lowSkill = 0;
            if (!rod.legendary && fish.size > rod.size && fish.ranking > rod.maxRank)
                tooBig = std::clamp(kTooBigLoss - (skill - fish.skill), 0, kTooBigLoss);
            else if (!rod.legendary && fish.size < rod.size)
                tooSmall = std::min(kTooSmallMost, static_cast<int>(std::floor(static_cast<float>(fish.skill) * kTooSmallPerLevel)));
            if (skill + kLowSkillSlack < fish.skill)
                lowSkill = skill + kHopelessGap <= fish.skill
                               ? kPercent
                               : static_cast<int>(std::floor(static_cast<float>(fish.skill - skill - kLowSkillSlack) * kLowSkillShare));
            return std::max({tooBig, tooSmall, lowSkill});
        }

        int SnapChance(const FishRecord& fish, const RodRow& rod)
        {
            int durability = rod.maxRank;
            if (!rod.legendary && fish.size > rod.size) durability -= kSmallRodPenalty;
            if (fish.legendary) durability += rod.legendary ? kLegendaryRodRank : -kOrdinaryRodSnapPenalty;
            return fish.ranking > durability ? std::min(kSnapMost, (fish.ranking - durability) * kSnapPerRank) : 0;
        }

        int BreakChance(const FishRecord& fish, const RodRow& rod)
        {
            if (!rod.breakable) return 0;
            int penalty = !rod.legendary && fish.size > rod.size ? kSmallRodPenalty : 0;
            if (!rod.legendary && fish.legendary) penalty = kOrdinaryRodBreakPenalty;
            const int limit = rod.maxRank + (rod.legendary && fish.size == kLargeFish ? kLegendaryRodRank : 0);
            return fish.ranking > limit ? std::min(kBreakMost, (fish.ranking - limit + penalty) * kBreakPerRank) : 0;
        }

        // The share of bites kept, in millionths: CalculateFishSense rolls each loss in turn.
        int Land(const FishRecord& fish, const RodRow& rod, int skill)
        {
            return (kPercent - LoseChance(fish, rod, skill)) * (kPercent - SnapChance(fish, rod)) * (kPercent - BreakChance(fish, rod));
        }

        // The most bites kept, then the better bite, then the higher max_rank, then the lower id.
        auto RodRank(const FishRecord& fish, const RodRow& rod, int skill)
        {
            return std::tuple{Land(fish, rod, skill), -HookPenalty(fish, rod), rod.maxRank, -static_cast<int>(rod.rod)};
        }

        // Every rod anyone fishes with that never snaps or breaks on the fish: best's first, then by RodRank.
        std::vector<uint16_t> SafeRods(const FishRecord& fish, int skill, std::span<const uint16_t> best)
        {
            std::vector<const RodRow*> safe;
            for (const RodRow& rod : kRods)
                if (!rod.special && SnapChance(fish, rod) == 0 && BreakChance(fish, rod) == 0) safe.push_back(&rod);
            std::ranges::sort(safe, std::greater{}, [&](const RodRow* rod) {
                return std::tuple{std::ranges::find(best, rod->rod) != best.end(), RodRank(fish, *rod, skill)};
            });
            std::vector<uint16_t> ids;
            for (const RodRow* rod : safe)
                ids.push_back(rod->rod);
            return ids;
        }

        bool IsCity(uint16_t zone)
        {
            const ZoneRecord* record = KnownZone(zone);
            return record != nullptr && record->city;
        }

        std::span<const GroupFishRow> GroupOf(const FishAreaRow& area)
        {
            return RowsOf<GroupFishRow>(kGroupFish, area.group, &GroupFishRow::group);
        }

        // Each catch of the areas once, by item.
        std::vector<uint16_t> CatchesOf(std::span<const FishAreaRow> areas)
        {
            std::vector<uint16_t> items;
            for (const FishAreaRow& area : areas)
                for (const GroupFishRow& row : GroupOf(area))
                    items.push_back(row.item);
            std::ranges::sort(items);
            items.erase(std::ranges::unique(items).begin(), items.end());
            return items;
        }

        // Not a quest's, and not behind a key item you lack.
        bool Catchable(const FishRecord& fish, FunctionRef<bool(uint16_t)> hasKeyItem)
        {
            return !fish.quest && (fish.keyItem == 0 || hasKeyItem(fish.keyItem));
        }

        // Every bait with power over the item, strongest first, then every lure the same way, each by id after.
        std::vector<FishBait> BaitsOf(uint16_t item)
        {
            std::vector<FishBait> baits;
            for (const BaitRow& bait : kBaits)
                if (const int power = PowerOver(bait, item); power > 0)
                    baits.push_back({bait.bait, static_cast<uint8_t>(power), bait.lure});
            std::ranges::stable_sort(baits, [](const FishBait& a, const FishBait& b) {
                return std::tuple{a.lure, b.power} < std::tuple{b.lure, a.power};
            });
            return baits;
        }

        void Add(std::vector<PoolEntry>& pool, uint16_t item, int weight)
        {
            if (std::ranges::find(pool, item, &PoolEntry::item) == pool.end())
                pool.push_back(PoolEntry{item, static_cast<uint16_t>(weight)});
        }

        // The catches a bait and rod can bring up, each weighed as the server picks among them.
        void Weigh(std::vector<PoolEntry>& pool, std::span<const uint16_t> items, const BaitRow& bait, const RodRow* rod,
            int skill, FunctionRef<bool(uint16_t)> hasKeyItem)
        {
            for (const uint16_t item : items)
            {
                const FishRecord& fish = *FishById(item);
                const bool keyed = fish.keyItem == 0 || hasKeyItem(fish.keyItem);
                if (fish.isItem)
                {
                    const int weight = kItemChance * fish.rarity / kFullRarity;
                    if ((fish.questOnly || keyed) && !fish.quest && weight > 0) Add(pool, item, weight);
                    continue;
                }
                const int power = PowerOver(bait, item);
                const bool reach = skill >= fish.skill || fish.skill - skill <= kSkillReach;
                if (power > 0 && reach && keyed) Add(pool, item, HookChance(fish, bait, power, rod, skill));
            }
        }

        float Wave(MoonWave wave, int moon) { return std::clamp(kWaveHalf * std::cos(wave.rate * moon + wave.shift) + kWaveHalf, 0.0f, 1.0f); }

        int Floor(float value) { return static_cast<int>(std::floor(value)); }

        // FishingCheck's bonus to the fish weight with Lu Shang's or Ebisu, for the fish it picked.
        int RodBonus(const FishRecord& fish, const RodRow* rod, int skill)
        {
            const bool luShang = rod != nullptr && rod->rod == kLuShang, ebisu = rod != nullptr && rod->rod == kEbisu;
            if (!(luShang || ebisu) || skill <= fish.skill + kRodBonusGap) return 0;
            const int gap = skill - fish.skill;
            const int times = 1 + gap / (luShang ? kLuShangStep : kEbisuStep);
            // The server keeps only the low byte of this part.
            return (luShang ? kLuShangBonus : kEbisuBonus) + static_cast<uint8_t>(gap * times / (fish.size + 1));
        }

        // FishingCheck's chance that a cast in the area hooks the fish: the fish weight's share of every kind's, times
        // the fish's share of the fish's hook chances. A hard zone's random part is averaged over its draws.
        double CastChance(const FishAreaRow& area, uint16_t item, const BaitRow& bait, const RodRow* rod, const Angler& angler,
            FunctionRef<bool(uint16_t)> hasKeyItem)
        {
            std::vector<PoolEntry> pool;
            Weigh(pool, CatchesOf({&area, 1}), bait, rod, angler.skill, hasKeyItem);
            const auto caught = std::ranges::find(pool, item, &PoolEntry::item);
            if (caught == pool.end()) return 0.0;
            int hooks = 0, mostHook = 0;
            bool anyItem = false;
            for (const PoolEntry& entry : pool)
            {
                if (FishById(entry.item)->isItem)
                {
                    anyItem = true;
                    continue;
                }
                hooks += entry.weight;
                mostHook = std::max<int>(mostHook, entry.weight);
            }
            // shortcut: NMs are left out, as whether one is up cannot be known.
            const bool anyMob = std::ranges::any_of(RowsOf<FishMobRow>(kFishMobs, area.zone, &FishMobRow::zone),
                [&](const FishMobRow& mob) { return !mob.nm && (mob.area == 0 || mob.area == area.area); });
            const CatchWeights& base = IsCity(area.zone) ? kCityWeights : kOutsideWeights;
            const int moon = angler.moon;
            const int fishWeight = std::clamp(mostHook + Floor(base.fishMoon * Wave(kFishWave, moon)), kMinFishWeight, kMaxFishWeight);
            const int itemWeight = base.itemBase + Floor(base.itemMoon * Wave(kItemWave, moon));
            const int mobWeight  = base.mobBase + Floor(base.mobMoon * std::clamp(1.0f - moon / kLastMoon, 0.0f, 1.0f));
            const int nothing    = base.nothingBase + Floor(base.nothingMoon * Wave(kNothingWave, moon));
            const int draws      = area.difficulty > 0 ? kDifficultyDraws : 1;
            double chance        = 0.0;
            for (int draw = 0; draw < draws; ++draw)
            {
                int fish = fishWeight, items = itemWeight, mob = mobWeight, none = nothing + area.difficulty * (kLeastDifficultyDraw + draw);
                if (bait.poor)
                {
                    fish -= Floor(fish * kPoorFishCut);
                    items = fish + Floor(fish * kPoorFishItems);
                    none += Floor(none * kPoorFishNothing);
                }
                fish += RodBonus(*FishById(item), rod, angler.skill);
                if (!anyItem) none += std::exchange(items, 0) / kEmptyKindShare;
                if (!anyMob) none += std::exchange(mob, 0) / kEmptyKindShare;
                chance += static_cast<double>(fish) / (fish + items + mob + none);
            }
            return chance / draws * caught->weight / hooks;
        }

        // The other fish among the catches that the bait has power over.
        int OthersAmong(std::span<const uint16_t> catches, uint16_t item, uint16_t bait)
        {
            const BaitRow& row = *ById<BaitRow>(kBaits, bait, &BaitRow::bait);
            return static_cast<int>(std::ranges::count_if(catches, [&](uint16_t other) {
                return other != item && !FishById(other)->isItem && PowerOver(row, other) > 0;
            }));
        }

        // The fewest others of any one area of the zones whose group holds the fish.
        int FewestOthers(std::span<const uint16_t> zones, uint16_t item, uint16_t bait)
        {
            int fewest = std::numeric_limits<int>::max();
            for (const uint16_t zone : zones)
                for (const FishAreaRow& area : AreasOf(zone))
                    if (const std::vector<uint16_t> catches = CatchesOf({&area, 1}); std::ranges::binary_search(catches, item))
                        fewest = std::min(fewest, OthersAmong(catches, item, bait));
            return fewest;
        }

        // Gives each zone the chance a cast there hooks the fish, on the row's bait and the rod, its best area's, and
        // moves to the front every zone tied for the most, the fewest other fish first.
        void BestZoneFirst(FishRow& row, uint16_t rod, const Angler& angler, FunctionRef<bool(uint16_t)> hasKeyItem)
        {
            const BaitRow& bait = *ById<BaitRow>(kBaits, row.baits.front().item, &BaitRow::bait);
            const RodRow* rodRow = ById<RodRow>(kRods, rod, &RodRow::rod);
            const auto score = [&](uint16_t zone) {
                std::pair best{0.0, std::numeric_limits<int>::min()};
                for (const FishAreaRow& area : AreasOf(zone))
                {
                    const std::vector<uint16_t> catches = CatchesOf({&area, 1});
                    if (!std::ranges::binary_search(catches, row.item)) continue;
                    const double chance = CastChance(area, row.item, bait, rodRow, angler, hasKeyItem);
                    if (chance > 0) best = std::max(best, std::pair{chance, -OthersAmong(catches, row.item, bait.bait)});
                }
                return best;
            };
            std::vector<std::pair<uint16_t, std::pair<double, int>>> scored;
            for (const uint16_t zone : row.zones) scored.emplace_back(zone, score(zone));
            const double best = std::ranges::max(scored, {}, [](const auto& z) { return z.second.first; }).second.first;
            const auto tied   = std::ranges::stable_partition(scored, [&](const auto& z) { return z.second.first == best; });
            std::ranges::stable_sort(scored.begin(), tied.begin(), std::ranges::greater{}, [](const auto& z) { return z.second.second; });
            row.zones.clear();
            row.hooks.clear();
            for (const auto& [zone, s] : scored)
            {
                row.zones.push_back(zone);
                row.hooks.push_back(s.first);
            }
        }

        std::vector<FishBait> Filtered(std::vector<FishBait> baits, FishFilter filter)
        {
            if (filter.bait != 0) std::erase_if(baits, [&](const FishBait& bait) { return bait.item != filter.bait; });
            return baits;
        }

        bool Lands(const FishRecord& fish, FishFilter filter, int skill)
        {
            return filter.rod == 0 || Land(fish, *ById<RodRow>(kRods, filter.rod, &RodRow::rod), skill) > 0;
        }

        std::vector<uint16_t> RodsFor(const FishRecord& fish, int skill, bool capped, std::span<const uint16_t> owned, FishFilter filter)
        {
            return filter.rod != 0 ? std::vector<uint16_t>{filter.rod} : BestRods(fish, skill, capped, owned);
        }

        struct FishZones
        {
            const FishRecord* fish;
            std::vector<uint16_t> zones; // by name
            std::vector<FishBait> baits;
        };
        // Every fish a bait hooks, by item, with the zones it is in. Where each fish is never changes: it is found once.
        const std::vector<FishZones>& Everywhere()
        {
            static const std::vector<FishZones> everywhere = [] {
                std::vector<FishZones> all;
                for (const FishRecord& fish : kFish)
                    if (std::vector<FishBait> baits = BaitsOf(fish.item); !fish.isItem && !baits.empty())
                        all.push_back({&fish, {}, std::move(baits)});
                for (size_t at = 0; at < std::size(kFishAreas); at += AreasOf(kFishAreas[at].zone).size())
                    for (const uint16_t item : CatchesOf(AreasOf(kFishAreas[at].zone)))
                        if (const auto fish = std::ranges::find(all, item, [](const FishZones& f) { return f.fish->item; }); fish != all.end())
                            fish->zones.push_back(kFishAreas[at].zone);
                for (FishZones& fish : all)
                    std::ranges::sort(fish.zones, {}, [](uint16_t zone) { return ZoneTitle(zone); });
                return all;
            }();
            return everywhere;
        }
    }

    const FishRecord* FishById(uint16_t item) { return ById<FishRecord>(kFish, item, &FishRecord::item); }

    uint8_t FishingMoon(int percent, MoonDirection direction)
    {
        const auto span = std::ranges::find_if(kFishingMoonSpans, [&](const FishingMoonSpan& s) {
            return percent >= s.least && percent <= s.most && (!s.direction || s.direction == direction);
        });
        return span == std::end(kFishingMoonSpans) ? kNoFishingMoonSpan : span->phase;
    }

    std::optional<uint8_t> FishingArea(uint16_t zone, float x, float y, float z)
    {
        const AreaPoint p{x, z};
        for (const FishAreaRow& area : AreasOf(zone))
            if (area.type == kWholeZone || (area.type == kCylinder && WithinHeight(area, y) && InsideCylinder(area, p)) ||
                (area.type == kPolygon && WithinHeight(area, y) && InsidePolygon(area, p)))
                return area.area;
        return std::nullopt;
    }

    std::vector<PoolEntry> CatchPool(const Angler& angler, FunctionRef<bool(uint16_t)> hasKeyItem)
    {
        std::vector<PoolEntry> pool;
        const std::span<const FishAreaRow> areas = AreasOf(angler.zone);
        const std::optional<uint8_t> here = FishingArea(angler.zone, angler.x, angler.y, angler.z);
        const BaitRow* bait = ById<BaitRow>(kBaits, angler.bait, &BaitRow::bait);
        if (bait == nullptr)
        {
            for (const uint16_t item : CatchesOf(areas))
                if (!FishById(item)->quest) Add(pool, item, kOnlyWeight);
        }
        else
        {
            // Outside every area, every area's catches, each weighed as anywhere.
            const std::vector<uint16_t> items = here ? CatchesOf(std::span(&*std::ranges::find(areas, *here, &FishAreaRow::area), 1))
                                                     : CatchesOf(areas);
            Weigh(pool, items, *bait, ById<RodRow>(kRods, angler.rod, &RodRow::rod), angler.skill, hasKeyItem);
        }
        std::ranges::sort(pool, {}, &PoolEntry::item);
        return pool;
    }

    int SkillUpChance(int fishLevel, int level, bool capped, uint16_t rod, bool city)
    {
        const int gap = fishLevel - level;
        if (capped || gap <= 0 || gap > kMaxGap) return 0;
        const double bell = std::exp(-0.5 * std::log(2.0 * std::numbers::pi) - std::log(kGapDeviation) -
                                     std::pow(gap - kBestGap, 2) / (2.0 * kGapDeviation * kGapDeviation));
        const int chance = std::max(kMinSkillUp,
            static_cast<int>(std::floor(bell * kBellHeight)) + (kFullSkill - level) / kSkillTens - level / kSkillTens);
        int roll = kSkillUpRoll;
        if (rod == kLuShang && level < kLowSkill) roll += kLuShangPenalty;
        if (!city) roll -= kOutsideCityBonus;
        if (level < kLowSkill) roll -= kLowSkillBonus - level / kLowSkillStep;
        return static_cast<int>(std::lround(std::min(1.0, static_cast<double>(chance) / roll) * kPercent));
    }


    std::vector<uint16_t> BaitIds()
    {
        std::vector<uint16_t> ids;
        for (const BaitRow& bait : kBaits)
            ids.push_back(bait.bait);
        return ids;
    }

    std::vector<uint16_t> RodIds()
    {
        std::vector<uint16_t> ids;
        for (const RodRow& rod : kRods)
            ids.push_back(rod.rod);
        return ids;
    }

    std::vector<FishRow> FishHere(const Angler& angler, bool capped, std::span<const uint16_t> ownedRods,
        FunctionRef<bool(uint16_t)> hasKeyItem, FishFilter filter)
    {
        std::span<const FishAreaRow> areas = AreasOf(angler.zone);
        if (const std::optional<uint8_t> here = FishingArea(angler.zone, angler.x, angler.y, angler.z))
            areas = {&*std::ranges::find(areas, *here, &FishAreaRow::area), 1};
        std::vector<FishRow> rows;
        const std::vector<uint16_t> catches = CatchesOf(areas);
        for (const uint16_t item : catches)
        {
            const FishRecord& fish = *FishById(item);
            if (!Catchable(fish, hasKeyItem)) continue;
            if (fish.isItem)
            {
                if (filter.bait == 0 && filter.rod == 0) rows.push_back({item, fish.skill, true, 0, fish.sell, {}, {}, {}, 0, {}, {}});
                continue;
            }
            std::vector<FishBait> baits = Filtered(BaitsOf(item), filter);
            if (baits.empty() || !Lands(fish, filter, angler.skill)) continue;
            const int others = OthersAmong(catches, item, baits.front().item);
            std::vector<uint16_t> rods = RodsFor(fish, angler.skill, capped, ownedRods, filter);
            std::vector<uint16_t> safe = SafeRods(fish, angler.skill, rods);
            rows.push_back({item, fish.skill, fish.skill - angler.skill <= kSkillReach,
                SkillUpChance(fish.skill, angler.skill, capped, angler.rod, IsCity(angler.zone)), fish.sell, {}, std::move(baits),
                std::move(rods), others, {}, std::move(safe)});
        }
        return rows;
    }

    std::vector<FishBait> BaitsShown(std::span<const FishBait> baits, FishBaits shown)
    {
        std::vector<FishBait> kept;
        std::array<size_t, 2> taken{}; // of the baits, and of the lures
        for (const FishBait& bait : baits)
        {
            // The first of its half is the strongest.
            const uint8_t strongest = std::ranges::find(baits, bait.lure, &FishBait::lure)->power;
            if (shown == FishBaits::All || (shown == FishBaits::Strongest && bait.power == strongest) ||
                (shown == FishBaits::Top3 && taken[bait.lure] < kTopBaits))
            {
                kept.push_back(bait);
                ++taken[bait.lure];
            }
        }
        return kept;
    }

    uint16_t BestBite(std::span<const FishBait> baits)
    {
        return std::ranges::max(baits, {}, [](const FishBait& bait) { return (bait.lure ? kLureBonus : kBaitBonus)[bait.power]; }).item;
    }

    std::vector<FishRow> SkillUpFish(const Angler& angler, bool capped, std::span<const uint16_t> ownedRods,
        FunctionRef<bool(uint16_t)> hasKeyItem, FishFilter filter)
    {
        std::vector<FishRow> rows;
        for (const FishZones& where : Everywhere())
        {
            if (!Catchable(*where.fish, hasKeyItem) || !Lands(*where.fish, filter, angler.skill)) continue;
            FishRow row{where.fish->item, where.fish->skill, true, 0, where.fish->sell, {}, Filtered(where.baits, filter), {}, 0, {}, {}};
            if (row.baits.empty()) continue;
            for (const uint16_t zone : where.zones)
            {
                const int chance = SkillUpChance(where.fish->skill, angler.skill, capped, angler.rod, IsCity(zone));
                if (chance > row.chance) row.zones.clear();
                if (chance >= row.chance) row.zones.push_back(zone);
                row.chance = std::max(row.chance, chance);
            }
            if (row.chance == 0) continue;
            std::ranges::stable_partition(row.zones, [&](uint16_t zone) { return zone == angler.zone; });
            BestZoneFirst(row, angler.rod, angler, hasKeyItem);
            rows.push_back(std::move(row));
        }
        if (rows.empty()) return rows;
        const int best = std::ranges::max(rows, {}, &FishRow::chance).chance;
        std::erase_if(rows, [&](const FishRow& row) { return row.chance < best - kSkillUpRange; });
        for (FishRow& row : rows)
        {
            row.others   = FewestOthers(row.zones, row.item, row.baits.front().item);
            row.rods     = RodsFor(*FishById(row.item), angler.skill, capped, ownedRods, filter);
            row.safeRods = SafeRods(*FishById(row.item), angler.skill, row.rods);
        }
        ScoreSkillUps(rows);
        return rows;
    }

    void ScoreSkillUps(std::vector<FishRow>& rows)
    {
        if (rows.empty()) return;
        // The user's weights: price and being alone on the bait only split close calls.
        constexpr double kSellWeight = 0.15, kAloneWeight = 0.10, kTopScore = 100.0;
        const double bestSell = std::ranges::max(rows, {}, &FishRow::sell).sell;
        const auto worth = [&](const FishRow& row) {
            const double sold  = bestSell > 0 ? row.sell / bestSell : 0.0;
            const double alone = 1.0 / (1 + row.others);
            return row.chance * row.hooks.front() * (1.0 + kSellWeight * sold + kAloneWeight * alone);
        };
        std::ranges::sort(rows, [&](const FishRow& a, const FishRow& b) {
            return std::pair{worth(a), b.item} > std::pair{worth(b), a.item};
        });
        const double best = worth(rows.front());
        for (FishRow& row : rows)
            row.score = best > 0 ? static_cast<int>(std::lround(kTopScore * worth(row) / best)) : 0;
    }

    void SortFish(std::vector<FishRow>& rows, std::span<const FishSortKey> keys)
    {
        const auto priced = [](const FishRow& row) { return row.ah && row.ah->sales > 0; };
        const auto value  = [&](const FishRow& row, FishColumn column) {
            switch (column)
            {
            case FishColumn::Level: return static_cast<int>(row.level);
            case FishColumn::Chance: return row.chance;
            case FishColumn::Sell: return static_cast<int>(row.sell);
            case FishColumn::Ah: return priced(row) ? static_cast<int>(row.ah->median) : 0;
            case FishColumn::Others: return row.others;
            }
            return 0;
        };
        std::ranges::stable_sort(rows, [&](const FishRow& a, const FishRow& b) {
            for (const FishSortKey& key : keys)
            {
                const bool fishOnly = key.column == FishColumn::Level || key.column == FishColumn::Others;
                if (fishOnly && a.baits.empty() != b.baits.empty()) return b.baits.empty();
                if (key.column == FishColumn::Ah && priced(a) != priced(b)) return priced(a);
                const int x = value(a, key.column), y = value(b, key.column);
                if (x != y) return Ascending(key) ? x < y : x > y;
            }
            return false;
        });
    }

    std::vector<FishRow> FindFish(const Angler& angler, bool capped, std::span<const uint16_t> ownedRods,
        FunctionRef<bool(uint16_t)> matches, FishFilter filter)
    {
        std::vector<FishRow> rows;
        for (const FishZones& where : Everywhere())
        {
            const FishRecord& fish = *where.fish;
            if (where.zones.empty() || !matches(fish.item) || !Lands(fish, filter, angler.skill)) continue;
            std::vector<FishBait> baits = Filtered(where.baits, filter);
            if (baits.empty()) continue;
            const int others = FewestOthers(where.zones, fish.item, baits.front().item);
            FishRow row{fish.item, fish.skill, fish.skill - angler.skill <= kSkillReach, 0, fish.sell, where.zones,
                std::move(baits), RodsFor(fish, angler.skill, capped, ownedRods, filter), others, {}, {}};
            row.safeRods = SafeRods(fish, angler.skill, row.rods);
            for (const uint16_t zone : where.zones)
                row.chance = std::max(row.chance, SkillUpChance(fish.skill, angler.skill, capped, angler.rod, IsCity(zone)));
            std::ranges::stable_partition(row.zones, [&](uint16_t zone) { return zone == angler.zone; });
            // shortcut: a search has no key items to hand, so a fish behind one weighs as if you held it.
            BestZoneFirst(row, row.rods.empty() ? angler.rod : row.rods.front(), angler, [](uint16_t) { return true; });
            rows.push_back(std::move(row));
        }
        return rows;
    }

    std::vector<uint16_t> BestRods(const FishRecord& fish, int skill, bool capped, std::span<const uint16_t> ownedRods)
    {
        const auto rank = [&](const RodRow& rod) { return RodRank(fish, rod, skill); };
        const RodRow& halcyon = *ById<RodRow>(kRods, kHalcyonRod, &RodRow::rod);
        const RodRow* best    = nullptr;
        for (const RodRow& rod : kRods)
            if (!rod.legendary && !rod.special && Land(fish, rod, skill) > Land(fish, halcyon, skill) &&
                (best == nullptr || rank(rod) > rank(*best)))
                best = &rod;
        if (best == nullptr) best = &halcyon;
        // A city changes the skill-up roll alike for every rod.
        const int chance          = SkillUpChance(fish.skill, skill, capped, best->rod, false);
        const RodRow* legendary   = nullptr;
        for (const uint16_t owned : ownedRods)
            if (const RodRow* rod = ById<RodRow>(kRods, owned, &RodRow::rod);
                rod != nullptr && rod->legendary && Land(fish, *rod, skill) >= Land(fish, *best, skill) &&
                SkillUpChance(fish.skill, skill, capped, owned, false) >= chance && (legendary == nullptr || rank(*rod) > rank(*legendary)))
                legendary = rod;
        if (legendary == nullptr) return {best->rod};
        return {legendary->rod, best->rod};
    }

    bool IsLegendaryRod(uint16_t item)
    {
        const RodRow* rod = ById<RodRow>(kRods, item, &RodRow::rod);
        return rod != nullptr && rod->legendary;
    }

    std::vector<HookOdds> HookedOdds(std::span<const PoolEntry> pool, FishSize size, const Angler& angler, bool capped)
    {
        std::vector<HookOdds> odds;
        if (size == FishSize::Monster || ById<BaitRow>(kBaits, angler.bait, &BaitRow::bait) == nullptr) return odds;
        const bool items = size == FishSize::Item;
        const uint8_t wanted = static_cast<uint8_t>(size == FishSize::Large);
        const ZoneRecord* zone = KnownZone(angler.zone);
        const bool city = zone != nullptr && zone->city;
        int total = 0;
        for (const PoolEntry& entry : pool)
        {
            const FishRecord* fish = FishById(entry.item);
            if (fish == nullptr || fish->isItem != items || (!items && fish->size != wanted)) continue;
            total += entry.weight;
            odds.push_back(HookOdds{entry.item, entry.weight,
                items ? std::nullopt : std::optional(SkillUpChance(fish->skill, angler.skill, capped, angler.rod, city))});
        }
        for (HookOdds& row : odds)
            row.odds = static_cast<int>(std::lround(static_cast<double>(row.odds) * kPercent / total));
        std::ranges::sort(odds, [](const HookOdds& a, const HookOdds& b) { return a.odds != b.odds ? a.odds > b.odds : a.item < b.item; });
        return odds;
    }

    std::vector<FishMonster> MonstersHere(const Angler& angler)
    {
        const std::optional<uint8_t> here = FishingArea(angler.zone, angler.x, angler.y, angler.z);
        std::vector<FishMonster> monsters;
        for (const FishMobRow& mob : RowsOf<FishMobRow>(kFishMobs, angler.zone, &FishMobRow::zone))
        {
            const bool inArea = !here || mob.area == 0 || mob.area == *here;
            const bool onBait = mob.bait == 0 || mob.bait == angler.bait || (mob.altBait != 0 && mob.altBait == angler.bait);
            const bool seen = std::ranges::any_of(monsters, [&](const FishMonster& m) { return std::string_view(m.name) == mob.name; });
            if (inArea && (!mob.nm || onBait) && !seen) monsters.push_back(FishMonster{mob.name, mob.nm, mob.quest});
        }
        std::ranges::sort(monsters, [](const FishMonster& a, const FishMonster& b) {
            return a.nm != b.nm ? !a.nm : std::string_view(a.name) < std::string_view(b.name);
        });
        return monsters;
    }
}
