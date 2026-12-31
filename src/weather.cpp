#include "weather.h"

#include "vanadiel.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <numeric>
#include <random>
#include <ratio>

namespace headsup
{
    namespace
    {
#include "generated/weather.inc"

        const char* const kNames[kWeatherCount] = {"Clear", "Sunshine", "Clouds", "Fog", "Hot Spell", "Heat Wave",
            "Rain", "Squall", "Dust Storm", "Sand Storm", "Wind", "Gales", "Snow", "Blizzards", "Thunder",
            "Thunderstorms", "Auroras", "Stellar Glare", "Gloom", "Darkness"};
        // From Hot Spell on, the weathers pair up by element, the single one first (zoneutils.cpp GetWeatherElement).
        constexpr Element kPairElements[] = {Element::Fire, Element::Water, Element::Earth, Element::Wind, Element::Ice,
            Element::Lightning, Element::Light, Element::Dark};
        constexpr int kFirstElemental = static_cast<int>(Weather::HotSpell);
        constexpr uint32_t kRetailSeed    = 4357;
        constexpr uint32_t kSeedStep      = 69069; // the 1999 mt19937's own seeding
        constexpr uint32_t kHighHalf      = 0xFFFF0000;
        constexpr int kHalfBits           = 16;
        constexpr size_t kNumbersPerRoll  = 3;
        // A weather under 10/256 of the minute's weights is left out.
        constexpr uint64_t kLeastShare = 10, kShareOf = 256;
        constexpr uint64_t kPickRange  = 100000; // a roll's number picks by its remainder of this
        // Retail keeps the 2.4-second Vana'diel minute as a float, which is slightly longer.
        using WeatherMinutes = std::chrono::duration<int64_t, std::ratio<5033165, 2097152>>;

        // Retail's mt19937 is the 1999 one, which starts from a seed its own way.
        struct Seed1999
        {
            using result_type = uint32_t;
            uint32_t value = kRetailSeed;

            template <class Iterator>
            void generate(Iterator first, Iterator last)
            {
                for (; first != last; ++first)
                {
                    const uint32_t high = value & kHighHalf;
                    value               = kSeedStep * value + 1;
                    *first              = high | value >> kHalfBits;
                    value               = kSeedStep * value + 1;
                }
            }
        };

        // The two of a table's entries, spread evenly over a length, either side of a position, and how much each
        // counts.
        struct Between
        {
            uint32_t left = 0, right = 0;
            uint64_t leftShare = 0, rightShare = 0;
        };
        Between BetweenOf(uint32_t position, uint32_t length, uint32_t entries)
        {
            const uint32_t spacing = length / entries, left = position / spacing;
            return {left, (left + 1) % entries, spacing - position % spacing, position % spacing};
        }

        int64_t MinuteOf(int64_t unixMs)
        {
            return std::chrono::floor<WeatherMinutes>(std::chrono::milliseconds(unixMs - kVanaEpochUnixMs)).count();
        }

        // Each pool's seen changes, rolled the first time they are asked for.
        const std::vector<CycleWeather>& ScheduleOf(const WeatherPool& pool)
        {
            static std::vector<CycleWeather> schedules[std::size(kWeatherPools)];
            std::vector<CycleWeather>& schedule = schedules[&pool - kWeatherPools];
            if (schedule.empty()) schedule = SeenChanges(RollCycle(pool));
            return schedule;
        }
    }

    std::optional<Weather> WeatherFromId(uint32_t id)
    {
        if (id >= static_cast<uint32_t>(kWeatherCount)) return std::nullopt;
        return static_cast<Weather>(id);
    }

    const char* WeatherName(Weather weather)
    {
        return kNames[std::clamp(static_cast<int>(weather), 0, kWeatherCount - 1)];
    }

    std::optional<Element> WeatherElement(Weather weather)
    {
        const int id = static_cast<int>(weather);
        if (id < kFirstElemental || id >= kWeatherCount) return std::nullopt;
        return kPairElements[(id - kFirstElemental) / 2];
    }

    bool IsDoubleWeather(Weather weather)
    {
        const int id = static_cast<int>(weather);
        return id >= kFirstElemental && id < kWeatherCount && (id - kFirstElemental) % 2 == 1;
    }

    const WeatherPool* WeatherPoolNamed(std::string_view name)
    {
        const auto pool = std::ranges::find(kWeatherPools, name, [](const WeatherPool& p) { return std::string_view(p.name); });
        return pool == std::end(kWeatherPools) ? nullptr : pool;
    }

    const WeatherPool* PoolOf(const ZoneRecord& zone)
    {
        return zone.pool < std::size(kWeatherPools) ? &kWeatherPools[zone.pool] : nullptr;
    }

    WeatherRoll RollAt(uint32_t index)
    {
        static std::mt19937 generator = [] {
            Seed1999 seed;
            return std::mt19937(seed);
        }();
        static std::vector<uint32_t> numbers;
        const size_t first = index * kNumbersPerRoll;
        while (numbers.size() < first + kNumbersPerRoll)
            numbers.push_back(generator());
        return {numbers[first], numbers[first + 1], numbers[first + 2]};
    }

    std::vector<uint64_t> WeightsAt(const WeatherPool& pool, uint32_t minute)
    {
        const Between row    = BetweenOf(minute / kVanaMinutesPerDay % kVanaDaysPerYear, kVanaDaysPerYear, pool.days);
        const Between column = BetweenOf(minute % kVanaMinutesPerDay, kVanaMinutesPerDay, pool.times);
        std::vector<uint64_t> weights;
        weights.reserve(pool.weathers.size());
        for (const PooledWeather& w : pool.weathers)
        {
            const auto blend = [&](uint32_t r) {
                const uint8_t* values = &w.weights[r * pool.times];
                return values[column.left] * column.leftShare + values[column.right] * column.rightShare;
            };
            weights.push_back(blend(row.left) * row.leftShare + blend(row.right) * row.rightShare);
        }
        return weights;
    }

    Weather PickWeather(const WeatherPool& pool, uint32_t minute, Weather previous, uint32_t number)
    {
        std::vector<uint64_t> weights = WeightsAt(pool, minute);
        const uint64_t total = std::accumulate(weights.begin(), weights.end(), uint64_t{0});
        for (uint64_t& weight : weights)
            if (weight * kShareOf < total * kLeastShare) weight = 0;
        // Only once the unlikely ones are out: the smaller total would otherwise let unlikely weather through.
        for (size_t i = 0; i < weights.size(); ++i)
            if ((pool.weathers[i].after >> static_cast<uint32_t>(previous) & 1) == 0) weights[i] = 0;
        const uint64_t remaining = std::accumulate(weights.begin(), weights.end(), uint64_t{0});
        const uint64_t share     = number % kPickRange;
        uint64_t reached         = 0;
        for (size_t i = 0; i < weights.size(); ++i)
        {
            reached += weights[i];
            if (share * remaining < reached * kPickRange) return pool.weathers[i].weather;
        }
        return pool.weathers.back().weather;
    }

    std::vector<CycleWeather> RollCycle(const WeatherPool& pool)
    {
        std::vector<CycleWeather> rolls;
        const PooledWeather* current = &*std::ranges::find(pool.weathers, pool.initial, &PooledWeather::weather);
        for (uint32_t index = pool.firstRoll, minute = 0; minute < kCycleMinutes; ++index)
        {
            const WeatherRoll roll = RollAt(index);
            if (minute > 0)
                current = &*std::ranges::find(pool.weathers, PickWeather(pool, minute, current->weather, roll.weather),
                    &PooledWeather::weather);
            rolls.push_back({minute, current->weather});
            minute += current->duration + roll.duration % current->span;
        }
        return rolls;
    }

    std::vector<CycleWeather> SeenChanges(const std::vector<CycleWeather>& rolls)
    {
        std::vector<CycleWeather> changes;
        std::ranges::unique_copy(rolls, std::back_inserter(changes), {}, &CycleWeather::weather);
        // Retail never shows the last: the one before it stays until the next cycle.
        if (changes.size() > 1) changes.pop_back();
        changes.shrink_to_fit();
        return changes;
    }

    CycleWeather ChangeAt(const std::vector<CycleWeather>& changes, uint32_t minute)
    {
        return *std::prev(std::ranges::upper_bound(changes, minute, {}, &CycleWeather::start));
    }

    uint32_t CycleMinute(int64_t unixMs)
    {
        const int64_t cycle = kCycleMinutes;
        return static_cast<uint32_t>((MinuteOf(unixMs) % cycle + cycle) % cycle);
    }

    int64_t WeatherMinuteMs(int64_t minute)
    {
        return kVanaEpochUnixMs + std::chrono::ceil<std::chrono::milliseconds>(WeatherMinutes(minute)).count();
    }

    std::vector<TimedWeather> WeatherBetween(const ZoneRecord& zone, int64_t fromMs, int64_t toMs)
    {
        const WeatherPool* pool = PoolOf(zone);
        if (pool == nullptr) return {};
        const std::vector<CycleWeather>& changes = ScheduleOf(*pool);
        const uint32_t at  = CycleMinute(fromMs);
        int64_t cycleStart = MinuteOf(fromMs) - at;
        auto next          = std::ranges::upper_bound(changes, at, {}, &CycleWeather::start);
        std::vector<TimedWeather> out{{std::prev(next)->weather, fromMs}};
        for (;; ++next)
        {
            if (next == changes.end())
            {
                cycleStart += kCycleMinutes;
                next = changes.begin();
            }
            const int64_t startMs = WeatherMinuteMs(cycleStart + next->start);
            if (startMs >= toMs) break;
            if (next->weather != out.back().weather) out.push_back({next->weather, startMs});
        }
        return out;
    }
}
