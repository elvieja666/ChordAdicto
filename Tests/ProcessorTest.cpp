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

    // 1c) Renglon Registro: Normal ↑ / ↓ mueven el acorde una octava
    {
        auto play = [&] (int key)
        {
            std::vector<int> n;
            for (auto& e : run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, key, (juce::uint8) 100) },
                                          { clock + 2000, juce::MidiMessage::noteOff (1, key) } }, 6, clock))
                if (e.m.isNoteOn()) n.push_back (e.m.getNoteNumber());
            std::sort (n.begin(), n.end());
            return n;
        };
        const auto normal = play (53);   // iv
        setParam (p, "place4", 1);
        const auto up = play (53);
        setParam (p, "place4", 2);
        const auto down = play (53);
        setParam (p, "place4", 0);
        bool ok = normal.size() == up.size() && normal.size() == down.size();
        for (size_t i = 0; ok && i < normal.size(); ++i) ok &= up[i] == normal[i] + 12 && down[i] == normal[i] - 12;
        check (ok, "Registro por acorde: Normal arriba / abajo");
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

    // 9b) Cada casillero guarda su color, ritmo y registro
    {
        auto midNotes = [&p] ()
        {
            const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chordadicto_slot.mid");
            std::vector<int> v;
            if (! p.exportMidi (f)) return v;
            juce::MidiFile mf; juce::FileInputStream fin (f); mf.readFrom (fin);
            for (auto* e : *mf.getTrack (0)) if (e->message.isNoteOn()) v.push_back (e->message.getNoteNumber());
            return v;
        };
        p.clearProgression();
        setParam (p, "rhy3", chord::Sostenido);
        setParam (p, "chordCol3", chord::Septima);
        setParam (p, "place3", 3);          // Voice leading
        p.setSlot (0, 2);
        const auto vl = midNotes();
        const auto name = p.slotChordName (0);
        std::printf ("      casillero: %s  [%s]\n", name.toRawUTF8(), p.slotDetails (0).toRawUTF8());

        setParam (p, "place3", 5);          // Voice leading ↓
        p.setSlot (0, 2);
        const auto vlDown = midNotes();
        bool octave = vl.size() == vlDown.size() && ! vl.empty();
        for (size_t i = 0; octave && i < vl.size(); ++i) octave = vlDown[i] == vl[i] - 12;
        check (octave, "Voice leading \xe2\x86\x93 = Voice leading una octava abajo");

        // cambiar el pad despues de grabar no cambia el casillero
        setParam (p, "place3", 0); setParam (p, "chordCol3", chord::Triada); setParam (p, "rhy3", chord::Arpegio);
        check (midNotes() == vlDown, "El casillero conserva su info aunque cambies el pad");
        check (p.slotChordName (0) == name, "El casillero conserva su color (nombre)");
        const auto si = p.slotInfo (0);
        check (si.colour == chord::Septima && si.rhythm == chord::Sostenido && si.placement == 5, "slotInfo guarda color, ritmo y registro");

        // estado
        juce::MemoryBlock mb; p.getStateInformation (mb);
        ChordAdictoProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        const auto qi = q.slotInfo (0);
        check (qi.degree == 2 && qi.colour == chord::Septima && qi.placement == 5, "Estado: la info del casillero se recupera");

        // tocado con el proyecto: suenan las mismas notas que en el .mid
        setParam (p, "progLen", 0.0f);
        setParam (p, "progPlay", 1.0f);
        ph.playing = true; ph.ppq = 0.0;
        auto out = run (p, &ph, {}, 150, clock);
        ph.playing = false; run (p, &ph, {}, 2, clock);
        setParam (p, "progPlay", 0.0f);
        std::vector<int> played;
        for (auto& e : out) if (e.m.isNoteOn()) played.push_back (e.m.getNoteNumber());
        std::sort (played.begin(), played.end());
        auto expect = vlDown; std::sort (expect.begin(), expect.end());
        check (played == expect, "Progresion tocada = casillero guardado");
        p.clearProgression();
        setParam (p, "rhy3", chord::Sostenido);
    }

    // 11) Arpegiador por pasos
    {
        auto notesOn = [] (const std::vector<Ev>& ev)
        {
            std::vector<std::pair<juce::int64, int>> v;
            for (auto& e : ev) if (e.m.isNoteOn()) v.push_back ({ e.t, e.m.getNoteNumber() });
            return v;
        };
        auto holdBars = [&] (double bars, int key = 48)
        {
            ph.playing = true; ph.ppq = 0.0;
            const int blocks = (int) std::lround (bars * 96000.0 / 512.0) - 1;
            auto out = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, key, (juce::uint8) 90) } }, blocks, clock);
            auto rest = run (p, &ph, { { clock + 5, juce::MidiMessage::noteOff (1, key) } }, 3, clock);
            out.insert (out.end(), rest.begin(), rest.end());
            ph.playing = false;
            return out;
        };

        setParam (p, "rhy1", chord::Arpegio);
        setParam (p, "arpReg", 2);
        setParam (p, "arpRate", 2);       // 1/16
        setParam (p, "arpOctaves", 1);
        setParam (p, "arpLatch", 0.0f);

        using AS = arp::Step;
        const std::vector<AS> arriba { { true, 0, 4, 0 }, { true, 2, 4, 0 }, { true, 4, 4, 0 }, { true, 7, 4, 0 } };

        // Un patron armado a mano: Fund, 3ra, 5ta, Fund ↑, 5ta ↓ ... en la grilla de semicorcheas
        p.setArpPattern ({ { true, 0, 4, 0 }, { true, 2, 4, 0 }, { true, 4, 4, 0 }, { true, 7, 4, 0 },
                           { true, -3, 4, 0 }, { false, 0, 4, 0 }, { true, 9, 4, 0 }, { true, 11, 4, 0 } });
        check (p.arpLength() == 8, "Patron a mano: 8 pasos");
        {
            const auto base = clock;
            auto out = holdBars (2.0);
            auto ons = notesOn (out);
            arp::Settings play; play.reg = 2; play.commonTones = false;   // renglon Registro: Normal
            std::vector<int> want;
            for (int i = 0; i < 32; ++i)
            {
                const auto st = p.getArpStep (i % 8);
                if (st.on) want.push_back (arp::pitchForTone (9, chord::Menor, 0, play, arp::snapToChord (st.tone, p.colourOf (0)), p.colourOf (0)));
            }
            bool same = ons.size() >= want.size(), onGrid = true;
            for (size_t i = 0; same && i < want.size(); ++i)
            {
                same &= ons[i].second == want[i];
                const double steps = (ons[i].first - base) / 6000.0;
                onGrid &= std::abs (steps - std::round (steps)) < 0.002;
            }
            check (same && ons.size() == 28, "Grilla: nota por nota, con el paso apagado en silencio");
            check (onGrid, "Grilla: cada nota en la grilla de semicorcheas");
            check (countOns (out) == countOffs (out), "Grilla: on = off");
            const int bass = arp::pitchForTone (9, chord::Menor, 0, play, 0);
            check (ons[4].second < bass, "5ta abajo suena debajo del grave");
        }

        // Acorde en cada paso: 5 notas por paso, 16 pasos por compas
        p.setArpPattern ({ { true, 0, 2, arp::ModChord } });
        {
            auto out = holdBars (1.0);
            check (countOns (out) == 16 * 5 && countOns (out) == countOffs (out), "Modificador Acorde: el acorde entero en cada paso");
        }

        // Dividir x3 en el primer paso de "Arriba" (4 pasos): 3 + 1 + 1 + 1 por vuelta, 4 vueltas por compas
        p.setArpPattern (arriba);
        { auto st = p.getArpStep (0); st.mod = arp::ModDiv3; p.setArpStep (0, st); }
        {
            auto out = holdBars (1.0);
            check (countOns (out) == 24 && countOns (out) == countOffs (out), "Modificador Dividir x3");
        }

        // Ligado a 2 pasos: la nota sigue sonando cuando empieza la siguiente (se superponen)
        p.setArpPattern (arriba);
        { auto st = p.getArpStep (0); st.len4 = 8; p.setArpStep (0, st); }
        {
            auto out = holdBars (1.0);
            int sounding = 0, maxSounding = 0;
            std::stable_sort (out.begin(), out.end(), [] (const Ev& x, const Ev& y)
                { return x.t != y.t ? x.t < y.t : (x.m.isNoteOff() && ! y.m.isNoteOff()); });
            for (auto& e : out) { sounding += e.m.isNoteOn() ? 1 : (e.m.isNoteOff() ? -1 : 0); maxSounding = std::max (maxSounding, sounding); }
            check (maxSounding == 2 && countOns (out) == countOffs (out), "Ligado a 2 pasos: se superpone con el siguiente");
        }

        // Octavas 2: la segunda vuelta suena una octava mas arriba
        p.setArpPattern (arriba);
        setParam (p, "arpOctaves", 2);
        {
            auto ons = notesOn (holdBars (1.0));
            check (ons.size() >= 8 && ons[4].second == ons[0].second + 12 && ons[8].second == ons[0].second,
                   "Octavas 2: una vuelta arriba y vuelve");
        }
        setParam (p, "arpOctaves", 1);

        // Transporte parado: arranca al tocar, se suelta a mitad de paso sin colgarse
        {
            const auto t0 = clock + 77;
            auto o2 = run (p, &ph, { { t0, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) },
                                     { t0 + 6000 * 5 + 2500, juce::MidiMessage::noteOff (1, 48) } }, 80, clock);
            check (countOns (o2) == 6 && countOffs (o2) == 6 && o2.front().t == t0, "Arp parado: arranca al tocar y no cuelga");
        }

        // Loop: el transporte vuelve al compas 1 con la tecla apretada
        {
            ph.playing = true; ph.ppq = 0.0;
            auto o3 = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) } }, 100, clock);
            ph.ppq = 0.0;
            auto o4 = run (p, &ph, {}, 100, clock);
            auto o5 = run (p, &ph, { { clock, juce::MidiMessage::noteOff (1, 48) } }, 2, clock);
            ph.playing = false;
            o3.insert (o3.end(), o4.begin(), o4.end()); o3.insert (o3.end(), o5.begin(), o5.end());
            check (countOns (o3) == countOffs (o3) && countOns (o3) >= 16, "Arp con loop: sigue y no cuelga");
        }

        // Latch: suelto la tecla y sigue; al apagar el latch se corta sin notas colgadas
        setParam (p, "arpLatch", 1.0f);
        {
            ph.playing = true; ph.ppq = 0.0;
            auto a1 = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) },
                                     { clock + 3000, juce::MidiMessage::noteOff (1, 48) } }, 94, clock);   // medio compas
            const int during = countOns (a1);
            setParam (p, "arpLatch", 0.0f);
            auto a2 = run (p, &ph, {}, 20, clock);
            ph.playing = false;
            a1.insert (a1.end(), a2.begin(), a2.end());
            check (during >= 7, "Latch: sigue sonando despues de soltar");
            check (countOns (a1) == countOffs (a1) && countOns (a2) == 0, "Latch apagado: se corta sin colgar");
        }

        // Latch + otro acorde: el primero se suelta
        setParam (p, "arpLatch", 1.0f);
        {
            ph.playing = true; ph.ppq = 0.0;
            auto b1 = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) },
                                     { clock + 3000, juce::MidiMessage::noteOff (1, 48) },
                                     { clock + 24000, juce::MidiMessage::noteOn (1, 55, (juce::uint8) 90) },
                                     { clock + 27000, juce::MidiMessage::noteOff (1, 55) } }, 94, clock);
            setParam (p, "arpLatch", 0.0f);
            auto b2 = run (p, &ph, {}, 4, clock);
            ph.playing = false;
            b1.insert (b1.end(), b2.begin(), b2.end());
            check (countOns (b1) == countOffs (b1), "Latch: el acorde nuevo reemplaza al anterior sin colgar");
        }
        setParam (p, "arpLatch", 0.0f);

        // Funciones desde el procesador
        p.setArpPattern (arriba);
        p.arpApply (arp::FnDuplicate);
        check (p.arpLength() == 8, "Funcion Duplicar: 4 -> 8 pasos");

        // Exporta la progresion con el arpegio: Arriba = 16 notas por compas
        p.setArpPattern (arriba);
        for (int d = 1; d <= 7; ++d) setParam (p, ("rhy" + juce::String (d)).toRawUTF8(), chord::Arpegio);
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chordadicto_arp.mid");
        p.exportMidi (f);
        juce::MidiFile mf; juce::FileInputStream fin (f); mf.readFrom (fin);
        int ons = 0; for (auto* e : *mf.getTrack (0)) ons += e->message.isNoteOn();
        check (ons == 64, ".mid con arpegio: 64 notas");
        for (int d = 1; d <= 7; ++d) setParam (p, ("rhy" + juce::String (d)).toRawUTF8(), chord::Sostenido);

        // Estado: la grilla y su largo se guardan
        { auto st = p.getArpStep (2); st.tone = 9; st.mod = arp::ModOctUp; p.setArpStep (2, st); }
        p.setArpLength (5);
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        ChordAdictoProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.arpLength() == 5 && q.getArpStep (2).tone == 9 && q.getArpStep (2).mod == arp::ModOctUp,
               "Estado: la grilla del arp se recupera");
        p.setArpPattern (arriba);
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

    // 11b) Presets del arp: guardar, cargar, borrar
    {
        const juce::String name ("Test preset " + juce::String (juce::Random::getSystemRandom().nextInt (100000)));
        p.setArpPattern ({ { true, 9, 4, 0 }, { true, 0, 2, 0 }, { false, 0, 4, 0 }, { true, -7, 8, 1 }, { true, 2, 4, 0 } });
        setParam (p, "arpRate", 1); setParam (p, "arpOctaves", 3);
        check (p.saveArpPreset (name), "Preset: se guarda");
        check (ChordAdictoProcessor::arpPresetNames().contains (name), "Preset: aparece en la lista");
        std::vector<uint32_t> before;
        for (int i = 0; i < 5; ++i) before.push_back (chord::arp::pack (p.getArpStep (i)));

        p.setArpPattern ({ { true, 0, 4, 0 } });
        setParam (p, "arpRate", 3); setParam (p, "arpOctaves", 1);
        check (p.loadArpPreset (name), "Preset: se carga");
        bool same = p.arpLength() == 5;
        for (int i = 0; same && i < 5; ++i) same = chord::arp::pack (p.getArpStep (i)) == before[(size_t) i];
        check (same, "Preset: vuelve la grilla y el largo");
        check ((int) p.apvts.getRawParameterValue ("arpRate")->load() == 1
               && (int) p.apvts.getRawParameterValue ("arpOctaves")->load() == 3, "Preset: vuelven velocidad y octavas");
        check (p.arpPresetName == name, "Preset: queda como preset actual");
        check (ChordAdictoProcessor::deleteArpPreset (name) && ! ChordAdictoProcessor::arpPresetExists (name), "Preset: se borra");
        check (! p.loadArpPreset ("no existe"), "Preset inexistente: no carga");
        setParam (p, "arpRate", 2); setParam (p, "arpOctaves", 1);
    }

    // 10) Editor se crea sin romperse
    {
        for (int d = 1; d <= 7; ++d) setParam (p, ("chordCol" + juce::String (d)).toRawUTF8(), chord::Septima);
        setParam (p, "chordCol2", chord::Novena);
        check (p.chordNameFor (0) == "Am7" && p.chordNameFor (1) == "Bm7b5(b9)", "Color por pad sin 'Global'");
        p.setArpPattern ({ { true, 0, 4, 0 }, { true, 4, 4, 0 }, { true, 9, 4, 0 }, { true, -3, 4, 0 },
                           { true, 0, 4, 0 }, { true, 4, 4, 0 }, { true, 11, 4, 0 }, { true, 7, 8, 0 },
                           { true, 0, 4, 0 }, { true, 4, 4, 0 }, { true, 9, 4, 0 }, { false, 0, 4, 0 },
                           { true, 0, 4, 0 }, { true, 4, 4, 0 }, { true, 11, 4, 0 }, { true, 7, 4, 0 } });
        { auto st = p.getArpStep (15); st.mod = arp::ModDiv2; p.setArpStep (15, st); }
        { auto st = p.getArpStep (31); st.mod = arp::ModChord; st.len4 = 8; p.setArpStep (31, st); }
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
