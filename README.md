# EgoNerve 0.7.5 — texture, noise and saturation

Windows x64 VST3 with a serial signal path: Nerve → Metal → Scatter → Memory → Scrape → Overdrive → Noise. Each stage processes the sound from the preceding stage. Master Mix is fixed at 100% and each Amount controls its stage. Keep Attack and bypass can bring back the original signal at the output. Parameter IDs and preset slots are unchanged; enabled effects in older projects will sound different.

Metal reshapes the incoming waveform using a modulation profile derived from real CC0 metal and glass recordings. Its modulated part runs at 2x sample rate. At full Amount the carrier comes from that path. Scatter reshapes the previous stage's signal into forward grains. The recorded surfaces modulate those grains. Memory morphs the same signal toward its spectral history and retains its release and Hold functions. The history effects ease in as they collect source audio.

Life adds slowly changing, attack-reactive gestures to the roughness focus, metallic profile, grain colour and spectral smear. The lowest modulation frequency and the synced grain duration remain fixed under Life. Its random stream is separate from the existing grain sequence; Life=0 disables the movement. Metal itself intentionally changes from the0.4 body-resonator design. Old project states without Life explicitly restore it to zero. The original eight preset indices are retained, with Living Metal, Glass Thread, Nervous Pulse and Worn Signal appended.

The editor uses the EgoAir/EgoGen palette and control style: left layer selection, live spectrum, detail controls and 11 colour themes. Clicking EGO NERVE cycles themes and saves the choice in the plugin's own application-data folder. Colour changes do not affect audio settings.

Twenty-four programs, mono/stereo, project parameter state, bass/attack protection and output meters are included. Output starts at 0 dB in new instances and factory presets. Projects restore their saved Output. Noise, Scrape and Drive each have Bass and Melody presets. RANDOM generates new settings for one or two effects and keeps the current Output trim. LICENSE opens activation beside the version in the lower right. Audition exports are level-matched separately. Hold and grain history are not saved audio recordings in the project; parameters are saved.

Every left-hand stage has a separate automatable ON/OFF button. Power fades the stage without changing Amount, tone or noise-type choices. Power states are saved in the project. Turning Memory off also stops its Hold from requesting an unlimited host tail.

Noise uses White and Pink controls to move the gain and soft saturation of the current waveform. PITCH sets the speed of that motion relative to the original input note. The live readout shows the FL Studio note and measured frequency. At standard DAW sample rates the detector spans C0 through G10. Deep bass needs longer to settle. When there is no clear pitch, the texture uses broadband modulation. PITCH defaults to on in new instances and factory presets. Enable it manually in projects saved before 0.7.3.

Follow sets how closely texture strength tracks input dynamics. The detector listens to the original audio. A silent channel stays silent under Noise, including the first sample of a gap. Scrape folds its input into an irregular metal rasp. Overdrive offers asymmetric saturation, tone, bias and a bass-preserving mode. Both nonlinear stages use 4x oversampling.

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
