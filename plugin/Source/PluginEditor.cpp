// SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginEditor.h"

using namespace juce;
using namespace sonicpen;

static constexpr int TOP_H = 44, MIN_W = 960, MIN_H = 600;

SonicPenEditor::SonicPenEditor (SonicPenProcessor& p)
    : AudioProcessorEditor (p), topBar (p), canvas (p.model), toolRow (p.model), imageRow (p.model), panel (p.model, p.apvts), proc (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (topBar);
    addAndMakeVisible (toolRow);
    addAndMakeVisible (canvas);
    addAndMakeVisible (imageRow);
    addAndMakeVisible (panel);
    hint.setFont (uiFont (11.0f));
    hint.setColour (Label::textColourId, Pal::muted);
    hint.setJustificationType (Justification::centredLeft);
    hint.setText ("A generated sample score is loaded. Draw over it, drop your own image on the square, or press Surprise me.", dontSendNotification);
    addAndMakeVisible (hint);
    addChildComponent (help);

    topBar.onHelp = [this] { toggleHelp(); };
    topBar.onTogglePanel = [this] { togglePanel(); };
    imageRow.onLoadImage = [this] { chooseImage(); };
    imageRow.onSaveImage = [this] { saveImage(); };
    panel.content.onSaveSession = [this] { saveSession(); };
    panel.content.onImportSession = [this] { importSessions(); };
    proc.model.addListener (this);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (MIN_W, MIN_H, 4000, 3000);
    // The whole side panel fits without a scroll bar, but never bigger than the screen (guide §4)
    int w = 1280, h = 940;
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        w = jmin (w, (int) d->userBounds.getWidth() - 40);
        h = jmin (h, (int) d->userBounds.getHeight() - 60);   // room for the window's title bar
    }
    setSize (jmax (MIN_W, w), jmax (MIN_H, h));
    startTimerHz (15);
}

SonicPenEditor::~SonicPenEditor()
{
    proc.model.removeListener (this);
    setLookAndFeel (nullptr);
}

void SonicPenEditor::parentHierarchyChanged()
{
    // JUCE's Standalone window has no maximise button: add it once the window is built (guide §4)
    if (proc.wrapperType != AudioProcessor::wrapperType_Standalone) return;
    if (findParentComponentOfClass<DocumentWindow>() == nullptr) return;
    MessageManager::callAsync ([safe = Component::SafePointer<SonicPenEditor> (this)]
    {
        if (safe == nullptr) return;
        auto* w = safe->findParentComponentOfClass<DocumentWindow>();
        if (w == nullptr || w->isUsingNativeTitleBar()) return;
        if (w->getMaximiseButton() == nullptr)
        {
            const auto bounds = w->getBounds();
            w->setTitleBarButtonsRequired (DocumentWindow::allButtons, false);
            w->setBounds (bounds);
        }
        // the button keeps the maximised state itself (Linux forgets it): the second click restores the bounds
        if (auto* b = w->getMaximiseButton())
            b->onClick = [safe]
            {
                if (safe == nullptr) return;
                auto* win = safe->findParentComponentOfClass<DocumentWindow>();
                if (win == nullptr) return;
                if (! safe->windowMaximised) { safe->windowMaximised = true; return; }
                safe->windowMaximised = false;
                win->setFullScreen (false);
                if (! safe->windowRestoreBounds.isEmpty()) win->setBounds (safe->windowRestoreBounds);
            };
    });
}

void SonicPenEditor::paint (Graphics& g)
{
    g.fillAll (Pal::bg);
}

void SonicPenEditor::paintOverChildren (Graphics& g)
{
    if (toastText.isNotEmpty())
    {
        g.setFont (uiFont (12.0f));
        const int tw = std::min (stageArea.getWidth() - 40, GlyphArrangement::getStringWidthInt (g.getCurrentFont(), toastText) + 32);
        auto r = Rectangle<int> (tw, 34).withCentre ({ canvas.getBounds().getCentreX(), canvas.getBottom() - 34 });
        g.setColour (Pal::darker.withAlpha (0.92f));
        g.fillRoundedRectangle (r.toFloat(), 6.0f);
        g.setColour (Colours::white);
        g.drawFittedText (toastText, r.reduced (12, 0), Justification::centred, 2);
    }
    if (dragging)
    {
        g.setColour (Colour (0xe6e5e7eb));
        g.fillRect (stageArea);
        g.setColour (Pal::darker);
        g.setFont (uiFont (18.0f));
        g.drawText ("Drop an image or .json sessions", stageArea, Justification::centred);
    }
}

void SonicPenEditor::resized()
{
    auto r = getLocalBounds();
    topBar.setBounds (r.removeFromTop (TOP_H));
    if (panelVisible) panel.setBounds (r.removeFromRight (jlimit (300, 340, (int) (getWidth() * 0.26))));
    stageArea = r;
    auto s = r.reduced (16, 12);
    const int th = toolRow.preferredHeight (s.getWidth());
    toolRow.setBounds (s.removeFromTop (th));
    s.removeFromTop (10);
    const int ih = imageRow.preferredHeight (s.getWidth());
    auto bottom = s.removeFromBottom (ih + 10 + 18);
    const int side = std::max (100, std::min (s.getWidth(), s.getHeight()));
    canvas.setBounds (s.withSizeKeepingCentre (side, side).withY (s.getY()));
    bottom = bottom.withY (canvas.getBottom() + 10);
    imageRow.setBounds (bottom.removeFromTop (ih));
    bottom.removeFromTop (4);
    hint.setBounds (bottom.removeFromTop (18));
    help.setBounds (getLocalBounds());
}

void SonicPenEditor::togglePanel()
{
    panelVisible = ! panelVisible;
    panel.setVisible (panelVisible);
    topBar.setPanelVisible (panelVisible);
    resized();
}

void SonicPenEditor::toggleHelp()
{
    help.setVisible (! help.isVisible());
    if (help.isVisible()) help.toFront (false);
    else grabKeyboardFocus();
}

void SonicPenEditor::toast (const String& s)
{
    toastText = s;
    toastUntil = Time::getMillisecondCounterHiRes() + 2600;
    repaint();
}

void SonicPenEditor::canvasChanged()
{
    if (proc.model.hasImage)
        hint.setText ("Your image is on the square. Draw over it; the drawing stays separate from the image.", dontSendNotification);
}

void SonicPenEditor::timerCallback()
{
    topBar.tick();
    canvas.tick();
    if (toastText.isNotEmpty() && Time::getMillisecondCounterHiRes() > toastUntil) { toastText = {}; repaint(); }
    if (! windowMaximised)
        if (auto* w = findParentComponentOfClass<DocumentWindow>())
            if (! w->isFullScreen()) windowRestoreBounds = w->getBounds();
    if (! focusedOnce && isShowing())   // once: shortcuts work without clicking first
    {
        focusedOnce = true;
        grabKeyboardFocus();
    }
}

bool SonicPenEditor::keyPressed (const KeyPress& k)
{
    auto& model = proc.model;
    const auto mods = k.getModifiers();
    if (k == KeyPress::escapeKey)
    {
        if (help.isVisible()) { help.setVisible (false); return true; }
        unfocusAllComponents();
        model.stopAll();
        return true;
    }
    if (dynamic_cast<TextEditor*> (Component::getCurrentlyFocusedComponent()) != nullptr && ! help.isVisible()) return false;
    const juce_wchar ch = CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (help.isVisible())
    {
        if (ch == 'h' || ch == '?') { help.setVisible (false); return true; }
        return false;
    }
    if ((mods.isCommandDown() || mods.isCtrlDown()) && k.getKeyCode() == 'Z') { model.undo(); return true; }
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()) return false;
    if (k.getKeyCode() == KeyPress::spaceKey) { model.togglePlay(); topBar.tick(); return true; }
    if (ch == 'h' || ch == '?') { toggleHelp(); return true; }
    if (ch == 'g') { model.setGuides (! model.guides); return true; }
    const char* keys = "pbslec";
    for (int i = 0; i < 6; ++i) if (ch == (juce_wchar) keys[i]) { model.setTool ((Tool) i); return true; }
    return false;
}

// ---------------------------------------------------------------- files
static bool isImageFile (const File& f) { return f.hasFileExtension ("png;jpg;jpeg;gif;bmp"); }

bool SonicPenEditor::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files) if (isImageFile (File (f)) || File (f).hasFileExtension ("json")) return true;
    return false;
}

void SonicPenEditor::filesDropped (const StringArray& paths, int, int)
{
    dragging = false;
    repaint();
    Array<File> files;
    for (auto& p : paths) files.add (File (p));
    openFiles (files);
}

void SonicPenEditor::openFiles (const Array<File>& files)
{
    Array<File> sessions;
    File image;
    for (auto& f : files)
    {
        if (f.hasFileExtension ("json")) sessions.add (f);
        else if (image == File() && isImageFile (f)) image = f;
    }
    if (! sessions.isEmpty()) proc.model.loadSessionFiles (sessions);
    if (image != File()) proc.model.loadImageFile (image);
    else if (sessions.isEmpty() && ! files.isEmpty()) proc.model.notifyToast ("That file is not an image");
}

void SonicPenEditor::chooseImage()
{
    chooser = std::make_unique<FileChooser> ("Load image", File::getSpecialLocation (File::userPicturesDirectory), "*.png;*.jpg;*.jpeg;*.gif;*.bmp");
    SafePointer<SonicPenEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [safe] (const FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != File()) safe->proc.model.loadImageFile (fc.getResult());
                          });
}

void SonicPenEditor::saveImage()
{
    const auto name = "sonicpen-score-" + Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M") + ".png";
    chooser = std::make_unique<FileChooser> ("Save image", File::getSpecialLocation (File::userPicturesDirectory).getChildFile (name), "*.png");
    SafePointer<SonicPenEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == File()) return;
                              const auto f = fc.getResult().withFileExtension ("png");
                              auto& m = safe->proc.model;
                              m.notifyToast (m.saveImage (f) ? "Saved " + f.getFileName() : "Could not write " + f.getFullPathName());
                          });
}

void SonicPenEditor::saveSession()
{
    const String name = proc.model.suggestedSessionName();
    chooser = std::make_unique<FileChooser> ("Save session", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (name), "*.json");
    SafePointer<SonicPenEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              auto f = fc.getResult();
                              if (f == File()) return;
                              f = f.withFileExtension ("json");
                              auto& m = safe->proc.model;
                              const var data = m.toSessionJson();
                              if (f.replaceWithText (JSON::toString (data)))
                              {
                                  m.addSavedSession (f, data);
                                  m.notifyToast ("Session saved: " + f.getFileName());
                              }
                              else
                                  m.notifyToast ("Could not write " + f.getFullPathName());
                          });
}

void SonicPenEditor::importSessions()
{
    chooser = std::make_unique<FileChooser> ("Import session(s)", File::getSpecialLocation (File::userDocumentsDirectory), "*.json");
    SafePointer<SonicPenEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [safe] (const FileChooser& fc)
                          {
                              if (safe != nullptr && ! fc.getResults().isEmpty()) safe->proc.model.loadSessionFiles (fc.getResults());
                          });
}
