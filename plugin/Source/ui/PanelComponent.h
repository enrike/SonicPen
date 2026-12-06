// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — right side panel: PLAY THE IMAGE, SOUND SOURCE, PITCH, READING THE IMAGE, SPACE, SETTINGS (sessions)
#pragma once

#include "../Model.h"
#include "Widgets.h"
#include "ConfirmButton.h"
#include "ReselectComboBox.h"

namespace sonicpen
{

class PanelContent : public juce::Component, private Model::Listener
{
public:
    PanelContent (Model&, juce::AudioProcessorValueTreeState&);
    ~PanelContent() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    int layout (int width, bool apply);   // returns the height needed
    void tick();                          // 15 Hz: values changed by the host

    std::function<void()> onSaveSession, onImportSession, onHeightChanged;

    struct SliderRow
    {
        juce::Label name, value;
        juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
        std::function<juce::String (double)> format;
        juce::String paramId;
    };

    ReselectComboBox sessionBox;   // public for the tests
    ConfirmButton newSessBtn { "new session", BtnStyle::Small }, resetBtn { "reset to default", BtnStyle::SmallDanger };

private:
    void settingsChanged() override { syncChoices(); }
    void sessionsChanged() override { rebuildSessions(); }
    void syncChoices();
    void rebuildSessions();
    SliderRow& addSlider (const char* id, const juce::String& name, std::function<juce::String (double)> fmt);
    juce::ComboBox& addCombo (juce::ComboBox& box, const char* id);

    Model& model;
    juce::AudioProcessorValueTreeState& apvts;
    juce::OwnedArray<SliderRow> sliders;
    SliderRow *dur = nullptr, *tone = nullptr, *glide = nullptr, *shimmer = nullptr, *ring = nullptr, *bright = nullptr,
              *low = nullptr, *oct = nullptr, *th = nullptr, *curve = nullptr, *lp = nullptr, *echo = nullptr, *verb = nullptr;
    Segmented mode { { "All at once", "Across", "Down" } }, src { { "Lines", "Spectral", "Breath", "Pluck" } }, read { { "Ink", "Light", "Dark" } };
    juce::Label modeNote, srcNote, readNote, gridLbl { {}, "Frequency grid" }, scaleLbl { {}, "Scale" }, keyLbl { {}, "Key" };
    juce::ComboBox grid, scale, key;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttach;
    juce::ToggleButton colSpace { "Colour places sound in space" }, colTimbre { "Vivid colour adds grain and reed" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> colSpaceAttach, colTimbreAttach;
    juce::Rectangle<int> hueBar;

    juce::Label sessionLbl { {}, "Session" };
    juce::TextButton removeSessBtn { juce::String::fromUTF8 ("\xc3\x97") }, saveSessBtn { "Save" }, importSessBtn { "Import" };

    struct Card { juce::String title; juce::Rectangle<int> r; };
    std::vector<Card> cards;
    int lastSrc = -1, lastMode = -1, lastHeight = 0;
};

class PanelComponent : public juce::Component
{
public:
    PanelComponent (Model&, juce::AudioProcessorValueTreeState&);
    void resized() override;
    void paint (juce::Graphics& g) override;
    PanelContent content;
private:
    juce::Viewport viewport;
};

} // namespace sonicpen
