# Studio Spring Reverb

**Studio Spring Reverb** is a physical-modeling, multi-tank spring reverb audio plugin (**VST3**, **LV2**, and **Standalone**) built with C++17 and [JUCE](https://juce.com/).

It models three iconic mechanical spring tank topologies — from splashy vintage surf drip to lush studio torsional springs — complete with an asymmetric tube drive stage, a tactile **Mechanical Kick** exciter, a live animated **Spring Tank Visualizer**, and an external XML preset browser inside a 19-inch studio rack UI.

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
  - Real-time **Spring Tank Visualizer** driven by lock-free per-spring energy telemetry (click/pluck directly on the springs to excite them!) and a stereo LED output meter.
  - Sub-block (64-sample) cache-friendly DSP with SSE2 optimization and automatic idle silence sleep.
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

## Building from Source

### Prerequisites
- C++17 compiler (`g++` / `clang++` / MSVC)
- [JUCE](https://github.com/juce-framework/JUCE) (tested with JUCE 9.0.x) and Projucer
- On Linux: ALSA, FreeType2, Fontconfig, libcurl, GTK+3 / WebKit2GTK development packages

### Build Steps (Linux / Projucer)
1. Open `Studio Spring Reverb.jucer` in **Projucer**.
2. Point the JUCE module paths to your local JUCE checkout and save the project (this generates `Builds/` and `JuceLibraryCode/`).
3. Build **VST3**, **LV2**, and **Standalone** in Release mode:
   ```bash
   make -C Builds/LinuxMakefile CONFIG=Release -j$(nproc)
   ```

---

## Project Structure

```text
Source/
  SpringTankDSP.h       # Multi-tank physical-modeling spring reverb DSP engine
  PresetManager.h       # External XML preset store, auto-seeding & recursive menu tree
  RackLookAndFeel.h     # Custom 19" dark brushed-aluminum rack LookAndFeel & LED buttons
  SpringVisualizer.h    # Interactive live spring-tank viewport
  LevelMeter.h          # Stereo LED output level meter
  PluginProcessor.h / .cpp
  PluginEditor.h / .cpp
```

---

## License

Copyright (C) Haba the Jut ([hagenbarz.de](https://hagenbarz.de))

This project is licensed under the **GNU General Public License v3.0 (GPLv3)** — see the [LICENSE](LICENSE) file for details.
