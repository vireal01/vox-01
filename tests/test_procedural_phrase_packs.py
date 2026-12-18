import copy
import importlib.util
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets/text"
SPEC = importlib.util.spec_from_file_location("build_phrase_packs", ROOT / "scripts/build_phrase_packs.py")
COMPILER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(COMPILER)


class PhrasePackTest(unittest.TestCase):
    def setUp(self):
        self.pack = json.loads((ASSETS / "cyberpunk.json").read_text())

    def test_tables_are_deterministic(self):
        self.assertEqual(COMPILER.render(ASSETS), COMPILER.render(ASSETS))

    def test_bank_length_boundary(self):
        self.pack["bank"].append({"text": "A" + 58 * "a" + ".", "weight": 1, "syllables_hint": 1})
        COMPILER.compile_pack("cyberpunk", self.pack)
        self.pack["bank"][-1]["text"] += "."
        with self.assertRaisesRegex(ValueError, "invalid text"):
            COMPILER.compile_pack("cyberpunk", self.pack)

    def test_rejects_bad_content(self):
        def replace(path, value):
            data = copy.deepcopy(self.pack)
            target = data
            for key in path[:-1]:
                target = target[key]
            target[path[-1]] = value
            return data

        cases = [
            (("schema_version",), 2, "schema version"),
            (("id",), "space", "match its filename"),
            (("lexicon", "adjective"), [], "missing category"),
            (("lexicon", "verb", 0, "accepts"), ["unknown"], "invalid tags"),
            (("lexicon", "count_noun", 0, "plural"), "", "invalid text"),
            (("templates", 0, "slots"), ["unknown"], "unsupported slot"),
            (("templates", 1, "id"), 1, "duplicate template ID"),
            (("bank",), [], "bank must be nonempty"),
            (("bank", 0, "weight"), 0, "invalid positive integer"),
            (("bank", 0, "text"), "Neon ghosts..", "invalid text"),
            (("bank", 0, "text"), "Neon ghöst.", "invalid text"),
            (("bank", 0, "fallback"), False, "short fallback phrases"),
        ]
        for path, value, message in cases:
            with self.subTest(path=path, value=value), self.assertRaisesRegex(ValueError, message):
                COMPILER.compile_pack("cyberpunk", replace(path, value))

    def test_rejects_known_tags_without_matching_nouns(self):
        for category in ("mass_noun", "count_noun"):
            for noun in self.pack["lexicon"][category]:
                noun["tags"] = ["entity"]
        with self.assertRaisesRegex(ValueError, "verb has unmatched object tags"):
            COMPILER.compile_pack("cyberpunk", self.pack)


if __name__ == "__main__":
    unittest.main()
