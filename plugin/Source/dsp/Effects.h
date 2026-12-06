// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — output chain (the web version's Web Audio graph):
// tone filter -> dry + echo (delay with filtered feedback) + reverb (convolution) -> master gain -> compressor.
#pragma once

#include <juce_dsp/juce_dsp.h>

namespace sonicpen
{

struct FxParams
{
    float lp = 0.85f;        // tone filter 0..1 -> 300 Hz * 2^(lp*6)
    float echo = 0.25f;      // 0..1
    float verb = 0.35f;      // 0..1
    float delaySec = 0.75f;  // echo time (follows the score)
    float gain = 1.0f;       // master gain (linear)
};

class Effects
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (float* L, float* R, int n, const FxParams& p);

    static juce::AudioBuffer<float> makeImpulseResponse (double sampleRate, double seconds);
    static float cutoffFor (float lp) { return 300.0f * std::pow (2.0f, lp * 6.0f); }

private:
    double sr = 44100;
    juce::dsp::IIR::Filter<float> lpL, lpR, fbL, fbR;
    float lastCutoff = -1;
    juce::SmoothedValue<float> cutoff, echoSend, feedback, verbSend, dryGain, master;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> delayTime;
    std::vector<float> dlL, dlR;
    int dlPos = 0;
    // non-uniform partitions: zero latency, and a 3.4 s tail stays cheap even with 32-sample host blocks
    juce::dsp::Convolution reverb { juce::dsp::Convolution::NonUniform { 512 } };
    juce::dsp::Compressor<float> comp;
    juce::AudioBuffer<float> wet;
};

} // namespace sonicpen
