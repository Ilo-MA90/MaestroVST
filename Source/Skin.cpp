#include "Skin.h"
#include "Pattern.h"
#include <optional>

namespace Skin
{
namespace
{
constexpr float startAngle = juce::MathConstants<float>::pi * 1.2f;
constexpr float endAngle   = juce::MathConstants<float>::pi * 2.8f;
constexpr float lightAngle = -0.75f;   // light comes from the top left

juce::Typeface::Ptr tfLogo, tfDisplay, tfLabel, tfHeavy, tfWide, tfToy;
juce::Image signatureImage;

//==============================================================================
// Tiny noise toolkit for the textures (deterministic, so the panel looks the same every time).
float hash2 (int x, int y)
{
    juce::uint32 h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

float valueNoise (float x, float y)
{
    const float fx = std::floor (x), fy = std::floor (y);
    const int xi = (int) fx, yi = (int) fy;
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    const float a = hash2 (xi, yi), b = hash2 (xi + 1, yi), c = hash2 (xi, yi + 1), d = hash2 (xi + 1, yi + 1);
    return a + (b - a) * tx + (c - a) * ty + (a - b - c + d) * tx * ty;
}

float fbm (float x, float y, int octaves = 4)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int o = 0; o < octaves; ++o)
    {
        sum += valueNoise (x, y) * amp;
        norm += amp;
        x *= 2.03f; y *= 2.03f; amp *= 0.5f;
    }
    return sum / norm;
}

juce::Colour blendColour (juce::Colour a, juce::Colour b, float t) { return a.interpolatedWith (b, juce::jlimit (0.0f, 1.0f, t)); }

juce::Font makeFont (juce::Typeface::Ptr tf, float h, bool boldFallback)
{
    if (tf != nullptr)
        return juce::Font (juce::FontOptions (tf).withHeight (h));
    return juce::Font (juce::FontOptions (h, boldFallback ? juce::Font::bold : juce::Font::plain));
}

juce::Point<float> polar (juce::Point<float> c, float r, float a)
{
    return { c.x + r * std::sin (a), c.y - r * std::cos (a) };
}

float textWidth (const juce::Font& f, const juce::String& t)
{
    return juce::GlyphArrangement::getStringWidth (f, t);
}

void drawKnobScale (juce::Graphics& g, juce::Rectangle<float> sq)
{
    const float S = sq.getWidth();
    const auto c = sq.getCentre();
    for (int i = 0; i <= 20; ++i)
    {
        const bool major = i % 2 == 0;
        const float a = startAngle + (endAngle - startAngle) * (float) i / 20.0f;
        const auto p1 = polar (c, S * 0.395f, a);
        const auto p2 = polar (c, S * (major ? 0.445f : 0.425f), a);
        g.setColour (Col::legend.withAlpha (major ? 0.85f : 0.5f));
        g.drawLine ({ p1, p2 }, major ? 1.3f : 0.8f);
    }
    if (S >= 80.0f)
    {
        g.setFont (labelFont (S * 0.085f));
        g.setColour (Col::legendDim);
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (endAngle - startAngle) * (float) i / 10.0f;
            const auto p = polar (c, S * 0.505f, a);
            g.drawText (juce::String (i), juce::Rectangle<float> (14.0f, 10.0f).withCentre (p),
                        juce::Justification::centred, false);
        }
    }
}

void engraveText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f,
                  juce::Colour c, juce::Justification j = juce::Justification::centred)
{
    g.setFont (f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText (t, r.translated (0.0f, 1.0f), j, false);
    g.setColour (c);
    g.drawText (t, r, j, false);
}

using Rows = std::vector<std::vector<std::tuple<Params::Index, const char*, Kind>>>;

SectionLayout makeSectionIn (const char* title, int lamp, juce::Rectangle<float> box, juce::Rectangle<float> content, Rows rows)
{
    SectionLayout s { title, lamp, box, {} };
    const float rowH = content.getHeight() / (float) juce::jmax ((size_t) 1, rows.size());

    for (auto& row : rows)
    {
        auto rowRect = content.removeFromTop (rowH);
        const float cellW = rowRect.getWidth() / (float) row.size();
        for (auto& [param, label, kind] : row)
        {
            auto cell = rowRect.removeFromLeft (cellW);
            auto labelArea = cell.removeFromBottom (14.0f);
            juce::Rectangle<float> widget;
            if (kind == Kind::Knob)
            {
                const float side = juce::jmin (cell.getWidth(), cell.getHeight(), 92.0f);
                widget = cell.withSizeKeepingCentre (side, side);
            }
            else if (kind == Kind::Stepped)
            {
                // a little smaller, to leave room for the position names round it
                const float side = juce::jmin (cell.getWidth() - 30.0f, cell.getHeight() - 30.0f, 88.0f);
                widget = cell.withSizeKeepingCentre (side, side);
            }
            else if (kind == Kind::Selector)
            {
                const float side = juce::jmin (cell.getWidth(), cell.getHeight() - 19.0f, 86.0f);
                const float w = juce::jmax (side, juce::jmin (cell.getWidth() - 4.0f, 88.0f));
                widget = cell.withSizeKeepingCentre (w, side + 19.0f);
            }
            else if (kind == Kind::Number)
            {
                // LCD readout with - and + keys under it
                widget = cell.withSizeKeepingCentre (juce::jmin (cell.getWidth() - 10.0f, 78.0f), 60.0f);
            }
            else
            {
                const float side = juce::jmin (cell.getWidth(), cell.getHeight() - 22.0f, 52.0f);
                widget = cell.withSizeKeepingCentre (side, side);
            }
            s.controls.push_back ({ param, label, kind, widget, labelArea });
        }
    }
    return s;
}

SectionLayout makeSection (const char* title, int lamp, juce::Rectangle<float> box, Rows rows)
{
    return makeSectionIn (title, lamp, box, { box.getX() + 8.0f, box.getY() + 16.0f, box.getWidth() - 16.0f, box.getHeight() - 24.0f }, std::move (rows));
}

const juce::StringArray* stepNames (Params::Index p)
{
    using namespace Params;
    switch (p)
    {
        case countBars:  return &countBarsNames;
        case afterCount: return &afterNames;
        case countStyle: return &countStyleNames;
        case humanLock:  return &lockNames;
        default:         return nullptr;
    }
}
} // namespace

//==============================================================================
void setTypefaces (juce::Typeface::Ptr logoItalic, juce::Typeface::Ptr display,
                   juce::Typeface::Ptr label, juce::Typeface::Ptr labelHeavy)
{
    tfLogo = logoItalic; tfDisplay = display; tfLabel = label; tfHeavy = labelHeavy;
}

juce::Font logoFont (float h)    { return makeFont (tfLogo, h, true); }

juce::Font displayFont (float h) { return makeFont (tfDisplay, h, true); }

juce::Font labelFont (float h)   { return makeFont (tfLabel, h, false); }

juce::Font heavyFont (float h)   { return makeFont (tfHeavy, h, true); }
void setExtraTypefaces (juce::Typeface::Ptr wideFace, juce::Typeface::Ptr toyFace) { tfWide = wideFace; tfToy = toyFace; }
juce::Font wideFont (float h)    { return makeFont (tfWide, h, true).withHorizontalScale (1.28f); }
juce::Font toyFont (float h)     { return makeFont (tfToy, h, true); }
void selectorParts (juce::Rectangle<float> b, juce::Rectangle<float>& window, juce::Rectangle<float>& knob)
{
    window = b.removeFromTop (16.0f);
    window = window.withSizeKeepingCentre (juce::jmin (window.getWidth(), 88.0f), window.getHeight());
    b.removeFromTop (3.0f);
    const float side = juce::jmin (b.getWidth(), b.getHeight());
    knob = juce::Rectangle<float> (side, side).withCentre ({ b.getCentreX(), b.getY() + side * 0.5f });
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, float r, float angle)
{
    // tri-wing: a nickel pan head with three slots at 120 degrees
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (juce::Rectangle<float> (r * 2.3f, r * 2.3f).withCentre (c.translated (0.3f, 0.9f)));
    juce::ColourGradient head (juce::Colour (0xfff2f1ec), c.x - r * 0.5f, c.y - r * 0.7f, juce::Colour (0xff6f6c66), c.x + r * 0.7f, c.y + r * 0.9f, true);
    head.addColour (0.55, juce::Colour (0xffb9b6ae));
    g.setGradientFill (head);
    g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c), juce::jmax (0.5f, r * 0.08f));

    juce::Path wings;
    for (int k = 0; k < 3; ++k)
    {
        const float a = angle + (float) k * juce::MathConstants<float>::twoPi / 3.0f;
        const juce::Point<float> dir (std::sin (a), -std::cos (a));
        const juce::Point<float> side (-dir.y, dir.x);
        const auto tip = c + dir * (r * 0.72f);
        const float w = r * 0.17f;
        juce::Path wing;
        wing.startNewSubPath (c + side * w);
        wing.lineTo (tip + side * (w * 0.8f));
        wing.lineTo (tip - side * (w * 0.8f));
        wing.lineTo (c - side * w);
        wing.closeSubPath();
        wings.addPath (wing);
    }
    wings.addEllipse (juce::Rectangle<float> (r * 0.42f, r * 0.42f).withCentre (c));
    wings.setUsingNonZeroWinding (true);
    g.setColour (juce::Colours::white.withAlpha (0.55f));            // lit lower lip of the recess
    g.fillPath (wings, juce::AffineTransform::translation (r * 0.06f, r * 0.1f));
    g.setColour (juce::Colour (0xff1b1a18));
    g.fillPath (wings);
}

void drawLamp (juce::Graphics& g, juce::Point<float> c, float r, bool on, juce::Colour colour)
{
    if (on)
    {
        juce::ColourGradient halo (colour.withAlpha (0.45f), c.x, c.y, colour.withAlpha (0.0f), c.x + r * 3.4f, c.y, true);
        g.setGradientFill (halo);
        g.fillEllipse (juce::Rectangle<float> (r * 6.8f, r * 6.8f).withCentre (c));
    }
    // chrome bezel
    juce::ColourGradient bez (Col::silverHi, c.x, c.y - r * 1.5f, Col::silverLo.darker (0.5f), c.x, c.y + r * 1.5f, false);
    g.setGradientFill (bez);
    g.fillEllipse (juce::Rectangle<float> (r * 2.9f, r * 2.9f).withCentre (c));
    g.setColour (juce::Colour (0xff0e0d0c));
    g.fillEllipse (juce::Rectangle<float> (r * 2.3f, r * 2.3f).withCentre (c));

    // jewel
    const auto jewel = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
    if (on)
    {
        juce::ColourGradient jg (juce::Colour (0xfffff3d6), c.x - r * 0.3f, c.y - r * 0.35f,
                                 colour.darker (0.5f), c.x + r, c.y + r, true);
        jg.addColour (0.35, colour.brighter (0.3f));
        g.setGradientFill (jg);
    }
    else
    {
        juce::ColourGradient jg (colour.darker (1.6f), c.x - r * 0.3f, c.y - r * 0.35f,
                                 colour.darker (4.0f), c.x + r, c.y + r, true);
        g.setGradientFill (jg);
    }
    g.fillEllipse (jewel);

    // facets + specular
    g.setColour (juce::Colours::white.withAlpha (on ? 0.18f : 0.08f));
    for (int k = 0; k < 6; ++k)
    {
        const float a = (float) k * juce::MathConstants<float>::pi / 3.0f;
        g.drawLine ({ c, polar (c, r * 0.95f, a) }, 0.5f);
    }
    g.setColour (juce::Colours::white.withAlpha (on ? 0.7f : 0.3f));
    g.fillEllipse (juce::Rectangle<float> (r * 0.55f, r * 0.4f).withCentre (c.translated (-r * 0.35f, -r * 0.45f)));
}

void drawSelector (juce::Graphics& g, juce::Rectangle<float> bounds, int index, int numSteps, const juce::String& text)
{
    juce::Rectangle<float> win, sq;
    selectorParts (bounds, win, sq);

    // backlit display window
    g.setColour (juce::Colour (0xff070605));
    g.fillRoundedRectangle (win, 3.0f);
    juce::ColourGradient inner (juce::Colours::black.withAlpha (0.8f), 0.0f, win.getY(),
                                juce::Colours::transparentBlack, 0.0f, win.getY() + 6.0f, false);
    g.setGradientFill (inner);
    g.fillRoundedRectangle (win, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (win.expanded (0.5f), 3.0f, 0.8f);
    g.setFont (heavyFont (10.0f));
    g.setColour (Col::amber.withAlpha (0.35f));
    g.drawText (text, win.translated (0.0f, 0.5f).expanded (1.0f, 0.0f), juce::Justification::centred, true);
    g.setColour (Col::amber);
    g.drawText (text, win, juce::Justification::centred, true);

    const float S = sq.getWidth();
    const auto c = sq.getCentre();
    const int n = juce::jmax (2, numSteps);
    const auto stepAngle = [&] (int k) { return startAngle + (endAngle - startAngle) * (float) k / (float) (n - 1); };

    // position dots
    for (int k = 0; k < n; ++k)
    {
        const auto p = polar (c, S * 0.47f, stepAngle (k));
        const float dr = juce::jmax (1.6f, S * 0.024f);
        if (k == index)
        {
            g.setColour (Col::amber.withAlpha (0.3f));
            g.fillEllipse (juce::Rectangle<float> (dr * 5.0f, dr * 5.0f).withCentre (p));
            g.setColour (Col::amber);
        }
        else
        {
            g.setColour (Col::legendDim.withAlpha (0.7f));
        }
        g.fillEllipse (juce::Rectangle<float> (dr * 2.0f, dr * 2.0f).withCentre (p));
    }

    // the same knurled Moog-style knob as the dials, pointing at the chosen step
    const float a = stepAngle (juce::jlimit (0, n - 1, index));
    drawKnobBase (g, sq);
    drawKnobPointer (g, sq, (a - startAngle) / (endAngle - startAngle));
}

// scratches and pitting on old worn metal, clipped to a shape
void wearMetal (juce::Graphics& g, const juce::Path& shape, int seed, float size, float amount = 1.0f)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (shape);
    const auto r = shape.getBounds();
    const int n = (int) (r.getWidth() * r.getHeight() * 0.06f * amount) + 6;
    for (int i = 0; i < n; ++i)
    {
        const float x = r.getX() + hash2 (seed + i, 31) * r.getWidth(), y = r.getY() + hash2 (seed + i, 37) * r.getHeight();
        const float k = hash2 (seed + i, 41);
        if (k > 0.72f)   // fine scratch
        {
            const float ang = hash2 (seed + i, 43) * 3.14159f, len = size * (0.05f + 0.18f * hash2 (seed + i, 47));
            g.setColour ((hash2 (seed + i, 53) > 0.5f ? juce::Colour (0xfff1e9d8) : juce::Colour (0xff1e1a14)).withAlpha (0.18f + 0.2f * hash2 (seed + i, 59)));
            g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len, 0.45f);
        }
        else             // pit or speck of tarnish
        {
            const float d = 0.4f + size * 0.012f * hash2 (seed + i, 61);
            g.setColour ((k > 0.6f ? juce::Colour (0xffe8dfcc) : juce::Colour (0xff2a2116)).withAlpha (0.15f + 0.25f * hash2 (seed + i, 67)));
            g.fillEllipse (x, y, d, d);
        }
    }
    juce::ColourGradient tarnish (juce::Colour (0x00000000), r.getCentreX(), r.getY(), juce::Colour (0xff4a3a22).withAlpha (0.18f * amount), r.getRight(), r.getBottom(), false);
    g.setGradientFill (tarnish);
    g.fillRect (r);
}

namespace { juce::Image toggleArt[2]; }
void setToggleArt (juce::Image off, juce::Image on) { toggleArt[0] = off; toggleArt[1] = on; }

// an old nickel bat-handle toggle: thick washer, bevelled hex nut, threaded bushing, tapered lever with a ball tip
void drawToggle (juce::Graphics& g, juce::Rectangle<float> area, bool on)
{
    const float s = juce::jmin (area.getWidth(), area.getHeight());
    const auto c = area.getCentre();
    if (const auto& art = toggleArt[on ? 1 : 0]; art.isValid())
    {
        const float k = s * 0.27f / 80.0f;                                          // the washer matches the drawn version's size
        const auto dst = juce::Rectangle<float> ((float) art.getWidth() * k, (float) art.getHeight() * k).withCentre (c);
        juce::Graphics::ScopedSaveState ss (g);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (art, dst);
        return;
    }
    const int seed = (int) (c.x * 3.0f) * 97 + (int) (c.y * 3.0f);
    const juce::Point<float> L { -0.6f, -0.8f };                                   // light from top left
    auto chrome = [] (float t) { t = 0.06f + 0.86f * t; return juce::Colour::fromFloatRGBA (t, t * 0.955f, t * 0.88f, 1.0f); };   // aged nickel, warm

    // thick washer: a dark edge below, a worn flat face
    const float rw = s * 0.27f;
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (juce::Rectangle<float> (rw * 2.12f, rw * 2.12f).withCentre (c.translated (s * 0.02f, s * 0.04f)));
    g.setColour (chrome (0.16f));
    g.fillEllipse (juce::Rectangle<float> (rw * 2.0f, rw * 2.0f).withCentre (c.translated (0.0f, s * 0.018f)));
    {
        juce::Path wface; wface.addEllipse (juce::Rectangle<float> (rw * 2.0f, rw * 2.0f).withCentre (c));
        juce::ColourGradient wg (chrome (0.66f), c.x - rw, c.y - rw, chrome (0.26f), c.x + rw, c.y + rw, false);
        wg.addColour (0.5, chrome (0.46f));
        g.setGradientFill (wg);
        g.fillPath (wface);
        wearMetal (g, wface, seed, s, 1.2f);
        g.setColour (chrome (0.85f).withAlpha (0.5f));
        juce::Path lip; lip.addCentredArc (c.x, c.y, rw - 0.8f, rw - 0.8f, 0.0f, -2.2f, -0.2f, true);
        g.strokePath (lip, juce::PathStrokeType (0.8f));
    }

    // hex nut: bevelled sides lit facet by facet, a broad flat top
    const float rn = s * 0.215f;
    {
        juce::Path sh; sh.addPolygon (c.translated (s * 0.02f, s * 0.035f), 6, rn, 0.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillPath (sh);
    }
    juce::Path nutAll; nutAll.addPolygon (c, 6, rn, 0.0f);
    for (int i = 0; i < 6; ++i)
    {
        const float a0 = (float) i / 6.0f * juce::MathConstants<float>::twoPi, a1 = a0 + juce::MathConstants<float>::twoPi / 6.0f;
        const float mid = 0.5f * (a0 + a1);
        const float nx = std::sin (mid), ny = -std::cos (mid);
        const float lit = juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * (nx * L.x + ny * L.y) / std::hypot (L.x, L.y));
        juce::Path f;
        f.startNewSubPath (polar (c, rn, a0));
        f.lineTo (polar (c, rn, a1));
        f.lineTo (polar (c, rn * 0.8f, a1));
        f.lineTo (polar (c, rn * 0.8f, a0));
        f.closeSubPath();
        g.setColour (chrome (0.12f + 0.8f * lit * lit));
        g.fillPath (f);
    }
    juce::Path top; top.addPolygon (c, 6, rn * 0.8f, 0.0f);
    {
        juce::ColourGradient tg (chrome (0.78f), c.x - rn * 0.6f, c.y - rn * 0.7f, chrome (0.34f), c.x + rn * 0.6f, c.y + rn * 0.7f, false);
        tg.addColour (0.45, chrome (0.56f));
        g.setGradientFill (tg);
        g.fillPath (top);
    }
    wearMetal (g, nutAll, seed + 500, s, 1.4f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.strokePath (nutAll, juce::PathStrokeType (0.6f));
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.strokePath (top, juce::PathStrokeType (0.5f));

    // a turned recess in the nut, then the threaded bushing
    const float rch = rn * 0.68f;
    g.setColour (chrome (0.2f));
    g.drawEllipse (juce::Rectangle<float> (rch * 2.0f, rch * 2.0f).withCentre (c), juce::jmax (0.8f, s * 0.016f));
    const float rb = s * 0.125f;
    for (int i = 0; i < 48; ++i)
    {
        const float a0 = (float) i / 48.0f * juce::MathConstants<float>::twoPi, a1 = a0 + juce::MathConstants<float>::twoPi / 48.0f + 0.01f;
        const float m = 0.5f * (a0 + a1);
        const float t = 0.45f + 0.3f * std::cos (2.0f * (m + 0.65f)) + 0.12f * std::cos (m + 0.65f);
        juce::Path w; w.addPieSegment (juce::Rectangle<float> (rb * 2.0f, rb * 2.0f).withCentre (c), a0, a1, 0.0f);
        g.setColour (chrome (t));
        g.fillPath (w);
    }
    for (int k = 1; k <= 3; ++k)
    {
        const float rr = rb * (0.66f + 0.11f * (float) k);
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        g.drawEllipse (juce::Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c), 0.6f);
    }

    // the dark socket and the rounded pivot sitting in it
    const float rp = rb * 0.6f;
    g.setColour (juce::Colour (0xff060504));
    g.fillEllipse (juce::Rectangle<float> (rp * 2.35f, rp * 2.35f).withCentre (c));
    {
        const auto pr = juce::Rectangle<float> (rp * 2.0f, rp * 2.0f).withCentre (c);
        juce::ColourGradient ball (chrome (0.8f), c.x - rp * 0.4f, c.y - rp * 0.45f, chrome (0.08f), c.x + rp * 0.95f, c.y + rp * 0.95f, true);
        ball.addColour (0.35, chrome (0.5f));
        ball.addColour (0.7, chrome (0.2f));
        g.setGradientFill (ball);
        g.fillEllipse (pr);
    }

    // the lever
    const float dir = on ? -1.0f : 1.0f;
    const float len = s * 0.37f;
    const auto base = c;
    const auto tip = c.translated (0.0f, dir * len);
    const float wb = s * 0.04f, wt = s * 0.054f, rt = s * 0.078f;
    juce::Path lever;
    lever.startNewSubPath (base.x - wb, base.y);
    lever.lineTo (tip.x - wt, tip.y);
    lever.lineTo (tip.x + wt, tip.y);
    lever.lineTo (base.x + wb, base.y);
    lever.cubicTo (base.x + wb, base.y - dir * wb * 0.95f, base.x - wb, base.y - dir * wb * 0.95f, base.x - wb, base.y);
    lever.closeSubPath();
    const auto tipR = juce::Rectangle<float> (rt * 2.0f, rt * 2.0f).withCentre (tip);

    for (int k = 4; k >= 1; --k)   // soft cast shadow, falling down and right
    {
        const float o = (float) k;
        const auto sx = juce::AffineTransform::translation (s * (0.03f + 0.012f * o), s * (0.05f + 0.012f * o));
        g.setColour (juce::Colours::black.withAlpha (0.11f));
        g.fillPath (lever, sx);
        g.fillEllipse (tipR.expanded (o * 0.5f).transformedBy (sx));
    }
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (juce::Rectangle<float> (wb * 2.6f, wb * 2.0f).withCentre (base.translated (s * 0.01f, s * 0.012f)));

    juce::ColourGradient rod (chrome (0.12f), tip.x - wt, 0.0f, chrome (0.16f), tip.x + wt, 0.0f, false);
    rod.addColour (0.18, chrome (0.46f));
    rod.addColour (0.33, chrome (0.86f));
    rod.addColour (0.44, chrome (0.6f));
    rod.addColour (0.68, chrome (0.28f));
    rod.addColour (0.87, chrome (0.5f));
    g.setGradientFill (rod);
    g.fillPath (lever);
    juce::ColourGradient sink (juce::Colours::black.withAlpha (0.4f), base.x, base.y, juce::Colours::transparentBlack, base.x, base.y + dir * len * 0.22f, false);
    g.setGradientFill (sink);
    g.fillPath (lever);
    wearMetal (g, lever, seed + 900, s, 1.6f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.strokePath (lever, juce::PathStrokeType (0.5f));

    // the ball tip
    juce::Path ballP; ballP.addEllipse (tipR);
    juce::ColourGradient dome (chrome (0.88f), tip.x - rt * 0.4f, tip.y - rt * 0.45f, chrome (0.1f), tip.x + rt * 0.9f, tip.y + rt * 0.9f, true);
    dome.addColour (0.35, chrome (0.55f));
    dome.addColour (0.7, chrome (0.22f));
    g.setGradientFill (dome);
    g.fillPath (ballP);
    wearMetal (g, ballP, seed + 1300, s, 2.0f);
    g.setColour (chrome (0.66f).withAlpha (0.55f));
    juce::Path rim; rim.addCentredArc (tip.x, tip.y, rt * 0.86f, rt * 0.86f, 0.0f, 1.9f, 3.0f, true);
    g.strokePath (rim, juce::PathStrokeType (juce::jmax (0.6f, s * 0.012f)));
    g.setColour (juce::Colour (0xfff4ecdc).withAlpha (0.7f));                      // softer, duller specular
    g.fillEllipse (juce::Rectangle<float> (rt * 0.46f, rt * 0.32f).withCentre (tip.translated (-rt * 0.32f, -rt * 0.4f)));
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (tipR, 0.6f);
}

void drawRedButton (juce::Graphics& g, juce::Rectangle<float> area, bool down)
{
    g.setColour (juce::Colour (0xff0d0c0b));
    g.fillRoundedRectangle (area.expanded (3.0f), 6.0f);
    auto cap = area.reduced (1.0f).translated (0.0f, down ? 1.5f : 0.0f);
    juce::ColourGradient cg (juce::Colour (down ? 0xffb63721 : 0xffe5512f), 0.0f, cap.getY(),
                             juce::Colour (0xff7d1a0c), 0.0f, cap.getBottom(), false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (cap, 4.0f);
    g.setColour (juce::Colours::white.withAlpha (down ? 0.1f : 0.28f));
    g.fillRoundedRectangle (cap.withHeight (cap.getHeight() * 0.35f).reduced (3.0f, 2.0f), 3.0f);
}

float dbToNeedle (float vuDb)
{
    const float lin = std::pow (10.0f, juce::jlimit (-30.0f, 6.0f, vuDb) / 20.0f);
    return (lin - 0.1f) / (std::pow (10.0f, 3.0f / 20.0f) - 0.1f);
}

//==============================================================================
void setSignature (juce::Image signatureInk) { signatureImage = signatureInk; }

//==============================================================================
// Per-pixel textures: walnut cheeks, brushed-aluminium nameplate, powder-coated faceplate.
void paintTextures (juce::Image& img, float scale)
{
    juce::Image::BitmapData data (img, juce::Image::BitmapData::readWrite);
    const float inv = 1.0f / scale;

    const juce::Colour walnutDark (0xff2a150a), walnutMid (0xff5c3119), walnutLight (0xff8c5532);
    const juce::Colour face (0xff1f1d1b);

    for (int py = 0; py < data.height; ++py)
    {
        const float y = (float) py * inv;
        for (int px = 0; px < data.width; ++px)
        {
            const float x = (float) px * inv;
            juce::Colour c;

            if (x < 34.0f || x > W - 34.0f)
            {
                // --- walnut: long vertical grain with flowing figure, pores and a varnish sheen
                const float u = x < 34.0f ? x : W - x;                       // 0 at the outer edge
                const float seed = x < 34.0f ? 0.0f : 57.0f;
                const float flow = fbm ((x + seed) * 0.045f, y * 0.0035f, 4) * 7.0f + 0.8f * std::sin (y * 0.009f + seed);
                const float grain = 0.5f + 0.5f * std::sin (((x + seed) * 0.55f + flow) * 2.4f);
                const float figure = fbm ((x + seed) * 0.02f, y * 0.012f, 3);
                float t = 0.25f + 0.45f * figure + 0.3f * std::pow (grain, 3.0f);
                c = t < 0.5f ? blendColour (walnutDark, walnutMid, t * 2.0f) : blendColour (walnutMid, walnutLight, (t - 0.5f) * 2.0f);
                if (hash2 ((int) ((x + seed) * 3.0f), (int) (y * 0.6f)) > 0.975f) c = c.darker (0.35f);   // pores
                const float sheen = 0.13f * std::exp (-std::pow ((u - 12.0f) / 5.0f, 2.0f));             // varnish highlight
                c = c.brighter (sheen);
                const float edge = juce::jmin (u, 34.0f - u);                                            // rounded edges
                if (edge < 4.0f) c = c.darker ((4.0f - edge) * 0.18f);
                c = c.darker (0.1f * std::abs (y / H - 0.5f));
            }
            else if (y < 70.0f)
            {
                // --- the same aged aluminium as the pattern plate: its colour fading down the plate,
                // a tired satin grain, oxidation clouds and old stains, a soft bevel at the edges
                c = blendColour (juce::Colour (0xffcfc9b7), juce::Colour (0xffb1aa95), y / 70.0f);
                float lum = 1.0f;
                lum += (valueNoise (x * 0.012f, y * 2.6f) - 0.5f) * 0.06f;
                lum += (valueNoise (x * 0.08f, y * 9.0f) - 0.5f) * 0.04f;
                lum += 0.05f * std::exp (-std::pow ((y - 24.0f) / 12.0f, 2.0f)) * (0.75f + 0.25f * valueNoise (x * 0.004f, 3.0f));
                lum += (hash2 (px, py) - 0.5f) * 0.03f;
                if (y > 66.0f) lum -= (y - 66.0f) * 0.06f;                                               // bevel
                if (y < 2.0f)  lum += (2.0f - y) * 0.04f;
                c = c.withMultipliedBrightness (juce::jmax (0.0f, lum));
                const float cloud = fbm (x * 0.018f + 40.0f, y * 0.05f, 3);
                if (cloud > 0.55f) c = c.interpolatedWith (juce::Colour (0xff6b5f44), juce::jmin (0.16f, (cloud - 0.55f) * 0.7f));   // stains
                else if (cloud < 0.38f) c = c.interpolatedWith (juce::Colour (0xffe8e2d0), juce::jmin (0.14f, (0.38f - cloud) * 0.6f));   // rubbed bright
            }
            else
            {
                // --- powder-coat: fine tooth, faint mottling, gentle vignette
                const float mott = (fbm (x * 0.01f, y * 0.01f, 3) - 0.5f) * 0.09f;
                const float tooth = (hash2 (px, py) - 0.5f) * 0.10f;
                const float vx = (x - W * 0.5f) / (W * 0.5f), vy = (y - H * 0.55f) / (H * 0.6f);
                const float vig = 1.0f - 0.18f * juce::jmin (1.0f, vx * vx * 0.6f + vy * vy);
                c = face.withMultipliedBrightness (juce::jmax (0.2f, (1.0f + mott + tooth) * vig));
            }
            data.setPixelColour (px, py, c);
        }
    }
}

//==============================================================================
void drawKnobBase (juce::Graphics& g, juce::Rectangle<float> sq)
{
    const float S = sq.getWidth();
    const auto c = sq.getCentre();
    const float rs = S * 0.34f, rc = rs * 0.62f;

    // soft contact shadow + cast shadow (light from top left)
    for (int i = 6; i >= 1; --i)
    {
        const float k = (float) i / 6.0f;
        g.setColour (juce::Colours::black.withAlpha (0.10f * (1.0f - k) + 0.02f));
        g.fillEllipse (juce::Rectangle<float> (rs * (2.0f + 0.55f * k), rs * (2.0f + 0.55f * k)).withCentre (c.translated (S * 0.025f * k, S * 0.05f * k)));
    }

    // knurled skirt: each ridge catches the light differently around the circle
    g.setColour (juce::Colour (0xff121110));
    g.fillEllipse (juce::Rectangle<float> (rs * 2.0f, rs * 2.0f).withCentre (c));
    constexpr int ridges = 96;
    for (int i = 0; i < ridges; ++i)
    {
        const float a = (float) i / (float) ridges * juce::MathConstants<float>::twoPi;
        const float L = 0.5f + 0.5f * std::cos (a - lightAngle);
        const auto ridge = blendColour (juce::Colour (0xff141312), juce::Colour (0xff6e6a63), L * L);
        g.setColour (ridge);
        g.drawLine ({ polar (c, rs * 0.80f, a), polar (c, rs * 0.985f, a) }, juce::jmax (0.8f, S * 0.011f));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        const float a2 = a + juce::MathConstants<float>::pi / (float) ridges;
        g.drawLine ({ polar (c, rs * 0.80f, a2), polar (c, rs * 0.985f, a2) }, juce::jmax (0.5f, S * 0.006f));
    }
    // skirt shoulder: dark anodised ring with a top-left highlight
    juce::ColourGradient shoulder (juce::Colour (0xff3a3733), c.x - rs, c.y - rs, juce::Colour (0xff070706), c.x + rs * 0.7f, c.y + rs * 0.7f, false);
    g.setGradientFill (shoulder);
    g.fillEllipse (juce::Rectangle<float> (rs * 1.6f, rs * 1.6f).withCentre (c));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    juce::Path rim;
    rim.addCentredArc (c.x, c.y, rs * 0.8f, rs * 0.8f, 0.0f, lightAngle - 1.2f, lightAngle + 1.2f, true);
    g.strokePath (rim, juce::PathStrokeType (juce::jmax (0.8f, S * 0.012f)));

    // machined aluminium cap: spun finish (conic highlights) + fine rings + chamfer
    constexpr int wedges = 144;
    for (int i = 0; i < wedges; ++i)
    {
        const float a0 = (float) i / (float) wedges * juce::MathConstants<float>::twoPi;
        const float a1 = (float) (i + 1) / (float) wedges * juce::MathConstants<float>::twoPi + 0.01f;
        const float mid = 0.5f * (a0 + a1);
        float lum = 0.60f + 0.20f * std::cos (2.0f * (mid - lightAngle)) + 0.08f * std::cos (mid - lightAngle);
        lum += (hash2 (i, 7) - 0.5f) * 0.05f;
        juce::Path wedge;
        wedge.addPieSegment (juce::Rectangle<float> (rc * 2.0f, rc * 2.0f).withCentre (c), a0, a1, 0.0f);
        g.setColour (juce::Colour::fromFloatRGBA (lum, lum * 0.99f, lum * 0.96f, 1.0f));
        g.fillPath (wedge);
    }
    for (int k = 1; k <= 16; ++k)
    {
        const float rr = rc * (float) k / 16.5f;
        g.setColour ((k % 2 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha (0.035f));
        g.drawEllipse (juce::Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c), 0.6f);
    }
    juce::ColourGradient chamfer (juce::Colours::white.withAlpha (0.75f), c.x - rc, c.y - rc,
                                  juce::Colours::black.withAlpha (0.6f), c.x + rc, c.y + rc, false);
    g.setGradientFill (chamfer);
    juce::Path edge;
    edge.addEllipse (juce::Rectangle<float> (rc * 2.0f, rc * 2.0f).withCentre (c));
    g.strokePath (edge, juce::PathStrokeType (juce::jmax (1.0f, S * 0.016f)));
    juce::ColourGradient spec (juce::Colours::white.withAlpha (0.45f), c.x - rc * 0.4f, c.y - rc * 0.5f,
                               juce::Colours::white.withAlpha (0.0f), c.x - rc * 0.4f + rc * 0.45f, c.y - rc * 0.5f, true);
    g.setGradientFill (spec);
    g.fillEllipse (juce::Rectangle<float> (rc * 0.9f, rc * 0.9f).withCentre (c.translated (-rc * 0.4f, -rc * 0.5f)));
}

void drawKnobPointer (juce::Graphics& g, juce::Rectangle<float> sq, float pos)
{
    const float S = sq.getWidth();
    const auto c = sq.getCentre();
    const float rs = S * 0.34f, rc = rs * 0.62f;
    const float a = startAngle + juce::jlimit (0.0f, 1.0f, pos) * (endAngle - startAngle);

    // cream index line on the skirt
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawLine ({ polar (c, rc * 1.12f, a).translated (0.0f, 0.8f), polar (c, rs * 0.95f, a).translated (0.0f, 0.8f) }, juce::jmax (2.0f, S * 0.03f));
    g.setColour (Col::legend);
    g.drawLine ({ polar (c, rc * 1.12f, a), polar (c, rs * 0.95f, a) }, juce::jmax (2.0f, S * 0.03f));
    // engraved groove on the cap (dark cut with a lit lower lip)
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.drawLine ({ polar (c, rc * 0.2f, a).translated (0.5f, 0.7f), polar (c, rc * 0.88f, a).translated (0.5f, 0.7f) }, 1.0f);
    g.setColour (juce::Colour (0xff1c1b19));
    g.drawLine ({ polar (c, rc * 0.2f, a), polar (c, rc * 0.88f, a) }, juce::jmax (1.4f, S * 0.02f));
}

namespace
{
const juce::Colour lcdInk (0xff1e261c);

// seven-segment digit: bit 0..6 = a b c d e f g
int segmentsFor (juce::juce_wchar c)
{
    switch (c)
    {
        case '0': return 0x3f; case '1': return 0x06; case '2': return 0x5b; case '3': return 0x4f;
        case '4': return 0x66; case '5': return 0x6d; case '6': return 0x7d; case '7': return 0x07;
        case '8': return 0x7f; case '9': return 0x6f; case '-': return 0x40;
        default: return 0;
    }
}

void drawDigit (juce::Graphics& g, juce::Rectangle<float> cell, int segs, bool dot, bool plus)
{
    const float w = cell.getWidth(), h = cell.getHeight(), t = juce::jmax (1.2f, w * 0.19f), gap = t * 0.18f;
    const float x0 = cell.getX(), y0 = cell.getY(), ym = y0 + h * 0.5f;
    auto hSeg = [&] (float y)
    {
        juce::Path p;
        p.startNewSubPath (x0 + gap + t * 0.5f, y);
        p.lineTo (x0 + gap + t, y - t * 0.5f); p.lineTo (x0 + w - gap - t, y - t * 0.5f);
        p.lineTo (x0 + w - gap - t * 0.5f, y); p.lineTo (x0 + w - gap - t, y + t * 0.5f);
        p.lineTo (x0 + gap + t, y + t * 0.5f); p.closeSubPath();
        return p;
    };
    auto vSeg = [&] (float x, float ya, float yb)
    {
        juce::Path p;
        p.startNewSubPath (x, ya + gap + t * 0.5f);
        p.lineTo (x + t * 0.5f, ya + gap + t); p.lineTo (x + t * 0.5f, yb - gap - t);
        p.lineTo (x, yb - gap - t * 0.5f); p.lineTo (x - t * 0.5f, yb - gap - t);
        p.lineTo (x - t * 0.5f, ya + gap + t); p.closeSubPath();
        return p;
    };
    const juce::Path seg[7] {
        hSeg (y0 + t * 0.5f), vSeg (x0 + w - t * 0.5f, y0, ym), vSeg (x0 + w - t * 0.5f, ym, y0 + h),
        hSeg (y0 + h - t * 0.5f), vSeg (x0 + t * 0.5f, ym, y0 + h), vSeg (x0 + t * 0.5f, y0, ym), hSeg (ym) };
    const auto slant = juce::AffineTransform::shear (-0.1f, 0.0f).translated (0.1f * ym, 0.0f);   // the classic lean
    for (int k = 0; k < 7; ++k)
    {
        g.setColour (lcdInk.withAlpha ((segs >> k) & 1 ? 0.88f : 0.055f));   // unlit segments still faintly show
        g.fillPath (seg[k], slant);
    }
    if (plus)
    {
        g.setColour (lcdInk.withAlpha (0.88f));
        g.fillPath (vSeg (x0 + w * 0.5f, y0 + h * 0.22f, y0 + h * 0.78f), slant);
    }
    g.setColour (lcdInk.withAlpha (dot ? 0.88f : 0.055f));
    g.fillRect (x0 + w + t * 0.15f, y0 + h - t, t, t);
}

// right-aligned in 'cells' character cells; '.' rides on the previous digit
void drawSegText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, int cells, float digitH)
{
    struct Ch { int segs; bool dot; bool plus; };
    std::vector<Ch> chars;
    for (auto c : text)
    {
        if (c == '.' && ! chars.empty()) { chars.back().dot = true; continue; }
        chars.push_back ({ segmentsFor (c), false, c == '+' });
        if (c == '+') chars.back().segs = 0x40;
    }
    while ((int) chars.size() < cells) chars.insert (chars.begin(), { 0, false, false });
    const float dw = digitH * 0.52f, pitch = dw + digitH * 0.2f;
    float x = area.getRight() - pitch * (float) cells;
    const float y = area.getCentreY() - digitH * 0.5f;
    for (int i = (int) chars.size() - cells; i < (int) chars.size(); ++i, x += pitch)
        drawDigit (g, { x, y, dw, digitH }, chars[(size_t) i].segs, chars[(size_t) i].dot, chars[(size_t) i].plus);
}

void printed (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, float size, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    g.setFont (heavyFont (size).withExtraKerningFactor (0.18f));
    g.setColour (c);
    g.drawText (t, r, j, false);
}

} // namespace

void drawRubberButton (juce::Graphics& g, juce::Rectangle<float> r, bool down, const juce::String& text)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.expanded (1.5f).translated (0.0f, 1.0f), 5.0f);
    const auto cap = r.translated (0.0f, down ? 1.0f : 0.0f);
    juce::ColourGradient cg (juce::Colour (down ? 0xff4a4d52 : 0xff5d6168), 0.0f, cap.getY(), juce::Colour (0xff2e3034), 0.0f, cap.getBottom(), false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (cap, 4.5f);
    // soft moulded sheen fading down the cap, and a fine bright top edge
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (down ? 0.05f : 0.13f), 0.0f, cap.getY(),
                                juce::Colours::white.withAlpha (0.0f), 0.0f, cap.getY() + cap.getHeight() * 0.6f, false);
    g.setGradientFill (sheen);
    g.fillRoundedRectangle (cap.reduced (1.0f), 4.0f);
    g.setColour (juce::Colours::white.withAlpha (down ? 0.08f : 0.2f));
    g.drawLine (cap.getX() + 5.0f, cap.getY() + 0.8f, cap.getRight() - 5.0f, cap.getY() + 0.8f, 0.7f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (cap, 4.5f, 0.6f);
    // the legend moulded into the key: tight lettering, truly centred, with a dark lip under it
    const auto f = heavyFont (9.0f).withExtraKerningFactor (0.06f);
    g.setFont (f);
    const auto tr = cap.translated (0.0f, -0.5f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText (text, tr.translated (0.0f, 1.0f), juce::Justification::centred, false);
    g.setColour (juce::Colour (0xffece8dc));
    g.drawText (text, tr, juce::Justification::centred, false);
}

void drawSectionFrame (juce::Graphics& g, const SectionLayout& s)
{
    g.setColour (Col::legend.withAlpha (0.45f));
    g.drawRoundedRectangle (s.box, 7.0f, 1.2f);

    const auto tf = heavyFont (11.0f).withExtraKerningFactor (0.18f);
    const float tw = textWidth (tf, s.title);
    const juce::Rectangle<float> tr (s.box.getX() + 12.0f, s.box.getY() - 7.0f, tw + 12.0f, 14.0f);
    g.setColour (Col::face);
    g.fillRect (tr);
    if (s.lamp != -2) g.fillEllipse (juce::Rectangle<float> (26.0f, 14.0f).withCentre (s.lampCentre()));
    engraveText (g, s.title, tr, tf, Col::legend);

    for (const auto& ctl : s.controls)
    {
        engraveText (g, ctl.label, ctl.labelArea, labelFont (9.5f).withExtraKerningFactor (0.14f), Col::legend);
        if (ctl.kind == Kind::Knob)
            drawKnobScale (g, ctl.widget);
        else if (ctl.kind == Kind::Stepped)
        {
            // click-stop positions with their names round the knob
            if (const auto* names = stepNames (ctl.param))
            {
                const int n = names->size();
                const auto c = ctl.widget.getCentre();
                const float S = ctl.widget.getWidth();
                g.setFont (heavyFont (7.5f).withExtraKerningFactor (0.12f));
                for (int k = 0; k < n; ++k)
                {
                    const float a = startAngle + (endAngle - startAngle) * (float) k / (float) (n - 1);
                    g.setColour (Col::legend.withAlpha (0.8f));
                    g.drawLine ({ polar (c, S * 0.40f, a), polar (c, S * 0.47f, a) }, 1.3f);
                    // names sit outside the knob; on the sides they hang outwards so they never cover it
                    const auto p = polar (c, S * 0.47f + 9.0f, a);
                    const float sx = std::sin (a);
                    juce::Rectangle<float> r (60.0f, 10.0f);
                    auto just = juce::Justification::centred;
                    if (sx < -0.3f)      { r = r.withPosition (p.x - 62.0f, p.y - 5.0f); just = juce::Justification::centredRight; }
                    else if (sx > 0.3f)  { r = r.withPosition (p.x + 2.0f, p.y - 5.0f);  just = juce::Justification::centredLeft; }
                    else                 { r = r.withCentre (p.translated (0.0f, std::cos (a) > 0.0f ? -4.0f : 4.0f)); }
                    g.setColour (Col::legendDim);
                    g.drawText ((*names)[k], r, just, false);
                }
            }
        }
        else if (ctl.kind == Kind::Toggle)
        {
            const float side = juce::jmin (ctl.widget.getWidth(), ctl.widget.getHeight());
            const auto cc = ctl.widget.getCentre();
            g.setFont (heavyFont (7.5f).withExtraKerningFactor (0.2f));
            g.setColour (Col::legendDim);
            // a two-way switch names its positions (up = the second), otherwise ON / OFF
            const auto* names = stepNames (ctl.param);
            const juce::String up = names != nullptr ? (*names)[1] : juce::String ("ON");
            const juce::String down = names != nullptr ? (*names)[0] : juce::String ("OFF");
            g.drawText (up, juce::Rectangle<float> (70.0f, 10.0f).withCentre (cc.translated (0.0f, -side * 0.5f - 3.0f)), juce::Justification::centred, false);
            g.drawText (down, juce::Rectangle<float> (70.0f, 10.0f).withCentre (cc.translated (0.0f, side * 0.5f + 3.0f)), juce::Justification::centred, false);
        }
    }
}


//==============================================================================
// Maestro layout
const std::vector<SectionLayout>& sections()
{
    using namespace Params;
    using K = Kind;
    static const std::vector<SectionLayout> all {
        makeSection ("SOUNDS", -2, { 46.0f, 92.0f, 342.0f, 330.0f }, {
            { { sndA, "ACCENT", K::Selector }, { volA, "VOLUME", K::Knob }, { pitchA, "PITCH", K::Knob }, { muteA, "MUTE", K::Toggle } },
            { { sndB, "BEAT",   K::Selector }, { volB, "VOLUME", K::Knob }, { pitchB, "PITCH", K::Knob }, { muteB, "MUTE", K::Toggle } },
            { { sndC, "SUB",    K::Selector }, { volC, "VOLUME", K::Knob }, { pitchC, "PITCH", K::Knob }, { muteC, "MUTE", K::Toggle } } }),
        makeSection ("FEEL", -2, { 46.0f, 446.0f, 700.0f, 150.0f }, {
            { { swing, "SWING", K::Knob }, { pocket, "POCKET", K::Knob }, { doubleTime, "2X TIME", K::Toggle },
              { humanMode, "HUMANISE", K::Selector }, { humanAmount, "AMOUNT", K::Knob }, { conductMode, "CONDUCT", K::Selector } } }),
        makeSection ("OUTPUT", -2, { 758.0f, 446.0f, 396.0f, 150.0f }, {
            { { countVol, "VOICE", K::Knob }, { hiCut, "HI-CUT", K::Knob }, { master, "MASTER", K::Knob } } }),
        makeSection ("COUNT-IN", -2, { 812.0f, 92.0f, 342.0f, 330.0f }, {
            { { countMode, "MODE", K::Selector }, { countBars, "LENGTH", K::Toggle }, { afterCount, "AFTER", K::Toggle }, { countClick, "CLICK UNDER", K::Toggle } },
            { { countWait, "WAIT (BARS)", K::Number }, { countEntry, "ENTRY BAR", K::Number }, { countStyle, "COUNT", K::Toggle } } }),
    };
    return all;
}

juce::Point<float> channelLamp (int ch)
{
    const auto& s = sections()[0];
    const auto& lab = s.controls[(size_t) ch * 4].labelArea;
    const float tw = textWidth (labelFont (9.5f).withExtraKerningFactor (0.14f), Params::channelNames[ch]);
    return { lab.getCentreX() - tw * 0.5f - 9.0f, lab.getCentreY() };
}

//==============================================================================
namespace
{
const juce::Colour brassInk (0xff23170c);

void engravedOnBrass (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f, float alpha,
                      juce::Justification j = juce::Justification::centredLeft)
{
    g.setFont (f);
    g.setColour (juce::Colour (0xfffff1d2).withAlpha (0.55f));
    g.drawText (t, r.translated (0.0f, 1.0f), j, false);
    g.setColour (brassInk.withAlpha (alpha));
    g.drawText (t, r, j, false);
}
}

void drawLcdGlass (juce::Graphics& g, juce::Rectangle<float> d, bool lit)
{
    g.setColour (juce::Colour (0xff141210));
    g.fillRoundedRectangle (d.expanded (4.0f), 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawRoundedRectangle (d.expanded (4.5f).translated (0.0f, 0.8f), 5.0f, 0.8f);
    juce::ColourGradient lcd (lit ? juce::Colour (0xffc6cdb4) : juce::Colour (0xff8f977f), d.getX(), d.getY(),
                              lit ? juce::Colour (0xffa9b396) : juce::Colour (0xff7a826a), d.getRight(), d.getBottom(), false);
    g.setGradientFill (lcd);
    g.fillRoundedRectangle (d, 2.0f);
    juce::ColourGradient inner (juce::Colours::black.withAlpha (0.25f), 0.0f, d.getY(), juce::Colours::transparentBlack, 0.0f, d.getY() + 7.0f, false);
    g.setGradientFill (inner);
    g.fillRect (d.withHeight (7.0f));
}

void drawLcdNumber (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& digits, int cells, float digitH, float alpha)
{
    if (alpha < 0.99f) g.beginTransparencyLayer (alpha);
    drawSegText (g, digits, area, cells, digitH);
    if (alpha < 0.99f) g.endTransparencyLayer();
}

void drawLcdText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, float size, juce::Justification j, float alpha)
{
    printed (g, t, r, size, lcdInk.withAlpha (alpha), j);
}

//==============================================================================
void drawBackground (juce::Graphics& g)
{
    // a lifetime of light scratches on the nameplate, like the pattern plate's
    for (int i = 0; i < 90; ++i)
    {
        const float sx = 34.0f + hash2 (i, 1401) * (W - 68.0f), sy = 2.0f + hash2 (i, 1403) * 64.0f;
        const float ang = (hash2 (i, 1405) - 0.5f) * (hash2 (i, 1406) > 0.8f ? 3.0f : 0.35f);
        const float len = 4.0f + 40.0f * hash2 (i, 1407) * hash2 (i, 1408);
        g.setColour ((hash2 (i, 1409) > 0.45f ? juce::Colour (0xfff6f2e6) : juce::Colour (0xff4a4235)).withAlpha (0.10f + 0.14f * hash2 (i, 1411)));
        g.drawLine (sx, sy, sx + std::cos (ang) * len, juce::jlimit (1.0f, 68.0f, sy + std::sin (ang) * len), 0.5f);
    }

    // nameplate shadow and engraving (the metal itself comes from paintTextures)
    juce::ColourGradient hs (juce::Colours::black.withAlpha (0.5f), 0.0f, 70.0f, juce::Colours::transparentBlack, 0.0f, 82.0f, false);
    g.setGradientFill (hs);
    g.fillRect (34.0f, 70.0f, W - 68.0f, 12.0f);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawHorizontalLine (70, 34.0f, W - 34.0f);

    const float x0 = 64.0f;
    const auto nameFont = wideFont (32.0f);
    const float nameW = textWidth (nameFont, "MAESTRO");
    engravedOnBrass (g, "MAESTRO", { x0, 7.0f, nameW + 20.0f, 38.0f }, nameFont, 1.0f);
    {
        const juce::String sub ("CONDUCTED CLICK");
        auto f = heavyFont (8.5f);
        const float plain = textWidth (f, sub);
        const float kern = (nameW - 4.0f - plain) / (8.5f * (float) sub.length());
        engravedOnBrass (g, sub, { x0 + 2.0f, 45.0f, nameW + 20.0f, 12.0f }, f.withExtraKerningFactor (kern), 0.85f);
    }
    const float divX = x0 + nameW + 14.0f;
    g.setColour (juce::Colour (0xfffff1d2).withAlpha (0.5f));
    g.fillRect (divX + 1.0f, 20.0f, 1.0f, 30.0f);
    g.setColour (brassInk.withAlpha (0.55f));
    g.fillRect (divX, 20.0f, 1.2f, 30.0f);
    if (signatureImage.isValid())
    {
        const float sh = 32.0f, sw = sh * (float) signatureImage.getWidth() / (float) signatureImage.getHeight();
        g.setColour (brassInk.withAlpha (0.78f));
        g.drawImage (signatureImage, juce::Rectangle<float> (divX + 14.0f, 35.0f - sh * 0.5f, sw, sh), juce::RectanglePlacement::stretchToFit, true);
    }
    engravedOnBrass (g, "TEMPO", { 1062.0f, 47.0f, 50.0f, 12.0f }, heavyFont (8.0f).withExtraKerningFactor (0.25f), 0.8f);
    drawScrew (g, { 48.0f, 35.0f }, 5.0f, 0.6f);
    drawScrew (g, { W - 48.0f, 35.0f }, 5.0f, 2.1f);

    for (const auto& sec : sections())
        drawSectionFrame (g, sec);

    // the stage: a warm spotlight from above and a pool of light on the boards
    {
        const auto st = stage;
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (st.toNearestInt());
        const float cx = conductorBox.getCentreX();
        juce::ColourGradient beam (juce::Colour (0xffffe2a8).withAlpha (0.10f), cx, st.getY(),
                                   juce::Colour (0xffffe2a8).withAlpha (0.0f), cx, conductorBox.getBottom(), false);
        juce::Path cone;
        cone.startNewSubPath (cx - 40.0f, st.getY());
        cone.lineTo (cx + 40.0f, st.getY());
        cone.lineTo (cx + 150.0f, conductorBox.getBottom());
        cone.lineTo (cx - 150.0f, conductorBox.getBottom());
        cone.closeSubPath();
        g.setGradientFill (beam);
        g.fillPath (cone);
        juce::ColourGradient pool (juce::Colour (0xffffe2a8).withAlpha (0.16f), cx, conductorBox.getBottom() - 4.0f,
                                   juce::Colour (0xffffe2a8).withAlpha (0.0f), cx + 160.0f, conductorBox.getBottom() - 4.0f, true);
        g.setGradientFill (pool);
        g.fillEllipse (juce::Rectangle<float> (320.0f, 34.0f).withCentre ({ cx, conductorBox.getBottom() - 4.0f }));

    }
    drawPodium (g, { conductorBox.getCentreX(), conductorBox.getBottom() - 50.0f });

    // LCD windows (their contents are drawn live)
    drawLcdGlass (g, statusLcd, true);

    // the pattern panel
    {
        SectionLayout pat { "PATTERN", -2, patternBox, {} };
        drawSectionFrame (g, pat);
        drawPatternPlate (g);
    }
}

//==============================================================================
void drawStatus (juce::Graphics& g, const Status& s)
{
    const auto d = statusLcd.reduced (8.0f, 4.0f);
    const float a = s.playing ? 1.0f : 0.55f;
    // BAR
    drawLcdText (g, "BAR", { d.getX(), d.getY() + 1.0f, 40.0f, 9.0f }, 6.5f, juce::Justification::centredLeft, a);
    drawLcdNumber (g, { d.getX(), d.getY() + 11.0f, 58.0f, 26.0f }, juce::String (juce::jlimit (-99, 999, s.bar)), 3, 21.0f, a);
    // BEAT
    drawLcdText (g, "BEAT", { d.getX() + 70.0f, d.getY() + 1.0f, 40.0f, 9.0f }, 6.5f, juce::Justification::centredLeft, a);
    if (s.beat > 99)   // three digits for very long bars
        drawLcdNumber (g, { d.getX() + 68.0f, d.getY() + 14.0f, 42.0f, 20.0f }, juce::String (juce::jlimit (1, 999, s.beat)), 3, 15.0f, a);
    else
        drawLcdNumber (g, { d.getX() + 70.0f, d.getY() + 11.0f, 36.0f, 26.0f }, juce::String (juce::jmax (1, s.beat)), 2, 21.0f, a);

    // state annunciator in the middle
    juce::String tag = "STOPPED";
    if (s.playing)
        tag = s.state == 2 ? "COUNTING IN" : s.state == 0 ? (s.entryBar > 0 && s.bar < s.entryBar ? "WAITING" : "SILENT") : "CLICK";
    if (s.entryBar > 0)
        tag += "   >  " + juce::String (s.entryBar);
    const juce::Rectangle<float> tagR (d.getX() + 122.0f, d.getY() + 2.0f, 122.0f, 14.0f);
    if (s.playing && s.state != 1)
    {
        g.setColour (lcdInk.withAlpha (0.85f));
        g.fillRoundedRectangle (tagR, 2.0f);
        printed (g, tag, tagR, 7.0f, juce::Colour (0xffc6cdb4), juce::Justification::centred);
    }
    else
        printed (g, tag, tagR, 7.0f, lcdInk.withAlpha (a), juce::Justification::centred);

    // beat pips: one per beat, the current one solid (a progress bar once there are too many to count)
    const int n = juce::jmax (1, s.num);
    const float pipArea = 118.0f;
    if (n <= 32)
    {
        const float gap = n > 16 ? 1.0f : 2.0f;
        const float pw = juce::jmin (12.0f, pipArea / (float) n - gap);
        for (int i = 0; i < n; ++i)
        {
            juce::Rectangle<float> r (tagR.getX() + 2.0f + (float) i * (pw + gap), d.getY() + 24.0f, pw, 8.0f);
            const bool on = s.playing && (i + 1) == s.beat;
            g.setColour (lcdInk.withAlpha (on ? 0.9f * (0.55f + 0.45f * s.beatGlow) : 0.1f));
            g.fillRect (i == 0 ? r : r.reduced (0.0f, 1.5f));
        }
    }
    else
    {
        const juce::Rectangle<float> bar (tagR.getX() + 2.0f, d.getY() + 25.5f, pipArea, 5.0f);
        g.setColour (lcdInk.withAlpha (0.1f));
        g.fillRect (bar);
        if (s.playing)
        {
            g.setColour (lcdInk.withAlpha (0.75f));
            g.fillRect (bar.withWidth (pipArea * (float) juce::jlimit (0, n, s.beat) / (float) n));
        }
    }

    // tempo and metre
    drawLcdNumber (g, { d.getRight() - 112.0f, d.getY() + 11.0f, 70.0f, 26.0f }, juce::String (s.bpm, 1), 4, 21.0f, a);
    drawLcdText (g, "BPM", { d.getRight() - 112.0f, d.getY() + 1.0f, 70.0f, 9.0f }, 6.5f, juce::Justification::centredRight, a);
    const juce::String metre = juce::String (s.num) + "/" + juce::String (s.den);
    drawLcdText (g, metre, { d.getRight() - 40.0f, d.getY() + 12.0f, 42.0f, 22.0f },
                 metre.length() <= 4 ? 11.0f : metre.length() == 5 ? 9.5f : 8.0f, juce::Justification::centred, a);
}

//==============================================================================
// The beat keys, on a printed aluminium plate (the house look: aged metal, faded plastic, worn print)
namespace
{
const juce::Colour printInk (0xff25221e);              // old black screen-print ink, slightly brown
const juce::Colour plateTone (0xffc6c0ae);             // the aged aluminium, for rubbed-through print
const juce::Colour keyColour[3] { juce::Colour (0xff3a3631), juce::Colour (0xffa9301f), juce::Colour (0xffe2d3ae) };   // OFF charcoal, ACCENT faded red, BEAT nicotine ivory

void printText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f,
                juce::Justification j = juce::Justification::centred, juce::Colour c = printInk)
{
    g.setFont (f);
    g.setColour (c);
    g.drawText (t, r, j, false);
}

// worn screen print: specks and short scuffs of bare metal showing through the ink
void rubPrint (juce::Graphics& g, juce::Rectangle<float> area, int salt)
{
    const int n = (int) (area.getWidth() * area.getHeight() * 0.035f);
    for (int i = 0; i < n; ++i)
    {
        const float x = area.getX() + hash2 (i, 800 + salt) * area.getWidth(), y = area.getY() + hash2 (i, 900 + salt) * area.getHeight();
        g.setColour (plateTone.withAlpha (0.55f + 0.4f * hash2 (i, 1000 + salt)));
        if (hash2 (i, 1100 + salt) > 0.85f)
            g.drawLine (x, y, x + 2.0f + 5.0f * hash2 (i, 1200 + salt), y + (hash2 (i, 1300 + salt) - 0.5f) * 1.5f, 0.6f);
        else
        {
            const float d = 0.5f + 0.8f * hash2 (i, 1400 + salt);
            g.fillEllipse (x, y, d, d);
        }
    }
}

// a chunky old plastic key, seen from just above: a darker skirt, a matte cap, scuffs and grime
void drawKey (juce::Graphics& g, juce::Rectangle<float> r, int state, bool down, bool hover, int seed, bool mark = true)
{
    auto c = keyColour[juce::jlimit (0, 2, state)];
    const float age = hash2 (seed, 3);
    c = c.interpolatedWith (juce::Colour (0xffb9a27a), 0.06f + 0.08f * age);
    const float depth = down ? 2.0f : 4.5f, rad = juce::jmin (5.0f, r.getHeight() * 0.18f);
    auto cap = r.withTrimmedBottom (depth).translated (0.0f, down ? 2.5f : 0.0f);

    g.setColour (juce::Colours::black.withAlpha (0.55f));                       // the well it sits in
    g.fillRoundedRectangle (r.expanded (2.0f, 1.5f).translated (0.0f, 1.0f), rad + 1.5f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));                       // soft shadow on the plate
    g.fillRoundedRectangle (r.translated (1.5f, 3.0f), rad);
    g.setColour (c.darker (0.75f));                                             // skirt
    g.fillRoundedRectangle (cap.withBottom (r.getBottom()), rad);
    juce::ColourGradient face (c.brighter (hover ? 0.22f : 0.12f), cap.getX(), cap.getY(), c.darker (0.22f), cap.getX(), cap.getBottom(), false);
    g.setGradientFill (face);
    juce::Path capPath; capPath.addRoundedRectangle (cap, rad);
    g.fillPath (capPath);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (capPath);
        juce::ColourGradient fade (juce::Colour (0xffe9e2cf).withAlpha (0.12f + 0.1f * age), cap.getX() + cap.getWidth() * hash2 (seed, 5), cap.getY(),
                                   juce::Colour (0x00e9e2cf), cap.getRight(), cap.getBottom(), true);
        g.setGradientFill (fade);
        g.fillRect (cap);
        juce::ColourGradient dish (juce::Colours::black.withAlpha (0.0f), cap.getCentreX(), cap.getCentreY(),     // a shallow dish to press
                                   juce::Colours::black.withAlpha (0.16f), cap.getX(), cap.getCentreY(), true);
        g.setGradientFill (dish);
        g.fillRect (cap.reduced (3.0f));
        for (int i = 0; i < 9; ++i)
        {
            const float x = cap.getX() + cap.getWidth() * hash2 (seed, 10 + i), y = cap.getY() + cap.getHeight() * hash2 (seed, 20 + i);
            const float ang = hash2 (seed, 30 + i) * 3.14159f, len = 2.0f + 7.0f * hash2 (seed, 40 + i);
            g.setColour ((i % 3 == 0 ? juce::Colours::black : juce::Colour (0xfff3ecdc)).withAlpha (0.12f + 0.12f * hash2 (seed, 50 + i)));
            g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len, 0.45f);
        }
        juce::ColourGradient grime (juce::Colour (0x003a2c18), 0.0f, cap.getCentreY(), juce::Colour (0x553a2c18), 0.0f, cap.getBottom(), false);
        g.setGradientFill (grime);
        g.fillRect (cap);
    }
    g.setColour (juce::Colours::white.withAlpha (state == 0 ? 0.1f : 0.28f));   // worn top edge catching the light
    g.drawLine (cap.getX() + rad, cap.getY() + 0.8f, cap.getRight() - rad, cap.getY() + 0.8f, 0.9f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (cap.withBottom (r.getBottom()), rad, 0.7f);
    if (state == 1 && mark)   // an accent mark moulded into the accent key
    {
        const auto m = juce::Rectangle<float> (juce::jmin (12.0f, cap.getWidth() * 0.3f), juce::jmin (8.0f, cap.getHeight() * 0.3f)).withCentre (cap.getCentre());
        juce::Path acc;
        acc.startNewSubPath (m.getX(), m.getY()); acc.lineTo (m.getRight(), m.getCentreY()); acc.lineTo (m.getX(), m.getBottom());
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.strokePath (acc, juce::PathStrokeType (1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt), juce::AffineTransform::translation (0.0f, 0.7f));
        g.setColour (juce::Colour (0xffe9c9b4).withAlpha (0.55f));
        g.strokePath (acc, juce::PathStrokeType (1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }
}
}

BeatLayout layoutBeats (int beats)
{
    BeatLayout L;
    const int n = juce::jlimit (1, beatMaxBeats, beats);
    L.rows = juce::jlimit (1, 8, (n + 15) / 16);
    L.perRow = (n + L.rows - 1) / L.rows;
    L.slotW = beatArea.getWidth() / (float) L.perRow;
    L.rowH = beatArea.getHeight() / (float) L.rows;
    return L;
}

juce::Rectangle<float> beatSlot (const BeatLayout& L, int beat)
{
    const int row = beat / L.perRow, col = beat % L.perRow;
    return { beatArea.getX() + L.slotW * (float) col, beatArea.getY() + L.rowH * (float) row, L.slotW, L.rowH };
}

juce::Rectangle<float> beatKey (const BeatLayout& L, int beat)
{
    const auto s = beatSlot (L, beat);
    if (L.rows == 1)
        return juce::Rectangle<float> (juce::jmin (56.0f, s.getWidth() - 10.0f), 42.0f).withCentre ({ s.getCentreX(), s.getY() + 54.0f });
    if (L.rows == 2)
        return juce::Rectangle<float> (juce::jmin (48.0f, s.getWidth() - 8.0f), 26.0f).withCentre ({ s.getCentreX(), s.getY() + 27.0f });
    return juce::Rectangle<float> (juce::jmin (40.0f, s.getWidth() - 6.0f), juce::jmax (8.0f, L.rowH - 8.0f)).withCentre ({ s.getCentreX(), s.getY() + L.rowH * 0.5f - 1.0f });
}

// the printed plate: aged aluminium, screws, the SUBDIVISION legend and a divider
void drawPatternPlate (juce::Graphics& g)
{
    const auto p = patternGrid.expanded (6.0f, 4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (p.translated (0.0f, 2.5f).expanded (1.0f), 4.0f);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (p, 4.0f);
        g.reduceClipRegion (clip);
        juce::ColourGradient alu (juce::Colour (0xffcfc9b7), 0.0f, p.getY(), juce::Colour (0xffb1aa95), 0.0f, p.getBottom(), false);
        g.setGradientFill (alu);
        g.fillRect (p);
        for (float y = p.getY(); y < p.getBottom(); y += 0.5f)   // tired satin grain
        {
            const float n = valueNoise (y * 2.7f, 3.0f) - 0.5f;
            g.setColour ((n > 0 ? juce::Colour (0xfff4efe0) : juce::Colours::black).withAlpha (std::abs (n) * 0.07f));
            g.fillRect (p.getX(), y, p.getWidth(), 0.5f);
        }
        for (int i = 0; i < 70; ++i)   // oxidation clouds and old stains
        {
            const juce::Point<float> c { p.getX() + hash2 (i, 301) * p.getWidth(), p.getY() + hash2 (i, 303) * p.getHeight() };
            const float rr = 8.0f + 46.0f * hash2 (i, 305) * hash2 (i, 306);
            const bool dark = hash2 (i, 307) > 0.35f;
            const juce::Colour tone = dark ? juce::Colour (0xff6b5f44) : juce::Colour (0xffe8e2d0);
            juce::ColourGradient blot (tone.withAlpha ((dark ? 0.10f : 0.12f) + 0.08f * hash2 (i, 309)), c.x, c.y, tone.withAlpha (0.0f), c.x + rr, c.y, true);
            g.setGradientFill (blot);
            g.fillEllipse (juce::Rectangle<float> (rr * 2.0f, rr * (1.0f + hash2 (i, 311))).withCentre (c));
        }
        for (int i = 0; i < 220; ++i)   // a lifetime of light scratches, mostly along the grain
        {
            const float x = p.getX() + hash2 (i, 401) * p.getWidth(), y = p.getY() + hash2 (i, 403) * p.getHeight();
            const float ang = (hash2 (i, 405) - 0.5f) * (hash2 (i, 406) > 0.8f ? 3.0f : 0.35f);
            const float len = 4.0f + 40.0f * hash2 (i, 407) * hash2 (i, 408);
            g.setColour ((hash2 (i, 409) > 0.45f ? juce::Colour (0xfff6f2e6) : juce::Colour (0xff4a4235)).withAlpha (0.12f + 0.16f * hash2 (i, 411)));
            g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len, 0.5f);
        }
        for (int i = 0; i < 500; ++i)   // dust and pitting
        {
            g.setColour (juce::Colour (0xff3d3427).withAlpha (0.1f + 0.2f * hash2 (i, 501)));
            const float d = 0.5f + 1.1f * hash2 (i, 503) * hash2 (i, 504);
            g.fillEllipse (p.getX() + hash2 (i, 505) * p.getWidth(), p.getY() + hash2 (i, 507) * p.getHeight(), d, d);
        }
        // grime packed into the edges and corners
        const float e = 16.0f;
        juce::ColourGradient gt (juce::Colour (0x553a2f1d), 0.0f, p.getY(), juce::Colour (0x003a2f1d), 0.0f, p.getY() + e, false);
        g.setGradientFill (gt); g.fillRect (p.withHeight (e));
        juce::ColourGradient gb (juce::Colour (0x003a2f1d), 0.0f, p.getBottom() - e, juce::Colour (0x773a2f1d), 0.0f, p.getBottom(), false);
        g.setGradientFill (gb); g.fillRect (p.withTrimmedTop (p.getHeight() - e));
        juce::ColourGradient gl (juce::Colour (0x663a2f1d), p.getX(), 0.0f, juce::Colour (0x003a2f1d), p.getX() + e, 0.0f, false);
        g.setGradientFill (gl); g.fillRect (p.withWidth (e));
        juce::ColourGradient gr (juce::Colour (0x003a2f1d), p.getRight() - e, 0.0f, juce::Colour (0x663a2f1d), p.getRight(), 0.0f, false);
        g.setGradientFill (gr); g.fillRect (p.withTrimmedLeft (p.getWidth() - e));
    }
    juce::ColourGradient bevel (juce::Colour (0xfff2ecda).withAlpha (0.6f), p.getX(), p.getY(), juce::Colours::black.withAlpha (0.45f), p.getRight(), p.getBottom(), false);
    g.setGradientFill (bevel);
    g.drawRoundedRectangle (p.reduced (0.6f), 4.0f, 1.1f);
    drawScrew (g, { p.getX() + 9.0f, p.getY() + 9.0f }, 3.2f, 0.4f);
    drawScrew (g, { p.getX() + 9.0f, p.getBottom() - 9.0f }, 3.2f, 1.3f);
    drawScrew (g, { p.getRight() - 9.0f, p.getY() + 9.0f }, 3.2f, 2.2f);
    drawScrew (g, { p.getRight() - 9.0f, p.getBottom() - 9.0f }, 3.2f, 0.9f);

    // the SUBDIVISION legend under its selector, and a printed rule between it and the keys
    printText (g, "SUBDIVISION", { subdivisionSel.getX() - 6.0f, subdivisionSel.getBottom() + 4.0f, subdivisionSel.getWidth() + 12.0f, 12.0f },
               heavyFont (8.5f).withExtraKerningFactor (0.16f));
    g.setColour (printInk);
    g.fillRect (beatArea.getX() - 12.0f, patternGrid.getY() + 6.0f, 1.0f, patternGrid.getHeight() - 12.0f);
    rubPrint (g, { subdivisionSel.getX() - 6.0f, subdivisionSel.getBottom() + 2.0f, subdivisionSel.getWidth() + 12.0f, 16.0f }, 3);
}

void drawBeats (juce::Graphics& g, const BeatView& v)
{
    const auto L = layoutBeats (v.beats);
    const int n = juce::jlimit (1, beatMaxBeats, v.beats);
    const bool roomy = L.rows == 1, mid = L.rows == 2;

    for (int b = 0; b < n; ++b)
    {
        const auto slot = beatSlot (L, b);
        const auto key = beatKey (L, b);
        const bool now = b == v.playBeat;
        const int seed = b * 977 + 13;

        // printed beat number, and the custom-subdivision tag
        if (roomy || mid)
        {
            const juce::Rectangle<float> num (key.getX(), slot.getY() + (roomy ? 6.0f : 1.0f), key.getWidth(), roomy ? 13.0f : 10.0f);
            printText (g, juce::String (b + 1), num, heavyFont (roomy ? 10.5f : 8.5f), juce::Justification::centredLeft);
            if (v.custom[b])
            {
                const auto tag = juce::Rectangle<float> (roomy ? 24.0f : 20.0f, roomy ? 12.0f : 9.0f).withCentre ({ key.getRight() - (roomy ? 12.0f : 10.0f), num.getCentreY() });
                g.setColour (printInk);
                g.fillRoundedRectangle (tag, 2.0f);
                printText (g, juce::String::charToString (0xd7) + juce::String (v.hits[b]), tag, heavyFont (roomy ? 8.0f : 6.5f), juce::Justification::centred, juce::Colour (0xffd9d2be));
            }
            // the beat lamp
            const juce::Point<float> lp { roomy ? key.getCentreX() : key.getCentreX(), roomy ? slot.getY() + 26.0f : num.getCentreY() };
            drawLamp (g, roomy ? lp : juce::Point<float> { key.getCentreX(), lp.y }, roomy ? 4.0f : 3.0f, now && v.playGlow > 0.05f,
                          v.state[b] == 1 ? Col::lampRed : Col::lampAmber);
        }

        drawKey (g, key, v.state[b], now && v.playGlow > 0.5f, b == v.hoverBeat, seed, roomy || mid);
        if (! roomy && ! mid)   // dense: the number on the key itself
            printText (g, juce::String (b + 1), key, heavyFont (juce::jmin (9.0f, key.getHeight() * 0.7f)), juce::Justification::centred,
                       v.state[b] == 2 ? printInk : juce::Colour (0xffd9d2be));

        // the subdivision, printed as dots across the beat (the one sounding fills in)
        if ((roomy || mid) && v.hits[b] > 1)
        {
            const float y = key.getBottom() + (roomy ? 10.0f : 7.0f);
            const float w = juce::jmin (slot.getWidth() - 10.0f, juce::jmax (key.getWidth(), (float) v.hits[b] * (roomy ? 8.0f : 6.0f)));
            const float x0 = key.getCentreX() - w * 0.5f;
            const float step = w / (float) v.hits[b];
            const float r = juce::jlimit (0.9f, roomy ? 2.6f : 2.0f, step * 0.28f);
            for (int h = 0; h < v.hits[b]; ++h)
            {
                const auto d = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre ({ x0 + step * ((float) h + 0.5f), y });
                const bool sounding = now && h == v.playHit;
                if (h == 0)      { g.setColour (printInk); g.fillEllipse (d.expanded (0.6f)); }
                else if (sounding) { g.setColour (Col::lampGreen); g.fillEllipse (d.expanded (0.8f)); g.setColour (printInk); g.drawEllipse (d.expanded (0.8f), 0.7f); }
                else             { g.setColour (printInk); g.drawEllipse (d, 0.8f); }
            }
        }
    }

    // beams: each accent group joined underneath, like beamed notes (only when beat 1 carries an accent)
    if (v.state[0] == 1)
    {
        int start = 0;
        for (int b = 1; b <= n; ++b)
            if (b == n || v.state[b] == 1)
            {
                // a group may wrap onto the next row: one beam per row
                for (int r0 = start; r0 < b; )
                {
                    const int row = r0 / L.perRow;
                    const int r1 = juce::jmin (b - 1, (row + 1) * L.perRow - 1);
                    const auto k0 = beatKey (L, r0), k1 = beatKey (L, r1);
                    const auto s0 = beatSlot (L, r0);
                    const float y = (L.rows == 1) ? s0.getY() + 103.0f : (L.rows == 2 ? s0.getY() + 52.0f : k0.getBottom() + 3.0f);
                    const float h = L.rows == 1 ? 4.0f : (L.rows == 2 ? 3.0f : 2.0f);
                    g.setColour (printInk);
                    g.fillRect (juce::Rectangle<float> (k0.getX() + 2.0f, y, k1.getRight() - k0.getX() - 4.0f, h));
                    r0 = r1 + 1;
                }
                start = b;
            }
    }
    // the printing is worn too (just the number bands and beams, to keep redraws light)
    if (L.rows <= 2)
        for (int r = 0; r < L.rows; ++r)
        {
            const float y0 = beatArea.getY() + L.rowH * (float) r;
            rubPrint (g, { beatArea.getX(), y0, beatArea.getWidth(), L.rows == 1 ? 20.0f : 12.0f }, 7 + r);
            rubPrint (g, { beatArea.getX(), y0 + (L.rows == 1 ? 101.0f : 50.0f), beatArea.getWidth(), 6.0f }, 9 + r);
        }
}

// the grouping key: a black printed tab sitting on the PATTERN frame's top rule
void drawGroupKey (juce::Graphics& g, const juce::String& grouping, bool hover)
{
    const auto r = groupKey;
    g.setColour (juce::Colour (0xff1b1916));                                      // a gap in the frame rule
    g.fillRect (r.expanded (5.0f, 0.0f));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 3.0f);
    juce::ColourGradient body (juce::Colour (hover ? 0xff3a3733 : 0xff2b2926), 0.0f, r.getY(), juce::Colour (0xff141311), 0.0f, r.getBottom(), false);
    g.setGradientFill (body);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 0.8f);
    auto t = r.reduced (8.0f, 0.0f);
    g.setFont (heavyFont (8.0f).withExtraKerningFactor (0.18f));
    g.setColour (Col::legendDim);
    g.drawText ("ACCENTS", t.removeFromLeft (58.0f), juce::Justification::centredLeft, false);
    juce::Path v;                                                                   // the menu arrow
    const auto ar = t.removeFromRight (10.0f);
    v.addTriangle (ar.getCentreX() - 3.5f, ar.getCentreY() - 2.0f, ar.getCentreX() + 3.5f, ar.getCentreY() - 2.0f, ar.getCentreX(), ar.getCentreY() + 2.5f);
    g.setColour (Col::amber);
    g.fillPath (v);
    g.setFont (heavyFont (grouping.length() > 14 ? 7.5f : 9.5f));
    g.drawText (grouping.isEmpty() ? "CUSTOM" : grouping, t, juce::Justification::centredRight, true);
}

//==============================================================================
// The conductor: a cut-out puppet
namespace
{
const juce::Colour pBlack (0xff1c1e24), pBelly (0xfff3eee2), pOrange (0xffef9a2d), pBowRed (0xffc4262e);
std::array<juce::Image, (size_t) Part::NumParts> partArt;
std::array<std::optional<PartSpec>, (size_t) Part::NumParts> partOverride;

void fillWithShade (juce::Graphics& g, const juce::Path& path, juce::Colour base, juce::Point<float> lightFrom, float radius)
{
    // dark things get a subtler highlight, so the penguin stays properly black
    const float hi = base.getPerceivedBrightness() < 0.2f ? 0.28f : 0.55f;
    juce::ColourGradient gr (base.brighter (hi), lightFrom.x, lightFrom.y, base.darker (0.35f), lightFrom.x + radius, lightFrom.y + radius, true);
    g.setGradientFill (gr);
    g.fillPath (path);
}

// ---- Conducting: the established beat patterns, right hand, built from the bar's groups.
// The big beats follow the 1, 2, 3 or 4 shape (2: down, up. 3: down, out, up. 4: down, in, out, up;
// longer: 5 = down, in, in, out, up and the German 6 = down, in, in, out, out, up). The small beats in
// each group bounce on from their big beat, away from the next big beat (so 6/8 slow is the German 6,
// 9/8 a subdivided 3, 12/8 a subdivided 4, 5 is 3+2 or 2+3, 7 is 2+2+3 or 3+2+2 on a 3). Every ictus
// lands on one level line, the last a touch higher; the swing up after the last is the prep for 1.
// When the beats come quicker than about 230 bpm only the big beats are shown (6/8 "in 2").
// Positions are worked out from his side (x + = out to his right) and mirrored: he faces us.
namespace
{
using P = juce::Point<float>;

P skeleton (int g, int G)
{
    switch (G)
    {
        case 1: return { 0.0f, 1.0f };
        case 2: { const P s[] { { 0.0f, 1.0f }, { 0.5f, 0.82f } }; return s[g]; }
        case 3: { const P s[] { { 0.0f, 1.0f }, { 0.9f, 0.8f }, { 0.38f, 0.66f } }; return s[g]; }
        case 4: { const P s[] { { 0.0f, 1.0f }, { -0.8f, 0.8f }, { 0.95f, 0.8f }, { 0.38f, 0.64f } }; return s[g]; }
        case 5: { const P s[] { { 0.0f, 1.0f }, { -0.5f, 0.84f }, { -0.95f, 0.8f }, { 0.95f, 0.8f }, { 0.38f, 0.64f } }; return s[g]; }
        case 6: { const P s[] { { 0.0f, 1.0f }, { -0.45f, 0.84f }, { -0.9f, 0.8f }, { 0.5f, 0.82f }, { 0.95f, 0.78f }, { 0.38f, 0.64f } }; return s[g]; }
        default: break;
    }
    // more: the inward beats fan across the body, then the outward ones, then up
    if (g == 0) return { 0.0f, 1.0f };
    if (g == G - 1) return { 0.38f, 0.64f };
    const int in = (G - 2) / 2;
    if (g <= in) return { -1.0f * (float) g / (float) in, 0.84f - 0.04f * (float) g / (float) in };
    const int out = G - 2 - in;
    return { 1.0f * (float) (g - in) / (float) out, 0.82f - 0.04f * (float) (g - in) / (float) out };
}

struct Ictus { float t; P p; bool big; };

std::vector<Ictus> beatPlan (const ConductorPose& pose)
{
    const int num = juce::jlimit (1, 128, pose.num);
    std::vector<int> groups;
    int total = 0;
    // 2, 3 and 4 keep their own shapes whatever the accents, unless he's asked for the main beats only
    const int given = num <= 4 && pose.conduct != Params::ConductMainBeats ? 0 : pose.numGroups;
    for (int i = 0; i < given && total < num; ++i) { groups.push_back (juce::jmax (1, pose.groups[i])); total += groups.back(); }
    if (groups.empty() || total != num)
    {
        int gs[32] {};
        const int G = Pattern::usualGroups (num, pose.den, true, gs, 32);
        groups.assign (gs, gs + G);
    }

    const int G = (int) groups.size();
    // AUTO: every beat, until they come quicker than about 230 bpm; then only the main beats
    const bool quick = pose.conduct == Params::ConductMainBeats || (pose.conduct == Params::ConductAuto && pose.beatSec < 0.26f);
    std::vector<Ictus> plan;
    int t = 0;
    for (int g = 0; g < G; ++g)
    {
        const P big = skeleton (g, G);
        plan.push_back ({ (float) t, big, true });
        // the small beats bounce on from the big one, away from where the next big beat is
        const P next = g + 1 < G ? skeleton (g + 1, G) : P { 0.0f, 0.0f };
        float dir = big.x - next.x;
        dir = std::abs (dir) < 0.05f ? 1.0f : (dir > 0.0f ? 1.0f : -1.0f);
        const int n = groups[(size_t) g];
        const float step = juce::jmin (0.22f, 0.5f / (float) juce::jmax (1, n - 1));
        // in the last group they climb towards the top instead, building into the prep for 1
        const bool lastGroup = g == G - 1 && G > 1;
        const float across = lastGroup ? juce::jmin (0.09f, step * 0.5f) : step;
        const float rise = lastGroup ? juce::jmin (0.16f, 0.45f / (float) juce::jmax (1, n - 1)) : 0.03f;
        if (! quick)
            for (int j = 1; j < n; ++j)
                plan.push_back ({ (float) (t + j), { big.x + dir * across * (float) j, big.y - rise * (float) j }, false });
        t += n;
    }
    for (auto& i : plan) i.p.x = -i.p.x;   // he faces us: his right is our left
    return plan;
}
} // namespace

float smooth (float u) { return u * u * (3.0f - 2.0f * u); }
} // namespace

juce::Point<float> handPattern (const ConductorPose& p)
{
    if (! p.playing)   return { -0.35f, 0.15f };
    if (p.state == 0)  return { -0.12f, -0.75f + 0.03f * (float) std::sin (p.time * 6.0) };
    const int n = juce::jlimit (1, 128, p.num);
    const auto plan = beatPlan (p);
    const float pos = (float) std::fmod (juce::jmax (0.0, p.beatPos), (double) n);
    size_t k = 0;
    while (k + 1 < plan.size() && plan[k + 1].t <= pos) ++k;
    const auto& a = plan[k];
    const bool last = k + 1 == plan.size();
    const auto& b = last ? plan[0] : plan[k + 1];
    const float len = (last ? (float) n : b.t) - a.t;
    const float u = juce::jlimit (0.0f, 1.0f, (pos - a.t) / juce::jmax (0.001f, len));
    // across: eased from one ictus to the next; up: a rebound off the ictus that falls into the next.
    // After a big beat the bounce is bigger; after the last it rises to the top, the prep for 1.
    const float travel = smooth (juce::jlimit (0.0f, 1.0f, (u - 0.06f) / 0.94f));
    P h { a.p.x + (b.p.x - a.p.x) * travel, a.p.y + (b.p.y - a.p.y) * travel };
    const float rebound = last ? 1.45f : (b.big ? 0.55f : 0.2f);
    h.y -= rebound * std::sin (juce::MathConstants<float>::pi * std::pow (u, 0.75f));
    return h;
}

namespace
{

void drawFlipper (juce::Graphics& g, juce::Point<float> sh, juce::Point<float> tip)
{
    const auto d = tip - sh;
    const float len = juce::jmax (1.0f, d.getDistanceFromOrigin());
    const juce::Point<float> nrm { -d.y / len, d.x / len };
    juce::Path f;
    f.startNewSubPath (sh + nrm * 11.0f);
    f.quadraticTo (sh + d * 0.55f + nrm * 9.0f, tip + nrm * 2.5f);
    f.quadraticTo (tip + d / len * 5.0f, tip - nrm * 2.5f);
    f.quadraticTo (sh + d * 0.55f - nrm * 8.0f, sh - nrm * 10.0f);
    f.closeSubPath();
    fillWithShade (g, f, pBlack.brighter (0.05f), sh - juce::Point<float> (6.0f, 6.0f), 60.0f);
}

void drawHeadVector (juce::Graphics& g, bool blink, bool browsUp, float beakOpen)
{
    const juce::Point<float> hc { 40.0f, 38.0f };
    juce::Path head;
    head.addEllipse (hc.x - 31.0f, hc.y - 30.0f, 62.0f, 58.0f);
    fillWithShade (g, head, pBlack, { hc.x - 14.0f, hc.y - 18.0f }, 50.0f);
    for (int side : { -1, 1 })
    {
        const juce::Point<float> e { hc.x + (float) side * 12.5f, hc.y - 4.0f };
        g.setColour (pBelly);
        g.fillEllipse (e.x - 9.0f, e.y - 9.5f, 18.0f, 19.0f);
        if (blink)
        {
            g.setColour (pBlack.brighter (0.1f));
            g.fillEllipse (e.x - 9.5f, e.y - 10.0f, 19.0f, 20.0f);
            g.setColour (juce::Colour (0xff4a4d56));
            juce::Path lid;
            lid.startNewSubPath (e.x - 7.0f, e.y + 1.0f);
            lid.quadraticTo (e.x, e.y + 5.0f, e.x + 7.0f, e.y + 1.0f);
            g.strokePath (lid, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {
            g.setColour (juce::Colour (0xff111111));
            g.fillEllipse (e.x - 5.0f, e.y - 4.0f, 10.0f, 10.0f);
            g.setColour (juce::Colours::white);
            g.fillEllipse (e.x - 2.5f, e.y - 2.5f, 3.5f, 3.5f);
        }
        const float raise = browsUp ? 4.0f : 0.0f;
        juce::Path brow;
        brow.startNewSubPath (e.x - 9.0f * (float) side, e.y - 12.0f - raise);
        brow.quadraticTo (e.x, e.y - 16.0f - raise, e.x + 9.0f * (float) side, e.y - 11.0f - raise * 0.5f);
        g.setColour (juce::Colour (0xff3a3d46));
        g.strokePath (brow, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    const float by = hc.y + 9.0f, open = beakOpen;
    juce::Path upper, lower;
    upper.startNewSubPath (hc.x - 8.0f, by);
    upper.quadraticTo (hc.x, by - 4.0f, hc.x + 8.0f, by);
    upper.lineTo (hc.x, by + 8.0f - open * 0.3f);
    upper.closeSubPath();
    lower.startNewSubPath (hc.x - 6.0f, by + 2.0f + open * 0.4f);
    lower.lineTo (hc.x + 6.0f, by + 2.0f + open * 0.4f);
    lower.lineTo (hc.x, by + 9.0f + open);
    lower.closeSubPath();
    if (open > 0.3f)
    {
        g.setColour (juce::Colour (0xff5a1a12));
        g.fillEllipse (hc.x - 5.0f, by + 1.0f, 10.0f, 4.0f + open);
    }
    fillWithShade (g, lower, pOrange.darker (0.15f), { hc.x - 3.0f, by + 2.0f }, 12.0f);
    fillWithShade (g, upper, pOrange, { hc.x - 4.0f, by - 3.0f }, 14.0f);
}
} // namespace

const PartSpec& partSpec (Part p)
{
    if (partOverride[(size_t) p].has_value()) return *partOverride[(size_t) p];
    static const PartSpec specs[] {
        { "body",       "Body, feet, coat tails, shirt and bow tie. Pivot: between the feet, on the podium top.", 120.0f, 150.0f, { 60.0f, 140.0f }, { 0.0f, 0.0f } },
        { "head_rest",  "Head, normal (eyes open, beak shut). Pivot: the neck.",                    80.0f, 76.0f, { 40.0f, 66.0f }, { 0.0f, -120.0f } },
        { "head_blink", "Head with eyes shut (shown for a blink).",                                 80.0f, 76.0f, { 40.0f, 66.0f }, { 0.0f, -120.0f } },
        { "head_ready", "Head, eager: brows raised, beak shut (waiting / counting in).",             80.0f, 76.0f, { 40.0f, 66.0f }, { 0.0f, -120.0f } },
        { "head_speak", "Head, eager, beak open (saying a number).",                                80.0f, 76.0f, { 40.0f, 66.0f }, { 0.0f, -120.0f } },
        { "arm_baton",  "Baton flipper, pointing RIGHT. Pivot: the shoulder. Its tip (68, 15) holds the baton.", 80.0f, 30.0f, { 12.0f, 15.0f }, { -36.0f, -100.0f }, { 68.0f, 15.0f } },
        { "baton",      "The baton alone, pointing RIGHT. Pivot: the grip.",                        70.0f, 12.0f, { 6.0f, 6.0f } },
        { "arm_free",   "The other flipper, pointing RIGHT. Pivot: the shoulder. It swings down to rest and up to cue.", 80.0f, 30.0f, { 12.0f, 15.0f }, { 36.0f, -100.0f } },
        { "bubble",     "Speech bubble, empty (the number goes in its middle, 38, 24). Pivot: the tail tip.", 64.0f, 56.0f, { 6.0f, 52.0f }, { 36.0f, -150.0f }, { 38.0f, 24.0f } },
        { "podium",     "The podium he stands on. Pivot: top centre.",                              168.0f, 56.0f, { 84.0f, 0.0f }, { 0.0f, 0.0f } },
        { "digit_1", "Number 1 for the bubble. Pivot: centre.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_2", "Number 2 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_3", "Number 3 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_4", "Number 4 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_5", "Number 5 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_6", "Number 6 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_7", "Number 7 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_8", "Number 8 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_9", "Number 9 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_10", "Number 10 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_11", "Number 11 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
        { "digit_12", "Number 12 for the bubble.", 28.0f, 34.0f, { 14.0f, 17.0f } },
    };
    return specs[juce::jlimit (0, (int) Part::NumParts - 1, (int) p)];
}

void setPartArt (Part p, juce::Image img, const PartSpec* placement)
{
    partArt[(size_t) p] = std::move (img);
    if (placement != nullptr) partOverride[(size_t) p] = *placement;
    else partOverride[(size_t) p].reset();
}

void drawPartVector (juce::Graphics& g, Part p)
{
    switch (p)
    {
        case Part::Body:
        {
            const float cx = 60.0f, feetY = 140.0f, bodyTop = 12.0f;
            for (int side : { -1, 1 })
            {
                const float fx = cx + (float) side * 16.0f;
                g.setColour (pOrange.darker (0.2f));
                g.fillEllipse (fx - 15.0f, feetY - 6.0f, 30.0f, 11.0f);
                g.setColour (pOrange.brighter (0.3f));
                g.fillEllipse (fx - 11.0f, feetY - 5.0f, 20.0f, 4.0f);
            }
            juce::Path tails;
            tails.startNewSubPath (cx - 30.0f, feetY - 40.0f);
            tails.quadraticTo (cx - 50.0f, feetY - 8.0f, cx - 40.0f, feetY + 2.0f);
            tails.lineTo (cx - 6.0f, feetY - 18.0f);
            tails.lineTo (cx + 6.0f, feetY - 18.0f);
            tails.lineTo (cx + 40.0f, feetY + 2.0f);
            tails.quadraticTo (cx + 50.0f, feetY - 8.0f, cx + 30.0f, feetY - 40.0f);
            tails.closeSubPath();
            g.setColour (pBlack.darker (0.4f));
            g.fillPath (tails);
            juce::Path body;
            body.startNewSubPath (cx, bodyTop);
            body.cubicTo (cx + 34.0f, bodyTop, cx + 52.0f, feetY - 70.0f, cx + 48.0f, feetY - 30.0f);
            body.cubicTo (cx + 44.0f, feetY - 6.0f, cx + 20.0f, feetY - 2.0f, cx, feetY - 2.0f);
            body.cubicTo (cx - 20.0f, feetY - 2.0f, cx - 44.0f, feetY - 6.0f, cx - 48.0f, feetY - 30.0f);
            body.cubicTo (cx - 52.0f, feetY - 70.0f, cx - 34.0f, bodyTop, cx, bodyTop);
            body.closeSubPath();
            fillWithShade (g, body, pBlack, { cx - 26.0f, bodyTop + 20.0f }, 90.0f);
            juce::Path shirt;
            shirt.startNewSubPath (cx, bodyTop + 22.0f);
            shirt.cubicTo (cx + 22.0f, bodyTop + 26.0f, cx + 36.0f, feetY - 60.0f, cx + 32.0f, feetY - 26.0f);
            shirt.cubicTo (cx + 28.0f, feetY - 8.0f, cx + 12.0f, feetY - 6.0f, cx, feetY - 6.0f);
            shirt.cubicTo (cx - 12.0f, feetY - 6.0f, cx - 28.0f, feetY - 8.0f, cx - 32.0f, feetY - 26.0f);
            shirt.cubicTo (cx - 36.0f, feetY - 60.0f, cx - 22.0f, bodyTop + 26.0f, cx, bodyTop + 22.0f);
            shirt.closeSubPath();
            juce::ColourGradient sg (pBelly, cx - 12.0f, bodyTop + 40.0f, pBelly.darker (0.22f), cx + 30.0f, feetY - 10.0f, true);
            g.setGradientFill (sg);
            g.fillPath (shirt);
            for (int i = 0; i < 3; ++i)
            {
                g.setColour (juce::Colour (0xff2b2b30));
                g.fillEllipse (cx - 2.0f, bodyTop + 46.0f + (float) i * 14.0f, 4.0f, 4.0f);
            }
            const float by = bodyTop + 30.0f;
            juce::Path bow;
            bow.startNewSubPath (cx, by); bow.lineTo (cx - 16.0f, by - 8.0f); bow.quadraticTo (cx - 19.0f, by, cx - 16.0f, by + 8.0f); bow.closeSubPath();
            bow.startNewSubPath (cx, by); bow.lineTo (cx + 16.0f, by - 8.0f); bow.quadraticTo (cx + 19.0f, by, cx + 16.0f, by + 8.0f); bow.closeSubPath();
            fillWithShade (g, bow, pBowRed, { cx - 8.0f, by - 6.0f }, 24.0f);
            g.setColour (pBowRed.darker (0.4f));
            g.fillRoundedRectangle (cx - 4.0f, by - 4.5f, 8.0f, 9.0f, 2.0f);
            break;
        }
        case Part::HeadRest:  drawHeadVector (g, false, false, 0.0f); break;
        case Part::HeadBlink: drawHeadVector (g, true, false, 0.0f); break;
        case Part::HeadReady: drawHeadVector (g, false, true, 0.0f); break;
        case Part::HeadSpeak: drawHeadVector (g, false, true, 5.0f); break;
        case Part::ArmBaton:
        case Part::ArmFree:
            drawFlipper (g, { 12.0f, 15.0f }, { 68.0f, 15.0f });
            break;
        case Part::Baton:
            g.setColour (juce::Colour (0xfff6f1e6));
            g.drawLine (6.0f, 6.0f, 66.0f, 6.0f, 2.0f);
            g.setColour (juce::Colours::white);
            g.drawLine (26.0f, 6.0f, 66.0f, 6.0f, 0.8f);
            g.setColour (juce::Colour (0xffb88a55));
            g.fillEllipse (2.0f, 2.0f, 8.0f, 8.0f);
            break;
        case Part::Bubble:
        {
            juce::Path bubble;
            bubble.addEllipse (38.0f - 25.0f, 24.0f - 21.0f, 50.0f, 42.0f);
            juce::Path tail;
            tail.addTriangle (20.0f, 32.0f, 30.0f, 42.0f, 6.0f, 52.0f);
            bubble.addPath (tail);
            g.setColour (juce::Colour (0xfff7f1e1));
            g.fillPath (bubble);
            g.setColour (juce::Colour (0xff2a2520).withAlpha (0.7f));
            g.strokePath (bubble, juce::PathStrokeType (1.2f));
            break;
        }
        case Part::Podium:
        {
            const float cx = 84.0f;
            juce::Rectangle<float> lip (cx - 80.0f, 0.0f, 160.0f, 9.0f), front (cx - 72.0f, 9.0f, 144.0f, 41.0f);
            juce::ColourGradient wood (juce::Colour (0xff6e3c1e), front.getX(), 0.0f, juce::Colour (0xff3a1d0d), front.getRight(), 0.0f, false);
            wood.addColour (0.35, juce::Colour (0xff8a5230));
            g.setGradientFill (wood);
            g.fillRect (front);
            for (int i = 0; i < 26; ++i)
            {
                const float y = front.getY() + 2.0f + hash2 (i, 41) * (front.getHeight() - 4.0f);
                g.setColour (juce::Colours::black.withAlpha (0.12f + 0.1f * hash2 (i, 43)));
                g.fillRect (front.getX() + hash2 (i, 47) * 40.0f, y, front.getWidth() * (0.4f + 0.6f * hash2 (i, 53)), 0.6f);
            }
            juce::ColourGradient lipG (juce::Colour (0xffa66a3e), 0.0f, lip.getY(), juce::Colour (0xff5a2f15), 0.0f, lip.getBottom(), false);
            g.setGradientFill (lipG);
            g.fillRoundedRectangle (lip, 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.drawHorizontalLine (0, lip.getX() + 3.0f, lip.getRight() - 3.0f);
            const juce::Rectangle<float> plate (cx - 34.0f, front.getY() + 12.0f, 68.0f, 18.0f);
            juce::ColourGradient brass (juce::Colour (0xffe9cf8f), 0.0f, plate.getY(), juce::Colour (0xffa7803e), 0.0f, plate.getBottom(), false);
            g.setGradientFill (brass);
            g.fillRoundedRectangle (plate, 2.0f);
            engravedOnBrass (g, "No. 1", plate, heavyFont (8.0f).withExtraKerningFactor (0.25f), 0.85f, juce::Justification::centred);
            drawScrew (g, { plate.getX() + 5.0f, plate.getCentreY() }, 1.8f, 0.3f);
            drawScrew (g, { plate.getRight() - 5.0f, plate.getCentreY() }, 1.8f, 1.9f);
            break;
        }
        default:   // digits
        {
            const int n = (int) p - (int) Part::Digit1 + 1;
            g.setFont (wideFont (n >= 10 ? 18.0f : 24.0f));   // two digits squeeze into the same bubble
            g.setColour (juce::Colour (0xff2a2520));
            if (n >= 10)   // a little wider than the digit's cell, narrowed to fit if it must
                g.drawFittedText (juce::String (n), juce::Rectangle<int> (-6, 0, 40, 34), juce::Justification::centred, 1, 0.6f);
            else
                g.drawText (juce::String (n), juce::Rectangle<float> (0.0f, 0.0f, 28.0f, 34.0f), juce::Justification::centred, false);
            break;
        }
    }
}

void drawPart (juce::Graphics& g, Part p, juce::AffineTransform canvasToWorld)
{
    const auto& img = partArt[(size_t) p];
    if (img.isValid())
    {
        // hand-drawn art: its pixels map onto the canvas, whatever resolution it was drawn at
        const auto& s = partSpec (p);
        g.setOpacity (1.0f);
        g.drawImageTransformed (img, juce::AffineTransform::scale (s.w / (float) img.getWidth(), s.h / (float) img.getHeight())
                                         .followedBy (canvasToWorld));
        return;
    }
    juce::Graphics::ScopedSaveState ss (g);
    g.addTransform (canvasToWorld);
    drawPartVector (g, p);
}

void drawPodium (juce::Graphics& g, juce::Point<float> topCentre)
{
    const auto& s = partSpec (Part::Podium);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (juce::Rectangle<float> (200.0f, 14.0f).withCentre (topCentre.translated (0.0f, 50.0f)));
    drawPart (g, Part::Podium, juce::AffineTransform::translation (topCentre.x + s.anchor.x - s.pivot.x, topCentre.y + s.anchor.y - s.pivot.y));
}

void drawConductor (juce::Graphics& g, juce::Rectangle<float> area, const ConductorPose& p)
{
    // F: the point between his feet, on the podium top. Everything hangs off it.
    const juce::Point<float> F { area.getCentreX(), area.getBottom() - 50.0f };
    const float sway = p.playing ? 0.0f : 1.2f * (float) std::sin (p.time * 1.1);
    const float bob = p.playing && p.state == 1 ? 1.6f * (float) std::abs (std::sin (juce::MathConstants<double>::pi * p.beatPos)) : 0.0f;

    // place a part: pin its pivot to a world point, turned by an angle (radians, 0 = as drawn)
    auto place = [] (Part part, juce::Point<float> at, float angle)
    {
        const auto& s = partSpec (part);
        return juce::AffineTransform::translation (-s.pivot.x, -s.pivot.y).rotated (angle).translated (at.x, at.y);
    };

    const bool artBody = partArt[(size_t) Part::Body].isValid();
    const float lift = artBody ? bob * 0.5f : bob;   // with drawn art everything rises together

    // body (bobs with the beat)
    drawPart (g, Part::Body, place (Part::Body, F + partSpec (Part::Body).anchor + juce::Point<float> (0.0f, bob * 0.5f), 0.0f));

    // head: a little nod on each beat, a gentle sway at rest (held still when the head is part of the body art)
    {
        Part head = Part::HeadRest;
        const bool eager = p.playing && p.state != 1;
        if (p.blink > 0.5f)                                              head = Part::HeadBlink;
        else if (eager && p.countWord > 0 && p.wordAge < 0.35f)          head = Part::HeadSpeak;
        else if (eager)                                                  head = Part::HeadReady;
        const float nod = artBody ? 0.0f : (p.playing && p.state == 1 ? 0.035f * (float) std::sin (juce::MathConstants<double>::twoPi * p.beatPos) : 0.0f);
        const float sx = artBody ? 0.0f : sway * 0.6f;
        drawPart (g, head, place (head, F + partSpec (head).anchor + juce::Point<float> (sx, bob * (artBody ? 0.5f : 1.0f)), nod + (artBody ? 0.0f : sway * 0.01f)));
    }

    // the free flipper: down at rest, swinging gently with the beat, up to cue the entry
    {
        float a = 1.45f + 0.03f * sway;                                              // hanging down
        if (p.playing && p.state == 2)      a = -0.95f - 0.06f * (float) std::sin (p.time * 8.0);   // raised: here we go
        else if (p.playing && p.state == 0) a = -0.35f;                              // ready
        else if (p.playing)                 a = 1.15f - 0.12f * handPattern (p).x;   // gentle mirror
        if (artBody && ! p.playing)         a = 1.17f;                               // as drawn
        drawPart (g, Part::ArmFree, place (Part::ArmFree, F + partSpec (Part::ArmFree).anchor + juce::Point<float> (0.0f, lift), a));
    }

    // the baton arm: aims at the beat pattern; the baton rides on its hand, tilted upward
    const auto& armSpec = partSpec (Part::ArmBaton);
    const juce::Point<float> shoulder = F + armSpec.anchor + juce::Point<float> (0.0f, lift);
    const auto hp = handPattern (p);
    const juce::Point<float> target = shoulder + juce::Point<float> (-22.0f + hp.x * 62.0f, 4.0f + hp.y * 50.0f);
    const auto aim = target - shoulder;
    const float armAngle = std::atan2 (aim.y, aim.x);
    const auto handOffset = armSpec.attach - armSpec.pivot;
    const juce::Point<float> hand = shoulder + juce::Point<float> (handOffset.x * std::cos (armAngle) - handOffset.y * std::sin (armAngle),
                                                                   handOffset.x * std::sin (armAngle) + handOffset.y * std::cos (armAngle));
    {
        juce::Point<float> bd { std::cos (armAngle) * 0.75f - 0.25f, std::sin (armAngle) * 0.6f - 0.55f };
        const float batonAngle = std::atan2 (bd.y, bd.x);
        drawPart (g, Part::Baton, place (Part::Baton, hand, batonAngle));
        if (p.playing && p.state == 1)   // a glint at the tip on each beat
        {
            const double pos = std::fmod (juce::jmax (0.0, p.beatPos), (double) juce::jmax (1, p.num));
            const float flash = juce::jmax (0.0f, 1.0f - (float) (pos - std::floor (pos)) * 5.0f);
            if (flash > 0.0f)
            {
                const auto& bsp = partSpec (Part::Baton);
                const auto tip = hand + juce::Point<float> (std::cos (batonAngle), std::sin (batonAngle)) * (bsp.w - bsp.pivot.x - 2.0f);
                g.setColour (Col::lampAmber.withAlpha (0.55f * flash));
                g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (tip));
            }
        }
    }
    drawPart (g, Part::ArmBaton, place (Part::ArmBaton, shoulder, armAngle));

    // speech bubble with the number he's saying
    if (p.playing && p.countWord > 0 && p.wordAge < 0.9f)
    {
        const float pop = juce::jmin (1.0f, p.wordAge * 8.0f + 0.4f);
        const float fade = juce::jlimit (0.0f, 1.0f, (0.9f - p.wordAge) * 3.0f);
        const auto anchor = F + partSpec (Part::Bubble).anchor + juce::Point<float> (0.0f, lift);
        const auto& bs = partSpec (Part::Bubble);
        const auto bubbleT = juce::AffineTransform::translation (-bs.pivot.x, -bs.pivot.y).scaled (pop).translated (anchor.x, anchor.y);
        g.beginTransparencyLayer (fade);
        drawPart (g, Part::Bubble, bubbleT);
        const int n = juce::jlimit (1, 12, p.countWord);
        const auto digit = (Part) ((int) Part::Digit1 + n - 1);
        const auto& ds = partSpec (digit);
        const auto centre = partSpec (Part::Bubble).attach.transformedBy (bubbleT);
        drawPart (g, digit, juce::AffineTransform::translation (-ds.pivot.x, -ds.pivot.y).scaled (pop).translated (centre.x, centre.y));
        g.endTransparencyLayer();
    }
}
} // namespace Skin
