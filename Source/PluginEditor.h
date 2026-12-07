#pragma once
#include "PluginProcessor.h"
#include "Theme.h"
#include <juce_gui_extra/juce_gui_extra.h>

class NerveLook final:public juce::LookAndFeel_V4 {
public:
    NerveLook();
    void applyTheme(int);
    juce::Colour bg,panel,raised,line,text,dim,accent,accent2,blood;
    void drawRotarySlider(juce::Graphics&,int,int,int,int,float,float,float,juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&,juce::Button&,const juce::Colour&,bool,bool) override;
    void drawToggleButton(juce::Graphics&,juce::ToggleButton&,bool,bool) override;
    void drawComboBox(juce::Graphics&,int,int,bool,int,int,int,int,juce::ComboBox&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;
};
class EgoNerveEditor final:public juce::AudioProcessorEditor,private juce::Timer {
public:
    explicit EgoNerveEditor(EgoNerveProcessor&);
    ~EgoNerveEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void selectTheme(int,bool persist=false);
    int currentTheme() const{return theme;}
private:
    struct Knob:juce::Component {
        juce::Slider slider;juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        Knob(EgoNerveProcessor&,const char*,const char*,const char*);
        void resized() override;
    };
    struct Layer:juce::Button {
        Layer(EgoNerveProcessor&,NerveLook&,int);
        void paintButton(juce::Graphics&,bool,bool) override;
        void resized() override;
        NerveLook& look;int index;float activity=0;
        juce::Slider amount;
        juce::TextButton power{"OFF"};
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        std::unique_ptr<juce::ParameterAttachment> powerAttachment;
    };
    void selectLayer(int);
    void syncPresetSelection();
    void timerCallback() override;
    void drawSource(juce::Graphics&);
    void updateNoisePitchReadout();
    void showActivation();
    std::unique_ptr<juce::AlertWindow> activationDialog;
    EgoNerveProcessor& processor;
    NerveLook look;
    juce::ComboBox presets;
    juce::TextButton previous{"<"},next{">"},random{"RANDOM"};
    juce::TextButton activation{EGO_OBF("LICENSE")};
    juce::ToggleButton sync{"SYNC"},hold{"HOLD"},bass{"KEEP BASS"},bypass{"BYPASS"};
    juce::ToggleButton whiteNoise{"WHITE"},pinkNoise{"PINK"},scrapeOn{"ENABLE"},driveOn{"ENABLE"},driveBass{"BASS MODE"};
    juce::ToggleButton noisePitch{"PITCH"};
    juce::Label noisePitchReadout;
    juce::Slider life;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> lifeAttachment;
    std::array<std::unique_ptr<Knob>,EgoNerveProcessor::parameterCount> knobs;
    std::array<std::unique_ptr<Layer>,10> layers;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>,10> buttons;
    juce::TooltipWindow tooltip{this,500};
    juce::Rectangle<int> sourceArea,controlArea,globalArea,titleArea,noisePitchArea;
    std::array<float,EgoNerveProcessor::spectrumBins> displaySpectrumIn{},displaySpectrumOut{},spectrumPeak{};
    float inMeter=0,outMeter=0,pulse=0;
    float displayedNoisePitch=0;
    int theme=0,selected=0,lastPreset=-1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EgoNerveEditor)
};
