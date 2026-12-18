# Spectral Compressor

[![CI](https://github.com/LiamWhitaker/spectral-compressor/actions/workflows/ci.yml/badge.svg)](https://github.com/LiamWhitaker/spectral-compressor/actions/workflows/ci.yml)

A VST3 audio plugin with a web-based UI, built with **JUCE 8** (C++17) and **TypeScript**.

> **What it does:** put it on a backing track and feed a vocal into its sidechain. Each
> frequency band of the backing track is compressed according to how loud the vocal is in that
> same band, clearing space exactly where the vocal sits.
>
> **Status: early development.** The ducking and a live spectrum display work; showing the
> threshold and sidechain range on the display, and more options, are next. See the
> [roadmap](#roadmap).

<!-- TODO: screenshot / GIF of the plugin running in a DAW -->

## Features (so far)

- **Per-band sidechain compression.** The spectrum is split into log-spaced bands (1/6 octave,
  merged at the bottom so each band is at least two FFT bins wide). In each band, gain
  reduction is `max(0, sidechain level − threshold) × (1 − 1/ratio)`, smoothed with attack and
  release, then interpolated across the band so neighbouring frequencies don't step. Both
  channels get the same gain, so the stereo image doesn't shift.
- **Controls:** threshold, ratio, attack, release; a sidechain high-pass and low-pass that pick
  the frequency range that can duck (outside it, nothing is touched); output gain.
- **Sidechain input** (mono or stereo, or switched off; summed to mono for detection) with its
  own level meter.
- **STFT engine**: overlap-add analysis/resynthesis (Hann window, 75% overlap, 1024 points at
  44.1/48 kHz, scaled with the sample rate). Its latency (one FFT frame, ~21 ms) is reported to
  the host for delay compensation, and bypass is delayed by the same amount so the track stays
  in time.
- **Smoothed output gain** from -60 dB to +12 dB, automatable from the DAW.
- **Live spectrum display.** One bar per band for the input (grey) and the output (blue) drawn
  over it, so the grey showing above a bar is how much that band is being ducked. The sidechain
  is an outline hanging from the top: the louder the vocal in a band, the further it reaches
  down into the music. The levels reach the UI through fixed-size atomic
  arrays, so the audio thread never locks or allocates, and a sample-rate change can't race the
  display.
- **Stereo peak meters** for input, output and sidechain, fed from the audio thread without
  locks or allocations.
- **Web UI** built with Vite + TypeScript, rendered inside the plugin by JUCE's
  `WebBrowserComponent` (WebView2 on Windows) and embedded in the binary.
- **Hot-reload UI development**: a dev build of the plugin loads the Vite dev server, so UI
  changes appear live inside the DAW.
- **Browser-only UI development**: outside the plugin, the UI runs against a mock host, so it
  can be developed and tested in a normal browser tab.
- **Key passthrough**: keyboard shortcuts such as Space reach the DAW even while the plugin
  window has focus.

## Architecture

```mermaid
flowchart LR
    subgraph Audio thread
        P[processBlock<br/>gain + peak detection]
    end
    subgraph Message thread
        E[Editor<br/>30 Hz timer]
    end
    subgraph WebView
        H[Host bridge<br/>host.ts]
        UI[Components<br/>gain control, meters]
    end
    P -- "std::atomic peaks<br/>(lock-free)" --> E
    E -- "levels event" --> H
    H --> UI
    UI -- "WebSliderRelay<br/>(parameter + gestures)" --> P
    UI -- "forwardKey" --> E
```

Some of the design decisions:

- **Real-time safety.** The audio thread only writes to `std::atomic` peak values. The editor's
  timer reads and resets them (`exchange`) on the message thread and sends them to the page.
  The audio thread never locks, allocates or calls into the UI.
- **A typed UI ↔ plugin contract.** [`ui/src/bridge/types.ts`](ui/src/bridge/types.ts) defines a
  `Host` interface that both the real JUCE bridge and the mock host implement. Adding a
  parameter or meter starts there, and the TypeScript compiler then flags everything that
  needs updating.
- **Parameters stay in C++.** Parameters live in JUCE's `AudioProcessorValueTreeState`. The UI
  drives them through `WebSliderRelay`, so automation, undo and state saving work like any
  native plugin, including grouping each drag into a single automation gesture.
- **Pure logic is tested separately.** dB conversion, meter ballistics and key handling live in
  plain modules (`ui/src/model`, `ui/src/services`) with unit tests, apart from the DOM and
  the bridge.

## Building

Currently Windows only.

**Requirements**

- Visual Studio 2022 with the "Desktop development with C++" workload
- CMake 3.25+
- Node.js (current LTS)

JUCE and the WebView2 SDK are downloaded automatically on the first configure.

```powershell
# Build the UI and plugin, then copy the VST3 to your plugin folder
.\scripts\deploy.ps1

# Or build only, with CMake presets, and run the C++ unit tests (Catch2)
cmake --preset vs2022
cmake --build --preset release
ctest --preset release
```

`deploy.ps1` copies the VST3 to `-Dest`, otherwise to the folder in the `WEBGAIN_DEPLOY_DIR`
environment variable, otherwise to `C:\Program Files\Common Files\VST3`. Run `Get-Help
.\scripts\deploy.ps1` for all options, including debug builds.

### UI development

```powershell
cd ui
npm install
npm run dev        # UI in a browser tab against the mock host
npm test           # unit tests (Vitest)
npm run typecheck
npm run lint       # Biome: lint + formatting check
npm run format     # Biome: apply fixes and formatting
```

To see UI changes live inside a DAW, keep `npm run dev` running and deploy a dev build once
with `.\scripts\deploy.ps1 -Dev`.

### Code style

- **C++** is formatted with clang-format ([`.clang-format`](.clang-format), close to the JUCE
  style). Visual Studio includes clang-format, or run
  `git ls-files '*.cpp' '*.h' | xargs clang-format -i`.
- **TypeScript and CSS** are linted and formatted with [Biome](https://biomejs.dev)
  ([`ui/biome.json`](ui/biome.json)).
- CI fails if either formatter would change anything.

## Project layout

```
Source/            C++ plugin: audio processor and web-view editor
Source/dsp/        DSP building blocks, independent of the plugin (STFT engine)
tests/             C++ unit tests (Catch2)
ui/src/bridge/     The Host contract, the real JUCE bridge and the mock host
ui/src/components/ UI components (gain control, level meter, key toggle)
ui/src/model/      Pure logic: dB conversion, meter ballistics
ui/src/services/   Key passthrough to the DAW
scripts/           Build and deploy script
```

## Roadmap

- [x] Continuous integration: UI checks, Windows build, [pluginval](https://github.com/Tracktion/pluginval), unit tests
- [x] Sidechain input
- [x] STFT analysis/resynthesis engine, with latency reported to the host
- [x] Per-band ducking: log-spaced bands, threshold, ratio, attack, release, sidechain
      high-pass/low-pass
- [ ] FFT size options
- [x] Spectrum display: input, output and sidechain per band
- [ ] Threshold line and sidechain range on the display, draggable
- [ ] Presets and state handling
- [ ] macOS support

## License

[GNU AGPLv3](LICENSE). This project uses [JUCE](https://juce.com), which is used here under
the AGPLv3.
