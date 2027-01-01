# The original tests

These scripts run the tests of Moonshine and NeMo without changing them, so that Parley's behaviour can be compared with a known starting point. Each works on its own copy under `~/parley-originals` (or `PARLEY_ORIGINALS`). Run them in WSL.

| Script | Tests | Pinned commit |
|---|---|---|
| `run-moonshine.sh [moonshine folder]` | core, Python, WASM and documentation tests | d8d8fa2 |
| `run-nemo.sh [nemo-speech folder]` | `pytest --cpu --use_local_test_data tests/` | 9cb0cb0 |

The first run downloads several gigabytes. The recorded results are in [baseline.md](baseline.md).
