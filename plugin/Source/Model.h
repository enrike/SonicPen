// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — model (message thread): the drawing and image layers, the tools, undo, building the score,
// transport requests and sessions. Lives in the AudioProcessor (persists when the Editor is closed).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Score.h"
#include "dsp/Bridge.h"

namespace sonicpen
{

enum class Tool { Pen = 0, Brush, Spray, Line, Eraser, Scrub };

const juce::Array<juce::Colour>& swatches();
juce::String toolName (Tool t);

class Model : private juce::Timer,
              private juce::AudioProcessorValueTreeState::Listener
{
public:
    Model (Bridge& bridge, juce::AudioProcessorValueTreeState& apvts);
    ~Model() override;
    void start();   // first score (the opening drawing) and the timer

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void canvasChanged() {}       // layers changed
        virtual void settingsChanged() {}     // parameters or UI state (tool, colour, paper...)
        virtual void sessionsChanged() {}
        virtual void transportChanged() {}
        virtual void toast (const juce::String&) {}
    };
    void addListener (Listener* l) { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }

    // ---- layers (CANVAS x CANVAS, ARGB) ----
    juce::Image drawing, imageLayer;
    juce::Image imageSource;          // the loaded picture, while it can still be re-fitted
    bool hasImage = false;
    juce::String imagePath;

    // ---- tools and look (UI state, saved with sessions; not parameters) ----
    Tool tool = Tool::Pen;
    juce::Colour colour { 0xffff5a36 };
    float size = 8;
    bool mirror = false, guides = true, fitCover = false, dayPaper = false;
    juce::Colour paperColour() const { return dayPaper ? juce::Colour (0xfff4f1ea) : juce::Colour (0xff0d0e10); }
    void setTool (Tool t);
    void setColour (juce::Colour c);
    void setSize (float s);
    void setMirror (bool on);
    void setGuides (bool on);
    void setFitCover (bool cover);
    void setDayPaper (bool day);

    // ---- parameters ----
    float param (const char* id) const;                 // real value (choices: index)
    void setParam (const char* id, float value);        // with a host gesture
    ReadSettings readSettings() const;
    Mode mode() const { return (Mode) (int) param ("mode"); }
    int source() const { return (int) param ("src"); }

    // ---- score ----
    const ScoreData* score() const { return bridge.latest(); }
    void requestRebuild() { rebuildPending = true; }
    void rebuildNow();
    juce::Image composite (int size, bool withPaper = true) const;   // paper + image + drawing

    // ---- transport ----
    void togglePlay();
    void play();
    void stop();
    void rewind();
    void seek (double pos);   // 0..1
    void scrub (bool on, double pos);
    bool isPlaying() const { return playingUI; }
    bool isScrubbing() const { return scrubbingUI; }
    double position() const { return bridge.position.load(); }
    void stopAll();   // Esc: stop and silence the strings

    // ---- drawing ----
    void beginStroke (juce::Point<float> p, float pressure);   // canvas coordinates (0..CANVAS)
    void continueStroke (juce::Point<float> p, float pressure);
    void endStroke (juce::Point<float> p, float pressure);
    void finishStroke();   // a stroke whose mouse-up was lost
    bool isDrawing() const { return drawingNow; }
    bool linePreview (juce::Point<float>& a, juce::Point<float>& b) const;
    void strokeSegment (juce::Point<float> a, juce::Point<float> b, float pressure);   // with mirror

    void pushUndo (bool withImage);
    void undo();
    int undoDepth() const { return (int) undoStack.size(); }
    void clearDrawing();
    void removeImage();
    bool loadImageFile (const juce::File& f);
    bool setImage (const juce::Image& src, const juce::String& path);
    void retrograde();
    void inversion();
    void rotate();
    void surprise();
    void generateScore (const juce::String& id, int seed);
    bool saveImage (const juce::File& f) const;

    // ---- sessions / state ----
    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree& v);
    juce::var toSessionJson() const;
    bool applySessionJson (const juce::var& data, juce::String& error, bool applyParams = true);
    static bool isSessionObject (const juce::var& data);
    struct SessionEntry { juce::String name; juce::File file; juce::var data; };
    std::vector<SessionEntry> sessions;          // the Session menu (kept in the plugin state)
    int activeSession = -1;
    void loadSessionFiles (const juce::Array<juce::File>& files);
    void addSavedSession (const juce::File& file, const juce::var& data);
    bool applySession (int index);
    juce::String suggestedSessionName() const;   // sonicpen-<image or drawing>-<date>.json
    void resetToDefault();                       // settings back to default; keeps the drawing, image and sessions
    void newSession();                           // empty paper and default settings; keeps the session list
    void removeSession (int index);

    void takePeaks (float& l, float& r);
    void notifyToast (const juce::String& s) { listeners.call ([&s] (Listener& l) { l.toast (s); }); }
    void notifySettings() { listeners.call ([] (Listener& l) { l.settingsChanged(); }); }
    void notifyCanvas() { listeners.call ([] (Listener& l) { l.canvasChanged(); }); }

private:
    void timerCallback() override;
    void parameterChanged (const juce::String& id, float) override;
    void segment (juce::Point<float> a, juce::Point<float> b, float pressure);
    void erase (juce::Point<float> a, juce::Point<float> b, float radius);
    void placeImage();
    void transform (const juce::AffineTransform& t, const juce::String& label);
    void defaultsForUi();

    Bridge& bridge;
    juce::AudioProcessorValueTreeState& apvts;
    juce::ListenerList<Listener> listeners;

    struct Undo { juce::Image drawing, image, source; bool hasImage = false, withImage = false; juce::String path; };
    std::vector<Undo> undoStack;

    bool drawingNow = false;
    juce::Point<float> lastPt, startPt, previewPt;
    juce::Random random;

    std::atomic<bool> paramsDirty { false }, scoreParamsDirty { false };
    bool rebuildPending = false;
    double lastBuild = 0;
    bool playingUI = false, scrubbingUI = false, lastBridgePlaying = false;
    int lastEnded = 0;
    juce::String lastGenerator;
    bool started = false;

    JUCE_DECLARE_WEAK_REFERENCEABLE (Model)
    JUCE_DECLARE_NON_COPYABLE (Model)
};

} // namespace sonicpen
