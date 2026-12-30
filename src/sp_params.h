// sp_params.h - every parameter, in order. Never reorder or rename once a project has been saved with the plugin:
// new ones go at the end.
// SPDX-License-Identifier: MIT
#pragma once
#include "mpc_plugin.h"
#include "sp_tables.h"

namespace sp {

constexpr int kCh = 6;

enum {                                  // global
    pVolume, pBrowse, pDepth, pLat, pLong, pSphere, pWtSpread, pDisperse, pPattern, pResetNav,
    pChord, pOctave, pScale, pDetune, pTranspose, pMidi, pGlide, pAttack, pRelease,
    pClock, pRate, pRatio, pShapeShift, pPhaseSet, pResync,
    pTone, pSpace, pSize,
    pChannel0
};
enum { cLevel, cPan, cTrans, cFine, cOn, cLock, cDepth, cLat, cLong, cRatio, cTrim, cShape, cPhase, cType, cVca, cMode, cDest, cAmount, kStride };
constexpr int chan(int c, int f) { return pChannel0 + c * kStride + f; }
enum {                                  // your own wave file (programs stop before these)
    pFile = pChannel0 + kCh * kStride, pRescan, pCutSpread, pCutShift, pCutStretch, pFold, pBits, pMetal, pLowpass, pGain, pSeam,
    kSoundParams
};
constexpr int kProgramParams = pFile;
constexpr int pStatus = kSoundParams, pLamp = kSoundParams + 1;          // display only: status, then x, y of six lights
constexpr int kParams = pLamp + 2 * kCh;

inline const std::vector<std::string>& ratioNames()
{
    static const std::vector<std::string> n = { "/64", "/48", "/32", "/24", "/16", "/8", "/7", "/6", "/5", "/4", "/3", "/2",
        "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x12", "x16", "x24", "x32", "x48", "x64", "x96", "x128" };
    return n;
}
inline float ratioValue(int i)
{
    static const float v[] = { 1.f/64, 1.f/48, 1.f/32, 1.f/24, 1.f/16, 1.f/8, 1.f/7, 1.f/6, 1.f/5, 1.f/4, 1.f/3, 1.f/2,
        1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32, 48, 64, 96, 128 };
    return v[std::max(0, std::min(27, i))];
}
constexpr int kRatioOne = 12;

inline const std::vector<std::string>& shapeNames()
{
    static const std::vector<std::string> n = { "Fall 100", "Fall 75", "Fall 50", "Fall 25", "Fall 12", "Rise 100", "Rise 75",
        "Rise 50", "Rise 25", "Rise 12", "Sine", "Triangle", "Level", "Two Humps", "Stairs Down", "Stairs Up", "Two Hits",
        "Three Hits", "Bounce", "Ripple", "Swell Stab", "Gallop", "Scatter", "Square", "Long Short" };
    return n;
}

inline const std::vector<std::string>& chordNames()
{
    static const std::vector<std::string> n = { "Unison", "Fifth Pair", "Fifth Fourth", "Two Fifths", "Fifth Tower", "Octave Up",
        "Octaves Wide", "Octave Stack", "Oct Fifth", "Major", "Major Wide", "Minor", "Minor Wide", "Maj Thirds", "Min Thirds",
        "Sixths", "Major 6", "Major 6 9", "Major 7", "Major 9", "Major 11", "Minor 6", "Minor 7", "Minor 9", "Minor 11", "Sus 4" };
    return n;
}
// semitones for voices A..F. The maj9 / maj11 voicings follow the published examples; the rest are our own.
constexpr int kChord[26][kCh] = {
    { 0, 0, 0, 0, 0, 0 }, { 0, 0, 7, 7, 0, 0 }, { 0, 0, 7, 7, -5, -5 }, { 0, 0, 7, 7, 14, 14 }, { 0, 7, 14, 21, 28, 35 },
    { 0, 0, 0, 12, 12, 12 }, { -12, -12, 0, 0, 12, 12 }, { -24, -12, 0, 12, 24, 36 }, { -12, -5, 0, 7, 12, 19 },
    { 0, 0, 4, 4, 7, 7 }, { -12, 0, 4, 7, 12, 16 }, { 0, 0, 3, 3, 7, 7 }, { -12, 0, 3, 7, 12, 15 }, { 0, 4, 8, 12, 16, 20 },
    { 0, 3, 6, 9, 12, 15 }, { 0, 0, 9, 9, 16, 16 }, { 0, 4, 7, 9, 12, 16 }, { 0, 4, 7, 9, 14, 16 }, { 0, 4, 7, 11, 12, 16 },
    { 0, 0, 4, 7, 11, 14 }, { 0, 4, 7, 11, 14, 18 }, { 0, 3, 7, 9, 12, 15 }, { 0, 3, 7, 10, 12, 15 }, { 0, 0, 3, 7, 10, 14 },
    { 0, 3, 7, 10, 14, 18 }, { 0, 5, 7, 10, 12, 17 } };

enum { kMidiDrone, kMidiPoly, kMidiChord };
enum { kModeDrone, kModeNote, kModeKeyboard, kModeGate, kModeGateSus };
enum { kDestOff, kDestBrowse, kDestDepth, kDestLat, kDestLong, kDestDisperse, kDestPitch, kDestLevel };
inline const char* chName(int c) { static const char* n[kCh] = { "A", "B", "C", "D", "E", "F" }; return n[c]; }

struct Ids { std::vector<std::string> s; const char* keep(const std::string& v) { s.push_back(v); return s.back().c_str(); } };

template <class Add> void declareParams(Add add)
{
    using namespace mpc;
    add(floatParam("volume", "Volume", 0, 100, 67, "%", 0));
    add(floatParam("browse", "Browse", 0, 27, 0, "", 2));
    add(floatParam("depth", "Depth", 0, 3, 0, "", 2));
    add(floatParam("lat", "Latitude", 0, 3, 0, "", 2));
    add(floatParam("long", "Longitude", 0, 3, 0, "", 2));
    std::vector<std::string> spheres(kSphereName, kSphereName + kFactory + 1);
    add(choiceParam("sphere", "Sphere", spheres, 3));
    add(intParam("wtspread", "WT Spread", 0, 4, 0));
    add(floatParam("disperse", "Disperse", 0, 3, 0, "", 2));
    add(choiceParam("pattern", "Pattern", { "Corners", "Axes", "Diagonals", "Ring", "Ladder", "Mirror", "Twist", "Scatter" }, 0));
    add(boolParam("resetnav", "Reset Nav", false));
    add(choiceParam("chord", "Spread", chordNames(), 0));
    add(intParam("octave", "Octave", -3, 3, 0));
    add(choiceParam("scale", "Scale", { "None", "Major", "Harm Minor", "Semitones" }, 3));
    add(intParam("detune", "Detune", 0, 20, 2));
    add(intParam("transpose", "Transpose", -24, 24, 0, "st"));
    add(choiceParam("midi", "MIDI Mode", { "Drone", "Poly", "Chord" }, kMidiChord));
    add(floatParam("glide", "Glide", 0, 2000, 0, "ms", 0, 0.4f));
    add(logParam("attack", "Attack", 1, 8000, 8, "ms", 0));
    add(logParam("release", "Release", 5, 12000, 400, "ms", 0));
    add(choiceParam("clock", "LFO Clock", { "MPC Tempo", "Free" }, 0));
    add(logParam("rate", "Free Rate", 0.02f, 20, 2, "Hz", 2));
    add(choiceParam("ratio", "All Ratio", ratioNames(), kRatioOne));
    add(intParam("shapeshift", "Shape Shift", 0, 24, 0));
    add(choiceParam("phaseset", "Phase Set", { "As Set", "Together", "60 Apart" }, 0));
    add(boolParam("resync", "LFO Sync", false));
    add(logParam("tone", "Low Pass", 80, 20000, 20000, "Hz", 0));
    add(floatParam("space", "Space", 0, 100, 0, "%", 0));
    add(floatParam("size", "Space Size", 0, 100, 60, "%", 0));
    static Ids ids;                      // the framework copies the strings
    static const float pans[kCh] = { 45, -45, 70, -70, 25, -25 };
    for (int c = 0; c < kCh; ++c) {
        const std::string low(1, (char)('a' + c)), up = chName(c);
        auto id = [&](const char* f) { return (low + "_" + f); };
        auto nm = [&](const char* f) { return (up + " " + f); };
        std::string i, n;
        auto go = [&](const char* f, const char* label) { i = id(f); n = nm(label); };
        go("level", "Level"); add(floatParam(i.c_str(), n.c_str(), 0, 100, 80, "%", 0));
        go("pan", "Pan"); add(floatParam(i.c_str(), n.c_str(), -100, 100, pans[c], "", 0));
        go("trans", "Transpose"); add(intParam(i.c_str(), n.c_str(), -24, 24, 0, "st"));
        go("fine", "Fine"); add(intParam(i.c_str(), n.c_str(), -100, 100, 0, "ct"));
        go("on", "On"); add(boolParam(i.c_str(), n.c_str(), true));
        go("lock", "Lock"); add(boolParam(i.c_str(), n.c_str(), false));
        go("depth", "Depth+"); add(floatParam(i.c_str(), n.c_str(), 0, 3, 0, "", 2));
        go("lat", "Lat+"); add(floatParam(i.c_str(), n.c_str(), 0, 3, 0, "", 2));
        go("long", "Long+"); add(floatParam(i.c_str(), n.c_str(), 0, 3, 0, "", 2));
        go("ratio", "Ratio"); add(choiceParam(i.c_str(), n.c_str(), ratioNames(), kRatioOne));
        go("trim", "Trim"); add(floatParam(i.c_str(), n.c_str(), -50, 50, 0, "%", 1));
        go("shape", "Shape"); add(choiceParam(i.c_str(), n.c_str(), shapeNames(), 10));
        go("phase", "Phase"); add(intParam(i.c_str(), n.c_str(), 0, 95, 0, "/24"));
        go("type", "Type"); add(choiceParam(i.c_str(), n.c_str(), { "Shape", "Gate", "Trigger" }, 0));
        go("vca", "LFO VCA"); add(boolParam(i.c_str(), n.c_str(), false));
        go("mode", "Mode"); add(choiceParam(i.c_str(), n.c_str(), { "Drone", "Note", "Keyboard", "Gate", "Gate Sus" }, 0));
        go("dest", "LFO To"); add(choiceParam(i.c_str(), n.c_str(), { "Off", "Browse", "Depth", "Latitude", "Longitude", "Disperse", "Pitch", "Level" }, 0));
        go("amount", "Amount"); add(floatParam(i.c_str(), n.c_str(), -100, 100, 0, "%", 0));
    }
    add(intParam("file", "Wave File", 0, 199, 0));
    add(boolParam("rescan", "Rescan", false));
    add(floatParam("cutspread", "Cut Spread", 0.25f, 4, 1, "x", 2));
    add(floatParam("cutshift", "Cut Shift", 0, 100, 0, "%", 1));
    add(floatParam("cutstretch", "Cut Stretch", 0.25f, 8, 1, "x", 2, 0.5f));
    add(floatParam("fold", "Fold", 0, 100, 0, "%", 0));
    add(intParam("bits", "Bits", 2, 16, 16));
    add(floatParam("metal", "Metal", 0, 100, 0, "%", 0));
    add(intParam("lowpass", "Harmonics", 1, kMaxHarm, kMaxHarm));
    add(floatParam("cutgain", "Cut Gain", 0, 100, 100, "%", 0));
    add(floatParam("seam", "Seam", 0, 100, 100, "%", 0));
    add(intParam("status", "Wave Status", 0, 15, 0));
    for (int c = 0; c < kCh; ++c) {
        const std::string x = std::string("lamp_x") + (char)('a' + c), y = std::string("lamp_y") + (char)('a' + c);
        add(floatParam(x.c_str(), (std::string(chName(c)) + " Light X").c_str(), 0, 1, 0.5f, "", 3));
        add(floatParam(y.c_str(), (std::string(chName(c)) + " Light Y").c_str(), 0, 1, 0.5f, "", 3));
    }
}

}  // namespace sp
