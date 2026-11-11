# EgoNerve 0.1 — sound experiment

An isolated audio DSP prototype, not an installed VST3 or finished product. No changes to EgoAir, EgoGen or FL configuration.

The core adds frequency-dependent roughness in third-octave subbands. Character blends enhancement of existing subband envelope variation with generated nearby sidebands. The dry signal is kept; steep highpasses restrict the added layer, linked stereo modulation avoids invented width, and an onset gate reduces processing at note attacks. Global perceived loudness is matched in the audition exporter, not claimed to be automatically controlled by this core.

Starting point: Matthew Hoffman and Perry Cook, [Real-time dissonancizers: Two dissonance-augmenting audio effects](https://www.dafx.de/paper-archive/2008/papers/dafx08_30.pdf), DAFx 2008. The prototype uses its own implementation, a parallel residual topology and attack/bass protection. It does not claim to invent sensory roughness or implement an exact reference system from the paper.

Build: `cmake -S . -B build`, `cmake --build build --config Release`, `ctest --test-dir build -C Release --output-on-failure`.
