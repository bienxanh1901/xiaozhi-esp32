#!/usr/bin/env python3
"""Generate the English app's word clips (main/apps/english_assets/audio/en_<word>.ogg).

Reads the English words from main/apps/english_words.cc, speaks each with
edge-tts (Microsoft's online neural voices) and converts it to the Opus/OGG
format the firmware plays (16 kHz mono, 60 ms frames, like scripts/mp3_to_ogg.sh).
The clips are packed into the assets partition by main/CMakeLists.txt.

Needs network access, ffmpeg, and edge-tts (pip install edge-tts).

    python3 scripts/gen_english_audio.py            # only missing clips
    python3 scripts/gen_english_audio.py --force    # all clips again
"""

import argparse
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WORDS = ROOT / "main/apps/english_words.cc"
OUT = ROOT / "main/apps/english_assets/audio"
# For the board's small speaker, in order: trim the silence before and after
# the word, so it plays as soon as it is tapped; cut the low end the speaker
# cannot play (it only muddies the sound); lift the 2-4 kHz range where
# consonants are heard; and even out loud and soft syllables. The clip is then
# raised until its peak is just under full scale (normalize()): edge-tts
# output is quiet, about -25 dB on average, and was hard to hear on the board.
FILTERS = ",".join([
    "silenceremove=start_periods=1:start_threshold=-45dB",
    "areverse",
    "silenceremove=start_periods=1:start_threshold=-50dB",
    "areverse",
    "highpass=f=180",
    "equalizer=f=3000:t=q:w=1.2:g=5",
    "acompressor=threshold=-30dB:ratio=6:attack=3:release=60:makeup=8dB",
])
PEAK_DB = -1.0


def max_volume(path):
    """Peak level of an audio file in dB (0 is full scale)."""
    result = subprocess.run(["ffmpeg", "-hide_banner", "-i", str(path), "-af", "volumedetect",
                             "-f", "null", "-"], capture_output=True, text=True, check=True)
    match = re.search(r"max_volume: (-?[0-9.]+) dB", result.stderr)
    if not match:
        sys.exit(f"could not measure {path}")
    return float(match.group(1))


# Asset names are at most 31 characters (char[32] in the assets table).
MAX_NAME = 31


def clip_name(word):
    """Must match ClipName() in main/apps/english_app.cc: lower case, spaces as
    underscores, punctuation dropped."""
    return "en_" + re.sub(r"[^a-z_]", "", word.lower().replace(" ", "_")) + ".ogg"


def read_words():
    # Entries look like {"red", "màu đỏ", ...} or {"Thank you!", "cảm ơn", ...}:
    # the first string is English, spoken as written.
    words = re.findall(r'\{"([A-Za-z\' ,.!?]+)",\s*"', WORDS.read_text(encoding="utf-8"))
    return list(dict.fromkeys(words))  # Unique, in order


def speak(edge_tts, voice, rate, word, mp3):
    """Speaks `word` into `mp3`, retrying: the online service fails now and then."""
    for attempt in range(5):
        result = subprocess.run([edge_tts, "--voice", voice, f"--rate={rate}", "--text", word,
                                 "--write-media", str(mp3)], capture_output=True, text=True)
        if result.returncode == 0 and mp3.exists() and mp3.stat().st_size > 0:
            return
        time.sleep(2 * (attempt + 1))
    sys.exit(f"edge-tts failed for {word!r}: {result.stderr.strip()[-300:]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--voice", default="en-US-JennyNeural", help="edge-tts voice (a clear adult voice: easier to understand on the small speaker than a child's)")
    parser.add_argument("--rate", default="-20%", help="speaking rate, slower helps learners")
    parser.add_argument("--force", action="store_true", help="regenerate existing clips")
    args = parser.parse_args()

    edge_tts = shutil.which("edge-tts")
    if not edge_tts or not shutil.which("ffmpeg"):
        sys.exit("edge-tts and ffmpeg must be on PATH")

    words = read_words()
    if not words:
        sys.exit(f"no words found in {WORDS}")
    OUT.mkdir(parents=True, exist_ok=True)
    wanted = set()
    with tempfile.TemporaryDirectory() as temp:
        for word in words:
            name = clip_name(word)
            if len(name) > MAX_NAME:
                sys.exit(f"clip name too long for the assets table: {name}")
            wanted.add(name)
            target = OUT / name
            if target.exists() and not args.force:
                continue
            mp3 = Path(temp) / "word.mp3"
            speak(edge_tts, args.voice, args.rate, word, mp3)
            wav = Path(temp) / "word.wav"
            subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(mp3),
                            "-af", FILTERS, str(wav)], check=True)
            gain = PEAK_DB - max_volume(wav)
            subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(wav),
                            "-af", f"volume={gain:.1f}dB,alimiter=limit=0.9",
                            "-c:a", "libopus", "-b:a", "16k", "-ac", "1", "-ar", "16000",
                            "-frame_duration", "60", str(target)], check=True)
            print(f"{name}: {target.stat().st_size} bytes")

    stale = [p for p in OUT.glob("en_*.ogg") if p.name not in wanted]
    for path in stale:
        path.unlink()
        print(f"removed {path.name}")
    total = sum(p.stat().st_size for p in OUT.glob("en_*.ogg"))
    print(f"{len(wanted)} clips, {total // 1024} KB in {OUT.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
