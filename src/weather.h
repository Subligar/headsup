#pragma once

#include "generated/mobflags.h" // Element
#include "vanadiel.h"
#include "zones.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace headsup
{
    // Phoenix's xi::Weather (data/enums/weather.yaml).
    enum class Weather : uint8_t
    {
        None, Sunshine, Clouds, Fog, HotSpell, HeatWave, Rain, Squall, DustStorm, SandStorm, Wind, Gales, Snow,
        Blizzards, Thunder, Thunderstorms, Auroras, StellarGlare, Gloom, Darkness,
    };
    constexpr int kWeatherCount = static_cast<int>(Weather::Darkness) + 1;
    // Weather repeats every 2160 Vana'diel days.
    constexpr uint32_t kCycleMinutes = 2160 * kVanaMinutesPerDay;

    // A pool's weather (Phoenix's data/weather.yaml): it lasts duration plus a roll under span, in Vana'diel minutes,
    // follows only the weathers after has a bit for, and its weights are the pool's days rows of times values.
    struct PooledWeather
    {
        Weather weather;
        uint16_t duration, span;
        uint32_t after;
        std::span<const uint8_t> weights;
    };
    // A zone's weather pool: where its cycle starts along the rolls all pools share, its first weather, and its
    // weathers in order.
    struct WeatherPool
    {
        const char* name;
        uint32_t firstRoll;
        Weather initial;
        uint16_t days, times;
        std::span<const PooledWeather> weathers;
    };
    // A roll's three random numbers.
    struct WeatherRoll
    {
        uint32_t weather = 0, duration = 0, fade = 0;
    };
    struct CycleWeather
    {
        uint32_t start  = 0; // the minute of the cycle it starts
        Weather weather = Weather::None;
        bool operator==(const CycleWeather&) const = default;
    };
    struct TimedWeather
    {
        Weather weather = Weather::None;
        int64_t startMs = 0; // Unix
        bool operator==(const TimedWeather&) const = default;
    };

    std::optional<Weather> WeatherFromId(uint32_t id);
    const char* WeatherName(Weather weather);
    std::optional<Element> WeatherElement(Weather weather);
    bool IsDoubleWeather(Weather weather);
    const WeatherPool* WeatherPoolNamed(std::string_view name);
    // nullptr for a zone without one.
    const WeatherPool* PoolOf(const ZoneRecord& zone);
    // The numbers of Phoenix's WeatherStream, retail's.
    WeatherRoll RollAt(uint32_t index);
    // How likely each of the pool's weathers is at a minute of the cycle.
    std::vector<uint64_t> WeightsAt(const WeatherPool& pool, uint32_t minute);
    Weather PickWeather(const WeatherPool& pool, uint32_t minute, Weather previous, uint32_t number);
    // Every roll of the pool's cycle.
    std::vector<CycleWeather> RollCycle(const WeatherPool& pool);
    // The rolls players see: none that repeats the weather before it, and not the cycle's last.
    std::vector<CycleWeather> SeenChanges(const std::vector<CycleWeather>& rolls);
    CycleWeather ChangeAt(const std::vector<CycleWeather>& changes, uint32_t minute);
    // The minute of the cycle at a Unix time, by retail's clock for weather, which a float makes a little slower than
    // Vana'diel's: its minute is 2.4000001 Earth seconds.
    uint32_t CycleMinute(int64_t unixMs);
    // The Unix time that clock's minute starts, counting minutes from the Vana'diel epoch.
    int64_t WeatherMinuteMs(int64_t minute);
    // The zone's weather at fromMs, starting then, and each change before toMs; empty without a pool.
    std::vector<TimedWeather> WeatherBetween(const ZoneRecord& zone, int64_t fromMs, int64_t toMs);
}
