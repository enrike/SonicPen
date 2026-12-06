// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — message thread <-> audio thread: transport commands (lock-free FIFO), score hand-over and status.
#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include "SonicEngine.h"

namespace sonicpen
{

struct Command
{
    enum Type { Play, Stop, Seek, ScrubOn, ScrubOff, PlayFromStart, AllOff } type = Play;
    double pos = 0;
};

class Bridge
{
public:
    // ---- message thread ----
    bool send (Command c)
    {
        const auto w = fifo.write (1);
        if (w.blockSize1 > 0) cmds[(size_t) w.startIndex1] = c;
        else if (w.blockSize2 > 0) cmds[(size_t) w.startIndex2] = c;
        else return false;
        return true;
    }

    // Hands a new score to the audio thread. Scores are deleted only once the audio thread uses a newer one,
    // so the one it is reading (or about to read) is never freed.
    void publish (std::unique_ptr<ScoreData> s)
    {
        s->generation = ++generation;
        pending.store (s.get(), std::memory_order_release);
        owned.push_back (std::move (s));
        collect();
    }

    void collect()
    {
        const auto* a = active.load (std::memory_order_acquire);
        const uint64_t keepFrom = a != nullptr ? a->generation : 0;
        // while no audio runs nothing is ever taken: keep only the newest few (scores are published >= 55 ms apart)
        const uint64_t newest = owned.empty() ? 0 : owned.back()->generation;
        owned.erase (std::remove_if (owned.begin(), owned.end(),
                                     [keepFrom, newest, a] (const std::unique_ptr<ScoreData>& p)
                                     {
                                         if (p.get() == a) return false;
                                         return p->generation < keepFrom || p->generation + 3 < newest;
                                     }),
                     owned.end());
    }

    const ScoreData* latest() const { return owned.empty() ? nullptr : owned.back().get(); }

    // ---- audio thread ----
    template <typename Fn> void drain (Fn&& fn)
    {
        const auto r = fifo.read (fifo.getNumReady());
        for (int i = 0; i < r.blockSize1; ++i) fn (cmds[(size_t) (r.startIndex1 + i)]);
        for (int i = 0; i < r.blockSize2; ++i) fn (cmds[(size_t) (r.startIndex2 + i)]);
    }

    const ScoreData* takeScore()
    {
        auto* p = pending.load (std::memory_order_acquire);
        if (p == nullptr || p == active.load (std::memory_order_relaxed)) return nullptr;
        active.store (p, std::memory_order_release);
        return p;
    }

    // status written by the audio thread, read by the UI
    std::atomic<double> position { 0 };
    std::atomic<bool> playing { false }, scrubbing { false };
    std::atomic<int> endedCount { 0 };
    std::atomic<float> peakL { 0 }, peakR { 0 };

    // output scope (the UI reads it without locking: a torn read only shows as a glitch in the trace)
    static constexpr int SCOPE = 2048;
    std::array<float, SCOPE> scope {};
    std::atomic<int> scopeWrite { 0 };

private:
    static constexpr int CAP = 256;
    juce::AbstractFifo fifo { CAP };
    std::array<Command, CAP> cmds {};
    std::atomic<ScoreData*> pending { nullptr };
    std::atomic<const ScoreData*> active { nullptr };
    std::vector<std::unique_ptr<ScoreData>> owned;
    uint64_t generation = 0;
};

} // namespace sonicpen
