#include "PluginEditor.h"

namespace
{
    const juce::Colour bg      { 0xff16181d };
    const juce::Colour panel   { 0xff20232a };
    const juce::Colour panel2  { 0xff2a2e37 };
    const juce::Colour text    { 0xffe8e8ea };
    const juce::Colour dim     { 0xff8a8f98 };
    const juce::Colour accent  { 0xff4fc3f7 };
    const juce::Colour warm    { 0xffffb74d };
    const juce::Colour green   { 0xff81c784 };
    const juce::Colour pink    { 0xfff06292 };
    const juce::Colour red     { 0xffe53935 };
    const juce::Colour violet  { 0xffb39ddb };

    constexpr int W = 960, margin = 16, gap = 10;
    constexpr int topH = 56, padH = 138, padComboH = 24;
    constexpr int leftColW = 130;
    constexpr int sectionH = 124, arpH = 84 + 146, progH = 132;

    juce::Colour rhythmColour (int r)
    {
        switch (r)
        {
            case chord::Strum:   return warm;
            case chord::Arpegio: return violet;
            default:             return green;
        }
    }

    juce::String degreeId (const char* prefix, int degree) { return juce::String (prefix) + juce::String (degree + 1); }

}

// ============================================================================
//  ChordPad
// ============================================================================
ChordPad::ChordPad (ChordAdictoProcessor& p, int d) : proc (p), degree (d) {}

void ChordPad::paint (juce::Graphics& g)
{
    const bool lit = pressed || (proc.activeDegreeMask.load() & (1u << degree)) != 0;
    const auto rc = rhythmColour (proc.rhythmFor (degree));
    auto r = getLocalBounds().toFloat().reduced (1.0f);

    g.setColour (lit ? rc.withAlpha (0.85f) : panel2);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (lit ? rc : rc.withAlpha (0.35f));
    g.drawRoundedRectangle (r, 10.0f, 1.5f);

    const auto ink = lit ? juce::Colour (0xff111111) : text;
    auto inner = r.reduced (10.0f, 8.0f);

    g.setColour (lit ? ink : dim);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (proc.romanFor (degree), inner.removeFromTop (20.0f), juce::Justification::centredLeft);

    // tecla que lo dispara
    static const char* keys[] = { "C", "D", "E", "F", "G", "A", "B" };
    const int octave = proc.triggerBaseNote() / 12 - 2;
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (juce::String (keys[degree]) + juce::String (octave),
                r.reduced (10.0f, 9.0f).removeFromTop (18.0f), juce::Justification::centredRight);

    g.setColour (ink);
    auto name = proc.chordNameFor (degree);
    g.setFont (juce::FontOptions (name.length() > 6 ? 21.0f : 27.0f, juce::Font::bold));
    g.drawFittedText (name, inner.removeFromTop (inner.getHeight() - 18.0f).toNearestInt(), juce::Justification::centred, 1);

    g.setColour (lit ? ink : rc);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (chord::rhythmName (proc.rhythmFor (degree)), inner, juce::Justification::centred);

    if (hover && ! lit)
    {
        // flechita en la esquina: se puede arrastrar a la pista
        const float x = r.getRight() - 16.0f, y = r.getBottom() - 8.0f;
        juce::Path arrow;
        arrow.startNewSubPath (x, y);
        arrow.lineTo (x + 8.0f, y - 8.0f);
        arrow.startNewSubPath (x + 3.0f, y - 8.0f);
        arrow.lineTo (x + 8.0f, y - 8.0f);
        arrow.lineTo (x + 8.0f, y - 3.0f);
        g.setColour (dim);
        g.strokePath (arrow, juce::PathStrokeType (1.4f));
    }
}

void ChordPad::mouseDown (const juce::MouseEvent&)
{
    pressed = true;
    dragging = false;
    proc.uiPress (degree);
    repaint();
}

void ChordPad::stopPreview()
{
    if (! pressed) return;
    pressed = false;
    proc.uiRelease (degree);
    repaint();
}

// Arrastrar un pad: lleva un compas de ese acorde (con su voicing y su ritmo) a la pista
void ChordPad::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6)
        return;

    stopPreview();

    // Nombre de archivo sin simbolos raros: G#m7 -> Gsharpm7, C(add9) -> Cadd9
    auto name = proc.chordNameFor (degree).replace ("#", "sharp").removeCharacters ("()+/");
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("ChordAdicto")
                          .getChildFile (name + " " + juce::Time::getCurrentTime().formatted ("%H%M%S") + ".mid");
    if (! proc.exportChordMidi (degree, file))
        return;

    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles (juce::StringArray (file.getFullPathName()), false, this,
        [safe = juce::Component::SafePointer<ChordPad> (this)]
        {
            if (safe != nullptr) safe->dragging = false;
        });
}

void ChordPad::mouseUp (const juce::MouseEvent&)
{
    stopPreview();
    dragging = false;
}

// ============================================================================
//  ArpStepGrid: arp por renglones
// ============================================================================
namespace
{
    // alto relativo de cada renglon
    constexpr float laneWeights[] = { 22.0f, 24.0f, 50.0f, 34.0f };
    const char* laneNames[] = { "Paso", "Nota", "Octava", "Largo" };
}

ArpStepGrid::ArpStepGrid (ChordAdictoProcessor& p) : proc (p) {}

juce::Rectangle<float> ArpStepGrid::laneArea (int lane) const
{
    auto r = getLocalBounds().toFloat();
    r.removeFromLeft (labelW);
    const float gap = 4.0f;
    float total = 0.0f;
    for (float w : laneWeights) total += w;
    const float scale = (r.getHeight() - gap * (numLanes - 1)) / total;
    float y = r.getY();
    for (int i = 0; i < lane; ++i) y += laneWeights[i] * scale + gap;
    return { r.getX(), y, r.getWidth(), laneWeights[lane] * scale };
}

float ArpStepGrid::colW() const { return laneArea (0).getWidth() / (float) chord::arp::maxSteps; }

int ArpStepGrid::stepAtX (float x) const
{
    const auto a = laneArea (0);
    if (x < a.getX() || x >= a.getRight()) return -1;
    return juce::jlimit (0, chord::arp::maxSteps - 1, (int) ((x - a.getX()) / colW()));
}

int ArpStepGrid::laneAtY (float y) const
{
    for (int l = 0; l < numLanes; ++l)
    {
        const auto a = laneArea (l);
        if (y >= a.getY() - 2.0f && y < a.getBottom() + 2.0f) return l;
    }
    return -1;
}

int ArpStepGrid::shownColour() const
{
    return proc.colourOf (juce::jlimit (0, ChordAdictoProcessor::numDegrees - 1, proc.arpDegree.load()));
}

void ArpStepGrid::paint (juce::Graphics& g)
{
    const int len = proc.arpLength();
    const long long now = proc.arpStepNow.load();
    const int playing = now >= 0 ? (int) (now % len) : -1;
    const int colour = shownColour();
    const float cw = colW();

    // nombres de los renglones (y el acorde cuyo color se muestra)
    for (int l = 0; l < numLanes; ++l)
    {
        const auto a = laneArea (l);
        g.setColour (dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (laneNames[l], juce::Rectangle<float> (0.0f, a.getY(), labelW - 6.0f, a.getHeight()), juce::Justification::centredLeft);
    }

    for (int i = 0; i < chord::arp::maxSteps; ++i)
    {
        const auto st = proc.getArpStep (i);
        const bool inPattern = i < len;
        const bool sounds = st.on && chord::arp::toneInColour (st.note, colour);
        const float x = laneArea (0).getX() + (float) i * cw;
        const float alpha = inPattern ? 1.0f : 0.3f;
        const auto on = (sounds ? violet : dim).withMultipliedAlpha (alpha);

        // Paso
        {
            auto c = juce::Rectangle<float> (x, laneArea (LaneStep).getY(), cw, laneArea (LaneStep).getHeight()).reduced (1.5f, 0.0f);
            g.setColour (st.on ? on : panel2.withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (c, 3.0f);
            if (i == playing) { g.setColour (text); g.drawRoundedRectangle (c.reduced (0.5f), 3.0f, 1.5f); }
            if (i % 4 == 0)   // marca de cada negra (sin numeros)
            {
                g.setColour ((st.on ? juce::Colour (0xff16161c) : dim).withMultipliedAlpha (alpha * 0.6f));
                g.fillEllipse (c.getCentreX() - 2.0f, c.getCentreY() - 2.0f, 4.0f, 4.0f);
            }
        }
        // Nota
        {
            auto c = juce::Rectangle<float> (x, laneArea (LaneNote).getY(), cw, laneArea (LaneNote).getHeight()).reduced (1.5f, 0.0f);
            g.setColour (panel2.withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (c, 3.0f);
            if (st.on)
            {
                g.setColour (on.withMultipliedAlpha (0.35f));
                g.fillRoundedRectangle (c, 3.0f);
                g.setColour ((sounds ? text : dim).withMultipliedAlpha (alpha));
                g.setFont (juce::FontOptions (cw < 26.0f ? 9.0f : 10.0f));
                g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                g.drawFittedText (juce::String (chord::arp::toneNumber (st.note, colour)),
                                  c.toNearestInt(), juce::Justification::centred, 1, 0.7f);
            }
        }
        // Octava: una barrita a la altura de la octava (-2 abajo, +2 arriba)
        {
            const auto a = laneArea (LaneOctave);
            auto c = juce::Rectangle<float> (x, a.getY(), cw, a.getHeight()).reduced (1.5f, 0.0f);
            g.setColour (panel2.withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (c, 3.0f);
            g.setColour (bg.withMultipliedAlpha (alpha));
            g.drawHorizontalLine ((int) c.getCentreY(), c.getX() + 2.0f, c.getRight() - 2.0f);
            if (st.on)
            {
                const float h = c.getHeight() / 5.0f;
                const float y = c.getY() + (float) (2 - st.octave) * h;
                g.setColour (on);
                g.fillRoundedRectangle (juce::Rectangle<float> (c.getX() + 2.0f, y + 1.0f, c.getWidth() - 4.0f, h - 2.0f), 2.0f);
                if (st.octave != 0)
                {
                    g.setColour (text.withMultipliedAlpha (alpha * 0.8f));
                    g.setFont (juce::FontOptions (9.0f));
                    g.drawText ((st.octave > 0 ? "+" : "") + juce::String (st.octave),
                                juce::Rectangle<float> (c.getX(), st.octave > 0 ? y + h : y - h, c.getWidth(), h),
                                juce::Justification::centred);
                }
            }
        }
        // Largo: barra desde abajo (ligado = llena y une con el siguiente)
        {
            const auto a = laneArea (LaneLength);
            auto c = juce::Rectangle<float> (x, a.getY(), cw, a.getHeight()).reduced (1.5f, 0.0f);
            g.setColour (panel2.withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (c, 3.0f);
            if (st.on)
            {
                const float frac = (float) st.len / (float) chord::arp::lenLegato;
                auto bar = c.reduced (2.0f, 2.0f);
                bar = bar.removeFromBottom (bar.getHeight() * frac);
                if (st.len == chord::arp::lenLegato) bar = bar.withRight (bar.getRight() + 5.0f);
                g.setColour (on.withMultipliedAlpha (0.75f));
                g.fillRoundedRectangle (bar, 2.0f);
            }
        }
    }

    // fin del patron
    if (len < chord::arp::maxSteps)
    {
        const float x = laneArea (0).getX() + (float) len * cw;
        g.setColour (violet.withAlpha (0.8f));
        g.fillRect (juce::Rectangle<float> (x - 1.0f, laneArea (0).getY(), 2.0f, laneArea (numLanes - 1).getBottom() - laneArea (0).getY()));
    }
}

void ArpStepGrid::setFromY (int lane, int step, float y)
{
    auto st = proc.getArpStep (step);
    const auto a = laneArea (lane);
    const float t = juce::jlimit (0.0f, 0.999f, (a.getBottom() - y) / a.getHeight());   // 0 abajo, 1 arriba
    if (lane == LaneOctave)       st.octave = (int) (t * 5.0f) - 2;
    else if (lane == LaneLength)  st.len = 1 + (int) (t * (float) chord::arp::lenLegato);
    else return;
    st.on = true;
    if (step >= proc.arpLength()) proc.setArpLength (step + 1);
    if (st != proc.getArpStep (step)) { proc.setArpStep (step, st); repaint(); }
}

void ArpStepGrid::showNoteMenu (int step)
{
    const int colour = shownColour();
    const auto cur = proc.getArpStep (step);
    juce::PopupMenu m;
    m.addSectionHeader ("Notas de " + proc.chordNameAt (juce::jlimit (0, 6, proc.arpDegree.load())));
    for (int d : chord::arp::colourNotes (colour))
        m.addItem (1 + d, juce::String (chord::arp::toneNumber (d, colour)) + "  (" + juce::String::fromUTF8 (chord::arp::toneName (d, colour).c_str()) + ")",
                   true, cur.on && cur.note == d);
    m.addSeparator();
    m.addItem (100, "Apagar el paso", cur.on);
    m.addItem (101, juce::CharPointer_UTF8 ("Terminar el patr\xc3\xb3n ac\xc3\xa1"), true, step + 1 == proc.arpLength());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
        [safe = juce::Component::SafePointer<ArpStepGrid> (this), step] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto st = safe->proc.getArpStep (step);
            if (r == 100)      st.on = false;
            else if (r == 101) { safe->proc.setArpLength (step + 1); safe->repaint(); return; }
            else               { st.note = r - 1; st.on = true; }
            safe->proc.setArpStep (step, st);
            if (st.on && step >= safe->proc.arpLength()) safe->proc.setArpLength (step + 1);
            safe->repaint();
        });
}

void ArpStepGrid::mouseDown (const juce::MouseEvent& e)
{
    dragLane = laneAtY (e.position.y);
    dragStep = stepAtX (e.position.x);
    if (dragLane < 0 || dragStep < 0) { dragLane = -1; return; }

    if (e.mods.isPopupMenu()) { showNoteMenu (dragStep); dragLane = -1; return; }

    auto st = proc.getArpStep (dragStep);
    switch (dragLane)
    {
        case LaneStep:
            paintOn = ! st.on;
            st.on = paintOn;
            proc.setArpStep (dragStep, st);
            if (paintOn && dragStep >= proc.arpLength()) proc.setArpLength (dragStep + 1);
            break;
        case LaneNote:
        {
            const auto notes = chord::arp::colourNotes (shownColour());
            auto it = std::find (notes.begin(), notes.end(), st.note);
            dragStartIndex = it == notes.end() ? 0 : (int) (it - notes.begin());
            dragStartY = e.position.y;
            if (! st.on)
            {
                st.on = true;
                if (it == notes.end()) st.note = notes.front();
                proc.setArpStep (dragStep, st);
                if (dragStep >= proc.arpLength()) proc.setArpLength (dragStep + 1);
            }
            break;
        }
        default:
            setFromY (dragLane, dragStep, e.position.y);
            break;
    }
    repaint();
}

void ArpStepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragLane < 0) return;
    const int step = stepAtX (juce::jlimit (laneArea (0).getX(), laneArea (0).getRight() - 1.0f, e.position.x));

    switch (dragLane)
    {
        case LaneStep:   // pintar prendido/apagado
            if (step >= 0 && proc.getArpStep (step).on != paintOn)
            {
                auto st = proc.getArpStep (step);
                st.on = paintOn;
                proc.setArpStep (step, st);
                if (paintOn && step >= proc.arpLength()) proc.setArpLength (step + 1);
                repaint();
            }
            break;
        case LaneNote:   // arrastrar arriba/abajo recorre las notas del color
        {
            const auto notes = chord::arp::colourNotes (shownColour());
            const int idx = juce::jlimit (0, (int) notes.size() - 1,
                                          dragStartIndex + (int) std::round ((dragStartY - e.position.y) / 12.0f));
            auto st = proc.getArpStep (dragStep);
            if (st.note != notes[(size_t) idx]) { st.note = notes[(size_t) idx]; proc.setArpStep (dragStep, st); repaint(); }
            break;
        }
        default:         // octava y largo: se dibujan arrastrando
            if (step >= 0) setFromY (dragLane, step, e.position.y);
            break;
    }
}

void ArpStepGrid::mouseUp (const juce::MouseEvent&) { dragLane = -1; }

void ArpStepGrid::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int step = stepAtX (e.position.x);
    const int lane = laneAtY (e.position.y);
    if (step < 0 || lane < 0 || std::abs (w.deltaY) < 1.0e-6f) return;
    auto st = proc.getArpStep (step);
    const int dir = w.deltaY > 0 ? 1 : -1;
    if (lane == LaneNote)
    {
        const auto notes = chord::arp::colourNotes (shownColour());
        auto it = std::find (notes.begin(), notes.end(), st.note);
        const int idx = it == notes.end() ? 0 : juce::jlimit (0, (int) notes.size() - 1, (int) (it - notes.begin()) + dir);
        st.note = notes[(size_t) idx];
    }
    else if (lane == LaneOctave) st.octave = juce::jlimit (-2, 2, st.octave + dir);
    else if (lane == LaneLength) st.len = juce::jlimit (1, chord::arp::lenLegato, st.len + dir);
    else return;
    st.on = true;
    proc.setArpStep (step, st);
    repaint();
}

// ============================================================================
//  VoicingEditor: octava de cada nota del acorde del pad seleccionado
// ============================================================================
namespace
{
    constexpr float vLabelH = 14.0f, vCellH = 14.0f;
    const char* roleShort (int role, int colour)
    {
        switch (role)
        {
            case 0: return "Fund";
            case 1: return colour == chord::Sus2 ? "2da" : "9na";
            case 2: return "3ra";
            case 3: return colour == chord::Sus4 ? "4ta" : "11na";
            case 4: return "5ta";
            default: return "7ma";
        }
    }
}

VoicingEditor::VoicingEditor (ChordAdictoProcessor& p) : proc (p)
{
    auto setup = [this] (juce::TextButton& b, const juce::String& t, int action, const juce::String& tip)
    {
        b.setButtonText (t);
        b.setTooltip (tip);
        b.onClick = [this, action] { proc.padVoicingAction (degree(), action); repaint(); };
        addAndMakeVisible (b);
    };
    setup (invUp,   juce::String::fromUTF8 ("Invertir \xe2\x86\x91"), ChordAdictoProcessor::InvertUp,
           juce::String::fromUTF8 ("La nota m\xc3\xa1s grave pasa una octava arriba."));
    setup (invDown, juce::String::fromUTF8 ("Invertir \xe2\x86\x93"), ChordAdictoProcessor::InvertDown,
           juce::String::fromUTF8 ("La nota m\xc3\xa1s aguda pasa una octava abajo."));
    setup (openBtn, "Abrir", ChordAdictoProcessor::OpenDrop2,
           juce::String::fromUTF8 ("La segunda nota desde arriba baja una octava (drop 2)."));
    setup (resetBtn, "Reset", ChordAdictoProcessor::ResetVoicing,
           juce::String::fromUTF8 ("Todas las notas vuelven a su lugar."));
    setTooltip (juce::String::fromUTF8 ("Voicing del \xc3\xbaltimo pad que tocaste: click en la octava de cada nota "
                                        "(o la rueda) para subirla o bajarla. Se guarda por pad y en la progresi\xc3\xb3n."));
}

int VoicingEditor::degree() const
{
    return juce::jlimit (0, ChordAdictoProcessor::numDegrees - 1, proc.arpDegree.load());
}

std::vector<int> VoicingEditor::roles() const
{
    std::vector<int> r;
    for (int x : chord::chordRoles (proc.colourOf (degree())))
        if (std::find (r.begin(), r.end(), x) == r.end()) r.push_back (x);
    return r;
}

juce::Rectangle<float> VoicingEditor::gridArea() const
{
    auto r = getLocalBounds().toFloat();
    return r.removeFromLeft (juce::jmin (r.getWidth() * 0.45f, 260.0f)).withHeight (vLabelH + 5 * vCellH + 4.0f);
}

juce::Rectangle<float> VoicingEditor::keysArea() const
{
    auto r = getLocalBounds().toFloat();
    r.removeFromLeft (gridArea().getWidth() + 16.0f);
    r.removeFromTop (30.0f);
    return r.withTrimmedBottom (2.0f);
}

void VoicingEditor::resized()
{
    auto r = getLocalBounds();
    r.removeFromLeft ((int) gridArea().getWidth() + 16);
    auto row = r.removeFromTop (24);
    const int w = (row.getWidth() - 3 * 6) / 4;
    for (auto* b : { &invUp, &invDown, &openBtn, &resetBtn })
    {
        b->setBounds (row.removeFromLeft (w));
        row.removeFromLeft (6);
    }
}

void VoicingEditor::paint (juce::Graphics& g)
{
    const int d = degree();
    const int colour = proc.colourOf (d);
    const auto rs = roles();
    const auto notes = proc.padVoicingNotes (d);
    const auto area = gridArea();
    const float colW = area.getWidth() / (float) juce::jmax (1, (int) rs.size());

    // columnas: una por nota del acorde; filas +2 .. -2
    for (size_t c = 0; c < rs.size(); ++c)
    {
        const int role = rs[c];
        const float x = area.getX() + (float) c * colW;
        const int off = proc.padOffset (d, role);
        g.setColour (dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (roleShort (role, colour), juce::Rectangle<float> (x, area.getY(), colW, vLabelH), juce::Justification::centred);

        juce::String noteName;
        for (auto& n : notes) if (n.role == role) noteName = juce::String (chord::noteName (n.note, proc.usesFlats()));

        for (int row = 0; row < 5; ++row)
        {
            const int value = 2 - row;
            auto cell = juce::Rectangle<float> (x, area.getY() + vLabelH + 2.0f + (float) row * vCellH, colW, vCellH).reduced (2.0f, 1.0f);
            const bool on = value == off;
            g.setColour (on ? accent : (value == 0 ? panel2.brighter (0.08f) : panel2));
            g.fillRoundedRectangle (cell, 3.0f);
            g.setColour (on ? bg : dim.withAlpha (0.6f));
            g.setFont (juce::FontOptions (10.0f, on ? juce::Font::bold : juce::Font::plain));
            g.drawText (on ? noteName : (value > 0 ? "+" + juce::String (value) : juce::String (value)), cell, juce::Justification::centred);
        }
    }

    // teclado: lo que suena (el bajo mas oscuro)
    auto keys = keysArea();
    if (notes.empty() || keys.getWidth() < 40.0f) return;
    int lo = notes.front().note, hi = notes.back().note;
    lo = (lo / 12) * 12;
    hi = juce::jmax (hi, lo + 35);
    hi = (hi / 12) * 12 + 11;
    auto isBlack = [] (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; };
    int whites = 0;
    for (int n = lo; n <= hi; ++n) if (! isBlack (n)) ++whites;
    const float ww = keys.getWidth() / (float) whites;
    auto colourFor = [&] (int n) -> juce::Colour
    {
        for (auto& v : notes) if (v.note == n) return v.role < 0 ? accent.darker (0.6f) : accent;
        return {};
    };
    int wi = 0;
    for (int n = lo; n <= hi; ++n)
        if (! isBlack (n))
        {
            auto k = juce::Rectangle<float> (keys.getX() + (float) wi * ww, keys.getY(), ww, keys.getHeight()).reduced (0.5f, 0.0f);
            const auto c = colourFor (n);
            g.setColour (c.isTransparent() ? text.withAlpha (0.85f) : c);
            g.fillRoundedRectangle (k, 2.0f);
            if (n % 12 == 0)
            {
                g.setColour (bg.withAlpha (0.7f));
                g.setFont (juce::FontOptions (9.0f));
                g.drawText (juce::String (chord::noteName (n)), k.removeFromBottom (12.0f), juce::Justification::centred);
            }
            ++wi;
        }
    wi = 0;
    for (int n = lo; n <= hi; ++n)
    {
        if (! isBlack (n)) { ++wi; continue; }
        auto k = juce::Rectangle<float> (keys.getX() + (float) wi * ww - ww * 0.3f, keys.getY(), ww * 0.6f, keys.getHeight() * 0.6f);
        const auto c = colourFor (n);
        g.setColour (c.isTransparent() ? bg : c);
        g.fillRoundedRectangle (k, 2.0f);
    }
}

void VoicingEditor::setAt (juce::Point<float> p)
{
    const auto area = gridArea();
    const auto rs = roles();
    if (rs.empty() || ! area.contains (p) || p.y < area.getY() + vLabelH + 2.0f) return;
    const int c = juce::jlimit (0, (int) rs.size() - 1, (int) ((p.x - area.getX()) / (area.getWidth() / (float) rs.size())));
    const int row = juce::jlimit (0, 4, (int) ((p.y - area.getY() - vLabelH - 2.0f) / vCellH));
    if (proc.padOffset (degree(), rs[(size_t) c]) != 2 - row)
    {
        proc.setPadOffset (degree(), rs[(size_t) c], 2 - row);
        repaint();
    }
}

void VoicingEditor::mouseDown (const juce::MouseEvent& e) { setAt (e.position); }
void VoicingEditor::mouseDrag (const juce::MouseEvent& e) { setAt (e.position); }

void VoicingEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto area = gridArea();
    const auto rs = roles();
    if (rs.empty() || ! area.contains (e.position) || std::abs (w.deltaY) < 1.0e-6f) return;
    const int c = juce::jlimit (0, (int) rs.size() - 1, (int) ((e.position.x - area.getX()) / (area.getWidth() / (float) rs.size())));
    const int role = rs[(size_t) c];
    proc.setPadOffset (degree(), role, proc.padOffset (degree(), role) + (w.deltaY > 0 ? 1 : -1));
    repaint();
}

// ============================================================================
//  ProgressionStrip
// ============================================================================
ProgressionStrip::ProgressionStrip (ChordAdictoProcessor& p) : proc (p) {}

juce::File ProgressionStrip::makeExportFile()
{
    return juce::File::getSpecialLocation (juce::File::tempDirectory)
               .getChildFile ("ChordAdicto")
               .getChildFile ("ChordAdicto_" + juce::Time::getCurrentTime().formatted ("%H%M%S") + ".mid");
}

juce::Rectangle<float> ProgressionStrip::slotArea() const
{
    return getLocalBounds().toFloat().reduced (10.0f, 10.0f).withTrimmedBottom (16.0f);
}

int ProgressionStrip::slotAt (juce::Point<float> p) const
{
    const auto a = slotArea();
    if (! a.contains (p)) return -1;
    const int len = proc.progressionLength();
    return juce::jlimit (0, len - 1, (int) ((p.x - a.getX()) / a.getWidth() * (float) len));
}

void ProgressionStrip::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (bounds, 8.0f);

    const int len = proc.progressionLength();
    const auto area = slotArea();
    const float w = area.getWidth() / (float) len;
    const int cursorIdx = proc.cursorSlot.load();
    const int playing = proc.playingSlot.load();
    const bool rec = proc.recording.load();

    for (int i = 0; i < len; ++i)
    {
        auto r = juce::Rectangle<float> (area.getX() + w * (float) i, area.getY(), w, area.getHeight()).reduced (3.0f);
        const auto si = proc.slotInfo (i);
        const int deg = si.degree;

        const bool isPlaying = i == playing;
        g.setColour (isPlaying ? accent.withAlpha (0.30f) : panel2);
        g.fillRoundedRectangle (r, 6.0f);

        if (deg >= 0)
        {
            const auto rc = rhythmColour (si.rhythm);
            g.setColour (rc.withAlpha (0.9f));
            g.fillRoundedRectangle (r.withHeight (4.0f), 2.0f);

            auto inner = r.reduced (4.0f);
            auto details = inner.removeFromBottom (14.0f);
            auto roman = inner.removeFromBottom (13.0f);
            g.setColour (text);
            g.setFont (juce::FontOptions (r.getWidth() < 90.0f ? 15.0f : 19.0f, juce::Font::bold));
            g.drawFittedText (proc.slotChordName (i), inner.withTrimmedTop (8.0f).toNearestInt(), juce::Justification::centred, 1);
            g.setColour (dim);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (proc.romanFor (deg), roman, juce::Justification::centred);
            g.setColour (rc.interpolatedWith (text, 0.35f));
            g.setFont (juce::FontOptions (r.getWidth() < 110.0f ? 9.0f : 10.5f));
            g.drawFittedText (proc.slotDetails (i), details.toNearestInt(), juce::Justification::centred, 1, 0.8f);
        }
        else
        {
            g.setColour (dim.withAlpha (0.6f));
            g.setFont (juce::FontOptions (18.0f));
            g.drawText ("-", r, juce::Justification::centred);
        }

        g.setColour (dim);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (juce::String (i + 1), r.reduced (5.0f, 6.0f), juce::Justification::topLeft);

        if (i == cursorIdx)
        {
            g.setColour (rec ? red : text.withAlpha (0.7f));
            g.drawRoundedRectangle (r, 6.0f, rec ? 2.2f : 1.4f);
        }
    }

    g.setColour (hover ? text : dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::CharPointer_UTF8 ("Arrastr\xc3\xa1 la progresi\xc3\xb3n a tu pista  \xc2\xb7  click derecho vac\xc3\xad" "a un casillero"),
                bounds.reduced (14.0f, 4.0f).removeFromBottom (16.0f), juce::Justification::centredRight);

    g.setColour (hover ? accent : accent.withAlpha (0.3f));
    const float dash[] = { 5.0f, 4.0f };
    juce::Path outline, dashed;
    outline.addRoundedRectangle (bounds.reduced (1.0f), 8.0f);
    juce::PathStrokeType (hover ? 1.6f : 1.1f).createDashedStroke (dashed, outline, dash, 2);
    g.fillPath (dashed);
}

void ProgressionStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6)
        return;

    const auto file = makeExportFile();
    if (! proc.exportMidi (file))
        return;

    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles (juce::StringArray (file.getFullPathName()), false, this,
        [safe = juce::Component::SafePointer<ProgressionStrip> (this)]
        {
            if (safe != nullptr) safe->dragging = false;
        });
}

void ProgressionStrip::mouseUp (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() >= 6) { dragging = false; return; }

    const int i = slotAt (e.position);
    if (i < 0) return;

    if (e.mods.isPopupMenu())
        proc.setSlot (i, -1);
    else
        proc.cursorSlot = i;

    ++proc.progressionVersion;
    repaint();
}

// ============================================================================
//  Editor
// ============================================================================
ChordAdictoEditor::ChordAdictoEditor (ChordAdictoProcessor& p)
    : AudioProcessorEditor (&p), proc (p), strip (p)
{
    lnf.setColour (juce::Slider::textBoxTextColourId,      text);
    lnf.setColour (juce::Slider::textBoxOutlineColourId,   juce::Colours::transparentBlack);
    lnf.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    lnf.setColour (juce::Slider::textBoxHighlightColourId, accent.withAlpha (0.4f));
    lnf.setColour (juce::Slider::rotarySliderFillColourId, accent);
    lnf.setColour (juce::Slider::rotarySliderOutlineColourId, panel2.brighter (0.15f));
    lnf.setColour (juce::Slider::thumbColourId,            text);
    lnf.setColour (juce::ComboBox::backgroundColourId,     panel2);
    lnf.setColour (juce::ComboBox::textColourId,           text);
    lnf.setColour (juce::ComboBox::outlineColourId,        juce::Colours::transparentBlack);
    lnf.setColour (juce::ComboBox::arrowColourId,          dim);
    lnf.setColour (juce::PopupMenu::backgroundColourId,    panel);
    lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.4f));
    lnf.setColour (juce::Label::textColourId,              dim);
    lnf.setColour (juce::Label::outlineColourId,           juce::Colours::transparentBlack);
    lnf.setColour (juce::Label::outlineWhenEditingColourId, accent);
    lnf.setColour (juce::TextEditor::backgroundColourId,   panel2);
    lnf.setColour (juce::TextEditor::textColourId,         text);
    lnf.setColour (juce::TextEditor::outlineColourId,      juce::Colours::transparentBlack);
    lnf.setColour (juce::TextButton::buttonColourId,       panel2);
    lnf.setColour (juce::TextButton::textColourOffId,      text);
    lnf.setColour (juce::TextButton::textColourOnId,       juce::Colours::white);
    lnf.setColour (juce::ToggleButton::textColourId,       text);
    lnf.setColour (juce::ToggleButton::tickColourId,       accent);
    lnf.setColour (juce::ToggleButton::tickDisabledColourId, dim);
    setLookAndFeel (&lnf);

    // Arriba
    combo ("key", juce::CharPointer_UTF8 ("T\xc3\xb3nica"));
    combo ("scale", "Escala");
    combo ("trigOct", "Teclas de acordes");
    combo ("blackKeys", "Teclas negras");
    toggle ("majorV", "V mayor");
    static_cast<juce::ToggleButton*> (controls.at ("majorV")->control.get())->setTooltip ("En Menor o D\xc3\xb3rica: el v pasa a ser mayor (Em -> E, Em7 -> E7). El resto de los acordes no cambia.");

    // Pads
    for (int d = 0; d < ChordAdictoProcessor::numDegrees; ++d)
    {
        pads.push_back (std::make_unique<ChordPad> (proc, d));
        addAndMakeVisible (*pads.back());
        combo (degreeId ("chordCol", d), {});
        combo (degreeId ("rhy", d), {});
        combo (degreeId ("place", d), {});
    }

    // Secciones
    // Color de todos los pads, a la izquierda
    for (int c = 0; c < chord::numColours; ++c)
        allColours.addItem (juce::String::fromUTF8 (chord::colourName (c)), c + 1);
    allColours.setTextWhenNothingSelected ("Color: varios");
    allColours.setJustificationType (juce::Justification::centred);
    allColours.setTooltip (juce::CharPointer_UTF8 ("Cambia el color de todos los acordes. Despu\xc3\xa9s pod\xc3\xa9s cambiar cada uno abajo de su pad."));
    allColours.onChange = [this] { if (allColours.getSelectedId() > 0) setAll ("chordCol", allColours.getSelectedId() - 1); };
    addAndMakeVisible (allColours);

    // Ritmo de todos los pads
    for (int r = 0; r < chord::numRhythms; ++r)
        allRhythms.addItem (juce::String::fromUTF8 (chord::rhythmName (r)), r + 1);
    allRhythms.setTextWhenNothingSelected ("Ritmo: varios");
    allRhythms.setJustificationType (juce::Justification::centred);
    allRhythms.setTooltip (juce::CharPointer_UTF8 ("Cambia el ritmo de todos los acordes. Despu\xc3\xa9s pod\xc3\xa9s cambiar cada uno abajo de su pad."));
    allRhythms.onChange = [this] { if (allRhythms.getSelectedId() > 0) setAll ("rhy", allRhythms.getSelectedId() - 1); };
    addAndMakeVisible (allRhythms);

    // Registro de todos los pads
    if (auto* pp = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter ("place1")))
        allPlacements.addItemList (pp->choices, 1);
    allPlacements.setTextWhenNothingSelected ("Registro: varios");
    allPlacements.setJustificationType (juce::Justification::centred);
    allPlacements.setTooltip (juce::CharPointer_UTF8 ("D\xc3\xb3nde suena cada acorde: Normal (en orden del i al VII) o Voice leading (la inversi\xc3\xb3n m\xc3\xa1s cercana al i). Para mover notas sueltas de octava, us\xc3\xa1 el editor de Voicing. Lo que grab\xc3\xa1s en la progresi\xc3\xb3n guarda esta info. El arpegio de ese acorde tambi\xc3\xa9n lo sigue."));
    allPlacements.onChange = [this] { if (allPlacements.getSelectedId() > 0) setAll ("place", allPlacements.getSelectedId() - 1); };
    addAndMakeVisible (allPlacements);

    allColoursLabel.setText ("Cambiar todos", juce::dontSendNotification);
    allColoursLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (allColoursLabel);

    toggle ("open", "Abierto");
    toggle ("bass", "Bajo");
    static_cast<juce::ToggleButton*> (controls.at ("bass")->control.get())
        ->setTooltip ("Agrega la fundamental una octava abajo del acorde.");
    knob ("strum", "Tiempo");
    if (auto* sl = dynamic_cast<juce::Slider*> (controls.at ("strum")->control.get()))
    {
        sl->setSliderStyle (juce::Slider::LinearHorizontal);
        sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
        controls.at ("strum")->label->setJustificationType (juce::Justification::centredLeft);
    }
    arpChordLabel.setFont (juce::FontOptions (12.0f));
    arpChordLabel.setColour (juce::Label::textColourId, dim);
    arpChordLabel.setJustificationType (juce::Justification::centredRight);
    arpChordLabel.setText ("Notas de " + proc.chordNameAt (juce::jlimit (0, ChordAdictoProcessor::numDegrees - 1, proc.arpDegree.load())),
                           juce::dontSendNotification);
    addAndMakeVisible (arpChordLabel);
    combo ("strumDir", juce::CharPointer_UTF8 ("Direcci\xc3\xb3n"));
    controls.at ("strumDir")->label->setJustificationType (juce::Justification::centredLeft);

    // Arpegio
    combo ("arpSteps",   "Pasos");
    combo ("arpRate",    "Velocidad");
    combo ("arpOctaves", "Octavas");
    combo ("arpReg",     "Registro");
    toggle ("arpLatch",  "Latch");
    static_cast<juce::ToggleButton*> (controls.at ("arpLatch")->control.get())
        ->setTooltip (juce::CharPointer_UTF8 ("El arpegio sigue sonando cuando solt\xc3\xa1s la tecla, hasta que toques otro acorde."));

    // Funciones sobre la grilla
    {
        arpFunctionsBtn.onClick = [this]
        {
            juce::PopupMenu m;
            for (int f = 0; f < chord::arp::numFunctions; ++f)
            {
                if (f == chord::arp::FnAllLegato || f == chord::arp::FnInit) m.addSeparator();
                m.addItem (f + 1, juce::String::fromUTF8 (chord::arp::functionName (f)));
            }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&arpFunctionsBtn),
                [safe = juce::Component::SafePointer<ChordAdictoEditor> (this)] (int result)
                {
                    if (safe == nullptr || result == 0) return;
                    safe->proc.arpApply (result - 1);
                    safe->arpGrid.repaint();
                });
        };
        addAndMakeVisible (arpFunctionsBtn);
    }

    // Presets del arp
    arpPresetBtn.onClick = [this] { showArpPresetMenu(); };
    arpPresetBtn.setTooltip (juce::CharPointer_UTF8 ("Guard\xc3\xa1 el patr\xc3\xb3n del arp (piano roll, pasos, velocidad, octavas y el color del acorde) y volv\xc3\xa9 a cargarlo cuando quieras. Al cargarlo, los 7 pads pasan a ese color."));
    addAndMakeVisible (arpPresetBtn);
    updateArpPresetButton();

    // Progresion
    combo ("progLen", "Largo");
    toggle ("progPlay", "Tocar con el proyecto");
    addAndMakeVisible (strip);
    addAndMakeVisible (arpGrid);
    addAndMakeVisible (voicingEditor);
    voicingChordLabel.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    voicingChordLabel.setColour (juce::Label::textColourId, text);
    {
        const int d = voicingEditor.degree();
        voicingChordLabel.setText (proc.chordNameAt (d) + "  (" + proc.romanFor (d) + ")", juce::dontSendNotification);
    }
    addAndMakeVisible (voicingChordLabel);
    arpGrid.setTooltip (juce::CharPointer_UTF8 ("Paso: click para prender o apagar (arrastr\xc3\xa1 para varios). "
                                                "Nota: arrastr\xc3\xa1 arriba/abajo o click derecho para elegir entre las notas del acorde. "
                                                "Octava y Largo: hac\xc3\xa9 click o dibuj\xc3\xa1 arrastrando. La rueda tambi\xc3\xa9n cambia el valor. "
                                                "Las notas que el color del acorde no tiene se ven en gris y no suenan."));

    recordBtn.setClickingTogglesState (true);
    recordBtn.setColour (juce::TextButton::buttonOnColourId, red);
    recordBtn.setToggleState (proc.recording.load(), juce::dontSendNotification);
    recordBtn.setTooltip ("Cada acorde que toques se escribe en el casillero marcado y avanza al siguiente");
    recordBtn.onClick = [this] { proc.recording = recordBtn.getToggleState(); strip.repaint(); };

    clearBtn.onClick = [this] { proc.clearProgression(); strip.repaint(); };

    saveBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Guardar MIDI",
                     juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("ChordAdicto.mid"), "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f != juce::File()) proc.exportMidi (f.withFileExtension (".mid"));
                              });
    };

    for (auto* b : { &recordBtn, &clearBtn, &saveBtn })
        addAndMakeVisible (*b);

    hint.setText (juce::CharPointer_UTF8 ("Grabar: toc\xc3\xa1 acordes y se van escribiendo en la progresi\xc3\xb3n. "
                                          "Click en un casillero para elegir d\xc3\xb3nde escribir."),
                  juce::dontSendNotification);
    hint.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (hint);

    setSize (W, topH + gap + padH + 3 * padComboH + 12 + gap + sectionH + gap + arpH + gap + progH + margin);
    syncAllCombo (allColours, "chordCol");
    syncAllCombo (allRhythms, "rhy");
    syncAllCombo (allPlacements, "place");
    startTimerHz (20);
}

ChordAdictoEditor::~ChordAdictoEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

ChordAdictoEditor::Labeled& ChordAdictoEditor::combo (const juce::String& id, const juce::String& label)
{
    auto l = std::make_unique<Labeled>();
    auto* cb = new juce::ComboBox();
    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)))
        cb->addItemList (param->choices, 1);
    else if (auto* ip = dynamic_cast<juce::AudioParameterInt*> (proc.apvts.getParameter (id)))
        for (int v = ip->getRange().getStart(); v <= ip->getRange().getEnd(); ++v)
            cb->addItem (juce::String (v), v - ip->getRange().getStart() + 1);
    cb->setJustificationType (juce::Justification::centred);
    l->control.reset (cb);
    l->ca = std::make_unique<ComboAttachment> (proc.apvts, id, *cb);
    if (label.isNotEmpty())
    {
        l->label = std::make_unique<juce::Label> (id + "_l", label);
        l->label->setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (*l->label);
    }
    addAndMakeVisible (*cb);
    auto& ref = *l;
    controls[id] = std::move (l);
    return ref;
}

ChordAdictoEditor::Labeled& ChordAdictoEditor::knob (const juce::String& id, const juce::String& label)
{
    auto l = std::make_unique<Labeled>();
    auto* s = new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
    s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    s->setColour (juce::Slider::textBoxTextColourId, text);
    s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    l->control.reset (s);
    l->sa = std::make_unique<SliderAttachment> (proc.apvts, id, *s);
    l->label = std::make_unique<juce::Label> (id + "_l", label);
    l->label->setFont (juce::FontOptions (12.0f));
    l->label->setJustificationType (juce::Justification::centred);
    addAndMakeVisible (*l->label);
    addAndMakeVisible (*s);
    auto& ref = *l;
    controls[id] = std::move (l);
    return ref;
}

ChordAdictoEditor::Labeled& ChordAdictoEditor::toggle (const juce::String& id, const juce::String& label)
{
    auto l = std::make_unique<Labeled>();
    auto* b = new juce::ToggleButton (label);
    l->control.reset (b);
    l->ba = std::make_unique<ButtonAttachment> (proc.apvts, id, *b);
    addAndMakeVisible (*b);
    auto& ref = *l;
    controls[id] = std::move (l);
    return ref;
}

void ChordAdictoEditor::setAll (const char* prefix, int value)
{
    for (int d = 0; d < ChordAdictoProcessor::numDegrees; ++d)
        if (auto* p = proc.apvts.getParameter (degreeId (prefix, d)))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
            p->endChangeGesture();
        }
}

// Muestra el valor si todos los pads coinciden; si no, "Mezcla"
void ChordAdictoEditor::syncAllCombo (juce::ComboBox& box, const char* prefix)
{
    int common = -1;
    bool same = true;
    for (int d = 0; d < ChordAdictoProcessor::numDegrees && same; ++d)
    {
        const int v = (int) proc.apvts.getRawParameterValue (degreeId (prefix, d))->load();
        if (common < 0) common = v; else same = v == common;
    }
    const int id = same ? common + 1 : 0;
    if (box.getSelectedId() != id && ! box.isPopupActive())
        box.setSelectedId (id, juce::dontSendNotification);
}

void ChordAdictoEditor::timerCallback()
{
    {
        const int d = voicingEditor.degree();
        const auto t = proc.chordNameAt (d) + "  (" + proc.romanFor (d) + ")" + (proc.padVoicingEdited (d) ? juce::String (" *") : juce::String());
        if (voicingChordLabel.getText() != t) voicingChordLabel.setText (t, juce::dontSendNotification);
        voicingEditor.repaint();
    }
    {
        const auto t = "Notas de " + proc.chordNameAt (juce::jlimit (0, ChordAdictoProcessor::numDegrees - 1, proc.arpDegree.load()));
        if (arpChordLabel.getText() != t) arpChordLabel.setText (t, juce::dontSendNotification);
    }
    syncAllCombo (allColours, "chordCol");
    syncAllCombo (allRhythms, "rhy");
    syncAllCombo (allPlacements, "place");
    if (! arpPresetBtn.getButtonText().endsWith (proc.arpPresetName) || (proc.arpPresetName.isEmpty() && arpPresetBtn.getButtonText() != "Presets"))
        updateArpPresetButton();

    // "V mayor" solo tiene efecto en Menor y Dorica
    const int scale = (int) proc.apvts.getRawParameterValue ("scale")->load();
    controls.at ("majorV")->control->setEnabled (scale == chord::Menor || scale == chord::Dorica);

    for (auto& p : pads) p->repaint();
    arpGrid.repaint();
    strip.repaint();
    if (recordBtn.getToggleState() != proc.recording.load())
        recordBtn.setToggleState (proc.recording.load(), juce::dontSendNotification);
}

void ChordAdictoEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    // Titulo
    g.setColour (text);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("CHORD", margin, 0, 90, topH, juce::Justification::centredLeft);
    g.setColour (pink);
    g.drawText ("ADICTO", margin + 86, 0, 120, topH, juce::Justification::centredLeft);

    auto section = [&] (juce::Rectangle<int> r, const juce::String& title, juce::Colour c)
    {
        if (r.isEmpty()) return;
        g.setColour (panel);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (c);
        g.fillRoundedRectangle (r.toFloat().withWidth (4.0f), 2.0f);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (title, r.reduced (14, 6).removeFromTop (16), juce::Justification::centredLeft);
    };
    section (sectionAcorde,  "ACORDES", green);
    if (! sectionAcorde.isEmpty())
    {
        g.setColour (dim);
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (juce::CharPointer_UTF8 ("Toc\xc3\xa1 un pad para escucharlo, arrastralo a la pista para llevarte el acorde."),
                          sectionAcorde.reduced (14, 0).withTrimmedTop (30).withHeight (padH - 60),
                          juce::Justification::topLeft, 5);
    }
    section (sectionVoicing, "VOICING", accent);
    section (sectionRitmo,   "STRUM",   warm);
    section (sectionArp,     "ARPEGIO", violet);


    g.setColour (warm);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText (juce::CharPointer_UTF8 ("PROGRESI\xc3\x93N"), sectionProg.getX(), sectionProg.getY(), 120, 28,
                juce::Justification::centredLeft);
}

void ChordAdictoEditor::resized()
{
    auto place = [this] (const juce::String& id, juce::Rectangle<int> r, int labelH = 16)
    {
        auto& c = *controls.at (id);
        if (c.label != nullptr)
        {
            c.label->setBounds (r.removeFromTop (labelH));
        }
        c.control->setBounds (r);
    };

    auto area = getLocalBounds().reduced (margin, 0);

    // Arriba
    auto top = area.removeFromTop (topH);
    top.removeFromLeft (220);
    const int cy = (topH - 46) / 2 + 2;
    auto topRow = top.withY (cy).withHeight (44);
    place ("key", topRow.removeFromLeft (80));       topRow.removeFromLeft (gap);
    place ("scale", topRow.removeFromLeft (110));    topRow.removeFromLeft (gap);
    place ("trigOct", topRow.removeFromLeft (120));  topRow.removeFromLeft (gap * 2);
    controls.at ("majorV")->control->setBounds (topRow.removeFromLeft (100).withTrimmedTop (16));
    topRow.removeFromLeft (gap);
    place ("blackKeys", topRow.removeFromLeft (160));

    area.removeFromTop (gap);

    // Pads, con la columna de "color de todos" a la izquierda
    auto padRow = area.removeFromTop (padH + 3 * padComboH + 12);
    sectionAcorde = padRow.removeFromLeft (leftColW);
    padRow.removeFromLeft (gap);
    {
        auto c = sectionAcorde;
        const int colourRowY = c.getY() + padH + 4;
        const int rhythmRowY = colourRowY + padComboH + 4;
        allColours.setBounds (c.getX() + 10, colourRowY, c.getWidth() - 20, padComboH);
        allPlacements.setBounds (c.getX() + 10, rhythmRowY, c.getWidth() - 20, padComboH);   // segundo: registro
        allRhythms.setBounds (c.getX() + 10, rhythmRowY + padComboH + 4, c.getWidth() - 20, padComboH);   // tercero: ritmo
        allColoursLabel.setBounds (c.getX() + 8, colourRowY - 20, c.getWidth() - 16, 18);
    }
    const int padW = (padRow.getWidth() - gap * (ChordAdictoProcessor::numDegrees - 1)) / ChordAdictoProcessor::numDegrees;
    for (int d = 0; d < ChordAdictoProcessor::numDegrees; ++d)
    {
        auto col = padRow.removeFromLeft (padW);
        padRow.removeFromLeft (gap);
        pads[(size_t) d]->setBounds (col.removeFromTop (padH));
        col.removeFromTop (4);
        controls.at (degreeId ("chordCol", d))->control->setBounds (col.removeFromTop (padComboH));
        col.removeFromTop (4);
        controls.at (degreeId ("place", d))->control->setBounds (col.removeFromTop (padComboH));
        col.removeFromTop (4);
        controls.at (degreeId ("rhy", d))->control->setBounds (col.removeFromTop (padComboH));
    }

    area.removeFromTop (gap);

    // Secciones
    auto row = area.removeFromTop (sectionH);
    sectionRitmo   = row.removeFromRight (250);  row.removeFromRight (gap);
    sectionVoicing = row;
    {
        auto r = sectionVoicing.reduced (14, 0).withTrimmedTop (28).withTrimmedBottom (8);
        auto left = r.removeFromLeft (leftColW - 14);
        voicingChordLabel.setBounds (left.removeFromTop (24));
        left.removeFromTop (6);
        controls.at ("open")->control->setBounds (left.removeFromTop (26));
        controls.at ("bass")->control->setBounds (left.removeFromTop (26));
        r.removeFromLeft (gap);
        voicingEditor.setBounds (r);
    }
    {
        auto r = sectionRitmo.reduced (14, 0).withTrimmedTop (28).withTrimmedBottom (8);
        auto& strum = *controls.at ("strum");
        auto a = r.removeFromTop (40);
        strum.label->setBounds (a.removeFromLeft (64));
        strum.control->setBounds (a);
        r.removeFromTop (6);
        auto& dir = *controls.at ("strumDir");
        auto b = r.removeFromTop (30);
        dir.label->setBounds (b.removeFromLeft (64));
        dir.control->setBounds (b);
    }

    area.removeFromTop (gap);

    // Arpegio
    sectionArp = area.removeFromTop (arpH);
    {
        auto r = sectionArp.reduced (14, 0).withTrimmedTop (24).withTrimmedBottom (8);
        auto arpRow = r.removeFromTop (44);
        r.removeFromTop (8);
        arpGrid.setBounds (r);

        const std::pair<const char*, int> cols[] = {
            { "arpSteps", 70 }, { "arpRate", 86 }, { "arpOctaves", 76 }, { "arpReg", 86 } };
        for (auto& [id, w] : cols)
            place (id, arpRow.removeFromLeft (w).withTrimmedRight (6));
        controls.at ("arpLatch")->control->setBounds (arpRow.removeFromLeft (80).withTrimmedTop (16));
        arpFunctionsBtn.setBounds (arpRow.removeFromLeft (110).withTrimmedTop (18).withTrimmedBottom (2));
        arpRow.removeFromLeft (6);
        arpPresetBtn.setBounds (arpRow.removeFromLeft (200).withTrimmedTop (18).withTrimmedBottom (2));
        arpChordLabel.setBounds (arpRow.withTrimmedTop (18).withTrimmedBottom (2));
    }

    area.removeFromTop (gap);

    // Progresion
    sectionProg = area.removeFromTop (progH);
    auto prog = sectionProg;
    auto header = prog.removeFromTop (28);
    header.removeFromLeft (110);
    controls.at ("progLen")->control->setBounds (header.removeFromLeft (120).reduced (0, 2));
    header.removeFromLeft (gap);
    recordBtn.setBounds (header.removeFromLeft (80).reduced (0, 2));
    header.removeFromLeft (gap);
    controls.at ("progPlay")->control->setBounds (header.removeFromLeft (190));
    saveBtn.setBounds (header.removeFromRight (110).reduced (0, 2));
    header.removeFromRight (gap);
    clearBtn.setBounds (header.removeFromRight (80).reduced (0, 2));

    prog.removeFromTop (6);
    hint.setBounds (prog.removeFromBottom (20));
    strip.setBounds (prog);
}

// ---- Presets del arp ------------------------------------------------------------
void ChordAdictoEditor::updateArpPresetButton()
{
    arpPresetBtn.setButtonText (proc.arpPresetName.isEmpty() ? juce::String ("Presets")
                                                             : "Preset: " + proc.arpPresetName);
}

void ChordAdictoEditor::showArpPresetMenu()
{
    const auto names = ChordAdictoProcessor::arpPresetNames();
    juce::PopupMenu m, del;
    enum { idSave = 1, idSaveAs, idFolder, idLoad = 1000, idDelete = 2000 };

    if (names.isEmpty())
        m.addItem (-1, juce::CharPointer_UTF8 ("Todav\xc3\xad" "a no guardaste presets"), false);
    for (int i = 0; i < names.size(); ++i)
    {
        const int c = ChordAdictoProcessor::arpPresetColour (names[i]);
        m.addItem (idLoad + i, c < 0 ? names[i] : names[i] + "  (" + juce::String::fromUTF8 (chord::colourName (c)) + ")",
                   true, names[i] == proc.arpPresetName);
        del.addItem (idDelete + i, names[i]);
    }
    m.addSeparator();
    const bool canSave = ChordAdictoProcessor::arpPresetExists (proc.arpPresetName);
    m.addItem (idSave, canSave ? juce::String ("Guardar \"" + proc.arpPresetName + "\"") : juce::String ("Guardar"), canSave);
    m.addItem (idSaveAs, juce::CharPointer_UTF8 ("Guardar como\xe2\x80\xa6"));
    if (! names.isEmpty()) m.addSubMenu ("Borrar", del);
    m.addItem (idFolder, "Abrir la carpeta de presets");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&arpPresetBtn),
        [safe = juce::Component::SafePointer<ChordAdictoEditor> (this), names] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto& ed = *safe;
            if (r >= idDelete)
            {
                const auto name = names[r - idDelete];
                ChordAdictoProcessor::deleteArpPreset (name);
                if (name == ed.proc.arpPresetName) ed.proc.arpPresetName = {};
            }
            else if (r >= idLoad)
            {
                ed.proc.loadArpPreset (names[r - idLoad]);
                ed.arpGrid.repaint();
            }
            else if (r == idSave)   ed.saveArpPresetAs (ed.proc.arpPresetName);
            else if (r == idSaveAs) { ed.askArpPresetName(); return; }
            else if (r == idFolder)
            {
                auto dir = ChordAdictoProcessor::arpPresetFolder();
                dir.createDirectory();
                dir.startAsProcess();
            }
            ed.updateArpPresetButton();
        });
}

void ChordAdictoEditor::askArpPresetName()
{
    auto* w = new juce::AlertWindow ("Guardar preset de arp", "Nombre del preset:",
                                     juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.arpPresetName);
    w->addButton ("Guardar", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe = juce::Component::SafePointer<ChordAdictoEditor> (this), w] (int r)
        {
            if (safe == nullptr || r != 1) return;
            const auto name = w->getTextEditorContents ("name").trim();
            if (name.isEmpty()) return;
            if (! ChordAdictoProcessor::arpPresetExists (name) || name == safe->proc.arpPresetName)
            {
                safe->saveArpPresetAs (name);
                return;
            }
            // ya existe otro con ese nombre: preguntar antes de pisarlo
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Ya existe ese preset",
                juce::String (juce::CharPointer_UTF8 ("\xc2\xbf" "Reemplazar \"")) + name + "\"?", "Reemplazar", "Cancelar", safe.getComponent(),
                juce::ModalCallbackFunction::create ([safe, name] (int ok)
                {
                    if (safe != nullptr && ok == 1) safe->saveArpPresetAs (name);
                }));
        }), true);
}

void ChordAdictoEditor::saveArpPresetAs (const juce::String& name)
{
    if (! proc.saveArpPreset (name))
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "No se pudo guardar",
                                                juce::String (juce::CharPointer_UTF8 ("Fijate que el nombre sea v\xc3\xa1lido.")), "OK", this);
    updateArpPresetButton();
}
