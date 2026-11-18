#pragma once
#include <juce_cryptography/juce_cryptography.h>
#include "LicensePublic.h"
#include "LicenseClock.h"

namespace egonerve {
// Disk, RSA and HTTP work never run from processBlock. The audio thread reads
// only the signed expiry and the clock; project state contains no entitlement.
class License final : private juce::Thread {
public:
    static juce::String machineId() {
        juce::String raw;
       #if JUCE_WINDOWS
        raw=juce::WindowsRegistry::getValue("HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Cryptography\\MachineGuid",{},juce::WindowsRegistry::WoW64_64bit);
       #endif
        if(raw.isEmpty())raw=juce::SystemStats::getUniqueDeviceID();
        return raw.isEmpty()?juce::String():juce::SHA256(raw.toRawUTF8(),raw.getNumBytesAsUTF8()).toHexString().substring(0,32).toUpperCase();
    }
    static juce::File directory(){return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("EgoNerve");}
    static bool verify(const juce::String& document,const juce::String& hwid,juce::int64 now,juce::int64& expiry){
        return verifyFor(document,hwid,now,expiry,"egonerve",licensePublicKey);
    }
    static bool verifyFor(const juce::String& document,const juce::String& hwid,juce::int64 now,juce::int64& expiry,const juce::String& product,const juce::String& pub){
        expiry=0;
        if(document.length()>8192||hwid.length()!=32)return false;
        auto envelope=juce::JSON::parse(document);
        if(!envelope.isObject()||!envelope["payload"].isString()||!envelope["signature"].isString())return false;
        juce::MemoryOutputStream bodyStream,sigStream;
        if(!juce::Base64::convertFromBase64(bodyStream,envelope["payload"].toString())||!juce::Base64::convertFromBase64(sigStream,envelope["signature"].toString()))return false;
        const auto& body=bodyStream.getMemoryBlock();const auto& sig=sigStream.getMemoryBlock();
        if(sig.getSize()!=256||body.getSize()>4096||body.getSize()==0)return false;
        juce::BigInteger value,modulus;
        value.parseString(juce::String::toHexString(sig.getData(),int(sig.getSize()),0),16);
        modulus.parseString(pub.fromFirstOccurrenceOf(",",false,false),16);
        if(modulus.getHighestBit()!=2047||value.isZero()||value>=modulus)return false;
        juce::RSAKey key(pub);if(!key.applyToValue(value))return false;
        juce::String expected="1";for(int i=0;i<202;++i)expected+="ff";
        expected+="003031300d060960864801650304020105000420"+juce::SHA256(body).toHexString();
        if(value.toString(16)!=expected)return false;
        auto claims=juce::JSON::parse(body.toString());
        if(!claims.isObject()||!(claims["exp"].isInt64()||claims["exp"].isInt())||!(claims["iat"].isInt64()||claims["iat"].isInt()))return false;
        const auto exp=juce::int64(claims["exp"]),issued=juce::int64(claims["iat"]);
        if(claims["product"].toString()!=product||claims["edition"].toString()!="full"||claims["hwid"].toString()!=hwid
            ||issued<=0||issued>now+300||exp<=now||exp<=issued||exp-issued>30*86400)return false;
        expiry=exp;return true;
    }
    License():Thread("EgoNerve licence"),device(machineId()),checkpoint(directory().getChildFile("clock.dat"),device) {
        check(readBounded(directory().getChildFile("license.json"),8192));startThread();
    }
    ~License() override {
        signalThreadShouldExit();{const juce::ScopedLock guard(lock);if(active)active->cancel();}
        notify();
        if(stopThread(12000)){
            juce::int64 floor=0;const auto trusted=clock.trustedNow(juce::Time::currentTimeMillis()/1000,steadyNow());
            if(trusted>0)checkpoint.mergeAndSave(trusted,floor);
        }
    }
    bool allowed() const {return clock.allowed(juce::Time::currentTimeMillis()/1000,steadyNow());}
    juce::String status() const {const juce::ScopedLock guard(lock);return allowed()?message:(message=="Licensed / device bound"?"Sign in to activate EgoNerve":message);}
    void activate(juce::String key){
        key=key.trim();const juce::ScopedLock guard(lock);
        if(key.isEmpty()||key.length()>128){message="Enter your EgoNerve licence key";return;}
        pending=key;message="Checking licence...";notify();
    }
    static juce::String version(){
       #ifdef JucePlugin_VersionString
        return JucePlugin_VersionString;
       #else
        return "0.0.0";
       #endif
    }
private:
    static juce::String readBounded(const juce::File& file,juce::int64 limit){return file.getSize()<=limit?file.loadFileAsString():juce::String();}
    const juce::String device,session=juce::Uuid().toString().removeCharacters("-");
    ClockPolicy clock;
    ClockCheckpoint checkpoint;
    juce::int64 lastCheckpointSave=0;
    bool serverRefused=false;
    juce::CriticalSection lock;
    juce::WebInputStream* active=nullptr;
    juce::String pending,message="Sign in to activate EgoNerve";
    static juce::int64 steadyNow(){return juce::int64(juce::Time::getMillisecondCounterHiRes());}
    static juce::int64 issuedAt(const juce::String& document){
        juce::MemoryOutputStream body;
        if(!juce::Base64::convertFromBase64(body,juce::JSON::parse(document)["payload"].toString()))return 0;
        return juce::int64(juce::JSON::parse(body.toUTF8())["iat"]);
    }
    void check(const juce::String& document){
        juce::int64 expiry=0,floor=0;
        const auto wall=juce::Time::currentTimeMillis()/1000,steady=steadyNow();
        if(serverRefused||!verify(document,device,wall,expiry)){clock.revoke();return;}
        if(checkpoint.load(floor)!=ClockCheckpoint::Result::ok){
            clock.revoke();const juce::ScopedLock guard(lock);message="Connect once to refresh activation";return;
        }
        const auto fingerprint=juce::SHA256(document.toRawUTF8(),std::size_t(document.getNumBytesAsUTF8())).toHexString();
        if(!clock.authorize(fingerprint,issuedAt(document),expiry,wall,steady,floor)){
            const juce::ScopedLock guard(lock);message="Check your computer date, then reconnect";return;
        }
        if(lastCheckpointSave==0||steady-lastCheckpointSave>=60000){
            if(checkpoint.mergeAndSave(clock.trustedNow(wall,steady),floor)!=ClockCheckpoint::Result::ok){
                clock.revoke();const juce::ScopedLock guard(lock);message="Connect once to refresh activation";return;
            }
            lastCheckpointSave=steady;
        }
        const juce::ScopedLock guard(lock);message="Licensed / device bound";
    }
    void run() override {
        juce::int64 nextRenewal=0;
        while(!threadShouldExit()){
            check(readBounded(directory().getChildFile("license.json"),8192));
            juce::String key;{const juce::ScopedLock guard(lock);key=pending;pending.clear();}
            if(key.isEmpty()&&steadyNow()>=nextRenewal){
                key=readBounded(directory().getChildFile("activation.txt"),128).trim();nextRenewal=steadyNow()+120000;
            }
            if(key.isNotEmpty()){
                auto* object=new juce::DynamicObject();object->setProperty("key",key);object->setProperty("hwid",device);
                object->setProperty("product","egonerve");object->setProperty("source","plugin");object->setProperty("session",session);object->setProperty("version",version());
                auto url=juce::URL("https://ego-one.ru/api/v1/plugin/activate").withPOSTData(juce::JSON::toString(juce::var(object)));
                juce::WebInputStream stream(url,true);
                stream.withExtraHeaders("Content-Type: application/json\r\n").withConnectionTimeout(8000).withNumRedirectsToFollow(0);
                {const juce::ScopedLock guard(lock);if(threadShouldExit())return;active=&stream;}
                const bool connected=stream.connect(nullptr);const int code=stream.getStatusCode();juce::MemoryOutputStream response;
                if(connected)while(!threadShouldExit()&&!stream.isExhausted()&&response.getDataSize()<8192){
                    char buffer[1024];const int count=stream.read(buffer,int(std::min(std::size_t(1024),8192-response.getDataSize())));
                    if(count<=0)break;response.write(buffer,std::size_t(count));
                }
                {const juce::ScopedLock guard(lock);active=nullptr;}
                if(threadShouldExit())return;
                const auto reply=response.toUTF8();juce::int64 expiry=0;
                if(code==200&&verify(reply,device,juce::Time::currentTimeMillis()/1000,expiry)){
                    const auto storage=directory();juce::int64 floor=0;
                    if(storage.createDirectory()&&checkpoint.setFromOnline(issuedAt(reply),floor)==ClockCheckpoint::Result::ok
                        &&storage.getChildFile("license.json").replaceWithText(reply)
                        &&storage.getChildFile("activation.txt").replaceWithText(key)){
                        serverRefused=false;
                        if(!clock.allowed(juce::Time::currentTimeMillis()/1000,steadyNow()))clock.resetFromOnline(floor,steadyNow());
                        lastCheckpointSave=0;check(reply);
                    }
                    else {const juce::ScopedLock guard(lock);message="Cannot save licence in your user folder";}
                }else{
                    const bool refusedCurrent=code==403&&key==readBounded(directory().getChildFile("activation.txt"),128).trim();
                    if(refusedCurrent){serverRefused=true;clock.revoke();directory().getChildFile("license.json").deleteFile();}
                    const juce::ScopedLock guard(lock);
                    message=code==403?"Licence refused / expired / another device":allowed()?"Offline grace / licensed":"Activation failed - check key or connection";
                }
                nextRenewal=steadyNow()+120000;
            }
            wait(1000);
        }
    }
};
}
