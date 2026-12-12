#include "PluginEditor.h"

namespace
{
    // Monocromo, como Node (ver Theme.h)
    const juce::Colour bg      = Theme::window;
    const juce::Colour panel   = Theme::well;
    const juce::Colour panel2  = Theme::pill;
    const juce::Colour text    = Theme::ink;
    const juce::Colour dim     = Theme::inkDim;
    const juce::Colour accent  = Theme::inkStrong;   // lo prendido: blanco
    const juce::Colour line    = Theme::line;
    // las notas del arp: monocromo de azules, del mas claro al mas oscuro (6 tonos)
    const juce::Colour blueA { 0xffd2e8ff }, blueB { 0xffa6d1ff }, blueC { 0xff6cb0f2 },   // A el mas claro ... F el mas oscuro
                       blueD { 0xff3b88d6 }, blueE { 0xff2463ad }, blueF { 0xff163f78 };

    constexpr int margin = 16, gap = 10;
    constexpr int topH = 56, padComboH = 20;
    // Dentro de cada seccion: 5 de margen a los costados y abajo; columna izquierda de 116; 5 entre la columna
    // y el contenido (pads, grilla de voicing, pasos del arp)
    constexpr int inset = 5, colW = 90, colGap = 5, space = 5;   // columna izquierda tan ancha como un pad
    constexpr int contentX = margin + inset + colW + colGap;      // 142: donde empiezan pads, grilla y pasos
    constexpr int padH = colW;   // pads de 90 x 90 (igual que el ancho de la columna izquierda)
    // ancho de la ventana: el borde derecho queda a 5 del ultimo pad
    constexpr int W = margin + inset + colW + colGap + 7 * padH + 6 * space + inset + margin;
    constexpr int sectionH = 150, arpH = sectionH;   // Voicing y Arpegio: 150 cada una
    // renglon del titulo de cada seccion: 5 de margen arriba + 20 de contenido (titulo; en Arpegio, Latch, Funciones, Preset...)
    constexpr int headerTop = 5, headerRowH = 20, headerH = headerTop + headerRowH;
    // Acordes: titulo + 5 + pad 90 + 5 + 4 renglones de 20 con 5 entre ellos + 5 = 32 + 200
    constexpr int acordesH = headerH + space + padH + space + 4 * padComboH + 3 * space + space;

    juce::Colour rhythmColour (int) { return Theme::inkStrong; }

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

    juce::ignoreUnused (rc);
    g.setColour (lit ? Theme::inkStrong : panel2);
    g.fillRect (r);
    g.setColour (lit ? Theme::inkStrong : (hover ? Theme::lineHover : line));
    g.drawRect (r, 1.0f);

    const auto ink = lit ? Theme::onInk : Theme::inkStrong;
    auto inner = r.reduced (10.0f, 8.0f);

    g.setColour (lit ? ink : dim);
    g.setFont (Theme::font (12.0f, 500));
    g.drawText (proc.romanFor (degree), inner.removeFromTop (20.0f), juce::Justification::centredLeft);

    // tecla que lo dispara
    static const char* keys[] = { "C", "D", "E", "F", "G", "A", "B" };
    const int octave = proc.triggerBaseNote() / 12 - 2;
    g.setFont (Theme::font (10.0f));
    g.drawText (juce::String (keys[degree]) + juce::String (octave),
                r.reduced (10.0f, 9.0f).removeFromTop (18.0f), juce::Justification::centredRight);

    g.setColour (ink);
    auto name = proc.chordNameFor (degree);
    g.setFont (Theme::font (name.length() > 6 ? 15.0f : 20.0f, 500));
    g.drawFittedText (name, inner.removeFromTop (inner.getHeight() - 18.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);

    g.setColour (lit ? ink : dim);
    g.setFont (Theme::labelFont());
    g.drawText (juce::String (chord::rhythmName (proc.rhythmFor (degree))).toUpperCase(), inner, juce::Justification::centred);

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
    // alto relativo de cada renglon: solo Nota y Octava (Paso se prende/apaga en la Nota; Largo no se muestra)
    constexpr float laneWeights[] = { 0.0f, 30.0f, 56.0f, 0.0f };
}

ArpStepGrid::ArpStepGrid (ChordAdictoProcessor& p) : proc (p) {}

juce::Rectangle<float> ArpStepGrid::laneArea (int lane) const
{
    auto r = getLocalBounds().toFloat();
    r.removeFromLeft (labelW);
    const float gap = 4.0f;
    float total = 0.0f;
    int shown = 0;
    for (float w : laneWeights) { total += w; shown += w > 0.0f ? 1 : 0; }
    const float scale = (r.getHeight() - gap * (float) (shown - 1)) / total;
    float y = r.getY();
    for (int i = 0; i < lane; ++i) if (laneWeights[i] > 0.0f) y += laneWeights[i] * scale + gap;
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
        if (laneWeights[l] <= 0.0f) continue;
        const auto a = laneArea (l);
        if (y >= a.getY() - 2.0f && y < a.getBottom() + 2.0f) return l;
    }
    return -1;
}

int ArpStepGrid::shownColour() const
{
    return proc.colourOf (juce::jlimit (0, ChordAdictoProcessor::numDegrees - 1, proc.arpDegree.load()));
}

namespace
{
    // Un azul por nota, de claro a oscuro segun lo grave o agudo que suena dentro de la octava:
    // 1, 9 (suena como 2), 3, 11 (suena como 4), 5, 7
    juce::Colour toneColour (int note)
    {
        switch (note)
        {
            case 0:  return blueA;    // 1
            case 1:  return blueB;    // 9 (2)
            case 2:  return blueC;    // 3
            case 3:  return blueD;    // 11 (4)
            case 4:  return blueE;    // 5
            default: return blueF;   // 7
        }
    }
}

void ArpStepGrid::paint (juce::Graphics& g)
{
    const int len = proc.arpLength();
    const long long now = proc.arpStepNow.load();
    const int playing = now >= 0 ? (int) (now % len) : -1;
    const int colour = shownColour();
    const float cw = colW();

    for (int i = 0; i < chord::arp::maxSteps; ++i)
    {
        const auto st = proc.getArpStep (i);
        const bool inPattern = i < len;
        const bool sounds = st.on && chord::arp::toneInColour (st.note, colour);
        const float x = laneArea (0).getX() + (float) i * cw;
        const float alpha = inPattern ? 1.0f : 0.3f;
        const auto on = (sounds ? toneColour (st.note) : dim).withMultipliedAlpha (alpha);

        // Nota (tambien prende y apaga el paso: apagado = celda vacia)
        {
            auto c = juce::Rectangle<float> (x, laneArea (LaneNote).getY(), cw, laneArea (LaneNote).getHeight()).reduced (1.5f, 0.0f);
            g.setColour (panel2.withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (c, 3.0f);
            if (st.on)
            {
                g.setColour (on.withMultipliedAlpha (0.85f));
                g.fillRoundedRectangle (c, 3.0f);
                // el numero: negro sobre los azules claros, blanco sobre los oscuros
                const auto numInk = on.getPerceivedBrightness() > 0.55f ? juce::Colour (0xff0b1a2e) : juce::Colour (0xffeef6ff);
                g.setColour ((sounds ? numInk : text).withMultipliedAlpha (alpha));
                g.setFont (Theme::font (12.0f, 600));
                g.drawFittedText (juce::String (chord::arp::toneNumber (st.note, colour)),
                                  c.toNearestInt(), juce::Justification::centred, 1, 0.7f);
            }
            if (i % 4 == 0)   // marca de cada negra
            {
                g.setColour ((st.on ? (on.getPerceivedBrightness() > 0.55f ? juce::Colour (0xff0b1a2e) : juce::Colour (0xffeef6ff)) : dim).withMultipliedAlpha (alpha * 0.6f));
                g.fillEllipse (c.getX() + 3.0f, c.getY() + 3.0f, 3.5f, 3.5f);
            }
            if (i == playing) { g.setColour (text); g.drawRoundedRectangle (c.reduced (0.5f), 3.0f, 1.5f); }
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
                    g.setFont (Theme::font (9.0f));
                    g.drawText ((st.octave > 0 ? "+" : "") + juce::String (st.octave),
                                juce::Rectangle<float> (c.getX(), st.octave > 0 ? y + h : y - h, c.getWidth(), h),
                                juce::Justification::centred);
                }
            }
        }
    }

    // fin del patron
    if (len < chord::arp::maxSteps)
    {
        const float x = laneArea (0).getX() + (float) len * cw;
        g.setColour (accent.withAlpha (0.8f));
        g.fillRect (juce::Rectangle<float> (x - 1.0f, laneArea (LaneNote).getY(), 2.0f, laneArea (LaneOctave).getBottom() - laneArea (LaneNote).getY()));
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
    // siempre todas las notas (de grave a agudo: 1, 9, 3, 11, 5, 7); las que este color no tiene, en gris: no suenan en este acorde
    for (int d : chord::arp::laneNotes())
    {
        const bool has = chord::arp::toneInColour (d, colour);
        juce::PopupMenu::Item it (juce::String (chord::arp::toneNumber (d, colour)) + "  (" + juce::String::fromUTF8 (chord::arp::toneName (d, colour).c_str()) + ")"
                                  + (has ? juce::String() : juce::String::fromUTF8 ("  \xc2\xb7 no suena en este acorde")));
        it.setID (1 + d).setTicked (cur.on && cur.note == d);
        if (! has) it.setColour (Theme::inkDim);
        m.addItem (it);
    }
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

    // Option + click: vuelve al valor por defecto
    if (e.mods.isAltDown() && ! e.mods.isPopupMenu() && dragLane >= 0)
    {
        const chord::arp::LaneStep def {};
        auto reset = [&] (int step)
        {
            auto st = proc.getArpStep (step);
            switch (dragLane)
            {
                case LaneStep:   st.on = def.on; break;
                case LaneNote:   st.note = def.note; break;
                case LaneOctave: st.octave = def.octave; break;
                default:         st.len = def.len; break;
            }
            proc.setArpStep (step, st);
        };
        if (dragStep >= 0) reset (dragStep);
        else if (e.position.x < laneArea (0).getX())
            for (int k = 0; k < chord::arp::maxSteps; ++k) reset (k);
        dragLane = -1;
        repaint();
        return;
    }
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
        case LaneNote:   // click izquierdo: prende o apaga el paso (arrastrando, varios); click derecho: lista de notas
        {
            paintOn = ! st.on;
            st.on = paintOn;
            proc.setArpStep (dragStep, st);
            if (paintOn && dragStep >= proc.arpLength()) proc.setArpLength (dragStep + 1);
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
        case LaneNote:   // pintar prendido/apagado
            if (step >= 0 && proc.getArpStep (step).on != paintOn)
            {
                auto st = proc.getArpStep (step);
                st.on = paintOn;
                proc.setArpStep (step, st);
                if (paintOn && step >= proc.arpLength()) proc.setArpLength (step + 1);
                repaint();
            }
            break;
        default:         // octava y largo: se dibujan arrastrando
            if (step >= 0) setFromY (dragLane, step, e.position.y);
            break;
    }
}

void ArpStepGrid::mouseUp (const juce::MouseEvent& e)
{
    juce::ignoreUnused (e);
    dragLane = -1;
}

void ArpStepGrid::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int step = stepAtX (e.position.x);
    const int lane = laneAtY (e.position.y);
    if (step < 0 || lane < 0 || std::abs (w.deltaY) < 1.0e-6f) return;
    auto st = proc.getArpStep (step);
    const int dir = w.deltaY > 0 ? 1 : -1;
    if (lane == LaneNote)
    {
        const auto notes = chord::arp::laneNotes();   // todas las notas, de grave a agudo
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
    constexpr float vLabelH = 14.0f, vLegendH = 14.0f;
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
    setTooltip (juce::String::fromUTF8 ("Voicing del \xc3\xbaltimo pad que tocaste. Click en una celda: esa nota va a esa octava y pasa a ser tuya. "
                                        "Click derecho en una columna: vuelve a autom\xc3\xa1tica."));
}

int VoicingEditor::degree() const
{
    return juce::jlimit (0, ChordAdictoProcessor::numDegrees - 1, proc.arpDegree.load());
}

// la grilla siempre muestra tantas columnas como el color con mas notas (9na: 5)
int VoicingEditor::maxVoicingColumns()
{
    static const int n = []
    {
        size_t m = 1;
        for (int c = 0; c < chord::numColours; ++c) m = std::max (m, chord::chordRoles (c).size());
        return (int) m;
    }();
    return n;
}

std::vector<int> VoicingEditor::roles() const
{
    std::vector<int> r;
    for (int x : chord::chordRoles (proc.colourOf (degree())))
        if (std::find (r.begin(), r.end(), x) == r.end()) r.push_back (x);
    return r;
}

// alto de cada fila de la grilla: lo que entre (arriba los nombres de las notas, abajo las referencias)
float VoicingEditor::cellH() const
{
    return juce::jlimit (12.0f, 28.0f, ((float) getHeight() - vLabelH - 2.0f - vLegendH) / 5.0f);
}

// grilla y teclado ocupan todo el alto del editor (5 del header arriba y 5 del borde abajo, lo pone el editor)
juce::Rectangle<float> VoicingEditor::gridArea() const
{
    auto r = getLocalBounds().toFloat();
    return r.removeFromLeft (juce::jmin (r.getWidth() * 0.6f, gridW)).withHeight (vLabelH + 2.0f + 5 * cellH());
}

juce::Rectangle<float> VoicingEditor::keysArea() const
{
    auto r = getLocalBounds().toFloat();
    r.removeFromLeft (gridArea().getWidth() + keysGap);
    return r;   // de arriba a abajo y hasta el borde derecho
}

void VoicingEditor::resized() {}

void VoicingEditor::paint (juce::Graphics& g)
{
    const int d = degree();
    const int colour = proc.colourOf (d);
    const auto rs = roles();
    const auto notes = proc.padVoicingNotes (d);
    const auto area = gridArea();
    const float colW = area.getWidth() / (float) maxVoicingColumns();

    // columnas que este color no usa: se ven igual pero apagadas
    for (int c = (int) rs.size(); c < maxVoicingColumns(); ++c)
    {
        const float x = area.getX() + (float) c * colW;
        g.setColour (dim.withAlpha (0.35f));
        g.setFont (Theme::font (11.0f));
        g.drawText (juce::String::fromUTF8 ("\xe2\x80\x93"), juce::Rectangle<float> (x, area.getY(), colW, vLabelH), juce::Justification::centred);
        for (int row = 0; row < 5; ++row)
        {
            auto cell = juce::Rectangle<float> (x, area.getY() + vLabelH + 2.0f + (float) row * cellH(), colW, cellH()).reduced (2.0f, 1.0f);
            g.setColour (panel2.withAlpha (0.4f));
            g.fillRoundedRectangle (cell, 3.0f);
        }
    }

    // columnas: una por nota del acorde; filas +2 .. -2 (octavas respecto de la posicion fundamental).
    // Gris: la nota es automatica (la acomodan Voice leading y Abierto). Celeste: la pusiste vos.
    for (size_t c = 0; c < rs.size(); ++c)
    {
        const int role = rs[c];
        const float x = area.getX() + (float) c * colW;
        const bool mine = proc.isManual (d, role);
        const int off = juce::jlimit (-2, 2, proc.padOffset (d, role));
        g.setColour (mine ? accent : dim);
        g.setFont (Theme::font (11.0f, mine ? 600 : 400));
        g.drawText (roleShort (role, colour), juce::Rectangle<float> (x, area.getY(), colW, vLabelH), juce::Justification::centred);

        juce::String noteName;
        for (auto& n : notes) if (n.role == role) noteName = juce::String (chord::noteName (n.note, proc.usesFlats()));

        for (int row = 0; row < 5; ++row)
        {
            const int value = 2 - row;
            auto cell = juce::Rectangle<float> (x, area.getY() + vLabelH + 2.0f + (float) row * cellH(), colW, cellH()).reduced (2.0f, 1.0f);
            const bool on = value == off;
            g.setColour (on ? (mine ? accent : text.withAlpha (0.55f)) : (value == 0 ? panel2.brighter (0.08f) : panel2));
            g.fillRoundedRectangle (cell, 3.0f);
            g.setColour (on ? bg : dim.withAlpha (0.6f));
            g.setFont (Theme::font (10.0f, on ? 600 : 400));
            g.drawText (on ? noteName : (value > 0 ? "+" + juce::String (value) : juce::String (value)), cell, juce::Justification::centred);
        }
    }

    // referencias
    {
        auto lg = juce::Rectangle<float> (area.getX() + 2.0f, (float) getHeight() - 11.0f, area.getWidth(), 11.0f);
        g.setFont (Theme::font (9.5f));
        auto item = [&] (juce::Colour c, const juce::String& t)
        {
            auto sw = lg.removeFromLeft (9.0f).withSizeKeepingCentre (9.0f, 9.0f);
            g.setColour (c);
            g.fillRoundedRectangle (sw, 2.0f);
            lg.removeFromLeft (3.0f);
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 1.0f;
            g.setColour (dim);
            g.drawText (t, lg.removeFromLeft (tw), juce::Justification::centredLeft);
            lg.removeFromLeft (8.0f);
        };
        item (text.withAlpha (0.55f), juce::String::fromUTF8 ("Autom\xc3\xa1tica"));
        item (accent, "Tuya");
        g.setColour (dim.withAlpha (0.8f));
        g.drawText ("Click derecho: vuelve a auto", lg, juce::Justification::centredLeft);
    }

    // teclado: el voicing del pad (suave) y todo lo que esta sonando ahora (fuerte: acordes, arp,
    // pentatonica, bajo de las negras, prestados y notas que pasan)
    auto keys = keysArea();
    if (keys.getWidth() < 40.0f) return;
    std::vector<int> sounding;
    for (int n = 0; n < 128; ++n) if (proc.isSounding (n)) sounding.push_back (n);
    // El rango depende solo del acorde del pad (no de lo que suena), asi el teclado no se mueve con el arp
    const int lowNote = notes.empty() ? 48 : notes.front().note, highNote = notes.empty() ? 72 : notes.back().note;

    // tantas octavas como entren (teclas blancas de ~14 px), con el acorde centrado
    const int octaves = juce::jlimit (3, 7, (int) (keys.getWidth() / (7.0f * 14.0f)));
    const int loOct = lowNote / 12, hiOct = highNote / 12;
    const int startOct = juce::jlimit (0, 10 - octaves, loOct - juce::jmax (0, octaves - (hiOct - loOct + 1)) / 2);
    const int lo = startOct * 12, hi = lo + octaves * 12 - 1;
    auto isBlack = [] (int n) { const int pc = n % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; };
    int whites = 0;
    for (int n = lo; n <= hi; ++n) if (! isBlack (n)) ++whites;
    const float ww = keys.getWidth() / (float) whites;
    // La escala siempre se ve en el teclado:
    //  - tocando acordes: la escala en gris (la tonica mas oscura) y lo que suena en azul (el bajo mas oscuro)
    //  - con "Solo escala": la escala en celeste (la tonica en azul oscuro) y lo que suena casi negro
    const bool markScale = proc.scaleLockOn();
    bool inScaleNote[12] {};
    for (int pc = 0; pc < 12; ++pc) inScaleNote[pc] = proc.noteInScale (60 + pc);
    const int tonicPc = proc.keyRoot();
    auto colourFor = [&] (int n, bool black) -> juce::Colour
    {
        const bool inScale = inScaleNote[n % 12], tonic = n % 12 == tonicPc;
        if (proc.isSounding (n))
        {
            if (markScale) return black ? Theme::inkStrong : juce::Colour (0xff202020);
            for (auto& v : notes) if (v.note == n && v.role < 0) return blueE;   // el bajo
            return blueC;
        }
        if (! inScale) return {};
        if (markScale) return tonic ? blueE : blueC;
        return black ? (tonic ? juce::Colour (0xff9a9a9a) : juce::Colour (0xff5c5c5c))
                     : (tonic ? juce::Colour (0xff3c3c3c) : juce::Colour (0xffa0a0a0));
    };
    const juce::Colour whiteKey = markScale ? juce::Colour (0xffd0d0d0) : juce::Colour (0xffeeeeee);
    int wi = 0;
    for (int n = lo; n <= hi; ++n)
        if (! isBlack (n))
        {
            auto k = juce::Rectangle<float> (keys.getX() + (float) wi * ww, keys.getY(), ww, keys.getHeight()).reduced (0.5f, 0.0f);
            const auto c = colourFor (n, false);
            const auto fill = c.isTransparent() ? whiteKey : c;
            g.setColour (fill);
            g.fillRect (k);
            if (n % 12 == 0)
            {
                g.setColour (c.isTransparent() ? bg.withAlpha (0.7f) : Theme::inkStrong);
                g.setFont (Theme::font (8.5f));
                g.drawText (juce::String (chord::noteName (n)), k.removeFromBottom (12.0f), juce::Justification::centred);
            }
            ++wi;
        }
    wi = 0;
    for (int n = lo; n <= hi; ++n)
    {
        if (! isBlack (n)) { ++wi; continue; }
        auto k = juce::Rectangle<float> (keys.getX() + (float) wi * ww - ww * 0.3f, keys.getY(), ww * 0.6f, keys.getHeight() * 0.6f);
        const auto c = colourFor (n, true);
        const auto fill = c.isTransparent() ? bg : c;
        g.setColour (fill);
        g.fillRect (k);
    }

    // algo suena fuera de lo visible: flechita en ese borde
    const bool below = ! sounding.empty() && sounding.front() < lo, above = ! sounding.empty() && sounding.back() > hi;
    g.setColour (juce::Colour (0xff202020));
    const float cy = keys.getCentreY();
    if (below)
    {
        juce::Path t; t.addTriangle (keys.getX() + 2.0f, cy, keys.getX() + 9.0f, cy - 6.0f, keys.getX() + 9.0f, cy + 6.0f);   // adentro del teclado
        g.fillPath (t);
    }
    if (above)
    {
        juce::Path t; t.addTriangle (keys.getRight() - 2.0f, cy, keys.getRight() - 9.0f, cy - 6.0f, keys.getRight() - 9.0f, cy + 6.0f);   // adentro del teclado
        g.fillPath (t);
    }
}

int VoicingEditor::roleAt (juce::Point<float> p, bool needRow, int* row) const
{
    const auto area = gridArea();
    const auto rs = roles();
    if (rs.empty() || ! area.contains (p)) return -1;
    if (needRow && p.y < area.getY() + vLabelH + 2.0f) return -1;
    const int c = (int) ((p.x - area.getX()) / (area.getWidth() / (float) maxVoicingColumns()));
    if (c < 0 || c >= (int) rs.size()) return -1;   // columna apagada (este color no la usa)
    if (row != nullptr) *row = juce::jlimit (0, 4, (int) ((p.y - area.getY() - vLabelH - 2.0f) / cellH()));
    return rs[(size_t) c];
}

// Click: la nota va a esa octava y pasa a ser tuya (lo automatico ya no la mueve).
void VoicingEditor::setAt (juce::Point<float> p)
{
    int row = 0;
    const int role = roleAt (p, true, &row);
    if (role < 0) return;
    if (! proc.isManual (degree(), role) || proc.padOffset (degree(), role) != 2 - row)
    {
        proc.setPadOffset (degree(), role, 2 - row);
        repaint();
    }
}

void VoicingEditor::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isAltDown())   // click derecho u Option + click: la nota vuelve a ser automatica
    {
        if (const int role = roleAt (e.position, false, nullptr); role >= 0)
        {
            proc.setAuto (degree(), role);
            repaint();
        }
        return;
    }
    setAt (e.position);
}

void VoicingEditor::mouseDrag (const juce::MouseEvent& e) { if (! e.mods.isPopupMenu() && ! e.mods.isAltDown()) setAt (e.position); }

void VoicingEditor::mouseMove (const juce::MouseEvent& e)
{
    const int role = roleAt (e.position, false, nullptr);
    juce::String tip = juce::String::fromUTF8 ("Click en una celda: esa nota va a esa octava y pasa a ser tuya. Click derecho en una columna: vuelve a autom\xc3\xa1tica.");
    if (role >= 0)
        tip = juce::String (roleShort (role, proc.colourOf (degree()))) + ": "
            + (proc.isManual (degree(), role)
                   ? juce::String::fromUTF8 ("tuya, queda donde la pusiste. Click derecho: vuelve a autom\xc3\xa1tica.")
                   : juce::String::fromUTF8 ("autom\xc3\xa1tica (la acomodan Voice leading y Abierto). Click en una celda para fijarla."));
    if (tip != getTooltip()) setTooltip (tip);
}

void VoicingEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int role = roleAt (e.position, false, nullptr);
    if (role < 0 || std::abs (w.deltaY) < 1.0e-6f) return;
    proc.setPadOffset (degree(), role, proc.padOffset (degree(), role) + (w.deltaY > 0 ? 1 : -1));
    repaint();
}

// ============================================================================
//  Editor
// ============================================================================
ChordAdictoEditor::ChordAdictoEditor (ChordAdictoProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    // Arriba
    combo ("key", juce::CharPointer_UTF8 ("T\xc3\xb3nica"));
    combo ("scale", "Escala");
    toggleButton ("scaleLock", "Solo escala");
    dynamic_cast<juce::Button&> (*controls.at ("scaleLock")->control).setTooltip (juce::String::fromUTF8 (
        "Solo escala: el teclado deja de tocar acordes y suenan solo notas sueltas de la escala (tambi\xc3\xa9n en C3); "
        "las que no est\xc3\xa1n en la escala no suenan. Con V mayor en menor, la sensible tambi\xc3\xa9n vale."));
    combo ("trigOct", "Octava de acordes");
    dynamic_cast<juce::ComboBox&> (*controls.at ("trigOct")->control).setTooltip (juce::String::fromUTF8 (
        "En qu\xc3\xa9 octava suenan los acordes. Se tocan siempre en las teclas de C3 (blancas: acordes; negras: seg\xc3\xban Teclas negras); "
        "el resto del teclado pasa tal cual."));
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
        static_cast<juce::TextButton*> (toggleButton (degreeId ("place", d), "Voice leading").control.get())
            ->setTooltip (juce::String::fromUTF8 ("Voice leading: la inversi\xc3\xb3n m\xc3\xa1s cercana al i. Apagado: posici\xc3\xb3n fundamental (en orden del i al VII). Se ve en la grilla de Voicing, y el arpegio de este acorde tambi\xc3\xa9n lo sigue."));
        static_cast<juce::TextButton*> (toggleButton (degreeId ("open", d), "Abierto").control.get())->setTooltip ("Voicing abierto en este acorde: la segunda nota desde arriba baja una octava (se ve en la grilla de Voicing).");
        static_cast<juce::TextButton*> (toggleButton (degreeId ("bass", d), "Bajo").control.get())->setTooltip ("Agrega la fundamental una octava abajo de este acorde.");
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
    allVL.setClickingTogglesState (false);
    allVL.setColour (juce::TextButton::buttonOnColourId, accent);
    allVL.setColour (juce::TextButton::textColourOnId, bg);
    allVL.setTooltip ("Prende o apaga Voice leading en los 7 pads.");
    allVL.onClick = [this] { setAll ("place", allOn ("place") ? 0 : 1); };
    allVL.onAltClick = [this] { resetAll ("place"); };
    allColours.onAltClick = [this] { resetAll ("chordCol"); };
    allRhythms.onAltClick = [this] { resetAll ("rhy"); };
    addAndMakeVisible (allVL);

    allColoursLabel.setText ("Cambiar todos", juce::dontSendNotification);
    allColoursLabel.getProperties().set ("caps", true);
    addAndMakeVisible (allColoursLabel);

    for (auto* b : { &allOpen, &allBass })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, accent);
        b->setColour (juce::TextButton::textColourOnId, bg);
        addAndMakeVisible (*b);
    }
    allOpen.setTooltip ("Prende o apaga Abierto en los 7 pads.");
    allBass.setTooltip ("Prende o apaga el Bajo en los 7 pads.");
    allOpen.onClick = [this] { setAll ("open", allOn ("open") ? 0 : 1); };
    allBass.onClick = [this] { setAll ("bass", allOn ("bass") ? 0 : 1); };
    allOpen.onAltClick = [this] { resetAll ("open"); };
    allBass.onAltClick = [this] { resetAll ("bass"); };
    knob ("strum", "Strum");
    if (auto* sl = dynamic_cast<juce::Slider*> (controls.at ("strum")->control.get()))
    {
        sl->setSliderStyle (juce::Slider::LinearHorizontal);
        sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 20);
        controls.at ("strum")->label->setJustificationType (juce::Justification::centredLeft);
    }
    arpChordLabel.setFont (Theme::font (12.0f));
    arpChordLabel.setColour (juce::Label::textColourId, dim);
    arpChordLabel.setJustificationType (juce::Justification::centredLeft);
    arpChordLabel.setText ("Notas de " + proc.chordNameAt (juce::jlimit (0, ChordAdictoProcessor::numDegrees - 1, proc.arpDegree.load())),
                           juce::dontSendNotification);
    addAndMakeVisible (arpChordLabel);
    combo ("strumDir", juce::CharPointer_UTF8 ("Direcci\xc3\xb3n"));
    controls.at ("strumDir")->label->setJustificationType (juce::Justification::centredLeft);
    combo ("strumDiv", "Strum");
    controls.at ("strumDiv")->label->setVisible (false);
    dynamic_cast<juce::ComboBox&> (*controls.at ("strumDiv")->control).setTooltip (juce::String::fromUTF8 ("Separaci\xc3\xb3n entre las notas del strum, sincronizada con el tempo del proyecto."));
    toggleButton ("strumSync", "Sync");
    dynamic_cast<juce::Button&> (*controls.at ("strumSync")->control).setTooltip (juce::String::fromUTF8 ("Sync: el strum va con el tempo del proyecto (en figuras: 1/64, 1/32...). Apagado: en milisegundos."));

    // Arpegio
    combo ("arpSteps",   "Pasos");
    combo ("arpRate",    "Velocidad");
    combo ("arpOctaves", "Octavas");
    toggle ("arpLatch",  "Latch");
    static_cast<juce::ToggleButton*> (controls.at ("arpLatch")->control.get())
        ->setTooltip (juce::CharPointer_UTF8 ("El arpegio sigue sonando cuando solt\xc3\xa1s la tecla, hasta que toques otro acorde."));

    // Funciones sobre la grilla
    {
        arpFunctionsBtn.onClick = [this]
        {
            proc.arpHistoryCommit();
            juce::PopupMenu m;
            const bool mac = (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX) != 0;
            const juce::String cmd = mac ? juce::String::fromUTF8 ("\xe2\x8c\x98") : juce::String ("Ctrl+");
            {
                juce::PopupMenu::Item u ("Deshacer"); u.setID (1001).setEnabled (proc.arpCanUndo());
                u.shortcutKeyDescription = cmd + "Z";
                m.addItem (u);
                juce::PopupMenu::Item rd ("Rehacer"); rd.setID (1002).setEnabled (proc.arpCanRedo());
                rd.shortcutKeyDescription = mac ? juce::String::fromUTF8 ("\xe2\x87\xa7\xe2\x8c\x98Z") : juce::String ("Ctrl+Shift+Z");
                m.addItem (rd);
            }
            m.addSeparator();
            m.addItem (juce::PopupMenu::Item (juce::String::fromUTF8 ("Copiar patr\xc3\xb3n")).setID (1003));
            m.addItem (juce::PopupMenu::Item (juce::String::fromUTF8 ("Pegar patr\xc3\xb3n")).setID (1004)
                           .setEnabled (juce::SystemClipboard::getTextFromClipboard().trim().startsWith ("ChordAdictoArp:")));
            m.addSeparator();
            for (int f = 0; f < chord::arp::numFunctions; ++f)
            {
                if (f == chord::arp::FnAllLegato || f == chord::arp::FnAllShort || f == chord::arp::FnRandomLengths)
                    continue;   // el largo ya no se ve en la grilla
                if (f == chord::arp::FnOctaveUp || f == chord::arp::FnNotesUp || f == chord::arp::FnRandomNotes || f == chord::arp::FnInit)
                    m.addSeparator();
                m.addItem (f + 1, juce::String::fromUTF8 (chord::arp::functionName (f)));
            }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&arpFunctionsBtn),
                [safe = juce::Component::SafePointer<ChordAdictoEditor> (this)] (int result)
                {
                    if (safe == nullptr || result == 0) return;
                    switch (result)
                    {
                        case 1001: safe->arpUndo(); break;
                        case 1002: safe->arpRedo(); break;
                        case 1003: safe->arpCopy(); break;
                        case 1004: safe->arpPaste(); break;
                        default:   safe->proc.arpApply (result - 1); break;
                    }
                    safe->arpGrid.repaint();
                });
        };
        arpUndoBtn.onClick = [this] { arpUndo(); };
        arpRedoBtn.onClick = [this] { arpRedo(); };
        arpUndoBtn.setTooltip (juce::String::fromUTF8 ("Deshacer el \xc3\xbaltimo cambio en el arpegio (\xe2\x8c\x98Z)"));
        arpRedoBtn.setTooltip (juce::String::fromUTF8 ("Rehacer (\xe2\x87\xa7\xe2\x8c\x98Z)"));
        arpPresetBtn.getProperties().set ("keepCase", true);
        addAndMakeVisible (arpUndoBtn);
        addAndMakeVisible (arpRedoBtn);
        setWantsKeyboardFocus (true);
        addAndMakeVisible (arpFunctionsBtn);
    }

    // Presets del arp
    arpPresetBtn.onClick = [this] { showArpPresetMenu(); };
    arpPresetBtn.setTooltip (juce::CharPointer_UTF8 ("Guard\xc3\xa1 el patr\xc3\xb3n del arp (piano roll, pasos, velocidad, octavas y el color del acorde) y volv\xc3\xa9 a cargarlo cuando quieras. Al cargarlo, los 7 pads pasan a ese color."));
    addAndMakeVisible (arpPresetBtn);
    updateArpPresetButton();

    addAndMakeVisible (arpGrid);
    addAndMakeVisible (voicingEditor);
    voicingChordLabel.setFont (Theme::font (15.0f, 600));
    voicingChordLabel.setColour (juce::Label::textColourId, text);
    {
        const int d = voicingEditor.degree();
        voicingChordLabel.setText (proc.chordNameAt (d) + "  (" + proc.romanFor (d) + ")", juce::dontSendNotification);
    }
    addAndMakeVisible (voicingChordLabel);
    arpGrid.setTooltip (juce::CharPointer_UTF8 ("Nota: click izquierdo prende o apaga el paso (arrastrando, varios); "
                                                "click derecho abre la lista de notas del acorde. La rueda tambi\xc3\xa9n cambia la nota. "
                                                "Octava: hac\xc3\xa9 click o dibuj\xc3\xa1 arrastrando. La rueda tambi\xc3\xa9n cambia el valor. "
                                                "Option + click: vuelve al valor por defecto. "
                                                "Las notas que el color del acorde no tiene se ven en gris y no suenan."));

    setSize (W, topH + gap + acordesH + gap + sectionH + gap + arpH + margin);
    syncAllCombo (allColours, "chordCol");
    syncAllCombo (allRhythms, "rhy");
    startTimerHz (20);
    timerCallback();   // estado inicial (por ejemplo Strum en ms o en figuras)
}

ChordAdictoEditor::~ChordAdictoEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

ChordAdictoEditor::Labeled& ChordAdictoEditor::combo (const juce::String& id, const juce::String& label)
{
    auto l = std::make_unique<Labeled>();
    auto* cb = new AltReset<juce::ComboBox>();
    cb->onAltClick = [this, id] { resetParam (id); };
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
        l->label->getProperties().set ("caps", true);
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
    auto* s = new AltReset<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
    s->onAltClick = [this, id] { resetParam (id); };
    s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    s->setColour (juce::Slider::textBoxTextColourId, text);
    s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    l->control.reset (s);
    l->sa = std::make_unique<SliderAttachment> (proc.apvts, id, *s);
    l->label = std::make_unique<juce::Label> (id + "_l", label);
    l->label->getProperties().set ("caps", true);
    l->label->setJustificationType (juce::Justification::centred);
    addAndMakeVisible (*l->label);
    addAndMakeVisible (*s);
    auto& ref = *l;
    controls[id] = std::move (l);
    return ref;
}

ChordAdictoEditor::Labeled& ChordAdictoEditor::toggleButton (const juce::String& id, const juce::String& text)
{
    auto l = std::make_unique<Labeled>();
    auto* b = new AltReset<juce::TextButton> (text);
    b->onAltClick = [this, id] { resetParam (id); };
    b->setClickingTogglesState (true);
    b->setColour (juce::TextButton::buttonOnColourId, accent);
    b->setColour (juce::TextButton::textColourOnId, bg);
    l->control.reset (b);
    l->ba = std::make_unique<ButtonAttachment> (proc.apvts, id, *b);
    addAndMakeVisible (*b);
    auto& ref = *l;
    controls[id] = std::move (l);
    return ref;
}

bool ChordAdictoEditor::allOn (const char* prefix) const
{
    for (int d = 0; d < ChordAdictoProcessor::numDegrees; ++d)
        if (proc.apvts.getRawParameterValue (degreeId (prefix, d))->load() < 0.5f) return false;
    return true;
}

ChordAdictoEditor::Labeled& ChordAdictoEditor::toggle (const juce::String& id, const juce::String& label)
{
    auto l = std::make_unique<Labeled>();
    auto* b = new AltReset<juce::ToggleButton> (label);
    b->onAltClick = [this, id] { resetParam (id); };
    l->control.reset (b);
    l->ba = std::make_unique<ButtonAttachment> (proc.apvts, id, *b);
    addAndMakeVisible (*b);
    auto& ref = *l;
    controls[id] = std::move (l);
    return ref;
}

void ChordAdictoEditor::resetParam (const juce::String& id)
{
    if (auto* p = proc.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getDefaultValue());
        p->endChangeGesture();
    }
}

void ChordAdictoEditor::resetAll (const char* prefix)
{
    for (int d = 0; d < ChordAdictoProcessor::numDegrees; ++d)
        resetParam (degreeId (prefix, d));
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
    {   // Strum: ms o figura segun Sync
        const bool sync = proc.apvts.getRawParameterValue ("strumSync")->load() > 0.5f;
        auto* ms = controls.at ("strum")->control.get();
        auto* div = controls.at ("strumDiv")->control.get();
        if (ms->isVisible() == sync || div->isVisible() != sync) { ms->setVisible (! sync); div->setVisible (sync); }
    }
    proc.arpHistoryPoll (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown());
    if (arpUndoBtn.isEnabled() != proc.arpCanUndo()) arpUndoBtn.setEnabled (proc.arpCanUndo());
    if (arpRedoBtn.isEnabled() != proc.arpCanRedo()) arpRedoBtn.setEnabled (proc.arpCanRedo());
    if (allOpen.getToggleState() != allOn ("open")) allOpen.setToggleState (allOn ("open"), juce::dontSendNotification);
    if (allBass.getToggleState() != allOn ("bass")) allBass.setToggleState (allOn ("bass"), juce::dontSendNotification);
    if (allVL.getToggleState() != allOn ("place")) allVL.setToggleState (allOn ("place"), juce::dontSendNotification);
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
    if (! arpPresetBtn.getButtonText().endsWith (proc.arpPresetName) || (proc.arpPresetName.isEmpty() && arpPresetBtn.getButtonText() != "Presets"))
        updateArpPresetButton();

    // "V mayor" solo tiene efecto en Menor y Dorica
    const int scale = (int) proc.apvts.getRawParameterValue ("scale")->load();
    controls.at ("majorV")->control->setEnabled (scale == chord::Menor || scale == chord::Dorica);

    for (auto& p : pads) p->repaint();
    arpGrid.repaint();
}

void ChordAdictoEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    auto section = [&] (juce::Rectangle<int> r, const juce::String& title, juce::Colour c)
    {
        if (r.isEmpty()) return;
        juce::ignoreUnused (c);
        g.setColour (panel);
        g.fillRect (r);
        g.setColour (line);
        g.drawRect (r, 1);
        g.setColour (text);
        g.setFont (Theme::titleFont());
        g.drawText ("// " + title, r.reduced (inset + 5, 0).withTrimmedTop (headerTop).withHeight (headerRowH), juce::Justification::centredLeft);
    };
    section (sectionAcorde,  "ACORDES", text);
    section (sectionVoicing, "VOICING", text);
    section (sectionArp,     "ARPEGIO", text);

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
    // la barra de arriba va contra el borde derecho; a la izquierda queda libre (ahi iba el nombre del plugin)
    constexpr int topRowW = 80 + gap + 110 + gap + 120 + 2 * gap + 100 + gap + 160 + gap + 78;
    top.removeFromLeft (top.getWidth() - topRowW);
    const int cy = (topH - 46) / 2 + 2;
    auto topRow = top.withY (cy).withHeight (44);
    place ("key", topRow.removeFromLeft (80));       topRow.removeFromLeft (gap);
    place ("scale", topRow.removeFromLeft (110));    topRow.removeFromLeft (gap);
    place ("trigOct", topRow.removeFromLeft (120));  topRow.removeFromLeft (gap * 2);
    controls.at ("majorV")->control->setBounds (topRow.removeFromLeft (100).withTrimmedTop (16));
    topRow.removeFromLeft (gap);
    place ("blackKeys", topRow.removeFromLeft (160));
    topRow.removeFromLeft (gap);
    controls.at ("scaleLock")->control->setBounds (topRow.removeFromLeft (78).withTrimmedTop (16));

    area.removeFromTop (gap);

    // Pads, con la columna de "color de todos" a la izquierda
    // Acordes: de punta a punta, con su renglon de titulo arriba (como Voicing y Arpegio)
    sectionAcorde = area.removeFromTop (acordesH);
    auto padRow = sectionAcorde.withTrimmedTop (headerH + space).withTrimmedBottom (space).reduced (inset, 0);
    auto leftCol = padRow.removeFromLeft (colW);
    padRow.removeFromLeft (colGap);
    // los 4 renglones de abajo (color, voice leading, abierto/bajo, ritmo), comunes a la columna y a cada pad
    auto comboRows = [] (juce::Rectangle<int> col, auto&& place)
    {
        for (int i = 0; i < 4; ++i)
        {
            place (i, col.removeFromTop (padComboH));
            col.removeFromTop (space);
        }
    };
    auto splitHalf = [] (juce::Rectangle<int> r, juce::Component& a, juce::Component& b)
    {
        const int half = (r.getWidth() - space) / 2;
        a.setBounds (r.removeFromLeft (half));
        r.removeFromLeft (space);
        b.setBounds (r);
    };
    {
        auto c = leftCol;
        const int colourRowY = c.getY() + padH + space;
        comboRows (c.withTop (colourRowY), [&] (int i, juce::Rectangle<int> r)
        {
            if (i == 0) allColours.setBounds (r);
            if (i == 1) allVL.setBounds (r);
            if (i == 2) splitHalf (r, allOpen, allBass);
            if (i == 3) allRhythms.setBounds (r);
        });
        allColoursLabel.setBounds (c.getX(), colourRowY - 20, c.getWidth(), 18);

        // Strum, en la columna de Acordes (debajo del titulo)
        auto st = juce::Rectangle<int> (c.getX(), c.getY(), c.getWidth(), colourRowY - 22 - c.getY());
        auto& strum = *controls.at ("strum");
        {
            auto labelRow = st.removeFromTop (18);
            controls.at ("strumSync")->control->setBounds (labelRow.removeFromRight (40).withTrimmedBottom (1));
            strum.label->setBounds (labelRow);
        }
        const auto valueRow = st.removeFromTop (22);
        strum.control->setBounds (valueRow);                       // en ms
        controls.at ("strumDiv")->control->setBounds (valueRow);   // o en figuras (Sync)
        st.removeFromTop (2);
        controls.at ("strumDir")->control->setBounds (st.removeFromTop (22));
        controls.at ("strumDir")->label->setVisible (false);
        if (auto* cb = dynamic_cast<juce::ComboBox*> (controls.at ("strumDir")->control.get()))
            cb->setTooltip (juce::String::fromUTF8 ("Direcci\xc3\xb3n del strum: de la nota m\xc3\xa1s grave a la m\xc3\xa1s aguda (Arriba) o al rev\xc3\xa9s (Abajo)."));
    }
    // pads de 90 x 90 con 5 entre uno y otro, desde la vertical de la grilla (x = 142)
    const int padW = padH, padRowX = padRow.getX();
    for (int d = 0; d < ChordAdictoProcessor::numDegrees; ++d)
    {
        auto col = padRow.withX (padRowX + d * (padW + space)).withWidth (padW);
        pads[(size_t) d]->setBounds (col.removeFromTop (padH));
        col.removeFromTop (space);
        comboRows (col, [&] (int i, juce::Rectangle<int> r)
        {
            if (i == 0) controls.at (degreeId ("chordCol", d))->control->setBounds (r);
            if (i == 1) controls.at (degreeId ("place", d))->control->setBounds (r);
            if (i == 2) splitHalf (r, *controls.at (degreeId ("open", d))->control, *controls.at (degreeId ("bass", d))->control);
            if (i == 3) controls.at (degreeId ("rhy", d))->control->setBounds (r);
        });
    }

    area.removeFromTop (gap);

    // Secciones
    auto row = area.removeFromTop (sectionH);
    sectionVoicing = row;   // de punta a punta
    {
        auto r = sectionVoicing.reduced (inset, 0).withTrimmedTop (headerH + space).withTrimmedBottom (space);
        auto left = r.removeFromLeft (colW);
        voicingChordLabel.setBounds (left.removeFromTop (24));
        r.removeFromLeft (colGap);
        voicingEditor.setBounds (r);
        // la grilla ocupa lo mismo que los 3 primeros pads y el teclado arranca donde empieza el 4to
        voicingEditor.gridW = (float) (3 * padH + 2 * space);
        voicingEditor.keysGap = (float) space;
    }

    area.removeFromTop (gap);

    // Arpegio
    sectionArp = area.removeFromTop (arpH);
    {
        // Arpegio compacto (mismo alto que Voicing):
        //  - arriba, en la linea del titulo y desde la vertical de los pads: Latch, Funciones, deshacer/rehacer, Preset, Notas de X
        //  - a la izquierda (debajo del titulo): Pasos, Velocidad, Octavas y Registro, con su nombre al lado
        //  - la grilla de pasos, desde la vertical de los pads
        const int stepsX = contentX;
        auto inner = sectionArp.reduced (inset, 0);
        auto topRow = juce::Rectangle<int> (stepsX, sectionArp.getY() + headerTop, inner.getRight() - stepsX, headerRowH);
        controls.at ("arpLatch")->control->setBounds (topRow.removeFromLeft (70));
        topRow.removeFromLeft (4);
        arpFunctionsBtn.setBounds (topRow.removeFromLeft (100));
        topRow.removeFromLeft (4);
        arpUndoBtn.setBounds (topRow.removeFromLeft (28));
        topRow.removeFromLeft (2);
        arpRedoBtn.setBounds (topRow.removeFromLeft (28));
        topRow.removeFromLeft (8);
        arpChordLabel.setBounds (topRow.removeFromRight (130));
        topRow.removeFromRight (8);
        arpPresetBtn.setBounds (topRow);
        arpChordLabel.setJustificationType (juce::Justification::centredRight);

        auto left = juce::Rectangle<int> (inner.getX(), sectionArp.getY() + headerH + space, colW, sectionArp.getHeight() - headerH - 2 * space);
        // (columna angosta: el nombre arriba de cada combo)
        const char* ids[] = { "arpSteps", "arpRate", "arpOctaves" };
        const int labelH = 11, rowH = left.getHeight() / 3;
        for (int i = 0; i < 3; ++i)
        {
            auto row = left.removeFromTop (rowH);
            auto& c = *controls.at (ids[i]);
            c.label->setJustificationType (juce::Justification::bottomLeft);
            c.label->setBounds (row.removeFromTop (labelH));
            c.control->setBounds (row.withTrimmedBottom (1));
        }

        // la grilla arranca en la vertical de los pads (antes empezaba a la izquierda, tapaba Pasos, Velocidad
        // y Octavas, y no se podian abrir)
        auto grid = juce::Rectangle<int> (stepsX, sectionArp.getY() + headerH + space, inner.getRight() - stepsX, sectionArp.getHeight() - headerH - 2 * space);
        arpGrid.setBounds (grid);
        arpGrid.labelW = 0.0f;
    }

}

// ---- Deshacer / rehacer / copiar / pegar (arp) ------------------------------------
void ChordAdictoEditor::arpUndo()  { if (proc.arpUndo()) arpGrid.repaint(); }
void ChordAdictoEditor::arpRedo()  { if (proc.arpRedo()) arpGrid.repaint(); }
void ChordAdictoEditor::arpCopy()  { juce::SystemClipboard::copyTextToClipboard (proc.arpPatternToText()); }
void ChordAdictoEditor::arpPaste() { if (proc.arpPatternFromText (juce::SystemClipboard::getTextFromClipboard())) arpGrid.repaint(); }

bool ChordAdictoEditor::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    const int code = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
    if (! mods.isCommandDown()) return false;
    if (code == 'z' && mods.isShiftDown()) { arpRedo(); return true; }
    if (code == 'z') { arpUndo(); return true; }
    if (code == 'y') { arpRedo(); return true; }
    return false;
}

void ArrowButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? Theme::pillDown : panel2);
    g.fillRect (r);
    g.setColour (over && isEnabled() ? Theme::lineHover : line);
    g.drawRect (r, 1.0f);
    const auto c = r.getCentre();
    const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.24f;
    const bool cw = ! isRedo;   // (dibujado en espejo: rehacer gira para la derecha)
    juce::Path arc;
    // arco de 3/4 de vuelta abierto arriba; la punta en un extremo
    const float a0 = cw ? -juce::MathConstants<float>::pi * 0.15f : juce::MathConstants<float>::pi * 0.15f;
    const float a1 = cw ? juce::MathConstants<float>::pi * 1.25f : -juce::MathConstants<float>::pi * 1.25f;
    arc.addCentredArc (c.x, c.y + 1.0f, rad, rad, 0.0f, a1, a0, true);
    g.setColour ((isEnabled() ? ::text : dim).withAlpha (isEnabled() ? 0.95f : 0.4f));
    g.strokePath (arc, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const auto tip = arc.getCurrentPosition();
    const float dir = cw ? 1.0f : -1.0f;
    juce::Path head;
    head.addTriangle (tip.x + dir * 3.5f, tip.y, tip.x - dir * 1.5f, tip.y - 3.5f, tip.x - dir * 1.5f, tip.y + 3.5f);
    g.fillPath (head);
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

// ============================================================================
//  MonoLookAndFeel: el estilo de Node
// ============================================================================
MonoLookAndFeel::MonoLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Theme::window);
    setColour (juce::Slider::textBoxTextColourId, Theme::ink);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, Theme::inkStrong.withAlpha (0.25f));
    setColour (juce::TextEditor::backgroundColourId, Theme::well);
    setColour (juce::TextEditor::textColourId, Theme::inkStrong);
    setColour (juce::TextEditor::highlightColourId, Theme::inkStrong.withAlpha (0.25f));
    setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::focusedOutlineColourId, Theme::inkStrong);
    setColour (juce::CaretComponent::caretColourId, Theme::inkStrong);
    setColour (juce::ComboBox::textColourId, Theme::ink);
    setColour (juce::ComboBox::arrowColourId, Theme::ink);
    setColour (juce::ComboBox::backgroundColourId, Theme::pill);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::PopupMenu::backgroundColourId, Theme::well);
    setColour (juce::PopupMenu::textColourId, Theme::ink);
    setColour (juce::PopupMenu::headerTextColourId, Theme::inkDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Theme::inkStrong);
    setColour (juce::PopupMenu::highlightedTextColourId, Theme::onInk);
    setColour (juce::TextButton::buttonColourId, Theme::pill);
    setColour (juce::TextButton::buttonOnColourId, Theme::inkStrong);
    setColour (juce::TextButton::textColourOffId, Theme::ink);
    setColour (juce::TextButton::textColourOnId, Theme::onInk);
    setColour (juce::ToggleButton::textColourId, Theme::ink);
    setColour (juce::ToggleButton::tickColourId, Theme::inkStrong);
    setColour (juce::ToggleButton::tickDisabledColourId, Theme::inkFaint);
    setColour (juce::Label::textColourId, Theme::inkDim);
    setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::backgroundWhenEditingColourId, Theme::well);
    setColour (juce::Label::textWhenEditingColourId, Theme::inkStrong);
    setColour (juce::Label::outlineWhenEditingColourId, Theme::inkStrong);
    setColour (juce::TooltipWindow::backgroundColourId, Theme::pill);
    setColour (juce::TooltipWindow::textColourId, Theme::ink);
    setColour (juce::TooltipWindow::outlineColourId, Theme::line);
    setColour (juce::ScrollBar::thumbColourId, Theme::track);
}

// toda la letra por defecto: JetBrains Mono
juce::Typeface::Ptr MonoLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return Theme::typeface (f.isBold() ? 600 : 400);
    return LookAndFeel_V4::getTypefaceForFont (f);
}

juce::Font MonoLookAndFeel::getTextButtonFont (juce::TextButton&, int h)
{
    return Theme::buttonFont (juce::jlimit (8.5f, 10.5f, (float) h * 0.45f));
}

// botones: planos, esquinas rectas y borde fino; prendidos: blanco lleno
void MonoLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    g.setColour (on ? Theme::inkStrong : down ? Theme::pillDown : Theme::pill);
    g.fillRect (r);
    g.setColour (on ? Theme::inkStrong : (over && b.isEnabled()) ? Theme::lineHover : Theme::line);
    g.drawRect (r, 1.0f);
}

void MonoLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    auto colour = b.getToggleState() ? Theme::onInk : Theme::ink;
    if (! b.isEnabled()) colour = colour.withMultipliedAlpha (0.4f);
    g.setColour (colour);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    const auto t = b.getProperties()["keepCase"] ? b.getButtonText() : b.getButtonText().toUpperCase();   // (los nombres de presets, como los escribiste)
    g.drawFittedText (t, b.getLocalBounds().reduced (3, 0), juce::Justification::centred, 1, 0.8f);
}

// casilla (V mayor, Latch): cuadradito con borde fino; prendida, blanco lleno
void MonoLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const float box = 12.0f;
    auto r = b.getLocalBounds().toFloat();
    auto tick = juce::Rectangle<float> (r.getX() + 2.0f, r.getCentreY() - box * 0.5f, box, box);
    g.setColour (b.getToggleState() ? Theme::inkStrong : Theme::pill);
    g.fillRect (tick);
    g.setColour (b.getToggleState() ? Theme::inkStrong : over ? Theme::lineHover : Theme::line);
    g.drawRect (tick, 1.0f);
    g.setColour (b.isEnabled() ? Theme::ink : Theme::inkFaint);
    g.setFont (Theme::buttonFont (10.0f));
    g.drawText (b.getButtonText().toUpperCase(), r.withTrimmedLeft (box + 9.0f), juce::Justification::centredLeft);
}

// menu: rectangulo plano con flechita
void MonoLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (Theme::pill);
    g.fillRect (r);
    g.setColour (box.isMouseOver (true) ? Theme::lineHover : Theme::line);
    g.drawRect (r, 1.0f);
    const float cx = r.getRight() - 9.0f, cy = r.getCentreY();
    juce::Path arrow;
    arrow.startNewSubPath (cx - 3.5f, cy - 1.5f);
    arrow.lineTo (cx, cy + 2.0f);
    arrow.lineTo (cx + 3.5f, cy - 1.5f);
    g.setColour (Theme::inkDim);
    g.strokePath (arrow, juce::PathStrokeType (1.2f));
}

juce::Font MonoLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return Theme::font (juce::jlimit (9.5f, 12.0f, (float) box.getHeight() * 0.55f));
}

void MonoLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setFont (getComboBoxFont (box));
    label.setBounds (4, 0, box.getWidth() - 20, box.getHeight());
}

juce::Font MonoLookAndFeel::getPopupMenuFont() { return Theme::font (12.0f); }

void MonoLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (Theme::well);
    g.setColour (Theme::line);
    g.drawRect (0, 0, w, h, 1);
}

// etiquetas: las chicas (nombre de un control) en mayusculas espaciadas
void MonoLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& l)
{
    if (! l.getProperties()["caps"]) { LookAndFeel_V4::drawLabel (g, l); return; }
    if (l.isBeingEdited()) return;
    g.setColour (l.findColour (juce::Label::textColourId));
    g.setFont (Theme::labelFont());
    g.drawFittedText (l.getText().toUpperCase(), l.getLocalBounds().reduced (1, 0), l.getJustificationType(), 1, 0.8f);
}

// barra (Strum): linea fina, lo lleno en blanco y un cuadradito
void MonoLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                        juce::Slider::SliderStyle, juce::Slider&)
{
    const float cy = (float) y + (float) h * 0.5f;
    g.setColour (Theme::track);
    g.fillRect (juce::Rectangle<float> ((float) x, cy - 1.0f, (float) w, 2.0f));
    g.setColour (Theme::inkStrong);
    g.fillRect (juce::Rectangle<float> ((float) x, cy - 1.0f, pos - (float) x, 2.0f));
    g.fillRect (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ pos, cy }));
}

juce::Label* MonoLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (Theme::font (11.0f));
    l->setColour (juce::Label::textColourId, Theme::ink);
    return l;
}
