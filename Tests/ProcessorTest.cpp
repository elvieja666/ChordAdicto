// Test del procesador: mete MIDI, corre bloques y revisa lo que sale.
#include "../Source/PluginProcessor.h"
using namespace chord;
#include <cstdio>

namespace
{
    struct FakePlayHead : juce::AudioPlayHead
    {
        bool playing = false;
        double ppq = 0.0, bpm = 120.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setBpm (bpm);
            p.setIsPlaying (playing);
            p.setPpqPosition (ppq);
            p.setTimeSignature (TimeSignature { 4, 4 });
            return p;
        }
    };

    struct Ev { juce::int64 t; juce::MidiMessage m; };

    int failures = 0;
    void check (bool ok, const char* what)
    {
        std::printf ("%s  %s\n", ok ? "ok  " : "FALLA", what);
        if (! ok) ++failures;
    }

    void setParam (ChordAdictoProcessor& p, const char* id, float plainValue)
    {
        auto* param = p.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
    }

    // Corre 'blocks' bloques; 'input' se mete en el bloque que corresponda
    std::vector<Ev> run (ChordAdictoProcessor& p, FakePlayHead* ph, std::vector<Ev> input, int blocks, juce::int64& clock)
    {
        constexpr int bs = 512;
        std::vector<Ev> out;
        juce::AudioBuffer<float> buf (0, bs);
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer mb;
            for (auto& e : input)
                if (e.t >= clock && e.t < clock + bs) mb.addEvent (e.m, (int) (e.t - clock));
            p.processBlock (buf, mb);
            for (const auto meta : mb) out.push_back ({ clock + meta.samplePosition, meta.getMessage() });
            clock += bs;
            if (ph && ph->playing) ph->ppq += bs / (48000.0 * 60.0 / ph->bpm);
        }
        return out;
    }

    int countOns (const std::vector<Ev>& ev) { int n = 0; for (auto& e : ev) n += e.m.isNoteOn(); return n; }
    int countOffs (const std::vector<Ev>& ev) { int n = 0; for (auto& e : ev) n += e.m.isNoteOff(); return n; }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    ChordAdictoProcessor p;
    FakePlayHead ph;
    p.setPlayHead (&ph);
    p.prepareToPlay (48000.0, 512);
    juce::int64 clock = 0;

    // 1) Sostenido: C2 (48) en A menor -> Am con bajo, 5 notas
    {
        auto out = run (p, &ph, { { 100, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) },
                                  { 20000, juce::MidiMessage::noteOff (1, 48) } }, 60, clock);
        check (countOns (out) == 5 && countOffs (out) == 5, "Sostenido: 5 notas on y 5 off");
        std::printf ("      notas:");
        for (auto& e : out) if (e.m.isNoteOn()) std::printf (" %s", chord::noteName (e.m.getNoteNumber()).c_str());
        std::printf ("\n");
        bool pcsOk = true;
        for (auto& e : out) if (e.m.isNoteOn()) { int pc = e.m.getNoteNumber() % 12; pcsOk &= (pc == 9 || pc == 0 || pc == 4); }
        check (pcsOk, "Am: solo A, C, E");
        check (out.front().t == 100, "suena en el momento justo");
    }

    // 1b) Voice leading Fijo: ir al segundo acorde y volver suena igual que la primera vez
    {
        auto notesOf = [] (const std::vector<Ev>& ev)
        {
            std::vector<int> n;
            for (auto& e : ev) if (e.m.isNoteOn()) n.push_back (e.m.getNoteNumber());
            std::sort (n.begin(), n.end());
            return n;
        };
        auto play = [&] (int key)
        {
            return notesOf (run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, key, (juce::uint8) 100) },
                                           { clock + 2000, juce::MidiMessage::noteOff (1, key) } }, 6, clock));
        };
        bool same = true;
        for (int second : { 50, 52, 53, 55, 57, 59 })   // D2, E2, F2, G2, A2, B2
        {
            const auto first = play (48);
            play (second);
            same &= play (48) == first;
        }
        check (same, "Fijo: volver al primer acorde suena igual");
    }

    // 2) Otra nota fuera de la octava pasa tal cual; negra de la octava no suena
    {
        auto out = run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, 72, (juce::uint8) 80) },
                                  { clock + 20, juce::MidiMessage::noteOn (1, 49, (juce::uint8) 80) },
                                  { clock + 3000, juce::MidiMessage::noteOff (1, 72) },
                                  { clock + 3000, juce::MidiMessage::noteOff (1, 49) } }, 10, clock);
        check (countOns (out) == 1 && out[0].m.getNoteNumber() == 72, "thru: pasa la 72, la negra 49 no");
    }

    // 3) Strum en el grado I: notas escalonadas 30 ms (1440 muestras)
    {
        setParam (p, "rhy1", chord::Strum);
        const auto t0 = clock + 50;
        auto out = run (p, &ph, { { t0, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) },
                                  { t0 + 48000, juce::MidiMessage::noteOff (1, 48) } }, 120, clock);
        std::vector<juce::int64> times;
        for (auto& e : out) if (e.m.isNoteOn()) times.push_back (e.t - t0);
        bool ok = times.size() == 5;
        for (size_t i = 0; ok && i < times.size(); ++i) ok &= std::llabs (times[i] - (juce::int64) (i * 1440)) <= 1;
        check (ok, "Strum: 5 notas cada 30 ms");
        check (countOffs (out) == 5, "Strum: todas se apagan");
    }

    // 4) Strum soltado antes de terminar: no quedan notas colgadas
    {
        const auto t0 = clock + 50;
        auto out = run (p, &ph, { { t0, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) },
                                  { t0 + 2000, juce::MidiMessage::noteOff (1, 48) } }, 20, clock);
        check (countOns (out) == 2 && countOffs (out) == 2, "Strum cortado: 2 on, 2 off");
    }

    // 5) Stab con el transporte parado: dembow a 120 bpm, 2 segundos = 4 negras = 2 ciclos de 3 golpes
    {
        setParam (p, "rhy1", chord::Stab);
        setParam (p, "pattern", 4);   // Dembow 3-3-2
        const auto t0 = clock + 64;
        auto out = run (p, &ph, { { t0, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) },
                                  { t0 + 96000 - 100, juce::MidiMessage::noteOff (1, 48) } }, 200, clock);
        const int hits = countOns (out) / 5;
        std::printf ("      golpes: %d, primeros tiempos:", hits);
        int shown = 0;
        for (auto& e : out) if (e.m.isNoteOn() && shown++ % 5 == 0) std::printf (" %.2f", (e.t - t0) / 24000.0);
        std::printf ("\n");
        check (hits == 6, "Stab parado: 6 golpes en 4 negras");
        check (countOns (out) == countOffs (out), "Stab parado: on = off");
    }

    // 6) Stab con el proyecto sonando: los golpes caen en la grilla
    {
        ph.playing = true; ph.ppq = 0.3;   // arranca un poco despues del 1
        auto out = run (p, &ph, { { clock + 0, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) } }, 190, clock);   // ~4 negras
        auto rest = run (p, &ph, { { clock + 10, juce::MidiMessage::noteOff (1, 48) } }, 5, clock);
        out.insert (out.end(), rest.begin(), rest.end());
        bool onGrid = true;
        const double startPpq = 0.3;
        juce::int64 firstT = -1;
        for (auto& e : out)
            if (e.m.isNoteOn())
            {
                if (firstT < 0) firstT = e.t;
                const double ppq = startPpq + (e.t - (firstT)) / 24000.0;
                (void) ppq;
            }
        // los golpes deben estar en 0.75, 1.5, 2, 2.75, 3.5 (el de 0 se perdio: tocaste 0.3 despues)
        std::vector<double> got;
        const juce::int64 base = clock - 195 * 512;   // muestra donde ppq = 0.3
        for (auto& e : out) if (e.m.isNoteOn()) got.push_back (0.3 + (e.t - base) / 24000.0);
        std::printf ("      golpes en:");
        for (size_t i = 0; i < got.size(); i += 5) std::printf (" %.3f", got[i]);
        std::printf ("\n");
        const double want[] = { 0.75, 1.5, 2.0, 2.75, 3.5 };
        onGrid = got.size() >= 25;
        for (int i = 0; onGrid && i < 5; ++i) onGrid &= std::abs (got[(size_t) i * 5] - want[i]) < 0.001;
        check (onGrid, "Stab con transporte: en la grilla");
        check (countOns (out) == countOffs (out), "Stab con transporte: on = off");
        ph.playing = false;
    }

    // 7) Grabar + progresion tocada con el proyecto
    {
        setParam (p, "rhy1", chord::Sostenido);
        p.clearProgression();
        p.recording = true;
        // Am, F, C, G  -> teclas C2, A2, E2, B2? no: grados i, VI, III, VII -> C, A, E, B de la octava C2
        std::vector<Ev> in;
        const int keys[] = { 48, 57, 52, 59 };
        for (int i = 0; i < 4; ++i)
        {
            in.push_back ({ clock + 1000 + i * 4000, juce::MidiMessage::noteOn (1, keys[i], (juce::uint8) 100) });
            in.push_back ({ clock + 3000 + i * 4000, juce::MidiMessage::noteOff (1, keys[i]) });
        }
        run (p, &ph, in, 40, clock);
        p.recording = false;
        juce::String names;
        for (int i = 0; i < 4; ++i) names << p.chordNameFor (p.slots[(size_t) i].load()) << " ";
        std::printf ("      progresion: %s\n", names.toRawUTF8());
        check (names == "Am F C G ", "Grabar escribe Am F C G");

        setParam (p, "progPlay", 1.0f);
        ph.playing = true; ph.ppq = 0.0;
        auto out = run (p, &ph, {}, 750, clock);   // 8 s = 16 negras = 4 compases
        ph.playing = false;
        auto tail = run (p, &ph, {}, 2, clock);
        out.insert (out.end(), tail.begin(), tail.end());
        check (countOns (out) == 20, "Progresion: 4 acordes x 5 notas");
        check (countOns (out) == countOffs (out), "Progresion: sin notas colgadas al parar");
        setParam (p, "progPlay", 0.0f);

        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chordadicto_test.mid");
        check (p.exportMidi (f), "Exporta .mid");
        juce::MidiFile mf;
        juce::FileInputStream fin (f);
        check (mf.readFrom (fin) && mf.getNumTracks() == 1, "El .mid se puede leer");
        int ons = 0;
        for (auto* e : *mf.getTrack (0)) ons += e->message.isNoteOn();
        check (ons == 20, ".mid: 20 notas");
    }

    // 8) Pad de la interfaz
    {
        p.uiPress (3);
        auto out = run (p, &ph, {}, 2, clock);
        p.uiRelease (3);
        auto out2 = run (p, &ph, {}, 2, clock);
        std::printf ("      pad: %d on, %d off, %d off2\n", countOns (out), countOffs (out), countOffs (out2));
        check (countOns (out) == 5 && countOffs (out2) == 5, "Pad de la interfaz suena y se apaga");
    }

    // 9) Estado: se guarda y se recupera la progresion
    {
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        ChordAdictoProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = true;
        for (int i = 0; i < 8; ++i) same &= q.slots[(size_t) i].load() == p.slots[(size_t) i].load();
        check (same, "Estado: la progresion se recupera");
    }

    // 11) Arpegio: el grado I en arpegio, celda 4 + escalera (como el ARP 05)
    {
        setParam (p, "rhy1", chord::Arpegio);
        setParam (p, "arpPattern", 3);
        setParam (p, "arpMelody", 2);
        setParam (p, "arpTop", 2);
        setParam (p, "arpReg", 2);
        setParam (p, "arpFill", 0);
        setParam (p, "arpLength", 0);

        // Con el proyecto sonando desde el compas 1: 2 compases = 32 notas, en la grilla
        ph.playing = true; ph.ppq = 0.0;
        const auto base = clock;
        auto out = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) } }, 375, clock);   // 2 compases
        auto rest = run (p, &ph, { { clock + 5, juce::MidiMessage::noteOff (1, 48) } }, 3, clock);
        out.insert (out.end(), rest.begin(), rest.end());
        ph.playing = false;

        std::vector<int> got;
        bool onGrid = true;
        for (auto& e : out)
            if (e.m.isNoteOn())
            {
                got.push_back (e.m.getNoteNumber());
                const double steps = (e.t - base) / 6000.0;   // 1/16 a 120 bpm y 48 kHz = 6000 muestras
                onGrid &= std::abs (steps - std::round (steps)) < 0.002;
            }
        bool sameAsEngine = got.size() >= 32;
        arp::Settings a5; a5.pattern = 3; a5.melody = 2; a5.top = 2; a5.reg = 2;
        for (int i = 0; sameAsEngine && i < 32; ++i)
            sameAsEngine &= got[(size_t) i] == arp::noteAt (9, chord::Menor, 0, a5, i);
        if (! sameAsEngine)
        {
            std::printf ("      got(%d):", (int) got.size());
            for (size_t i = 0; i < std::min<size_t> (got.size(), 34); ++i) std::printf (" %s", chord::noteName (got[i]).c_str());
            std::printf ("\n      want:");
            for (int i = 0; i < 32; ++i) std::printf (" %s", chord::noteName (arp::noteAt (9, chord::Menor, 0, a5, i)).c_str());
            std::printf ("\n");
        }
        check (sameAsEngine, "Arpegio: toca el patron nota por nota");
        check (onGrid, "Arpegio: cada nota en la grilla de semicorcheas");
        check (countOns (out) == countOffs (out), "Arpegio: on = off");

        // Una sola nota a la vez (monofonico)
        int sounding = 0, maxSounding = 0;
        std::stable_sort (out.begin(), out.end(), [] (const Ev& x, const Ev& y)
            { return x.t != y.t ? x.t < y.t : (x.m.isNoteOff() && ! y.m.isNoteOff()); });
        for (auto& e : out) { sounding += e.m.isNoteOn() ? 1 : (e.m.isNoteOff() ? -1 : 0); maxSounding = std::max (maxSounding, sounding); }
        check (maxSounding == 1, "Arpegio: una nota a la vez");

        // Transporte parado: arranca al tocar, se suelta a mitad de paso sin colgarse
        const auto t0 = clock + 77;
        auto o2 = run (p, &ph, { { t0, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) },
                                 { t0 + 6000 * 5 + 2500, juce::MidiMessage::noteOff (1, 48) } }, 80, clock);
        check (countOns (o2) == 6 && countOffs (o2) == 6 && o2.front().t == t0, "Arpegio parado: arranca al tocar y no cuelga");

        // Loop: el transporte vuelve al compas 1 con la tecla apretada
        ph.playing = true; ph.ppq = 0.0;
        auto o3 = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) } }, 100, clock);
        ph.ppq = 0.0;
        auto o4 = run (p, &ph, {}, 100, clock);
        auto o5 = run (p, &ph, { { clock, juce::MidiMessage::noteOff (1, 48) } }, 2, clock);
        ph.playing = false;
        o3.insert (o3.end(), o4.begin(), o4.end()); o3.insert (o3.end(), o5.begin(), o5.end());
        std::printf ("      loop: %d on, %d off\n", countOns (o3), countOffs (o3));
        check (countOns (o3) == countOffs (o3) && countOns (o3) >= 16, "Arpegio con loop: sigue y no cuelga");

        // Con silencios (hueco) y notas cortas
        setParam (p, "arpGap", 1.0f);
        setParam (p, "arpLength", 1.0f);
        ph.playing = true; ph.ppq = 0.0;
        auto o6 = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) } }, 187, clock);   // 1 compas (16 pasos)
        auto o7 = run (p, &ph, { { clock, juce::MidiMessage::noteOff (1, 48) } }, 2, clock);
        ph.playing = false;
        o6.insert (o6.end(), o7.begin(), o7.end());
        std::printf ("      hueco: %d on, %d off\n", countOns (o6), countOffs (o6));
        check (countOns (o6) == 14 && countOns (o6) == countOffs (o6), "Arpegio con hueco: 14 notas por compas");
        setParam (p, "arpGap", 0.0f);
        setParam (p, "arpLength", 0.0f);

        // Exporta la progresion con el arpegio: 4 compases x 16 = 64 notas si todos son arpegio
        for (int d = 1; d <= 7; ++d) setParam (p, ("rhy" + juce::String (d)).toRawUTF8(), chord::Arpegio);
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chordadicto_arp.mid");
        p.exportMidi (f);
        juce::MidiFile mf; juce::FileInputStream fin (f); mf.readFrom (fin);
        int ons = 0; for (auto* e : *mf.getTrack (0)) ons += e->message.isNoteOn();
        check (ons == 64, ".mid con arpegio: 64 notas");
        for (int d = 1; d <= 7; ++d) setParam (p, ("rhy" + juce::String (d)).toRawUTF8(), chord::Sostenido);
    }

    // 12) Arrastrar un pad: un compas de ese acorde
    {
        auto countIn = [] (const juce::File& f, double& lastBeat)
        {
            juce::MidiFile mf; juce::FileInputStream fin (f); mf.readFrom (fin);
            int ons = 0; lastBeat = 0;
            for (auto* e : *mf.getTrack (0))
            {
                ons += e->message.isNoteOn();
                lastBeat = std::max (lastBeat, e->message.getTimeStamp() / 960.0);
            }
            return ons;
        };
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory);
        double last = 0;

        setParam (p, "rhy4", chord::Sostenido);   // iv = Dm
        check (p.exportChordMidi (3, dir.getChildFile ("pad_sost.mid")), "Pad: exporta");
        check (countIn (dir.getChildFile ("pad_sost.mid"), last) == 5 && last <= 4.0, "Pad sostenido: 5 notas en 1 compas");

        setParam (p, "rhy4", chord::Arpegio);
        p.exportChordMidi (3, dir.getChildFile ("pad_arp.mid"));
        check (countIn (dir.getChildFile ("pad_arp.mid"), last) == 16 && last <= 4.0, "Pad arpegio: 16 notas en 1 compas");

        setParam (p, "rhy4", chord::Stab);
        p.exportChordMidi (3, dir.getChildFile ("pad_stab.mid"));
        check (countIn (dir.getChildFile ("pad_stab.mid"), last) > 5 && last <= 4.0, "Pad stab: golpes dentro del compas");
        setParam (p, "rhy4", chord::Sostenido);

        check (! p.exportChordMidi (9, dir.getChildFile ("pad_x.mid")), "Pad invalido: no exporta");
    }

    // 10) Editor se crea sin romperse
    {
        for (int d = 1; d <= 7; ++d) setParam (p, ("chordCol" + juce::String (d)).toRawUTF8(), chord::Septima);
        setParam (p, "chordCol2", chord::Novena);
        check (p.chordNameFor (0) == "Am7" && p.chordNameFor (1) == "Bm7b5(b9)", "Color por pad sin 'Global'");
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        check (ed != nullptr && ed->getWidth() > 0, "Editor");
        auto img = ed->createComponentSnapshot (ed->getLocalBounds());
        juce::PNGImageFormat png;
        juce::FileOutputStream os (juce::File ("/tmp/chordadicto_ui.png"));
        os.setPosition (0); os.truncate();
        png.writeImageToStream (img, os);
    }

    std::printf (failures == 0 ? "\nTODO OK\n" : "\n%d FALLAS\n", failures);
    return failures == 0 ? 0 : 1;
}
