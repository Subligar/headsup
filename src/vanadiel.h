#pragma once

#include "generated/mobflags.h" // Element

#include <cstdint>
#include <span>

namespace headsup
{
    // Phoenix's clock (earth_time.h, vanadiel_clock.h): Vana'diel began at Unix 1009810800, as 886/01/01 00:00, a
    // Firesday, and runs 25 times faster than Earth.
    constexpr int64_t kVanaEpochUnixMs = 1009810800000LL;
    constexpr int kVanaDaysPerWeek     = 8;
    constexpr int64_t kVanaSpeed       = 25;
    constexpr int kVanaHoursPerDay     = 24;
    constexpr int kVanaMinutesPerDay   = 1440;
    constexpr int kVanaDaysPerYear     = 360;
    constexpr double kEarthSecondsPerVanaDay = 86400.0 / kVanaSpeed;
    constexpr double kMsPerEarthSecond       = 1000.0;

    enum class MoonDirection : uint8_t
    {
        None, // exactly full or new
        Waning,
        Waxing,
    };

    enum class Season : uint8_t
    {
        Winter,
        Spring,
        Summer,
        Fall,
    };

    struct VanaTime
    {
        uint32_t day = 0; // days since the epoch, as Phoenix's count_days has them
        int year = 0, month = 0, dayOfMonth = 0, hour = 0, minute = 0;
        int weekday = 0; // 0 Firesday to 7 Darksday
        int moonPercent = 0;
        MoonDirection moonDirection = MoonDirection::None;
    };

    VanaTime VanaAt(int64_t unixMs);
    const char* WeekdayName(int weekday);
    Element WeekdayElement(int weekday);
    // Phoenix's phase names (scripts/utils/common.lua with the names /time prints).
    const char* MoonPhaseName(int percent, MoonDirection direction);
    // The eight phase names in the order they come, from Full Moon.
    std::span<const char* const> MoonPhases();
    // Whether the moon is in a stretch of its cycle today, and the Earth seconds until that next changes.
    struct MoonSpan
    {
        bool now = false;
        double changeIn = 0.0;
    };
    MoonSpan PhaseSpan(int64_t unixMs, const char* phase);
    // The moon's part of when chocobos dig elemental ores.
    MoonSpan OreMoon(int64_t unixMs);
    // Earth seconds until the next Vana'diel midnight.
    double SecondsToNextDay(int64_t unixMs);
    // Earth seconds until the moon's phase name next changes.
    double SecondsToNextPhase(int64_t unixMs);
    // The game names no season: each month's is the one whose curve in Phoenix's fishing (fishingutils.h) is strongest.
    Season SeasonOf(int month);
    const char* SeasonName(Season season);
    Season NextSeason(Season season);
    // Earth seconds until the next season starts.
    double SecondsToNextSeason(int64_t unixMs);
    // Earth seconds until the Vana'diel day starts, less than 0 once it has.
    double SecondsToDay(int64_t unixMs, uint32_t day);
    // The Unix time the Vana'diel day starts.
    int64_t DayStartMs(uint32_t day);
}
