// Test rapido del motor de acordes (no forma parte del plugin).
// g++ -std=c++17 -I../Source EngineTest.cpp -o engine_test && ./engine_test
#include "ChordEngine.h"
#include <cassert>
#include <cstdio>

using namespace chord;

static void expectName (int key, int scale, int deg, int colour, const char* want)
{
    const auto n = chordName (buildChord (key, scale, deg, colour));
    if (n != want) { std::printf ("FALLA: %s (esperaba %s)\n", n.c_str(), want); std::exit (1); }
}

int main()
{
    // C mayor
    expectName (0, Mayor, 0, Triada, "C");
    expectName (0, Mayor, 1, Triada, "Dm");
    expectName (0, Mayor, 6, Triada, "Bdim");
    expectName (0, Mayor, 0, Septima, "Cmaj7");
    expectName (0, Mayor, 4, Septima, "G7");
    expectName (0, Mayor, 1, Novena, "Dm9");
    expectName (0, Mayor, 6, Septima, "Bm7b5");
    expectName (0, Mayor, 0, Add9, "Cadd9");
    // A menor
    expectName (9, Menor, 0, Triada, "Am");
    expectName (9, Menor, 5, Septima, "Fmaj7");
    expectName (9, Menor, 0, Novena, "Am9");
    // E frigio: i con b9
    expectName (4, Frigia, 0, Septima, "Em7");
    expectName (4, Frigia, 0, Novena, "Em7(b9)");
    expectName (4, Frigia, 1, Triada, "F");
    expectName (2, Dorica, 3, Triada, "G");
    expectName (0, Mayor, 0, Sus4, "Csus4");
    expectName (0, Mayor, 0, Power, "C5");
    assert (romanNumeral (0, Mayor, 6) == "vii\xc2\xb0");
    assert (romanNumeral (9, Menor, 2) == "III");
    // Menor armonica (A): V mayor, III aumentado, vii disminuido
    expectName (9, MenorArmonica, 0, Triada,  "Am");
    expectName (9, MenorArmonica, 2, Triada,  "Caug");
    expectName (9, MenorArmonica, 4, Triada,  "E");
    expectName (9, MenorArmonica, 4, Septima, "E7");
    expectName (9, MenorArmonica, 6, Triada,  "G#dim");
    expectName (9, MenorArmonica, 6, Septima, "G#dim7");
    expectName (9, MenorArmonica, 0, Septima, "Am(maj7)");
    expectName (5, MenorArmonica, 4, Triada,  "C");        // F menor armonica: Fm - Db - C
    expectName (5, MenorArmonica, 5, Triada,  "Db");
    assert (romanNumeral (9, MenorArmonica, 2) == "III+");
    assert (romanNumeral (9, MenorArmonica, 4) == "V");
    // El arp sigue el color: sus2 / sus4 / Power reemplazan la 3ra
    {
        arp::Settings c3; c3.pattern = 0; c3.melody = 0; c3.top = 0; c3.reg = 1;   // Celda 3 con la 3ra arriba
        const int tri  = arp::noteAt (9, Menor, 0, c3, 2, Triada);
        const int sus2 = arp::noteAt (9, Menor, 0, c3, 2, Sus2);
        const int sus4 = arp::noteAt (9, Menor, 0, c3, 2, Sus4);
        const int pow5 = arp::noteAt (9, Menor, 0, c3, 2, Power);
        std::printf ("Arp Am, nota de arriba: triada %s, sus2 %s, sus4 %s, power %s\n",
                     noteName (tri).c_str(), noteName (sus2).c_str(), noteName (sus4).c_str(), noteName (pow5).c_str());
        assert (noteName (tri) == "C4" && noteName (sus2) == "B3" && noteName (sus4) == "D4" && noteName (pow5) == "E4");
        // los pasos que no son la 3ra no cambian
        assert (arp::noteAt (9, Menor, 0, c3, 1, Sus2) == arp::noteAt (9, Menor, 0, c3, 1, Triada));
        // "Sube 1-3-5-8" con sus4: A D E A
        arp::Settings up; up.pattern = 8; up.reg = 1; up.commonTones = false;
        assert (noteName (arp::noteAt (9, Menor, 0, up, 1, Sus4)) == "D3");
        assert (arp::shownDegree (2, Sus2) == 1 && arp::shownDegree (9, Sus4) == 3 && arp::shownDegree (2, Septima) == 2);
    }

    // V mayor en la escala menor comun: solo cambia el V; III y VII quedan
    expectName (9, Menor, 4, Triada, "Em");
    { const auto c = buildChord (9, Menor, 4, Triada, true);  if (chordName (c) != "E")  { std::printf ("FALLA V mayor\n"); return 1; } }
    { const auto c = buildChord (9, Menor, 4, Septima, true); if (chordName (c) != "E7") { std::printf ("FALLA V7\n"); return 1; } }
    { const auto c = buildChord (9, Menor, 2, Triada, true);  if (chordName (c) != "C")  { std::printf ("FALLA III\n"); return 1; } }
    { const auto c = buildChord (9, Menor, 6, Triada, true);  if (chordName (c) != "G")  { std::printf ("FALLA VII\n"); return 1; } }
    { const auto c = buildChord (9, Dorica, 4, Triada, true); if (chordName (c) != "E")  { std::printf ("FALLA V dorica\n"); return 1; } }
    { const auto c = buildChord (9, Mayor, 4, Triada, true);  if (chordName (c) != "E")  { std::printf ("FALLA mayor intacta\n"); return 1; } }   // A mayor: E ya es mayor
    { const auto c = buildChord (4, Frigia, 4, Triada, true); if (chordName (c) != "Bdim") { std::printf ("FALLA frigia intacta\n"); return 1; } }
    assert (romanNumeral (9, Menor, 4, true) == "V");
    {
        // El arp sobre el V con "V mayor" toca G#, no G
        arp::Settings av; av.pattern = 8; av.majorV = true; av.commonTones = false;   // Sube 1-3-5-8
        assert (noteName (arp::noteAt (9, Menor, 4, av, 1)).rfind ("G#", 0) == 0);
        av.majorV = false;
        assert (noteName (arp::noteAt (9, Menor, 4, av, 1)).rfind ("G", 0) == 0 && noteName (arp::noteAt (9, Menor, 4, av, 1))[1] != '#');
    }

    // add11
    expectName (9, Menor, 5, Add11, "Fadd#11");            // VI(add11) en A menor: F lidio -> #11
    expectName (9, Menor, 0, Add11, "Am(add11)");
    expectName (0, Mayor, 4, Add11, "Gadd11");

    // Sostenidos o bemoles segun la tonalidad
    expectName (4, Mayor, 2, Triada, "G#m");     // E mayor
    expectName (9, Mayor, 6, Triada, "G#dim");   // A mayor
    expectName (5, Mayor, 3, Triada, "Bb");      // F mayor
    expectName (0, Menor, 2, Triada, "Eb");      // C menor
    expectName (2, Frigia, 1, Triada, "Eb");     // D frigio

    // Voicings: progresion Am F C G en A menor con voice leading libre
    VoicingSettings s;   // 4 voces, centro 60, bajo
    s.leading = LeadFree;
    std::vector<int> prev;
    int degs[] = { 0, 5, 2, 6, 0 };
    for (int d : degs)
    {
        const auto c = buildChord (9, Menor, d, Triada);
        const auto v = voice (c, s, prev);
        std::printf ("%-6s", chordName (c).c_str());
        for (int n : v) std::printf (" %s", noteName (n).c_str());
        std::printf ("\n");
        assert ((int) v.size() == 5);
        for (size_t i = 1; i < v.size(); ++i) assert (v[i] > v[i - 1] || v[i] == v[i - 1]);
        assert (std::abs (meanOf (prev) - 60) <= 7.5);
        assert (v.front() % 12 == c.rootPc);    // bajo = fundamental
    }

    // Modo Fijo: un acorde suena siempre igual, sin importar de donde venga
    for (int key = 0; key < 12; ++key)
        for (int sc = 0; sc < numScales; ++sc)
            for (int col : { (int) Triada, (int) Septima, (int) Novena })
            {
                VoicingSettings fs;
                fs.leading = LeadFixed;
                const auto home = buildChord (key, sc, 0, col);
                std::vector<int> first[7];
                std::vector<int> prev;
                for (int d = 0; d < 7; ++d) first[d] = voice (buildChord (key, sc, d, col), fs, prev, &home);
                for (int a = 0; a < 7; ++a)
                    for (int b = 0; b < 7; ++b)
                    {
                        voice (buildChord (key, sc, b, col), fs, prev, &home);
                        assert (voice (buildChord (key, sc, a, col), fs, prev, &home) == first[a]);
                    }
                // y los acordes quedan cerca entre si (voces de arriba)
                for (int a = 0; a < 7; ++a)
                {
                    std::vector<int> va (first[a].begin() + 1, first[a].end()), vh (first[0].begin() + 1, first[0].end());
                    assert (motion (va, vh) <= 24.0);
                }
            }

    // Voice leading apagado: del i al VII siempre suben (sin saltar de octava a mitad de camino)
    for (int key = 0; key < 12; ++key)
        for (int sc = 0; sc < numScales; ++sc)
            for (int col : { (int) Triada, (int) Septima, (int) Novena })
            {
                VoicingSettings os; os.leading = LeadOff;
                const auto home = buildChord (key, sc, 0, col);
                double lastMean = -1;
                for (int d = 0; d < 7; ++d)
                {
                    std::vector<int> prev;
                    const auto v = voice (buildChord (key, sc, d, col), os, prev, &home);
                    const double m = v.front();                   // el bajo (la fundamental)
                    if (! (m > lastMean)) { std::printf ("FALLA off: key %d escala %d color %d grado %d\n", key, sc, col, d); return 1; }
                    if (d == 0) assert (std::abs (meanOf (prev) - 60.0) <= 6.5);   // el i centrado en el registro
                    {
                        const auto c = buildChord (key, sc, d, col);
                        assert (v.front() % 12 == c.rootPc && v.front() < prev.front());   // bajo = fundamental, debajo de las voces
                    }
                    lastMean = m;
                }
            }

    // Arp: la fundamental sube en orden del i al VII; con "ajustar al registro" queda cerca del i
    for (int key = 0; key < 12; ++key)
        for (int sc = 0; sc < numScales; ++sc)
        {
            arp::Settings as;
            int last = -1;
            for (int d = 0; d < 7; ++d)
            {
                const int b = arp::pitchForTone (key, sc, d, as, 0);
                assert (b > last);
                last = b;
            }
            as.fold = true;
            const int tonic = arp::pitchForTone (key, sc, 0, as, 0);
            for (int d = 0; d < 7; ++d)
                assert (std::abs (arp::pitchForTone (key, sc, d, as, 0) - tonic) <= 6);
        }

    // Apagado + ajustar al registro: como antes, el iv de A menor baja una octava
    {
        VoicingSettings fs; fs.leading = LeadOff; fs.fold = true;
        const auto home = buildChord (9, Menor, 0, Triada);
        std::vector<int> p1, p2;
        voice (buildChord (9, Menor, 2, Triada), fs, p1, &home);   // C
        voice (buildChord (9, Menor, 3, Triada), fs, p2, &home);   // Dm
        assert (p2.front() < p1.front());
        for (int d = 0; d < 7; ++d)
        {
            std::vector<int> pv;
            voice (buildChord (9, Menor, d, Triada), fs, pv, &home);
            assert (std::abs (meanOf (pv) - 60.0) <= 7.0);   // todos cerca del registro
        }
    }

    // Bajo: siempre en la misma franja (no salta de octava)
    for (int mode : { (int) LeadFixed, (int) LeadFree })
    {
        VoicingSettings bs; bs.leading = mode;
        std::vector<int> prev;
        const auto home = buildChord (9, Menor, 0, Triada);
        int lo = 127, hi = 0;
        for (int d : { 0, 3, 4, 0, 5, 2, 6, 0 })
        {
            const auto v = voice (buildChord (9, Menor, d, Triada), bs, prev, &home);
            lo = std::min (lo, v.front()); hi = std::max (hi, v.front());
        }
        assert (hi - lo <= 11);
    }

    // Todas las combinaciones producen notas validas
    for (int key = 0; key < 12; ++key)
        for (int sc = 0; sc < numScales; ++sc)
            for (int d = 0; d < 7; ++d)
                for (int col = 0; col < numColours; ++col)
                    for (int voices = 3; voices <= 5; ++voices)
                        for (int open = 0; open < 2; ++open)
                            for (int bass = 0; bass < 2; ++bass)
                                for (int centre : { 36, 60, 84 })
                                {
                                    VoicingSettings vs { voices, centre, open == 1, bass == 1, (key + d) % 3 };
                                    std::vector<int> pv { 60, 64, 67 };
                                    const auto c = buildChord (key, sc, d, col);
                                    const auto home = buildChord (key, sc, 0, col);
                                    const auto v = voice (c, vs, pv, &home);
                                    assert ((int) v.size() == voices + (bass ? 1 : 0));
                                    for (int n : v) assert (n >= 0 && n <= 127);
                                    (void) chordName (c);
                                }

    // Arpegio: reproduce los arps de referencia (C menor)
    {
        auto seq = [] (arp::Settings as, int degree, int fromStep, int count)
        {
            std::string out;
            for (int i = 0; i < count; ++i)
            {
                const int n = arp::noteAt (0, Menor, degree, as, fromStep + i);
                out += (n < 0 ? std::string ("--") : noteName (n)) + " ";
            }
            return out;
        };
        auto expectSeq = [] (const std::string& got, const char* want, const char* what)
        {
            if (got != want) { std::printf ("FALLA %s:\n  %s\n  %s\n", what, got.c_str(), want); std::exit (1); }
        };

        // ARP 05: celda 4 (B-5-8-A), melodia en escalera desde la 9na, fundamental en C3
        arp::Settings a5; a5.pattern = 3; a5.melody = 2; a5.top = 2; a5.reg = 2;
        expectSeq (seq (a5, 0, 0, 32),
                   "C3 G3 C4 D4 C3 G3 C4 D4 C3 G3 C4 D4 C3 G3 C4 D#4 "
                   "C3 G3 C4 F4 C3 G3 C4 G4 C3 G3 C4 D#4 C3 G3 C4 F4 ", "ARP 05");

        // ARP 01: celda 3 (B-5-A), notas vecinas desde la 5ta, fundamental en C2
        arp::Settings a1; a1.pattern = 0; a1.melody = 1; a1.top = 1; a1.reg = 1;
        expectSeq (seq (a1, 0, 0, 15),
                   "C2 G2 G3 C2 G2 G#3 C2 G2 G3 C2 G2 A#3 C2 G2 G3 ", "ARP 01");

        // Celda corrida: cruza la barra de compas (el compas 2 arranca en otra nota de la celda)
        arp::Settings ac; ac.pattern = 1; ac.melody = 0;
        assert (arp::roleAt (ac, 16).role == 4);   // 16 % 3 = 1 -> la 5ta

        // Silencios y remate
        arp::Settings ag; ag.gap = true; ag.fillEvery = 1;
        assert (arp::noteAt (0, Menor, 0, ag, 4) < 0 && arp::noteAt (0, Menor, 0, ag, 12) < 0);
        assert (arp::roleAt (ag, 14).isTop && arp::roleAt (ag, 15).melodic == -1);

        // Todo combinado: notas validas, y con notas comunes nunca por debajo del grave
        for (int pat = 0; pat < (int) arp::patterns().size(); ++pat)
            for (int key = 0; key < 12; ++key)
                for (int sc = 0; sc < numScales; ++sc)
                    for (int d = 0; d < 7; ++d)
                        for (int reg = 0; reg < 3; ++reg)
                            for (int ct = 0; ct < 2; ++ct)
                            {
                                arp::Settings x; x.pattern = pat; x.reg = reg; x.commonTones = ct == 1;
                                x.melody = (key + d) % 4; x.top = (sc + d) % 4; x.fillEvery = d % 3;
                                const int bass = arp::degreeBass (key, sc, d, x);
                                for (int st = 0; st < 64; ++st)
                                {
                                    const int n = arp::noteAt (key, sc, d, x, st);
                                    assert (n >= -1 && n <= 127);
                                    if (n >= 0) assert (n >= bass);
                                    if (n >= 0) assert (n - bass <= 36);
                                }
                            }

        // Notas comunes: la nota de arriba del IV queda cerca de la del i (no salta con la fundamental)
        arp::Settings cn; cn.pattern = 0; cn.melody = 0; cn.top = 1;
        const int topI  = arp::noteAt (9, Menor, 0, cn, 2);
        const int topIV = arp::noteAt (9, Menor, 3, cn, 2);
        assert (std::abs (topI - topIV) <= 6);
        std::printf ("Arp A menor i -> iv (notas comunes): %s -> %s\n", noteName (topI).c_str(), noteName (topIV).c_str());
    }

    // ---- Arpegiador por pasos ----
    {
        using namespace arp;
        std::array<arp::Step, maxSteps> g {};

        // Grilla por defecto: 16 pasos en la fundamental
        assert (defaultGrid (g) == 16 && g[0].on && g[0].tone == 0 && g[15].on && ! g[16].on);

        auto arriba = [&g]
        {
            for (auto& st : g) st = arp::Step { false, 0, 4, ModNone };
            const int t[] = { 0, 2, 4, 7 };
            for (int i = 0; i < 4; ++i) g[(size_t) i] = arp::Step { true, t[i], 4, ModNone };
        };

        // Funciones
        arriba();                                      // 0 2 4 7
        assert (apply (FnDuplicate, g, 4) == 8 && g[4].tone == 0 && g[7].tone == 7);
        arriba();
        assert (apply (FnMirror, g, 4) == 8 && g[4].tone == 7 && g[7].tone == 0);
        arriba();
        apply (FnRotateLeft, g, 4);  assert (g[0].tone == 2 && g[3].tone == 0);
        apply (FnRotateRight, g, 4); assert (g[0].tone == 0 && g[3].tone == 7);
        apply (FnReverse, g, 4);     assert (g[0].tone == 7 && g[3].tone == 0);
        apply (FnAllShort, g, 4);    assert (g[2].len4 == 2);
        { int sum = 0; apply (FnShuffle, g, 4, 7); for (int i = 0; i < 4; ++i) sum += g[(size_t) i].tone; assert (sum == 13); }
        assert (apply (FnInit, g, 4) == 16 && g[3].tone == 0);

        // Empaquetado
        arp::Step x { true, 23, 9, ModDiv3 };
        const arp::Step y = unpack (pack (x));
        assert (y.on && y.tone == 23 && y.len4 == 9 && y.mod == ModDiv3);

        // Lo que suena en un paso
        Hit h[8];
        const std::vector<int> chordNotes { 45, 52, 57, 60, 64 };
        assert (hitsFor ({ true, 2, 4, ModNone }, 60, chordNotes, 0.25, h, 8) == 1 && h[0].dur == 0.25);
        assert (hitsFor ({ true, 2, 8, ModNone }, 60, chordNotes, 0.25, h, 8) == 1 && h[0].dur == 0.5);     // ligado 2 pasos
        assert (hitsFor ({ true, 2, 4, ModChord }, 60, chordNotes, 0.25, h, 8) == 5);
        assert (hitsFor ({ true, 2, 4, ModDiv3 }, 60, chordNotes, 0.25, h, 8) == 3 && std::abs (h[2].start - 0.25 * 2 / 3) < 1e-9);
        assert (hitsFor ({ true, 2, 4, ModOctUp }, 60, chordNotes, 0.25, h, 8) == 1 && h[0].note == 72);
        assert (hitsFor ({ true, 2, 4, ModLowest }, 60, chordNotes, 0.25, h, 8) == 1 && h[0].note == 45);
        assert (hitsFor ({ false, 2, 4, ModNone }, 60, chordNotes, 0.25, h, 8) == 0);

        // Notas del acorde segun el color
        assert ((chordTones (Triada) == std::vector<int> { -7, -5, -3, 0, 2, 4, 7, 9, 11 }));
        assert ((chordTones (Septima, 0, 7) == std::vector<int> { 0, 2, 4, 6, 7 }));
        assert ((chordTones (Power, 0, 7) == std::vector<int> { 0, 4, 7 }));
        assert ((chordTones (Novena, 0, 9) == std::vector<int> { 0, 1, 2, 4, 6, 7, 8, 9 }));
        assert (! toneInChord (6, Triada) && toneInChord (13, Septima) && toneInChord (10, Add11) && toneInChord (-1, Septima));
        assert (stepChordTone (2, 1, Triada) == 4 && stepChordTone (4, 1, Triada) == 7 && stepChordTone (0, -1, Triada) == -3);
        assert (stepChordTone (11, 1, Triada) == 11 && stepChordTone (-7, -1, Triada) == -7);   // topes
        assert (stepChordTone (3, 0, Triada) == 4);
        // Solo notas del acorde: lo que no pertenece va a la mas cercana (empate: abajo)
        assert (snapToChord (5, Triada) == 4 && snapToChord (6, Triada) == 7 && snapToChord (8, Triada) == 7);
        assert (snapToChord (6, Septima) == 6 && snapToChord (8, Novena) == 8 && snapToChord (-1, Triada) == 0);
        assert (snapToChord (2, Power) == 0 || snapToChord (2, Power) == 4);   // una nota fuera del acorde salta a la mas cercana de arriba

        // Nombres
        const std::string up = "\xe2\x86\x91", down = "\xe2\x86\x93";
        assert (toneName (0) == "Fund" && toneName (2) == "3ra" && toneName (4) == "5ta" && toneName (6, Septima) == "7ma");
        assert (toneName (7) == "Fund " + up && toneName (9) == "3ra " + up && toneName (11) == "5ta " + up);
        assert (toneName (-7) == "Fund " + down && toneName (-5) == "3ra " + down && toneName (-3) == "5ta " + down);
        assert (toneName (14) == "Fund " + up + up);
        assert (toneName (2, Sus4) == "4ta" && toneName (9, Sus2) == "2da " + up && toneName (8) == "9na " + up && toneName (10) == "11na " + up);

        // Una octava abajo: debajo del grave (con y sin notas comunes)
        for (int ct = 0; ct < 2; ++ct)
        {
            Settings lo; lo.reg = 1; lo.commonTones = ct == 1;
            const int bass = pitchForTone (9, Menor, 3, lo, 0);
            assert (pitchForTone (9, Menor, 3, lo, -7) == bass - 12);
            assert (pitchForTone (9, Menor, 3, lo, -5) < bass && pitchForTone (9, Menor, 3, lo, -3) < bass);
            assert (pitchForTone (9, Menor, 3, lo, 2) > bass);
        }
        // Formato viejo de la grilla (sin el bit de version) se sigue leyendo
        assert (unpack (1u | (9u << 1) | (4u << 8)).tone == 9);
        assert (unpack (pack ({ true, -5, 4, ModNone })).tone == -5);
    }

    std::printf ("OK\n");
    return 0;
}
