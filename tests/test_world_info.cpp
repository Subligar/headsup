#include "world_info.h"
#include "vanadiel.h"
#include "test.h"

#include <cmath>
#include <cstring>
#include <map>

using namespace headsup;

namespace
{
    constexpr double kVanaHour = 144.0, kVanaDay = 3456.0; // in Earth seconds
    // The start of a Vana'diel day, plus Earth seconds.
    int64_t At(uint32_t day, double seconds = 0.0)
    {
        return kVanaEpochUnixMs + static_cast<int64_t>((day * kVanaDay + seconds) * 1000.0);
    }
    const TravelRoute* Route(const char* name)
    {
        for (const TravelRoute& route : TravelRoutes())
            if (std::strcmp(route.name, name) == 0) return &route;
        return nullptr;
    }
}

TEST(a_ship_is_boarding_from_its_door_opening_until_it_leaves)
{
    const TravelRoute airship{"Airships", "Jeuno to San d'Oria", 864, 1, {{28, 182}}, "Airship to San d'Oria", kJeunoRegion, 0, {}};
    // 100 s into a cycle: its door opened 72 s ago and it leaves in 82.
    const Sailing aboard = NextSailing(airship, At(0, 864.0 + 100.0));
    CHECK(aboard.boarding && aboard.boardIn == 0.0 && aboard.leaveIn == 82.0);
    // 200 s in it is gone, and the next one opens at 28 s into the next cycle.
    const Sailing gone = NextSailing(airship, At(0, 864.0 + 200.0));
    CHECK(!gone.boarding && gone.boardIn == 864.0 - 200.0 + 28.0 && gone.leaveIn == 864.0 - 200.0 + 182.0);
}

TEST(a_route_of_two_runs_sails_with_the_sooner)
{
    const TravelRoute barge{"Barge", "Central to South Landing", 3456, 2, {{678, 752}, {2790, 2864}}, "Barge to South Landing", 2, 0, {}};
    CHECK_EQ(NextSailing(barge, At(0, 1000.0)).leaveIn, 2864.0 - 1000.0);
    CHECK_EQ(NextSailing(barge, At(0, 3000.0)).leaveIn, 3456.0 - 3000.0 + 752.0);
}

TEST(phoenixs_selbina_ferry_leaves_at_midnight_eight_and_sixteen)
{
    // Phoenix's run departs 2 Earth seconds into each 8-hour cycle (data/zones/selbina/zone.yaml).
    const TravelRoute* ferry = Route("Selbina to Mhaura");
    CHECK(ferry != nullptr);
    for (const double hour : {0.0, 8.0, 16.0})
        CHECK_EQ(NextSailing(*ferry, At(5, hour * kVanaHour)).leaveIn, 2.0);
    CHECK(Route("Jeuno to San d'Oria") != nullptr && Route("Bibiki Bay tour") != nullptr);
}

TEST(a_guild_is_open_in_its_hours_but_on_its_holiday)
{
    const GuildShop woodworking{"Woodworking", "Chaupire", "Northern San d'Oria", 6, 21, 0, kSanDoriaRegion}; // Firesday off
    // Day 9 is an Earthsday: open at 10:00 until 21:00.
    const GuildHours ten = GuildAt(woodworking, At(9, 10 * kVanaHour));
    CHECK(ten.open && !ten.holiday && ten.changeIn == 11 * kVanaHour);
    // At 22:00 it opens at 06:00 the next day.
    const GuildHours late = GuildAt(woodworking, At(9, 22 * kVanaHour));
    CHECK(!late.open && !late.holiday && late.changeIn == 8 * kVanaHour);
    // On Firesday (day 16) it stays shut and opens at 06:00 on Earthsday.
    const GuildHours holiday = GuildAt(woodworking, At(16, 10 * kVanaHour));
    CHECK(!holiday.open && holiday.holiday && holiday.changeIn == 20 * kVanaHour);
    // Late on Darksday (day 15) the holiday comes next, so it opens the day after.
    CHECK_EQ(GuildAt(woodworking, At(15, 22 * kVanaHour)).changeIn, (2 + 24 + 6) * kVanaHour);
    // Before it opens on an open day: at 06:00 that day.
    CHECK_EQ(GuildAt(woodworking, At(9, 2 * kVanaHour)).changeIn, 4 * kVanaHour);
    CHECK(!GuildShops().empty());
}

TEST(the_rse_takes_a_race_and_a_place_each_vanadiel_week)
{
    // Phoenix's rse: the race is the week's number of the eight, the place of the three.
    const Rse first = RseAt(At(3));
    CHECK(std::strcmp(first.race, "Hume Male") == 0 && std::strcmp(first.place, "Ordelle's Caves") == 0);
    CHECK_EQ(first.endsIn, 5 * kVanaDay);
    const Rse fifth = RseAt(At(5 * 8 + 3));
    CHECK(std::strcmp(fifth.race, "Tarutaru Female") == 0 && std::strcmp(fifth.place, "Maze of Shakhrami") == 0);
    // A week ahead, and when that one ends.
    const Rse next = RseAt(At(5 * 8 + 3), 1);
    CHECK(std::strcmp(next.race, "Mithra") == 0 && std::strcmp(next.place, "Ordelle's Caves") == 0);
    CHECK_EQ(next.endsIn, (5 + 8) * kVanaDay);
}

TEST(the_next_full_and_new_moons_are_the_days_of_100_and_0_percent)
{
    const uint32_t full = NextMoonDay(0, true), fresh = NextMoonDay(0, false);
    CHECK(VanaAt(At(full)).moonPercent == 100 && VanaAt(At(fresh)).moonPercent == 0);
    CHECK(full == 46 && fresh == 4);
    // From a full moon, the next one is a cycle on.
    CHECK_EQ(NextMoonDay(full, true), full + 84);
    CHECK_EQ(SecondsToDay(At(3, 100.0), 4), kVanaDay - 100.0);
}

TEST(the_zones_that_can_roll_an_element_come_likeliest_first_with_their_chance)
{
    for (const uint32_t day : {0u, 777u})
    {
        // Each zone's chance of Ice that day: its three weathers' shares added up.
        std::map<uint16_t, int> expected;
        for (uint16_t id = 1; const ZoneRecord* zone = ZoneById(id); ++id)
            if (const std::optional<WeatherOdds> odds = WeatherOn(*zone, day))
            {
                const int percent = (WeatherElement(odds->normal) == Element::Ice ? kNormalChance : 0) +
                                    (WeatherElement(odds->common) == Element::Ice ? kCommonChance : 0) +
                                    (WeatherElement(odds->rare) == Element::Ice ? kRareChance : 0);
                if (percent > 0) expected[id] = percent;
            }
        const std::vector<ZoneRoll> rolls = ZonesRolling(Element::Ice, day);
        CHECK_EQ(rolls.size(), expected.size());
        for (size_t i = 0; i < rolls.size(); ++i)
        {
            CHECK_EQ(rolls[i].percent, expected[rolls[i].zone]);
            // Its weathers of the element, likeliest first, add up to it.
            int sum = 0;
            for (size_t w = 0; w < rolls[i].weathers.size(); ++w)
            {
                CHECK(WeatherElement(rolls[i].weathers[w].weather) == Element::Ice);
                CHECK(w == 0 || rolls[i].weathers[w - 1].percent >= rolls[i].weathers[w].percent);
                sum += rolls[i].weathers[w].percent;
            }
            CHECK_EQ(sum, rolls[i].percent);
            if (i > 0) CHECK(rolls[i - 1].percent > rolls[i].percent ||
                             (rolls[i - 1].percent == rolls[i].percent && rolls[i - 1].zone < rolls[i].zone));
        }
    }
    CHECK_EQ(std::strcmp(ElementName(Element::Lightning), "Lightning"), 0);
}

TEST(the_high_quality_turn_ins_are_phoenixs_recipes_high_qualities)
{
    // Hellfire Axe and Sword are what Inferno Axe and Sword make at high quality (sql/synth_recipes.sql).
    CHECK(HighQualityTurnIn(16713) && HighQualityTurnIn(16928));
    CHECK(!HighQualityTurnIn(16709) && !HighQualityTurnIn(16594) && !HighQualityTurnIn(0));
}

namespace
{
    // Zones by Phoenix's data/enums/zone.yaml.
    constexpr uint16_t kValkurmDunes = 103, kEldiemeNecropolis = 195, kShipBoundForSelbina = 220, kLowerJeuno = 245,
                       kPortJeuno = 246, kMhaura = 249;

    std::string Nearest(uint16_t zone, const WorldPoint& you, int64_t unixMs = 0)
    {
        const std::optional<size_t> route = NearestRoute(zone, you, unixMs);
        return route ? TravelRoutes()[*route].name : "";
    }
}

TEST(the_nearest_ship_in_port_jeuno_is_the_berth_you_stand_in)
{
    // scripts/zones/Port_Jeuno/Zone.lua: box 474, San d'Oria's berth, is x -84.1 to -51.9, y 7.1 to 12.9 and z 113.1 to
    // 141.2; 475, Bastok's, is x -86.1 to -53.9 at z -141.2 to -113.1.
    CHECK_EQ(Nearest(kPortJeuno, WorldPoint{-68.0f, 10.0f, 127.0f}), std::string("Jeuno to San d'Oria"));
    CHECK_EQ(Nearest(kPortJeuno, WorldPoint{-70.0f, 10.0f, -127.15f}), std::string("Jeuno to Bastok"));
}

TEST(the_nearest_ship_from_another_zone_is_measured_from_where_its_way_out_lands_you)
{
    // Lower Jeuno's way into Port Jeuno (z6t4) lands you at (-150.73, -3.899, -19.9): 113.95 yalms from Bastok's berth,
    // 149.16 from San d'Oria's, 159.23 from Windurst's and 186.75 from Kazham's. Measured from where the way is in
    // Lower Jeuno, (29.694, -3.019, 41.444), Kazham's would be nearest.
    CHECK_EQ(Nearest(kLowerJeuno, WorldPoint{0.0f, 0.0f, 0.0f}), std::string("Jeuno to Bastok"));
    // Valkurm Dunes' way into Selbina (z2v4) is at (60.003, -7.529, -154.537).
    CHECK_EQ(Nearest(kValkurmDunes, WorldPoint{60.0f, -7.5f, -150.0f}), std::string("Selbina to Mhaura"));
}

TEST(the_nearest_ship_zones_away_is_by_the_whole_walk_added_up)
{
    // From the middle of The Eldieme Necropolis the ways out add up to 179.28 yalms at its way into Batallia Downs,
    // 821.70 at Upper Jeuno's gate, 1087.48 at Lower Jeuno's and 1118.92 at Port Jeuno's, then the 113.95 to Bastok's
    // berth: 1232.87. Carpenters' Landing's barges are fewer ways off through Batallia Downs and Jugner Forest, and
    // farther.
    CHECK_EQ(Nearest(kEldiemeNecropolis, WorldPoint{0.0f, 0.0f, 0.0f}), std::string("Jeuno to Bastok"));
}

TEST(of_two_ships_at_one_dock_the_nearest_is_the_one_leaving_next_or_just_gone)
{
    // Mhaura's two boats board in box 493, whose middle is (-1.45, -3.25, -7.3). In their 1152 s cycle the Selbina
    // boat leaves at 2 s and the Whitegate boat at 578 s (data/zones/mhaura/zone.yaml).
    const WorldPoint dock{-1.45f, -3.25f, -7.3f};
    CHECK_EQ(Nearest(kMhaura, dock, At(0, 1152.0)), std::string("Mhaura to Selbina"));
    // Three seconds in it left a second ago, and is still yours while its departure plays.
    CHECK_EQ(Nearest(kMhaura, dock, At(0, 1152.0 + 3.0)), std::string("Mhaura to Selbina"));
    CHECK_EQ(Nearest(kMhaura, dock, At(0, 1152.0 + 30.0)), std::string("Mhaura to Whitegate"));
}

TEST(a_turned_boarding_box_is_measured_turned)
{
    // Port Windurst's box 416 is turned by -2.3562 about its middle, (249.47, 69.175): this place lands at x 258.66,
    // z 55.74 inside it, and is 1.96 yalms short of the box on x as it lies unturned.
    const DockBox turned{{235.43f, -6.8f, 53.05f}, {263.51f, -1.0f, 85.3f}, -2.3562f};
    const DockBox unturned{turned.low, turned.high, 0.0f};
    const WorldPoint place{233.47f, -4.0f, 72.175f};
    CHECK_EQ(DockDistance(turned, place), 0.0f);
    CHECK(std::abs(DockDistance(unturned, place) - 1.96f) < 0.01f);
    // Height counts too: 3 yalms over the box's top.
    CHECK(std::abs(DockDistance(unturned, WorldPoint{249.0f, -9.8f, 69.0f}) - 3.0f) < 0.001f);
}

TEST(aboard_a_ship_no_dock_can_be_walked_to)
{
    CHECK(!NearestRoute(kShipBoundForSelbina, WorldPoint{0.0f, 0.0f, 0.0f}, 0));
}
