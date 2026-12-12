#include <set>
#include <map>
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
    std::vector<Ev> run (ChordAdictoProcessor& p, FakePlayHead* ph, std::vector<Ev> input, int blocks, juce::int64& clock, int bs = 512)
    {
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

// Patron a mano: cada paso = {tono, largo en cuartos de paso} (tono = nota + 7 * octava; largo > 4 = ligado);
// vacio = paso apagado. Si un paso tiene varias, queda la mas aguda.
using Col = std::vector<std::pair<int, int>>;
static void setPattern (ChordAdictoProcessor& p, const std::vector<Col>& cols)
{
    chord::arp::Roll r {};
    for (size_t i = 0; i < cols.size() && i < (size_t) chord::arp::maxSteps; ++i)
        for (auto [tone, len4] : cols[i])
            r[i][(size_t) chord::arp::toneRow (tone)] = (uint8_t) len4;
    p.setArpLanes (chord::arp::lanesFromRoll (r), (int) cols.size());
}

// Deja terminar lo que quedo sonando antes de la prueba siguiente
static void flush (ChordAdictoProcessor& p, FakePlayHead& ph, juce::int64& clock)
{
    ph.playing = false;
    run (p, &ph, {}, 60, clock);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    ChordAdictoProcessor p;
    FakePlayHead ph;
    p.setPlayHead (&ph);
    p.prepareToPlay (48000.0, 512);
    juce::int64 clock = 0;

    // 0) Valores por defecto: C menor, sin Voice leading, sin Abierto, sin Bajo (con un procesador aparte)
    {
        ChordAdictoProcessor q;
        FakePlayHead qh;
        q.setPlayHead (&qh);
        q.prepareToPlay (48000.0, 512);
        juce::int64 qclock = 0;
        bool ok = q.apvts.getRawParameterValue ("key")->load() == 0.0f
               && (int) q.apvts.getRawParameterValue ("scale")->load() == chord::Menor;
        for (int d = 0; d < 7; ++d)
            ok &= q.apvts.getRawParameterValue ("place" + juce::String (d + 1))->load() < 0.5f
               && q.apvts.getRawParameterValue ("open" + juce::String (d + 1))->load() < 0.5f
               && q.apvts.getRawParameterValue ("bass" + juce::String (d + 1))->load() < 0.5f;
        check (ok, "Por defecto: C menor, Voice leading, Abierto y Bajo apagados");
        auto out = run (q, &qh, { { 100, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) },
                                  { 4000, juce::MidiMessage::noteOff (1, 48) } }, 10, qclock);
        std::vector<int> v; for (auto& e : out) if (e.m.isNoteOn()) v.push_back (e.m.getNoteNumber() % 12);
        std::sort (v.begin(), v.end()); v.erase (std::unique (v.begin(), v.end()), v.end());
        check (v == std::vector<int> { 0, 3, 7 }, "Por defecto: C2 toca Cm (C, Eb, G)");
    }
    // el resto de las pruebas estan escritas en A menor con Bajo prendido
    setParam (p, "key", 9);
    for (int d = 1; d <= 7; ++d) setParam (p, ("bass" + juce::String (d)).toRawUTF8(), 1.0f);

    // 1) Sostenido: C3 (60) en A menor -> Am con bajo, 5 notas
    {
        auto out = run (p, &ph, { { 100, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) },
                                  { 20000, juce::MidiMessage::noteOff (1, 48) } }, 60, clock);
        check (countOns (out) == 4 && countOffs (out) == 4, "Sostenido: triada entera (3) + bajo = 4 on y 4 off");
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
        const auto normal = play (53);   // iv (Dm en A menor): bajo D, D F A
        // Voicing por pad: la 3ra (F) una octava arriba, el resto igual; el bajo sigue abajo de todo
        p.setPadOffset (3, 2, 1);
        const auto third = play (53);
        {
            std::vector<int> expect = normal;
            for (auto& n : expect) if (n % 12 == 5 && n != normal.front()) n += 12;
            std::sort (expect.begin(), expect.end());
            check (third == expect && third.front() == normal.front(), "Voicing por pad: la 3ra una octava arriba");
        }
        // la 9na: con el pad en 9na, la 9na una octava abajo queda debajo de la fundamental pero arriba del bajo
        setParam (p, "chordCol4", chord::Novena);
        p.resetPadVoicing (3);
        p.setPadOffset (3, 1, -1);
        {
            const auto v = p.padVoicingNotes (3);
            int nine = -1, root = -1;
            for (auto& n : v) { if (n.role == 1) nine = n.note; if (n.role == 0) root = n.note; }
            check (v.front().role == -1 && nine > v.front().note && nine - root == 2,
                   "Voicing por pad: la 9na una octava abajo queda pegada a la fundamental, el bajo sigue abajo de todo");
            p.setPadOffset (3, 1, -2);
            int nine2 = -1;
            for (auto& n : p.padVoicingNotes (3)) if (n.role == 1) nine2 = n.note;
            check (nine2 == nine - 12 && p.padVoicingNotes (3).front().note < nine2, "Voicing por pad: -2 octavas, el bajo se corre abajo");
        }
        // botones rapidos
        p.resetPadVoicing (3);
        setParam (p, "chordCol4", chord::Triada);
        {
            auto voices = [&] { std::vector<int> v; for (auto& n : p.padVoicingNotes (3)) if (n.role >= 0) v.push_back (n.note); return v; };
            const auto base = voices();
            p.padVoicingAction (3, ChordAdictoProcessor::InvertUp);
            const auto inv = voices();
            check (inv.size() == base.size() && inv.back() == base.front() + 12 && inv.front() == base[1], "Invertir: la mas grave pasa arriba");
            p.padVoicingAction (3, ChordAdictoProcessor::InvertDown);
            check (voices() == base, "Invertir abajo: vuelve");
            p.padVoicingAction (3, ChordAdictoProcessor::OpenDrop2);
            const auto open = voices();
            check (open.front() == base[1] - 12, "Abrir: la segunda desde arriba baja una octava");
            p.padVoicingAction (3, ChordAdictoProcessor::ResetVoicing);
            check (voices() == base && ! p.padVoicingEdited (3), "Reset: vuelve al voicing original");
        }
        check (play (53) == normal, "Registro: Normal / Voice leading sin flechas");
    }

    // 2) Teclado: solo la octava de acordes toca acordes; el resto pasa tal cual
    {
        auto chordAt = [&] (int key)
        {
            auto out = run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, key, (juce::uint8) 80) },
                                      { clock + 3000, juce::MidiMessage::noteOff (1, key) } }, 10, clock);
            std::vector<int> v;
            for (auto& e : out) if (e.m.isNoteOn()) v.push_back (e.m.getNoteNumber());
            std::sort (v.begin(), v.end());
            return v;
        };
        const auto base = chordAt (48);   // los acordes se tocan siempre en C2
        auto shifted = [] (std::vector<int> v, int d) { for (auto& n : v) n += d; return v; };
        check (base.size() >= 3, "Teclado: C2 toca el I");
        (void) shifted;
        check (chordAt (72) == std::vector<int> { 72 } && chordAt (36) == std::vector<int> { 36 } && chordAt (61) == std::vector<int> { 61 } && chordAt (60) == std::vector<int> { 60 },
               "Teclado: fuera de la octava de C2 las notas pasan tal cual");
        // Teclas negras (A menor; se tocan en C2, los acordes suenan en C2)
        check (chordAt (49) == std::vector<int> { 69 }, "Pentatonica: C#2 = A3 (una octava arriba de la de acordes)");
        check (chordAt (51) == std::vector<int> { 72 } && chordAt (54) == std::vector<int> { 74 }
               && chordAt (56) == std::vector<int> { 76 } && chordAt (58) == std::vector<int> { 79 }, "Pentatonica menor: A C D E G");
        setParam (p, "scale", chord::Mayor);
        check (chordAt (51) == std::vector<int> { 71 }, "Pentatonica mayor (A mayor): D# = B");
        setParam (p, "scale", chord::Menor);

        setParam (p, "blackKeys", 1);   // Bajo del acorde: el ultimo tocado
        chordAt (52);                   // E3 = iii (C mayor en A menor)
        check (chordAt (49) == std::vector<int> { 48 } && chordAt (51) == std::vector<int> { 52 }
               && chordAt (54) == std::vector<int> { 55 } && chordAt (56) == std::vector<int> { 59 }
               && chordAt (58) == std::vector<int> { 60 }, "Bajo: C E G B C del III");

        setParam (p, "blackKeys", 2);   // Acordes prestados
        {
            auto pcs = [] (std::vector<int> v) { std::vector<int> o; for (int n : v) o.push_back (n % 12); std::sort (o.begin(), o.end());
                                                 o.erase (std::unique (o.begin(), o.end()), o.end()); return o; };
            check (pcs (chordAt (49)) == std::vector<int> { 2, 5, 10 }, "Prestados en A menor: C# = Bb (bII)");
            check (pcs (chordAt (54)) == std::vector<int> { 4, 8, 11 }, "Prestados en A menor: F# = E (V mayor)");
            check (chordAt (61) == std::vector<int> { 61 }, "Prestados: fuera de la octava de C2 la negra pasa tal cual");
        }

        setParam (p, "blackKeys", 3);
        check (chordAt (49) == std::vector<int> { 49 }, "Negras: Pasan tal cual");
        setParam (p, "blackKeys", 4);
        check (chordAt (49).empty() && chordAt (61) == std::vector<int> { 61 }, "Negras: Apagadas (solo en la octava de C2)");
        setParam (p, "blackKeys", 0);

        // Sesion vieja con "Otras notas pasan" apagado -> Apagadas
        {
            juce::MemoryBlock mb; p.getStateInformation (mb);
            auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
            for (auto* c : xml->getChildIterator()) if (c->getStringAttribute ("id") == "blackKeys") { xml->removeChildElement (c, true); break; }
            auto* t = xml->createNewChildElement ("PARAM"); t->setAttribute ("id", "thru"); t->setAttribute ("value", 0.0);
            juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
            ChordAdictoProcessor q; q.setStateInformation (old.getData(), (int) old.getSize());
            check ((int) q.apvts.getRawParameterValue ("blackKeys")->load() == 4, "Sesion vieja: 'Otras notas pasan' apagado -> Apagadas");
        }
    }

    // 2b) Cada acorde suena con su color entero (+ bajo)
    {
        auto count = [&] (int colour)
        {
            setParam (p, "chordCol1", colour);
            auto out = run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 80) },
                                      { clock + 3000, juce::MidiMessage::noteOff (1, 48) } }, 10, clock);
            return countOns (out);
        };
        check (count (chord::Triada) == 4 && count (chord::Septima) == 5 && count (chord::Novena) == 6 && count (chord::Power) == 3,
               "Color entero: triada 3, 7ma 4, 9na 5, power 2 (+ bajo)");
        setParam (p, "chordCol1", chord::Triada);
    }

    // 2c) Cada nota es automatica o tuya
    {
        auto voices = [&p] (int d) { std::vector<int> v; for (auto& n : p.padVoicingNotes (d)) if (n.role >= 0) v.push_back (n.note); return v; };
        auto pitchOf = [&p] (int d, int role) { for (auto& n : p.padVoicingNotes (d)) if (n.role == role) return n.note; return -1; };
        for (int d = 0; d < 7; ++d) p.resetPadVoicing (d);
        std::array<std::vector<int>, 7> before;
        for (int d = 0; d < 7; ++d) before[(size_t) d] = voices (d);

        for (int d = 1; d <= 7; ++d) setParam (p, ("open" + juce::String (d)).toRawUTF8(), 1.0f);
        bool ok = true, autoOnly = true;
        for (int d = 0; d < 7; ++d)
        {
            const auto& b = before[(size_t) d];
            auto expect = b; expect[expect.size() - 2] -= 12; std::sort (expect.begin(), expect.end());
            ok &= voices (d) == expect;
            int opens = 0;
            for (int role = 0; role < 7; ++role) { opens += p.autoOffset (d, role) == -1; autoOnly &= ! p.isManual (d, role); }
            autoOnly &= opens == 1 && ! p.padVoicingEdited (d);
        }
        check (ok, "Abierto: la segunda desde arriba baja una octava en los 7 pads");
        check (autoOnly, "Abierto: las notas siguen automaticas (se ve en la grilla en -1)");

        // la nota que baja Abierto, si la fijo yo, queda donde la puse y Abierto ya no la mueve
        int openRole = -1;
        for (int role = 0; role < 7; ++role) if (p.autoOffset (4, role) == -1) openRole = role;
        const int normalPitch = [&] { setParam (p, "open5", 0.0f); const int n = pitchOf (4, openRole); setParam (p, "open5", 1.0f); return n; }();
        p.setPadOffset (4, openRole, 1);
        check (p.isManual (4, openRole) && pitchOf (4, openRole) == normalPitch + 12, "Tuya: queda en la octava que elegiste aunque Abierto este prendido");
        const auto mine = voices (4);
        setParam (p, "open5", 0.0f);
        check (pitchOf (4, openRole) == normalPitch + 12, "Tuya: prender o apagar Abierto no la mueve");
        setParam (p, "open5", 1.0f);
        check (voices (4) == mine, "Abierto prendido de nuevo: queda igual");

        // con Voice leading: una nota tuya queda donde la pusiste (respecto de la posicion fundamental)
        setParam (p, "open5", 0.0f);
        p.resetPadVoicing (4);
        bool fixed = true, autoFollows = true;
        for (int role : chord::chordRoles (p.colourOf (4)))
        {
            setParam (p, "place5", 0.0f);
            const int normal = pitchOf (4, role);
            p.setPadOffset (4, role, 1);
            setParam (p, "place5", 1.0f);
            fixed &= pitchOf (4, role) == normal + 12 && p.padOffset (4, role) == 1;
            p.setAuto (4, role);
            autoFollows &= pitchOf (4, role) == normal + 12 * p.autoOffset (4, role) && ! p.isManual (4, role);
        }
        check (fixed, "Tuya con Voice leading: suena donde la pusiste");
        check (autoFollows, "Click derecho: vuelve a automatica (la acomoda el Voice leading)");
        setParam (p, "place5", 0.0f);

        // sesion: las notas tuyas se guardan
        p.setPadOffset (2, 0, -1);
        {
            juce::MemoryBlock mb; p.getStateInformation (mb);
            ChordAdictoProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
            bool same = q.isManual (2, 0) && q.padOffset (2, 0) == -1 && ! q.isManual (2, 2);
            for (int d = 0; d < 7; ++d)
            {
                std::vector<int> v; for (auto& n : q.padVoicingNotes (d)) if (n.role >= 0) v.push_back (n.note);
                same &= v == voices (d);
            }
            check (same, "Sesion: al reabrirla quedan las notas tuyas y las automaticas");
        }

        for (int d = 1; d <= 7; ++d) setParam (p, ("open" + juce::String (d)).toRawUTF8(), 0.0f);
        for (int d = 0; d < 7; ++d) p.resetPadVoicing (d);
        ok = true;
        for (int d = 0; d < 7; ++d) ok &= voices (d) == before[(size_t) d];
        check (ok, "Reset: todo vuelve a automatico");
    }

    // 2c2) Abierto y Bajo por pad: solo cambian ese acorde
    {
        auto voices = [&p] (int d) { std::vector<int> v; for (auto& n : p.padVoicingNotes (d)) v.push_back (n.note); return v; };
        const auto i0 = voices (0), iv0 = voices (3);
        setParam (p, "bass1", 0.0f);
        check (voices (0).size() == i0.size() - 1 && voices (0).front() > i0.front() && voices (3) == iv0,
               "Bajo por pad: sin bajo en el i, el iv sigue igual");
        setParam (p, "bass1", 1.0f);
        setParam (p, "open4", 1.0f);
        check (voices (0) == i0 && voices (3) != iv0, "Abierto por pad: solo cambia el iv");
        setParam (p, "open4", 0.0f);
        check (voices (3) == iv0, "Abierto por pad: al apagarlo vuelve");
    }

    // 2d) El tecladito ve todo lo que suena: acordes y teclas negras (pentatonica)
    {
        setParam (p, "blackKeys", 0);
        run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) },
                       { clock + 20, juce::MidiMessage::noteOn (1, 49, (juce::uint8) 90) } }, 2, clock);
        const auto v = p.padVoicingNotes (0);
        bool all = p.isSounding (69);   // C#2 = A3 de la pentatonica
        for (auto& n : v) all &= p.isSounding (n.note);
        check (all, "Tecladito: suenan el acorde y la nota de la pentatonica");
        run (p, &ph, { { clock + 10, juce::MidiMessage::noteOff (1, 48) }, { clock + 10, juce::MidiMessage::noteOff (1, 49) } }, 2, clock);
        bool none = true;
        for (int n = 0; n < 128; ++n) none &= ! p.isSounding (n);
        check (none, "Tecladito: al soltar no queda nada marcado");
    }

    // 2e) Los acordes se tocan siempre en C3; "Octava de acordes" elige donde suenan (acorde, arp, voicing, negras)
    {
        auto play = [&] (int key)
        {
            auto out = run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, key, (juce::uint8) 80) },
                                      { clock + 3000, juce::MidiMessage::noteOff (1, key) } }, 10, clock);
            std::vector<int> v; for (auto& e : out) if (e.m.isNoteOn()) v.push_back (e.m.getNoteNumber());
            std::sort (v.begin(), v.end()); return v;
        };
        auto shifted = [] (std::vector<int> v, int d) { for (auto& n : v) n += d; return v; };
        check (p.triggerBaseNote() == 48, "Los acordes se tocan en C2 (48)");
        const auto c2 = play (48);
        std::vector<int> prevC2; for (auto& n : p.padVoicingNotes (0)) prevC2.push_back (n.note);
        setParam (p, "trigOct", 2);   // suenan en C3
        check (p.triggerBaseNote() == 48, "Octava de acordes en C3: se siguen tocando en C2");
        const auto c3 = play (48);
        std::vector<int> prevC3; for (auto& n : p.padVoicingNotes (0)) prevC3.push_back (n.note);
        check (! c2.empty() && c3 == shifted (c2, 12), "Octava de acordes en C3: el acorde suena una octava arriba");
        check (prevC3 == shifted (prevC2, 12), "Octava de acordes en C3: el editor de voicing tambien");
        check (play (60) == std::vector<int> { 60 }, "Octava de acordes en C3: C3 del teclado pasa tal cual");
        const auto pentaUp = play (49);
        setParam (p, "trigOct", 1);
        check (pentaUp == shifted (play (49), 12), "Octava de acordes en C3: las negras tambien suben");
        setParam (p, "rhy1", chord::Arpegio);
        const auto a2 = play (48);
        setParam (p, "trigOct", 0);   // C1
        const auto a1 = play (48);
        check (! a2.empty() && a1 == shifted (a2, -12), "Octava de acordes en C1: el arpegio suena una octava abajo (tocando C3)");
        setParam (p, "trigOct", 1);
        setParam (p, "rhy1", chord::Sostenido);
    }

    // 2e2) "Solo escala": la melodia (lo que pasa tal cual) se corre a la escala
    {
        auto play = [&] (int key)
        {
            auto out = run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, key, (juce::uint8) 80) },
                                      { clock + 3000, juce::MidiMessage::noteOff (1, key) } }, 10, clock);
            std::vector<int> on, off;
            for (auto& e : out) (e.m.isNoteOn() ? on : off).push_back (e.m.getNoteNumber());
            return std::make_pair (on, off);
        };
        setParam (p, "scaleLock", 1.0f);   // A menor: A B C D E F G
        bool ok = true;
        for (int key : { 48, 50, 52, 53, 55, 57, 59, 83 })   // C D E F G A B: suenan
        {
            const auto [on, off] = play (key);
            ok &= on == std::vector<int> { key } && off == std::vector<int> { key };
        }
        for (int key : { 49, 51, 54, 56, 58, 82 })           // C# D# F# G# A#: no suenan
        {
            const auto [on, off] = play (key);
            ok &= on.empty() && off.empty();
        }
        check (ok, "Solo escala: en A menor suenan C D E F G A B y no suenan C# D# F# G# A#");
        // en la octava de C2 tampoco hay acordes: notas sueltas de la escala
        {
            bool c3 = true;
            for (int key : { 60, 62, 64, 65, 67, 69, 71 }) { const auto [on, off] = play (key); c3 &= on == std::vector<int> { key } && off == std::vector<int> { key }; }
            for (int key : { 61, 63, 66, 68, 70 })         { const auto [on, off] = play (key); c3 &= on.empty() && off.empty(); }
            check (c3, "Solo escala: en C2 tampoco suenan acordes, solo las notas de la escala sueltas");
        }
        setParam (p, "blackKeys", 3);   // negras de C3 que pasan tal cual: tampoco suenan
        check (play (49).first.empty(), "Solo escala: negra de C3 que pasa tal cual (C#) no suena");
        setParam (p, "blackKeys", 0);
        setParam (p, "majorV", 1.0f);
        check (play (56).first == std::vector<int> { 56 }, "Solo escala con V mayor: la sensible (G#) vale");
        setParam (p, "majorV", 0.0f);
        // cambiar "Solo escala" con la tecla apretada no deja notas colgadas ni sueltas de mas
        {
            setParam (p, "scaleLock", 0.0f);
            auto out = run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, 61, (juce::uint8) 80) } }, 2, clock);
            setParam (p, "scaleLock", 1.0f);
            auto out2 = run (p, &ph, { { clock + 10, juce::MidiMessage::noteOff (1, 61) } }, 2, clock);
            int on = 0, off = 0;
            for (auto& e : out) on += e.m.isNoteOn() && e.m.getNoteNumber() == 61;
            for (auto& e : out2) off += e.m.isNoteOff() && e.m.getNoteNumber() == 61;
            check (on == 1 && off == 1, "Solo escala: prenderlo con la tecla apretada igual suelta la nota que sono");
            setParam (p, "scaleLock", 0.0f);
        }
        check (play (61).first == std::vector<int> { 61 }, "Solo escala apagado: pasa tal cual");
    }

    // 2f) El arp sigue el voicing del pad: la 3ra +1 sube la 3ra del arp; el resto igual
    {
        setParam (p, "rhy1", chord::Arpegio); setParam (p, "arpRate", 2); setParam (p, "arpOctaves", 1);
        setPattern (p, { { { 0, 4 } }, { { 2, 4 } }, { { 4, 4 } }, { { 2, 4 } } });
        auto play = [&]
        {
            ph.playing = true; ph.ppq = 0.0;
            auto out = run (p, &ph, { { clock + 3, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 80) } }, 47, clock);
            auto o2 = run (p, &ph, { { clock + 3, juce::MidiMessage::noteOff (1, 48) } }, 1, clock);
            ph.ppq = 0.0; run (p, &ph, {}, 2, clock); ph.playing = false;
            std::vector<int> v; for (auto& e : out) if (e.m.isNoteOn()) v.push_back (e.m.getNoteNumber());
            return v;
        };
        const auto before = play();
        p.setPadOffset (0, 2, 1);   // la 3ra una octava arriba
        const auto after = play();
        bool ok = before.size() == after.size() && before.size() >= 4;
        for (size_t i = 0; ok && i < before.size(); ++i)
            ok &= after[i] == before[i] + ((i % 4 == 1 || i % 4 == 3) ? 12 : 0);
        check (ok, "Arp: sigue el voicing del pad (solo la 3ra sube)");
        p.resetPadVoicing (0);
        setParam (p, "rhy1", chord::Sostenido);
    }

    flush (p, ph, clock);
    // 2g) La grilla del voicing muestra lo que movio el voice leading (respecto de Normal)
    {
        auto pitches = [&p] (int d)
        {
            std::map<int, int> m;
            for (auto& n : p.padVoicingNotes (d)) if (n.role >= 0) m[n.role] = n.note;
            return m;
        };
        int moved = 0;
        bool consistent = true;
        for (int d = 0; d < 7; ++d)
        {
            p.resetPadVoicing (d);
            setParam (p, ("place" + juce::String (d + 1)).toRawUTF8(), 0);
            const auto normal = pitches (d);
            setParam (p, ("place" + juce::String (d + 1)).toRawUTF8(), 1);
            const auto vl = pitches (d);
            for (auto& [role, note] : vl)
            {
                const int off = p.autoOffset (d, role);
                consistent &= normal.count (role) && note == normal.at (role) + 12 * off;
                moved += off != 0;
            }
            setParam (p, ("place" + juce::String (d + 1)).toRawUTF8(), 0);
        }
        check (consistent && moved > 0, "Voicing: la grilla muestra cuanto movio el voice leading cada nota");
        check (p.autoOffset (3, 0) == 0 && p.autoOffset (3, 4) == 0, "Voicing: en Normal no hay corrimiento");
    }

    // 3) Strum en el grado I: notas escalonadas 30 ms (1440 muestras)
    {
        setParam (p, "rhy1", chord::Strum);
        const auto t0 = clock + 50;
        auto out = run (p, &ph, { { t0, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) },
                                  { t0 + 48000, juce::MidiMessage::noteOff (1, 48) } }, 120, clock);
        std::vector<juce::int64> times;
        for (auto& e : out) if (e.m.isNoteOn()) times.push_back (e.t - t0);
        bool ok = times.size() == 4;
        for (size_t i = 0; ok && i < times.size(); ++i) ok &= std::llabs (times[i] - (juce::int64) (i * 1440)) <= 1;
        check (ok, "Strum: 4 notas cada 30 ms");
        check (countOffs (out) == 4, "Strum: todas se apagan");
    }

    // 4) Strum soltado antes de terminar: no quedan notas colgadas
    {
        const auto t0 = clock + 50;
        auto out = run (p, &ph, { { t0, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100) },
                                  { t0 + 2000, juce::MidiMessage::noteOff (1, 48) } }, 20, clock);
        check (countOns (out) == 2 && countOffs (out) == 2, "Strum cortado: 2 on, 2 off");
    }

    // 8) Pad de la interfaz
    {
        p.uiPress (3);
        auto out = run (p, &ph, {}, 2, clock);
        p.uiRelease (3);
        auto out2 = run (p, &ph, {}, 2, clock);
        std::printf ("      pad: %d on, %d off, %d off2\n", countOns (out), countOffs (out), countOffs (out2));
        check (countOns (out) == 4 && countOffs (out2) == 4, "Pad de la interfaz suena y se apaga");
    }

    // 9c) Sesion vieja (con Stab): Stab -> Sostenido, Arpegio sigue siendo Arpegio
    {
        juce::MemoryBlock mb; p.getStateInformation (mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        xml->removeAttribute ("rhythmVersion");
        for (auto* c : xml->getChildIterator())
        {
            if (c->getStringAttribute ("id") == "rhy1") c->setAttribute ("value", 2);   // viejo Stab
            if (c->getStringAttribute ("id") == "rhy2") c->setAttribute ("value", 3);   // viejo Arpegio
            if (c->getStringAttribute ("id") == "rhy3") c->setAttribute ("value", 1);   // Strum
        }
        juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
        ChordAdictoProcessor q; q.setStateInformation (old.getData(), (int) old.getSize());
        check (q.rhythmFor (0) == chord::Sostenido && q.rhythmFor (1) == chord::Arpegio && q.rhythmFor (2) == chord::Strum,
               "Sesion vieja: Stab -> Sostenido, Arpegio y Strum se mantienen");
        juce::MemoryBlock again; q.getStateInformation (again);
        ChordAdictoProcessor r; r.setStateInformation (again.getData(), (int) again.getSize());
        check (r.rhythmFor (1) == chord::Arpegio, "Sesion nueva: no se convierte dos veces");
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
            const int blocks = (int) std::floor (bars * 96000.0 / 512.0) - 2;   // se suelta antes del final del compas
            auto out = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, key, (juce::uint8) 90) } }, blocks, clock);
            auto rest = run (p, &ph, { { clock + 5, juce::MidiMessage::noteOff (1, key) } }, 1, clock);
            out.insert (out.end(), rest.begin(), rest.end());
            ph.ppq = 0.0;   // el transporte vuelve al principio: lo que seguia sonando despues de soltar se corta
            auto tail = run (p, &ph, {}, 3, clock);
            ph.playing = false;
            out.insert (out.end(), tail.begin(), tail.end());
            return out;
        };

        setParam (p, "rhy1", chord::Arpegio);
        setParam (p, "trigOct", 2);       // una octava arriba (antes: registro Alto)
        setParam (p, "arpRate", 2);       // 1/16
        setParam (p, "arpOctaves", 1);
        setParam (p, "arpLatch", 0.0f);

        const std::vector<Col> arriba { { { 0, 4 } }, { { 2, 4 } }, { { 4, 4 } }, { { 7, 4 } } };

        // Un patron armado a mano: Fund, 3ra, 5ta, Fund ↑, 5ta ↓ ... en la grilla de semicorcheas
        const int handTones[] = { 0, 2, 4, 7, -3, 99, 9, 11 };
        {
            std::vector<Col> cols;
            for (int t : handTones) cols.push_back (t == 99 ? Col {} : Col { { t, 4 } });
            setPattern (p, cols);
        }
        check (p.arpLength() == 8, "Patron a mano: 8 pasos");
        {
            flush (p, ph, clock);
            const auto base = clock;
            auto out = holdBars (2.0);
            auto ons = notesOn (out);
            arp::Settings play; play.reg = 2; play.commonTones = false;   // renglon Registro: Normal
            std::vector<int> want;
            for (int i = 0; i < 32; ++i)
            {
                const int t = handTones[i % 8];
                if (t != 99) want.push_back (arp::pitchForTone (9, chord::Menor, 0, play, arp::toneDegree (t)) + 12 * arp::toneOctave (t));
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

        // Renglon Octava: de dos octavas abajo a dos arriba
        setPattern (p, { { { -14, 2 } }, { { 14, 2 } } });
        {
            auto out = holdBars (1.0);
            auto ons = notesOn (out);
            check (countOns (out) == 16 && countOns (out) == countOffs (out), "Renglones: una nota por paso");
            int lo = 127, hi = 0; for (auto& o : ons) { lo = std::min (lo, o.second); hi = std::max (hi, o.second); }
            check (hi - lo == 48, "Octava: de -2 a +2");
        }

        // El arp va con la escala: todas las notas suenan, tenga o no el color del acorde (Fund, 7ma, 9na, 5ta)
        setPattern (p, { { { 0, 4 } }, { { 6, 4 } }, { { 1, 4 } }, { { 4, 4 } } });
        {
            auto pcs = [] (const std::vector<Ev>& out) { std::vector<int> v; for (auto& e : out) if (e.m.isNoteOn()) v.push_back (e.m.getNoteNumber() % 12); std::sort (v.begin(), v.end()); v.erase (std::unique (v.begin(), v.end()), v.end()); return v; };
            auto out = holdBars (1.0);
            check (countOns (out) == 16, "Triada: suenan las 4 (la 7ma y la 9na tambien)");
            setParam (p, "chordCol1", chord::Novena);
            auto out9 = holdBars (1.0);
            setParam (p, "chordCol1", chord::Sus2);
            auto outS = holdBars (1.0);
            check (pcs (out) == pcs (out9) && pcs (out) == pcs (outS) && pcs (out) == std::vector<int> { 4, 7, 9, 11 },
                   "El arp no depende del color: en A menor, A, G, B y E en Triada, 9na y sus2");
            setParam (p, "chordCol1", chord::Triada);
        }

        // Ligado con pasos apagados en el medio: dura hasta el proximo paso prendido
        setPattern (p, { { { 0, 8 } }, {}, {}, { { 4, 4 } } });
        {
            auto out = holdBars (1.0);
            auto ons = notesOn (out);
            juce::int64 offAt = -1;
            for (auto& e : out) if (e.m.isNoteOff() && e.m.getNoteNumber() == ons[0].second) { offAt = e.t; break; }
            check (offAt > ons[1].first && offAt - ons[1].first < 1000, "Ligado: llega hasta el siguiente paso prendido");
        }

        // Nota estirada a 2 pasos: la nota sigue sonando cuando empieza la siguiente (se superponen)
        { auto a = arriba; a[0] = { { 0, 8 } }; setPattern (p, a); }
        {
            auto out = holdBars (1.0);
            int sounding = 0, maxSounding = 0;
            std::stable_sort (out.begin(), out.end(), [] (const Ev& x, const Ev& y)
                { return x.t != y.t ? x.t < y.t : (x.m.isNoteOff() && ! y.m.isNoteOff()); });
            for (auto& e : out) { sounding += e.m.isNoteOn() ? 1 : (e.m.isNoteOff() ? -1 : 0); maxSounding = std::max (maxSounding, sounding); }
            check (maxSounding == 2 && countOns (out) == countOffs (out), "Ligado a 2 pasos: se superpone con el siguiente");
        }

        // Octavas 2: la segunda vuelta suena una octava mas arriba
        setPattern (p, arriba);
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
                                     { t0 + 6000 * 5 + 2500, juce::MidiMessage::noteOff (1, 48) } }, 110, clock);
            // transporte parado: se corta al soltar (a mitad del paso 6)
            check (countOns (o2) == 6 && countOffs (o2) == 6 && o2.front().t == t0, "Arp parado: arranca al tocar y se corta al soltar");
        }

        // Loop: el transporte vuelve al compas 1 con la tecla apretada
        {
            ph.playing = true; ph.ppq = 0.0;
            auto o3 = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) } }, 100, clock);
            ph.ppq = 0.0;
            auto o4 = run (p, &ph, {}, 100, clock);
            auto o5 = run (p, &ph, { { clock, juce::MidiMessage::noteOff (1, 48) } }, 30, clock);   // incluye la media negra de despues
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
        setPattern (p, arriba);
        p.arpApply (arp::FnDuplicate);
        check (p.arpLength() == 8, "Funcion Duplicar: 4 -> 8 pasos");

        // Arrastrar un pad en Arpegio: Arriba = 16 notas en el compas
        setPattern (p, arriba);
        setParam (p, "rhy1", chord::Arpegio);
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("chordadicto_arp.mid");
        p.exportChordMidi (0, f);
        juce::MidiFile mf; juce::FileInputStream fin (f); mf.readFrom (fin);
        int ons = 0; for (auto* e : *mf.getTrack (0)) ons += e->message.isNoteOn();
        check (ons == 16, "Pad arrastrado con arpegio: 16 notas");
        setParam (p, "rhy1", chord::Sostenido);
        setParam (p, "trigOct", 1);

        // Estado: los pasos y el largo se guardan
        p.setArpStep (2, { true, 2, -2, arp::lenLegato });
        p.setArpLength (5);
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        ChordAdictoProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.arpLength() == 5 && q.getArpLanes() == p.getArpLanes(), "Estado: los renglones del arp se recuperan");

        // Sesion del piano roll: se convierte (queda la nota mas aguda de cada paso)
        {
            auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
            xml->removeAttribute ("arpLanes");
            xml->setAttribute ("arpRoll", "0:0:4,0:9:4,1:-3:8");
            juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
            ChordAdictoProcessor o; o.setStateInformation (old.getData(), (int) old.getSize());
            const auto s0 = o.getArpStep (0), s1 = o.getArpStep (1);
            check (s0.on && s0.note == 2 && s0.octave == 1 && s1.on && s1.note == 4 && s1.octave == -1 && s1.len == arp::lenLegato
                   && ! o.getArpStep (2).on, "Sesion del piano roll: pasa a renglones");
        }

        // Sesion del formato original (un tono por paso): se convierte
        {
            auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
            xml->removeAttribute ("arpLanes");
            juce::StringArray grid;
            for (int i = 0; i < arp::maxSteps; ++i)
                grid.add (juce::String ((juce::int64) ((i < 3 ? 1u : 0u) | ((uint32_t) (9 + 32) << 1) | (4u << 8) | 0x80000000u)));
            xml->setAttribute ("arpGrid", grid.joinIntoString (","));
            juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
            ChordAdictoProcessor o; o.setStateInformation (old.getData(), (int) old.getSize());
            const auto s0 = o.getArpStep (0);
            check (s0.on && s0.note == 2 && s0.octave == 1 && o.getArpStep (2).on && ! o.getArpStep (3).on,
                   "Sesion vieja: la grilla pasa a renglones");
        }
        setPattern (p, arriba);
    }

    // 11c) MIDI grabado: tecla repetida, acordes que se pisan, soltar un poco antes
    {
        setParam (p, "rhy1", chord::Arpegio); setParam (p, "rhy2", chord::Arpegio);
        setParam (p, "arpRate", 2); setParam (p, "arpOctaves", 1); setParam (p, "arpLatch", 0.0f);
        setPattern (p, { { { 0, 4 } }, { { 2, 4 } }, { { 4, 4 } }, { { 7, 4 } } });
        auto play = [&] (std::vector<std::pair<juce::int64, juce::MidiMessage>> in)
        {
            ph.playing = true; ph.ppq = 0.0;
            const auto base = clock;
            std::vector<Ev> evs;
            for (auto& e : in) evs.push_back ({ e.first + base, e.second });
            auto out = run (p, &ph, evs, 420, clock);   // 2 compases y un poco mas
            ph.playing = false;
            std::vector<double> steps;
            for (auto& e : out) if (e.m.isNoteOn()) steps.push_back ((double) (e.t - base) / 6000.0);
            return std::make_pair (out, steps);
        };
        auto has = [] (const std::vector<double>& v, double step) { for (double x : v) if (std::abs (x - step) < 0.01) return true; return false; };
        auto dupes = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); for (size_t i = 1; i < v.size(); ++i) if (v[i] - v[i - 1] < 0.01) return true; return false; };
        const int bar = 96000;
        auto on = [] (int n) { return juce::MidiMessage::noteOn (1, n, (juce::uint8) 90); };
        auto off = [] (int n) { return juce::MidiMessage::noteOff (1, n); };

        {
            auto [out, st] = play ({ { 0, on (48) }, { bar, on (48) }, { bar, off (48) }, { 2 * bar - 10, off (48) } });
            check (has (st, 16) && has (st, 31) && countOns (out) == countOffs (out),
                   "Grabado: tecla repetida (apretar antes que soltar en el mismo instante) suena los dos compases");
        }
        {
            auto [out, st] = play ({ { 0, on (48) }, { bar - 500, on (50) }, { bar + 300, off (48) }, { 2 * bar - 10, off (50) } });
            check (! dupes (st) && has (st, 16) && countOns (out) == countOffs (out), "Grabado: acordes que se pisan, un solo arp (sin notas dobles)");
        }
        {
            auto [out, st] = play ({ { 0, on (48) }, { bar - 9000, off (48) }, { bar, on (50) }, { 2 * bar - 10, off (50) } });
            check (has (st, 14) && ! has (st, 15) && has (st, 16) && ! dupes (st) && countOns (out) == countOffs (out),
                   "Grabado: soltado un poco antes, el arp para ahi y el acorde siguiente arranca en su lugar");
        }
        {
            auto [out, st] = play ({ { 0, on (48) }, { 4 * 6000 + 3000, off (48) } });
            check (has (st, 4) && ! has (st, 5) && countOns (out) == countOffs (out), "Grabado: soltado sin otro acorde, se apaga al soltar");
        }
        setParam (p, "rhy2", chord::Sostenido);
    }

    // 11d) Transporte con pequenas variaciones de posicion (como en Logic): el arp no se corta
    {
        setParam (p, "rhy1", chord::Arpegio); setParam (p, "arpLatch", 0.0f); setParam (p, "arpRate", 2);
        setPattern (p, { { { 0, 4 } }, { { 2, 4 } }, { { 4, 4 } }, { { 7, 4 } } });
        for (double jitter : { 1.0e-5, 1.0e-3 })
        {
            ph.playing = true; ph.ppq = 0.0;
            juce::Random rnd (7);
            std::vector<Ev> all;
            const auto base = clock;
            for (int b = 0; b < 400; ++b)
            {
                std::vector<Ev> evs;
                if (b == 0) evs.push_back ({ clock + 3, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) });
                if (b == 380) evs.push_back ({ clock + 3, juce::MidiMessage::noteOff (1, 48) });
                ph.ppq = (double) (clock - base) / 24000.0 + (rnd.nextDouble() * 2.0 - 1.0) * jitter;
                auto out = run (p, &ph, evs, 1, clock);
                all.insert (all.end(), out.begin(), out.end());
            }
            ph.playing = false;
            auto tail = run (p, &ph, {}, 30, clock);
            all.insert (all.end(), tail.begin(), tail.end());
            int shortNotes = 0, ons = 0;
            std::map<int, juce::int64> onAt;
            for (auto& e : all)
            {
                if (e.m.isNoteOn()) { ++ons; onAt[e.m.getNoteNumber()] = e.t; }
                else if (e.m.isNoteOff() && onAt.count (e.m.getNoteNumber()))
                {
                    if (e.t - onAt[e.m.getNoteNumber()] < 4000 && e.t < base + 380 * 512) ++shortNotes;   // un paso = 6000 muestras (la que corta el soltar no cuenta)
                    onAt.erase (e.m.getNoteNumber());
                }
            }
            check (ons >= 32 && shortNotes == 0 && countOns (all) == countOffs (all),
                   (jitter < 1.0e-4 ? "Transporte con variaciones chicas: el arp no se corta" : "Transporte con variaciones grandes: el arp no se corta"));
        }

        setParam (p, "rhy1", chord::Arpegio);
    }

    // 11e) Soltar: parado se corta en el mismo bloque (el DAW puede no pedir mas bloques); andando, media negra mas
    {
        setParam (p, "rhy1", chord::Arpegio); setParam (p, "arpLatch", 0.0f); setParam (p, "arpRate", 2);
        setPattern (p, { { { 0, 4 } }, { { 2, 4 } }, { { 4, 4 } }, { { 7, 4 } } });
        for (int playing = 0; playing < 2; ++playing)
        {
            ph.playing = playing == 1; ph.ppq = 0.0;
            auto out = run (p, &ph, { { clock + 10, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) } }, 5, clock);
            const auto relT = clock + 7;
            auto rel = run (p, &ph, { { relT, juce::MidiMessage::noteOff (1, 48) } }, 1, clock);   // solo el bloque del soltar
            out.insert (out.end(), rel.begin(), rel.end());
            if (playing == 0)
                check (countOns (out) == countOffs (out), "Soltar con el transporte parado: todo se apaga en el mismo bloque");
            auto more = run (p, &ph, {}, 60, clock);
            out.insert (out.end(), more.begin(), more.end());
            juce::int64 lastOn = -1; for (auto& e : out) if (e.m.isNoteOn()) lastOn = e.t;
            if (playing == 1)
            {
                juce::int64 lastOff = -1; for (auto& e : out) if (e.m.isNoteOff()) lastOff = e.t;
                check (lastOn < relT && lastOff <= relT + 512 && countOns (out) == countOffs (out),
                       "Soltar con el transporte andando: se corta en el momento, igual que parado");
            }
            ph.playing = false; run (p, &ph, {}, 5, clock);
        }
    }

    // 11f) Loop de Logic a mitad de bloque: la primera nota de cada vuelta no se corta
    {
        setParam (p, "rhy1", chord::Arpegio); setParam (p, "arpLatch", 0.0f); setParam (p, "arpRate", 2);
        setPattern (p, { { { 0, 4 } }, { { 2, 4 } }, { { 4, 4 } }, { { 7, 4 } } });
        const juce::int64 L = 192000;   // ciclo de 2 compases
        for (juce::int64 phase : { (juce::int64) 0, (juce::int64) 300, (juce::int64) 100 })
        {
            ph.playing = true;
            std::vector<Ev> all;
            const auto base = clock;
            juce::int64 T = phase;   // posicion en la cancion al principio del bloque (en muestras)
            for (int b = 0; b < 800; ++b)
            {
                std::vector<Ev> evs;
                if (b == 0) evs.push_back ({ clock, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) });
                const auto toEnd = L - T;   // muestras hasta el final del ciclo
                if (toEnd > 0 && toEnd <= 512 && b > 0)
                {
                    evs.push_back ({ clock + toEnd - 1, juce::MidiMessage::noteOff (1, 48) });
                    if (toEnd < 512) evs.push_back ({ clock + toEnd, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) });
                }
                if (toEnd == 512 && b > 0) {}
                ph.ppq = (double) T / 24000.0;
                auto out = run (p, &ph, evs, 1, clock);
                for (auto& e : out) all.push_back (e);
                T += 512;
                if (T >= L) { T -= L; if (T == 0 && b > 0) {} }
                if (T == 0) { /* alineado: el note on llega al principio del bloque */ }
            }
            ph.playing = false; run (p, &ph, { { clock, juce::MidiMessage::noteOff (1, 48) } }, 40, clock);
            std::map<int, juce::int64> onAt;
            int shorts = 0, n = 0;
            for (auto& e : all)
            {
                const auto t = e.t - base;
                if (e.m.isNoteOn()) onAt[e.m.getNoteNumber()] = t;
                else if (e.m.isNoteOff() && onAt.count (e.m.getNoteNumber()))
                {
                    const auto st = onAt[e.m.getNoteNumber()];
                    ++n; if (t - st < 5000) ++shorts;
                    onAt.erase (e.m.getNoteNumber());
                }
            }
            check (shorts == 0 && n >= 32, phase == 0 ? "Loop alineado: ninguna nota cortada"
                                                    : "Loop a mitad de bloque: la primera nota de cada vuelta no se corta");
        }
    }

    // 11f2) Loop de Logic con la posicion "temblando" (Logic informa el ppq con pequenas diferencias):
    //       cada vuelta del loop arranca en el paso 1
    {
        flush (p, ph, clock);
        setParam (p, "rhy1", chord::Arpegio); setParam (p, "arpLatch", 0.0f); setParam (p, "arpRate", 2); setParam (p, "arpOctaves", 1);
        setPattern (p, { { { 0, 4 } }, { { 2, 4 } }, { { 4, 4 } }, { { 7, 4 } } });
        // nota del paso 1 sin loop
        int step1 = -1;
        {
            ph.playing = true; ph.ppq = 0.0;
            auto out = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) } }, 3, clock);
            for (auto& e : out) if (e.m.isNoteOn()) { step1 = e.m.getNoteNumber(); break; }
            run (p, &ph, { { clock, juce::MidiMessage::noteOff (1, 48) } }, 1, clock);
            ph.playing = false; flush (p, ph, clock);
        }
        juce::Random r (7);
        int loops = 0, wrong = 0;
        for (int run_ = 0; run_ < 40; ++run_)
        {
            const juce::int64 L = 48000 * (1 + r.nextInt (2));   // ciclo de 1 o 2 compases
            const int bs = 128 << r.nextInt (3);                 // bloque de 128, 256 o 512
            const double jit = 0.002 + 0.02 * r.nextDouble();
            const bool noteOffEarly = r.nextBool();              // la region: nota hasta el final del loop o un poco antes
            ph.playing = true;
            juce::int64 T = r.nextInt ((int) L / bs) * bs;   // arranca en cualquier lugar del ciclo
            const juce::int64 offAt = noteOffEarly ? L - 3000 : L;   // la nota de la region: de 0 a L (o un poco antes)
            bool held = false;
            juce::int64 wrapAt = -1;
            for (int b = 0; b < 1200; ++b)
            {
                std::vector<Ev> evs;
                for (juce::int64 i = 0; i < bs; ++i)
                {
                    const juce::int64 pos = (T + i) % L;
                    if (held && (pos == offAt % L)) { evs.push_back ({ clock + i, juce::MidiMessage::noteOff (1, 48) }); held = false; }
                    if (pos == 0)
                    {
                        evs.push_back ({ clock + i, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) });
                        held = true;
                        wrapAt = clock + i;
                    }
                }
                ph.ppq = (double) (T % L) / 24000.0 + (r.nextDouble() * 2.0 - 1.0) * jit;
                auto out = run (p, &ph, evs, 1, clock, bs);
                if (wrapAt >= 0)
                    for (auto& e : out)
                        if (e.m.isNoteOn() && e.t >= wrapAt)
                        {
                            ++loops; wrong += e.m.getNoteNumber() != step1 ? 1 : 0;
                            wrapAt = -1; break;
                        }
                T = (T + bs) % L;
            }
            run (p, &ph, { { clock, juce::MidiMessage::noteOff (1, 48) } }, 1, clock, bs);
            ph.playing = false; flush (p, ph, clock);
        }
        if (wrong) std::printf ("      vueltas=%d mal=%d\n", loops, wrong);
        check (loops > 100 && wrong == 0, "Loop con la posicion temblando: cada vuelta arranca en el paso 1");
        flush (p, ph, clock);
        setParam (p, "rhy1", chord::Sostenido);
    }

    // 11g) Con el transporte andando, tocar a mitad de compas arranca del paso 1 (en la grilla)
    {
        flush (p, ph, clock);
        setParam (p, "rhy1", chord::Arpegio); setParam (p, "arpLatch", 0.0f); setParam (p, "arpRate", 2); setParam (p, "arpOctaves", 1);
        setPattern (p, { { { 0, 4 } }, { { 2, 4 } }, { { 4, 4 } }, { { 7, 4 } }, { { 4, 4 } }, { { 2, 4 } } });   // 6 pasos
        auto firstNotes = [&] (double atBeats, juce::int64 lateSamples)
        {
            ph.playing = true; ph.ppq = atBeats;
            const auto base = clock;
            auto out = run (p, &ph, { { clock + lateSamples, juce::MidiMessage::noteOn (1, 48, (juce::uint8) 90) } }, 60, clock);
            auto o2 = run (p, &ph, { { clock, juce::MidiMessage::noteOff (1, 48) } }, 1, clock);
            ph.ppq = 0.0; run (p, &ph, {}, 2, clock); ph.playing = false;
            std::vector<std::pair<double, int>> v;
            for (auto& e : out) if (e.m.isNoteOn()) v.push_back ({ (double) (e.t - base) / 6000.0, e.m.getNoteNumber() });
            return v;
        };
        const auto fromZero = firstNotes (0.0, 0);
        const auto midBar   = firstNotes (2.0 + 0.25 * 3, 0);      // en el paso 11 de la cancion
        const auto between  = firstNotes (2.0, 4000);              // pasados 2/3 de un paso: arranca en el siguiente
        bool same = fromZero.size() >= 4 && midBar.size() >= 4 && between.size() >= 4;
        for (int i = 0; same && i < 4; ++i) same &= midBar[(size_t) i].second == fromZero[(size_t) i].second
                                                  && between[(size_t) i].second == fromZero[(size_t) i].second;
        check (same, "Transporte andando: tocar a mitad de compas arranca del paso 1");
        check (std::abs (between[0].first - 1.0) < 0.01, "Transporte andando: el primer paso cae en la grilla");
        flush (p, ph, clock);
        setParam (p, "rhy1", chord::Sostenido);
    }

    // 11h) Estres: acciones al azar (teclas, pads, cambios de ritmo, latch, color, octava de acordes,
    //      teclas negras, transporte, saltos) y al final no queda ninguna nota colgada
    {
        int totalHang = 0, totalBad = 0, alive = 0;
        for (int seed = 1; seed <= 60; ++seed)
        {
            juce::Random r (seed);
            std::array<std::array<int, 128>, 17> count {};
            int bad = 0;
            auto account = [&] (const std::vector<Ev>& out)
            {
                for (auto& e : out)
                {
                    const int ch = e.m.getChannel(), n = e.m.getNoteNumber();
                    if (e.m.isNoteOn()) ++count[(size_t) ch][(size_t) n];
                    else if (e.m.isNoteOff()) { if (count[(size_t) ch][(size_t) n] > 0) --count[(size_t) ch][(size_t) n]; else ++bad; }
                }
            };
            std::set<int> held, uiHeld;
            ph.playing = false; ph.ppq = 0.0;
            for (int step = 0; step < 300; ++step)
            {
                std::vector<Ev> evs;
                const int action = r.nextInt (24);
                if (action < 6)
                {
                    const int key = 30 + r.nextInt (50);
                    if (! held.count (key)) { evs.push_back ({ clock + r.nextInt (512), juce::MidiMessage::noteOn (1, key, (juce::uint8) 90) }); held.insert (key); }
                }
                else if (action < 11 && ! held.empty())
                {
                    auto it = held.begin(); std::advance (it, r.nextInt ((int) held.size()));
                    evs.push_back ({ clock + r.nextInt (512), juce::MidiMessage::noteOff (1, *it) }); held.erase (it);
                }
                else if (action == 11) { const int d = r.nextInt (7); if (uiHeld.count (d)) { p.uiRelease (d); uiHeld.erase (d); } else { p.uiPress (d); uiHeld.insert (d); } }
                else if (action == 12) setParam (p, ("rhy" + juce::String (1 + r.nextInt (7))).toRawUTF8(), (float) r.nextInt (3));
                else if (action == 13) setParam (p, "arpLatch", (float) r.nextInt (2));
                else if (action == 14) setParam (p, ("chordCol" + juce::String (1 + r.nextInt (7))).toRawUTF8(), (float) r.nextInt (8));
                else if (action == 15) ph.playing = ! ph.playing;
                else if (action == 16) ph.ppq = r.nextDouble() * 8.0;
                else if (action == 17) setParam (p, "blackKeys", (float) r.nextInt (5));
                else if (action == 18) setParam (p, ("place" + juce::String (1 + r.nextInt (7))).toRawUTF8(), (float) r.nextInt (2));
                else if (action == 19) setParam (p, "arpRate", (float) r.nextInt (6));
                else if (action == 20) setParam (p, "trigOct", (float) r.nextInt (4));
                else if (action == 21) setParam (p, ("bass" + juce::String (1 + r.nextInt (7))).toRawUTF8(), (float) r.nextInt (2));
                else if (action == 22) { setParam (p, "scaleLock", (float) r.nextInt (2)); setParam (p, "majorV", (float) r.nextInt (2)); }
                else { setParam (p, ("open" + juce::String (1 + r.nextInt (7))).toRawUTF8(), (float) r.nextInt (2)); }
                account (run (p, &ph, evs, 1 + r.nextInt (6), clock));
            }
            std::vector<Ev> rel;
            for (int k : held) rel.push_back ({ clock + 1, juce::MidiMessage::noteOff (1, k) });
            for (int d : uiHeld) p.uiRelease (d);
            setParam (p, "arpLatch", 0.0f);
            account (run (p, &ph, rel, 1, clock));
            ph.playing = false;
            account (run (p, &ph, {}, 200, clock));
            for (auto& ch : count) for (int c : ch) totalHang += c;
            totalBad += bad;
            alive += p.activeChordCount();
        }
        if (totalHang || totalBad || alive) std::printf ("      colgadas=%d offs de mas=%d acordes vivos=%d\n", totalHang, totalBad, alive);
        check (totalHang == 0 && totalBad == 0 && alive == 0, "Estres (60 corridas al azar): ninguna nota colgada");
        setParam (p, "trigOct", 1); setParam (p, "blackKeys", 0); setParam (p, "scaleLock", 0); setParam (p, "majorV", 0); setParam (p, "arpRate", 2);
        for (int d = 1; d <= 7; ++d)
        {
            setParam (p, ("rhy" + juce::String (d)).toRawUTF8(), 0); setParam (p, ("chordCol" + juce::String (d)).toRawUTF8(), 0);
            setParam (p, ("place" + juce::String (d)).toRawUTF8(), 0); setParam (p, ("bass" + juce::String (d)).toRawUTF8(), 1);
            setParam (p, ("open" + juce::String (d)).toRawUTF8(), 0);
        }
       
        for (int d = 0; d < 7; ++d) p.resetPadVoicing (d);
    }

    // 11h2) Strum sincronizado: la separacion entre notas sigue la figura y el tempo
    {
        flush (p, ph, clock);
        setParam (p, "rhy1", chord::Strum);
        auto gaps = [&] (double bpm) -> std::vector<juce::int64>
        {
            ph.playing = true; ph.bpm = bpm; ph.ppq = 0.0;
            run (p, &ph, {}, 1, clock);   // que el plugin lea el tempo
            auto out = run (p, &ph, { { clock, juce::MidiMessage::noteOn (1, p.triggerBaseNote(), (juce::uint8) 90) } }, 60, clock);
            std::vector<juce::int64> on, d;
            for (auto& e : out) if (e.m.isNoteOn()) on.push_back (e.t);
            for (size_t i = 1; i < on.size(); ++i) d.push_back (on[i] - on[i - 1]);
            run (p, &ph, { { clock, juce::MidiMessage::noteOff (1, p.triggerBaseNote()) } }, 2, clock);
            ph.playing = false; flush (p, ph, clock);
            return d;
        };
        setParam (p, "strumSync", 1.0f);
        setParam (p, "strumDiv", 4);   // 1/32 = 1/8 de negra
        const auto at120 = gaps (120.0), at60 = gaps (60.0);
        bool ok = at120.size() >= 2 && at120.size() == at60.size();
        for (auto g : at120) ok &= std::abs (g - 3000) <= 1;   // 1/8 de negra a 120 BPM y 48 kHz = 3000 muestras
        for (auto g : at60)  ok &= std::abs (g - 6000) <= 1;   // a 60 BPM el doble
        check (ok, "Strum sincronizado: 1/32 son 3000 muestras a 120 BPM y 6000 a 60 BPM");
        setParam (p, "strumSync", 0.0f);
        setParam (p, "strum", 50.0f);
        bool ms = true;
        const auto g60ms = gaps (60.0);
        ms &= g60ms.size() >= 2;
        for (auto g : g60ms) ms &= std::abs (g - 2400) <= 1;   // 50 ms a 48 kHz, sin importar el tempo
        check (ms, "Strum en ms: no depende del tempo");
        ph.bpm = 120.0;
        setParam (p, "strum", 30.0f);
        setParam (p, "rhy1", chord::Sostenido);
    }

    // 11i) Deshacer / rehacer y copiar / pegar el patron del arp
    {
        setPattern (p, { { { 0, 4 } }, { { 2, 4 } }, { { 4, 4 } }, { { 7, 4 } } });
        p.arpHistoryCommit();
        const auto a = p.getArpLanes(); const int aLen = p.arpLength();
        auto st = p.getArpStep (1); st.octave = 1; p.setArpStep (1, st);
        p.arpHistoryCommit();
        const auto b = p.getArpLanes();
        check (p.arpCanUndo() && p.arpUndo() && p.getArpLanes() == a, "Deshacer: vuelve el paso como estaba");
        check (p.arpCanRedo() && p.arpRedo() && p.getArpLanes() == b, "Rehacer: vuelve el cambio");

        p.arpApply (chord::arp::FnDuplicate);
        check (p.arpLength() == 8 && p.arpUndo() && p.arpLength() == aLen && p.getArpLanes() == b, "Deshacer una funcion: vuelve el patron y el largo");
        p.arpRedo(); p.arpUndo();

        // arrastrar con el mouse apretado: todo el gesto es un solo paso para deshacer
        for (int k = 0; k < 4; ++k) { auto s2 = p.getArpStep (k); s2.len = 2; p.setArpStep (k, s2); p.arpHistoryPoll (true); }
        p.arpHistoryPoll (false); juce::Thread::sleep (320); p.arpHistoryPoll (false);
        p.arpUndo();
        check (p.getArpLanes() == b, "Deshacer: un arrastre entero se deshace de una vez");
        check (p.arpCanRedo(), "Rehacer: disponible despues de deshacer");

        // un cambio nuevo despues de deshacer borra lo que se podia rehacer
        auto s3 = p.getArpStep (0); s3.note = 4; p.setArpStep (0, s3); p.arpHistoryCommit();
        check (! p.arpCanRedo(), "Cambio nuevo: ya no hay nada para rehacer");

        // copiar / pegar como texto
        const auto txt = p.arpPatternToText();
        const auto before = p.getArpLanes(); const int beforeLen = p.arpLength();
        p.arpApply (chord::arp::FnClear); p.setArpLength (3); p.arpHistoryCommit();
        check (p.arpPatternFromText (txt) && p.getArpLanes() == before && p.arpLength() == beforeLen, "Pegar: vuelve el patron copiado (con el largo)");
        check (! p.arpPatternFromText ("hola"), "Pegar texto que no es un patron: no hace nada");
        check (p.arpUndo() && p.arpLength() == 3, "Deshacer pegar");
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
        check (countIn (dir.getChildFile ("pad_sost.mid"), last) == 4 && last <= 4.0, "Pad sostenido: 4 notas en 1 compas");

        setParam (p, "rhy4", chord::Arpegio);
        p.exportChordMidi (3, dir.getChildFile ("pad_arp.mid"));
        check (countIn (dir.getChildFile ("pad_arp.mid"), last) == 16 && last <= 4.0, "Pad arpegio: 16 notas en 1 compas");

        setParam (p, "rhy4", chord::Sostenido);

        check (! p.exportChordMidi (9, dir.getChildFile ("pad_x.mid")), "Pad invalido: no exporta");
    }

    // 11b) Presets del arp: guardar, cargar, borrar
    {
        const juce::String name ("Test preset " + juce::String (juce::Random::getSystemRandom().nextInt (100000)));
        setPattern (p, { { { 9, 4 } }, { { 0, 2 }, { 4, 2 } }, {}, { { -7, 8 } }, { { 2, 4 }, { 13, 4 } } });
        setParam (p, "arpRate", 1); setParam (p, "arpOctaves", 3);
        check (p.saveArpPreset (name), "Preset: se guarda");
        check (ChordAdictoProcessor::arpPresetNames().contains (name), "Preset: aparece en la lista");
        const auto before = p.getArpLanes();

        setPattern (p, { { { 0, 4 } } });
        setParam (p, "arpRate", 3); setParam (p, "arpOctaves", 1);
        check (p.loadArpPreset (name), "Preset: se carga");
        check (p.arpLength() == 5 && p.getArpLanes() == before, "Preset: vuelven los pasos y el largo");
        check ((int) p.apvts.getRawParameterValue ("arpRate")->load() == 1
               && (int) p.apvts.getRawParameterValue ("arpOctaves")->load() == 3, "Preset: vuelven velocidad y octavas");
        check (p.arpPresetName == name, "Preset: queda como preset actual");

        // El color: se guarda el del acorde que muestra el piano roll y al cargar se aplica a los 7 pads
        {
            setParam (p, "chordCol1", chord::Septima);
            p.arpDegree = 0;
            const juce::String cname (name + " color");
            p.saveArpPreset (cname);
            check (ChordAdictoProcessor::arpPresetColour (cname) == chord::Septima, "Preset: guarda el color");
            for (int d = 1; d <= 7; ++d) setParam (p, ("chordCol" + juce::String (d)).toRawUTF8(), chord::Triada);
            p.loadArpPreset (cname);
            bool all = true;
            for (int d = 0; d < 7; ++d) all &= p.colourOf (d) == chord::Septima;
            check (all, "Preset: al cargarlo, los 7 pads pasan a su color");
            ChordAdictoProcessor::deleteArpPreset (cname);
            for (int d = 1; d <= 7; ++d) setParam (p, ("chordCol" + juce::String (d)).toRawUTF8(), chord::Triada);
        }
        check (ChordAdictoProcessor::deleteArpPreset (name) && ! ChordAdictoProcessor::arpPresetExists (name), "Preset: se borra");
        check (! p.loadArpPreset ("no existe"), "Preset inexistente: no carga");

        // Preset del formato anterior: se convierte al cargarlo
        {
            const juce::String oldName ("Test viejo " + juce::String (juce::Random::getSystemRandom().nextInt (100000)));
            const auto f = ChordAdictoProcessor::arpPresetFolder().getChildFile (oldName + ".chordarp");
            f.getParentDirectory().createDirectory();
            const uint32_t st = 1u | ((uint32_t) (2 + 32) << 1) | (4u << 8) | 0x80000000u;   // 3ra
            f.replaceWithText ("<ChordAdictoArp version=\"1\" steps=\"2\" rate=\"2\" octaves=\"1\" grid=\""
                               + juce::String ((juce::int64) st) + "," + juce::String ((juce::int64) st) + "\"/>");
            setParam (p, "chordCol3", chord::Add9);
            check (p.loadArpPreset (oldName) && p.arpLength() == 2 && p.getArpStep (1).on && p.getArpStep (1).note == 2,
                   "Preset viejo: se convierte a renglones");
            check (p.colourOf (2) == chord::Add9, "Preset viejo (sin color): no toca los colores");
            setParam (p, "chordCol3", chord::Triada);
            ChordAdictoProcessor::deleteArpPreset (oldName);

            // preset del piano roll
            const juce::String rollName ("Test roll " + juce::String (juce::Random::getSystemRandom().nextInt (100000)));
            const auto rf = ChordAdictoProcessor::arpPresetFolder().getChildFile (rollName + ".chordarp");
            rf.replaceWithText ("<ChordAdictoArp version=\"2\" steps=\"3\" rate=\"2\" octaves=\"1\" roll=\"0:4:4,2:-7:2\"/>");
            check (p.loadArpPreset (rollName) && p.arpLength() == 3 && p.getArpStep (0).note == 4 && ! p.getArpStep (1).on
                   && p.getArpStep (2).octave == -1 && p.getArpStep (2).len == 2, "Preset del piano roll: se convierte a renglones");
            ChordAdictoProcessor::deleteArpPreset (rollName);
        }
        setParam (p, "arpRate", 2); setParam (p, "arpOctaves", 1);
    }

    // 10) Editor se crea sin romperse
    {
        for (int d = 1; d <= 7; ++d) setParam (p, ("chordCol" + juce::String (d)).toRawUTF8(), chord::Septima);
        setParam (p, "chordCol2", chord::Novena);
        check (p.chordNameFor (0) == "Am7" && p.chordNameFor (1) == "Bm7b5(b9)", "Color por pad sin 'Global'");
        setPattern (p, { { { 0, 4 }, { -7, 16 } }, { { 4, 4 } }, { { 9, 4 } }, { { -3, 4 } },
                         { { 0, 4 } }, { { 4, 4 }, { 6, 4 } }, { { 11, 4 } }, { { 7, 8 } },
                         { { 0, 4 } }, { { 4, 4 } }, { { 9, 4 } }, {},
                         { { 0, 2 } }, { { 4, 2 } }, { { 11, 4 }, { 1, 4 } }, { { 7, 4 } } });
        {   // el pad que muestra el voicing, con las tres capas: Voice leading, Abierto y una edicion propia
            const int d = p.arpDegree.load();
            setParam (p, ("place" + juce::String (d + 1)).toRawUTF8(), 1.0f);
            setParam (p, ("open" + juce::String (d + 1)).toRawUTF8(), 1.0f);
            p.setPadOffset (d, 0, 1);
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        check (ed != nullptr && ed->getWidth() > 0, "Editor");
        if (const char* dumpPath = std::getenv ("DUMP_BOUNDS"))   // para dibujar el wireframe con las medidas reales
        {
            juce::String out = "W " + juce::String (ed->getWidth()) + " " + juce::String (ed->getHeight()) + "\n";
            std::function<void (juce::Component&, juce::Point<int>)> walk = [&] (juce::Component& c, juce::Point<int> off)
            {
                for (auto* k : c.getChildren())
                {
                    if (! k->isVisible()) continue;
                    const auto b = k->getBounds() + off;
                    juce::String kind = "comp";
                    if (dynamic_cast<juce::ComboBox*> (k)) kind = "combo";
                    else if (dynamic_cast<juce::Slider*> (k)) kind = "slider";
                    else if (dynamic_cast<juce::ToggleButton*> (k)) kind = "check";
                    else if (dynamic_cast<juce::Button*> (k)) kind = "button";
                    else if (dynamic_cast<juce::Label*> (k)) kind = "label";
                    juce::String txt;
                    if (auto* l = dynamic_cast<juce::Label*> (k)) txt = l->getText();
                    if (auto* bt = dynamic_cast<juce::Button*> (k)) txt = bt->getButtonText();
                    if (auto* cb = dynamic_cast<juce::ComboBox*> (k)) txt = cb->getText();
                    out << kind << " " << b.getX() << " " << b.getY() << " " << b.getWidth() << " " << b.getHeight() << " " << txt.replaceCharacter ('\n', ' ') << "\n";
                    if (kind == "comp") walk (*k, b.getPosition());
                }
            };
            walk (*ed, {});
            juce::File (dumpPath).replaceWithText (out);
        }

        // Ningun control queda tapado: al clickear en el medio de cada combo, le llega el click a ese combo
        {
            ed->setVisible (true);   // (getComponentAt solo busca en lo visible)
            bool free = true; juce::String blocked;
            std::function<void (juce::Component&)> scan = [&] (juce::Component& c)
            {
                for (auto* k : c.getChildren())
                {
                    juce::Component* cb = (dynamic_cast<juce::ComboBox*> (k) != nullptr || dynamic_cast<juce::Button*> (k) != nullptr) ? k : nullptr;
                    if (cb != nullptr && cb->isVisible())
                    {
                        const auto centre = ed->getLocalPoint (cb, cb->getLocalBounds().getCentre());
                        auto* hit = ed->getComponentAt (centre);
                        const bool ok = hit == cb || (hit != nullptr && cb->isParentOf (hit));
                        if (! ok) { free = false; blocked << cb->getName() << cb->getTitle() << " "; }
                    }
                    scan (*k);
                }
            };
            scan (*ed);
            if (! free) std::printf ("      tapados: %s\n", blocked.toRawUTF8());
            check (free, "Ningun combo ni boton queda tapado por otro control");
        }

        // Option + click vuelve cada control a su valor por defecto
        {
            auto altClick = [] (juce::Component& c)
            {
                auto src = juce::Desktop::getInstance().getMainMouseSource();
                const auto pos = c.getLocalBounds().getCentre().toFloat();
                const auto now = juce::Time::getCurrentTime();
                const juce::ModifierKeys mods (juce::ModifierKeys::altModifier | juce::ModifierKeys::leftButtonModifier);
                juce::MouseEvent down (src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, pos, now, 1, false);
                c.mouseDown (down);
                c.mouseUp (down.withNewPosition (pos));
            };
            std::function<void (juce::Component&, std::function<void (juce::Component&)>)> walk =
                [&walk] (juce::Component& c, std::function<void (juce::Component&)> f) { f (c); for (auto* k : c.getChildren()) walk (*k, f); };

            setParam (p, "key", 5);     // F
            setParam (p, "strum", 80);
            const float openBefore = p.apvts.getRawParameterValue ("open1")->load();
            juce::ComboBox* keyBox = nullptr; juce::Slider* strum = nullptr; juce::TextButton* open1 = nullptr;
            walk (*ed, [&] (juce::Component& c)
            {
                if (auto* cb = dynamic_cast<juce::ComboBox*> (&c); cb && cb->getText() == "F" && keyBox == nullptr) keyBox = cb;
                if (auto* sl = dynamic_cast<juce::Slider*> (&c); sl && std::abs (sl->getValue() - 80.0) < 0.01) strum = sl;
                if (auto* tb = dynamic_cast<juce::TextButton*> (&c); tb && tb->getButtonText() == "Abierto" && open1 == nullptr && tb->getToggleState()) open1 = tb;
            });
            bool ok = keyBox != nullptr && strum != nullptr && open1 != nullptr;
            if (ok)
            {
                altClick (*keyBox); altClick (*strum); altClick (*open1);
                const auto def = [&p] (const char* id) { auto* q = p.apvts.getParameter (id); return q->convertFrom0to1 (q->getDefaultValue()); };
                ok = std::abs (p.apvts.getRawParameterValue ("key")->load() - def ("key")) < 0.01f
                  && std::abs (p.apvts.getRawParameterValue ("strum")->load() - def ("strum")) < 0.01f
                  && p.apvts.getRawParameterValue ("open1")->load() < 0.5f && openBefore > 0.5f;
            }
            check (ok, "Option + click: tonalidad, strum y Abierto vuelven a su valor por defecto");
            setParam (p, "key", 9);   // A, como estaba
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds());
        juce::PNGImageFormat png;
        juce::FileOutputStream os (juce::File ("/tmp/chordadicto_ui.png"));
        os.setPosition (0); os.truncate();
        png.writeImageToStream (img, os);
    }

    std::printf (failures == 0 ? "\nTODO OK\n" : "\n%d FALLAS\n", failures);
    return failures == 0 ? 0 : 1;
}
