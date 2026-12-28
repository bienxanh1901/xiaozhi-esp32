import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GENERATOR = ROOT / "scripts/gen_lang.py"


class GenLangTest(unittest.TestCase):
    def generate(self, *args):
        """Runs the generator on a tiny project with one text and two prompts."""
        with tempfile.TemporaryDirectory() as tmp:
            assets = Path(tmp) / "main/assets"
            for code, text in (("en-US", 'Say "%s"'), ("vi-VN", 'Nói "%s"')):
                folder = assets / "locales" / code
                folder.mkdir(parents=True)
                (folder / "language.json").write_text(
                    json.dumps({"language": {"type": code}, "strings": {"HINT": text}}),
                    encoding="utf-8")
                (folder / "welcome.ogg").touch()
            (assets / "common").mkdir()
            (assets / "common/popup.ogg").touch()
            output = assets / "lang_config.h"
            subprocess.run([sys.executable, str(GENERATOR), "--language", "vi-VN",
                            "--output", str(output), *args], check=True, capture_output=True)
            return output.read_text(encoding="utf-8")

    def test_one_language(self):
        header = self.generate()
        self.assertIn('constexpr const char* CODE = "vi-VN";', header)
        self.assertIn(r'constexpr const char* HINT = "Nói \"%s\"";', header)
        self.assertNotIn("UseEnglish", header)

    def test_switch_to_english(self):
        header = self.generate("--switch-english")
        self.assertIn('inline const char* CODE = "vi-VN";', header)
        self.assertIn(r'inline const char* HINT = "Nói \"%s\"";', header)
        switch = header[header.index("inline void UseEnglish()"):]
        self.assertIn('CODE = "en-US";', switch)
        self.assertIn(r'Strings::HINT = "Say \"%s\"";', switch)
        self.assertIn("Sounds::OGG_WELCOME = std::string_view(ogg_en_us_welcome_start", switch)
        # A prompt shared by all the languages does not change.
        self.assertIn("static const std::string_view OGG_POPUP", header)
        self.assertNotIn("OGG_POPUP", switch)


if __name__ == "__main__":
    unittest.main()
