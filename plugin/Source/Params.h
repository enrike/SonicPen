// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — the automatable parameters (one table for the processor, the panel and the sessions)
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace sonicpen
{

struct ParamDef
{
    const char* id;
    const char* name;
    enum Kind { Float, Int, Bool, Choice } kind;
    float min, max, def, step;
    const char* choices;   // Choice: items separated by '|'
};

inline const ParamDef PARAMS[] = {
    { "masterVolume", "Master Volume",   ParamDef::Float,  -60.0f, 6.0f,  -1.0f, 0.1f, nullptr },
    { "mode",         "Play Mode",       ParamDef::Choice, 0, 2, 1, 1, "All at once|Across|Down" },
    { "dur",          "Scan Time",       ParamDef::Float,  1.0f, 40.0f, 12.0f, 0.5f, nullptr },
    { "loop",         "Loop",            ParamDef::Bool,   0, 1, 1, 1, nullptr },
    { "src",          "Sound Source",    ParamDef::Choice, 0, 3, 0, 1, "Lines|Spectral|Breath|Pluck" },
    { "tone",         "Tone",            ParamDef::Float,  0, 1, 0.15f, 0.01f, nullptr },
    { "glide",        "Glide",           ParamDef::Float,  0, 1, 0.35f, 0.01f, nullptr },
    { "shimmer",      "Shimmer",         ParamDef::Float,  0, 1, 0.2f, 0.01f, nullptr },
    { "ring",         "Ring Time",       ParamDef::Float,  0, 1, 0.55f, 0.01f, nullptr },
    { "bright",       "Pick Brightness", ParamDef::Float,  0, 1, 0.55f, 0.01f, nullptr },
    { "scale",        "Scale",           ParamDef::Choice, 0, 9, 7, 1,
      "Free, no snapping|Chromatic|Major|Minor|Dorian|Lydian|Pentatonic|Minor pentatonic|Hirajoshi|Whole tone" },
    { "root",         "Key",             ParamDef::Choice, 0, 11, 9, 1, "C|C#|D|Eb|E|F|F#|G|Ab|A|Bb|B" },
    { "low",          "Lowest Note",     ParamDef::Int,    24, 72, 45, 1, nullptr },
    { "oct",          "Range",           ParamDef::Int,    1, 8, 4, 1, nullptr },
    { "grid",         "Frequency Grid",  ParamDef::Choice, 0, 2, 1, 1,
      "Continuous, 128 bands|Snap rows to the scale|Harmonic series of the lowest note" },
    { "read",         "Reading",         ParamDef::Choice, 0, 2, 0, 1, "Ink|Light|Dark" },
    { "th",           "Ignore Faint Marks", ParamDef::Float, 0, 0.9f, 0.08f, 0.01f, nullptr },
    { "curve",        "Contrast",        ParamDef::Float,  0.3f, 3.0f, 1.0f, 0.05f, nullptr },
    { "colSpace",     "Colour Space",    ParamDef::Bool,   0, 1, 1, 1, nullptr },
    { "colTimbre",    "Colour Timbre",   ParamDef::Bool,   0, 1, 1, 1, nullptr },
    { "lp",           "Tone Filter",     ParamDef::Float,  0, 1, 0.85f, 0.01f, nullptr },
    { "echo",         "Echo",            ParamDef::Float,  0, 1, 0.25f, 0.01f, nullptr },
    { "verb",         "Reverb",          ParamDef::Float,  0, 1, 0.35f, 0.01f, nullptr },
};

// parameters that change how the picture is read (a new score is built when they change)
inline bool affectsScore (const juce::String& id)
{
    for (auto* s : { "mode", "scale", "root", "low", "oct", "grid", "read", "th", "curve", "colSpace", "colTimbre" })
        if (id == s) return true;
    return false;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& d : PARAMS)
    {
        const juce::ParameterID pid { d.id, 1 };
        switch (d.kind)
        {
            case ParamDef::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (pid, d.name, d.def > 0.5f)); break;
            case ParamDef::Int:
                layout.add (std::make_unique<juce::AudioParameterInt> (pid, d.name, (int) d.min, (int) d.max, (int) d.def)); break;
            case ParamDef::Choice:
                layout.add (std::make_unique<juce::AudioParameterChoice> (pid, d.name,
                                juce::StringArray::fromTokens (d.choices, "|", ""), (int) d.def)); break;
            case ParamDef::Float: default:
                layout.add (std::make_unique<juce::AudioParameterFloat> (pid, d.name,
                                juce::NormalisableRange<float> (d.min, d.max, d.step), d.def)); break;
        }
    }
    return layout;
}

inline const ParamDef* findParam (const juce::String& id)
{
    for (const auto& d : PARAMS) if (id == d.id) return &d;
    return nullptr;
}

} // namespace sonicpen
