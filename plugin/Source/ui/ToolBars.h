// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — the tool rows above and below the score
#pragma once

#include "../Model.h"
#include "Widgets.h"

namespace sonicpen
{

// Above the score: tools, inks, size, mirror, undo, clear
class ToolRow : public juce::Component, private Model::Listener
{
public:
    explicit ToolRow (Model&);
    ~ToolRow() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    int preferredHeight (int width) const;

private:
    void settingsChanged() override { sync(); }
    void sync();
    void pickColour();

    Model& model;
    juce::OwnedArray<IconButton> tools;
    juce::OwnedArray<SwatchButton> inks;
    SwatchButton anyColour { juce::Colours::white };
    juce::Label sizeLabel { {}, "Size" }, sizeValue;
    juce::Slider sizeSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::ToggleButton mirrorBtn { "Mirror" };
    IconButton undoBtn { Icon::Undo, "Undo (Ctrl/Cmd+Z)" }, clearBtn { Icon::Clear, "Clear the drawing (undo brings it back)" };
    std::vector<int> seps;   // x of the separators
};

// Below the score: image, fit, paper, transformations, staff lines, Surprise me, save
class ImageRow : public juce::Component, private Model::Listener
{
public:
    explicit ImageRow (Model&);
    ~ImageRow() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    int preferredHeight (int width) const;
    std::function<void()> onLoadImage, onSaveImage;

private:
    void settingsChanged() override { sync(); }
    void canvasChanged() override { sync(); }
    void sync();
    std::vector<std::pair<juce::Component*, int>> items() const;

    Model& model;
    juce::TextButton loadBtn { "Load image" }, removeBtn { "Remove image" }, retroBtn { "Retrograde" }, invBtn { "Inversion" },
                     rotBtn { "Rotate" }, surpriseBtn { "Surprise me" }, saveBtn { "Save image" };
    Segmented fit { { "Fit", "Fill" } }, paper { { "Night", "Day" } };
    juce::ToggleButton staffBtn { "Staff lines" };
    std::vector<int> seps;
};

} // namespace sonicpen
