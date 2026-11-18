#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <limits>
#include "TextureRack.h"
#include "License.h"

class EgoNerveProcessor final:public juce::AudioProcessor {
public:
    static constexpr int parameterCount=20;
    struct Preset {const char* name;std::array<float,parameterCount> values;};
    static const std::array<const char*,parameterCount> parameterIds;
    static const std::array<Preset,12> presets;
    EgoNerveProcessor();
    void prepareToPlay(double,int) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override{return true;}
    const juce::String getName() const override{return "EgoNerve";}
    bool acceptsMidi() const override{return false;}
    bool producesMidi() const override{return false;}
    bool isMidiEffect() const override{return false;}
    double getTailLengthSeconds() const override{return !license.allowed()?0:values[17]->load()>=0.5f?std::numeric_limits<double>::infinity():12;}
    int getNumPrograms() override{return int(presets.size());}
    int getCurrentProgram() override{return currentProgram.load();}
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int) override;
    void changeProgramName(int,const juce::String&) override{}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    juce::AudioProcessorValueTreeState state;
    egonerve::License license;
    std::atomic<float> inputPeak{0},outputPeak{0};
    std::array<std::atomic<float>,4> activity;
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    nerve::RackParameters settings() const;
    void render(juce::AudioBuffer<float>&,bool hostBypass);
    std::array<std::atomic<float>*,parameterCount> values{};
    std::atomic<int> currentProgram{0};
    std::unique_ptr<nerve::TextureRack> rack;
    std::array<float,1024> scratch{},processed{};
    double hostDryMix=0,bypassFollow=0;
    bool bypassInitialized=false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EgoNerveProcessor)
};
