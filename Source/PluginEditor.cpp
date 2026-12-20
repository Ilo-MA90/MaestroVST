#include "PluginEditor.h"
#include "BinaryData.h"
#include "FeltArt.h"

namespace
{
juce::Typeface::Ptr tf (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); }

void loadFontsOnce()
{
    static bool done = false;
    if (done) return;
    done = true;
    Skin::setTypefaces (tf (BinaryData::bitter_italic_ttf, BinaryData::bitter_italic_ttfSize),
                        tf (BinaryData::anton_ttf, BinaryData::anton_ttfSize),
                        tf (BinaryData::montserrat_semibold_ttf, BinaryData::montserrat_semibold_ttfSize),
                        tf (BinaryData::montserrat_extrabold_ttf, BinaryData::montserrat_extrabold_ttfSize));
    Skin::setExtraTypefaces (tf (BinaryData::archivo_black_ttf, BinaryData::archivo_black_ttfSize), nullptr);

    // hand-drawn puppet parts: any art_<part>.png that was built in replaces the drawn-in version
    for (int i = 0; i < (int) Skin::Part::NumParts; ++i)
    {
        const auto part = (Skin::Part) i;
        const juce::String name = juce::String ("art_") + Skin::partSpec (part).file + "_png";
        int size = 0;
        if (const auto* data = BinaryData::getNamedResource (name.toRawUTF8(), size))
        {
            // the felt penguin's parts come with their own measured placement
            const Skin::PartSpec* placement = nullptr;
            Skin::PartSpec felt;
            for (const auto& e : FeltArt::entries)
                if (juce::String (e.file) == Skin::partSpec (part).file)
                {
                    felt = Skin::partSpec (part);
                    felt.w = e.w; felt.h = e.h; felt.pivot = { e.px, e.py };
                    felt.anchor = { e.ax, e.ay }; felt.attach = { e.tx, e.ty };
                    placement = &felt;
                }
            Skin::setPartArt (part, juce::ImageCache::getFromMemory (data, size), placement);
        }
    }
    // the switches, cut from the reference photo
    Skin::setToggleArt (juce::ImageCache::getFromMemory (BinaryData::art_toggle_off_png, BinaryData::art_toggle_off_pngSize),
                        juce::ImageCache::getFromMemory (BinaryData::art_toggle_on_png, BinaryData::art_toggle_on_pngSize));
}

float physicalScale (juce::Graphics& g)
{
    return juce::jlimit (0.5f, 6.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
}

const juce::Point<float> tempoLampPos { 1087.0f, 31.0f };
const juce::Colour laneColour[3] { Skin::Col::lampRed, juce::Colour (0xfffff3d6), juce::Colour (0xff4fb093) };   // the pin colours: red, white, green
} // namespace

//==============================================================================
MaestroLookAndFeel::MaestroLookAndFeel()
{
    setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xff0b0a09));
    setColour (juce::BubbleComponent::outlineColourId, Skin::Col::amber.withAlpha (0.6f));
    setColour (juce::TooltipWindow::textColourId, Skin::Col::amber);
    setColour (juce::Slider::textBoxTextColourId, Skin::Col::amber);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1b1916));
    setColour (juce::PopupMenu::textColourId, Skin::Col::legend);
    setColour (juce::PopupMenu::headerTextColourId, Skin::Col::legendDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Skin::Col::amber);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff1b1916));
}

void MaestroLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& slider)
{
    const juce::Rectangle<float> r ((float) x, (float) y, (float) w, (float) h);
    if (slider.getProperties()["selector"])
    {
        const auto value = slider.getValue();
        const int steps = (int) std::round (slider.getMaximum() - slider.getMinimum()) + 1;
        Skin::drawSelector (g, r, (int) std::round (value - slider.getMinimum()), steps, slider.getTextFromValue (value).toUpperCase());
        return;
    }
    const float side = juce::jmin (r.getWidth(), r.getHeight());
    const auto sq = r.withSizeKeepingCentre (side, side);
    const float scale = physicalScale (g);
    const int px = juce::roundToInt (side * scale);
    auto& img = knobCache[px];
    if (img.isNull())
    {
        img = juce::Image (juce::Image::ARGB, px, px, true);
        juce::Graphics kg (img);
        kg.addTransform (juce::AffineTransform::scale ((float) px / side));
        Skin::drawKnobBase (kg, { 0.0f, 0.0f, side, side });
    }
    g.setOpacity (1.0f);
    g.drawImage (img, sq);
    Skin::drawKnobPointer (g, sq, pos);
}

void MaestroLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    Skin::drawToggle (g, b.getLocalBounds().toFloat(), b.getToggleState());
}

void MaestroLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool, bool down)
{
    Skin::drawRubberButton (g, b.getLocalBounds().toFloat().reduced (2.0f, 1.0f), down, b.getButtonText());
}

//==============================================================================
SelectorSlider::SelectorSlider()
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    getProperties().set ("selector", true);
    setMouseDragSensitivity (160);
}

void SelectorSlider::mouseDown (const juce::MouseEvent& e)
{
    juce::Rectangle<float> window, knob;
    Skin::selectorParts (getLocalBounds().toFloat(), window, knob);
    if (e.mods.isPopupMenu() || window.contains (e.position))
    {
        juce::PopupMenu menu;
        const int steps = (int) std::round (getMaximum() - getMinimum()) + 1;
        for (int i = 0; i < steps; ++i)
        {
            const double v = getMinimum() + i;
            menu.addItem (i + 1, getTextFromValue (v), true, std::abs (getValue() - v) < 0.5);
        }
        addExtraMenuItems (menu);
        juce::Component::SafePointer<SelectorSlider> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                            [safe] (int result)
                            {
                                if (safe == nullptr || result <= 0) return;
                                if (result >= 1000) { safe->extraMenuItemChosen (result); return; }
                                safe->setValue (safe->getMinimum() + result - 1, juce::sendNotificationSync);
                            });
        return;
    }
    juce::Slider::mouseDown (e);
}

SoundSelector::SoundSelector (MaestroProcessor& p, int ch) : processor (p), channel (ch)
{
    textFromValueFunction = [this] (double v)
    {
        const int i = juce::roundToInt (v);
        if (i == Params::YourSample)
        {
            const auto n = processor.userSampleName (channel);
            return n.isNotEmpty() ? n.toUpperCase().substring (0, 12) : juce::String ("YOUR SAMPLE");
        }
        return Params::soundNames[i];
    };
}

void SoundSelector::addExtraMenuItems (juce::PopupMenu& m)
{
    m.addSeparator();
    m.addItem (1000, "LOAD YOUR SAMPLE...");
}

void SoundSelector::extraMenuItemChosen (int)
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a sound for " + Params::channelNames[channel],
                                                   juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3");
    juce::Component::SafePointer<SoundSelector> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr) return;
                              const auto f = fc.getResult();
                              if (f.existsAsFile() && safe->processor.loadUserSample (safe->channel, f))
                              {
                                  safe->setValue (Params::YourSample, juce::sendNotificationSync);
                                  safe->repaint();
                              }
                          });
}

//==============================================================================
NumberBox::NumberBox (juce::RangedAudioParameter& p, juce::UndoManager* um)
    : param (p), attachment (p, [this] (float) { repaint(); }, um)
{
    minus.setButtonText ("-");
    plus.setButtonText ("+");
    for (auto* b : { &minus, &plus })
    {
        b->setRepeatSpeed (380, 70);
        b->setMouseCursor (juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible (*b);
    }
    minus.onClick = [this] { step (-1); };
    plus.onClick = [this] { step (1); };
    attachment.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

int NumberBox::value() const { return juce::roundToInt (param.convertFrom0to1 (param.getValue())); }

void NumberBox::setValue (int v)
{
    const auto& r = param.getNormalisableRange();
    attachment.setValueAsCompleteGesture ((float) juce::jlimit ((int) r.start, (int) r.end, v));
}

void NumberBox::step (int d) { setValue (value() + d); }

void NumberBox::resized()
{
    auto b = getLocalBounds().toFloat();
    lcd = b.removeFromTop (30.0f).reduced (3.0f, 2.0f);
    b.removeFromTop (6.0f);
    auto left = b.removeFromLeft (b.getWidth() * 0.5f);
    minus.setBounds (left.reduced (2.0f, 0.0f).toNearestInt());
    plus.setBounds (b.reduced (2.0f, 0.0f).toNearestInt());
}

void NumberBox::paint (juce::Graphics& g)
{
    Skin::drawLcdGlass (g, lcd, active);
    Skin::drawLcdNumber (g, lcd.reduced (5.0f, 3.0f), juce::String (value()), 3, 18.0f, active ? 1.0f : 0.3f);
}

void NumberBox::mouseDown (const juce::MouseEvent&) { dragStart = value(); }
void NumberBox::mouseDrag (const juce::MouseEvent& e) { setValue (dragStart - e.getDistanceFromDragStartY() / 6); }
void NumberBox::mouseDoubleClick (const juce::MouseEvent&) { attachment.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue())); }
void NumberBox::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { step (w.deltaY > 0 ? 1 : (w.deltaY < 0 ? -1 : 0)); }

//==============================================================================
static_assert (Skin::beatMaxBeats == Pattern::maxBeats, "the beat view and the pattern must agree");

namespace
{
int knobSubdivision (MaestroProcessor& p)
{
    const int i = juce::roundToInt (p.apvts.getRawParameterValue (Params::id (Params::subdivision))->load());
    return Params::subdivisionHits[juce::jlimit (0, 9, i)];
}
}

PatternGrid::PatternGrid (MaestroProcessor& p) : processor (p)
{
    setBounds (Skin::beatArea.expanded (4.0f).toNearestInt());
    refreshFromPattern (4);
}

void PatternGrid::refreshFromPattern (int beats)
{
    view.beats = juce::jlimit (1, Pattern::maxBeats, beats);
    const int sub = knobSubdivision (processor);
    for (int b = 0; b < Pattern::maxBeats; ++b)
    {
        const auto w = processor.pattern.beat (b);
        view.state[b] = Pattern::stateOf (w);
        view.custom[b] = Pattern::isCustom (w);
        view.hits[b] = Pattern::hitsOf (Pattern::resolve (w, sub));
    }
    repaint();
}

void PatternGrid::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY()));
    Skin::drawBeats (g, view);
}

int PatternGrid::findBeat (juce::Point<float> p) const
{
    const auto L = Skin::layoutBeats (view.beats);
    for (int b = 0; b < view.beats; ++b)
        if (Skin::beatSlot (L, b).contains (p)) return b;
    return -1;
}

void PatternGrid::mouseDown (const juce::MouseEvent& e)
{
    const int b = findBeat (e.position + getPosition().toFloat());
    if (b < 0) return;
    if (e.mods.isPopupMenu()) { showBeatMenu (b); return; }
    // BEAT -> ACCENT -> OFF -> BEAT
    const int now = Pattern::stateOf (processor.pattern.beat (b));
    paintState = now == Pattern::Beat ? Pattern::Accent : now == Pattern::Accent ? Pattern::Off : Pattern::Beat;
    processor.pattern.setState (b, paintState);
    refreshFromPattern (view.beats);
}

void PatternGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (paintState < 0) return;
    const int b = findBeat (e.position + getPosition().toFloat());
    if (b >= 0 && Pattern::stateOf (processor.pattern.beat (b)) != paintState)
    {
        processor.pattern.setState (b, paintState);
        refreshFromPattern (view.beats);
    }
}

void PatternGrid::mouseMove (const juce::MouseEvent& e)
{
    const int b = findBeat (e.position + getPosition().toFloat());
    if (b != view.hoverBeat)
    {
        view.hoverBeat = b;
        setMouseCursor (b >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void PatternGrid::mouseExit (const juce::MouseEvent&)
{
    view.hoverBeat = -1;
    paintState = -1;
    repaint();
}

void PatternGrid::showBeatMenu (int beat)
{
    auto& pat = processor.pattern;
    const auto w = pat.beat (beat);
    const int state = Pattern::stateOf (w);
    juce::PopupMenu m, sub;
    sub.addItem (200, "FOLLOW THE SUBDIVISION KNOB", true, ! Pattern::isCustom (w));
    sub.addSeparator();
    for (int n = 1; n <= Pattern::maxHits; ++n)
    {
        if (n == 9) sub.addColumnBreak();
        sub.addItem (100 + n, n == 1 ? juce::String ("NONE") : juce::String (n) + " PER BEAT", true, Pattern::isCustom (w) && Pattern::hitsOf (w) == n);
    }
    m.addSectionHeader ("BEAT " + juce::String (beat + 1));
    m.addItem (1, "ACCENT", true, state == Pattern::Accent);
    m.addItem (2, "BEAT", true, state == Pattern::Beat);
    m.addItem (3, "OFF", true, state == Pattern::Off);
    m.addSeparator();
    m.addSubMenu ("THIS BEAT'S SUBDIVISION", sub);
    m.addSeparator();
    m.addItem (4, "RESET ALL BEATS (PLAIN CLICK)");

    juce::Component::SafePointer<PatternGrid> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, beat] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto& p = safe->processor.pattern;
        if (r == 1)        p.setState (beat, Pattern::Accent);
        else if (r == 2)   p.setState (beat, Pattern::Beat);
        else if (r == 3)   p.setState (beat, Pattern::Off);
        else if (r == 4)   p.setDefault();
        else if (r == 200) p.clearCustom (beat);
        else if (r > 100)  p.setCustom (beat, r - 100);
        safe->refreshFromPattern (safe->view.beats);
    });
}

//==============================================================================
FrontPanel::FrontPanel (MaestroProcessor& p) : processor (p), grid (p)
{
    loadFontsOnce();
    Skin::setSignature (juce::ImageCache::getFromMemory (BinaryData::signature_png, BinaryData::signature_pngSize));
    setLookAndFeel (&lnf);
    setSize ((int) Skin::W, (int) Skin::H);
    setOpaque (true);

    for (const auto& section : Skin::sections())
        for (const auto& ctl : section.controls)
        {
            const auto* id = Params::ids[ctl.param];
            juce::Component* made = nullptr;
            if (ctl.kind == Skin::Kind::Toggle)
            {
                auto t = std::make_unique<juce::ToggleButton>();
                buttonAttachments.push_back (std::make_unique<APVTS::ButtonAttachment> (processor.apvts, id, *t));
                made = t.get();
                widgets.push_back (std::move (t));
            }
            else if (ctl.kind == Skin::Kind::Number)
            {
                auto nb = std::make_unique<NumberBox> (*processor.apvts.getParameter (id));
                if (ctl.param == Params::countWait)  waitBox = nb.get();
                if (ctl.param == Params::countEntry) entryBox = nb.get();
                made = nb.get();
                widgets.push_back (std::move (nb));
            }
            else
            {
                std::unique_ptr<juce::Slider> s;
                if (ctl.param == Params::sndA || ctl.param == Params::sndB || ctl.param == Params::sndC)
                    s = std::make_unique<SoundSelector> (processor, (ctl.param - Params::sndA) / 4);
                else if (ctl.kind == Skin::Kind::Selector)
                    s = std::make_unique<SelectorSlider>();
                else
                {
                    s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
                    s->setPopupDisplayEnabled (true, true, this);
                }
                sliderAttachments.push_back (std::make_unique<APVTS::SliderAttachment> (processor.apvts, id, *s));
                if (auto* param = processor.apvts.getParameter (id))
                    s->setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
                made = s.get();
                widgets.push_back (std::move (s));
            }
            made->setBounds (ctl.widget.toNearestInt());
            addAndMakeVisible (made);
        }

    addAndMakeVisible (grid);

    {
        auto sel = std::make_unique<SelectorSlider>();
        sel->setBounds (Skin::subdivisionSel.toNearestInt());
        sliderAttachments.push_back (std::make_unique<APVTS::SliderAttachment> (processor.apvts, Params::id (Params::subdivision), *sel));
        sel->setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (*sel);
        widgets.push_back (std::move (sel));
    }

    groupArea.setBounds (Skin::groupKey.toNearestInt());
    groupArea.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    groupArea.onClick = [this] { showGroupMenu(); };
    addAndMakeVisible (groupArea);

    startMs = juce::Time::getMillisecondCounterHiRes();
    nextBlinkMs = startMs + 2500.0;
}

FrontPanel::~FrontPanel()
{
    Skin::setSignature ({});
    setLookAndFeel (nullptr);
}

// Groupings that fit the bar: Logic doesn't pass its beat grouping to plugins, so it's chosen here.
namespace
{
void compositions (int left, juce::Array<int>& cur, juce::Array<juce::Array<int>>& out, int limit)
{
    if (out.size() >= limit) return;
    if (left == 0) { if (cur.size() > 1) out.add (cur); return; }
    for (int part : { 2, 3 })
        if (part <= left)
        {
            cur.add (part);
            compositions (left - part, cur, out, limit);
            cur.removeLast();
        }
}
juce::String joinGroups (const juce::Array<int>& g)
{
    juce::StringArray s;
    for (int v : g) s.add (juce::String (v));
    return s.joinIntoString ("+");
}
juce::Array<int> parseGroups (const juce::String& text)
{
    juce::Array<int> g;
    for (auto& t : juce::StringArray::fromTokens (text.retainCharacters ("0123456789+ ,"), "+ ,", ""))
        if (t.getIntValue() > 0) g.add (t.getIntValue());
    return g;
}
}

void FrontPanel::chooseGrouping (const juce::Array<int>& groups)
{
    const int num = juce::jlimit (1, Pattern::maxBeats, processor.conductor.display.num.load());
    processor.pattern.applyGrouping (groups, num);
}

void FrontPanel::showGroupMenu()
{
    const int num = juce::jlimit (1, Pattern::maxBeats, processor.conductor.display.num.load());
    juce::Array<juce::Array<int>> options;

    // short bars: every split into 2s and 3s. Long bars: the even ones (all 2s, all 3s, all 4s), then a few mixes.
    juce::Array<int> cur;
    juce::Array<juce::Array<int>> mixes;
    if (num <= 12) compositions (num, cur, mixes, 40);
    for (int size : { 2, 3, 4 })
        if (num % size == 0 && num > size)
        {
            juce::Array<int> even;
            for (int i = 0; i < num / size; ++i) even.add (size);
            bool dup = false;
            for (auto& m : mixes) dup = dup || m == even;
            if (! dup) options.add (even);
        }
    for (auto& m : mixes) options.addIfNotAlreadyThere (m);

    juce::PopupMenu m;
    m.addSectionHeader ("ACCENTS IN " + juce::String (num) + "/" + juce::String (processor.conductor.display.den.load()));
    m.addItem (1, "ON BEAT 1 ONLY", true, lastGrouping == juce::String (num));
    if (! options.isEmpty()) m.addSeparator();
    for (int i = 0; i < options.size(); ++i)
    {
        if (i > 0 && i % 16 == 0) m.addColumnBreak();
        const auto t = joinGroups (options[i]);
        m.addItem (100 + i, t, true, t == lastGrouping);
    }
    m.addSeparator();
    m.addItem (2, "TYPE A GROUPING...");

    juce::Component::SafePointer<FrontPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&groupArea), [safe, options, num] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r == 1) { safe->chooseGrouping ({ num }); return; }
        if (r >= 100) { safe->chooseGrouping (options[r - 100]); return; }

        auto* w = new juce::AlertWindow ("ACCENT GROUPING",
                                         "Beats in each group, e.g. 2+2+3. They should add up to " + juce::String (num) + ".",
                                         juce::MessageBoxIconType::NoIcon, safe);
        w->addTextEditor ("g", safe->lastGrouping.isEmpty() ? juce::String (num) : safe->lastGrouping);
        w->addButton ("SET", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
        {
            if (safe != nullptr && result == 1)
            {
                const auto g = parseGroups (w->getTextEditorContents ("g"));
                if (! g.isEmpty()) safe->chooseGrouping (g);
            }
        }), true);
    });
}

void FrontPanel::paint (juce::Graphics& g)
{
    const float ps = physicalScale (g);
    if (background.isNull() || ps > backgroundScale * 1.02f || ps < backgroundScale * 0.7f)
    {
        backgroundScale = juce::jlimit (0.5f, 4.0f, ps);
        background = juce::Image (juce::Image::ARGB, (int) (Skin::W * backgroundScale), (int) (Skin::H * backgroundScale), true);
        Skin::paintTextures (background, backgroundScale);
        juce::Graphics bg (background);
        bg.addTransform (juce::AffineTransform::scale (backgroundScale));
        Skin::drawBackground (bg);
    }
    g.setOpacity (1.0f);
    g.drawImage (background, juce::Rectangle<float> (0.0f, 0.0f, Skin::W, Skin::H));

    Skin::drawLamp (g, tempoLampPos, 6.0f, tempoLamp, Skin::Col::lampAmber);
    for (int ch = 0; ch < 3; ++ch)
        Skin::drawLamp (g, Skin::channelLamp (ch), 3.0f, lampOn[ch], laneColour[ch]);

    Skin::drawGroupKey (g, lastGrouping == juce::String (lastGroupNum) ? juce::String ("ON 1") : lastGrouping, false);
    Skin::drawStatus (g, status);
    Skin::drawConductor (g, Skin::conductorBox, pose);
}

void FrontPanel::tick()
{
    auto& d = processor.conductor.display;
    const double now = juce::Time::getMillisecondCounterHiRes();
    const bool playing = d.playing.load();
    const double bpm = juce::jlimit (10.0, 999.0, d.bpm.load());
    const int num = juce::jlimit (1, Pattern::maxBeats, d.num.load()), den = juce::jlimit (1, 128, d.den.load());
    const double beatMs = 60000.0 / bpm * 4.0 / den;

    // where the music is right now: the last block's position, moved on by the time since
    double ppq = d.ppq.load();
    if (playing) ppq += juce::jlimit (0.0, 250.0, now - d.stampMs.load()) / 60000.0 * bpm;
    const double q = 4.0 / den;
    double beatPos = (ppq - d.barStart.load()) / q;
    int bar = d.bar.load();
    if (beatPos >= num) { beatPos -= num; ++bar; }
    beatPos = juce::jmax (0.0, beatPos);

    // conductor
    const int state = d.state.load();
    const int entry = d.entryBar.load();
    pose.playing = playing;
    pose.beatPos = beatPos;
    pose.num = num;
    pose.den = den;
    pose.beatSec = (float) (beatMs / 1000.0);
    pose.conduct = juce::roundToInt (processor.apvts.getRawParameterValue (Params::id (Params::conductMode))->load());
    pose.state = (state == 0 && ! (entry > 0 && bar < entry)) ? 1 : state;   // silent after the count: he keeps conducting
    pose.time = (now - startMs) / 1000.0;
    const double wordAgeMs = now - d.hitMs[3].load();
    pose.countWord = (state == 2 || wordAgeMs < beatMs) ? d.countWord.load() : 0;
    pose.wordAge = (float) juce::jlimit (0.0, 2.0, wordAgeMs / beatMs);
    if (now > nextBlinkMs + 150.0) nextBlinkMs = now + 2200.0 + random.nextFloat() * 4000.0;
    pose.blink = now > nextBlinkMs ? (float) std::sin (juce::MathConstants<double>::pi * (now - nextBlinkMs) / 150.0) : 0.0f;

    // status display
    const double frac = beatPos - std::floor (beatPos);
    status.playing = playing;
    status.bar = bar;
    status.beat = (int) std::floor (beatPos) + 1;
    status.num = num; status.den = den; status.bpm = bpm;
    status.state = state;
    status.entryBar = entry;
    status.countWord = state == 2 ? pose.countWord : 0;   // the number being said, for the screen
    status.beatGlow = (float) juce::jmax (0.0, 1.0 - frac * 2.0);

    // lamps
    bool lampsChanged = false;
    for (int ch = 0; ch < 4; ++ch)
    {
        const double age = now - d.hitMs[ch].load();
        const bool on = playing && age >= 0.0 && age < 90.0;
        if (on != lampOn[ch]) { lampOn[ch] = on; lampsChanged = true; }
    }
    const bool tl = playing && frac < 0.18;
    if (tl != tempoLamp) { tempoLamp = tl; repaint (juce::Rectangle<float> (16.0f, 16.0f).withCentre (tempoLampPos).toNearestInt()); }
    if (lampsChanged)
        for (int ch = 0; ch < 3; ++ch)
            repaint (juce::Rectangle<float> (10.0f, 10.0f).withCentre (Skin::channelLamp (ch)).toNearestInt());

    // the pattern grid: follow edits, the metre, and the hit that's playing
    const int pv = processor.pattern.version.load();
    const int subNow = knobSubdivision (processor);
    if (pv != lastPatternVersion || num != lastBeats || subNow != lastSub || den != lastDen)
    {
        lastPatternVersion = pv;
        lastBeats = num;
        lastDen = den;
        // the conductor shapes his pattern round the same groups as the count
        pose.numGroups = processor.pattern.groupsOf (num, den, true, pose.groups, (int) std::size (pose.groups));
        lastSub = subNow;
        grid.refreshFromPattern (juce::jmin (num, Pattern::maxBeats));
        const auto gtxt = processor.pattern.groupingOf (num);
        if (gtxt != lastGrouping || num != lastGroupNum)
        {
            lastGrouping = gtxt; lastGroupNum = num;
            repaint (Skin::groupKey.expanded (6.0f, 2.0f).toNearestInt());
        }
    }
    int playBeat = -1, playHit = -1;
    float glow = 0.0f;
    if (playing && state == 1)
    {
        const bool twoX = *processor.apvts.getRawParameterValue (Params::id (Params::doubleTime)) > 0.5f;
        const double pb = twoX ? beatPos * 2.0 : beatPos;
        playBeat = ((int) std::floor (pb)) % num;
        if (playBeat < Pattern::maxBeats)
        {
            const int hits = Pattern::hitsOf (Pattern::resolve (processor.pattern.beat (playBeat), subNow));
            const double into = pb - std::floor (pb);
            playHit = juce::jlimit (0, hits - 1, (int) (into * hits));
            glow = (float) juce::jmax (0.0, 1.0 - into * 3.0);   // the key and lamp flash at the start of the beat
        }
    }
    if (playBeat != grid.view.playBeat || playHit != grid.view.playHit || std::abs (glow - grid.view.playGlow) > 0.05f)
    {
        grid.view.playBeat = playBeat; grid.view.playHit = playHit; grid.view.playGlow = glow;
        grid.repaint();
    }

    // count-in boxes: the one that matters for the chosen mode is lit
    const int mode = juce::roundToInt (processor.apvts.getRawParameterValue (Params::id (Params::countMode))->load());
    if (waitBox != nullptr)  waitBox->setActive (mode == Params::CountFromPlay);
    if (entryBox != nullptr) entryBox->setActive (mode == Params::CountAtBar);

    const int presetV = processor.presetVersion.load();
    if (presetV != lastPresetVersion)
    {
        lastPresetVersion = presetV;
        for (auto& w : widgets) w->repaint();
    }

    // the stage animates while playing (and for blinks); otherwise it only needs the frame that shows the stop
    if (playing || pose.blink > 0.0f || wasAnimating)
        repaint (Skin::stage.toNearestInt());
    wasAnimating = playing || pose.blink > 0.0f;
}

//==============================================================================
MaestroEditor::MaestroEditor (MaestroProcessor& p)
    : AudioProcessorEditor (&p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) Skin::W / (double) Skin::H);
    setResizeLimits ((int) (Skin::W * 0.6f), (int) (Skin::H * 0.6f), (int) (Skin::W * 1.6f), (int) (Skin::H * 1.6f));
    setSize ((int) (Skin::W * 0.85f), (int) (Skin::H * 0.85f));
    startTimerHz (60);
}

MaestroEditor::~MaestroEditor()
{
    stopTimer();
}

void MaestroEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / Skin::W));
}

juce::AudioProcessorEditor* MaestroProcessor::createEditor()
{
    return new MaestroEditor (*this);
}
