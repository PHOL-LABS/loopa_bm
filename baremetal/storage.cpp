// SPDX-License-Identifier: GPL-3.0-or-later
#include "storage.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <utility>
#include <algorithm>

namespace loopa {
namespace {
unsigned le16(const unsigned char* p) { return p[0] | unsigned(p[1])<<8; }
uint32_t le32(const unsigned char* p) { return le16(p) | uint32_t(le16(p+2))<<16; }
bool read(FILE* f, void* p, size_t n) { return n==0 || fread(p,1,n,f)==n; }
bool write(FILE* f, const void* p, size_t n) { return n==0 || fwrite(p,1,n,f)==n; }
bool word(FILE* f, uint32_t value) {
    unsigned char b[4] = {uint8_t(value),uint8_t(value>>8),uint8_t(value>>16),uint8_t(value>>24)};
    return write(f,b,4);
}
bool word(FILE* f, uint32_t* value) {
    unsigned char b[4]; if (!read(f,b,4)) return false; *value=le32(b); return true;
}
bool floats(FILE* f, std::vector<float>& data, unsigned count) {
    data.resize(count);
    if (!read(f,data.data(),size_t(count)*sizeof(float))) return false;
    for (float v : data) if (!std::isfinite(v) || std::fabs(v)>1.f) return false;
    return true;
}
bool scalar(FILE* f, float& v) {
    return read(f,&v,sizeof(v)) && std::isfinite(v) && v>=0 && v<=1;
}
}
bool loadWav(const char* path, Sample& result) {
    FILE* f = fopen(path,"rb"); if (!f) return false;
    Sample sample;
    unsigned char h[16];
    bool ok = read(f,h,12) && !memcmp(h,"RIFF",4) && !memcmp(h+8,"WAVE",4);
    unsigned channels=0, bits=0, align=0;
    long dataPos=0; uint32_t dataSize=0;
    // RIFF chunks may include metadata and odd-byte padding.
    for (unsigned chunks=0; ok && chunks<256 && (!channels || !dataPos); ++chunks) {
        if (!read(f,h,8)) { ok=false; break; }
        const uint32_t n=le32(h+4);
        const long start=ftell(f);
        if (n>0x10000000 || start<0) { ok=false; break; }
        if (!memcmp(h,"fmt ",4)) {
            ok=n>=16 && read(f,h,16) && le16(h)==1;
            if (ok) {
                channels=le16(h+2); sample.rate=le32(h+4);
                align=le16(h+12); bits=le16(h+14);
            }
        } else if (!memcmp(h,"data",4)) { dataPos=start; dataSize=n; }
        if (fseek(f,start+long(n)+(n&1),SEEK_SET)) ok=false;
    }
    ok = ok && dataPos && (channels==1 || channels==2) && (bits==16 || bits==24) &&
         align==channels*bits/8 && sample.rate>=8000 && sample.rate<=192000 &&
         dataSize%align==0 && dataSize/align>=4 && dataSize/align<=MaxSampleFrames;
    if (ok) {
        const unsigned frames=dataSize/align;
        sample.pcm.resize(size_t(frames)*2);
        ok=fseek(f,dataPos,SEEK_SET)==0;
        unsigned char buffer[6144];
        for (unsigned frame=0; ok && frame<frames;) {
            const unsigned batch=std::min(frames-frame,unsigned(sizeof(buffer)/align));
            ok=read(f,buffer,size_t(batch)*align);
            if (!ok) break;
            for (unsigned j=0;j<batch;++j) for (unsigned c=0;c<2;++c) {
                const auto* p=buffer+j*align+(c%channels)*(bits/8);
                int32_t v=bits==16 ? int16_t(le16(p)) :
                    int32_t(uint32_t(p[0])<<8 | uint32_t(p[1])<<16 | uint32_t(p[2])<<24);
                sample.pcm[(frame+j)*2+c]=bits==16 ? v/32768.f : v/2147483648.f;
            }
            frame+=batch;
        }
    }
    fclose(f);
    if (ok) result=std::move(sample);
    return ok;
}
bool saveProject(const char* path, const Engine& e) {
    const std::string temp=std::string(path)+".tmp", backup=std::string(path)+".bak";
    FILE* f=fopen(temp.c_str(),"wb"); if (!f) return false;
    bool ok=write(f,"LPBM0001",8) && word(f,e.tempo()) && word(f,e.bars()) &&
        word(f,e.loopFrames()) && word(f,e.selected) &&
        write(f,&e.master,4) && write(f,&e.delay,4) && word(f,unsigned(e.click));
    for (const auto& t : e.tracks) {
        ok=ok && write(f,&t.volume,4) && word(f,unsigned(t.muted)) &&
            word(f,unsigned(t.recorded)) && word(f,t.sample.rate) &&
            word(f,t.sample.root) && word(f,uint32_t(t.sample.pcm.size())) &&
            write(f,t.sample.pcm.data(),t.sample.pcm.size()*4);
        if (t.recorded) ok=ok && write(f,t.tape.data(),size_t(e.loopFrames())*8);
    }
    if (fflush(f)) ok=false;
    if (fclose(f)) ok=false;
    if (!ok) { remove(temp.c_str()); return false; }
    // Keep the previous complete project recoverable if FAT rename is interrupted.
    remove(backup.c_str());
    FILE* previous=fopen(path,"rb");
    const bool exists=previous!=nullptr;
    if (previous) fclose(previous);
    if (exists && rename(path,backup.c_str())) return false;
    if (rename(temp.c_str(),path)) {
        if (exists) rename(backup.c_str(),path);
        return false;
    }
    return true;
}
bool loadProject(const char* path, Engine& engine) {
    FILE* f=fopen(path,"rb"); if (!f) return false;
    char magic[8]; uint32_t bpm=0,bars=0,length=0,selected=0,click=0;
    bool ok=read(f,magic,8) && !memcmp(magic,"LPBM0001",8) && word(f,&bpm) &&
        word(f,&bars) && word(f,&length) && word(f,&selected);
    Engine next;
    ok=ok && next.setTempo(bpm) && next.setBars(bars) && length==next.loopFrames() &&
        selected<TrackCount && scalar(f,next.master) && scalar(f,next.delay) &&
        word(f,&click) && click<=1;
    next.selected=selected; next.click=click!=0;
    for (auto& t : next.tracks) {
        uint32_t muted=0,recorded=0,rate=0,root=0,count=0;
        ok=ok && scalar(f,t.volume) && word(f,&muted) && muted<=1 &&
            word(f,&recorded) && recorded<=1 && word(f,&rate) && rate>=8000 &&
            rate<=192000 && word(f,&root) && root<=127 && word(f,&count) &&
            count<=MaxSampleFrames*2 && count%2==0 && (count==0 || count>=8);
        if (!ok) break;
        t.muted=muted!=0; t.recorded=recorded!=0;
        t.sample.rate=rate; t.sample.root=root;
        ok=floats(f,t.sample.pcm,count);
        if (ok && t.recorded) {
            // Read only loop length; retain full preallocated tape capacity.
            ok=read(f,t.tape.data(),size_t(length)*8);
            for (size_t i=0;ok && i<size_t(length)*2;++i)
                ok=std::isfinite(t.tape[i]) && std::fabs(t.tape[i])<=1.f;
        }
    }
    if (ok) ok=fgetc(f)==EOF && !ferror(f);
    fclose(f);
    if (ok) engine=std::move(next); // failed reads leave the current project intact
    return ok;
}
}
