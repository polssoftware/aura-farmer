# Aura Farmer 1.0.0

Aura Farmer is a one-knob atmospheric buildup effect by polS Software for 64-bit Windows VST3 hosts.

## Install and use

1. Extract the Windows VST3 ZIP and copy the entire `Aura Farmer.vst3` bundle to `C:\Program Files\Common Files\VST3` or a VST3 location configured in your host.
2. Rescan plug-ins and insert **Aura Farmer** as an audio effect.
3. Automate **Aura** from 0% to 100% across a buildup, then return it to 0% on the drop. Double-clicking the knob also resets it. The power button toggles bypass while preserving Aura.

At 0%, the audio passes through at unity with its original stereo image. A rapid return to 0% restores the direct signal and clears the effect within approximately 20 ms. The plug-in reports zero latency. The reverb and grain delays are part of the effect.

## Build from source

Install CMake 3.22 or later and Visual Studio 2022 with Desktop development with C++ and a Windows SDK. Run these commands from the extracted source directory.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target AuraFarmer_VST3 --parallel 1
```

CMake fetches JUCE 8.0.12 by default. For an offline build, add `-DJUCE_DIR=C:/path/to/JUCE` when configuring. The bundle is generated in `build/AuraFarmer_artefacts/Release/VST3`. The interface draws its graphics in code and requires no external assets.

