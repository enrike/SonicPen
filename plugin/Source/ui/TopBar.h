// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — top bar: title, transport, master box (badge, L/R meter, peaks, Vol), Rec WAV, Help, Hide Panel
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "SonicLookAndFeel.h"

class SonicPenProcessor;

namespace sonicpen
{

class VuMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void update (float peakL, float peakR, double dtSec);
    void resetMax();
    float maxDb (int ch) const { return chans[ch].max; }
    void paint (juce::Graphics&) override;
private:
    struct Ch { float disp = -90, hold = -90, max = -1000; double holdUntil = 0; };
    Ch chans[2];
    juce::String lastKey;
    float xOf (float db) const;
};

class Scope : public juce::Component
{
public:
    explicit Scope (SonicPenProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    SonicPenProcessor& proc;
};

class TopBar : public juce::Component
{
public:
    explicit TopBar (SonicPenProcessor&);
    void tick();                       // ~15 Hz from the Editor
    void setPanelVisible (bool on);
    std::function<void()> onHelp, onTogglePanel;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void toggleRecording();
    void updatePeakButtons();

    SonicPenProcessor& proc;
    juce::HyperlinkButton site { "www.ixi-audio.net", juce::URL ("https://www.ixi-audio.net") };
    juce::TextButton playBtn { "Play" }, startBtn { "Start" };
    juce::Label loopLabel { {}, "Loop" }, clock;
    SegToggle loopToggle { Pal::green };
    Scope scope;
    Badge stateBadge;
    VuMeter vu;
    juce::TextButton peakL, peakR, recBtn { "Rec WAV" }, helpBtn { "Help" }, panelBtn { "Hide Panel" };
    juce::Label volLabel { {}, "Vol" }, volValue;
    juce::Slider masterVol { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volAttach;
    juce::File lastRecFile;
    double lastTick = 0;
    bool recBlink = false;
    juce::Rectangle<int> masterBox, logoArea, transportBox;
    juce::Image ixiLogo;
    juce::String shownL, shownR;
};

} // namespace sonicpen
