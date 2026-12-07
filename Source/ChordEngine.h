#pragma once

// Motor de acordes de Chord Adicto.
// Sin dependencias de JUCE: escalas, armado de acordes, voicings, nombres y patrones ritmicos.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

namespace chord
{
// ---------------------------------------------------------------------------
//  Escalas
// ---------------------------------------------------------------------------
enum Scale { Mayor = 0, Menor, Dorica, Frigia, MenorArmonica, numScales };

inline const char* scaleName (int s)
{
    static const char* names[] = { "Mayor", "Menor", "D\xc3\xb3rica", "Frigia", "Menor arm\xc3\xb3nica" };
    return names[std::clamp (s, 0, (int) numScales - 1)];
}

inline const std::array<int, 7>& scaleSteps (int s)
{
    static const std::array<std::array<int, 7>, numScales> steps {{
        { 0, 2, 4, 5, 7, 9, 11 },  // Mayor
        { 0, 2, 3, 5, 7, 8, 10 },  // Menor natural
        { 0, 2, 3, 5, 7, 9, 10 },  // Dorica
        { 0, 1, 3, 5, 7, 8, 10 },  // Frigia
        { 0, 2, 3, 5, 7, 8, 11 },  // Menor armonica (V mayor, vii disminuido)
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
    static const int toMajor[] = { 0, 3, 10, 8, 3 };   // Mayor, Menor, Dorica, Frigia, Menor armonica -> mayor relativa
    const int major = (key + toMajor[std::clamp (scale, 0, (int) numScales - 1)]) % 12;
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
enum Colour { Triada = 0, Septima, Add9, Sus2, Sus4, Novena, Power, Add11, numColours };

inline const char* colourName (int c)
{
    static const char* names[] = { "Tr\xc3\xad" "ada", "7ma", "add9", "sus2", "sus4", "9na", "Power", "add11" };
    return names[std::clamp (c, 0, (int) numColours - 1)];
}

struct Chord
{
    int rootPc = 0;                 // 0..11
    std::vector<int> intervals;     // semitonos desde la fundamental, ascendentes
    int colour = Triada;
    bool flats = false;             // como se escribe el nombre
};

// Escala que usa cada acorde. Con "V mayor" (en Menor o Dorica) el acorde del grado V
// toma la sensible (la 7ma subida medio tono): Em -> E, Em7 -> E7. El resto de los acordes no cambia.
inline bool majorVApplies (int scale, int degree, bool majorV)
{
    return majorV && degree == 4 && (scale == Menor || scale == Dorica);
}

inline std::array<int, 7> stepsFor (int scale, int degree, bool majorV)
{
    auto st = scaleSteps (scale);
    if (majorVApplies (scale, degree, majorV)) st[6] = 11;
    return st;
}

// Intervalo (en semitonos) del grado (degree + k) de la escala, medido desde el grado 'degree'.
inline int diatonicInterval (const std::array<int, 7>& st, int degree, int k)
{
    const int idx = degree + k;
    return st[(size_t) (idx % 7)] + 12 * (idx / 7) - st[(size_t) degree];
}

inline int diatonicInterval (int scale, int degree, int k)
{
    return diatonicInterval (scaleSteps (scale), degree, k);
}

inline Chord buildChord (int key, int scale, int degree, int colour, bool majorV = false)
{
    Chord c;
    degree = std::clamp (degree, 0, 6);
    c.colour = colour;
    c.flats = usesFlats (key, scale);
    c.rootPc = (key + scaleSteps (scale)[(size_t) degree]) % 12;

    const auto st = stepsFor (scale, degree, majorV);
    auto d = [&] (int k) { return diatonicInterval (st, degree, k); };

    switch (colour)
    {
        case Septima: c.intervals = { 0, d (2), d (4), d (6) };        break;
        case Add9:    c.intervals = { 0, d (2), d (4), d (8) };        break;
        case Sus2:    c.intervals = { 0, 2, 7 };                       break;
        case Sus4:    c.intervals = { 0, 5, 7 };                       break;
        case Novena:  c.intervals = { 0, d (2), d (4), d (6), d (8) }; break;
        case Power:   c.intervals = { 0, 7, 12 };                      break;
        case Add11:   c.intervals = { 0, d (2), d (4), d (10) };       break;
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

    if (c.colour == Add11)
    {
        const int eleventh = c.intervals.back() - 12;   // 5 = 11, 6 = #11, 4 = b11
        const std::string ext = eleventh == 6 ? "add#11" : (eleventh == 4 ? "addb11" : "add11");
        return root + (triad.empty() ? ext : triad + "(" + ext + ")");
    }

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
inline std::string romanNumeral (int key, int scale, int degree, bool majorV = false)
{
    static const char* up[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    static const char* lo[] = { "i", "ii", "iii", "iv", "v", "vi", "vii" };
    const auto t = buildChord (key, scale, degree, Triada, majorV);
    const bool minor = has (t, 3);
    std::string s = minor ? lo[degree] : up[degree];
    if (has (t, 6) && minor) s += "\xc2\xb0";  // simbolo de grado (UTF-8)
    if (has (t, 8) && ! minor) s += "+";         // aumentado (III+ de la menor armonica)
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
enum Rhythm { Sostenido = 0, Strum, Stab, Arpegio, numRhythms };

inline const char* rhythmName (int r)
{
    static const char* names[] = { "Sostenido", "Strum", "Stab", "Arpegio" };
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

// ---------------------------------------------------------------------------
//  Arpegio por roles
//
//  Cada paso del patron es un "rol" relativo al acorde:
//    B  = la fundamental grave (en el registro del arp)
//    A  = la nota de arriba, que va haciendo una melodia corta
//    n  = n pasos de la escala por encima de la fundamental grave
//         (4 = 5ta, 7 = octava, 8 = 9na, 9 = 10ma, 11 = 12da, 6 = 7ma ...)
//    -- = silencio
//  Los patrones salen del analisis de arps de trance reales: celdas de 3
//  cruzadas con el pulso, graves fijos con melodia arriba, olas, bajo con octavas.
// ---------------------------------------------------------------------------
namespace arp
{
    constexpr int B = -1, A = -2, R = -100;

    struct Pattern
    {
        const char* name;
        std::vector<int> steps;   // 16 pasos (un compas en 1/16) o una celda corta
        bool continuous;          // la celda corre de largo, cruzando las barras de compas
    };

    inline const std::vector<Pattern>& patterns()
    {
        static const std::vector<Pattern> p {
            { "Celda 3",         { B,4,A, B,4,A, B,4,A, B,4,A, B,4,A, 7 },            false },
            { "Celda 3 corrida", { B,4,A },                                          true  },
            { "3-3-2",           { B,4,A, B,4,A, B,4, B,4,A, B,4,A, B,4 },            false },
            { "Celda 4",         { B,4,7,A, B,4,7,A, B,4,7,A, B,4,7,A },              false },
            { "Grave + celda",   { B,4,A,7, 4,A,7, 4,A,7, 4,A,7, 4,7,A },             false },
            { "Ola",             { B,4,7,11,8,9,7,4, B,4,7,11,9,8,7,4 },              false },
            { "Bajo octavas",    { B,6,B,7,B,4,5,7, 7,6,7,B,7,4,5,7 },                false },
            { "Pulso con hueco", { B,4,6,9,R,10,A,6, B,4,6,9,R,10,A,6 },              false },
            { "Sube 1-3-5-8",    { B,2,4,7, B,2,4,7, B,2,4,7, B,2,4,7 },              false },
            { "Ida y vuelta",    { B,2,4,7,4,2 },                                    true  },
        };
        return p;
    }

    // Melodia de la nota de arriba (en pasos de escala respecto de la nota base)
    inline const std::vector<std::vector<int>>& melodies()
    {
        static const std::vector<std::vector<int>> m {
            { 0 },                          // Fija
            { 0, 1, 0, 2 },                 // Vecinas
            { 0, 0, 0, 1, 2, 3, 1, 2 },     // Escalera
            { 0, -1, -2, -1 },              // Baja
        };
        return m;
    }
    inline const char* melodyName (int i)
    {
        static const char* n[] = { "Fija", "Vecinas", "Escalera", "Baja" };
        return n[std::clamp (i, 0, 3)];
    }

    // Nota de arriba base, en pasos de escala sobre la fundamental grave
    inline int topBase (int top)
    {
        static const int b[] = { 9, 11, 8, 7 };   // 3ra, 5ta, 9na (todas una octava arriba), octava
        return b[std::clamp (top, 0, 3)];
    }
    inline const char* topName (int i)
    {
        static const char* n[] = { "3ra", "5ta", "9na", "Octava" };
        return n[std::clamp (i, 0, 3)];
    }

    inline const char* registerName (int i)
    {
        static const char* n[] = { "Grave", "Medio", "Alto" };
        return n[std::clamp (i, 0, 2)];
    }

    struct Settings
    {
        int  pattern     = 0;
        int  melody      = 1;
        int  top         = 2;      // 9na
        int  reg         = 1;      // Medio: fundamental entre C2 y B2
        bool commonTones = true;   // las notas de arriba buscan las del acorde de tonica
        int  fillEvery   = 0;      // remate: 0 = no, 1, 2 o 4 compases
        bool gap         = false;  // silencios en los pasos 5 y 13
        bool eighths     = false;  // 1/8 en vez de 1/16
        bool shortNotes  = false;  // corto (~45%) en vez de ligado
        bool majorV      = false;  // el arp sobre el V usa la sensible (G# en A menor)
    };

    inline double stepBeats (const Settings& s) { return s.eighths ? 0.5 : 0.25; }
    inline double gateOf (const Settings& s)    { return s.shortNotes ? 0.45 : 1.0; }

    inline int bassPitch (int rootPc, int reg)
    {
        const int lo = 36 + 12 * std::clamp (reg, 0, 2);    // Grave C1, Medio C2, Alto C3 (C3 = 60)
        return lo + ((rootPc - lo) % 12 + 12) % 12;
    }

    // Rol que toca en el paso absoluto 'step' (paso 0 = comienzo del compas 1).
    // Devuelve el rol y, si es la nota de arriba (o un remate), el corrimiento melodico.
    struct StepRole { int role; int melodic; bool isTop; };

    inline StepRole roleAt (const Settings& s, long long step)
    {
        const auto& pats = patterns();
        const auto& pat  = pats[(size_t) std::clamp (s.pattern, 0, (int) pats.size() - 1)];
        const auto& mel  = melodies()[(size_t) std::clamp (s.melody, 0, 3)];
        const long long st = step < 0 ? 0 : step;
        const int  p   = (int) (st % 16);
        const long long bar = st / 16;

        StepRole r { R, 0, false };
        long long occurrence = 0;

        if (pat.continuous)
        {
            const long long len = (long long) pat.steps.size();
            r.role = pat.steps[(size_t) (st % len)];
            occurrence = st / len;
        }
        else
        {
            r.role = pat.steps[(size_t) p];
            int countA = 0, beforeA = 0;
            for (size_t i = 0; i < pat.steps.size(); ++i)
                if (pat.steps[i] == A) { ++countA; if ((int) i < p) ++beforeA; }
            occurrence = beforeA + (bar % 2) * countA;
        }

        if (r.role == A)
        {
            r.isTop = true;
            r.melodic = mel[(size_t) (occurrence % (long long) mel.size())];
        }

        // Remate: las dos ultimas semicorcheas suben por grado hacia la nota de arriba
        if (s.fillEvery > 0 && p >= 14 && (bar % s.fillEvery) == s.fillEvery - 1)
        {
            r.role = A;
            r.isTop = true;
            r.melodic = p == 14 ? -2 : -1;
        }

        if (s.gap && (p == 4 || p == 12))
            r.role = R;

        return r;
    }

    // Nota MIDI del paso, o -1 si es silencio.
    // Los colores sin 3ra cambian la 3ra del arp por otra nota, igual que en el acorde:
    // sus2 -> 2da (9na arriba), sus4 -> 4ta, Power -> 5ta. Devuelve los semitonos
    // sobre la fundamental, o -1 si el color no toca la 3ra.
    inline int thirdReplacement (int colour)
    {
        switch (colour)
        {
            case Sus2:  return 2;
            case Sus4:  return 5;
            case Power: return 7;
            default:    return -1;
        }
    }

    // Grado (0..6 sobre la fundamental) que se muestra para un paso, teniendo en cuenta el color
    inline int shownDegree (int steps, int colour)
    {
        const int deg = ((steps % 7) + 7) % 7;
        if (deg != 2) return deg;
        switch (colour)
        {
            case Sus2:  return 1;
            case Sus4:  return 3;
            case Power: return 4;
            default:    return 2;
        }
    }

    // Altura MIDI de un "tono" del arp: 'tone' son pasos de escala sobre la fundamental grave
    // (0 = Fund, 2 = 3ra, 4 = 5ta, 7 = 8va, 9 = 10ma ...). Tiene en cuenta el registro,
    // las notas comunes, el V mayor y los colores sin 3ra (sus2, sus4, Power).
    inline int pitchForTone (int key, int scale, int degree, const Settings& s, int tone, int colour = Triada)
    {
        const int d = std::clamp (degree, 0, 6);
        const int rootPc = (key + scaleSteps (scale)[(size_t) d]) % 12;
        const int bass = bassPitch (rootPc, s.reg);
        if (tone == 0) return std::clamp (bass, 0, 127);

        auto pitchFor = [&] (int deg, int bassNote)
        {
            const auto st = stepsFor (scale, deg, s.majorV);
            const int idx = deg + tone;
            const int oct = (idx >= 0 ? idx / 7 : -((-idx + 6) / 7));
            const int within = idx - 7 * oct;
            return bassNote + st[(size_t) within] - st[(size_t) deg] + 12 * oct;
        };

        int pitch = pitchFor (d, bass);

        const int repl = thirdReplacement (colour);
        if (repl >= 0 && ((tone % 7) + 7) % 7 == 2)
        {
            const int oct = tone >= 0 ? tone / 7 : -((-tone + 6) / 7);
            pitch = bass + 12 * oct + repl;
        }

        if (s.commonTones)
        {
            const int ref = pitchFor (0, bassPitch (key % 12, s.reg));
            const int pc = ((pitch % 12) + 12) % 12;
            int best = pitch, bestDist = 1000;
            for (int o = -1; o <= 10; ++o)
            {
                const int cand = pc + 12 * o;
                const int dist = std::abs (cand - ref);
                if (dist < bestDist) { bestDist = dist; best = cand; }
            }
            pitch = best;
            if (tone < 0) while (pitch >= bass) pitch -= 12;   // una octava abajo: siempre debajo del grave
            else          while (pitch <= bass) pitch += 12;   // el resto: siempre arriba del grave
        }
        return std::clamp (pitch, 0, 127);
    }

    // Tono (pasos sobre la fundamental) de un rol de los patrones de referencia, o -1 si es silencio
    inline int toneForRole (const Settings& s, long long step)
    {
        const auto r = roleAt (s, step);
        if (r.role == R) return -1;
        if (r.role == B) return 0;
        return r.isTop ? topBase (s.top) + r.melodic : r.role;
    }

    inline int noteAt (int key, int scale, int degree, const Settings& s, long long step, int colour = Triada)
    {
        const int tone = toneForRole (s, step);
        return tone < 0 ? -1 : pitchForTone (key, scale, degree, s, tone, colour);
    }

    // =======================================================================
    //  Arpegiador por pasos (grilla de hasta 32 pasos)
    // =======================================================================
    constexpr int maxSteps = 32;

    enum Modifier { ModNone = 0, ModOctUp, ModTwoOctUp, ModOctDown, ModChord, ModLowest, ModHighest,
                    ModDiv2, ModDiv3, ModDiv4, numModifiers };

    inline const char* modifierName (int m)
    {
        static const char* n[] = { "Ninguno", "+1 octava", "+2 octavas", "-1 octava", "Acorde",
                                   "Solo grave", "Solo aguda", "Dividir x2", "Dividir x3", "Dividir x4" };
        return n[std::clamp (m, 0, (int) numModifiers - 1)];
    }
    inline const char* modifierShort (int m)
    {
        static const char* n[] = { "", "+8", "+16", "-8", "Ac", "Gr", "Ag", "x2", "x3", "x4" };
        return n[std::clamp (m, 0, (int) numModifiers - 1)];
    }

    struct Step
    {
        bool on   = true;
        int  tone = 0;     // pasos de escala desde la fundamental grave (-7 = una octava abajo .. 13)
        int  len4 = 4;     // largo en cuartos de paso: 1 = 25%, 4 = 100% (ligado), 8 = dos pasos ...
        int  mod  = ModNone;
    };

    constexpr int minTone = -7;   // una octava abajo
    constexpr int maxTone = 13;   // una octava arriba

    // El bit 31 marca el formato nuevo (tono con signo); sin el, es el formato anterior (tono 0..127)
    inline uint32_t pack (const Step& st)
    {
        return (uint32_t) (st.on ? 1 : 0)
             | ((uint32_t) std::clamp (st.tone + 32, 0, 127) << 1)
             | ((uint32_t) std::clamp (st.len4, 1, 16) << 8)
             | ((uint32_t) std::clamp (st.mod, 0, 15) << 13)
             | 0x80000000u;
    }
    inline Step unpack (uint32_t v)
    {
        Step st;
        st.on   = (v & 1u) != 0;
        st.tone = (int) ((v >> 1) & 127u) - ((v & 0x80000000u) != 0 ? 32 : 0);
        st.len4 = std::clamp ((int) ((v >> 8) & 31u), 1, 16);
        st.mod  = std::clamp ((int) ((v >> 13) & 15u), 0, (int) numModifiers - 1);
        return st;
    }

    // Nombre de un tono: el intervalo del acorde (Fund, 3ra, 5ta, 7ma, 9na, 11na ...)
    // y una flecha si esta una octava arriba (↑) o abajo (↓). UTF-8.
    inline std::string toneName (int tone, int colour = Triada)
    {
        const int oct = tone >= 0 ? tone / 7 : -((-tone + 6) / 7);
        const int deg = tone - 7 * oct;

        std::string name;
        switch (deg)
        {
            case 0: name = "Fund"; break;
            case 1: name = colour == Sus2 ? "2da" : "9na"; break;
            case 2: name = colour == Sus2 ? "2da" : colour == Sus4 ? "4ta" : colour == Power ? "5ta" : "3ra"; break;
            case 3: name = colour == Sus4 ? "4ta" : "11na"; break;
            case 4: name = "5ta"; break;
            case 5: name = "6ta"; break;
            default: name = "7ma"; break;
        }

        const char* up = "\xe2\x86\x91";
        const char* down = "\xe2\x86\x93";
        if (oct < 0)      for (int i = 0; i < -oct; ++i) name += (i == 0 ? std::string (" ") : std::string()) + down;
        else if (oct > 0) for (int i = 0; i < oct; ++i)  name += (i == 0 ? std::string (" ") : std::string()) + up;
        return name;
    }

    // ---- Notas que pertenecen al acorde segun su color ----------------------
    // (en pasos de escala sobre la fundamental, sin octava; los sus/Power usan la
    //  posicion de la 3ra, que el motor reemplaza por la 2da, la 4ta o la 5ta)
    inline bool toneInChord (int tone, int colour)
    {
        const int d = ((tone % 7) + 7) % 7;
        switch (colour)
        {
            case Septima: return d == 0 || d == 2 || d == 4 || d == 6;
            case Add9:    return d == 0 || d == 1 || d == 2 || d == 4;
            case Novena:  return d == 0 || d == 1 || d == 2 || d == 4 || d == 6;
            case Add11:   return d == 0 || d == 2 || d == 3 || d == 4;
            case Power:   return d == 0 || d == 4;
            case Sus2: case Sus4:
            case Triada:
            default:      return d == 0 || d == 2 || d == 4;
        }
    }

    // Notas del acorde de una octava abajo a una octava arriba
    inline std::vector<int> chordTones (int colour, int minT = minTone, int maxT = maxTone)
    {
        std::vector<int> t;
        for (int i = minT; i <= maxT; ++i) if (toneInChord (i, colour)) t.push_back (i);
        return t;
    }

    // La nota del acorde mas cercana (en pasos de escala). Si empata, la de abajo.
    // El arp solo toca notas del acorde: lo que no pertenece se lleva a la mas cercana.
    inline int snapToChord (int tone, int colour)
    {
        if (toneInChord (tone, colour)) return tone;
        for (int d = 1; d <= 7; ++d)
        {
            if (toneInChord (tone - d, colour)) return tone - d;
            if (toneInChord (tone + d, colour)) return tone + d;
        }
        return tone;
    }

    // Mueve 'tone' 'delta' lugares dentro de las notas del acorde
    inline int stepChordTone (int tone, int delta, int colour)
    {
        const auto t = chordTones (colour);
        int idx = 0;
        while (idx + 1 < (int) t.size() && t[(size_t) idx] < tone) ++idx;   // la mas cercana de arriba (o igual)
        return t[(size_t) std::clamp (idx + delta, 0, (int) t.size() - 1)];
    }

    // ---- Llenar la grilla -------------------------------------------------
    struct Fill { const char* name; int kind; int arg; };   // kind 0 = orden, 1 = patron de referencia

    inline const std::vector<Fill>& fills()
    {
        static const std::vector<Fill> f {
            { "Arriba",              0, 0 },
            { "Abajo",               0, 1 },
            { "Arriba y abajo",      0, 2 },
            { "Spread",              0, 3 },
            { "Escalera",            0, 4 },
            { "Repetir x4",          0, 5 },
            { "Acorde",              0, 6 },
            { "Aleatorio",           0, 7 },
            { "Celda 3 (ARP 01)",    1, 0 },
            { "Celda 3 corrida (07)",1, 1 },
            { "3-3-2",               1, 2 },
            { "Celda 4 (ARP 05)",    1, 3 },
            { "Grave + celda (04)",  1, 4 },
            { "Ola (ARP 02)",        1, 5 },
            { "Bajo octavas (03)",   1, 6 },
            { "Pulso con hueco (06)",1, 7 },
        };
        return f;
    }

    // Llena la grilla. Devuelve el largo del patron (1..32).
    inline int fill (int which, std::array<Step, maxSteps>& g, unsigned seed = 1)
    {
        const auto& f = fills()[(size_t) std::clamp (which, 0, (int) fills().size() - 1)];
        for (auto& st : g) st = Step { false, 0, 4, ModNone };

        if (f.kind == 0)
        {
            static const int up[] = { 0, 2, 4, 7 };
            std::vector<int> seq;
            int len4 = 4, mod = ModNone;
            switch (f.arg)
            {
                case 0: seq = { 0, 2, 4, 7 };                      break;   // arriba
                case 1: seq = { 7, 4, 2, 0 };                      break;   // abajo
                case 2: seq = { 0, 2, 4, 7, 4, 2 };                break;   // arriba y abajo
                case 3: seq = { 0, 7, 2, 4 };                      break;   // spread: grave, aguda, 3ra, 5ta
                case 4: seq = { 0, 2, 0, 4, 2, 7, 4, 2 };          break;   // escalera
                case 5: seq = { 0,0,0,0, 2,2,2,2, 4,4,4,4, 7,7,7,7 }; break; // repetir x4
                case 6: seq = { 0 }; mod = ModChord; len4 = 2;     break;   // acorde en cada paso, corto
                default:                                                     // aleatorio
                {
                    unsigned x = seed ? seed : 1u;
                    for (int i = 0; i < 16; ++i)
                    {
                        x = x * 1664525u + 1013904223u;
                        seq.push_back (up[(x >> 24) % 4]);
                    }
                    break;
                }
            }
            for (size_t i = 0; i < seq.size(); ++i)
                g[i] = { true, seq[i], len4, mod };
            return (int) seq.size();
        }

        // patrones de referencia (tus MIDI): la melodia queda escrita en la grilla
        Settings s;
        s.pattern = f.arg;
        int len4 = 4;
        switch (f.arg)
        {
            case 0: s.melody = 1; s.top = 1; break;              // ARP 01: vecinas desde la 5ta
            case 1: s.melody = 0; s.top = 2; break;              // ARP 07: 9na
            case 2: s.melody = 0; s.top = 0; break;              // 3-3-2 con la 3ra arriba
            case 3: s.melody = 2; s.top = 2; break;              // ARP 05: escalera desde la 9na
            case 4: s.melody = 0; s.top = 0; len4 = 2; break;    // ARP 04: corto, 3ra arriba
            case 5: s.melody = 0; s.top = 0; break;              // ARP 02
            case 6: s.melody = 0; s.top = 0; len4 = 2; break;    // ARP 03: corto
            default: s.melody = 3; s.top = 3; break;             // ARP 06: baja desde la octava
        }
        for (int i = 0; i < maxSteps; ++i)
        {
            const int tone = toneForRole (s, i);
            g[(size_t) i] = tone < 0 ? Step { false, 0, len4, ModNone } : Step { true, tone, len4, ModNone };
        }
        bool repeats = true;
        for (int i = 0; i < 16; ++i)
            repeats &= pack (g[(size_t) i]) == pack (g[(size_t) i + 16]);
        return repeats ? 16 : 32;
    }

    // ---- Funciones sobre la grilla (como las de Omnisphere) -----------------
    enum Function { FnDuplicate = 0, FnMirror, FnRotateLeft, FnRotateRight, FnReverse, FnShuffle,
                    FnAllLegato, FnAllShort, FnInit, numFunctions };

    inline const char* functionName (int f)
    {
        static const char* n[] = { "Duplicar", "Duplicar en espejo", "Rotar a la izquierda", "Rotar a la derecha",
                                   "Invertir el orden", "Mezclar", "Todos ligados", "Todos cortos", "Reiniciar" };
        return n[std::clamp (f, 0, (int) numFunctions - 1)];
    }

    // Aplica la funcion a los primeros 'len' pasos. Devuelve el largo nuevo.
    inline int apply (int fn, std::array<Step, maxSteps>& g, int len, unsigned seed = 1)
    {
        len = std::clamp (len, 1, maxSteps);
        switch (fn)
        {
            case FnDuplicate:
            {
                const int n = std::min (len * 2, maxSteps);
                for (int i = len; i < n; ++i) g[(size_t) i] = g[(size_t) (i - len)];
                return n;
            }
            case FnMirror:
            {
                const int n = std::min (len * 2, maxSteps);
                for (int i = len; i < n; ++i) g[(size_t) i] = g[(size_t) (2 * len - 1 - i)];
                return n;
            }
            case FnRotateLeft:  std::rotate (g.begin(), g.begin() + 1, g.begin() + len);        return len;
            case FnRotateRight: std::rotate (g.begin(), g.begin() + len - 1, g.begin() + len);  return len;
            case FnReverse:     std::reverse (g.begin(), g.begin() + len);                      return len;
            case FnShuffle:
            {
                unsigned x = seed ? seed : 1u;
                for (int i = len - 1; i > 0; --i)
                {
                    x = x * 1664525u + 1013904223u;
                    std::swap (g[(size_t) i], g[(size_t) ((x >> 16) % (unsigned) (i + 1))]);
                }
                return len;
            }
            case FnAllLegato: for (int i = 0; i < len; ++i) g[(size_t) i].len4 = 4; return len;
            case FnAllShort:  for (int i = 0; i < len; ++i) g[(size_t) i].len4 = 2; return len;
            case FnInit:
            default:
                return fill (0, g);
        }
    }

    // Velocidades del arpegiador (en negras por paso)
    inline const std::vector<std::pair<const char*, double>>& rates()
    {
        static const std::vector<std::pair<const char*, double>> r {
            { "1/32", 0.125 }, { "1/16T", 1.0 / 6.0 }, { "1/16", 0.25 },
            { "1/8T", 1.0 / 3.0 }, { "1/8", 0.5 }, { "1/4", 1.0 } };
        return r;
    }

    // Lo que suena en un paso: hasta 8 notas, cada una con inicio y duracion (en negras, relativo al paso)
    struct Hit { int note; double start; double dur; };

    inline int hitsFor (const Step& st, int basePitch, const std::vector<int>& chordNotes,
                        double stepBeats, Hit* out, int maxOut)
    {
        if (! st.on || maxOut <= 0) return 0;
        const double dur = stepBeats * st.len4 / 4.0;
        int n = 0;
        auto add = [&] (int note, double start, double d)
        {
            if (n < maxOut && note >= 0 && note <= 127) out[n++] = { note, start, d };
        };

        switch (st.mod)
        {
            case ModOctUp:     add (basePitch + 12, 0, dur); break;
            case ModTwoOctUp:  add (basePitch + 24, 0, dur); break;
            case ModOctDown:   add (basePitch - 12, 0, dur); break;
            case ModChord:     for (int x : chordNotes) add (x, 0, dur); break;
            case ModLowest:    if (! chordNotes.empty()) add (chordNotes.front(), 0, dur); break;
            case ModHighest:   if (! chordNotes.empty()) add (chordNotes.back(), 0, dur); break;
            case ModDiv2: case ModDiv3: case ModDiv4:
            {
                const int k = st.mod == ModDiv2 ? 2 : st.mod == ModDiv3 ? 3 : 4;
                const double sub = stepBeats / k;
                const double subDur = sub * std::min (1.0, st.len4 / 4.0);
                for (int i = 0; i < k; ++i) add (basePitch, sub * i, subDur);
                break;
            }
            default: add (basePitch, 0, dur); break;
        }
        return n;
    }
} // namespace arp

} // namespace chord
