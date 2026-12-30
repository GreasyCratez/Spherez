// sp_tables.h - the spheres: 27 single-cycle waves in a 3 x 3 x 3 grid, each held as band-limited copies
// (one per half octave). Everything here runs off the audio thread (constructor or the file worker).
// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace sp {

constexpr int kWaves = 27, kFactory = 14, kWaveLen = 512, kFft = 2048, kMaxHarm = 255;
constexpr int kLevels = 15;
constexpr int kHarm[kLevels]  = { 255, 181, 128, 90, 64, 45, 32, 22, 16, 11, 8, 5, 4, 2, 1 };
constexpr int kBits[kLevels]  = { 11,  11,  10,  10, 9,  9,  8,  8,  8,  8,  8, 8, 8, 8, 8 };   // table size 1 << bits
constexpr float kPi = 3.14159265358979f;
constexpr float kRms = 0.36f;

struct Layout {
    int offset[kLevels]; int perWave;
    Layout() { int o = 0; for (int l = 0; l < kLevels; ++l) { offset[l] = o + 1; o += (1 << kBits[l]) + 4; } perWave = o; }
};
inline const Layout& layout() { static const Layout l; return l; }

struct Sphere {
    std::vector<float> data = std::vector<float>((size_t)layout().perWave * kWaves, 0.0f);
    // points at sample 0; [-1], [size], [size+1] are guard samples
    const float* table(int wave, int level) const { return data.data() + (size_t)wave * layout().perWave + layout().offset[level]; }
    float* table(int wave, int level) { return data.data() + (size_t)wave * layout().perWave + layout().offset[level]; }
};

inline void fft(double* re, double* im, int n, bool inverse)
{
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const double a = 2.0 * 3.14159265358979323846 / len * (inverse ? 1 : -1), wr = std::cos(a), wi = std::sin(a);
        for (int i = 0; i < n; i += len) {
            double cr = 1, ci = 0;
            for (int k = 0; k < len / 2; ++k) {
                const int p = i + k, q = p + len / 2;
                const double tr = re[q] * cr - im[q] * ci, ti = re[q] * ci + im[q] * cr;
                re[q] = re[p] - tr; im[q] = im[p] - ti; re[p] += tr; im[p] += ti;
                const double nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
            }
        }
    }
}

// One wave as harmonics: x(t) = sum a[h] sin(2 pi h t) + b[h] cos(2 pi h t), h = 1..255.
struct Spec { float a[kMaxHarm + 1] = {}, b[kMaxHarm + 1] = {}; };

inline Spec analyse(const float* x, int n)          // n must be a power of two
{
    std::vector<double> re(x, x + n), im((size_t)n, 0.0);
    fft(re.data(), im.data(), n, false);
    Spec s;
    for (int h = 1; h <= kMaxHarm && h < n / 2; ++h) { s.b[h] = (float)(2.0 * re[h] / n); s.a[h] = (float)(-2.0 * im[h] / n); }
    return s;
}

// turn the wave so its fundamental starts like a sine: waves then add at the low end instead of cancelling
inline void align(Spec& s)
{
    const float mag = std::sqrt(s.a[1] * s.a[1] + s.b[1] * s.b[1]);
    float e = 0; for (int h = 1; h <= kMaxHarm; ++h) e += s.a[h] * s.a[h] + s.b[h] * s.b[h];
    if (mag * mag < 0.01f * e || mag <= 0) return;
    const float ph = std::atan2(s.b[1], s.a[1]);
    for (int h = 1; h <= kMaxHarm; ++h) {
        const float c = std::cos(-ph * h), sn = std::sin(-ph * h), a = s.a[h], b = s.b[h];
        s.a[h] = a * c - b * sn; s.b[h] = a * sn + b * c;
    }
}

// writes every band-limited copy of one wave; gain sets its level (RMS of the full copy = kRms, peak <= 1)
inline void render(Sphere& sph, int wave, const Spec& s, bool normalise = true)
{
    double re[kFft], im[kFft];
    float gain = 1.0f;
    for (int l = 0; l < kLevels; ++l) {
        const int n = 1 << kBits[l];
        std::memset(re, 0, sizeof(double) * n); std::memset(im, 0, sizeof(double) * n);
        for (int h = 1; h <= kHarm[l]; ++h) {
            // x = a sin + b cos  <->  X[h] = (b - i a) / 2, X[n-h] = its conjugate (inverse FFT without 1/n)
            re[h] = 0.5 * s.b[h]; im[h] = -0.5 * s.a[h];
            re[n - h] = re[h]; im[n - h] = -im[h];
        }
        fft(re, im, n, true);
        if (l == 0 && normalise) {
            double sq = 0, pk = 0;
            for (int i = 0; i < n; ++i) { sq += re[i] * re[i]; pk = std::max(pk, std::fabs(re[i])); }
            const double r = std::sqrt(sq / n);
            gain = r > 1e-9 ? (float)std::min((double)kRms / r, 1.0 / pk) : 0.0f;
        }
        float* t = sph.table(wave, l);
        for (int i = 0; i < n; ++i) t[i] = gain * (float)re[i];
        t[-1] = t[n - 1]; t[n] = t[0]; t[n + 1] = t[1]; t[n + 2] = t[2];
    }
}

// ---- the fourteen spheres of our own -------------------------------------------------------------------------------
inline const char* const kSphereName[kFactory + 1] = { "Partials", "Bent Sine", "Vowels", "Bowed", "Glass FM", "Struck",
    "Folds", "Silk", "Grit", "Steps", "Organ", "Pulses", "Reeds", "Primes", "Own Wave" };

inline float hashf(int a, int b) { uint32_t h = (uint32_t)a * 2654435761u ^ (uint32_t)b * 40503u; h ^= h >> 13; h *= 1274126177u; return (float)(h >> 8) / 16777216.0f; }

inline void factoryWave(int sphere, int x, int y, int z, Spec& s)
{
    constexpr int N = 1024;
    float w[N];
    const int id = x + 3 * y + 9 * z;
    auto spectrum = [&](auto amp) { for (int h = 1; h <= kMaxHarm; ++h) s.a[h] = amp(h); };
    auto time = [&](auto fn) { for (int i = 0; i < N; ++i) w[i] = fn((float)i / N); s = analyse(w, N); align(s); };
    auto sine = [](float t) { return std::sin(2.0f * kPi * t); };
    switch (sphere) {
    case 0:                                                   // harmonic series: more of them, tilted, odd to even
        spectrum([&](int h) { const int top = 2 + 5 * x + x * x * 3; if (h > top) return 0.0f;
                              const float tilt = 1.6f - 0.5f * y; float g = std::pow((float)h, -tilt);
                              if (z == 1 && h > 1 && (h & 1) == 0) g *= 0.1f; if (z == 2 && h > 1 && (h & 1)) g *= 0.25f; return g; });
        break;
    case 1:                                                   // a sine pushed out of shape
        time([&](float t) { const float bend = 0.5f - 0.15f * x; const float p = t < bend ? 0.5f * t / bend : 0.5f + 0.5f * (t - bend) / (1 - bend);
                            float v = sine(p + 0.12f * y * sine(p)); v = std::tanh((1.0f + 1.7f * z) * (v + 0.15f * z)); return v; });
        break;
    case 2: {                                                 // vowel-like formant humps (harmonics of a low note)
        static const float f1[3] = { 3, 5.5f, 7.5f }, f2[3] = { 9, 17, 24 };
        spectrum([&](int h) { auto hump = [&](float c, float bw) { const float d = (h - c) / bw; return std::exp(-d * d); };
                              return (0.9f * (h == 1) + hump(f1[x], 1.6f) + 0.7f * hump(f2[y], 2.5f) + (0.15f + 0.2f * z) * hump(30 + 8 * z, 4)) / (1.0f + 0.03f * h); });
        break; }
    case 3:                                                   // bowed string: 1/h with body ripples and bow position
        spectrum([&](int h) { const float beta = 0.08f + 0.09f * x; const float ripple = 1.0f + 0.8f * std::sin(h * (0.7f + 0.55f * y) + 1.3f * y);
                              return std::fabs(std::sin(kPi * h * beta)) * std::max(0.1f, ripple) / std::pow((float)h, 1.5f - 0.3f * z); });
        break;
    case 4:                                                   // two-operator FM
        time([&](float t) { const int ratio = 1 + y * 2 + (z == 2); const float idx = 0.6f + 1.4f * x + 0.5f * z;
                            return std::sin(2 * kPi * t + idx * sine(ratio * t) + (z == 1 ? 0.8f * sine(7 * t) : 0.0f)); });
        break;
    case 5:                                                   // struck things: a few far-apart partials
        spectrum([&](int h) { static const int set[3][6] = { { 1, 3, 7, 13, 21, 31 }, { 1, 4, 9, 16, 25, 36 }, { 1, 6, 11, 17, 29, 47 } };
                              for (int k = 0; k < 2 + 2 * x; ++k) if (h == set[y][k]) return std::pow(0.55f + 0.17f * z, (float)k); return 0.0f; });
        break;
    case 6:                                                   // wavefolder
        time([&](float t) { const float drive = 1.0f + 0.9f * x + 0.25f * x * x;
                            const float v = drive * (sine(t) + 0.25f * y * sine(2 * t)) + 0.35f * z; return std::sin(0.5f * kPi * v); });
        break;
    case 7:                                                   // smooth: a handful of soft partials
        spectrum([&](int h) { if (h == 1) return 1.0f; if (h == 2) return 0.18f * x; if (h == 3) return 0.14f * y; if (h == 4) return 0.1f * z;
                              if (h == 5) return 0.03f * (x + y); if (h == 8) return 0.02f * (y + z); return 0.0f; });
        break;
    case 8:                                                   // rough edges: sample-held and crushed
        time([&](float t) { const int steps = 6 + 7 * x; const float q = std::floor(t * steps) / steps; const float lv = 3.0f + 3.0f * y;
                            float v = sine(q) + 0.4f * z * sine(q * 5); return std::floor(v * lv + 0.5f) / lv; });
        break;
    case 9:                                                   // step patterns: little tunes inside one cycle
        time([&](float t) { const int k = (int)(t * 8) & 7; const int n = 1 + (int)(hashf(id, k) * (3 + 2 * x));
                            const float gate = y == 0 ? 1.0f : (y == 1 ? ((k & 1) ? 0.3f : 1.0f) : 1.0f - (t * 8 - k));
                            return sine(t * 8 * n) * gate * (1.0f - 0.08f * z * k) + 0.5f * sine(t); });
        break;
    case 10:                                                  // drawbar organ
        spectrum([&](int h) { static const int bar[8] = { 1, 2, 3, 4, 6, 8, 10, 16 };
                              for (int k = 0; k < 8; ++k) if (h == bar[k]) return k == 0 ? 1.0f : std::floor(hashf(id + 100, k) * (3.0f + z)) / (4.0f + 0.4f * k) * (k <= 2 + 2 * x + y ? 1.0f : 0.2f);
                              return 0.0f; });
        break;
    case 11:                                                  // pulse widths and doubled pulses
        time([&](float t) { const float pw = 0.5f - 0.18f * x; float v = t < pw ? 1.0f : -1.0f;
                            if (y) v += 0.7f * (std::fmod(t * (1 + y), 1.0f) < pw ? 1.0f : -1.0f); v += 0.5f * z * (1.0f - 2.0f * t); return v; });
        break;
    case 12:                                                  // reeds: a resonant burst once a cycle
        time([&](float t) { const float f = 3.0f + 4.0f * x + 1.5f * z; const float d = 2.0f + 3.0f * y;
                            return std::sin(2 * kPi * f * t) * std::exp(-d * t) * (1.0f - std::exp(-60.0f * t)) * (1.0f - t * t) + 0.35f * sine(t); });
        break;
    default:                                                  // prime-numbered partials
        spectrum([&](int h) { if (h == 1) return 1.0f; for (int d = 2; d * d <= h; ++d) if (h % d == 0) return 0.0f;
                              if (h > 5 + 17 * x) return 0.0f; return std::pow((float)h, -(1.3f - 0.35f * y)) * (0.4f + 0.6f * hashf(h, z + 3)); });
        break;
    }
}

inline std::unique_ptr<Sphere> buildFactory(int sphere)
{
    std::unique_ptr<Sphere> p(new Sphere);
    for (int z = 0; z < 3; ++z) for (int y = 0; y < 3; ++y) for (int x = 0; x < 3; ++x) {
        Spec s; factoryWave(sphere, x, y, z, s); render(*p, x + 3 * y + 9 * z, s);
    }
    return p;
}

}  // namespace sp
