#pragma once
#include <juce_cryptography/juce_cryptography.h>
#include "LicensePublic.h"
#include "LicenseClock.h"
#include "ProtectedApi.h"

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
    static juce::File directory(){return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile(EGO_OBF("EgoNerve"));}
    static bool verify(const juce::String& document,const juce::String& hwid,juce::int64 now,juce::int64& expiry){
        return verifyFor(document,hwid,now,expiry,EGO_OBF("egonerve"),licensePublicKey);
    }
    static bool verifyFor(const juce::String& document,const juce::String& hwid,juce::int64 now,juce::int64& expiry,const juce::String& product,const juce::String& pub){
        expiry=0;
        if(document.length()>8192||hwid.length()!=32)return false;
        auto envelope=juce::JSON::parse(document);
        if(!envelope.isObject()||!envelope[EGO_ID("payload")].isString()||!envelope[EGO_ID("signature")].isString())return false;
        juce::MemoryOutputStream bodyStream,sigStream;
        if(!juce::Base64::convertFromBase64(bodyStream,envelope[EGO_ID("payload")].toString())||!juce::Base64::convertFromBase64(sigStream,envelope[EGO_ID("signature")].toString()))return false;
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
        if(!claims.isObject()||!(claims[EGO_ID("exp")].isInt64()||claims[EGO_ID("exp")].isInt())||!(claims[EGO_ID("iat")].isInt64()||claims[EGO_ID("iat")].isInt()))return false;
        const auto exp=juce::int64(claims[EGO_ID("exp")]),issued=juce::int64(claims[EGO_ID("iat")]);
        if(claims[EGO_ID("product")].toString()!=product||claims[EGO_ID("edition")].toString()!=EGO_OBF("full")||claims[EGO_ID("hwid")].toString()!=hwid
            ||issued<=0||issued>now+300||exp<=now||exp<=issued||exp-issued>30*86400)return false;
        expiry=exp;return true;
    }
    License():Thread(EGO_OBF("EgoNerve licence")),device(machineId()),checkpoint(directory().getChildFile("clock.dat"),device) {
        check(readBounded(directory().getChildFile(EGO_OBF("license.json")),8192));startThread();
    }
    ~License() override {
        signalThreadShouldExit();cancelNet.store(true);
        notify();
        if(stopThread(12000)){
            juce::int64 floor=0;const auto trusted=clock.trustedNow(juce::Time::currentTimeMillis()/1000,steadyNow());
            if(trusted>0)checkpoint.mergeAndSave(trusted,floor);
        }
    }
    bool allowed() const {return clock.allowed(juce::Time::currentTimeMillis()/1000,steadyNow());}
    juce::String status() const {const juce::ScopedLock guard(lock);return allowed()?message:(message==EGO_OBF("Licensed / device bound")?EGO_OBF("Sign in to activate EgoNerve"):message);}
    void activate(juce::String key){
        key=key.trim();const juce::ScopedLock guard(lock);
        if(key.isEmpty()||key.length()>128){message=EGO_OBF("Enter your EgoNerve licence key");return;}
        pending=key;message=EGO_OBF("Checking licence...");notify();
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
    std::atomic<bool> cancelNet{false};
    juce::String pending,message=EGO_OBF("Sign in to activate EgoNerve");
    static juce::int64 steadyNow(){return juce::int64(juce::Time::getMillisecondCounterHiRes());}
    static juce::int64 issuedAt(const juce::String& document){
        juce::MemoryOutputStream body;
        if(!juce::Base64::convertFromBase64(body,juce::JSON::parse(document)[EGO_ID("payload")].toString()))return 0;
        return juce::int64(juce::JSON::parse(body.toUTF8())[EGO_ID("iat")]);
    }
    void check(const juce::String& document){
        juce::int64 expiry=0,floor=0;
        const auto wall=juce::Time::currentTimeMillis()/1000,steady=steadyNow();
        if(serverRefused||!verify(document,device,wall,expiry)){clock.revoke();return;}
        if(checkpoint.load(floor)!=ClockCheckpoint::Result::ok){
            clock.revoke();const juce::ScopedLock guard(lock);message=EGO_OBF("Connect once to refresh activation");return;
        }
        const auto fingerprint=juce::SHA256(document.toRawUTF8(),std::size_t(document.getNumBytesAsUTF8())).toHexString();
        if(!clock.authorize(fingerprint,issuedAt(document),expiry,wall,steady,floor)){
            const juce::ScopedLock guard(lock);message="Check your computer date, then reconnect";return;
        }
        if(lastCheckpointSave==0||steady-lastCheckpointSave>=60000){
            if(checkpoint.mergeAndSave(clock.trustedNow(wall,steady),floor)!=ClockCheckpoint::Result::ok){
                clock.revoke();const juce::ScopedLock guard(lock);message=EGO_OBF("Connect once to refresh activation");return;
            }
            lastCheckpointSave=steady;
        }
        const juce::ScopedLock guard(lock);message=EGO_OBF("Licensed / device bound");
    }
    void run() override {
        juce::int64 nextRenewal=0;
        while(!threadShouldExit()){
            check(readBounded(directory().getChildFile(EGO_OBF("license.json")),8192));
            juce::String key;{const juce::ScopedLock guard(lock);key=pending;pending.clear();}
            if(key.isEmpty()&&steadyNow()>=nextRenewal){
                key=readBounded(directory().getChildFile(EGO_OBF("activation.txt")),128).trim();nextRenewal=steadyNow()+120000;
            }
            if(key.isNotEmpty()){
                auto* object=new juce::DynamicObject();object->setProperty(EGO_OBF("key"),key);object->setProperty(EGO_OBF("hwid"),device);
                object->setProperty(EGO_OBF("product"),EGO_OBF("egonerve"));object->setProperty(EGO_OBF("source"),EGO_OBF("plugin"));object->setProperty(EGO_OBF("session"),session);object->setProperty(EGO_OBF("version"),version());
                const auto http=prot::httpsPostJson(EGO_OBF("ego-one.ru"),EGO_OBF("/api/v1/plugin/activate"),juce::JSON::toString(juce::var(object)),8000,&cancelNet);
                if(threadShouldExit())return;
                const int code=http.status;
                const auto reply=http.body.toString();juce::int64 expiry=0;
                if(code==200&&http.connected&&verify(reply,device,juce::Time::currentTimeMillis()/1000,expiry)){
                    const auto storage=directory();juce::int64 floor=0;
                    if(storage.createDirectory()&&checkpoint.setFromOnline(issuedAt(reply),floor)==ClockCheckpoint::Result::ok
                        &&storage.getChildFile(EGO_OBF("license.json")).replaceWithText(reply)
                        &&storage.getChildFile(EGO_OBF("activation.txt")).replaceWithText(key)){
                        serverRefused=false;
                        if(!clock.allowed(juce::Time::currentTimeMillis()/1000,steadyNow()))clock.resetFromOnline(floor,steadyNow());
                        lastCheckpointSave=0;check(reply);
                    }
                    else {const juce::ScopedLock guard(lock);message=EGO_OBF("Cannot save licence in your user folder");}
                }else{
                    const bool refusedCurrent=code==403&&key==readBounded(directory().getChildFile(EGO_OBF("activation.txt")),128).trim();
                    if(refusedCurrent){serverRefused=true;clock.revoke();directory().getChildFile(EGO_OBF("license.json")).deleteFile();}
                    const juce::ScopedLock guard(lock);
                    message=code==403?EGO_OBF("Licence refused / expired / another device"):allowed()?EGO_OBF("Offline grace / licensed"):EGO_OBF("Activation failed - check key or connection");
                }
                nextRenewal=steadyNow()+120000;
            }
            wait(1000);
        }
    }
};
}
