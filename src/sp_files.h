// sp_files.h - your own WAV files: finding them, reading one, cutting it into 27 waves. Worker thread only.
// Only fopen / fread / opendir / readdir (no stat: its arm32 ABI broke an earlier plugin). Reader adapted from
// Sample Mayhemz (sx_files.h).
// SPDX-License-Identifier: MIT
#pragma once
#include "sp_tables.h"
#include <cstdio>
#include <string>
#if !defined(_WIN32)
#include <dirent.h>
#else
#include "win_files.h"
#endif

namespace sp {
#if defined(_WIN32)
using namespace ::winfs;
#endif

struct WaveFile { std::string name, path; };

inline bool isWav(const std::string& n)
{
    if (n.size() < 4) return false;
    std::string e = n.substr(n.size() - 4);
    for (auto& c : e) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return e == ".wav";
}

inline void listWavs(const std::string& dir, std::vector<WaveFile>& out)
{
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    std::vector<std::string> names;
    while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (!n.empty() && n[0] != '.' && isWav(n)) names.push_back(n);
        if (names.size() >= 2000) break;
    }
    closedir(d);
    std::sort(names.begin(), names.end());
    for (const auto& n : names) out.push_back({ n.substr(0, n.size() - 4), dir + "/" + n });
}

enum class WavResult { Ok, CannotRead, Silent };

// the first two channels mixed to mono, at most maxFrames
inline WavResult loadWav(const std::string& path, size_t maxFrames, std::vector<float>& out)
{
    out.clear();
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return WavResult::CannotRead;
    uint8_t h[12];
    auto u16 = [](const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); };
    auto u32 = [&](const uint8_t* p) { return u16(p) | (u16(p + 2) << 16); };
    bool ok = std::fread(h, 1, 12, f) == 12 && std::memcmp(h, "RIFF", 4) == 0 && std::memcmp(h + 8, "WAVE", 4) == 0;
    uint32_t format = 0, channels = 0, bits = 0, dataLen = 0;
    bool haveData = false;
    while (ok && !haveData) {
        uint8_t ch[8];
        if (std::fread(ch, 1, 8, f) != 8) break;
        const uint32_t len = u32(ch + 4);
        if (std::memcmp(ch, "fmt ", 4) == 0 && len >= 16 && len < 4096) {
            uint8_t fm[40] = { 0 };
            const size_t want = len < 40 ? len : 40;
            if (std::fread(fm, 1, want, f) != want) break;
            format = u16(fm); channels = u16(fm + 2); bits = u16(fm + 14);
            if (format == 0xFFFE && len >= 26) format = u16(fm + 24);
            if (len + (len & 1u) > want) std::fseek(f, (long)(len + (len & 1u) - want), SEEK_CUR);
        }
        else if (std::memcmp(ch, "data", 4) == 0) { dataLen = len; haveData = true; }
        else if (len > 0x7FFFFFF0u || std::fseek(f, (long)(len + (len & 1u)), SEEK_CUR) != 0) break;
    }
    const bool isFloat = format == 3 && bits == 32;
    if (!haveData || channels < 1 || channels > 16 || !(isFloat || (format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)))) {
        std::fclose(f); return WavResult::CannotRead;
    }
    const size_t bytes = bits / 8, block = bytes * channels;
    size_t frames = dataLen ? dataLen / block : maxFrames;
    if (frames > maxFrames) frames = maxFrames;
    std::vector<uint8_t> buf(block * 4096);
    auto sampleAt = [&](const uint8_t* p) {
        float v;
        if (isFloat) { uint32_t u = u32(p); std::memcpy(&v, &u, 4); if (!(v > -8.0f && v < 8.0f)) v = 0.0f; }
        else if (bits == 8) v = (float)((int)p[0] - 128) / 128.0f;
        else if (bits == 16) v = (float)(int16_t)(p[0] | (p[1] << 8)) / 32768.0f;
        else if (bits == 24) v = (float)((int32_t)(((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24)) >> 8) / 8388608.0f;
        else v = (float)(int32_t)u32(p) / 2147483648.0f;
        return v;
    };
    out.reserve(frames);
    while (out.size() < frames) {
        const size_t got = std::fread(buf.data(), block, std::min<size_t>(4096, frames - out.size()), f);
        if (got == 0) break;
        for (size_t i = 0; i < got; ++i) {
            const uint8_t* p = buf.data() + i * block;
            out.push_back(channels >= 2 ? 0.5f * (sampleAt(p) + sampleAt(p + bytes)) : sampleAt(p));
        }
    }
    std::fclose(f);
    if (out.size() < 64) return WavResult::CannotRead;
    float pk = 0; for (float x : out) pk = std::max(pk, std::fabs(x));
    if (pk < 1e-4f) return WavResult::Silent;
    return WavResult::Ok;
}

struct CutSettings {
    float spread = 1.0f;     // spacing of the slices, x 4096 samples
    float shift = 0.0f;      // 0..1 of the file
    float stretch = 1.0f;    // slice length, x 512 samples
    float fold = 0.0f, metal = 0.0f, gain = 1.0f, seam = 1.0f;   // 0..1
    int bits = 16, lowpass = kMaxHarm;
    bool operator==(const CutSettings& o) const { return spread == o.spread && shift == o.shift && stretch == o.stretch && fold == o.fold &&
        metal == o.metal && gain == o.gain && seam == o.seam && bits == o.bits && lowpass == o.lowpass; }
};

// 27 slices: slice i starts at shift + i * spacing (wrapping round the file) and is resampled to 512 points
inline std::unique_ptr<Sphere> cutSphere(const std::vector<float>& src, const CutSettings& c)
{
    std::unique_ptr<Sphere> sph(new Sphere);
    const size_t n = src.size();
    float filePeak = 0; for (float x : src) filePeak = std::max(filePeak, std::fabs(x));
    const float fileGain = filePeak > 1e-4f ? 0.9f / filePeak : 0.0f;
    const double spacing = 4096.0 * c.spread, start = (double)c.shift * (double)n, len = 512.0 * c.stretch;
    auto at = [&](double p) {
        double q = std::fmod(p, (double)n); if (q < 0) q += (double)n;
        const size_t i = (size_t)q % n; const float fr = (float)(q - std::floor(q));
        return src[i] + fr * (src[(i + 1) % n] - src[i]);
    };
    for (int w = 0; w < kWaves; ++w) {
        float x[kWaveLen];
        const double s0 = start + w * spacing;
        const int over = std::max(1, (int)std::ceil(len / kWaveLen));
        for (int i = 0; i < kWaveLen; ++i) {
            float v = 0; for (int k = 0; k < over; ++k) v += at(s0 + (i + (double)k / over) * len / kWaveLen);
            x[i] = v / (float)over * fileGain;
        }
        // seam: fade the end into what came just before the start, so the wave closes on itself
        const int fade = 48;
        for (int i = 0; i < fade; ++i) {
            const float k = c.seam * (float)(i + 1) / fade;
            const float before = at(s0 - (fade - i) * len / kWaveLen) * fileGain;
            x[kWaveLen - fade + i] += k * (before - x[kWaveLen - fade + i]);
        }
        float mean = 0; for (float v : x) mean += v; mean /= kWaveLen;
        for (float& v : x) v -= mean;
        if (c.fold > 0) for (float& v : x) v += c.fold * (std::sin((1.0f + 5.0f * c.fold) * 0.5f * kPi * v) - v);
        if (c.bits < 16) { const float lv = (float)(1 << (c.bits - 1)); for (float& v : x) v = std::floor(v * lv + 0.5f) / lv; }
        if (c.metal > 0) {                                  // high-passed feedback round the wave, twice
            float prev = 0, hp = 0; const int d = 23;
            float y[kWaveLen]; std::memcpy(y, x, sizeof y);
            for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < kWaveLen; ++i) {
                const float fb = y[(i + kWaveLen - d) % kWaveLen];
                hp = 0.6f * (hp + fb - prev); prev = fb;
                y[i] = std::max(-1.5f, std::min(1.5f, x[i] + 0.95f * c.metal * hp));
            }
            std::memcpy(x, y, sizeof y);
        }
        Spec s = analyse(x, kWaveLen);
        for (int h = c.lowpass + 1; h <= kMaxHarm; ++h) s.a[h] = s.b[h] = 0;
        align(s);
        // gain 0..50 %: as cut, quieter; 50..100 %: towards every wave at full level
        float sq = 0; for (int h = 1; h <= kMaxHarm; ++h) sq += 0.5f * (s.a[h] * s.a[h] + s.b[h] * s.b[h]);
        const float r = std::sqrt(sq);
        const float up = r > 1e-4f ? kRms / r : 0.0f;
        const float g = c.gain <= 0.5f ? 2.0f * c.gain : 1.0f + (2.0f * c.gain - 1.0f) * (std::min(up, 40.0f) - 1.0f);
        for (int hh = 1; hh <= kMaxHarm; ++hh) { s.a[hh] *= g; s.b[hh] *= g; }
        render(*sph, w, s, false);
    }
    return sph;
}

}  // namespace sp
