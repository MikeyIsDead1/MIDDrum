#include "PluginEditor.h"

using namespace middrum;

namespace
{
const juce::Colour paper    (0xfff7f0dc);
const juce::Colour crayonBk (0xff2b2622);

juce::Font crayon (float h, bool bold = true)
{
    return juce::Font (juce::FontOptions ("Comic Sans MS", h, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Colour drumColour (int slot)
{
    static const juce::uint32 c[kNumSlots] = { 0xffe0463c, 0xff3a7bd5, 0xffe8b80c, 0xfff08a24,
                                               0xff3bb04a, 0xff8e5bc7, 0xff1cb5b0, 0xffe85a9b,
                                               // extras: sunny yellow first, then other happy colours
                                               0xffffc928, 0xffff7fa8, 0xff54c8f0, 0xff7ed957,
                                               0xffff9f45, 0xffa98bff, 0xff4fd6b0, 0xfff08080 };
    return juce::Colour (c[slot]);
}

using P = juce::Point<float>;
P mid (P a, P b) { return (a + b) * 0.5f; }

/** closed blob with a little jitter, like an ellipse drawn freehand */
juce::Path wobblyEllipse (juce::Rectangle<float> r, int seed, float wob = 2.5f)
{
    juce::Random rnd (seed);
    const int n = 26;
    std::vector<P> pts;
    for (int k = 0; k < n; ++k)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) k / (float) n;
        const float rx = r.getWidth() * 0.5f  + (rnd.nextFloat() - 0.5f) * wob * 2.0f;
        const float ry = r.getHeight() * 0.5f + (rnd.nextFloat() - 0.5f) * wob * 2.0f;
        pts.push_back ({ r.getCentreX() + rx * std::cos (a), r.getCentreY() + ry * std::sin (a) });
    }
    juce::Path p;
    p.startNewSubPath (mid (pts.back(), pts.front()));
    for (int k = 0; k < n; ++k)
        p.quadraticTo (pts[(size_t) k], mid (pts[(size_t) k], pts[(size_t) ((k + 1) % n)]));
    p.closeSubPath();
    return p;
}

juce::Path wobblyLine (P a, P b, int seed, float wob = 1.6f)
{
    juce::Random rnd (seed);
    const float len = a.getDistanceFrom (b);
    const int n = juce::jmax (2, (int) (len / 14.0f));
    const P d = (b - a) / (float) n;
    const P nrm (-d.y, d.x);
    const float nl = juce::jmax (0.001f, std::sqrt (nrm.x * nrm.x + nrm.y * nrm.y));

    juce::Path p;
    p.startNewSubPath (a);
    for (int k = 1; k <= n; ++k)
    {
        P q = a + d * (float) k;
        if (k < n) q += (nrm / nl) * ((rnd.nextFloat() - 0.5f) * wob * 2.0f);
        p.lineTo (q);
    }
    return p;
}

juce::Path wobblyRect (juce::Rectangle<float> r, int seed, float wob = 1.5f)
{
    juce::Path p;
    p.addPath (wobblyLine (r.getTopLeft(), r.getTopRight(), seed, wob));
    p.addPath (wobblyLine (r.getTopRight(), r.getBottomRight(), seed + 1, wob));
    p.addPath (wobblyLine (r.getBottomRight(), r.getBottomLeft(), seed + 2, wob));
    p.addPath (wobblyLine (r.getBottomLeft(), r.getTopLeft(), seed + 3, wob));
    return p;
}

/** outline drawn twice with slightly different wobble = scribbly pen */
void scribble (juce::Graphics& g, const juce::Path& p, juce::Colour c, float thick = 3.0f)
{
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void hatch (juce::Graphics& g, const juce::Path& area, juce::Colour c, int seed, float gap = 7.0f)
{
    const auto b = area.getBounds();
    juce::Random rnd (seed);
    g.saveState();
    g.reduceClipRegion (area, juce::AffineTransform());
    g.setColour (c);
    for (float x = b.getX() - b.getHeight(); x < b.getRight(); x += gap)
    {
        const float j = (rnd.nextFloat() - 0.5f) * 3.0f;
        g.drawLine (x + j, b.getBottom() + 2, x + b.getHeight() + j, b.getY() - 2, 2.2f);
    }
    g.restoreState();
}

float textWidth (const juce::Font& f, const juce::String& s)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, s, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}

/** each letter gets its own little tilt and bounce */
void wonkyText (juce::Graphics& g, const juce::String& text, float x, float y, float h,
                juce::Colour c, int seed, bool centred = false, float maxWidth = 0.0f)
{
    auto measure = [&text] (float height)
    {
        const auto font = crayon (height);
        float t = 0.0f;
        for (auto ch : text) t += textWidth (font, juce::String::charToString (ch)) + (ch == ' ' ? height * 0.3f : 0.0f);
        return t;
    };
    float total = measure (h);
    if (maxWidth > 0.0f && total > maxWidth)     // long names shrink to fit
    {
        h *= maxWidth / total;
        total = measure (h);
    }
    const auto f = crayon (h);
    juce::Random rnd (seed);
    if (centred) x -= total * 0.5f;

    g.setFont (f);
    g.setColour (c);
    for (auto ch : text)
    {
        const auto s = juce::String::charToString (ch);
        const float w = textWidth (f, s) + (ch == ' ' ? h * 0.3f : 0.0f);
        const float ang = (rnd.nextFloat() - 0.5f) * 0.3f;
        const float dy = (rnd.nextFloat() - 0.5f) * h * 0.2f;
        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (ang, x + w * 0.5f, y + h * 0.5f));
        g.drawText (s, juce::Rectangle<float> (x - 2.0f, y + dy, w + 4.0f, h), juce::Justification::centred, false);
        g.restoreState();
        x += w;
    }
}

//==============================================================================
// the drums
//==============================================================================
void drawCylinder (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour col, int seed, bool stand)
{
    const float eh = r.getWidth() * 0.26f;
    const float left = r.getX(), right = r.getRight();
    const float topY = r.getY(), botY = r.getBottom() - eh * 0.5f;

    if (stand)   // little tripod
    {
        const P c (r.getCentreX(), botY + eh * 0.5f);
        scribble (g, wobblyLine (c, { c.x - r.getWidth() * 0.35f, r.getBottom() + 22 }, seed + 20), crayonBk, 2.5f);
        scribble (g, wobblyLine (c, { c.x + r.getWidth() * 0.35f, r.getBottom() + 22 }, seed + 21), crayonBk, 2.5f);
        scribble (g, wobblyLine (c, { c.x, r.getBottom() + 26 }, seed + 22), crayonBk, 2.5f);
    }

    juce::Path body;
    body.startNewSubPath (left, topY + eh * 0.5f);
    body.lineTo (left, botY);
    body.quadraticTo (r.getCentreX(), botY + eh * 1.15f, right, botY);
    body.lineTo (right, topY + eh * 0.5f);
    body.closeSubPath();

    g.setColour (col.withAlpha (0.22f));
    g.fillPath (body);
    hatch (g, body, col.withAlpha (0.75f), seed);
    scribble (g, body, crayonBk);

    auto top = wobblyEllipse ({ left, topY, right - left, eh }, seed + 5, 1.6f);
    g.setColour (paper);
    g.fillPath (top);
    g.setColour (col.withAlpha (0.25f));
    g.fillPath (top);
    scribble (g, top, crayonBk);

    for (int k = 1; k < 5; ++k)   // lugs
    {
        const float x = left + (right - left) * (float) k / 5.0f;
        scribble (g, wobblyLine ({ x, topY + eh * 0.9f }, { x, botY - 6 }, seed + 30 + k, 0.8f), crayonBk.withAlpha (0.55f), 2.0f);
    }
}

void drawCymbal (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour col, int seed, float bellSize)
{
    const P c = r.getCentre();
    const auto tilt = juce::AffineTransform::rotation (-0.13f, c.x, c.y);

    scribble (g, wobblyLine ({ c.x, c.y }, { c.x - 2, r.getBottom() + 40 }, seed + 9), crayonBk, 3.0f);   // stand

    auto disc = wobblyEllipse (r.withSizeKeepingCentre (r.getWidth(), r.getHeight()), seed, 2.0f);
    disc.applyTransform (tilt);
    g.setColour (col.withAlpha (0.35f));
    g.fillPath (disc);
    hatch (g, disc, col.withAlpha (0.8f), seed + 2, 9.0f);
    scribble (g, disc, crayonBk);

    auto bell = wobblyEllipse (juce::Rectangle<float> (bellSize, bellSize * 0.62f).withCentre (c), seed + 3, 1.0f);
    bell.applyTransform (tilt);
    g.setColour (col.withAlpha (0.9f));
    g.fillPath (bell);
    scribble (g, bell, crayonBk, 2.5f);

    scribble (g, wobblyLine ({ r.getX() + r.getWidth() * 0.16f, c.y - r.getHeight() * 0.1f },
                             { r.getX() + r.getWidth() * 0.3f,  c.y - r.getHeight() * 0.3f }, seed + 11), crayonBk.withAlpha (0.5f), 2.0f);
}

void drawHat (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour col, int seed, bool open)
{
    const float gap = open ? 20.0f : 5.0f;
    const float h = r.getHeight() * 0.2f;
    const float cx = r.getCentreX();
    const float midY = r.getCentreY();

    scribble (g, wobblyLine ({ cx, midY - gap - h }, { cx, r.getBottom() + 12 }, seed + 4), crayonBk, 3.0f);

    for (int k = 0; k < 2; ++k)
    {
        const float y = k == 0 ? midY - gap * 0.5f - h : midY + gap * 0.5f;
        auto d = wobblyEllipse ({ r.getX(), y, r.getWidth(), h }, seed + k * 7, 1.6f);
        g.setColour (col.withAlpha (0.45f));
        g.fillPath (d);
        hatch (g, d, col.withAlpha (0.8f), seed + k, 9.0f);
        scribble (g, d, crayonBk);
    }
    if (open)   // little sizzle marks
        for (int k = 0; k < 3; ++k)
            scribble (g, wobblyLine ({ r.getRight() + 8, midY - 12 + k * 10.0f }, { r.getRight() + 22, midY - 18 + k * 12.0f }, seed + 40 + k, 0.8f), crayonBk.withAlpha (0.7f), 2.2f);
}

void drawKick (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour col, int seed)
{
    const float d = juce::jmin (r.getWidth(), r.getHeight()) * 0.9f;
    const auto outer = juce::Rectangle<float> (d, d).withCentre (r.getCentre().translated (0, -4));

    scribble (g, wobblyLine ({ outer.getX() + d * 0.2f, outer.getBottom() - d * 0.05f }, { outer.getX() + d * 0.12f, outer.getBottom() + 4 }, seed + 50), crayonBk, 3.0f);
    scribble (g, wobblyLine ({ outer.getRight() - d * 0.2f, outer.getBottom() - d * 0.05f }, { outer.getRight() - d * 0.12f, outer.getBottom() + 4 }, seed + 51), crayonBk, 3.0f);

    auto ring = wobblyEllipse (outer, seed, 3.0f);
    g.setColour (col.withAlpha (0.3f));
    g.fillPath (ring);
    hatch (g, ring, col.withAlpha (0.8f), seed + 1, 8.0f);
    scribble (g, ring, crayonBk, 3.5f);

    auto head = wobblyEllipse (outer.reduced (d * 0.13f), seed + 2, 2.5f);
    g.setColour (paper);
    g.fillPath (head);
    g.setColour (col.withAlpha (0.15f));
    g.fillPath (head);
    scribble (g, head, crayonBk, 3.0f);
}

/** the default picture for user-added samples: a wonky crayon smiley (opens its mouth when hit) */
void drawSmiley (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour col, int seed, float flash)
{
    const float d = juce::jmin (r.getWidth(), r.getHeight()) * 0.95f;
    const auto face = juce::Rectangle<float> (d, d).withCentre (r.getCentre());
    const P c = face.getCentre();

    auto ring = wobblyEllipse (face, seed, 3.0f);
    g.setColour (col.withAlpha (0.55f));
    g.fillPath (ring);
    hatch (g, ring, col.darker (0.15f).withAlpha (0.55f), seed + 1, 9.0f);
    scribble (g, ring, crayonBk, 3.5f);

    // rosy cheeks
    for (float sx : { -1.0f, 1.0f })
    {
        auto cheek = wobblyEllipse (juce::Rectangle<float> (d * 0.16f, d * 0.1f).withCentre ({ c.x + sx * d * 0.29f, c.y + d * 0.1f }), seed + 4 + (int) sx, 0.8f);
        g.setColour (juce::Colour (0xffff7a8a).withAlpha (0.55f));
        g.fillPath (cheek);
    }

    // eyes: two scribbled ovals with a highlight
    for (float sx : { -1.0f, 1.0f })
    {
        auto eye = wobblyEllipse (juce::Rectangle<float> (d * 0.1f, d * 0.17f).withCentre ({ c.x + sx * d * 0.2f, c.y - d * 0.13f }), seed + 9 + (int) sx, 0.9f);
        g.setColour (crayonBk);
        g.fillPath (eye);
        g.setColour (paper);
        g.fillEllipse (c.x + sx * d * 0.2f - d * 0.018f, c.y - d * 0.19f, d * 0.04f, d * 0.05f);
    }

    // mouth: a smile, or an open "O!" when the sample plays
    if (flash > 0.3f)
    {
        auto mouth = wobblyEllipse (juce::Rectangle<float> (d * 0.3f, d * 0.24f).withCentre ({ c.x, c.y + d * 0.26f }), seed + 14, 1.0f);
        g.setColour (juce::Colour (0xff7a1f1f));
        g.fillPath (mouth);
        scribble (g, mouth, crayonBk, 3.0f);
        g.setColour (juce::Colour (0xffff8a8a));
        g.fillEllipse (c.x - d * 0.07f, c.y + d * 0.3f, d * 0.14f, d * 0.07f);
    }
    else
    {
        juce::Random rnd (seed + 20);
        juce::Path smile;
        for (int k = 0; k <= 10; ++k)
        {
            const float t = (float) k / 10.0f;
            const float x = c.x - d * 0.27f + t * d * 0.54f;
            const float y = c.y + d * 0.16f + std::sin (t * juce::MathConstants<float>::pi) * d * 0.17f + (rnd.nextFloat() - 0.5f) * 1.6f;
            if (k == 0) smile.startNewSubPath (x, y); else smile.lineTo (x, y);
        }
        scribble (g, smile, crayonBk, 4.0f);
    }
}

void drawDrum (juce::Graphics& g, int slot, juce::Rectangle<float> r, int seed, float flash = 0.0f)
{
    const auto col = drumColour (slot);
    switch (slot)
    {
        case Kick:      drawKick (g, r, col, seed); break;
        case Snare:     drawCylinder (g, r.withSizeKeepingCentre (r.getWidth() * 0.78f, r.getHeight() * 0.62f).translated (0, -8), col, seed, true); break;
        case ClosedHat: drawHat (g, r.withSizeKeepingCentre (r.getWidth() * 0.82f, r.getHeight() * 0.7f).translated (0, -10), col, seed, false); break;
        case OpenHat:   drawHat (g, r.withSizeKeepingCentre (r.getWidth() * 0.82f, r.getHeight() * 0.7f).translated (0, -10), col, seed, true); break;
        case Tom1:      drawCylinder (g, r.withSizeKeepingCentre (r.getWidth() * 0.62f, r.getHeight() * 0.55f).translated (0, -4), col, seed, false); break;
        case Tom2:      drawCylinder (g, r.withSizeKeepingCentre (r.getWidth() * 0.72f, r.getHeight() * 0.62f).translated (0, -4), col, seed, false); break;
        case Crash:     drawCymbal (g, r.withSizeKeepingCentre (r.getWidth() * 0.92f, r.getHeight() * 0.3f).translated (0, -22), col, seed, 22.0f); break;
        case Ride:      drawCymbal (g, r.withSizeKeepingCentre (r.getWidth() * 0.98f, r.getHeight() * 0.36f).translated (0, -18), col, seed, 34.0f); break;
        default:        drawSmiley (g, r.translated (0, 2), col, seed, flash); break;
    }
}

void burst (juce::Graphics& g, juce::Point<float> c, float radius, float amount, int seed, juce::Colour col)
{
    juce::Random rnd (seed);
    for (int k = 0; k < 12; ++k)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) k / 12.0f + rnd.nextFloat() * 0.2f;
        const float r1 = radius * (0.95f + 0.1f * rnd.nextFloat());
        const float r2 = r1 + 14.0f * amount + 6.0f;
        g.setColour (col.withAlpha (juce::jlimit (0.0f, 1.0f, amount * 1.3f)));
        g.drawLine (c.x + r1 * std::cos (a), c.y + r1 * std::sin (a),
                    c.x + r2 * std::cos (a), c.y + r2 * std::sin (a), 3.0f);
    }
}
} // namespace

//==============================================================================
// Look and feel
//==============================================================================
CrayonLookAndFeel::CrayonLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, paper);
    setColour (juce::ComboBox::textColourId, crayonBk);
    setColour (juce::ComboBox::outlineColourId, crayonBk);
    setColour (juce::ComboBox::arrowColourId, crayonBk);
    setColour (juce::PopupMenu::backgroundColourId, paper);
    setColour (juce::PopupMenu::textColourId, crayonBk);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xffffd966));
    setColour (juce::PopupMenu::highlightedTextColourId, crayonBk);
    setColour (juce::AlertWindow::backgroundColourId, paper);
    setColour (juce::AlertWindow::textColourId, crayonBk);
    setColour (juce::AlertWindow::outlineColourId, crayonBk);
    setColour (juce::TextButton::textColourOffId, crayonBk);
    setColour (juce::TextButton::textColourOnId, crayonBk);
}

juce::Font CrayonLookAndFeel::getTextButtonFont (juce::TextButton&, int h) { return crayon ((float) h * 0.5f); }
juce::Font CrayonLookAndFeel::getComboBoxFont (juce::ComboBox&)            { return crayon (15.0f); }
juce::Font CrayonLookAndFeel::getPopupMenuFont()                           { return crayon (15.0f); }

void CrayonLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                          float startAngle, float endAngle, juce::Slider& s)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (5.0f);
    const int seed = (int) (juce::int64) (&s) & 0xffff;
    const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);

    auto blob = wobblyEllipse (r, seed, 1.6f);
    g.setColour (col.withAlpha (0.3f));
    g.fillPath (blob);
    scribble (g, blob, crayonBk, 2.6f);

    const float a = startAngle + pos * (endAngle - startAngle);
    const P c = r.getCentre();
    const float rad = r.getWidth() * 0.5f;
    scribble (g, wobblyLine (c, { c.x + rad * 0.92f * std::sin (a), c.y - rad * 0.92f * std::cos (a) }, seed + 3, 0.8f),
              crayonBk, 3.2f);
}

void CrayonLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    const auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    const int seed = (int) (juce::int64) (&b) & 0xffff;
    const auto col = b.findColour (juce::ToggleButton::tickColourId);
    const bool on = b.getToggleState();

    auto p = wobblyRect (r, seed, 1.3f);
    g.setColour (on ? col.withAlpha (0.85f) : (highlighted ? col.withAlpha (0.25f) : paper));
    g.fillPath (p);
    scribble (g, p, crayonBk, 2.2f);

    g.setColour (crayonBk);
    g.setFont (crayon (juce::jmin (15.0f, r.getHeight() * 0.7f)));
    g.drawText (b.getButtonText(), r.toNearestInt(), juce::Justification::centred, false);
}

void CrayonLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                                              bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    const int seed = (int) (juce::int64) (&b) & 0xffff;
    auto p = wobblyRect (r, seed, 1.5f);
    g.setColour (down ? bg.darker (0.2f) : (highlighted ? bg.brighter (0.15f) : bg));
    g.fillPath (p);
    scribble (g, p, crayonBk, 2.4f);
}

//==============================================================================
// DrumCell
//==============================================================================
static bool isAudioFile (const juce::File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}

DrumCell::DrumCell (MIDDrumProcessor& p, int s) : proc (p), slot (s)
{
    const auto col = drumColour (slot);
    const auto id = [this] (const char* prefix) { return juce::String (prefix) + juce::String (slot); };

    for (auto* sl : { &vol, &pan, &pitch })
    {
        sl->setSliderStyle (juce::Slider::RotaryVerticalDrag);
        sl->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        sl->setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        sl->setColour (juce::Slider::rotarySliderFillColourId, col);
        sl->setPopupDisplayEnabled (true, true, nullptr);
        sl->setScrollWheelEnabled (false);          // so the mouse wheel scrolls the kit instead
        addAndMakeVisible (*sl);
    }
    volA   = std::make_unique<SA> (proc.apvts, id ("vol"),   vol);
    panA   = std::make_unique<SA> (proc.apvts, id ("pan"),   pan);
    pitchA = std::make_unique<SA> (proc.apvts, id ("pitch"), pitch);
    for (auto* sl : { &vol, &pan, &pitch })
        sl->setDoubleClickReturnValue (true, 0.0);

    mute.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xffff7a7a));
    solo.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xffffe14d));
    learn.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff7fdc7f));
    for (auto* b : { &mute, &solo, &learn }) addAndMakeVisible (*b);

    loadBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffbfe3ff));
    loadBtn.setTooltip ("Pick a sample file for this drum");
    loadBtn.onClick = [this] { browse(); };
    addAndMakeVisible (loadBtn);

    if (slot >= kNumKit)
    {
        renameBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffffe08a));
        removeBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffffb3b3));
        renameBtn.setTooltip ("Name this sample");
        removeBtn.setTooltip ("Remove this sample");
        renameBtn.onClick = [this] { rename(); };
        removeBtn.onClick = [this] { confirmRemove(); };
        addAndMakeVisible (renameBtn);
        addAndMakeVisible (removeBtn);
    }

    muteA = std::make_unique<BA> (proc.apvts, id ("mute"), mute);
    soloA = std::make_unique<BA> (proc.apvts, id ("solo"), solo);

    learn.setTooltip ("MIDI learn: click, then hit a key / pad. The note is added to this drum.");
    learn.onClick = [this]
    {
        proc.setLearnSlot (learn.getToggleState() ? slot : -1);
    };
}

void DrumCell::resized()
{
    const int y = 216;
    vol.setBounds   (6,   y, 56, 56);
    pan.setBounds   (70,  y, 56, 56);
    pitch.setBounds (134, y, 56, 56);
    mute.setBounds  (202, y + 2,  64, 22);
    solo.setBounds  (202, y + 28, 64, 22);
    learn.setBounds (202, y + 54, 64, 22);
    loadBtn.setBounds (getWidth() - 76, 190, 66, 22);
    renameBtn.setBounds (getWidth() - 88, 8, 54, 22);
    removeBtn.setBounds (getWidth() - 30, 8, 22, 22);
}

void DrumCell::tick()
{
    const auto hits = proc.getHitCount (slot);
    bool changed = false;

    if (hits != lastHits) { lastHits = hits; flash = 1.0f; changed = true; }
    else if (flash > 0.0f) { flash = flash < 0.03f ? 0.0f : flash * 0.84f; changed = true; }

    const bool armed = proc.getLearnSlot() == slot;
    if (learn.getToggleState() != armed)
    {
        learn.setToggleState (armed, juce::dontSendNotification);
        learn.setButtonText (armed ? "hit a key" : "LEARN");
        changed = true;
    }

    const auto notes = proc.getNotesText (slot);
    if (notes != lastNotesText) { lastNotesText = notes; changed = true; }

    const auto nm = proc.getSlotName (slot);
    if (nm != lastName) { lastName = nm; changed = true; }

    if (changed) repaint();
}

void DrumCell::paint (juce::Graphics& g)
{
    const auto col = drumColour (slot);
    const auto area = getLocalBounds().toFloat();
    const int seed = 100 + slot * 17;

    g.setColour (crayonBk.withAlpha (0.25f));
    g.strokePath (wobblyRect (area.reduced (4.0f), seed, 1.8f), juce::PathStrokeType (2.0f));

    const auto drumRect = juce::Rectangle<float> (24.0f, 54.0f, area.getWidth() - 48.0f, 132.0f);

    // hit wobble
    g.saveState();
    if (flash > 0.0f)
        g.addTransform (juce::AffineTransform::scale (1.0f + 0.07f * flash, 1.0f + 0.07f * flash, drumRect.getCentreX(), drumRect.getCentreY()));
    drawDrum (g, slot, drumRect, seed, flash);
    g.restoreState();

    if (flash > 0.25f)
    {
        burst (g, drumRect.getCentre(), juce::jmin (drumRect.getWidth(), drumRect.getHeight()) * 0.58f, flash, seed, col.darker (0.2f));
        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (-0.18f, area.getWidth() - 62.0f, 36.0f));
        wonkyText (g, kDrums[slot].hitWord, area.getWidth() - 62.0f, slot >= kNumKit ? 44.0f : 24.0f, 24.0f, juce::Colour (0xffd8281c).withAlpha (flash), seed, true);
        g.restoreState();
    }

    // name + midi notes
    if (slot >= kNumKit)
        wonkyText (g, proc.getSlotName (slot), 12.0f, 8.0f, 26.0f, col.darker (0.5f), seed + 1, false, getWidth() - 12.0f - 100.0f);
    else
        wonkyText (g, kDrums[slot].name, 12.0f, 8.0f, 28.0f, col.darker (0.35f), seed + 1);
    g.setColour (crayonBk.withAlpha (0.7f));
    g.setFont (crayon (12.0f, false));
    g.drawText (lastNotesText.isEmpty() ? proc.getNotesText (slot) : lastNotesText,
                juce::Rectangle<int> (14, 36, 200, 15), juce::Justification::centredLeft, true);

    // sample name / drop hint
    const auto textArea = juce::Rectangle<int> (8, 190, getWidth() - 88, 22);
    if (proc.slotIsMissing (slot))
    {
        g.setColour (juce::Colour (0xffd8281c));
        g.setFont (crayon (14.0f));
        g.drawFittedText ("MISSING: " + proc.getSlotFile (slot).getFileName(),
                          textArea, juce::Justification::centred, 1);
        wonkyText (g, "?", area.getWidth() - 40.0f, slot >= kNumKit ? 40.0f : 6.0f, 40.0f, juce::Colour (0xffd8281c), seed + 8, true);
    }
    else if (proc.slotHasSample (slot))
    {
        g.setColour (crayonBk);
        g.setFont (crayon (14.0f, false));
        g.drawFittedText (proc.getSlotFile (slot).getFileName(), textArea, juce::Justification::centred, 1);
    }
    else
    {
        g.setColour (crayonBk.withAlpha (0.55f));
        g.setFont (crayon (14.0f, false));
        g.drawFittedText ("drop sample here", textArea, juce::Justification::centred, 1);
    }

    if (dragOver)
    {
        juce::Path dash;
        juce::PathStrokeType (4.0f).createDashedStroke (dash, wobblyRect (area.reduced (6.0f), seed, 1.5f), std::array<float, 2> { 10.0f, 6.0f }.data(), 2);
        g.setColour (col.darker (0.2f));
        g.fillPath (dash);
        wonkyText (g, "DROP IT!", area.getCentreX(), 90.0f, 34.0f, col.darker (0.4f), seed + 9, true);
    }

    // knob captions
    g.setColour (crayonBk);
    g.setFont (crayon (12.0f));
    g.drawText ("VOL",   6,   274, 56, 14, juce::Justification::centred);
    g.drawText ("PAN",   70,  274, 56, 14, juce::Justification::centred);
    g.drawText ("PITCH", 134, 274, 56, 14, juce::Justification::centred);
}

void DrumCell::mouseDown (const juce::MouseEvent& e)
{
    if (e.y > 212) return;

    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.addItem (1, "Load sample...");
        m.addItem (2, "Clear sample", proc.slotHasFile (slot));
        m.addItem (3, "Clear MIDI notes");
        if (slot >= kNumKit)
        {
            m.addSeparator();
            m.addItem (4, "Rename...");
            m.addItem (5, "Remove this sample");
        }
        m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<DrumCell> (this)] (int r)
        {
            if (safe == nullptr) return;
            if (r == 1) safe->browse();
            if (r == 2) safe->proc.clearSlot (safe->slot);
            if (r == 3) safe->proc.clearNotes (safe->slot);
            if (r == 4) safe->rename();
            if (r == 5) safe->confirmRemove();
        });
        return;
    }
    proc.auditionSlot (slot);
}

void DrumCell::browse()
{
    chooser = std::make_unique<juce::FileChooser> (juce::String ("Pick a sample for ") + kDrums[slot].name,
                                                   proc.getSlotFile (slot).getParentDirectory(),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<DrumCell> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != juce::File())
                                  safe->load (fc.getResult());
                          });
}

void DrumCell::rename()
{
    auto* aw = new juce::AlertWindow ("Name this sample", "Up to 14 characters - e.g. CLAP, COWBELL, FX 1",
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", proc.getSlotName (slot));
    aw->getTextEditor ("name")->setInputRestrictions (14);
    aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true,
                         juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<DrumCell> (this), aw] (int result)
                         {
                             if (result == 1 && safe != nullptr)
                                 safe->proc.setSlotName (safe->slot, aw->getTextEditorContents ("name"));
                         }),
                         true);
}

void DrumCell::confirmRemove()
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon,
                                      "Remove sample", "Remove \"" + proc.getSlotName (slot) + "\" from this kit?\n\nYour sample file is not touched.",
                                      "Remove", "Cancel", this),
                                  [safe = juce::Component::SafePointer<DrumCell> (this)] (int result)
                                  {
                                      if (safe != nullptr && result != 0) safe->proc.removeExtraSlot (safe->slot);
                                  });
}

void DrumCell::load (const juce::File& f)
{
    const auto err = proc.loadSample (slot, f);
    if (err.isNotEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "MIDDrum", err);
}

bool DrumCell::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (isAudioFile (juce::File (f))) return true;
    return false;
}

void DrumCell::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    for (auto& f : files)
        if (isAudioFile (juce::File (f))) { load (juce::File (f)); break; }
    repaint();
}

//==============================================================================
// AddCell
//==============================================================================
void AddCell::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const auto col = juce::Colour (0xff3bb04a);

    juce::Path dash;
    juce::PathStrokeType (4.0f).createDashedStroke (dash, wobblyRect (area.reduced (14.0f), 777, 2.0f), std::array<float, 2> { 12.0f, 8.0f }.data(), 2);
    g.setColour (hover ? col : crayonBk.withAlpha (0.45f));
    g.fillPath (dash);

    const P c (area.getCentreX(), area.getCentreY() - 14.0f);
    const float s = hover ? 40.0f : 34.0f;
    g.setColour (col.withAlpha (0.35f));
    g.fillPath (wobblyEllipse (juce::Rectangle<float> (s * 2.6f, s * 2.6f).withCentre (c), 31, 2.5f));
    scribble (g, wobblyLine ({ c.x - s, c.y }, { c.x + s, c.y }, 41), crayonBk, 7.0f);
    scribble (g, wobblyLine ({ c.x, c.y - s }, { c.x, c.y + s }, 42), crayonBk, 7.0f);

    wonkyText (g, "ADD A SAMPLE", area.getCentreX(), area.getCentreY() + 62.0f, 26.0f, col.darker (0.45f), 55, true);
    g.setColour (crayonBk.withAlpha (0.6f));
    g.setFont (crayon (13.0f, false));
    g.drawText ("any sound you like - name it, draw a face on it", getLocalBounds().withTop ((int) area.getCentreY() + 94).withHeight (18),
                juce::Justification::centred);
}

//==============================================================================
// Editor
//==============================================================================
MIDDrumEditor::MIDDrumEditor (MIDDrumProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    // kit-like layout: cymbals + toms on top, hats / snare / kick below, then any extras the user adds
    viewport.setViewedComponent (&panel, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (16);
    viewport.setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xffb9a98a));
    addAndMakeVisible (viewport);

    for (int i = 0; i < kNumSlots; ++i)
    {
        cells[(size_t) i] = std::make_unique<DrumCell> (proc, i);
        panel.addChildComponent (*cells[(size_t) i]);
    }
    addCell.onClick = [this]
    {
        if (proc.addExtraSlot() >= 0) scrollToEnd = true;
    };
    panel.addChildComponent (addCell);

    addAndMakeVisible (kitBox);
    kitBox.setTextWhenNothingSelected ("(kits...)");
    kitBox.onChange = [this]
    {
        if (refreshingList) return;
        const int idx = kitBox.getSelectedId() - 1;
        if (juce::isPositiveAndBelow (idx, kitFiles.size()))
            loadKitFile (kitFiles[idx]);
    };

    const juce::Colour btn[] = { juce::Colour (0xffbfe3ff), juce::Colour (0xffc9f0b0), juce::Colour (0xffc9f0b0),
                                 juce::Colour (0xffffb3b3), juce::Colour (0xffffe08a), juce::Colour (0xffe6d0ff) };
    int k = 0;
    for (auto* b : { &openBtn, &saveBtn, &saveAsBtn, &deleteBtn, &collectBtn, &resetBtn })
    {
        b->setColour (juce::TextButton::buttonColourId, btn[k++]);
        addAndMakeVisible (*b);
    }
    mainMixBtn.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff7fdc7f));
    mainMixBtn.setTooltip ("ON: the Main Mix output carries every drum. OFF: Main Mix is silent, use the separate drum outputs.");
    addAndMakeVisible (mainMixBtn);
    mainMixA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "mainmix", mainMixBtn);
    fixBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffff9a8a));
    addChildComponent (fixBtn);

    openBtn.onClick    = [this] { openKit(); };
    saveBtn.onClick    = [this] { saveKit(); };
    saveAsBtn.onClick  = [this] { saveKitAs(); };
    deleteBtn.onClick  = [this] { deleteKit(); };
    collectBtn.onClick = [this] { collectSamples(); };
    resetBtn.onClick   = [this] { proc.resetMidiMap(); };
    fixBtn.onClick     = [this] { chooseRelinkFolder(); };

    openBtn.setTooltip ("Open a .midkit from anywhere");
    collectBtn.setTooltip ("Copy all samples into one folder next to the kit, so it can be moved or backed up");

    proc.addChangeListener (this);
    refreshKitList();
    refresh();
    setResizeLimits (1116, 420, 1116, 1700);   // width fixed, height free
    setResizable (true, true);
    setSize (1116, 724);   // last: resized() needs everything above to exist
    startTimerHz (30);
}

MIDDrumEditor::~MIDDrumEditor()
{
    stopTimer();
    proc.removeChangeListener (this);
    proc.setLearnSlot (-1);
    setLookAndFeel (nullptr);
}

void MIDDrumEditor::resized()
{
    viewport.setBounds (0, 70, getWidth(), getHeight() - 70 - 32);

    kitBox.setBounds (292, 19, 170, 32);
    int x = 470;
    for (auto [b, w] : { std::pair<juce::TextButton*, int> { &openBtn, 72 }, { &saveBtn, 58 }, { &saveAsBtn, 86 },
                         { &deleteBtn, 66 }, { &collectBtn, 76 }, { &resetBtn, 96 } })
    {
        b->setBounds (x, 19, w, 32);
        x += w + 4;
    }
    mainMixBtn.setBounds (getWidth() - 128, 19, 118, 32);
    fixBtn.setBounds (getWidth() - 250, getHeight() - 30, 210, 26);
}

void MIDDrumEditor::paint (juce::Graphics& g)
{
    g.fillAll (paper);

    g.setColour (juce::Colour (0xff6ea8e0).withAlpha (0.18f));   // exercise-book lines
    for (int y = 28; y < getHeight(); y += 28)
        g.drawLine (0.0f, (float) y, (float) getWidth(), (float) y, 1.0f);

    wonkyText (g, "MIDDrum", 16.0f, 8.0f, 50.0f, juce::Colour (0xffd8281c), 7);
    g.setColour (crayonBk.withAlpha (0.6f));
    g.setFont (crayon (12.0f, false));
    g.drawText ("drop samples on the drums!", 18, 54, 260, 14, juce::Justification::centredLeft);

    const int last = proc.getLastNote();
    juce::String s = "last MIDI note in: ";
    if (last < 0) s << "-";
    else
    {
        const int slot = proc.getSlotForNote (last);
        s << last << (slot >= 0 ? juce::String (" = ") + proc.getSlotName (slot) : juce::String (" (not mapped - use LEARN)"));
    }
    if (proc.getKitName().isNotEmpty()) s << "     kit: " << proc.getKitName();

    g.setColour (crayonBk);
    g.setFont (crayon (14.0f, false));
    g.drawText (s, 14, getHeight() - 28, getWidth() - 260, 22, juce::Justification::centredLeft);
}

void MIDDrumEditor::timerCallback()
{
    for (auto& c : cells) if (c->isVisible()) c->tick();

    const auto s = juce::String (proc.getLastNote()) + juce::String (proc.getKitName());
    if (s != lastFooter) { lastFooter = s; repaint (0, getHeight() - 32, getWidth(), 32); }
}

void MIDDrumEditor::layoutCells()
{
    const int kitOrder[kNumKit] = { Crash, Tom1, Tom2, Ride, ClosedHat, OpenHat, Snare, Kick };
    int n = 0;
    auto place = [&n] (juce::Component& comp)
    {
        comp.setBounds ((n % 4) * 275, (n / 4) * 312, 275, 312);
        ++n;
    };

    for (int k : kitOrder) { cells[(size_t) k]->setVisible (true); place (*cells[(size_t) k]); }

    for (int i = kNumKit; i < kNumSlots; ++i)
    {
        const bool on = proc.isSlotActive (i);
        cells[(size_t) i]->setVisible (on);
        if (on) place (*cells[(size_t) i]);
    }

    addCell.setVisible (proc.getNumActiveExtras() < kNumSlots - kNumKit);
    if (addCell.isVisible()) place (addCell);

    panel.setSize (1100, ((n + 3) / 4) * 312);
}

void MIDDrumEditor::refresh()
{
    uint32_t mask = 0;
    for (int i = kNumKit; i < kNumSlots; ++i)
        if (proc.isSlotActive (i)) mask |= (1u << i);
    if (mask != lastActiveMask || panel.getHeight() == 0)
    {
        lastActiveMask = mask;
        layoutCells();
        if (scrollToEnd) { viewport.setViewPositionProportionately (0.0, 1.0); scrollToEnd = false; }
    }

    fixBtn.setVisible (proc.getNumMissing() > 0);
    refreshKitList();
    repaint();
}

void MIDDrumEditor::refreshKitList()
{
    refreshingList = true;
    kitFiles = MIDDrumProcessor::getKitsFolder().findChildFiles (juce::File::findFiles, false, "*.midkit");
    kitFiles.sort();

    kitBox.clear (juce::dontSendNotification);
    int selected = 0;
    for (int i = 0; i < kitFiles.size(); ++i)
    {
        kitBox.addItem (kitFiles[i].getFileNameWithoutExtension(), i + 1);
        if (kitFiles[i] == proc.getKitFile()) selected = i + 1;
    }
    if (selected > 0)
        kitBox.setSelectedId (selected, juce::dontSendNotification);
    else if (proc.getKitName().isNotEmpty())
        kitBox.setText (proc.getKitName(), juce::dontSendNotification);
    refreshingList = false;
}

void MIDDrumEditor::showError (const juce::String& title, const juce::String& msg)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, msg);
}

void MIDDrumEditor::loadKitFile (const juce::File& f)
{
    int missing = 0;
    const auto r = proc.loadKit (f, missing);
    if (r.failed()) { showError ("Open kit", r.getErrorMessage()); return; }
    refresh();
    if (missing > 0) promptRelink (missing);
}

void MIDDrumEditor::promptRelink (int n)
{
    const auto msg = juce::String (n) + (n == 1 ? " sample in this kit couldn't be found." : " samples in this kit couldn't be found.")
                     + "\n\nThey're marked MISSING on the drums. Pick the folder where they live now and MIDDrum will search it "
                       "(including sub-folders), or fix them one at a time by dropping a replacement on the drum.";

    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::WarningIcon,
                                                                                "Missing samples", msg,
                                                                                "Locate folder...", "Later", this),
                                  [safe = juce::Component::SafePointer<MIDDrumEditor> (this)] (int result)
                                  {
                                      if (safe != nullptr && result != 0) safe->chooseRelinkFolder();
                                  });
}

void MIDDrumEditor::chooseRelinkFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("Where are the missing samples?");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe = juce::Component::SafePointer<MIDDrumEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File()) return;
                              const int found = safe->proc.relinkFromFolder (fc.getResult());
                              const int left = safe->proc.getNumMissing();
                              juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Relink",
                                  juce::String (found) + " found." + (left > 0 ? " " + juce::String (left) + " still missing." : " All samples are back!"));
                              safe->refresh();
                          });
}

void MIDDrumEditor::openKit()
{
    MIDDrumProcessor::getKitsFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Open a MIDDrum kit", MIDDrumProcessor::getKitsFolder(), "*.midkit");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<MIDDrumEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != juce::File()) safe->loadKitFile (fc.getResult());
                          });
}

void MIDDrumEditor::saveKit()
{
    if (proc.getKitFile() == juce::File() || ! proc.getKitFile().getParentDirectory().exists())
        return saveKitAs();

    const auto r = proc.saveKit (proc.getKitFile());
    if (r.failed()) showError ("Save kit", r.getErrorMessage());
    refresh();
}

void MIDDrumEditor::saveKitAs()
{
    MIDDrumProcessor::getKitsFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save kit as...", MIDDrumProcessor::getKitsFolder(), "*.midkit");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<MIDDrumEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File()) return;
                              const auto r = safe->proc.saveKit (fc.getResult());
                              if (r.failed()) safe->showError ("Save kit", r.getErrorMessage());
                              safe->refresh();
                          });
}

void MIDDrumEditor::deleteKit()
{
    const auto f = proc.getKitFile();
    if (f == juce::File() || ! f.existsAsFile())
        return showError ("Delete kit", "There's no saved kit loaded to delete.");

    juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::QuestionIcon,
                                      "Delete kit", "Delete " + f.getFileName() + "?\n\nYour sample files are not touched - only the kit file.",
                                      "Delete", "Cancel", this),
                                  [safe = juce::Component::SafePointer<MIDDrumEditor> (this), f] (int result)
                                  {
                                      if (safe == nullptr || result == 0) return;
                                      f.deleteFile();
                                      safe->proc.setKitFile (juce::File());
                                      safe->refresh();
                                  });
}

void MIDDrumEditor::collectSamples()
{
    chooser = std::make_unique<juce::FileChooser> ("Pick (or make) a folder for this kit - samples are copied into a 'Samples' folder inside it",
                                                   MIDDrumProcessor::getKitsFolder());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe = juce::Component::SafePointer<MIDDrumEditor> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File()) return;
                              int copied = 0;
                              const auto r = safe->proc.collectSamples (fc.getResult(), copied);
                              if (r.failed()) safe->showError ("Collect samples", r.getErrorMessage());
                              else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Collect samples",
                                       juce::String (copied) + " samples copied and the kit saved in:\n" + fc.getResult().getFullPathName());
                              safe->refresh();
                          });
}
