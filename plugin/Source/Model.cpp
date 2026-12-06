// SPDX-License-Identifier: GPL-3.0-or-later
#include "Model.h"
#include "Generators.h"
#include "Params.h"

namespace sonicpen
{
using namespace juce;

static constexpr const char* SESSION_APP_ID = "SonicPen";
static constexpr int SESSION_VERSION = 1;
static constexpr int UNDO_DEPTH = 20;
static constexpr double REBUILD_MS = 55;   // at most ~18 new scores a second while drawing (as the web version)

const Array<Colour>& swatches()
{
    static const Array<Colour> s { Colour (0xfff4f1ea), Colour (0xff151517), Colour (0xffff5a36), Colour (0xffffc43d), Colour (0xff7ee08a),
                                   Colour (0xff3fd0e0), Colour (0xff5b7cff), Colour (0xffe05aa8), Colour (0xffa58bff) };
    return s;
}

String toolName (Tool t)
{
    static const char* n[] = { "pen", "brush", "spray", "line", "eraser", "scrub" };
    return n[jlimit (0, 5, (int) t)];
}

static Tool toolFromName (const String& s)
{
    for (int i = 0; i < 6; ++i) if (toolName ((Tool) i) == s) return (Tool) i;
    return Tool::Pen;
}

static Image newLayer() { return Image (Image::ARGB, CANVAS, CANVAS, true); }

Model::Model (Bridge& b, AudioProcessorValueTreeState& s) : bridge (b), apvts (s)
{
    drawing = newLayer();
    imageLayer = newLayer();
    for (const auto& d : PARAMS) apvts.addParameterListener (d.id, this);
}

Model::~Model()
{
    stopTimer();
    for (const auto& d : PARAMS) apvts.removeParameterListener (d.id, this);
}

void Model::start()
{
    if (started) return;
    started = true;
    generate (drawing, "opening", 7, dayPaper);
    rebuildNow();
    startTimerHz (60);
}

// ---------------------------------------------------------------- parameters
float Model::param (const char* id) const
{
    if (auto* v = apvts.getRawParameterValue (id)) return v->load();
    return 0;
}

void Model::setParam (const char* id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        const float n = p->convertTo0to1 (value);
        if (std::abs (p->getValue() - n) < 1.0e-6f) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (n);
        p->endChangeGesture();
    }
}

void Model::parameterChanged (const String& id, float)
{
    // any thread (host automation): only flags here, the timer does the work
    paramsDirty = true;
    if (affectsScore (id)) scoreParamsDirty = true;
}

ReadSettings Model::readSettings() const
{
    ReadSettings s;
    s.mode = (Mode) jlimit (0, 2, (int) param ("mode"));
    s.scale = jlimit (0, (int) scales().size() - 1, (int) param ("scale"));
    s.root = jlimit (0, 11, (int) param ("root"));
    s.low = (int) param ("low");
    s.oct = jlimit (1, 8, (int) param ("oct"));
    s.grid = (Grid) jlimit (0, 2, (int) param ("grid"));
    s.read = (Read) jlimit (0, 2, (int) param ("read"));
    s.th = param ("th");
    s.curve = param ("curve");
    s.colSpace = param ("colSpace") >= 0.5f;
    s.colTimbre = param ("colTimbre") >= 0.5f;
    s.paper = paperColour();
    s.hasImage = hasImage;
    return s;
}

// ---------------------------------------------------------------- UI state
void Model::setTool (Tool t) { if (t != tool) { tool = t; notifySettings(); } }
void Model::setColour (Colour c) { colour = c; notifySettings(); }
void Model::setSize (float s) { size = jlimit (1.0f, 80.0f, s); notifySettings(); }
void Model::setMirror (bool on) { mirror = on; notifySettings(); }
void Model::setGuides (bool on) { guides = on; notifySettings(); notifyCanvas(); }

void Model::setFitCover (bool cover)
{
    if (cover == fitCover) return;
    fitCover = cover;
    if (imageSource.isValid()) { placeImage(); requestRebuild(); notifyCanvas(); }
    notifySettings();
}

void Model::setDayPaper (bool day)
{
    if (day == dayPaper) return;
    dayPaper = day;
    requestRebuild();
    notifySettings();
    notifyCanvas();
}

// ---------------------------------------------------------------- score
Image Model::composite (int sz, bool withPaper) const
{
    Image out (Image::ARGB, CANVAS, CANVAS, true);
    {
        Graphics g (out);
        if (withPaper) g.fillAll (paperColour());
        g.drawImageAt (imageLayer, 0, 0);
        g.drawImageAt (drawing, 0, 0);
    }
    if (sz == CANVAS) return out;
    // area average (the canvas's high-quality downscale): every source pixel counts, thin lines are not lost
    Image small (Image::ARGB, sz, sz, true);
    const Image::BitmapData src (out, Image::BitmapData::readOnly);
    Image::BitmapData dst (small, Image::BitmapData::writeOnly);
    const double k = (double) CANVAS / sz;
    for (int y = 0; y < sz; ++y)
    {
        const double y0 = y * k, y1 = y0 + k;
        for (int x = 0; x < sz; ++x)
        {
            const double x0 = x * k, x1 = x0 + k;
            double acc[4] = {}, wsum = 0;
            for (int sy = (int) y0; sy < (int) std::ceil (y1) && sy < CANVAS; ++sy)
            {
                const double wy = std::min (y1, sy + 1.0) - std::max (y0, (double) sy);
                for (int sx = (int) x0; sx < (int) std::ceil (x1) && sx < CANVAS; ++sx)
                {
                    const double w = wy * (std::min (x1, sx + 1.0) - std::max (x0, (double) sx));
                    const auto c = src.getPixelColour (sx, sy);
                    acc[0] += w * c.getRed(); acc[1] += w * c.getGreen(); acc[2] += w * c.getBlue(); acc[3] += w * c.getAlpha();
                    wsum += w;
                }
            }
            dst.setPixelColour (x, y, Colour ((uint8) std::lround (acc[0] / wsum), (uint8) std::lround (acc[1] / wsum),
                                              (uint8) std::lround (acc[2] / wsum), (uint8) std::lround (acc[3] / wsum)));
        }
    }
    return small;
}

void Model::rebuildNow()
{
    const auto s = readSettings();
    bridge.publish (buildScore (readImage (composite (ANA), s), s));
    lastBuild = Time::getMillisecondCounterHiRes();
    rebuildPending = false;
}

void Model::timerCallback()
{
    if (scoreParamsDirty.exchange (false)) rebuildPending = true;
    if (paramsDirty.exchange (false)) notifySettings();
    if (rebuildPending && Time::getMillisecondCounterHiRes() - lastBuild >= REBUILD_MS) rebuildNow();
    bridge.collect();

    // transport state seen by the UI: what was asked, corrected by what the audio thread reports
    bool changed = false;
    const int ended = bridge.endedCount.load();
    if (ended != lastEnded) { lastEnded = ended; if (playingUI) { playingUI = false; changed = true; } }
    const bool bp = bridge.playing.load();
    if (bp != lastBridgePlaying) { lastBridgePlaying = bp; if (playingUI != bp) { playingUI = bp; changed = true; } }
    if (changed) listeners.call ([] (Listener& l) { l.transportChanged(); });
}

// ---------------------------------------------------------------- transport
void Model::play()
{
    bridge.send ({ Command::Play });
    playingUI = true;
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

void Model::stop()
{
    bridge.send ({ Command::Stop });
    playingUI = false;
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

void Model::togglePlay() { if (playingUI) stop(); else play(); }
void Model::rewind() { seek (0); }
void Model::seek (double pos) { pos = jlimit (0.0, 1.0, pos); bridge.send ({ Command::Seek, pos }); bridge.position.store (pos); }

void Model::stopAll()
{
    bridge.send ({ Command::AllOff });
    playingUI = false;
    listeners.call ([] (Listener& l) { l.transportChanged(); });
}

void Model::scrub (bool on, double pos)
{
    pos = jlimit (0.0, 0.999, pos);
    bridge.send ({ on ? Command::ScrubOn : Command::ScrubOff, pos });
    scrubbingUI = on;
}

void Model::takePeaks (float& l, float& r)
{
    l = bridge.peakL.exchange (0.0f);
    r = bridge.peakR.exchange (0.0f);
}

// ---------------------------------------------------------------- drawing
void Model::erase (Point<float> a, Point<float> b, float radius)
{
    const auto area = Rectangle<float> (a, b).expanded (radius + 2).getSmallestIntegerContainer().getIntersection (drawing.getBounds());
    if (area.isEmpty()) return;
    Image::BitmapData bd (drawing, area.getX(), area.getY(), area.getWidth(), area.getHeight(), Image::BitmapData::readWrite);
    const Line<float> seg (a, b);
    for (int y = 0; y < area.getHeight(); ++y)
        for (int x = 0; x < area.getWidth(); ++x)
        {
            const Point<float> p ((float) (area.getX() + x) + 0.5f, (float) (area.getY() + y) + 0.5f);
            Point<float> onLine;
            const float dist = seg.getLength() > 0 ? seg.getDistanceFromPoint (p, onLine) : p.getDistanceFrom (a);
            const float cover = jlimit (0.0f, 1.0f, radius + 0.5f - dist);
            if (cover <= 0) continue;
            auto c = bd.getPixelColour (x, y);
            if (c.getAlpha() == 0) continue;
            bd.setPixelColour (x, y, c.withMultipliedAlpha (1.0f - cover));
        }
}

void Model::segment (Point<float> a, Point<float> b, float pressure)
{
    const float pr = pressure >= 0 ? 0.3f + 1.4f * pressure : 1.0f;
    const float w = size * pr;
    if (tool == Tool::Eraser) { erase (a, b, w); return; }
    Graphics g (drawing);
    if (tool == Tool::Brush)
    {
        const float L = a.getDistanceFrom (b);
        const int n = std::max (1, (int) std::ceil (L / (w / 4)));
        const float r = w * 1.8f;
        for (int i = 0; i < n; ++i)
        {
            const auto p = a + (b - a) * ((float) i / (float) n);
            g.setGradientFill (ColourGradient (colour.withAlpha (0.16f), p, colour.withAlpha (0.0f), p.translated (r, 0), true));
            g.fillRect (Rectangle<float> (p.x - r, p.y - r, r * 2, r * 2));
        }
    }
    else if (tool == Tool::Spray)
    {
        g.setColour (colour);
        for (int i = 0; i < 16; ++i)
        {
            const float an = random.nextFloat() * 6.283f, rr = std::sqrt (random.nextFloat()) * w * 2;
            g.fillRect (b.x + std::cos (an) * rr, b.y + std::sin (an) * rr, 1.8f, 1.8f);
        }
    }
    else
    {
        g.setColour (colour);
        Path p; p.startNewSubPath (a); p.lineTo (b);
        g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
    }
}

void Model::strokeSegment (Point<float> a, Point<float> b, float pressure)
{
    segment (a, b, pressure);
    if (mirror) segment ({ CANVAS - a.x, a.y }, { CANVAS - b.x, b.y }, pressure);
    requestRebuild();
    notifyCanvas();
}

void Model::beginStroke (Point<float> p, float pressure)
{
    pushUndo (false);
    drawingNow = true;
    lastPt = startPt = previewPt = p;
    if (tool != Tool::Line) strokeSegment (p, { p.x + 0.01f, p.y }, pressure);
}

void Model::continueStroke (Point<float> p, float pressure)
{
    if (! drawingNow) return;
    if (tool == Tool::Line) { previewPt = p; notifyCanvas(); return; }
    strokeSegment (lastPt, p, pressure);
    lastPt = p;
}

void Model::endStroke (Point<float> p, float pressure)
{
    if (! drawingNow) return;
    drawingNow = false;
    if (tool == Tool::Line) strokeSegment (startPt, p, pressure);
}

void Model::finishStroke()
{
    if (! drawingNow) return;
    drawingNow = false;
    if (tool == Tool::Line) strokeSegment (startPt, previewPt, -1);
}

bool Model::linePreview (Point<float>& a, Point<float>& b) const
{
    if (! drawingNow || tool != Tool::Line) return false;
    a = startPt; b = previewPt;
    return true;
}

void Model::pushUndo (bool withImage)
{
    Undo u;
    u.drawing = drawing.createCopy();
    u.withImage = withImage;
    if (withImage)
    {
        u.image = imageLayer.createCopy();
        u.source = imageSource;
        u.hasImage = hasImage;
        u.path = imagePath;
    }
    undoStack.push_back (std::move (u));
    if ((int) undoStack.size() > UNDO_DEPTH) undoStack.erase (undoStack.begin());
}

void Model::undo()
{
    if (undoStack.empty()) { notifyToast ("Nothing to undo"); return; }
    auto u = std::move (undoStack.back());
    undoStack.pop_back();
    drawing = u.drawing;
    if (u.withImage)
    {
        imageLayer = u.image;
        imageSource = u.source;
        hasImage = u.hasImage;
        imagePath = u.path;
    }
    drawingNow = false;
    rebuildNow();
    notifyCanvas();
    notifySettings();
}

void Model::clearDrawing()
{
    pushUndo (false);
    drawing.clear (drawing.getBounds());
    rebuildNow();
    notifyCanvas();
    notifyToast ("Drawing cleared. Undo brings it back.");
}

void Model::removeImage()
{
    if (! hasImage) return;
    pushUndo (true);
    imageLayer.clear (imageLayer.getBounds());
    imageSource = {};
    hasImage = false;
    imagePath = {};
    rebuildNow();
    notifyCanvas();
    notifySettings();
}

void Model::placeImage()
{
    const auto& b = imageSource;
    const float sx = (float) CANVAS / b.getWidth(), sy = (float) CANVAS / b.getHeight();
    const float s = fitCover ? std::max (sx, sy) : std::min (sx, sy);
    const float w = b.getWidth() * s, h = b.getHeight() * s;
    imageLayer.clear (imageLayer.getBounds());
    Graphics g (imageLayer);
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (b, Rectangle<float> ((CANVAS - w) / 2, (CANVAS - h) / 2, w, h));
}

bool Model::setImage (const Image& src, const String& path)
{
    if (! src.isValid()) { notifyToast ("Could not read that image"); return false; }
    pushUndo (true);
    imageSource = src.convertedToFormat (Image::ARGB);
    hasImage = true;
    imagePath = path;
    placeImage();
    rebuildNow();
    notifyCanvas();
    notifySettings();
    notifyToast ("Image loaded. Draw on top, or press play.");
    return true;
}

bool Model::loadImageFile (const File& f)
{
    if (! f.hasFileExtension ("png;jpg;jpeg;gif;bmp")) { notifyToast ("That file is not an image"); return false; }
    return setImage (ImageFileFormat::loadFrom (f), f.getFullPathName());
}

void Model::transform (const AffineTransform& t, const String& label)
{
    pushUndo (true);
    for (auto* layer : { &drawing, &imageLayer })
    {
        auto copy = layer->createCopy();
        layer->clear (layer->getBounds());
        Graphics g (*layer);
        g.drawImageTransformed (copy, t);
    }
    imageSource = {};   // transformed: Fit / Fill no longer re-place the original
    rebuildNow();
    notifyCanvas();
    notifyToast (label);
}

void Model::retrograde() { transform (AffineTransform::scale (-1, 1).translated ((float) CANVAS, 0), "Retrograde: the score now plays backwards"); }
void Model::inversion()  { transform (AffineTransform::scale (1, -1).translated (0, (float) CANVAS), "Inversion: high and low have swapped"); }
void Model::rotate()     { transform (AffineTransform::rotation (MathConstants<float>::halfPi).translated ((float) CANVAS, 0), "Rotated a quarter turn"); }

void Model::generateScore (const String& id, int seed)
{
    generate (drawing, id, seed, dayPaper);
    rebuildNow();
    notifyCanvas();
}

void Model::surprise()
{
    std::vector<Generator> keys;
    for (auto& g : generators()) if (lastGenerator != g.id) keys.push_back (g);
    const auto k = keys[(size_t) random.nextInt ((int) keys.size())];
    lastGenerator = k.id;
    pushUndo (false);
    struct Mood { int scale, src, mode, grid; };   // grid -1: snap rows to the scale
    static const Mood moods[] = { { 8, 0, 1, -1 }, { 7, 3, 1, -1 }, { 5, 1, 1, 1 }, { 9, 2, 2, 0 }, { 4, 3, 2, -1 }, { 0, 1, 0, 2 }, { 2, 0, 2, -1 } };
    const auto& m = moods[random.nextInt (7)];
    setParam ("grid", m.grid < 0 ? 1.0f : (float) m.grid);
    setParam ("scale", (float) m.scale);
    setParam ("src", (float) m.src);
    setParam ("mode", (float) m.mode);
    setParam ("root", (float) random.nextInt (12));
    generateScore (k.id, 1 + random.nextInt (1000000));
    static const char* srcN[] = { "Lines", "Spectral", "Breath", "Pluck" };
    notifySettings();
    notifyToast (String (k.name) + ", " + scales()[(size_t) m.scale].name + " in "
                 + pitchClassName ((int) param ("root")) + ", " + srcN[m.src] + ". Undo restores your drawing.");
}

bool Model::saveImage (const File& f) const
{
    auto img = composite (CANVAS);
    f.deleteFile();
    FileOutputStream os (f);
    return os.openedOk() && PNGImageFormat().writeImageToStream (img, os);
}

// ---------------------------------------------------------------- sessions
static String imageToBase64 (const Image& img)
{
    MemoryOutputStream mo;
    PNGImageFormat().writeImageToStream (img, mo);
    return Base64::toBase64 (mo.getData(), mo.getDataSize());
}

static Image imageFromBase64 (const String& s)
{
    if (s.isEmpty()) return {};
    MemoryOutputStream mo;
    if (! Base64::convertFromBase64 (mo, s)) return {};
    auto img = ImageFileFormat::loadFrom (mo.getData(), mo.getDataSize());
    if (! img.isValid()) return {};
    img = img.convertedToFormat (Image::ARGB);
    if (img.getWidth() != CANVAS || img.getHeight() != CANVAS) img = img.rescaled (CANVAS, CANVAS, Graphics::highResamplingQuality);
    return img;
}

var Model::toSessionJson() const
{
    auto o = std::make_unique<DynamicObject>();
    o->setProperty ("app", SESSION_APP_ID);
    o->setProperty ("version", SESSION_VERSION);
    auto st = std::make_unique<DynamicObject>();
    for (const auto& d : PARAMS) st->setProperty (d.id, param (d.id));
    o->setProperty ("settings", var (st.release()));
    o->setProperty ("paper", dayPaper ? "day" : "night");
    o->setProperty ("fit", fitCover ? "cover" : "contain");
    o->setProperty ("tool", toolName (tool));
    o->setProperty ("colour", "#" + colour.toDisplayString (false).toLowerCase());
    o->setProperty ("size", size);
    o->setProperty ("mirror", mirror);
    o->setProperty ("guides", guides);
    if (hasImage)
    {
        auto im = std::make_unique<DynamicObject>();
        im->setProperty ("path", imagePath);
        im->setProperty ("name", File::isAbsolutePath (imagePath) ? File (imagePath).getFileName() : String());
        im->setProperty ("refit", imageSource.isValid());
        o->setProperty ("image", var (im.release()));
        o->setProperty ("imageLayer", imageToBase64 (imageLayer));
    }
    o->setProperty ("drawing", imageToBase64 (drawing));
    return var (o.release());
}

bool Model::isSessionObject (const var& data)
{
    if (! data.isObject()) return false;
    const var& app = data["app"];
    if (app.isString() && ! app.toString().equalsIgnoreCase (SESSION_APP_ID)) return false;   // another app's session
    return data["drawing"].isString() || data["settings"].isObject();
}

bool Model::applySessionJson (const var& data, String& error, bool applyParams)
{
    if (data.isObject() && data["app"].isString() && ! data["app"].toString().equalsIgnoreCase (SESSION_APP_ID))
    { error = "This is a session of another app (" + data["app"].toString() + "), not of SonicPen."; return false; }
    if (! isSessionObject (data)) { error = "Not a SonicPen session."; return false; }
    if (applyParams)
        if (auto* st = data["settings"].getDynamicObject())
            for (const auto& d : PARAMS)
                if (st->hasProperty (d.id))
                    setParam (d.id, jlimit (d.min, d.max, (float) st->getProperty (d.id)));
    dayPaper = data["paper"].toString() == "day";
    fitCover = data["fit"].toString() == "cover";
    if (data.hasProperty ("tool")) tool = toolFromName (data["tool"].toString());
    if (data["colour"].isString()) colour = Colour::fromString ("ff" + data["colour"].toString().trimCharactersAtStart ("#"));
    if (data.hasProperty ("size")) size = jlimit (1.0f, 80.0f, (float) data["size"]);
    mirror = (bool) data["mirror"];
    guides = data.hasProperty ("guides") ? (bool) data["guides"] : true;

    auto d = imageFromBase64 (data["drawing"].toString());
    drawing = d.isValid() ? d : newLayer();
    auto il = imageFromBase64 (data["imageLayer"].toString());
    hasImage = il.isValid();
    imageLayer = hasImage ? il : newLayer();
    imageSource = {};
    imagePath = {};
    if (hasImage)
    {
        const var& im = data["image"];
        imagePath = im["path"].toString();
        // the original picture, so Fit / Fill can re-place it (only if it was not transformed)
        if ((bool) im["refit"] && File::isAbsolutePath (imagePath) && File (imagePath).existsAsFile())
            imageSource = ImageFileFormat::loadFrom (File (imagePath)).convertedToFormat (Image::ARGB);
    }
    drawingNow = false;
    rebuildNow();
    notifyCanvas();
    notifySettings();
    return true;
}

bool Model::applySession (int index)
{
    if (index < 0 || index >= (int) sessions.size()) return false;
    activeSession = index;
    auto& e = sessions[(size_t) index];
    if (e.file.existsAsFile())   // picking it again reloads the file as saved
    {
        const var fresh = JSON::parse (e.file.loadFileAsString());
        if (isSessionObject (fresh)) e.data = fresh;
    }
    if (e.data.isVoid()) { notifyToast ("Session file not found: " + e.file.getFullPathName()); return false; }
    pushUndo (true);
    String err;
    if (! applySessionJson (e.data, err)) { notifyToast (err); return false; }
    notifyToast ("Session loaded: " + e.name);
    return true;
}

void Model::addSavedSession (const File& file, const var& data)
{
    const String name = file.getFileNameWithoutExtension();
    int idx = -1;
    for (size_t i = 0; i < sessions.size(); ++i) if (sessions[i].file == file || sessions[i].name == name) idx = (int) i;
    if (idx < 0) { sessions.push_back ({ name, file, data }); idx = (int) sessions.size() - 1; }
    else sessions[(size_t) idx] = { name, file, data };
    activeSession = idx;
    listeners.call ([] (Listener& l) { l.sessionsChanged(); });
}

void Model::loadSessionFiles (const Array<File>& files)
{
    int added = 0, refused = 0, firstIdx = -1;
    for (auto& f : files)
    {
        const var data = f.hasFileExtension ("json") ? JSON::parse (f.loadFileAsString()) : var();   // keep the var (guide §10)
        if (! isSessionObject (data)) { ++refused; continue; }
        const String name = f.getFileNameWithoutExtension();
        int idx = -1;
        for (size_t i = 0; i < sessions.size(); ++i) if (sessions[i].file == f || sessions[i].name == name) idx = (int) i;
        if (idx < 0) { sessions.push_back ({ name, f, data }); idx = (int) sessions.size() - 1; }
        else sessions[(size_t) idx] = { name, f, data };
        if (firstIdx < 0) firstIdx = idx;
        ++added;
    }
    if (added == 0) { notifyToast ("No valid SonicPen sessions found in the selection."); return; }
    applySession (firstIdx);
    listeners.call ([] (Listener& l) { l.sessionsChanged(); });
    if (added > 1 || refused > 0)
        notifyToast ("Imported " + String (added) + " session(s) into the menu"
                     + (refused > 0 ? " (" + String (refused) + " file(s) are not SonicPen sessions)" : String()) + ".");
}

void Model::removeSession (int index)
{
    if (index < 0 || index >= (int) sessions.size()) return;
    const String name = sessions[(size_t) index].name;
    sessions.erase (sessions.begin() + index);
    if (activeSession == index) activeSession = -1;
    else if (activeSession > index) --activeSession;
    listeners.call ([] (Listener& l) { l.sessionsChanged(); });
    notifyToast ("Removed \"" + name + "\" from the menu (the file is kept).");
}

String Model::suggestedSessionName() const
{
    String what = hasImage && File::isAbsolutePath (imagePath) ? File (imagePath).getFileNameWithoutExtension() : String ("drawing");
    what = File::createLegalFileName (what).replaceCharacter (' ', '_').substring (0, 40);
    return String (SESSION_APP_ID).toLowerCase() + "-" + what + "-" + Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M") + ".json";
}

void Model::defaultsForUi()
{
    tool = Tool::Pen;
    colour = Colour (0xffff5a36);
    size = 8;
    mirror = false;
    guides = true;
    fitCover = false;
    dayPaper = false;
}

void Model::resetToDefault()
{
    for (const auto& d : PARAMS)
        if (auto* prm = apvts.getParameter (d.id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->getDefaultValue());
            prm->endChangeGesture();
        }
    defaultsForUi();
    if (imageSource.isValid()) placeImage();
    rebuildNow();
    notifySettings();
    notifyCanvas();
    notifyToast ("Reset to default: every setting is back (the drawing, the image and the sessions are kept).");
}

void Model::newSession()
{
    pushUndo (true);
    for (const auto& d : PARAMS)
        if (auto* prm = apvts.getParameter (d.id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->getDefaultValue());
            prm->endChangeGesture();
        }
    defaultsForUi();
    drawing.clear (drawing.getBounds());
    imageLayer.clear (imageLayer.getBounds());
    imageSource = {};
    hasImage = false;
    imagePath = {};
    activeSession = -1;
    rebuildNow();
    notifySettings();
    notifyCanvas();
    listeners.call ([] (Listener& l) { l.sessionsChanged(); });
    notifyToast ("New session: empty paper and default settings (undo brings the score back).");
}

// ---------------------------------------------------------------- plugin state
ValueTree Model::toValueTree() const
{
    ValueTree v ("MODEL");
    v.setProperty ("session", JSON::toString (toSessionJson(), true), nullptr);
    // the Session menu (names and files; the files are read again when picked)
    ValueTree ses ("SESSIONS");
    ses.setProperty ("active", activeSession, nullptr);
    for (auto& e : sessions)
    {
        ValueTree t ("SESSION");
        t.setProperty ("name", e.name, nullptr);
        t.setProperty ("file", e.file.getFullPathName(), nullptr);
        ses.appendChild (t, nullptr);
    }
    v.appendChild (ses, nullptr);
    return v;
}

void Model::fromValueTree (const ValueTree& v)
{
    if (! v.hasType ("MODEL")) return;
    if (auto ses = v.getChildWithName ("SESSIONS"); ses.isValid())
    {
        sessions.clear();
        for (auto t : ses)
        {
            const String path = t.getProperty ("file").toString();
            if (! File::isAbsolutePath (path)) continue;
            const File f (path);
            const var data = f.existsAsFile() ? JSON::parse (f.loadFileAsString()) : var();
            sessions.push_back ({ t.getProperty ("name").toString(), f, data });
        }
        activeSession = jlimit (-1, (int) sessions.size() - 1, (int) ses.getProperty ("active", -1));
        listeners.call ([] (Listener& l) { l.sessionsChanged(); });
    }
    const var data = JSON::parse (v.getProperty ("session").toString());
    String err;
    if (data.isObject()) applySessionJson (data, err, false);   // the parameters come with the APVTS state
    undoStack.clear();
}

} // namespace sonicpen
