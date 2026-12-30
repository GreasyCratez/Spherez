// Probe: drives the plugin as a host would and measures it. SPDX-License-Identifier: MIT
#define SP_NO_ENTRY
#include "../src/Spherez.cpp"
#include <cstdio>
#include <cstdlib>
#include <chrono>

using namespace sp;
static int fails = 0;
#define CHECK(c, ...) do { const bool ok_ = (c); std::printf("%s ", ok_ ? "  ok  " : "  FAIL"); std::printf(__VA_ARGS__); std::printf("\n"); if (!ok_) ++fails; } while (0)

struct Host {
    Spherez p{ false };
    float sr = 44100;
    std::vector<float> L, R;
    Host() { p.internalSetSampleRate(sr); p.internalSetBlockSize(512); p.internalResume(); p.workerRound(); }
    void set(int i, float v) { p.set(i, v); }
    void midi(int status, int d1, int d2) { VstMidiEvent m{}; m.type = kVstMidiType; m.byteSize = sizeof m; m.midiData[0] = (char)status; m.midiData[1] = (char)d1; m.midiData[2] = (char)d2;
        VstEvents e{}; e.numEvents = 1; e.events[0] = reinterpret_cast<VstEvent*>(&m); p.internalAddMidi(&e); }
    void on(int n, int v = 100) { midi(0x90, n, v); }
    void off(int n) { midi(0x80, n, 0); }
    void run(double seconds, int block = 128)
    {
        int total = (int)(seconds * sr);
        std::vector<float> a((size_t)block), b((size_t)block);
        float* out[2] = { a.data(), b.data() };
        while (total > 0) { const int n = std::min(block, total); p.internalProcess(nullptr, out, n);
            L.insert(L.end(), a.begin(), a.begin() + n); R.insert(R.end(), b.begin(), b.begin() + n); total -= n; }
    }
    void clear() { L.clear(); R.clear(); }
    // one plain voice: only A, centre, no detune
    void solo() { for (int c = 1; c < kCh; ++c) set(chan(c, cOn), 0); set(chan(0, cPan), 0); set(pDetune, 0); set(pDisperse, 0); set(pAttack, 1); }
};

static float peak(const std::vector<float>& x) { float p = 0; for (float v : x) p = std::max(p, std::fabs(v)); return p; }
static double rms(const std::vector<float>& x, size_t a = 0, size_t b = (size_t)-1) { b = std::min(b, x.size()); double s = 0; for (size_t i = a; i < b; ++i) s += (double)x[i] * x[i]; return b > a ? std::sqrt(s / (b - a)) : 0; }
static float maxStep(const std::vector<float>& x, size_t a = 1, size_t b = (size_t)-1) { float m = 0; for (size_t i = std::max<size_t>(1, a); i < std::min(b, x.size()); ++i) m = std::max(m, std::fabs(x[i] - x[i - 1])); return m; }
static bool finite(const std::vector<float>& x) { for (float v : x) if (!std::isfinite(v)) return false; return true; }
static double tone(const std::vector<float>& x, double hz, size_t a, size_t n, double sr = 44100)
{
    double re = 0, im = 0, ws = 0;
    for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * 3.141592653589793 * i / n); ws += w;
        const double ph = 2 * 3.141592653589793 * hz * i / sr; re += w * x[a + i] * std::cos(ph); im += w * x[a + i] * std::sin(ph); }
    return 2 * std::sqrt(re * re + im * im) / ws;
}
static double pitchOf(const std::vector<float>& x, double expect, size_t a, size_t n)
{
    double best = 0, bv = -1;
    for (double c = -30; c <= 30; c += 0.5) { const double f = expect * std::pow(2, c / 1200); const double v = tone(x, f, a, n); if (v > bv) { bv = v; best = c; } }
    return best;
}
static void writeWav(const char* path, const std::vector<float>& L, const std::vector<float>& R)
{
    std::FILE* f = std::fopen(path, "wb"); if (!f) return;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t n = (uint32_t)L.size() * 4;
    std::fwrite("RIFF", 1, 4, f); u32(36 + n); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32(44100); u32(176400); u16(4); u16(16); std::fwrite("data", 1, 4, f); u32(n);
    for (size_t i = 0; i < L.size(); ++i) { u16((uint16_t)(int16_t)(std::max(-1.f, std::min(1.f, L[i])) * 32767)); u16((uint16_t)(int16_t)(std::max(-1.f, std::min(1.f, R[i])) * 32767)); }
    std::fclose(f);
}

static void core()
{
    std::printf("-- tables and wrap\n");
    {
        auto t0 = std::chrono::steady_clock::now(); Host h; const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        CHECK(ms < 3000, "plugin opens in %.0f ms (14 spheres built)", ms);
        auto sph = buildFactory(0);
        for (int axis = 0; axis < 3; ++axis) {
            float worst = 0, inside = 0; Src s; float pos[3] = { 0.3f, 1.7f, 0.9f }; float prev[kWaveLen * 4] = {}, now[kWaveLen * 4];
            for (int k = 0; k <= 600; ++k) {
                pos[axis] = 2.5f + k * 0.005f;                      // crosses 3 -> 0
                makeSrc(s, sph.get(), pos, 0);
                renderSrc(s, s.w, 0, 1u << 23, now, 512);
                float d = 0; if (k) for (int i = 0; i < 512; ++i) d = std::max(d, std::fabs(now[i] - prev[i]));
                if (k >= 95 && k <= 105) worst = std::max(worst, d); else inside = std::max(inside, d);
                std::memcpy(prev, now, sizeof now);
            }
            CHECK(worst <= inside * 1.05f + 1e-4f, "axis %d wraps without a step: at the seam %.4f, elsewhere %.4f", axis, worst, inside);
        }
        float a[3], b[3]; float worst = 0; browsePath(0, a);
        for (int k = 1; k <= 2700; ++k) { browsePath(k * 0.01f, b); for (int i = 0; i < 3; ++i) { float d = b[i] - a[i]; d -= 3 * std::floor(d / 3 + .5f); worst = std::max(worst, std::fabs(d)); } std::memcpy(a, b, 12); }
        CHECK(worst < 0.0101f, "browse path moves evenly all round: largest step %.4f", worst);
        std::vector<int> seen(27); for (int i = 0; i < 27; ++i) { browsePath((float)i, a); seen[(int)std::lround(a[0]) % 3 + 3 * ((int)std::lround(a[1]) % 3) + 9 * ((int)std::lround(a[2]) % 3)]++; }
        CHECK(*std::min_element(seen.begin(), seen.end()) == 1, "browse visits all 27 waves");
    }
    std::printf("-- tuning, chords, scales\n");
    {
        for (int note : { 36, 60, 84 }) {
            Host h; h.solo(); h.set(pSphere, 7); h.on(note); h.run(2.5);
            const double f = mpc::noteToHz((float)note);
            CHECK(std::fabs(pitchOf(h.L, f, 22050, 65536)) <= 2.0, "note %d: %.1f cents", note, pitchOf(h.L, f, 22050, 65536));
        }
        int bad = 0;
        for (int sel = 0; sel < 26; ++sel) for (int c = 0; c < kCh; ++c) {
            Host h; h.set(pSphere, 7); h.set(pChord, (float)sel); h.set(pDetune, 0); h.set(pAttack, 1);
            for (int k = 0; k < kCh; ++k) if (k != c) h.set(chan(k, cOn), 0);
            h.on(60); h.run(0.6);
            const double f = mpc::noteToHz(60.0f + kChord[sel][c]);
            if (std::fabs(pitchOf(h.L, f, 4410, 16384)) > 6 || tone(h.L, f, 4410, 16384) < 0.005) ++bad;
        }
        CHECK(bad == 0, "26 spreads x 6 voices play the table's notes (%d wrong)", bad);
        CHECK(quantise(6, 1) == 5 && quantise(63, 2) == 63 && quantise(64, 2) == 63 && quantise(1.4f, 3) == 1 && quantise(1.4f, 0) == 1.4f, "scales");
    }
    std::printf("-- low end: six stacked voices against one\n");
    {
        for (int note : { 28, 36, 48 }) {
            Host one; one.solo(); one.set(pSphere, 7); one.set(pDetune, 3); one.on(note); one.run(12);
            Host six; six.set(pSphere, 7); six.set(pDetune, 3); six.set(pDisperse, 0.35f); for (int c = 0; c < kCh; ++c) six.set(chan(c, cPan), 0); six.set(pAttack, 1); six.on(note); six.run(12);
            const double f = mpc::noteToHz((float)note); double worst = 1e9;
            for (size_t a = 0; a + 44100 <= six.L.size(); a += 44100) worst = std::min(worst, tone(six.L, f, a, 44100) / (tone(one.L, f, 11025, 44100) + 1e-12));
            CHECK(worst > 1.0, "note %d: weakest second of the six-voice fundamental is %.1f x one voice", note, worst);
        }
    }
    std::printf("-- aliasing\n");
    for (int sp_ : { 0, 6, 8, 11 }) for (int note : { 96, 108 }) {
        Host h; h.solo(); h.set(pSphere, (float)sp_); h.set(pBrowse, 8); h.set(pScale, 0); h.on(note); h.run(1.6);
        const int N = 65536; std::vector<double> re(N), im(N);
        for (int i = 0; i < N; ++i) { const double t = 2 * 3.141592653589793 * i / N; const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t); re[i] = w * h.L[4096 + i]; }
        fft(re.data(), im.data(), N, false);
        const double f0 = mpc::noteToHz((float)note); double good = 0, other = 0;
        for (int k = 4; k < N / 2; ++k) { const double f = k * 44100.0 / N; const double e = re[k] * re[k] + im[k] * im[k];
            const double m = std::round(f / f0); if (m >= 1 && std::fabs(f - m * f0) < 5.0) good += e; else other += e; }
        const double db = 10 * std::log10(other / (good + 1e-30) + 1e-30);
        CHECK(db < -55, "sphere %d note %d: everything between the harmonics %.0f dB", sp_, note, db);
    }
    std::printf("-- LFO ratios and phases\n");
    {
        auto pulses = [](int ratio, int phase, int set, int ch, double secs) {
            Host h; h.solo(); for (int c = 0; c < kCh; ++c) h.set(chan(c, cOn), c == ch); h.set(chan(ch, cPan), 0);
            h.set(chan(ch, cVca), 1); h.set(chan(ch, cShape), 23); h.set(chan(ch, cRatio), (float)ratio); h.set(chan(ch, cPhase), (float)phase); h.set(pPhaseSet, (float)set);
            h.on(72); h.run(secs);
            std::vector<double> ups; bool high = true; float env = 0;
            for (size_t i = 0; i < h.L.size(); ++i) { env = std::max(std::fabs(h.L[i]), env * 0.99f); const bool now = env > (high ? 0.01f : 0.02f); if (now && !high) ups.push_back(i / 44100.0); high = now; }
            return ups; };
        for (int r : { 9, 11, 12, 13, 15, 19 }) {
            auto u = pulses(r, 0, 0, 0, 16.3); const double want = 1.0 / (2.0 * ratioValue(r));
            const double got = u.size() > 1 ? (u.back() - u.front()) / (u.size() - 1) : 0;
            CHECK(std::fabs(got - want) < want * 0.01, "ratio %s: period %.4f s (want %.4f)", ratioNames()[r].c_str(), got, want);
        }
        auto a = pulses(12, 0, 0, 0, 4), b = pulses(12, 6, 0, 0, 4), c = pulses(12, 6, 2, 2, 4);
        CHECK(a.size() > 2 && b.size() > 2 && std::fabs(std::fmod(a[2] - b[2] + 10.0, 0.5) - 0.125) < 0.01, "phase 6/24 beat leads by %.3f s (want 0.125)", a.size() > 2 && b.size() > 2 ? std::fmod(a[2] - b[2] + 10.0, 0.5) : -1);
        CHECK(a.size() > 2 && c.size() > 2 && std::fabs(std::fmod(a[2] - c[2] + 10.0, 0.5) - 0.5 * 2 / 6) < 0.01, "60 Apart: voice C leads A by %.3f s (want 0.167)", c.size() > 2 ? std::fmod(a[2] - c[2] + 10.0, 0.5) : -1);
    }
    std::printf("-- clicks\n");
    {
        Host ref; ref.solo(); ref.set(pSphere, 7); ref.on(48); ref.run(2);
        const float base = maxStep(ref.L, 4410);
        auto probe = [&](const char* what, auto change, float limit) {
            Host h; h.solo(); h.set(pSphere, 7); h.on(48); h.run(0.3); float worst = 0;
            for (int k = 0; k < 24; ++k) { const size_t a = h.L.size(); change(h, k); h.run(0.0437); worst = std::max(worst, maxStep(h.L, a)); }
            CHECK(worst < limit, "%s: largest sample step %.4f (steady %.4f)", what, worst, base);
        };
        probe("sphere change", [](Host& h, int k) { h.set(pSphere, (k & 1) ? 0.f : 7.f); }, base * 5);
        probe("depth jumps", [](Host& h, int k) { h.set(pDepth, (k % 5) * 0.63f); }, base * 5);
        probe("browse sweep", [](Host& h, int k) { h.set(pBrowse, k * 1.13f); }, base * 5);
        probe("voice off / on", [](Host& h, int k) { h.set(chan(0, cOn), k & 1); }, base * 3);
        probe("pan and level", [](Host& h, int k) { h.set(chan(0, cPan), (k & 1) ? 100.f : -100.f); h.set(chan(0, cLevel), (k & 1) ? 100.f : 30.f); }, base * 3);
        probe("space on / off", [](Host& h, int k) { h.set(pSpace, (k & 1) ? 60.f : 0.f); }, base * 3);
        probe("note on / off", [](Host& h, int k) { if (k & 1) h.off(48); else h.on(48); }, base * 3);
    }
    std::printf("-- own waves\n");
    {
        Host h; h.run(0.1); std::string s; h.p.formatValue(pFile, 0, s);
        CHECK(s == "Bell Drift", "factory example listed: \"%s\"", s.c_str());
        h.set(pSphere, 14); h.p.workerRound(); h.on(48); h.run(0.5);
        CHECK(rms(h.L, 4410) > 0.01 && finite(h.L), "own sphere sounds: rms %.3f", rms(h.L, 4410));
        h.set(pFold, 70); h.set(pBits, 5); h.set(pMetal, 80); h.set(pLowpass, 40); h.set(pCutSpread, 2.5f); h.set(pCutShift, 33); h.set(pCutStretch, 3); h.p.workerRound(); h.clear(); h.run(0.5);
        CHECK(rms(h.L) > 0.01 && finite(h.L) && peak(h.L) <= 0.95f, "all cut effects: rms %.3f peak %.2f", rms(h.L), peak(h.L));
        std::vector<float> out;
        auto put = [](const char* p, const std::vector<uint8_t>& d) { std::FILE* f = std::fopen(p, "wb"); std::fwrite(d.data(), 1, d.size(), f); std::fclose(f); };
        put("build/bad.wav", { 'R','I','F','F', 4, 0, 0, 0, 'W','A','V','E', 'f','m','t',' ', 255, 255, 255, 255, 1, 0 });
        CHECK(loadWav("build/bad.wav", 1000, out) == WavResult::CannotRead, "damaged WAV refused");
        std::vector<float> quiet(9000, 0.0f); writeWav("build/silent.wav", quiet, quiet);
        CHECK(loadWav("build/silent.wav", 100000, out) == WavResult::Silent, "silent WAV refused");
        CHECK(loadWav("build/none.wav", 1000, out) == WavResult::CannotRead, "missing WAV refused");
        std::vector<float> tiny(100, 0.5f); tiny[3] = -0.5f; auto sm = cutSphere(tiny, CutSettings()); CHECK(sm != nullptr, "a 100-sample file cuts without trouble");
        {
            h.set(pSphere, 14); h.clear(); bool ok = true;
            for (int k = 0; k < 120; ++k) { h.set(pCutShift, (float)(k % 90)); if (k % 7 == 0) h.set(pSphere, (k % 14) ? 14.f : 2.f); h.p.workerRound(); h.run(k % 3 ? 0.004 : 0.03); }
            ok = finite(h.L) && peak(h.L) <= 0.95f;
            CHECK(ok && rms(h.L) > 0.005, "own sphere rebuilt 120 times while playing: peak %.2f", peak(h.L));
        }
        std::vector<uint8_t> state = h.p.internalSaveState();
        Host g; g.p.internalLoadState(state.data(), state.size()); g.p.workerRound(); g.run(0.2);
        CHECK(g.p.getInt(pFile) == h.p.getInt(pFile) && g.p.getInt(pSphere) == 14, "state brings back the file and sphere");
    }
    std::printf("-- lock, lights, keys\n");
    {
        Host h; h.set(pSphere, 7); h.on(60); h.run(0.3); h.set(chan(0, cLock), 1); h.run(0.1);
        for (int c = 1; c < kCh; ++c) h.set(chan(c, cOn), 0); h.set(pDetune, 0); h.run(0.3); h.set(pTranspose, 7); h.set(pDepth, 1.5f); h.clear(); h.run(1.0);
        CHECK(std::fabs(pitchOf(h.L, mpc::noteToHz(60), 4410, 32768)) < 4, "a locked voice ignores transpose");
        Host l; l.on(60); l.set(pDepth, 1); l.run(0.5); CHECK(std::fabs(l.p.get(pLamp) - 0.5f) > 0.001f || std::fabs(l.p.get(pLamp + 1) - 0.5f) > 0.001f, "lights move");
        Host po; po.set(pMidi, kMidiPoly); po.set(pRelease, 20); po.on(60); po.on(64); po.on(67); po.run(0.5);
        CHECK(tone(po.L, mpc::noteToHz(64), 4410, 16384) + tone(po.R, mpc::noteToHz(64), 4410, 16384) > 0.01, "Poly: each key has a voice");
        po.off(60); po.off(64); po.off(67); po.clear(); po.run(0.6); CHECK(rms(po.L, 22050) < 1e-4, "Poly: silent after release");
        Host ch; ch.run(0.3); CHECK(rms(ch.L) < 1e-6, "Init is silent until a key is played"); ch.on(48); ch.run(0.3); ch.off(48); ch.run(2.5);
        CHECK(rms(ch.L, ch.L.size() - 4410) < 1e-4, "Chord mode falls silent after release");
        for (int block : { 32, 441, 512 }) { Host b; b.on(50); b.run(0.5, block); CHECK(finite(b.L) && rms(b.L, 4410) > 0.01, "block size %d", block); }
    }
    std::printf("-- drone waits for a key\n");
    {
        auto find = [](const char* n) { Spherez p(false); for (int k = 0; k < p.numPrograms(); ++k) if (std::string(n) == p.programName(k)) return k; return 0; };
        auto level = [](Host& h, double s) { h.clear(); h.run(s); return rms(h.L, h.L.size() * 3 / 4) + rms(h.R, h.R.size() * 3 / 4); };
        int silent = 0, drones = 0;
        const int n = Spherez(false).numPrograms();
        for (int k = 0; k < n; ++k) { Host h; h.p.setProgram(k); h.clear(); h.run(1.0); if (peak(h.L) == 0 && peak(h.R) == 0) ++silent; if (h.p.getInt(pMidi) == kMidiDrone) ++drones; }
        CHECK(silent == n && drones > 0, "all %d programs (%d drones) are silent with no key", silent, drones);
        const int hull = find("Drone: Hull");
        Host h; h.p.setProgram(hull); h.set(pAttack, 20); h.set(pRelease, 100); h.run(0.2);
        h.on(48); h.run(0.2); h.off(48);
        CHECK(level(h, 2.0) > 0.01, "a key starts the drone and it holds after release");
        const double held = level(h, 1.0);
        h.midi(0xB0, 123, 0); CHECK(level(h, 1.5) < 1e-4, "all notes off fades it out");
        CHECK(level(h, 1.0) < 1e-4, "and it stays out");
        h.on(50); h.off(50); CHECK(level(h, 1.0) > held * 0.3, "until the next key");
        h.midi(0xB0, 120, 0); CHECK(level(h, 0.5) < 1e-4, "all sound off fades it out fast");
        h.on(48); h.off(48); h.run(0.5); h.p.setProgram(find("Drone: Tide")); CHECK(level(h, 1.0) == 0, "silent after a program change");
        h.on(48); h.off(48); h.run(2.0); const auto state = h.p.internalSaveState();
        h.p.internalLoadState(state.data(), state.size()); CHECK(level(h, 1.0) == 0, "silent after a project load");
        h.on(48); h.off(48); h.run(2.0); h.p.internalSuspend(); h.p.internalResume(); CHECK(level(h, 1.0) == 0, "silent after suspend and resume");
        Host c; c.run(0.1); c.on(48); c.run(0.5); c.set(pMidi, kMidiDrone); c.off(48);
        CHECK(level(c, 3.0) > 0.01, "a playing patch switched to Drone keeps sounding");
        Host v; v.set(pMidi, kMidiDrone); for (int k = 0; k < kCh; ++k) { v.set(chan(k, cVca), 1); v.set(chan(k, cMode), kModeDrone); }
        CHECK(level(v, 1.0) == 0, "LFO mode Drone with LFO > VCA is silent with no key");
        v.on(48); v.off(48); CHECK(level(v, 2.0) > 0.005, "and runs from the first key");
    }
    std::printf("-- mod wheel\n");
    {
        auto take = [](int cc, float depth) { Host h; h.set(pSphere, 0); h.set(pDepth, depth); if (cc >= 0) h.midi(0xB0, 1, cc); h.on(48); h.run(1.0); return h.L; };
        CHECK(take(-1, 0) == take(0, 0), "wheel at 0 changes nothing");
        const auto a = take(127, 0), b = take(-1, 1.5f), c = take(-1, 0);
        double ab = 0, ac = 0; for (size_t i = 22050; i < a.size(); ++i) { ab += std::fabs(a[i] - b[i]); ac += std::fabs(a[i] - c[i]); }
        CHECK(ab < ac * 0.02 && ac > 1, "wheel full up is Depth + 1.5");
    }
    std::printf("-- abuse: everything at the ends for 20 s\n");
    {
        Host h; std::srand(5); bool ok = true; float pk = 0;
        for (int k = 0; k < 400; ++k) {
            for (int i = 0; i < kSoundParams; ++i) if (std::rand() % 6 == 0) h.p.setNormalised(i, (std::rand() % 3) * 0.5f);
            if (k % 40 == 0) h.p.workerRound();
            h.on(24 + std::rand() % 90); if (k % 3 == 0) h.off(24 + std::rand() % 90); h.run(0.05, 32 + std::rand() % 480);
            ok = ok && finite(h.L) && finite(h.R); pk = std::max(pk, std::max(peak(h.L), peak(h.R))); h.clear();
        }
        CHECK(ok && pk <= 0.95f, "finite, peak %.2f", pk);
    }
    std::printf("-- CPU\n");
    {
        double best = 1e9;
        for (int r = 0; r < 5; ++r) {
            Host h; h.set(pSphere, 4); h.set(pMidi, kMidiDrone); h.set(pSpace, 40); h.set(pTone, 5000); h.set(pDisperse, 1); for (int c = 0; c < kCh; ++c) { h.set(chan(c, cDest), kDestBrowse); h.set(chan(c, cAmount), 80); h.set(chan(c, cVca), 1); h.set(chan(c, cRatio), 19); }
            h.on(48); h.run(0.2); auto t0 = std::chrono::steady_clock::now(); h.run(10); best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 10);
        }
        CHECK(best < 5.0, "six voices moving, space and filter on: %.2f %% of one PC core (best of 5)", best);
    }
}

// loudness of every program: loudest 400 ms over a held chord (C2 G2 C3 E3), and the peak
static void programs()
{
    std::vector<double> db; const Spherez probe(false); const int n = probe.numPrograms();
    for (int k = 0; k < n; ++k) {
        Host h; h.p.setProgram(k); h.run(0.05); for (int q : { 36, 43, 48, 52 }) h.on(q); h.run(4.0); for (int q : { 36, 43, 48, 52 }) h.off(q); h.run(1.0);
        double loud = 0; for (size_t a = 0; a + 17640 <= h.L.size(); a += 4410) loud = std::max(loud, (rms(h.L, a, a + 17640) + rms(h.R, a, a + 17640)) / 2);
        db.push_back(20 * std::log10(loud + 1e-9));
        const float pk = std::max(peak(h.L), peak(h.R));
        std::printf("  %2d %-18s %6.1f dB  peak %.2f\n", k, h.p.programName(k), db.back(), pk);
        if (!finite(h.L) || pk > 0.95f || loud < 0.02) { ++fails; std::printf("  FAIL program %d\n", k); }
    }
    const double lo = *std::min_element(db.begin(), db.end()), hi = *std::max_element(db.begin(), db.end());
    CHECK(n >= 32, "%d programs", n);
    CHECK(hi - lo <= 6.0, "program loudness within %.1f dB (%.1f to %.1f)", hi - lo, lo, hi);
}

static void demos()
{
    auto song = [](const char* name, int program, auto play) { Host h; h.p.setProgram(program); h.run(0.02); h.clear(); play(h); writeWav((std::string("build/demos/") + name + ".wav").c_str(), h.L, h.R);
        std::printf("  %-10s peak %.2f rms %.3f\n", name, std::max(peak(h.L), peak(h.R)), rms(h.L)); };
    auto find = [](const char* n) { Spherez p(false); for (int k = 0; k < p.numPrograms(); ++k) if (std::string(n) == p.programName(k)) return k; return 0; };
    song("chord", find("Minor Nine Mist"), [](Host& h) { for (int n : { 48, 53, 46, 48 }) { h.on(n); h.run(2.0); h.off(n); h.run(0.3); } h.run(2); });
    song("bass", find("Folded Bass"), [](Host& h) { for (int n : { 36, 36, 39, 34, 36, 41, 39, 31 }) { h.on(n); h.run(0.35); h.off(n); h.run(0.15); } h.run(1); });
    song("sequence", find("Rain Ladder"), [](Host& h) { h.on(48); h.run(8); h.off(48); h.run(2); });
    song("drone", find("Drone: Hull"), [](Host& h) { h.on(48); h.off(48); h.run(12); });
    song("init", 0, [](Host& h) { for (int n : { 48, 55, 60 }) { h.on(n); h.run(1.2); h.off(n); h.run(0.3); } h.run(1); });
}

int main(int argc, char** argv)
{
    const std::string what = argc > 1 ? argv[1] : "all";
    if (what == "core" || what == "all") core();
    if (what == "programs" || what == "all") programs();
    if (what == "demos" || what == "all") demos();
    if (what != "core" && what != "all" && what != "programs" && what != "demos") { std::printf("unknown part\n"); return 2; }
    std::printf(fails ? "probe: %d FAILED\n" : "probe: all checks passed\n", fails);
    return fails != 0;
}
