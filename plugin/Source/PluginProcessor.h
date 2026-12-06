// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — AudioProcessor (== the web version's AudioWorkletNode + Web Audio graph)
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include "Params.h"
#include "dsp/Bridge.h"
#include "dsp/Effects.h"
#include "dsp/SonicEngine.h"
#include "Model.h"

class SonicPenProcessor : public juce::AudioProcessor
{
public:
    SonicPenProcessor();
    ~SonicPenProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SonicPen"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- WAV recording (Rec WAV) ----
    bool startRecording (juce::File& fileOut, juce::String& error);
    void stopRecording();
    bool isRecording() const { return recording.load(); }
    double recordingSeconds() const;

    // Holds the message thread still while a host thread touches the model (guide §6).
    // Declared first so that, when taken in the destructor, it is released after every other member is gone.
    struct MessageThreadLock
    {
        std::unique_ptr<juce::MessageManagerLock> lock;
        void acquireIfNeeded()
        {
            auto* mm = juce::MessageManager::getInstanceWithoutCreating();
            if (lock == nullptr && mm != nullptr && ! mm->isThisTheMessageThread())
                lock = std::make_unique<juce::MessageManagerLock>();
        }
    };
    MessageThreadLock destructionLock;

    sonicpen::Bridge bridge;
    juce::AudioProcessorValueTreeState apvts;
    sonicpen::Model model { bridge, apvts };

private:
    sonicpen::SonicEngine engine;
    sonicpen::Effects fx;
    std::atomic<float>* raw[32] {};
    float p (int i) const { return raw[i]->load (std::memory_order_relaxed); }
    double currentSampleRate = 44100.0;
    juce::AudioBuffer<float> scratch;

    juce::TimeSliceThread writerThread { "SonicPen recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    juce::SpinLock writerLock;
    std::atomic<bool> recording { false };
    std::atomic<juce::int64> recordedSamples { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SonicPenProcessor)
};
