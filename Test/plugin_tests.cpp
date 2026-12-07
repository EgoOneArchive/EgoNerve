#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
void require(bool condition,const char* text){if(!condition)throw std::runtime_error(text);}
std::vector<float> tone(double rate,double duration,double frequency=1000){
    std::vector<float> result(std::size_t(rate*duration)*2);
    for(std::size_t i=0;i<result.size()/2;++i){const double t=i/rate;result[2*i]=result[2*i+1]=t<.8?float(.16*std::sin(juce::MathConstants<double>::twoPi*frequency*t)):0;}
    return result;
}
double rms(const std::vector<float>& input,std::size_t start=0){double energy=0;for(std::size_t i=start;i<input.size();++i)energy+=double(input[i])*input[i];return std::sqrt(energy/(input.size()-start));}
void set(EgoNerveProcessor& processor,const char* id,float value){auto* parameter=processor.state.getParameter(id);require(parameter!=nullptr,"missing parameter");parameter->setValueNotifyingHost(parameter->convertTo0to1(value));}
// Only the explicit licence-probe command touches the real cache. Snapshot both
// files before changing either, and outlive the processor so its worker cannot
// overwrite a restored file during teardown. No credential contents are logged.
struct LicenceCacheSnapshot {
    struct Entry {juce::File file;bool existed=false;juce::MemoryBlock bytes;};
    std::array<Entry,3> entries;
    bool restored=false;
    LicenceCacheSnapshot(){
        const auto directory=egonerve::License::directory();
        entries[0].file=directory.getChildFile("license.json");
        entries[1].file=directory.getChildFile("activation.txt");
        entries[2].file=directory.getChildFile("clock.dat");
        for(auto& entry:entries){
            require(!entry.file.isDirectory(),"licence cache path is a directory");
            entry.existed=entry.file.existsAsFile();
            if(entry.existed)require(entry.file.loadFileAsData(entry.bytes),"cannot preserve licence cache");
        }
    }
    void remove(){for(auto& entry:entries)if(entry.file.existsAsFile())require(entry.file.deleteFile(),"cannot temporarily remove licence cache");}
    bool restore() noexcept {
        bool ok=true;
        for(auto& entry:entries){
            if(entry.existed)ok=entry.file.replaceWithData(entry.bytes.getData(),entry.bytes.getSize())&&ok;
            else if(entry.file.existsAsFile())ok=entry.file.deleteFile()&&ok;
        }
        restored=ok;return ok;
    }
    ~LicenceCacheSnapshot(){if(!restored&&!restore())std::cerr<<"Licence-probe cache restoration failed; restore the original licence files before continuing\n";}
};
void licenceProbe(const juce::File& fixture){
    require(fixture.existsAsFile()&&fixture.getSize()<=8192,"signed licence fixture missing or oversized");
    const auto document=fixture.loadFileAsString();juce::int64 expiry=0;
    require(egonerve::License::verify(document,egonerve::License::machineId(),juce::Time::currentTimeMillis()/1000,expiry),"licence probe requires a genuine valid server signature");
    LicenceCacheSnapshot original;original.remove();
    {
        auto processor=std::make_unique<EgoNerveProcessor>();
        require(!processor->license.allowed(),"empty cache starts licensed");
        processor->setCurrentProgram(7);set(*processor,"output",-24);
        processor->prepareToPlay(48000,64);
        juce::AudioBuffer<float> signal(2,64);juce::MidiBuffer midi;
        auto block=[&]{
            for(int ch=0;ch<2;++ch)for(int i=0;i<64;++i)signal.setSample(ch,i,.25f);
            processor->processBlock(signal,midi);
        };
        block();for(int ch=0;ch<2;++ch)for(int i=0;i<64;++i)require(signal.getSample(ch,i)==.25f,"cold unlicensed audio is not exact dry");
        juce::MemoryBlock state;processor->getStateInformation(state);processor->setStateInformation(state.getData(),int(state.getSize()));
        require(!processor->license.allowed(),"project state grants a licence");
        block();for(int ch=0;ch<2;++ch)for(int i=0;i<64;++i)require(signal.getSample(ch,i)==.25f,"unlicensed project restore enables processing");
        require(egonerve::License::directory().createDirectory(),"cannot create licence cache directory");
        require(original.entries[0].file.replaceWithText(document),"cannot stage signed licence cache");
        juce::MemoryOutputStream decoded;juce::Base64::convertFromBase64(decoded,juce::JSON::parse(document)["payload"].toString());
        const auto issued=juce::int64(juce::JSON::parse(decoded.toUTF8())["iat"]);juce::int64 floor=0;
        egonerve::ClockCheckpoint checkpoint(original.entries[2].file,egonerve::License::machineId());
        require(checkpoint.setFromOnline(issued,floor)==egonerve::ClockCheckpoint::Result::ok,"cannot stage genuine-fixture clock checkpoint");
        auto waitAllowed=[&](bool expected){
            const auto deadline=juce::Time::getMillisecondCounterHiRes()+4000;
            while(processor->license.allowed()!=expected&&juce::Time::getMillisecondCounterHiRes()<deadline)juce::Thread::sleep(20);
            require(processor->license.allowed()==expected,"licence worker did not observe cache transition within four seconds");
        };
        const float attenuated=float(.25*std::pow(10.0,-24.0/20));
        float previous=.25f;
        auto transition=[&](float expected){
            double maxStep=0;
            for(int n=0;n<400;++n){
                block();
                for(int i=0;i<64;++i){const float value=signal.getSample(0,i);maxStep=std::max(maxStep,double(std::abs(value-previous)));previous=value;}
                for(int i=0;i<64;++i)require(signal.getSample(0,i)==signal.getSample(1,i),"licence transition changes identical stereo channels");
            }
            require(maxStep<.0004,"licence transition clicks on a steady source");
            require(std::abs(previous-expected)<1e-6f,"licence transition does not settle to its expected audio");
            return maxStep;
        };
        waitAllowed(true);const auto activationStep=transition(attenuated);
        require(original.entries[2].file.deleteFile(),"cannot remove probe checkpoint");
        waitAllowed(false);transition(.25f);
        require(!original.entries[2].file.existsAsFile(),"offline cache silently repairs missing clock checkpoint");
        require(checkpoint.setFromOnline(issued,floor)==egonerve::ClockCheckpoint::Result::ok,"cannot restore probe checkpoint");
        waitAllowed(true);transition(attenuated);
        require(original.entries[0].file.deleteFile(),"cannot remove probe licence cache");
        waitAllowed(false);const auto removalStep=transition(.25f);
        std::cout<<"Real signed-cache licence probe: cold dry, state isolation, smooth activation "<<activationStep<<", smooth removal "<<removalStep<<" OK\n";
    }
    require(original.restore(),"cannot restore original licence files after probe");
}
void percentageFormatting(EgoNerveProcessor& processor){
    for(auto* id:EgoNerveProcessor::parameterIds){
        auto* parameter=processor.state.getParameter(id);
        auto* continuous=dynamic_cast<juce::AudioParameterFloat*>(parameter);
        if(!continuous||continuous->range.start!=0||continuous->range.end!=1)continue;
        const auto saved=parameter->getValue();
        set(processor,id,.10112143f);
        require(parameter->getText(parameter->getValue(),64)=="10%","percentage host display contains fractional digits");
        require(std::abs(parameter->convertFrom0to1(parameter->getValueForText("10%"))-.1f)<1e-6f,"whole percentage host parsing is incorrect");
        require(std::abs(processor.state.getRawParameterValue(id)->load()-.10112143f)<1e-7f,"percentage formatting quantizes the DSP value");
        parameter->setValueNotifyingHost(saved);
    }
    std::cout<<"All continuous percentage parameters show whole numbers without quantizing DSP\n";
}
constexpr std::array<const char*,10> powerIds{"nerveOn","metalOn","scatterOn","memoryOn","noiseOn","scrapeOn","driveOn","warpOn","circuitOn","throatOn"};
constexpr std::array<const char*,10> amountIds{"nerve","metal","scatter","shadow","noiseLevel","scrape","drive","warp","circuit","throat"};
constexpr std::array<const char*,8> editorPowerIds{"nerveOn","metalOn","scatterOn","memoryOn","noiseOn","scrapeOn","driveOn","throatOn"};
constexpr std::array<const char*,8> editorAmountIds{"nerve","metal","scatter","shadow","noiseLevel","scrape","drive","throat"};
void rackPower(nerve::RackParameters& parameters,int layer,bool on){
    if(layer==0)parameters.nerveOn=on;
    if(layer==1)parameters.metalOn=on;
    if(layer==2)parameters.scatterOn=on;
    if(layer==3)parameters.memoryOn=on;
    if(layer==4)parameters.noiseOn=on;
    if(layer==5)parameters.extra.scrapeOn=on;
    if(layer==6)parameters.extra.driveOn=on;
    if(layer==7)parameters.worn.warpOn=on;
    if(layer==8)parameters.worn.circuitOn=on;
    if(layer==9)parameters.formant.enabled=on;
}

void serialRackChecks(){
    constexpr double rate=48000;
    const auto source=tone(rate,1.25,612);
    auto render=[&](const std::vector<float>& input,nerve::RackParameters parameters){
        auto rack=std::make_unique<nerve::TextureRack>(rate);
        parameters.attack=parameters.protect=0;
        rack->setParameters(parameters);rack->reset();
        std::vector<float> output(input.size());
        rack->process(input.data(),output.data(),input.size()/2);
        return output;
    };
    nerve::RackParameters nerveOnly,metalOnly,memoryOnly;
    nerveOnly.nerve=.68f;metalOnly.metal=.71f;memoryOnly.shadow=.63f;
    auto stack=nerveOnly;stack.metal=metalOnly.metal;stack.shadow=memoryOnly.shadow;
    const auto combined=render(source,stack);
    const auto ordered=render(render(render(source,nerveOnly),metalOnly),memoryOnly);
    require(combined==ordered,"Nerve, Metal and Memory do not process one sequential signal");
    const auto nerve=render(source,nerveOnly),metal=render(source,metalOnly),memory=render(source,memoryOnly);
    double differenceFromParallel=0;
    for(std::size_t i=0;i<source.size();++i){
        const double sum=double(nerve[i])+metal[i]+memory[i]-2*source[i];
        differenceFromParallel+=std::pow(combined[i]-sum,2);
    }
    require(std::sqrt(differenceFromParallel/source.size())>.002,"Rack still behaves like independent layers on dry audio");

    nerve::RackParameters scatter;
    scatter.scatter=1;scatter.life=.56f;
    auto inverted=source;
    for(auto& sample:inverted)sample=-sample;
    const auto positive=render(source,scatter),negative=render(inverted,scatter);
    require(positive!=source,"Scatter fails to transform a playing source");
    for(std::size_t i=0;i<positive.size();++i)
        require(positive[i]==-negative[i],"Scatter adds independent recorded audio to the grains");

    auto held=std::make_unique<nerve::TextureRack>(rate),reference=std::make_unique<nerve::TextureRack>(rate);
    nerve::RackParameters hold;
    hold.shadow=1;hold.protect=hold.attack=0;
    auto captured=source;
    for(auto* rack : {held.get(),reference.get()}){
        rack->setParameters(hold);rack->reset();
        rack->process(source.data(),captured.data(),std::size_t(rate*.75));
    }
    hold.freeze=true;
    held->setParameters(hold);reference->setParameters(hold);
    const auto newNote=tone(rate,.4,1937);
    std::vector<float> silence(newNote.size()),live(newNote.size()),frozen(newNote.size());
    held->process(newNote.data(),live.data(),newNote.size()/2);
    reference->process(silence.data(),frozen.data(),newNote.size()/2);
    require(live==frozen&&rms(frozen)>.001,"Full Memory Hold overlays the incoming note over the captured timbre");
    std::cout<<"Serial composition, source-only grain modulation and full Memory replacement passed\n";
}

void layerPowerRackChecks(){
    constexpr double rate=48000;
    constexpr std::size_t warm=48000,muted=28800,resumed=28800;
    std::vector<float> source((warm+muted+resumed)*2);
    for(std::size_t i=0;i<source.size()/2;++i){
        const double t=double(i)/rate;
        source[2*i]=source[2*i+1]=float(.12*std::sin(juce::MathConstants<double>::twoPi*60*t)+.08*std::sin(juce::MathConstants<double>::twoPi*1000*t));
    }
    for(int layer=0;layer<int(powerIds.size());++layer){
        nerve::RackParameters parameters;parameters.attack=0;parameters.protect=0;
        if(layer==0)parameters.nerve=.7f;
        if(layer==1)parameters.metal=.7f;
        if(layer==2)parameters.scatter=.7f;
        if(layer==3)parameters.shadow=.7f;
        if(layer==4){parameters.extra.noiseLevel=.7f;parameters.extra.whiteNoise=true;parameters.extra.noiseFollow=1;}
        if(layer==5){parameters.extra.scrape=.7f;parameters.extra.scrapeOn=true;}
        if(layer==6){parameters.extra.drive=.7f;parameters.extra.driveOn=true;}
        if(layer==7){parameters.worn.warp=.7f;parameters.worn.warpRate=.42f;parameters.worn.warpWear=.75f;parameters.worn.warpOn=true;}
        if(layer==8){parameters.worn.circuit=.7f;parameters.worn.circuitTone=.75f;parameters.worn.circuitChaos=.8f;parameters.worn.circuitOn=true;}
        if(layer==9){parameters.formant.amount=.7f;parameters.formant.vowel=.6f;parameters.formant.throat=.55f;parameters.formant.resonance=.65f;parameters.formant.enabled=true;}
        {
            auto cold=std::make_unique<nerve::TextureRack>(rate);auto off=parameters;rackPower(off,layer,false);
            cold->setParameters(off);cold->reset();std::vector<float> dry(source.size());
            cold->process(source.data(),dry.data(),warm);
            require(std::equal(dry.begin(),dry.begin()+std::ptrdiff_t(2*warm),source.begin()),"a layer saved OFF leaks processing on a cold start");
        }
        auto render=[&](bool disable){
            auto effect=std::make_unique<nerve::TextureRack>(rate);
            auto p=parameters;effect->setParameters(p);effect->reset();
            std::vector<float> result(source.size());
            effect->process(source.data(),result.data(),warm);
            if(disable)rackPower(p,layer,false);
            effect->setParameters(p);effect->process(source.data()+2*warm,result.data()+2*warm,muted);
            rackPower(p,layer,true);effect->setParameters(p);
            effect->process(source.data()+2*(warm+muted),result.data()+2*(warm+muted),resumed);
            return result;
        };
        const auto switched=render(true),reference=render(false);
        require(switched==render(true),"layer power switching is not deterministic after reset");
        auto difference=[&](std::size_t begin,std::size_t end){
            double energy=0;for(std::size_t frame=begin;frame<end;++frame)for(std::size_t ch=0;ch<2;++ch){
                const double value=switched[2*frame+ch];require(std::isfinite(value),"layer power creates non-finite audio");
                const double delta=value-source[2*frame+ch];energy+=delta*delta;
            }
            return std::sqrt(energy/double(2*(end-begin)));
        };
        require(difference(warm-7200,warm)>1e-4,"an enabled solo layer has no audible-size effect");
        require(difference(warm+muted-7200,warm+muted)<1e-7,"a disabled solo layer keeps processing after its fade settles");
        require(difference(warm+muted+resumed-7200,warm+muted+resumed)>1e-4,"a re-enabled solo layer does not return at its retained amount");
        // Compare the exact next input sample against a continuing ON stream.
        // This measures the switching discontinuity without mistaking ordinary
        // high-frequency motion/noise for a click.
        require(std::abs(switched[2*warm]-reference[2*warm])<.004f,"layer power has an abrupt first-sample discontinuity");
        std::cout<<"Layer power "<<powerIds[std::size_t(layer)]<<": audible ON, dry OFF, retained strength and smooth transition OK\n";
    }
}
void layerPowerProcessorChecks(){
    static constexpr int blockSize=256;
    juce::MidiBuffer midi;
    for(std::size_t layer=0;layer<powerIds.size();++layer){
        auto processor=std::make_unique<EgoNerveProcessor>();processor->setCurrentProgram(7);
        // Audio routing is tested only after a genuine grant is available.
        // Concurrent real-host renders may be refreshing the same signed cache.
        const auto licenceDeadline=juce::Time::getMillisecondCounterHiRes()+3000;
        while(!processor->license.allowed()&&juce::Time::getMillisecondCounterHiRes()<licenceDeadline)juce::Thread::sleep(10);
        require(processor->license.allowed(),"solo processor audio checks require a valid signed licence");
        set(*processor,"output",0);set(*processor,"attack",0);set(*processor,"protect",0);
        set(*processor,amountIds[layer],.7f);set(*processor,powerIds[layer],1);
        if(layer==4){set(*processor,"whiteNoise",1);set(*processor,"pinkNoise",0);set(*processor,"noiseFollow",1);}
        if(layer==7){set(*processor,"warpRate",.42f);set(*processor,"warpWear",.75f);}
        if(layer==8){set(*processor,"circuitTone",.75f);set(*processor,"circuitChaos",.8f);}
        if(layer==9){set(*processor,"vowel",.6f);set(*processor,"throatSize",.55f);set(*processor,"throatResonance",.65f);}
        processor->prepareToPlay(48000,blockSize);juce::AudioBuffer<float> audio(2,blockSize);
        std::size_t position=0;
        auto render=[&](int blocks,int measuredBlocks){
            double energy=0;std::size_t measured=0;
            for(int blockIndex=0;blockIndex<blocks;++blockIndex){
                std::array<float,blockSize> original{};
                for(int i=0;i<blockSize;++i){
                    const double t=double(position++)/48000;
                    original[std::size_t(i)]=float(.12*std::sin(juce::MathConstants<double>::twoPi*60*t)+.08*std::sin(juce::MathConstants<double>::twoPi*1000*t));
                    for(int ch=0;ch<2;++ch)audio.setSample(ch,i,original[std::size_t(i)]);
                }
                processor->processBlock(audio,midi);
                if(blockIndex>=blocks-measuredBlocks)for(int i=0;i<blockSize;++i){
                    const double delta=double(audio.getSample(0,i))-original[std::size_t(i)];energy+=delta*delta;++measured;
                }
            }
            return std::sqrt(energy/double(measured));
        };
        const double onDifference=render(180,30);
        std::cout<<"Processor power "<<powerIds[layer]<<": difference "<<onDifference<<", licensed "<<processor->license.allowed()<<"\n";
        if(onDifference<=1e-4)std::cerr<<"Processor licence status: "<<processor->license.status()<<"\n";
        require(onDifference>1e-4,"the processor does not route a solo layer ON to audible processing");
        set(*processor,powerIds[layer],0);
        require(render(120,30)<1e-7,"the processor power parameter is cosmetic and does not disable its DSP layer");
        require(processor->state.getRawParameterValue(amountIds[layer])->load()==.7f,"processor power automation changes the remembered amount");
    }
    std::cout<<"Ten power parameters independently enable and mute actual processor audio without replacing Amount\n";
}
void layerPowerStateChecks(){
    auto source=std::make_unique<EgoNerveProcessor>(),restored=std::make_unique<EgoNerveProcessor>();
    source->setCurrentProgram(16);
    for(std::size_t i=0;i<powerIds.size();++i){set(*source,powerIds[i],i%2?1.f:0.f);set(*source,amountIds[i],.71f);}
    set(*source,"whiteNoise",0);set(*source,"pinkNoise",1);set(*source,"noiseFollow",0);
    juce::MemoryBlock current;source->getStateInformation(current);restored->setStateInformation(current.getData(),int(current.getSize()));
    for(std::size_t i=0;i<powerIds.size();++i){
        require(source->state.getRawParameterValue(powerIds[i])->load()==restored->state.getRawParameterValue(powerIds[i])->load(),"project state lost a layer power switch");
        require(restored->state.getRawParameterValue(amountIds[i])->load()==.71f,"power state restore changes an effect amount");
    }
    require(restored->state.getRawParameterValue("noiseOn")->load()==0&&restored->state.getRawParameterValue("pinkNoise")->load()==1,"muting Noise loses its selected noise colour");
    require(restored->state.getRawParameterValue("noisePitch")->load()==1,"new project loses the enabled Noise Pitch setting");
    auto prePitch=source->state.copyState();
    prePitch.removeChild(prePitch.getChildWithProperty("id","noisePitch"),nullptr);
    auto prePitchXml=prePitch.createXml();
    juce::MemoryBlock prePitchState;
    juce::AudioProcessor::copyXmlToBinary(*prePitchXml,prePitchState);
    restored->setStateInformation(prePitchState.getData(),int(prePitchState.getSize()));
    require(restored->state.getRawParameterValue("noisePitch")->load()==0,"0.7.2 project no longer preserves broadband noise");
    require(restored->state.getRawParameterValue("noiseOn")->load()==0&&restored->state.getRawParameterValue("pinkNoise")->load()==1,"0.7.2 migration changes Noise power or colour");
    auto old=source->state.copyState();
    for(int i=34;i<EgoNerveProcessor::parameterCount;++i)old.removeChild(old.getChildWithProperty("id",EgoNerveProcessor::parameterIds[std::size_t(i)]),nullptr);
    auto xml=old.createXml();juce::MemoryBlock legacy;juce::AudioProcessor::copyXmlToBinary(*xml,legacy);
    for(auto* id:powerIds)set(*restored,id,0);
    restored->setStateInformation(legacy.getData(),int(legacy.getSize()));
    for(auto* id:{"nerveOn","metalOn","scatterOn","memoryOn","noiseOn"})require(restored->state.getRawParameterValue(id)->load()==1,"0.7 project inherits an unrelated current power switch");
    require(restored->state.getRawParameterValue("pinkNoise")->load()==1&&restored->state.getRawParameterValue("whiteNoise")->load()==0,"0.7 Noise migration changes its colour selection");
    require(restored->state.getRawParameterValue("noiseLevel")->load()==.71f,"0.7 Noise migration changes its level");
    require(restored->state.getRawParameterValue("warpOn")->load()==0&&restored->state.getRawParameterValue("circuitOn")->load()==0,"old project enables new worn effects");
    require(restored->state.getRawParameterValue("warpRate")->load()==.35f&&restored->state.getRawParameterValue("circuitChaos")->load()==.5f,"old project loses usable worn-effect defaults");
    require(restored->state.getRawParameterValue("throatOn")->load()==0&&restored->state.getRawParameterValue("throat")->load()==0,"old project enables the new Throat effect");
    require(restored->state.getRawParameterValue("throatSize")->load()==.5f&&restored->state.getRawParameterValue("throatResonance")->load()==.4f,"old project loses usable Throat defaults");
    set(*restored,"freeze",1);set(*restored,"memoryOn",0);set(*restored,"noiseOn",0);
    require(restored->getTailLengthSeconds()==12,"a disabled Memory section still reports an infinite Hold tail");
    set(*restored,"memoryOn",1);require(std::isinf(restored->getTailLengthSeconds()),"enabled Memory Hold lost its infinite tail");
    set(*restored,"freeze",0);set(*restored,"noiseOn",1);require(restored->getTailLengthSeconds()==12,"input-gated Noise incorrectly reports an infinite tail");
    set(*restored,"noiseOn",0);require(restored->getTailLengthSeconds()==12,"muted Noise still reports an infinite tail");
    // Restoring or automating a parameter is not a user power click. Merely
    // opening an editor must not silently arm a noise colour in a saved state.
    source->setCurrentProgram(7);set(*source,"whiteNoise",0);set(*source,"pinkNoise",0);set(*source,"noiseOn",1);
    {
        auto stateEditor=std::unique_ptr<juce::AudioProcessorEditor>(source->createEditor());
        require(source->state.getRawParameterValue("whiteNoise")->load()==0&&source->state.getRawParameterValue("pinkNoise")->load()==0,"opening the editor mutates an unselected Noise colour");
        set(*source,"noiseOn",0);set(*source,"noiseOn",1);
        require(source->state.getRawParameterValue("whiteNoise")->load()==0&&source->state.getRawParameterValue("pinkNoise")->load()==0,"host Noise power automation is mistaken for a user colour-selection click");
    }
    std::cout<<"Layer power state, old-project migration, Noise colour retention and disabled tails OK\n";
}
juce::Component* namedChild(juce::Component& root,const juce::String& name){
    if(root.getName()==name)return &root;
    for(auto* child:root.getChildren())if(auto* result=namedChild(*child,name))return result;
    return nullptr;
}
void layerPowerEditorChecks(EgoNerveProcessor& processor,juce::AudioProcessorEditor& editor){
    juce::MemoryBlock original;processor.getStateInformation(original);
    const auto size=editor.getBounds();editor.setSize(960,720);
    require(editor.getWidth()==960&&editor.getHeight()==720,"minimum editor size request is ignored");
    processor.setCurrentProgram(7);for(auto* id:amountIds)set(processor,id,.71f);
    std::array<juce::Button*,8> layers{};
    const std::array<juce::String,8> names{"NERVE","METAL","SCATTER","MEMORY","NOISE","SCRAPE","OVERDRIVE","THROAT"};
    for(auto* child:editor.getChildren())if(auto* button=dynamic_cast<juce::Button*>(child))for(std::size_t i=0;i<names.size();++i)if(button->getButtonText()==names[i])layers[i]=button;
    for(auto* layer:layers)require(layer!=nullptr,"layer selection card is missing");
    std::array<bool,8> selection{};for(std::size_t i=0;i<layers.size();++i)selection[i]=layers[i]->getToggleState();
    for(std::size_t i=0;i<layers.size();++i){
        auto* power=dynamic_cast<juce::Button*>(namedChild(editor,"layer-power-"+juce::String(int(i))));
        require(power&&power->isVisible(),"explicit layer power button is missing");
        const auto bounds=editor.getLocalArea(power,power->getLocalBounds());
        require(editor.getLocalBounds().contains(bounds)&&power->getWidth()>=40&&power->getHeight()>=20,"layer power button is clipped at minimum editor size");
        int amountSliders=0;
        for(auto* child:layers[i]->getChildren())if(auto* amount=dynamic_cast<juce::Slider*>(child)){
            ++amountSliders;
            const auto sliderBounds=editor.getLocalArea(amount,amount->getLocalBounds());
            require(!sliderBounds.intersects(bounds)&&sliderBounds.getY()>=bounds.getBottom()+2,"sidebar Amount slider overlaps its ON/OFF button");
            require(amount->getWidth()==layers[i]->getWidth()-24,"sidebar Amount slider does not have its own full-width row");
        }
        require(amountSliders==1,"layer Amount slider is missing");
        const bool before=processor.state.getRawParameterValue(editorPowerIds[i])->load()>=.5f;
        power->setToggleState(!before,juce::sendNotificationSync);
        require((processor.state.getRawParameterValue(editorPowerIds[i])->load()>=.5f)==!before,"layer power button does not change the actual host parameter");
        require(processor.state.getRawParameterValue(editorAmountIds[i])->load()==.71f,"layer power button replaces the amount with a mute value");
        for(std::size_t k=0;k<layers.size();++k)require(layers[k]->getToggleState()==selection[k],"layer power click also changes the selected layer");
        power->setToggleState(before,juce::sendNotificationSync);
        require((processor.state.getRawParameterValue(editorPowerIds[i])->load()>=.5f)==before,"layer power button cannot restore its previous processing state");
    }
    // A 0.7 project could have both noise colours unselected. Its first power
    // click should arm White, leaving the remembered level untouched.
    set(processor,"noiseOn",0);set(processor,"whiteNoise",0);set(processor,"pinkNoise",0);
    auto* noisePower=dynamic_cast<juce::Button*>(namedChild(editor,"layer-power-4"));
    require(noisePower!=nullptr,"Noise master power button missing");noisePower->setToggleState(true,juce::sendNotificationSync);
    require(processor.state.getRawParameterValue("whiteNoise")->load()==1&&processor.state.getRawParameterValue("noiseLevel")->load()==.71f,"first Noise power click is silent or resets its remembered level");
    processor.setStateInformation(original.getData(),int(original.getSize()));editor.setBounds(size);
    std::cout<<"Eight visible sidebar ON/OFF buttons: host routing, retained amounts, selection isolation and minimum bounds OK\n";
}
}
int main(int argc,char** argv){std::cout.setf(std::ios::unitbuf);juce::ScopedJuceInitialiser_GUI initialize;try{
    if(argc==3&&juce::String(argv[1])=="--license-probe"){
        licenceProbe(juce::File(juce::String::fromUTF8(argv[2])));return 0;
    }
    if(argc>=3&&juce::String(argv[1])=="--snapshot"){
        auto processor=std::make_unique<EgoNerveProcessor>();
        if(argc>=5)processor->setCurrentProgram(std::stoi(argv[4]));
        auto editor=std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());editor->setVisible(true);
        if(argc>=4)dynamic_cast<EgoNerveEditor*>(editor.get())->selectTheme(std::stoi(argv[3]),false);
        if(argc>=6){
            const std::array<const char*,8> layerNames{"NERVE","METAL","SCATTER","MEMORY","NOISE","SCRAPE","OVERDRIVE","THROAT"};const int layer=juce::jlimit(0,7,std::stoi(argv[5]));
            for(auto* child:editor->getChildren())if(auto* button=dynamic_cast<juce::Button*>(child))if(button->getButtonText()==layerNames[std::size_t(layer)]&&button->onClick)button->onClick();
        }
        if(argc>=8){editor->setSize(std::stoi(argv[6]),std::stoi(argv[7]));require(editor->getWidth()==std::stoi(argv[6])&&editor->getHeight()==std::stoi(argv[7]),"snapshot editor size request is ignored");}
        // The preview graph is fed by the actual processor, never drawn from invented data.
        processor->prepareToPlay(48000,256);juce::AudioBuffer<float> previewAudio(2,256);juce::MidiBuffer previewMidi;
        for(int block=0;block<100;++block){
            for(int i=0;i<256;++i){const double t=double(block*256+i)/48000;
                const float sample=float(.12*std::sin(juce::MathConstants<double>::twoPi*60*t)+.08*std::sin(juce::MathConstants<double>::twoPi*660*t)+.025*std::sin(juce::MathConstants<double>::twoPi*2200*t));
                for(int ch=0;ch<2;++ch)previewAudio.setSample(ch,i,sample);
            }
            processor->processBlock(previewAudio,previewMidi);
        }
        for(int tick=0;tick<4;++tick){juce::Thread::sleep(35);juce::Timer::callPendingTimersSynchronously();}
        if(argc>=8)editor->setSize(std::stoi(argv[6]),std::stoi(argv[7]));
        auto image=editor->createComponentSnapshot(editor->getLocalBounds(),true,1.0f);
        juce::File target(juce::String::fromUTF8(argv[2]));target.deleteFile();auto stream=target.createOutputStream();
        require(stream!=nullptr&&juce::PNGImageFormat().writeImageToStream(image,*stream),"Editor PNG failed");
        std::cout<<"Rendered plugin editor component "<<image.getWidth()<<"x"<<image.getHeight()<<"\n";return 0;
    }
    for(double rate:{32000.0,48000.0,96000.0}){
        auto input=tone(rate,2),output=input;
        auto rack=std::make_unique<nerve::TextureRack>(rate);rack->process(input.data(),output.data(),input.size()/2);
        require(output==input,"rack init is not transparent");
        for(int mode=0;mode<4;++mode){
            nerve::RackParameters p;p.attack=.8f;p.tune=1000;
            if(mode==0)p.nerve=.8f;if(mode==1)p.metal=.8f;if(mode==2)p.scatter=.8f;if(mode==3){p.shadow=.8f;p.decay=2.5f;}
            rack->setParameters(p);rack->reset();rack->process(input.data(),output.data(),input.size()/2);
            double energy=0;for(std::size_t i=0;i<output.size();++i){const double d=double(output[i])-input[i];energy+=d*d;require(std::isfinite(output[i])&&std::abs(output[i])<6,"module output invalid");}
            require(std::sqrt(energy/output.size())>0.0001,"a module has no audible-size output");
            for(std::size_t i=0;i<output.size()/2;++i)require(output[2*i]==output[2*i+1],"module decorrelates identical mono channels");
            if(mode==3)require(rms(output,std::size_t(rate*1.1)*2)>.0003,"spectral shadow does not outlast the source");
        }
        nerve::RackParameters p;p.nerve=.5f;p.metal=.4f;p.scatter=.6f;p.shadow=.5f;p.sync=true;p.decay=2.2f;
        auto blocked=std::make_unique<nerve::TextureRack>(rate);rack->setParameters(p,147);blocked->setParameters(p,147);rack->reset();blocked->reset();
        std::vector<float> whole(input.size()),parts=input;
        rack->process(input.data(),whole.data(),input.size()/2);
        for(std::size_t i=0;i<input.size()/2;i+=131){const auto count=std::min<std::size_t>(131,input.size()/2-i);blocked->process(parts.data()+2*i,parts.data()+2*i,count);}
        require(whole==parts,"rack block/in-place invariance failed");
        p.mix=0;p.outputDb=0;rack->setParameters(p);rack->reset();rack->process(input.data(),output.data(),input.size()/2);
        p.mix=1;blocked->setParameters(p);blocked->reset();blocked->process(input.data(),parts.data(),input.size()/2);
        require(output==parts,"legacy Mix automation changes the fixed 100% processing");
        p.bypass=true;rack->setParameters(p);rack->reset();rack->process(input.data(),output.data(),input.size()/2);require(input==output,"bypass changes dry audio");
        nerve::RackParameters sourceMetal;sourceMetal.metal=1;sourceMetal.protect=0;sourceMetal.attack=0;sourceMetal.tune=770;
        auto transformMetal=[&](const std::vector<float>& source){
            auto effect=std::make_unique<nerve::TextureRack>(rate);effect->setParameters(sourceMetal);effect->reset();auto result=source;
            effect->process(source.data(),result.data(),source.size()/2);return result;
        };
        const auto first=tone(rate,1.3,661),second=tone(rate,1.3,917);auto sum=first;
        for(std::size_t i=0;i<sum.size();++i)sum[i]+=second[i];
        const auto processedFirst=transformMetal(first),processedSecond=transformMetal(second),processedSum=transformMetal(sum);
        double superpositionError=0;
        for(std::size_t i=0;i<sum.size();++i)superpositionError=std::max(superpositionError,std::abs(double(processedSum[i])-processedFirst[i]-processedSecond[i]));
        require(superpositionError<5e-6,"Metal excites an independent source instead of transforming the input");
        require(rms(processedFirst,std::size_t(rate*.85)*2)<1e-7,"Metal keeps playing a body after the input ends");
        std::vector<float> empty(first.size(),0);require(transformMetal(empty)==empty,"Metal produces audio without an input");
        sourceMetal.metal=.625f;sourceMetal.tune=440;sourceMetal.material=.25f;
        for(float protection:{0.f,1.f})for(double frequency:{6000.0,7000.0}){
            sourceMetal.protect=protection;const auto carrierInput=tone(rate,1,frequency),carrierOutput=transformMetal(carrierInput);
            double sine=0,cosine=0;const int begin=int(rate*.2),end=int(rate*.7);
            for(int i=begin;i<end;++i){const double angle=juce::MathConstants<double>::twoPi*frequency*i/rate;sine+=carrierOutput[std::size_t(2*i)]*std::sin(angle);cosine+=carrierOutput[std::size_t(2*i)]*std::cos(angle);}
            const double gain=2*std::hypot(sine,cosine)/((end-begin)*.16);
            require(gain>.65&&gain<.9,"Metal Amount creates a phase-cancellation notch in the source frequency");
        }
        std::cout<<rate<<" Hz: input-only Metal, superposition error "<<superpositionError<<", no body tail OK\n";
        std::cout<<rate<<" Hz: four modules, tails, mono, dry, block invariance OK\n";
    }
    serialRackChecks();layerPowerRackChecks();layerPowerProcessorChecks();layerPowerStateChecks();
    auto rack=std::make_unique<nerve::TextureRack>(48000);
    const auto& recordings=nerve::natural::library();
    for(int source=0;source<2;++source)for(double boundary:{1.0,2.0,4.0,8.0,16.0})for(int sample=0;sample<250;++sample){
        const double position=sample*123.75;
        require(std::abs(recordings.read(source,position,boundary*(1-1e-6))-recordings.read(source,position,boundary*(1+1e-6)))<1e-5f,"recording filter-level boundary creates a discontinuity");
    }
    std::cout<<"Recorded texture filter-level transitions continuous\n";
    auto lifeInput=tone(48000,3);
    auto renderLife=[&](nerve::RackParameters parameters,int blockSize){
        auto effect=std::make_unique<nerve::TextureRack>(48000);effect->setParameters(parameters,147);effect->reset();
        auto result=lifeInput;
        for(std::size_t offset=0;offset<lifeInput.size()/2;offset+=std::size_t(blockSize)){
            effect->setParameters(parameters,147);
            const auto count=std::min<std::size_t>(std::size_t(blockSize),lifeInput.size()/2-offset);
            effect->process(lifeInput.data()+2*offset,result.data()+2*offset,count);
        }
        return result;
    };
    nerve::RackParameters living;living.life=1;
    require(renderLife(living,131)==lifeInput,"Life alone changes the dry signal with all layers off");
    for(int layer=0;layer<4;++layer){
        nerve::RackParameters parameters;parameters.attack=.6f;parameters.tune=700;
        if(layer==0)parameters.nerve=.7f;if(layer==1)parameters.metal=.7f;if(layer==2)parameters.scatter=.7f;if(layer==3)parameters.shadow=.7f;
        const auto steady=renderLife(parameters,131);parameters.life=.9f;const auto moving=renderLife(parameters,131);
        double difference=0;
        for(std::size_t i=0;i<moving.size();++i){difference+=std::pow(double(moving[i])-steady[i],2);require(std::isfinite(moving[i])&&std::abs(moving[i])<6,"Life creates invalid module output");}
        require(std::sqrt(difference/moving.size())>1e-5,"Life does not affect an enabled layer");
        require(moving==renderLife(parameters,131),"Life reset is not deterministic");
    }
    living.nerve=.4f;living.metal=.5f;living.scatter=.6f;living.shadow=.4f;living.sync=true;
    require(renderLife(living,131)==renderLife(living,48000),"Life depends on host block size or parameter refresh frequency");
    auto legacyRack=nerve_rack_create(48000),extendedRack=nerve_rack_create(48000);
    require(legacyRack&&extendedRack,"C ABI rack construction failed");
    auto legacyValues=EgoNerveProcessor::presets[0].values;
    nerve_rack_set(legacyRack,legacyValues.data(),19,132);nerve_rack_set(extendedRack,legacyValues.data(),20,132);
    nerve_rack_reset(legacyRack);nerve_rack_reset(extendedRack);auto legacyAudio=lifeInput,extendedAudio=lifeInput;
    nerve_rack_process(legacyRack,lifeInput.data(),legacyAudio.data(),int(lifeInput.size()/2));
    nerve_rack_process(extendedRack,lifeInput.data(),extendedAudio.data(),int(lifeInput.size()/2));
    require(legacyAudio==extendedAudio&&legacyAudio!=lifeInput,"19-value C ABI changed or stopped applying parameters");
    nerve_rack_destroy(legacyRack);nerve_rack_destroy(extendedRack);
    std::cout<<"Life: four layers, dry identity, deterministic reset, block invariance and legacy C ABI OK\n";
    require(std::abs(nerve::scatterGrainSeconds(240,true,70)-60.0/70)<1e-8,"quarter-note grain is truncated at slow BPM");
    require(std::abs(nerve::scatterGrainSeconds(240,true,40)-1.5)<1e-8,"40 BPM grid length incorrect");
    auto left=tone(48000,1),leftOutput=left;for(std::size_t i=1;i<left.size();i+=2)left[i]=0;
    nerve::RackParameters leftParameters;leftParameters.nerve=leftParameters.metal=leftParameters.scatter=leftParameters.shadow=1;
    leftParameters.life=1;
    rack->setParameters(leftParameters);rack->reset();rack->process(left.data(),leftOutput.data(),left.size()/2);
    for(std::size_t i=1;i<leftOutput.size();i+=2)require(leftOutput[i]==0,"a silent channel receives texture from the other channel");
    std::cout<<"Slow tempo grid and hard-left channel isolation OK\n";
    nerve::RackParameters p;p.shadow=1;p.decay=3;rack->setParameters(p);rack->reset();
    auto capture=tone(48000,.8),output=capture;rack->process(capture.data(),output.data(),capture.size()/2);
    p.freeze=true;rack->setParameters(p);std::vector<float> silence(48000*2*3,0),held(silence.size());rack->process(silence.data(),held.data(),silence.size()/2);
    require(rms(held,48000*2*2)>.001,"hold loses its captured spectrum");
    p.freeze=false;p.decay=.25f;rack->setParameters(p);rack->process(silence.data(),held.data(),silence.size()/2);require(rms(held,48000*2*2)<.00001,"released hold does not fade");
    p.freeze=true;rack->setParameters(p);rack->reset();rack->process(silence.data(),held.data(),silence.size()/2);require(rms(held)==0,"empty hold creates sound");
    std::cout<<"Spectral hold, release and empty reset OK\n";
    std::mt19937 random(915);std::uniform_real_distribution<float> unit(0,1),noise(-.2f,.2f);
    std::array<float,256> block{},result{};
    for(int step=0;step<650;++step){
        for(auto& value:block)value=noise(random);
        p.nerve=unit(random);p.character=unit(random);p.focus=unit(random);p.metal=unit(random);p.tune=110+1690*unit(random);p.material=unit(random);
        p.scatter=unit(random);p.grainMs=25+215*unit(random);p.motion=unit(random);p.shadow=unit(random);p.decay=.25f+7.75f*unit(random);p.smear=unit(random);
        p.life=unit(random);
        p.outputDb=-6;p.freeze=step%110<40;p.sync=step%50<25;rack->setParameters(p,80+160*unit(random));rack->process(block.data(),result.data(),128);
        for(float value:result)require(std::isfinite(value)&&std::abs(value)<8,"rack automation is unbounded");
    }
    std::cout<<"650 randomized rack automation blocks OK\n";
    auto processor=std::make_unique<EgoNerveProcessor>();percentageFormatting(*processor);processor->setCurrentProgram(2);set(*processor,"freeze",1);set(*processor,"grain",173);set(*processor,"life",.72f);
    require(std::isinf(processor->getTailLengthSeconds()),"held spectrum must report an unlimited tail to the host");
    auto* fixedMix=processor->state.getParameter("mix");fixedMix->setValueNotifyingHost(0);
    require(fixedMix->getValue()==1&&!fixedMix->isAutomatable(),"Mix is not locked to 100%");fixedMix->setValueNotifyingHost(1);
    juce::MemoryBlock saved;processor->getStateInformation(saved);
    auto restored=std::make_unique<EgoNerveProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));
    require(std::isinf(restored->getTailLengthSeconds()),"restored Hold loses its unlimited host tail");
    set(*restored,"freeze",0);require(restored->getTailLengthSeconds()==12,"released spectrum keeps an unlimited host tail");set(*restored,"freeze",1);
    for(auto* id:EgoNerveProcessor::parameterIds)require(processor->state.getRawParameterValue(id)->load()==restored->state.getRawParameterValue(id)->load(),"state lost a parameter");
    auto legacyState=processor->state.copyState();legacyState.removeChild(legacyState.getChildWithProperty("id","life"),nullptr);legacyState.setProperty("program",2,nullptr);
    juce::MemoryBlock legacyData;auto legacyXml=legacyState.createXml();juce::AudioProcessor::copyXmlToBinary(*legacyXml,legacyData);
    restored->setStateInformation(legacyData.getData(),int(legacyData.getSize()));
    require(restored->state.getRawParameterValue("life")->load()==0,"old project inherits a previously enabled Life amount");
    require(restored->state.getRawParameterValue("grain")->load()==173&&restored->getCurrentProgram()==2,"Life migration changes legacy settings");
    auto oldState=processor->state.copyState();
    for(int i=19;i<EgoNerveProcessor::parameterCount;++i)oldState.removeChild(oldState.getChildWithProperty("id",EgoNerveProcessor::parameterIds[std::size_t(i)]),nullptr);
    auto oldXml=oldState.createXml();juce::MemoryBlock oldData;juce::AudioProcessor::copyXmlToBinary(*oldXml,oldData);
    restored->setCurrentProgram(16);restored->setStateInformation(oldData.getData(),int(oldData.getSize()));
    for(auto* id:{"noiseOn","scrapeOn","driveOn"})require(restored->state.getRawParameterValue(id)->load()==0,"old state inherits a new enabled effect");
    require(restored->state.getRawParameterValue("noiseLevel")->load()==.22f&&restored->state.getRawParameterValue("noiseFollow")->load()==1,"old state migration loses usable noise defaults");
    set(*restored,"freeze",0);set(*restored,"noiseOn",1);set(*restored,"whiteNoise",1);set(*restored,"noiseFollow",0);require(restored->getTailLengthSeconds()==12,"zero Follow re-enables an autonomous noise tail");
    set(*restored,"noiseOn",0);set(*restored,"freeze",0);require(restored->getTailLengthSeconds()==12,"noise off does not restore finite tail");
    processor->prepareToPlay(48000,512);juce::AudioBuffer<float> audio(2,4096);audio.clear();audio.setSample(0,64,.4f);audio.setSample(1,64,.4f);auto dry=audio;juce::MidiBuffer midi;
    processor->processBlockBypassed(audio,midi);for(int ch=0;ch<2;++ch)for(int i=0;i<audio.getNumSamples();++i)require(audio.getSample(ch,i)==dry.getSample(ch,i),"host bypass is not transparent");
    for(double rate:{32000.0,48000.0,96000.0}){
        auto switched=std::make_unique<EgoNerveProcessor>();switched->setCurrentProgram(7);set(*switched,"output",-24);
        switched->prepareToPlay(rate,64);juce::AudioBuffer<float> signal(2,64);
        auto processDcBlock=[&](bool hostBypass){
            for(int ch=0;ch<2;++ch)for(int i=0;i<64;++i)signal.setSample(ch,i,.25f);
            if(hostBypass)switched->processBlockBypassed(signal,midi);else switched->processBlock(signal,midi);
        };
        const int settle=int(std::ceil(rate*.4/64));
        for(int n=0;n<settle;++n)processDcBlock(false);
        const float attenuated=float(.25*std::pow(10.0,-24.0/20));
        require(std::abs(signal.getSample(0,63)-attenuated)<1e-6f,"bypass probe output trim not settled");
        float previousSample=signal.getSample(0,63);
        for(bool hostBypass:{true,false}){
            double maxStep=0;
            for(int n=0;n<settle;++n){
                processDcBlock(hostBypass);
                for(int i=0;i<64;++i){const float value=signal.getSample(0,i);maxStep=std::max(maxStep,double(std::abs(value-previousSample)));previousSample=value;}
            }
            require(maxStep<.0004,"host bypass transition clicks on a steady input");
            require(std::abs(previousSample-(hostBypass?.25f:attenuated))<1e-6f,"host bypass does not settle to the intended signal");
        }
        for(bool hostBypass:{true,false}){
            signal.clear();signal.setSample(0,0,std::numeric_limits<float>::quiet_NaN());
            signal.setSample(1,1,std::numeric_limits<float>::infinity());signal.setSample(0,2,-std::numeric_limits<float>::infinity());
            if(hostBypass)switched->processBlockBypassed(signal,midi);else switched->processBlock(signal,midi);
            for(int ch=0;ch<2;++ch)for(int i=0;i<64;++i)require(std::isfinite(signal.getSample(ch,i)),"host bypass crossfade reintroduces non-finite input");
            require(std::isfinite(switched->inputPeak.load())&&std::isfinite(switched->outputPeak.load()),"invalid input corrupts meters");
        }
    }
    std::cout<<"Host bypass transitions smooth in both directions at 32/48/96 kHz\n";
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
    require(processor->analysisUsers.load()==1,"editor did not start its spectrum analyser");
    layerPowerEditorChecks(*processor,*editor);
    processor->setCurrentProgram(7);
    for(int spectrumBlock=0;spectrumBlock<32;++spectrumBlock){
        for(int i=0;i<audio.getNumSamples();++i)for(int ch=0;ch<2;++ch)audio.setSample(ch,i,float(.16*std::sin(juce::MathConstants<double>::twoPi*1000*(spectrumBlock*audio.getNumSamples()+i)/48000.0)));
        processor->processBlock(audio,midi);
    }
    float spectrumMaximum=-96;int maximumBin=0;
    for(int i=0;i<EgoNerveProcessor::spectrumBins;++i){const auto value=processor->spectrumIn[std::size_t(i)].load();require(std::isfinite(value)&&value>=-96&&value<=12,"invalid spectrum bin");if(value>spectrumMaximum){spectrumMaximum=value;maximumBin=i;}}
    const double measuredHz=20*std::pow(1000.0,double(maximumBin)/(EgoNerveProcessor::spectrumBins-1));
    require(spectrumMaximum> -30&&measuredHz>900&&measuredHz<1100,"spectrum does not reflect the actual 1kHz input");
    require(editor&&editor->getWidth()>=960&&editor->getHeight()>=680,"editor initial size invalid");
    auto* themed=dynamic_cast<EgoNerveEditor*>(editor.get());require(themed!=nullptr,"custom theme editor missing");
    juce::MemoryBlock beforeTheme,afterTheme;processor->getStateInformation(beforeTheme);
    for(int i=0;i<nerveui::themeCount();++i){themed->selectTheme(i);require(themed->currentTheme()==i,"theme selection failed");}
    processor->getStateInformation(afterTheme);require(beforeTheme==afterTheme,"colour theme changes audio parameters");
    if(juce::SystemStats::getEnvironmentVariable("EGO_NERVE_OFFLINE_TEST",{})=="1"){
        const int savedTheme=nerveui::savedTheme();themed->selectTheme(2,true);require(nerveui::savedTheme()==2,"theme was not saved");nerveui::saveTheme(savedTheme);
    }
    auto* modals=juce::ModalComponentManager::getInstance();const int modalBaseline=modals->getNumModalComponents();
    juce::TextButton* activation=nullptr;
    juce::TextButton* randomize=nullptr;
    for(auto* child:editor->getChildren())if(auto* button=dynamic_cast<juce::TextButton*>(child)){
        if(button->getButtonText()=="LICENSE")activation=button;
        if(button->getButtonText()=="RANDOM")randomize=button;
    }
    require(randomize&&randomize->onClick,"random preset button is missing");
    set(*processor,"output",-7);
    randomize->onClick();
    juce::MemoryBlock firstRandom;
    processor->getStateInformation(firstRandom);
    randomize->onClick();
    juce::MemoryBlock secondRandom;
    processor->getStateInformation(secondRandom);
    require(processor->isRandomPreset()&&firstRandom!=secondRandom,"random preset repeats its settings");
    require(processor->state.getRawParameterValue("output")->load()==-7,"random preset changes the output trim");
    restored->setStateInformation(secondRandom.getData(),int(secondRandom.getSize()));
    require(restored->isRandomPreset()&&restored->state.getRawParameterValue("output")->load()==-7,"project loses random preset or output trim");
    for(auto* id:EgoNerveProcessor::parameterIds)require(processor->state.getRawParameterValue(id)->load()==restored->state.getRawParameterValue(id)->load(),"random preset loses a parameter on reload");
    processor->setCurrentProgram(7);
    require(!processor->isRandomPreset()&&processor->state.getRawParameterValue("output")->load()==0,"factory preset fails to restore unity output");
    require(activation&&activation->onClick,"activation button is missing");
    require(activation->getBottom()>editor->getHeight()-30&&activation->getX()>editor->getWidth()-200,"license button is outside the footer");
    activation->onClick();require(modals->getNumModalComponents()==modalBaseline+1,"activation did not open exactly one modal");
    activation->onClick();require(modals->getNumModalComponents()==modalBaseline+1,"activation opens duplicate dialogs");
    editor.reset();require(processor->analysisUsers.load()==0,"spectrum analyser runs without an editor");require(modals->getNumModalComponents()==modalBaseline,"activation dialog survives editor destruction");
    std::cout<<"Activation dialog has one owner and closes with its editor\n";
    std::cout<<"Processor state, host bypass, editor construction OK\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}return 0;}
