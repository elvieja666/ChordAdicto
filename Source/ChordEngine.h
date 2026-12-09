#pragma once

// Motor de acordes de Chord Adicto.
// Sin dependencias de JUCE: escalas, armado de acordes, voicings, nombres y patrones ritmicos.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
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
    const char* const* names = flats ? bemol : sharps;
    return names[((pc % 12) + 12) % 12];
}

// La escala se escribe con bemoles si su tonalidad mayor relativa es F, Bb, Eb, Ab o Db
inline bool usesFlats (int key, int scale)
{
    static const int toMajor[] = { 0, 3, 10, 8, 3 };   // Mayor, Menor, Dorica, Frigia, Menor armonica -> mayor relativa
    const int major = (key + toMajor[std::clamp (scale, 0, (int) numScales - 1)]) % 12;
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1;
}

// Nombre de nota como en Logic (C3 = 60)
inline std::string noteName (int n, bool flats = false)
{
    return std::string (pcName (n, flats)) + std::to_string (n / 12 - 2);
}

// ---------------------------------------------------------------------------
//  Colores de acorde (pocos y que siempre suenan)
// ---------------------------------------------------------------------------
enum Colour { Triada = 0, Septima, Add9, Sus2, Sus4, Novena, Power, Add11, numColours };

inline const char* colourName (int c)
{
    static const char* names[] = { ("Tr\xc3\xad" "ada"), "7ma", "add9", "sus2", "sus4", "9na", "Power", "add11" };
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

// Funcion de cada intervalo del acorde (en el mismo orden que c.intervals):
// 0 Fund, 1 9na/2da, 2 3ra, 3 11na/4ta, 4 5ta, 6 7ma
inline std::vector<int> chordRoles (int colour)
{
    switch (colour)
    {
        case Septima: return { 0, 2, 4, 6 };
        case Add9:    return { 0, 2, 4, 1 };
        case Sus2:    return { 0, 1, 4 };
        case Sus4:    return { 0, 3, 4 };
        case Novena:  return { 0, 2, 4, 6, 1 };
        case Power:   return { 0, 4, 0 };
        case Add11:   return { 0, 2, 4, 3 };
        case Triada:
        default:      return { 0, 2, 4 };
    }
}

// Funcion de una nota dentro del acorde (-1 si no es del acorde)
inline int roleOfNote (const Chord& c, int note)
{
    const auto roles = chordRoles (c.colour);
    const int rel = ((note - c.rootPc) % 12 + 12) % 12;
    for (size_t i = 0; i < c.intervals.size() && i < roles.size(); ++i)
        if (c.intervals[i] % 12 == rel) return roles[i];
    return -1;
}

// Octava de cada funcion del acorde (-2..+2), indexada por funcion 0..6
using VoiceOffsets = std::array<int, 7>;

// Aplica las octavas por funcion a las voces (sin el bajo)
inline void applyOffsets (const Chord& c, std::vector<int>& voices, const VoiceOffsets& off)
{
    for (auto& n : voices)
    {
        const int role = roleOfNote (c, n);
        if (role >= 0) n += 12 * std::clamp (off[(size_t) role], -2, 2);
    }
    std::sort (voices.begin(), voices.end());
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
    int  centre      = 60;     // registro: nota central de los acordes
    bool open        = false;  // abierto (drop 2)
    bool bass        = true;   // fundamental una octava abajo
    int  leading     = 1;      // Leading: Apagado, Fijo o Libre
    bool fold        = false;  // Apagado + ajustar al registro: el acorde que se va muy arriba baja una octava
};

// Notas de las voces (sin bajo) relativas a la fundamental (clase de altura con rol).
// Las notas del color, sin repetir (el acorde suena con su color entero: triada 3, 7ma 4, 9na 5...)
inline std::vector<int> selectTones (const Chord& c)
{
    std::vector<int> u;
    for (int i : c.intervals)
        if (std::find (u.begin(), u.end(), i % 12) == u.end()) u.push_back (i % 12);   // el power chord trae la octava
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
    const auto pcs = selectTones (c);
    const int voices = (int) pcs.size();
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

// Voicing en posicion fundamental con la fundamental en una altura dada (nota MIDI)
inline std::vector<int> rootPositionAt (const Chord& c, const VoicingSettings& s, int rootPitch)
{
    const auto pcs = selectTones (c);
    auto base = closeStack (pcs, 0, (int) pcs.size());
    if (s.open) dropTwo (base);
    std::vector<int> v;
    for (int x : base) v.push_back (x + rootPitch);
    return v;
}

// Altura de la fundamental del voicing en posicion fundamental mas centrado en el registro
inline int centredRootPitch (const Chord& c, const VoicingSettings& s)
{
    int best = c.rootPc + 48;
    double bestDist = std::numeric_limits<double>::max();
    for (int oct = -2; oct <= 10; ++oct)
    {
        const int root = c.rootPc + 12 * oct;
        const auto v = rootPositionAt (c, s, root);
        if (v.front() < 24 || v.back() > 108) continue;
        const double d = std::abs (meanOf (v) - (double) s.centre);
        if (d < bestDist - 1e-9) { bestDist = d; best = root; }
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
                               const Chord* home = nullptr, const VoiceOffsets* offsets = nullptr)
{
    std::vector<int> best;
    int offBass = -1;   // con voice leading apagado: el bajo una octava abajo de la fundamental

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
            // Posicion fundamental, ordenados como en el teclado: el i centrado en el registro
            // y cada grado por encima del i (del i al VII suben sin saltar)
            if (home != nullptr && ! s.fold)
            {
                const int homeRoot = centredRootPitch (*home, s);
                const int root = homeRoot + ((c.rootPc - home->rootPc) % 12 + 12) % 12;
                best = rootPositionAt (c, s, root);
                if (best.front() < 0 || best.back() > 127) best.clear();
                else offBass = root - 12;
            }
            if (best.empty())
                best = mostCentred (candidates (c, s, true), s.centre);
            break;
    }

    if (best.empty())   // no deberia pasar, por las dudas
        best = closeStack (selectTones (c), 0, (int) selectTones (c).size());

    previous = best;

    // Octava de cada nota del acorde (editor de voicing del pad); el bajo queda debajo de todo
    if (offsets != nullptr)
    {
        applyOffsets (c, best, *offsets);
        while (offBass >= 0 && offBass >= best.front()) offBass -= 12;
    }

    std::vector<int> out;
    if (s.bass)
        out.push_back (offBass >= 0 ? std::clamp (offBass, 0, 127) : bassNote (c, s.centre, best.front()));
    for (int x : best) out.push_back (std::clamp (x, 0, 127));
    std::sort (out.begin(), out.end());
    return out;
}

// ---------------------------------------------------------------------------
//  Ritmo
// ---------------------------------------------------------------------------
enum Rhythm { Sostenido = 0, Strum, Arpegio, numRhythms };

inline const char* rhythmName (int r)
{
    static const char* names[] = { "Sostenido", "Strum", "Arpegio" };
    return names[std::clamp (r, 0, (int) numRhythms - 1)];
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
        bool fold        = false;  // ajustar al registro: cada grado lo mas cerca posible del i
    };

    // Fundamental grave del arp para un grado: el i en la octava del registro y cada grado
    // por encima, en orden (del i al VII sin saltos). Con 'fold', lo mas cerca posible del i.
    inline int degreeBass (int key, int scale, int degree, const Settings& s)
    {
        const int tonic = 36 + 12 * std::clamp (s.reg, 0, 2) + ((key % 12) + 12) % 12;   // Grave: i en la octava 1, Medio: 2, Alto: 3
        int iv = scaleSteps (scale)[(size_t) std::clamp (degree, 0, 6)];
        if (s.fold && iv > 6) iv -= 12;
        return tonic + iv;
    }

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
        const int bass = degreeBass (key, scale, d, s);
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
            const int ref = pitchFor (0, degreeBass (key, scale, 0, s));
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
    //  Arpegiador: piano roll de hasta 32 pasos
    //  Filas = notas que usa algun color (Fund, 9na/2da, 3ra, 11na/4ta, 5ta, 7ma),
    //  de dos octavas abajo a dos octavas arriba de la fundamental del grado.
    //  Cada celda guarda el largo de la nota que empieza ahi (en cuartos de paso), 0 = nada.
    // =======================================================================
    constexpr int maxSteps = 16;
    constexpr int rollMinTone = -14, rollMaxTone = 14;   // en pasos de escala

    inline int toneOctave (int tone) { return tone >= 0 ? tone / 7 : -((-tone + 6) / 7); }
    inline int toneDegree (int tone) { return tone - 7 * toneOctave (tone); }   // 0..6

    // La 6ta no la usa ningun color: no tiene fila
    inline const std::vector<int>& rollTones()   // de abajo hacia arriba
    {
        static const std::vector<int> t = []
        {
            std::vector<int> v;
            for (int x = rollMinTone; x <= rollMaxTone; ++x) if (toneDegree (x) != 5) v.push_back (x);
            return v;
        }();
        return t;
    }
    inline int numRows() { return (int) rollTones().size(); }   // 25
    constexpr int maxRows = 25;
    inline int rowTone (int row) { return rollTones()[(size_t) std::clamp (row, 0, numRows() - 1)]; }
    inline int toneRow (int tone)
    {
        const auto& t = rollTones();
        for (int i = 0; i < (int) t.size(); ++i) if (t[(size_t) i] == tone) return i;
        return -1;
    }

    // Que notas tiene cada color (tal cual: en sus2 suena la 2da y no la 3ra)
    inline bool toneInColour (int tone, int colour)
    {
        const int d = toneDegree (tone);
        switch (colour)
        {
            case Septima: return d == 0 || d == 2 || d == 4 || d == 6;
            case Add9:    return d == 0 || d == 1 || d == 2 || d == 4;
            case Sus2:    return d == 0 || d == 1 || d == 4;
            case Sus4:    return d == 0 || d == 3 || d == 4;
            case Novena:  return d == 0 || d == 1 || d == 2 || d == 4 || d == 6;
            case Power:   return d == 0 || d == 4;
            case Add11:   return d == 0 || d == 2 || d == 3 || d == 4;
            case Triada:
            default:      return d == 0 || d == 2 || d == 4;
        }
    }

    // Nombre de una fila: el intervalo y una flecha por octava (↑ arriba, ↓ abajo). UTF-8.
    inline std::string toneName (int tone, int colour = Triada)
    {
        const int oct = toneOctave (tone);
        std::string name;
        switch (toneDegree (tone))
        {
            case 0: name = "Fund"; break;
            case 1: name = colour == Sus2 ? "2da" : "9na"; break;
            case 2: name = "3ra"; break;
            case 3: name = colour == Sus4 ? "4ta" : "11na"; break;
            case 4: name = "5ta"; break;
            case 5: name = "6ta"; break;
            default: name = "7ma"; break;
        }
        const char* up = "\xe2\x86\x91";
        const char* down = "\xe2\x86\x93";
        if (oct != 0) name += " ";
        for (int i = 0; i < std::abs (oct); ++i) name += oct > 0 ? up : down;
        return name;
    }

    // La nota como numero de intervalo: 1 (fundamental), 3, 5, 7, 9 (2 en sus2), 11 (4 en sus4)
    inline std::string toneNumber (int degree, int colour = Triada)
    {
        switch (degree)
        {
            case 0: return "1";
            case 1: return colour == Sus2 ? "2" : "9";
            case 2: return "3";
            case 3: return colour == Sus4 ? "4" : "11";
            case 4: return "5";
            case 5: return "6";
            default: return "7";
        }
    }

    // [paso][fila] = largo en cuartos de paso (4 = un paso entero), 0 = sin nota
    using Roll = std::array<std::array<uint8_t, maxRows>, maxSteps>;
    constexpr int maxLen4 = 4 * maxSteps;

    inline int defaultRoll (Roll& r)   // 16 pasos en la fundamental
    {
        for (auto& col : r) col.fill (0);
        const int f = toneRow (0);
        for (int i = 0; i < 16; ++i) r[(size_t) i][(size_t) f] = 4;
        return 16;
    }

    // Recorta las notas que se pisan dentro de una misma fila (la de antes termina donde empieza la otra)
    inline void fixOverlaps (Roll& r, int len)
    {
        len = std::clamp (len, 1, maxSteps);
        for (int row = 0; row < numRows(); ++row)
            for (int i = 0; i < len; ++i)
                if (int l = r[(size_t) i][(size_t) row])
                    for (int j = i + 1; j < len && j * 4 < i * 4 + l; ++j)
                        if (r[(size_t) j][(size_t) row]) { r[(size_t) i][(size_t) row] = (uint8_t) ((j - i) * 4); break; }
    }

    // ---- Funciones sobre el piano roll -------------------------------------
    enum Function { FnDuplicate = 0, FnMirror, FnRotateLeft, FnRotateRight, FnReverse, FnShuffle,
                    FnAllLegato, FnAllShort, FnOctaveUp, FnOctaveDown,
                    FnNotesUp, FnNotesDown, FnRandomNotes, FnRandomOctaves, FnRandomLengths, FnHalve,
                    FnInit, FnClear, numFunctions };

    inline const char* functionName (int f)
    {
        static const char* n[] = { "Duplicar", "Duplicar en espejo", "Rotar a la izquierda", "Rotar a la derecha",
                                   "Invertir el orden", "Mezclar", "Todos ligados", "Todos cortos",
                                   "Todo una octava arriba", "Todo una octava abajo",
                                   "Subir las notas (1 \xe2\x86\x92 3 \xe2\x86\x92 5...)", "Bajar las notas (5 \xe2\x86\x92 3 \xe2\x86\x92 1...)",
                                   "Notas al azar", "Octavas al azar", "Largos al azar", "Mitad (quedan los primeros pasos)",
                                   "Reiniciar", "Borrar todo" };
        return n[std::clamp (f, 0, (int) numFunctions - 1)];
    }

    // Aplica la funcion a los primeros 'len' pasos. Devuelve el largo nuevo.
    inline int apply (int fn, Roll& g, int len, unsigned seed = 1)
    {
        len = std::clamp (len, 1, maxSteps);
        const int rows = numRows();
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
                fixOverlaps (g, n);
                return n;
            }
            case FnRotateLeft:  std::rotate (g.begin(), g.begin() + 1, g.begin() + len);       fixOverlaps (g, len); return len;
            case FnRotateRight: std::rotate (g.begin(), g.begin() + len - 1, g.begin() + len); fixOverlaps (g, len); return len;
            case FnReverse:     std::reverse (g.begin(), g.begin() + len);                     fixOverlaps (g, len); return len;
            case FnShuffle:
            {
                unsigned x = seed ? seed : 1u;
                for (int i = len - 1; i > 0; --i)
                {
                    x = x * 1664525u + 1013904223u;
                    std::swap (g[(size_t) i], g[(size_t) ((x >> 16) % (unsigned) (i + 1))]);
                }
                fixOverlaps (g, len);
                return len;
            }
            case FnAllLegato:   // cada nota dura hasta que empieza la siguiente (en cualquier fila)
                for (int i = 0; i < len; ++i)
                {
                    int next = i + 1;
                    while (next < len && std::all_of (g[(size_t) next].begin(), g[(size_t) next].begin() + rows,
                                                      [] (uint8_t v) { return v == 0; })) ++next;
                    for (int r = 0; r < rows; ++r)
                        if (g[(size_t) i][(size_t) r]) g[(size_t) i][(size_t) r] = (uint8_t) ((next - i) * 4);
                }
                return len;
            case FnAllShort:
                for (int i = 0; i < len; ++i)
                    for (int r = 0; r < rows; ++r)
                        if (g[(size_t) i][(size_t) r]) g[(size_t) i][(size_t) r] = 2;
                return len;
            case FnOctaveUp: case FnOctaveDown:
            {
                const int d = fn == FnOctaveUp ? 7 : -7;
                Roll out {};
                for (int i = 0; i < maxSteps; ++i)
                    for (int r = 0; r < rows; ++r)
                        if (int l = g[(size_t) i][(size_t) r])
                        {
                            const int to = toneRow (rowTone (r) + d);
                            if (to < 0) return len;   // algo se iria de rango: no se mueve nada
                            out[(size_t) i][(size_t) to] = (uint8_t) l;
                        }
                g = out;
                return len;
            }
            case FnClear:
                for (auto& col : g) col.fill (0);
                return len;
            case FnInit:
            default:
                return defaultRoll (g);
        }
    }

    // ---- Formato anterior (un tono por paso) -> piano roll -----------------
    struct LegacyStep { bool on = true; int tone = 0, len4 = 4, mod = 0; };
    enum LegacyModifier { ModNone = 0, ModOctUp, ModTwoOctUp, ModOctDown, ModChord, ModLowest, ModHighest };

    inline LegacyStep unpackLegacy (uint32_t v)
    {
        LegacyStep st;
        st.on   = (v & 1u) != 0;
        st.tone = (int) ((v >> 1) & 127u) - ((v & 0x80000000u) != 0 ? 32 : 0);
        st.len4 = std::clamp ((int) ((v >> 8) & 31u), 1, 16);
        st.mod  = (int) ((v >> 13) & 15u);
        return st;
    }

    inline Roll rollFromLegacy (const std::vector<uint32_t>& packed)
    {
        Roll r {};
        auto put = [&r] (int step, int tone, int len4)
        {
            if (toneDegree (tone) == 5) tone -= 1;          // la 6ta no existe: la 5ta
            const int row = toneRow (std::clamp (tone, rollMinTone, rollMaxTone));
            if (row >= 0) r[(size_t) step][(size_t) row] = (uint8_t) std::clamp (len4, 1, maxLen4);
        };
        for (int i = 0; i < (int) packed.size() && i < maxSteps; ++i)
        {
            const auto st = unpackLegacy (packed[(size_t) i]);
            if (! st.on) continue;
            switch (st.mod)
            {
                case ModOctUp:    put (i, st.tone + 7, st.len4);  break;
                case ModTwoOctUp: put (i, st.tone + 14, st.len4); break;
                case ModOctDown:  put (i, st.tone - 7, st.len4);  break;
                case ModChord:    for (int t : { 0, 2, 4 }) put (i, t, st.len4); break;
                case ModLowest:   put (i, 0, st.len4); break;
                case ModHighest:  put (i, 4, st.len4); break;
                default:          put (i, st.tone, st.len4); break;   // Dividir: una sola nota
            }
        }
        return r;
    }

    // Texto <-> piano roll ("paso:fila:largo,...") para el estado y los presets
    inline std::string rollToString (const Roll& r)
    {
        std::string out;
        for (int i = 0; i < maxSteps; ++i)
            for (int row = 0; row < numRows(); ++row)
                if (int l = r[(size_t) i][(size_t) row])
                {
                    if (! out.empty()) out += ",";
                    out += std::to_string (i) + ":" + std::to_string (rowTone (row)) + ":" + std::to_string (l);
                }
        return out;
    }

    inline Roll rollFromString (const std::string& s)
    {
        Roll r {};
        size_t pos = 0;
        while (pos < s.size())
        {
            size_t end = s.find (',', pos);
            if (end == std::string::npos) end = s.size();
            int step = 0, tone = 0, len = 0;
            if (std::sscanf (s.substr (pos, end - pos).c_str(), "%d:%d:%d", &step, &tone, &len) == 3)
            {
                const int row = toneRow (tone);
                if (row >= 0 && step >= 0 && step < maxSteps && len > 0)
                    r[(size_t) step][(size_t) row] = (uint8_t) std::clamp (len, 1, maxLen4);
            }
            pos = end + 1;
        }
        return r;
    }

    // =======================================================================
    //  Arpegiador por renglones (tipo Spire / Electrax): cada paso tiene
    //  Paso (prendido/apagado), Nota (Fund, 9na, 3ra, 11na, 5ta, 7ma),
    //  Octava (-2..+2) y Largo (25%, 50%, 75%, 100% o ligado al siguiente).
    // =======================================================================
    constexpr int lenLegato = 5;   // largo "ligado": dura hasta el proximo paso prendido
    struct LaneStep
    {
        bool on = true;
        int note = 0;      // grado dentro del acorde: 0 Fund, 1 9na/2da, 2 3ra, 3 11na/4ta, 4 5ta, 6 7ma
        int octave = 0;    // -2..+2
        int len = 4;       // 1..4 cuartos de paso, 5 = ligado
        bool operator== (const LaneStep& o) const { return on == o.on && note == o.note && octave == o.octave && len == o.len; }
        bool operator!= (const LaneStep& o) const { return ! (*this == o); }
    };
    using Lanes = std::array<LaneStep, maxSteps>;

    inline const std::vector<int>& laneNotes() { static const std::vector<int> n { 0, 1, 2, 3, 4, 6 }; return n; }
    inline int laneTone (const LaneStep& st) { return st.note + 7 * st.octave; }

    inline LaneStep sanitize (LaneStep st)
    {
        if (st.note < 0 || st.note > 6 || st.note == 5) st.note = st.note == 5 ? 4 : 0;
        st.octave = std::clamp (st.octave, -2, 2);
        st.len = std::clamp (st.len, 1, lenLegato);
        return st;
    }

    inline int defaultLanes (Lanes& l)   // 16 pasos en la fundamental
    {
        for (int i = 0; i < maxSteps; ++i) l[(size_t) i] = LaneStep { i < 16, 0, 0, 4 };
        return 16;
    }

    // Notas del color en orden (para recorrerlas arrastrando)
    inline std::vector<int> colourNotes (int colour)
    {
        std::vector<int> v;
        for (int d : laneNotes()) if (toneInColour (d, colour)) v.push_back (d);
        return v;
    }

    // colour: color del acorde que se esta editando (para subir/bajar y las notas al azar); -1 = todas
    inline int applyLanes (int fn, Lanes& g, int len, unsigned seed = 1, int colour = -1)
    {
        len = std::clamp (len, 1, maxSteps);
        unsigned x = seed ? seed : 1u;
        auto rnd = [&x] (int n) { x = x * 1664525u + 1013904223u; return (int) ((x >> 16) % (unsigned) std::max (1, n)); };
        std::vector<int> notes = colour >= 0 ? colourNotes (colour) : laneNotes();
        if (notes.empty()) notes = laneNotes();
        switch (fn)
        {
            case FnNotesUp: case FnNotesDown:   // cada nota pasa a la siguiente (o anterior) del acorde
            {
                const int d = fn == FnNotesUp ? 1 : -1;
                const int n = (int) notes.size();
                auto moved = [&] (const LaneStep& st, LaneStep& out)
                {
                    auto it = std::find (notes.begin(), notes.end(), st.note);
                    int idx = it == notes.end() ? 0 : (int) (it - notes.begin());
                    int oct = st.octave;
                    idx += d;
                    if (idx >= n) { idx = 0; ++oct; }
                    if (idx < 0)  { idx = n - 1; --oct; }
                    out = st; out.note = notes[(size_t) idx]; out.octave = oct;
                    return std::abs (oct) <= 2;
                };
                for (int i = 0; i < len; ++i)   // si alguna se sale del rango, no se mueve nada
                {
                    LaneStep t;
                    if (g[(size_t) i].on && ! moved (g[(size_t) i], t)) return len;
                }
                for (int i = 0; i < len; ++i) if (g[(size_t) i].on) moved (g[(size_t) i], g[(size_t) i]);
                return len;
            }
            case FnRandomNotes:
                for (int i = 0; i < len; ++i) if (g[(size_t) i].on) g[(size_t) i].note = notes[(size_t) rnd ((int) notes.size())];
                return len;
            case FnRandomOctaves:   // casi siempre 0, a veces +1 o -1
                for (int i = 0; i < len; ++i)
                    if (g[(size_t) i].on) { const int r = rnd (6); g[(size_t) i].octave = r < 4 ? 0 : (r == 4 ? 1 : -1); }
                return len;
            case FnRandomLengths:
            {
                static const int opts[] = { 1, 2, 3, 4, 4, lenLegato };
                for (int i = 0; i < len; ++i) if (g[(size_t) i].on) g[(size_t) i].len = opts[rnd (6)];
                return len;
            }
            case FnHalve: return std::max (1, len / 2);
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
            case FnRotateLeft:  std::rotate (g.begin(), g.begin() + 1, g.begin() + len);       return len;
            case FnRotateRight: std::rotate (g.begin(), g.begin() + len - 1, g.begin() + len); return len;
            case FnReverse:     std::reverse (g.begin(), g.begin() + len);                     return len;
            case FnShuffle:
                for (int i = len - 1; i > 0; --i) std::swap (g[(size_t) i], g[(size_t) rnd (i + 1)]);
                return len;
            case FnAllLegato: for (int i = 0; i < len; ++i) g[(size_t) i].len = lenLegato; return len;
            case FnAllShort:  for (int i = 0; i < len; ++i) g[(size_t) i].len = 2;         return len;
            case FnOctaveUp: case FnOctaveDown:
            {
                const int d = fn == FnOctaveUp ? 1 : -1;
                for (int i = 0; i < len; ++i)
                    if (g[(size_t) i].on && std::abs (g[(size_t) i].octave + d) > 2) return len;   // no entra: no se mueve
                for (int i = 0; i < len; ++i) if (g[(size_t) i].on) g[(size_t) i].octave += d;
                return len;
            }
            case FnClear: for (auto& st : g) st.on = false; return len;
            case FnInit:
            default:      return defaultLanes (g);
        }
    }

    // Texto <-> renglones ("on:nota:octava:largo,..." para los 32 pasos)
    inline std::string lanesToString (const Lanes& l)
    {
        std::string out;
        for (int i = 0; i < maxSteps; ++i)
        {
            const auto& st = l[(size_t) i];
            if (i) out += ",";
            out += std::to_string (st.on ? 1 : 0) + ":" + std::to_string (st.note) + ":"
                 + std::to_string (st.octave) + ":" + std::to_string (st.len);
        }
        return out;
    }

    inline Lanes lanesFromString (const std::string& s)
    {
        Lanes l {};
        for (auto& st : l) st = LaneStep { false, 0, 0, 4 };
        size_t pos = 0;
        int i = 0;
        while (pos <= s.size() && i < maxSteps && ! s.empty())
        {
            size_t end = s.find (',', pos);
            if (end == std::string::npos) end = s.size();
            int on = 0, note = 0, oct = 0, len = 4;
            if (std::sscanf (s.substr (pos, end - pos).c_str(), "%d:%d:%d:%d", &on, &note, &oct, &len) == 4)
                l[(size_t) i] = sanitize ({ on != 0, note, oct, len });
            ++i;
            pos = end + 1;
        }
        return l;
    }

    // Piano roll (version anterior) -> renglones: en cada paso queda la nota mas aguda
    inline Lanes lanesFromRoll (const Roll& r)
    {
        Lanes l {};
        for (int i = 0; i < maxSteps; ++i)
        {
            l[(size_t) i] = LaneStep { false, 0, 0, 4 };
            for (int row = numRows() - 1; row >= 0; --row)
                if (const int len4 = r[(size_t) i][(size_t) row])
                {
                    const int tone = rowTone (row);
                    l[(size_t) i] = sanitize ({ true, toneDegree (tone), toneOctave (tone), len4 > 4 ? lenLegato : len4 });
                    break;
                }
        }
        return l;
    }

    // Velocidades del arpegiador (en negras por paso)
    inline const std::vector<std::pair<const char*, double>>& rates()
    {
        static const std::vector<std::pair<const char*, double>> r {
            { "1/32", 0.125 }, { "1/16T", 1.0 / 6.0 }, { "1/16", 0.25 },
            { "1/8T", 1.0 / 3.0 }, { "1/8", 0.5 }, { "1/4", 1.0 } };
        return r;
    }

    struct Hit { int note; double start; double dur; };
} // namespace arp

} // namespace chord
