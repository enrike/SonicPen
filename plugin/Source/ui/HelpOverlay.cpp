// SPDX-License-Identifier: GPL-3.0-or-later
#include "HelpOverlay.h"

namespace sonicpen
{
using namespace juce;

const char* const HELP_TEXT = R"(THE IDEA
SonicPen is a graphic-score synthesizer: draw on the square, or drop a picture on it, and listen to it. Like the scratched glass plates of a photo-optical synthesizer, the picture is the score: where a mark is sets its pitch, how strong it is sets its loudness and its colour can place it in space.

GET STARTED
- A generated score is loaded. Press Play (or Space) to hear it.
- Draw over it with the pen, drop your own picture on the square (or Load image), or press Surprise me.
- The drawing stays separate from the picture: Remove image keeps what you drew.

PLAY THE IMAGE
- Across: a playhead sweeps from left to right in the Scan time. Height is pitch, high at the top.
- Down: the playhead falls from top to bottom. Pitch runs from low on the left to high on the right.
- All at once: the whole picture sounds as one sustained chord; rows with more ink are louder. The Cycle time paces the shimmer and the strums.
- Loop (top bar) starts again at the end. Start goes back to the beginning.
- Scrub tool: drag over the score to play it by hand, at your own speed and in any direction.

SOUND SOURCE
- Lines: every drawn line becomes a gliding oscillator; a thick stroke is one voice, up to eight sing at once. Tone goes from pure to reedy; Glide sets how slowly the voices slide between pitches.
- Spectral: the picture is read as a spectrogram, each row a frequency and brightness its loudness. Frequency grid: 128 continuous bands, the notes of the scale, or the harmonic series of the lowest note. Shimmer makes the bands breathe.
- Breath: like Spectral, but every band is filtered noise, for washes, wind and texture.
- Pluck: each new mark is plucked like a string; dots and short dashes become a score of notes. Ring time and Pick brightness shape the strings, which ring on after you stop.

PITCH
- Scale and Key snap the notes (Free: no snapping). Lowest note is the bottom of the square and Range how many octaves it spans.
- Staff lines (G) show the notes of the scale (the key note is labelled) and the beats.

READING THE IMAGE
- Ink: anything that differs from the paper is loud, whatever its colour (with a picture, its most common colour counts as the paper). Light: bright pixels are loud. Dark: dark pixels are loud, like pencil on paper.
- Ignore faint marks silences what is weaker than the threshold; Contrast makes the reading softer or harder.
- Colour places sound in space: warm colours to the left, grey in the centre, cool colours to the right. Vivid colour adds grain and reed to the sound.
- Paper (Night / Day) is the colour of the empty square.

DRAWING
- Tools: Pen (P, pressure sensitive with a tablet), Soft brush (B) for spectral clouds, Spray (S) for grains of sound, Straight line (L) for a glissando, Eraser (E), Scrub (C).
- Pick an ink or any colour, and the Size. Mirror copies every stroke left to right, so the score answers itself in retrograde.
- Undo (Ctrl/Cmd+Z) remembers the last 20 changes. Clear empties the drawing (undo brings it back).
- Retrograde flips the score left to right (it plays backwards), Inversion top to bottom (high becomes low), Rotate turns it a quarter.
- Fit / Fill places the picture whole or filling the square. Save image writes the score as a PNG.
- Surprise me draws a generated score with a random scale, key and sound.

SPACE
- Tone filter, an echo timed to the score, and reverb. The master Vol is in the top bar.

SETTINGS & TOP BAR
- Session: Save writes everything to a .json file (named sonicpen-<picture>-<date>.json): the settings, the drawing and the picture, which are stored inside the file. Saved and imported sessions go to the menu next to it (it is kept when you close SonicPen). Pick one to load it; pick the current one again to go back to how it was saved. Import accepts several files: they are all added and the first one is loaded. Sessions of other apps are refused. You can also drop .json files on the window.
- The x next to the menu removes the selected session from it (the file is not deleted).
- new session (click twice) starts again with empty paper and the default settings; reset to default (click twice) puts every setting back and keeps the drawing and the picture. Switching sessions never starts or stops playback.
- Top bar: Play / Stop, Start, Loop, the time and the output trace; the engine badge, L/R meters in dBFS with peak values (red above 0 dB, click to reset); master Vol; Rec WAV records the master output (24-bit stereo) to Music/SonicPen until you press Stop Rec.
- MIDI: any note plays the score from the start; CC 120 / 123 stops it.
- Standalone app: Options only has the audio and MIDI settings; use Session to save and load.

SHORTCUTS
Space ................ Play / stop
Ctrl/Cmd + Z ......... Undo
P B S L E C .......... Pen, Brush, Spray, Line, Eraser, Scrub
G .................... Staff lines on / off
H / ? ................ This help
Esc .................. Close this help / stop everything

SonicPen is made by www.ixi-audio.net. It is free software under the GNU GPL v3 or later.)";

HelpOverlay::HelpOverlay()
{
    body.setMultiLine (true, true);
    body.setReadOnly (true);
    body.setScrollbarsShown (true);
    body.setCaretVisible (false);
    body.setFont (uiFont (12.5f));
    body.setColour (TextEditor::backgroundColourId, Colours::white);
    body.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    body.setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
    body.setColour (TextEditor::textColourId, Pal::text2);
    body.setText (String::fromUTF8 (HELP_TEXT), false);
    addAndMakeVisible (body);
    setBtnStyle (closeBtn, BtnStyle::Dark);
    closeBtn.onClick = [this] { setVisible (false); };
    addAndMakeVisible (closeBtn);
}

void HelpOverlay::paint (Graphics& g)
{
    g.fillAll (Colour (0xff0f172a).withAlpha (0.45f));
    g.setColour (Colours::white); g.fillRoundedRectangle (panel.toFloat(), 8.0f);
    g.setColour (Pal::dark); g.drawRoundedRectangle (panel.toFloat().reduced (0.5f), 8.0f, 1.0f);
    g.setColour (Pal::darker); g.setFont (uiFont (15.0f, true));
    g.drawText ("SonicPen", panel.getX() + 16, panel.getY() + 10, 80, 22, Justification::centredLeft);
    g.setColour (Pal::muted); g.setFont (uiFont (11.0f));
    g.drawText ("quick help", panel.getX() + 96, panel.getY() + 10, 100, 22, Justification::centredLeft);
    g.setFont (monoFont (9.0f));
    g.drawText ("Esc to close", panel.getRight() - 116, panel.getY() + 10, 100, 22, Justification::centredRight);
    g.setColour (Pal::borderLt);
    g.fillRect (panel.getX(), panel.getY() + 40, panel.getWidth(), 1);
    g.fillRect (panel.getX(), panel.getBottom() - 48, panel.getWidth(), 1);
}

void HelpOverlay::resized()
{
    panel = getLocalBounds().reduced (16).withSizeKeepingCentre (std::min (660, getWidth() - 32), std::min (760, (int) (getHeight() * 0.88)));
    body.setBounds (panel.getX() + 12, panel.getY() + 44, panel.getWidth() - 24, panel.getHeight() - 96);
    closeBtn.setBounds (panel.getRight() - 16 - 70, panel.getBottom() - 38, 70, 28);
}

} // namespace sonicpen
