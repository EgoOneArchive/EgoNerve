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

double rms(const Audio& input, std::size_t start = 0) {
    double power = 0;
    for (std::size_t n = start; n < input.size(); ++n) power += double(input[n][0]) * input[n][0];
    return std::sqrt(power / double(input.size() - start));
}

double difference(const Audio& a, const Audio& b, std::size_t start = 0) {
    double power = 0;
    for (std::size_t n = start; n < a.size(); ++n) {
        const auto d = double(a[n][0]) - b[n][0];
        power += d * d;
    }
    return std::sqrt(power / double(a.size() - start));
}

double differenceToEnergy(const Audio& input, std::size_t start) {
    double differences = 0, energy = 0;
    for (std::size_t n = std::max<std::size_t>(1, start); n < input.size(); ++n) {
        const auto d = double(input[n][0]) - input[n - 1][0];
        differences += d * d;
        energy += double(input[n][0]) * input[n][0];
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
        require(frame[0] == 0 && frame[1] == 0, std::string(name) + " generated an autonomous source from cold silence");
}

void noiseChecks(double rate) {
    const Audio silence(static_cast<std::size_t>(rate * 1.2), Frame{});
    const auto notes = tone(rate, 440);
    nerve::ExtraParameters white;
    white.whiteNoise = true;
    white.noiseLevel = .65f;
    white.noiseTone = .8f;
    white.noiseFollow = 0;
    // Keep the rendered signal empty to measure the noise spectrum alone.
    // Its detector is a real note: no control value may create free-running hiss.
    const auto first = renderWithDetector(rate, white, silence, notes);
    require(rms(first, static_cast<std::size_t>(rate * .2)) > .0005,
            "White noise is inaudible while its input note is playing");
    finiteAndMono(first, "White noise");
    require(first == renderWithDetector(rate, white, silence, notes), "Noise RNG/filter reset is not deterministic");
    require(first == renderWithDetector(rate, white, silence, notes, 1), "Repeated parameter refresh restarts or changes noise");

    auto pink = white;
    pink.whiteNoise = false;
    pink.pinkNoise = true;
    const auto second = renderWithDetector(rate, pink, silence, notes);
    finiteAndMono(second, "Pink noise");
    require(rms(second, static_cast<std::size_t>(rate * .2)) > .0005, "Pink noise is inaudible");
    const auto whiteRatio = differenceToEnergy(first, static_cast<std::size_t>(rate * .2));
    const auto pinkRatio = differenceToEnergy(second, static_cast<std::size_t>(rate * .2));
    require(pinkRatio < whiteRatio * .85, "Pink noise does not have a measurably darker spectrum than white noise");

    auto followed = white;
    followed.noiseFollow = 1;
    zero(render(rate, followed, silence), "Input-following white noise");
    followed.whiteNoise = false;
    followed.pinkNoise = true;
    zero(render(rate, followed, silence), "Input-following pink noise");
    require(difference(render(rate, followed, notes), notes, static_cast<std::size_t>(rate * .2)) > .0005,
            "Input-following noise never opens on a real source");

    auto both = white;
    both.pinkNoise = true;
    const auto combined = renderWithDetector(rate, both, silence, notes);
    finiteAndMono(combined, "Combined white/pink noise");
    require(difference(combined, first, static_cast<std::size_t>(rate * .2)) > .0001,
            "Both noise toggles discard the pink contribution");
    require(difference(combined, second, static_cast<std::size_t>(rate * .2)) > .0001,
            "Both noise toggles discard the white contribution");
    std::cout << rate << " Hz noise: white/pink roughness " << whiteRatio << '/' << pinkRatio << '\n';
}

void noiseNoteGateChecks(double rate) {
    const auto onFrames = static_cast<std::size_t>(std::llround(rate * .15));
    const auto gapFrames = onFrames;
    const auto period = onFrames + gapFrames;
    constexpr std::size_t count = 4;
    Audio notes(period * count, Frame{});
    for (std::size_t note = 0; note < count; ++note) {
        // The final note is deliberately much louder: its envelope must not
        // leave a long wash of noise in the following empty piano-roll space.
        const float amplitude = note == count - 1 ? .95f : .25f;
        for (std::size_t i = 0; i < onFrames; ++i) {
            const float sample = float(amplitude * std::sin(2 * pi * 440 * double(i) / rate));
            notes[note * period + i] = {sample, sample};
        }
    }
    const Audio silence(notes.size(), Frame{});
    const auto measureBegin = static_cast<std::size_t>(std::llround(rate * .04));
    const auto measureEnd = static_cast<std::size_t>(std::llround(rate * .12));
    const auto gapSilenceBegin = static_cast<std::size_t>(std::llround(rate * .10));
    for (int colour = 0; colour < 3; ++colour) for (float follow : {0.f, .5f, 1.f}) {
        nerve::ExtraParameters settings;
        settings.whiteNoise = colour != 1;
        settings.pinkNoise = colour != 0;
        settings.noiseLevel = .65f;
        settings.noiseTone = .8f;
        settings.noiseFollow = follow;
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
            for (std::size_t i = gapSilenceBegin; i < gapFrames; ++i) {
                const auto frame = note * period + onFrames + i;
                require(processed[frame][0] == 0 && processed[frame][1] == 0,
                        "Noise keeps hissing in the final 50ms of an empty 150ms note gap");
            }
        }
        // Only the original input detector may open the noise. A still-playing
        // wet tail from another stage is not a new note and must not sustain it.
        const auto wetTail = tone(rate, 900, 1.2, .2f);
        require(renderWithDetector(rate, settings, wetTail, silence) == wetTail,
                "A processed tail opens noise without an original input note");
        Audio rightOnly = notes;
        for (auto& frame : rightOnly) frame[0] = 0;
        const auto rightTriggered = renderWithDetector(rate, settings, silence, rightOnly);
        require(rms(rightTriggered) > .0005, "Noise ignores notes present only in the right input channel");
        finiteAndMono(rightTriggered, "Right-triggered note noise");
    }

    // A matched continuing stream removes random sample changes from the
    // boundary check. Note release must begin softly rather than hard-muting.
    nerve::ExtraParameters settings;
    settings.whiteNoise = true; settings.noiseLevel = .65f; settings.noiseFollow = 1;
    nerve::ExtraEffects released(rate), continuing(rate);
    released.setParameters(settings); continuing.setParameters(settings);
    released.reset(); continuing.reset();
    const Frame detector{.25f, .25f};
    for (std::size_t i = 0; i < static_cast<std::size_t>(rate * .2); ++i) {
        released.process({}, detector); continuing.process({}, detector);
    }
    double releaseBoundaryDifference = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(rate * .001); ++i) {
        const auto fade = released.process({}, {}), held = continuing.process({}, detector);
        releaseBoundaryDifference = std::max(releaseBoundaryDifference, std::abs(double(fade[0]) - held[0]));
    }
    require(releaseBoundaryDifference < .003,
            "Noise note-off begins with an abrupt cut rather than a smoothed release");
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

    auto sound = [&](double midi, double seconds, float amplitude = .22f) {
        const double frequency = 440 * std::exp2((midi - 69) / 12);
        for (const auto frame : tone(rate, frequency, seconds, amplitude))
            effect.process(frame, frame);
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
    sound(116.37, .14);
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
