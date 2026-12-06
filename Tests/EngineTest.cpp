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

    std::printf ("OK\n");
    return 0;
}
