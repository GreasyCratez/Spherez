// Spherez - six wavetable voices travelling through a ball of 27 waves.
//
// Signal flow, per voice (A..F):
//   sphere (27 waves, 3 x 3 x 3, wrapping) -> eight-wave blend at the voice's position -> band-limited oscillator
//   -> level x its LFO / envelope x key envelope -> pan
// Sum -> gentle low pass -> space (both off by default) -> soft ceiling -> Volume.
//
// Modelled on the idea of a spherical wavetable navigator; the code, the waves and the look are our own.
// Files: sp_tables.h (spheres), sp_files.h (your own WAV), sp_params.h (parameters), sp_bank.h (programs).
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez

#include "sp_files.h"
#include "sp_params.h"
#include "sp_bank.h"
#include "gc_preset_report.h"

#include <chrono>
#include <mutex>
#include <thread>

namespace sp {

constexpr int kBlock = 32;
typedef float v4 __attribute__((vector_size(16)));

struct Src {                                // eight waves and their weights
    const float* t[8] = {};
    float w[8] = {};
    int shift = 24;                         // 32 - table bits
    const Sphere* sphere = nullptr;
    bool same(const Src& o) const { return std::memcmp(t, o.t, sizeof t) == 0; }
};

inline void makeSrc(Src& s, const Sphere* sph, const float pos[3], int level)
{
    int i0[3], i1[3]; float f[3];
    for (int a = 0; a < 3; ++a) {
        float p = pos[a] - 3.0f * std::floor(pos[a] / 3.0f);
        int i = (int)p; f[a] = p - (float)i; if (i >= 3) { i = 0; f[a] = 0; }
        i0[a] = i; i1[a] = (i + 1) % 3;
    }
    for (int k = 0; k < 8; ++k) {
        const int x = (k & 1) ? i1[0] : i0[0], y = (k & 2) ? i1[1] : i0[1], z = (k & 4) ? i1[2] : i0[2];
        s.t[k] = sph->table(x + 3 * y + 9 * z, level);
        s.w[k] = ((k & 1) ? f[0] : 1 - f[0]) * ((k & 2) ? f[1] : 1 - f[1]) * ((k & 4) ? f[2] : 1 - f[2]);
    }
    s.shift = 32 - kBits[level];
    s.sphere = sph;
}

// renders n samples of a wave blend whose weights glide from a.w to the given end weights
inline void renderSrc(const Src& a, const float* endW, uint32_t ph, uint32_t inc, float* out, int n)
{
    float w[8], d[8];
    for (int k = 0; k < 8; ++k) { w[k] = a.w[k]; d[k] = (endW[k] - a.w[k]) / (float)n; }
    const int bits = 32 - a.shift;
    for (int i = 0; i < n; ++i) {
        ph += inc;
        const uint32_t idx = ph >> a.shift;
        const float fr = (float)(uint32_t)(ph << bits) * (1.0f / 4294967296.0f);
        v4 sum = { 0, 0, 0, 0 };
        for (int k = 0; k < 8; ++k) {
            w[k] += d[k];
            v4 p; std::memcpy(&p, a.t[k] + (int)idx - 1, sizeof p);
            sum += p * w[k];
        }
        const float y0 = sum[0], y1 = sum[1], y2 = sum[2], y3 = sum[3];
        out[i] = y1 + 0.5f * fr * (y2 - y0 + fr * (2 * y0 - 5 * y1 + 4 * y2 - y3 + fr * (3 * (y1 - y2) + y3 - y0)));
    }
}

inline int levelFor(float hz)
{
    const float allowed = 19800.0f / std::max(hz, 1.0f);
    for (int l = 0; l < kLevels; ++l) if ((float)kHarm[l] <= allowed) return l;
    return kLevels - 1;
}

// ---- LFO shapes ----------------------------------------------------------------------------------------------------
struct Shapes {
    static constexpr int N = 256;
    float t[25][N + 1];
    float peak[25];
    Shapes()
    {
        static const float duty[5] = { 1.0f, 0.75f, 0.5f, 0.25f, 0.12f };
        for (int s = 0; s < 25; ++s) {
            float best = -1; peak[s] = 0;
            for (int i = 0; i < N; ++i) {
                const float p = (float)i / N;
                float v = 0;
                if (s < 5) v = p < duty[s] ? 1.0f - p / duty[s] : 0.0f;
                else if (s < 10) v = p < duty[s - 5] ? p / duty[s - 5] : 0.0f;
                else switch (s) {
                case 10: v = 0.5f - 0.5f * std::cos(2 * kPi * p); break;
                case 11: v = p < 0.5f ? 2 * p : 2 - 2 * p; break;
                case 12: v = 1; break;
                case 13: v = p < 0.5f ? std::sin(2 * kPi * p) : 0.55f * std::sin(2 * kPi * (p - 0.5f)); break;
                case 14: v = 1.0f - 0.25f * std::floor(p * 4); break;
                case 15: v = 0.25f + 0.25f * std::floor(p * 4); break;
                case 16: v = std::exp(-9.0f * std::fmod(p * 2, 1.0f)); break;
                case 17: v = std::exp(-7.0f * std::fmod(p * 3, 1.0f)); break;
                case 18: v = std::fabs(std::sin(kPi * p * (1 + std::floor(p * 3)))) * (1 - 0.7f * p); break;
                case 19: v = std::sin(kPi * p) * (0.75f + 0.25f * std::sin(2 * kPi * 7 * p)); break;
                case 20: v = p < 0.6f ? (p / 0.6f) * (p / 0.6f) : (p < 0.75f ? 0.0f : std::exp(-14.0f * (p - 0.75f))); break;
                case 21: v = (p < 0.25f) ? std::exp(-10 * p) : (p < 0.375f ? std::exp(-14 * (p - 0.25f)) : (p < 0.5f ? std::exp(-14 * (p - 0.375f)) : std::exp(-8 * (p - 0.5f)))); break;
                case 22: { static const float r[8] = { 1, 0.3f, 0.75f, 0.1f, 0.9f, 0.5f, 0.2f, 0.65f }; v = r[(int)(p * 8) & 7]; break; }
                case 23: v = p < 0.5f ? 1.0f : 0.0f; break;
                default: v = p < 0.66f ? std::sin(kPi * p / 0.66f) : std::sin(kPi * (p - 0.66f) / 0.34f); break;
                }
                t[s][i] = v;
                if (v > best + 1e-6f) { best = v; peak[s] = p; }
            }
            t[s][N] = t[s][0];
        }
    }
    float at(int s, double p) const
    {
        const float x = (float)p * N; int i = (int)x; if (i >= N) i = N - 1; if (i < 0) i = 0;
        return t[s][i] + (x - i) * (t[s][i + 1] - t[s][i]);
    }
};
inline const Shapes& shapes() { static const Shapes s; return s; }

inline const float (&dispersionDirs())[8][kCh][3]
{
    static const float d[8][kCh][3] = {
        { {1,0,0}, {0,1,0}, {0,0,1}, {1,1,0}, {0,1,1}, {1,0,1} },
        { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} },
        { {1,1,1}, {-1,-1,-1}, {1,1,-1}, {-1,-1,1}, {1,-1,1}, {-1,1,-1} },
        { {1,0,0}, {1,1,0}, {0,1,0}, {-1,0,0}, {-1,-1,0}, {0,-1,0} },
        { {0,0,0}, {1,0,0}, {1,1,0}, {1,1,1}, {0,1,1}, {0,0,1} },
        { {1,1,0}, {-1,-1,0}, {0,1,1}, {0,-1,-1}, {1,0,1}, {-1,0,-1} },
        { {1,-1,0}, {0,1,-1}, {-1,0,1}, {1,0,-1}, {-1,1,0}, {0,-1,1} },
        { {1,0,-1}, {1,1,1}, {0,-1,0}, {-1,0,-1}, {0,1,-1}, {-1,-1,0} } };
    return d;
}

// a point of the zig-zag path through all 27 waves (each step moves one axis by one; the last step closes the ring)
inline void browsePath(float b, float out[3])
{
    auto node = [](int i, float n[3]) {
        i %= 27;
        const int z = i / 9, r = i % 9;
        int y = r / 3, x = r % 3;
        if (z & 1) { y = 2 - y; }
        if (((r / 3) + z) & 1) x = 2 - x;
        n[0] = (float)x; n[1] = (float)y; n[2] = (float)z;
    };
    b -= 27.0f * std::floor(b / 27.0f);
    int i = (int)b; const float f = b - i;
    float a[3], c[3]; node(i, a); node(i + 1, c);
    for (int k = 0; k < 3; ++k) {
        float d = c[k] - a[k]; d -= 3.0f * std::floor(d / 3.0f + 0.5f);      // the short way round
        out[k] = a[k] + f * d;
    }
}

inline float quantise(float semi, int scale)
{
    if (scale == 0) return semi;
    if (scale == 3) return std::floor(semi + 0.5f);
    static const int major[7] = { 0, 2, 4, 5, 7, 9, 11 }, harm[7] = { 0, 2, 3, 5, 7, 8, 11 };
    const int* s = scale == 1 ? major : harm;
    const float oct = std::floor(semi / 12.0f);
    float best = 0, bd = 99;
    for (int i = -1; i <= 7; ++i) {
        const float n = i < 0 ? s[6] - 12.0f : (i == 7 ? 12.0f : (float)s[i]);
        const float d = std::fabs(semi - (oct * 12 + n));
        if (d < bd - 1e-4f) { bd = d; best = oct * 12 + n; }
    }
    return best;
}

struct Space {                               // a small four-line room with two all-passes in front
    std::vector<float> line[4], ap[2];
    int pos[4] = {}, apos[2] = {};
    float lp[4] = {};
    bool clean = true;
    void prepare(double sr)
    {
        static const int len[4] = { 1557, 1801, 2137, 2399 };
        for (int i = 0; i < 4; ++i) line[i].assign((size_t)(len[i] * sr / 44100.0), 0.0f);
        ap[0].assign((size_t)(225 * sr / 44100.0), 0.0f); ap[1].assign((size_t)(341 * sr / 44100.0), 0.0f);
        clear();
    }
    void clear()
    {
        for (auto& l : line) std::fill(l.begin(), l.end(), 0.0f);
        for (auto& a : ap) std::fill(a.begin(), a.end(), 0.0f);
        for (float& v : lp) v = 0;
        for (int& p : pos) p = 0;
        apos[0] = apos[1] = 0;
        clean = true;
    }
    void run(float inL, float inR, float fb, float& outL, float& outR)
    {
        clean = false;
        float x = 0.5f * (inL + inR);
        for (int i = 0; i < 2; ++i) {
            float& d = ap[i][(size_t)apos[i]];
            const float y = d - 0.6f * x; d = x + 0.6f * y; x = y;
            if (++apos[i] >= (int)ap[i].size()) apos[i] = 0;
        }
        float o[4];
        for (int i = 0; i < 4; ++i) { o[i] = line[i][(size_t)pos[i]]; lp[i] += 0.55f * (o[i] - lp[i]); o[i] = lp[i]; }
        const float h = 0.5f * (o[0] + o[1] + o[2] + o[3]);
        for (int i = 0; i < 4; ++i) {
            float v = x * 0.5f + fb * (o[i] - h);
            if (!(std::fabs(v) < 8.0f)) v = 0;
            line[i][(size_t)pos[i]] = v;
            if (++pos[i] >= (int)line[i].size()) pos[i] = 0;
        }
        outL = o[0] + o[2]; outR = o[1] + o[3];
    }
};

struct Voice {
    uint32_t phase = 0;
    bool low = false; float pitch = 0, sway = 0, swayPh = 0;
    Src cur;                                  // the blend at the end of the last block
    const Sphere* sphere = nullptr; const Sphere* old = nullptr; float fade = 1.0f;
    float pos[3] = {}; bool havePos = false;
    float root = 48, rootTarget = 48;
    float amp = 0, key = 0, env = 0, gl = 0, gr = 0;
    double lfo = 0; float lfoVal = 0, trig = 0; bool above = false;
    int stage = 0; float t = 0, hold = 0;
    bool fire = false;
    int note = -1; bool held = false, pedal_ = false; float vel = 1; uint32_t age = 0;
    int lastSemi = -1000;
    bool locked = false; float lPos[3] = {}; int lSphere = 0; float lPitch = 0;
};

class Spherez : public mpc::Plugin {
public:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Spherez"; i.vendor = "GreasyCratez"; i.uniqueId = MPC_FOURCC('S','p','h','z');
        i.version = 1010; i.isInstrument = true; i.numInputs = 0; i.numOutputs = 2;
        return i;
    }
    explicit Spherez(bool startThread = true) : mpc::Plugin(makeInfo())
    {
        declareParams([this](const mpc::Param& p) { addParam(p); });
        addBank(*this);
        for (int i = 0; i < kFactory; ++i) factory_[i] = buildFactory(i);
        shapes();
        folder_ = mpc::detail::computePluginFolder();
        space_.prepare(48000);
        if (startThread) worker_ = std::thread([this] { workerLoop(); });
    }
    ~Spherez() override
    {
        quit_.store(true);
        if (worker_.joinable()) worker_.join();
        delete pending_.exchange(nullptr); delete retired_.exchange(nullptr);
        delete own_; delete ownOld_;
    }

    bool presetReportSkips(int i) const { return i >= pStatus || i == pResetNav || i == pResync || i == pRescan; }

    void prepare(double sr, int) override { rate_.store((float)(sr > 8000 && sr < 200000 ? sr : 44100)); clear_.store(true); }
    void reset() override { clear_.store(true); }

    bool formatValue(int i, float plain, std::string& out) override
    {
        if (i == pFile) {
            std::lock_guard<std::mutex> g(namesLock_);
            if (names_.empty()) { out = "No files"; return true; }
            const int k = std::min((int)plain, (int)names_.size() - 1);
            out = names_[(size_t)k];
            if (out.size() > 16) out = out.substr(0, 14) + "..";
            return true;
        }
        if (i == pStatus) {
            static const char* m[] = { "", "Ready", "No WAV files found", "Cannot read this file", "This file is silent" };
            out = m[std::min(4, std::max(0, statusCode_.load()))];
            return true;
        }
        if (i == pResetNav || i == pResync || i == pRescan) { out = "Press"; return true; }
        return false;
    }

    // ---- state: the own-wave file by path, and what locked voices hold -------------------------------------------------
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        std::string path;
        { std::lock_guard<std::mutex> g(namesLock_); path = path_; }
        out.push_back(1);
        out.push_back((uint8_t)(path.size() & 255)); out.push_back((uint8_t)((path.size() >> 8) & 255));
        out.insert(out.end(), path.begin(), path.end());
        for (const Voice& v : v_) {
            out.push_back(v.locked ? 1 : 0);
            const float f[5] = { v.lPos[0], v.lPos[1], v.lPos[2], (float)v.lSphere, v.lPitch };
            const uint8_t* b = reinterpret_cast<const uint8_t*>(f);
            out.insert(out.end(), b, b + sizeof f);
        }
    }
    void loadExtraState(const uint8_t* d, size_t n) override
    {
        if (n < 3 || d[0] != 1) return;
        const size_t len = (size_t)d[1] | ((size_t)d[2] << 8);
        if (3 + len > n || len > 4096) return;
        { std::lock_guard<std::mutex> g(namesLock_); wanted_.assign((const char*)d + 3, len); }
        size_t p = 3 + len;
        for (int c = 0; c < kCh && p + 21 <= n; ++c, p += 21) {
            float f[5]; std::memcpy(f, d + p + 1, sizeof f);
            for (float& x : f) if (!(x > -1000 && x < 1000)) x = 0;
            Lock& l = loaded_[c];
            l.on = d[p] != 0; std::memcpy(l.pos, f, 12); l.sphere = std::max(0, std::min(kFactory, (int)f[3])); l.pitch = f[4];
        }
        haveLoaded_.store(true, std::memory_order_release);
    }

    // ---- the file worker -----------------------------------------------------------------------------------------------
    CutSettings cutSettings() const
    {
        CutSettings c;
        c.spread = get(pCutSpread); c.shift = get(pCutShift) * 0.01f; c.stretch = get(pCutStretch);
        c.fold = get(pFold) * 0.01f; c.bits = getInt(pBits); c.metal = get(pMetal) * 0.01f;
        c.lowpass = getInt(pLowpass); c.gain = get(pGain) * 0.01f; c.seam = get(pSeam) * 0.01f;
        return c;
    }
    std::vector<std::string> waveFolders() const
    {
        std::vector<std::string> d = { folder_ + "/Content/Waves" };
#if defined(_WIN32)
        d.push_back(winfs::documents() + "/Spherez Waves");
#else
        const size_t a = folder_.find_last_of('/');                       // <drive>/VST2 Plugins/<plugin>
        const size_t b = a == std::string::npos || a == 0 ? std::string::npos : folder_.find_last_of('/', a - 1);
        if (b != std::string::npos) d.push_back(folder_.substr(0, b) + "/Spherez Waves");
#endif
        d.push_back(folder_ + "/Content/Banks");                          // the GreasyCratez standard place
        d.push_back(folder_ + "/Banks");
        return d;
    }
    void workerRound()
    {
        delete retired_.exchange(nullptr);
        bool scan = !scanned_;
        const bool rk = getBool(pRescan);
        if (rk != rescanWas_) { rescanWas_ = rk; scan = true; }
        std::string wanted;
        { std::lock_guard<std::mutex> g(namesLock_); wanted.swap(wanted_); }
        if (scan || !wanted.empty()) {
            files_.clear();
            for (const auto& d : waveFolders()) listWavs(d, files_);
            if (files_.size() > 200) files_.resize(200);
            std::lock_guard<std::mutex> g(namesLock_);
            names_.clear(); for (const auto& f : files_) names_.push_back(f.name);
            scanned_ = true;
        }
        const int idxParam = getInt(pFile);
        if (!wanted.empty()) {                                           // a saved project: find its file by path, then by name
            int found = -1;
            for (int k = 0; k < (int)files_.size(); ++k) if (files_[(size_t)k].path == wanted) found = k;
            const std::string leaf = wanted.substr(wanted.find_last_of('/') + 1);
            for (int k = 0; found < 0 && k < (int)files_.size(); ++k)
                if (files_[(size_t)k].path.substr(files_[(size_t)k].path.find_last_of('/') + 1) == leaf) found = k;
            if (found >= 0 && found != idxParam) { set(pFile, (float)found); }
        }
        const int idx = std::min(getInt(pFile), (int)files_.size() - 1);
        const CutSettings cs = cutSettings();
        const std::string path = idx >= 0 ? files_[(size_t)idx].path : std::string();
        const bool fileChanged = path != srcPath_ || scan;
        if (!fileChanged && cs == built_) return;
        if (fileChanged) {
            srcPath_ = path; src_.clear();
            if (path.empty()) statusCode_.store(2);
            else {
                const WavResult r = loadWav(path, 600000, src_);
                statusCode_.store(r == WavResult::Ok ? 1 : (r == WavResult::Silent ? 4 : 3));
                if (r != WavResult::Ok) src_.clear();
            }
            { std::lock_guard<std::mutex> g(namesLock_); path_ = path; }
            if (told_ && (path != toldPath_ || statusCode_.load() != toldCode_)) statusDirty_.store(true);   // the user changed it
            told_ = true; toldPath_ = path; toldCode_ = statusCode_.load();
        }
        built_ = cs;
        if (!src_.empty()) delete pending_.exchange(cutSphere(src_, cs).release());   // a bad file keeps the last good sphere
    }
    void workerLoop()
    {
        while (!quit_.load()) { workerRound(); std::this_thread::sleep_for(std::chrono::milliseconds(30)); }
    }

    // ---- audio ----------------------------------------------------------------------------------------------------------
    void process(mpc::ProcessContext& ctx) override
    {
        if (ctx.numOutputs < 1) return;
        const float sr = ctx.sampleRate > 8000 && ctx.sampleRate < 200000 ? (float)ctx.sampleRate : 44100.0f;
        if (sr != sr_) { sr_ = sr; clear_.store(true); }
        if (clear_.exchange(false)) clearAll();
        if (haveLoaded_.exchange(false, std::memory_order_acquire))
            for (int c = 0; c < kCh; ++c) { Voice& v = v_[c]; const Lock& l = loaded_[c]; v.locked = l.on; std::memcpy(v.lPos, l.pos, 12); v.lSphere = l.sphere; v.lPitch = l.pitch; }
        takeOwn();
        keys();
        double bpm = ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400 ? ctx.transport.bpm : 120.0;
        const bool song = ctx.transport.playing && ctx.transport.ppqValid;
        int ev = 0, done = 0;
        while (done < ctx.numFrames) {
            while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= done) midi(ctx.midi[ev++]);
            int n = std::min(kBlock, ctx.numFrames - done);
            if (ev < ctx.numMidiEvents) n = std::max(1, std::min(n, ctx.midi[ev].sampleOffset - done));
            float L[kBlock] = {}, R[kBlock] = {};
            block(L, R, n, bpm, song, ctx.transport.ppqPos + done * bpm / (60.0 * sr_));
            output(L, R, n);
            for (int i = 0; i < n; ++i) { ctx.outputs[0][done + i] = L[i]; if (ctx.numOutputs > 1) ctx.outputs[1][done + i] = R[i]; }
            done += n;
        }
        while (ev < ctx.numMidiEvents) midi(ctx.midi[ev++]);
        report(ctx.numFrames);
    }

private:
    struct Lock { bool on = false; float pos[3] = {}; int sphere = 0; float pitch = 0; };

    void clearAll()
    {
        for (Voice& v : v_) {
            const bool lk = v.locked; float p[3]; std::memcpy(p, v.lPos, 12); const int s = v.lSphere; const float pt = v.lPitch;
            v = Voice(); v.locked = lk; std::memcpy(v.lPos, p, 12); v.lSphere = s; v.lPitch = pt;
        }
        space_.clear(); nHeld_ = 0; sustain_ = false; bend_ = 0; wheel_ = 0;
        awake_ = false; hush_ = false;          // after loading or a program change Drone waits for a key
        for (float& z : svf_) z = 0;
        first_ = true; resyncWas_ = getBool(pResync); resetWas_ = getBool(pResetNav);
        for (int i = 0; i < 2 * kCh; ++i) lampShown_[i] = -1;
    }
    void takeOwn()
    {
        if (ownOld_) {                                                    // wait until no voice still fades from it
            bool used = false;
            for (const Voice& v : v_) if (v.sphere == ownOld_ || (v.old == ownOld_ && v.fade < 1)) used = true;
            if (!used && !retired_.load()) { for (Voice& v : v_) if (v.old == ownOld_) v.old = nullptr; retired_.store(ownOld_); ownOld_ = nullptr; }
            return;
        }
        if (Sphere* s = pending_.exchange(nullptr)) { ownOld_ = own_; own_ = s; }
    }
    const Sphere* sphereAt(int i) const { return i >= kFactory ? (own_ ? own_ : factory_[0].get()) : factory_[i].get(); }

    void keys()
    {
        const bool r = getBool(pResync);
        if (r != resyncWas_ || first_) { resyncWas_ = r; for (Voice& v : v_) v.lfo = 0; }
        const bool z = getBool(pResetNav);
        if (z != resetWas_) {
            resetWas_ = z;
            for (int i : { (int)pBrowse, (int)pDepth, (int)pLat, (int)pLong, (int)pDisperse, (int)pWtSpread }) { set(i, 0); navDirty_ |= 1u << i; }
            for (int c = 0; c < kCh; ++c) for (int f : { (int)cDepth, (int)cLat, (int)cLong }) set(chan(c, f), 0);
            navDirty_ |= 1u << 31;
        }
    }

    bool anyKey() const { return nHeld_ > 0 || sustain_; }
    void release(int note)
    {
        for (int i = 0; i < nHeld_; ++i) if (held_[i] == note) { for (int k = i; k + 1 < nHeld_; ++k) held_[k] = held_[k + 1]; --nHeld_; break; }
    }
    void midi(const mpc::MidiEvent& e)
    {
        if (e.isNoteOn()) {
            const int mode = getInt(pMidi);
            awake_ = true; hush_ = false;
            release(e.note());
            if (nHeld_ < 32) held_[nHeld_++] = e.note();
            root_ = e.note(); lastVel_ = e.velocity() / 127.0f;
            if (mode == kMidiPoly) {
                int best = -1; float score = 1e9f;
                for (int c = 0; c < kCh; ++c) {
                    if (!getBool(chan(c, cOn))) continue;
                    const Voice& v = v_[c];
                    const float s = (v.note == e.note()) ? -1e6f : (v.held ? 1000.0f + (float)v.age * 1e-4f : v.key + (float)v.age * 1e-7f);
                    if (s < score) { score = s; best = c; }
                }
                if (best < 0) return;
                Voice& v = v_[best];
                v.note = e.note(); v.held = true; v.vel = lastVel_; v.age = ++clock_; v.fire = true;
                v.rootTarget = (float)e.note(); if (get(pGlide) <= 0 || v.key < 0.001f) v.root = v.rootTarget;
            } else {
                for (Voice& v : v_) {
                    v.vel = lastVel_; v.fire = true; v.rootTarget = (float)root_;
                    if (get(pGlide) <= 0 || (mode != kMidiPoly && v.key < 0.001f)) v.root = v.rootTarget;
                }
                // a chord struck from silence starts all voices in step, so that stacked voices add
                bool silent = true; for (const Voice& v : v_) if (v.amp > 0.001f) silent = false;
                if (silent) for (Voice& v : v_) { v.phase = 0; v.swayPh = 0; v.sway = 0; }
            }
        } else if (e.isNoteOff()) {
            release(e.note());
            for (Voice& v : v_) if (v.note == e.note()) { if (sustain_) v.pedal_ = true; else v.held = false; }
            if (nHeld_ > 0) { root_ = held_[nHeld_ - 1]; if (getInt(pMidi) != kMidiPoly) for (Voice& v : v_) v.rootTarget = (float)root_; }
        } else if (e.isAllNotesOff()) {
            nHeld_ = 0; sustain_ = false; for (Voice& v : v_) { v.held = false; v.pedal_ = false; }
            awake_ = false; hush_ = e.controller() == 120;          // all sound off: a short fade
        } else if (e.isController() && e.controller() == 1) {
            wheel_ = (float)e.controllerValue() / 127.0f;
        } else if (e.isController() && e.controller() == 64) {
            sustain_ = e.controllerValue() >= 64;
            if (!sustain_) for (Voice& v : v_) if (v.pedal_) { v.pedal_ = false; v.held = false; }
        } else if (e.isPitchBend()) bend_ = 2.0f * (float)e.pitchBend() / 8192.0f;
    }

    void block(float* L, float* R, int n, double bpm, bool song, double ppq)
    {
        const float dt = (float)n / sr_;
        const int midiMode = getInt(pMidi), chordSel = getInt(pChord), scale = getInt(pScale), pattern = getInt(pPattern);
        const float glide = get(pGlide) * 0.001f, att = get(pAttack) * 0.001f;
        const float rel = hush_ ? std::min(0.05f, get(pRelease) * 0.001f) : get(pRelease) * 0.001f;
        const bool sync = getInt(pClock) == 0;
        const double base = sync ? bpm / 60.0 : (double)get(pRate);
        const float gRatio = ratioValue(getInt(pRatio));
        const int phaseSet = getInt(pPhaseSet), shift = getInt(pShapeShift);
        float nav[3]; browsePath(get(pBrowse), nav);
        const float browse = get(pBrowse), axis[3] = { get(pLong), get(pLat), get(pDepth) + 1.5f * wheel_ };   // mod wheel: deeper
        const float disp = get(pDisperse);
        const float gPitch = 12.0f * getInt(pOctave) + getInt(pTranspose) + bend_;
        const int sphereSel = getInt(pSphere), wt = getInt(pWtSpread);
        static const int wtDir[kCh] = { -3, -2, -1, 1, 2, 3 }, detDir[kCh] = { -3, -2, -1, 1, 2, 3 };
        const float detune = (float)getInt(pDetune);
        const float posK = first_ ? 1.0f : 1.0f - std::exp(-dt / 0.008f);
        first_ = false;

        // voices on the same pitch add in step: stacked spreads are turned down a little so the list stays even
        float same = 0;
        for (int a = 0; a < kCh; ++a) for (int b = 0; b < kCh; ++b) if (kChord[chordSel][a] == kChord[chordSel][b]) same += 1;
        const float stack = midiMode == kMidiPoly ? 2.0f : std::pow(same / 6.0f, -0.25f);

        for (int c = 0; c < kCh; ++c) {
            Voice& v = v_[c];
            auto P = [&](int f) { return get(chan(c, f)); };
            // --- the LFO -------------------------------------------------------------------------------------------
            const int shape = ((int)P(cShape) + shift) % 25, type = (int)P(cType), mode = (int)P(cMode);
            const double ratio = (double)gRatio * ratioValue((int)P(cRatio)) * (1.0 + 0.01 * P(cTrim));
            double hz = base * ratio;
            if (hz > 20.0) hz = 440.0 * std::pow(2.0, std::floor(12.0 * std::log2(hz / 440.0) + 0.5) / 12.0);   // audio rate: in semitones
            hz = std::min(hz, 3000.0);
            double off = phaseSet == 1 ? 0.0 : (double)P(cPhase) / 24.0 * ratio;
            if (phaseSet == 2) off = c / 6.0;
            if (sync && song && hz <= 20.0) v.lfo = ppq * ratio - std::floor(ppq * ratio);
            double p0 = v.lfo + off; p0 -= std::floor(p0);
            v.lfo += hz * dt; v.lfo -= std::floor(v.lfo);
            const float period = (float)(1.0 / hz);
            auto typed = [&](float x, float dts) {
                if (type == 1) return x > 0.5f ? 1.0f : 0.0f;
                if (type == 2) {
                    const bool up = x > 0.5f;
                    if (up && !v.above) v.trig = 1; v.above = up;
                    const float out = v.trig; v.trig *= std::max(0.0f, 1.0f - dts / 0.06f); return out;
                }
                return x;
            };
            const float lfoNow = typed(shapes().at(shape, p0), dt);
            v.lfoVal = lfoNow;
            const int dest = (int)P(cDest);
            const float amt = P(cAmount) * 0.01f;

            // --- lock: hold what the global controls say now ------------------------------------------------------
            const float chordSemi = midiMode == kMidiPoly ? 0.0f : (float)kChord[chordSel][c];
            const int sphereNow = ((sphereSel + (int)std::lround(wt * wtDir[c] / 3.0 * (wt > 0))) % (kFactory + 1) + kFactory + 1) % (kFactory + 1);
            float gpos[3];
            for (int a = 0; a < 3; ++a) gpos[a] = nav[a] + axis[a] + disp * dispersionDirs()[pattern][c][a];
            const bool lockOn = P(cLock) >= 0.5f;
            if (lockOn && !v.locked) { std::memcpy(v.lPos, gpos, 12); v.lSphere = sphereNow; v.lPitch = gPitch + chordSemi; }
            v.locked = lockOn;

            // --- position in the sphere ---------------------------------------------------------------------------
            float want[3];
            for (int a = 0; a < 3; ++a) want[a] = v.locked ? v.lPos[a] : gpos[a];
            want[0] += P(cLong); want[1] += P(cLat); want[2] += P(cDepth);
            const float mod = amt * lfoNow;
            if (dest == kDestBrowse) { float a0[3], a1[3]; browsePath(browse, a0); browsePath(browse + 9.0f * mod, a1); for (int a = 0; a < 3; ++a) want[a] += a1[a] - a0[a]; }
            if (dest == kDestLong) want[0] += 2 * mod;
            if (dest == kDestLat) want[1] += 2 * mod;
            if (dest == kDestDepth) want[2] += 2 * mod;
            if (dest == kDestDisperse) for (int a = 0; a < 3; ++a) want[a] += 1.5f * mod * dispersionDirs()[pattern][c][a];
            for (int a = 0; a < 3; ++a) {
                if (!v.havePos) v.pos[a] = want[a];
                float d = want[a] - v.pos[a]; d -= 3.0f * std::floor(d / 3.0f + 0.5f);
                v.pos[a] += posK * d; v.pos[a] -= 3.0f * std::floor(v.pos[a] / 3.0f);
            }
            v.havePos = true;

            // --- pitch --------------------------------------------------------------------------------------------
            if (glide > 0) v.root += (v.rootTarget - v.root) * (1.0f - std::exp(-dt / (glide * 0.3f))); else v.root = v.rootTarget;
            float semi = v.root + (v.locked ? v.lPitch : gPitch + chordSemi) + P(cTrans);
            if (dest == kDestPitch) semi += 12.0f * mod;
            semi = quantise(semi, scale);
            const int whole = (int)std::floor(semi + 0.5f);
            const bool newNote = v.lastSemi != -1000 && whole != v.lastSemi;
            v.lastSemi = whole;
            float hzNote = 440.0f * std::exp2((semi - 69.0f) / 12.0f);
            float cents = detune * detDir[c];
            if (hzNote < 200.0f) cents *= hzNote / 200.0f;          // slow beats cancel bass: less detune down low
            const float f0 = std::max(4.0f, std::min(0.45f * sr_, hzNote * std::exp2((cents + P(cFine)) / 1200.0f)));
            uint32_t inc = (uint32_t)((double)f0 / sr_ * 4294967296.0);
            // Low notes: six voices drifting apart would cancel the bass. Below 220 Hz voices on the same note are held
            // together and only sway against each other (the amount and rate follow Detune).
            const bool low = hzNote < 220.0f;
            if (low) {
                const float flat = std::max(4.0f, hzNote * std::exp2(P(cFine) / 1200.0f));
                const float beat = flat * (std::exp2(detune * detDir[c] / 1200.0f) - 1.0f);
                const float depth = 0.11f * std::min(1.0f, detune / 5.0f);
                v.swayPh += beat * dt; v.swayPh -= std::floor(v.swayPh);
                const float sway = depth * std::sin(2 * kPi * v.swayPh);
                const uint32_t nominal = (uint32_t)((double)flat / sr_ * 4294967296.0);
                uint32_t end = v.phase + nominal * (uint32_t)n + (uint32_t)(int32_t)((sway - v.sway) * 4294967296.0f);
                for (int j = 0; j < c; ++j) {
                    const Voice& o = v_[j];
                    if (!o.low || o.amp <= 1e-5f || std::fabs(o.pitch - (semi + P(cFine) * 0.01f)) > 0.01f) continue;
                    const uint32_t want = o.phase + (uint32_t)(int32_t)((sway - o.sway) * 4294967296.0f);
                    const int32_t err = (int32_t)(want - end);
                    end += (uint32_t)(int32_t)((float)err * std::min(1.0f, dt / 0.03f));
                    break;
                }
                inc = (uint32_t)((int32_t)(end - v.phase) / n);
                v.sway = sway;
            } else { v.sway = 0; v.swayPh = 0; }
            v.low = low; v.pitch = semi + P(cFine) * 0.01f;

            // --- envelopes ----------------------------------------------------------------------------------------
            const bool on = P(cOn) >= 0.5f;
            const bool keyDown = midiMode == kMidiDrone ? awake_ : (midiMode == kMidiChord ? anyKey() : v.held);
            if (keyDown) v.key = std::min(1.0f, v.key + dt / att);
            else { v.key *= std::exp(-dt * 5.0f / rel); if (v.key < 1e-4f) v.key = 0; }
            const bool noteHeld = midiMode == kMidiPoly ? v.held : anyKey();
            const bool fire = v.fire || (mode == kModeNote && newNote);
            v.fire = false;
            if (fire) { v.stage = 1; v.t = 0; v.hold = 0.5f * period; }
            const float peak = shapes().peak[shape];
            const float ta = std::max(0.003f, peak * period), tr = std::max(0.012f, (1 - peak) * period);
            float envAmp = 1.0f;
            if (mode == kModeNote || mode == kModeKeyboard) {
                if (v.stage == 1) { v.env += dt / ta; if (v.env >= 1) { v.env = 1; v.stage = mode == kModeNote ? 2 : 3; } }
                else if (v.stage == 2) { v.hold -= dt; if (!noteHeld && v.hold <= 0) v.stage = 3; }
                else if (v.stage == 3) { v.env -= dt / tr; if (v.env <= 0) { v.env = 0; v.stage = 0; } }
                envAmp = v.env;
            } else if (mode == kModeGate || mode == kModeGateSus) {
                if (v.stage == 1) {
                    v.t += dt / period;
                    if (mode == kModeGateSus && noteHeld && v.t > std::max(peak, 0.02f)) v.t = std::max(peak, 0.02f);
                    if (v.t >= 1) v.stage = 0;
                }
                envAmp = v.stage == 1 ? typedEnv(type, shapes().at(shape, std::min(v.t, 0.999f))) : 0.0f;
            } else envAmp = lfoNow;
            if (P(cVca) < 0.5f) envAmp = 1.0f;
            if (dest == kDestLevel) envAmp *= std::max(0.0f, 1.0f - std::fabs(amt) * (amt >= 0 ? 1.0f - lfoNow : lfoNow));
            const float lv = P(cLevel) * 0.01f;
            const float vel = midiMode == kMidiDrone ? 1.0f : 0.5f + 0.5f * v.vel;
            const float target = on ? lv * lv * envAmp * v.key * vel * stack : 0.0f;

            // --- sphere and oscillator ----------------------------------------------------------------------------
            const Sphere* sph = sphereAt(v.locked ? v.lSphere : sphereNow);
            if (v.sphere == nullptr) { v.sphere = sph; v.fade = 1; }
            else if (sph != v.sphere && v.fade >= 1) { v.old = v.sphere; v.sphere = sph; v.fade = 0; v.cur.sphere = nullptr; }
            const int level = levelFor(f0);
            Src next; makeSrc(next, v.sphere, v.pos, level);
            float buf[kBlock];
            const bool audible = target > 1e-5f || v.amp > 1e-5f;
            if (audible) {
                if (v.cur.sphere == nullptr && v.fade >= 1) v.cur = next;
                if (v.fade < 1) {
                    Src o; makeSrc(o, v.old, v.pos, level);
                    float a[kBlock];
                    renderSrc(o, o.w, v.phase, inc, a, n);
                    renderSrc(next, next.w, v.phase, inc, buf, n);
                    const float step = 1.0f / (0.02f * sr_);
                    for (int i = 0; i < n; ++i) { const float k = std::min(1.0f, v.fade + step * (i + 1)); buf[i] = a[i] + k * (buf[i] - a[i]); }
                    v.fade = std::min(1.0f, v.fade + step * n);
                } else if (v.cur.same(next)) {
                    renderSrc(v.cur, next.w, v.phase, inc, buf, n);
                } else {                                     // another cell or another band limit: cross-fade the block
                    float a[kBlock];
                    renderSrc(v.cur, v.cur.w, v.phase, inc, a, n);
                    renderSrc(next, next.w, v.phase, inc, buf, n);
                    for (int i = 0; i < n; ++i) buf[i] = a[i] + (float)(i + 1) / (float)n * (buf[i] - a[i]);
                }
                v.cur = next;
            } else { v.cur.sphere = nullptr; v.fade = 1; v.sphere = sph; }
            v.phase += inc * (uint32_t)n;

            // --- level and pan ------------------------------------------------------------------------------------
            const float pan = (P(cPan) * 0.01f + 1.0f) * 0.25f * kPi;
            const float gl = std::cos(pan), gr = std::sin(pan);
            const float k = 1.0f - std::exp(-1.0f / (0.0012f * sr_));
            if (audible) {
                for (int i = 0; i < n; ++i) {
                    v.amp += k * (target - v.amp);
                    v.gl += k * (gl - v.gl); v.gr += k * (gr - v.gr);
                    const float s = buf[i] * v.amp * 0.36f;
                    L[i] += s * v.gl; R[i] += s * v.gr;
                }
                if (target == 0 && v.amp < 1e-5f) v.amp = 0;
            } else { v.gl = gl; v.gr = gr; }
        }
    }
    static float typedEnv(int type, float x) { return type == 1 ? (x > 0.5f ? 1.0f : 0.0f) : x; }

    void output(float* L, float* R, int n)
    {
        const float tone = get(pTone), space = hush_ ? 0.0f : get(pSpace) * 0.01f,       // all sound off drops the room too
                    fb = 0.25f + 0.235f * get(pSize) * 0.01f;
        const float vol = get(pVolume);                        // 0.5 dB a step, 70 = unity
        const float gain = 0.9f * std::pow(10.0f, (vol - 70.0f) / 40.0f) * std::min(1.0f, vol / 10.0f);
        const bool filter = tone < 19900.0f;
        const float g = std::tan(kPi * std::min(tone, 0.45f * sr_) / sr_), kq = 1.414f;
        const float a1 = 1.0f / (1.0f + g * (g + kq)), a2 = g * a1, a3 = g * a2;
        if (space <= 0 && space_mix_ < 1e-4f && !space_.clean) { space_.clear(); space_mix_ = 0; }
        const float smooth = 1.0f - std::exp(-1.0f / (0.005f * sr_));
        for (float& z : svf_) if (std::fabs(z) < 1e-18f) z = 0;
        for (int i = 0; i < n; ++i) {
            float x[2] = { L[i], R[i] };
            if (filter) for (int c = 0; c < 2; ++c) {
                float &z1 = svf_[2 * c], &z2 = svf_[2 * c + 1];
                const float v3 = x[c] - z2, v1 = a1 * z1 + a2 * v3, v2 = z2 + a2 * z1 + a3 * v3;
                z1 = 2 * v1 - z1; z2 = 2 * v2 - z2; x[c] = v2;
            }
            space_mix_ += smooth * (space - space_mix_);
            if (space > 0 || space_mix_ >= 1e-4f) {
                float wl, wr; space_.run(x[0], x[1], fb, wl, wr);
                x[0] += space_mix_ * (0.9f * wl - 0.25f * x[0]); x[1] += space_mix_ * (0.9f * wr - 0.25f * x[1]);
            }
            vol_ += smooth * (gain - vol_);
            for (int c = 0; c < 2; ++c) {
                float y = x[c] * vol_;
                if (!(std::fabs(y) < 32.0f) || std::fabs(y) < 1e-15f) y = 0;
                const float a = std::fabs(y);
                if (a > 0.6f) { const float o = (a - 0.6f) / 0.35f; y = std::copysign(0.6f + 0.35f * o / (1.0f + o), y); }
                (c ? R : L)[i] = y;
            }
        }
    }

    // the six lights on the sphere, and the status line: told to the host, a few at a time, about 20 times a second
    void report(int n)
    {
        since_ += n;
        for (int c = 0; c < kCh; ++c) {
            const Voice& v = v_[c];
            const float az = v.pos[0] / 3.0f * 2 * kPi, el = 1.0f * std::sin(v.pos[1] / 3.0f * 2 * kPi);
            const float r = 0.62f + 0.3f * (0.5f + 0.5f * std::cos(v.pos[2] / 3.0f * 2 * kPi));
            // c * a small fixed offset keeps voices on the same spot visible
            const float ox = 0.035f * std::cos(c * kPi / 3), oy = 0.035f * std::sin(c * kPi / 3);
            lamp_[2 * c] = 0.5f + 0.5f * (r * std::cos(el) * std::sin(az) + ox);
            lamp_[2 * c + 1] = 0.5f + 0.5f * (r * std::sin(el) * 0.95f + oy);
        }
        if (navDirty_) {
            for (int i = 0; i < 31; ++i) if (navDirty_ & (1u << i)) notifyHostParameterChanged(i);
            if (navDirty_ >> 31) for (int c = 0; c < kCh; ++c) for (int f : { (int)cDepth, (int)cLat, (int)cLong }) notifyHostParameterChanged(chan(c, f));
            navDirty_ = 0;
        }
        if (statusDirty_.exchange(false)) { set(pStatus, (float)((getInt(pStatus) + 1) & 15)); notifyHostParameterChanged(pStatus); requestDisplayUpdate(); }
        if (since_ < (int)(sr_ / 20)) return;
        bool sounding = false;                       // lights move on screen only while something is heard
        for (const Voice& v : v_) sounding = sounding || v.amp > 1e-4f;
        if (!sounding) { since_ = 0; return; }
        int budget = 6;
        for (int k = 0; k < 2 * kCh && budget > 0; ++k) {
            const int i = (nextLamp_ + k) % (2 * kCh);
            if (std::fabs(lamp_[i] - lampShown_[i]) < 0.006f) continue;
            lampShown_[i] = lamp_[i];
            set(pLamp + i, lamp_[i]);
            notifyHostParameterChanged(pLamp + i);
            --budget;
            if (budget == 0) nextLamp_ = (i + 1) % (2 * kCh);
        }
        since_ = 0;
    }

    std::unique_ptr<Sphere> factory_[kFactory];
    Voice v_[kCh];
    Space space_;
    float sr_ = 0, svf_[4] = {}, vol_ = 0, space_mix_ = 0, bend_ = 0, lastVel_ = 1;
    int held_[32] = {}, nHeld_ = 0, root_ = 48;
    float wheel_ = 0;
    bool awake_ = false, hush_ = false;
    bool sustain_ = false, first_ = true, resyncWas_ = false, resetWas_ = false;
    uint32_t clock_ = 0, navDirty_ = 0;
    int since_ = 0, nextLamp_ = 0;
    float lamp_[2 * kCh] = {}, lampShown_[2 * kCh] = {};
    std::atomic<bool> clear_{ true }, quit_{ false }, haveLoaded_{ false }, statusDirty_{ false };
    std::atomic<float> rate_{ 44100 };
    std::atomic<int> statusCode_{ 0 };
    Lock loaded_[kCh];

    // own sphere: the worker builds, the audio thread swaps, the worker deletes
    std::thread worker_;
    std::atomic<Sphere*> pending_{ nullptr }, retired_{ nullptr };
    Sphere* own_ = nullptr; Sphere* ownOld_ = nullptr;
    std::mutex namesLock_;
    std::vector<std::string> names_;
    std::string path_, wanted_, srcPath_, folder_;
    std::vector<WaveFile> files_;
    std::vector<float> src_;
    CutSettings built_;
    bool scanned_ = false, rescanWas_ = false, told_ = false;
    int toldCode_ = 0;
    std::string toldPath_;
};

}  // namespace sp

#ifndef SP_NO_ENTRY
using sp::Spherez;
GC_PLUGIN_ENTRY(Spherez)
#endif
