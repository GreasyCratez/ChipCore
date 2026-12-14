# KEYGEN chip: research report (2026-12-11)

Scope: the KEYGEN chip in ChipCore (`core/keygen.h`, `core/fx.h`, driver in `core/instrument.h`).

**Evidence levels.** [S] = stated by a web source (listed at the end). [K] = general knowledge of the tracker/keygen scene that the web sources did NOT confirm. Treat [K] as informed opinion to check by ear against real tracks (keygenmusic.net / the archive.org "Essential Keygen Music" collection).

## What the sources say keygen music is

- Cracktro/keygen tunes came from the cracking scene meeting the demoscene; groups used them as ads, autoplaying loudly while the keygen was open [S].
- Almost always tracker modules (MOD, S3M, XM, IT), because they were tiny for dial-up [S]. Trackers load samples and mix in software, 4-8+ channels, so output does not depend on the sound card [S, HN comment].
- Sound: square/pulse/triangle leads, FM and wavetable arpeggios, driving chip drums, catchy hooks, fast upbeat tempo, narrow bandwidth, hard panning, simple drums [S, only one model-card source]. No source gives BPM.
- Techniques named: fast arpeggios faking chords, tiny single-cycle waveforms, noise bursts for percussion, pitch bends, phasing/chorus from the same line on two detuned channels [S, HN opinion, unverified].
- Style often followed the EDM of its year (house, trance, italo-influenced) [S, HN opinion].
- Tracks 1-3 minutes, looping [S].

## What we already get right

| Genre trait | In KEYGEN |
|---|---|
| Tiny single-cycle waves, no interpolation | 4-64 byte 8-bit tables, nearest-step playback |
| Timbre moves at the replay tick (AHX/SID feel) | PWM and filter sweep rebuilt per 50 Hz tick |
| Instrument "performance list" (noise attack, octave blips) | Seeded Serial list, speed control |
| Detuned duplicate = chorus/phasing | UNISON, 7 + 3n cents |
| Narrow bandwidth, grit | Wave Bits, bit crush, downsample, LED 3.3 kHz filter |
| Hard-ish panning | L R R L, softened to 100/60 on purpose (documented in code) |
| Noise/chip drums | Procedural kick, snare, hat, zap |
| Fast arps for chords | Chord arpeggiator, 4-step tracker table |
| Echo locked to the replay | Tick-locked echo with damping |
| Vibrato, glide, mono | Driver-level, every chip |

## What we are missing, ranked by how much it would change the sound

1. **Sampled instruments [K].** Most keygen music is XM/IT/S3M built from 8/16-bit samples, not AHX-style synthesis. Our engine is the synth flavour only. The big missing sounds: sampled bass (slap, saw, acid), strings/pad, brass or orchestral stabs, choir, piano/EP, bells, plus 909/808-style drum samples. Smallest useful step: a few built-in looped single-cycle/short samples per lane, or use the SDK's Content/ folder for a user sample bank.
2. **Per-note volume envelope [K].** The KEYGEN bank holds a fixed 0-64 volume per voice (`v.vol`); there is no attack/decay/sustain/release or fade-out. FastTracker-style envelopes and AHX ADSR are core to the genre (plucks, stabs, gated pads). This is the cheapest high-impact addition.
3. **Tracker effect commands [K].** We have arp (chord), glide, vibrato. Missing: note cut, note delay, retrigger (the rolling-kick/snare-fill sound at phrase ends), tremolo, volume slide, pitch slide up/down per tick, sample offset. A per-patch "FX column" (retrig rate, cut ticks, tremolo) would cover most of it.
4. **Drum kit depth [K].** Four procedural pieces. Genre kits also have claps, open hat, crash, toms, rimshot, reversed cymbal, and snare-roll fills. A bigger kit and a Retrig control matters more than extra waveforms.
5. **Reverb/chorus stage [K].** Many tunes were rendered through the module player's reverb/chorus or a cheap sound-card effect. We have echo only. A short, dark room/plate reverb and a real chorus (modulated delay, beyond UNISON) in `fx.h`.
6. **Arp patterns [K].** Our arp orders are up/down/random style. The scene staple is the very fast 3-note arp (the "J37" idea in the HN thread [S]) at 50 Hz / tick rate, plus tempo-synced 16th arps. Check that the Arp rate can reach one note per tick and per 16th.
7. **Panning choice [K].** We softened hard Amiga panning. Offer a "Hard Pan" DIP switch so users can choose; the sources say hard panning is part of the sound.
8. **Filtered / acid bass voice [K].** Resonant filter with envelope on a saw (acid/303-like) is common in 90s tracker dance tunes. Our table low-pass sweep is a free-running triangle, not a note-triggered envelope. The FX-bus filter has resonance but its cutoff is a static knob.
9. **Programs [K].** The "Keygen" patches could mimic song roles: bass, lead, arp, stab, pad, kit. Ship 8+ such programs and a chord/rhythm demo.
10. **Aliasing/DAC character [K].** Real trackers (Paula, SB, GUS) had their own interpolation and filter. We have nearest-neighbour (good) and an LED filter. A switch for linear interpolation vs none, and a simple "SB DAC" lowpass would add authenticity. Lowest priority.

## Open questions I could not settle from the web

- Typical BPM and key: no source gives numbers. My expectation is 125-150 BPM, minor keys, 4-on-the-floor, but verify against a handful of tracks before tuning arp defaults.
- Whether to chase the AHX/chiptune side (what we have) or the sampled-XM side (what most keygens sound like). This choice decides items 1-4. Recommend: keep the current synth voice and add a sampled/envelope layer, rather than replacing it.
- GUS and OPL/AdLib flavours were not covered by any source.

## Suggested next step

Do items 2, 3 and 4 first (envelope, retrig/cut/tremolo, bigger kit). They need no sample files, fit the existing 50 Hz driver, and add parameters only at the end, as the SDK rules require. Then 1 and 5.

## Sources

- https://hackaday.com/2025/07/20/remembering-chiptunes-the-demoscene-and-the-illegal-music-of-keygens/
- https://originalsoundversion.com/the-legacy-of-keygen-music-a-look-at-tunes-of-the-key-cracker-era/
- https://vapor95.com/blogs/darknet/the-evolution-and-revival-of-keygen-and-tracker-music
- https://huggingface.co/monsterovich/yue2-keygen-music-lora (training-style description only)
- https://news.ycombinator.com/item?id=26515571 (commenter opinion)
- https://korben.info/en/keygenmusic-tk-keygen-music-library.html
- https://resources.openmpt.org/tracker_handbook/page/Techniques.htm
