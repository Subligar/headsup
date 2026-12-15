import pathlib
import tempfile
import unittest

from tooling import load

areas = load('tools/phoenix/spell_areas.py')

TARGET_TYPES = ('meta:\n  flags: true\n\nvalues:\n  none:                    0x0000\n  self:                    0x0001\n'
                '  player_party:            0x0002\n  enemy:                   0x0004\n')
# As Phoenix's data/spells.yaml of 2026-12-14 holds them: Cura's circle around its target, Diaga's, Venom Shell's
# around its caster, Claw Cyclone's cone, Cure's Accession and Foe Requiem II, which takes none.
SPELLS = """meta:
  version: 1

spells:
  cure:
    id:          1
    targets:     [self, player_party]
    aoe_ability: accession
    animation:   1

  diaga:
    id:          33
    targets:     [enemy]
    range:       20
    aoe:
      affects: [hostile]
      sphere:  {origin: target, radius: 10}
    message:   magic_dmg

  cura:
    id:          475
    targets:     [self, player_party]
    aoe:
      affects: [self, party]
      sphere:  {origin: target, radius: 10}

  venom_shell:
    id:          513
    targets:     [enemy]
    aoe:
      affects: [hostile]
      sphere:  {origin: caster, radius: 5}

  claw_cyclone:
    id:          522
    targets:     [enemy]
    aoe:
      affects: [hostile]
      cone:    {origin: front, distance: 5}

  foe_requiem_ii:
    id:          369
    targets:     [enemy]
"""


def checkout(root: pathlib.Path, spells: str = SPELLS, init: str = 'era/data\n') -> pathlib.Path:
    for path, text in [('data/spells.yaml', spells), ('data/enums/target_type.yaml', TARGET_TYPES),
                       ('modules/init.txt', init)]:
        (root / path).parent.mkdir(parents=True, exist_ok=True)
        (root / path).write_text(text, encoding='utf-8')
    return root


class Build(unittest.TestCase):
    def test_spells_with_a_circle_around_their_target(self):
        with tempfile.TemporaryDirectory() as tmp:
            rows = areas.build(checkout(pathlib.Path(tmp)))
        self.assertEqual(rows, [(33, 100, 0x4), (475, 100, 0x1 | 0x2)])

    def test_an_area_it_cannot_read_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), SPELLS.replace('sphere:  {origin: target, radius: 10}\n    message',
                                                              'ring:    {origin: target, radius: 10}\n    message'))
            with self.assertRaises(areas.SpellAreaDataError) as raised:
                areas.build(root)
        self.assertIn('diaga', str(raised.exception))

    def test_a_target_type_it_does_not_know_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), SPELLS.replace('[self, player_party]\n    aoe:', '[self, pet]\n    aoe:'))
            with self.assertRaises(areas.SpellAreaDataError) as raised:
                areas.build(root)
        self.assertIn('pet', str(raised.exception))

    def test_a_loaded_module_that_changes_an_area_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), init='era/data\nera/data/toau\n')
            module = root / 'modules' / 'era' / 'data' / 'toau' / 'spells.yaml'
            module.parent.mkdir(parents=True)
            module.write_text('spells:\n  cura: {aoe_ability: accession}\n', encoding='utf-8')
            with self.assertRaises(areas.SpellAreaDataError):
                areas.build(root)
            module.write_text('spells:\n  cura: {cast_time: 4}\n', encoding='utf-8')
            self.assertEqual(len(areas.build(root)), 2)

    def test_writes_the_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / 'out'
            areas.write(out, [(33, 100, 4), (475, 100, 3)])
            self.assertEqual((out / 'phoenix_spell_areas.tsv').read_text(encoding='utf-8'),
                             'spell\tradius\ttargets\n33\t100\t4\n475\t100\t3\n')


if __name__ == '__main__':
    unittest.main()
