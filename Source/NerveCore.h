#pragma once
#include <array>
#include <cstddef>

namespace nerve {
struct Parameters {
    double amount = 0.0;       // Amount of the added roughness layer.
    double character = 0.5;    // Existing subband beating -> generated sidebands.
    double focus = 0.5;        // Logarithmic spectral focus, low mids -> upper mids.
    double attack = 1.0;       // Protect the start of detected attacks.
};

class Engine {
public:
    explicit Engine(double sampleRate = 48000.0);
    void reset();
    void setParameters(Parameters parameters);
    // Interleaved stereo; supports in-place operation. No allocations or locks.
    void process(const float* input, float* output, std::size_t frames);
private:
    struct Biquad {
        double b0=1,b1=0,b2=0,a1=0,a2=0;
        std::array<double,2> z1{},z2{};
        double tick(double x,int channel);
        void clear();
        void highpass(double rate,double frequency,double q);
        void lowpass(double rate,double frequency,double q);
        void bandpass(double rate,double frequency,double q);
    };
    struct Band {
        Biquad filter;
        double frequency=0,phase=0,phaseStep=0,fast=0,slowIn=0,slowOut=0;
        double fastCoefficient=0,slowCoefficient=0;
        bool enabled=false;
    };
    static constexpr std::size_t bandCount=19;
    std::array<Band,bandCount> bands;
    std::array<Biquad,4> inputHighpass,outputHighpass;
    std::array<Biquad,2> inputLowpass,outputLowpass;
    double rate=48000,parameterCoefficient=0,fastCoefficient=0,slowAttack=0,slowRelease=0,gateCoefficient=0,gateFallCoefficient=0;
    double fastEnergy=0,slowEnergy=0,gate=1;
    std::size_t hold=0,sinceOnset=0;
    bool onsetArmed=true;
    Parameters target,current;
};
}

#if defined(_WIN32)
#define NERVE_EXPORT extern "C" __declspec(dllexport)
#else
#define NERVE_EXPORT extern "C" __attribute__((visibility("default")))
#endif
NERVE_EXPORT void* nerve_create(double sampleRate);
NERVE_EXPORT void nerve_destroy(void* engine);
NERVE_EXPORT void nerve_reset(void* engine);
NERVE_EXPORT void nerve_set(void* engine,double amount,double character,double focus,double attack);
NERVE_EXPORT void nerve_process(void* engine,const float* input,float* output,int frames);
