# Baseline of the original tests

Recorded 2027-01-01 on Ubuntu 25.04 (not in WSL: the tests ran on a Linux server). None of the original code was changed. A test that failed here failed before Parley existed, and is not Parley's to fix.

## Moonshine, commit d8d8fa2

| Script | Result |
|---|---|
| `test-core.sh` | passed |
| `test-docs.sh` | passed (54 tests) |
| `test-python.sh` | failed: 123 passed, 4 failed, 22 errors, 2 skipped |
| `test-wasm.sh` | failed: the WebAssembly build tool (Emscripten) is not installed |

The Python failures and errors come from `OSError: PortAudio library not found`: the `sounddevice` package needs the PortAudio system library, and installing it needs administrator rights, which were not used. Among the affected tests are `test_mic_transcriber_threading.py::test_capture_callback_is_not_blocked_by_transcription`, `test_modules.py::test_agent_flow_lists_output_devices`, `test_tts_api.py::test_a_streamed_reply_after_a_cancelled_one_is_spoken_in_full` and `test_tts_api.py::test_stop_leaves_the_synthesizer_ready_for_another_streamed_reply`.

## NeMo, commit 9cb0cb0

`pytest --cpu --use_local_test_data tests/`, 13,126 items, 1 hour 36 minutes:

| Passed | Failed | Errors | Skipped | Passed although marked as expected to fail |
|---|---|---|---|---|
| 10,920 | 59 | 81 | 2,068 | 5 |

## What the machine needed

These are changes to the machine and its build settings, not to the original code.

- `CXXFLAGS="-Wno-error=stringop-overflow"` and `MOONSHINE_MANYLINUX_VERSION=2_41`.
- `peft` 0.22.0, `torchdata` 0.11.0, and `nemo_automodel` 0.7.0 from PyPI. NeMo's `pyproject.toml` names a git revision of `nemo_automodel` instead.
- `git-lfs`, and a pull of the two large C++ source files it holds.
- `numpy` below 2.4, and `patchelf`.
