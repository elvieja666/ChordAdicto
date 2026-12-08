#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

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
// Piano roll del arp: filas = notas del acorde (Fund, 9na, 3ra, 11na, 5ta, 7ma) de dos octavas
// abajo a dos arriba; columnas = pasos. Click = poner o sacar una nota, arrastrar = moverla,
// borde derecho = estirarla, rueda = subir o bajar.
class ArpStepGrid : public juce::Component, public juce::SettableTooltipClient, private juce::ScrollBar::Listener
{
public:
    explicit ArpStepGrid (ChordAdictoProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    ChordAdictoProcessor& proc;
    juce::ScrollBar scroll { true };
    int topRow = 0;            // primera fila visible (contando desde arriba)
    int lastLen4 = 4;          // largo de la ultima nota que estiraste: las nuevas salen asi

    enum class Mode { None, Resize, Move };
    Mode mode = Mode::None;
    int noteStep = -1, noteRow = -1, noteLen4 = 0, grabOffset = 0;
    bool changed = false, created = false;

    static constexpr float labelW = 62.0f, headerH = 16.0f, rowH = 15.0f, scrollW = 9.0f;
    juce::Rectangle<float> gridArea() const;
    float colW() const;
    int visibleRows() const;
    int rowAtY (float y) const;           // fila del motor (0 = la mas grave), -1 fuera
    float yOfRow (int row) const;
    int stepAtX (float x) const;
    int noteCovering (int step, int row) const;   // paso donde empieza la nota que cubre esa celda, o -1
    int roomUntil (int row, int fromStep, int ignoreStep) const;   // primer paso ocupado en la fila desde fromStep
    juce::Rectangle<float> noteRect (int step, int row, int len4) const;
    int shownColour() const;
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void setTopRow (int);
};

// Franja de la progresion: un casillero por compas. Click = elegir casillero,
// click derecho = vaciarlo, arrastrar = llevar el MIDI a la pista.
class ProgressionStrip : public juce::Component
{
public:
    explicit ProgressionStrip (ChordAdictoProcessor&);
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDrag  (const juce::MouseEvent&) override;
    void mouseUp    (const juce::MouseEvent&) override;

    static juce::File makeExportFile();

private:
    ChordAdictoProcessor& proc;
    bool hover = false, dragging = false;
    juce::Rectangle<float> slotArea() const;
    int slotAt (juce::Point<float>) const;
};

// ============================================================================
class ChordAdictoEditor : public juce::AudioProcessorEditor,
                          private juce::Timer
{
public:
    explicit ChordAdictoEditor (ChordAdictoProcessor&);
    ~ChordAdictoEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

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
    void timerCallback() override;

    ChordAdictoProcessor& proc;
    juce::LookAndFeel_V4 lnf;

    std::map<juce::String, std::unique_ptr<Labeled>> controls;
    std::vector<std::unique_ptr<ChordPad>> pads;
    ProgressionStrip strip;
    ArpStepGrid arpGrid { proc };

    juce::TextButton arpFunctionsBtn { "Funciones" }, arpPresetBtn { "Presets" };
    void showArpPresetMenu();
    void askArpPresetName();
    void saveArpPresetAs (const juce::String& name);
    void updateArpPresetButton();
    juce::ComboBox allColours, allRhythms, allPlacements;   // cambian el color / el ritmo de todos los pads
    juce::Label allColoursLabel;
    void setAll (const char* prefix, int value);
    void syncAllCombo (juce::ComboBox&, const char* prefix);

    juce::TextButton recordBtn { "Grabar" }, clearBtn { "Limpiar" }, saveBtn { "Guardar .mid" };
    juce::Label hint;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> sectionAcorde, sectionVoicing, sectionRitmo, sectionArp, sectionProg;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordAdictoEditor)
};
