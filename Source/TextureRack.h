#pragma once
#include "NerveCore.h"
#include "NaturalRecordings.h"
#include "ExtraEffects.h"
#include "WornEffects.h"
#include "FormantVoice.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cstdint>
#include <vector>

namespace nerve {
double scatterGrainSeconds(float milliseconds,bool sync,double bpm);
struct RackParameters {
    float nerve=0,character=0.5f,focus=0.5f;
    float metal=0,tune=440,material=0.4f;
    float scatter=0,grainMs=85,motion=0.35f;
    float shadow=0,decay=2,smear=0.35f;
    float mix=1,outputDb=0,attack=1,protect=1;
    bool sync=false,freeze=false,bypass=false;
    float life=0;
    ExtraParameters extra;
    bool nerveOn=true,metalOn=true,scatterOn=true,memoryOn=true,noiseOn=true;
    WornParameters worn;
    FormantParameters formant;
};

class TextureRack {
public:
    explicit TextureRack(double sampleRate);
    void reset();
    void setParameters(RackParameters,double bpm=132);
    void process(const float* input,float* output,std::size_t frames);
    std::array<float,10> activity() const {return lastActivity;}
    float noisePitchHz() const noexcept {return extraEffects.noisePitchHz();}
private:
    struct Filter {
        double b0=1,b1=0,b2=0,a1=0,a2=0;
        std::array<double,2> z1{},z2{};
        float tick(float,int);
        void highpass(double,double,double);
        void clear(){z1={};z2={};}
    };
    struct MetalCarrier {
        double c1=1,c2=0,cosine=1,sine=0,weight=0,targetWeight=0;
        double tick(double);
    };
    struct Grain {bool active=false;double position=0,step=1;int age=0,length=0;double recordingPosition=0;};
    struct ScatterFrame {std::array<float,2> signal{};float coverage=0;};
    static constexpr int fftSize=2048,hopSize=512,bins=fftSize/2+1,olaSize=fftSize*4;
    void updateMetal();
    void spectralFrame();
    void newLifeGesture();
    void tickLife();
    std::array<float,2> metalTick(std::array<float,2>);
    ScatterFrame scatterTick(std::array<float,2>);
    std::array<float,2> shadowTick(std::array<float,2>);
    double random();
    double rate=48000,bpm=132,smooth=0;
    Engine nerveEngine;
    ExtraEffects extraEffects;
    WornEffects wornEffects;
    FormantVoice formantVoice;
    const natural::Library& recordings;
    RackParameters target,current;
    std::array<float,4> layerPower{1,1,1,1};
    std::array<Filter,4> postHighpass;
    std::array<MetalCarrier,8> metalCarriers;
    juce::dsp::Oversampling<float> metalOversampling{2,1,juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true};
    double metalWeightFollow=0;
    std::vector<std::array<float,2>> delay;
    std::size_t writePosition=0,totalSamples=0;
    std::array<Grain,8> grains;
    std::uint32_t rng=0x6e657276;
    std::uint32_t lifeRng=0x4c696665;
    std::array<double,10> lifeValues{},lifeTargets{};
    double lifeFollow=0;
    int lifeCountdown=0;
    int grainCountdown=0;
    double inputEnvelope=0,fastPower=0,slowPower=0,attackGate=1;
    float memoryReady=0;
    int attackHold=0,sinceOnset=0;
    bool onsetArmed=true;
    bool coreWasActive=false;
    juce::dsp::FFT fft{11};
    std::array<float,fftSize> window{};
    std::array<std::array<float,fftSize>,2> history{};
    std::array<std::array<float,fftSize*2>,2> transform{};
    std::array<std::array<float,olaSize>,2> overlap{};
    std::array<std::array<float,bins>,2> held{},phase{},previousPhase{},advance{},blur{};
    int historyPosition=0,overlapPosition=0,hop=0;
    bool spectralValid=false;
    std::size_t spectralSamples=0;
    std::array<float,10> lastActivity{};
};
}

NERVE_EXPORT void* nerve_rack_create(double sampleRate);
NERVE_EXPORT void nerve_rack_destroy(void* rack);
NERVE_EXPORT void nerve_rack_reset(void* rack);
// 19/20/34 legacy values, 39 with layer power, or 40 with Noise Pitch:
// nerve,character,focus,metal,tune,material,scatter,grainMs,motion,
// shadow,decay,smear,mix,outputDb,attack,protect,sync,freeze,bypass,life.
// noiseLevel,noiseTone,noiseFollow,whiteNoise,pinkNoise,scrape,scrapeTone,
// scrapeMotion,scrapeOn,drive,driveTone,driveBias,driveOn,driveBass.
// nerveOn,metalOn,scatterOn,memoryOn,noiseOn.
// 48 adds Warp/Circuit. 53 adds Throat/Vowel/Size/Resonance/ThroatOn.
NERVE_EXPORT void nerve_rack_set(void* rack,const float* values,int count,double bpm);
NERVE_EXPORT void nerve_rack_process(void* rack,const float* input,float* output,int frames);
