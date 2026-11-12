# EgoNerve 0.3.1 — recorded-material texture effect

Windows x64 VST3 with Nerve roughness, recorded-body resonances, forward grains and spectral memory. Master Mix is fixed at100%; individual Amount controls set effect strength. The legacy mix parameter ID remains read-only for project compatibility and is ignored by the DSP. Bypass still fades to the original signal.

Metal resonance ratios, weights and damping estimates come from actual CC0 recordings of a metal bowl and glass jar placed on a table. Scatter adds short pitched excerpts from the same recordings, linked to input channel energy. Assets are embedded, with mipmapped lowpass versions prepared before processing. These are real object recordings and spectral estimates, not calibrated impulse responses. There are no room IRs, Air, room reverb or reversed grains.

The editor uses the EgoAir/EgoGen palette and control style: left layer selection, source envelope, detail controls and11colour themes. Clicking EGO NERVE cycles themes and saves the choice in the plugin's own application-data folder. Colour changes do not affect audio settings.

Eight programs, mono/stereo, project parameter state, bass/attack protection and output meters are included. Output remains a manual gain trim. Audition exports are level-matched separately. Hold and grain history are not saved audio recordings in the project; parameters are saved.

Host bypass crossfades over 20 ms while the internal rack keeps processing. A stream that starts bypassed is immediately dry. Hold reports an infinite tail to the host, matching its indefinite spectral sustain; releasing Hold restores the finite tail.

Build:

```sh
cmake -S . -B build -DJUCE_PATH=/path/to/JUCE
cmake --build build --config Release --target EgoNerve_VST3 EgoNerveRegression EgoNerveHost EgoNerveRack
ctest --test-dir build -C Release --output-on-failure
python Test/render_rack_demos.py
python Test/package_test.py
```

Recording provenance and hashes: [Assets/SOURCES.json](Assets/SOURCES.json), [credits](Assets/CREDITS.txt). Rebuild source assets using Test/prepare_recordings.py with the cached public previews in Music/EgoNerve/_source_recordings.

Earlier prototypes are preserved in local Git (0.1 a209c55;0.2 0025c3c). Roughness starting point: Hoffman/Cook, [Real-time dissonancizers](https://www.dafx.de/paper-archive/2008/papers/dafx08_30.pdf), DAFx2008. No claim to invent the underlying effect categories. This is a test build; automated checks do not establish musical taste or live FL/Windows10 acceptance.
