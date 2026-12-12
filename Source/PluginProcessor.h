#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "ChordEngine.h"

// Figuras para el strum sincronizado (separacion entre notas del rasgueo)
constexpr int numStrumDivs = 10;
inline const char* strumDivName (int i)
{
    static const char* n[numStrumDivs] = { "1/128", "1/64T", "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
    return n[juce::jlimit (0, numStrumDivs - 1, i)];
}
inline double strumDivBeats (int i)   // en negras
{
    static const double b[numStrumDivs] = { 1.0 / 32, 1.0 / 24, 1.0 / 16, 1.0 / 12, 1.0 / 8, 1.0 / 6, 1.0 / 4, 1.0 / 3, 1.0 / 2, 1.0 };
    return b[juce::jlimit (0, numStrumDivs - 1, i)];
}

class ChordAdictoProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numDegrees = 7;
    static constexpr int maxNotes   = 8;

    ChordAdictoProcessor();
    ~ChordAdictoProcessor() override;

    // AudioProcessor ---------------------------------------------------------
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Chord Adicto"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 2.0; }   // que el DAW siga procesando un rato despues de la ultima nota

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Para la interfaz --------------------------------------------------------
    juce::AudioProcessorValueTreeState apvts;

    juce::String chordNameFor (int degree) const;
    juce::String romanFor (int degree) const;
    int  colourFor (int degree) const;
    int  rhythmFor (int degree) const;
    int  triggerBaseNote() const;
    static constexpr int triggerKeysBase = 48;   // C2 (como en Logic, C3 = 60): la octava donde se tocan los acordes

    // Pads de la interfaz (se escuchan por el instrumento de la pista)
    void uiPress (int degree);
    void uiRelease (int degree);


    // Voicing por pad: octava (-2..+2) de cada nota del acorde, por funcion (0 Fund, 1 9na, 2 3ra, 3 11na, 4 5ta, 6 7ma)
    int  padOffset (int degree, int role) const;
    // Cada nota es automatica (Voice leading y Abierto la acomodan) o tuya (setPadOffset la fija y lo
    // automatico ya no la mueve). padOffset: donde esta, en octavas respecto de la posicion fundamental.
    bool isManual (int degree, int role) const;
    int  autoOffset (int degree, int role) const;   // donde la dejaria lo automatico
    void setAuto (int degree, int role);             // vuelve a automatica
    void setPadOffset (int degree, int role, int octave);
    void resetPadVoicing (int degree);
    bool padVoicingEdited (int degree) const;
    struct VoicedNote { int note, role; };   // role -1 = el bajo
    std::vector<VoicedNote> padVoicingNotes (int degree) const;
    enum VoicingAction { InvertUp = 0, InvertDown, OpenDrop2, ResetVoicing };
    void padVoicingAction (int degree, int action);
    bool usesFlats() const;
    int  activeChordCount() const;   // acordes vivos (para pruebas)
    juce::String describeChords() const;   // la tonalidad se escribe con bemoles
    std::atomic<int> voicingVersion { 0 };
    // Lo que esta sonando ahora (todas las notas que salen del plugin), para el tecladito de la interfaz
    std::array<std::atomic<uint64_t>, 2> soundingNotes {};
    // "Solo escala" prendido y la nota esta en la escala (para marcarla en el teclado)
    bool scaleLockOn() const { return apvts.getRawParameterValue ("scaleLock")->load() > 0.5f; }
    bool noteInScale (int note) const { return inScale (readSettings(), note); }
    int  keyRoot() const { return (int) apvts.getRawParameterValue ("key")->load(); }   // tonica (0 = C)
    bool isSounding (int note) const
    {
        return note >= 0 && note < 128 && ((soundingNotes[(size_t) (note / 64)].load() >> (note % 64)) & 1u) != 0;
    }
    bool exportChordMidi (int degree, const juce::File&) const;   // un compas de ese acorde, para arrastrar el pad

    // Estado para pintar
    std::atomic<uint32_t> activeDegreeMask { 0 };

    // Arpegiador por pasos (hasta 32). La interfaz edita la grilla; el audio la lee.
    std::atomic<int>       arpDegree { 0 };        // ultimo acorde tocado en arpegio (por defecto, la tonica)
    std::atomic<long long> arpStepNow { -1 };      // paso absoluto que esta sonando (-1 = nada)
    std::atomic<int>       arpGridVersion { 0 };   // cambia cuando se edita la grilla

    // Arp por renglones: cada paso = prendido, nota, octava y largo
    chord::arp::LaneStep getArpStep (int step) const;
    void setArpStep (int step, const chord::arp::LaneStep&);
    chord::arp::Lanes getArpLanes() const;
    void setArpLanes (const chord::arp::Lanes&, int length);   // escribe todos los pasos (y el largo)
    int  arpLength() const;
    void setArpLength (int len);
    void arpApply (int function);                  // duplicar, espejo, rotar, ...

    // Deshacer / rehacer de la grilla del arp (hilo de la interfaz). arpHistoryPoll se llama seguido desde
    // la interfaz: cuando la grilla cambia y se suelta el mouse, el estado anterior queda en el historial.
    void arpHistoryPoll (bool mouseDown);
    void arpHistoryCommit();                       // guarda ya lo pendiente (antes de una funcion, preset, etc.)
    bool arpUndo();
    bool arpRedo();
    bool arpCanUndo() const;
    bool arpCanRedo() const { return ! arpRedoStack.empty(); }
    juce::String arpPatternToText() const;         // para copiar y pegar
    bool arpPatternFromText (const juce::String&);
    int  colourOf (int degree) const { return colourFor (degree); }
    juce::String chordNameAt (int degree) const { return chordNameFor (degree); }

    // Presets del arp (archivos en la carpeta del usuario): grilla, pasos, velocidad y octavas
    static juce::File arpPresetFolder();
    static juce::StringArray arpPresetNames();
    static bool arpPresetExists (const juce::String& name);
    static int  arpPresetColour (const juce::String& name);   // color guardado en el preset, -1 si no tiene
    bool saveArpPreset (const juce::String& name);
    bool loadArpPreset (const juce::String& name);
    static bool deleteArpPreset (const juce::String& name);   // va a la papelera
    juce::String arpPresetName;   // ultimo preset guardado o cargado (hilo de la interfaz)

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    struct ArpSnapshot
    {
        chord::arp::Lanes lanes {};
        int len = 16;
        bool operator== (const ArpSnapshot& o) const { return len == o.len && lanes == o.lanes; }
        bool operator!= (const ArpSnapshot& o) const { return ! (*this == o); }
    };
    ArpSnapshot arpSnapshot() const { return { getArpLanes(), arpLength() }; }
    void arpRestore (const ArpSnapshot& s) { setArpLanes (s.lanes, s.len); arpStable = s; arpHasStable = true; }
    std::vector<ArpSnapshot> arpUndoStack, arpRedoStack;
    ArpSnapshot arpStable;
    bool arpHasStable = false;
    juce::uint32 arpPendingSince = 0;

    struct Settings
    {
        int key = 0, scale = chord::Menor, triggerBase = 48;
        bool scaleLock = false;   // "Solo escala": de lo que pasa tal cual, solo suenan las notas de la escala
        int soundShift = 0;   // semitonos que corre el sonido segun "Octava de acordes"
        bool majorV = false;
        int blackKeys = 0;   // Pentatonica, Bajo del acorde, Acordes prestados, Pasan tal cual, Apagadas
        std::array<int, numDegrees> colour {}, rhythm {}, placement {};   // placement: Normal o Voice leading
        int homeColour = 0;   // color del i (referencia del voice leading)
        std::array<bool, numDegrees> bass {}, open {};   // Bajo y Abierto por acorde
        std::array<int, numDegrees> manual {};        // que notas son tuyas (bit por funcion)
        std::array<int, numDegrees> noteOctaves {};   // octava de cada nota del acorde por pad (empaquetado)
        chord::VoicingSettings voicing;
        double strumMs = 30.0;
        bool strumDown = false;
        chord::arp::Settings arp;
        double arpStepBeats = 0.25;
        int arpSteps = 16, arpOctaves = 1;
        bool arpLatch = false;
    };
    Settings readSettings() const;
    void appendChordBar (juce::MidiMessageSequence&, const Settings&, int degree, int bar, std::vector<int>& prev, int transpose = 0) const;
    std::array<std::atomic<int>, numDegrees> padVoicing, padManual;
    std::vector<int> voiceFor (const Settings&, int degree, std::vector<int>& prev) const;
    static bool inScale (const Settings&, int note);   // para "Solo escala"
    int openRoleFor (const Settings&, int degree) const;   // que nota baja Abierto (-1 ninguna)
    chord::VoiceOffsets totalOffsets (const Settings&, int degree) const;   // Abierto + tus notas
    chord::VoiceOffsets vlOffsets (const Settings&, int degree) const;      // lo que movio el voice leading   // voicing segun el renglon Registro del pad

    // Raw output events: se ordenan y pasan por un contador por nota antes de salir
    struct RawEvent
    {
        int pos;
        int kind;          // 0 = note off, 1 = note on, 2 = otro mensaje
        int channel, note, velocity;
        juce::MidiMessage msg;
    };

    struct ActiveChord
    {
        bool used = false;
        int id = 0, channel = 1, degree = 0, rhythm = 0, velocity = 100, colour = 0, placement = 0;
        int transpose = 0;   // semitonos: la tecla tocada en otra octava sube o baja el acorde
        int numNotes = 0;
        std::array<int, maxNotes> notes {};
        std::array<bool, maxNotes> sounded {};
        std::array<juce::int64, maxNotes> onTime {};   // strum: muestra absoluta de cada nota
        // arpegio: reloj
        double lastFiredPpq = -1.0e9, pressPpq = 0.0, prevPpqEnd = 0.0;
        // arpegio: notas programadas (pueden superponerse: acordes, ligaduras, divisiones)
        struct ArpNote { int note; double onPpq, offPpq; bool started; };
        std::array<ArpNote, 96> arpNotes {};
        int numArpNotes = 0;
        bool latched = false;
        bool releasing = false;          // arp soltado: sigue un ratito por si entra otro acorde
        long long patternOrigin = 0;     // paso (de la grilla) donde arranca el patron: tocar = empezar del paso 1
        double releasePpq = 0.0;         // hasta aca sigue sonando
    };

    struct BlockTiming
    {
        int numSamples = 0;
        double ppqStart = 0.0, samplesPerBeat = 22050.0, barBeats = 4.0;
        bool playing = false;
        double ppqAt (int pos) const { return ppqStart + pos / samplesPerBeat; }
        double ppqEnd() const       { return ppqAt (numSamples); }
        int sampleOf (double ppq) const
        {
            return juce::jlimit (0, juce::jmax (0, numSamples - 1),
                                 (int) std::llround ((ppq - ppqStart) * samplesPerBeat));
        }
    };
    const BlockTiming* curTiming = nullptr;   // tiempo del bloque que se esta procesando
    static constexpr double jumpTolerance = 0.05;    // negras: retroceso minimo para contarlo como salto

    enum { idUiBase = 100000 };

    void pressChord (int id, int channel, int degree, int velocity, int pos, const Settings&, BlockTiming&, bool fromUser,
                     int transpose = 0);
    void pressNotes (int id, int channel, const std::vector<int>& notes, int velocity, int pos);
    std::vector<int> blackKeyNotes (const Settings&, int note) const;
    void releaseChord (int id, int pos, bool force = false);
    void releaseAll (int pos);
    void scheduleStrums (const BlockTiming&);
    void scheduleArps (const Settings&, const BlockTiming&);
    void queueArpStep (ActiveChord&, const Settings&, long long k, double stepStartPpq);
    int  arpHits (const Settings&, int degree, int colour, int placement, const std::vector<int>& chordNotes, long long k, chord::arp::Hit* out, int maxOut) const;
    void arpNotesOff (ActiveChord&, int pos);
    void emitNote (int pos, bool on, int channel, int note, int velocity);
    void updateDegreeMask();

    std::array<ActiveChord, 32> chords;
    // Que se hizo con cada tecla al apretarla (para soltar exactamente eso)
    enum KeyRoute : uint8_t { RouteNone = 0, RouteThru, RouteChord };
    std::array<std::array<uint8_t, 128>, 16> keyRoute {};
    std::array<std::array<uint8_t, 128>, 16> keyThruNote {};   // la nota que salio (con "Solo escala" puede ser otra)
    std::vector<RawEvent> raw;
    std::array<std::array<uint8_t, 128>, 16> noteCount {};
    std::vector<int> previousVoicing;
    std::array<std::atomic<uint32_t>, chord::arp::maxSteps> arpLaneSteps {};
    static uint32_t packStep (const chord::arp::LaneStep&);
    static chord::arp::LaneStep unpackStep (uint32_t);
    void loadLanes (const chord::arp::Lanes&);
    bool latchOn = false;
    juce::int64 sampleCounter = 0;
    double freePpq = 0.0, sampleRateHz = 44100.0;
    std::atomic<double> lastBpm { 120.0 };

    // Pads de la interfaz -> hilo de audio
    juce::AbstractFifo uiFifo { 64 };
    std::array<int, 64> uiEvents {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordAdictoProcessor)
};
