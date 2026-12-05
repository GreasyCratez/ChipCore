// SPDX-License-Identifier: MIT
// Plain-value patch vocabulary. The MPC, desktop wrapper, renderer and test
// harness all consume these declarations. Append ids/programs; never renumber.
#pragma once
#include <array>
#include <initializer_list>

namespace chipcore {
enum Index {
    Volume, Chip, Lane, Shape, Stack, Level, Noise, Decay,
    Step1, Step2, Step3, Step4, Length, Ticks, Clock, Run,
    ClockLift, DataLine, RowShort, TickDrag, GateTear, BusBleed, Pins, Bend,
    // 0.2.0: the KEYGEN page (Serial..Echo Ticks) and the DIP switch bank.
    Serial, PwmDepth, FilterSweep, SweepTime, Vibrato, VibSpeed, Echo, EchoTicks,
    DVelocity, DMono, DGlide, DBounce, DKeySync, DLed, DWide, DPong,
    kParamCount
};
struct Parameter {
    const char *id, *name;
    float min, max, def;
    int steps; // 0 continuous; otherwise number of equally spaced positions
    const char* const* labels = nullptr;
    const char* unit = "";
};
inline constexpr const char* chips[] = {
    "2A03 NTSC", "2A07 PAL", "Pocket DMG", "Pocket CGB", "3-8910", "76489", "Keygen"
};
inline constexpr const char* lanes[] = {"Tone","Color","Noise"};
inline constexpr const char* stacks[] = {"Single","Dual"};
inline constexpr const char* clocks[] = {"PAL 50","NTSC 60","Host x24","Fast 100"};
inline constexpr const char* pins[] = {"Low","Mid","High"};
inline constexpr const char* onOff[] = {"Off","On"};
inline constexpr Parameter params[kParamCount] = {
    {"vol","Volume",0,100,75,0,nullptr,"%"},
    {"chip","Chip",0,6,0,7,chips}, {"lane","Lane",0,2,0,3,lanes},
    {"shape","Shape",0,3,1,4}, {"stack","Stack",0,1,0,2,stacks},
    {"level","Level",0,15,13,16}, {"noise","Noise Rate",0,15,5,16},
    {"decay","Decay",0,8,0,9},
    {"s1","Step 1",-24,24,0,49,nullptr,"st"}, {"s2","Step 2",-24,24,3,49,nullptr,"st"},
    {"s3","Step 3",-24,24,7,49,nullptr,"st"}, {"s4","Step 4",-24,24,12,49,nullptr,"st"},
    {"length","Length",1,4,4,4}, {"ticks","Ticks",1,24,3,24},
    {"clock","Clock",0,3,0,4,clocks}, {"run","Run",0,1,0,2,onOff},
    {"b_clock","Clock Lift",0,100,0,0,nullptr,"%"},
    {"b_data","Data Line",0,100,0,0,nullptr,"%"},
    {"b_row","Row Short",0,100,0,0,nullptr,"%"},
    {"b_tick","Tick Drag",0,100,0,0,nullptr,"%"},
    {"b_gate","Gate Tear",0,100,0,0,nullptr,"%"},
    {"b_bleed","Bus Bleed",0,100,0,0,nullptr,"%"},
    {"b_pins","Pins",0,2,0,3,pins}, {"b_on","Bend",0,1,0,2,onOff},
    // KEYGEN chip only, except Vibrato / Vib Speed which every chip's driver applies per tick.
    {"k_serial","Serial",0,255,0,256},                 // 0 = off, else a generated performance list
    {"k_pwm","PWM Depth",0,100,40,0,nullptr,"%"},      // duty / phase-warp sweep depth
    {"k_flt","Filter Sweep",0,100,30,0,nullptr,"%"},   // table low-pass sweep depth
    {"k_time","Sweep Time",1,32,8,32,nullptr,"tk"},    // ticks per half sweep
    {"vib","Vibrato",0,15,0,16},                       // depth, 1/8 semitone steps
    {"vib_spd","Vib Speed",1,15,6,15},                 // tracker-style speed
    {"echo","Echo",0,100,0,0,nullptr,"%"},             // tick-locked echo (KEYGEN bus)
    {"echo_t","Echo Ticks",1,16,3,16,nullptr,"tk"},
    // DIP switches. Velocity, Mono, Glide and Bounce drive every chip; the rest are KEYGEN only.
    {"d_vel","Velocity",0,1,0,2,onOff}, {"d_mono","Mono",0,1,0,2,onOff},
    {"d_glide","Glide",0,1,0,2,onOff}, {"d_bounce","Bounce",0,1,0,2,onOff},
    {"d_sync","Key Sync",0,1,1,2,onOff}, {"d_led","LED Filter",0,1,0,2,onOff},
    {"d_wide","Wide",0,1,1,2,onOff}, {"d_pong","Echo Pong",0,1,1,2,onOff}
};

struct Program { const char* name; std::array<float,kParamCount> values{}; };
struct Edit { Index param; float value; };
constexpr Program patch(const char* name, std::initializer_list<Edit> edits) {
    Program p{name};
    for (int i=0;i<kParamCount;++i) p.values[i]=params[i].def;
    for (auto e:edits) p.values[e.param]=e.value;
    return p;
}
inline constexpr Program programs[] = {
    patch("Boot Pulse", {}),
    patch("Paper Crown", {{Shape,0},{Run,1},{Step2,4},{Step4,11},{Ticks,2},{Decay,6}}),
    patch("Underpass", {{Lane,1},{Chip,1},{Level,15}}),
    patch("Cart Ticks", {{Lane,2},{Noise,3},{Decay,1},{Level,15}}),
    patch("Long Division", {{Chip,2},{Shape,3},{Run,1},{Clock,2},{Ticks,4},{Step2,-5},{Step3,7},{Step4,0}}),
    patch("Phosphor Ink", {{Chip,2},{Lane,1},{Shape,2},{Level,15}}),
    patch("Glass Cable", {{Chip,3},{Lane,1},{Shape,3},{Run,1},{Length,3},{Step2,12},{Step3,19},{Ticks,5}}),
    patch("Pocket Static", {{Chip,3},{Lane,2},{Shape,1},{Decay,2},{Noise,5}}),
    patch("Telex Stab", {{Chip,4},{Decay,3},{Level,15}}),
    patch("Counterweight", {{Chip,4},{Lane,1},{Shape,2},{Run,1},{Length,2},{Step2,-12},{Ticks,9}}),
    patch("Foil Brush", {{Chip,4},{Lane,2},{Decay,2},{Noise,10}}),
    patch("Three Contacts", {{Chip,5},{Level,14},{Run,1},{Length,3},{Step2,5},{Step3,9},{Ticks,2}}),
    patch("Wire Spring", {{Chip,5},{Lane,1},{Noise,3},{Decay,5}}),
    patch("Double Socket", {{Chip,4},{Stack,1},{Decay,8},{Level,15}}),
    patch("Bent: Bad Address", {{Run,1},{Step2,7},{Step3,12},{Step4,-5},{Ticks,3},{RowShort,73},{TickDrag,35},{Pins,1},{Bend,1}}),
    patch("Bent: Lifted Rail", {{Chip,2},{Lane,1},{Level,15},{ClockLift,36},{BusBleed,40},{GateTear,28},{Bend,1}}),
    patch("Bent: One Bit Left", {{Chip,5},{Decay,5},{DataLine,80},{Pins,2},{TickDrag,25},{Bend,1}}),
    // 0.2.0: KEYGEN and the driver DIPs. Appended; the 17 above keep their numbers.
    patch("Serial Valid", {{Chip,6},{Shape,1},{Run,1},{Step2,4},{Step3,7},{Step4,12},{Ticks,1},{Serial,23},
                           {PwmDepth,30},{FilterSweep,55},{Vibrato,3},{Echo,35},{EchoTicks,3}}),
    patch("Copper Bars", {{Chip,6},{Shape,2},{PwmDepth,90},{SweepTime,6},{FilterSweep,0},{Vibrato,4},{VibSpeed,7},
                          {Echo,42},{EchoTicks,3},{DMono,1},{DGlide,1}}),
    patch("NFO Scroller", {{Chip,6},{Lane,1},{Shape,1},{FilterSweep,65},{SweepTime,16},{PwmDepth,20},{Echo,30},{EchoTicks,6},{Level,12}}),
    patch("Trainer Plus Five", {{Chip,6},{Shape,3},{Run,1},{Step2,3},{Step3,7},{Step4,10},{Ticks,1},{Serial,77},{PwmDepth,55},{Decay,4}}),
    patch("Loader Kick", {{Chip,6},{Lane,2},{Shape,0},{Level,15},{Noise,3}}),
    patch("Loader Snare", {{Chip,6},{Lane,2},{Shape,1},{Level,14},{Noise,4}}),
    patch("Loader Hat", {{Chip,6},{Lane,2},{Shape,2},{Level,12},{Noise,2}}),
    patch("Greetz Zap", {{Chip,6},{Lane,2},{Shape,3},{Level,13},{Noise,5},{Echo,25},{EchoTicks,2}}),
    patch("Install Bass", {{Chip,6},{Shape,2},{PwmDepth,60},{FilterSweep,70},{SweepTime,4},{DMono,1},{DGlide,1},{Level,15}}),
    patch("Slide Cart", {{Chip,0},{Shape,2},{Vibrato,3},{VibSpeed,5},{DMono,1},{DGlide,1},{DVelocity,1}}),
    patch("Bouncing Pocket", {{Chip,2},{Shape,1},{Run,1},{Length,4},{Step2,7},{Step3,12},{Step4,19},{Ticks,2},{DBounce,1},{Vibrato,2}}),
    patch("Bent: Cracked NFO", {{Chip,6},{Shape,1},{Run,1},{Step2,5},{Step3,12},{Ticks,2},{Serial,140},{Echo,30},
                                {DataLine,70},{RowShort,30},{Pins,1},{Bend,1}}),
    patch("Bent: Bad Checksum", {{Chip,6},{Lane,1},{Shape,2},{PwmDepth,70},{ClockLift,22},{GateTear,25},{BusBleed,35},{Echo,40},{Bend,1}})
};
inline constexpr int kProgramCount = sizeof(programs)/sizeof(programs[0]);
} // namespace chipcore
