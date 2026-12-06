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

inline const char* pcName (int pc, bool flats = false)
{
    static const char* sharps[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* bemol[]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    return (flats ? bemol : sharps)[((pc % 12) + 12) % 12];
}

// La escala se escribe con bemoles si su tonalidad mayor relativa es F, Bb, Eb, Ab o Db
inline bool usesFlats (int key, int scale)
{
    static const int toMajor[] = { 0, 3, 10, 8 };   // Mayor, Menor, Dorica, Frigia -> mayor relativa
    const int major = (key + toMajor[std::clamp (scale, 0, 3)]) % 12;
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1;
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
    bool flats = false;             // como se escribe el nombre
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
    c.flats = usesFlats (key, scale);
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
    const std::string root = pcName (c.rootPc, c.flats);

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
// Voice leading:
//  Apagado: posicion fundamental, cerca del registro.
//  Fijo:    cada acorde tiene siempre el mismo voicing, elegido lo mas cerca posible
//           del acorde de tonica. Ir y volver entre dos acordes suena siempre igual.
//  Libre:   cada acorde busca la inversion mas cercana al anterior (depende del orden).
enum Leading { LeadOff = 0, LeadFixed, LeadFree, numLeadings };

inline const char* leadingName (int l)
{
    static const char* names[] = { "Apagado", "Fijo", "Libre" };
    return names[std::clamp (l, 0, (int) numLeadings - 1)];
}

struct VoicingSettings
{
    int  voices      = 4;      // 3..5
    int  centre      = 60;     // registro: nota central de los acordes
    bool open        = false;  // abierto (drop 2)
    bool bass        = true;   // fundamental una octava abajo
    int  leading     = 1;      // Leading: Apagado, Fijo o Libre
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

// Todos los voicings posibles (inversiones x octavas) dentro del rango MIDI util.
inline std::vector<std::vector<int>> candidates (const Chord& c, const VoicingSettings& s, bool rootPositionOnly)
{
    const int voices = std::clamp (s.voices, 3, 5);
    const auto pcs = selectTones (c, voices, s.bass);
    std::vector<std::vector<int>> out;

    const size_t rotations = rootPositionOnly ? 1 : pcs.size();
    for (size_t r = 0; r < rotations; ++r)
    {
        auto base = closeStack (pcs, r, voices);
        if (s.open) dropTwo (base);

        for (int oct = -2; oct <= 10; ++oct)
        {
            std::vector<int> v;
            for (int x : base) v.push_back (x + c.rootPc + 12 * oct);
            if (v.front() >= 24 && v.back() <= 108)
                out.push_back (std::move (v));
        }
    }
    return out;
}

// El voicing mas centrado en el registro
inline std::vector<int> mostCentred (const std::vector<std::vector<int>>& cands, int centre)
{
    std::vector<int> best;
    double bestScore = std::numeric_limits<double>::max();
    for (auto& v : cands)
    {
        const double d = std::abs (meanOf (v) - (double) centre);
        if (d < bestScore - 1e-9) { bestScore = d; best = v; }
    }
    return best;
}

// El voicing con menos movimiento respecto de 'ref', sin alejarse del registro
inline std::vector<int> closestTo (const std::vector<std::vector<int>>& cands, const std::vector<int>& ref, int centre)
{
    std::vector<int> best;
    double bestScore = std::numeric_limits<double>::max();
    for (auto& v : cands)
    {
        const double d = std::abs (meanOf (v) - (double) centre);
        const double score = motion (v, ref) + 0.6 * d + (d > 7.0 ? 100.0 : 0.0);
        if (score < bestScore - 1e-9) { bestScore = score; best = v; }
    }
    return best;
}

// Bajo: siempre la fundamental en la misma franja (una octava, debajo del registro), sin saltos de octava
inline int bassNote (const Chord& c, int centre, int lowestVoice)
{
    const int lo = centre - 21;                  // con registro C3: de Eb1 a D2
    int b = lo + ((c.rootPc - lo) % 12 + 12) % 12;
    if (b > lowestVoice - 3) b -= 12;            // que no pise las voces
    return std::clamp (b, 0, 127);
}

// Devuelve las notas MIDI (ordenadas, el bajo primero si esta activo).
// 'previous' son las voces del ultimo acorde (sin bajo): lo usa el modo Libre y se actualiza.
// 'home' es el acorde de tonica: lo usa el modo Fijo.
inline std::vector<int> voice (const Chord& c, const VoicingSettings& s, std::vector<int>& previous,
                               const Chord* home = nullptr)
{
    std::vector<int> best;

    switch (s.leading)
    {
        case LeadFixed:
            if (home != nullptr)
            {
                const auto homeVoicing = mostCentred (candidates (*home, s, false), s.centre);
                best = closestTo (candidates (c, s, false), homeVoicing, s.centre);
            }
            else
            {
                best = mostCentred (candidates (c, s, false), s.centre);
            }
            break;

        case LeadFree:
            best = previous.empty() ? mostCentred (candidates (c, s, true), s.centre)
                                    : closestTo (candidates (c, s, false), previous, s.centre);
            break;

        case LeadOff:
        default:
            best = mostCentred (candidates (c, s, true), s.centre);
            break;
    }

    if (best.empty())   // no deberia pasar, por las dudas
        best = closeStack (selectTones (c, std::clamp (s.voices, 3, 5), s.bass), 0, std::clamp (s.voices, 3, 5));

    previous = best;

    std::vector<int> out;
    if (s.bass)
        out.push_back (bassNote (c, s.centre, best.front()));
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
