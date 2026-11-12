#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
std::unique_ptr<juce::AudioPluginInstance> load(const juce::String& path){
    juce::VST3PluginFormat format;juce::OwnedArray<juce::PluginDescription> descriptions;format.findAllTypesForFile(descriptions,path);
    require(!descriptions.isEmpty(),"VST3 scan failed");juce::String error;
    auto plugin=format.createInstanceFromDescription(*descriptions[0],48000,256,error);
    if(!plugin)throw std::runtime_error(error.toStdString());
    plugin->setPlayConfigDetails(2,2,48000,256);return plugin;
}
void write(const juce::File& target,const juce::AudioBuffer<float>& audio,double rate){
    auto temporary=target.getSiblingFile(target.getFileName()+".partial.wav");temporary.deleteFile();
    std::unique_ptr<juce::OutputStream> stream=temporary.createOutputStream();require(stream!=nullptr,"Cannot create WAV");
    auto options=juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2).withBitsPerSample(32)
        .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer=juce::WavAudioFormat().createWriterFor(stream,options);require(writer!=nullptr,"Cannot create WAV writer");
    require(writer->writeFromAudioSampleBuffer(audio,0,audio.getNumSamples()),"WAV write failed");writer.reset();require(temporary.replaceFileIn(target),"Cannot replace WAV");
}
void runRender(juce::AudioPluginInstance& plugin,const juce::File& input,const juce::File& output,int program,double tail,const juce::StringArray& overrides){
    juce::AudioFormatManager formats;formats.registerBasicFormats();auto reader=std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(input));
    require(reader!=nullptr,"Cannot read source WAV");const double rate=reader->sampleRate;
    const int frames=int(reader->lengthInSamples)+int(tail*rate);juce::AudioBuffer<float> audio(2,frames);audio.clear();reader->read(&audio,0,int(reader->lengthInSamples),0,true,true);
    plugin.setCurrentProgram(program);
    for(const auto& assignment:overrides){
        const auto name=assignment.upToFirstOccurrenceOf("=",false,false),value=assignment.fromFirstOccurrenceOf("=",false,false);bool found=false;
        for(auto* parameter:plugin.getParameters())if(parameter->getName(64).equalsIgnoreCase(name)){parameter->setValueNotifyingHost(parameter->getValueForText(value));found=true;break;}
        require(found,"Unknown parameter override");
    }
    plugin.setPlayConfigDetails(2,2,rate,256);plugin.prepareToPlay(rate,256);
    juce::MidiBuffer midi;for(int start=0;start<frames;start+=256){juce::AudioBuffer<float> view(audio.getArrayOfWritePointers(),2,start,std::min(256,frames-start));plugin.processBlock(view,midi);}
    for(int ch=0;ch<2;++ch)for(int i=0;i<frames;++i)require(std::isfinite(audio.getSample(ch,i)),"VST3 render contains non-finite audio");
    write(output,audio,rate);std::cout<<"Rendered VST3 program "<<program<<", "<<frames<<" frames\n";
}
void verify(juce::AudioPluginInstance& plugin){
    require(plugin.getName()=="EgoNerve","Unexpected plugin identity");require(plugin.getNumPrograms()==8,"Factory programs missing");
    require(plugin.getTotalNumInputChannels()==2&&plugin.getTotalNumOutputChannels()==2,"Stereo bus mismatch");
    for(int program=0;program<8;++program){
        plugin.setCurrentProgram(program);plugin.prepareToPlay(48000,256);
        juce::AudioBuffer<float> buffer(2,256);juce::MidiBuffer midi;double difference=0,peak=0;
        // VST3 controller changes arrive at the audio processor in process().
        // Let the documented smoothing settle before testing a static program.
        for(int block=0;block<90;++block){buffer.clear();plugin.processBlock(buffer,midi);}
        for(int block=0;block<220;++block){
            std::array<float,256> dry{};
            for(int i=0;i<256;++i){const int index=block*256+i;dry[std::size_t(i)]=index<24000?float(.16*std::sin(juce::MathConstants<double>::twoPi*1000*index/48000.0)):0;for(int ch=0;ch<2;++ch)buffer.setSample(ch,i,dry[std::size_t(i)]);}
            plugin.processBlock(buffer,midi);
            for(int i=0;i<256;++i){const double value=buffer.getSample(0,i);require(std::isfinite(value)&&std::abs(value)<8,"Unbounded VST3 output");difference+=std::abs(value-dry[std::size_t(i)]);peak=std::max(peak,std::abs(value));}
        }
        if(program==7)require(difference<.00001,"VST3 Init program is not transparent");else require(difference>.1,"Factory program has no effect");
        std::cout<<program<<" "<<plugin.getProgramName(program)<<": finite, peak "<<peak<<"\n";
    }
    plugin.setCurrentProgram(2);juce::MemoryBlock state;plugin.getStateInformation(state);plugin.setCurrentProgram(7);plugin.setStateInformation(state.getData(),int(state.getSize()));
    require(plugin.getCurrentProgram()==2,"VST3 state lost factory selection");
    plugin.prepareToPlay(48000,256);juce::AudioBuffer<float> bypass(2,256);juce::MidiBuffer midi;
    for(int i=0;i<256;++i)for(int ch=0;ch<2;++ch)bypass.setSample(ch,i,float(.1*std::sin(i*.12)));
    auto original=bypass;plugin.processBlockBypassed(bypass,midi);
    for(int i=0;i<256;++i)for(int ch=0;ch<2;++ch)require(std::abs(bypass.getSample(ch,i)-original.getSample(ch,i))<.000001,"VST3 host bypass changes audio");
    std::cout<<"VST3 state and host bypass verified\n";
}
}
int main(int argc,char** argv){juce::ScopedJuceInitialiser_GUI initialize;try{
    require(argc>=3,"Use --verify <VST3> or --render <VST3> <input> <output> <program> [tail]");
    const juce::String command(argv[1]);auto plugin=load(juce::String::fromUTF8(argv[2]));
    if(command=="--verify")verify(*plugin);
    else if(command=="--render"){
        require(argc>=6,"Render arguments missing");juce::StringArray overrides;for(int i=7;i<argc;++i)overrides.add(juce::String::fromUTF8(argv[i]));
        runRender(*plugin,juce::File(juce::String::fromUTF8(argv[3])),juce::File(juce::String::fromUTF8(argv[4])),std::stoi(argv[5]),argc>=7?std::stod(argv[6]):3,overrides);
    }else throw std::runtime_error("Unknown command");
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}return 0;}
