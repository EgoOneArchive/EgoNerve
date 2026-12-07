#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr int initProgram=7;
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
    "shadow","decay","smear","mix","output","attack","protect","sync","freeze","bypass","life",
    "noiseLevel","noiseTone","noiseFollow","whiteNoise","pinkNoise","scrape","scrapeTone","scrapeMotion","scrapeOn",
    "drive","driveTone","driveBias","driveOn","driveBass","nerveOn","metalOn","scatterOn","memoryOn","noiseOn","noisePitch",
    "warp","warpRate","warpWear","warpOn","circuit","circuitTone","circuitChaos","circuitOn",
    "throat","vowel","throatSize","throatResonance","throatOn"};
const std::array<EgoNerveProcessor::Preset,EgoNerveProcessor::factoryProgramCount> EgoNerveProcessor::presets=[] {
    std::array<Preset,factoryProgramCount> result{{
    {"Rust Bell",      {0.42f,.82f,.55f,.55f,440,.22f,.08f,65,.25f,.08f,1.2f,.15f,1,0,1,1,0,0,0}},
    {"Broken Glass",   {.28f,.75f,.68f,.65f,680,.88f,.48f,47,.65f,.22f,1.7f,.4f,1,0,1,1,0,0,0}},
    {"Haunted Lead",   {.2f,.55f,.5f,.15f,330,.55f,.32f,135,.5f,.58f,4.8f,.66f,1,0,1,1,0,0,0}},
    {"Hollow 808",     {.55f,.7f,.24f,.22f,180,.3f,.14f,105,.28f,.08f,.8f,.2f,1,0,1,1,0,0,0}},
    {"Dream Dust",     {.1f,.24f,.6f,.08f,520,.65f,.6f,195,.72f,.42f,3.8f,.82f,1,0,.85f,1,0,0,0}},
    {"Spectral Veil",  {.08f,.3f,.5f,.08f,390,.5f,.14f,160,.25f,.85f,6,.65f,1,0,.8f,1,0,0,0}},
    {"Fracture Stabs", {.5f,.94f,.6f,.48f,610,.72f,.7f,74,.85f,.2f,1.4f,.3f,1,0,1,1,1,0,0}},
    {"Init / dry",     {0,.5f,.5f,0,440,.4f,0,85,.35f,0,2,.35f,1,0,1,1,0,0,0}},
    {"Living Metal",   {0,.72f,.5f,.9f,440,.25f,0,90,.35f,0,1.7f,.3f,1,0,.85f,1,0,0,0,.65f}},
    {"Glass Thread",   {.14f,.62f,.66f,.38f,870,.92f,.62f,155,.45f,.25f,2.7f,.4f,1,0,.9f,1,0,0,0,.7f}},
    {"Nervous Pulse",  {.58f,.94f,.58f,.32f,550,.55f,.58f,74,.78f,.08f,.9f,.25f,1,0,1,1,1,0,0,.95f}},
    {"Worn Signal",    {.28f,.28f,.36f,.16f,330,.14f,.45f,180,.18f,.38f,2.2f,.72f,1,0,.95f,1,0,0,0,.85f}},
    {"White Hiss",     {0,.5f,.5f,0,440,.4f,0,85,.35f,0,2,.35f,1,0,.3f,1,0,0,0,0}},
    {"Dark Dust",      {0,.5f,.5f,0,440,.4f,0,85,.35f,0,2,.35f,1,0,.3f,1,0,0,0,0}},
    {"Knife Scrape",   {0,.5f,.5f,0,440,.4f,0,85,.35f,0,2,.35f,1,0,.25f,1,0,0,0,0}},
    {"Rust Bass",      {0,.5f,.5f,0,440,.4f,0,85,.35f,0,2,.35f,1,0,.4f,1,0,0,0,0}},
    {"Broken Lead",    {0,.5f,.5f,0,440,.4f,0,85,.35f,0,2,.35f,1,0,.25f,1,0,0,0,0}},
    {"Bass Overload",  {0,.5f,.5f,0,440,.4f,0,85,.35f,0,2,.35f,1,0,.4f,1,0,0,0,0}},
    {"Noise Bass", {}}, {"Noise Melody", {}},
    {"Scrape Bass", {}}, {"Scrape Melody", {}},
    {"Drive Bass", {}}, {"Drive Melody", {}},
    {"Throat / AH", {}}, {"Throat / EH", {}}, {"Throat / EE", {}},
    {"Throat / OH", {}}, {"Throat / OO", {}}, {"Throat / Small", {}}
    }};
    const std::array<float,14> defaults{.22f,.55f,1,0,0,.55f,.6f,.5f,0,.55f,.5f,.5f,0,1};
    for(auto& preset:result)std::copy(defaults.begin(),defaults.end(),preset.values.begin()+20);
    auto& white=result[12].values;white[20]=.20f;white[21]=.7f;white[22]=1;white[23]=1;
    auto& pink=result[13].values;pink[20]=.35f;pink[21]=.3f;pink[22]=1;pink[24]=1;
    auto& knife=result[14].values;knife[25]=.85f;knife[26]=.8f;knife[27]=.9f;knife[28]=1;
    auto& rust=result[15].values;rust[25]=.55f;rust[26]=.35f;rust[27]=.65f;rust[28]=1;rust[29]=.7f;rust[30]=.4f;rust[32]=1;
    auto& lead=result[16].values;lead[25]=.6f;lead[26]=.8f;lead[27]=.7f;lead[28]=1;lead[29]=.65f;lead[30]=.7f;lead[31]=.7f;lead[32]=1;lead[33]=0;
    auto& bass=result[17].values;bass[29]=.88f;bass[30]=.45f;bass[31]=.58f;bass[32]=1;

    // Start the role presets from Init so only the named section colours the sound.
    auto rolePreset=[&result](std::size_t index,float keepAttack,bool keepBass) -> auto& {
        auto& values=result[index].values;
        values=result[initProgram].values;
        values[14]=keepAttack;
        values[15]=keepBass?1.f:0.f;
        return values;
    };
    auto& noiseBass=rolePreset(18,.47f,true);
    noiseBass[20]=.46f;noiseBass[21]=.35f;noiseBass[22]=.65f;noiseBass[24]=1;
    auto& noiseMelody=rolePreset(19,.32f,true);
    noiseMelody[20]=.48f;noiseMelody[21]=.71f;noiseMelody[22]=.55f;noiseMelody[23]=1;

    auto& scrapeBass=rolePreset(20,.52f,true);
    scrapeBass[25]=.44f;scrapeBass[26]=.29f;scrapeBass[27]=.40f;scrapeBass[28]=1;
    auto& scrapeMelody=rolePreset(21,.36f,false);
    scrapeMelody[25]=.37f;scrapeMelody[26]=.70f;scrapeMelody[27]=.52f;scrapeMelody[28]=1;

    auto& driveBass=rolePreset(22,.32f,true);
    driveBass[29]=.54f;driveBass[30]=.40f;driveBass[31]=.50f;driveBass[32]=1;driveBass[33]=1;
    auto& driveMelody=rolePreset(23,.28f,false);
    driveMelody[29]=.41f;driveMelody[30]=.63f;driveMelody[31]=.54f;driveMelody[32]=1;driveMelody[33]=0;

    for(auto& preset:result){
        for(int i=34;i<38;++i)preset.values[std::size_t(i)]=1;
        const bool noiseSelected=preset.values[23]>=.5f||preset.values[24]>=.5f;
        preset.values[38]=noiseSelected?1.f:0.f;
        preset.values[39]=1;
        if(!noiseSelected)preset.values[23]=1; // Ready to hear White after pressing the master power.
    }
    // Six deliberate programs using all eight visible effects. Legacy Warp and
    // Circuit remain available to old projects, but are not stacked into these.
    constexpr std::array<std::array<float,4>,6> throatSettings{{
        {.72f,.00f,.50f,.52f}, {.70f,.25f,.48f,.58f}, {.68f,.50f,.45f,.64f},
        {.74f,.75f,.56f,.55f}, {.76f,1.0f,.62f,.60f}, {.66f,.35f,.12f,.82f}
    }};
    for(std::size_t i=0;i<throatSettings.size();++i){
        auto& values=rolePreset(24+i,.32f+(float(i)*.03f),true);
        values[0]=.16f+.015f*float(i);values[1]=.44f+.06f*float(i);values[2]=.38f+.05f*float(i);
        values[3]=.14f+.012f*float(i);values[4]=280+90*int(i);values[5]=.24f+.09f*float(i);
        values[6]=.13f+.015f*float(i);values[7]=65+14*int(i);values[8]=.24f+.06f*float(i);
        values[9]=.12f+.012f*float(i);values[10]=1.1f+.28f*float(i);values[11]=.24f+.06f*float(i);
        values[20]=.07f+.008f*float(i);values[21]=.30f+.08f*float(i);values[22]=.75f;values[23]=i%2==0?1.f:0.f;values[24]=i%2?1.f:0.f;
        values[25]=.075f+.01f*float(i);values[26]=.32f+.07f*float(i);values[27]=.28f+.06f*float(i);values[28]=1;
        values[29]=.13f+.015f*float(i);values[30]=.36f+.06f*float(i);values[31]=.44f+.04f*float(i);values[32]=1;values[33]=1;
        for(int power:{34,35,36,37,38})values[std::size_t(power)]=1;
        values[40]=0;values[41]=.22f+.07f*float(i);values[42]=.28f+.07f*float(i);values[43]=0;
        values[44]=0;values[45]=.30f+.08f*float(i);values[46]=.26f+.07f*float(i);values[47]=0;
        for(std::size_t k=0;k<throatSettings[i].size();++k)values[48+k]=throatSettings[i][k];
        values[52]=1;
    }
    return result;
}();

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
    knob("noiseLevel","Noise level",0,1,p[20]);knob("noiseTone","Noise tone",0,1,p[21]);knob("noiseFollow","Noise follow",0,1,p[22]);
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"whiteNoise",1},"White noise",p[23]>=.5f));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"pinkNoise",1},"Pink noise",false));
    knob("scrape","Scrape amount",0,1,p[25]);knob("scrapeTone","Scrape tone",0,1,p[26]);knob("scrapeMotion","Scrape chaos",0,1,p[27]);
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"scrapeOn",1},"Scrape enabled",false));
    knob("drive","Overdrive amount",0,1,p[29]);knob("driveTone","Overdrive tone",0,1,p[30]);knob("driveBias","Overdrive bias",0,1,p[31]);
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"driveOn",1},"Overdrive enabled",false));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"driveBass",1},"Overdrive bass mode",true));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"nerveOn",1},"Nerve enabled",true));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"metalOn",1},"Metal enabled",true));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"scatterOn",1},"Scatter enabled",true));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"memoryOn",1},"Memory enabled",true));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"noiseOn",1},"Noise enabled",false));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"noisePitch",1},"Noise pitch tracking",true));
    knob("warp","Warp amount",0,1,0);knob("warpRate","Warp rate",0,1,.35f);knob("warpWear","Tape wear",0,1,.5f);
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"warpOn",1},"Warp enabled",false));
    knob("circuit","Circuit amount",0,1,0);knob("circuitTone","Contact tone",0,1,.6f);knob("circuitChaos","Contact chaos",0,1,.5f);
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"circuitOn",1},"Circuit enabled",false));
    knob("throat","Throat amount",0,1,0);knob("vowel","Vowel morph",0,1,0);
    knob("throatSize","Throat size",0,1,.5f);knob("throatResonance","Formant resonance",0,1,.4f);
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"throatOn",1},"Throat enabled",false));
    return result;
}
EgoNerveProcessor::EgoNerveProcessor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true)
    .withOutput("Output",juce::AudioChannelSet::stereo(),true)),state(*this,nullptr,EGO_OBF("EgoNerve"),layout()){
    for(std::size_t i=0;i<values.size();++i)values[i]=state.getRawParameterValue(parameterIds[i]);
    for(auto& value:activity)value=0;
    for(auto& value:spectrumIn)value=-96;for(auto& value:spectrumOut)value=-96;
}
bool EgoNerveProcessor::isBusesLayoutSupported(const BusesLayout& buses) const{
    const auto out=buses.getMainOutputChannelSet();return (out==juce::AudioChannelSet::mono()||out==juce::AudioChannelSet::stereo())&&out==buses.getMainInputChannelSet();
}
void EgoNerveProcessor::prepareToPlay(double sampleRate,int){
    rack=std::make_unique<nerve::TextureRack>(sampleRate);
    rack->setParameters(settings());rack->reset();
    detectedNoisePitch.store(0,std::memory_order_relaxed);
    hostDryMix=0;bypassInitialized=false;bypassFollow=1-std::exp(-1/(sampleRate*0.020));
    setLatencySamples(0);
    spectrumHistoryIn={};spectrumHistoryOut={};spectrumPosition=spectrumHop=spectrumSamples=0;
    double windowSum=0;
    for(int i=0;i<spectrumSize;++i){spectrumWindow[std::size_t(i)]=float(.5-.5*std::cos(juce::MathConstants<double>::twoPi*i/spectrumSize));windowSum+=spectrumWindow[std::size_t(i)];}
    spectrumScale=float(2/windowSum);
    for(int i=0;i<spectrumBins;++i){
        const double frequency=20*std::pow(1000.0,double(i)/(spectrumBins-1));
        spectrumPositions[std::size_t(i)]=frequency<sampleRate*.49?frequency*spectrumSize/sampleRate:-1;
        spectrumIn[std::size_t(i)]=-96;spectrumOut[std::size_t(i)]=-96;
    }
}
double EgoNerveProcessor::getTailLengthSeconds() const{
    if(!license.allowed())return 0;
    const bool heldMemory=values[37]->load()>=.5f&&values[17]->load()>=.5f;
    return heldMemory?std::numeric_limits<double>::infinity():12;
}
void EgoNerveProcessor::releaseResources(){if(rack)rack->reset();detectedNoisePitch.store(0,std::memory_order_relaxed);}
void EgoNerveProcessor::processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi){midi.clear();render(buffer,false);}
void EgoNerveProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer,juce::MidiBuffer& midi){midi.clear();render(buffer,true);}
nerve::RackParameters EgoNerveProcessor::settings() const{
    nerve::RackParameters p;
    p.nerve=values[0]->load();p.character=values[1]->load();p.focus=values[2]->load();p.metal=values[3]->load();p.tune=values[4]->load();p.material=values[5]->load();
    p.scatter=values[6]->load();p.grainMs=values[7]->load();p.motion=values[8]->load();p.shadow=values[9]->load();p.decay=values[10]->load();p.smear=values[11]->load();
    p.mix=1;p.outputDb=values[13]->load();p.attack=values[14]->load();p.protect=values[15]->load();p.sync=values[16]->load()>=.5f;p.freeze=values[17]->load()>=.5f;p.bypass=values[18]->load()>=.5f;
    p.life=values[19]->load();
    p.extra.noiseLevel=values[20]->load();p.extra.noiseTone=values[21]->load();p.extra.noiseFollow=values[22]->load();p.extra.whiteNoise=values[23]->load()>=.5f;p.extra.pinkNoise=values[24]->load()>=.5f;
    p.extra.scrape=values[25]->load();p.extra.scrapeTone=values[26]->load();p.extra.scrapeMotion=values[27]->load();p.extra.scrapeOn=values[28]->load()>=.5f;
    p.extra.drive=values[29]->load();p.extra.driveTone=values[30]->load();p.extra.driveBias=values[31]->load();p.extra.driveOn=values[32]->load()>=.5f;p.extra.driveBass=values[33]->load()>=.5f;
    p.nerveOn=values[34]->load()>=.5f;p.metalOn=values[35]->load()>=.5f;p.scatterOn=values[36]->load()>=.5f;p.memoryOn=values[37]->load()>=.5f;p.noiseOn=values[38]->load()>=.5f;
    p.extra.noisePitch=values[39]->load()>=.5f;
    p.worn.warp=values[40]->load();p.worn.warpRate=values[41]->load();p.worn.warpWear=values[42]->load();p.worn.warpOn=values[43]->load()>=.5f;
    p.worn.circuit=values[44]->load();p.worn.circuitTone=values[45]->load();p.worn.circuitChaos=values[46]->load();p.worn.circuitOn=values[47]->load()>=.5f;
    p.formant.amount=values[48]->load();p.formant.vowel=values[49]->load();p.formant.throat=values[50]->load();p.formant.resonance=values[51]->load();p.formant.enabled=values[52]->load()>=.5f;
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
            if(analysisUsers.load(std::memory_order_relaxed)>0)analyse(scratch[2*i],buffer.getSample(0,offset+i));
        }
    }
    inputPeak.store(inPeak);outputPeak.store(outPeak);
    detectedNoisePitch.store(dryTarget>0||p.bypass?0:rack->noisePitchHz(),std::memory_order_relaxed);
    const auto levels=rack->activity();for(std::size_t i=0;i<levels.size();++i)activity[i].store(levels[i]);
}
void EgoNerveProcessor::analyse(float input,float output){
    spectrumHistoryIn[std::size_t(spectrumPosition)]=input;spectrumHistoryOut[std::size_t(spectrumPosition)]=output;
    spectrumPosition=(spectrumPosition+1)%spectrumSize;
    spectrumSamples=std::min(spectrumSamples+1,spectrumSize);
    if(++spectrumHop<spectrumSize/2||spectrumSamples<spectrumSize)return;
    spectrumHop=0;spectrumWorkIn.fill(0);spectrumWorkOut.fill(0);
    for(int i=0;i<spectrumSize;++i){
        const auto index=std::size_t((spectrumPosition+i)%spectrumSize);
        spectrumWorkIn[std::size_t(i)]=spectrumHistoryIn[index]*spectrumWindow[std::size_t(i)];
        spectrumWorkOut[std::size_t(i)]=spectrumHistoryOut[index]*spectrumWindow[std::size_t(i)];
    }
    spectrumFft.performFrequencyOnlyForwardTransform(spectrumWorkIn.data());
    spectrumFft.performFrequencyOnlyForwardTransform(spectrumWorkOut.data());
    for(int i=0;i<spectrumBins;++i){
        const auto index=std::size_t(i);const double position=spectrumPositions[index];
        auto db=[&](const auto& data){
            if(position<0)return -96.f;
            const int lo=juce::jlimit(0,spectrumSize/2-1,int(position));const float frac=float(position-lo);
            float magnitude=data[std::size_t(lo)]*(1-frac)+data[std::size_t(lo+1)]*frac;
            // A log display bin covers a band, not just its centre. Otherwise
            // narrow upper harmonics fall between display points and disappear.
            constexpr double halfWidth=1.03702388185; // 1000^(1/(2*95))
            const int begin=juce::jlimit(1,spectrumSize/2,int(std::ceil(position/halfWidth)));
            const int end=juce::jlimit(0,spectrumSize/2,int(std::floor(position*halfWidth)));
            for(int bin=begin;bin<=end;++bin)magnitude=std::max(magnitude,data[std::size_t(bin)]);
            magnitude*=spectrumScale;
            return juce::jlimit(-96.f,12.f,juce::Decibels::gainToDecibels(magnitude,-96.f));
        };
        spectrumIn[index].store(db(spectrumWorkIn),std::memory_order_relaxed);spectrumOut[index].store(db(spectrumWorkOut),std::memory_order_relaxed);
    }
}
void EgoNerveProcessor::setCurrentProgram(int index){
    if(index<0||index>=getNumPrograms())return;
    currentProgram=index;
    randomPreset=false;
    applyPreset(presets[std::size_t(index)].values);
}
void EgoNerveProcessor::applyPreset(const std::array<float,parameterCount>& preset){
    for(std::size_t i=0;i<parameterIds.size();++i)if(auto* parameter=state.getParameter(parameterIds[i])){
        const float value=parameter->convertTo0to1(preset[i]);
        if(parameter->getValue()==value)continue;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(value);
        parameter->endChangeGesture();
    }
}
int EgoNerveProcessor::randomizePreset(juce::Random& random){
    auto preset=presets[initProgram].values;
    auto range=[&random](float lo,float hi){return lo+(hi-lo)*random.nextFloat();};
    struct Effect {
        int amount,tone,movement,power;
        float maximum,toneMin,toneMax,movementMin,movementMax;
    };
    constexpr std::array<Effect,8> effects{{
        {0,1,2,34,.55f,.27f,.78f,.25f,.70f},
        {3,4,5,35,.64f,180,1000,.20f,.85f},
        {6,7,8,36,.52f,40,160,.18f,.72f},
        {9,10,11,37,.48f,.45f,2.2f,.21f,.66f},
        {20,21,22,38,.60f,.25f,.77f,.50f,.90f},
        {25,26,27,28,.52f,.29f,.76f,.20f,.65f},
        {29,30,31,32,.52f,.31f,.71f,.35f,.65f},
        {48,49,50,52,.72f,.08f,.92f,.25f,.85f}
    }};
    for(const auto& effect:effects)preset[effect.power]=0;
    auto shape=[&](int index,float scale){
        const auto& effect=effects[std::size_t(index)];
        preset[effect.power]=1;
        preset[effect.amount]=range(.29f,effect.maximum)*scale;
        preset[effect.tone]=range(effect.toneMin,effect.toneMax);
        preset[effect.movement]=range(effect.movementMin,effect.movementMax);
    };
    const int count=int(effects.size());
    const int primary=random.nextInt(count);
    shape(primary,1.f);
    if(random.nextBool())shape((primary+1+random.nextInt(count-1))%count,.55f);
    if(preset[38]!=0){
        const bool pink=random.nextBool();
        preset[23]=pink?0.f:1.f;
        preset[24]=pink?1.f:0.f;
    }
    preset[13]=values[13]->load();
    preset[14]=range(.25f,.58f);
    preset[18]=values[18]->load();
    preset[19]=range(0.f,.22f);
    // Use Init as the host program slot. The project stores the generated settings.
    currentProgram=initProgram;
    randomPreset=true;
    applyPreset(preset);
    return primary;
}
const juce::String EgoNerveProcessor::getProgramName(int index){return index>=0&&index<getNumPrograms()?presets[std::size_t(index)].name:"";}
void EgoNerveProcessor::getStateInformation(juce::MemoryBlock& destination){
    auto snapshot=state.copyState();fixedMixState(snapshot);snapshot.setProperty("program",currentProgram.load(),nullptr);
    snapshot.setProperty("randomPreset",randomPreset.load(),nullptr);
    if(auto xml=snapshot.createXml())copyXmlToBinary(*xml,destination);
}
void EgoNerveProcessor::setStateInformation(const void* data,int size){
    if(auto xml=getXmlFromBinary(data,size))if(xml->hasTagName(state.state.getType())){
        auto snapshot=juce::ValueTree::fromXml(*xml);fixedMixState(snapshot);
        auto wasEnabled=[&](const char* id){const auto child=snapshot.getChildWithProperty("id",id);return child.isValid()&&float(child.getProperty("value",0.f))>=.5f;};
        const bool previousNoise=wasEnabled("whiteNoise")||wasEnabled("pinkNoise");
        // Old projects must not inherit newly enabled modules from the current preset.
        for(int i=19;i<parameterCount;++i)if(!snapshot.getChildWithProperty("id",parameterIds[std::size_t(i)]).isValid()){
            juce::ValueTree parameter("PARAM");parameter.setProperty("id",parameterIds[std::size_t(i)],nullptr);
            float value=presets[0].values[std::size_t(i)];
            if(i==38)value=previousNoise?1.f:0.f;
            if(i==39)value=0; // A pre-0.7.3 project keeps broadband noise.
            if(i==41)value=.35f;if(i==42)value=.5f;if(i==45)value=.6f;if(i==46)value=.5f;
            if(i==50)value=.5f;if(i==51)value=.4f;
            parameter.setProperty("value",value,nullptr);snapshot.addChild(parameter,-1,nullptr);
        }
        currentProgram=juce::jlimit(0,getNumPrograms()-1,int(snapshot.getProperty("program",0)));
        randomPreset=bool(snapshot.getProperty("randomPreset",false));
        state.replaceState(snapshot);
    }
}
juce::AudioProcessorEditor* EgoNerveProcessor::createEditor(){return new EgoNerveEditor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new EgoNerveProcessor();}
