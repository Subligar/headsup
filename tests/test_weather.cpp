#include "test.h"
#include "weather.h"
#include "vanadiel.h"
#include "zones.h"

#include <string>
#include <utility>
#include <vector>

using namespace headsup;

TEST(weather_names_elements_and_doubles)
{
    CHECK(std::string(WeatherName(Weather::HotSpell)) == "Hot Spell" &&
          std::string(WeatherName(Weather::StellarGlare)) == "Stellar Glare");
    CHECK(std::string(WeatherName(Weather::None)) == "Clear");
    CHECK(WeatherElement(Weather::Rain) == Element::Water &&
          WeatherElement(Weather::Thunderstorms) == Element::Lightning);
    CHECK(!WeatherElement(Weather::Fog).has_value() && !WeatherElement(Weather::Sunshine).has_value());
    CHECK(IsDoubleWeather(Weather::HeatWave) && IsDoubleWeather(Weather::Darkness) && !IsDoubleWeather(Weather::Gloom));
    CHECK(WeatherFromId(14) == Weather::Thunder && !WeatherFromId(20).has_value());
}

TEST(values_past_the_last_weather_are_neither_elemental_nor_double)
{
    const auto past = static_cast<Weather>(kWeatherCount + 1);
    CHECK(!IsDoubleWeather(past) && !WeatherElement(past).has_value());
}

TEST(the_data_has_phoenixs_76_weather_pools_and_each_zone_names_one)
{
    // Phoenix's weather_dataset_tests.cpp, read from data/weather.yaml.
    const WeatherPool& ronfaure = *WeatherPoolNamed("base_01");
    CHECK(ronfaure.firstRoll == 0 && ronfaure.initial == Weather::Clouds && ronfaure.days == 12 && ronfaure.times == 24);
    CHECK(ronfaure.weathers.size() == 4);
    const PooledWeather& clouds = ronfaure.weathers[2];
    CHECK(clouds.weather == Weather::Clouds && clouds.duration == 120 && clouds.span == 240);
    CHECK(clouds.weights.size() == static_cast<size_t>(12 * 24));
    CHECK(WeatherPoolNamed("base_07")->days == 72 && WeatherPoolNamed("base_07")->times == 1);
    CHECK(WeatherPoolNamed("rov_01")->times == 144);
    CHECK(WeatherPoolNamed("nowhere") == nullptr);
    CHECK(PoolOf(*ZoneById(100)) == &ronfaure); // West Ronfaure
    CHECK(PoolOf(*ZoneById(103)) == WeatherPoolNamed("base_13")); // Valkurm Dunes
    CHECK(PoolOf(ZoneRecord{"Nowhere", kUnknownRegion, kNoWeatherPool, kNoFishing, false}) == nullptr);
}

TEST(the_weather_numbers_are_retails)
{
    // Phoenix's weather_container_tests.cpp, numbers from retail.
    const WeatherRoll first = RollAt(0);
    CHECK(first.weather == 2867219139U && first.duration == 1585203162U && first.fade == 3113124129U);
    CHECK(RollAt(1).weather == 2953900839U && RollAt(1).duration == 2463794868U);
    const WeatherRoll later = RollAt(2093);
    CHECK(later.weather == 3590887837U && later.duration == 1341669867U && later.fade == 2589196798U);
}

TEST(roll_2093_of_ronfaure_is_fog)
{
    const WeatherPool& ronfaure = *WeatherPoolNamed("base_01");
    // none, sunshine, clouds, fog
    CHECK(WeightsAt(ronfaure, 442246) == (std::vector<uint64_t>{50602, 11564, 99824, 135218}));
    // Sunshine is too unlikely, and clouds only follow sunshine. That leaves none and fog.
    CHECK(PickWeather(ronfaure, 442246, Weather::None, 0) == Weather::None);
    CHECK(PickWeather(ronfaure, 442246, Weather::None, 27231) == Weather::None);
    CHECK(PickWeather(ronfaure, 442246, Weather::None, 27232) == Weather::Fog);
    CHECK(PickWeather(ronfaure, 442246, Weather::None, 99999) == Weather::Fog);
    const std::vector<CycleWeather> rolls = RollCycle(ronfaure);
    CHECK(rolls[0] == (CycleWeather{0, Weather::Clouds}));
    CHECK(rolls[2092].weather == Weather::None);
    CHECK(rolls[2093] == (CycleWeather{442246, Weather::Fog}));
    CHECK(rolls[2094].start == 442246 + 207);
}

TEST(each_pool_ends_its_cycle_on_its_last_roll)
{
    // data/weather.yaml's rolls: [first, last], the last ones along the stream among them.
    for (const auto& [name, last] : {std::pair{"base_01", 14656u}, {"base_07", 126619u}, {"cop_03", 71322u},
             {"zilart_10", 359220u}, {"zilart_11", 372236u}, {"zilart_12", 380888u}})
    {
        const WeatherPool& pool = *WeatherPoolNamed(name);
        CHECK_EQ(pool.firstRoll + RollCycle(pool).size() - 1, static_cast<size_t>(last));
    }
}

TEST(the_weather_clock_counts_minutes_of_a_float_2_4_seconds)
{
    CHECK_EQ(CycleMinute(kVanaEpochUnixMs), 0u);
    CHECK_EQ(CycleMinute(kVanaEpochUnixMs + 2400), 0u);
    CHECK_EQ(CycleMinute(kVanaEpochUnixMs + 2401), 1u);
    CHECK_EQ(CycleMinute(kVanaEpochUnixMs - 1), kCycleMinutes - 1);
    // A minute starts on the first millisecond the clock reads it, a hair over 2.4 seconds a minute: 2097152 of them
    // take 5033165 seconds.
    for (const int64_t minute : {int64_t{100}, int64_t{250}, int64_t{kCycleMinutes}, int64_t{2097152} * 157 + 1})
    {
        const int64_t start = WeatherMinuteMs(minute);
        CHECK_EQ(start, kVanaEpochUnixMs + (minute * 5033165000LL + 2097151) / 2097152);
        CHECK_EQ(CycleMinute(start), static_cast<uint32_t>(minute % kCycleMinutes));
        CHECK_EQ(CycleMinute(start - 1), static_cast<uint32_t>((minute - 1) % kCycleMinutes));
    }
}

namespace
{
    constexpr CycleWeather kClouds{0, Weather::Clouds}, kRain{100, Weather::Rain}, kFog{250, Weather::Fog};
    constexpr CycleWeather kHidden{400, Weather::Snow}; // the last change of a cycle is never shown
}

TEST(the_schedule_skips_repeated_weather_and_the_last_change)
{
    const std::vector<CycleWeather> seen = SeenChanges({kClouds, kRain, {180, Weather::Rain}, kFog, kHidden});
    CHECK(ChangeAt(seen, 0) == kClouds && ChangeAt(seen, 99) == kClouds);
    CHECK(ChangeAt(seen, 100) == kRain && ChangeAt(seen, 180) == kRain && ChangeAt(seen, 249) == kRain);
    CHECK(ChangeAt(seen, 250) == kFog && ChangeAt(seen, kCycleMinutes - 1) == kFog);
}

TEST(a_pool_with_one_weather_never_changes)
{
    const std::vector<CycleWeather> dynamis = SeenChanges(RollCycle(*WeatherPoolNamed("zilart_02")));
    CHECK(ChangeAt(dynamis, 1234567) == (CycleWeather{0, Weather::Darkness}));
    CHECK(ChangeAt(SeenChanges(RollCycle(*WeatherPoolNamed("adoulin_07"))), 0).weather == Weather::Sunshine);
}

TEST(the_schedule_matches_retail_zone_ins)
{
    struct ZoneIn
    {
        const char* pool;
        int64_t unixMs;
        CycleWeather latest, previous;
    };
    using W = Weather;
    const ZoneIn zoneIns[] = {
        {"base_01", 1790454431188LL, {1786460, W::Sunshine}, {1786207, W::None}},
        {"base_07", 1797629367035LL, {1665684, W::Rain}, {1665592, W::Thunder}},
        {"base_18", 1778637986385LL, {0, W::Sunshine}, {0, W::Sunshine}},
        {"cop_05", 1796780656579LL, {1312016, W::Clouds}, {1311855, W::Sunshine}},
        {"cop_03", 1793631517141LL, {3109124, W::Thunder}, {3109038, W::Wind}}, // just before a new cycle
        {"cop_03", 1793631682595LL, {0, W::Gloom}, {3109124, W::Thunder}},     // just after
        {"toau_06", 1792552492247LL, {2658930, W::Rain}, {2658723, W::Gloom}},
        {"wotg_12", 1796421943254LL, {1162513, W::Clouds}, {1161842, W::Snow}},
        {"adoulin_04", 1795991721680LL, {983262, W::Clouds}, {983143, W::DustStorm}},
        {"rov_02", 1797813396806LL, {1742251, W::Sunshine}, {1742160, W::None}},
    };
    for (const ZoneIn& zoneIn : zoneIns)
    {
        const std::vector<CycleWeather> seen = SeenChanges(RollCycle(*WeatherPoolNamed(zoneIn.pool)));
        const uint32_t minute = CycleMinute(zoneIn.unixMs);
        CHECK(ChangeAt(seen, minute) == zoneIn.latest);
        // The one before it, from the end of the cycle before for the cycle's first.
        CHECK(ChangeAt(seen, zoneIn.latest.start == 0 ? kCycleMinutes - 1 : zoneIn.latest.start - 1) == zoneIn.previous);
    }
}

namespace
{
    // The weather clock's minute counted from the epoch, as retail's float minute has it.
    int64_t MinuteOf(int64_t unixMs) { return (unixMs - kVanaEpochUnixMs) * 2097152 / 5033165000LL; }
}

TEST(a_zones_weather_between_two_times_starts_with_the_one_then_and_lists_each_change_after)
{
    // West Ronfaure's zone-in above: clear from minute 1786207 of the cycle, sunshine from 1786460.
    const int64_t zoneIn = 1790454431188LL;
    const int64_t cycle  = MinuteOf(zoneIn) - MinuteOf(zoneIn) % kCycleMinutes;
    const int64_t clear = WeatherMinuteMs(cycle + 1786300), sunny = WeatherMinuteMs(cycle + 1786460);
    CHECK(WeatherBetween(*ZoneById(100), clear, zoneIn) ==
          (std::vector<TimedWeather>{{Weather::None, clear}, {Weather::Sunshine, sunny}}));
    // A change at the end is not in it.
    CHECK(WeatherBetween(*ZoneById(100), clear, sunny) == (std::vector<TimedWeather>{{Weather::None, clear}}));
    CHECK(WeatherBetween(ZoneRecord{"Nowhere", kUnknownRegion, kNoWeatherPool, kNoFishing, false}, clear, zoneIn).empty());
}

TEST(a_zones_weather_runs_on_into_the_next_cycle)
{
    // Lufaise Meadows' zone-ins just before and after a new cycle: thunder, then gloom from its first minute.
    const ZoneRecord& lufaise = *ZoneById(24);
    const int64_t before = 1793631517141LL, after = 1793631682595LL;
    const int64_t cycle  = MinuteOf(after) - MinuteOf(after) % kCycleMinutes;
    CHECK(WeatherBetween(lufaise, before, after) ==
          (std::vector<TimedWeather>{{Weather::Thunder, before}, {Weather::Gloom, WeatherMinuteMs(cycle)}}));
    // Apollyon's one weather goes on from cycle to cycle as one.
    CHECK(WeatherBetween(*ZoneById(38), before, after + 3 * 1000LL * 3456 * 2160) ==
          (std::vector<TimedWeather>{{Weather::Darkness, before}}));
}
