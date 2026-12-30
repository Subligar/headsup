import unittest

from tooling import load

gen = load('tools/gen_world.py')

# Each route's zone and the box you board it in: Port Jeuno's (246) San d'Oria berth, and the central landing's (2),
# which is turned.
JEUNO_BOX, LANDING_BOX = '-84.1,7.1,113.1,-51.9,12.9,141.2', '-145.76,-15.0,57.95,-102.64,2.2,85.95,-0.7854'
TRAVEL = ('group\tname\tevery\tdepartures\tzone\tbox\n'
          f'Airships\tJeuno to San d\'Oria\t864\t28:182\t246\t{JEUNO_BOX}\n'
          f'Barge\tCentral to South Landing\t3456\t678:752,2790:2864\t2\t{LANDING_BOX}\n')
# Port Jeuno's way into Northern San d'Oria is made up; the landing's first, so the table has to sort them.
ZONELINES = ('zone\tfrom\tto\tat\n246\t-150.994,-6.324,-22.820\t231\t27.891,-2.635,42.423\n'
             '2\t0.786,-10.312,-819.851\t246\t341.844,-5.005,15.117\n')
GUILDS = ('guild\tshops\tzone\topen\tclose\tholiday\nAlchemy\tWahraga, Gathweeda\tAht Urhgan Whitegate\t8\t23\t5\n'
          "Woodworking\tChaupire\tNorthern San d'Oria\t6\t21\t0\n")
HIGH = 'item\n16928\n16713\n'
# Regions as data/phoenix_zones.tsv has them: Port Jeuno is Jeuno's (22), Carpenters' Landing Norvallen's (2), Bibiki Bay
# Kolshushu's (6), Whitegate Aht Urhgan's (28), Northern San d'Oria San d'Oria's (19).
ZONES = ('id\tname\tregion\tweather\tfishing\tcity\n2\tCarpenters\' Landing\t2\tbase_03\t\t0\n'
         '4\tBibiki Bay\t6\tbase_09\t\t0\n50\tAht Urhgan Whitegate\t28\ttoau_02\t\t0\n'
         '231\tNorthern San d\'Oria\t19\tbase_01\t\t0\n246\tPort Jeuno\t22\tbase_19\t\t0\n'
         '220\tShip bound for Selbina\t255\t\t\t0\n')


def generated(travel=TRAVEL, guilds=GUILDS, zones=ZONES, zonelines=ZONELINES):
    return gen.generate(gen.parse_travel(travel), gen.parse_guilds(guilds), gen.parse_high_quality(HIGH),
                        gen.parse_zonelines(zonelines), gen.parse_zones(zones))


class Generate(unittest.TestCase):
    def test_routes_and_shops(self):
        text = generated()
        # Each route also says how it is taken and where to, the region and zone it leaves from and its box, with no
        # turn or its own.
        self.assertIn('    {"Airships", "Jeuno to San d\'Oria", 864, 1, {{28, 182}}, "Airship to San d\'Oria", 22, 246, '
                      '{{-84.1f, 7.1f, 113.1f}, {-51.9f, 12.9f, 141.2f}, 0.0f}},\n', text)
        self.assertIn('    {"Barge", "Central to South Landing", 3456, 2, {{678, 752}, {2790, 2864}}, "Barge to South Landing", 2, 2, '
                      '{{-145.76f, -15.0f, 57.95f}, {-102.64f, 2.2f, 85.95f}, -0.7854f}},\n', text)
        self.assertIn('    {"Alchemy", "Wahraga, Gathweeda", "Aht Urhgan Whitegate", 8, 23, 5, 28},\n', text)
        # The high quality turn-ins sorted, for a binary search.
        self.assertIn('const uint16_t kHighQualityTurnIns[] = {16713, 16928};\n', text)

    def test_two_routes_of_a_region_to_one_place_keep_their_own_names(self):
        text = generated(TRAVEL + f'Barge\tNorth to South Landing\t3456\t2415:2514\t2\t{LANDING_BOX}\n')
        self.assertIn('"Barge: Central to South Landing", 2, 2,', text)
        self.assertIn('"Barge: North to South Landing", 2, 2,', text)
        self.assertIn('"Airship to San d\'Oria", 22, 246,', text)

    def test_a_tour_goes_nowhere_but_back(self):
        text = generated(TRAVEL + 'Manaclipper\tBibiki Bay tour\t1728\t43:120\t4\t474,-10,667,511,10,708\n')
        self.assertIn('"Manaclipper tour", 6, 4, {{474.0f, -10.0f, 667.0f}, {511.0f, 10.0f, 708.0f}, 0.0f}},', text)

    def test_a_routes_region_is_its_zones_whatever_its_name(self):
        text = generated(TRAVEL + f'Boats\tMars to Venus\t864\t28:182\t50\t{JEUNO_BOX}\n')
        self.assertIn('"Boat to Venus", 28, 50,', text)

    def test_the_ways_between_zones_by_zone(self):
        text = generated()
        self.assertIn('const ZoneLine kZoneLines[] = {\n'
                      '    {2, {0.786f, -10.312f, -819.851f}, 246, {341.844f, -5.005f, 15.117f}},\n'
                      '    {246, {-150.994f, -6.324f, -22.82f}, 231, {27.891f, -2.635f, 42.423f}},\n};\n', text)

    def test_a_way_from_or_to_a_zone_the_zones_lack_is_an_error(self):
        for row in ['999\t1,2,3\t246\t4,5,6\n', '246\t1,2,3\t999\t4,5,6\n']:
            with self.assertRaises(gen.DataError):
                generated(zonelines=ZONELINES + row)

    def test_a_way_or_box_that_is_not_its_numbers_is_an_error(self):
        with self.assertRaises(gen.DataError):
            gen.parse_zonelines(ZONELINES + '246\t1,2\t231\t4,5,6\n')
        # Five numbers, eight, a word, and a low corner past the high one.
        for box in ['1,2,3,4,5', '1,2,3,4,5,6,7,8', '1,2,3,4,5,x', '9,2,3,4,5,6']:
            with self.assertRaises(gen.DataError):
                gen.parse_travel(TRAVEL.replace(JEUNO_BOX, box))

    def test_a_ships_shop_is_in_no_region(self):
        text = generated(guilds=GUILDS + 'Fishing\tMain\tShip bound for Selbina\t1\t23\t7\n')
        self.assertIn('"Ship bound for Selbina", 1, 23, 7, 255},', text)

    def test_a_route_or_shop_the_zones_cannot_place_is_an_error(self):
        # A zone the zones lack, a ship's zone, which is in no region, and a group it does not know.
        for travel, guilds in [(TRAVEL + f'Airships\tAtlantis to Jeuno\t864\t28:182\t999\t{JEUNO_BOX}\n', GUILDS),
                               (TRAVEL + f'Airships\tSelbina to Jeuno\t864\t28:182\t220\t{JEUNO_BOX}\n', GUILDS),
                               (TRAVEL + f'Rafts\tJeuno to Bastok\t864\t28:182\t246\t{JEUNO_BOX}\n', GUILDS),
                               (TRAVEL, GUILDS + 'Cooking\tKopopo\tWindurst Waters\t5\t20\t7\n')]:
            with self.assertRaises(gen.DataError):
                generated(travel, guilds)

    def test_a_high_quality_list_that_is_not_item_ids_is_an_error(self):
        with self.assertRaises(gen.DataError):
            gen.parse_high_quality('item\nHellfire Axe\n')
        with self.assertRaises(gen.DataError):
            gen.parse_high_quality('item\n70000\n')

    def test_a_file_without_its_header_is_an_error(self):
        with self.assertRaises(gen.DataError):
            gen.parse_travel(TRAVEL.replace('departures', 'times'))
        with self.assertRaises(gen.DataError):
            gen.parse_zonelines(ZONELINES.replace('from', 'where'))
        with self.assertRaises(gen.DataError):
            gen.parse_guilds('')

    def test_a_departure_outside_its_cycle_is_an_error(self):
        with self.assertRaises(gen.DataError) as raised:
            gen.parse_travel(TRAVEL.replace('28:182', '28:864'))
        self.assertIn('line 2', str(raised.exception))

    def test_more_departures_than_a_route_holds_is_an_error(self):
        with self.assertRaises(gen.DataError):
            gen.parse_travel(TRAVEL.replace('28:182', '28:182,300:400,500:600'))

    def test_hours_and_holidays_out_of_range_are_errors(self):
        for row in ['Cooking\tKopopo\tWindurst Waters\t20\t5\t7\n', 'Cooking\tKopopo\tWindurst Waters\t5\t25\t7\n',
                    'Cooking\tKopopo\tWindurst Waters\t5\t20\t8\n', 'Cooking\tKopopo\tWindurst Waters\t5\t20\n']:
            with self.assertRaises(gen.DataError):
                gen.parse_guilds(GUILDS + row)
