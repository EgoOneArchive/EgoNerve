#include "PluginEditor.h"
#include "NaturalRecordings.h"
#include "RecordedModels.h"

namespace {
const std::array<const char*,4> titles{"NERVE","METAL","SCATTER","MEMORY"};
const std::array<const char*,4> descriptions{"Roughness and beating","Metallic input texture","Forward grains / live surface","Spectral hold / timbre smear"};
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
    attachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state,EgoNerveProcessor::parameterIds[std::size_t(index*3)],amount);
    addAndMakeVisible(amount);
}
void EgoNerveEditor::Layer::resized(){amount.setBounds(12,getHeight()-30,getWidth()-24,20);}
void EgoNerveEditor::Layer::paintButton(juce::Graphics& g,bool hot,bool){
    g.setColour(getToggleState()?look.raised:look.panel);g.fillRect(getLocalBounds());g.setColour(getToggleState()?look.accent:(hot?look.accent.withAlpha(.4f):look.line));g.drawRect(getLocalBounds(),1);
    g.setColour(look.accent.withAlpha(.25f+juce::jlimit(0.f,.75f,activity*8)));g.fillRect(8,13,3,20);
    g.setColour(getToggleState()?look.text:look.dim);g.setFont(juce::FontOptions("Consolas",13,juce::Font::bold));g.drawText(titles[std::size_t(index)],19,10,getWidth()-74,22,juce::Justification::centredLeft);
    g.setColour(look.accent);g.setFont(juce::FontOptions("Consolas",11,juce::Font::plain));g.drawText(juce::String(juce::roundToInt(amount.getValue()*100))+"%",getWidth()-56,10,44,22,juce::Justification::centredRight);
    g.setColour(look.dim);g.setFont(juce::FontOptions(10));g.drawText(descriptions[std::size_t(index)],19,34,getWidth()-30,16,juce::Justification::centredLeft);
}
EgoNerveEditor::EgoNerveEditor(EgoNerveProcessor& p):AudioProcessorEditor(p),processor(p){
    setLookAndFeel(&look);
    const std::array<const char*,15> names{"AMOUNT","CHARACTER","FOCUS","AMOUNT","TUNE","MATERIAL","AMOUNT","GRAIN SIZE","MOTION","AMOUNT","RELEASE","SMEAR","","OUTPUT","KEEP ATTACK"};
    const std::array<const char*,15> tips{
        "Add frequency-dependent roughness.","Blend existing grain with generated beating.","Move the focus from low mids to brighter detail.",
        "Reshape your sound with metallic modulation.","Tune the metallic character.","Blend the metal and glass spectral profiles.",
        "Forward grains with a quiet layer of recorded surface texture.","Grain duration; Sync uses the project's tempo.","Add forward pitch intervals and time variation.",
        "Hold and smear spectral components without a room model.","Release time of spectral memory.","Spread energy into nearby spectral bins.","","Final output trim.","Reduce texture at the start of notes and hits."};
    for(std::size_t i=0;i<knobs.size();++i)if(i!=12){knobs[i]=std::make_unique<Knob>(p,EgoNerveProcessor::parameterIds[i],names[i],tips[i]);addAndMakeVisible(*knobs[i]);}
    for(int i=0;i<4;++i){layers[std::size_t(i)]=std::make_unique<Layer>(p,look,i);layers[std::size_t(i)]->onClick=[this,i]{selectLayer(i);};addAndMakeVisible(*layers[std::size_t(i)]);}
    for(int i=0;i<p.getNumPrograms();++i)presets.addItem(p.getProgramName(i),i+1);
    presets.setSelectedId(p.getCurrentProgram()+1,juce::dontSendNotification);presets.onChange=[this]{if(presets.getSelectedId()>0)processor.setCurrentProgram(presets.getSelectedId()-1);};
    previous.onClick=[this]{processor.setCurrentProgram((processor.getCurrentProgram()+processor.getNumPrograms()-1)%processor.getNumPrograms());};
    next.onClick=[this]{processor.setCurrentProgram((processor.getCurrentProgram()+1)%processor.getNumPrograms());};
    activation.onClick=[this]{showActivation();};activation.setButtonText(processor.license.allowed()?"LICENSED":"ACTIVATE");addAndMakeVisible(activation);
    for(auto* c:std::array<juce::Component*,7>{&presets,&previous,&next,&sync,&hold,&bass,&bypass})addAndMakeVisible(c);
    buttons[0]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"sync",sync);buttons[1]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"freeze",hold);
    buttons[2]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"protect",bass);buttons[3]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(p.state,"bypass",bypass);
    sync.setTooltip("Grain length follows the host tempo.");hold.setTooltip("Hold the current spectrum. Release to let it fade.");bass.setTooltip("Keep added texture out of the sub bass.");bypass.setTooltip("Fade to the original signal.");
    life.setSliderStyle(juce::Slider::LinearHorizontal);life.setTextBoxStyle(juce::Slider::NoTextBox,true,0,0);
    life.setTooltip("Slow, attack-reactive changes in metallic character, grain colour and spectral texture.");
    lifeAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state,"life",life);addAndMakeVisible(life);
    selectTheme(nerveui::savedTheme());selectLayer(0);setSize(1040,760);setResizable(true,false);setResizeLimits(960,720,1440,1000);startTimerHz(30);
}
EgoNerveEditor::~EgoNerveEditor(){stopTimer();activationDialog.reset();setLookAndFeel(nullptr);}
void EgoNerveEditor::selectTheme(int index,bool persist){
    theme=juce::jlimit(0,nerveui::themeCount()-1,index);look.applyTheme(theme);
    for(auto& knob:knobs)if(knob){knob->label.setColour(juce::Label::textColourId,look.dim);knob->slider.setColour(juce::Slider::textBoxTextColourId,look.text);knob->slider.sendLookAndFeelChange();}
    if(persist)nerveui::saveTheme(theme);sendLookAndFeelChange();repaint();
}
void EgoNerveEditor::selectLayer(int index){
    selected=juce::jlimit(0,3,index);for(int i=0;i<4;++i)layers[std::size_t(i)]->setToggleState(i==selected,juce::dontSendNotification);
    for(int i=0;i<12;++i)knobs[std::size_t(i)]->setVisible(i/3==selected);
    sync.setVisible(selected==2);hold.setVisible(selected==3);if(getWidth()>0&&getHeight()>0)resized();repaint();
}
void EgoNerveEditor::mouseDown(const juce::MouseEvent& event){if(titleArea.contains(event.getPosition()))selectTheme((theme+1)%nerveui::themeCount(),true);}
void EgoNerveEditor::mouseMove(const juce::MouseEvent& event){setMouseCursor(titleArea.contains(event.getPosition())?juce::MouseCursor::PointingHandCursor:juce::MouseCursor::NormalCursor);}
void EgoNerveEditor::resized(){
    titleArea={18,13,270,66};presets.setBounds(getWidth()-378,27,252,31);previous.setBounds(getWidth()-118,27,32,31);next.setBounds(getWidth()-80,27,32,31);
    activation.setBounds(getWidth()-512,27,120,31);
    const int margin=18,left=208,gap=18,x=margin+left+gap,width=getWidth()-x-margin;
    const int tabHeight=(getHeight()-300)/4;
    for(int i=0;i<4;++i)layers[std::size_t(i)]->setBounds(margin,106+i*(tabHeight+8),left,tabHeight);
    life.setBounds(margin,getHeight()-146,left,20);
    sourceArea={x,106,width,230};controlArea={x,350,width,getHeight()-520};globalArea={x,getHeight()-155,width,124};
    auto controls=controlArea.reduced(20);controls.removeFromTop(35);const int knobWidth=controls.getWidth()/3;
    for(int k=0;k<3;++k)knobs[std::size_t(selected*3+k)]->setBounds(controls.getX()+k*knobWidth,controls.getY(),knobWidth,controls.getHeight()-12);
    knobs[13]->setBounds(globalArea.getX()+8,globalArea.getY()+4,120,111);knobs[14]->setBounds(globalArea.getX()+140,globalArea.getY()+4,120,111);
    bass.setBounds(globalArea.getX()+286,globalArea.getY()+24,128,25);bypass.setBounds(globalArea.getX()+286,globalArea.getY()+68,128,25);
    sync.setBounds(controlArea.getRight()-100,controlArea.getY()+12,85,24);hold.setBounds(sync.getBounds());
}
void EgoNerveEditor::drawSource(juce::Graphics& g){
    panel(g,sourceArea,look);auto area=sourceArea.reduced(18);
    if(selected==1){
        g.setColour(look.dim);g.setFont(juce::FontOptions("Consolas",10,juce::Font::plain));g.drawText("METAL / INPUT SHAPING",area.removeFromTop(20),juce::Justification::centredLeft);
        g.setColour(look.text);g.setFont(juce::FontOptions(12));g.drawText("Metal  /  Glass character",area.removeFromTop(22),juce::Justification::centredLeft);
        const double tune=juce::jlimit(110.f,1800.f,processor.state.getRawParameterValue("tune")->load());
        const double material=juce::jlimit(0.f,1.f,processor.state.getRawParameterValue("material")->load());
        auto graph=area.toFloat().reduced(0,12);graph.removeFromBottom(14);
        auto xFor=[&](double frequency){return graph.getX()+float(std::log(frequency/100)/std::log(160.0))*graph.getWidth();};
        g.setColour(look.line);g.drawHorizontalLine(int(graph.getBottom()),graph.getX(),graph.getRight());
        g.setFont(juce::FontOptions("Consolas",9,juce::Font::plain));
        for(int frequency:{110,440,1800,8000}){const float x=xFor(frequency);g.setColour(look.line);g.drawVerticalLine(int(x),graph.getY(),graph.getBottom());g.setColour(look.dim);g.drawText(juce::String(frequency)+" Hz",int(x)-28,int(graph.getBottom())+6,60,14,juce::Justification::centred);}
        const auto& metal=nerve::recorded::models[0];const auto& glass=nerve::recorded::models[1];
        for(std::size_t i=0;i<metal.ratio.size();++i){
            const double ratio=metal.ratio[i]+material*(glass.ratio[i]-metal.ratio[i]);
            const double weight=metal.weight[i]+material*(glass.weight[i]-metal.weight[i]);
            const float x=xFor(tune*ratio),y=graph.getBottom()-float(weight/2)*graph.getHeight()*.90f;
            g.setColour(look.accent.withAlpha(.85f));g.drawLine(x,graph.getBottom(),x,y,2);g.fillEllipse(x-3,y-3,6,6);
        }
        return;
    }
    g.setColour(look.dim);g.setFont(juce::FontOptions("Consolas",10,juce::Font::plain));g.drawText("RECORDED BODY / LIVE TEXTURE",area.removeFromTop(20),juce::Justification::centredLeft);
    const float material=processor.state.getRawParameterValue("material")->load();
    g.setColour(look.text);g.setFont(juce::FontOptions(12));g.drawText("Metal bowl  /  Glass jar",area.removeFromTop(22),juce::Justification::centredLeft);
    auto graph=area.toFloat().reduced(0,12);graph.removeFromBottom(14);g.setColour(look.line.withAlpha(.7f));
    for(int i=0;i<5;++i){const float x=graph.getX()+graph.getWidth()*i/4;g.drawVerticalLine(int(x),graph.getY(),graph.getBottom());}
    g.drawHorizontalLine(int(graph.getCentreY()),graph.getX(),graph.getRight());
    const auto& envelope=nerve::natural::library().envelope;juce::Path shape;
    for(std::size_t i=0;i<envelope[0].size();++i){const float value=envelope[0][i]+material*(envelope[1][i]-envelope[0][i]);const float x=graph.getX()+graph.getWidth()*float(i)/127,y=graph.getCentreY()-value*graph.getHeight()*.48f;if(i==0)shape.startNewSubPath(x,y);else shape.lineTo(x,y);}
    g.setColour(look.accent.withAlpha(.85f));g.strokePath(shape,juce::PathStrokeType(1.5f));
    juce::Path reflected;for(std::size_t i=0;i<envelope[0].size();++i){const float value=envelope[0][i]+material*(envelope[1][i]-envelope[0][i]);const float x=graph.getX()+graph.getWidth()*float(i)/127,y=graph.getCentreY()+value*graph.getHeight()*.48f;if(i==0)reflected.startNewSubPath(x,y);else reflected.lineTo(x,y);}
    g.setColour(look.accent2.withAlpha(.55f));g.strokePath(reflected,juce::PathStrokeType(1));
    if(pulse>.001f){const float x=graph.getX()+graph.getWidth()*pulse;g.setColour(look.blood.withAlpha(std::min(.8f,inMeter*3)));g.drawVerticalLine(int(x),graph.getY(),graph.getBottom());}
    g.setColour(look.dim);g.setFont(juce::FontOptions("Consolas",9,juce::Font::plain));for(int i=0;i<5;++i)g.drawText(juce::String(i*225)+" ms",int(graph.getX()+graph.getWidth()*i/4)-20,int(graph.getBottom())+6,48,14,juce::Justification::centred);
}
void EgoNerveEditor::paint(juce::Graphics& g){
    g.fillAll(look.bg);g.setColour(look.accent);g.fillRect(18,26,8,21);g.setColour(look.text);g.setFont(juce::FontOptions("Segoe UI",25,juce::Font::bold));g.drawText("EGO NERVE",35,18,235,38,juce::Justification::centredLeft);
    g.setColour(look.dim);g.setFont(juce::FontOptions("Consolas",9,juce::Font::plain));g.drawText(juce::String(nerveui::palette(theme).name)+" / click EGO NERVE to change colour",35,62,420,18,juce::Justification::centredLeft);
    g.drawText("V" JucePlugin_VersionString,getWidth()-180,68,145,18,juce::Justification::centredRight);
    drawSource(g);panel(g,controlArea,look);g.setColour(look.accent);g.setFont(juce::FontOptions("Consolas",14,juce::Font::bold));g.drawText(titles[std::size_t(selected)],controlArea.getX()+20,controlArea.getY()+13,230,23,juce::Justification::centredLeft);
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
    g.drawText(processor.license.allowed()?"EgoNerve / recorded materials / spectral memory":"ACTIVATE TO ENABLE EFFECT / original audio passes through",18,getHeight()-22,700,15,juce::Justification::centredLeft);
}
void EgoNerveEditor::showActivation(){
    if(activationDialog){activationDialog->toFront(true);return;}
    activationDialog=std::make_unique<juce::AlertWindow>("EgoNerve activation",processor.license.status()+"\nGet your EgoNerve key in your account at ego-one.ru.",juce::MessageBoxIconType::InfoIcon);
    auto* dialog=activationDialog.get();
    dialog->addTextEditor("key",{},"Licence key",true);dialog->addButton("Activate",1);dialog->addButton("Website",2);dialog->addButton("Close",0);
    auto safe=juce::Component::SafePointer<EgoNerveEditor>(this);
    dialog->enterModalState(true,juce::ModalCallbackFunction::create([safe,dialog](int result){
        if(!safe||safe->activationDialog.get()!=dialog)return;
        if(result==1)safe->processor.license.activate(dialog->getTextEditorContents("key"));
        if(result==2)juce::URL("https://ego-one.ru/account").launchInDefaultBrowser();
        safe->activationDialog.reset();
    }),false);
}
void EgoNerveEditor::timerCallback(){
    activation.setButtonText(processor.license.allowed()?"LICENSED":"ACTIVATE");activation.setTooltip(processor.license.status());
    const int program=processor.getCurrentProgram();if(program!=lastPreset){lastPreset=program;presets.setSelectedId(program+1,juce::dontSendNotification);}
    inMeter=std::max(processor.inputPeak.load(),inMeter*.87f);outMeter=std::max(processor.outputPeak.load(),outMeter*.87f);
    if(inMeter>.001f)pulse=std::fmod(pulse+.025f,1.f);else pulse*=.92f;
    for(std::size_t i=0;i<layers.size();++i){layers[i]->activity=std::max(processor.activity[i].load(),layers[i]->activity*.87f);layers[i]->repaint();}
    knobs[7]->slider.updateText();repaint();
}
