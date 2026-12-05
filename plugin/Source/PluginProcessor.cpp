// SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;
using namespace sonicpen;

namespace
{
    enum P { pMaster, pMode, pDur, pLoop, pSrc, pTone, pGlide, pShimmer, pRing, pBright, pScale, pRoot, pLow, pOct,
             pGrid, pRead, pTh, pCurve, pColSpace, pColTimbre, pLp, pEcho, pVerb, numP };
    static_assert (numP == (int) (sizeof (PARAMS) / sizeof (PARAMS[0])), "PARAMS and the index list must match");
}

SonicPenProcessor::SonicPenProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    for (int i = 0; i < numP; ++i) raw[i] = apvts.getRawParameterValue (PARAMS[i].id);
    writerThread.startThread();
    model.start();
}

SonicPenProcessor::~SonicPenProcessor()
{
    // An LV2 host may destroy the plugin from its own thread while our message thread runs the model's timer
    destructionLock.acquireIfNeeded();
    stopRecording();
    writerThread.stopThread (2000);
}

void SonicPenProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    const int bs = std::max (1, samplesPerBlock);
    scratch.setSize (2, bs * 2, false, true, false);
    engine.prepare (sampleRate);
    fx.prepare (sampleRate, bs * 2);
}

void SonicPenProcessor::releaseResources() {}

bool SonicPenProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::stereo() || out == AudioChannelSet::mono();
}

void SonicPenProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, total);
    if (scratch.getNumSamples() == 0 || buffer.getNumChannels() == 0) { midi.clear(); return; }   // not prepared

    bridge.drain ([this] (const Command& c)
    {
        switch (c.type)
        {
            case Command::Play:          engine.play(); break;
            case Command::Stop:          engine.stop(); break;
            case Command::Seek:          engine.seek (c.pos); break;
            case Command::ScrubOn:       engine.scrub (true, c.pos); break;
            case Command::ScrubOff:      engine.scrub (false, 0); break;
            case Command::PlayFromStart: engine.seek (0); engine.play(); break;
            case Command::AllOff:        engine.stop(); engine.allNotesOff(); break;
        }
    });
    if (auto* s = bridge.takeScore()) engine.setScore (s);

    EngineParams ep;
    ep.dur = p (pDur);
    ep.loop = p (pLoop) >= 0.5f;
    ep.src = jlimit (0, 3, (int) p (pSrc));
    ep.tone = p (pTone); ep.glide = p (pGlide); ep.shimmer = p (pShimmer); ep.ring = p (pRing); ep.bright = p (pBright);
    FxParams fp;
    fp.lp = p (pLp); fp.echo = p (pEcho); fp.verb = p (pVerb);
    fp.gain = Decibels::decibelsToGain (p (pMaster), -60.0f) * 1.1f;
    fp.delaySec = (int) p (pMode) == 0 ? 0.42f : jlimit (0.08f, 1.9f, ep.dur / 16.0f);

    float* outL = buffer.getWritePointer (0);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    float pkL = 0, pkR = 0;

    // MIDI splits the block (sample-accurate): note on = play from the start, CC 120/123 = stop
    int done = 0;
    auto renderTo = [&] (int end)
    {
        while (done < end)
        {
            const int n = std::min (end - done, scratch.getNumSamples());
            float* L = scratch.getWritePointer (0);
            float* R = scratch.getWritePointer (1);
            engine.process (L, R, n, ep);
            fx.process (L, R, n, fp);
            for (int i = 0; i < n; ++i)
            {
                pkL = std::max (pkL, std::abs (L[i]));
                pkR = std::max (pkR, std::abs (R[i]));
            }
            if (outR != nullptr) { FloatVectorOperations::copy (outL + done, L, n); FloatVectorOperations::copy (outR + done, R, n); }
            else for (int i = 0; i < n; ++i) outL[done + i] = 0.5f * (L[i] + R[i]);
            int w = bridge.scopeWrite.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i) { bridge.scope[(size_t) w] = 0.5f * (L[i] + R[i]); w = (w + 1) % Bridge::SCOPE; }
            bridge.scopeWrite.store (w, std::memory_order_release);
            done += n;
        }
    };
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        renderTo (jlimit (0, total, meta.samplePosition));
        if (m.isNoteOn()) { engine.seek (0); engine.play(); }
        else if (m.isController() && (m.getControllerNumber() == 120 || m.getControllerNumber() == 123))
        {
            engine.stop();
            if (m.getControllerNumber() == 120) engine.allNotesOff();
        }
    }
    renderTo (total);
    midi.clear();

    if (engine.takeEnded()) bridge.endedCount.fetch_add (1);
    bridge.position.store (engine.position(), std::memory_order_relaxed);
    bridge.playing.store (engine.isPlaying(), std::memory_order_relaxed);
    bridge.scrubbing.store (engine.isScrubbing(), std::memory_order_relaxed);
    auto raise = [] (std::atomic<float>& a, float v)
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    };
    raise (bridge.peakL, pkL);
    raise (bridge.peakR, outR != nullptr ? pkR : pkL);

    if (recording.load (std::memory_order_relaxed))
    {
        const SpinLock::ScopedTryLockType lock (writerLock);
        if (lock.isLocked() && threadedWriter != nullptr)
        {
            const float* chans[2] = { outL, outR != nullptr ? outR : outL };
            if (threadedWriter->write (chans, total)) recordedSamples.fetch_add (total, std::memory_order_relaxed);
        }
    }
}

// ---------------------------------------------------------------- recording
bool SonicPenProcessor::startRecording (File& fileOut, String& error)
{
    stopRecording();
    auto dir = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("SonicPen");
    if (! dir.createDirectory()) { error = "Cannot create " + dir.getFullPathName(); return false; }
    fileOut = dir.getChildFile ("sonicpen_" + Time::getCurrentTime().formatted ("%Y_%m_%d_%H_%M_%S") + ".wav")
                 .getNonexistentSibling();
    std::unique_ptr<OutputStream> stream = std::make_unique<FileOutputStream> (fileOut);
    if (static_cast<FileOutputStream*> (stream.get())->failedToOpen()) { error = "Cannot write " + fileOut.getFullPathName(); return false; }
    WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream, AudioFormatWriterOptions{}
                                                   .withSampleRate (currentSampleRate)
                                                   .withNumChannels (2)
                                                   .withBitsPerSample (24));
    if (writer == nullptr) { error = "Cannot create WAV writer"; return false; }
    auto tw = std::make_unique<AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread, 65536);
    {
        const SpinLock::ScopedLockType lock (writerLock);
        threadedWriter = std::move (tw);
    }
    recordedSamples = 0;
    recording = true;
    return true;
}

void SonicPenProcessor::stopRecording()
{
    recording = false;
    std::unique_ptr<AudioFormatWriter::ThreadedWriter> old;
    {
        const SpinLock::ScopedLockType lock (writerLock);
        old = std::move (threadedWriter);
    }
    old.reset(); // flushes and closes the file
}

double SonicPenProcessor::recordingSeconds() const
{
    return (double) recordedSamples.load() / currentSampleRate;
}

// ---------------------------------------------------------------- state
// The model lives on the message thread. A host may save or restore the state from another thread
// (JUCE's LV2 wrapper on Linux has its own message thread): then the message thread is held still meanwhile.
void SonicPenProcessor::getStateInformation (MemoryBlock& destData)
{
    MessageThreadLock mt;
    mt.acquireIfNeeded();
    ValueTree root ("SONICPENSTATE");
    root.setProperty ("version", 1, nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (model.toValueTree(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void SonicPenProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    auto root = ValueTree::fromXml (*xml);
    if (! root.hasType ("SONICPENSTATE")) return;
    MessageThreadLock mt;
    mt.acquireIfNeeded();
    auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    auto m = root.getChildWithName ("MODEL");
    if (m.isValid()) model.fromValueTree (m);
}

AudioProcessorEditor* SonicPenProcessor::createEditor() { return new SonicPenEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SonicPenProcessor(); }
