// SPDX-License-Identifier: GPL-3.0-or-later
#include "TopBar.h"
#include "../PluginProcessor.h"
#include "BinaryData.h"

namespace sonicpen
{
using namespace juce;

static String formatDb (float db) { return db <= -60.0f ? String::fromUTF8 ("-\xe2\x88\x9e dB") : String (db, 1) + " dB"; }

// ---------------------------------------------------------------- VuMeter (== the HTML's drawVuMeter)
static constexpr float VU_MIN = -48, VU_MAX = 6, VU_FLOOR = -90, VU_FALL = 22;
static constexpr double VU_HOLD_MS = 1500;

float VuMeter::xOf (float db) const
{
    const float left = 14, right = (float) getWidth() - 6;
    return left + (jlimit (VU_MIN, VU_MAX, db) - VU_MIN) / (VU_MAX - VU_MIN) * (right - left);
}

void VuMeter::update (float pl, float pr, double dt)
{
    const double now = Time::getMillisecondCounterHiRes();
    const float lv[2] = { pl > 0 ? 20.0f * std::log10 (pl) : VU_FLOOR, pr > 0 ? 20.0f * std::log10 (pr) : VU_FLOOR };
    for (int i = 0; i < 2; ++i)
    {
        auto& c = chans[i];
        const float v = std::max (VU_FLOOR, lv[i]);
        c.disp = v > c.disp ? v : std::max (VU_FLOOR, c.disp - VU_FALL * (float) dt);
        if (v >= c.hold) { c.hold = v; c.holdUntil = now + VU_HOLD_MS; }
        else if (now > c.holdUntil) c.hold = std::max (c.disp, c.hold - VU_FALL * (float) dt);
        if (v > c.max) c.max = v;
    }
    String key;
    for (auto& c : chans) key << roundToInt (xOf (c.disp)) << ":" << roundToInt (xOf (c.hold)) << (c.hold > 0 ? "!" : "") << "|";
    if (key != lastKey) { lastKey = key; repaint(); }
}

void VuMeter::resetMax()
{
    for (auto& c : chans) { c.max = -1000; c.hold = VU_FLOOR; }
    lastKey = {};
}

void VuMeter::paint (Graphics& g)
{
    const float left = 14, right = (float) getWidth() - 6, barH = 6;
    const float ys[2] = { 3, 13 };
    g.setFont (monoFont (7.5f));
    g.setColour (Pal::muted);
    g.drawText ("L", 2, (int) ys[0] - 2, 10, 10, Justification::centredLeft);
    g.drawText ("R", 2, (int) ys[1] - 2, 10, 10, Justification::centredLeft);
    ColourGradient grad (Colour (0xff15803d), xOf (-48), 0, Colour (0xffb91c1c), xOf (6), 0, false);
    const std::pair<float, uint32> stops[] = { { -18.f, 0xff22c55e }, { -9.f, 0xffa3e635 }, { -6.f, 0xfffacc15 }, { -3.f, 0xfffb923c }, { 0.f, 0xffef4444 } };
    for (auto& [db, col] : stops) grad.addColour ((xOf (db) - xOf (-48)) / (xOf (6) - xOf (-48)), Colour (col));
    for (int i = 0; i < 2; ++i)
    {
        const auto& c = chans[i];
        g.setColour (Colour (0xff171b22));
        g.fillRect (left, ys[i], right - left, barH);
        if (c.disp > VU_MIN)
        {
            g.setGradientFill (grad);
            g.fillRect (left, ys[i], std::max (0.0f, xOf (c.disp) - left), barH);
        }
        if (c.hold > VU_MIN)
        {
            g.setColour (c.hold > 0 ? Colour (0xfffecaca) : Pal::slate50);
            g.fillRect (xOf (c.hold) - 1, ys[i], 2.0f, barH);
        }
    }
    g.setColour (Colours::white.withAlpha (0.45f));
    g.fillRect ((float) roundToInt (xOf (0)), ys[0], 1.0f, ys[1] + barH - ys[0]);
    g.setColour (Pal::muted);
    for (float db : { -48.f, -24.f, -12.f, 0.f, 6.f })
    {
        const float x = jlimit (left + 5, right - 5, xOf (db));
        g.drawText (db > 0 ? "+" + String ((int) db) : String ((int) db), Rectangle<float> (x - 12, (float) getHeight() - 8, 24, 8), Justification::centred);
    }
}

// ---------------------------------------------------------------- Scope (the web version's cyan trace)
void Scope::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff171b22));
    g.fillRoundedRectangle (r, 3.0f);
    const auto& b = proc.bridge;
    const int end = b.scopeWrite.load (std::memory_order_acquire);
    constexpr int n = 512;
    Path p;
    for (int i = 0; i < n; ++i)
    {
        const float v = b.scope[(size_t) ((end - n + i + Bridge::SCOPE) % Bridge::SCOPE)];
        const float x = r.getX() + (float) i / (n - 1) * r.getWidth();
        const float y = r.getCentreY() - jlimit (-1.0f, 1.0f, v) * r.getHeight() * 0.45f;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (Colour (0xff3fd0e0));
    g.strokePath (p, PathStrokeType (1.2f));
}

// ---------------------------------------------------------------- TopBar
TopBar::TopBar (SonicPenProcessor& p) : proc (p), scope (p)
{
    site.setFont (uiFont (11.0f), false);
    site.setColour (HyperlinkButton::textColourId, Pal::muted);
    addAndMakeVisible (site);
    ixiLogo = ImageCache::getFromMemory (BinaryData::ixi_logo_png, BinaryData::ixi_logo_pngSize);

    setBtnStyle (playBtn, BtnStyle::Play);
    playBtn.setTooltip ("Play / stop the score (Space)");
    playBtn.onClick = [this] { proc.model.togglePlay(); tick(); };
    startBtn.setTooltip ("Back to the start");
    startBtn.onClick = [this] { proc.model.rewind(); };
    loopLabel.setFont (uiFont (10.0f, true));
    loopLabel.setColour (Label::textColourId, Pal::text2);
    loopToggle.setTooltip ("Loop: start again at the end of the score");
    loopToggle.onChange = [this] (bool on) { proc.model.setParam ("loop", on ? 1.0f : 0.0f); };
    clock.setFont (monoFont (11.0f));
    clock.setColour (Label::textColourId, Pal::text);
    clock.setJustificationType (Justification::centredLeft);
    for (Component* c : { (Component*) &playBtn, (Component*) &startBtn, (Component*) &loopLabel, (Component*) &loopToggle, (Component*) &clock, (Component*) &scope })
        addAndMakeVisible (c);

    stateBadge.set ("idle", Badge::Grey);
    stateBadge.setTooltip ("Engine: playing, scrubbing or idle");
    addAndMakeVisible (stateBadge);
    addAndMakeVisible (vu);
    vu.setTooltip ("Master L/R meter in dBFS");
    for (auto* b : { &peakL, &peakR })
    {
        setBtnStyle (*b, BtnStyle::Small);
        b->setTooltip ("Click to reset the peaks");
        b->onClick = [this] { vu.resetMax(); shownL = shownR = {}; updatePeakButtons(); };
        addAndMakeVisible (*b);
    }
    volLabel.setFont (uiFont (10.0f, true));
    volValue.setFont (monoFont (10.0f, true));
    volValue.setJustificationType (Justification::centredRight);
    addAndMakeVisible (volLabel);
    addAndMakeVisible (volValue);
    masterVol.setTooltip ("Master volume (-60 to +6 dB)");
    masterVol.setDoubleClickReturnValue (true, -1.0);
    addAndMakeVisible (masterVol);
    volAttach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "masterVolume", masterVol);
    masterVol.onValueChange = [this] { volValue.setText (formatDb ((float) masterVol.getValue()), dontSendNotification); };
    masterVol.onValueChange();

    recBtn.setTooltip ("Record the stereo master output to ~/Music/SonicPen/sonicpen_YYYY_MM_DD_HH_MM_SS.wav (24-bit)");
    recBtn.onClick = [this] { toggleRecording(); };
    helpBtn.setTooltip ("Quick help (H or ?)");
    helpBtn.onClick = [this] { if (onHelp) onHelp(); };
    panelBtn.setTooltip ("Show or hide the right panel");
    panelBtn.onClick = [this] { if (onTogglePanel) onTogglePanel(); };
    for (auto* b : { &recBtn, &helpBtn, &panelBtn }) addAndMakeVisible (*b);
    updatePeakButtons();
}

void TopBar::setPanelVisible (bool on) { panelBtn.setButtonText (on ? "Hide Panel" : "Show Panel"); }

void TopBar::toggleRecording()
{
    if (proc.isRecording())
    {
        proc.stopRecording();
        proc.model.notifyToast ("Recording saved to " + lastRecFile.getFullPathName());
    }
    else
    {
        String err;
        if (! proc.startRecording (lastRecFile, err)) { proc.model.notifyToast ("Recording failed: " + err); return; }
        proc.model.notifyToast ("Recording to " + lastRecFile.getFileName());
    }
    tick();
}

void TopBar::updatePeakButtons()
{
    auto fmt = [] (float db) { return db <= -90 ? String::fromUTF8 ("-\xe2\x88\x9e") : String (db, 1); };
    const String l = "L " + fmt (vu.maxDb (0)), r = "R " + fmt (vu.maxDb (1));
    if (l != shownL) { shownL = l; peakL.setButtonText (l); peakL.setColour (TextButton::textColourOffId, vu.maxDb (0) > 0 ? Pal::redDark : Pal::text2); }
    if (r != shownR) { shownR = r; peakR.setButtonText (r); peakR.setColour (TextButton::textColourOffId, vu.maxDb (1) > 0 ? Pal::redDark : Pal::text2); }
}

static String clockText (double secs)
{
    const int m = (int) (secs / 60);
    return String (m) + ":" + String (secs - m * 60, 1).paddedLeft ('0', 4);
}

void TopBar::tick()
{
    const double now = Time::getMillisecondCounterHiRes();
    const double dt = lastTick > 0 ? std::min (0.1, (now - lastTick) / 1000.0) : 0.066;
    lastTick = now;
    float l = 0, r = 0;
    auto& m = proc.model;
    m.takePeaks (l, r);
    vu.update (l, r, dt);
    updatePeakButtons();

    const bool playing = m.isPlaying(), scrubbing = m.isScrubbing();
    stateBadge.set (scrubbing ? "scrub" : playing ? "playing" : "idle", scrubbing ? Badge::Violet : playing ? Badge::Green : Badge::Grey);
    playBtn.setButtonText (playing ? "Stop" : "Play");
    setBtnStyle (playBtn, playing ? BtnStyle::Stop : BtnStyle::Play);
    loopToggle.setOn (m.param ("loop") >= 0.5f);
    const float dur = m.param ("dur");
    const String c = m.mode() == Mode::All ? String (playing || scrubbing ? "Sounding" : "Chord") + String::fromUTF8 (" \xc2\xb7 ") + String (dur, 1) + " s cycle"
                                           : clockText (m.position() * dur) + " / " + clockText (dur);
    if (clock.getText() != c) clock.setText (c, dontSendNotification);
    if (scope.isVisible()) scope.repaint();

    if (proc.isRecording())
    {
        recBlink = ! recBlink;
        const int secs = (int) proc.recordingSeconds();
        recBtn.setButtonText (String::fromUTF8 (recBlink ? "\xe2\x97\x8f " : "   ") + "Stop Rec "
                              + String (secs / 60).paddedLeft ('0', 2) + ":" + String (secs % 60).paddedLeft ('0', 2));
        setBtnStyle (recBtn, BtnStyle::Rec);
    }
    else if (getBtnStyle (recBtn) != BtnStyle::Normal)
    {
        recBtn.setButtonText ("Rec WAV");
        setBtnStyle (recBtn, BtnStyle::Normal);
    }
}

void TopBar::paint (Graphics& g)
{
    g.fillAll (Pal::panel);
    g.setColour (Pal::border);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
    g.setColour (Pal::text);
    g.setFont (uiFont (14.0f, true));
    g.drawText ("SonicPen", 14, 0, 70, getHeight(), Justification::centredLeft);
    g.setColour (Pal::muted);
    g.setFont (uiFont (11.0f));
    g.drawText ("v" + String (SONICPEN_VERSION), 84, 0, 44, getHeight(), Justification::centredLeft);
    if (ixiLogo.isValid() && ! logoArea.isEmpty())
        g.drawImage (ixiLogo, logoArea.toFloat(), RectanglePlacement::centred);
    for (auto box : { masterBox, transportBox })
    {
        if (box.isEmpty()) continue;
        g.setColour (Colours::white); g.fillRoundedRectangle (box.toFloat(), 4.0f);
        g.setColour (Pal::border); g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 4.0f, 1.0f);
    }
}

void TopBar::resized()
{
    auto r = getLocalBounds().reduced (14, 0).withTrimmedBottom (1);
    auto place = [&] (Component& c, int w, int ch = 26) { c.setBounds (r.removeFromRight (w).withSizeKeepingCentre (w, ch)); r.removeFromRight (8); };
    place (panelBtn, 84);
    place (helpBtn, 46);
    place (recBtn, 112);
    // master box: [badge][vu][L][R][Vol slider value]
    const int mw = 52 + 96 + 2 * 54 + 22 + 62 + 52 + 7 * 6;
    masterBox = r.removeFromRight (mw).withSizeKeepingCentre (mw, 32);
    r.removeFromRight (10);
    auto m = masterBox.reduced (6, 0);
    auto put = [&] (Component& c, int w, int ch) { c.setBounds (m.removeFromLeft (w).withSizeKeepingCentre (w, ch)); m.removeFromLeft (6); };
    put (stateBadge, 52, 16);
    put (vu, 96, 26);
    put (peakL, 54, 20);
    put (peakR, 54, 20);
    put (volLabel, 22, 20);
    put (masterVol, 62, 20);
    put (volValue, 52, 20);
    // left: title, version, [website], ixi logo, then the transport; the transport has priority over the link and the scope
    const int logoW = ixiLogo.isValid() ? roundToInt (20.0f * (float) ixiLogo.getWidth() / (float) ixiLogo.getHeight()) : 0;
    const int transportW = 58 + 52 + 30 + 56 + 112 + 4 * 6 + 12, scopeW = 96 + 6, siteW = 110;
    int spare = r.getRight() - (128 + logoW + 14) - transportW;
    const bool showScope = spare >= scopeW;
    if (showScope) spare -= scopeW;
    const bool showSite = spare >= siteW;
    auto left = getLocalBounds().withTrimmedLeft (128);
    site.setVisible (showSite);
    if (showSite) site.setBounds (left.removeFromLeft (siteW).withSizeKeepingCentre (siteW, 26));
    logoArea = left.removeFromLeft (logoW).withSizeKeepingCentre (logoW, 20);
    const int tw = transportW + (showScope ? scopeW : 0);
    transportBox = Rectangle<int> (logoArea.getRight() + 14, 0, tw, getHeight() - 1).withSizeKeepingCentre (tw, 32);
    auto tb = transportBox.reduced (6, 0);
    auto putT = [&] (Component& c, int w, int ch) { c.setBounds (tb.removeFromLeft (w).withSizeKeepingCentre (w, ch)); tb.removeFromLeft (6); };
    putT (playBtn, 58, 22);
    putT (startBtn, 52, 22);
    putT (loopLabel, 30, 20);
    putT (loopToggle, 56, 20);
    putT (clock, 112, 20);
    scope.setVisible (showScope);
    if (showScope) putT (scope, 96, 22);
}

} // namespace sonicpen
