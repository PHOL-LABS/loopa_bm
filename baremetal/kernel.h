// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "circle_stdlib_app.h"
#include "engine.h"
#include "storage.h"
#include "controls.h"
#include "sh1106device.h"
#include <circle/cputhrottle.h>
#include <circle/gpiomanager.h>
#include <circle/i2cmaster.h>
#include <circle/sound/i2ssoundbasedevice.h>
#include <circle/usb/usbmidi.h>
#include <circle/spinlock.h>
#include <Properties/propertiesfatfsfile.h>

class CKernel : public CStdlibApp {
public:
    CKernel();
    bool Initialize() override;
    TShutdownMode Run() override;
    void Cleanup() override { f_mount(nullptr,"SD:",0); }
private:
    bool initializeHardware();
    void audio();
    void controls();
    void display();
    void adjust(int direction);
    void activate(bool hold);
    void scanMidi();
    bool loadSample(unsigned number);
    void diskAction(bool save);
    void stopAudio();
    void startAudio();
    void bootStep(const char* stage);
    bool bootResult(bool ok, const char* detail = nullptr, bool required = true);
    void bootMessage(const char* status, const char* detail);
    void bootPause();
    static void encoder(void* context);
    static void usbPacket(unsigned cable, u8* packet, unsigned length,
                          unsigned device, void* context);
    static void usbRemoved(CDevice* device, void* context);
    struct MidiEvent { u8 status, a, b; };
    struct Button {
        CGPIOPin* pin = nullptr;
        unsigned raw = 1, stable = 1;
        unsigned changed = 0, pressed = 0;
        bool held = false;
    };
    CScreenDevice mScreen;
    CSerialDevice mSerial;
    CTimer mTimer;
    CLogger mLogger;
    CUSBHCIDevice mUSBHCI;
    CEMMCDevice mEMMC;
    FATFS mFileSystem;
    CConsole mConsole;
    CCPUThrottle* throttle = nullptr;
    CGPIOManager gpio;
    CI2CMaster* i2c = nullptr;
    CPropertiesFatFsFile config;
    CSH1106Device* oled = nullptr;
    CI2SSoundBaseDevice* dac = nullptr;
    CGPIOPin* encoderClock = nullptr;
    CGPIOPin* encoderData = nullptr;
    loopa::QuadratureDecoder decoder;
    CUSBMIDIDevice* usbMidi[4]{};
    CSpinLock eventLock;
    MidiEvent events[256]{};
    unsigned readEvent = 0, writeEvent = 0;
    bool overflow = false;
    int turns = 0;
    Button buttons[4];
    loopa::Engine engine;
    loopa::MidiParser din;
    unsigned bootNumber = 0;
    const char* bootStage = "HDMI framebuffer";
    bool screenReady = false, oledReady = false, audioRunning = false;
    bool displayBootComplete = false;
    unsigned page = 0, slot = 1;
    unsigned sampleNumber[4] = {1,2,3,4};
    unsigned lastDraw = 0;
    bool swapped = false;
    bool audioFailed = false;
    const char* notice = "Ready";
};
