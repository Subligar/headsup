import pathlib
import re
import unittest

from tooling import ROOT

REAL = pathlib.Path.home() / '.cache' / 'headsup-phoenix' / 'server'
SCRIPTS = REAL / 'scripts'
TABLE = (ROOT / 'src' / 'currency_events.cpp').read_text(encoding='utf-8')


def zone_numbers() -> dict:
    text = (REAL / 'data' / 'enums' / 'zone.yaml').read_text(encoding='utf-8')
    return {name: int(number) for name, number in re.findall(r'^\s+(\w+):\s+(\d+)\s*$', text, re.M)}


def zone_of(folder: pathlib.Path, numbers: dict) -> int:
    ids = (folder / 'IDs.lua').read_text(encoding='utf-8')
    return numbers[re.search(r'zones\[xi\.zone\.(\w+)\]', ids).group(1).lower()]


def lua(relative: str) -> str:
    return (SCRIPTS / relative).read_text(encoding='utf-8')


def number(pattern: str, text: str) -> int:
    found = re.search(pattern, text)
    if found is None:
        raise AssertionError(f'the scripts no longer hold {pattern!r}')
    return int(found.group(1))


@unittest.skipUnless(SCRIPTS.is_dir(), 'no Phoenix server checkout in ~/.cache/headsup-phoenix/server')
class PhoenixScripts(unittest.TestCase):
    def test_the_event_table_is_phoenixs_npcs(self):
        numbers = zone_numbers()
        jeuno = numbers['port_jeuno']
        expected = set()

        # seals.lua puts a traded kind's new total in the high 16 bits of number sealId, Beastmen's (0) to Sacred (4).
        seals = lua('globals/seals.lua')
        self.assertIn('eventParams[xi.seals.sealItems[itemId][1] + 2] = bit.lshift(storedSeals + itemCount, 16)', seals)
        order = re.findall(r'\[xi\.item\.(\w+)\s*\] = \{ (\d), \d \}', seals)
        self.assertEqual([seal for seal, _ in sorted(order, key=lambda o: o[1])], ['BEASTMENS_SEAL', 'KINDREDS_SEAL',
                         'KINDREDS_CREST', 'HIGH_KINDREDS_CREST', 'SACRED_KINDREDS_CREST'])
        shami = lua('zones/Port_Jeuno/npcs/Shami.lua')
        expected.add((jeuno, number(r'eventParams = \{ (\d+),', shami), 'SealsTraded', 0, None))
        expected.add((jeuno, number(r'startEvent\((\d+), \(kindredsSeal \* 65536\) \+ beastmensSeal, '
                                    r'\(highKindredsCrest \* 65536\) \+ kindredsCrest, sacredKindredsCrest,', shami),
                      'SealTotals', 0, None))
        shemo = lua('zones/Port_Jeuno/npcs/Shemo.lua')
        self.assertIn('player:startEvent(csid, sealBit1, sealBit2, sealBit3,', shemo)
        expected.add((jeuno, number(r'eventParams = \{ (\d+),', shemo), 'SealsTraded', 0, None))
        expected.add((jeuno, number(r'local csid\s*=\s*(\d+)', shemo), 'SealTotals', 0, None))

        sagheera = lua('zones/Port_Jeuno/npcs/Sagheera.lua')
        for last in ('total', 'storedABCs'):
            call = re.search(r'startEvent\((\d+), ([^)]*), ' + last + r'\)', sagheera)
            self.assertIsNotNone(call, last)
            expected.add((jeuno, int(call.group(1)), 'Total', call.group(2).count(',') + 1, 'ancient_beastcoins'))

        # guild_points.lua: the talk event's first number is your points in the NPC's guild, a turn-in's what it earned.
        points = lua('globals/hobbies/crafting/guild_points.lua')
        self.assertIn('player:startEvent(csid, player:getCurrency(currency),', points)
        self.assertIn('player:startEvent(csid, totalPoints)', points)
        for npc in sorted(SCRIPTS.glob('zones/*/npcs/*.lua')):
            text = npc.read_text(encoding='utf-8')
            for call, told in (('guildPointOnTrigger', 'Total'), ('guildPointOnTrade', 'Gain')):
                for event, guild in re.findall(call + r'\(player,[^)]*?(\d+), xi\.guild\.(\w+)\)', text):
                    expected.add((zone_of(npc.parent.parent, numbers), int(event), told, 0, 'guild_' + guild.lower()))

        rows = {(int(zone), int(event), told, int(at), key or None) for zone, event, told, at, key in
                re.findall(r'\{(\d+), (\d+), Told::(\w+), (\d), (?:nullptr|"(\w+)")\}', TABLE)}
        self.assertEqual(len(expected), 26)
        self.assertEqual(rows, expected)

    def test_the_assault_table_is_phoenixs_assault_zones(self):
        numbers = zone_numbers()
        expected = set()
        for ids in sorted(SCRIPTS.glob('zones/*/IDs.lua')):
            found = re.search(r'ASSAULT_POINTS_OBTAINED\s*=\s*(\d+)', ids.read_text(encoding='utf-8'))
            if found:
                key = 'assault_' + ids.parent.name.split('_')[0].lower()
                expected.add((zone_of(ids.parent, numbers), int(found.group(1)), key))
        rows = {(int(zone), int(message), key) for zone, message, key in
                re.findall(r'\{(\d+), (\d+), "(assault_\w+)"\}', TABLE)}
        self.assertEqual(len(expected), 5)
        self.assertEqual(rows, expected)


if __name__ == '__main__':
    unittest.main()
