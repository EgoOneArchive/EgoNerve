# EgoNerve 0.2.0 — texture effect

A Windows x64 VST3 effect with four parallel sound layers:

- Nerve: frequency-dependent roughness and beating.
- Metal: struck and driven modal resonances, with tuning and iron/glass interpolation.
- Scatter: short overlapping grains, reverse/pitch motion and optional host-tempo sync.
- Shadow: STFT spectral memory, variable decay, spectral blur and Hold.

The original signal stays in the path. Effect controls the added layer; Keep Bass and Keep Attack restrict its influence on the sub range and transients. Output is a manual trim, with level meters. There is no automatic loudness matching in the live processor. Demo comparisons are level-matched separately.

Eight factory programs are included. Parameters and factory selection save in host projects. Hold spectrum and live grain history are transient processing memory, not serialized recordings; after reloading, incoming audio populates them again.

Build with the JUCE checkout supplied through JUCE_PATH:

```sh
cmake -S . -B build -DJUCE_PATH=/path/to/JUCE
cmake --build build --config Release --target EgoNerve_VST3 EgoNerveRegression EgoNerveHost EgoNerveRack
ctest --test-dir build -C Release --output-on-failure
python Test/render_rack_demos.py
python Test/package_test.py
```

The original 0.1 sound experiment is preserved in local Git commit a209c55. Its roughness starting point is Hoffman/Cook, [Real-time dissonancizers](https://www.dafx.de/paper-archive/2008/papers/dafx08_30.pdf), DAFx 2008. The additional rack is our own implementation. No claim of being the first implementation of these effect categories is made.

This is a test build. The automated host is separate from FL Studio; musical usefulness and live host behaviour need user audition.
