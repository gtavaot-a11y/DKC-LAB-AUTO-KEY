# DKC Lab: Auto Key

VST3 plugin (and standalone app) that detects the key and BPM of incoming audio.
Shows key, Camelot code, scale notes and BPM. Sends the scale as MIDI or a draggable .mid file
for Auto-Tune Pro / Artist "Learn Scale".

## Build on GitHub
1. Push this folder to a GitHub repo (branch `main`).
2. Open the **Actions** tab. The **Build DKC Lab Auto Key** workflow builds Windows, macOS and Linux.
3. Download the plugin from the finished run's **Artifacts** section.
4. For a Release page with zips: `git tag v1.0.0 && git push origin v1.0.0`.

## Install
- Windows: copy `DKC Lab Auto Key.vst3` to `C:\Program Files\Common Files\VST3`
- macOS: copy to `/Library/Audio/Plug-Ins/VST3` then run `xattr -cr "/Library/Audio/Plug-Ins/VST3/DKC Lab Auto Key.vst3"` (build is unsigned)
- Linux: copy to `~/.vst3`

## Build locally
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
