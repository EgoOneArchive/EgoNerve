# EgoNerve 0.7.3 — texture, noise and saturation

Windows x64 VST3 with Nerve roughness, input-driven metallic modulation, forward grains and spectral memory. Master Mix is fixed at 100%; individual Amount controls set effect strength. The legacy mix parameter ID remains read-only for project compatibility and is ignored by the DSP. Bypass still fades to the original signal.

Metal multiplies and reshapes the incoming waveform using a spectral modulation profile derived from real CC0 metal/glass recordings. It has no onset-triggered strike or separately excited resonator. The modulated component runs at 2x sample rate with anti-alias filtering; the direct component remains aligned with the input to prevent phase-cancellation notches at intermediate Amounts. Its Amount morphs the input into the processed signal instead of adding a body sound. Living Metal isolates this section for auditioning. Scatter adds short pitched excerpts from the same recordings, linked to input channel energy. Assets are embedded, with mipmapped lowpass versions prepared before processing. These are real object recordings and spectral estimates, not calibrated impulse responses. There are no room IRs, Air, room reverb or reversed grains.

Life adds slowly changing, attack-reactive gestures to the roughness focus, metallic profile, grain colour and spectral smear. The lowest modulation frequency and the synced grain duration remain fixed under Life. Its random stream is separate from the existing grain sequence; Life=0 disables the movement. Metal itself intentionally changes from the0.4 body-resonator design. Old project states without Life explicitly restore it to zero. The original eight preset indices are retained, with Living Metal, Glass Thread, Nervous Pulse and Worn Signal appended.

The editor uses the EgoAir/EgoGen palette and control style: left layer selection, live spectrum, detail controls and 11 colour themes. Clicking EGO NERVE cycles themes and saves the choice in the plugin's own application-data folder. Colour changes do not affect audio settings.

Eighteen programs, mono/stereo, project parameter state, bass/attack protection and output meters are included. Output remains a manual gain trim. Audition exports are level-matched separately. Hold and grain history are not saved audio recordings in the project; parameters are saved.

Every left-hand layer card now has a separate automatable ON/OFF button. Power fades the layer out without changing Amount, its tone controls or noise-type choices. Noise has a master switch in addition to White/Pink. Power states are saved in the project; older projects retain their existing processing when migrated. Turning Memory off also stops its Hold from requesting an unlimited host tail.

In the Noise section, PITCH tunes a band of White or Pink noise to the fundamental of the incoming audio. The live readout shows the closest FL Studio note name and the measured frequency. The spectrum marks that frequency within its display range. At standard DAW sample rates, the detector spans C0 through G10. Put EgoNerve on the individual instrument channel for best results. Deep bass needs longer to settle, and noise stays broadband when there is no clear pitch. PITCH defaults to on in new instances and factory presets. Enable it manually in projects saved before 0.7.3.

0.7.0 appends three independent modules. Noise has separate White/Pink switches, level, tone and input follow. Since0.7.2 it always follows original instrument input activity and closes during pauses at every Follow value; Follow controls how closely its level tracks note dynamics. Its gate uses a4ms zero-crossing hold,1ms attack and4ms release with a-86dBFS detector floor. Spectral/grain tails cannot sustain or retrigger it. It receives audio, not Piano Roll MIDI, so an instrument's own audible release remains part of its detector. Scrape multiplies and folds the input into an irregular metallic rasp without playing an independent impact. Overdrive offers asymmetric saturation, tone, bias and a bass-preserving mode. Scrape and Overdrive use4x oversampled nonlinear residuals; they reduce aliasing without claiming to eliminate it. The new chain is Scrape, Overdrive, then Noise, after the original layers. The global Keep Bass and Keep Attack protections still apply. New controls are off when restoring old projects, and the first twelve preset indices are unchanged.

The editor now displays a real 4096-point Hann-window spectrum of left input/output, with 96 logarithmic peak bands from 20Hz to20kHz, dBFS grid, fills and peak decay. Analysis runs only while an editor is open; fixed atomic display bins keep GUI access separate from audio history. Band-peak aggregation prevents narrow upper harmonics from disappearing between display centres.

Host bypass crossfades over 20 ms while the internal rack keeps processing. A stream that starts bypassed is immediately dry. Hold reports an infinite tail to the host, matching its indefinite spectral sustain; releasing Hold restores the finite tail.

Build:

```sh
cmake -S . -B build -DJUCE_PATH=/path/to/JUCE
cmake --build build --config Release --target EgoNerve_VST3 EgoNerveRegression EgoNerveHost EgoNerveRack EgoNerveLicenseTests
ctest --test-dir build -C Release --output-on-failure
python Test/render_rack_demos.py
python Test/package_test.py
```

Recording provenance and hashes: [Assets/SOURCES.json](Assets/SOURCES.json), [credits](Assets/CREDITS.txt). Rebuild source assets using Test/prepare_recordings.py with the cached public previews in Music/EgoNerve/_source_recordings.

Earlier prototypes are preserved in local Git (0.1 a209c55;0.2 0025c3c). Roughness starting point: Hoffman/Cook, [Real-time dissonancizers](https://www.dafx.de/paper-archive/2008/papers/dafx08_30.pdf), DAFx2008. No claim to invent the underlying effect categories. Automated checks do not establish musical taste or live FL/Windows10 acceptance.


Activation uses the existing EgoOne account and product-specific RSA2048/SHA256 signed, device-bound licences. The private signing key remains on the server. Cached access lasts up to 30 days and renews on a background worker. Without a valid licence the processor smoothly passes the original audio. Project state never contains entitlement. Percentage displays use whole integers while DSP/automation preserve their precision.

DSP/host regressions require a genuine signed licence for this machine; verifier tests use separate test-only keys. The explicit regression --license-probe <signed-cache> preserves/removes/restores the cache to check activation transitions. Run it with DAWs closed. No runtime environment-variable licence bypass is compiled.


0.6.1 activation hardening: a monotonic grant deadline and Windows DPAPI clock checkpoint prevent ordinary clock rollback and cache-only restoration from restarting offline access. Missing/corrupt checkpoint requires verified online refresh. Clock data is merged atomically across processes; audio checks are read-only atomics. A full local account/system snapshot or patched binary remains outside this protection. The activation endpoint also enforces atomic aggregate request limits per IP and licence.
