"""Build and run the host test for the Stories app logic (main/apps/story_logic.cc)."""

import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


@unittest.skipUnless(shutil.which("g++"), "g++ is not installed")
class StoryLogicTest(unittest.TestCase):
    def test_story_logic(self):
        with tempfile.TemporaryDirectory() as temp:
            binary = Path(temp) / "story_logic_test"
            subprocess.run(
                ["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                 f"-I{ROOT / 'main/apps'}", str(ROOT / "main/apps/story_logic.cc"),
                 str(ROOT / "scripts/tests/story_logic_test.cc"), "-o", str(binary)],
                check=True, capture_output=True, text=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_first_english_story(self):
        # The catalogue is generated; the constant after it must follow.
        text = (ROOT / "main/music/music_library.cc").read_text(encoding="utf-8")
        table = text[text.index("kStories[] = {"):text.index("constexpr size_t kStoryCount")]
        vietnamese = table[:table.index("// English")]
        constant = re.search(r"kFirstEnglishStory = (\d+);", text)
        self.assertEqual(len(re.findall(r'^    \{"', vietnamese, re.M)), int(constant.group(1)))


if __name__ == "__main__":
    unittest.main()
