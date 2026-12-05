// SPDX-License-Identifier: GPL-3.0-or-later
// SonicPen — Editor: top bar, the score with its tool rows, the side panel, Help and toasts
#pragma once

#include "PluginProcessor.h"
#include "ui/SonicLookAndFeel.h"
#include "ui/TopBar.h"
#include "ui/CanvasComponent.h"
#include "ui/ToolBars.h"
#include "ui/PanelComponent.h"
#include "ui/HelpOverlay.h"

class SonicPenEditor : public juce::AudioProcessorEditor,
                       public juce::FileDragAndDropTarget,
                       private sonicpen::Model::Listener,
                       private juce::Timer
{
public:
    explicit SonicPenEditor (SonicPenProcessor&);
    ~SonicPenEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragging = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    void openFiles (const juce::Array<juce::File>& files);
    void toggleHelp();
    bool isHelpVisible() const { return help.isVisible(); }
    juce::String currentToast() const { return toastText; }
    int panelContentHeight() { return panel.content.layout (panel.getWidth(), false); }

    sonicpen::TopBar topBar;
    sonicpen::CanvasComponent canvas;
    sonicpen::ToolRow toolRow;
    sonicpen::ImageRow imageRow;
    sonicpen::PanelComponent panel;

private:
    void timerCallback() override;
    void toast (const juce::String& s) override;
    void canvasChanged() override;
    void togglePanel();
    void chooseImage();
    void saveImage();
    void saveSession();
    void importSessions();

    SonicPenProcessor& proc;
    sonicpen::SonicLookAndFeel lnf;
    sonicpen::HelpOverlay help;
    juce::Label hint;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> stageArea;
    juce::String toastText;
    double toastUntil = 0;
    bool panelVisible = true, dragging = false, focusedOnce = false;
    bool windowMaximised = false;
    juce::Rectangle<int> windowRestoreBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SonicPenEditor)
};
