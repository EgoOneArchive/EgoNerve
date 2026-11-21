#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cstdint>

namespace nerve {

struct ExtraParameters {
    float noiseLevel=.22f,noiseTone=.55f,noiseFollow=1;
    bool whiteNoise=false,pinkNoise=false;
    bool noisePitch=false;
    float scrape=.55f,scrapeTone=.6f,scrapeMotion=.5f;
    bool scrapeOn=false;
    float drive=.55f,driveTone=.5f,driveBias=.5f;
    bool driveOn=false,driveBass=true;
    float protect=1;
};

// Three independent inserts: input-derived scrape -> overdrive -> noise.
// The nonlinear paths oversample their residual f(x)-x, so the direct signal
// does not acquire the oversampler's delay at intermediate effect amounts.
class ExtraEffects {
public:
    explicit ExtraEffects(double sampleRate);
    void setParameters(const ExtraParameters&);
    void reset();
    std::array<float,2> process(std::array<float,2> input,std::array<float,2> detector);
    std::array<float,3> activity() const;
    float noisePitchHz() const noexcept { return float(detectedPitch); }

private:
    struct Biquad {
        double b0=1,b1=0,b2=0,a1=0,a2=0;
        std::array<double,2> z1{},z2{};
        double tick(double,int);
        void highpass(double,double);
        void lowpass(double,double,double);
        void clear(){z1={};z2={};}
    };
    struct OnePole {
        double coefficient=0;
        std::array<double,2> memory{};
        double tick(double,int);
        void lowpass(double,double);
        void clear(){memory={};}
    };
    struct DCBlock {
        double pole=.999;
        std::array<double,2> previousInput{},previousOutput{};
        double tick(double,int);
        void clear(){previousInput={};previousOutput={};}
    };
    struct PitchTracker {
        enum class Band { sub, mid, high };
        PitchTracker(double sampleRate,Band band);
        void reset();
        void push(std::array<float,2> input);
        double frequency=0,singleToneHz=0;
    private:
        double estimate(double& directPitch) const;
        static constexpr int historySize=1024;
        std::array<Biquad,3> antiAlias;
        std::array<std::array<float,2*historySize>,2> history{};
        std::array<float,2*historySize> inputPower{};
        int stride=1,phase=0,position=0,filled=0,elapsed=0;
        int window=0,hop=0,longestLag=0,missedFrames=0,filterCount=2;
        double analysisRate=0,minimumHz=0,maximumHz=0,pending=0,accumulatedPower=0;
        Band band;
    };
    double nextNoise();
    double nextScrape();
    void updateFilters();
    void followParameters();
    std::array<float,2> scrapeSample(std::array<float,2>);
    std::array<float,2> driveSample(std::array<float,2>);
    double whiteAndPink(double& pink);
    double tuneNoise(double rawNoise,double broadband,std::array<float,2> detector);
    void updateNoiseResonator();

    double rate=48000,parameterFollow=0,envelopeAttack=0,envelopeRelease=0;
    double detectorPower=0,whiteGain=0,pinkGain=0,scrapeGain=0,driveGain=0,bassMode=1;
    double noiseGate=0,noiseGateAttack=0,noiseGateRelease=0;
    int noiseGateHold=0,noiseGateHoldSamples=1;
    PitchTracker subPitch,midPitch,highPitch;
    bool trackingPitch=false;
    int pitchHold=0,pitchHoldSamples=1;
    double pitchMix=0,pitchMixStep=0,pitchFrequencyStep=0,pitchLogFrequency=0;
    double detectedPitch=0;
    double resonatorA1=0,resonatorA2=0,resonatorA3=0,resonatorScale=0;
    double resonatorI1=0,resonatorI2=0;
    double motionFollow=0,motion=0,motionTarget=0;
    int motionCountdown=0;
    ExtraParameters target,current;
    std::uint32_t noiseRng=0x57484954,scrapeRng=0x53435250;
    std::uint64_t samples=0;
    std::array<double,6> pinkMemory{},pinkPole{},pinkWeight{};
    double pinkNormalization=1;
    std::array<double,5> scrapePhase{};
    std::array<Biquad,2> scrapeInputHighpass,scrapeResidualHighpass,driveResidualHighpass;
    OnePole scrapeLowpass,driveLowpass,driveBassLowpass,noiseLowpass;
    Biquad noiseHighpass;
    DCBlock scrapeDC,driveDC;
    juce::dsp::Oversampling<float> scrapeOversampling{2,2,juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true};
    juce::dsp::Oversampling<float> driveOversampling{2,2,juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true};
    std::array<double,3> activityPower{};
    double activityFollow=0;
};
}
