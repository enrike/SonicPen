// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — the square score: paper, image, drawing, staff lines, playhead, voice dots and pluck ripples.
// Draw on it with the tools; with Scrub, drag to play it by hand.
#pragma once

#include "../Model.h"
#include "SonicLookAndFeel.h"

namespace sonicpen
{

class CanvasComponent : public juce::Component,
                        private Model::Listener,
                        private juce::Timer
{
public:
    explicit CanvasComponent (Model&);
    ~CanvasComponent() override;

    void tick();   // 15 Hz from the Editor
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

    juce::Point<float> toCanvas (juce::Point<float> local) const;

private:
    void canvasChanged() override { cacheDirty = true; needsRepaint = true; }
    void settingsChanged() override { needsRepaint = true; updateCursor(); }
    void timerCallback() override;   // 60 Hz while dragging
    void updateCursor();
    void finishGesture (const juce::MouseEvent* e);
    double scrubPos (juce::Point<float> local) const;
    void paintGuides (juce::Graphics&, float W, juce::Colour ink);
    void paintLive (juce::Graphics&, float W, double now);

    Model& model;
    juce::Image cache;
    bool cacheDirty = true, needsRepaint = true, dragging = false, scrubbing = false, hover = false;
    juce::Point<float> hoverPos;
    struct Ripple { float x, y, a; double t; };
    std::vector<Ripple> ripples;
    int lastStep = -1;
    double lastPos = 0;
};

} // namespace sonicpen
