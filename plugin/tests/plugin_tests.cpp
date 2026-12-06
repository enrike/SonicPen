// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — plugin tests: the real Processor + Model + Editor, inside a JUCE app stepped by a Timer.
// Usage: sonicpen_plugin_tests [screenshot_folder]
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

using namespace juce;
using namespace sonicpen;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "[ok]   " : "[FAIL] ") << what.toStdString() << std::endl;
    if (! ok) ++failures;
}

struct Render { float rms = 0; bool finite = true; };

static Render render (SonicPenProcessor& p, double seconds, MidiBuffer* first = nullptr)
{
    AudioBuffer<float> buf (2, 512);
    MidiBuffer midi;
    Render r;
    double sum = 0; long n = 0;
    const int blocks = (int) (seconds * 48000 / 512);
    for (int b = 0; b < blocks; ++b)
    {
        midi.clear();
        if (b == 0 && first != nullptr) midi = *first;
        p.processBlock (buf, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
            {
                const float v = buf.getSample (ch, i);
                if (! std::isfinite (v)) r.finite = false;
                sum += v * v; ++n;
            }
    }
    r.rms = (float) std::sqrt (sum / std::max (1L, n));
    return r;
}

static int countInk (const Image& img)
{
    int c = 0;
    const Image::BitmapData bd (img, Image::BitmapData::readOnly);
    for (int y = 0; y < img.getHeight(); y += 2)
        for (int x = 0; x < img.getWidth(); x += 2)
            if (bd.getPixelColour (x, y).getAlpha() > 128) ++c;
    return c;
}

static float alphaAt (const Image& img, int x, int y) { return img.getPixelAt (x, y).getFloatAlpha(); }

static double voiceFreqAtMiddle (const ScoreData* d)
{
    if (d == nullptr || d->T < 2) return 0;
    const int t = d->T / 2;
    double best = 0; float bestA = 0;
    for (int v = 0; v < ScoreData::V; ++v)
        if (d->va[(size_t) (t * ScoreData::V + v)] > bestA) { bestA = d->va[(size_t) (t * ScoreData::V + v)]; best = d->vf[(size_t) (t * ScoreData::V + v)]; }
    return best;
}

struct Runner : private Timer
{
    File dir, shots;
    std::unique_ptr<SonicPenProcessor> proc, proc2;
    std::unique_ptr<SonicPenEditor> editor;
    std::function<void()> onDone;
    int step = 0, waited = 0;
    MemoryBlock threadState;
    std::atomic<int> threadDone { 0 };
    struct ToastCatcher : Model::Listener { String last; void toast (const String& t) override { last = t; } } toasts;

    void snapshot (const String& name)
    {
        if (shots == File() || editor == nullptr) return;
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        auto f = shots.getChildFile (name);
        f.deleteFile();
        FileOutputStream os (f);
        PNGImageFormat().writeImageToStream (img, os);
    }

    void start()
    {
        dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("sonicpen_plugin_tests");
        dir.deleteRecursively();
        dir.createDirectory();
        proc = std::make_unique<SonicPenProcessor>();
        proc->prepareToPlay (48000, 512);
        auto& m = proc->model;
        m.addListener (&toasts);
        const auto* d = m.score();
        check (d != nullptr && d->T == ANA, "the opening score is built (" + String (d != nullptr ? d->T : 0) + " steps)");
        check (countInk (m.drawing) > 500, "the opening drawing is there");
        check (render (*proc, 0.3).rms < 1e-6, "stopped -> silence");
        startTimer (20);
    }

    void timerCallback() override
    {
        auto& m = proc->model;
        switch (step)
        {
            case 0:
            {
                m.play();
                const auto r = render (*proc, 1.0);
                check (r.finite && r.rms > 0.01f, "Play -> sound (rms " + String (r.rms, 3) + ")");
                check (std::abs (m.position() - 1.0 / 12.0) < 0.01, "the playhead moved 1 s of a 12 s scan (" + String (m.position(), 3) + ")");
                // every source in every mode sounds and stays finite
                bool allOk = true;
                String bad;
                for (int mode = 0; mode < 3; ++mode)
                    for (int src = 0; src < 4; ++src)
                    {
                        m.setParam ("mode", (float) mode);
                        m.setParam ("src", (float) src);
                        m.rebuildNow();
                        m.seek (0.4);   // the middle of the opening drawing (its top rows are empty)
                        const auto rr = render (*proc, 0.6);
                        if (! rr.finite || rr.rms < 0.002f) { allOk = false; bad << " mode" << mode << "/src" << src << "=" << String (rr.rms, 4); }
                    }
                check (allOk, "every source sounds in every mode" + bad);
                m.setParam ("mode", 1); m.setParam ("src", 0);
                m.rebuildNow();
                ++step; return;
            }
            case 1:
            {
                // MIDI: CC 123 stops, a note plays from the start
                MidiBuffer off; off.addEvent (MidiMessage::controllerEvent (1, 123, 0), 0);
                render (*proc, 0.1, &off);
                render (*proc, 4.5);   // reverb and echo tails
                check (render (*proc, 0.3).rms < 1e-4f, "CC 123 -> silence");
                MidiBuffer on; on.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 10);
                const auto r = render (*proc, 0.5, &on);
                check (r.rms > 0.01f && proc->bridge.position.load() < 0.06, "a MIDI note plays the score from the start");
                ++step; return;
            }
            case 2:
            {
                // the model's timer sees the transport state of the audio thread
                if (! m.isPlaying() && ++waited < 50) { render (*proc, 0.02); return; }
                waited = 0;
                check (m.isPlaying(), "the UI learns that MIDI started playback");
                m.stop();
                render (*proc, 0.1);
                check (! proc->bridge.playing.load(), "Stop reaches the audio thread");
                // without loop the score ends by itself
                m.setParam ("loop", 0);
                m.setParam ("dur", 1);
                m.rewind();
                m.play();
                render (*proc, 1.3);
                ++step; return;
            }
            case 3:
            {
                if (m.isPlaying() && ++waited < 50) return;
                waited = 0;
                check (! m.isPlaying(), "without Loop, playback ends at the end of the score");
                m.setParam ("loop", 1);
                m.setParam ("dur", 12);
                // drawing: clear, then one horizontal line in the middle
                m.clearDrawing();
                check (countInk (m.drawing) == 0, "Clear empties the drawing");
                check (toasts.last.contains ("Undo"), "and says undo brings it back");
                m.rebuildNow();
                const auto* d = m.score();
                float maxA = 0;
                for (float a : d->va) maxA = std::max (maxA, a);
                check (maxA <= 0, "an empty paper makes an empty score");
                m.setTool (Tool::Pen);
                m.setSize (10);
                m.setColour (Colour (0xffff5a36));
                m.beginStroke ({ 20, 320 }, -1);
                m.continueStroke ({ 620, 320 }, -1);
                m.endStroke ({ 620, 320 }, -1);
                m.rebuildNow();
                const double f = voiceFreqAtMiddle (m.score());
                const double expected = posToFreq (0.5, m.readSettings());
                check (std::abs (f - expected) / expected < 0.03, "a line across the middle sings at the middle pitch ("
                                                                    + String (f, 1) + " Hz, expected " + String (expected, 1) + ")");
                // pitch follows height: a line higher up sings higher
                m.beginStroke ({ 20, 120 }, -1);
                m.continueStroke ({ 620, 120 }, -1);
                m.endStroke ({ 620, 120 }, -1);
                m.rebuildNow();
                const auto* d2 = m.score();
                double hi = 0;
                for (int v = 0; v < ScoreData::V; ++v) hi = std::max (hi, (double) d2->vf[(size_t) (128 * ScoreData::V + v)] * (d2->va[(size_t) (128 * ScoreData::V + v)] > 0 ? 1 : 0));
                check (hi > f * 1.5, "a higher line sings higher (" + String (hi, 1) + " Hz)");
                m.undo();
                check (alphaAt (m.drawing, 300, 120) < 0.1f && alphaAt (m.drawing, 300, 320) > 0.9f, "Undo removes only the last stroke");
                // mirror, eraser, line tool
                m.setMirror (true);
                m.beginStroke ({ 100, 500 }, -1);
                m.endStroke ({ 100, 500 }, -1);
                check (alphaAt (m.drawing, 540, 500) > 0.5f, "Mirror draws the stroke again on the other side");
                m.setMirror (false);
                m.setTool (Tool::Eraser);
                m.beginStroke ({ 300, 320 }, -1);
                m.continueStroke ({ 340, 320 }, -1);
                m.endStroke ({ 340, 320 }, -1);
                check (alphaAt (m.drawing, 320, 320) < 0.05f && alphaAt (m.drawing, 200, 320) > 0.9f, "the eraser clears only under it");
                m.setTool (Tool::Line);
                m.beginStroke ({ 50, 600 }, -1);
                m.continueStroke ({ 300, 600 }, -1);
                check (alphaAt (m.drawing, 200, 600) < 0.1f, "a line is only a preview while dragging");
                m.endStroke ({ 300, 600 }, -1);
                check (alphaAt (m.drawing, 200, 600) > 0.9f, "and is drawn on release");
                m.setTool (Tool::Pen);
                // transformations
                m.retrograde();
                check (alphaAt (m.drawing, 640 - 200 - 1, 600) > 0.9f && alphaAt (m.drawing, 200, 600) < 0.1f, "Retrograde flips left to right");
                m.inversion();
                check (alphaAt (m.drawing, 640 - 200 - 1, 640 - 600 - 1) > 0.9f, "Inversion flips top to bottom");
                m.rotate();
                check (countInk (m.drawing) > 100, "Rotate keeps the drawing");
                m.undo(); m.undo(); m.undo();
                check (alphaAt (m.drawing, 200, 600) > 0.9f, "three undos bring the transformations back");
                ++step; return;
            }
            case 4:
            {
                // a picture under the drawing
                Image pic (Image::RGB, 400, 200, true);
                { Graphics g (pic); g.fillAll (Colours::white); g.setColour (Colours::black); g.fillRect (50, 80, 300, 40); }
                const auto pf = dir.getChildFile ("picture.png");
                { FileOutputStream os (pf); PNGImageFormat().writeImageToStream (pic, os); }
                check (m.loadImageFile (pf) && m.hasImage, "an image file loads under the drawing");
                check (alphaAt (m.imageLayer, 320, 120) < 0.1f && alphaAt (m.imageLayer, 320, 320) > 0.9f, "Fit leaves bands above and below a wide picture");
                m.setFitCover (true);
                check (alphaAt (m.imageLayer, 320, 30) > 0.9f, "Fill covers the square");
                check (! m.loadImageFile (dir.getChildFile ("notes.txt")) && toasts.last.contains ("not an image"), "a file that is not an image is refused");
                // sessions: save, change, apply
                const var saved = m.toSessionJson();
                const auto sf = dir.getChildFile ("sonicpen-test.json");
                sf.replaceWithText (JSON::toString (saved));
                m.addSavedSession (sf, saved);
                const int inkBefore = countInk (m.drawing);
                m.setParam ("scale", 2);
                m.clearDrawing();
                m.removeImage();
                m.applySession (0);
                check (countInk (m.drawing) == inkBefore && m.hasImage, "picking the session again brings the drawing and the picture back");
                check ((int) m.param ("scale") == 7, "and its settings");
                // the session applies to another instance
                proc2 = std::make_unique<SonicPenProcessor>();
                proc2->prepareToPlay (48000, 512);
                String err;
                check (proc2->model.applySessionJson (JSON::parse (sf.loadFileAsString()), err), "a saved session file loads in another instance " + err);
                check (countInk (proc2->model.drawing) == inkBefore && proc2->model.hasImage && proc2->model.fitCover, "with the same drawing, picture and fit");
                // other apps' sessions are refused
                const auto other = dir.getChildFile ("lauki-x.json");
                other.replaceWithText (R"({"app":"Lauki","version":2,"pads":[{"name":"x"}]})");
                proc2->model.loadSessionFiles ({ other });
                check (proc2->model.sessions.empty(), "a Lauki session is refused");
                // plugin state: everything comes back
                MemoryBlock st;
                proc->getStateInformation (st);
                proc2 = std::make_unique<SonicPenProcessor>();
                proc2->setStateInformation (st.getData(), (int) st.getSize());
                auto& m2 = proc2->model;
                check (countInk (m2.drawing) == countInk (m.drawing) && m2.hasImage == m.hasImage, "plugin state restores the drawing and the picture");
                check (m2.sessions.size() == 1 && m2.activeSession == 0, "and the session list with the selected one");
                bool same = true;
                for (const auto& d : PARAMS) same &= std::abs (m2.param (d.id) - m.param (d.id)) < 1e-4f;
                check (same, "and every parameter");
                m.removeSession (0);
                check (m.sessions.empty() && sf.existsAsFile(), "x removes the session from the list, the file stays");
                ++step; return;
            }
            case 5:
            {
                // generated scores
                m.surprise();
                check (countInk (m.drawing) > 50 && toasts.last.contains ("Undo restores"), "Surprise me draws a score and says how to undo it");
                Image a = m.drawing.createCopy();
                m.generateScore ("bloom", 42);
                const int inkA = countInk (m.drawing);
                m.generateScore ("tide", 1);
                m.generateScore ("bloom", 42);
                check (countInk (m.drawing) == inkA, "the same seed draws the same score");
                m.newSession();
                check (countInk (m.drawing) == 0 && ! m.hasImage && (int) m.param ("scale") == 7, "new session: empty paper, default settings");
                m.undo();
                check (countInk (m.drawing) > 0, "undo brings the score back after new session");
                // reset to default keeps the drawing
                m.setParam ("src", 3);
                const int ink = countInk (m.drawing);
                m.resetToDefault();
                check ((int) m.param ("src") == 0 && countInk (m.drawing) == ink, "reset to default: settings back, drawing kept");

                // the editor
                editor.reset (static_cast<SonicPenEditor*> (proc->createEditor()));
                editor->setSize (1280, 940);
                editor->setVisible (true);
                check (editor->getWidth() == 1280, "editor opens at 1280x940");
                const int need = editor->panelContentHeight();
                check (need <= 940 - 44, "the whole side panel fits without scrolling (" + String (need) + " px)");
                m.generateScore ("opening", 7);
                m.play();
                render (*proc, 3.0);
                ++step; return;
            }
            case 6:
            {
                if (++waited < 8) { render (*proc, 0.05); return; }   // a few frames
                waited = 0;
                snapshot ("editor.png");
                // keyboard: Space stops, H opens help, Esc closes it, tool keys
                editor->keyPressed (KeyPress (KeyPress::spaceKey));
                check (! m.isPlaying(), "Space stops");
                editor->keyPressed (KeyPress ('b', ModifierKeys(), 'b'));
                check (m.tool == Tool::Brush, "B picks the brush");
                editor->keyPressed (KeyPress ('c', ModifierKeys(), 'c'));
                check (m.tool == Tool::Scrub, "C picks scrub");
                editor->keyPressed (KeyPress ('h', ModifierKeys(), 'h'));
                check (editor->isHelpVisible(), "H opens the help");
                snapshot ("help.png");
                editor->keyPressed (KeyPress (KeyPress::escapeKey));
                check (! editor->isHelpVisible(), "Esc closes the help");
                editor->keyPressed (KeyPress ('g', ModifierKeys(), 'g'));
                check (! m.guides, "G hides the staff lines");
                editor->keyPressed (KeyPress ('g', ModifierKeys(), 'g'));
                // scrub with the mouse on the canvas
                auto& cv = editor->canvas;
                auto src = Desktop::getInstance().getMainMouseSource();
                const auto at = [&cv] (float fx) { return cv.localPointToGlobal (Point<float> (cv.getWidth() * fx, cv.getHeight() * 0.5f)); };
                cv.mouseDown (MouseEvent (src, cv.getLocalPoint (nullptr, at (0.7f)), ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, &cv, &cv, Time::getCurrentTime(), cv.getLocalPoint (nullptr, at (0.7f)), Time::getCurrentTime(), 1, false));
                render (*proc, 0.4);
                check (std::abs (proc->bridge.position.load() - 0.7) < 0.03 && proc->bridge.scrubbing.load(), "Scrub: pressing on the score moves the playhead there (" + String (proc->bridge.position.load(), 3) + ")");
                cv.mouseUp (MouseEvent (src, cv.getLocalPoint (nullptr, at (0.7f)), ModifierKeys(), 1.0f, 0, 0, 0, 0, &cv, &cv, Time::getCurrentTime(), cv.getLocalPoint (nullptr, at (0.7f)), Time::getCurrentTime(), 1, false));
                render (*proc, 0.05);
                check (! proc->bridge.scrubbing.load() && ! proc->bridge.playing.load(), "releasing ends the scrub without starting playback");
                editor->keyPressed (KeyPress ('p', ModifierKeys(), 'p'));
                // session controls
                auto& pc = editor->panel.content;
                int applied = 0;
                struct Count : Model::Listener { int& n; explicit Count (int& x) : n (x) {} void toast (const String& t) override { if (t.startsWith ("Session loaded")) ++n; } } counter (applied);
                m.addListener (&counter);
                const auto sf = dir.getChildFile ("sonicpen-test.json");
                m.loadSessionFiles ({ sf });
                check (applied == 1 && pc.sessionBox.getSelectedId() == 1, "Import applies the session and selects it");
                pc.sessionBox.itemChosen (1);
                check (applied == 2, "choosing the selected session again reloads it");
                pc.newSessBtn.onClick();
                check (countInk (m.drawing) > 0 && pc.newSessBtn.isArmed(), "new session asks first (Sure?)");
                pc.newSessBtn.onClick();
                check (countInk (m.drawing) == 0, "and acts on the second click");
                m.removeListener (&counter);
                m.undo();
                ++step; return;
            }
            case 7:
            {
                // sample-rate changes and thread safety of the state (like an LV2 host)
                bool finite = true;
                for (double sr : { 44100.0, 96000.0, 48000.0 })
                {
                    proc->prepareToPlay (sr, 256);
                    m.play();
                    finite &= render (*proc, 0.2).finite;
                }
                check (finite, "44.1 / 96 / 48 kHz stay finite");
                // CPU: render 4 s of Spectral (the heaviest source) at 96 kHz in 64-sample blocks
                {
                    m.setParam ("src", 1);
                    m.rebuildNow();
                    proc->prepareToPlay (96000, 64);
                    m.play();
                    AudioBuffer<float> b (2, 64);
                    MidiBuffer none;
                    for (int i = 0; i < 200; ++i) proc->processBlock (b, none);   // the reverb's IR loads in the background
                    Thread::sleep (300);
                    const double t0 = Time::getMillisecondCounterHiRes();
                    const int blocks = 4 * 96000 / 64;
                    for (int i = 0; i < blocks; ++i) proc->processBlock (b, none);
                    const double load = (Time::getMillisecondCounterHiRes() - t0) / 4000.0;
                    check (load < 0.5, "CPU at 96 kHz, 64-sample blocks: " + String (load * 100, 1) + "% of real time");
                    m.setParam ("src", 0);
                }
                proc->prepareToPlay (48000, 512);
                proc->getStateInformation (threadState);
                Thread::launch ([this]
                {
                    for (int i = 0; i < 10; ++i)
                    {
                        MemoryBlock tmp;
                        proc->getStateInformation (tmp);
                        proc->setStateInformation (threadState.getData(), (int) threadState.getSize());
                    }
                    threadDone = 1;
                });
                ++step; return;
            }
            case 8:
            {
                // the message loop keeps turning (this timer) while the other thread takes and releases it
                if (threadDone.load() == 0 && ++waited < 1000) return;
                check (threadDone.load() == 1, "state saved and restored 10 times from another thread");
                editor = nullptr;
                proc2 = nullptr;
                proc = nullptr;
                stopTimer();
                if (onDone) onDone();
                return;
            }
            default: return;
        }
    }
};

class TestApp : public JUCEApplication
{
public:
    const String getApplicationName() override { return "sonicpen_plugin_tests"; }
    const String getApplicationVersion() override { return "1"; }
    void initialise (const String&) override
    {
        const auto args = getCommandLineParameterArray();
        if (! args.isEmpty()) runner.shots = File::getCurrentWorkingDirectory().getChildFile (args[0]);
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

START_JUCE_APPLICATION (TestApp)
