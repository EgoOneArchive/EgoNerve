#include "NaturalRecordings.h"
#include "RecordedAudio.h"
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <stdexcept>

namespace nerve::natural {
Library::Library(){
    const std::array<const char*,2> data{RecordedAudio::metal_bowl_wav,RecordedAudio::glass_jar_wav};
    const std::array<int,2> sizes{RecordedAudio::metal_bowl_wavSize,RecordedAudio::glass_jar_wavSize};
    for(int source=0;source<2;++source){
        juce::WavAudioFormat format;
        auto reader=std::unique_ptr<juce::AudioFormatReader>(format.createReaderFor(new juce::MemoryInputStream(data[std::size_t(source)],std::size_t(sizes[std::size_t(source)]),false),true));
        if(!reader||reader->sampleRate!=48000||reader->lengthInSamples<100)throw std::runtime_error("Embedded recording is invalid");
        juce::AudioBuffer<float> audio(1,int(reader->lengthInSamples));reader->read(&audio,0,audio.getNumSamples(),0,true,false);
        auto& levels=samples[std::size_t(source)];levels[0].assign(audio.getReadPointer(0),audio.getReadPointer(0)+audio.getNumSamples());
        for(std::size_t level=1;level<levels.size();++level){
            levels[level]=levels[0];const float cutoff=float(10000/std::pow(2.0,double(level)));
            juce::dsp::IIR::Filter<float> first,second;
            first.coefficients=juce::dsp::IIR::Coefficients<float>::makeLowPass(48000,cutoff,.5411961f);
            second.coefficients=juce::dsp::IIR::Coefficients<float>::makeLowPass(48000,cutoff,1.306563f);
            for(auto& value:levels[level])value=second.processSample(first.processSample(value));
        }
        auto& curve=envelope[std::size_t(source)];
        for(std::size_t i=0;i<curve.size();++i){
            const auto begin=i*levels[0].size()/curve.size(),end=(i+1)*levels[0].size()/curve.size();
            for(auto sample=begin;sample<end;++sample)curve[i]=std::max(curve[i],std::abs(levels[0][sample]));
        }
    }
}
float Library::read(int source,double position,double step) const{
    const double level=std::clamp(std::log2(std::max(1.0,step)),0.0,5.0);
    const auto lower=std::size_t(std::floor(level)),upper=std::min<std::size_t>(5,lower+1);
    const auto& a=samples[std::size_t(source)][lower];const auto& b=samples[std::size_t(source)][upper];
    position=std::fmod(position,double(a.size()));if(position<0)position+=a.size();
    const auto first=std::size_t(position),second=(first+1)%a.size();const double fraction=position-first;
    const double low=a[first]*(1-fraction)+a[second]*fraction,high=b[first]*(1-fraction)+b[second]*fraction;
    // Continuous filter-level blend avoids phase/amplitude steps during Tune automation.
    return float(low+(level-lower)*(high-low));
}
const Library& library(){static const Library value;return value;}
}
