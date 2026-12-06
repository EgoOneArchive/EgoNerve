#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nerve {

struct WornParameters {
    float warp=0, warpRate=.35f, warpWear=.5f;
    bool warpOn=false;
    float circuit=0, circuitTone=.6f, circuitChaos=.5f;
    bool circuitOn=false;
};

// Input-dependent tape instability and failing electrical contacts.
// Both paths are exactly silent for silence and exactly dry when disabled.
class WornEffects {
public:
    explicit WornEffects(double sampleRate=48000);
    void setParameters(const WornParameters&);
    void reset();
    std::array<float,2> process(std::array<float,2> input,std::array<float,2> detector);
    std::array<float,2> activity() const;
private:
    double random();
    std::array<float,2> warpSample(std::array<float,2>);
    std::array<float,2> circuitSample(std::array<float,2>,std::array<float,2>);
    double rate=48000, follow=0, phase=0, drift=0, driftTarget=0;
    double warpPower=0, circuitPower=0, contact=1, contactTarget=1, envelope=0;
    double warpGain=0, circuitGain=0;
    int warpCountdown=0, circuitCountdown=0;
    std::size_t writePosition=0;
    std::vector<std::array<float,2>> delay;
    WornParameters target, current;
    std::uint32_t rng=0x574f524e;
    double activityFollow=0;
    std::array<double,2> activityPower{};
};
}
