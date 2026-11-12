#include "PluginEditor.h"

namespace {
const juce::Colour background{0xff0c1017},panel{0xff141b25},muted{0xff8793a5},white{0xffe7edf5};
const std::array<juce::Colour,4> colors{juce::Colour(0xffc9f36d),juce::Colour(0xffffb36b),juce::Colour(0xff7cbdff),juce::Colour(0xffc699ff)};
}
NerveLook::NerveLook(){
    setColour(juce::Slider::textBoxTextColourId,white);setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId,background.brighter(.04f));
    setColour(juce::ComboBox::backgroundColourId,panel);setColour(juce::ComboBox::textColourId,white);setColour(juce::ComboBox::outlineColourId,juce::Colour(0xff2b3543));
    setColour(juce::PopupMenu::backgroundColourId,panel);setColour(juce::PopupMenu::textColourId,white);
    setColour(juce::TextButton::buttonColourId,panel);setColour(juce::TextButton::textColourOffId,white);
    setColour(juce::ToggleButton::textColourId,muted);setColour(juce::ToggleButton::tickColourId,colors[0]);
}
void NerveLook::drawRotarySlider(juce::Graphics& g,int x,int y,int width,int height,float position,float start,float end,juce::Slider& slider){
    auto area=juce::Rectangle<float>(float(x),float(y),float(width),float(height)).reduced(12);
    const float radius=std::min(area.getWidth(),area.getHeight())*.5f,cx=area.getCentreX(),cy=area.getCentreY(),angle=start+position*(end-start);
    g.setColour(juce::Colour(0xff25303e));g.fillEllipse(cx-radius,cy-radius,radius*2,radius*2);
    g.setColour(background.brighter(.03f));g.fillEllipse(cx-radius+5,cy-radius+5,(radius-5)*2,(radius-5)*2);
    juce::Path track;track.addCentredArc(cx,cy,radius-2,radius-2,0,start,end,true);
    g.setColour(juce::Colour(0xff344153));g.strokePath(track,juce::PathStrokeType(3));
    juce::Path active;active.addCentredArc(cx,cy,radius-2,radius-2,0,start,angle,true);
    g.setColour(slider.findColour(juce::Slider::rotarySliderFillColourId));g.strokePath(active,juce::PathStrokeType(3.3f));
    juce::Path pointer;pointer.addRoundedRectangle(-1.5f,-radius+10,3,11,1.5f);g.fillPath(pointer,juce::AffineTransform::rotation(angle).translated(cx,cy));
}
EgoNerveEditor::Knob::Knob(EgoNerveProcessor& p,const char* id,const char* name,const char* help,juce::Colour color){
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);slider.setTextBoxStyle(juce::Slider::TextBoxBelow,false,94,22);
    slider.setColour(juce::Slider::rotarySliderFillColourId,color);slider.setTooltip(help);
    attachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state,id,slider);
    const juce::String key(id);
    slider.textFromValueFunction=[key,&p](double value){
        if(key=="tune")return juce::String(value,0)+" Hz";
        if(key=="grain"){
            if(p.state.getRawParameterValue("sync")->load()>=.5f){const std::array<const char*,5> divisions{"1/32","1/16","1/8","1/8 D","1/4"};return juce::String(divisions[std::size_t(juce::jlimit(0,4,int(std::round((value-25)/215*4))))]);}
            return juce::String(value,0)+" ms";
        }
        if(key=="decay")return juce::String(value,2)+" s";
        if(key=="output")return juce::String(value,1)+" dB";
        if(key=="material")return juce::String(value*100,0)+"% glass";
        return juce::String(value*100,0)+"%";
    };
    slider.valueFromTextFunction=[key](juce::String text){
        if(key=="grain"&&text.contains("/")){const std::array<juce::String,5> divisions{"1/32","1/16","1/8","1/8 D","1/4"};for(std::size_t i=0;i<divisions.size();++i)if(text.trim()==divisions[i])return 25+215.0*i/4;}
        const double value=text.retainCharacters("0123456789.-").getDoubleValue();return (key=="tune"||key=="grain"||key=="decay"||key=="output")?value:value*.01;
    };
    label.setText(name,juce::dontSendNotification);label.setJustificationType(juce::Justification::centred);label.setColour(juce::Label::textColourId,muted);
    label.setFont(juce::FontOptions(11.5f));addAndMakeVisible(slider);addAndMakeVisible(label);
    slider.updateText();
}
void EgoNerveEditor::Knob::resized(){auto area=getLocalBounds();label.setBounds(area.removeFromBottom(19));slider.setBounds(area);}
EgoNerveEditor::EgoNerveEditor(EgoNerveProcessor& p):AudioProcessorEditor(p),processor(p){
    setLookAndFeel(&look);
    const std::array<const char*,15> names{"AMOUNT","CHARACTER","FOCUS","AMOUNT","TUNE","MATERIAL","AMOUNT","GRAIN SIZE","MOTION","AMOUNT","DECAY","SMEAR","EFFECT","OUTPUT","KEEP ATTACK"};
    const std::array<const char*,15> help{
        "Add frequency-dependent roughness.","Blend existing grain with generated sidebands.","Move the roughness focus from low mids to brighter detail.",
        "Excite a bank of ringing metal resonances.","Set the base resonance frequency.","Morph resonances from iron-like to glass-like ratios.",
        "Scatter small pieces of the incoming sound into its tail.","Grain duration. With Sync on: 1/32, 1/16, 1/8, dotted 1/8, or 1/4.","Add reversed grains, pitch intervals and time variation.",
        "Add a sustained spectral shadow.","Time for the shadow to fade by 60 dB after input stops.","Spread energy around nearby spectral bins.",
        "Blend the added texture over your original signal.","Final output trim.","Reduce added texture during new attacks."};
    for(std::size_t i=0;i<knobs.size();++i){
        knobs[i]=std::make_unique<Knob>(p,EgoNerveProcessor::parameterIds[i],names[i],help[i],i<12?colors[i/3]:white);
        addAndMakeVisible(*knobs[i]);
    }
    for(int i=0;i<p.getNumPrograms();++i)presets.addItem(p.getProgramName(i),i+1);
    presets.setSelectedId(p.getCurrentProgram()+1,juce::dontSendNotification);
    presets.onChange=[this]{if(presets.getSelectedId()>0)processor.setCurrentProgram(presets.getSelectedId()-1);};
    previous.onClick=[this]{processor.setCurrentProgram((processor.getCurrentProgram()+processor.getNumPrograms()-1)%processor.getNumPrograms());};
    next.onClick=[this]{processor.setCurrentProgram((processor.getCurrentProgram()+1)%processor.getNumPrograms());};
    for(auto* component:std::array<juce::Component*,7>{&presets,&previous,&next,&sync,&hold,&bass,&bypass})addAndMakeVisible(component);
    buttons[0]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"sync",sync);
    buttons[1]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"freeze",hold);
    buttons[2]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"protect",bass);
    buttons[3]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"bypass",bypass);
    sync.setTooltip("Lock Scatter grain length to the host tempo.");hold.setTooltip("Hold the live spectrum. Release to let it fade.");
    bass.setTooltip("Keep the added texture out of the sub bass.");bypass.setTooltip("Fade to the original signal.");
    setSize(1040,690);setResizable(true,false);setResizeLimits(960,680,1400,930);
    startTimerHz(24);
}
EgoNerveEditor::~EgoNerveEditor(){stopTimer();setLookAndFeel(nullptr);}
void EgoNerveEditor::resized(){
    const int margin=26,gap=16,cardWidth=(getWidth()-margin*2-gap)/2,cardHeight=(getHeight()-260-gap)/2;
    for(int i=0;i<4;++i){cards[std::size_t(i)]={margin+(i%2)*(cardWidth+gap),102+(i/2)*(cardHeight+gap),cardWidth,cardHeight};
        auto inner=cards[std::size_t(i)].reduced(14);inner.removeFromTop(43);inner.removeFromBottom(10);
        const int knobWidth=inner.getWidth()/3;for(int k=0;k<3;++k)knobs[std::size_t(i*3+k)]->setBounds(inner.getX()+k*knobWidth,inner.getY(),knobWidth,inner.getHeight());
    }
    presets.setBounds(getWidth()-380,30,260,32);previous.setBounds(getWidth()-112,30,31,32);next.setBounds(getWidth()-76,30,31,32);
    auto bottom=juce::Rectangle<int>(margin,getHeight()-137,getWidth()-margin*2,105);
    for(int i=0;i<3;++i)knobs[std::size_t(i+12)]->setBounds(bottom.getX()+i*130,bottom.getY(),124,105);
    bass.setBounds(bottom.getX()+425,bottom.getY()+14,145,25);bypass.setBounds(bottom.getX()+425,bottom.getY()+51,145,25);
    sync.setBounds(cards[2].getRight()-91,cards[2].getY()+11,78,25);hold.setBounds(cards[3].getRight()-91,cards[3].getY()+11,78,25);
}
void EgoNerveEditor::paint(juce::Graphics& g){
    g.fillAll(background);g.setColour(white);g.setFont(juce::FontOptions(29,juce::Font::bold));g.drawText("EGO NERVE",26,24,285,38,juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(11));g.setColour(muted);g.drawText("TEXTURE / RESONANCE / SPECTRAL MEMORY",28,65,430,18,juce::Justification::centredLeft);
    const std::array<const char*,4> titles{"01  NERVE","02  METAL","03  SCATTER","04  SHADOW"};
    const std::array<const char*,4> subtitles{"Roughness and beating","Tuned ringing body","Broken moving fragments","A shadow that outlives the note"};
    for(int i=0;i<4;++i){const auto card=cards[std::size_t(i)].toFloat();g.setColour(panel);g.fillRoundedRectangle(card,12);
        g.setColour(colors[std::size_t(i)].withAlpha(.2f+std::min(.7f,lights[std::size_t(i)]*5)));g.fillRoundedRectangle(card.getX()+15,card.getY()+16,4,22,2);
        g.setColour(colors[std::size_t(i)]);g.setFont(juce::FontOptions(14,juce::Font::bold));g.drawText(titles[std::size_t(i)],int(card.getX())+28,int(card.getY())+12,190,20,juce::Justification::centredLeft);
        g.setColour(muted);g.setFont(juce::FontOptions(11));g.drawText(subtitles[std::size_t(i)],int(card.getX())+28,int(card.getY())+34,int(card.getWidth())-45,18,juce::Justification::centredLeft);
    }
    const int meterX=getWidth()-325,meterY=getHeight()-116;
    for(int i=0;i<2;++i){const float value=i?outMeter:inMeter;g.setColour(muted);g.setFont(juce::FontOptions(10));g.drawText(i?"OUT":"IN",meterX,meterY+i*35,32,16,juce::Justification::centredLeft);
        g.setColour(panel);g.fillRoundedRectangle(float(meterX+38),float(meterY+i*35),195,13,3);
        const float db=juce::Decibels::gainToDecibels(value,-60.f),width=juce::jlimit(0.f,1.f,(db+60)/60)*195;
        g.setColour(value>1?juce::Colour(0xffff6d75):colors[0]);g.fillRoundedRectangle(float(meterX+38),float(meterY+i*35),width,13,3);
        g.setColour(muted);g.drawText(juce::String(db,1)+" dB",meterX+240,meterY+i*35-2,64,20,juce::Justification::centredLeft);
    }
    g.setColour(muted.withAlpha(.7f));g.setFont(juce::FontOptions(10));g.drawText("EgoNerve " JucePlugin_VersionString "  /  TEST BUILD",26,getHeight()-24,500,15,juce::Justification::centredLeft);
}
void EgoNerveEditor::timerCallback(){
    const int program=processor.getCurrentProgram();if(program!=lastPreset){lastPreset=program;presets.setSelectedId(program+1,juce::dontSendNotification);}
    inMeter=std::max(processor.inputPeak.load(),inMeter*.86f);outMeter=std::max(processor.outputPeak.load(),outMeter*.86f);
    knobs[7]->slider.updateText();
    for(std::size_t i=0;i<lights.size();++i)lights[i]=std::max(processor.activity[i].load(),lights[i]*.85f);
    repaint();
}
