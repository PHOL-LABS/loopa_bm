// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace loopa {
namespace {
float clip(float x) { return std::max(-1.f, std::min(1.f, x)); }
// Loopa Sampler::InterpolateHermite4pt3oX (ferluht, 2022).
float hermite(float x0, float x1, float x2, float x3, float t) {
    const float c1 = .5f * (x2 - x0);
    const float c2 = x0 - 2.5f*x1 + 2*x2 - .5f*x3;
    const float c3 = .5f*(x3-x0) + 1.5f*(x1-x2);
    return ((c3*t+c2)*t+c1)*t+x1;
}
}
Engine::Engine(unsigned maxFrames, bool deferBuffers) :
    capacity(maxFrames), length(std::min(maxFrames, SampleRate * 2)) {
    if (!deferBuffers) allocateBuffers();
}
void Engine::allocateBuffers() {
    echo.resize(SampleRate * 2, 0);
    for (auto& t : tracks) t.tape.resize(size_t(capacity) * 2, 0);
}
bool Engine::resizeLoop(unsigned tempo, unsigned bars) {
    const unsigned frames = uint64_t(SampleRate) * 240 * bars / tempo;
    if (frames > capacity || !frames || playing || recording) return false;
    for (auto& t : tracks) if (t.recorded) return false;
    bpm = tempo; barCount = bars; length = frames; cursor = 0;
    return true;
}
bool Engine::setTempo(unsigned tempo) {
    return tempo >= 40 && tempo <= 240 && resizeLoop(tempo, barCount);
}
bool Engine::setBars(unsigned bars) {
    return (bars == 1 || bars == 2 || bars == 4 || bars == 8) && resizeLoop(bpm, bars);
}
void Engine::play(bool on) {
    playing = on;
    if (!on) { recording = false; cursor = 0; panic(); }
}
void Engine::record() {
    if (!playing) { cursor = 0; playing = true; }
    recording = !recording;
}
void Engine::clear(unsigned track) {
    if (track >= TrackCount) return;
    std::fill(tracks[track].tape.begin(), tracks[track].tape.end(), 0);
    tracks[track].recorded = false;
    if (track == selected) recording = false;
}
void Engine::panic() { for (auto& v : voices) v.active = false; }
bool Engine::setSample(unsigned track, Sample&& sample) {
    if (track >= TrackCount || sample.pcm.size() < 8 || sample.pcm.size()%2 ||
        sample.pcm.size()/2 > MaxSampleFrames || sample.rate < 8000 ||
        sample.rate > 192000 || sample.root > 127) return false;
    for (auto& v : voices) if (v.track == track) v.active = false;
    tracks[track].sample = std::move(sample);
    return true;
}
void Engine::midi(uint8_t status, uint8_t a, uint8_t b) {
    if (status == 0xfa) { cursor = 0; playing = true; return; }
    if (status == 0xfb) { playing = true; return; }
    if (status == 0xfc) { play(false); return; }
    const unsigned channel = status & 15;
    const unsigned track = channel < TrackCount ? channel : selected;
    const unsigned type = status & 0xf0;
    if (type == 0xb0) {
        if (a == 120 || a == 123)
            for (auto& v : voices) if (v.channel == channel) v.active = false;
        if (a == 7) tracks[track].volume = b/127.f;
        return;
    }
    if (type == 0x80 || (type == 0x90 && b == 0)) {
        for (auto& v : voices)
            if (v.channel == channel && v.note == a) v.releasing = true;
        return;
    }
    if (type != 0x90 || tracks[track].sample.pcm.empty()) return;
    Voice* dest = &voices[0];
    for (auto& v : voices) {
        if (!v.active) { dest = &v; break; }
        if (v.age < dest->age) dest = &v;
    }
    *dest = Voice{};
    dest->active = true; dest->track = track; dest->note = a;
    dest->channel = channel; dest->velocity = b/127.f; dest->age = ++age;
    dest->step = std::pow(2., (int(a)-int(tracks[track].sample.root))/12.) *
                 tracks[track].sample.rate/SampleRate;
}
void Engine::render(float* out, unsigned frames) {
    // No allocation, SD I/O, locks or display calls on the audio path.
    for (unsigned f = 0; f < frames; ++f) {
        float live[TrackCount][2]{};
        for (auto& v : voices) {
            if (!v.active) continue;
            const auto& pcm = tracks[v.track].sample.pcm;
            const int end = int(pcm.size()/2);
            const int index = int(v.pos);
            if (index >= end) { v.active = false; continue; }
            v.env = v.releasing ? std::max(0.f, v.env - 1.f/2400) :
                                 std::min(1.f, v.env + 1.f/240);
            if (v.releasing && v.env == 0) { v.active = false; continue; }
            for (unsigned c = 0; c < 2; ++c) {
                float x[4];
                for (int k = 0; k < 4; ++k)
                    x[k] = pcm[2*std::max(0, std::min(end-1, index+k-1))+c];
                live[v.track][c] += hermite(x[0],x[1],x[2],x[3],float(v.pos-index))*
                                    v.velocity*v.env;
            }
            v.pos += v.step;
        }
        float mix[2]{};
        for (unsigned t = 0; t < TrackCount; ++t) {
            auto& track = tracks[t];
            for (unsigned c = 0; c < 2; ++c) {
                const size_t pos = size_t(cursor)*2+c;
                const float tape = playing && track.recorded ? track.tape[pos] : 0;
                if (recording && t == selected)
                    track.tape[pos] = clip(tape + live[t][c]);
                if (!track.muted) mix[c] += (live[t][c] + tape)*track.volume;
            }
            if (recording && t == selected) track.recorded = true;
        }
        if (playing && click) {
            const unsigned beat = SampleRate*60/bpm;
            const unsigned tick = cursor%beat;
            if (tick < 240) {
                const float sound = .12f * (1.f-tick/240.f) * std::sin(tick*.22f);
                mix[0] += sound; mix[1] += sound;
            }
        }
        for (unsigned c = 0; c < 2; ++c) {
            const float delayed = echo[echoPos+c];
            echo[echoPos+c] = clip(mix[c] + delayed*.35f);
            out[f*2+c] = clip((mix[c] + delayed*delay)*master);
        }
        echoPos = (echoPos+2)%echo.size();
        if (playing) cursor = (cursor+1)%length;
    }
}
void MidiParser::feed(uint8_t byte) {
    if (byte >= 0xf8) { engine.midi(byte,0,0); return; }
    if (byte & 0x80) {
        status = byte < 0xf0 ? byte : 0; count = 0; return;
    }
    if (!status) return;
    data[count++] = byte;
    const unsigned needed = (status&0xe0) == 0xc0 ? 1 : 2;
    if (count == needed) { engine.midi(status,data[0],needed==2?data[1]:0); count=0; }
}
}
