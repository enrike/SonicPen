// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — Help (button, H or ?; Esc closes)
#pragma once

#include "SonicLookAndFeel.h"

namespace sonicpen
{

extern const char* const HELP_TEXT;

class HelpOverlay : public juce::Component
{
public:
    HelpOverlay();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override { if (! panel.contains (e.getPosition())) setVisible (false); }
    juce::String getText() const { return body.getText(); }
private:
    juce::Rectangle<int> panel;
    juce::TextEditor body;
    juce::TextButton closeBtn { "Close" };
};

} // namespace sonicpen
