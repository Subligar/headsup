#include "world_info.h"

#include "vanadiel.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace headsup
{
    namespace
    {
#include "generated/world.inc"

        constexpr double kVanaHour      = kEarthSecondsPerVanaDay / kVanaHoursPerDay; // in Earth seconds
        // Phoenix's rse::get_race, 1 to 8 by the game's race numbers, and get_location.
        constexpr const char* kRseRaces[] = {"Hume Male", "Hume Female", "Elvaan Male", "Elvaan Female", "Tarutaru Male",
            "Tarutaru Female", "Mithra", "Galka"};
        constexpr const char* kRsePlaces[] = {"Ordelle's Caves", "Gusgen Mines", "Maze of Shakhrami"};
        constexpr const char* kElementNames[kElementCount] = {"Fire", "Ice", "Wind", "Earth", "Lightning", "Water", "Light",
            "Dark"};

        // Earth seconds from a to b going forward round a cycle.
        double Ahead(double a, double b, double every) { return std::fmod(std::fmod(b - a, every) + every, every); }
    }

    std::span<const TravelRoute> TravelRoutes() { return kTravelRoutes; }

    std::span<const GuildShop> GuildShops() { return kGuildShops; }

    bool HighQualityTurnIn(uint16_t item) { return std::ranges::binary_search(kHighQualityTurnIns, item); }

    Sailing NextSailing(const TravelRoute& route, int64_t unixMs)
    {
        const double every = route.every;
        const double into  = std::fmod(static_cast<double>(unixMs - kVanaEpochUnixMs) / kMsPerEarthSecond, every);
        Sailing best;
        for (int i = 0; i < route.count; ++i)
        {
            const Departure& d = route.departures[i];
            const double leaveIn = Ahead(into, d.leave, every);
            // Open from its door opening until it leaves: nearer the door's opening behind than the departure.
            const bool boarding = Ahead(d.board, into, every) < Ahead(d.board, d.leave, every);
            if (i == 0 || leaveIn < best.leaveIn)
                best = Sailing{boarding ? 0.0 : Ahead(into, d.board, every), leaveIn, boarding};
        }
        return best;
    }

    float DockDistance(const DockBox& box, const WorldPoint& place)
    {
        // As Phoenix's CCuboidTriggerArea::isPointInside: the place is turned about the box's middle, not the box.
        const float midX = std::midpoint(box.low.x, box.high.x), midZ = std::midpoint(box.low.z, box.high.z);
        const float dx = place.x - midX, dz = place.z - midZ;
        const float cos = std::cos(box.rotation), sin = std::sin(box.rotation);
        const WorldPoint turned{midX + dx * cos + dz * sin, place.y, midZ + dz * cos - dx * sin};
        return Distance(turned, WorldPoint{std::clamp(turned.x, box.low.x, box.high.x), std::clamp(turned.y, box.low.y, box.high.y),
                                    std::clamp(turned.z, box.low.z, box.high.z)});
    }

    std::optional<size_t> NearestRoute(uint16_t zone, const WorldPoint& you, int64_t unixMs)
    {
        constexpr float kUnreached = std::numeric_limits<float>::infinity();
        const std::span<const ZoneLine> lines = kZoneLines;
        // The shortest walk found to where each way out lands you, and whether the walk went on from there.
        std::vector<float> walked(lines.size(), kUnreached);
        std::vector<bool> left(lines.size(), false);
        std::optional<size_t> nearest;
        float shortest = kUnreached;
        const auto leavesIn = [unixMs](size_t route) { return NextSailing(kTravelRoutes[route], unixMs - kJustLeftMs).leaveIn; };
        const auto walkOn = [&](uint16_t in, const WorldPoint& place, float so) {
            for (size_t r = 0; r < std::size(kTravelRoutes); ++r)
            {
                if (kTravelRoutes[r].zone != in) continue;
                // Routes that share a dock are the same walk to the yalm: the one leaving next.
                const float walk = so + DockDistance(kTravelRoutes[r].box, place);
                if (walk < shortest || (walk == shortest && leavesIn(r) < leavesIn(*nearest)))
                {
                    nearest  = r;
                    shortest = walk;
                }
            }
            for (const ZoneLine& line : std::ranges::equal_range(lines, in, {}, &ZoneLine::zone))
            {
                float& walk = walked[static_cast<size_t>(&line - lines.data())];
                walk        = std::min(walk, so + Distance(place, line.from));
            }
        };
        walkOn(zone, you, 0.0f);
        for (;;)
        {
            size_t next = lines.size();
            for (size_t i = 0; i < lines.size(); ++i)
                if (!left[i] && walked[i] < shortest && (next == lines.size() || walked[i] < walked[next])) next = i;
            if (next == lines.size()) return nearest;
            left[next] = true;
            walkOn(lines[next].to, lines[next].at, walked[next]);
        }
    }

    GuildHours GuildAt(const GuildShop& shop, int64_t unixMs)
    {
        const VanaTime now   = VanaAt(unixMs);
        const bool holiday   = now.weekday == shop.holiday;
        const double opensAt = SecondsToDay(unixMs, now.day) + shop.opens * kVanaHour;
        if (!holiday && now.hour >= shop.opens && now.hour < shop.closes)
            return GuildHours{true, false, SecondsToDay(unixMs, now.day) + shop.closes * kVanaHour};
        // The first opening still to come on a day that is not its holiday.
        for (int ahead = 0; ahead <= kVanaDaysPerWeek; ++ahead)
        {
            const double at = opensAt + ahead * kEarthSecondsPerVanaDay;
            if (at > 0.0 && (now.weekday + ahead) % kVanaDaysPerWeek != shop.holiday) return GuildHours{false, holiday, at};
        }
        return GuildHours{false, holiday, 0.0};
    }

    Rse RseAt(int64_t unixMs, int weeksAhead)
    {
        const uint32_t week = VanaAt(unixMs).day / kVanaDaysPerWeek + static_cast<uint32_t>(weeksAhead);
        return Rse{kRseRaces[week % std::size(kRseRaces)], kRsePlaces[week % std::size(kRsePlaces)],
            SecondsToDay(unixMs, (week + 1) * kVanaDaysPerWeek)};
    }

    const char* ElementName(Element element) { return kElementNames[static_cast<int>(element) % kElementCount]; }

    std::vector<ZoneRoll> ZonesRolling(Element element, uint32_t day)
    {
        const int64_t start = DayStartMs(day), end = DayStartMs(day + 1);
        std::vector<ZoneRoll> rolls;
        for (uint16_t id = 1; const ZoneRecord* zone = ZoneById(id); ++id)
        {
            const std::vector<TimedWeather> weathers = WeatherBetween(*zone, start, end);
            ZoneRoll roll{id};
            for (size_t i = 0; i < weathers.size(); ++i)
                if (WeatherElement(weathers[i].weather) == element)
                {
                    roll.weathers.push_back(weathers[i]);
                    roll.lastsMs += (i + 1 < weathers.size() ? weathers[i + 1].startMs : end) - weathers[i].startMs;
                }
            if (!roll.weathers.empty()) rolls.push_back(std::move(roll));
        }
        std::ranges::stable_sort(rolls, [](const ZoneRoll& a, const ZoneRoll& b) { return a.lastsMs > b.lastsMs; });
        return rolls;
    }
}
