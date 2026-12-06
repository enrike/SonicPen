// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — reading the picture: the 256x256 analysis image -> ScoreData (the web version's analyse() + build()).
// Message thread (or any non-audio thread): allocates.
#pragma once

#include <juce_graphics/juce_graphics.h>
#include "dsp/SonicEngine.h"

namespace sonicpen
{

constexpr int CANVAS = 640;   // drawing and image layers
constexpr int ANA = 256;      // analysis resolution

enum class Mode { All = 0, Across = 1, Down = 2 };
enum class Grid { Continuous = 0, Scale = 1, Harmonic = 2 };
enum class Read { Ink = 0, Light = 1, Dark = 2 };

struct ScaleDef { const char* id; const char* name; std::vector<int> steps; };   // empty = free
const std::vector<ScaleDef>& scales();
juce::String noteName (int midi);          // e.g. A3
juce::String pitchClassName (int pc);       // e.g. A
inline double mtof (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

struct ReadSettings
{
    Mode mode = Mode::Across;
    int scale = 7;          // index in scales() (minor pentatonic)
    int root = 9;           // A
    int low = 45;           // lowest MIDI note
    int oct = 4;            // range in octaves
    Grid grid = Grid::Scale;
    Read read = Read::Ink;
    float th = 0.08f, curve = 1.0f;
    bool colSpace = true, colTimbre = true;
    juce::Colour paper { 0xff0d0e10 };
    bool hasImage = false;  // reference colour = the image's median instead of the paper
};

bool inScale (int midi, const ReadSettings& s);
double posToFreq (double pos, const ReadSettings& s);   // 0..1 along the pitch axis -> Hz

// Per-pixel reading (amplitude, pan, timbre), ANA*ANA each
struct Reading
{
    std::vector<float> a, p, t;
};

Reading readImage (const juce::Image& analysis, const ReadSettings& s);
std::unique_ptr<ScoreData> buildScore (const Reading& r, const ReadSettings& s);

} // namespace sonicpen
