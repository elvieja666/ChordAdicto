#pragma once

// Motor de acordes de Chord Adicto.
// Sin dependencias de JUCE: escalas, armado de acordes, voicings, nombres y patrones ritmicos.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

namespace chord
{
// ---------------------------------------------------------------------------
//  Escalas
// ---------------------------------------------------------------------------
enum Scale { Mayor = 0, Menor, Dorica, Frigia, numScales };

inline const char* scaleName (int s)
{
    static const char* names[] = { "Mayor", "Menor", "Dorica", "Frigia" };
    return names[std::clamp (s, 0, (int) numScales - 1)];
}

inline const std::array<int, 7>& scaleSteps (int s)
{
    static const std::array<std::array<int, 7>, numScales> steps {{
        { 0, 2, 4, 5, 7, 9, 11 },  // Mayor
        { 0, 2, 3, 5, 7, 8, 10 },  // Menor natural
        { 0, 2, 3, 5, 7, 9, 10 },  // Dorica
        { 0, 1, 3, 5, 7, 8, 10 },  // Frigia
    }};
    return steps[(size_t) std::clamp (s, 0, (int) numScales - 1)];
}

inline const char* pcName (int pc)
{
    static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return names[((pc % 12) + 12) % 12];
}

// Nombre de nota como en Logic (C3 = 60)
inline std::string noteName (int n)
{
    return std::string (pcName (n)) + std::to_string (n / 12 - 2);
}

// ---------------------------------------------------------------------------
//  Colores de acorde (pocos y que siempre suenan)
// ---------------------------------------------------------------------------
enum Colour { Triada = 0, Septima, Add9, Sus2, Sus4, Novena, Power, numColours };

inline const char* colourName (int c)
{
    static const char* names[] = { "Triada", "7ma", "add9", "sus2", "sus4", "9na", "Power" };
    return names[std::clamp (c, 0, (int) numColours - 1)];
}

struct Chord
{
    int rootPc = 0;                 // 0..11
    std::vector<int> intervals;     // semitonos desde la fundamental, ascendentes
    int colour = Triada;
};

// Intervalo (en semitonos) del grado (degree + k) de la escala, medido desde el grado 'degree'.
inline int diatonicInterval (int scale, int degree, int k)
{
    const auto& st = scaleSteps (scale);
    const int idx = degree + k;
    return st[(size_t) (idx % 7)] + 12 * (idx / 7) - st[(size_t) degree];
}

inline Chord buildChord (int key, int scale, int degree, int colour)
{
    Chord c;
    degree = std::clamp (degree, 0, 6);
    c.colour = colour;
    c.rootPc = (key + scaleSteps (scale)[(size_t) degree]) % 12;

    auto d = [&] (int k) { return diatonicInterval (scale, degree, k); };

    switch (colour)
    {
        case Septima: c.intervals = { 0, d (2), d (4), d (6) };        break;
        case Add9:    c.intervals = { 0, d (2), d (4), d (8) };        break;
        case Sus2:    c.intervals = { 0, 2, 7 };                       break;
        case Sus4:    c.intervals = { 0, 5, 7 };                       break;
        case Novena:  c.intervals = { 0, d (2), d (4), d (6), d (8) }; break;
        case Power:   c.intervals = { 0, 7, 12 };                      break;
        case Triada:
        default:      c.intervals = { 0, d (2), d (4) };               break;
    }
    return c;
}

// ---------------------------------------------------------------------------
//  Nombres
// ---------------------------------------------------------------------------
inline bool has (const Chord& c, int semis)
{
    for (int i : c.intervals) if (i % 12 == semis) return true;
    return false;
}

inline std::string chordName (const Chord& c)
{
    const std::string root = pcName (c.rootPc);

    if (c.colour == Sus2)  return root + "sus2";
    if (c.colour == Sus4)  return root + "sus4";
    if (c.colour == Power) return root + "5";

    const bool min3 = has (c, 3);
    const bool dim5 = has (c, 6), aug5 = has (c, 8);

    std::string triad;   // calidad de la triada
    if (min3)  triad = dim5 ? "dim" : "m";
    else       triad = aug5 ? "aug" : "";

    if (c.colour == Triada)
        return root + triad;

    // Novena (natural o b9) segun la escala
    const int ninth = c.intervals.back() - 12;   // 1 = b9, 2 = 9
    if (c.colour == Add9)
        return root + triad + (ninth == 1 ? "(addb9)" : "add9");

    // Septimas
    const int seventh = c.intervals[3];
    std::string s7;
    if (! min3 && ! aug5) s7 = seventh == 11 ? "maj7" : "7";
    else if (aug5)        s7 = seventh == 11 ? "maj7#5" : "7#5";
    else if (dim5)        s7 = seventh == 9 ? "dim7" : "m7b5";
    else                  s7 = seventh == 11 ? "m(maj7)" : "m7";

    if (c.colour == Septima)
        return root + s7;

    // 9na
    if (ninth == 2)
    {
        if (s7 == "maj7") return root + "maj9";
        if (s7 == "7")    return root + "9";
        if (s7 == "m7")   return root + "m9";
        return root + s7 + "(9)";
    }
    return root + s7 + "(b9)";
}

// Numeral romano del grado, en minuscula si la triada es menor/disminuida
inline std::string romanNumeral (int key, int scale, int degree)
{
    static const char* up[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    static const char* lo[] = { "i", "ii", "iii", "iv", "v", "vi", "vii" };
    const auto t = buildChord (key, scale, degree, Triada);
    const bool minor = has (t, 3);
    std::string s = minor ? lo[degree] : up[degree];
    if (has (t, 6) && minor) s += "\xc2\xb0";  // simbolo de grado (UTF-8)
    return s;
}

// ---------------------------------------------------------------------------
//  Voicings
// ---------------------------------------------------------------------------
struct VoicingSettings
{
    int  voices      = 4;      // 3..5
    int  centre      = 60;     // registro: nota central de los acordes
    bool open        = false;  // abierto (drop 2)
    bool bass        = true;   // fundamental una octava abajo
    bool voiceLead   = true;   // buscar la inversion mas cercana al acorde anterior
};

// Notas de las voces (sin bajo) relativas a la fundamental (clase de altura con rol).
inline std::vector<int> selectTones (const Chord& c, int voices, bool bassOn)
{
    std::vector<int> t;
    for (int i : c.intervals) t.push_back (i % 12);
    // quitar duplicados (power chord trae la octava)
    std::vector<int> u;
    for (int x : t) if (std::find (u.begin(), u.end(), x) == u.end()) u.push_back (x);

    auto removeIf = [&] (auto pred)
    {
        for (auto it = u.begin(); it != u.end(); ++it)
            if (pred (*it)) { u.erase (it); return true; }
        return false;
    };

    // Si sobran notas: primero la quinta, despues la fundamental (si hay bajo), despues la extension mas alta
    if ((int) u.size() > voices && c.colour != Power && c.colour != Sus2 && c.colour != Sus4)
        removeIf ([] (int x) { return x == 7; });
    if ((int) u.size() > voices && bassOn)
        removeIf ([] (int x) { return x == 0; });
    while ((int) u.size() > voices)
        u.pop_back();

    return u;
}

// Apila las clases de altura en posicion cerrada empezando por 'first'
// y completa con duplicaciones de las notas de abajo hasta tener 'voices' notas.
inline std::vector<int> closeStack (const std::vector<int>& pcs, size_t first, int voices)
{
    std::vector<int> v;
    const size_t n = pcs.size();
    int prev = pcs[first % n];
    v.push_back (prev);
    for (size_t i = 1; i < n; ++i)
    {
        int p = pcs[(first + i) % n];
        while (p <= prev) p += 12;
        v.push_back (p);
        prev = p;
    }
    for (size_t i = 0; (int) v.size() < voices; ++i)
    {
        int p = v[i] + 12;
        while (p <= v.back()) p += 12;
        v.push_back (p);
    }
    return v;
}

inline void dropTwo (std::vector<int>& v)
{
    if (v.size() < 3) return;
    std::sort (v.begin(), v.end());
    v[v.size() - 2] -= 12;
    std::sort (v.begin(), v.end());
}

inline double meanOf (const std::vector<int>& v)
{
    double s = 0; for (int x : v) s += x;
    return v.empty() ? 0.0 : s / (double) v.size();
}

// Distancia de movimiento de voces entre dos acordes (cada nota a la mas cercana del otro, en ambos sentidos)
inline double motion (const std::vector<int>& a, const std::vector<int>& b)
{
    auto oneWay = [] (const std::vector<int>& x, const std::vector<int>& y)
    {
        double s = 0;
        for (int p : x)
        {
            int best = 128;
            for (int q : y) best = std::min (best, std::abs (p - q));
            s += best;
        }
        return s;
    };
    return oneWay (a, b) + oneWay (b, a);
}

// Devuelve las notas MIDI (ordenadas, el bajo primero si esta activo).
// 'previous' son las voces del acorde anterior (sin bajo); se actualiza.
inline std::vector<int> voice (const Chord& c, const VoicingSettings& s, std::vector<int>& previous)
{
    const int voices = std::clamp (s.voices, 3, 5);
    const auto pcs = selectTones (c, voices, s.bass);

    std::vector<int> best;
    double bestScore = std::numeric_limits<double>::max();

    const size_t rotations = (s.voiceLead && ! previous.empty()) ? pcs.size() : 1;
    for (size_t r = 0; r < rotations; ++r)
    {
        auto base = closeStack (pcs, r, voices);
        if (s.open) dropTwo (base);

        for (int oct = -2; oct <= 10; ++oct)
        {
            std::vector<int> v;
            for (int x : base) v.push_back (x + c.rootPc + 12 * oct);
            if (v.front() < 24 || v.back() > 108) continue;

            const double distCentre = std::abs (meanOf (v) - (double) s.centre);

            double score = distCentre;
            if (rotations > 1)   // movimiento minimo, sin alejarse del registro elegido
                score = motion (v, previous) + 0.6 * distCentre + (distCentre > 7.0 ? 100.0 : 0.0);

            if (score < bestScore) { bestScore = score; best = v; }
        }
    }

    if (best.empty())  // no deberia pasar, por las dudas
        best = closeStack (pcs, 0, voices);

    previous = best;

    std::vector<int> out;
    if (s.bass)
    {
        const int lowest = best.front();
        int b = c.rootPc + 12 * 2;                    // desde C0 (24)
        while (b + 12 <= lowest - 5) b += 12;
        out.push_back (std::clamp (b, 0, 127));
    }
    for (int x : best) out.push_back (std::clamp (x, 0, 127));
    std::sort (out.begin(), out.end());
    return out;
}

// ---------------------------------------------------------------------------
//  Ritmo
// ---------------------------------------------------------------------------
enum Rhythm { Sostenido = 0, Strum, Stab, numRhythms };

inline const char* rhythmName (int r)
{
    static const char* names[] = { "Sostenido", "Strum", "Stab" };
    return names[std::clamp (r, 0, (int) numRhythms - 1)];
}

struct Step { double start, length; };   // en negras

struct Pattern
{
    const char* name;
    double lengthBeats;
    std::vector<Step> steps;
};

inline const std::vector<Pattern>& patterns()
{
    static const std::vector<Pattern> p {
        { "Negras",              4.0, { {0,1}, {1,1}, {2,1}, {3,1} } },
        { "Corcheas",            1.0, { {0,0.5}, {0.5,0.5} } },
        { "Semicorcheas",        1.0, { {0,0.25}, {0.25,0.25}, {0.5,0.25}, {0.75,0.25} } },
        { "Contratiempo house",  1.0, { {0.5,0.5} } },
        { "Dembow 3-3-2",        2.0, { {0,0.75}, {0.75,0.75}, {1.5,0.5} } },
        { "Perreo",              4.0, { {0,0.5}, {0.75,0.5}, {1.5,0.5}, {2.0,0.5}, {2.75,0.5}, {3.5,0.5} } },
        { "Piano house",         8.0, { {0,0.5}, {0.75,0.5}, {1.5,0.5}, {2.5,0.5}, {3.25,0.75},
                                        {4.5,0.5}, {5.25,0.5}, {6.0,0.5}, {6.75,0.5}, {7.5,0.5} } },
        { "Sincopa",             4.0, { {0,0.75}, {0.75,0.75}, {1.5,1.0}, {2.5,0.5}, {3.0,1.0} } },
    };
    return p;
}

// Corrimiento del swing (en negras) para un inicio dado: solo las semicorcheas "de atras".
inline double swingShift (double startBeats, double swing01)
{
    const double pos = std::fmod (startBeats, 0.5);
    return std::abs (pos - 0.25) < 1e-6 ? swing01 * 0.125 : 0.0;
}

} // namespace chord
