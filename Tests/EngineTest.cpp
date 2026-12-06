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

    // Voicings: progresion Am F C G en A menor con voice leading
    VoicingSettings s;   // 4 voces, centro 60, bajo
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
                                    VoicingSettings vs { voices, centre, open == 1, bass == 1, true };
                                    std::vector<int> pv { 60, 64, 67 };
                                    const auto c = buildChord (key, sc, d, col);
                                    const auto v = voice (c, vs, pv);
                                    assert ((int) v.size() == voices + (bass ? 1 : 0));
                                    for (int n : v) assert (n >= 0 && n <= 127);
                                    (void) chordName (c);
                                }

    std::printf ("OK\n");
    return 0;
}
