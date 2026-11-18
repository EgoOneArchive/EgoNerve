#include "LicenseClock.h"
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}}
int main(int argc,char** argv){try{
    using egonerve::ClockPolicy;using egonerve::ClockCheckpoint;
    if(argc==5&&juce::String(argv[1])=="--checkpoint-merge"){
        ClockCheckpoint checkpoint(juce::File(juce::String::fromUTF8(argv[2])),juce::String::fromUTF8(argv[3]));juce::int64 floor=0;
        return checkpoint.mergeAndSave(juce::String(argv[4]).getLargeIntValue(),floor)==ClockCheckpoint::Result::ok?0:1;
    }
    constexpr juce::int64 utc=1800000000,start=100000;
    ClockPolicy policy;
    {
        ClockPolicy concurrent;check(concurrent.authorize("stable",utc,utc+3600,utc,start,utc),"concurrency fixture refused");
        std::atomic<bool> done{false};std::atomic<int> falseDenials{0};
        std::thread reader([&]{while(!done.load())if(!concurrent.allowed(utc,start))++falseDenials;});
        for(int i=0;i<100000;++i)check(concurrent.authorize("stable",utc,utc+3600,utc,start,utc),"concurrent valid refresh refused");
        done=true;reader.join();check(falseDenials.load()==0,"worker refresh transiently disables audio access");
    }
    check(!policy.authorize("a",utc,utc+3600,utc,start,0),"missing checkpoint authorizes cache");
    check(policy.authorize("a",utc,utc+3600,utc,start,utc),"valid cached grant refused");
    check(policy.allowed(utc,start)&&policy.allowed(utc-120,start+120000),"small wall rollback unexpectedly refused");
    check(policy.trustedNow(utc-120,start+120000)>=utc+120,"monotonic clock stalled after wall rollback");
    check(!policy.allowed(utc-301,start+121000),"large wall rollback accepted");
    check(!policy.allowed(utc,start+3600000),"frozen wall time extends grant past monotonic expiry");
    check(!policy.authorize("a",utc,utc+3600,utc,start+3600001,utc),"same signed grant resets its expired deadline");
    check(!policy.authorize("a",utc,utc+3600,utc,start+3600002,utc),"retry after failed authorization forgets clock history");
    ClockPolicy repeated;check(repeated.authorize("a",utc,utc+3600,utc,start,utc),"repeat fixture refused");
    for(int sec=1;sec<=300;++sec)check(repeated.authorize("a",utc,utc+3600,utc,start+sec*1000,utc),"repeat grant failed early");
    check(!repeated.allowed(utc+3300,start+3600000),"repeated grant extended monotonic expiry");
    ClockPolicy renewal;check(renewal.authorize("a",utc,utc+3600,utc,start,utc),"renewal fixture refused");
    check(renewal.authorize("b",utc+1800,utc+5400,utc+1800,start+1800000,utc+1800),"new signed renewal refused");
    check(renewal.allowed(utc+4000,start+4000000)&&!renewal.allowed(utc+5400,start+5400000),"renewal bounds incorrect");
    ClockPolicy advanced;check(advanced.authorize("a",utc,utc+3600,utc,start,utc),"advance fixture refused");
    check(advanced.allowed(utc+3500,start+1000),"valid forward wall advance refused");
    check(advanced.authorize("a",utc,utc+3600,utc+3500,start+1000,utc),"worker forward-clock observation refused");
    check(!advanced.allowed(utc+3500,start+101000),"forward wall jump did not shorten monotonic deadline");
    ClockPolicy future;check(!future.authorize("a",utc+301,utc+3900,utc,start,utc),"future issue beyond tolerance accepted");
    check(future.authorize("a",utc+300,utc+3900,utc,start,utc),"five-minute future issue tolerance refused");
    ClockPolicy poisoned;check(!poisoned.authorize("a",utc,utc+3600,utc,start,utc+10000),"future checkpoint not rejected");
    ClockPolicy recovered;check(recovered.authorize("a",utc,utc+3600,utc,start,utc),"recovery fixture refused");
    check(!recovered.allowed(utc+10000,start+1000),"future wall beyond expiry accepted");
    check(recovered.resetFromOnline(utc+2,start+2000)&&recovered.authorize("b",utc+2,utc+3602,utc+2,start+2000,utc+2),"fresh online recovery from memory highwater refused");
    auto directory=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("EgoNerve-clock-tests","",false);
    check(directory.createDirectory(),"temporary clock directory unavailable");
    struct Cleanup {juce::File directory;~Cleanup(){directory.deleteRecursively();}} cleanup{directory};
    const auto file=directory.getChildFile("clock.dat");ClockCheckpoint checkpoint(file,"test-device-A");juce::int64 floor=0;
    check(checkpoint.load(floor)==ClockCheckpoint::Result::missing&&floor==0,"missing checkpoint result incorrect");
    check(checkpoint.mergeAndSave(utc,floor)==ClockCheckpoint::Result::missing,"normal merge creates missing checkpoint");
    check(checkpoint.setFromOnline(utc,floor)==ClockCheckpoint::Result::ok&&floor==utc,"online checkpoint install failed");
    check(checkpoint.load(floor)==ClockCheckpoint::Result::ok&&floor==utc,"DPAPI roundtrip failed");
    check(checkpoint.mergeAndSave(utc+600,floor)==ClockCheckpoint::Result::ok&&floor==utc+600,"checkpoint advance failed");
    check(checkpoint.mergeAndSave(utc-600,floor)==ClockCheckpoint::Result::ok&&floor==utc+600,"checkpoint merge lowered highwater");
    juce::ChildProcess first,second;const auto executable=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getFullPathName();
    check(first.start(juce::StringArray{executable,"--checkpoint-merge",file.getFullPathName(),"test-device-A",juce::String(utc+700)}),"first checkpoint child failed to start");
    check(second.start(juce::StringArray{executable,"--checkpoint-merge",file.getFullPathName(),"test-device-A",juce::String(utc+800)}),"second checkpoint child failed to start");
    check(first.waitForProcessToFinish(5000)&&second.waitForProcessToFinish(5000)&&first.getExitCode()==0&&second.getExitCode()==0,"concurrent checkpoint merge failed");
    check(checkpoint.load(floor)==ClockCheckpoint::Result::ok&&floor==utc+800,"cross-process checkpoint merge lost maximum");
    ClockCheckpoint other(file,"test-device-B");check(other.load(floor)==ClockCheckpoint::Result::invalid,"wrong device checkpoint accepted");
    juce::MemoryBlock sealed;check(file.loadFileAsData(sealed),"checkpoint read for tamper failed");
    static_cast<unsigned char*>(sealed.getData())[sealed.getSize()/2]^=1;check(file.replaceWithData(sealed.getData(),sealed.getSize()),"checkpoint tamper fixture failed");
    check(checkpoint.load(floor)==ClockCheckpoint::Result::invalid,"tampered DPAPI checkpoint accepted");
    check(checkpoint.mergeAndSave(utc+900,floor)==ClockCheckpoint::Result::invalid,"normal merge repairs tampered checkpoint");
    check(checkpoint.setFromOnline(utc+1,floor)==ClockCheckpoint::Result::ok&&floor==utc+1,"online recovery from tampering failed");
    check(checkpoint.mergeAndSave(utc+10000,floor)==ClockCheckpoint::Result::ok,"future poisoning fixture failed");
    check(checkpoint.setFromOnline(utc+2,floor)==ClockCheckpoint::Result::ok&&floor==utc+2,"online recovery from future checkpoint failed");
    check(file.replaceWithText(juce::String::repeatedString("x",4097)),"oversized checkpoint fixture failed");
    check(checkpoint.load(floor)==ClockCheckpoint::Result::invalid,"oversized checkpoint accepted");
    std::cout<<"Clock policy: rollback, fixed monotonic expiry, repeated grants, renewal, forward highwater and future issue bounds passed\n";
    std::cout<<"DPAPI checkpoint: missing/tamper/device/merge/max/online recovery/size checks passed in isolated temp directory\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
