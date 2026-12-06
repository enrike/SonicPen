// SPDX-License-Identifier: GPL-3.0-or-later
#include "ToolBars.h"

namespace sonicpen
{
using namespace juce;

static constexpr int ROW_H = 30, GAP = 6, SEP = 14;

// Lays out items left to right, wrapping onto new rows. A width of 0 in `items` marks a separator.
static int flow (const std::vector<std::pair<Component*, int>>& items, int width, std::vector<int>* seps, bool apply)
{
    int x = 0, y = 0;
    if (seps != nullptr) seps->clear();
    for (auto& [c, w] : items)
    {
        if (c == nullptr)
        {
            if (x == 0) continue;
            if (seps != nullptr && apply) seps->push_back (y * 65536 + x + SEP / 2 - GAP / 2);
            x += SEP - GAP;
            continue;
        }
        if (! c->isVisible()) continue;
        if (x > 0 && x + w > width) { x = 0; y += ROW_H + GAP; }
        if (apply) c->setBounds (x, y + (ROW_H - std::min (ROW_H, c->getProperties().getWithDefault ("h", ROW_H).operator int())) / 2,
                                 w, std::min (ROW_H, (int) c->getProperties().getWithDefault ("h", ROW_H)));
        x += w + GAP;
    }
    return y + ROW_H;
}

static void paintSeps (Graphics& g, const std::vector<int>& seps)
{
    g.setColour (Pal::border);
    for (int s : seps) g.fillRect ((s % 65536), (s / 65536) + 5, 1, ROW_H - 10);
}

// ---------------------------------------------------------------- ToolRow
ToolRow::ToolRow (Model& m) : model (m)
{
    const std::pair<Icon, const char*> defs[] = {
        { Icon::Pen, "Pen (P), pressure sensitive" }, { Icon::Brush, "Soft brush (B), good for spectral clouds" },
        { Icon::Spray, "Spray (S), grains of sound" }, { Icon::Line, "Straight line (L), a glissando" },
        { Icon::Eraser, "Eraser (E)" }, { Icon::Scrub, "Scrub (C): drag over the score to play it by hand" } };
    for (int i = 0; i < 6; ++i)
    {
        auto* b = tools.add (new IconButton (defs[i].first, defs[i].second));
        b->onClick = [this, i] { model.setTool ((Tool) i); };
        addAndMakeVisible (b);
    }
    for (auto c : swatches())
    {
        auto* s = inks.add (new SwatchButton (c));
        s->getProperties().set ("h", 24);
        s->onClick = [this, s] { model.setColour (s->getColour()); };
        addAndMakeVisible (s);
    }
    anyColour.setTooltip ("Any colour");
    anyColour.getProperties().set ("h", 24);
    anyColour.onClick = [this] { pickColour(); };
    addAndMakeVisible (anyColour);
    sizeLabel.setFont (uiFont (11.0f));
    sizeLabel.setColour (Label::textColourId, Pal::text2);
    sizeValue.setFont (monoFont (10.0f));
    sizeValue.setColour (Label::textColourId, Pal::muted);
    sizeSlider.setRange (1, 80, 1);
    sizeSlider.setTooltip ("Brush size");
    sizeSlider.onValueChange = [this] { model.setSize ((float) sizeSlider.getValue()); };
    mirrorBtn.setTooltip ("Mirror strokes left to right, so the score answers itself in retrograde");
    mirrorBtn.onClick = [this] { model.setMirror (mirrorBtn.getToggleState()); };
    undoBtn.onClick = [this] { model.undo(); };
    clearBtn.onClick = [this] { model.clearDrawing(); };
    for (Component* c : { (Component*) &sizeLabel, (Component*) &sizeSlider, (Component*) &sizeValue, (Component*) &mirrorBtn,
                          (Component*) &undoBtn, (Component*) &clearBtn })
        addAndMakeVisible (c);
    model.addListener (this);
    sync();
}

ToolRow::~ToolRow() { model.removeListener (this); }

void ToolRow::sync()
{
    for (int i = 0; i < tools.size(); ++i) tools[i]->setSelected ((int) model.tool == i);
    bool known = false;
    for (auto* s : inks) { const bool on = s->getColour() == model.colour; s->setSelected (on); known |= on; }
    anyColour.setColour (model.colour);
    anyColour.setSelected (! known);
    sizeSlider.setValue (model.size, dontSendNotification);
    sizeValue.setText (String ((int) model.size), dontSendNotification);
    mirrorBtn.setToggleState (model.mirror, dontSendNotification);
}

void ToolRow::pickColour()
{
    struct Picker : ColourSelector, ChangeListener
    {
        Model& m;
        explicit Picker (Model& x) : ColourSelector (showColourspace | showSliders | showColourAtTop), m (x) { addChangeListener (this); }
        ~Picker() override { removeChangeListener (this); }
        void changeListenerCallback (ChangeBroadcaster*) override { m.setColour (getCurrentColour().withAlpha (1.0f)); }
    };
    auto sel = std::make_unique<Picker> (model);
    sel->setCurrentColour (model.colour, dontSendNotification);
    sel->setSize (260, 300);
    CallOutBox::launchAsynchronously (std::move (sel), anyColour.getScreenBounds(), nullptr);
}



static std::vector<std::pair<Component*, int>> toolItems (const OwnedArray<IconButton>& tools, const OwnedArray<SwatchButton>& inks,
                                                          Component& any, Component& sl, Component& ss, Component& sv, Component& mi,
                                                          Component& un, Component& cl)
{
    std::vector<std::pair<Component*, int>> v;
    for (auto* t : tools) v.push_back ({ t, ROW_H });
    v.push_back ({ nullptr, 0 });
    for (auto* s : inks) v.push_back ({ s, 24 });
    v.push_back ({ &any, 24 });
    v.push_back ({ nullptr, 0 });
    v.push_back ({ &sl, 26 });
    v.push_back ({ &ss, 90 });
    v.push_back ({ &sv, 22 });
    v.push_back ({ &mi, 70 });
    v.push_back ({ nullptr, 0 });
    v.push_back ({ &un, ROW_H });
    v.push_back ({ &cl, ROW_H });
    return v;
}

int ToolRow::preferredHeight (int width) const
{
    auto& self = const_cast<ToolRow&> (*this);
    return flow (toolItems (tools, inks, self.anyColour, self.sizeLabel, self.sizeSlider, self.sizeValue, self.mirrorBtn, self.undoBtn, self.clearBtn),
                 width, nullptr, false);
}

void ToolRow::resized()
{
    flow (toolItems (tools, inks, anyColour, sizeLabel, sizeSlider, sizeValue, mirrorBtn, undoBtn, clearBtn), getWidth(), &seps, true);
}

void ToolRow::paint (Graphics& g) { paintSeps (g, seps); }

// ---------------------------------------------------------------- ImageRow
ImageRow::ImageRow (Model& m) : model (m)
{
    loadBtn.setTooltip ("Load a picture (PNG, JPEG, GIF) under the drawing; you can also drop it on the window");
    loadBtn.onClick = [this] { if (onLoadImage) onLoadImage(); };
    removeBtn.setTooltip ("Remove the picture (the drawing stays)");
    removeBtn.onClick = [this] { model.removeImage(); };
    fit.setTooltip ("Fit the whole picture in the square, or fill the square with it");
    fit.onChange = [this] (int i) { model.setFitCover (i == 1); };
    paper.setTooltip ("Paper colour: what counts as empty when reading Ink");
    paper.onChange = [this] (int i) { model.setDayPaper (i == 1); };
    retroBtn.setTooltip ("Flip left to right: the music plays backwards");
    retroBtn.onClick = [this] { model.retrograde(); };
    invBtn.setTooltip ("Flip top to bottom: high becomes low");
    invBtn.onClick = [this] { model.inversion(); };
    rotBtn.setTooltip ("Turn the score a quarter");
    rotBtn.onClick = [this] { model.rotate(); };
    staffBtn.setTooltip ("Staff lines: the notes of the scale and the beats (G)");
    staffBtn.onClick = [this] { model.setGuides (staffBtn.getToggleState()); };
    setBtnStyle (surpriseBtn, BtnStyle::Dark);
    surpriseBtn.setTooltip ("A generated score with a random scale, key and sound (undo restores your drawing)");
    surpriseBtn.onClick = [this] { model.surprise(); };
    saveBtn.setTooltip ("Save the score as a PNG image");
    saveBtn.onClick = [this] { if (onSaveImage) onSaveImage(); };
    fit.getProperties().set ("h", 26);
    paper.getProperties().set ("h", 26);
    for (Component* c : { (Component*) &loadBtn, (Component*) &removeBtn, (Component*) &fit, (Component*) &paper, (Component*) &retroBtn,
                          (Component*) &invBtn, (Component*) &rotBtn, (Component*) &staffBtn, (Component*) &surpriseBtn, (Component*) &saveBtn })
        addAndMakeVisible (c);
    model.addListener (this);
    sync();
}

ImageRow::~ImageRow() { model.removeListener (this); }

void ImageRow::sync()
{
    if (removeBtn.isVisible() != model.hasImage) { removeBtn.setVisible (model.hasImage); resized(); }
    fit.setSelected (model.fitCover ? 1 : 0);
    paper.setSelected (model.dayPaper ? 1 : 0);
    staffBtn.setToggleState (model.guides, dontSendNotification);
}

std::vector<std::pair<Component*, int>> ImageRow::items() const
{
    auto* self = const_cast<ImageRow*> (this);
    return { { &self->loadBtn, 84 }, { &self->removeBtn, 98 }, { &self->fit, 84 }, { &self->paper, 92 }, { nullptr, 0 },
             { &self->retroBtn, 84 }, { &self->invBtn, 76 }, { &self->rotBtn, 60 }, { &self->staffBtn, 92 }, { nullptr, 0 },
             { &self->surpriseBtn, 92 }, { &self->saveBtn, 84 } };
}

int ImageRow::preferredHeight (int width) const { return flow (items(), width, nullptr, false); }
void ImageRow::resized() { flow (items(), getWidth(), &seps, true); }
void ImageRow::paint (Graphics& g) { paintSeps (g, seps); }

} // namespace sonicpen
