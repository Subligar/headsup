#pragma once

#include "generated/mobflags.h" // Element
#include "pose.h"
#include "weather.h"
#include "zones.h"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace headsup
{
    // A ship's runs on one route (Phoenix's zone data, tools/phoenix/world.py): each opens its door and leaves at these
    // Earth seconds into the route's cycle, which starts at the Vana'diel epoch.
    constexpr int kMostDepartures = 2;
    struct Departure
    {
        uint16_t board, leave;
    };
    // The box you board a ship in, as Phoenix's zone script registers it: two corners, and a turn about its middle.
    struct DockBox
    {
        WorldPoint low, high;
        float rotation;
    };
    struct TravelRoute
    {
        const char* group; // Airships, Boats, Manaclipper, Barge
        const char* name;  // "Jeuno to San d'Oria"
        uint16_t every;
        uint8_t count;
        Departure departures[kMostDepartures];
        const char* leg; // how it is taken and where to, "Airship to San d'Oria"
        uint8_t region;  // the region it leaves from
        uint16_t zone;   // and the zone
        DockBox box;     // where you board it there
    };
    // A way out of a zone (Phoenix's zonelines): where it is, the zone it leads to and where you arrive there.
    struct ZoneLine
    {
        uint16_t zone;
        WorldPoint from;
        uint16_t to;
        WorldPoint at;
    };
    // A guild shop: open from opens to closes, Vana'diel hours, but on its holiday (0 Firesday to 7 Darksday).
    struct GuildShop
    {
        const char* guild; // Woodworking, ..., Tenshodo, Linkshell, Chips
        const char* shops; // its merchants: "Wahraga, Gathweeda"
        const char* zone;
        uint8_t opens, closes, holiday;
        uint8_t region; // its zone's, kUnknownRegion on a ship
    };
    std::span<const TravelRoute> TravelRoutes();
    std::span<const GuildShop> GuildShops();
    // Whether a guild point turn-in is another's high quality, as Phoenix's recipes make it (tools/phoenix/world.py).
    bool HighQualityTurnIn(uint16_t item);

    // The route's next departure: Earth seconds until it leaves, and until its door opens or, while open, 0.
    struct Sailing
    {
        double boardIn = 0.0, leaveIn = 0.0;
        bool boarding  = false;
    };
    Sailing NextSailing(const TravelRoute& route, int64_t unixMs);

    // Yalms from a place to a boarding box, 0 inside it.
    float DockDistance(const DockBox& box, const WorldPoint& place);
    // A ship that left this long ago still counts as the one leaving its dock: your own, while its departure plays.
    constexpr int64_t kJustLeftMs = 15000;
    // The route whose dock is the shortest walk from a place in a zone, by TravelRoutes: straight lines to a way out
    // and on from where it lands you, walls ignored. Of the routes sharing that dock, the one leaving next. None when
    // no dock can be walked to, as aboard a ship.
    std::optional<size_t> NearestRoute(uint16_t zone, const WorldPoint& you, int64_t unixMs);

    // Open or closed now, and Earth seconds until that changes.
    struct GuildHours
    {
        bool open = false, holiday = false;
        double changeIn = 0.0;
    };
    GuildHours GuildAt(const GuildShop& shop, int64_t unixMs);

    // Phoenix's Race Specific Equipment (vana_time.h rse): a race and a place for each Vana'diel week, changing when the
    // week does.
    struct Rse
    {
        const char* race;
        const char* place;
        double endsIn = 0.0;
    };
    Rse RseAt(int64_t unixMs, int weeksAhead = 0);

    const char* ElementName(Element element);
    // A zone that gets a weather of the element on a day: each time one starts, the one carried over from the day
    // before starting with the day, and how long they last that day in all.
    struct ZoneRoll
    {
        uint16_t zone   = 0;
        int64_t lastsMs = 0;
        std::vector<TimedWeather> weathers{};
    };
    // Every zone that gets the element on the day, longest first, then by zone id.
    std::vector<ZoneRoll> ZonesRolling(Element element, uint32_t day);
}
