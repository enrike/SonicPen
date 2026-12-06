// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — synthesis engine (port of the web version's SonicEngine). Pure C++, no JUCE.
// Runs on the audio thread: no allocations after prepare(), no locks.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace sonicpen
{

// The score: the image read as sound (built on the message thread by Score.cpp, read-only here).
// T time steps (1 when the whole image sounds at once), B frequency bands, V gliding voices.
struct ScoreData
{
    static constexpr int V = 8;
    int T = 1, B = 1;
    std::vector<float> f, bw, kb;                 // per band: frequency, relative bandwidth, position 0..1
    std::vector<float> amp, pan, tim;             // T*B
    std::vector<float> vf, va, vp, vt, vk;        // T*V: voice frequency, amplitude, pan, timbre, position
    std::vector<int> onI;                         // T+1: first note of each step in onD
    std::vector<float> onD;                       // 5 floats per note: freq, amp, pan, timbre, position
    uint64_t generation = 0;                      // creation order (for safe deletion)
};

struct EngineParams
{
    float dur = 12.0f;
    bool loop = true;
    int src = 0;            // 0 Lines, 1 Spectral, 2 Breath, 3 Pluck
    float tone = 0.15f, glide = 0.35f, shimmer = 0.2f, ring = 0.55f, bright = 0.55f;
};

class SonicEngine
{
public:
    static constexpr int MAX_BANDS = 200;
    static constexpr int NUM_STRINGS = 16;
    static constexpr int STRING_LEN = 4096;
    static constexpr int MAX_PENDING = 256;

    SonicEngine();
    void prepare (double sampleRate);

    // transport (audio thread)
    void setScore (const ScoreData* s);
    const ScoreData* score() const { return d; }
    void play();
    void stop();
    void seek (double pos);
    void scrub (bool on, double pos);
    void allNotesOff();     // silences the plucked strings at once

    void process (float* L, float* R, int n, const EngineParams& p);

    double position() const { return pos; }
    bool isPlaying() const { return playing; }
    bool isScrubbing() const { return scrubbing; }
    bool takeEnded() { const bool e = ended; ended = false; return e; }

private:
    static constexpr int TN = 4096;
    struct Str
    {
        std::array<float, STRING_LEN> b {};
        int w = 0, exc = 0, age = 0;
        float D = 100, a = 0.7f, dec = 0.99f, z = 0, amp = 0, gl = 0.7f, gr = 0.7f, e = 0, nz = 0, br = 0.5f;
        bool on = false;
    };
    struct Pend { float wait; int note; };

    void sync (double p);
    void block (float* L, float* R, int o, int m, const EngineParams& p);
    void trig (const EngineParams& p);
    void fire (int s);
    void note (int i, const EngineParams& p);
    void pluck (float* L, float* R, int o, int m);
    void lines (float* L, float* R, int o, int m, int t0, int t1, float fr, bool act, const EngineParams& p);
    void spec (float* L, float* R, int o, int m, int t0, int t1, float fr, bool act, bool breath, const EngineParams& p);
    float rnd();   // -1..1

    double sr = 44100;
    std::array<float, TN + 1> sinT {}, richT {};
    std::array<double, MAX_BANDS> ph {};
    std::array<float, MAX_BANDS> aL {}, aR {}, tL {}, tR {}, jt {}, nz {}, lph {}, lr {};
    static constexpr int V = ScoreData::V;
    std::array<double, V> vph {};
    std::array<float, V> vf {}, vL {}, vR {}, va {}, vt {}, vpn {}, vtg {};
    std::array<Str, NUM_STRINGS> str;
    std::array<Pend, MAX_PENDING> pend {};
    int numPend = 0;

    const ScoreData* d = nullptr;
    EngineParams cur;
    double pos = 0, st = 0;
    bool playing = false, scrubbing = false, ended = false, wrap = false;
    int last = -1;
    float norm = 0.3f, gate = 0;
    uint32_t seed = 0x9e3779b9u;
};

} // namespace sonicpen
