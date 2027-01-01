# Parley

A speech library for Blood that puts Moonshine and NVIDIA NeMo (Parakeet) behind one API. It is a proof of concept and is not ready for use.

## Build and test on Windows

The engine DLLs (`moonshine.dll`, `onnxruntime.dll` and the C++ runtime) are not in this repository. Put them in one folder and name that folder in `PARLEY_DLLS`; without it, Parley looks beside the program.

```bash
export BLOOD_DB="$HOME/.parley-blood-db" PARLEY_DLLS="D:/work/Favorites/artefacts/Repos/asr/parley-dlls"
blood check
blood test parley --skip-tag models
blood test parley --tag models   # needs the models and recordings
```
