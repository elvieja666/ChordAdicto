#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "ChordEngine.h"

class ChordAdictoProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numDegrees = 7;
    static constexpr int maxSlots   = 8;
    static constexpr int maxNotes   = 8;

    ChordAdictoProcessor();
    ~ChordAdictoProcessor() override = default;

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
    double getTailLengthSeconds() const override { return 0.0; }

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
    int  progressionLength() const;

    // Pads de la interfaz (se escuchan por el instrumento de la pista)
    void uiPress (int degree);
    void uiRelease (int degree);

    // Progresion: un acorde por compas, -1 = vacio
    std::array<std::atomic<int>, maxSlots> slots;
    std::atomic<int>  cursorSlot { 0 };      // casillero donde se escribe el proximo acorde
    std::atomic<bool> recording  { false };  // "Grabar": cada acorde que tocas se escribe en la progresion
    void clearProgression();
    bool exportMidi (const juce::File&) const;
    bool exportChordMidi (int degree, const juce::File&) const;   // un compas de ese acorde, para arrastrar el pad

    // Estado para pintar
    std::atomic<uint32_t> activeDegreeMask { 0 };
    std::atomic<int>      playingSlot { -1 };

    // Grilla de pasos del arpegio
    std::atomic<int>       arpDegree { 0 };        // ultimo acorde tocado en arpegio (por defecto, la tonica)
    std::atomic<long long> arpStepNow { -1 };      // paso que esta sonando (-1 = nada)
    struct ArpCell { int note; int kind; int degree; };   // kind: 0 otra nota, 1 grave, 2 nota de arriba, 3 silencio
                                                           // degree: grado sobre la fundamental (0 = 8va, 1 = 9na, 2 = 3ra, 4 = 5ta ..., 7 = 2da)
    std::array<ArpCell, 16> arpBar (int degree, long long firstStep) const;
    juce::String chordNameAt (int degree) const { return chordNameFor (degree); }
    std::atomic<int>      progressionVersion { 0 };   // cambia cuando se escribe un casillero

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    struct Settings
    {
        int key = 9, scale = chord::Menor, triggerBase = 48;
        bool majorV = false;
        bool thru = true;
        std::array<int, numDegrees> colour {}, rhythm {};
        chord::VoicingSettings voicing;
        double strumMs = 30.0;
        bool strumDown = false;
        int pattern = 0;
        double gate = 0.6, swing = 0.0;
        int progLen = 4;
        bool progPlay = false;
        chord::arp::Settings arp;
    };
    Settings readSettings() const;
    void appendChordBar (juce::MidiMessageSequence&, const Settings&, int degree, int bar, std::vector<int>& prev) const;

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
        int id = 0, channel = 1, degree = 0, rhythm = 0, velocity = 100;
        int numNotes = 0;
        std::array<int, maxNotes> notes {};
        std::array<bool, maxNotes> sounded {};
        std::array<juce::int64, maxNotes> onTime {};   // strum: muestra absoluta de cada nota
        // stab
        bool stabSounding = false;
        double stabOffPpq = 0.0, lastFiredPpq = -1.0e9, pressPpq = 0.0, prevPpqEnd = 0.0;
        // arpegio: una sola nota sonando a la vez
        bool arpSounding = false;
        int arpNote = -1;
        double arpOffPpq = 0.0;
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

    enum { idUiBase = 100000, idProgression = 200000 };

    void pressChord (int id, int channel, int degree, int velocity, int pos, const Settings&, BlockTiming&, bool fromUser);
    void releaseChord (int id, int pos);
    void releaseAll (int pos);
    void scheduleStrums (const BlockTiming&);
    void scheduleStabs (const Settings&, const BlockTiming&);
    void scheduleArps (const Settings&, const BlockTiming&);
    void emitNote (int pos, bool on, int channel, int note, int velocity);
    void updateDegreeMask();

    std::array<ActiveChord, 32> chords;
    std::vector<RawEvent> raw;
    std::array<std::array<uint8_t, 128>, 16> noteCount {};
    std::vector<int> previousVoicing;
    juce::int64 sampleCounter = 0;
    double freePpq = 0.0, sampleRateHz = 44100.0;
    std::atomic<double> lastBpm { 120.0 };
    juce::int64 progressionBar = -1;

    // Pads de la interfaz -> hilo de audio
    juce::AbstractFifo uiFifo { 64 };
    std::array<int, 64> uiEvents {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordAdictoProcessor)
};
