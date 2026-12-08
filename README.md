# GranularLogic: a four-source morphing synthesizer

GranularLogic is an original synth plug-in modeled on the way Logic Pro's Alchemy works: four sound sources, each running its own synthesis engine, blended on an XY morph pad. It also has dual filters, a modulation matrix, eight named performance macros, an arpeggiator and an effects rack. It ships with 26 factory presets.

It builds as **Audio Unit** (the format Logic Pro uses), **VST3** (Ableton, Bitwig, Reaper, Cubase, FL Studio, etc.) and a **standalone app**.

> Logic Pro only loads Audio Units, not VST3. The build script makes both, so the same synth works in Logic and in any VST3 host.

---

## Build and install on a Mac (about 5 minutes)

1. Install Apple's command-line tools if you don't already have them: `xcode-select --install`
2. Install CMake: `brew install cmake` (or use the installer from cmake.org)
3. Unzip this folder, open Terminal in it, and run:

```bash
./build_mac.sh
```

This downloads the JUCE framework, builds a universal binary (Apple Silicon and Intel), and installs the plug-ins:

- `~/Library/Audio/Plug-Ins/Components/GranularLogic.component` (AU, for Logic Pro and GarageBand)
- `~/Library/Audio/Plug-Ins/VST3/GranularLogic.vst3`

**In Logic Pro:** create a Software Instrument track, click the Instrument slot, then choose **AU Instruments > GranularLogic > GranularLogic**. If it doesn't appear, open **Logic Pro > Settings > Plug-in Manager** and click **Reset & Rescan Selection**.

**Windows:** run `build_windows.bat` (needs Visual Studio 2022 with C++ and CMake). This builds the VST3 and the standalone app.

---

## How it maps to Alchemy

| Alchemy | GranularLogic |
|---|---|
| Sources A–D (Additive, Spectral, Granular, Sampler, VA) | Sources A–D, each switchable between **VA**, **Additive**, **Granular**, **Spectral**, **Sampler** and **Granular Sample** |
| Morph XY between sources | **Morph pad**: bilinear equal-power crossfade, A top-left, B top-right, C bottom-left, D bottom-right. Modulatable. |
| Performance view: 8 knobs + 2 XY pads | **Perform page**: 8 macros named per preset, a Morph pad and a Performance pad (Perf X/Y as mod sources) |
| Dual main filters, serial/parallel | **Filter 1 + Filter 2**: LP12, LP24, Ladder, BP, HP and Notch, with drive, env amount, key tracking, serial or parallel |
| Modulation (LFOs, envelopes, MSEG, etc.) | 2 LFOs (tempo sync, 6 shapes, retrigger), Amp, Filter and Mod envelopes, and a **12-slot mod matrix** |
| Arpeggiator | Up, Down, Up/Down, Random, As Played and Chord modes; 1–4 octaves; gate, swing and latch; syncs to the host transport |
| Effects rack | Distortion, Chorus, tempo-synced ping-pong Delay, Reverb |

### The four engines
- **VA**: one Wave knob sweeps sine to triangle to saw to pulse, with anti-aliased edges. Pulse width and up to 8 detuned unison voices with stereo spread.
- **Additive**: up to 64 sine partials with spectral tilt (Bright), odd/even balance, and inharmonic **Stretch** for bells and metal. Each partial has its own stereo position.
- **Granular**: grains from a sample with Position, Grain size, Spray and Density (overlap). It includes a built-in sung vowel sweep (ah > oh > ee > glass), or load your own WAV, AIFF, FLAC, MP3, M4A or CAF: click **Load Sample...**, or **drag an audio file onto any source panel**, which also switches that source to Granular and turns it on. The sample is treated as pitched at C (MIDI 60); use Coarse to retune it. Samples can be up to **5 minutes** long (mixed to mono, about 11 MB per minute at 48 kHz); longer files are cut to the first 5 minutes and you get a notice. The header shows **MEM**, the memory this GranularLogic instance is using.
  - **Sample view:** scroll to zoom (around the mouse), drag to scroll, and trackpad pinch works too. **Double-click** or press **Expand** to open a large view with a time ruler, zoom buttons, Zoom to Grain, Follow Position, and the grain knobs. Zoom far enough in and you see individual samples. You can drop files onto the large view as well.
- **Sampler**: plays the loaded sample straight through, pitched by the keyboard. Set the **Start** and **End** of the part you want by dragging the S/E markers on the waveform, **Ctrl+click** (start) / **Alt+click** (end), or the Start/End knobs. **LOOP** off plays the selection once; on repeats it with a smooth crossfade (set by **X-Fade**). **REVERSE** plays the selection backwards. Uses the same Load Sample / drag-and-drop / built-in sample as Granular.
- **Granular Sample**: a granular sampler. A playhead moves from **Start** to **End** at its own **Speed** (100% = original speed, 25% = four times longer at the same pitch, 0% = frozen), and grains are read around it, shaped by **Grain**, **Spray** and **Density**. **LOOP** repeats the region; off plays it once. **REVERSE** runs the playhead and the grains backwards. The waveform shows a moving playhead while notes play. Start/End are set with the S/E markers (or Ctrl/Alt+click); the large view has every control.
- **Sample Pitch / Sample Fine** (Granular, Sampler, Granular Sample): tune the sample itself, ±24 semitones and ±100 cents, on top of the source's Coarse/Fine. Use them to put a sample in tune (for example one recorded in A); keep Coarse/Fine for transposing.
- **Speed Mode** (Sampler and Granular Sample): **PITCH** means higher notes play through the sample faster (tape-style); **FIXED** keeps the original speed on every note while the pitch still follows the keys. Sampler defaults to PITCH (FIXED uses grain-based time-stretching), Granular Sample defaults to FIXED.
- **Switching sample types keeps the start point:** going from Granular to Sampler or Granular Sample sets Start to where Position was, and going back sets Position to Start. Presets and saved projects keep their own values.
- Granular also has a **REVERSE** switch, which plays every grain backwards.
- **Spectral**: a noise-excited harmonic resonator bank. **Tonal** moves from breath and air to pure tone, plus Bright, Stretch and number of Bands.

The knob labels on each source change to match the selected engine.

### Pages
- **Perform**: preset browser, the 8 macros, morph and performance pads, an oscilloscope and a voice count
- **Sources**: the four source panels with live displays (waveform, partials, sample with grain window, resonator spectrum), the morph pad, and voice settings (Poly, Mono, Legato, glide, bend range, velocity)
- **Filter / Env**: both filters, three envelopes with shape displays, and two LFOs
- **Mod**: the 12-slot matrix and the macros
- **Arp / FX**: the arpeggiator and the effects rack

Double-click any knob, or either XY pad, to reset it.

**Undo / Redo:** the arrow buttons in the header, or **Ctrl+Z** / **Ctrl+Y** (or Ctrl+Shift+Z) with the plugin window focused. Each knob drag, switch, menu pick, pad move, marker drag or preset load is one step; the last 100 are kept. Host automation is not recorded, and loading a different sample is not undoable. The history starts fresh each time a project is opened.

### Factory presets
Init Patch · Morph Explorer · *Pads:* Aurora Veil, Glass Cathedral, Dust Choir, Slow Tides, Frozen Air · *Keys:* Velvet EP, Crystal Bells, Marimba Glow · *Bass:* Sub Foundation, Acid Morph, Growl Engine, Rubber Pluck Bass · *Leads:* Solar Lead, Glass Lead, Vowel Talker · *Plucks:* Prism Pluck, Arp Crystals, Pulse Runner · *Textures:* Granular Drift, Breath Machine, Metallic Swarm, Dark Matter Drone · *Strings:* Analog Strings, Brass Section

Presets also show up in the host's program list. The full state (including loaded sample paths and macro names) is saved with your project.

---

## Honest differences from Alchemy
- No resynthesis: Alchemy can analyze an audio file into additive or spectral data. Here, Additive and Spectral are generated from their knobs, and only the Granular engine plays audio files.
- Morph is a crossfade between the sources' outputs. Alchemy can also interpolate the analyzed data itself.
- No MSEGs, no Transform pad, no per-source filters, and no Alchemy factory library. All presets and the built-in sample are original.

## Project layout
```
Source/DSP/        engines: Sources.h (VA, Additive, Granular, Spectral), Filter.h, Envelope.h,
                   SynthEngine (voices, mod matrix, morph), Arpeggiator.h, Effects.h
Source/UI/         look and feel, widgets, pages
Source/Presets.cpp factory presets
tests/RenderTest.cpp  offline test: renders every preset, checks levels, NaNs and CPU
```

Built on JUCE 8 (fetched automatically). To use a local JUCE checkout instead: `cmake -B build -DJUCE_DIR=/path/to/JUCE`.
