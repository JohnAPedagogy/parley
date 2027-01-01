"""Writes what Moonshine's own Python hears in the test recordings, for the Blood test that compares parley with it.

    python originals/compare.py MOONSHINE_FOLDER DLL_FOLDER MODEL_FOLDER OUT.json

Nothing is downloaded. The package is read from Moonshine's source folder and copied, with the library files, into
a temporary folder, so that neither folder is changed. Modules that only downloading needs are replaced by empty
stand-ins if they are not installed.
"""

import importlib
import json
import shutil
import sys
import tempfile
import types
from pathlib import Path

RECORDINGS = ["beckett.wav", "two_cities.wav", "two_cities_16k.wav"]


def stand_in(name):
    try:
        importlib.import_module(name)
    except ImportError:
        module = types.ModuleType(name)
        module.__getattr__ = lambda attribute: type(attribute, (Exception,), {})
        sys.modules[name] = module


def main():
    moonshine, dlls, model, out = (Path(p).resolve() for p in sys.argv[1:5])
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        package = Path(folder) / "moonshine_voice"
        shutil.copytree(moonshine / "language-bindings/python/src/moonshine_voice", package)
        for library in dlls.glob("*.dll"):
            shutil.copy(library, package)
        sys.path.insert(0, folder)
        for name in ["filelock", "requests", "tqdm", "platformdirs", "sounddevice"]:
            stand_in(name)
        from moonshine_voice.moonshine_api import ModelArch
        from moonshine_voice.transcriber import Transcriber
        from moonshine_voice.utils import load_wav_file

        transcriber = Transcriber(str(model), ModelArch.MEDIUM_STREAMING, options={"word_timestamps": "true"})
        heard = []
        for name in RECORDINGS:
            audio, rate = load_wav_file(moonshine / "test-assets" / name)
            transcript = transcriber.transcribe_without_streaming(audio, rate)
            words = [
                {"text": w.word, "start": w.start, "end": w.end}
                for line in transcript.lines
                for w in (line.words or [])
            ]
            heard.append({"file": name, "words": words})
        out.write_text(json.dumps(heard, indent=1), encoding="utf-8")
        print({one["file"]: len(one["words"]) for one in heard})


if __name__ == "__main__":
    main()
