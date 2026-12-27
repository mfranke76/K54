#pragma once
#include <juce_dsp/juce_dsp.h>
#include "PanelKit.h"

// ============================================================================
//  Anzeigen der SYNTH-Seite: Wellenform, Filterkurve, Huellkurve (mit der Maus ziehbar)
//  und das Keller54-Pegelband ueber der Tastatur
// ============================================================================
class ParamView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ParamView (K55Processor& p) : proc (p) {}
    /** vom Editor-Timer: neu zeichnen, wenn sich ein beteiligter Wert geaendert hat */
    void refresh()
    {
        float h = 0.0f, w = 1.0f;
        for (auto& id : watched) { h += w * proc.apvts.getRawParameterValue (id)->load(); w *= 1.618f; }
        h += (float) proc.sourceVersion.load() * 0.37f;
        if (h != last) { last = h; repaint(); }
    }
protected:
    float val (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    int idx (const juce::String& id) const { return juce::roundToInt (val (id)); }
    void setNorm (const char* id, float n) { if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, n)); }
    float norm (const char* id) const { auto* p = proc.apvts.getParameter (id); return p != nullptr ? p->getValue() : 0.0f; }
    void gesture (const char* id, bool start) { if (auto* p = proc.apvts.getParameter (id)) { if (start) p->beginChangeGesture(); else p->endChangeGesture(); } }
    void screen (juce::Graphics& g) { g.setColour (K54Colours::deep); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f); }
    static void curve (juce::Graphics& g, const juce::Path& line, juce::Rectangle<float> area, juce::Colour c)
    {
        auto fill = line;
        fill.lineTo (area.getRight(), area.getBottom());
        fill.lineTo (area.getX(), area.getBottom());
        fill.closeSubPath();
        g.setColour (c.withAlpha (0.16f));
        g.fillPath (fill);
        g.setColour (c);
        g.strokePath (line, { 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }
    K55Processor& proc;
    juce::StringArray watched;
private:
    float last = -1.0e9f;
};

class WaveThumb : public ParamView
{
public:
    WaveThumb (K55Processor& p, const char* w, const char* t, const char* ps) : ParamView (p), wave (w), table (t), pos (ps)
    { watched = { wave, table, pos, ParamID::pulseWidth }; }
    void paint (juce::Graphics& g) override
    {
        screen (g);
        auto a = getLocalBounds().toFloat().reduced (9.0f, 11.0f);
        const auto col = K54View::sectionAccent ("Oszillatoren");
        const int w = idx (wave);
        const float mid = a.getCentreY(), h = a.getHeight() * 0.5f;
        juce::Path p;
        auto plot = [&] (auto&& f)
        {
            const int n = (int) a.getWidth() * 2;
            for (int i = 0; i <= n; ++i)
            {
                const float y = mid - h * juce::jlimit (-1.0f, 1.0f, f ((float) i / (float) n));
                if (i == 0) p.startNewSubPath (a.getX(), y); else p.lineTo (a.getX() + a.getWidth() * (float) i / (float) n, y);
            }
        };
        auto square = [&] (float x, float width) { x = std::fmod (x * 2.0f, 1.0f); return x < width ? 0.85f : -0.85f; };
        switch (w)
        {
            case ParamChoices::wTri:    plot ([] (float x) { x = std::fmod (x * 2.0f + 0.25f, 1.0f); return 1.0f - 4.0f * std::abs (x - 0.5f); }); break;
            case ParamChoices::wSaw:    plot ([] (float x) { return 1.8f * std::fmod (x * 2.0f, 1.0f) - 0.9f; }); break;
            case ParamChoices::wSquare: plot ([&] (float x) { return square (x, 0.5f); }); break;
            case ParamChoices::wPulse:  plot ([&] (float x) { return square (x, val (ParamID::pulseWidth)); }); break;
            case ParamChoices::wTable:
                if (auto* t = proc.getTableForDisplay (idx (table)))
                    plot ([&] (float x) { return 0.95f * t->read (std::fmod ((double) x * 0.99999, 1.0), val (pos), 0); });
                break;
            default:
            {
                auto s = w == ParamChoices::wSample ? proc.getSample() : nullptr;
                const int bars = (int) (a.getWidth() / 4.0f);
                g.setColour (col);
                for (int i = 0; i < bars; ++i)
                {
                    float v = 0.05f;
                    if (s != nullptr && ! s->peaks.empty()) v = juce::jmax (0.04f, s->peaks[(size_t) (i * (int) s->peaks.size() / bars)]);
                    else if (w == ParamChoices::wPiano)     v = 0.95f * std::exp (-3.2f * (float) i / (float) bars) * (0.75f + 0.25f * std::sin ((float) i * 2.4f));
                    g.fillRoundedRectangle (a.getX() + (float) i * 4.0f, mid - v * h, 2.4f, 2.0f * v * h, 1.2f);
                }
                if (w == ParamChoices::wSample && s == nullptr)
                {
                    g.setColour (K54Colours::creamDim);
                    g.setFont (K54Fonts::text (11.5f));
                    g.drawFittedText ("noch leer", getLocalBounds().removeFromTop (22), juce::Justification::centred, 1);
                }
                return;
            }
        }
        g.setColour (col);
        g.strokePath (p, { 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }
private:
    juce::String wave, table, pos;
};

class FilterView : public ParamView
{
public:
    explicit FilterView (K55Processor& p) : ParamView (p)
    {
        watched = { ParamID::cutoff, ParamID::resonance, ParamID::fltType, ParamID::fltModel };
        setTooltip (ParamChoices::u8 ("Mit der Maus ziehen: links/rechts Cutoff, hoch/runter Resonanz"));
        setMouseCursor (juce::MouseCursor::UpDownLeftRightResizeCursor);
    }
    void paint (juce::Graphics& g) override
    {
        screen (g);
        auto a = area();
        const float fc = val (ParamID::cutoff), res = val (ParamID::resonance);
        const int type = idx (ParamID::fltType), model = idx (ParamID::fltModel);
        const auto col = K54View::sectionAccent ("Filter");
        g.setColour (K54Colours::line.withAlpha (0.6f));
        for (float f : { 100.0f, 1000.0f, 10000.0f }) g.fillRect (xFor (f), a.getY(), 1.0f, a.getHeight());
        juce::Path p;
        using C = std::complex<float>;
        for (int i = 0; i <= (int) a.getWidth(); i += 2)
        {
            const float f = 20.0f * std::pow (1000.0f, (float) i / a.getWidth());
            const C s (0.0f, f / fc);
            const C one (1.0f, 0.0f);
            C H;
            if (model == 2 || model == 4)
            {
                const float k = juce::jmax (0.09f, (model == 2 ? 1.6f - 1.42f * res : 1.9f - 1.82f * res));
                const C den = s * s + k * s + one;
                H = type == 2 ? k * s / den : type == 3 ? s * s / den : one / den;
                if (type == 0) H = model == 2 ? H / (s * s + 1.3f * s + one) : H / (s + one);
            }
            else
            {
                const float k = juce::jmin (3.85f, res * 4.0f);
                const C q = one + s, q4 = q * q * q * q, den = q4 + k;
                H = type == 1 ? q * q / den : type == 2 ? 2.0f * s * q * q / den : type == 3 ? s * s * s * s / den : one / den;
                H *= 1.0f + k * (model == 1 ? 0.8f : model == 3 ? 0.25f : 0.45f);
            }
            const float db = juce::Decibels::gainToDecibels (std::abs (H), -80.0f);
            const float y = juce::jlimit (a.getY(), a.getBottom(), a.getY() + a.getHeight() * (24.0f - db) / 66.0f);
            if (i == 0) p.startNewSubPath (a.getX(), y); else p.lineTo (a.getX() + (float) i, y);
        }
        curve (g, p, a, col);
        const float hx = xFor (fc), hy = a.getBottom() - 8.0f - (a.getHeight() - 16.0f) * res;
        g.setColour (K54Colours::cream);
        g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ hx, hy }));
    }
    void mouseDown (const juce::MouseEvent& e) override { gesture (ParamID::cutoff, true); gesture (ParamID::resonance, true); mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto a = area();
        const float f = 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (e.position.x - a.getX()) / a.getWidth()));
        if (auto* p = proc.apvts.getParameter (ParamID::cutoff)) p->setValueNotifyingHost (p->convertTo0to1 (f));
        setNorm (ParamID::resonance, (a.getBottom() - 8.0f - e.position.y) / (a.getHeight() - 16.0f));
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { gesture (ParamID::cutoff, false); gesture (ParamID::resonance, false); }
private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (6.0f, 6.0f); }
    float xFor (float f) const { auto a = area(); return a.getX() + a.getWidth() * std::log10 (juce::jlimit (20.0f, 20000.0f, f) / 20.0f) / 3.0f; }
};

class EnvView : public ParamView
{
public:
    EnvView (K55Processor& p, const char* a, const char* d, const char* s, const char* r) : ParamView (p), A (a), D (d), S (s), R (r)
    {
        watched = { a, d, s, r, ParamID::envModel };
        setTooltip (ParamChoices::u8 ("Punkte ziehen: Einschwingen, Abfall und Haltepegel, Ausklang"));
    }
    void paint (juce::Graphics& g) override
    {
        screen (g);
        const auto p = points();
        const bool ex = idx (ParamID::envModel) == 1;
        auto a = area();
        juce::Path c;
        c.startNewSubPath (a.getX(), a.getBottom());
        auto seg = [&] (juce::Point<float> f, juce::Point<float> t, float bend)
        {
            for (int i = 1; i <= 24; ++i)
            {
                const float x = (float) i / 24.0f;
                const float y = ex ? (1.0f - std::exp (-bend * x)) / (1.0f - std::exp (-bend)) : x;
                c.lineTo (f.x + (t.x - f.x) * x, f.y + (t.y - f.y) * y);
            }
        };
        seg ({ a.getX(), a.getBottom() }, p[0], 1.5f);
        seg (p[0], p[1], 3.2f);
        c.lineTo (p[2]);
        seg (p[2], p[3], 3.6f);
        curve (g, c, a, K54View::sectionAccent (ParamChoices::u8 ("Kurve")));
        g.setColour (K54Colours::cream);
        for (int i : { 0, 1, 3 }) g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (p[(size_t) i]));
    }
    void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (hit (e.position) >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = hit (e.position);
        for (auto* id : ids()) if (id != nullptr) gesture (id, true);
        startX = norm (drag == 0 ? A : drag == 1 ? D : R); startS = norm (S);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0) return;
        auto a = area();
        setNorm (drag == 0 ? A : drag == 1 ? D : R, startX + (float) e.getDistanceFromDragStartX() / (a.getWidth() * 0.29f));
        if (drag == 1) setNorm (S, startS - (float) e.getDistanceFromDragStartY() / a.getHeight());
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { for (auto* id : ids()) if (id != nullptr) gesture (id, false); drag = -1; }
private:
    std::array<const char*, 2> ids() const { return { drag == 0 ? A : drag == 1 ? D : drag == 3 ? R : nullptr, drag == 1 ? S : nullptr }; }
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (9.0f, 9.0f); }
    std::array<juce::Point<float>, 4> points() const
    {
        auto a = area();
        const float w = a.getWidth() * 0.29f, sy = a.getBottom() - a.getHeight() * val (S);
        const float x1 = a.getX() + w * norm (A), x2 = x1 + w * norm (D), x3 = a.getRight() - w, x4 = x3 + w * norm (R);
        return { juce::Point<float> (x1, a.getY()), { x2, sy }, { x3, sy }, { x4, a.getBottom() } };
    }
    int hit (juce::Point<float> q) const
    {
        const auto p = points();
        int best = -1; float d = 16.0f;
        for (int i : { 1, 0, 3 }) if (p[(size_t) i].getDistanceFrom (q) < d) { d = p[(size_t) i].getDistanceFrom (q); best = i; }
        return best;
    }
    const char *A, *D, *S, *R;
    int drag = -1;
    float startX = 0.0f, startS = 0.0f;
};

// ---------------------------------------------------------------------------
//  Pegelband: das Motiv aus dem Keller54-Logo als echtes Spektrum - tiefe Toene links, hohe rechts,
//  goldene Spitzen fallen langsam nach
class PegelBand : public juce::Component
{
public:
    explicit PegelBand (K55Processor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
    void update()
    {
        const int w = proc.scopePos.load();
        float pk = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            const float v = proc.scope[(size_t) ((w + i) & (N - 1))].load (std::memory_order_relaxed);
            pk = juce::jmax (pk, std::abs (v));
            buf[(size_t) i] = v * window[(size_t) i];
        }
        if (pk < 1.0e-5f && quiet) return;
        std::fill (buf.begin() + N, buf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (buf.data());
        const float sr = (float) juce::jmax (8000.0, proc.getSampleRate());
        quiet = true;
        for (int b = 0; b < bars; ++b)
        {
            const float f0 = 32.0f * std::pow (400.0f, (float) b / bars), f1 = 32.0f * std::pow (400.0f, (float) (b + 1) / bars);
            const int k0 = juce::jlimit (1, N / 2 - 1, (int) (f0 * N / sr)), k1 = juce::jlimit (k0 + 1, N / 2, (int) std::ceil (f1 * N / sr));
            float m = 0.0f;
            for (int k = k0; k < k1; ++k) m = juce::jmax (m, buf[(size_t) k]);
            const float db = juce::Decibels::gainToDecibels (m * 4.0f / N, -90.0f) + 9.0f * (float) b / bars;
            const float t = pk < 1.0e-5f ? 0.0f : juce::jlimit (0.0f, 1.0f, (db + 62.0f) / 56.0f);
            level[(size_t) b] += (t - level[(size_t) b]) * (t > level[(size_t) b] ? 0.65f : 0.2f);
            peak[(size_t) b] = juce::jmax (level[(size_t) b], peak[(size_t) b] - 0.012f);
            if (peak[(size_t) b] > 0.004f) quiet = false; else level[(size_t) b] = peak[(size_t) b] = 0.0f;
        }
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const float step = r.getWidth() / bars, bw = juce::jmin (3.4f, step * 0.46f), h = r.getHeight() - 3.0f;
        juce::Path a, b;
        for (int i = 0; i < bars; ++i)
        {
            const float x = r.getX() + step * ((float) i + 0.5f) - bw * 0.5f;
            const float lh = juce::jmax (2.0f, h * level[(size_t) i]);
            a.addRoundedRectangle (x, r.getBottom() - lh, bw, lh, bw * 0.5f);
            if (peak[(size_t) i] > 0.02f) b.addRoundedRectangle (x, r.getBottom() - h * peak[(size_t) i] - 3.0f, bw, 3.0f, 1.5f);
        }
        g.setColour (K54Colours::cream.withAlpha (0.32f));
        g.fillPath (a);
        g.setColour (K54Colours::gold);
        g.fillPath (b);
    }
private:
    static constexpr int order = 11, N = 1 << order, bars = 128;
    static_assert (N == K55Processor::scopeSize, "Groesse des Pegelpuffers");
    K55Processor& proc;
    juce::dsp::FFT fft { order };
    std::array<float, (size_t) N * 2> buf {};
    std::array<float, (size_t) N> window = [] { std::array<float, (size_t) N> w {}; for (int i = 0; i < N; ++i) w[(size_t) i] = 0.5f - 0.5f * (float) std::cos (juce::MathConstants<double>::twoPi * i / N); return w; }();
    std::array<float, (size_t) bars> level {}, peak {};
    bool quiet = false;
};
