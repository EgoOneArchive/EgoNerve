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
}
int main(int argc,char** argv){std::cout.setf(std::ios::unitbuf);juce::ScopedJuceInitialiser_GUI initialize;try{
    if(argc>=3&&juce::String(argv[1])=="--snapshot"){
        auto processor=std::make_unique<EgoNerveProcessor>();
        auto editor=std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());editor->setVisible(true);
        if(argc>=4)dynamic_cast<EgoNerveEditor*>(editor.get())->selectTheme(std::stoi(argv[3]),false);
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
        std::cout<<rate<<" Hz: four modules, tails, mono, dry, block invariance OK\n";
    }
    auto rack=std::make_unique<nerve::TextureRack>(48000);
    const auto& recordings=nerve::natural::library();
    for(int source=0;source<2;++source)for(double boundary:{1.0,2.0,4.0,8.0,16.0})for(int sample=0;sample<250;++sample){
        const double position=sample*123.75;
        require(std::abs(recordings.read(source,position,boundary*(1-1e-6))-recordings.read(source,position,boundary*(1+1e-6)))<1e-5f,"recording filter-level boundary creates a discontinuity");
    }
    std::cout<<"Recorded texture filter-level transitions continuous\n";
    require(std::abs(nerve::scatterGrainSeconds(240,true,70)-60.0/70)<1e-8,"quarter-note grain is truncated at slow BPM");
    require(std::abs(nerve::scatterGrainSeconds(240,true,40)-1.5)<1e-8,"40 BPM grid length incorrect");
    auto left=tone(48000,1),leftOutput=left;for(std::size_t i=1;i<left.size();i+=2)left[i]=0;
    nerve::RackParameters leftParameters;leftParameters.nerve=leftParameters.metal=leftParameters.scatter=leftParameters.shadow=1;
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
        p.outputDb=-6;p.freeze=step%110<40;p.sync=step%50<25;rack->setParameters(p,80+160*unit(random));rack->process(block.data(),result.data(),128);
        for(float value:result)require(std::isfinite(value)&&std::abs(value)<8,"rack automation is unbounded");
    }
    std::cout<<"650 randomized rack automation blocks OK\n";
    auto processor=std::make_unique<EgoNerveProcessor>();processor->setCurrentProgram(2);set(*processor,"freeze",1);set(*processor,"grain",173);
    require(std::isinf(processor->getTailLengthSeconds()),"held spectrum must report an unlimited tail to the host");
    auto* fixedMix=processor->state.getParameter("mix");fixedMix->setValueNotifyingHost(0);
    require(fixedMix->getValue()==1&&!fixedMix->isAutomatable(),"Mix is not locked to 100%");fixedMix->setValueNotifyingHost(1);
    juce::MemoryBlock saved;processor->getStateInformation(saved);
    auto restored=std::make_unique<EgoNerveProcessor>();restored->setStateInformation(saved.getData(),int(saved.getSize()));
    require(std::isinf(restored->getTailLengthSeconds()),"restored Hold loses its unlimited host tail");
    set(*restored,"freeze",0);require(restored->getTailLengthSeconds()==12,"released spectrum keeps an unlimited host tail");set(*restored,"freeze",1);
    for(auto* id:EgoNerveProcessor::parameterIds)require(processor->state.getRawParameterValue(id)->load()==restored->state.getRawParameterValue(id)->load(),"state lost a parameter");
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
    require(editor&&editor->getWidth()>=960&&editor->getHeight()>=680,"editor initial size invalid");
    auto* themed=dynamic_cast<EgoNerveEditor*>(editor.get());require(themed!=nullptr,"custom theme editor missing");
    juce::MemoryBlock beforeTheme,afterTheme;processor->getStateInformation(beforeTheme);
    for(int i=0;i<nerveui::themeCount();++i){themed->selectTheme(i);require(themed->currentTheme()==i,"theme selection failed");}
    processor->getStateInformation(afterTheme);require(beforeTheme==afterTheme,"colour theme changes audio parameters");
    if(juce::SystemStats::getEnvironmentVariable("EGO_NERVE_OFFLINE_TEST",{})=="1"){
        const int savedTheme=nerveui::savedTheme();themed->selectTheme(2,true);require(nerveui::savedTheme()==2,"theme was not saved");nerveui::saveTheme(savedTheme);
    }
    std::cout<<"Processor state, host bypass, editor construction OK\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}return 0;}
