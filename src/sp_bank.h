// sp_bank.h - the programs. Each starts from the defaults and changes what it needs; `level` evens them out.
// Program values stop before the own-wave parameters, so picking a program never drops your file.
// SPDX-License-Identifier: MIT
#pragma once
#include "sp_params.h"

namespace sp {

struct Patch {
    std::vector<float> v;
    Patch& g(int i, float x) { v[(size_t)i] = x; return *this; }
    Patch& all(int f, float x) { for (int c = 0; c < kCh; ++c) v[(size_t)chan(c, f)] = x; return *this; }
    Patch& each(int f, float a, float b, float c, float d, float e, float h)
    { const float x[kCh] = { a, b, c, d, e, h }; for (int k = 0; k < kCh; ++k) v[(size_t)chan(k, f)] = x[k]; return *this; }
    Patch& env(float a, float r) { return g(pAttack, a).g(pRelease, r); }
    Patch& pos(float d, float la, float lo) { return g(pDepth, d).g(pLat, la).g(pLong, lo); }
    Patch& space(float mix, float size) { return g(pSpace, mix).g(pSize, size); }
    Patch& move(int dest, float amount) { return all(cDest, (float)dest).all(cAmount, amount); }
    Patch& ratios(int a, int b, int c, int d, int e, int f) { return each(cRatio, (float)a, (float)b, (float)c, (float)d, (float)e, (float)f); }
    Patch& pulse(int mode, int shape) { return all(cVca, 1).all(cMode, (float)mode).all(cShape, (float)shape); }
};

// ratio list places (sp_params.h): /16 = 4, /8 = 5, /6 = 7, /5 = 8, /4 = 9, /3 = 10, /2 = 11, x1 = 12, x2 = 13, x3 = 14,
// x4 = 15, x6 = 17, x8 = 19
template <class Plugin> void addBank(Plugin& p)
{
    std::vector<float> def;
    for (int i = 0; i < kProgramParams; ++i) def.push_back(p.param(i).def);
    auto make = [&](const char* name, float volume, auto fn) {
        Patch q; q.v = def; fn(q); q.v[pVolume] = volume; p.addProgram(name, q.v);
    };
    // ---- chords and pads: play the pads ----------------------------------------------------------------------------
    make("Init", 67, [](Patch& q) { q.g(pSphere, 3).g(pTone, 11000).g(pDisperse, 0.35f).g(pDetune, 3); });
    make("Wide Fifths", 72, [](Patch& q) { q.g(pSphere, 0).g(pChord, 3).g(pBrowse, 4).env(60, 1400).g(pDetune, 5).space(22, 60); });
    make("Minor Nine Mist", 76, [](Patch& q) { q.g(pSphere, 2).g(pChord, 23).env(500, 2600).g(pDisperse, 0.7f).g(pTone, 7000).space(35, 75)
        .move(kDestDepth, 45).ratios(5, 7, 8, 9, 10, 4); });
    make("Major Nine Sun", 71, [](Patch& q) { q.g(pSphere, 7).g(pChord, 19).env(120, 1800).pos(0.6f, 0.4f, 1.2f).g(pDisperse, 0.5f).space(18, 55)
        .move(kDestLong, 30).ratios(9, 10, 11, 9, 8, 10); });
    make("Silk Strings", 72, [](Patch& q) { q.g(pSphere, 3).g(pChord, 6).env(350, 1500).g(pDetune, 9).g(pDisperse, 0.25f).g(pTone, 9000).space(25, 65)
        .move(kDestDepth, 15).ratios(12, 13, 12, 13, 14, 12); });
    make("Glass Organ", 72, [](Patch& q) { q.g(pSphere, 10).g(pChord, 5).env(4, 120).pos(1, 0, 1).g(pDetune, 1).all(cLevel, 72); });
    make("Vowel Choir", 76, [](Patch& q) { q.g(pSphere, 2).g(pChord, 9).env(220, 900).g(pDetune, 7).space(30, 70)
        .move(kDestLong, 55).ratios(7, 8, 9, 7, 8, 9).each(cPhase, 0, 16, 32, 48, 64, 80); });
    make("Reed Section", 71, [](Patch& q) { q.g(pSphere, 12).g(pChord, 12).env(30, 300).pos(0.3f, 1.1f, 0).g(pDetune, 4).g(pTone, 6500); });
    make("Slow Orbit", 73, [](Patch& q) { q.g(pSphere, 4).g(pChord, 2).env(900, 4000).space(40, 85).g(pDisperse, 1.0f).g(pPattern, 3)
        .move(kDestBrowse, 60).ratios(4, 5, 7, 8, 9, 10); });
    make("Sus Horizon", 72, [](Patch& q) { q.g(pSphere, 13).g(pChord, 25).env(700, 3000).g(pTone, 8000).space(30, 80).g(pDetune, 6)
        .move(kDestLat, 40).ratios(7, 9, 11, 8, 10, 9); });
    // ---- bass and lead -------------------------------------------------------------------------------------------------
    make("Deep Root", 64, [](Patch& q) { q.g(pSphere, 7).g(pChord, 0).g(pOctave, -1).env(3, 140).g(pDetune, 1).all(cPan, 0).g(pTone, 2500); });
    make("Folded Bass", 74, [](Patch& q) { q.g(pSphere, 6).g(pChord, 5).g(pOctave, -1).env(2, 120).pos(0, 0, 1.4f).g(pDetune, 3).g(pTone, 4000)
        .each(cPan, 0, 0, 0, 35, -35, 0); });
    make("Reese Ball", 71, [](Patch& q) { q.g(pSphere, 1).g(pOctave, -1).env(5, 250).g(pDetune, 17).g(pTone, 1800).pos(0.5f, 1.5f, 0); });
    make("Sync Lead", 73, [](Patch& q) { q.g(pSphere, 6).g(pChord, 0).env(3, 200).g(pGlide, 60).g(pDetune, 8).pos(1.6f, 0.8f, 0.3f).space(15, 40); });
    make("Prime Lead", 70, [](Patch& q) { q.g(pSphere, 13).g(pChord, 5).env(5, 300).g(pDetune, 6).pos(0, 2, 2).g(pGlide, 90).space(20, 50); });
    make("Grit Stab", 72, [](Patch& q) { q.g(pSphere, 8).g(pChord, 11).env(2, 220).g(pDetune, 5).g(pTone, 7000).space(12, 35); });
    // ---- one key, one voice -----------------------------------------------------------------------------------------
    make("Poly Glass", 68, [](Patch& q) { q.g(pMidi, kMidiPoly).g(pSphere, 4).env(3, 900).pos(0.4f, 0, 0.5f).g(pDisperse, 0.4f).space(25, 60); });
    make("Poly Pluck", 72, [](Patch& q) { q.g(pMidi, kMidiPoly).g(pSphere, 5).pulse(kModeKeyboard, 2).all(cRatio, 12).env(1, 400).space(18, 45); });
    make("Poly Silk", 65, [](Patch& q) { q.g(pMidi, kMidiPoly).g(pSphere, 7).env(150, 1600).pos(1, 2, 1).g(pDisperse, 0.8f).space(30, 70)
        .move(kDestDepth, 30).ratios(9, 10, 11, 9, 10, 11); });
    // ---- sequences: hold a key and the voices play themselves --------------------------------------------------------
    make("Six Clocks", 91, [](Patch& q) { q.g(pSphere, 5).g(pChord, 3).env(2, 300).pulse(kModeDrone, 3).ratios(12, 13, 14, 11, 15, 10).space(22, 50); });
    make("Rain Ladder", 100, [](Patch& q) { q.g(pSphere, 4).g(pChord, 19).g(pOctave, 1).env(2, 600).pulse(kModeDrone, 4).ratios(13, 14, 15, 17, 16, 12)
        .each(cPhase, 0, 6, 12, 18, 3, 9).space(35, 70).g(pDisperse, 0.5f); });
    make("Gate Parade", 78, [](Patch& q) { q.g(pSphere, 11).g(pChord, 9).env(2, 100).pulse(kModeDrone, 23).all(cType, 1).ratios(13, 15, 14, 17, 12, 19)
        .g(pTone, 6000).space(14, 40); });
    make("Trigger Kalimba", 87, [](Patch& q) { q.g(pSphere, 9).g(pChord, 16).env(1, 200).pulse(kModeDrone, 11).all(cType, 2).ratios(13, 14, 12, 15, 11, 17)
        .each(cPhase, 0, 4, 8, 12, 16, 20).space(28, 55); });
    make("Scale Walker", 82, [](Patch& q) { q.g(pSphere, 0).g(pChord, 0).g(pScale, 1).env(3, 250).pulse(kModeDrone, 1).ratios(13, 13, 14, 14, 12, 12)
        .move(kDestPitch, 60).each(cShape, 15, 14, 22, 1, 15, 2).each(cDest, 6, 0, 6, 0, 0, 0).space(20, 50); });
    make("Harmonic Caravan", 85, [](Patch& q) { q.g(pSphere, 12).g(pChord, 1).g(pScale, 2).env(4, 300).pulse(kModeDrone, 21).ratios(12, 11, 13, 10, 14, 9)
        .each(cDest, 6, 0, 0, 6, 0, 0).each(cAmount, 70, 0, 0, -55, 0, 0).space(24, 55); });
    make("Bouncing Ball", 87, [](Patch& q) { q.g(pSphere, 13).g(pChord, 4).env(2, 400).pulse(kModeDrone, 18).ratios(11, 12, 10, 13, 9, 14).space(30, 65); });
    // ---- drones: they sound as soon as they are picked; keys move the chord ------------------------------------------
    make("Drone: Hull", 67, [](Patch& q) { q.g(pMidi, kMidiDrone).g(pSphere, 3).g(pChord, 7).env(2500, 5000).g(pDetune, 7).g(pTone, 3500).space(40, 90)
        .move(kDestBrowse, 45).ratios(0, 1, 2, 3, 4, 5); });
    make("Drone: Tide", 73, [](Patch& q) { q.g(pMidi, kMidiDrone).g(pSphere, 7).g(pChord, 8).env(2000, 5000).space(35, 80).all(cVca, 1)
        .ratios(4, 5, 7, 8, 9, 10).each(cPhase, 0, 16, 32, 48, 64, 80); });
    make("Drone: Cathedral", 71, [](Patch& q) { q.g(pMidi, kMidiDrone).g(pSphere, 10).g(pChord, 24).env(3000, 6000).g(pTone, 5000).space(55, 95)
        .move(kDestDisperse, 40).ratios(2, 3, 4, 5, 7, 8); });
    make("Drone: Beacon", 88, [](Patch& q) { q.g(pMidi, kMidiDrone).g(pSphere, 4).g(pChord, 6).env(800, 3000).space(45, 85).g(pDisperse, 1.3f).g(pPattern, 2)
        .each(cVca, 0, 0, 1, 1, 1, 1).ratios(12, 12, 9, 10, 13, 11).each(cShape, 10, 10, 3, 3, 4, 10); });
    make("Drone: Voices", 70, [](Patch& q) { q.g(pMidi, kMidiDrone).g(pSphere, 2).g(pChord, 22).env(1500, 4000).space(40, 75).g(pWtSpread, 1)
        .move(kDestLat, 50).ratios(5, 7, 8, 9, 10, 11); });
    make("Drone: Ice Field", 74, [](Patch& q) { q.g(pMidi, kMidiDrone).g(pSphere, 13).g(pChord, 3).g(pOctave, 1).env(2500, 5000).g(pDetune, 11).space(50, 90)
        .move(kDestLong, 70).ratios(1, 3, 4, 5, 7, 2); });
    // ---- motion at speed ---------------------------------------------------------------------------------------------
    make("Wobble Sphere", 74, [](Patch& q) { q.g(pSphere, 6).g(pChord, 0).g(pOctave, -1).env(3, 150).g(pTone, 5000).all(cVca, 1).all(cShape, 11).all(cRatio, 13)
        .move(kDestDepth, 80); });
    make("Audio Rate Bells", 83, [](Patch& q) { q.g(pSphere, 7).g(pChord, 15).env(2, 900).all(cVca, 1).all(cShape, 10).ratios(26, 27, 25, 26, 27, 25).space(25, 55); });
    make("Morse Stars", 95, [](Patch& q) { q.g(pSphere, 9).g(pChord, 20).g(pOctave, 1).env(2, 500).pulse(kModeDrone, 16).all(cType, 1).ratios(13, 12, 14, 11, 15, 10)
        .each(cPhase, 0, 9, 18, 3, 12, 21).space(40, 75); });
    make("Spread Voyage", 75, [](Patch& q) { q.g(pSphere, 6).g(pChord, 17).g(pWtSpread, 3).env(200, 2000).g(pDisperse, 1.5f).g(pPattern, 7).space(28, 70)
        .move(kDestBrowse, 35).ratios(8, 9, 10, 11, 7, 5); });
}
}  // namespace sp
