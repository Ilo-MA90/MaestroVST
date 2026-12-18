#pragma once
#include <juce_graphics/juce_graphics.h>
#include "Parameters.h"

// Everything visual: the layout (in a fixed 1200 x 780 design space) and the drawing.
// The same family as PORTAL: walnut cheeks, brushed brass nameplate, powder-coat panel.
namespace Skin
{
constexpr float W = 1200.0f, H = 780.0f;

namespace Col
{
    const juce::Colour face       { 0xff1f1d1a };
    const juce::Colour legend     { 0xffeae0c8 };
    const juce::Colour legendDim  { 0xffa89c84 };
    const juce::Colour amber      { 0xfff2a93b };
    const juce::Colour lampRed    { 0xffff4a26 };
    const juce::Colour lampAmber  { 0xffffb22e };
    const juce::Colour lampGreen  { 0xff8cff6a };
    const juce::Colour silverHi   { 0xffe4e0d6 };
    const juce::Colour silverLo   { 0xff8f8a80 };
}

void setTypefaces (juce::Typeface::Ptr logoItalic, juce::Typeface::Ptr display,
                   juce::Typeface::Ptr label, juce::Typeface::Ptr labelHeavy);
juce::Font logoFont (float h);
juce::Font displayFont (float h);
juce::Font labelFont (float h);
juce::Font heavyFont (float h);
void setExtraTypefaces (juce::Typeface::Ptr wideFace, juce::Typeface::Ptr toyFace);
juce::Font wideFont (float h);
juce::Font toyFont (float h);

//==============================================================================
// Layout
enum class Kind { Knob, Selector, Toggle, Stepped, Number };

struct ControlLayout
{
    Params::Index param;
    const char* label;
    Kind kind;
    juce::Rectangle<float> widget;
    juce::Rectangle<float> labelArea;
};

struct SectionLayout
{
    const char* title;
    int lamp;
    juce::Rectangle<float> box;
    std::vector<ControlLayout> controls;
    juce::Point<float> lampCentre() const { return { box.getRight() - 18.0f, box.getY() }; }
};

const std::vector<SectionLayout>& sections();
void drawSectionFrame (juce::Graphics&, const SectionLayout&);

const juce::Rectangle<float> stage        { 400.0f, 86.0f, 398.0f, 340.0f };
const juce::Rectangle<float> conductorBox { 430.0f, 132.0f, 338.0f, 236.0f };   // where the penguin lives
const juce::Rectangle<float> statusLcd    { 418.0f, 374.0f, 362.0f, 46.0f };
const juce::Rectangle<float> patternBox   { 46.0f, 616.0f, 1108.0f, 150.0f };
const juce::Rectangle<float> patternGrid  { 58.0f, 634.0f, 1084.0f, 122.0f };

// small lamp beside each channel's name in SOUNDS, flashing on its hits
juce::Point<float> channelLamp (int ch);

//==============================================================================
// Drawing
void setSignature (juce::Image signatureInk);
void paintTextures (juce::Image& img, float scale);
void drawBackground (juce::Graphics&);

void drawKnobBase (juce::Graphics&, juce::Rectangle<float> square);
void drawKnobPointer (juce::Graphics&, juce::Rectangle<float> square, float pos);
void selectorParts (juce::Rectangle<float> bounds, juce::Rectangle<float>& window, juce::Rectangle<float>& knob);
void drawSelector (juce::Graphics&, juce::Rectangle<float> bounds, int index, int numSteps, const juce::String& text);
void drawToggle (juce::Graphics&, juce::Rectangle<float> area, bool on);
void drawLamp (juce::Graphics&, juce::Point<float> centre, float radius, bool on, juce::Colour colour);
void drawRubberButton (juce::Graphics&, juce::Rectangle<float> area, bool down, const juce::String& text);
void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angle);

// LCD glass + seven-segment numbers (number boxes, status)
void drawLcdGlass (juce::Graphics&, juce::Rectangle<float> r, bool lit);
void drawLcdNumber (juce::Graphics&, juce::Rectangle<float> area, const juce::String& digits, int cells, float digitH, float alpha = 1.0f);
void drawLcdText (juce::Graphics&, const juce::String& t, juce::Rectangle<float> r, float size,
                  juce::Justification j = juce::Justification::centredLeft, float alpha = 1.0f);

struct Status
{
    bool playing = false;
    int bar = 1, beat = 1, num = 4, den = 4;
    double bpm = 120.0;
    int state = 1;             // 0 silent, 1 clicking, 2 counting
    int countWord = 0;
    int entryBar = -1;
    float beatGlow = 0.0f;     // 1 on the beat, fading
};
void drawStatus (juce::Graphics&, const Status&);

// The conductor. phase = beats since the bar started (fractional), num = beats in the bar.
struct ConductorPose
{
    bool playing = false;
    double beatPos = 0.0;      // position within the bar in beats
    int num = 4;
    int state = 1;             // 0 waiting (silent), 1 conducting, 2 counting in
    int countWord = 0;         // the number being spoken (0 = none)
    float wordAge = 1.0f;      // 0 = just spoken
    float blink = 0.0f;        // 0..1 eyelid
    double time = 0.0;         // seconds, for idle sway
    int den = 4;
    float beatSec = 0.5f;      // how long one beat lasts: quick beats are conducted in their groups
    int groups[32] {};         // the bar's groups for conducting (e.g. 2,2,3)
    int numGroups = 0;         // 0 = work them out from the metre
    int conduct = 0;           // Params::ConductMode: AUTO, ALL BEATS, MAIN BEATS
};
// where the conductor's hand is on the beat pattern (x: + = our right, y: + = down; about -1..1)
juce::Point<float> handPattern (const ConductorPose&);
void drawConductor (juce::Graphics&, juce::Rectangle<float> area, const ConductorPose&);

// ---- The conductor is a cut-out puppet: each part is a separate picture with a pivot.
// Hand-drawn PNGs (4x the sizes below, transparent) replace the built-in vector parts when present.
enum class Part
{
    Body, HeadRest, HeadBlink, HeadReady, HeadSpeak, ArmBaton, Baton, ArmFree, Bubble, Podium,
    Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9, Digit10, Digit11, Digit12, NumParts
};
struct PartSpec
{
    const char* file;               // art_<name>.png
    const char* what;
    float w, h;                     // canvas in design units (PNG = 4x)
    juce::Point<float> pivot;       // the point that is pinned to the puppet (canvas units)
    juce::Point<float> anchor {};   // where the pivot sits, relative to the point between his feet
    juce::Point<float> attach {};   // baton arm: the hand; bubble: where the number goes (canvas units)
};
constexpr float artScale = 4.0f;
const PartSpec& partSpec (Part);
void setPartArt (Part, juce::Image, const PartSpec* placement = nullptr);
void setToggleArt (juce::Image off, juce::Image on);   // photographic switch art: washer centred, washer radius 80 px   // placement: art cut to its own shape
void drawPartVector (juce::Graphics&, Part);     // the built-in version, drawn in canvas units
void drawPart (juce::Graphics&, Part, juce::AffineTransform canvasToWorld);
void drawPodium (juce::Graphics&, juce::Point<float> topCentre);

// The beat keys: one chunky plastic key per beat (ACCENT / BEAT / OFF), a lamp over each,
// the beat's subdivision printed beneath as dots, and the accent groups joined by printed beams.
constexpr int beatMaxBeats = 128;
struct BeatView
{
    int beats = 4;
    int state[beatMaxBeats] {};        // Pattern::State
    int hits[beatMaxBeats] {};         // resolved hits per beat
    bool custom[beatMaxBeats] {};      // has its own subdivision
    int playBeat = -1, playHit = -1;   // sounding now
    float playGlow = 0.0f;
    int hoverBeat = -1;
};
struct BeatLayout { int rows = 1, perRow = 1; float slotW = 0.0f, rowH = 0.0f; };
const juce::Rectangle<float> beatArea      { 212.0f, 636.0f, 926.0f, 118.0f };
const juce::Rectangle<float> subdivisionSel { 72.0f, 638.0f, 116.0f, 96.0f };   // the SUBDIVISION selector on the plate
BeatLayout layoutBeats (int beats);
juce::Rectangle<float> beatSlot (const BeatLayout&, int beat);
juce::Rectangle<float> beatKey (const BeatLayout&, int beat);
const juce::Rectangle<float> groupKey { 968.0f, 608.0f, 176.0f, 18.0f };   // ACCENTS 2+2+3 on the pattern frame
void drawGroupKey (juce::Graphics&, const juce::String& grouping, bool hover);
void drawPatternPlate (juce::Graphics&);   // static: part of the background
void drawBeats (juce::Graphics&, const BeatView&);
}
