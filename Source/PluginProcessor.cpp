#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace {
// Keep the old ID for project compatibility, but the live mix is always 100%.
class FixedMixParameter final:public juce::RangedAudioParameter {
public:
    FixedMixParameter():RangedAudioParameter(juce::ParameterID{"mix",1},"Mix 100%",juce::AudioProcessorParameterWithIDAttributes().withAutomatable(false)){}
    const juce::NormalisableRange<float>& getNormalisableRange() const override{return range;}
    float getValue() const override{return 1;}
    void setValue(float) override{}
    float getDefaultValue() const override{return 1;}
    juce::String getText(float,int) const override{return "100%";}
    float getValueForText(const juce::String&) const override{return 1;}
private:
    const juce::NormalisableRange<float> range{0,1};
};
void fixedMixState(juce::ValueTree& state){
    for(auto child:state)if(child.getProperty("id").toString()=="mix")child.setProperty("value",1.0f,nullptr);
}
}

const std::array<const char*,EgoNerveProcessor::parameterCount> EgoNerveProcessor::parameterIds{
    "nerve","character","focus","metal","tune","material","scatter","grain","motion",
    "shadow","decay","smear","mix","output","attack","protect","sync","freeze","bypass","life"};
const std::array<EgoNerveProcessor::Preset,12> EgoNerveProcessor::presets{{
    {"Rust Bell",      {0.42f,.82f,.55f,.55f,440,.22f,.08f,65,.25f,.08f,1.2f,.15f,1,-4,1,1,0,0,0}},
    {"Broken Glass",   {.28f,.75f,.68f,.65f,680,.88f,.48f,47,.65f,.22f,1.7f,.4f,1,-5,1,1,0,0,0}},
    {"Haunted Lead",   {.2f,.55f,.5f,.15f,330,.55f,.32f,135,.5f,.58f,4.8f,.66f,1,-4,1,1,0,0,0}},
    {"Hollow 808",     {.55f,.7f,.24f,.22f,180,.3f,.14f,105,.28f,.08f,.8f,.2f,1,-2,1,1,0,0,0}},
    {"Dream Dust",     {.1f,.24f,.6f,.08f,520,.65f,.6f,195,.72f,.42f,3.8f,.82f,1,-4,.85f,1,0,0,0}},
    {"Spectral Veil",  {.08f,.3f,.5f,.08f,390,.5f,.14f,160,.25f,.85f,6,.65f,1,-4,.8f,1,0,0,0}},
    {"Fracture Stabs", {.5f,.94f,.6f,.48f,610,.72f,.7f,74,.85f,.2f,1.4f,.3f,1,-6,1,1,1,0,0}},
    {"Init / dry",     {0,.5f,.5f,0,440,.4f,0,85,.35f,0,2,.35f,1,0,1,1,0,0,0}},
    {"Living Metal",   {0,.72f,.5f,.9f,440,.25f,0,90,.35f,0,1.7f,.3f,1,-3,.85f,1,0,0,0,.65f}},
    {"Glass Thread",   {.14f,.62f,.66f,.38f,870,.92f,.62f,155,.45f,.25f,2.7f,.4f,1,-6,.9f,1,0,0,0,.7f}},
    {"Nervous Pulse",  {.58f,.94f,.58f,.32f,550,.55f,.58f,74,.78f,.08f,.9f,.25f,1,-6,1,1,1,0,0,.95f}},
    {"Worn Signal",    {.28f,.28f,.36f,.16f,330,.14f,.45f,180,.18f,.38f,2.2f,.72f,1,-5,.95f,1,0,0,0,.85f}}
}};

juce::AudioProcessorValueTreeState::ParameterLayout EgoNerveProcessor::layout(){
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    auto knob=[&](const char* id,const char* name,float lo,float hi,float value,float centre=0){
        juce::NormalisableRange<float> range(lo,hi);if(centre>lo&&centre<hi)range.setSkewForCentre(centre);
        const juce::String key(id);
        const bool percent=lo==0&&hi==1;
        auto attributes=juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([key,percent](float v,int){
                if(percent)return juce::String(juce::roundToInt(v*100))+"%";
                if(key=="tune")return juce::String(juce::roundToInt(v))+" Hz";
                if(key=="grain")return juce::String(juce::roundToInt(v))+" ms";
                if(key=="output")return juce::String(v,1)+" dB";
                return juce::String(v,2)+" s";
            })
            .withValueFromStringFunction([percent](const juce::String& text){
                const float v=text.retainCharacters("0123456789.-").getFloatValue();return percent?v*.01f:v;
            });
        result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id,1},name,range,value,attributes));
    };
    const auto& p=presets[0].values;
    knob("nerve","Nerve",0,1,p[0]);knob("character","Character",0,1,p[1]);knob("focus","Focus",0,1,p[2]);
    knob("metal","Metal",0,1,p[3]);knob("tune","Metal tune",110,1800,p[4],440);knob("material","Material",0,1,p[5]);
    knob("scatter","Scatter",0,1,p[6]);knob("grain","Grain size",25,240,p[7],85);knob("motion","Motion",0,1,p[8]);
    knob("shadow","Shadow",0,1,p[9]);knob("decay","Decay",.25f,8,p[10],2);knob("smear","Smear",0,1,p[11]);
    result.add(std::make_unique<FixedMixParameter>());knob("output","Output",-24,6,p[13]);knob("attack","Keep attack",0,1,p[14]);
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"protect",1},"Keep bass",true));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"sync",1},"Scatter sync",false));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"freeze",1},"Hold spectrum",false));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bypass",1},"Bypass",false));
    knob("life","Life",0,1,0);
    return result;
}
EgoNerveProcessor::EgoNerveProcessor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true)
    .withOutput("Output",juce::AudioChannelSet::stereo(),true)),state(*this,nullptr,"EgoNerve",layout()){
    for(std::size_t i=0;i<values.size();++i)values[i]=state.getRawParameterValue(parameterIds[i]);
    for(auto& value:activity)value=0;
}
bool EgoNerveProcessor::isBusesLayoutSupported(const BusesLayout& buses) const{
    const auto out=buses.getMainOutputChannelSet();return (out==juce::AudioChannelSet::mono()||out==juce::AudioChannelSet::stereo())&&out==buses.getMainInputChannelSet();
}
void EgoNerveProcessor::prepareToPlay(double sampleRate,int){
    rack=std::make_unique<nerve::TextureRack>(sampleRate);
    rack->setParameters(settings());rack->reset();
    hostDryMix=0;bypassInitialized=false;bypassFollow=1-std::exp(-1/(sampleRate*0.020));
    setLatencySamples(0);
}
void EgoNerveProcessor::releaseResources(){if(rack)rack->reset();}
void EgoNerveProcessor::processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi){midi.clear();render(buffer,false);}
void EgoNerveProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi){midi.clear();render(buffer,true);}
nerve::RackParameters EgoNerveProcessor::settings() const{
    nerve::RackParameters p;
    p.nerve=values[0]->load();p.character=values[1]->load();p.focus=values[2]->load();p.metal=values[3]->load();p.tune=values[4]->load();p.material=values[5]->load();
    p.scatter=values[6]->load();p.grainMs=values[7]->load();p.motion=values[8]->load();p.shadow=values[9]->load();p.decay=values[10]->load();p.smear=values[11]->load();
    p.mix=1;p.outputDb=values[13]->load();p.attack=values[14]->load();p.protect=values[15]->load();p.sync=values[16]->load()>=.5f;p.freeze=values[17]->load()>=.5f;p.bypass=values[18]->load()>=.5f;
    p.life=values[19]->load();
    return p;
}
void EgoNerveProcessor::render(juce::AudioBuffer<float>& buffer,bool hostBypass){
    juce::ScopedNoDenormals noDenormals;
    if(!rack||buffer.getNumChannels()<1)return;
    // A host may start already bypassed. Start that stream dry; later switches
    // crossfade per sample while the rack keeps its history up to date.
    const double dryTarget=hostBypass||!license.allowed()?1:0;
    if(!bypassInitialized&&buffer.getNumSamples()>0){hostDryMix=dryTarget;bypassInitialized=true;}
    const int channels=juce::jmin(2,buffer.getNumChannels());
    const auto p=settings();
    double bpm=132;if(auto* playhead=getPlayHead())if(auto position=playhead->getPosition())if(auto tempo=position->getBpm())bpm=*tempo;
    rack->setParameters(p,bpm);
    float inPeak=0,outPeak=0;
    for(int offset=0;offset<buffer.getNumSamples();offset+=512){
        const int count=std::min(512,buffer.getNumSamples()-offset);
        for(int i=0;i<count;++i)for(int ch=0;ch<2;++ch){
            const float input=buffer.getSample(std::min(ch,channels-1),offset+i),value=std::isfinite(input)?input:0.f;
            scratch[2*i+ch]=value;inPeak=std::max(inPeak,std::abs(value));
        }
        rack->process(scratch.data(),processed.data(),std::size_t(count));
        for(int i=0;i<count;++i){
            hostDryMix+=bypassFollow*(dryTarget-hostDryMix);
            if(std::abs(hostDryMix-dryTarget)<1e-7)hostDryMix=dryTarget;
            for(int ch=0;ch<channels;++ch){
                float value=processed[2*i+ch];
                if(hostDryMix==1)value=scratch[2*i+ch];
                else if(hostDryMix>0)value=float(value+hostDryMix*(scratch[2*i+ch]-value));
                buffer.setSample(ch,offset+i,value);outPeak=std::max(outPeak,std::abs(value));
            }
        }
    }
    inputPeak.store(inPeak);outputPeak.store(outPeak);
    const auto levels=rack->activity();for(std::size_t i=0;i<levels.size();++i)activity[i].store(levels[i]);
}
void EgoNerveProcessor::setCurrentProgram(int index){
    if(index<0||index>=getNumPrograms())return;
    currentProgram=index;
    for(std::size_t i=0;i<parameterIds.size();++i)if(auto* parameter=state.getParameter(parameterIds[i])){
        parameter->beginChangeGesture();parameter->setValueNotifyingHost(parameter->convertTo0to1(i==12?1:presets[std::size_t(index)].values[i]));parameter->endChangeGesture();
    }
}
const juce::String EgoNerveProcessor::getProgramName(int index){return index>=0&&index<getNumPrograms()?presets[std::size_t(index)].name:"";}
void EgoNerveProcessor::getStateInformation(juce::MemoryBlock& destination){
    auto snapshot=state.copyState();fixedMixState(snapshot);snapshot.setProperty("program",currentProgram.load(),nullptr);
    if(auto xml=snapshot.createXml())copyXmlToBinary(*xml,destination);
}
void EgoNerveProcessor::setStateInformation(const void* data,int size){
    if(auto xml=getXmlFromBinary(data,size))if(xml->hasTagName(state.state.getType())){
        auto snapshot=juce::ValueTree::fromXml(*xml);fixedMixState(snapshot);
        if(!snapshot.getChildWithProperty("id","life").isValid()){
            juce::ValueTree life("PARAM");life.setProperty("id","life",nullptr);life.setProperty("value",0.f,nullptr);snapshot.addChild(life,-1,nullptr);
        }
        currentProgram=juce::jlimit(0,getNumPrograms()-1,int(snapshot.getProperty("program",0)));state.replaceState(snapshot);
    }
}
juce::AudioProcessorEditor* EgoNerveProcessor::createEditor(){return new EgoNerveEditor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new EgoNerveProcessor();}
