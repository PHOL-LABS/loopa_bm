// SPDX-License-Identifier: GPL-3.0-or-later
// Shared startup through the SH1106, retained in release and diagnostic builds.
#include "kernel.h"
#include <circle/machineinfo.h>
#include <circle/timer.h>
#include <cstdio>
#include <cstring>

CKernel::CKernel() : CStdlibApp("loopa"),
    mScreen(mOptions.GetWidth(),mOptions.GetHeight()), mSerial(&mInterrupt,FALSE,0),
    mTimer(&mInterrupt), mLogger(mOptions.GetLogLevel(),&mTimer),
    mUSBHCI(&mInterrupt,&mTimer,TRUE), mEMMC(&mInterrupt,&mTimer,&mActLED),
    mConsole(nullptr,TRUE), gpio(&mInterrupt),
    config("loopa.ini",&mFileSystem), engine(loopa::MaxLoopFrames,true), din(engine) {}

void CKernel::bootPause() {
#ifndef LOOPA_BOOT_DEBUG
    // Retain the proven 500 ms checkpoints through SH1106 startup in main FW.
    if (displayBootComplete) return;
#endif
    // Keep the DMA queue supplied during the final checkpoint, after DAC start.
    for (unsigned ms=0;ms<500;++ms) {
        if (audioRunning) audio();
        CTimer::SimpleMsDelay(1);
    }
}
void CKernel::bootMessage(const char* status,const char* detail) {
    char text[256];
    snprintf(text,sizeof(text),"[%02u] %-5s %s%s%s\n",bootNumber,status,
        bootStage,detail?": ":"",detail?detail:"");
    if (screenReady) mScreen.Write(text,strlen(text));
    if (oledReady) {
        // Four rows, 19 columns; clear/pad so a shorter status leaves no residue.
        snprintf(text,sizeof(text),"\x1b[H%-19.19s\n%02u %-16.16s\n%-19.19s\n%-19.19s",
            "LOOPA BOOT",bootNumber,bootStage,status,detail?detail:"");
        oled->Write(text,strlen(text));
        if (oled->GetLastError()) {
            oledReady=false;
            snprintf(text,sizeof(text),"[WARN] SH1106 write failed (%d); HDMI diagnostics continue\n",
                oled->GetLastError());
            if (screenReady) mScreen.Write(text,strlen(text));
        }
    }
}
void CKernel::bootStep(const char* stage) {
    bootStage=stage; ++bootNumber;
    bootMessage("START",nullptr);
    bootPause();
}
bool CKernel::bootResult(bool ok,const char* detail,bool required) {
    bootMessage(ok?"OK":required?"FAIL":"WARN",detail);
    if (!ok && required && !screenReady && !oledReady) mActLED.Blink(bootNumber);
    bootPause();
    return ok || !required;
}

bool CKernel::Initialize() {
    // Circle's REALTIME terminal suppresses writes while IRQs are disabled.
    // Bring up interrupts first, then HDMI, before timer, storage or audio.
    // HDMI is optional: the SH1106 is the primary BulkyMidi display.
    mActLED.On();
    bootStep("Interrupts");
    if (!CStdlibApp::Initialize()) { mActLED.Blink(2); return false; }
    bootResult(true);
    bootStep("HDMI framebuffer");
    screenReady=mScreen.Initialize();
    if (!screenReady) {
        // Circle's stdio console needs tty1 even when no monitor is available.
        mDeviceNameService.AddDevice("tty1",&mNullDevice,FALSE);
    }
#ifdef LOOPA_BOOT_DEBUG
    const char* banner="\x1b[H\x1b[JLOOPA DIAGNOSTIC BOOT - 500 ms checkpoints\n";
#else
    const char* banner="LOOPA SYNTH BOOT - 500 ms through SH1106\n";
#endif
    if (screenReady) mScreen.Write(banner,strlen(banner));
    char hardware[128];
    snprintf(hardware,sizeof(hardware),"Target RPi %u / %u-bit; %s; built %s %s\n",
        RASPPI,AARCH,CMachineInfo::Get()->GetMachineName(),__DATE__,__TIME__);
    if (screenReady) mScreen.Write(hardware,strlen(hardware));
    const char* early="[01] OK    Interrupts (before framebuffer)\n";
    if (screenReady) mScreen.Write(early,strlen(early));
    bootResult(screenReady,screenReady?nullptr:"HDMI unavailable; continuing to SH1106",false);
    bootStep("HDMI logger");
    if (!bootResult(mLogger.Initialize(screenReady?static_cast<CDevice*>(&mScreen):&mNullDevice))) return false;
    bootStep("Timer");
    if (!bootResult(mTimer.Initialize())) return false;
    bootStep("SD controller");
    if (!bootResult(mEMMC.Initialize())) return false;
    bootStep("FAT32 mount");
    const FRESULT mountResult=f_mount(&mFileSystem,"SD:",1);
    char detail[64];
    snprintf(detail,sizeof(detail),"FatFs result=%u",unsigned(mountResult));
    if (!bootResult(mountResult==FR_OK,detail)) return false;
    bootStep("Configuration");
    const bool configured=config.Load();
    bootResult(configured,configured?"loopa.ini loaded":"Missing/invalid ini; defaults",false);
    bootStep("GPIO interrupts");
    if (!bootResult(gpio.Initialize())) return false;
    bootStep("I2C 400kHz");
    i2c=new CI2CMaster(CMachineInfo::Get()->GetDevice(DeviceI2CMaster),TRUE);
    if (!bootResult(i2c->Initialize())) return false;
    i2c->SetClock(400000);
    const unsigned address=config.GetNumber("SH1106LCDI2CAddress",0x3c);
    bootStep("SH1106 display");
    snprintf(detail,sizeof(detail),"I2C address=0x%02x",address);
    if (address<8 || address>0x77) return bootResult(false,"Invalid I2C address");
    bootMessage("START",detail);
    oled=new CSH1106Device(128,64,i2c,address,
        config.GetNumber("SH1106LCDRotate",0),config.GetNumber("SH1106LCDMirror",0)!=0);
    oledReady=oled->Initialize();
    if (!oledReady) {
        snprintf(detail,sizeof(detail),"address=0x%02x, I2C error=%d",address,oled->GetLastError());
        return bootResult(false,detail);
    }
    bootResult(true,detail);
    displayBootComplete=true;
    return initializeHardware();
}
