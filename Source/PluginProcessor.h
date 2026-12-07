#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <limits>
#include "TextureRack.h"
#include "License.h"

class EgoNerveProcessor final:public juce::AudioProcessor {
public:
    static constexpr int parameterCount=53;
    static constexpr int factoryProgramCount=24;
    struct Preset {const char* name;std::array<float,parameterCount> values;};
    static const std::array<const char*,parameterCount> parameterIds;
    static const std::array<Preset,factoryProgramCount> presets;
    static constexpr int spectrumBins=96;
    std::array<std::atomic<float>,spectrumBins> spectrumIn,spectrumOut;
    std::atomic<int> analysisUsers{0};
    EgoNerveProcessor();
    void prepareToPlay(double,int) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override{return true;}
    const juce::String getName() const override{return EGO_OBF("EgoNerve");}
    bool acceptsMidi() const override{return false;}
    bool producesMidi() const override{return false;}
    bool isMidiEffect() const override{return false;}
    double getTailLengthSeconds() const override;
    int getNumPrograms() override{return int(presets.size());}
    int getCurrentProgram() override{return currentProgram.load();}
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int) override;
    int randomizePreset(juce::Random&);
    bool isRandomPreset() const{return randomPreset.load();}
    void changeProgramName(int,const juce::String&) override{}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    juce::AudioProcessorValueTreeState state;
    egonerve::License license;
    std::atomic<float> inputPeak{0},outputPeak{0};
    std::atomic<float> detectedNoisePitch{0};
    std::array<std::atomic<float>,10> activity;
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    nerve::RackParameters settings() const;
    void applyPreset(const std::array<float,parameterCount>&);
    void render(juce::AudioBuffer<float>&,bool hostBypass);
    void analyse(float input,float output);
    std::array<std::atomic<float>*,parameterCount> values{};
    std::atomic<int> currentProgram{0};
    std::atomic<bool> randomPreset{false};
    std::unique_ptr<nerve::TextureRack> rack;
    std::array<float,1024> scratch{},processed{};
    double hostDryMix=0,bypassFollow=0;
    bool bypassInitialized=false;
    static constexpr int spectrumSize=4096;
    juce::dsp::FFT spectrumFft{12};
    std::array<float,spectrumSize> spectrumHistoryIn{},spectrumHistoryOut{},spectrumWindow{};
    std::array<float,spectrumSize*2> spectrumWorkIn{},spectrumWorkOut{};
    std::array<double,spectrumBins> spectrumPositions{};
    int spectrumPosition=0,spectrumHop=0,spectrumSamples=0;
    float spectrumScale=1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EgoNerveProcessor)
};
