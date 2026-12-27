"""Exercise the actual preview process with the installed voice and dictionary."""
import argparse
import json
import math
import os
import subprocess
import tempfile
import wave
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("app", type=Path)
parser.add_argument("root", type=Path)
args = parser.parse_args()
app, root = args.app.resolve(), args.root.resolve()
os.environ["NESORA_FURU_PATH"] = str(root)


voice = root / "voices/NesoraYura/voices/default/voice.json"
if not voice.is_file():
    voice = root / "voices/NesoraYura/voice.json"


def preview(text, settings, kana=False, adjust=False, sound=False, invalid=False, draft=None):
    with tempfile.TemporaryDirectory() as work:
        request = Path(work) / "試聴"
        job = dict(text=text, aques=kana, rules=settings, adjust=adjust, sound=sound,
                   dictionary=str(root / "dictionaries/open_jtalk_dic_utf_8-1.11"),
                   voice=str(voice))
        if draft is not None:
            job["voiceDraft"] = json.dumps(draft)
        request.write_text(json.dumps(job), encoding="utf-8")
        result = subprocess.run([app, "--preview", request], timeout=30)
        if invalid:
            assert result.returncode != 0 and request.with_suffix(".error").exists()
            return
        if result.returncode:
            raise RuntimeError(request.with_suffix(".error").read_text(encoding="utf-8"))
        if sound:
            with wave.open(str(request.with_suffix(".wav"))) as audio:
                assert audio.getframerate() == 48000 and audio.getnchannels() == 1
                assert any(audio.readframes(audio.getnframes()))
        data = json.loads(request.with_suffix(".out").read_text(encoding="utf-8"))
        assert len(data["f0"]) == data["phones"][-1]["end_frame"]
        return data


text = "今日は晴れです、明日も晴れますか？"
defaults = json.loads((Path(__file__).resolve().parents[1] / "data/defaults.json").read_text(encoding="utf-8"))
base = preview(text, defaults, sound=True)
assert base == preview(text, {})
high = preview(text, {"pitch": {"baseHz": 250}})
assert all(math.isclose(x * 1.25, y) for x, y in zip(base["f0"], high["f0"]))
adjusted = preview(text, {}, adjust=True, sound=True)
assert adjusted["f0"] != base["f0"]
original = voice.read_bytes()
draft = json.loads(original)
draft.update(matchVoiceF0=True, f0=310, intonationScale=0)
linked = preview(text, {}, adjust=True, sound=True, draft=draft)
assert all(math.isclose(x, 310) for x in linked["f0"] if x > 0)
assert preview(text, {}, adjust=False, draft=draft)["f0"] == base["f0"]
# Legacy formant keys must also work when the voice editor is not running.
legacy = json.loads(original)
for bank in legacy["formants"].values():
    for point in bank:
        if "intensity" in point:
            point["intencity"] = point.pop("intensity")
assert preview(text, {}, adjust=True, sound=True, draft=legacy) == adjusted
assert voice.read_bytes() == original
kana = preview("カ'ガ、アメ？", {"duration": {"phoneMs": {"k": 90}}}, kana=True, sound=True)
assert kana["phones"][1]["end_frame"] - kana["phones"][1]["begin_frame"] == 18
preview("ア", {"pitch": {"baseHz": 0}}, invalid=True)
preview("漢字", {}, kana=True, invalid=True)
print("Preview, voice adjustment, F0, length, WAV and invalid input checks passed.")
