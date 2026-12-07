#pragma once
#include <array>

namespace nerve {
struct FormantParameters {
    float amount=0,vowel=0,throat=.5f,resonance=.4f;
    bool enabled=false;
};

// Five continuously interpolated vocal formants, excited only by the input.
// No samples, oscillator bank or prerecorded vowels are mixed into the signal.
class FormantVoice {
public:
    explicit FormantVoice(double sampleRate=48000);
    void setParameters(const FormantParameters&);
    void reset();
    std::array<float,2> process(std::array<float,2>);
    float activity() const noexcept { return activityLevel; }
private:
    struct Resonator { double low=0,band=0; };
    double rate=48000,follow=0,powerFollow=0,power=0,gain=0;
    float activityLevel=0;
    FormantParameters target,current;
    std::array<std::array<Resonator,2>,5> filters{};
};
}
