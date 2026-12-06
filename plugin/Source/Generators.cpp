// SPDX-License-Identifier: GPL-3.0-or-later
#include "Generators.h"
#include "Score.h"

namespace sonicpen
{
using namespace juce;

const std::vector<Generator>& generators()
{
    static const std::vector<Generator> g = {
        { "tide", "Tide" }, { "stars", "Constellation" }, { "ladder", "Ladder" },
        { "rain", "Rain" }, { "bloom", "Bloom" }, { "nebula", "Nebula" },
    };
    return g;
}

const std::vector<Colour>& inkPalette (bool day)
{
    static const std::vector<Colour> night { Colour (0xfff4f1ea), Colour (0xffff5a36), Colour (0xffffc43d), Colour (0xff3fd0e0),
                                             Colour (0xff5b7cff), Colour (0xffe05aa8), Colour (0xff7ee08a) };
    static const std::vector<Colour> dayP { Colour (0xff151517), Colour (0xffd93a1a), Colour (0xffc98a00), Colour (0xff0f8fa0),
                                            Colour (0xff2e4fd9), Colour (0xffb52f80), Colour (0xff2f9e55) };
    return day ? dayP : night;
}

namespace
{
    constexpr float N = (float) CANVAS;
    constexpr float TAU = 6.283f;   // the web version uses 6.283 in places: keep it for identical drawings

    // Park-Miller, as the web version's rng(s)
    struct Rng
    {
        int64 s;
        double operator()() { s = s * 16807 % 2147483647; return (double) s / 2147483647.0; }
    };

    using Pal = std::vector<Colour>;
    int pick (Rng& R, const Pal& P) { return (int) std::floor (R() * (double) P.size()); }

    void strokeLine (Graphics& g, float x0, float y0, float x1, float y1, float w)
    {
        Path p; p.startNewSubPath (x0, y0); p.lineTo (x1, y1);
        g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
    }

    void radial (Graphics& g, float x, float y, float r, Colour c, float alpha, Rectangle<float> area)
    {
        ColourGradient gr (c.withAlpha (alpha), x, y, c.withAlpha (0.0f), x + r, y, true);
        g.setGradientFill (gr);
        g.fillRect (area);
    }

    void tide (Graphics& g, Rng& R, const Pal& P, int n = 4)
    {
        for (int i = 0; i < n; ++i)
        {
            const double A1 = 20 + R() * 90, f1 = 0.5 + R() * 2.5, ph = R() * 6, y0 = N * (0.15 + 0.7 * R()), A2 = R() * 25, f2 = 3 + R() * 6;
            const double x0 = R() < 0.5 ? 0.0 : R() * N * 0.4;
            const double x1 = x0 + N * (0.5 + R() * 0.6);
            g.setColour (P[(size_t) i % P.size()]);
            const float lw = (float) (3 + R() * 7);
            Path p;
            bool first = true;
            for (double x = x0; x <= std::min ((double) N, x1); x += 4)
            {
                const double y = y0 + A1 * std::sin (x / N * TAU * f1 + ph) + A2 * std::sin (x / N * TAU * f2);
                if (first) p.startNewSubPath ((float) x, (float) y); else p.lineTo ((float) x, (float) y);
                first = false;
            }
            g.strokePath (p, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }

    void stars (Graphics& g, Rng& R, const Pal& P, int n = 34)
    {
        std::vector<Point<float>> pts;
        for (int i = 0; i < n; ++i)
        {
            const double x = 20 + R() * (N - 40), y = 30 + std::round (R() * 16) * (N - 60) / 16, r = 4 + R() * 8;
            pts.push_back ({ (float) x, (float) y });
            g.setColour (P[(size_t) pick (R, P)]);
            g.fillEllipse ((float) (x - r), (float) (y - r), (float) (2 * r), (float) (2 * r));
        }
        g.setColour (P[0].withMultipliedAlpha (0.5f));
        for (int i = 0; i < 8; ++i)
        {
            const auto a = pts[(size_t) std::floor (R() * n)], b = pts[(size_t) std::floor (R() * n)];
            strokeLine (g, a.x, a.y, b.x, b.y, 1.5f);
        }
    }

    void ladder (Graphics& g, Rng& R, const Pal& P)
    {
        for (int i = 0; i < 16; ++i)
        {
            const double y = 30 + std::round (R() * 20) * (N - 60) / 20, x = R() * N * 0.8, l = 40 + R() * 260;
            g.setColour (P[(size_t) i % P.size()]);
            g.fillRect ((float) x, (float) y, (float) l, (float) (5 + R() * 9));
        }
    }

    void rain (Graphics& g, Rng& R, const Pal& P)
    {
        for (int i = 0; i < 70; ++i)
        {
            const double x = R() * N, y = R() * N, l = 20 + R() * 60;
            const double sign = R() < 0.6 ? 1 : -1;
            const double d = sign * (30 + R() * 110);
            g.setColour (P[(size_t) pick (R, P)]);
            const float lw = (float) (2 + R() * 3);
            strokeLine (g, (float) x, (float) y, (float) (x + l), (float) (y + d), lw);
        }
    }

    void bloom (Graphics& g, Rng& R, const Pal& P)
    {
        const float cx = N / 2, cy = N / 2;
        int i = 0;
        for (double r = 40; r < 300; r += 34 + R() * 20, ++i)
        {
            g.setColour (P[(size_t) i % P.size()]);
            const float lw = (float) (2 + R() * 6);
            g.drawEllipse ((float) (cx - r), (float) (cy - r), (float) (2 * r), (float) (2 * r), lw);
        }
        for (int k = 0; k < 14; ++k)
        {
            const double a = k / 14.0 * TAU + R() * 0.2;
            g.setColour (P[0]);
            strokeLine (g, cx + (float) std::cos (a) * 30, cy + (float) std::sin (a) * 30,
                        cx + (float) std::cos (a) * 310, cy + (float) std::sin (a) * 310, 1.5f);
        }
    }

    void nebula (Graphics& g, Rng& R, const Pal& P)
    {
        for (int i = 0; i < 9; ++i)
        {
            const double x = R() * N, y = N * (0.2 + 0.6 * R()), r = 60 + R() * 150;
            const auto c = P[(size_t) pick (R, P)];
            radial (g, (float) x, (float) y, (float) r, c, 0.55f, { (float) (x - r), (float) (y - r), (float) (2 * r), (float) (2 * r) });
        }
        tide (g, R, P, 2);
    }

    void opening (Graphics& g, Rng& R, const Pal& P)
    {
        const float x = N * 0.12f, y = N * 0.72f;
        radial (g, x + 140, y, 190, P[3], 0.35f, { 0, y - 200, N, 400 });
        tide (g, R, { P[1], P[2], P[0] }, 3);
        stars (g, R, { P[0], P[2], P[5] }, 18);
    }
}

void generate (Image& layer, const String& id, int seed, bool day)
{
    layer.clear (layer.getBounds());
    Graphics g (layer);
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    Rng R { seed };
    const auto& P = inkPalette (day);
    if (id == "tide") tide (g, R, P);
    else if (id == "stars") stars (g, R, P);
    else if (id == "ladder") ladder (g, R, P);
    else if (id == "rain") rain (g, R, P);
    else if (id == "bloom") bloom (g, R, P);
    else if (id == "nebula") nebula (g, R, P);
    else opening (g, R, P);
}

} // namespace sonicpen
