#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Theme.h"

// El estilo de Node: monocromo, lineas finas, esquinas rectas, JetBrains Mono, mayusculas espaciadas
class MonoLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MonoLookAndFeel();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

// Un pad por grado: se toca con el mouse y se ilumina cuando suena.
class ChordPad : public juce::Component
{
public:
    ChordPad (ChordAdictoProcessor&, int degree);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    ChordAdictoProcessor& proc;
    const int degree;
    bool pressed = false, dragging = false, hover = false;
    void stopPreview();
};

// Los 16 pasos del arpegio: que nota toca cada semicorchea. Se actualiza al cambiar
// de modo y marca el paso que esta sonando.
// Arp por renglones (tipo Spire / Electrax): columnas = pasos; renglones = Paso (prendido),
// Nota (del acorde), Octava (-2..+2) y Largo (25% a ligado).
// Control con Option + click (Alt en Windows): vuelve a su valor por defecto en vez de hacer lo de siempre
template <class Base>
struct AltReset : public Base
{
    using Base::Base;
    std::function<void()> onAltClick;

    void mouseDown (const juce::MouseEvent& e) override
    {
        swallowed = e.mods.isAltDown() && ! e.mods.isPopupMenu() && onAltClick != nullptr;
        if (swallowed) { onAltClick(); return; }
        Base::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! swallowed) Base::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (swallowed) { swallowed = false; return; }
        Base::mouseUp (e);
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (! swallowed) Base::mouseDoubleClick (e); }

private:
    bool swallowed = false;
};

class ArpStepGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ArpStepGrid (ChordAdictoProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    enum Lane { LaneStep = 0, LaneNote, LaneOctave, LaneLength, numLanes };

private:
    ChordAdictoProcessor& proc;
    int dragLane = -1, dragStep = -1;
    bool paintOn = true;          // renglon Paso: arrastrando se prenden o apagan todos igual
public:
    float labelW = 62.0f;         // ancho de los nombres de los renglones (los pasos arrancan despues)
private:

    juce::Rectangle<float> laneArea (int lane) const;
    float colW() const;
    int stepAtX (float x) const;
    int laneAtY (float y) const;
    int shownColour() const;
    void setFromY (int lane, int step, float y);
    void showNoteMenu (int step);
};

// Editor de voicing del pad seleccionado (el ultimo que tocaste): cada nota del acorde con su
// octava (-2..+2), botones rapidos y un teclado chico con lo que suena.
class VoicingEditor : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit VoicingEditor (ChordAdictoProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    int degree() const;

private:
    ChordAdictoProcessor& proc;
    std::vector<int> roles() const;   // funciones del color del pad, en orden
    juce::Rectangle<float> gridArea() const;
    juce::Rectangle<float> keysArea() const;
    void setAt (juce::Point<float>);
    int roleAt (juce::Point<float>, bool needRow, int* row) const;
    float cellH() const;
    static int maxVoicingColumns();
public:
    float gridW = 260.0f, keysGap = 26.0f;   // ancho de la grilla y espacio hasta el teclado (los pone el editor)
};

// ============================================================================
// Boton chico con una flecha curva (deshacer / rehacer)
class ArrowButton : public juce::Button
{
public:
    ArrowButton (const juce::String& name, bool redo) : juce::Button (name), isRedo (redo) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    bool isRedo;
};

class ChordAdictoEditor : public juce::AudioProcessorEditor,
                          private juce::Timer
{
public:
    explicit ChordAdictoEditor (ChordAdictoProcessor&);
    ~ChordAdictoEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Labeled
    {
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::Component> control;
        std::unique_ptr<SliderAttachment> sa;
        std::unique_ptr<ComboAttachment> ca;
        std::unique_ptr<ButtonAttachment> ba;
    };

    Labeled& combo  (const juce::String& id, const juce::String& label);
    Labeled& knob   (const juce::String& id, const juce::String& label);
    Labeled& toggle (const juce::String& id, const juce::String& label);
    Labeled& toggleButton (const juce::String& id, const juce::String& text);   // boton que queda prendido
    void resetParam (const juce::String& id);         // Option + click: valor por defecto
    void resetAll (const char* prefix);               // idem en los 7 pads
    void timerCallback() override;

    ChordAdictoProcessor& proc;
    MonoLookAndFeel lnf;

    std::map<juce::String, std::unique_ptr<Labeled>> controls;
    std::vector<std::unique_ptr<ChordPad>> pads;
    ArpStepGrid arpGrid { proc };
    VoicingEditor voicingEditor { proc };

    juce::TextButton arpFunctionsBtn { "Funciones" }, arpPresetBtn { "Presets" };
    ArrowButton arpUndoBtn { "Deshacer", false }, arpRedoBtn { "Rehacer", true };
    void arpUndo();
    void arpRedo();
    void arpCopy();
    void arpPaste();
    void showArpPresetMenu();
    void askArpPresetName();
    void saveArpPresetAs (const juce::String& name);
    void updateArpPresetButton();
    AltReset<juce::ComboBox> allColours, allRhythms;   // cambian el color / el ritmo de todos los pads
    AltReset<juce::TextButton> allVL { "Voice leading" };
    AltReset<juce::TextButton> allOpen { "Abierto" }, allBass { "Bajo" };   // prenden o apagan en los 7 pads
    bool allOn (const char* prefix) const;
    juce::Label allColoursLabel;
    juce::Label arpChordLabel;
    juce::Label voicingChordLabel;   // acorde del pad que se esta editando   // de que acorde se muestran las notas del arp
    void setAll (const char* prefix, int value);
    void syncAllCombo (juce::ComboBox&, const char* prefix);

    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> sectionAcorde, sectionVoicing, sectionArp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordAdictoEditor)
};
