// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — generative scores (Surprise me and the opening score). Same seeds give the same drawings as the web version.
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace sonicpen
{

struct Generator { const char* id; const char* name; };
const std::vector<Generator>& generators();        // the ones Surprise me picks from (not "opening")
const std::vector<juce::Colour>& inkPalette (bool day);

// Draws generator `id` with `seed` onto `layer` (CANVAS x CANVAS, cleared first)
void generate (juce::Image& layer, const juce::String& id, int seed, bool day);

} // namespace sonicpen
