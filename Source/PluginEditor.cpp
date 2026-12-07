#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace {
const std::array<const char*,10> titles{"NERVE","METAL","SCATTER","MEMORY","NOISE","SCRAPE","OVERDRIVE","WARP","CIRCUIT","THROAT"};
const std::array<const char*,10> descriptions{"Roughness and beating","Metallic input texture","Grain reshaping / live surface","Spectral hold / timbre smear","White / pink texture","Aggressive metallic rasp","Bass / melody saturation","Unstable worn tape / pitch drift","Failing contacts / input-driven breakup","Vocal formants / input-driven resonance"};
constexpr std::array<std::array<int,4>,10> layerKnobs{{{0,1,2,-1},{3,4,5,-1},{6,7,8,-1},{9,10,11,-1},{20,21,22,-1},{25,26,27,-1},{29,30,31,-1},{40,41,42,-1},{44,45,46,-1},{48,49,50,51}}};
constexpr std::array<const char*,10> layerPowerIds{"nerveOn","metalOn","scatterOn","memoryOn","noiseOn","scrapeOn","driveOn","warpOn","circuitOn","throatOn"};
constexpr int noiseLayer=4;
constexpr float lowestSpectrumHz=20.f,highestSpectrumHz=20000.f;
void panel(juce::Graphics& g,juce::Rectangle<int> area,const NerveLook& look){g.setColour(look.panel);g.fillRect(area);g.setColour(look.line);g.drawRect(area,1);}
}
NerveLook::NerveLook(){applyTheme(0);}
void NerveLook::applyTheme(int index){
    const auto& p=nerveui::palette(index);bg=juce::Colour(p.background);panel=juce::Colour(p.panel);raised=juce::Colour(p.raised);line=juce::Colour(p.line);
    text=juce::Colour(p.text);dim=juce::Colour(p.dim);accent=juce::Colour(p.accent);accent2=juce::Colour(p.accent2);blood=juce::Colour(p.blood);
    setColour(juce::Slider::textBoxTextColourId,text);setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId,juce::Colours::transparentBlack);setColour(juce::Slider::thumbColourId,accent);
    setColour(juce::Slider::trackColourId,accent);setColour(juce::Slider::backgroundColourId,line);
    setColour(juce::ComboBox::backgroundColourId,raised);setColour(juce::ComboBox::textColourId,text);setColour(juce::ComboBox::outlineColourId,line);
    setColour(juce::PopupMenu::backgroundColourId,panel);setColour(juce::PopupMenu::textColourId,text);setColour(juce::PopupMenu::highlightedBackgroundColourId,raised);
    setColour(juce::TextButton::textColourOffId,text);setColour(juce::TextButton::textColourOnId,accent.contrasting());
    setColour(juce::ToggleButton::textColourId,dim);setColour(juce::ToggleButton::tickColourId,accent);
}
void NerveLook::drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float position,float start,float end,juce::Slider& slider){
    auto area=juce::Rectangle<float>(float(x),float(y),float(w),float(h)).reduced(8);
    const float r=std::min(area.getWidth(),area.getHeight())*.5f,cx=area.getCentreX(),cy=area.getCentreY(),angle=start+position*(end-start);
    g.setGradientFill(juce::ColourGradient(raised.brighter(.08f),cx,cy-r,panel.darker(.3f),cx,cy+r,false));
    g.fillEllipse(cx-r*.7f,cy-r*.7f,r*1.4f,r*1.4f);g.setColour(line);g.drawEllipse(cx-r*.7f,cy-r*.7f,r*1.4f,r*1.4f,1);
    juce::Path track;track.addCentredArc(cx,cy,r*.88f,r*.88f,0,start,end,true);g.setColour(line);g.strokePath(track,juce::PathStrokeType(3.5f));
    float from=start;if(slider.getMinimum()<0&&slider.getMaximum()>0)from=start+float(slider.valueToProportionOfLength(0))*(end-start);
    juce::Path value;value.addCentredArc(cx,cy,r*.88f,r*.88f,0,std::min(from,angle),std::max(from,angle),true);
    g.setColour(accent.withAlpha(slider.isMouseOverOrDragging()?1.f:.85f));g.strokePath(value,juce::PathStrokeType(3.5f));
    g.setColour(text);g.drawLine(cx+std::sin(angle)*r*.18f,cy-std::cos(angle)*r*.18f,cx+std::sin(angle)*r*.6f,cy-std::cos(angle)*r*.6f,2.4f);
    g.setColour(accent);g.fillEllipse(cx+std::sin(angle)*r*.88f-3,cy-std::cos(angle)*r*.88f-3,6,6);
}
void NerveLook::drawButtonBackground(juce::Graphics& g,juce::Button& button,const juce::Colour&,bool hot,bool down){
    auto area=button.getLocalBounds().toFloat().reduced(1);g.setColour(button.getToggleState()?accent.withAlpha(down?.7f:.9f):(hot?raised.brighter(.12f):raised));g.fillRoundedRectangle(area,4);
    g.setColour(hot||button.getToggleState()?accent:line);g.drawRoundedRectangle(area,4,1);
}
void NerveLook::drawToggleButton(juce::Graphics& g,juce::ToggleButton& button,bool hot,bool){
    auto box=juce::Rectangle<float>(3,float(button.getHeight())*.5f-7,14,14);g.setColour(button.getToggleState()?accent.withAlpha(.15f):bg);g.fillRoundedRectangle(box,3);
    g.setColour(hot?accent:line);g.drawRoundedRectangle(box,3,1);
    if(button.getToggleState()){g.setColour(accent);g.drawLine(box.getX()+3,box.getY()+7,box.getX()+6,box.getY()+10,1.7f);g.drawLine(box.getX()+6,box.getY()+10,box.getRight()-2,box.getY()+3,1.7f);}
    g.setColour(button.getToggleState()?text:dim);g.setFont(juce::FontOptions("Consolas",11,juce::Font::plain));g.drawText(button.getButtonText(),23,0,button.getWidth()-25,button.getHeight(),juce::Justification::centredLeft);
}
void NerveLook::drawComboBox(juce::Graphics& g,int w,int h,bool,int,int,int,int,juce::ComboBox&){
    auto area=juce::Rectangle<float>(.5f,.5f,float(w)-1,float(h)-1);g.setColour(raised);g.fillRoundedRectangle(area,4);g.setColour(line);g.drawRoundedRectangle(area,4,1);
    juce::Path arrow;arrow.startNewSubPath(float(w)-20,float(h)*.43f);arrow.lineTo(float(w)-15,float(h)*.58f);arrow.lineTo(float(w)-10,float(h)*.43f);g.setColour(accent);g.strokePath(arrow,juce::PathStrokeType(1.6f));
}
juce::Label* NerveLook::createSliderTextBox(juce::Slider&){
    auto* label=new juce::Label;label->setJustificationType(juce::Justification::centred);label->setFont(juce::FontOptions("Consolas",12,juce::Font::plain));
    label->setColour(juce::Label::textColourId,text);label->setColour(juce::Label::textWhenEditingColourId,text);
    label->setColour(juce::Label::backgroundColourId,juce::Colours::transparentBlack);label->setColour(juce::Label::backgroundWhenEditingColourId,raised);
    label->setColour(juce::Label::outlineWhenEditingColourId,accent);return label;
}

EgoNerveEditor::Knob::Knob(EgoNerveProcessor& p,const char* id,const char* name,const char* help){
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);slider.setTextBoxStyle(juce::Slider::TextBoxBelow,false,110,22);slider.setTooltip(help);
    attachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state,id,slider);
    const juce::String key(id);
    slider.textFromValueFunction=[key,&p](double value){
        if(key=="tune")return juce::String(juce::roundToInt(value))+" Hz";
        if(key=="grain"){
            if(p.state.getRawParameterValue("sync")->load()>=.5f){constexpr std::array<const char*,5> grid{"1/32","1/16","1/8","1/8 D","1/4"};return juce::String(grid[std::size_t(juce::jlimit(0,4,int(std::round((value-25)/215*4))))]);}
            return juce::String(juce::roundToInt(value))+" ms";
        }
        if(key=="decay")return juce::String(value,2)+" s";
        if(key=="output")return juce::String(value,1)+" dB";
        if(key=="material")return juce::String(juce::roundToInt(value*100))+"% glass";
        return juce::String(juce::roundToInt(value*100))+"%";
    };
    slider.valueFromTextFunction=[key](juce::String value){
        if(key=="grain"&&value.contains("/")){const std::array<juce::String,5> grid{"1/32","1/16","1/8","1/8 D","1/4"};for(std::size_t i=0;i<grid.size();++i)if(value.trim()==grid[i])return 25+215.0*i/4;}
        const double number=value.retainCharacters("0123456789.-").getDoubleValue();return key=="tune"||key=="grain"||key=="decay"||key=="output"?number:number*.01;
    };
    slider.updateText();label.setText(name,juce::dontSendNotification);label.setJustificationType(juce::Justification::centred);label.setFont(juce::FontOptions("Consolas",11,juce::Font::plain));
    addAndMakeVisible(slider);addAndMakeVisible(label);
}
void EgoNerveEditor::Knob::resized(){auto area=getLocalBounds();label.setBounds(area.removeFromBottom(20));slider.setBounds(area);}
EgoNerveEditor::Layer::Layer(EgoNerveProcessor& p,NerveLook& lf,int number):Button(titles[std::size_t(number)]),look(lf),index(number){
    setClickingTogglesState(true);setRadioGroupId(713);amount.setSliderStyle(juce::Slider::LinearHorizontal);amount.setTextBoxStyle(juce::Slider::NoTextBox,true,0,0);
    attachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state,EgoNerveProcessor::parameterIds[std::size_t(layerKnobs[std::size_t(index)][0])],amount);
    setTooltip(descriptions[std::size_t(index)]);
    power.setName("layer-power-"+juce::String(index));
    power.setTitle(juce::String(titles[std::size_t(index)])+" power");
    power.setClickingTogglesState(true);
    power.setTooltip("Turn "+juce::String(titles[std::size_t(index)])+" on or off. Amount and the other settings are retained.");
    power.onStateChange=[this]{power.setButtonText(power.getToggleState()?"ON":"OFF");repaint();};
    if(auto* parameter=p.state.getParameter(layerPowerIds[std::size_t(index)])){
        powerAttachment=std::make_unique<juce::ParameterAttachment>(*parameter,[this](float value){
            // Host/preset/state updates must never simulate a user's click.
            power.setToggleState(value>=.5f,juce::dontSendNotification);
            power.setButtonText(power.getToggleState()?"ON":"OFF");repaint();
        },nullptr);
        powerAttachment->sendInitialUpdate();
    }
    power.onClick=[this,&p]{
        // A 0.7.0 project may have no noise type selected. The first explicit
        // Noise power-on selects White, rather than enabling a silent module.
        if(index==noiseLayer&&power.getToggleState()&&p.state.getRawParameterValue("whiteNoise")->load()<.5f&&p.state.getRawParameterValue("pinkNoise")->load()<.5f){
            if(auto* parameter=p.state.getParameter("whiteNoise")){
                parameter->beginChangeGesture();parameter->setValueNotifyingHost(1);parameter->endChangeGesture();
            }
        }
        if(powerAttachment)powerAttachment->setValueAsCompleteGesture(power.getToggleState()?1.f:0.f);
    };
    power.setButtonText(power.getToggleState()?"ON":"OFF");
    addAndMakeVisible(amount);addAndMakeVisible(power);
}
void EgoNerveEditor::Layer::resized(){
    power.setBounds(getWidth()-64,2,52,20);
    // Keep the compact tab's slider on its own row. A percentage here used to
    // share the power button's right edge and became unreadable at small sizes.
    amount.setBounds(12,getHeight()-12,getWidth()-24,7);
}
void EgoNerveEditor::Layer::paintButton(juce::Graphics& g,bool hot,bool){
    g.setColour(getToggleState()?look.raised:look.panel);g.fillRect(getLocalBounds());g.setColour(getToggleState()?look.accent:(hot?look.accent.withAlpha(.4f):look.line));g.drawRect(getLocalBounds(),1);
    g.setColour(power.getToggleState()?look.accent.withAlpha(.25f+juce::jlimit(0.f,.75f,activity*8)):look.dim.withAlpha(.25f));g.fillRect(8,10,3,18);
    g.setColour(getToggleState()?look.text:look.dim);g.setFont(juce::FontOptions("Consolas",13,juce::Font::bold));g.drawText(titles[std::size_t(index)],19,8,getWidth()-90,22,juce::Justification::centredLeft);
    if(getHeight()>=86){g.setColour(look.dim);g.setFont(juce::FontOptions(10));g.drawText(descriptions[std::size_t(index)],19,34,getWidth()-30,16,juce::Justification::centredLeft);}
}
EgoNerveEditor::EgoNerveEditor(EgoNerveProcessor& p):AudioProcessorEditor(p),processor(p){
    displaySpectrumIn.fill(-96);displaySpectrumOut.fill(-96);spectrumPeak.fill(-96);
    setLookAndFeel(&look);
    const std::array<const char*,15> names{"AMOUNT","CHARACTER","FOCUS","AMOUNT","TUNE","MATERIAL","AMOUNT","GRAIN SIZE","MOTION","AMOUNT","RELEASE","SMEAR","","OUTPUT","KEEP ATTACK"};
    const std::array<const char*,15> tips{
        "Add frequency-dependent roughness.","Blend existing grain with generated beating.","Move the focus from low mids to brighter detail.",
        "Reshape your sound with metallic modulation.","Tune the metallic character.","Blend the metal and glass spectral profiles.",
        "Reshape the input into forward grains; recorded surfaces vary their texture.","Grain duration; Sync uses the project's tempo.","Add forward pitch intervals and time variation.",
        "Hold and smear spectral components without a room model.","Release time of spectral memory.","Spread energy into nearby spectral bins.","","Final output trim.","Reduce texture at the start of notes and hits."};
    for(std::size_t i=0;i<names.size();++i)if(i!=12){knobs[i]=std::make_unique<Knob>(p,EgoNerveProcessor::parameterIds[i],names[i],tips[i]);addAndMakeVisible(*knobs[i]);}
    const std::array<const char*,19> extraNames{"LEVEL","TONE","FOLLOW","AMOUNT","TONE","CHAOS","DRIVE","TONE","BIAS","DEPTH","RATE","WEAR","AMOUNT","EDGE","CHAOS","AMOUNT","VOWEL","SIZE","RESO"};
    const std::array<const char*,19> extraTips{
        "Set how strongly White and Pink reshape the sound.","Move the texture from soft grain to bright roughness.","Make the texture strength follow the loudness and decay of the source.",
        "Turn your input into a harsh metallic rasp.","Move the scraping edge from low growl to sharp highs.","Add irregular movement to the scraping character.",
        "Push the input into saturation. Enable Bass Mode to preserve the fundamental.","Shape the overdrive from dark body to bright bite.","Change the symmetry of the distortion for a different harmonic character.",
        "Set the depth of tape speed instability.","Move from slow wow to fast flutter.","Add uneven motor drift and worn-tape level loss.",
        "Set the depth of input-driven contact interruptions.","Add sharp edge to failing-contact transitions.","Make interruption timing and depth less predictable.",
        "Blend in the input-driven vocal formants.","Morph continuously from AH through EH, EE and OH to OO.","Change the apparent vocal tract size.","Tune the sharpness of all five vocal resonances."};
    for(int layer=4;layer<10;++layer)for(int k=0;k<3;++k){const auto index=std::size_t(layerKnobs[std::size_t(layer)][std::size_t(k)]),name=std::size_t((layer-4)*3+k);knobs[index]=std::make_unique<Knob>(p,EgoNerveProcessor::parameterIds[index],extraNames[name],extraTips[name]);addAndMakeVisible(*knobs[index]);}
    knobs[51]=std::make_unique<Knob>(p,"throatResonance",extraNames[18],extraTips[18]);addAndMakeVisible(*knobs[51]);
    for(int i=0;i<int(layers.size());++i){layers[std::size_t(i)]=std::make_unique<Layer>(p,look,i);layers[std::size_t(i)]->onClick=[this,i]{selectLayer(i);};addAndMakeVisible(*layers[std::size_t(i)]);}
    for(int i=0;i<p.getNumPrograms();++i)presets.addItem(p.getProgramName(i),i+1);
    presets.setTextWhenNothingSelected("Random preset");
    syncPresetSelection();
    presets.onChange=[this]{if(presets.getSelectedId()>0)processor.setCurrentProgram(presets.getSelectedId()-1);};
    previous.onClick=[this]{processor.setCurrentProgram((processor.getCurrentProgram()+processor.getNumPrograms()-1)%processor.getNumPrograms());};
    next.onClick=[this]{processor.setCurrentProgram((processor.getCurrentProgram()+1)%processor.getNumPrograms());};
    random.onClick=[this]{selectLayer(processor.randomizePreset(juce::Random::getSystemRandom()));syncPresetSelection();};
    random.setTooltip("Generate new settings for one or two effects.");
    activation.onClick=[this]{showActivation();};
    activation.setTooltip(processor.license.status());
    for(auto* c:std::array<juce::Component*,15>{&presets,&previous,&next,&random,&activation,&sync,&hold,&bass,&bypass,&whiteNoise,&pinkNoise,&scrapeOn,&driveOn,&driveBass,&noisePitch})addAndMakeVisible(c);
    buttons[0]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"sync",sync);buttons[1]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"freeze",hold);
    buttons[2]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"protect",bass);buttons[3]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"bypass",bypass);
    buttons[4]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"whiteNoise",whiteNoise);buttons[5]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"pinkNoise",pinkNoise);
    buttons[6]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"scrapeOn",scrapeOn);buttons[7]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"driveOn",driveOn);buttons[8]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"driveBass",driveBass);
    buttons[9]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"noisePitch",noisePitch);
    sync.setTooltip("Grain length follows the host tempo.");hold.setTooltip("Hold the current spectrum. Release to let it fade.");bass.setTooltip("Keep added texture out of the sub bass.");bypass.setTooltip("Fade to the original signal.");
    whiteNoise.setTooltip("Use brighter white texture. It can be combined with Pink.");pinkNoise.setTooltip("Use softer pink texture. It can be combined with White.");
    noisePitch.setTooltip("Make the speed of the texture follow the pitch of this mixer input. Works best with one note at a time.");
    noisePitchReadout.setTitle("Detected input pitch");
    noisePitchReadout.setTooltip("Detected note and frequency. Middle C is C5 in the FL Studio octave convention.");
    noisePitchReadout.setJustificationType(juce::Justification::centred);
    noisePitchReadout.setFont(juce::FontOptions("Consolas",12,juce::Font::bold));
    addAndMakeVisible(noisePitchReadout);
    scrapeOn.setTooltip("Enable the metallic rasp. It reshapes the input instead of playing a separate metal hit.");driveOn.setTooltip("Enable this independent overdrive stage.");driveBass.setTooltip("Preserve the low fundamental and distort the upper bass harmonics. Disable for full-range melody processing.");
    life.setSliderStyle(juce::Slider::LinearHorizontal);life.setTextBoxStyle(juce::Slider::NoTextBox,true,0,0);
    life.setTooltip("Slow, attack-reactive changes in metallic character, grain colour and spectral texture.");
    lifeAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state,"life",life);addAndMakeVisible(life);
    selectTheme(nerveui::savedTheme());selectLayer(0);setSize(1040,760);setResizable(true,false);setResizeLimits(960,720,1440,1000);processor.analysisUsers.fetch_add(1);startTimerHz(30);
}
EgoNerveEditor::~EgoNerveEditor(){stopTimer();processor.analysisUsers.fetch_sub(1);activationDialog.reset();setLookAndFeel(nullptr);}
void EgoNerveEditor::selectTheme(int index,bool persist){
    theme=juce::jlimit(0,nerveui::themeCount()-1,index);look.applyTheme(theme);
    for(auto& knob:knobs)if(knob){knob->label.setColour(juce::Label::textColourId,look.dim);knob->slider.setColour(juce::Slider::textBoxTextColourId,look.text);knob->slider.sendLookAndFeelChange();}
    if(selected==noiseLayer)updateNoisePitchReadout();
    if(persist)nerveui::saveTheme(theme);sendLookAndFeelChange();repaint();
}
void EgoNerveEditor::selectLayer(int index){
    selected=juce::jlimit(0,int(layers.size())-1,index);for(int i=0;i<int(layers.size());++i)layers[std::size_t(i)]->setToggleState(i==selected,juce::dontSendNotification);
    for(std::size_t i=0;i<knobs.size();++i)if(knobs[i]&&i!=13&&i!=14)knobs[i]->setVisible(false);
    for(int knob:layerKnobs[std::size_t(selected)])if(knob>=0)knobs[std::size_t(knob)]->setVisible(true);
    const bool showNoise=selected==noiseLayer;
    sync.setVisible(selected==2);hold.setVisible(selected==3);whiteNoise.setVisible(showNoise);pinkNoise.setVisible(showNoise);scrapeOn.setVisible(selected==5);driveOn.setVisible(selected==6);driveBass.setVisible(selected==6);
    noisePitch.setVisible(showNoise);noisePitchReadout.setVisible(showNoise);
    if(showNoise)updateNoisePitchReadout();
    if(getWidth()>0&&getHeight()>0)resized();repaint();
}
void EgoNerveEditor::mouseDown(const juce::MouseEvent& event){if(titleArea.contains(event.getPosition()))selectTheme((theme+1)%nerveui::themeCount(),true);}
void EgoNerveEditor::mouseMove(const juce::MouseEvent& event){setMouseCursor(titleArea.contains(event.getPosition())?juce::MouseCursor::PointingHandCursor:juce::MouseCursor::NormalCursor);}
void EgoNerveEditor::resized(){
    titleArea={18,13,270,66};presets.setBounds(getWidth()-378,27,252,31);previous.setBounds(getWidth()-118,27,32,31);next.setBounds(getWidth()-80,27,32,31);
    random.setBounds(getWidth()-486,27,96,31);
    activation.setBounds(getWidth()-174,getHeight()-27,84,22);
    const int margin=18,left=208,gap=18,x=margin+left+gap,width=getWidth()-x-margin;
    const int tabGap=6,tabHeight=(getHeight()-284-tabGap*9)/10;
    for(int i=0;i<int(layers.size());++i)layers[std::size_t(i)]->setBounds(margin,106+i*(tabHeight+tabGap),left,tabHeight);
    life.setBounds(margin,getHeight()-146,left,20);
    sourceArea={x,106,width,230};controlArea={x,350,width,getHeight()-520};globalArea={x,getHeight()-155,width,124};
    auto controls=controlArea.reduced(20);controls.removeFromTop(35);
    const auto& selectedKnobs=layerKnobs[std::size_t(selected)];
    const int controlCount=int(std::count_if(selectedKnobs.begin(),selectedKnobs.end(),[](int index){return index>=0;}));
    const int knobWidth=controls.getWidth()/controlCount;
    for(int k=0;k<controlCount;++k){
        const int index=selectedKnobs[std::size_t(k)];
        knobs[std::size_t(index)]->setBounds(controls.getX()+k*knobWidth,controls.getY(),knobWidth,controls.getHeight()-12);
    }
    knobs[13]->setBounds(globalArea.getX()+8,globalArea.getY()+4,120,111);knobs[14]->setBounds(globalArea.getX()+140,globalArea.getY()+4,120,111);
    bass.setBounds(globalArea.getX()+286,globalArea.getY()+24,128,25);bypass.setBounds(globalArea.getX()+286,globalArea.getY()+68,128,25);
    sync.setBounds(controlArea.getRight()-100,controlArea.getY()+12,85,24);hold.setBounds(sync.getBounds());
    whiteNoise.setBounds(controlArea.getRight()-382,controlArea.getY()+11,73,28);
    pinkNoise.setBounds(controlArea.getRight()-304,controlArea.getY()+11,67,28);
    noisePitchArea={controlArea.getRight()-226,controlArea.getY()+11,206,28};
    auto pitchControls=noisePitchArea.reduced(7,0);
    noisePitch.setBounds(pitchControls.removeFromLeft(72));
    noisePitchReadout.setBounds(pitchControls);
    scrapeOn.setBounds(controlArea.getRight()-126,controlArea.getY()+11,106,28);
    driveOn.setBounds(controlArea.getRight()-252,controlArea.getY()+11,106,28);driveBass.setBounds(controlArea.getRight()-136,controlArea.getY()+11,116,28);
}
void EgoNerveEditor::drawSource(juce::Graphics& g){
    panel(g,sourceArea,look);
    auto area=sourceArea.reduced(16);
    auto heading=area.removeFromTop(20);
    g.setFont(juce::FontOptions("Consolas",11,juce::Font::bold));g.setColour(look.text);
    g.drawText("LIVE SPECTRUM",heading.removeFromLeft(200),juce::Justification::centredLeft);
    auto legend=heading.removeFromRight(214);
    g.setFont(juce::FontOptions("Consolas",10,juce::Font::plain));
    g.setColour(look.dim);g.fillRect(legend.getX(),legend.getCentreY()-1,16,2);g.drawText("IN",legend.getX()+22,legend.getY(),28,20,juce::Justification::centredLeft);
    g.setColour(look.accent);g.fillRect(legend.getX()+60,legend.getCentreY()-1,16,2);g.drawText("OUT",legend.getX()+82,legend.getY(),32,20,juce::Justification::centredLeft);
    g.setColour(look.dim);g.drawText("L / dBFS",legend.getRight()-82,legend.getY(),82,20,juce::Justification::centredRight);
    g.setFont(juce::FontOptions(11));g.setColour(look.dim);
    g.drawText(descriptions[std::size_t(selected)],area.removeFromTop(18),juce::Justification::centredLeft);
    const auto graph=area.toFloat().withTrimmedLeft(36).withTrimmedRight(12).withTrimmedTop(7).withTrimmedBottom(22);
    const auto xFor=[&](float frequency){return graph.getX()+std::log(frequency/lowestSpectrumHz)/std::log(highestSpectrumHz/lowestSpectrumHz)*graph.getWidth();};
    const auto yFor=[&](float db){return graph.getBottom()-juce::jlimit(0.f,1.f,(db+96.f)/108.f)*graph.getHeight();};
    g.setColour(look.bg.withAlpha(.38f));g.fillRoundedRectangle(graph,4);
    g.setFont(juce::FontOptions("Consolas",9,juce::Font::plain));
    for(int db:{-96,-72,-48,-24,0,12}){
        const float y=yFor(float(db));g.setColour(db==0?look.line.brighter(.2f):look.line.withAlpha(.65f));g.drawHorizontalLine(int(y),graph.getX(),graph.getRight());
        g.setColour(look.dim);g.drawText(juce::String(db),int(graph.getX())-34,int(y)-7,28,14,juce::Justification::centredRight);
    }
    for(int frequency:{20,50,100,200,500,1000,2000,5000,10000,20000}){
        const float x=xFor(float(frequency));g.setColour(look.line.withAlpha(.5f));g.drawVerticalLine(int(x),graph.getY(),graph.getBottom());
        const juce::String label=frequency>=1000?juce::String(frequency/1000)+"k":juce::String(frequency);
        g.setColour(look.dim);g.drawText(label,int(x)-18,int(graph.getBottom())+5,36,14,juce::Justification::centred);
    }
    juce::Path inputCurve,outputCurve,peakCurve;
    for(std::size_t i=0;i<displaySpectrumOut.size();++i){
        const float x=graph.getX()+graph.getWidth()*float(i)/float(displaySpectrumOut.size()-1);
        if(i==0){inputCurve.startNewSubPath(x,yFor(displaySpectrumIn[i]));outputCurve.startNewSubPath(x,yFor(displaySpectrumOut[i]));peakCurve.startNewSubPath(x,yFor(spectrumPeak[i]));}
        else{inputCurve.lineTo(x,yFor(displaySpectrumIn[i]));outputCurve.lineTo(x,yFor(displaySpectrumOut[i]));peakCurve.lineTo(x,yFor(spectrumPeak[i]));}
    }
    auto fill=outputCurve;fill.lineTo(graph.getRight(),graph.getBottom());fill.lineTo(graph.getX(),graph.getBottom());fill.closeSubPath();
    g.saveState();g.reduceClipRegion(graph.toNearestInt().expanded(1));
    g.setGradientFill(juce::ColourGradient(look.accent.withAlpha(.25f),graph.getX(),graph.getY(),look.accent.withAlpha(.015f),graph.getX(),graph.getBottom(),false));g.fillPath(fill);
    if(selected==noiseLayer&&displayedNoisePitch>=lowestSpectrumHz&&displayedNoisePitch<=highestSpectrumHz){
        const float x=xFor(displayedNoisePitch);
        g.setColour(look.accent2.withAlpha(.48f));
        g.drawLine(x,graph.getY(),x,graph.getBottom(),1.f);
        juce::Path marker;
        marker.addTriangle(x-4.f,graph.getY(),x+4.f,graph.getY(),x,graph.getY()+6.f);
        g.setColour(look.accent2);
        g.fillPath(marker);
    }
    g.setColour(look.accent2.withAlpha(.3f));g.strokePath(peakCurve,juce::PathStrokeType(1));
    g.setColour(look.dim.withAlpha(.85f));g.strokePath(inputCurve,juce::PathStrokeType(1.3f));
    g.setColour(look.accent);g.strokePath(outputCurve,juce::PathStrokeType(1.9f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    g.restoreState();
}

void EgoNerveEditor::paint(juce::Graphics& g){
    g.fillAll(look.bg);g.setColour(look.accent);g.fillRect(18,26,8,21);g.setColour(look.text);g.setFont(juce::FontOptions("Segoe UI",25,juce::Font::bold));g.drawText("EGO NERVE",35,18,235,38,juce::Justification::centredLeft);
    g.setColour(look.dim);g.setFont(juce::FontOptions("Consolas",9,juce::Font::plain));g.drawText(juce::String(nerveui::palette(theme).name)+" / click EGO NERVE to change colour",35,62,420,18,juce::Justification::centredLeft);
    drawSource(g);panel(g,controlArea,look);g.setColour(look.accent);g.setFont(juce::FontOptions("Consolas",14,juce::Font::bold));g.drawText(titles[std::size_t(selected)],controlArea.getX()+20,controlArea.getY()+13,230,23,juce::Justification::centredLeft);
    if(selected==noiseLayer){
        const auto pitchBox=noisePitchArea.toFloat().reduced(.5f);
        g.setColour(look.raised);
        g.fillRoundedRectangle(pitchBox,4.f);
        g.setColour(displayedNoisePitch>0.f?look.accent2.withAlpha(.45f):look.line);
        g.drawRoundedRectangle(pitchBox,4.f,1.f);
        g.setColour(look.line);
        g.drawVerticalLine(noisePitchReadout.getX(),pitchBox.getY()+5.f,pitchBox.getBottom()-5.f);
    }
    panel(g,globalArea,look);
    const int meterX=globalArea.getRight()-250,meterY=globalArea.getY()+33;
    for(int i=0;i<2;++i){const float value=i?outMeter:inMeter;const float db=juce::Decibels::gainToDecibels(value,-60.f);g.setFont(juce::FontOptions("Consolas",9,juce::Font::plain));g.setColour(look.dim);g.drawText(i?"OUT":"IN",meterX-28,meterY+i*34-2,28,18,juce::Justification::centredLeft);
        g.setColour(look.line);g.fillRect(meterX,meterY+i*34,145,10);g.setColour(value>1?look.blood:look.accent);g.fillRect(float(meterX),float(meterY+i*34),145*juce::jlimit(0.f,1.f,(db+60)/60),10.f);
        g.setColour(look.dim);g.drawText(juce::String(db,1)+" dB",meterX+154,meterY+i*34-3,75,18,juce::Justification::centredLeft);
    }
    g.setColour(look.dim);g.setFont(juce::FontOptions("Consolas",11,juce::Font::bold));g.drawText("LIFE",18,getHeight()-166,140,18,juce::Justification::centredLeft);
    g.setColour(look.accent);g.drawText(juce::String(juce::roundToInt(life.getValue()*100))+"%",158,getHeight()-166,68,18,juce::Justification::centredRight);
    g.setFont(juce::FontOptions("Consolas",12,juce::Font::bold));g.drawText("MIX 100%",18,getHeight()-119,208,25,juce::Justification::centredLeft);
    g.setColour(look.dim);g.setFont(juce::FontOptions(10));g.drawText("Control each layer with Amount",18,getHeight()-90,208,22,juce::Justification::centredLeft);
    if(!processor.license.allowed())
        g.drawText(EGO_OBF("Open LICENSE to activate EgoNerve"),18,getHeight()-24,480,16,juce::Justification::centredLeft);
    g.setFont(juce::FontOptions("Consolas",12,juce::Font::plain));
    g.drawText("v" JucePlugin_VersionString,getWidth()-84,getHeight()-27,66,22,juce::Justification::centredRight);
}
void EgoNerveEditor::showActivation(){
    if(activationDialog){activationDialog->toFront(true);return;}
    activationDialog=std::make_unique<juce::AlertWindow>(EGO_OBF("EgoNerve activation"),processor.license.status()+EGO_OBF("\nGet your EgoNerve key in your account at ego-one.ru."),juce::MessageBoxIconType::InfoIcon);
    auto* dialog=activationDialog.get();
    dialog->addTextEditor(EGO_OBF("key"),{},EGO_OBF("Licence key"),true);dialog->addButton(EGO_OBF("Activate"),1);dialog->addButton("Website",2);dialog->addButton("Close",0);
    auto safe=juce::Component::SafePointer<EgoNerveEditor>(this);
    dialog->enterModalState(true,juce::ModalCallbackFunction::create([safe,dialog](int result){
        if(!safe||safe->activationDialog.get()!=dialog)return;
        if(result==1)safe->processor.license.activate(dialog->getTextEditorContents(EGO_OBF("key")));
        if(result==2)juce::URL(EGO_OBF("https://ego-one.ru/account")).launchInDefaultBrowser();
        safe->activationDialog.reset();
    }),false);
}
void EgoNerveEditor::updateNoisePitchReadout(){
    const bool listening = noisePitch.getToggleState() && layers[noiseLayer]->power.getToggleState()
        && (whiteNoise.getToggleState() || pinkNoise.getToggleState()) && !bypass.getToggleState();
    const float pitch = listening ? processor.detectedNoisePitch.load(std::memory_order_relaxed) : 0.f;
    displayedNoisePitch = std::isfinite(pitch) && pitch > 0.f ? pitch : 0.f;
    juce::String value = juce::String::charToString(0x2014);
    if (displayedNoisePitch > 0.f) {
        const int midiNote = juce::jlimit(0, 127, juce::roundToInt(69.0 + 12.0 * std::log2(pitch / 440.0)));
        value = juce::MidiMessage::getMidiNoteName(midiNote, true, true, 5)
            + " / " + juce::String(juce::roundToInt(pitch)) + " Hz";
    } else if (listening) {
        value = "LISTENING";
    }
    noisePitchReadout.setColour(juce::Label::textColourId, displayedNoisePitch > 0.f ? look.accent2 : look.dim);
    noisePitchReadout.setText(value, juce::dontSendNotification);
}
void EgoNerveEditor::syncPresetSelection(){
    const int selectedId=processor.isRandomPreset()?0:processor.getCurrentProgram()+1;
    if(selectedId==lastPreset)return;
    lastPreset=selectedId;
    presets.setSelectedId(selectedId,juce::dontSendNotification);
}
void EgoNerveEditor::timerCallback(){
    activation.setTooltip(processor.license.status());
    syncPresetSelection();
    inMeter=std::max(processor.inputPeak.load(),inMeter*.87f);outMeter=std::max(processor.outputPeak.load(),outMeter*.87f);
    if(inMeter>.001f)pulse=std::fmod(pulse+.025f,1.f);else pulse*=.92f;
    for(std::size_t i=0;i<layers.size();++i){
        layers[i]->activity=std::max(processor.activity[i].load(),layers[i]->activity*.87f);layers[i]->repaint();
    }
    for(std::size_t i=0;i<displaySpectrumOut.size();++i){
        const float rawIn=processor.spectrumIn[i].load(),rawOut=processor.spectrumOut[i].load();
        const float input=std::isfinite(rawIn)?juce::jlimit(-96.f,12.f,rawIn):-96.f,output=std::isfinite(rawOut)?juce::jlimit(-96.f,12.f,rawOut):-96.f;
        displaySpectrumIn[i]+=float(input>displaySpectrumIn[i]?.7:.22)*(input-displaySpectrumIn[i]);
        displaySpectrumOut[i]+=float(output>displaySpectrumOut[i]?.7:.22)*(output-displaySpectrumOut[i]);
        spectrumPeak[i]=std::max(displaySpectrumOut[i],spectrumPeak[i]-.65f);
    }
    if(selected==noiseLayer)updateNoisePitchReadout();
    knobs[7]->slider.updateText();repaint();
}
