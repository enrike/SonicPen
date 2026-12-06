// SPDX-License-Identifier: GPL-3.0-or-later
#include "CanvasComponent.h"

namespace sonicpen
{
using namespace juce;

CanvasComponent::CanvasComponent (Model& m) : model (m)
{
    model.addListener (this);
    setOpaque (true);
    setTitle ("Score canvas. Draw here or drop an image.");
    updateCursor();
}

CanvasComponent::~CanvasComponent() { model.removeListener (this); }

Point<float> CanvasComponent::toCanvas (Point<float> p) const
{
    const float k = (float) CANVAS / (float) std::max (1, getWidth());
    return { p.x * k, p.y * (float) CANVAS / (float) std::max (1, getHeight()) };
}

double CanvasComponent::scrubPos (Point<float> p) const
{
    const auto q = toCanvas (p);
    return jlimit (0.0, 0.999, (double) (model.mode() == Mode::Down ? q.y : q.x) / CANVAS);
}

void CanvasComponent::updateCursor()
{
    setMouseCursor (model.tool == Tool::Scrub ? MouseCursor::LeftRightResizeCursor : MouseCursor::CrosshairCursor);
}

void CanvasComponent::tick()
{
    const bool live = model.isPlaying() || model.isScrubbing() || ! ripples.empty();
    if (needsRepaint || live) { needsRepaint = false; repaint(); }
}

void CanvasComponent::timerCallback()
{
    if (needsRepaint) { needsRepaint = false; repaint(); }
}

// ---------------------------------------------------------------- mouse
static float pressureOf (const MouseEvent& e) { return e.isPressureValid() ? e.pressure : -1.0f; }

void CanvasComponent::mouseDown (const MouseEvent& e)
{
    finishGesture (nullptr);   // a lost mouseUp must not leave a stroke open (guide §10)
    if (e.mods.isPopupMenu()) return;
    if (model.tool == Tool::Scrub)
    {
        scrubbing = true;
        model.scrub (true, scrubPos (e.position));
    }
    else
    {
        dragging = true;
        model.beginStroke (toCanvas (e.position), pressureOf (e));
    }
    startTimerHz (60);
}

void CanvasComponent::mouseDrag (const MouseEvent& e)
{
    if (! ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) { finishGesture (&e); return; }
    hoverPos = e.position;
    if (scrubbing) { model.scrub (true, scrubPos (e.position)); return; }
    if (dragging) model.continueStroke (toCanvas (e.position), pressureOf (e));
}

void CanvasComponent::mouseUp (const MouseEvent& e) { finishGesture (&e); }

void CanvasComponent::finishGesture (const MouseEvent* e)
{
    if (scrubbing) { scrubbing = false; model.scrub (false, 0); }
    if (dragging)
    {
        dragging = false;
        if (e != nullptr) model.endStroke (toCanvas (e->position), pressureOf (*e));
        else model.finishStroke();   // no position: a line ends where its preview was
    }
    stopTimer();
    needsRepaint = true;
}

void CanvasComponent::mouseMove (const MouseEvent& e)
{
    hover = true;
    hoverPos = e.position;
    if (model.tool != Tool::Scrub) repaint();
}

// ---------------------------------------------------------------- paint
void CanvasComponent::paintGuides (Graphics& g, float W, Colour ink)
{
    const auto s = model.readSettings();
    const bool tb = s.mode == Mode::Down;
    const bool hasScale = ! scales()[(size_t) s.scale].steps.empty();
    g.setFont (uiFont (10.0f));
    for (int m = s.low; m <= s.low + 12 * s.oct; ++m)
    {
        const int pc = (((m - s.root) % 12) + 12) % 12;
        if (hasScale ? ! inScale (m, s) : pc != 0) continue;
        const float p = (float) (m - s.low) / (12.0f * (float) s.oct);
        const float c = std::round ((tb ? p : 1 - p) * W) + 0.5f;
        const bool root = pc == 0;
        g.setColour (ink.withAlpha (root ? 0.22f : 0.08f));
        if (tb) g.drawVerticalLine ((int) c, 0, W); else g.drawHorizontalLine ((int) c, 0, W);
        if (root)
        {
            g.setColour (ink.withAlpha (0.55f));
            if (tb) g.drawText (noteName (m), Rectangle<float> (c + 4, W - 16, 40, 14), Justification::bottomLeft);
            else g.drawText (noteName (m), Rectangle<float> (4, c - 15, 40, 14), Justification::bottomLeft);
        }
    }
    if (s.mode != Mode::All)
        for (int i = 1; i < 16; ++i)
        {
            const float c = std::round ((float) i / 16.0f * W);
            g.setColour (ink.withAlpha (i % 4 ? 0.035f : 0.1f));
            if (tb) g.drawHorizontalLine ((int) c, 0, W); else g.drawVerticalLine ((int) c, 0, W);
        }
}

void CanvasComponent::paintLive (Graphics& g, float W, double now)
{
    const auto* D = model.score();
    const double pos = model.position();
    const bool live = model.isPlaying() || model.isScrubbing();
    const bool tb = model.mode() == Mode::Down;
    const Colour acc = model.dayPaper ? Colour (217, 58, 26) : Colour (255, 90, 54);
    const int src = model.source();
    constexpr int V = ScoreData::V;
    if (D == nullptr) return;
    if (model.mode() != Mode::All)
    {
        const float c = (float) pos * W, gw = 34;
        ColourGradient gr = tb ? ColourGradient (acc.withAlpha (0.0f), 0, c - gw, acc.withAlpha (0.0f), 0, c + gw, false)
                               : ColourGradient (acc.withAlpha (0.0f), c - gw, 0, acc.withAlpha (0.0f), c + gw, 0, false);
        gr.addColour (0.5, acc.withAlpha (live ? 0.22f : 0.08f));
        g.setGradientFill (gr);
        if (tb) g.fillRect (0.0f, c - gw, W, gw * 2); else g.fillRect (c - gw, 0.0f, gw * 2, W);
        g.setColour (acc.withAlpha (live ? 1.0f : 0.45f));
        if (tb) g.fillRect (0.0f, c - 1, W, 2.0f); else g.fillRect (c - 1, 0.0f, 2.0f, W);
        if (live && D->T > 1)
        {
            const int t = jlimit (0, D->T - 1, (int) std::round (pos * D->T - 0.5));
            if (src == 0)
            {
                for (int v = 0; v < V; ++v)
                {
                    const float a = D->va[(size_t) (t * V + v)];
                    if (a < 0.03f) continue;
                    const float k = D->vk[(size_t) (t * V + v)];
                    const float x = tb ? k * W : c, y = tb ? c : (1 - k) * W;
                    const float r1 = 8 + 16 * a, r2 = 2.5f + 3 * a;
                    g.setColour (acc.withAlpha (0.25f)); g.fillEllipse (x - r1, y - r1, 2 * r1, 2 * r1);
                    g.setColour (Colours::white); g.fillEllipse (x - r2, y - r2, 2 * r2, 2 * r2);
                }
            }
            else if (src < 3)
            {
                for (int b = 0; b < D->B; ++b)
                {
                    const float a = D->amp[(size_t) (t * D->B + b)];
                    if (a < 0.04f) continue;
                    const float k = D->kb[(size_t) b];
                    g.setColour (Colours::white.withAlpha (std::min (1.0f, a * 1.2f)));
                    if (tb) g.fillRect (k * W - 1, c - 7, 2.0f, 14.0f); else g.fillRect (c - 7, (1 - k) * W - 1, 14.0f, 2.0f);
                }
            }
            const int cur = std::min (D->T - 1, (int) std::floor (pos * D->T));
            if (src == 3 && cur != lastStep)
            {
                int s = lastStep, n = 0;
                if (s < 0 || std::abs (cur - s) > 24) s = cur - 1;
                while (s != cur && n < 24)
                {
                    s = (s + 1) % D->T; ++n;
                    for (int j = D->onI[(size_t) s]; j < D->onI[(size_t) s + 1]; ++j)
                    {
                        const float k = D->onD[(size_t) j * 5 + 4];
                        const float sp = ((float) s + 0.5f) / (float) D->T * W;
                        ripples.push_back ({ tb ? k * W : sp, tb ? sp : (1 - k) * W, D->onD[(size_t) j * 5 + 1], now });
                    }
                }
            }
            lastStep = cur;
        }
    }
    else if (live)
    {
        if (src == 1 || src == 2)
        {
            for (int b = 0; b < D->B; ++b)
            {
                const float a = D->amp[(size_t) b];
                if (a < 0.03f) continue;
                const float y = (1 - D->kb[(size_t) b]) * W;
                g.setColour (acc.withAlpha (std::min (0.5f, a * 0.4f * (0.6f + 0.4f * (float) std::sin (now / 600 + b * 1.7)))));
                g.fillRect (0.0f, y - 1, W, 2.0f);
            }
        }
        else
        {
            for (int v = 0; v < V; ++v)
            {
                const float a = D->va[(size_t) v];
                if (a < 0.03f) continue;
                const float y = (1 - D->vk[(size_t) v]) * W;
                g.setColour (acc.withAlpha (0.35f * (0.6f + 0.4f * (float) std::sin (now / 500 + v))));
                g.fillRect (0.0f, y - 1.5f, W, 3.0f);
            }
        }
        if (src == 3 && pos < lastPos - 0.5)
            for (int j = D->onI[0]; j < D->onI[1]; ++j)
                ripples.push_back ({ W * 0.5f, (1 - D->onD[(size_t) j * 5 + 4]) * W, D->onD[(size_t) j * 5 + 1], now + (j - D->onI[0]) * 90 });
        g.setColour (acc.withAlpha (0.5f + 0.3f * (float) std::sin (now / 400)));
        g.drawRect (Rectangle<float> (0, 0, W, W).reduced (1.5f), 3.0f);
    }
    lastPos = pos;
    ripples.erase (std::remove_if (ripples.begin(), ripples.end(), [now] (const Ripple& r) { return now - r.t >= 900; }), ripples.end());
    for (const auto& r : ripples)
    {
        const float k = (float) ((now - r.t) / 900.0);
        if (k < 0) continue;
        const float rad = (6 + 40 * k) * (0.6f + r.a * 0.6f);
        g.setColour (acc.withAlpha ((1 - k) * 0.9f));
        g.drawEllipse (r.x - rad, r.y - rad, rad * 2, rad * 2, 2.0f);
    }
}

void CanvasComponent::paint (Graphics& g)
{
    const float W = (float) getWidth();
    if (cacheDirty) { cache = model.composite (CANVAS); cacheDirty = false; }
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (cache, getLocalBounds().toFloat());
    const Colour ink = model.dayPaper ? Colour (24, 22, 20) : Colour (239, 236, 230);
    if (model.guides) paintGuides (g, W, ink);
    const float sc = W / (float) CANVAS;
    Point<float> a, b;
    if (model.linePreview (a, b))
    {
        g.setColour (model.colour.withMultipliedAlpha (0.7f));
        Path p; p.startNewSubPath (a * sc); p.lineTo (b * sc);
        g.strokePath (p, PathStrokeType (model.size * sc, PathStrokeType::curved, PathStrokeType::rounded));
    }
    paintLive (g, W, Time::getMillisecondCounterHiRes());
    // brush outline under the pointer (the size is hard to guess otherwise)
    if (hover && model.tool != Tool::Scrub && ! dragging)
    {
        const float r = std::max (1.5f, (model.tool == Tool::Eraser ? model.size : model.size * 0.5f) * sc);
        g.setColour (ink.withAlpha (0.5f));
        g.drawEllipse (hoverPos.x - r, hoverPos.y - r, 2 * r, 2 * r, 1.0f);
    }
}

} // namespace sonicpen
