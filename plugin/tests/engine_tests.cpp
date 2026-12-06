// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — engine tests (pure DSP, no JUCE). Usage: sonicpen_engine_tests <sampleRate>
#include "../Source/dsp/SonicEngine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace sonicpen;

static int failures = 0;
static void check (bool ok, const char* what, double v = 0)
{
    std::printf ("%s %s (%.4g)\n", ok ? "[ok]  " : "[FAIL]", what, v);
    if (! ok) ++failures;
}

// A synthetic score: T steps, one band/voice lit in the first half (or everywhere), one note per step
static ScoreData makeScore (int T, bool firstHalfOnly)
{
    ScoreData d;
    const int B = 32, V = ScoreData::V;
    d.T = T; d.B = B;
    for (int b = 0; b < B; ++b) { d.f.push_back (110.0f * std::pow (2.0f, b / 8.0f)); d.bw.push_back (0.09f); d.kb.push_back (b / (float) B); }
    d.amp.assign ((size_t) (T * B), 0); d.pan.assign ((size_t) (T * B), 0); d.tim.assign ((size_t) (T * B), 0);
    for (auto* v : { &d.vf, &d.va, &d.vp, &d.vt, &d.vk }) v->assign ((size_t) (T * V), 0);
    d.onI.assign ((size_t) T + 1, 0);
    for (int t = 0; t < T; ++t)
    {
        d.onI[(size_t) t] = (int) d.onD.size() / 5;
        const bool lit = ! firstHalfOnly || t < T / 2;
        for (int v = 0; v < V; ++v) d.vf[(size_t) (t * V + v)] = 220;
        if (! lit) continue;
        d.amp[(size_t) (t * B + 10)] = 0.8f;
        d.tim[(size_t) (t * B + 10)] = 0.5f;
        d.va[(size_t) (t * V)] = 0.8f;
        d.vf[(size_t) (t * V)] = 330;
        if (t % 16 == 0) d.onD.insert (d.onD.end(), { 440.0f, 0.8f, 0.0f, 0.3f, 0.5f });
    }
    d.onI[(size_t) T] = (int) d.onD.size() / 5;
    return d;
}

struct Result { double rms = 0, peak = 0; bool finite = true; };

static Result run (SonicEngine& e, const EngineParams& p, double seconds, double sr, int bs = 256)
{
    std::vector<float> L ((size_t) bs), R ((size_t) bs);
    Result r;
    const int blocks = (int) (seconds * sr / bs);
    double sum = 0; long n = 0;
    for (int b = 0; b < blocks; ++b)
    {
        e.process (L.data(), R.data(), bs, p);
        for (int i = 0; i < bs; ++i)
        {
            for (float v : { L[(size_t) i], R[(size_t) i] })
            {
                if (! std::isfinite (v)) r.finite = false;
                sum += (double) v * v; ++n;
                r.peak = std::max (r.peak, (double) std::abs (v));
            }
        }
    }
    r.rms = std::sqrt (sum / std::max (1L, n));
    return r;
}

int main (int argc, char** argv)
{
    const double sr = argc > 1 ? std::atof (argv[1]) : 44100.0;
    std::printf ("== SonicPen engine at %.0f Hz\n", sr);
    const ScoreData scan = makeScore (256, false), half = makeScore (256, true), chord = makeScore (1, false);

    {
        SonicEngine e; e.prepare (sr);
        EngineParams p;
        auto r = run (e, p, 0.2, sr);
        check (r.rms == 0, "no score -> silence", r.rms);
        e.setScore (&scan);
        r = run (e, p, 0.2, sr);
        check (r.rms < 1e-6, "score but stopped -> silence", r.rms);
    }
    const char* names[] = { "Lines", "Spectral", "Breath", "Pluck" };
    for (int src = 0; src < 4; ++src)
    {
        SonicEngine e; e.prepare (sr); e.setScore (&scan);
        EngineParams p; p.src = src; p.dur = 2;
        e.play();
        const auto r = run (e, p, 0.5, sr);
        char msg[128];
        std::snprintf (msg, sizeof msg, "%s plays across: sound, finite, below 1", names[src]);
        check (r.finite && r.rms > 0.005 && r.peak <= 1.0, msg, r.rms);
        // all at once
        SonicEngine c; c.prepare (sr); c.setScore (&chord); c.play();
        const auto rc = run (c, p, 0.6, sr);
        std::snprintf (msg, sizeof msg, "%s all at once: sound", names[src]);
        check (rc.finite && rc.rms > 0.002, msg, rc.rms);
    }
    {
        // the playhead moves at 1/dur per second and loops
        SonicEngine e; e.prepare (sr); e.setScore (&scan);
        EngineParams p; p.dur = 1; p.loop = true;
        e.play();
        run (e, p, 0.5, sr, 128);
        check (std::abs (e.position() - 0.5) < 0.01, "position after 0.5 s of a 1 s scan", e.position());
        run (e, p, 0.75, sr, 128);
        check (std::abs (e.position() - 0.25) < 0.01 && e.isPlaying(), "loop wraps around", e.position());
        p.loop = false;
        run (e, p, 0.8, sr, 128);
        check (! e.isPlaying() && e.takeEnded() && e.position() == 1.0, "without loop: stops at the end and reports it", e.position());
        e.play();
        check (e.position() == 0 && e.isPlaying(), "play at the end starts again", e.position());
    }
    {
        // stop fades out (30 ms), it never cuts
        SonicEngine e; e.prepare (sr); e.setScore (&scan);
        EngineParams p; p.src = 0; p.dur = 10;
        e.play();
        run (e, p, 0.3, sr);
        e.stop();
        const int n = (int) (0.01 * sr);
        std::vector<float> L ((size_t) n), R ((size_t) n);
        e.process (L.data(), R.data(), n, p);
        double first = 0, lastPart = 0;
        for (int i = 0; i < n / 4; ++i) first = std::max (first, (double) std::abs (L[(size_t) i]));
        for (int i = n * 3 / 4; i < n; ++i) lastPart = std::max (lastPart, (double) std::abs (L[(size_t) i]));
        check (first > 0.01, "sound continues just after stop", first);
        check (lastPart < first, "and decays", lastPart);
        run (e, p, 0.03, sr, 32);
        const auto r = run (e, p, 0.1, sr);
        check (r.rms < 1e-6, "silent once the 30 ms fade is over", r.rms);
    }
    {
        // silent half of the score is silent (Lines)
        SonicEngine e; e.prepare (sr); e.setScore (&half);
        EngineParams p; p.src = 0; p.dur = 2;
        e.seek (0.6); e.play();
        run (e, p, 0.05, sr);
        const auto r = run (e, p, 0.3, sr);
        check (r.rms < 1e-4, "an empty part of the picture is silent", r.rms);
    }
    {
        // scrub follows the hand
        SonicEngine e; e.prepare (sr); e.setScore (&scan);
        EngineParams p;
        e.scrub (true, 0.2);
        run (e, p, 0.05, sr);
        e.scrub (true, 0.7);
        run (e, p, 0.2, sr);
        check (std::abs (e.position() - 0.7) < 0.02, "scrub moves the playhead to the hand", e.position());
        e.scrub (false, 0);
        check (! e.isPlaying() && ! e.isScrubbing(), "scrub release does not start playback");
    }
    {
        // plucks ring after stop and all-notes-off silences them
        SonicEngine e; e.prepare (sr); e.setScore (&scan);
        EngineParams p; p.src = 3; p.dur = 1; p.ring = 1;
        e.play();
        run (e, p, 0.2, sr);
        e.stop();
        auto r = run (e, p, 0.1, sr);
        check (r.rms > 0.001, "plucked strings ring on after stop", r.rms);
        e.allNotesOff();
        r = run (e, p, 0.1, sr);
        check (r.rms < 1e-6, "all notes off silences the strings", r.rms);
    }
    {
        // swapping scores while playing (as the editor does while drawing) stays finite
        SonicEngine e; e.prepare (sr);
        EngineParams p;
        bool finite = true;
        e.play();
        for (int i = 0; i < 40; ++i)
        {
            p.src = i % 4;
            e.setScore (i % 3 == 0 ? &chord : i % 3 == 1 ? &scan : &half);
            finite &= run (e, p, 0.02, sr, 64).finite;
        }
        check (finite, "score and source swaps while playing stay finite");
    }
    std::printf (failures == 0 ? "ALL OK\n" : "%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
