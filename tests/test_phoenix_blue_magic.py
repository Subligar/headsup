import pathlib
import tempfile
import unittest

from tooling import load

blue = load('tools/phoenix/blue_magic.py')

# As Phoenix's data/spells.yaml and data/mob_skills.yaml of 2026-12-28 hold them, with a made-up second spell that
# Venom Shell's skill also teaches, and Cure, which teaches nothing.
SPELLS = """spells:
  cure:
    id:          1
    targets:     [self, player_party]

  venom_shell:
    id:          513
    group:       blue
    blue_magic:
      learned_from: [venom_shell_1]
      set_points:   3

  head_butt:
    id:          623
    group:       blue
    blue_magic:
      learned_from: [head_butt_quadav, venom_shell_1]
      set_points:   3
"""
SKILLS = """mob_skills:
  head_butt_quadav:
    id:          612
    animation:   356

  venom_shell_1:
    id:         505
    name:       venom_shell
"""
REAL = pathlib.Path.home() / '.cache' / 'headsup-phoenix' / 'server'


class Parse(unittest.TestCase):
    def test_each_skill_teaches_its_lowest_spell(self):
        self.assertEqual(blue.parse(SPELLS, SKILLS), {505: 513, 612: 623})

    def test_a_skill_mob_skills_does_not_list_is_an_error(self):
        with self.assertRaises(blue.BlueMagicError) as raised:
            blue.parse(SPELLS, SKILLS.replace('head_butt_quadav:', 'head_butt:'))
        self.assertIn('head_butt_quadav', str(raised.exception))

    def test_spells_with_no_blue_magic_are_an_error(self):
        with self.assertRaises(blue.BlueMagicError):
            blue.parse('spells:\n  cure:\n    id: 1\n', SKILLS)

    def test_writes_the_table_by_skill(self):
        with tempfile.TemporaryDirectory() as tmp:
            blue.write(pathlib.Path(tmp), {256: 519, 4: 513})
            self.assertEqual((pathlib.Path(tmp) / 'phoenix_blue_magic.tsv').read_text(encoding='utf-8'),
                             'skill\tspell\n4\t513\n256\t519\n')

    @unittest.skipUnless((REAL / 'data' / 'mob_skills.yaml').is_file(), 'no Phoenix checkout')
    def test_the_real_checkout(self):
        spells = blue.parse((REAL / 'data' / 'spells.yaml').read_text(encoding='utf-8'),
                            (REAL / 'data' / 'mob_skills.yaml').read_text(encoding='utf-8'))
        self.assertEqual(spells[264], 584)  # Sheep Song teaches Sheep Song


if __name__ == '__main__':
    unittest.main()
