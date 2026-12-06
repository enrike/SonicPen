// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — test host: loads the built VST3 (and LV2) binaries and exercises them like a DAW would.
// Usage: sonicpen_host_tests <path/SonicPen.vst3> [<path/SonicPen.lv2>]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

using namespace juce;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "  ok   " : "  FAIL ") << what.toStdString() << std::endl;
    if (! ok) ++failures;
}

// A state with a drawing (one horizontal line), as the plugin's getStateInformation writes it
static MemoryBlock makeState()
{
    Image img (Image::ARGB, 640, 640, true);
    { Graphics g (img); g.setColour (Colours::orange); g.fillRect (0, 300, 640, 12); }
    MemoryOutputStream png;
    PNGImageFormat().writeImageToStream (img, png);
    auto session = std::make_unique<DynamicObject>();
    session->setProperty ("app", "SonicPen");
    session->setProperty ("version", 1);
    session->setProperty ("drawing", Base64::toBase64 (png.getData(), png.getDataSize()));
    ValueTree root ("SONICPENSTATE");
    ValueTree model ("MODEL");
    model.setProperty ("session", JSON::toString (var (session.release())), nullptr);
    root.appendChild (model, nullptr);
    MemoryBlock mb;
    AudioProcessor::copyXmlToBinary (*root.createXml(), mb);
    return mb;
}

// The host wraps the plugin blob (copyXmlToBinary: "VC2!"...) in JUCE base64 ("size.data"),
// inside XML (VST3) or Turtle (LV2). Replaces that blob with another one, keeping whatever follows it.
static String replaceBlobInText (const String& textIn, const MemoryBlock& newBlob)
{
    const std::string text = textIn.toStdString();      // std::string: String::operator[] walks UTF-8 from the start
    const auto p = text.find ("VMjLg");                 // "VC2!" in JUCE base64
    if (p == std::string::npos || p == 0) return {};
    size_t a = p - 1;
    if (text[a] != '.') return {};
    while (a > 0 && std::isdigit ((unsigned char) text[a - 1])) --a;
    static const std::string alpha (".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+");
    size_t b = p;
    while (b < text.size() && alpha.find (text[b]) != std::string::npos) ++b;
    MemoryBlock old;
    if (! old.fromBase64Encoding (String (text.substr (a, b - a)))) return {};
    const auto* d = static_cast<const uint8*> (old.getData());
    const size_t oldLen = 8 + (size_t) ByteOrder::littleEndianInt (d + 4);
    MemoryBlock repl (newBlob);
    if (old.getSize() > oldLen) repl.append (d + oldLen, old.getSize() - oldLen);   // the wrapper's private data
    return String (text.substr (0, a)) + repl.toBase64Encoding() + String (text.substr (b));
}

static MemoryBlock injectState (const MemoryBlock& hosted, const MemoryBlock& newBlob)
{
    if (auto xml = AudioProcessor::getXmlFromBinary (hosted.getData(), (int) hosted.getSize()))
    {
        for (auto* e : xml->getChildIterator())
        {
            const String r = replaceBlobInText (e->getAllSubText(), newBlob);
            if (r.isEmpty()) continue;
            e->deleteAllTextElements();
            e->addTextElement (r);
            MemoryBlock out;
            AudioProcessor::copyXmlToBinary (*xml, out);
            return out;
        }
        return {};
    }
    const String r = replaceBlobInText (hosted.toString(), newBlob);
    if (r.isEmpty()) return {};
    MemoryBlock out (r.toRawUTF8(), r.getNumBytesAsUTF8());
    return out;
}

struct Runner : private Timer
{
    AudioPluginFormatManager formats;
    StringArray paths;
    int current = -1, step = 0, waited = 0;
    std::unique_ptr<AudioPluginInstance> inst;
    std::unique_ptr<DocumentWindow> window;
    std::function<void()> onDone;

    float run (int blocks, int bs, MidiBuffer* first = nullptr, bool* finite = nullptr)
    {
        AudioBuffer<float> buf (std::max (2, inst->getTotalNumOutputChannels()), bs);
        double sum = 0; int n = 0;
        for (int b = 0; b < blocks; ++b)
        {
            MidiBuffer midi;
            if (b == 0 && first != nullptr) midi = *first;
            buf.clear();
            inst->processBlock (buf, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < bs; ++i)
                {
                    const float v = buf.getSample (ch, i);
                    if (finite != nullptr && ! std::isfinite (v)) *finite = false;
                    sum += v * v; ++n;
                }
        }
        return (float) std::sqrt (sum / std::max (1, n));
    }

    void start()
    {
        addDefaultFormatsToManager (formats);
        next();
    }

    void next()
    {
        inst.reset();
        if (++current >= paths.size()) { stopTimer(); if (onDone) onDone(); return; }
        step = 0;
        std::cout << "== " << paths[current].toStdString() << std::endl;
        OwnedArray<PluginDescription> types;
        for (auto* f : formats.getFormats())
        {
            if (! f->fileMightContainThisPluginType (paths[current])) continue;
            f->findAllTypesForFile (types, paths[current]);
            if (! types.isEmpty()) break;
        }
        check (types.size() == 1, "the binary contains one plugin");
        if (types.isEmpty()) { next(); return; }
        const auto& d = *types[0];
        // JUCE's LV2 host only infers the plugin class when the LV2 core spec is installed (not on
        // Windows/macOS runners), so for LV2 the bundle's own declaration also counts.
        const bool instrument = d.isInstrument
            || (d.pluginFormatName == "LV2"
                && File (paths[current]).getChildFile ("dsp.ttl").loadFileAsString().contains ("InstrumentPlugin"));
        check (d.name == "SonicPen" && instrument, "name '" + d.name + "', instrument (" + d.pluginFormatName + ")");
        String err;
        inst = formats.createPluginInstance (d, 48000, 512, err);
        check (inst != nullptr, "instance created " + err);
        if (inst == nullptr) { next(); return; }
        startTimer (20);
    }

    void timerCallback() override
    {
        switch (step)
        {
            case 0:
            {
                check (inst->acceptsMidi(), "accepts MIDI");
                check (inst->getTotalNumOutputChannels() == 2, "stereo output");
                check (inst->getParameters().size() >= 4, String (inst->getParameters().size()) + " parameters exposed");
                bool finite = true;
                for (double sr : { 44100.0, 96000.0, 48000.0 })
                    for (int bs : { 64, 1023, 512 })
                    {
                        inst->releaseResources();   // like a DAW changing the configuration
                        inst->setRateAndBufferSizeDetails (sr, bs);
                        inst->prepareToPlay (sr, bs);
                        run (8, bs, nullptr, &finite);
                    }
                check (finite, "silence without NaN at 44.1/96/48 kHz and blocks 64/1023/512");
                // parameters through the host
                for (auto* p : inst->getParameters()) { p->setValueNotifyingHost (1.0f); p->setValueNotifyingHost (p->getDefaultValue()); }
                MemoryBlock hosted;
                inst->getStateInformation (hosted);
                MemoryBlock st = injectState (hosted, makeState());
                check (st.getSize() > 0, "host-wrapped state located (" + inst->getPluginDescription().pluginFormatName + ")");
                inst->setStateInformation (st.getData(), (int) st.getSize());
                ++step; return;
            }
            case 1:
            {
                MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 3);
                const float r = run (40, 512, &m);
                check (r > 0.01f, "state with a drawing -> a MIDI note plays it (rms " + String (r, 3) + ")");
                MidiBuffer off; off.addEvent (MidiMessage::controllerEvent (1, 123, 0), 0);
                run (500, 512, &off);   // echo and reverb tails
                check (run (10, 512) < 1.0e-4f, "CC123 -> silence");
                MemoryBlock saved;
                inst->getStateInformation (saved);
                check (saved.getSize() > 100, "getStateInformation returns " + String ((int) saved.getSize()) + " bytes");
                inst->setStateInformation (saved.getData(), (int) saved.getSize());
                ++step; return;
            }
            case 2:
            {
                // Editor in a real window
                auto* ed = inst->createEditorAndMakeActive();
                check (ed != nullptr, "editor created");
                if (ed != nullptr)
                {
                    window = std::make_unique<DocumentWindow> ("host", Colours::black, 0);
                    window->setContentNonOwned (ed, true);
                    window->setVisible (true);
                    check (ed->getWidth() >= 960 && ed->getHeight() >= 600, "editor size " + String (ed->getWidth()) + "x" + String (ed->getHeight()));
                }
                ++step; return;
            }
            case 3:
            {
                if (++waited < 25) { run (1, 512); return; }  // ~0.5 s with the editor open and audio
                waited = 0;
                if (window != nullptr)
                {
                    auto* ed = dynamic_cast<AudioProcessorEditor*> (window->getContentComponent());
                    window->clearContentComponent();
                    window.reset();
                    delete ed;
                }
                check (true, "editor closed");
                inst->releaseResources();
                stopTimer();
                next();
                return;
            }
            default: return;
        }
    }
};

class HostApp : public JUCEApplication
{
public:
    const String getApplicationName() override { return "sonicpen_host_tests"; }
    const String getApplicationVersion() override { return "1"; }
    void initialise (const String&) override
    {
        runner.paths = getCommandLineParameterArray();
        runner.onDone = [this]
        {
            std::cout << (failures == 0 ? String ("ALL OK") : String (failures) + " FAILURES").toStdString() << std::endl;
            setApplicationReturnValue (failures == 0 ? 0 : 1);
            quit();
        };
        runner.start();
    }
    void shutdown() override {}
private:
    Runner runner;
};

START_JUCE_APPLICATION (HostApp)
