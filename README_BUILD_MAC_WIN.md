# VoxPaint Cross-Platform (Windows + macOS Universal)

**Team Audio Wave** — https://t.me/AudioWavePro

## Supported Formats & DAWs
- **Windows (x64):** `VST3` + `Standalone (.exe)` — FL Studio, Ableton Live, Cubase, Studio One, Reaper, Bitwig.
- **macOS (Universal Apple Silicon `arm64` + Intel `x86_64`):** `VST3` + `AU (.component)` + `Standalone (.app)` — Logic Pro, GarageBand, FL Studio, Ableton Live, Cubase, Studio One, Reaper.
- **Bus Layouts:** Stereo-to-Stereo, Mono-to-Stereo (Logic Pro / Mono Vocal tracks), and Mono-to-Mono.

## Local Windows Build (MSYS2 UCRT64 CMake + Ninja)
```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_C_COMPILER="C:/msys64/ucrt64/bin/gcc.exe" `
  -DCMAKE_CXX_COMPILER="C:/msys64/ucrt64/bin/g++.exe"
cmake --build build --target VoxPaint_VST3 VoxPaint_Standalone VoxPaintTest -j 8
.\build\VoxPaintTest_artefacts\Release\VoxPaintTest.exe
```

## Build macOS Universal (`.vst3` + `.component` AU + `.dmg`)
On any Mac (or automatically via `.github/workflows/build.yml` on GitHub Actions `macos-latest`):
```bash
git clone --depth 1 --branch 8.0.9 https://github.com/juce-framework/JUCE.git JUCE
cmake -B build-mac -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET="11.0"
cmake --build build-mac --config Release --target VoxPaint_VST3 VoxPaint_AU VoxPaint_Standalone -j
```
Outputs:
- `build-mac/VoxPaint_artefacts/Release/VST3/VoxPaint.vst3` -> `~/Library/Audio/Plug-Ins/VST3/`
- `build-mac/VoxPaint_artefacts/Release/AU/VoxPaint.component` -> `~/Library/Audio/Plug-Ins/Components/`
- `build-mac/VoxPaint_artefacts/Release/Standalone/VoxPaint.app` -> `/Applications/`
