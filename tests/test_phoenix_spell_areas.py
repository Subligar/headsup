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

    def module(self, root: pathlib.Path, text: str) -> None:
        module = root / 'modules' / 'era' / 'data' / 'abyssea' / 'spells.yaml'
        module.parent.mkdir(parents=True, exist_ok=True)
        module.write_text(text, encoding='utf-8')

    # As Phoenix's era Abyssea module of 2026-12-28 reverts the songs to single target.
    def test_a_loaded_module_merges_its_area_changes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), init='era/data\nera/data/abyssea\n')
            self.module(root, 'spells:\n  diaga: {cast_time: 4, aoe: null, aoe_ability: null}\n'
                              '  cura:  {targets: [self], enmity: {cumulative: 1, volatile: 300}}\n')
            self.assertEqual(areas.build(root), [(475, 100, 0x1)])
            self.module(root, 'spells:\n  cura: {aoe_ability: accession}\n')
            self.assertEqual(areas.build(root), [(33, 100, 0x4)])

    def test_a_module_that_clears_only_the_ability_keeps_the_area(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), SPELLS.replace('  diaga:\n    id:          33\n',
                                                              '  diaga:\n    id:          33\n    aoe_ability: x\n'),
                            init='era/data\nera/data/abyssea\n')
            self.assertEqual(len(areas.build(root)), 1)
            self.module(root, 'spells:\n  diaga: {aoe_ability: null}  # era\n')
            self.assertEqual(areas.build(root), [(33, 100, 0x4), (475, 100, 0x1 | 0x2)])

    def test_an_area_change_it_cannot_read_is_refused(self):
        for text in ('spells:\n  diaga:\n    aoe: null\n', 'spells:\n  diaga: {cast_time: 4,\n          aoe: null}\n'):
            with tempfile.TemporaryDirectory() as tmp:
                root = checkout(pathlib.Path(tmp), init='era/data\nera/data/abyssea\n')
                self.module(root, text)
                with self.assertRaises(areas.SpellAreaDataError):
                    areas.build(root)

    def test_a_module_init_txt_does_not_load_changes_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp))
            self.module(root, 'spells:\n  diaga: {aoe: null}\n')
            self.assertEqual(len(areas.build(root)), 2)

    def test_a_module_that_gives_an_area_of_its_own_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), init='era/data\nera/data/abyssea\n')
            self.module(root, 'spells:\n  cure: {aoe: {affects: [party], sphere: {origin: target, radius: 10}}}\n')
            with self.assertRaises(areas.SpellAreaDataError) as raised:
                areas.build(root)
        self.assertIn('cure', str(raised.exception))

    def test_writes_the_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / 'out'
            areas.write(out, [(33, 100, 4), (475, 100, 3)])
            self.assertEqual((out / 'phoenix_spell_areas.tsv').read_text(encoding='utf-8'),
                             'spell\tradius\ttargets\n33\t100\t4\n475\t100\t3\n')


if __name__ == '__main__':
    unittest.main()
