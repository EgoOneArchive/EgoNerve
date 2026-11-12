#pragma once
#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>

class NerveLook final:public juce::LookAndFeel_V4{
public:
    NerveLook();
    void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&) override;
};
class EgoNerveEditor final:public juce::AudioProcessorEditor,private juce::Timer{
public:
    explicit EgoNerveEditor(EgoNerveProcessor&);
    ~EgoNerveEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    struct Knob:juce::Component{
        juce::Slider slider;juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        Knob(EgoNerveProcessor&,const char* id,const char* name,const char* help,juce::Colour);
        void resized() override;
    };
    void timerCallback() override;
    EgoNerveProcessor& processor;
    NerveLook look;
    juce::ComboBox presets;
    juce::TextButton previous{"<"},next{">"};
    juce::ToggleButton sync{"SYNC"},hold{"HOLD"},bass{"KEEP BASS"},bypass{"BYPASS"};
    std::array<std::unique_ptr<Knob>,15> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>,4> buttons;
    juce::TooltipWindow tooltip{this,500};
    std::array<juce::Rectangle<int>,4> cards;
    std::array<float,4> lights{};
    float inMeter=0,outMeter=0;
    int lastPreset=-1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EgoNerveEditor)
};
