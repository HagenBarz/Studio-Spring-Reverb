# Studio Spring Reverb

![Studio Spring Reverb User Interface](docs/screenshot.png)

---

**Studio Spring Reverb** is a cross-platform physical-modeling, multi-tank spring reverb audio plugin (**VST3**, **AU**, **LV2**, and **Standalone**) for **Linux**, **macOS (Apple Silicon & Intel Universal)**, and **Windows**, built with C++17 and [JUCE](https://juce.com/).

It models three iconic mechanical spring tank topologies — from splashy vintage surf drip to lush studio torsional springs — complete with an asymmetric tube drive stage, a tactile **Mechanical Kick** exciter, a live animated **Spring Tank Visualizer** driven by 1D dispersive longitudinal wave physics, and an external XML preset browser inside a 19-inch studio rack UI.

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

## Formats

- VST3 (Linux, macOS, Windows)
- LV2 (Linux, macOS, Windows)
- AU (macOS)
- Standalone (Linux, macOS, Windows)

## Downloads & Installation

Prebuilt binaries for **Linux (`x86_64`)**, **macOS (Universal `arm64` + `x86_64`, macOS 11+)**, and **Windows (`x86_64`)** are available on the [Releases](https://github.com/HagenBarz/Studio-Spring-Reverb/releases) page as `.zip` archives with matching `.sha256` checksum files.

### Linux (`x86_64`)

```bash
unzip Studio-Spring-Reverb-vX.Y.Z-linux-x86_64.zip
cd Studio-Spring-Reverb-vX.Y.Z-linux-x86_64
./install.sh
```

Supports `--vst3-only`, `--lv2-only`, `--uninstall`, and `sudo ./install.sh --system`.

Manual plugin folders:
- **VST3:** `~/.vst3/Haba the Jut/`
- **LV2:** `~/.lv2/`
- **Standalone:** `~/.local/bin/Studio Spring Reverb`

### macOS (Universal `arm64` + `x86_64`)

```bash
unzip Studio-Spring-Reverb-vX.Y.Z-macos-universal.zip
cd Studio-Spring-Reverb-vX.Y.Z-macos-universal
./install.sh
```

Release builds are ad-hoc signed (not Apple-notarized); `./install.sh` automatically clears `com.apple.quarantine`. Use `./install.sh --uninstall` to remove.

Manual plugin folders:
- **VST3:** `~/Library/Audio/Plug-Ins/VST3/Haba the Jut/`
- **AU:** `~/Library/Audio/Plug-Ins/Components/`
- **LV2:** `~/Library/Audio/Plug-Ins/LV2/`
- **Standalone:** `/Applications/Studio Spring Reverb.app`

### Windows (`x86_64`)

Extract `Studio-Spring-Reverb-vX.Y.Z-windows-x86_64.zip` and right-click `install.bat` → **Run as administrator** (use `uninstall.bat` to remove).

Manual plugin folders:
- **VST3:** `C:\Program Files\Common Files\VST3\Haba the Jut\`
- **LV2:** `C:\Program Files\Common Files\LV2\`
- **Standalone:** `Standalone\Studio Spring Reverb.exe`

### Verifying Checksums

```bash
# Linux
sha256sum -c Studio-Spring-Reverb-vX.Y.Z-linux-x86_64.sha256

# macOS
shasum -a 256 -c Studio-Spring-Reverb-vX.Y.Z-macos-universal.sha256
```

```powershell
# Windows (PowerShell)
Get-FileHash .\Studio-Spring-Reverb-vX.Y.Z-windows-x86_64.zip -Algorithm SHA256
Get-Content .\Studio-Spring-Reverb-vX.Y.Z-windows-x86_64.sha256
```

---

## Building from Source

### CMake (Recommended, Cross-Platform)

Requirements:

- CMake 3.22+
- A C++17 compiler (GCC/Clang on Linux, Xcode/Clang on macOS, MSVC on Windows)
- JUCE 9 (fetched automatically via CMake `FetchContent`, or pass a local checkout via `-DJUCE_DIR=/path/to/JUCE`)

Configure and build (Release):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The built plugins are written to `build/StudioSpringReverb_artefacts/Release/`. To automatically copy plugins to your plugin directories after building (including VST3 into `.../VST3/Haba the Jut/`), add `-DPLUGIN_COPY_AFTER_BUILD=ON`.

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

## Credits & Third-Party Libraries

- **[JUCE Framework](https://juce.com/) ([GitHub](https://github.com/juce-framework/JUCE))**  
  Cross-platform C++ audio plugin and GUI framework by Raw Material Software Limited.  
  *License: GNU General Public License v3.0 (GPL-3.0) / JUCE Commercial License.*

- **[Steinberg VST3 Interface](https://www.steinberg.net/)**  
  VST is a registered trademark of Steinberg Media Technologies GmbH.

---

## License

Because this project uses the open-source edition of the **JUCE** framework, it is distributed under the **[GNU General Public License v3.0 (GPL-3.0)](LICENSE)**.

---

## Author

**Hagen Barz** – [hagenbarz.de](https://hagenbarz.de)
