# Graph Report - EgoNerve  (2026-12-07)

## Corpus Check
- 98 files · ~45,050 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 4 file(s) not represented in the graph (top: (none) 1, .log 1, .lib 1)

## Summary
- 1165 nodes · 2081 edges · 57 communities (44 shown, 13 thin omitted)
- Extraction: 95% EXTRACTED · 5% INFERRED · 0% AMBIGUOUS · INFERRED: 111 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `e16d9e15`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- ExtraEffects
- TextureRack.h
- TextureRack
- EgoNerveEditor
- EgoNerveProcessor
- WornEffects
- RackParameters
- ProtectedApi.h
- json
- plugin_tests.cpp
- Catalog
- License
- ExtraEffects.cpp
- PitchTracker
- PluginProcessor.cpp
- VMProtectActivationFlags
- TextureRack.cpp
- Engine
- extra_tests.cpp
- hashlib
- numpy
- Layer
- Theme
- NerveLook
- PluginEditor.cpp
- ClockPolicy
- skCrypter
- render_audition.py
- LicenseClock.h
- subprocess
- soundfile
- NerveCore.cpp
- Filter
- host_tools.cpp
- .reset
- FixedMixParameter
- Graphics
- Band
- Biquad
- render_extra_demos.py
- Guard
- Biquad
- State
- MetalCarrier
- .setParameters
- Grain
- install.ps1
- .reset
- Preset
- index.php
- EgoNerveEditor::syncPresetSelection
- README.md

## God Nodes (most connected - your core abstractions)
1. `ExtraEffects` - 85 edges
2. `EgoNerveProcessor` - 84 edges
3. `TextureRack` - 83 edges
4. `EgoNerveEditor` - 77 edges
5. `WornEffects` - 35 edges
6. `License` - 34 edges
7. `RackParameters` - 34 edges
8. `Engine` - 31 edges
9. `PitchTracker` - 28 edges
10. `ClockPolicy` - 24 edges

## Surprising Connections (you probably didn't know these)
- `main()` --calls--> `nerve_create()`  [INFERRED]
  Test/core_tests.cpp → Source/NerveCore.cpp
- `main()` --calls--> `nerve_rack_create()`  [INFERRED]
  Test/plugin_tests.cpp → Source/TextureRack.cpp
- `main()` --calls--> `nerve_rack_destroy()`  [INFERRED]
  Test/plugin_tests.cpp → Source/TextureRack.cpp
- `main()` --calls--> `nerve_rack_reset()`  [INFERRED]
  Test/plugin_tests.cpp → Source/TextureRack.cpp
- `main()` --calls--> `nerve_rack_set()`  [INFERRED]
  Test/plugin_tests.cpp → Source/TextureRack.cpp

## Import Cycles
- None detected.

## Communities (57 total, 13 thin omitted)

### Community 0 - "ExtraEffects"
Cohesion: 0.03
Nodes (61): ExtraEffects, activityFollow, activityPower, bassMode, current, detectedPitch, detectorPower, driveBassLowpass (+53 more)

### Community 1 - "TextureRack.h"
Cohesion: 0.05
Nodes (22): Library, envelope, referenceHz, samples, Model, decay, ratio, weight (+14 more)

### Community 2 - "TextureRack"
Cohesion: 0.03
Nodes (54): TextureRack, advance, attackGate, attackHold, bins, blur, bpm, coreWasActive (+46 more)

### Community 3 - "EgoNerveEditor"
Cohesion: 0.04
Nodes (40): EgoNerveEditor, activation, activationDialog, bass, buttons, bypass, controlArea, displayedNoisePitch (+32 more)

### Community 4 - "EgoNerveProcessor"
Cohesion: 0.04
Nodes (35): EgoNerveProcessor, activity, analysisUsers, bypassFollow, bypassInitialized, currentProgram, detectedNoisePitch, factoryProgramCount (+27 more)

### Community 5 - "WornEffects"
Cohesion: 0.06
Nodes (33): clean(), unit(), WornEffects, activityFollow, activityPower, circuitCountdown, circuitGain, circuitPower (+25 more)

### Community 6 - "RackParameters"
Cohesion: 0.04
Nodes (45): ExtraParameters, drive, driveBass, driveBias, driveOn, driveTone, noiseFollow, noiseLevel (+37 more)

### Community 7 - "ProtectedApi.h"
Cohesion: 0.08
Nodes (19): HttpResult, body, connected, status, httpsPostJson(), resolve(), bytes(), claims() (+11 more)

### Community 8 - "json"
Cohesion: 0.13
Nodes (3): request(), command(), connect()

### Community 9 - "plugin_tests.cpp"
Cohesion: 0.11
Nodes (21): layerPowerEditorChecks(), layerPowerProcessorChecks(), layerPowerRackChecks(), layerPowerStateChecks(), LicenceCacheSnapshot, entries, Entry, bytes (+13 more)

### Community 10 - "Catalog"
Cohesion: 0.09
Nodes (3): Catalog, PluginAccess, PluginLicense

### Community 11 - "License"
Cohesion: 0.13
Nodes (11): License, cancelNet, checkpoint, clock, device, lastCheckpointSave, lock, message (+3 more)

### Community 12 - "ExtraEffects.cpp"
Cohesion: 0.14
Nodes (5): ExtraEffects::PitchTracker::PitchTracker(), finiteSample(), lerp(), roundFold(), unit()

### Community 13 - "PitchTracker"
Cohesion: 0.08
Nodes (26): PitchTracker, accumulatedPower, analysisRate, antiAlias, Band, high, mid, sub (+18 more)

### Community 14 - "PluginProcessor.cpp"
Cohesion: 0.11
Nodes (6): EgoNerveProcessor::createEditor(), EgoNerveProcessor::getTailLengthSeconds(), EgoNerveProcessor::layout(), EgoNerveProcessor::settings(), fixedMixState(), JUCE_CALLTYPE createPluginFilter()

### Community 15 - "VMProtectActivationFlags"
Cohesion: 0.08
Nodes (23): VMProtectActivationFlags, ACTIVATION_ALREADY_USED, ACTIVATION_BAD_CODE, ACTIVATION_BAD_REPLY, ACTIVATION_BANNED, ACTIVATION_CORRUPTED, ACTIVATION_EXPIRED, ACTIVATION_NO_CONNECTION (+15 more)

### Community 16 - "TextureRack.cpp"
Cohesion: 0.15
Nodes (9): bounded(), nerve_rack_create(), nerve_rack_destroy(), nerve_rack_process(), nerve_rack_reset(), nerve_rack_set(), principal(), scatterGrainSeconds() (+1 more)

### Community 17 - "Engine"
Cohesion: 0.09
Nodes (22): Engine, bandCount, bands, current, fastCoefficient, fastEnergy, gate, gateCoefficient (+14 more)

### Community 18 - "extra_tests.cpp"
Cohesion: 0.33
Nodes (20): amplitudeAt(), Audio, difference(), driveChecks(), finiteAndMono(), Frame, harmonicEnergy(), main() (+12 more)

### Community 19 - "hashlib"
Cohesion: 0.26
Nodes (5): encoded(), fetch_json(), main(), sha(), upload_immutable()

### Community 20 - "numpy"
Cohesion: 0.26
Nodes (19): k_weighted_loudness(), true_peak_estimate(), average_spectrum(), check_factory_presets(), check_integration(), check_pitch(), main(), run() (+11 more)

### Community 21 - "Layer"
Cohesion: 0.10
Nodes (11): Knob, attachment, label, slider, Layer, activity, amount, attachment (+3 more)

### Community 22 - "Theme"
Cohesion: 0.12
Nodes (16): palette(), savedTheme(), saveTheme(), Theme, accent, accent2, background, blood (+8 more)

### Community 23 - "NerveLook"
Cohesion: 0.10
Nodes (11): EgoNerveEditor::Layer::Layer(), NerveLook, accent, accent2, bg, blood, dim, line (+3 more)

### Community 24 - "PluginEditor.cpp"
Cohesion: 0.15
Nodes (7): EgoNerveEditor::resized(), EgoNerveEditor::showActivation(), EgoNerveEditor::timerCallback(), EgoNerveEditor::updateNoisePitchReadout(), EgoNerveEditor::EgoNerveEditor(), EgoNerveEditor::Knob::Knob(), NerveLook::NerveLook()

### Community 25 - "ClockPolicy"
Cohesion: 0.21
Nodes (9): ClockPolicy, active, baseSteady, baseUtcMillis, deadline, expiry, highWaterMillis, lastFingerprint (+1 more)

### Community 26 - "skCrypter"
Cohesion: 0.13
Nodes (9): clean_type, remove_const, remove_const<const _Ty>, remove_const_t, remove_reference, remove_reference_t, remove_reference<_Ty&>, skCrypter (+1 more)

### Community 27 - "render_audition.py"
Cohesion: 0.18
Nodes (6): Core, headroom(), load(), main(), pitched(), place()

### Community 28 - "LicenseClock.h"
Cohesion: 0.20
Nodes (12): ClockCheckpoint, device, file, Result, invalid, ioFailure, missing, ok (+4 more)

### Community 30 - "soundfile"
Cohesion: 0.25
Nodes (14): band(), check_pitch(), check_unpitched(), db_ratio(), main(), make_source(), note(), sine_note() (+6 more)

### Community 31 - "NerveCore.cpp"
Cohesion: 0.15
Nodes (5): clean(), coefficient(), Engine::Engine(), follow(), nerve_create()

### Community 32 - "Filter"
Cohesion: 0.12
Nodes (11): Filter, a1, a2, b0, b1, b2, z1, z2 (+3 more)

### Community 33 - "host_tools.cpp"
Cohesion: 0.28
Nodes (7): load(), main(), require(), runRender(), smoke(), verify(), write()

### Community 34 - ".reset"
Cohesion: 0.17
Nodes (7): DCBlock, pole, previousInput, previousOutput, OnePole, coefficient, memory

### Community 37 - "Band"
Cohesion: 0.18
Nodes (11): Band, enabled, fast, fastCoefficient, filter, frequency, phase, phaseStep (+3 more)

### Community 38 - "Biquad"
Cohesion: 0.18
Nodes (8): Biquad, a1, a2, b0, b1, b2, z1, z2

### Community 41 - "Guard"
Cohesion: 0.22
Nodes (3): Guard, handle, held

### Community 42 - "Biquad"
Cohesion: 0.22
Nodes (8): Biquad, a1, a2, b0, b1, b2, z1, z2

### Community 43 - "State"
Cohesion: 0.22
Nodes (8): State, active, deadline, epoch, expiry, floor, steady, utc

### Community 44 - "MetalCarrier"
Cohesion: 0.25
Nodes (7): MetalCarrier, c1, c2, cosine, sine, targetWeight, weight

### Community 45 - ".setParameters"
Cohesion: 0.29
Nodes (6): Parameters, amount, attack, character, focus, unit()

### Community 46 - "Grain"
Cohesion: 0.29
Nodes (7): Grain, active, age, length, position, recordingPosition, step

### Community 47 - "install.ps1"
Cohesion: 0.47
Nodes (3): NoLinks(), TreeHashes(), VerifyTree()

### Community 49 - "Preset"
Cohesion: 0.40
Nodes (4): parameterCount, Preset, name, values

## Knowledge Gaps
- **459 isolated node(s):** `noiseLevel`, `noiseTone`, `noiseFollow`, `whiteNoise`, `pinkNoise` (+454 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 657 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **13 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `TextureRack` connect `TextureRack` to `ExtraEffects`, `TextureRack.h`, `Filter`, `EgoNerveProcessor`, `WornEffects`, `RackParameters`, `.render`, `MetalCarrier`, `Grain`, `TextureRack.cpp`, `Engine`, `.reset`?**
  _High betweenness centrality (0.301) - this node is a cross-community bridge._
- **What connects `noiseLevel`, `noiseTone`, `noiseFollow` to the rest of the system?**
  _459 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `ExtraEffects` be split into smaller, more focused modules?**
  _Cohesion score 0.03125 - nodes in this community are weakly interconnected._
- **Why does `EgoNerveProcessor` connect `EgoNerveProcessor` to `TextureRack.h`, `TextureRack`, `EgoNerveEditor`, `.render`, `plugin_tests.cpp`, `License`, `PluginProcessor.cpp`, `.reset`, `Preset`, `EgoNerveEditor::syncPresetSelection`, `.changeProgramName`, `NerveLook`, `PluginEditor.cpp`?**
  _High betweenness centrality (0.291) - this node is a cross-community bridge._
- **Should `TextureRack.h` be split into smaller, more focused modules?**
  _Cohesion score 0.053551912568306013 - nodes in this community are weakly interconnected._
- **Why does `ExtraEffects` connect `ExtraEffects` to `TextureRack.h`, `.reset`, `TextureRack`, `RackParameters`, `.render`, `Biquad`, `ExtraEffects.cpp`, `PitchTracker`?**
  _High betweenness centrality (0.187) - this node is a cross-community bridge._
- **Should `TextureRack` be split into smaller, more focused modules?**
  _Cohesion score 0.03389830508474576 - nodes in this community are weakly interconnected._