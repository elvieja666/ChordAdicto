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
    constexpr int sectionH = 124, arpH = 78 + 66, progH = 178;

    juce::Colour rhythmColour (int r)
    {
        switch (r)
        {
            case chord::Strum:   return warm;
            case chord::Stab:    return pink;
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
//  ArpStepGrid
// ============================================================================
void ArpStepGrid::paint (juce::Graphics& g)
{
    const long long now = proc.arpStepNow.load();
    const int degree = juce::jlimit (0, ChordAdictoProcessor::numDegrees - 1, proc.arpDegree.load());
    const long long firstStep = now >= 0 ? (now / 16) * 16 : 0;
    const auto cells = proc.arpBar (degree, firstStep);

    auto r = getLocalBounds().toFloat();

    // a la izquierda: que acorde se esta mostrando
    auto label = r.removeFromLeft (70.0f);
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("Pasos", label.removeFromTop (16.0f), juce::Justification::centredLeft);
    g.setColour (text);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (proc.chordNameAt (degree), label, juce::Justification::centredLeft);

    const float groupGap = 8.0f, cellGap = 3.0f;
    const float w = (r.getWidth() - 3 * groupGap - 12 * cellGap) / 16.0f;
    float x = r.getX();
    for (int i = 0; i < 16; ++i)
    {
        if (i > 0) x += (i % 4 == 0) ? groupGap : cellGap;
        auto cell = juce::Rectangle<float> (x, r.getY(), w, r.getHeight());
        x += w;

        const auto c = cells[(size_t) i];
        const bool playing = now >= 0 && (now % 16) == i;

        juce::Colour fill = panel2, ink = text;
        if (c.kind == 1) { fill = warm.withAlpha (0.85f);   ink = juce::Colour (0xff1b1b1b); }   // grave
        if (c.kind == 2) { fill = violet.withAlpha (0.9f);  ink = juce::Colour (0xff1b1b1b); }   // nota de arriba
        if (c.kind == 3) { fill = juce::Colours::transparentBlack; }                           // silencio

        g.setColour (fill);
        g.fillRoundedRectangle (cell, 5.0f);
        if (c.kind == 3)
        {
            g.setColour (dim.withAlpha (0.6f));
            g.drawRoundedRectangle (cell.reduced (0.5f), 5.0f, 1.0f);
        }
        if (playing)
        {
            g.setColour (text);
            g.drawRoundedRectangle (cell.reduced (0.5f), 5.0f, 2.0f);
        }

        g.setColour (c.kind == 0 || c.kind == 3 ? dim : ink.withAlpha (0.7f));
        g.setFont (juce::FontOptions (9.5f));
        g.drawText (juce::String (i + 1), cell.reduced (3.0f, 2.0f), juce::Justification::topLeft);

        if (c.note >= 0)
        {
            // funcion de la nota respecto de la fundamental, no el nombre de la nota
            static const char* names[] = { "8va", "9na", "3ra", "4ta", "5ta", "6ta", "7ma", "2da" };
            const juce::String fn = c.kind == 1 ? juce::String ("Fund") : juce::String (names[c.degree]);
            g.setColour (ink);
            g.setFont (juce::FontOptions (w < 40.0f ? 11.0f : 12.5f, juce::Font::bold));
            g.drawText (fn, cell.withTrimmedTop (10.0f), juce::Justification::centred);
        }
    }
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
        const int deg = proc.slots[(size_t) i].load();

        const bool isPlaying = i == playing;
        g.setColour (isPlaying ? accent.withAlpha (0.30f) : panel2);
        g.fillRoundedRectangle (r, 6.0f);

        if (deg >= 0)
        {
            const auto rc = rhythmColour (proc.rhythmFor (deg));
            g.setColour (rc.withAlpha (0.9f));
            g.fillRoundedRectangle (r.withHeight (4.0f), 2.0f);

            g.setColour (text);
            g.setFont (juce::FontOptions (r.getWidth() < 90.0f ? 15.0f : 19.0f, juce::Font::bold));
            g.drawFittedText (proc.chordNameFor (deg), r.reduced (4.0f).withTrimmedBottom (14.0f).toNearestInt(),
                              juce::Justification::centred, 1);
            g.setColour (dim);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (proc.romanFor (deg), r.reduced (4.0f).removeFromBottom (14.0f), juce::Justification::centred);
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
        proc.slots[(size_t) i] = -1;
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

    allColoursLabel.setText ("Cambiar todos", juce::dontSendNotification);
    allColoursLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (allColoursLabel);

    knob ("voices", "Voces");
    knob ("register", "Registro");
    toggle ("open", "Abierto");
    toggle ("bass", "Bajo");
    combo ("leading", "Voice leading");
    knob ("strum", "Strum");
    combo ("strumDir", juce::CharPointer_UTF8 ("Direcci\xc3\xb3n"));
    combo ("pattern", juce::CharPointer_UTF8 ("Patr\xc3\xb3n stab"));
    knob ("gate", "Gate");
    knob ("swing", "Swing");

    // Arpegio
    combo ("arpPattern", juce::CharPointer_UTF8 ("Patr\xc3\xb3n"));
    combo ("arpMelody",  juce::CharPointer_UTF8 ("Melod\xc3\xad" "a arriba"));
    combo ("arpTop",     "Nota de arriba");
    combo ("arpReg",     "Registro");
    combo ("arpCommon",  "Arriba");
    combo ("arpFill",    "Remate");
    combo ("arpRate",    "Velocidad");
    combo ("arpLength",  "Largo");
    toggle ("arpGap",    "Hueco");

    // Progresion
    combo ("progLen", "Largo");
    toggle ("progPlay", "Tocar con el proyecto");
    addAndMakeVisible (strip);
    addAndMakeVisible (arpGrid);
    arpGrid.setTooltip (juce::CharPointer_UTF8 ("Qu\xc3\xa9 nota toca cada semicorchea del comp\xc3\xa1s. Naranja = grave, violeta = nota de arriba, vac\xc3\xado = silencio."));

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

    setSize (W, topH + gap + padH + 2 * padComboH + 8 + gap + sectionH + gap + arpH + gap + progH + margin);
    syncAllCombo (allColours, "chordCol");
    syncAllCombo (allRhythms, "rhy");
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
    section (sectionRitmo,   "RITMO",   pink);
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
    auto padRow = area.removeFromTop (padH + 2 * padComboH + 8);
    sectionAcorde = padRow.removeFromLeft (leftColW);
    padRow.removeFromLeft (gap);
    {
        auto c = sectionAcorde;
        const int colourRowY = c.getY() + padH + 4;
        const int rhythmRowY = colourRowY + padComboH + 4;
        allColours.setBounds (c.getX() + 10, colourRowY, c.getWidth() - 20, padComboH);
        allRhythms.setBounds (c.getX() + 10, rhythmRowY, c.getWidth() - 20, padComboH);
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
        controls.at ("open")->control->setBounds (r.removeFromTop (22));
        controls.at ("bass")->control->setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        place ("leading", r.removeFromTop (42));
    }
    {
        auto r = sectionRitmo.reduced (12, 0).withTrimmedTop (28).withTrimmedBottom (8);
        place ("strum", r.removeFromLeft (72));
        auto combos = r.removeFromLeft (170);
        combos.removeFromLeft (6);
        place ("strumDir", combos.removeFromTop (44));
        combos.removeFromTop (4);
        place ("pattern", combos.removeFromTop (44));
        r.removeFromLeft (6);
        place ("gate", r.removeFromLeft (72));
        place ("swing", r.removeFromLeft (72));
    }

    area.removeFromTop (gap);

    // Arpegio
    sectionArp = area.removeFromTop (arpH);
    {
        auto r = sectionArp.reduced (14, 0).withTrimmedTop (24).withTrimmedBottom (8);
        arpGrid.setBounds (r.removeFromBottom (48));
        r.removeFromBottom (10);
        const std::pair<const char*, int> cols[] = {
            { "arpPattern", 140 }, { "arpMelody", 100 }, { "arpTop", 88 }, { "arpReg", 80 },
            { "arpCommon", 120 }, { "arpFill", 100 }, { "arpRate", 72 }, { "arpLength", 78 } };
        for (auto& [id, w] : cols)
        {
            place (id, r.removeFromLeft (w).withTrimmedRight (6));
        }
        controls.at ("arpGap")->control->setBounds (r.withTrimmedTop (16));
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
