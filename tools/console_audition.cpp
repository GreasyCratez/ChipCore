// SPDX-License-Identifier: MIT
// Turn an actual converted DMC or wave-RAM image into an MPC-importable WAV
// through the same low-level DAC, mixer and output model as the instrument.
#include "../core/console.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {
constexpr unsigned rate=44100;
int integer(const char* s,int lo,int hi) {
    int n=0;auto end=s+std::strlen(s);auto r=std::from_chars(s,end,n);
    if(r.ec!=std::errc{}||r.ptr!=end||n<lo||n>hi) throw std::runtime_error("invalid control value");
    return n;
}
void le(std::FILE* f,unsigned v,int bytes) {
    for(int i=0;i<bytes;++i) {
        if(std::fputc(int(v&255),f)==EOF) throw std::runtime_error("write failed");
        v>>=8;
    }
}
void tag(std::FILE* f,const char* s) {
    if(std::fwrite(s,1,4,f)!=4) throw std::runtime_error("write failed");
}
int run(int argc,char** argv) {
    if(argc!=6) throw std::runtime_error(
        "usage: console-audition ntsc|pal source.dmc RATE_INDEX INITIAL_DAC new.wav\n"
        "   or: console-audition dmg|cgb source.bin MIDI_NOTE LENGTH_MS new.wav");
    std::string mode=argv[1];
    bool wave=mode=="dmg"||mode=="cgb";
    if(!wave&&mode!="ntsc"&&mode!="pal") throw std::runtime_error("unknown chip");
    if(!std::filesystem::is_regular_file(argv[2])) throw std::runtime_error("input is not a regular file");
    // The limit is a chip memory property, not the size declared by the input.
    std::array<uint8_t,4082> bytes{};
    std::ifstream in(argv[2],std::ios::binary);
    in.read(reinterpret_cast<char*>(bytes.data()),bytes.size());
    int n=int(in.gcount());
    if(in.bad()||!in.eof()||n==0|| (wave?n!=16:((n-1)%16!=0||n>4081)))
        throw std::runtime_error(wave?"wave RAM needs exactly 16 packed bytes":"DMC needs 16*n+1 bytes (1..4081)");
    int profile=wave?(mode=="dmg"?2:3):(mode=="ntsc"?0:1);
    chipcore::ConsoleBank bank;
    bank.prepare(profile,rate);
    unsigned frames;
    if(wave) {
        auto hz=440.*std::exp2((integer(argv[3],0,127)-69)/12.);
        frames=(unsigned(integer(argv[4],1,10000))*rate+999)/1000;
        // Select patch zero, fill inactive wave RAM, then trigger CH3.
        bank.voice(2,1,hz,15,0,0,false);
        for(int i=0;i<16;++i) bank.setWaveByte(i,bytes[i]);
        bank.voice(2,1,hz,15,0,0,true);
    } else {
        int index=integer(argv[3],0,15),dac=integer(argv[4],0,127);
        bank.loadDmc(bytes.data(),n);bank.startDmc(index,dac,false);
        const double clock=profile?26601712.5/16.:236250000./132.;
        frames=unsigned(std::ceil(n*8.*chipcore::console_detail::dmcPeriods[profile][index]*rate/clock))
               +rate/10; // include settling of the final held DAC level
    }
    // Exclusive create: never destroy another recording, including a same-file input.
    std::FILE* out=std::fopen(argv[5],"wbx");
    if(!out) throw std::runtime_error("cannot create new output (already exists or not writable)");
    try {
        tag(out,"RIFF"); le(out,36+2*frames,4);tag(out,"WAVE");tag(out,"fmt ");le(out,16,4);
        le(out,1,2);le(out,1,2);le(out,rate,4);le(out,2*rate,4);le(out,2,2);le(out,16,2);
        tag(out,"data");le(out,2*frames,4);
        for(unsigned j=0;j<frames;++j) {
            float s=bank.sample();
            if(!std::isfinite(s)) throw std::runtime_error("nonfinite DAC output");
            le(out,uint16_t(std::lround(32767.f*std::clamp(s,-1.f,1.f))),2);
        }
        bool ok=std::fclose(out)==0;out=nullptr;
        if(!ok) throw std::runtime_error("failed to finish WAV");
    } catch(...) {
        if(out) std::fclose(out);
        std::remove(argv[5]);throw;
    }
    std::printf("%d bytes, %u mono frames at %u Hz\n",n,frames,rate);return 0;
}
}
int main(int argc,char** argv) {
    try {return run(argc,argv);}
    catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 2;}
}
