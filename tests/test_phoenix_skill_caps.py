import pathlib
import tempfile
import unittest

from tooling import load

skill_caps = load('tools/phoenix/skill_caps.py')

SKILL_TYPE = 'values:\n  none:          0\n  sword:         3\n  great_axe:     6\n  katana:        9\n'
JOB = 'values:\n  none:  0\n  war:   1\n  nin:  13\n'
SKILL_RANK = 'values:\n  none:     0\n  a_plus:   1\n  a:        2\n  b_plus:   3\n'
SKILLS = ('skills:\n  ranks:\n'
          '    sword:             {war: b_plus, nin: a}\n'
          '    great_axe:         {war: a_plus}\n'
          '    katana:            {nin: a_plus}\n\n'
          '  caps:\n'
          '    1:  {a_plus:   6, a:   6, b_plus:   5}\n'
          '    2:  {a_plus:   9, a:   8, b_plus:   7}\n')
REAL = pathlib.Path.home() / '.cache' / 'headsup-phoenix' / 'server'


def checkout(root: pathlib.Path, skills: str = SKILLS) -> pathlib.Path:
    data = root / 'data'
    (data / 'enums').mkdir(parents=True)
    (data / 'skills.yaml').write_text(skills, encoding='utf-8')
    for name, text in [('skill_type', SKILL_TYPE), ('job', JOB), ('skill_rank', SKILL_RANK)]:
        (data / 'enums' / f'{name}.yaml').write_text(text, encoding='utf-8')
    return root


class Build(unittest.TestCase):
    def failure(self, skills: str) -> str:
        with tempfile.TemporaryDirectory() as tmp:
            root = checkout(pathlib.Path(tmp), skills)
            with self.assertRaises(skill_caps.SkillCapDataError) as raised:
                skill_caps.build(root)
        return str(raised.exception)

    def test_writes_ranks_by_skill_and_job_and_caps_by_level(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / 'out'
            skill_caps.write(out, *skill_caps.build(checkout(pathlib.Path(tmp))))
            # sword 3, great_axe 6, katana 9; war 1, nin 13; a_plus 1, a 2, b_plus 3.
            self.assertEqual((out / 'phoenix_skill_ranks.tsv').read_text(encoding='utf-8'),
                             'skill\tjob\trank\n3\t1\t3\n3\t13\t2\n6\t1\t1\n9\t13\t1\n')
            self.assertEqual((out / 'phoenix_skill_caps.tsv').read_text(encoding='utf-8'),
                             'level\t1\t2\t3\n1\t6\t6\t5\n2\t9\t8\t7\n')

    def test_an_unknown_rank_is_an_error(self):
        self.assertIn('s_plus', self.failure(SKILLS.replace('war: a_plus', 'war: s_plus')))
        self.assertIn('s_plus', self.failure(SKILLS.replace('b_plus:   7', 's_plus:   7')))

    def test_an_unknown_job_or_skill_is_an_error(self):
        self.assertIn('geo', self.failure(SKILLS.replace('nin: a_plus', 'geo: a_plus')))
        self.assertIn('riding', self.failure(SKILLS.replace('katana:  ', 'riding:  ')))

    def test_a_missing_level_is_an_error(self):
        self.assertIn('level 2', self.failure(SKILLS.replace('    2:', '    3:')))

    def test_a_level_without_every_rank_is_an_error(self):
        self.assertIn('b_plus', self.failure(SKILLS.replace(', b_plus:   7', '')))

    @unittest.skipUnless((REAL / 'data' / 'skills.yaml').is_file(), 'no Phoenix checkout')
    def test_the_real_checkout(self):
        ranks, caps = skill_caps.build(REAL)
        self.assertIn((3, 1, 4), ranks)  # WAR's Sword is B
        self.assertIn((6, 1, 1), ranks)  # WAR's Great Axe is A+
        self.assertEqual(len(caps), 99)
        self.assertEqual(caps[74][1], 276)  # level 75, A+
        self.assertEqual(caps[74][4], 250)  # level 75, B


if __name__ == '__main__':
    unittest.main()
