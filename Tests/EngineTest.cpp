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
    VoicingSettings s;   // triada entera (3), centro 60, bajo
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
        assert ((int) v.size() == 4);   // 3 + bajo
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
                        for (int open = 0; open < 2; ++open)
                            for (int bass = 0; bass < 2; ++bass)
                                for (int centre : { 36, 60, 84 })
                                {
                                    VoicingSettings vs { centre, open == 1, bass == 1, (key + d) % 3 };
                                    std::vector<int> pv { 60, 64, 67 };
                                    const auto c = buildChord (key, sc, d, col);
                                    const auto home = buildChord (key, sc, 0, col);
                                    const auto v = voice (c, vs, pv, &home);
                                    assert (v.size() == selectTones (c).size() + (bass ? 1 : 0));   // el color entero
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

    // ---- Arpegiador: piano roll ----
    {
        using namespace arp;
        const std::string up = "\xe2\x86\x91", down = "\xe2\x86\x93";

        // Filas: Fund, 9na, 3ra, 11na, 5ta, 7ma de dos octavas abajo a dos arriba (sin 6ta)
        assert (numRows() == 25 && maxRows == 25);
        assert (rowTone (0) == -14 && rowTone (24) == 14 && toneRow (0) == 12 && toneRow (5) == -1 && toneRow (-2) == -1);
        assert (toneName (0) == "Fund" && toneName (2) == "3ra" && toneName (6) == "7ma" && toneName (1) == "9na" && toneName (3) == "11na");
        assert (toneName (7) == "Fund " + up && toneName (14) == "Fund " + up + up && toneName (-3) == "5ta " + down);
        assert (toneName (-14) == "Fund " + down + down && toneName (1, Sus2) == "2da" && toneName (10, Sus4) == "4ta " + up);
        assert (toneName (2, Sus2) == "3ra");   // tal cual: en sus2 la 3ra es otra fila (y no suena)

        // Que filas tiene cada color (literal)
        assert (toneInColour (0, Triada) && toneInColour (2, Triada) && toneInColour (4, Triada) && ! toneInColour (6, Triada));
        assert (toneInColour (-8, Septima) && toneInColour (13, Septima) && ! toneInColour (1, Septima));
        assert (toneInColour (1, Sus2) && ! toneInColour (2, Sus2) && toneInColour (3, Sus4) && ! toneInColour (2, Sus4));
        assert (! toneInColour (2, Power) && toneInColour (11, Power));
        assert (toneInColour (1, Novena) && toneInColour (6, Novena) && toneInColour (10, Add11) && ! toneInColour (6, Add9));

        // Por defecto: 16 pasos en la fundamental
        Roll g {};
        const int F = toneRow (0);
        assert (defaultRoll (g) == 16 && g[0][(size_t) F] == 4 && g[15][(size_t) F] == 4);

        // Texto <-> piano roll
        Roll r {};
        r[0][(size_t) toneRow (0)] = 4; r[0][(size_t) toneRow (4)] = 4; r[3][(size_t) toneRow (-14)] = 8; r[15][(size_t) toneRow (13)] = (uint8_t) maxLen4;
        assert (rollFromString (rollToString (r)) == r);
        assert (rollFromString ("") == Roll {});

        // Funciones: patron 0 2 4 7 (una nota por paso), y Fund+5ta en el paso 0
        auto arriba = [&g]
        {
            for (auto& c : g) c.fill (0);
            const int t[] = { 0, 2, 4, 7 };
            for (int i = 0; i < 4; ++i) g[(size_t) i][(size_t) toneRow (t[i])] = 4;
        };
        auto at = [&g] (int step, int tone) { return (int) g[(size_t) step][(size_t) toneRow (tone)]; };
        arriba(); assert (apply (FnDuplicate, g, 4) == 8 && at (4, 0) == 4 && at (7, 7) == 4);
        arriba(); assert (apply (FnMirror, g, 4) == 8 && at (4, 7) == 4 && at (7, 0) == 4);
        arriba(); apply (FnRotateLeft, g, 4);  assert (at (0, 2) && at (3, 0));
        apply (FnRotateRight, g, 4); assert (at (0, 0) && at (3, 7));
        apply (FnReverse, g, 4);     assert (at (0, 7) && at (3, 0));
        apply (FnAllShort, g, 4);    assert (at (1, 4) == 2);
        arriba(); g[2].fill (0); apply (FnAllLegato, g, 4); assert (at (1, 2) == 8 && at (3, 7) == 4);   // ligado hasta la siguiente
        arriba(); apply (FnOctaveUp, g, 4);   assert (at (0, 7) && at (3, 14));
        apply (FnOctaveUp, g, 4);             assert (at (0, 7) && at (3, 14));   // no entra: no se mueve
        apply (FnOctaveDown, g, 4);           assert (at (0, 0) && at (3, 7));
        { arriba(); apply (FnShuffle, g, 4, 7); int n = 0; for (int i = 0; i < 4; ++i) for (int x : g[(size_t) i]) n += x > 0; assert (n == 4); }
        apply (FnClear, g, 4); assert (g == Roll {});
        assert (apply (FnInit, g, 4) == 16 && at (3, 0) == 4);
        // Rotar con una nota larga: la de antes se recorta para no pisar la siguiente
        for (auto& c : g) c.fill (0);
        g[0][(size_t) F] = 12; g[2][(size_t) F] = 4;
        fixOverlaps (g, 4); assert (g[0][(size_t) F] == 8);

        // Formato anterior -> piano roll
        auto legacy = [] (bool on, int tone, int len4, int mod)
        {
            return (uint32_t) (on ? 1 : 0) | ((uint32_t) (tone + 32) << 1) | ((uint32_t) len4 << 8) | ((uint32_t) mod << 13) | 0x80000000u;
        };
        const auto lr = rollFromLegacy ({ legacy (true, 9, 4, 0), legacy (true, 0, 2, 0), legacy (false, 4, 4, 0),
                                          legacy (true, 2, 4, ModOctUp), legacy (true, 5, 4, 0), legacy (true, 0, 4, ModChord),
                                          1u | (4u << 1) | (4u << 8) });   // muy viejo: sin bit de version
        assert (lr[0][(size_t) toneRow (9)] == 4 && lr[1][(size_t) toneRow (0)] == 2);
        for (int x : lr[2]) assert (x == 0);
        assert (lr[3][(size_t) toneRow (9)] == 4);   // 3ra +1 octava
        assert (lr[4][(size_t) toneRow (4)] == 4);   // 6ta -> 5ta
        assert (lr[5][(size_t) toneRow (0)] && lr[5][(size_t) toneRow (2)] && lr[5][(size_t) toneRow (4)]);
        assert (lr[6][(size_t) toneRow (4)] == 4);

        // Alturas: dos octavas abajo y arriba del grave (con y sin notas comunes)
        for (int ct = 0; ct < 2; ++ct)
        {
            Settings lo; lo.reg = 1; lo.commonTones = ct == 1;
            const int bass = pitchForTone (9, Menor, 3, lo, 0);
            for (int t : { 2, 4, 6 })
            {
                const int p0 = pitchForTone (9, Menor, 3, lo, t);
                assert (p0 > bass && p0 < bass + 12);
            }
        }
    }

    // ---- Arp por renglones ----
    {
        using namespace arp;
        Lanes l {};
        assert (defaultLanes (l) == 16 && maxSteps == 16 && l[0].on && l[0].note == 0 && l[15].on);
        assert ((colourNotes (Triada) == std::vector<int> { 0, 2, 4 }));
        assert ((colourNotes (Novena) == std::vector<int> { 0, 1, 2, 4, 6 }));
        assert ((colourNotes (Sus4) == std::vector<int> { 0, 3, 4 }));

        // texto ida y vuelta
        l[3] = { true, 6, -2, lenLegato }; l[10] = { true, 3, 2, 1 };
        assert (lanesFromString (lanesToString (l)) == l);

        auto arriba = [&l] { defaultLanes (l); for (int i = 0; i < 4; ++i) l[(size_t) i] = { true, i == 3 ? 0 : i * 2, i == 3 ? 1 : 0, 4 }; };
        arriba(); assert (applyLanes (FnDuplicate, l, 4) == 8 && l[7].octave == 1);
        arriba(); assert (applyLanes (FnMirror, l, 4) == 8 && l[4].octave == 1 && l[7].note == 0 && l[7].octave == 0);
        arriba(); applyLanes (FnRotateLeft, l, 4);  assert (l[0].note == 2 && l[3].note == 0 && l[3].octave == 0);
        arriba(); applyLanes (FnReverse, l, 4);     assert (l[0].octave == 1 && l[3].note == 0);
        arriba(); applyLanes (FnAllLegato, l, 4);   assert (l[2].len == lenLegato);
        applyLanes (FnAllShort, l, 4);              assert (l[2].len == 2);
        arriba(); applyLanes (FnOctaveUp, l, 4);    assert (l[0].octave == 1 && l[3].octave == 2);
        applyLanes (FnOctaveUp, l, 4);              assert (l[3].octave == 2 && l[0].octave == 1);   // no entra: no se mueve
        applyLanes (FnOctaveDown, l, 4);            assert (l[0].octave == 0);
        applyLanes (FnClear, l, 4);                 assert (! l[0].on && ! l[3].on);
        assert (applyLanes (FnInit, l, 4) == 16);

        // subir / bajar las notas dentro del acorde (triada: 1 -> 3 -> 5 -> 1 una octava arriba)
        arriba(); applyLanes (FnNotesUp, l, 4, 1, Triada);
        assert (l[0].note == 2 && l[1].note == 4 && l[2].note == 0 && l[2].octave == 1 && l[3].note == 2 && l[3].octave == 1);
        applyLanes (FnNotesDown, l, 4, 1, Triada);
        assert (l[0].note == 0 && l[0].octave == 0 && l[2].note == 4 && l[2].octave == 0 && l[3].note == 0 && l[3].octave == 1);
        arriba(); l[3].octave = 2; l[3].note = 4; applyLanes (FnNotesUp, l, 4, 1, Triada);
        assert (l[3].note == 4 && l[3].octave == 2 && l[0].note == 0);   // la de arriba no entra: no se mueve nada
        arriba(); applyLanes (FnNotesUp, l, 4, 1, Septima); assert (l[2].note == 6 && l[2].octave == 0);   // en 7ma: 5 -> 7
        // al azar: solo notas del color, octavas -1..1, largos validos
        for (unsigned seed = 1; seed < 40; ++seed)
        {
            arriba(); applyLanes (FnRandomNotes, l, 4, seed, Triada); applyLanes (FnRandomOctaves, l, 4, seed); applyLanes (FnRandomLengths, l, 4, seed);
            for (int i = 0; i < 4; ++i)
                assert (toneInColour (l[(size_t) i].note, Triada) && std::abs (l[(size_t) i].octave) <= 1 && l[(size_t) i].len >= 1 && l[(size_t) i].len <= lenLegato);
        }
        arriba(); assert (applyLanes (FnHalve, l, 16) == 8 && applyLanes (FnHalve, l, 1) == 1);

        // piano roll -> renglones: la mas aguda de cada paso
        Roll r {};
        r[0][(size_t) toneRow (0)] = 4; r[0][(size_t) toneRow (11)] = 4; r[2][(size_t) toneRow (-8)] = 12;
        const auto c = lanesFromRoll (r);
        assert (c[0].on && c[0].note == 4 && c[0].octave == 1 && ! c[1].on && c[2].note == 6 && c[2].octave == -2 && c[2].len == lenLegato);
        assert (sanitize ({ true, 5, 9, 0 }).note == 4 && sanitize ({ true, 5, 9, 0 }).octave == 2 && sanitize ({ true, 0, 0, 0 }).len == 1);
    }

    std::printf ("OK\n");
    return 0;
}
