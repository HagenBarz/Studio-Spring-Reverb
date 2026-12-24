# Studio Spring Reverb

**Studio Spring Reverb** is a cross-platform physical-modeling, multi-tank spring reverb audio plugin (**VST3**, **AU**, **LV2**, and **Standalone**) for **Linux**, **macOS (Apple Silicon & Intel Universal)**, and **Windows**, built with C++17 and [JUCE](https://juce.com/).

It models three iconic mechanical spring tank topologies — from splashy vintage surf drip to lush studio torsional springs — complete with an asymmetric tube drive stage, a tactile **Mechanical Kick** exciter, a live animated **Spring Tank Visualizer** driven by 1D dispersive longitudinal wave physics, and an external XML preset browser inside a 19-inch studio rack UI.

![Studio Spring Reverb UI](docs/screenshot.png)

---

## Features

- **3 Switchable Physical-Modeling Spring Tank Architectures**
  - **6G15 Surf** — Raw 2-spring tank with bold initial twang, boing, and classic surf drip.
  - **Accutronics 3** — Classic 3-spring guitar-amp and dub splash tank.
  - **BX20 Studio** — Long 4-spring torsional studio tank with dense, lush diffusion.
- **Dedicated Attack Twang & Coherent Tank Physics**
  - `SpringAttackTwangUnit` models the characteristic metallic chirp/drip during the first ~25–160 ms as resting springs are struck, seamlessly dissolving into a clean, coherent main tank (zero LFO/chorus modulation).
  - Asymmetric **Tube Drive** (dwell) input stage with level compensation.
  - **Mechanical `KICK`** button (plus automatable trigger parameter & clickable spring viewport) to physically strike/shake the springs with impact & tension-flutter modeling.
- **Tone Shaping & Stereo Control**
  - Post-tank **Tone** tilt EQ, **Lo-Cut** (20 – 400 Hz), and **Hi-Cut** (1.5 – 16 kHz).
  - Stereo **Pre-Delay** (0 – 120 ms), **Stereo Width** (0 – 100 %), **Mix**, **Kill Dry** toggle for aux-send use, and **Output** trim (`-∞` to `+6 dB`).
- **19" Studio Rack UI & Live Telemetry**
  - Real-time **Spring Tank Visualizer** simulating 1D dispersive longitudinal/torsional spring waves from lock-free input & per-spring energy telemetry (click directly on any spring to pluck it!), paired with a stereo LED output meter.
  - Sub-block (64-sample) cache-friendly DSP with SSE2 optimization (portable fallback on ARM64) and automatic idle silence sleep.
- **External XML Preset System**
  - Recursive folder-to-submenu preset browser with live rescanning, **6 curated factory presets** (auto-installed on first launch), **`SAVE`** dialog, and **`Restore Factory Presets`**.

---

## Downloads & Installation

Pre-built binaries for **Linux (x86_64)**, **Windows (x64)**, and **macOS (Universal: Apple Silicon & Intel)** are available on the [Releases](https://github.com/HagenBarz/Studio-Spring-Reverb/releases) page, each accompanied by a matching `.sha256` checksum file.

| Platform | Formats Included | Plugin Install Paths |
| :--- | :--- | :--- |
| **Linux (x86_64)** | VST3, LV2, Standalone | `~/.vst3/`, `~/.lv2/` |
| **Windows (x64)** | VST3, LV2, Standalone | `C:\Program Files\Common Files\VST3\`, `C:\Program Files\Common Files\LV2\` |
| **macOS (Universal)** | VST3, AU, LV2, Standalone | `~/Library/Audio/Plug-Ins/VST3/`, `~/Library/Audio/Plug-Ins/Components/`, `~/Library/Audio/Plug-Ins/LV2/` |

> **macOS note:** Release builds are ad-hoc signed without Apple notarization. If Gatekeeper blocks loading, clear the quarantine attribute on the extracted bundles:
> ```bash
> xattr -cr "Studio Spring Reverb.vst3" "Studio Spring Reverb.component" "Studio Spring Reverb.lv2" "Studio Spring Reverb.app"
> ```

### Verifying Checksums

```bash
sha256sum -c Studio-Spring-Reverb-v1.0.0-linux-x86_64.sha256
```

---

## Controls

| Section | Parameters |
| :--- | :--- |
| **TOP BAR** | Preset Browser (`<` / Menu / `>` / `SAVE`), Tank Selector (`6G15 SURF`, `ACCUTRONICS`, `BX20 STUDIO`), `KILL DRY`, `KICK` |
| **INPUT & TANK** | `DRIVE` (0 – 100 %), `PRE-DLY` (0 – 120 ms), `DECAY` (0.20 – 8.00 s), `DRIP` (0 – 100 %) |
| **TONE & EQ** | `TONE` (-100 – +100 %), `LO-CUT` (20 – 400 Hz), `HI-CUT` (1.5 – 16.0 kHz) |
| **OUTPUT** | `WIDTH` (0 – 100 %), `MIX` (0 – 100 %), `OUTPUT` (-∞ – +6.0 dB) |

---

## External XML Presets

Presets are stored as human-readable `.xml` files (`<StudioSpringReverbPreset>`) in your user configuration directory:

- **Linux:** `~/.config/Haba the Jut/Studio Spring Reverb/Presets/` *(respects `$XDG_CONFIG_HOME`)*
- **macOS:** `~/Library/Application Support/Haba the Jut/Studio Spring Reverb/Presets/`
- **Windows:** `%APPDATA%\Haba the Jut\Studio Spring Reverb\Presets\`

On first launch, all factory presets are automatically exported into `Presets/Factory/` along with an empty `Presets/User/` folder. Any subfolders you create inside `Presets/` automatically appear as nested submenus when opening the preset menu.

---

## Building from Source

### Prerequisites
- **CMake 3.22+** and a **C++17** compiler (`g++`, `clang++`, or MSVC / Visual Studio 2022)
- [JUCE](https://github.com/juce-framework/JUCE) 9.0.6 *(fetched automatically via CMake `FetchContent`, or pass `-DJUCE_DIR=/path/to/JUCE` to reuse a local checkout)*
- **Linux development packages:** `build-essential cmake ninja-build pkg-config libasound2-dev libcurl4-openssl-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev libgles2-mesa-dev libgtk-3-dev libwebkit2gtk-4.1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev`

### Cross-Platform CMake Build

#### Linux
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

#### macOS (Universal: Apple Silicon & Intel)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --parallel
```

#### Windows (PowerShell / Visual Studio 2022)
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

Built artifacts are placed in `build/StudioSpringReverb_artefacts/Release/`. Pass `-DSTUDIO_SPRING_REVERB_COPY_PLUGIN=ON` if you want CMake to install the built plugins into your user plugin folders automatically.

### Alternative: Projucer Build (Linux)
1. Open `Studio Spring Reverb.jucer` in **Projucer**, point the module paths to your local JUCE checkout, and save.
2. Run:
   ```bash
   make -C Builds/LinuxMakefile CONFIG=Release -j$(nproc)
   ```

---

## Project Structure

```text
.github/workflows/
  build.yml             # Cross-platform CI & Release workflow (Linux, Windows, macOS)
CMakeLists.txt          # Cross-platform CMake build definition (VST3, AU, LV2, Standalone)
Studio Spring Reverb.jucer
Source/
  SpringTankDSP.h       # Multi-tank physical-modeling spring reverb DSP engine
  PresetManager.h       # External XML preset store, auto-seeding & recursive menu tree
  RackLookAndFeel.h     # Custom 19" dark brushed-aluminum rack LookAndFeel & LED buttons
  SpringVisualizer.h    # Interactive live spring-tank viewport (1D dispersive wave physics)
  LevelMeter.h          # Stereo LED output level meter
  PluginProcessor.h / .cpp
  PluginEditor.h / .cpp
```

---

## License

Copyright (C) Haba the Jut ([hagenbarz.de](https://hagenbarz.de))

This project is licensed under the **GNU General Public License v3.0 (GPLv3)** — see the [LICENSE](LICENSE) file for details.
