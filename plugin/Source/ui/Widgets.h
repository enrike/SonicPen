// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — small widgets: segmented choice, icon buttons, colour swatches
#pragma once

#include "SonicLookAndFeel.h"

namespace sonicpen
{

// ---------------------------------------------------------------- Segmented (== the web version's .seg)
class Segmented : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Segmented (juce::StringArray items) : labels (std::move (items)) {}
    void setSelected (int i) { if (i != selected) { selected = i; repaint(); } }
    int getSelected() const { return selected; }
    std::function<void (int)> onChange;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Pal::slate100); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (Pal::borderLt); g.drawRoundedRectangle (r, 3.0f, 1.0f);
        auto inner = r.reduced (2.0f);
        const float w = inner.getWidth() / (float) std::max (1, labels.size());
        g.setFont (uiFont (11.0f));
        for (int i = 0; i < labels.size(); ++i)
        {
            auto cell = juce::Rectangle<float> (inner.getX() + w * (float) i, inner.getY(), w, inner.getHeight());
            if (i == selected)
            {
                g.setColour (juce::Colours::black.withAlpha (0.12f)); g.fillRoundedRectangle (cell.translated (0, 1), 2.0f);
                g.setColour (juce::Colours::white); g.fillRoundedRectangle (cell, 2.0f);
            }
            g.setColour (i == selected ? Pal::dark : Pal::muted);
            g.drawFittedText (labels[i], cell.toNearestInt().reduced (2, 0), juce::Justification::centred, 1, 0.8f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = juce::jlimit (0, labels.size() - 1, (int) ((float) e.x / (float) getWidth() * (float) labels.size()));
        if (i == selected) return;
        selected = i;
        repaint();
        if (onChange) onChange (i);
    }

private:
    juce::StringArray labels;
    int selected = 0;
};

// ---------------------------------------------------------------- icons (24x24 paths from the web version)
enum class Icon { Pen, Brush, Spray, Line, Eraser, Scrub, Undo, Clear };

inline void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour c)
{
    using juce::Path;
    auto svg = [] (const char* d) { return juce::Drawable::parseSVGPath (d); };
    Path stroke, fill;
    auto dot = [&fill] (float x, float y, float r) { fill.addEllipse (x - r, y - r, 2 * r, 2 * r); };
    switch (icon)
    {
        case Icon::Pen:    stroke = svg ("M4 20l4-1L19 8l-3-3L5 16z M14 7l3 3"); break;
        case Icon::Brush:  stroke = svg ("M13 4l7 7-6 6-7-7z M7 10c-3 1-3 6-4 10 4-1 9-1 10-4"); break;
        case Icon::Spray:  for (auto p : { std::pair<float, float> { 6, 8 }, { 11, 5 }, { 17, 7 }, { 9, 12 }, { 15, 12 }, { 6, 17 }, { 12, 18 }, { 18, 16 } }) dot (p.first, p.second, 1.4f); break;
        case Icon::Line:   stroke = svg ("M5 19L19 5"); dot (5, 19, 2); dot (19, 5, 2); break;
        case Icon::Eraser: stroke = svg ("M9 20h11M4 15l9-9 6 6-8 8H8z"); break;
        case Icon::Scrub:  stroke = svg ("M12 3v18M8 8l-4 4 4 4M16 8l4 4-4 4"); break;
        case Icon::Undo:   stroke = svg ("M9 6L4 11l5 5M4 11h10a5 5 0 0 1 0 10h-2"); break;
        case Icon::Clear:  stroke = svg ("M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13M10 11v6M14 11v6"); break;
    }
    const auto t = juce::AffineTransform::scale (area.getWidth() / 24.0f, area.getHeight() / 24.0f).translated (area.getX(), area.getY());
    g.setColour (c);
    if (! stroke.isEmpty())
        g.strokePath (stroke, juce::PathStrokeType (1.8f * area.getWidth() / 24.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), t);
    if (! fill.isEmpty()) g.fillPath (fill, t);
}

class IconButton : public juce::Button
{
public:
    explicit IconButton (Icon i, const juce::String& tip) : juce::Button (tip), icon (i) { setTooltip (tip); }
    void setSelected (bool s) { if (s != selected) { selected = s; repaint(); } }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        auto fillC = selected ? Pal::dark : (over ? Pal::slate100 : juce::Colours::white);
        g.setColour (down ? fillC.darker (0.06f) : fillC);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (selected ? Pal::dark : Pal::border);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        const float s = std::min (r.getWidth(), r.getHeight()) * 0.62f;
        drawIcon (g, icon, r.withSizeKeepingCentre (s, s), (selected ? juce::Colours::white : Pal::text2).withMultipliedAlpha (isEnabled() ? 1.0f : 0.4f));
    }

private:
    Icon icon;
    bool selected = false;
};

class SwatchButton : public juce::Button
{
public:
    explicit SwatchButton (juce::Colour c) : juce::Button ("ink"), colour (c) { setTooltip ("Ink " + c.toDisplayString (false)); }
    void setColour (juce::Colour c) { colour = c; repaint(); }
    juce::Colour getColour() const { return colour; }
    void setSelected (bool s) { if (s != selected) { selected = s; repaint(); } }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (selected ? 1.0f : 3.0f);
        g.setColour (colour);
        g.fillEllipse (r);
        g.setColour (selected ? Pal::dark : (over ? Pal::muted : Pal::border));
        g.drawEllipse (r, selected ? 2.0f : 1.0f);
    }
private:
    juce::Colour colour;
    bool selected = false;
};

} // namespace sonicpen
