// SPDX-License-Identifier: GPL-3.0-or-later
// Circle boot, I2S, USB and OLED integration based on MiniDexed-PHL.
#include "kernel.h"
#include <circle/machineinfo.h>
#include <circle/timer.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

namespace {
const char* Pages[] = {"Track", "Sample", "Record", "Mute", "Track volume",
    "Master volume", "Tempo", "Bars", "Click", "Delay", "Project slot",
    "Save project", "Load project", "Clear tape", "Audition"};
constexpr unsigned PageCount = sizeof(Pages)/sizeof(Pages[0]);
int bounded(int value,int low,int high) { return std::max(low,std::min(high,value)); }
}
bool CKernel::initializeHardware() {
    bootStep("CPU clock / cooling");
    throttle=new CCPUThrottle;
    bootResult(true);
    bootStep("Buttons + encoder");
    const char* keys[]={"ButtonPinPrev","ButtonPinNext","ButtonPinBack","ButtonPinSelect"};
    const unsigned defaults[]={22,23,27,17};
    unsigned pins[6];
    for (unsigned n=0;n<4;++n) pins[n]=config.GetNumber(keys[n],defaults[n]);
    pins[4]=config.GetNumber("EncoderPinClock",9);
    pins[5]=config.GetNumber("EncoderPinData",10);
    for (unsigned n=0;n<6;++n) {
        // Reserve I2C, UART and I2S; reject duplicate or invalid control pins.
        if (pins[n]<4 || pins[n]>27 || pins[n]==14 || pins[n]==15 ||
            pins[n]==18 || pins[n]==19 || pins[n]==20 || pins[n]==21)
            return bootResult(false,"Invalid/reserved GPIO");
        for (unsigned j=0;j<n;++j) if (pins[n]==pins[j])
            return bootResult(false,"Duplicate control GPIO");
    }
    for (unsigned n=0;n<4;++n) buttons[n].pin=new CGPIOPin(pins[n],GPIOModeInputPullUp);
    // Only the two wired encoder pins are touched; GPIO0 is not a switch.
    encoderClock=new CGPIOPin(pins[4],GPIOModeInputPullUp,&gpio);
    encoderData=new CGPIOPin(pins[5],GPIOModeInputPullUp,&gpio);
    decoder.reset(encoderClock->Read()*2+encoderData->Read());
    encoderClock->ConnectInterrupt(encoder,this);
    encoderData->ConnectInterrupt(encoder,this);
    encoderClock->EnableInterrupt(GPIOInterruptOnFallingEdge);
    encoderClock->EnableInterrupt2(GPIOInterruptOnRisingEdge);
    encoderData->EnableInterrupt(GPIOInterruptOnFallingEdge);
    encoderData->EnableInterrupt2(GPIOInterruptOnRisingEdge);
    bootResult(true);
    bootStep("DIN MIDI");
    // UART interrupt buffering preserves DIN bytes during OLED transfers.
    // Logging stays on HDMI and never writes text to the MIDI UART.
    if (!bootResult(mSerial.Initialize(config.GetNumber("MIDIBaudRate",31250)))) return false;
    mSerial.SetOptions(0);
    bootStep("USB host");
    if (!bootResult(mUSBHCI.Initialize())) return false;
    bootStep("Console / stdio");
    if (!bootResult(mConsole.Initialize())) return false;
    CGlueStdioInit(mConsole);
    bootStep("Tape buffers");
    engine.allocateBuffers();
    bootResult(true,"Four 32s stereo tapes");
    engine.master=std::min(127U,config.GetNumber("MasterVolume",64))/127.f;
    swapped=config.GetNumber("ChannelsSwapped",0)!=0;
    unsigned loaded=0;
    for (unsigned t=0;t<4;++t) {
        char stage[32]; snprintf(stage,sizeof(stage),"Sample %03u",t+1);
        bootStep(stage);
        engine.select(t);
        const bool ok=loadSample(t+1); loaded+=ok;
        bootResult(ok,ok?"WAV loaded":"Missing/invalid WAV",false);
    }
    engine.select(0);
    notice=loaded==4 ? "Ready" : "Missing WAV samples";
    bootStep("DAC / I2S");
    dac=new CI2SSoundBaseDevice(&mInterrupt,loopa::SampleRate,1024,false,
        i2c,config.GetNumber("DACI2CAddress",0),CI2SSoundBaseDevice::DeviceModeTXOnly,2);
    bootResult(true,"48kHz stereo TX");
    bootStep("Audio queue");
    if (!bootResult(dac->AllocateQueueFrames(2048),"2048 frames")) return false;
    dac->SetWriteFormat(SoundFormatSigned24_32,2);
    bootStep("Audio start");
    startAudio();
    audioRunning=!audioFailed;
    if (!bootResult(audioRunning)) return false;
    mActLED.Off();
    return true;
}
void CKernel::audio() {
    float samples[512]; int32_t output[512];
    while (dac->GetQueueSizeFrames()-dac->GetQueueFramesAvail()>=256) {
        engine.render(samples,256);
        for (unsigned f=0;f<256;++f) for (unsigned c=0;c<2;++c)
            output[f*2+c]=int32_t(samples[f*2+(swapped?1-c:c)]*8388607.f);
        if (dac->Write(output,sizeof(output))!=int(sizeof(output))) {
            notice="Audio queue error"; break;
        }
    }
}
void CKernel::stopAudio() {
    engine.play(false);
    dac->Cancel();
    while (dac->IsActive()) mTimer.MsDelay(1);
}
void CKernel::startAudio() {
    audio();
    if (!dac->Start()) { audioFailed=true; notice="DAC start failed"; }
}
CKernel::TShutdownMode CKernel::Run() {
    bootStep("Main loop");
    bootMessage("RUN",notice);
    bootPause();
#ifdef LOOPA_BOOT_DEBUG
    unsigned lastHeartbeat=mTimer.GetClockTicks(),iterations=0;
#endif
    for (;;) {
        audio();
        mUSBHCI.UpdatePlugAndPlay();
        scanMidi();
        u8 bytes[128]; const int count=mSerial.Read(bytes,sizeof(bytes));
        for (int n=0;n<count;++n) din.feed(bytes[n]);
        controls();
        audio();
        const unsigned now=mTimer.GetClockTicks();
        if (now-lastDraw>=100000) { lastDraw=now; display(); }
        throttle->Update();
#ifdef LOOPA_BOOT_DEBUG
        ++iterations;
        if (screenReady && now-lastHeartbeat>=1000000) {
            lastHeartbeat=now;
            char text[96];
            snprintf(text,sizeof(text),"\rRUN cycles=%u audio=%s                    ",
                iterations,dac->IsActive()?"active":"STOPPED");
            mScreen.Write(text,strlen(text));
        }
#endif
    }
}
void CKernel::encoder(void* context) {
    auto* self=static_cast<CKernel*>(context);
    const int step=self->decoder.update(self->encoderClock->Read()*2+self->encoderData->Read());
    self->eventLock.Acquire();
    self->turns=bounded(self->turns+step,-32,32);
    self->eventLock.Release();
}
void CKernel::controls() {
    eventLock.Acquire(); const int steps=turns; turns=0; eventLock.Release();
    if (steps) adjust(steps);
    const unsigned now=mTimer.GetClockTicks();
    for (unsigned n=0;n<4;++n) {
        auto& b=buttons[n]; const unsigned value=b.pin->Read();
        if (value!=b.raw) { b.raw=value; b.changed=now; }
        if (now-b.changed>=20000 && b.stable!=b.raw) {
            b.stable=b.raw;
            if (!b.stable) { b.pressed=now; b.held=false; }
            else if (!b.held) {
                if (n==0) page=(page+PageCount-1)%PageCount;
                if (n==1) page=(page+1)%PageCount;
                if (n==2) engine.play(!engine.playing);
                if (n==3) activate(false);
            }
        }
        if (!b.stable && !b.held && now-b.pressed>=400000) {
            b.held=true;
            if (n==2) { engine.panic(); notice="All notes off"; }
            if (n==3) activate(true);
        }
    }
}
void CKernel::adjust(int d) {
    auto& t=engine.tracks[engine.selected];
    switch (page) {
    case 0: if (!engine.recording) engine.select(bounded(int(engine.selected)+d,0,3)); break;
    case 1: sampleNumber[engine.selected]=bounded(int(sampleNumber[engine.selected])+d,1,128); break;
    case 4: t.volume=bounded(int(t.volume*100)+d,0,100)/100.f; break;
    case 5: engine.master=bounded(int(engine.master*100)+d,0,100)/100.f; break;
    case 6: if (!engine.setTempo(bounded(int(engine.tempo())+d,40,240))) notice="Stop + clear first"; break;
    case 7: {
        unsigned bars=engine.bars(); bars=d>0?std::min(8U,bars*2):std::max(1U,bars/2);
        if (!engine.setBars(bars)) notice="Stop + clear first";
        break;
    }
    case 9: engine.delay=bounded(int(engine.delay*100)+d,0,100)/100.f; break;
    case 10: slot=bounded(int(slot)+d,1,8); break;
    default: break;
    }
}
void CKernel::activate(bool hold) {
    if (hold) {
        if (page==13) { stopAudio(); engine.clear(engine.selected); startAudio(); notice="Tape cleared"; }
        else { page=0; notice="Ready"; }
        return;
    }
    switch (page) {
    case 1: {
        stopAudio(); notice=loadSample(sampleNumber[engine.selected])?"Sample loaded":"WAV load failed";
        startAudio(); break;
    }
    case 2: engine.record(); break;
    case 3: engine.tracks[engine.selected].muted=!engine.tracks[engine.selected].muted; break;
    case 8: engine.click=!engine.click; break;
    case 11: diskAction(true); break;
    case 12: diskAction(false); break;
    case 13: notice="Hold Select to clear"; break;
    case 14: engine.midi(0x90+engine.selected,60,100); break;
    default: break;
    }
}
bool CKernel::loadSample(unsigned number) {
    char path[64]; snprintf(path,sizeof(path),"SD:/samples/%03u.wav",number);
    loopa::Sample sample;
    return loopa::loadWav(path,sample) && engine.setSample(engine.selected,std::move(sample));
}
void CKernel::diskAction(bool save) {
    stopAudio(); notice=save?"Saving...":"Loading..."; display();
    char path[64]; snprintf(path,sizeof(path),"SD:/projects/slot%u.lpa",slot);
    bool ok;
    if (save) ok=loopa::saveProject(path,engine);
    else {
        ok=loopa::loadProject(path,engine);
        if (!ok) { strncat(path,".bak",sizeof(path)-strlen(path)-1); ok=loopa::loadProject(path,engine); }
    }
    notice=ok?(save?"Saved":"Loaded"):(save?"Save failed":"Load failed");
    startAudio();
}
void CKernel::display() {
    if (!oledReady) return;
    char value[48]="Select to execute";
    const auto& t=engine.tracks[engine.selected];
    switch (page) {
    case 0: snprintf(value,sizeof(value),"Track %u / 4",engine.selected+1); break;
    case 1: snprintf(value,sizeof(value),"%03u.wav / Select",sampleNumber[engine.selected]); break;
    case 2: snprintf(value,sizeof(value),"%s",engine.recording?"OVERDUB / Select off":"Select to record"); break;
    case 3: snprintf(value,sizeof(value),"%s",t.muted?"MUTED":"Audible"); break;
    case 4: snprintf(value,sizeof(value),"%u %%",unsigned(t.volume*100)); break;
    case 5: snprintf(value,sizeof(value),"%u %%",unsigned(engine.master*100)); break;
    case 6: snprintf(value,sizeof(value),"%u BPM",engine.tempo()); break;
    case 7: snprintf(value,sizeof(value),"%u bars",engine.bars()); break;
    case 8: snprintf(value,sizeof(value),"%s",engine.click?"On":"Off"); break;
    case 9: snprintf(value,sizeof(value),"%u %%",unsigned(engine.delay*100)); break;
    case 10: snprintf(value,sizeof(value),"Slot %u / 8",slot); break;
    }
    char header[32];
    snprintf(header,sizeof(header),"LP T%u %s %u/%u",engine.selected+1,
        engine.recording?"REC":engine.playing?"PLAY":"STOP",
        engine.position()/(loopa::SampleRate*60/engine.tempo())+1,engine.bars()*4);
    char text[192];
    // Leave column 20 blank: CCharDevice wraps automatically at its last column.
    snprintf(text,sizeof(text),"\x1b[H%-19.19s\n%-19.19s\n%-19.19s\n%-19.19s",
        header,
        Pages[page],value,notice);
    oled->Write(text,strlen(text));
}
void CKernel::usbPacket(unsigned, u8* data, unsigned length, unsigned, void* context) {
    auto* self=static_cast<CKernel*>(context);
    if (!length || !(data[0]&0x80)) return;
    self->eventLock.Acquire();
    const unsigned next=(self->writeEvent+1)%256;
    if (next==self->readEvent) self->overflow=true;
    else {
        self->events[self->writeEvent]={data[0],u8(length>1?data[1]:0),u8(length>2?data[2]:0)};
        self->writeEvent=next;
    }
    self->eventLock.Release();
}
void CKernel::usbRemoved(CDevice* device,void* context) {
    auto* self=static_cast<CKernel*>(context);
    for (auto& midi : self->usbMidi) if (midi==device) midi=nullptr;
    self->eventLock.Acquire(); self->overflow=true; self->eventLock.Release();
}
void CKernel::scanMidi() {
    for (unsigned i=0;i<4;++i) if (!usbMidi[i]) {
        char name[16]; snprintf(name,sizeof(name),"umidi%u",i+1);
        auto* device=static_cast<CUSBMIDIDevice*>(mDeviceNameService.GetDevice(name,FALSE));
        if (device) {
            usbMidi[i]=device;
            device->RegisterPacketHandler(usbPacket,this);
            device->RegisterRemovedHandler(usbRemoved,this);
        }
    }
    eventLock.Acquire();
    if (overflow) { readEvent=writeEvent; overflow=false; engine.panic(); }
    eventLock.Release();
    for (;;) {
        eventLock.Acquire();
        if (readEvent==writeEvent) { eventLock.Release(); break; }
        const auto event=events[readEvent]; readEvent=(readEvent+1)%256;
        eventLock.Release();
        engine.midi(event.status,event.a,event.b);
    }
}
