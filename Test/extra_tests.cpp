#include "ExtraEffects.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr double pi = 3.1415926535897932384626433832795;
using Frame = std::array<float, 2>;
using Audio = std::vector<Frame>;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

Audio tone(double rate, double frequency, double seconds = 1.2, float amplitude = .25f,
           bool isolatedLeft = false) {
    Audio result(static_cast<std::size_t>(std::llround(rate * seconds)));
    for (std::size_t n = 0; n < result.size(); ++n) {
        const auto sample = static_cast<float>(amplitude * std::sin(2 * pi * frequency * double(n) / rate));
        result[n] = {sample, isolatedLeft ? 0.f : sample};
    }
    return result;
}

Audio renderWithDetector(double rate, const nerve::ExtraParameters& settings, const Audio& input,
                         const Audio& detector, std::size_t refreshEvery = 0) {
    require(input.size() == detector.size(), "Detector/source lengths differ");
    nerve::ExtraEffects effect(rate);
    effect.setParameters(settings);
    effect.reset();
    Audio result(input.size());
    for (std::size_t n = 0; n < input.size(); ++n) {
        if (refreshEvery && n % refreshEvery == 0) effect.setParameters(settings);
        result[n] = effect.process(input[n], detector[n]);
    }
    return result;
}

Audio render(double rate, const nerve::ExtraParameters& settings, const Audio& input,
             std::size_t refreshEvery = 0) {
    return renderWithDetector(rate, settings, input, input, refreshEvery);
}

double difference(const Audio& a, const Audio& b, std::size_t start = 0) {
    double power = 0;
    for (std::size_t n = start; n < a.size(); ++n) {
        const auto d = double(a[n][0]) - b[n][0];
        power += d * d;
    }
    return std::sqrt(power / double(a.size() - start));
}

double variationRoughness(const Audio& input, std::size_t start) {
    double mean = 0;
    for (std::size_t n = start; n < input.size(); ++n) mean += input[n][0];
    mean /= double(input.size() - start);
    double differences = 0, energy = 0;
    for (std::size_t n = start + 1; n < input.size(); ++n) {
        const auto d = double(input[n][0]) - input[n - 1][0];
        const auto centered = input[n][0] - mean;
        differences += d * d;
        energy += centered * centered;
    }
    return std::sqrt(differences / std::max(energy, 1e-30));
}

double amplitudeAt(const Audio& input, double rate, double frequency) {
    // These steady windows contain an integer number of source periods at
    // both probe frequencies, avoiding leakage masquerading as distortion.
    const auto begin = static_cast<std::size_t>(std::llround(rate * .25));
    const auto end = static_cast<std::size_t>(std::llround(rate * .85));
    double sine = 0, cosine = 0;
    for (std::size_t n = begin; n < end; ++n) {
        const auto angle = 2 * pi * frequency * double(n) / rate;
        sine += input[n][0] * std::sin(angle);
        cosine += input[n][0] * std::cos(angle);
    }
    return 2 * std::hypot(sine, cosine) / double(end - begin);
}

double harmonicEnergy(const Audio& input, double rate, double frequency) {
    double energy = 0;
    for (int harmonic = 2; harmonic <= 8; ++harmonic) {
        const auto amplitude = amplitudeAt(input, rate, frequency * harmonic);
        energy += amplitude * amplitude;
    }
    return std::sqrt(energy);
}

void finiteAndMono(const Audio& input, const char* name, bool mono = true) {
    for (const auto& frame : input) {
        require(std::isfinite(frame[0]) && std::isfinite(frame[1]), std::string(name) + " generated non-finite audio");
        require(std::abs(frame[0]) < 4 && std::abs(frame[1]) < 4,
                std::string(name) + " runaway gain on a normal-level source");
        if (mono) require(frame[0] == frame[1], std::string(name) + " decorrelated identical mono channels");
    }
}

void silentRight(const Audio& input, const char* name) {
    for (const auto& frame : input)
        require(frame[1] == 0, std::string(name) + " leaks a generated signal into the silent right channel");
}

void zero(const Audio& input, const char* name) {
    for (const auto& frame : input)
        require(frame[0] == 0 && frame[1] == 0, std::string(name) + " generated audio without a source");
}

void noiseChecks(double rate) {
    const auto notes = tone(rate, 440);
    const auto start = static_cast<std::size_t>(rate * .2);
    nerve::ExtraParameters white;
    white.whiteNoise = true;
    white.noiseLevel = .65f;
    white.noiseTone = .8f;
    white.noiseFollow = 0;
    const auto first = render(rate, white, notes);
    require(difference(first, notes, start) > .0005,
            "White noise is inaudible while its input note is playing");
    finiteAndMono(first, "White noise");
    require(first == render(rate, white, notes), "Noise RNG/filter reset is not deterministic");
    require(first == render(rate, white, notes, 1), "Repeated parameter refresh restarts or changes noise");

    auto pink = white;
    pink.whiteNoise = false;
    pink.pinkNoise = true;
    const auto second = render(rate, pink, notes);
    finiteAndMono(second, "Pink noise");
    require(difference(second, notes, start) > .0005, "Pink noise is inaudible");
    // A steady wet source isolates the modulation from the note waveform.
    const Audio steady(notes.size(), Frame{.3f, .3f});
    const auto whiteTexture = renderWithDetector(rate, white, steady, notes);
    const auto pinkTexture = renderWithDetector(rate, pink, steady, notes);
    require(difference(whiteTexture, steady, start) > .0005 && difference(pinkTexture, steady, start) > .0005,
            "The noise colours do not modulate a sustained source");
    const auto whiteRatio = variationRoughness(whiteTexture, start);
    const auto pinkRatio = variationRoughness(pinkTexture, start);
    require(pinkRatio > 0 && pinkRatio < whiteRatio * .85,
            "Pink noise does not have a measurably darker spectrum than white noise");

    auto pitched = white;
    pitched.noisePitch = true;
    require(difference(render(rate, pitched, notes), first, start) > .0001,
            "Pitch tracking does not change the audible noise texture");

    auto both = white;
    both.pinkNoise = true;
    const auto combined = render(rate, both, notes);
    finiteAndMono(combined, "Combined white/pink noise");
    require(difference(combined, first, start) > .0001, "Both noise toggles discard the pink contribution");
    require(difference(combined, second, start) > .0001, "Both noise toggles discard the white contribution");

    const auto quiet = tone(rate, 440, 1.2, .02f);
    const auto loud = tone(rate, 440, 1.2, .7f);
    const auto quietChange = difference(renderWithDetector(rate, both, quiet, notes), quiet, start);
    const auto loudChange = difference(renderWithDetector(rate, both, loud, notes), loud, start);
    require(quietChange > .000001 && quietChange < loudChange * .35,
            "The noise texture does not scale with the actual source level at a fixed detector level");

    both.noiseLevel = 0;
    require(render(rate, both, loud) == loud, "Zero noise level changes the source");
    std::cout << rate << " Hz noise: white/pink roughness " << whiteRatio << '/' << pinkRatio << '\n';
}

void noiseNoteGateChecks(double rate) {
    const auto onFrames = static_cast<std::size_t>(std::llround(rate * .15));
    const auto gapFrames = onFrames;
    const auto period = onFrames + gapFrames;
    constexpr std::size_t count = 4;
    Audio notes(period * count, Frame{});
    for (std::size_t note = 0; note < count; ++note) {
        // The loudest note stresses the transition into digital silence.
        const float amplitude = note == count - 1 ? .95f : .25f;
        for (std::size_t i = 0; i < onFrames; ++i) {
            const float sample = float(amplitude * std::sin(2 * pi * 440 * double(i) / rate));
            notes[note * period + i] = {sample, sample};
        }
    }
    const Audio silence(notes.size(), Frame{});
    const auto detectorNote = tone(rate, 440, .15);
    const Audio detectorSilence(detectorNote.size(), Frame{});
    const auto wetTail = tone(rate, 900, 1.2, .2f);
    Audio leftOnly = notes, rightOnly = notes, antiphase = notes;
    for (std::size_t i = 0; i < notes.size(); ++i) {
        leftOnly[i][1] = 0;
        rightOnly[i][0] = 0;
        antiphase[i][1] = -antiphase[i][0];
    }
    const auto measureBegin = static_cast<std::size_t>(std::llround(rate * .04));
    const auto measureEnd = static_cast<std::size_t>(std::llround(rate * .12));
    for (int colour = 0; colour < 3; ++colour) for (float follow : {0.f, .5f, 1.f}) {
        nerve::ExtraParameters settings;
        settings.whiteNoise = colour != 1;
        settings.pinkNoise = colour != 0;
        settings.noiseLevel = .65f;
        settings.noiseTone = .8f;
        settings.noiseFollow = follow;
        for (const bool pitch : {false, true}) {
            settings.noisePitch = pitch;
            zero(renderWithDetector(rate, settings, detectorSilence, detectorNote), "Noise with a detector-only note");
        }
        settings.noisePitch = false;
        zero(render(rate, settings, silence), "Noise at any Follow value");
        const auto processed = render(rate, settings, notes);
        finiteAndMono(processed, "Note-gated noise");
        require(processed == render(rate, settings, notes, 127),
                "Note-gated noise changes with host parameter refresh timing");
        for (std::size_t note = 0; note < count; ++note) {
            double energy = 0;
            for (std::size_t i = measureBegin; i < measureEnd; ++i) {
                const auto frame = note * period + i;
                const double delta = double(processed[frame][0]) - notes[frame][0];
                energy += delta * delta;
            }
            require(std::sqrt(energy / double(measureEnd - measureBegin)) > .0005,
                    "Noise misses a note at an allowed Follow value");
            for (std::size_t i = 0; i < gapFrames; ++i) {
                const auto frame = note * period + onFrames + i;
                require(processed[frame] == Frame{}, "Noise generates audio in an empty note gap");
            }
        }
        // The original input detector alone controls whether the gate opens.
        require(renderWithDetector(rate, settings, wetTail, silence) == wetTail,
                "A processed tail opens noise without an original input note");

        const auto leftProcessed = render(rate, settings, leftOnly);
        const auto rightProcessed = render(rate, settings, rightOnly);
        const auto antiphaseProcessed = render(rate, settings, antiphase);
        require(difference(leftProcessed, leftOnly) > .0005, "Noise ignores a note in a single input channel");
        require(difference(antiphaseProcessed, antiphase) > .0005, "Noise ignores an antiphase input note");
        silentRight(leftProcessed, "Noise");
        for (std::size_t i = 0; i < notes.size(); ++i) {
            require(rightProcessed[i] == Frame{0, leftProcessed[i][0]},
                    "Noise leaks into a silent left channel or treats left and right differently");
            require(antiphaseProcessed[i] == Frame{processed[i][0], -processed[i][0]},
                    "Noise changes antiphase stereo symmetry");
            const float source = notes[i][0], output = processed[i][0];
            require(source == 0 ? output == 0 : output != 0 && std::signbit(source) == std::signbit(output),
                    "Noise changes the sign or zero crossings of its source");
        }
    }

    // Keep wet audio in both paths while the original detector falls silent in one.
    nerve::ExtraParameters settings;
    settings.whiteNoise = true; settings.noiseLevel = .65f; settings.noiseFollow = 1;
    nerve::ExtraEffects released(rate), continuing(rate);
    released.setParameters(settings); continuing.setParameters(settings);
    released.reset(); continuing.reset();
    const Frame detector{.25f, .25f};
    const Frame source{.3f, .3f};
    for (std::size_t i = 0; i < static_cast<std::size_t>(rate * .2); ++i) {
        released.process(source, detector); continuing.process(source, detector);
    }
    double releasedPower = 0, heldPower = 0;
    const auto releaseBegin = static_cast<std::size_t>(std::llround(rate * .004));
    const auto releaseEnd = static_cast<std::size_t>(std::llround(rate * .005));
    const auto settled = static_cast<std::size_t>(std::llround(rate * .09));
    for (std::size_t i = 0; i < static_cast<std::size_t>(rate * .12); ++i) {
        const auto fade = released.process(source, {}), held = continuing.process(source, detector);
        if (i < static_cast<std::size_t>(rate * .001))
            require(std::abs(fade[0] - held[0]) < .003, "Note-off produces an abrupt noise change");
        if (i >= releaseBegin && i < releaseEnd) {
            const double fadedDelta = double(fade[0]) - source[0];
            const double heldDelta = double(held[0]) - source[0];
            releasedPower += fadedDelta * fadedDelta;
            heldPower += heldDelta * heldDelta;
        }
        if (i >= settled) require(fade == source, "Noise keeps shaping the wet tail after the note gate closes");
    }
    require(heldPower > 0 && releasedPower > heldPower * .5 && releasedPower < heldPower,
            "Noise does not fade smoothly on a remaining wet source after note-off");
    std::cout << rate << " Hz note noise: all colours/Follow values open on notes, close in gaps, and ignore wet tails\n";
}

void scrapeChecks(double rate) {
    nerve::ExtraParameters settings;
    settings.scrapeOn = true;
    settings.scrape = .85f;
    settings.scrapeTone = .7f;
    settings.scrapeMotion = .8f;
    settings.protect = 0;
    const auto source = tone(rate, 900, 1.2, .3f);
    const auto processed = render(rate, settings, source);
    finiteAndMono(processed, "Scrape");
    require(difference(processed, source, static_cast<std::size_t>(rate * .2)) > .002,
            "Scrape does not materially change a sustained source");
    require(processed == render(rate, settings, source), "Scrape reset is not deterministic");
    require(processed == render(rate, settings, source, 127), "Scrape depends on parameter refresh frequency");
    zero(render(rate, settings, Audio(source.size(), Frame{})), "Scrape");
    silentRight(render(rate, settings, tone(rate, 900, 1.2, .3f, true)), "Scrape");

    settings.scrapeMotion = .1f;
    require(difference(processed, render(rate, settings, source), static_cast<std::size_t>(rate * .2)) > .0002,
            "Scrape Chaos control has no measurable effect");
    settings.scrapeTone = .1f;
    require(difference(processed, render(rate, settings, source), static_cast<std::size_t>(rate * .2)) > .0002,
            "Scrape Tone control has no measurable effect");
}

void driveChecks(double rate) {
    for (const auto bassMode : {false, true}) {
        nerve::ExtraParameters settings;
        settings.driveOn = true;
        settings.driveBass = bassMode;
        settings.drive = .9f;
        settings.driveTone = .7f;
        settings.driveBias = .67f;
        const auto frequency = bassMode ? 60.0 : 900.0;
        const auto source = tone(rate, frequency, 1.2, .35f);
        const auto processed = render(rate, settings, source);
        finiteAndMono(processed, bassMode ? "Bass overdrive" : "Melody overdrive");
        require(difference(processed, source, static_cast<std::size_t>(rate * .2)) > .001,
                "Overdrive is only a label: source waveform does not change");
        const auto harmonics = harmonicEnergy(processed, rate, frequency);
        const auto cleanHarmonics = harmonicEnergy(source, rate, frequency);
        require(harmonics > std::max(.0003, cleanHarmonics * 20),
                "Overdrive changes gain but does not create a meaningful nonlinear spectrum");
        if (bassMode)
            require(amplitudeAt(processed, rate, frequency) > .35 * .65,
                    "Bass mode removes the fundamental instead of preserving its body");
        require(processed == render(rate, settings, source, 17), "Overdrive depends on parameter refresh frequency");
        require(processed == render(rate, settings, source), "Overdrive reset is not deterministic");
        zero(render(rate, settings, Audio(source.size(), Frame{})), "Overdrive");
        silentRight(render(rate, settings, tone(rate, frequency, 1.2, .35f, true)), "Overdrive");
        std::cout << rate << " Hz " << (bassMode ? "bass" : "melody") << " overdrive: harmonic amplitude " << harmonics << '\n';
    }
}

void smoothSwitchChecks(double rate) {
    for (int mode = 0; mode < 3; ++mode) {
        nerve::ExtraEffects effect(rate);
        nerve::ExtraEffects reference(rate);
        nerve::ExtraParameters settings;
        settings.noiseFollow = 0;
        effect.setParameters(settings);
        reference.setParameters(settings);
        effect.reset();
        reference.reset();
        const Frame source{.025f, .025f};
        Frame previous{};
        for (int n = 0; n < int(rate * .15); ++n) {
            previous = effect.process(source, source);
            reference.process(source, source);
        }
        if (mode == 0) settings.whiteNoise = true;
        if (mode == 1) settings.scrapeOn = true;
        if (mode == 2) settings.driveOn = true;
        effect.setParameters(settings);
        reference.setParameters(settings);
        const auto first = effect.process(source, source);
        reference.process(source, source);
        // Only the switching boundary is checked: later nonlinear rasp or
        // intentional random-noise changes are part of the requested effect.
        require(std::abs(first[0] - previous[0]) < .001,
                "Effect enable introduces a hard discontinuity instead of a ramp");
        for (int n = 0; n < int(rate * .3); ++n) {
            previous = effect.process(source, source);
            reference.process(source, source);
        }
        settings.whiteNoise = settings.pinkNoise = settings.scrapeOn = settings.driveOn = false;
        effect.setParameters(settings);
        const auto disabled = effect.process(source, source);
        const auto uninterrupted = reference.process(source, source);
        // Compare an identical continuing stream, so a normal random-noise
        // sample change is not falsely attributed to clicking on disable.
        require(std::abs(disabled[0] - uninterrupted[0]) < .001,
                "Effect disable introduces a hard discontinuity instead of a ramp");
        for (int n = 0; n < int(rate * .7); ++n) previous = effect.process(source, source);
        require(std::abs(previous[0] - source[0]) < 1e-5,
                "Disabled effect does not return to the untouched source");
    }
}

void pitchRangeChecks(double rate) {
    nerve::ExtraEffects effect(rate);
    nerve::ExtraParameters settings;
    settings.whiteNoise = true;
    settings.noisePitch = true;
    settings.noiseFollow = 0;
    effect.setParameters(settings);

    auto sound = [&](double midi, double seconds, float amplitude = .22f, bool detectorOnly = false) {
        const double frequency = 440 * std::exp2((midi - 69) / 12);
        for (const auto frame : tone(rate, frequency, seconds, amplitude)) {
            const auto output = effect.process(detectorOnly ? Frame{} : frame, frame);
            if (detectorOnly) require(output == Frame{}, "Pitch tracking creates audio from a detector-only note");
        }
        const double actual = effect.noisePitchHz();
        const double cents = actual > 0 ? std::abs(1200 * std::log2(actual / frequency)) : 10000;
        require(cents < 20, "Pitch tracking at " + std::to_string(int(rate)) + " Hz, MIDI " +
                std::to_string(midi) + ": expected " + std::to_string(frequency) +
                " Hz, got " + std::to_string(actual) + " Hz");
    };

    const int step = rate == 48000 ? 1 : 12;
    for (int midi = 0; midi <= 127; midi += step) {
        effect.reset();
        sound(midi, midi < 24 ? .34 : .13);
    }
    effect.reset();
    sound(0, .34, .0002f); // Low-level zero crossings must not erase tracker history.
    sound(127, .14);       // A leap in both directions without resetting the rack.
    sound(.38, .37);
    sound(116.37, .14, .22f, true);
    Frame output{};
    for (int i = 0; i < int(.14 * rate); ++i) output = effect.process({}, {});
    require(effect.noisePitchHz() == 0 && output == Frame{}, "Pitch or noise survives an empty gap");
    std::cout << int(rate) << " Hz: MIDI " << (step == 1 ? "0 through 127" : "all octaves and endpoints")
              << ", quiet sub, legato, continuous pitch and silence passed\n";
}
}

int main() {
    try {
        std::cout.setf(std::ios::unitbuf);
        for (const auto rate : {32000.0, 44100.0, 48000.0, 96000.0}) {
            auto source = tone(rate, 431, .3, 1.7f);
            nerve::ExtraParameters off;
            require(render(rate, off, source) == source, "All new modules disabled must preserve exact legacy audio, including samples above unity");
            noiseChecks(rate);
            noiseNoteGateChecks(rate);
            scrapeChecks(rate);
            driveChecks(rate);
            smoothSwitchChecks(rate);
            pitchRangeChecks(rate);

            auto combined = off;
            combined.whiteNoise = combined.pinkNoise = combined.scrapeOn = combined.driveOn = true;
            combined.scrape = combined.drive = 1;
            combined.scrapeMotion = 1;
            combined.driveBias = 1;
            combined.noiseLevel = 1;
            const auto stressed = render(rate, combined, tone(rate, 120, 1.2, .5f));
            finiteAndMono(stressed, "Combined extra effects");
            require(stressed == render(rate, combined, tone(rate, 120, 1.2, .5f), 13),
                    "Combined effects depend on host parameter refresh frequency");
            std::cout << rate << " Hz: silence, channel isolation, identity, reset, parameter refresh and switch checks passed\n";
        }
        std::cout << "Independent noise, scrape and overdrive checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
