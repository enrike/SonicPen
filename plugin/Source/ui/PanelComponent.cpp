// SPDX-License-Identifier: GPL-3.0-or-later
#include "PanelComponent.h"
#include "../Params.h"

namespace sonicpen
{
using namespace juce;

static const char* SRC_NOTES[] = {
    "Every drawn line becomes a gliding oscillator. A thick stroke is one voice; up to eight sing at once.",
    "The image is read as a spectrogram: each row is a frequency and brightness is loudness.",
    "Like Spectral, but every band is breath: filtered noise for washes, wind and texture.",
    "Each new mark is plucked like a string. Dots and short dashes become a score of notes." };
static const char* MODE_NOTES[] = {
    "The whole image sounds as one sustained chord. Rows with more ink are louder.",
    "A playhead sweeps from left to right. Height is pitch, high at the top.",
    "A playhead falls from top to bottom. Pitch runs low on the left to high on the right." };
static const char* READ_NOTES[] = {
    "Anything that differs from the paper is loud, whatever its colour.",
    "Bright pixels are loud and dark ones are silent, like a spectrogram.",
    "Dark pixels are loud, like pencil on paper." };

static void styleLabel (Label& l, float size, Colour c, bool mono = false)
{
    l.setFont (mono ? monoFont (size) : uiFont (size));
    l.setColour (Label::textColourId, c);
    l.setBorderSize ({ 0, 0, 0, 0 });
}

static String pct (double v) { return String (roundToInt (v * 100)) + "%"; }

PanelContent::PanelContent (Model& m, AudioProcessorValueTreeState& s) : model (m), apvts (s)
{
    // PLAY THE IMAGE
    mode.setTooltip ("How the picture is played");
    mode.onChange = [this] (int i) { model.setParam ("mode", (float) i); };
    addAndMakeVisible (mode);
    for (auto* n : { &modeNote, &srcNote, &readNote })
    {
        styleLabel (*n, 11, Pal::muted);
        n->setJustificationType (Justification::topLeft);
        n->setMinimumHorizontalScale (1.0f);
        addAndMakeVisible (*n);
    }
    dur = &addSlider ("dur", "Scan time", [] (double v) { return String (v, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " s"; });

    // SOUND SOURCE
    src.setTooltip ("What the marks sound like");
    src.onChange = [this] (int i) { model.setParam ("src", (float) i); };
    addAndMakeVisible (src);
    tone = &addSlider ("tone", "Tone, pure to reedy", pct);
    glide = &addSlider ("glide", "Glide between pitches", pct);
    styleLabel (gridLbl, 11, Pal::text2);
    addAndMakeVisible (gridLbl);
    addCombo (grid, "grid");
    shimmer = &addSlider ("shimmer", "Shimmer", pct);
    ring = &addSlider ("ring", "Ring time", [] (double v) { return String (0.25 + v * v * 7, 1) + " s"; });
    bright = &addSlider ("bright", "Pick brightness", pct);

    // PITCH
    for (auto* l : { &scaleLbl, &keyLbl }) { styleLabel (*l, 11, Pal::text2); addAndMakeVisible (*l); }
    addCombo (scale, "scale");
    addCombo (key, "root");
    low = &addSlider ("low", "Lowest note", [] (double v) { return noteName ((int) v) + String::fromUTF8 (" \xc2\xb7 ") + String (roundToInt (mtof (v))) + " Hz"; });
    oct = &addSlider ("oct", "Range", [this] (double v)
    {
        const int o = (int) v;
        return String (o) + (o > 1 ? " octaves" : " octave") + String::fromUTF8 (" \xc2\xb7 to ") + noteName ((int) model.param ("low") + 12 * o);
    });

    // READING THE IMAGE
    read.setTooltip ("What is loud");
    read.onChange = [this] (int i) { model.setParam ("read", (float) i); };
    addAndMakeVisible (read);
    th = &addSlider ("th", "Ignore faint marks", pct);
    curve = &addSlider ("curve", "Contrast", [] (double v)
    {
        return v < 0.9 ? "soft " + String (v, 2) : v > 1.1 ? "hard " + String (v, 2) : String ("even");
    });
    colSpace.setTooltip ("Warm colours sound on the left, grey in the centre, cool colours on the right");
    colTimbre.setTooltip ("Saturated colour makes the sound grainier and reedier");
    addAndMakeVisible (colSpace);
    addAndMakeVisible (colTimbre);
    colSpaceAttach = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (apvts, "colSpace", colSpace);
    colTimbreAttach = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (apvts, "colTimbre", colTimbre);

    // SPACE
    lp = &addSlider ("lp", "Tone filter", [] (double v) { return String (roundToInt (300 * std::pow (2.0, v * 6))) + " Hz"; });
    echo = &addSlider ("echo", "Echo, timed to the score", pct);
    verb = &addSlider ("verb", "Reverb", pct);

    // SETTINGS (same layout and wording as Slicer and Lauki, guide §5)
    styleLabel (sessionLbl, 11, Pal::text2);
    sessionLbl.setTooltip ("Everything: settings, the drawing and the picture");
    addAndMakeVisible (sessionLbl);
    sessionBox.setTextWhenNothingSelected ("No sessions");
    sessionBox.setTextWhenNoChoicesAvailable ("No sessions");
    sessionBox.setTooltip ("Pick a session to load it (pick the current one again to go back to how it was saved)");
    sessionBox.onChange = [this]
    {
        removeSessBtn.setEnabled (sessionBox.getSelectedItemIndex() >= 0);
        if (sessionBox.getSelectedId() > 0) model.applySession (sessionBox.getSelectedId() - 1);
    };
    sessionBox.onReselect = sessionBox.onChange;
    addAndMakeVisible (sessionBox);
    setBtnStyle (removeSessBtn, BtnStyle::SmallDanger);
    removeSessBtn.setTooltip ("Remove the selected session from the list (its file is not deleted)");
    removeSessBtn.onClick = [this] { model.removeSession (sessionBox.getSelectedId() - 1); };
    setBtnStyle (saveSessBtn, BtnStyle::SmallDark);
    saveSessBtn.setTooltip ("Save the session (settings, the drawing and the picture) to a JSON file");
    saveSessBtn.onClick = [this] { if (onSaveSession) onSaveSession(); };
    setBtnStyle (importSessBtn, BtnStyle::Small);
    importSessBtn.setTooltip ("Import SonicPen JSON session(s): select one or several files");
    importSessBtn.onClick = [this] { if (onImportSession) onImportSession(); };
    newSessBtn.setTooltip ("Start from scratch: empty paper and the default settings (the session list is kept)");
    newSessBtn.onConfirm = [this] { model.newSession(); };
    resetBtn.setTooltip ("Back to the default settings (keeps the drawing, the picture and the session list)");
    resetBtn.onConfirm = [this] { model.resetToDefault(); };
    for (Component* c : { (Component*) &removeSessBtn, (Component*) &saveSessBtn, (Component*) &importSessBtn, (Component*) &newSessBtn, (Component*) &resetBtn })
        addAndMakeVisible (c);

    model.addListener (this);
    syncChoices();
    rebuildSessions();
}

PanelContent::~PanelContent() { model.removeListener (this); }

PanelContent::SliderRow& PanelContent::addSlider (const char* id, const String& name, std::function<String (double)> fmt)
{
    auto* r = sliders.add (new SliderRow());
    r->paramId = id;
    r->name.setText (name, dontSendNotification);
    styleLabel (r->name, 11, Pal::text2);
    styleLabel (r->value, 10, Pal::muted, true);
    r->value.setJustificationType (Justification::centredRight);
    r->format = std::move (fmt);
    addAndMakeVisible (r->name);
    addAndMakeVisible (r->value);
    addAndMakeVisible (r->slider);
    r->attach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (apvts, id, r->slider);
    if (auto* d = findParam (id)) r->slider.setDoubleClickReturnValue (true, d->def);
    r->slider.onValueChange = [r] { r->value.setText (r->format (r->slider.getValue()), dontSendNotification); };
    r->slider.onValueChange();
    return *r;
}

ComboBox& PanelContent::addCombo (ComboBox& box, const char* id)
{
    if (auto* p = dynamic_cast<AudioParameterChoice*> (apvts.getParameter (id)))
        box.addItemList (p->choices, 1);
    if (String (id) == "root")   // nicer names than the parameter's ASCII ones
        for (int i = 0; i < 12; ++i) box.changeItemText (i + 1, pitchClassName (i));
    addAndMakeVisible (box);
    comboAttach.push_back (std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, id, box));
    return box;
}

void PanelContent::syncChoices()
{
    const int md = (int) model.param ("mode"), sr = (int) model.param ("src"), rd = (int) model.param ("read");
    mode.setSelected (md); src.setSelected (sr); read.setSelected (rd);
    modeNote.setText (MODE_NOTES[jlimit (0, 2, md)], dontSendNotification);
    srcNote.setText (SRC_NOTES[jlimit (0, 3, sr)], dontSendNotification);
    readNote.setText (READ_NOTES[jlimit (0, 2, rd)], dontSendNotification);
    dur->name.setText (md == 0 ? "Cycle time, for shimmer and strums" : "Scan time", dontSendNotification);
    oct->slider.onValueChange();   // "to <note>" follows the lowest note
    if (sr != lastSrc || md != lastMode)
    {
        lastSrc = sr; lastMode = md;
        resized();
        if (onHeightChanged) onHeightChanged();
    }
}

void PanelContent::tick()
{
    // the parameter listeners already call settingsChanged(); nothing else to poll
}

void PanelContent::rebuildSessions()
{
    sessionBox.clear (dontSendNotification);
    for (size_t i = 0; i < model.sessions.size(); ++i) sessionBox.addItem (model.sessions[i].name, (int) i + 1);
    sessionBox.setTextWhenNothingSelected (model.sessions.empty() ? "No sessions" : "None selected");
    if (model.activeSession >= 0) sessionBox.setSelectedId (model.activeSession + 1, dontSendNotification);
    removeSessBtn.setEnabled (sessionBox.getSelectedItemIndex() >= 0);
}

int PanelContent::layout (int W, bool apply)
{
    std::vector<Card> cs;
    int y = 8;
    const int x0 = 8, cw = W - 16, ix = x0 + 12, iw = cw - 24;
    auto place = [&] (Component& c, Rectangle<int> r) { if (apply) { c.setVisible (true); c.setBounds (r); } };
    auto hide = [&] (Component& c) { if (apply) c.setVisible (false); };
    auto sliderRow = [&] (SliderRow* r, bool show)
    {
        if (! show) { hide (r->name); hide (r->value); hide (r->slider); return; }
        place (r->name, { ix, y, iw - 110, 15 });
        place (r->value, { ix + iw - 110, y, 110, 15 });
        place (r->slider, { ix - 2, y + 13, iw + 4, 18 });
        y += 32;
    };
    auto noteRow = [&] (Label& l)
    {
        const int h = std::max (14, roundToInt (std::ceil (GlyphArrangement::getStringWidth (l.getFont(), l.getText()) * 1.05f / (float) std::max (1, iw)) * 14.0f));
        place (l, { ix, y, iw, h });
        y += h + 4;
    };
    auto card = [&] (const String& title, std::function<void()> body)
    {
        const int top = y;
        y += 25;   // title
        body();
        y += 4;
        cs.push_back ({ title, { x0, top, cw, y - top } });
        y += 6;
    };
    const int sr = jlimit (0, 3, (int) model.param ("src"));

    card ("PLAY THE IMAGE", [&]
    {
        place (mode, { ix, y, iw, 24 }); y += 28;
        noteRow (modeNote);
        sliderRow (dur, true);
    });
    card ("SOUND SOURCE", [&]
    {
        place (src, { ix, y, iw, 24 }); y += 28;
        noteRow (srcNote);
        sliderRow (tone, sr == 0);
        sliderRow (glide, sr == 0);
        if (sr == 1 || sr == 2)
        {
            place (gridLbl, { ix, y, iw, 16 }); y += 18;
            place (grid, { ix, y, iw, 24 }); y += 30;
        }
        else { hide (gridLbl); hide (grid); }
        sliderRow (shimmer, sr == 1 || sr == 2);
        sliderRow (ring, sr == 3);
        sliderRow (bright, sr == 3);
    });
    card ("PITCH", [&]
    {
        const int hw = (iw - 10) / 2;
        place (scaleLbl, { ix, y, hw, 16 });
        place (keyLbl, { ix + hw + 10, y, hw, 16 });
        y += 17;
        place (scale, { ix, y, hw, 24 });
        place (key, { ix + hw + 10, y, hw, 24 });
        y += 29;
        sliderRow (low, true);
        sliderRow (oct, true);
    });
    card ("READING THE IMAGE", [&]
    {
        place (read, { ix, y, iw, 24 }); y += 28;
        noteRow (readNote);
        sliderRow (th, true);
        sliderRow (curve, true);
        place (colSpace, { ix, y, iw, 20 }); y += 21;
        if (apply) hueBar = { ix, y, iw, 22 };
        y += 24;
        place (colTimbre, { ix, y, iw, 20 }); y += 20;
    });
    card ("SPACE", [&]
    {
        sliderRow (lp, true);
        sliderRow (echo, true);
        sliderRow (verb, true);
    });
    card ("SETTINGS", [&]
    {
        auto row = Rectangle<int> (ix, y, iw, 22);
        const int lblW = GlyphArrangement::getStringWidthInt (sessionLbl.getFont(), sessionLbl.getText()) + 2;
        place (sessionLbl, row.removeFromLeft (lblW)); row.removeFromLeft (6);
        place (importSessBtn, row.removeFromRight (50)); row.removeFromRight (6);
        place (saveSessBtn, row.removeFromRight (40)); row.removeFromRight (6);
        place (removeSessBtn, row.removeFromRight (22)); row.removeFromRight (6);
        place (sessionBox, row);
        y += 26;
        place (newSessBtn, { ix, y, 84, 20 });
        place (resetBtn, { ix + iw - 104, y, 104, 20 });
        y += 22;
    });
    if (apply) cards = cs;
    return y;
}

void PanelContent::resized()
{
    const int h = layout (getWidth(), true);
    if (h != getHeight() && getWidth() > 0) { setSize (getWidth(), h); }
    repaint();
}

void PanelContent::paint (Graphics& g)
{
    for (auto& c : cards)
    {
        g.setColour (Colours::white); g.fillRoundedRectangle (c.r.toFloat(), 4.0f);
        g.setColour (Pal::border); g.drawRoundedRectangle (c.r.toFloat().reduced (0.5f), 4.0f, 1.0f);
        g.setColour (Pal::muted);
        g.setFont (uiFont (11.0f));   // section labels are not bold (guide §3)
        g.drawText (c.title, c.r.getX() + 12, c.r.getY() + 7, c.r.getWidth() - 24, 14, Justification::centredLeft);
    }
    if (! hueBar.isEmpty() && colSpace.isVisible())
    {
        auto bar = hueBar.withHeight (8).toFloat();
        ColourGradient gr (Colour (0xffff3b30), bar.getX(), 0, Colour (0xff3fd0e0), bar.getRight(), 0, false);
        gr.addColour (0.35, Colour (0xffffc43d));
        gr.addColour (0.65, Colour (0xff7ee08a));
        g.setGradientFill (gr);
        g.fillRoundedRectangle (bar, 4.0f);
        g.setColour (Pal::muted);
        g.setFont (uiFont (10.0f));
        auto t = hueBar.withTrimmedTop (10);
        g.drawText ("warm, left", t, Justification::centredLeft);
        g.drawText ("grey, centre", t, Justification::centred);
        g.drawText ("cool, right", t, Justification::centredRight);
    }
}

// ---------------------------------------------------------------- PanelComponent
PanelComponent::PanelComponent (Model& m, AudioProcessorValueTreeState& s) : content (m, s)
{
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);
    content.onHeightChanged = [this] { resized(); };
}

void PanelComponent::resized()
{
    viewport.setBounds (getLocalBounds().withTrimmedLeft (1));
    const int w = viewport.getWidth() - (content.layout (viewport.getWidth(), false) > viewport.getHeight() ? viewport.getScrollBarThickness() : 0);
    content.setSize (w, content.layout (w, false));
}

void PanelComponent::paint (Graphics& g)
{
    g.fillAll (Pal::panel);
    g.setColour (Pal::border);
    g.fillRect (0, 0, 1, getHeight());
}

} // namespace sonicpen
