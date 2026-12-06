// SPDX-License-Identifier: GPL-3.0-or-later
#include "Effects.h"

namespace sonicpen
{
using namespace juce;

// Same recipe as the web version's makeIR(3.4): low-passed noise with a decaying envelope and a 12 ms fade-in.
// Seeded, so every instance and every session sounds the same.
AudioBuffer<float> Effects::makeImpulseResponse (double sampleRate, double seconds)
{
    const int n = (int) (sampleRate * seconds);
    AudioBuffer<float> b (2, n);
    Random rng (0x50e1c);
    for (int c = 0; c < 2; ++c)
    {
        float* d = b.getWritePointer (c);
        float lp = 0;
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) n;
            lp += (rng.nextFloat() * 2 - 1 - lp) * (0.9f - 0.7f * t);
            d[i] = lp * std::pow (1 - t, 2.2f) * (i < sampleRate * 0.012 ? (float) (i / (sampleRate * 0.012)) : 1.0f);
        }
    }
    return b;
}

void Effects::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    const int bs = std::max (1, maxBlock);
    dsp::ProcessSpec mono { sr, (uint32) bs, 1 }, stereo { sr, (uint32) bs, 2 };
    for (auto* f : { &lpL, &lpR, &fbL, &fbR }) f->prepare (mono);
    *fbL.coefficients = *dsp::IIR::Coefficients<float>::makeLowPass (sr, 2800.0f);
    *fbR.coefficients = *fbL.coefficients;
    lastCutoff = -1;
    dlL.assign ((size_t) (sr * 2.1) + 4, 0.0f);
    dlR.assign (dlL.size(), 0.0f);
    dlPos = 0;
    for (auto* s : { &cutoff, &echoSend, &feedback, &verbSend, &dryGain, &master }) s->reset (sr, 0.05);
    delayTime.reset (sr, 0.4);
    delayTime.setCurrentAndTargetValue (0.75f);
    reverb.prepare (stereo);
    reverb.loadImpulseResponse (makeImpulseResponse (sr, 3.4), sr, dsp::Convolution::Stereo::yes,
                                dsp::Convolution::Trim::no, dsp::Convolution::Normalise::yes);
    comp.prepare (stereo);
    comp.setThreshold (-12.0f);
    comp.setRatio (4.0f);
    comp.setAttack (3.0f);
    comp.setRelease (250.0f);
    wet.setSize (2, bs * 2, false, true, false);
    reset();
}

void Effects::reset()
{
    for (auto* f : { &lpL, &lpR, &fbL, &fbR }) f->reset();
    std::fill (dlL.begin(), dlL.end(), 0.0f);
    std::fill (dlR.begin(), dlR.end(), 0.0f);
    reverb.reset();
    comp.reset();
}

void Effects::process (float* L, float* R, int n, const FxParams& p)
{
    if (dlL.empty() || n > wet.getNumSamples()) return;
    cutoff.setTargetValue (cutoffFor (p.lp));
    echoSend.setTargetValue (p.echo * 0.55f);
    feedback.setTargetValue (0.2f + p.echo * 0.5f);
    verbSend.setTargetValue (p.verb * 0.8f);
    dryGain.setTargetValue (1 - p.verb * 0.35f);
    master.setTargetValue (p.gain);
    delayTime.setTargetValue (jlimit (0.05f, 2.0f, p.delaySec));

    // tone filter (coefficients updated once per block, from the smoothed cutoff)
    const float fc = jlimit (20.0f, (float) sr * 0.45f, cutoff.skip (n));
    if (std::abs (fc - lastCutoff) > 0.5f)
    {
        lastCutoff = fc;
        auto c = dsp::IIR::Coefficients<float>::makeLowPass (sr, fc, 0.74f);
        *lpL.coefficients = *c;
        *lpR.coefficients = *c;
    }
    float* vL = wet.getWritePointer (0);
    float* vR = wet.getWritePointer (1);
    const int len = (int) dlL.size();
    for (int i = 0; i < n; ++i)
    {
        const float xl = lpL.processSample (L[i]), xr = lpR.processSample (R[i]);
        // echo: es -> delay -> filter -> (feedback into the delay) and out
        const float dt = delayTime.getNextValue() * (float) sr;
        float rp = (float) dlPos - dt;
        while (rp < 0) rp += (float) len;
        const int i0 = (int) rp;
        const float fr = rp - (float) i0;
        const int i1 = (i0 + 1) % len;
        const float el = fbL.processSample (dlL[(size_t) i0] + (dlL[(size_t) i1] - dlL[(size_t) i0]) * fr);
        const float er = fbR.processSample (dlR[(size_t) i0] + (dlR[(size_t) i1] - dlR[(size_t) i0]) * fr);
        const float es = echoSend.getNextValue(), fb = feedback.getNextValue();
        dlL[(size_t) dlPos] = xl * es + el * fb;
        dlR[(size_t) dlPos] = xr * es + er * fb;
        dlPos = (dlPos + 1) % len;
        const float vs = verbSend.getNextValue(), dg = dryGain.getNextValue();
        vL[i] = xl * vs;
        vR[i] = xr * vs;
        L[i] = xl * dg + el;
        R[i] = xr * dg + er;
    }
    // reverb on the send
    {
        float* chans[2] = { vL, vR };
        dsp::AudioBlock<float> blk (chans, 2, (size_t) n);
        reverb.process (dsp::ProcessContextReplacing<float> (blk));
    }
    for (int i = 0; i < n; ++i)
    {
        const float g = master.getNextValue();
        L[i] = (L[i] + vL[i]) * g;
        R[i] = (R[i] + vR[i]) * g;
    }
    float* chans[2] = { L, R };
    dsp::AudioBlock<float> out (chans, 2, (size_t) n);
    comp.process (dsp::ProcessContextReplacing<float> (out));
}

} // namespace sonicpen
