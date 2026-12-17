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
    // 0.3.0: eight chip registers whose meaning follows the selected chip (see chip_controls.h),
    // the FX bus (now on every chip) and the console-style arpeggiator.
    ChipA, ChipB, ChipC, ChipD, ChipE, ChipF, ChipG, ChipH,
    EchoFeedback, EchoDamp, Crush, Downsample, Cutoff, Resonance, ArpMode, ArpOrder,
    // 0.4.0: macro lanes. Three 8-step lanes (volume, pitch, shape) that play per note, one step every
    // Macro Speed ticks, the way tracker drivers' instrument macros did. Mode 0 = lane off.
    MacroSpeed, VolMode, PitchMode, ShapeMode,
    VolStep1, VolStep2, VolStep3, VolStep4, VolStep5, VolStep6, VolStep7, VolStep8,
    PitchStep1, PitchStep2, PitchStep3, PitchStep4, PitchStep5, PitchStep6, PitchStep7, PitchStep8,
    ShapeStep1, ShapeStep2, ShapeStep3, ShapeStep4, ShapeStep5, ShapeStep6, ShapeStep7, ShapeStep8,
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
    "2A03 NTSC", "2A07 PAL", "Pocket DMG", "Pocket CGB", "3-8910", "76489", "Keygen",
    "2612 FM", "6581", "Beeper", "Block 25" // 0.3.0, appended
};
inline constexpr int kChipCount = sizeof(chips)/sizeof(chips[0]);
static_assert(kChipCount == 11, "update the Chip parameter range (tools/patch_exchange.py needs literals)");
inline constexpr const char* lanes[] = {"Tone","Color","Noise"};
inline constexpr const char* stacks[] = {"Single","Dual"};
inline constexpr const char* clocks[] = {"PAL 50","NTSC 60","Host x24","Fast 100","Game 20","Redstone 10"};
inline constexpr const char* arpModes[] = {"Table","Chord","Chord 2 Oct","Chord 3 Oct"};
inline constexpr const char* arpOrders[] = {"Up","Down","Up/Down","Played","Random"};
inline constexpr const char* macroModes[] = {"Off","Once","Loop 1","Loop 2","Loop 3","Loop 4","Loop 5","Loop 6","Loop 7","Loop 8"};
inline constexpr const char* pins[] = {"Low","Mid","High"};
inline constexpr const char* onOff[] = {"Off","On"};
inline constexpr Parameter params[kParamCount] = {
    {"vol","Volume",0,100,75,0,nullptr,"%"},
    {"chip","Chip",0,10,0,11,chips}, {"lane","Lane",0,2,0,3,lanes},
    {"shape","Shape",0,3,1,4}, {"stack","Stack",0,1,0,2,stacks},
    {"level","Level",0,15,13,16}, {"noise","Noise Rate",0,15,5,16},
    {"decay","Decay",0,8,0,9},
    {"s1","Step 1",-24,24,0,49,nullptr,"st"}, {"s2","Step 2",-24,24,3,49,nullptr,"st"},
    {"s3","Step 3",-24,24,7,49,nullptr,"st"}, {"s4","Step 4",-24,24,12,49,nullptr,"st"},
    {"length","Length",1,4,4,4}, {"ticks","Ticks",1,24,3,24},
    {"clock","Clock",0,5,0,6,clocks}, {"run","Run",0,1,0,2,onOff},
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
    {"d_wide","Wide",0,1,1,2,onOff}, {"d_pong","Echo Pong",0,1,1,2,onOff},
    // 0.3.0. Chip A..H are 4-bit registers (0..15); 0 always means "as 0.2.0" / the patch value.
    {"c_a","Chip A",0,15,0,16}, {"c_b","Chip B",0,15,0,16}, {"c_c","Chip C",0,15,0,16},
    {"c_d","Chip D",0,15,0,16}, {"c_e","Chip E",0,15,0,16}, {"c_f","Chip F",0,15,0,16},
    {"c_g","Chip G",0,15,0,16}, {"c_h","Chip H",0,15,0,16},
    {"echo_fb","Echo Fdbk",0,100,0,0,nullptr,"%"},     // 0 = auto (0.2.0: follows Echo)
    {"echo_dmp","Echo Damp",0,100,0,0,nullptr,"%"},    // low-pass inside the echo loop
    {"crush","Crush",0,15,0,16},                       // 0 off, else DAC bits 16 - n
    {"dsamp","Downsample",0,15,0,16},                  // 0 off, else hold n + 1 samples
    {"cutoff","Cutoff",0,100,100,0,nullptr,"%"},       // bus low-pass, 100 = open
    {"reso","Resonance",0,100,0,0,nullptr,"%"},
    {"arp_mode","Arp Mode",0,3,0,4,arpModes},          // Table = 0.2.0 step table
    {"arp_ord","Arp Order",0,4,0,5,arpOrders},
    // 0.4.0 macro lanes. Off = the lane does nothing (every patch before 0.4.0 sounds as it did).
    // Once = play steps 1..8 then hold step 8; Loop n = after step 8 jump back to step n.
    {"m_speed","Macro Speed",1,12,2,12,nullptr,"tk"},
    {"m_vol","Vol Macro",0,9,0,10,macroModes}, {"m_pitch","Pitch Macro",0,9,0,10,macroModes},
    {"m_shape","Shape Macro",0,9,0,10,macroModes},
    {"mv1","Vol Step 1",0,15,15,16}, {"mv2","Vol Step 2",0,15,15,16}, {"mv3","Vol Step 3",0,15,15,16},
    {"mv4","Vol Step 4",0,15,15,16}, {"mv5","Vol Step 5",0,15,15,16}, {"mv6","Vol Step 6",0,15,15,16},
    {"mv7","Vol Step 7",0,15,15,16}, {"mv8","Vol Step 8",0,15,15,16},
    {"mp1","Pitch Step 1",-24,24,0,49,nullptr,"st"}, {"mp2","Pitch Step 2",-24,24,0,49,nullptr,"st"},
    {"mp3","Pitch Step 3",-24,24,0,49,nullptr,"st"}, {"mp4","Pitch Step 4",-24,24,0,49,nullptr,"st"},
    {"mp5","Pitch Step 5",-24,24,0,49,nullptr,"st"}, {"mp6","Pitch Step 6",-24,24,0,49,nullptr,"st"},
    {"mp7","Pitch Step 7",-24,24,0,49,nullptr,"st"}, {"mp8","Pitch Step 8",-24,24,0,49,nullptr,"st"},
    {"md1","Shape Step 1",0,3,1,4}, {"md2","Shape Step 2",0,3,1,4}, {"md3","Shape Step 3",0,3,1,4},
    {"md4","Shape Step 4",0,3,1,4}, {"md5","Shape Step 5",0,3,1,4}, {"md6","Shape Step 6",0,3,1,4},
    {"md7","Shape Step 7",0,3,1,4}, {"md8","Shape Step 8",0,3,1,4}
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
    patch("Bent: Bad Checksum", {{Chip,6},{Lane,1},{Shape,2},{PwmDepth,70},{ClockLift,22},{GateTear,25},{BusBleed,35},{Echo,40},{Bend,1}}),
    // 0.3.0: new chips, CHIP page registers, chord arpeggios and the FX bus. Appended.
    patch("Blast Bass", {{Chip,7},{Shape,0},{Level,15},{DMono,1},{DGlide,1}}),
    patch("Zone Lead", {{Chip,7},{Shape,1},{Vibrato,3},{VibSpeed,6},{Echo,25},{EchoTicks,3},{EchoDamp,40}}),
    patch("Tine Piano", {{Chip,7},{Shape,2},{ChipG,6}}),
    patch("Spin Brass", {{Chip,7},{Shape,3},{ChipH,4}}),
    patch("Channel 3 Bells", {{Chip,7},{Lane,1},{Shape,2},{ChipG,4},{Echo,30},{EchoTicks,4},{EchoDamp,50}}),
    patch("DAC Kick", {{Chip,7},{Lane,2},{Shape,0},{Level,15}}),
    patch("DAC Snare", {{Chip,7},{Lane,2},{Shape,1},{Level,14}}),
    patch("Breadbin Bass", {{Chip,8},{Shape,2},{ChipA,4},{ChipB,6},{ChipC,6},{ChipD,9},{DMono,1},{DGlide,1}}),
    patch("Ninety Lead", {{Chip,8},{Shape,1},{ChipC,11},{ChipD,6},{ChipF,6},{ChipG,4},{Vibrato,3},{VibSpeed,5}}),
    patch("Chord Machine", {{Chip,8},{Shape,2},{ChipB,8},{Run,1},{ArpMode,1},{Ticks,1},{Clock,0}}),
    patch("Combo Organ", {{Chip,8},{Lane,1},{Shape,0},{ChipH,3}}),
    patch("Home Kit Kick", {{Chip,8},{Lane,2},{Shape,0}}),
    patch("Home Kit Snare", {{Chip,8},{Lane,2},{Shape,1},{ChipH,4}}),
    patch("Speaker Chords", {{Chip,9},{Shape,0}}),
    patch("Pin Pulse Poly", {{Chip,9},{Lane,1},{ChipB,3},{ChipD,4}}),
    patch("Speaker Ticks", {{Chip,9},{Lane,2},{Shape,1}}),
    patch("Block Harp", {{Chip,10},{Shape,0},{Echo,20},{EchoTicks,2},{EchoDamp,60}}),
    patch("Block Bells", {{Chip,10},{Shape,2}}),
    patch("Redstone Loop", {{Chip,10},{Lane,1},{Shape,2},{Run,1},{Clock,5},{Ticks,2},{Step2,7},{Step3,12},{Step4,4}}),
    patch("Block Kit", {{Chip,10},{Lane,2},{Shape,0}}),
    patch("Laser Sweep", {{Chip,0},{ChipC,3},{ChipD,2},{ChipE,9}}),
    patch("Duty Wah Lead", {{Chip,0},{ChipA,4},{Vibrato,2},{VibSpeed,6}}),
    patch("Cart Chords", {{Chip,0},{Shape,1},{Run,1},{ArpMode,1},{Ticks,1},{Clock,1},{ChipB,3}}),
    patch("Buzzer Bass", {{Chip,4},{Lane,1},{Shape,0},{ChipD,2},{DMono,1}}),
    patch("Pocket Swell", {{Chip,2},{Shape,2},{ChipB,11}}),
    patch("Crushed Cart", {{Chip,0},{Shape,2},{Crush,10},{Downsample,3},{Cutoff,55},{Resonance,40},{Echo,30},{EchoFeedback,55}}),
    // 0.4.0: macro lanes. Appended.
    patch("Pluck Macro", {{Chip,0},{VolMode,1},{MacroSpeed,2},{VolStep1,15},{VolStep2,13},{VolStep3,10},{VolStep4,8},
                          {VolStep5,6},{VolStep6,4},{VolStep7,2},{VolStep8,0}}),
    patch("Laser Drop", {{Chip,0},{Shape,2},{PitchMode,1},{MacroSpeed,1},{PitchStep1,12},{PitchStep2,9},{PitchStep3,6},
                         {PitchStep4,3},{PitchStep5,0},{PitchStep6,-2},{PitchStep7,-4},{PitchStep8,-6},{VolMode,1},
                         {VolStep2,15},{VolStep5,12},{VolStep7,8},{VolStep8,5}}),
    patch("Duty Sweep", {{Chip,0},{ShapeMode,2},{MacroSpeed,3},{ShapeStep1,0},{ShapeStep2,1},{ShapeStep3,2},{ShapeStep4,3},
                         {ShapeStep5,3},{ShapeStep6,2},{ShapeStep7,1},{ShapeStep8,0}}),
    patch("Wah Bass", {{Chip,2},{DMono,1},{ShapeMode,2},{MacroSpeed,2},{ShapeStep1,0},{ShapeStep2,1},{ShapeStep3,2},
                       {ShapeStep4,3},{ShapeStep5,2},{ShapeStep6,1},{ShapeStep7,0},{ShapeStep8,0}}),
    patch("Chip Arp Macro", {{Chip,4},{Level,15},{PitchMode,2},{MacroSpeed,1},{PitchStep1,0},{PitchStep2,4},{PitchStep3,7},
                             {PitchStep4,12},{PitchStep5,7},{PitchStep6,4},{PitchStep7,0},{PitchStep8,0}}),
    patch("Siren Loop", {{Chip,5},{PitchMode,2},{MacroSpeed,2},{PitchStep1,0},{PitchStep2,2},{PitchStep3,4},{PitchStep4,6},
                         {PitchStep5,8},{PitchStep6,6},{PitchStep7,4},{PitchStep8,2},{Level,14}}),
    patch("Gated Pulse", {{Chip,0},{Shape,0},{VolMode,2},{MacroSpeed,2},{VolStep1,15},{VolStep2,15},{VolStep3,0},{VolStep4,0},
                          {VolStep5,15},{VolStep6,9},{VolStep7,0},{VolStep8,0}}),
    patch("Tremolo Lead", {{Chip,2},{VolMode,2},{MacroSpeed,1},{VolStep1,15},{VolStep2,13},{VolStep3,10},{VolStep4,13},
                           {VolStep5,15},{VolStep6,13},{VolStep7,10},{VolStep8,13},{Vibrato,2},{VibSpeed,6}})
};
inline constexpr int kProgramCount = sizeof(programs)/sizeof(programs[0]);
// KEYGEN pan trim per factory program, in dB (+ = the program's lone lead sat that far left).
// The Wide matrix (L R R L at 100/60) parks the first channel's note left; the engine tilts
// L/R by this much (power-neutral for a single note) so each program sits centred while it
// keeps its own channel spread. Measured: summed L/R RMS of notes 48/60/72, vel 110, 1 s.
// Indexed like programs[]. Only applied while Wide is on and the settings still are a factory program.
inline constexpr float kPanTrim[kProgramCount] = {
    0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f,
    0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f,
    0.000f, 4.565f, 5.089f, 4.447f, 4.437f, 4.437f, 4.437f, 4.437f,
    4.372f, 4.437f, 0.000f, 0.000f, 4.600f, 4.812f, 0.000f, 0.000f,
    0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f,
    0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f,
    0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f,
    0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f   // 0.4.0 macro programs
};
static_assert(sizeof(kPanTrim)/sizeof(kPanTrim[0])==kProgramCount, "kPanTrim must have one entry per program");
} // namespace chipcore
