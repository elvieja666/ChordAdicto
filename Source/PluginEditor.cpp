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
    constexpr int sectionH = 124, arpH = 84 + 16 + 10 * 15 + 2, progH = 178;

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
//  ArpStepGrid: piano roll del arpegio
// ============================================================================
ArpStepGrid::ArpStepGrid (ChordAdictoProcessor& p) : proc (p)
{
    scroll.setAutoHide (false);
    scroll.addListener (this);
    scroll.setColour (juce::ScrollBar::thumbColourId, dim.withAlpha (0.6f));
    addAndMakeVisible (scroll);
}

juce::Rectangle<float> ArpStepGrid::gridArea() const
{
    auto r = getLocalBounds().toFloat();
    r.removeFromLeft (labelW);
    r.removeFromTop (headerH);
    r.removeFromRight (scrollW + 4.0f);
    return r;
}

float ArpStepGrid::colW() const     { return gridArea().getWidth() / (float) chord::arp::maxSteps; }
int ArpStepGrid::visibleRows() const { return juce::jmax (1, (int) (gridArea().getHeight() / rowH)); }

void ArpStepGrid::resized()
{
    const auto g = gridArea();
    scroll.setBounds (juce::Rectangle<float> (g.getRight() + 3.0f, g.getY(), scrollW, g.getHeight()).toNearestInt());
    scroll.setRangeLimits (0.0, (double) chord::arp::numRows());
    // al arrancar: arriba la 3ra de una octava arriba, asi se ve de la 7ma ↓ a la 3ra ↑
    static bool first = true; (void) first;
    if (topRow == 0)
        setTopRow (chord::arp::numRows() - 1 - chord::arp::toneRow (9));
    else
        setTopRow (topRow);
}

void ArpStepGrid::setTopRow (int r)
{
    topRow = juce::jlimit (0, juce::jmax (0, chord::arp::numRows() - visibleRows()), r);
    scroll.setCurrentRange ((double) topRow, (double) visibleRows(), juce::dontSendNotification);
    repaint();
}

void ArpStepGrid::scrollBarMoved (juce::ScrollBar*, double start)
{
    const int r = juce::roundToInt (start);
    if (r != topRow) { topRow = r; repaint(); }
}

int ArpStepGrid::rowAtY (float y) const
{
    const auto g = gridArea();
    if (y < g.getY() || y >= g.getY() + (float) visibleRows() * rowH) return -1;
    const int fromTop = topRow + (int) ((y - g.getY()) / rowH);
    const int row = chord::arp::numRows() - 1 - fromTop;
    return row >= 0 && row < chord::arp::numRows() ? row : -1;
}

float ArpStepGrid::yOfRow (int row) const
{
    const int fromTop = chord::arp::numRows() - 1 - row;
    return gridArea().getY() + (float) (fromTop - topRow) * rowH;
}

int ArpStepGrid::stepAtX (float x) const
{
    const auto g = gridArea();
    if (x < g.getX() || x >= g.getRight()) return -1;
    return juce::jlimit (0, chord::arp::maxSteps - 1, (int) ((x - g.getX()) / colW()));
}

int ArpStepGrid::noteCovering (int step, int row) const
{
    for (int j = step; j >= 0; --j)
        if (const int l = proc.getArpCell (j, row))
            return j * 4 + l > step * 4 ? j : -1;
    return -1;
}

int ArpStepGrid::roomUntil (int row, int fromStep, int ignoreStep) const
{
    for (int j = fromStep; j < chord::arp::maxSteps; ++j)
        if (j != ignoreStep && proc.getArpCell (j, row) > 0) return j;
    return chord::arp::maxSteps;
}

juce::Rectangle<float> ArpStepGrid::noteRect (int step, int row, int len4) const
{
    const auto g = gridArea();
    const float x = g.getX() + (float) step * colW();
    const float w = juce::jmin ((float) len4 / 4.0f * colW(), g.getRight() - x);
    return { x + 1.0f, yOfRow (row) + 1.0f, juce::jmax (3.0f, w - 2.0f), rowH - 2.0f };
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
    const int degree = juce::jlimit (0, ChordAdictoProcessor::numDegrees - 1, proc.arpDegree.load());
    const int colour = shownColour();
    const auto area = gridArea();
    const int rows = visibleRows();
    const float cw = colW();
    const float bottom = area.getY() + (float) rows * rowH;

    // esquina: el acorde cuyo color se muestra
    g.setColour (text);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (proc.chordNameAt (degree), juce::Rectangle<float> (0.0f, 0.0f, labelW - 4.0f, headerH),
                juce::Justification::centredLeft);

    // numeros de paso
    g.setFont (juce::FontOptions (9.5f));
    for (int i = 0; i < chord::arp::maxSteps; ++i)
    {
        const juce::Rectangle<float> h (area.getX() + (float) i * cw, 0.0f, cw, headerH);
        if (i == playing) { g.setColour (violet.withAlpha (0.5f)); g.fillRect (h.reduced (1.0f, 2.0f)); }
        g.setColour (i < len ? (i % 4 == 0 ? text : dim) : dim.withAlpha (0.35f));
        g.drawText (juce::String (i + 1), h, juce::Justification::centred);
    }

    // filas
    for (int v = 0; v < rows; ++v)
    {
        const int row = chord::arp::numRows() - 1 - (topRow + v);
        if (row < 0) break;
        const int tone = chord::arp::rowTone (row);
        const bool inChord = chord::arp::toneInColour (tone, colour);
        const bool isFund = chord::arp::toneDegree (tone) == 0;
        const juce::Rectangle<float> r (area.getX(), area.getY() + (float) v * rowH, area.getWidth(), rowH);

        g.setColour (inChord ? (isFund ? panel2.brighter (0.12f) : panel2) : bg.darker (0.15f));
        g.fillRect (r);

        g.setColour (inChord ? (isFund ? text : text.withAlpha (0.85f)) : dim.withAlpha (0.45f));
        g.setFont (juce::FontOptions (10.5f, isFund ? juce::Font::bold : juce::Font::plain));
        g.drawText (juce::String::fromUTF8 (chord::arp::toneName (tone, colour).c_str()),
                    juce::Rectangle<float> (0.0f, r.getY(), labelW - 6.0f, rowH), juce::Justification::centredLeft);

        g.setColour (bg.withAlpha (0.8f));
        g.drawHorizontalLine ((int) r.getBottom() - 1, area.getX(), area.getRight());
    }

    // columnas: lineas, pasos fuera del patron, paso sonando
    for (int i = 0; i <= chord::arp::maxSteps; ++i)
    {
        const float x = area.getX() + (float) i * cw;
        g.setColour (i % 4 == 0 ? bg.brighter (0.25f) : bg.withAlpha (0.7f));
        g.drawVerticalLine ((int) x, area.getY(), bottom);
    }
    if (playing >= 0)
    {
        g.setColour (text.withAlpha (0.07f));
        g.fillRect (juce::Rectangle<float> (area.getX() + (float) playing * cw, area.getY(), cw, bottom - area.getY()));
    }
    if (len < chord::arp::maxSteps)
    {
        const float x = area.getX() + (float) len * cw;
        g.setColour (bg.withAlpha (0.6f));
        g.fillRect (juce::Rectangle<float> (x, area.getY(), area.getRight() - x, bottom - area.getY()));
        g.setColour (violet.withAlpha (0.8f));
        g.fillRect (juce::Rectangle<float> (x - 1.0f, area.getY(), 2.0f, bottom - area.getY()));
    }

    // notas
    g.saveState();
    g.reduceClipRegion (area.withBottom (bottom).toNearestInt());
    for (int row = 0; row < chord::arp::numRows(); ++row)
    {
        const float y = yOfRow (row);
        if (y + rowH < area.getY() || y > bottom) continue;
        const bool inChord = chord::arp::toneInColour (chord::arp::rowTone (row), colour);
        for (int i = 0; i < chord::arp::maxSteps; ++i)
            if (const int l = proc.getArpCell (i, row))
            {
                const auto nr = noteRect (i, row, l);
                const bool on = i < len && inChord;
                const bool sounding = on && playing >= 0 && playing >= i && playing * 4 < i * 4 + l;
                g.setColour (on ? (sounding ? violet.brighter (0.35f) : violet) : dim.withAlpha (0.35f));
                g.fillRoundedRectangle (nr, 3.0f);
                g.setColour (on ? juce::Colour (0xff1b1b1b).withAlpha (0.5f) : bg.withAlpha (0.6f));
                g.drawRoundedRectangle (nr, 3.0f, 1.0f);
                // agarradera del borde derecho
                auto handle = nr; g.fillRect (handle.removeFromRight (3.0f).reduced (0.0f, 3.0f));
            }
    }
    g.restoreState();
}

void ArpStepGrid::mouseMove (const juce::MouseEvent& e)
{
    const int row = rowAtY (e.position.y), step = stepAtX (e.position.x);
    auto mc = juce::MouseCursor::NormalCursor;
    if (row >= 0 && step >= 0)
    {
        const int start = noteCovering (step, row);
        if (start >= 0)
        {
            const auto nr = noteRect (start, row, proc.getArpCell (start, row));
            mc = e.position.x > nr.getRight() - 6.0f ? juce::MouseCursor::LeftRightResizeCursor
                                                         : juce::MouseCursor::DraggingHandCursor;
        }
    }
    setMouseCursor (mc);
}

void ArpStepGrid::mouseDown (const juce::MouseEvent& e)
{
    mode = Mode::None;
    changed = created = false;
    const int row = rowAtY (e.position.y), step = stepAtX (e.position.x);
    if (row < 0 || step < 0) return;

    const int start = noteCovering (step, row);
    if (e.mods.isPopupMenu())   // click derecho: borrar
    {
        if (start >= 0) { proc.setArpCell (start, row, 0); repaint(); }
        return;
    }

    if (start >= 0)
    {
        noteStep = start; noteRow = row; noteLen4 = proc.getArpCell (start, row);
        const auto nr = noteRect (start, row, noteLen4);
        mode = e.position.x > nr.getRight() - 6.0f ? Mode::Resize : Mode::Move;
        grabOffset = step - start;
        return;
    }

    // nueva nota, con el ultimo largo usado (sin pisar la siguiente de la fila)
    const int room = roomUntil (row, step + 1, -1) - step;
    noteStep = step; noteRow = row;
    noteLen4 = juce::jmax (1, juce::jmin (lastLen4, room * 4));
    proc.setArpCell (step, row, noteLen4);
    if (step >= proc.arpLength()) proc.setArpLength (step + 1);   // poner una nota fuera del patron lo alarga
    mode = Mode::Resize;
    created = changed = true;
    repaint();
}

void ArpStepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (mode == Mode::None) return;
    const auto area = gridArea();

    if (mode == Mode::Resize)
    {
        // el final de la nota va al borde de paso mas cercano al mouse
        const int endStep = juce::jlimit (noteStep + 1, chord::arp::maxSteps,
                                          juce::roundToInt ((e.position.x - area.getX()) / colW()));
        const int maxEnd = roomUntil (noteRow, noteStep + 1, -1);
        const int len4 = (juce::jmin (endStep, maxEnd) - noteStep) * 4;
        if (! created && len4 == noteLen4 && ! changed) return;
        if (len4 != proc.getArpCell (noteStep, noteRow)) { proc.setArpCell (noteStep, noteRow, len4); changed = true; repaint(); }
        if (changed) lastLen4 = len4;
        return;
    }

    // mover
    const int row = rowAtY (juce::jlimit (area.getY(), area.getY() + (float) visibleRows() * rowH - 1.0f, e.position.y));
    const int step = stepAtX (juce::jlimit (area.getX(), area.getRight() - 1.0f, e.position.x));
    if (row < 0 || step < 0) return;
    const int newStep = juce::jlimit (0, chord::arp::maxSteps - 1, step - grabOffset);
    if (newStep == noteStep && row == noteRow) return;

    // lugar libre en la fila de destino (la nota se acorta si no entra)
    proc.setArpCell (noteStep, noteRow, 0);
    if (noteCovering (newStep, row) >= 0)
    {
        proc.setArpCell (noteStep, noteRow, noteLen4);   // ocupado: queda donde estaba
        return;
    }
    const int room = roomUntil (row, newStep + 1, -1) - newStep;
    proc.setArpCell (newStep, row, juce::jmin (noteLen4, room * 4));
    if (newStep >= proc.arpLength()) proc.setArpLength (newStep + 1);
    noteStep = newStep; noteRow = row;
    changed = true;
    repaint();
}

void ArpStepGrid::mouseUp (const juce::MouseEvent&)
{
    if (mode == Mode::Move && ! changed)   // click sobre una nota sin moverla: se borra
    {
        proc.setArpCell (noteStep, noteRow, 0);
        repaint();
    }
    mode = Mode::None;
}

void ArpStepGrid::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    if (std::abs (w.deltaY) < 1.0e-6f) return;
    setTopRow (topRow + (w.deltaY > 0 ? -1 : 1) * juce::jmax (1, juce::roundToInt (std::abs (w.deltaY) * 6.0f)));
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
    toggle ("thru", "Otras notas pasan");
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
    allColours.setTextWhenNothingSelected ("Mezcla");
    allColours.setJustificationType (juce::Justification::centred);
    allColours.setTooltip (juce::CharPointer_UTF8 ("Cambia el color de todos los acordes. Despu\xc3\xa9s pod\xc3\xa9s cambiar cada uno abajo de su pad."));
    allColours.onChange = [this] { if (allColours.getSelectedId() > 0) setAll ("chordCol", allColours.getSelectedId() - 1); };
    addAndMakeVisible (allColours);

    // Ritmo de todos los pads
    for (int r = 0; r < chord::numRhythms; ++r)
        allRhythms.addItem (juce::String::fromUTF8 (chord::rhythmName (r)), r + 1);
    allRhythms.setTextWhenNothingSelected ("Mezcla");
    allRhythms.setJustificationType (juce::Justification::centred);
    allRhythms.setTooltip (juce::CharPointer_UTF8 ("Cambia el ritmo de todos los acordes. Despu\xc3\xa9s pod\xc3\xa9s cambiar cada uno abajo de su pad."));
    allRhythms.onChange = [this] { if (allRhythms.getSelectedId() > 0) setAll ("rhy", allRhythms.getSelectedId() - 1); };
    addAndMakeVisible (allRhythms);

    // Registro de todos los pads
    if (auto* pp = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter ("place1")))
        allPlacements.addItemList (pp->choices, 1);
    allPlacements.setTextWhenNothingSelected ("Mezcla");
    allPlacements.setJustificationType (juce::Justification::centred);
    allPlacements.setTooltip (juce::CharPointer_UTF8 ("D\xc3\xb3nde suena cada acorde: Normal (en orden del i al VII) o Voice leading (la inversi\xc3\xb3n m\xc3\xa1s cercana al i), cada uno tambi\xc3\xa9n una octava arriba o abajo. Lo que grab\xc3\xa1s en la progresi\xc3\xb3n guarda esta info. El arpegio de ese acorde tambi\xc3\xa9n lo sigue."));
    allPlacements.onChange = [this] { if (allPlacements.getSelectedId() > 0) setAll ("place", allPlacements.getSelectedId() - 1); };
    addAndMakeVisible (allPlacements);

    allColoursLabel.setText ("Cambiar todos", juce::dontSendNotification);
    allColoursLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (allColoursLabel);

    knob ("voices", "Voces");
    knob ("register", "Registro");
    toggle ("open", "Abierto");
    toggle ("bass", "Bajo");
    static_cast<juce::ToggleButton*> (controls.at ("bass")->control.get())
        ->setTooltip ("Agrega la fundamental una octava abajo del acorde.");
    knob ("strum", "Strum");
    combo ("strumDir", juce::CharPointer_UTF8 ("Direcci\xc3\xb3n"));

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
    arpGrid.setTooltip (juce::CharPointer_UTF8 ("Click en un casillero vac\xc3\xado: poner una nota (arrastr\xc3\xa1 a la derecha para alargarla). "
                                                "Click sobre una nota: sacarla. Arrastrar una nota: moverla. Borde derecho: estirarla. "
                                                "Click derecho: borrar. Rueda: ver m\xc3\xa1s arriba o m\xc3\xa1s abajo. "
                                                "Las filas oscuras no las tiene el color del acorde y no suenan."));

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
    controls.at ("thru")->control->setBounds (topRow.removeFromLeft (170).withTrimmedTop (16));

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
    sectionVoicing = row.removeFromLeft (420);  row.removeFromLeft (gap);
    sectionRitmo   = row;
    {
        auto r = sectionVoicing.reduced (12, 0).withTrimmedTop (28).withTrimmedBottom (8);
        place ("voices", r.removeFromLeft (80));
        place ("register", r.removeFromLeft (80));
        r.removeFromLeft (gap);
        r.removeFromTop (8);
        controls.at ("open")->control->setBounds (r.removeFromTop (26));
        controls.at ("bass")->control->setBounds (r.removeFromTop (26));
    }
    {
        auto r = sectionRitmo.reduced (12, 0).withTrimmedTop (28).withTrimmedBottom (8);
        place ("strum", r.removeFromLeft (72));
        r.removeFromLeft (10);
        auto combo = r.removeFromLeft (170);
        place ("strumDir", combo.withSizeKeepingCentre (combo.getWidth(), 44));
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
