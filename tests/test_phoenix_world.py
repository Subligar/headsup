import pathlib
import tempfile
import unittest

from tooling import ROOT, load

world = load('tools/phoenix/world.py')

SELBINA = ('id: 248\ntransport:\n  ship: 17793088\n  runs:\n    selbina_mhaura_boat:\n      door: _6ww\n'
           '      dock: [-1.000, -2.000, -3.000, 64]\n      boundary: 485\n      voyage:\n        - ship_bound_for_selbina\n'
           '      every:     1152\n      disembark:   25\n      offset:     920\n      phases:\n'
           '        - state:     arriving\n          animation: animation_19\n          seconds:   41\n'
           '          moves:\n            - to: dock\n        - state:     docked\n          seconds:   192\n'
           '        - state:     closing\n          seconds:   1\n        - state:     departing\n'
           '          animation: animation_20\n'
           'npcs: {}\n')
# Two runs of one name, a decorative one without a door, and a phase left to take what is left of the cycle.
LANDING = ('transport:\n  ship: 16785748\n  runs:\n    barge_central_south_day:\n      door: _02t\n      boundary: 3\n'
           '      every:     3456\n      offset:     647\n      phases:\n        - state:     arriving\n'
           '          seconds:   31\n        - state:     docked\n          seconds:   69\n        - state:     closing\n'
           '          seconds:   5\n        - state:     departing\n          seconds:   100\n'
           '        - state:     holding\n'
           '    barge_south_oos_day:\n      every:  3456 # out of service, carries nobody\n      offset: 1265\n'
           '      phases:\n        - state:     arriving\n\n'
           '    barge_central_south_night:\n      door: _02t\n      boundary: 3\n      every:     3456\n      offset:    3000\n'
           '      phases:\n        - state:     arriving\n          seconds:   31\n        - state:     docked\n'
           '          seconds:   69\n        - state:     closing\n          seconds:   5\n        - state:     departing\n')
# Two ways out of Selbina before its ship: one to Valkurm Dunes, arriving with a facing, and a door back into Selbina.
WAYS = ('zonelines:\n\n  z6w0:\n    from:  [38.989, -14.559, 39.955]\n    to:    valkurm_dunes\n'
        '    at:    [57.770, -8.000, -147.330, 3.9]\n    scale: [1.000, 4.000]\n\n  zmr0:\n'
        '    from:  [-8.000, -3.000, 13.500]\n    to:    selbina # the Mog House\n    at:    [-8.500, -3.000, 15.000]\n\n')
ZONE_IDS = 'zone:\n  carpenters_landing:                2\n  valkurm_dunes:                  103\n  selbina:                        248\n'
ZONE_FOLDERS = ("INSERT INTO `zone_settings` VALUES (2,'127.0.0.1',54230,'Carpenters_Landing');\n"
                "INSERT INTO `zone_settings` VALUES (248,'127.0.0.1',54230,'Selbina');\n")
# Selbina's boarding box beside one that is no dock, and the central landing's, which is turned.
ZONE_SCRIPTS = {
    'Selbina/Zone.lua': ('zoneObject.onInitialize = function(zone)\n'
                         '    zone:registerCuboidTriggerArea(1, 0, 0.0, -50, 20, 0.0, -35) -- no dock\n'
                         '    zone:registerCuboidTriggerArea(485, -2.9, -6.6, -77.7, 19.6, 0.1, -59.5) -- Mhaura boat boarding area\n'),
    'Carpenters_Landing/Zone.lua': ('    zone:registerCuboidTriggerArea(2,  232.38, -15.0, -552.54,  260.38, 2.2, -509.42)\n'
                                    '    zone:registerCuboidTriggerArea(3, -145.76, -15.0,   57.95, -102.64, 2.2,   85.95, -0.7854)\n'),
}
SELBINA_BOX = ('-2.9', '-6.6', '-77.7', '19.6', '0.1', '-59.5')
NAMES = {'selbina_mhaura_boat': ('Boats', 'Selbina to Mhaura')}
LANDING_NAMES = {'barge_central_south_day': ('Barge', 'Central to South Landing'),
                 'barge_central_south_night': ('Barge', 'Central to South Landing')}

GUILD_SHOPS = ("xi.data.guildShops =\n{\n    ['Chaupire'] =\n    {\n        hours   = { 6, 21 },\n"
               "        holiday = xi.day.FIRESDAY,\n        stock   =\n        {\n"
               "            { id = xi.item.ASH_LOG, initial = 36, maxStock = 60 },\n        },\n    },\n"
               "    ['Gathweeda'] = { sharedStock = 'Wahraga' },\n    ['Wahraga'] =\n    {\n"
               "        hours   = { 8, 23 },\n        holiday = xi.day.LIGHTNINGDAY,\n        stock   = {},\n    },\n"
               "    ['Dehbi_Moshal'] =\n    {\n        hours   = { 6, 21 },\n        holiday = xi.day.FIRESDAY,\n"
               "        stock   = {},\n    },\n}\n")
NPC_SCRIPTS = {
    'Northern_San_dOria/npcs/Chaupire.lua': "-- Area: Northern San d'Oria\n--  NPC: Chaupire\n-- Guild Merchant NPC: Woodworking Guild\n",
    'Aht_Urhgan_Whitegate/npcs/Wahraga.lua': '-- Area: Aht Urhgan Whitegate\n--  NPC: Wahraga\n-- Guild Merchant: Alchemist Guild\n',
    'Aht_Urhgan_Whitegate/npcs/Gathweeda.lua': '-- Area: Aht Urhgan Whitegate\n--  NPC: Gathweeda\n-- Guild Merchant: Alchemist Guild\n',
    'Al_Zahbi/npcs/Dehbi_Moshal.lua': '-- Area: Al Zahbi\n--  NPC: Dehbi Moshal\n-- Woodworking Guild\n',
}
REAL = pathlib.Path.home() / '.cache' / 'headsup-phoenix' / 'server'
# Two recipes, each with its high quality in ResultHQ1 (Result is the 22nd field), and the turn-ins: a rank of two
# items in either order, and a rank of one.
RECIPES = ("INSERT INTO `synth_recipes` VALUES (1,0,0,0,9,0,0,0,0,0,0,4096,4238,640,0,0,0,0,0,0,0,16709,16713,16713,16713,1,1,1,1,'Inferno Axe',NULL);\n"
           "INSERT INTO `synth_recipes` VALUES (2,0,0,0,9,0,0,0,0,0,0,4096,4238,640,0,0,0,0,0,0,0,16594,16928,16928,16928,1,1,1,1,'Inferno Sword',NULL);\n")
TURN_INS = ("INSERT INTO `guild_item_points` VALUES (2,16713,4,380,4880,7),(2,16709,4,349,4880,7),(2,16594,3,3488,7000,6),"
            "(2,16928,3,3488,7000,6),(0,4443,0,24,1200,7);\n")


def checkout(root: pathlib.Path, zones=None, shops: str = GUILD_SHOPS, scripts=None, recipes: str = RECIPES,
             turn_ins: str = TURN_INS) -> pathlib.Path:
    files = {f'data/zones/{zone}/zone.yaml': text for zone, text in (zones or {'selbina': SELBINA}).items()}
    files['scripts/data/guild_shops.lua'] = shops
    files['sql/synth_recipes.sql'] = recipes
    files['sql/guild_item_points.sql'] = turn_ins
    files['data/enums/zone.yaml'] = ZONE_IDS
    files['sql/zone_settings.sql'] = ZONE_FOLDERS
    files.update({f'scripts/zones/{path}': text for path, text in ZONE_SCRIPTS.items()})
    files.update({f'scripts/zones/{path}': text for path, text in (scripts or NPC_SCRIPTS).items()})
    for relative, text in files.items():
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')
    return root


class Travel(unittest.TestCase):
    def test_a_run_boards_when_its_door_opens_and_leaves_when_it_departs(self):
        with tempfile.TemporaryDirectory() as tmp:
            routes = world.build_travel(checkout(pathlib.Path(tmp)), NAMES)
        # Docked 41 s after the 920 s offset; departing 41 + 192 + 1 s after it, past the 1152 s cycle's end.
        # And it leaves Selbina (248) from the box its boundary names, 485.
        self.assertEqual(routes, [('Boats', 'Selbina to Mhaura', 1152, [(961, 2)], 248, SELBINA_BOX)])

    def test_runs_of_one_name_are_one_route_and_runs_without_a_door_are_left_out(self):
        with tempfile.TemporaryDirectory() as tmp:
            routes = world.build_travel(checkout(pathlib.Path(tmp), {'carpenters_landing': LANDING}), LANDING_NAMES)
        self.assertEqual(routes, [('Barge', 'Central to South Landing', 3456, [(678, 752), (3031, 3105)], 2,
                                   ('-145.76', '-15.0', '57.95', '-102.64', '2.2', '85.95', '-0.7854'))])

    def test_a_boundary_the_zone_has_no_box_for_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), {'selbina': SELBINA.replace('boundary: 485', 'boundary: 486')})
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_travel(root, NAMES)
        self.assertIn('486', str(raised.exception))

    def test_a_run_with_a_door_and_no_boundary_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), {'selbina': SELBINA.replace('      boundary: 485\n', '')})
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_travel(root, NAMES)
        self.assertIn('selbina_mhaura_boat', str(raised.exception))

    def test_runs_of_one_name_boarding_in_two_boxes_are_an_error(self):
        landing = LANDING.replace('door: _02t\n      boundary: 3\n      every:     3456\n      offset:    3000',
                                  'door: _02t\n      boundary: 2\n      every:     3456\n      offset:    3000')
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), {'carpenters_landing': landing})
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_travel(root, LANDING_NAMES)
        self.assertIn('Central to South Landing', str(raised.exception))


class Zonelines(unittest.TestCase):
    def test_each_way_out_with_where_it_is_where_it_leads_and_where_you_arrive(self):
        with tempfile.TemporaryDirectory() as tmp:
            lines = world.build_zonelines(checkout(pathlib.Path(tmp), {'selbina': WAYS + SELBINA}))
        # The facing after the arrival is left out, and the door back into Selbina is a way like any other.
        self.assertEqual(lines, [(248, ('38.989', '-14.559', '39.955'), 103, ('57.770', '-8.000', '-147.330')),
                                 (248, ('-8.000', '-3.000', '13.500'), 248, ('-8.500', '-3.000', '15.000'))])

    def test_a_way_to_a_zone_phoenix_does_not_list_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), {'selbina': WAYS.replace('valkurm_dunes', 'atlantis') + SELBINA})
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_zonelines(root)
        self.assertIn('atlantis', str(raised.exception))

    def test_a_way_without_its_arrival_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), {'selbina': WAYS.replace('    at:    [57.770, -8.000, -147.330, 3.9]\n', '') + SELBINA})
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_zonelines(root)
        self.assertIn('z6w0', str(raised.exception))

    def test_a_run_without_a_name_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), {'selbina': SELBINA.replace('selbina_mhaura_boat', 'selbina_new_boat')})
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_travel(root, NAMES)
        self.assertIn('selbina_new_boat', str(raised.exception))

    def test_a_name_without_its_run_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp))
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_travel(root, {**NAMES, 'jeuno_mars_airship': ('Airships', 'Jeuno to Mars')})
        self.assertIn('jeuno_mars_airship', str(raised.exception))

    def test_a_run_that_never_docks_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), {'selbina': SELBINA.replace('state:     docked', 'state:     waiting')})
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_travel(root, NAMES)
        self.assertIn('docked', str(raised.exception))


class Guilds(unittest.TestCase):
    def test_each_shop_with_its_guild_place_hours_and_holiday(self):
        with tempfile.TemporaryDirectory() as tmp:
            shops = world.build_guilds(checkout(pathlib.Path(tmp)))
        # An alias draws on its shop and keeps its hours; Firesday is 0 and Lightningday 5.
        self.assertEqual(shops, [('Alchemy', 'Wahraga, Gathweeda', 'Aht Urhgan Whitegate', 8, 23, 5),
                                 ('Woodworking', 'Dehbi Moshal', 'Al Zahbi', 6, 21, 0),
                                 ('Woodworking', 'Chaupire', "Northern San d'Oria", 6, 21, 0)])

    def test_the_goblins_who_sell_chips_are_left_out(self):
        shops = GUILD_SHOPS.replace("\n}\n", "\n    ['Gaudylox'] =\n    {\n        hours   = { 11, 22 },\n"
                                    "        holiday = xi.day.FIRESDAY,\n        stock   = {},\n    },\n}\n")
        scripts = {**NPC_SCRIPTS, 'Northern_San_dOria/npcs/Gaudylox.lua':
                   "-- Area: Northern San d'Oria\n--  NPC: Gaudylox\n-- Standard merchant, though he acts like a guild merchant\n"}
        with tempfile.TemporaryDirectory() as tmp:
            kept = world.build_guilds(checkout(pathlib.Path(tmp), shops=shops, scripts=scripts))
        self.assertEqual([row[1] for row in kept], ['Wahraga, Gathweeda', 'Dehbi Moshal', 'Chaupire'])

    def test_tenshodo_then_linkshell_come_after_the_craft_guilds(self):
        shops = GUILD_SHOPS.replace("\n}\n", "\n    ['Achika'] =\n    {\n        hours   = { 1, 23 },\n"
                                    "        holiday = xi.day.FIRESDAY,\n        stock   = {},\n    },\n"
                                    "    ['Chimichiri'] =\n    {\n        hours   = { 1, 23 },\n"
                                    "        holiday = xi.day.FIRESDAY,\n        stock   = {},\n    },\n}\n")
        scripts = {**NPC_SCRIPTS,
                   'Lower_Jeuno/npcs/Achika.lua': '-- Area: Lower Jeuno\n--  NPC: Achika\n-- Linkshell merchant\n',
                   'Norg/npcs/Chimichiri.lua': '-- Area: Norg\n--  NPC: Chimichiri\n-- Tenshodo Merchant\n'}
        with tempfile.TemporaryDirectory() as tmp:
            kinds = [row[0] for row in world.build_guilds(checkout(pathlib.Path(tmp), shops=shops, scripts=scripts))]
        self.assertEqual(kinds, ['Alchemy', 'Woodworking', 'Woodworking', 'Tenshodo', 'Linkshell'])

    def test_a_merchant_of_no_kind_it_knows_is_an_error(self):
        scripts = dict(NPC_SCRIPTS)
        scripts['Al_Zahbi/npcs/Dehbi_Moshal.lua'] = '-- Area: Al Zahbi\n--  NPC: Dehbi Moshal\n-- Juggling Guild\n'
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_guilds(checkout(pathlib.Path(tmp), scripts=scripts))
        self.assertIn('Dehbi_Moshal', str(raised.exception))

    def test_a_shop_without_its_npc_script_is_an_error(self):
        scripts = {path: text for path, text in NPC_SCRIPTS.items() if 'Chaupire' not in path}
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_guilds(checkout(pathlib.Path(tmp), scripts=scripts))
        self.assertIn('Chaupire', str(raised.exception))

    def test_an_alias_of_no_shop_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), shops=GUILD_SHOPS.replace("sharedStock = 'Wahraga'", "sharedStock = 'Nobody'"))
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_guilds(root)
        self.assertIn('Nobody', str(raised.exception))


class Write(unittest.TestCase):
    def test_writes_all_four_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / 'out'
            world.write(out, [('Boats', 'Selbina to Mhaura', 1152, [(961, 2)], 248, SELBINA_BOX)],
                        [('Woodworking', 'Chaupire', "Northern San d'Oria", 6, 21, 0)], [16713, 16928],
                        [(248, ('38.989', '-14.559', '39.955'), 103, ('57.770', '-8.000', '-147.330'))])
            self.assertEqual((out / 'phoenix_turnin_hq.tsv').read_text(encoding='utf-8'), 'item\n16713\n16928\n')
            self.assertEqual((out / 'phoenix_travel.tsv').read_text(encoding='utf-8'),
                             'group\tname\tevery\tdepartures\tzone\tbox\n'
                             'Boats\tSelbina to Mhaura\t1152\t961:2\t248\t-2.9,-6.6,-77.7,19.6,0.1,-59.5\n')
            self.assertEqual((out / 'phoenix_zonelines.tsv').read_text(encoding='utf-8'),
                             'zone\tfrom\tto\tat\n248\t38.989,-14.559,39.955\t103\t57.770,-8.000,-147.330\n')
            self.assertEqual((out / 'phoenix_guilds.tsv').read_text(encoding='utf-8'),
                             'guild\tshops\tzone\topen\tclose\tholiday\n'
                             "Woodworking\tChaupire\tNorthern San d'Oria\t6\t21\t0\n")


@unittest.skipUnless((REAL / 'scripts' / 'data' / 'guild_shops.lua').is_file(), 'no Phoenix checkout')
class RealCheckout(unittest.TestCase):
    def test_every_run_with_a_door_has_a_name(self):
        routes = {name: (every, departures) for _, name, every, departures, _, _ in world.build_travel(REAL)}
        # Phoenix's Jeuno airship to San d'Oria: docked 26 s and departing 180 s after its 2 s offset.
        self.assertEqual(routes["Jeuno to San d'Oria"], (864, [(28, 182)]))
        self.assertEqual(len(routes['Central to South Landing'][1]), 2)

    def test_every_route_has_its_zone_and_box_and_its_times_are_the_data_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp)
            world.write(out, world.build_travel(REAL), [], [], [])
            written = [line.split('\t') for line in (out / 'phoenix_travel.tsv').read_text(encoding='utf-8').splitlines()]
        kept = [line.split('\t') for line in (ROOT / 'data' / 'phoenix_travel.tsv').read_text(encoding='utf-8').splitlines()]
        self.assertEqual(written, kept)
        places = {row[1]: (row[4], row[5]) for row in written}
        # Port Jeuno (246) and its San d'Oria berth, box 474 of scripts/zones/Port_Jeuno/Zone.lua; Port Windurst's is turned.
        self.assertEqual(places["Jeuno to San d'Oria"], ('246', '-84.1,7.1,113.1,-51.9,12.9,141.2'))
        self.assertEqual(places['Windurst to Jeuno'], ('240', '235.43,-6.8,53.05,263.51,-1.0,85.3,-2.3562'))

    def test_port_jeunos_way_into_lower_jeuno(self):
        # z6u2 of data/zones/port_jeuno/zone.yaml: Port Jeuno is 246 and Lower Jeuno 245.
        self.assertIn((246, ('-150.994', '-6.324', '-22.820'), 245, ('27.891', '-2.635', '42.423')), world.build_zonelines(REAL))

    def test_every_guild_shop_has_a_kind(self):
        shops = world.build_guilds(REAL)
        self.assertEqual(len(shops), 38)  # 43 NPCs, two of them sharing another's shop and three goblins selling chips
        self.assertIn(('Woodworking', 'Chaupire', "Northern San d'Oria", 6, 21, 0), shops)


class HighQuality(unittest.TestCase):
    def test_the_high_quality_of_each_pair_of_turn_ins_is_the_one_a_recipe_gives_as_the_others(self):
        with tempfile.TemporaryDirectory() as tmp:
            high = world.build_high_quality(checkout(pathlib.Path(tmp)))
        # Hellfire Axe over Inferno Axe, listed first; Hellfire Sword over Inferno Sword, worth the same.
        self.assertEqual(high, [16713, 16928])

    def test_a_pair_no_recipe_links_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), recipes=RECIPES.splitlines()[0] + '\n')
            with self.assertRaises(world.WorldDataError) as raised:
                world.build_high_quality(root)
        self.assertIn('16594', str(raised.exception))
