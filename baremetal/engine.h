// SPDX-License-Identifier: GPL-3.0-or-later
// Loopa's sampler / four-tape workflow, without Linux services.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace loopa {
constexpr unsigned SampleRate = 48000;
constexpr unsigned TrackCount = 4;
constexpr unsigned MaxLoopFrames = SampleRate * 32;
constexpr unsigned MaxSampleFrames = SampleRate * 8;
struct Sample {
    std::vector<float> pcm; // interleaved stereo at rate
    unsigned rate = SampleRate;
    unsigned root = 60;
};
struct Track {
    Sample sample;
    std::vector<float> tape;
    bool recorded = false;
    bool muted = false;
    float volume = 0.8f;
};
class Engine {
public:
    explicit Engine(unsigned maxFrames = MaxLoopFrames, bool deferBuffers = false);
    // Firmware defers the large allocations until boot diagnostics are visible.
    // Call before rendering when constructed with deferBuffers=true.
    void allocateBuffers();
    void render(float* stereo, unsigned frames);
    void midi(uint8_t status, uint8_t a, uint8_t b);
    void play(bool on);
    void record();
    void clear(unsigned track);
    void panic();
    bool setTempo(unsigned bpm);
    bool setBars(unsigned bars);
    bool setSample(unsigned track, Sample&& sample);
    void select(unsigned track) { if (track < TrackCount) selected = track; }
    unsigned loopFrames() const { return length; }
    unsigned position() const { return cursor; }
    unsigned tempo() const { return bpm; }
    unsigned bars() const { return barCount; }
    unsigned selected = 0;
    bool playing = false;
    bool recording = false;
    bool click = false;
    float master = 0.65f;
    float delay = 0;
    std::array<Track, TrackCount> tracks;
private:
    struct Voice {
        bool active = false;
        bool releasing = false;
        uint8_t track = 0, note = 0, channel = 0;
        double pos = 0, step = 1;
        float velocity = 0, env = 0;
        uint32_t age = 0;
    };
    std::array<Voice, 16> voices{};
    std::vector<float> echo;
    unsigned echoPos = 0;
    unsigned capacity, length, cursor = 0, bpm = 120, barCount = 1;
    uint32_t age = 0;
    bool resizeLoop(unsigned tempo, unsigned bars);
};
class MidiParser {
public:
    explicit MidiParser(Engine& engine) : engine(engine) {}
    void feed(uint8_t byte);
private:
    Engine& engine;
    uint8_t status = 0, data[2]{}, count = 0;
};
}
