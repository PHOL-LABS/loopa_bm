// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"
#include "storage.h"
#include "controls.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>
using namespace loopa;
namespace {
Sample tone(unsigned frames=4096) {
    Sample s; s.pcm.resize(frames*2);
    for (unsigned i=0;i<frames;++i) {
        s.pcm[i*2]=.4f*std::sin(i*.1f);
        s.pcm[i*2+1]=-.2f*std::sin(i*.1f);
    }
    return s;
}
float energy(const std::vector<float>& v) { float e=0; for (float x:v) { assert(std::isfinite(x)); e+=std::fabs(x); } return e; }
void word(std::ofstream& f,uint32_t v,unsigned bytes) {
    for (unsigned i=0;i<bytes;++i) f.put(char(v>>(i*8)));
}
void wav(const char* name,unsigned bits,unsigned channels) {
    std::ofstream f(name,std::ios::binary); unsigned align=bits/8*channels;
    f.write("RIFF",4); word(f,48+8*align,4); f.write("WAVEJUNK",8);
    word(f,1,4); f.put('x'); f.put(0); // odd chunk with pad
    f.write("fmt ",4); word(f,16,4); word(f,1,2); word(f,channels,2);
    word(f,44100,4); word(f,44100*align,4); word(f,align,2); word(f,bits,2);
    f.write("data",4); word(f,8*align,4);
    for (unsigned i=0;i<8;++i) for (unsigned c=0;c<channels;++c)
        word(f,c?0xc00000:0x400000,bits/8); // for 24-bit: +/- 0.5, +/-0.25
}
}
int main(int argc, char** argv) {
    QuadratureDecoder encoder;
    assert(encoder.update(1)==0); assert(encoder.update(0)==0);
    assert(encoder.update(2)==0); assert(encoder.update(3)==1);
    assert(encoder.update(2)==0); assert(encoder.update(0)==0);
    assert(encoder.update(1)==0); assert(encoder.update(3)==-1);
    for (unsigned n=0;n<20;++n) { assert(encoder.update(2)==0); assert(encoder.update(3)==0); }
    assert(encoder.update(0)==0); assert(encoder.update(3)==0); // invalid transitions
    std::vector<float> out(1024);
    // Firmware must reach the display before allocating the large tape bank.
    Engine deferred(128,true);
    for (const auto& track:deferred.tracks) assert(track.tape.empty());
    deferred.allocateBuffers();
    for (const auto& track:deferred.tracks) assert(track.tape.size()==256);
    assert(deferred.setSample(0,tone()));
    deferred.midi(0x90,60,100); deferred.record();
    deferred.render(out.data(),128);
    assert(energy(deferred.tracks[0].tape)>0);
    Engine e;
    assert(e.loopFrames()==96000);
    assert(e.setSample(0,tone()));
    e.midi(0x90,60,127); e.render(out.data(),512);
    assert(energy(out)>10);
    assert(out[600]*out[601]<0); // preserve stereo, don't collapse to mono
    e.midi(0x90,60,0); e.render(out.data(),512);
    for (unsigned i=0;i<5;++i) e.render(out.data(),512);
    assert(energy(out)==0);

    // DIN running status, real-time interleaving, system-common cancellation.
    MidiParser parser(e);
    parser.feed(0x90); parser.feed(60); parser.feed(0xf8); parser.feed(100);
    e.render(out.data(),512); assert(energy(out)>0);
    parser.feed(60); parser.feed(0);
    for (unsigned i=0;i<6;++i) e.render(out.data(),512);
    assert(energy(out)==0);
    parser.feed(0xf0); parser.feed(60); parser.feed(100); parser.feed(0xf7);
    e.render(out.data(),512); assert(energy(out)==0);

    assert(e.setTempo(240)); assert(e.setBars(1));
    const unsigned length=e.loopFrames();
    std::vector<float> first(length*2), second(length*2);
    e.record(); e.midi(0x90,60,127); e.render(first.data(),length); e.record();
    assert(e.tracks[0].recorded && !e.recording && e.position()==0);
    e.render(second.data(),length);
    assert(first==second); // one complete tape traversal repeats sample-exactly
    assert(!e.setTempo(100)); // never reinterpret existing tape length
    const float before=energy(second);
    e.record(); e.midi(0x90,60,127); e.render(first.data(),length); e.record();
    e.render(second.data(),length); assert(energy(second)>before);
    e.tracks[0].muted=true; e.render(out.data(),512); assert(energy(out)==0);
    e.tracks[0].muted=false;
    e.play(false);

    assert(saveProject("test.lpa",e));
    Engine loaded;
    assert(loadProject("test.lpa",loaded));
    assert(loaded.tracks[0].tape==e.tracks[0].tape);
    assert(loaded.tracks[0].sample.pcm==e.tracks[0].sample.pcm);
    assert(loaded.tempo()==240 && !loaded.playing);
    // Existing save survives failed/truncated loads, and a second save has backup.
    assert(saveProject("test.lpa",loaded));
    FILE* backup=fopen("test.lpa.bak","rb"); assert(backup); fclose(backup);
    { std::ofstream bad("bad.lpa",std::ios::binary); bad.write("LPBM0001",8); }
    assert(!loadProject("bad.lpa",loaded));
    assert(loaded.tracks[0].recorded && loaded.tempo()==240);

    for (unsigned bits : {16U,24U}) for (unsigned channels : {1U,2U}) {
        wav("test.wav",bits,channels); Sample sample;
        assert(loadWav("test.wav",sample));
        assert(sample.pcm.size()==16 && sample.rate==44100);
        if (bits==24) assert(std::fabs(sample.pcm[0]-.5f)<.0001f);
        if (channels==1) assert(sample.pcm[0]==sample.pcm[1]);
    }
    Sample sample=tone(); auto previous=sample.pcm;
    for (const char* path : {"../../legacy/res/samples/Bowed Bass/BowedBass_60.wav",
                             "../../legacy/res/samples/DnB Kit/Kick_65.wav",
                             "../../legacy/res/samples/DnB Kit/Snare_66.wav",
                             "../../legacy/res/samples/DnB Kit/ClosedHH_67.wav"}) {
        Sample bundled;
        assert(loadWav(path,bundled));
        assert(!bundled.pcm.empty());
    }
    { std::ofstream f("test.wav",std::ios::binary); f.write("RIFF",4); }
    assert(!loadWav("test.wav",sample)); assert(sample.pcm==previous);

    e.clear(0); assert(!e.tracks[0].recorded);
    assert(e.setTempo(40)); assert(!e.setBars(8)); // 48 seconds exceeds RAM cap
    assert(e.setBars(4));
    Sample invalid; assert(!e.setSample(0,std::move(invalid)));
    // Exercise the actual delivered bank through the firmware loader and audio
    // renderer, including octave transposition, rather than just WAV headers.
    Engine player(4096);
    std::vector<float> audition(8192);
    for (int i=1; i<argc; ++i) {
        Sample bankSample;
        assert(loadWav(argv[i],bankSample));
        assert(player.setSample(0,std::move(bankSample)));
        player.panic(); player.midi(0x90,60,100);
        player.render(audition.data(),4096);
        assert(energy(audition)>0);
        player.panic(); player.midi(0x90,72,100);
        player.render(audition.data(),4096);
        assert(energy(audition)>0);
    }
    // All channels, voice stealing and extreme transpositions stay bounded.
    assert(e.setSample(3,tone(4)));
    for (unsigned n=0;n<128;++n) e.midi(0x93,uint8_t(n),127);
    e.render(out.data(),512); energy(out);
    for (float v:out) assert(std::fabs(v)<=1);
    remove("test.lpa"); remove("test.lpa.bak"); remove("bad.lpa"); remove("test.wav");
    puts("PASS: encoder, stereo sampler, MIDI parser, loop/overdub/mute, project round-trip, WAV validation");
}
