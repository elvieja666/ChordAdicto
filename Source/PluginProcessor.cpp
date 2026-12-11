#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // Renglon "Registro" de cada pad
    enum Placement { PlaceNormal = 0, PlaceVoiceLeading, numPlacements };
    bool isVoiceLeading (int p) { return p == PlaceVoiceLeading; }

    // Octava de cada funcion del acorde (-2..+2), 3 bits por funcion
    int packVoicing (const chord::VoiceOffsets& o)
    {
        int v = 0;
        for (int r = 0; r < 7; ++r) v |= (juce::jlimit (-2, 2, o[(size_t) r]) + 2) << (3 * r);
        return v;
    }
    chord::VoiceOffsets unpackVoicing (int v)
    {
        chord::VoiceOffsets o {};
        for (int r = 0; r < 7; ++r) o[(size_t) r] = juce::jlimit (-2, 2, ((v >> (3 * r)) & 7) - 2);
        return o;
    }
    const int neutralVoicing = packVoicing ({});


    const juce::StringArray keyNames { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    const juce::StringArray triggerOctaves { "C1", "C2", "C3", "C4" };   // como en Logic: C3 = 60

    // Que hacen las teclas negras (C# D# F# G# A#)
    enum BlackKeyMode { BlackPentatonic = 0, BlackBass, BlackBorrowed, BlackThru, BlackOff, numBlackKeyModes };
    const juce::StringArray blackKeyModes { juce::String::fromUTF8 ("Pentat\xc3\xb3nica"), "Bajo del acorde",
                                            "Acordes prestados", "Pasan tal cual", "Apagadas" };

    // Indice de la tecla negra (C#=0, D#=1, F#=2, G#=3, A#=4), -1 si es blanca
    int blackKeyIndex (int pc)
    {
        static const int map[12] = { -1, 0, -1, 1, -1, -1, 2, -1, 3, -1, 4, -1 };
        return map[pc];
    }

    // Acordes prestados: { semitonos desde la tonica, menor? } para cada tecla negra
    struct Borrowed { int offset; bool minor; const char* name; };
    const Borrowed borrowedMajor[5] = { { 1, false, "bII" }, { 3, false, "bIII" }, { 5, true, "iv" },
                                        { 8, false, "bVI" }, { 10, false, "bVII" } };
    const Borrowed borrowedMinor[5] = { { 1, false, "bII" }, { 5, false, "IV" }, { 7, false, "V" },
                                        { 0, false, "I" },   { 2, false, "II" } };

    juce::StringArray namesOf (int count, const char* (*fn) (int))
    {
        juce::StringArray s;
        for (int i = 0; i < count; ++i) s.add (juce::String::fromUTF8 (fn (i)));
        return s;
    }

    juce::String degreeId (const char* prefix, int degree) { return juce::String (prefix) + juce::String (degree + 1); }

    // Teclas blancas -> grado (C=I, D=ii, ...). -1 si es negra.
    int whiteKeyIndex (int pc)
    {
        static const int map[12] = { 0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6 };
        return map[pc];
    }
}

// ============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout ChordAdictoProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    auto choice = [&] (const String& id, const String& name, const StringArray& items, int def)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto toggle = [&] (const String& id, const String& name, bool def)
    { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };

    choice ("key",     "Tonica",  keyNames, 9);
    choice ("scale",   "Escala",  namesOf (chord::numScales, chord::scaleName), chord::Menor);
    choice ("trigOct", "Octava de acordes", triggerOctaves, 1);
    toggle ("majorV",  "V mayor", false);
    toggle ("scaleLock", "Solo escala", false);
    choice ("blackKeys", "Teclas negras", blackKeyModes, BlackPentatonic);

    // Color de cada pad (el selector "todos" de la interfaz los cambia a todos juntos)
    const auto colours = namesOf (chord::numColours, chord::colourName);
    const auto rhythms = namesOf (chord::numRhythms, chord::rhythmName);
    for (int d = 0; d < numDegrees; ++d)
    {
        choice (degreeId ("chordCol", d), "Color " + String (d + 1), colours, chord::Triada);
        choice (degreeId ("rhy", d), "Ritmo " + String (d + 1), rhythms, chord::Sostenido);
        toggle (degreeId ("place", d), "Voice leading " + String (d + 1), false);   // apagado = Normal
        toggle (degreeId ("open", d), "Abierto " + String (d + 1), false);
        toggle (degreeId ("bass", d), "Bajo " + String (d + 1), true);
    }


    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "strum", 1 }, "Strum",
        NormalisableRange<float> (5.0f, 150.0f, 1.0f), 30.0f, AudioParameterFloatAttributes().withLabel ("ms")
            .withStringFromValueFunction ([] (float v, int) { return String ((int) v) + " ms"; })));
    choice ("strumDir", "Direccion", { "Arriba", "Abajo" }, 0);
    // Strum sincronizado al tempo: la separacion entre notas es una figura en vez de milisegundos
    toggle ("strumSync", "Strum sincronizado", false);
    {
        StringArray divs;
        for (int i = 0; i < numStrumDivs; ++i) divs.add (strumDivName (i));
        choice ("strumDiv", "Strum (figura)", divs, 2);   // 1/64: a 120 BPM son 31 ms, como el valor por defecto
    }

    // Arpegiador por pasos
    StringArray arpRates;
    for (auto& rt : chord::arp::rates()) arpRates.add (rt.first);
    choice ("arpRate",    "Arp velocidad", arpRates, 2);
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "arpSteps", 1 }, "Arp pasos", 1, chord::arp::maxSteps, 16));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "arpOctaves", 1 }, "Arp octavas", 1, 4, 1));
    choice ("arpReg",     "Arp registro", namesOf (3, chord::arp::registerName), 1);
    toggle ("arpLatch",   "Arp latch", false);

    return l;
}

ChordAdictoProcessor::~ChordAdictoProcessor()
{
}

ChordAdictoProcessor::ChordAdictoProcessor()
    : AudioProcessor (BusesProperties()),
      apvts (*this, nullptr, "ChordAdicto", createLayout())
{
    for (auto& v : padVoicing) v.store (neutralVoicing);
    for (auto& m : padManual) m.store (0);
    raw.reserve (2048);

    chord::arp::Lanes l {};
    chord::arp::defaultLanes (l);
    loadLanes (l);
}

// ============================================================================
ChordAdictoProcessor::Settings ChordAdictoProcessor::readSettings() const
{
    auto get = [this] (const juce::String& id) { return apvts.getRawParameterValue (id)->load(); };
    Settings s;
    s.key          = (int) get ("key");
    s.scale        = (int) get ("scale");
    // Los acordes se tocan siempre en la octava de C3 (60-71). "Octava de acordes" elige en que octava
    // suenan (C2 = sin cambio), asi no hay que moverse por el teclado.
    s.triggerBase  = triggerKeysBase;
    s.scaleLock    = get ("scaleLock") > 0.5f;
    s.soundShift   = 12 * ((int) get ("trigOct") - 1);
    s.majorV       = get ("majorV") > 0.5f;
    s.blackKeys    = (int) get ("blackKeys");
    for (int d = 0; d < numDegrees; ++d)
    {
        s.colour[(size_t) d] = (int) get (degreeId ("chordCol", d));
        s.rhythm[(size_t) d] = (int) get (degreeId ("rhy", d));
        s.placement[(size_t) d] = juce::jlimit (0, numPlacements - 1, (int) get (degreeId ("place", d)));
        s.bass[(size_t) d] = get (degreeId ("bass", d)) > 0.5f;
    }
    s.homeColour = s.colour[0];
    for (int d = 0; d < numDegrees; ++d)
    {
        s.noteOctaves[(size_t) d] = padVoicing[(size_t) d].load();
        s.open[(size_t) d] = get (degreeId ("open", d)) > 0.5f;
        s.manual[(size_t) d] = padManual[(size_t) d].load();
    }
    s.voicing.centre    = 60;   // fijo (C3): la altura se cambia con la octava del teclado y el renglon Registro de cada pad
    s.voicing.open      = false;   // "Abierto" lo aplica totalOffsets en las notas automaticas
    s.voicing.bass      = s.bass[0];   // por acorde: lo pone voiceFor (este queda para los acordes prestados, como el i)
    s.voicing.leading   = chord::LeadOff;   // se define por acorde (renglon Registro)
    s.voicing.fold      = false;
    s.strumMs   = get ("strum");
    if (get ("strumSync") > 0.5f)   // figura -> ms con el tempo del proyecto
        s.strumMs = strumDivBeats ((int) get ("strumDiv")) * 60000.0 / juce::jmax (1.0, lastBpm.load());
    s.strumDown = get ("strumDir") > 0.5f;

    s.arp.reg         = (int) get ("arpReg");
    s.arp.commonTones = false;   // se define por acorde (renglon Registro)
    s.arp.majorV      = s.majorV;
    s.arp.fold        = false;
    s.arpStepBeats    = chord::arp::rates()[(size_t) juce::jlimit (0, (int) chord::arp::rates().size() - 1, (int) get ("arpRate"))].second;
    s.arpSteps        = juce::jlimit (1, chord::arp::maxSteps, (int) get ("arpSteps"));
    s.arpOctaves      = juce::jlimit (1, 4, (int) get ("arpOctaves"));
    s.arpLatch        = get ("arpLatch") > 0.5f;
    return s;
}

juce::String ChordAdictoProcessor::chordNameFor (int degree) const
{
    const auto s = readSettings();
    return chord::chordName (chord::buildChord (s.key, s.scale, degree, s.colour[(size_t) degree], s.majorV));
}

juce::String ChordAdictoProcessor::romanFor (int degree) const
{
    const auto s = readSettings();
    return juce::String::fromUTF8 (chord::romanNumeral (s.key, s.scale, degree, s.majorV).c_str());
}

// ---- Voicing por pad (octava de cada nota del acorde) --------------------------
// Cada nota del acorde es automatica (la acomodan Voice leading y Abierto) o tuya (queda en la
// octava que elegiste, respecto de la posicion fundamental, y lo automatico ya no la mueve).
int ChordAdictoProcessor::padOffset (int degree, int role) const
{
    if (degree < 0 || degree >= numDegrees || role < 0 || role > 6) return 0;
    return isManual (degree, role) ? unpackVoicing (padVoicing[(size_t) degree].load())[(size_t) role]
                                   : autoOffset (degree, role);
}

bool ChordAdictoProcessor::isManual (int degree, int role) const
{
    return degree >= 0 && degree < numDegrees && role >= 0 && role <= 6
        && ((padManual[(size_t) degree].load() >> role) & 1) != 0;
}

int ChordAdictoProcessor::autoOffset (int degree, int role) const
{
    if (degree < 0 || degree >= numDegrees || role < 0 || role > 6) return 0;
    auto s = readSettings();
    s.manual[(size_t) degree] = 0;
    return juce::jlimit (-2, 2, totalOffsets (s, degree)[(size_t) role] + vlOffsets (s, degree)[(size_t) role]);
}

// Cuantas octavas corre el Voice leading cada nota respecto de la posicion fundamental.
chord::VoiceOffsets ChordAdictoProcessor::vlOffsets (const Settings& s0, int degree) const
{
    chord::VoiceOffsets out {};
    if (degree < 0 || degree >= numDegrees || ! isVoiceLeading (s0.placement[(size_t) degree])) return out;
    auto s = s0;
    s.bass[(size_t) degree] = false;
    s.open[(size_t) degree] = false;
    s.manual[(size_t) degree] = 0;
    s.soundShift = 0;
    const auto ch = chord::buildChord (s.key, s.scale, degree, s.colour[(size_t) degree], s.majorV);
    std::array<int, 7> vl, normal;
    vl.fill (-1); normal.fill (-1);
    std::vector<int> prev;
    for (int n : voiceFor (s, degree, prev)) if (const int r = chord::roleOfNote (ch, n); r >= 0 && r <= 6) vl[(size_t) r] = n;
    s.placement[(size_t) degree] = PlaceNormal;
    prev.clear();
    for (int n : voiceFor (s, degree, prev)) if (const int r = chord::roleOfNote (ch, n); r >= 0 && r <= 6) normal[(size_t) r] = n;
    for (size_t r = 0; r < 7; ++r)
        if (vl[r] >= 0 && normal[r] >= 0) out[r] = (int) std::floor ((vl[r] - normal[r]) / 12.0 + 0.5);
    return out;
}

void ChordAdictoProcessor::setPadOffset (int degree, int role, int octave)
{
    if (degree < 0 || degree >= numDegrees || role < 0 || role > 6) return;
    auto o = unpackVoicing (padVoicing[(size_t) degree].load());
    o[(size_t) role] = juce::jlimit (-2, 2, octave);
    padVoicing[(size_t) degree] = packVoicing (o);
    padManual[(size_t) degree] = padManual[(size_t) degree].load() | (1 << role);
    ++voicingVersion;
}

void ChordAdictoProcessor::setAuto (int degree, int role)
{
    if (degree < 0 || degree >= numDegrees || role < 0 || role > 6) return;
    padManual[(size_t) degree] = padManual[(size_t) degree].load() & ~(1 << role);
    auto o = unpackVoicing (padVoicing[(size_t) degree].load());
    o[(size_t) role] = 0;
    padVoicing[(size_t) degree] = packVoicing (o);
    ++voicingVersion;
}

void ChordAdictoProcessor::resetPadVoicing (int degree)
{
    if (degree < 0 || degree >= numDegrees) return;
    padVoicing[(size_t) degree] = neutralVoicing;   // todas las notas vuelven a automatico
    padManual[(size_t) degree] = 0;
    ++voicingVersion;
}

bool ChordAdictoProcessor::padVoicingEdited (int degree) const
{
    return degree >= 0 && degree < numDegrees && padManual[(size_t) degree].load() != 0;
}

std::vector<ChordAdictoProcessor::VoicedNote> ChordAdictoProcessor::padVoicingNotes (int degree) const
{
    std::vector<VoicedNote> out;
    if (degree < 0 || degree >= numDegrees) return out;
    const auto s = readSettings();
    std::vector<int> prev;
    const auto notes = voiceFor (s, degree, prev);
    const auto ch = chord::buildChord (s.key, s.scale, degree, s.colour[(size_t) degree], s.majorV);
    for (size_t i = 0; i < notes.size(); ++i)
        out.push_back ({ notes[i], (s.bass[(size_t) degree] && i == 0) ? -1 : chord::roleOfNote (ch, notes[i]) });
    return out;
}

// Botones rapidos: mueven una nota de octava (esa nota pasa a ser tuya)
void ChordAdictoProcessor::padVoicingAction (int degree, int action)
{
    auto notes = padVoicingNotes (degree);
    notes.erase (std::remove_if (notes.begin(), notes.end(), [] (const VoicedNote& n) { return n.role < 0; }), notes.end());
    if (notes.empty()) return;
    auto bump = [this, degree] (int role, int d) { setPadOffset (degree, role, padOffset (degree, role) + d); };
    switch (action)
    {
        case InvertUp:   bump (notes.front().role, 1);  break;   // la mas grave pasa arriba
        case InvertDown: bump (notes.back().role, -1);  break;   // la mas aguda pasa abajo
        case OpenDrop2:  if (notes.size() >= 3) bump (notes[notes.size() - 2].role, -1); break;   // la segunda de arriba baja
        default:         resetPadVoicing (degree); break;
    }
}

// "Abierto": mira el acorde como lo deja el Voice leading (sin tus notas) y baja una octava la
// segunda nota desde arriba (drop 2). Si esa nota es tuya, no la toca.
int ChordAdictoProcessor::openRoleFor (const Settings& s, int degree) const
{
    if (degree < 0 || degree >= numDegrees || ! s.open[(size_t) degree]) return -1;
    auto t = s;
    t.open[(size_t) degree] = false;
    t.manual[(size_t) degree] = 0;
    t.bass[(size_t) degree] = false;
    t.soundShift = 0;
    std::vector<int> prev;
    const auto notes = voiceFor (t, degree, prev);
    if (notes.size() < 3) return -1;
    const auto ch = chord::buildChord (s.key, s.scale, degree, s.colour[(size_t) degree], s.majorV);
    return chord::roleOfNote (ch, notes[notes.size() - 2]);
}

// Lo que se le suma al voicing del Registro: Abierto en las notas automaticas; en las tuyas, lo
// necesario para que queden donde las pusiste (descontando lo que las movio el voice leading).
chord::VoiceOffsets ChordAdictoProcessor::totalOffsets (const Settings& s, int degree) const
{
    degree = juce::jlimit (0, numDegrees - 1, degree);
    chord::VoiceOffsets o {};
    const int mask = s.manual[(size_t) degree];
    if (const int r = openRoleFor (s, degree); r >= 0 && r <= 6 && ((mask >> r) & 1) == 0)
        o[(size_t) r] = -1;
    if (mask != 0)
    {
        const auto user = unpackVoicing (s.noteOctaves[(size_t) degree]);
        const auto vl = vlOffsets (s, degree);
        for (size_t r = 0; r < 7; ++r)
            if ((mask >> r) & 1) o[r] = user[r] - vl[r];
    }
    return o;
}

int ChordAdictoProcessor::activeChordCount() const
{
    int n = 0;
    for (auto& c : chords) n += c.used ? 1 : 0;
    return n;
}

bool ChordAdictoProcessor::usesFlats() const
{
    const auto s = readSettings();
    return chord::buildChord (s.key, s.scale, 0, chord::Triada).flats;
}

int ChordAdictoProcessor::colourFor (int degree) const { return readSettings().colour[(size_t) degree]; }
int ChordAdictoProcessor::rhythmFor (int degree) const { return readSettings().rhythm[(size_t) degree]; }
int ChordAdictoProcessor::triggerBaseNote() const      { return readSettings().triggerBase; }

// ============================================================================
void ChordAdictoProcessor::prepareToPlay (double sr, int)
{
    sampleRateHz = sr > 0 ? sr : 44100.0;
    reset();
}

void ChordAdictoProcessor::releaseResources() { reset(); }

void ChordAdictoProcessor::reset()
{
    for (auto& c : chords) c.used = false;
    for (auto& ch : noteCount) ch.fill (0);
    for (auto& ch : keyRoute) ch.fill (RouteNone);
    soundingNotes[0] = 0;
    soundingNotes[1] = 0;
    previousVoicing.clear();
    activeDegreeMask = 0;
    uiFifo.reset();
}

void ChordAdictoProcessor::uiPress (int degree)
{
    const auto scope = uiFifo.write (1);
    if (scope.blockSize1 > 0) uiEvents[(size_t) scope.startIndex1] = degree + 1;
}

void ChordAdictoProcessor::uiRelease (int degree)
{
    const auto scope = uiFifo.write (1);
    if (scope.blockSize1 > 0) uiEvents[(size_t) scope.startIndex1] = -(degree + 1);
}

// ============================================================================
//  Salida de notas
// ============================================================================
void ChordAdictoProcessor::emitNote (int pos, bool on, int channel, int note, int velocity)
{
    if (raw.size() < raw.capacity())
        raw.push_back ({ pos, on ? 1 : 0, channel, note, velocity, {} });
}

void ChordAdictoProcessor::updateDegreeMask()
{
    uint32_t m = 0;
    for (auto& c : chords)
        if (c.used && c.degree >= 0 && ! c.releasing) m |= 1u << c.degree;
    activeDegreeMask = m;
}

void ChordAdictoProcessor::pressChord (int id, int channel, int degree, int velocity, int pos,
                                       const Settings& s, BlockTiming& t, bool fromUser, int transpose)
{
    juce::ignoreUnused (fromUser);
    releaseChord (id, pos, true);

    // Latch: el arp anterior que quedo sonando se suelta cuando tocas otro acorde
    for (auto& o : chords)
        if (o.used && o.latched) releaseChord (o.id, pos, true);

    ActiveChord* c = nullptr;
    for (auto& slot : chords) if (! slot.used) { c = &slot; break; }
    if (c == nullptr) return;

    const auto notes = voiceFor (s, degree, previousVoicing);

    *c = ActiveChord {};
    c->used = true;
    c->id = id;
    c->channel = channel;
    c->degree = degree;
    c->rhythm = s.rhythm[(size_t) degree];
    c->colour = s.colour[(size_t) degree];
    c->placement = s.placement[(size_t) degree];
    arpDegree = degree;   // el piano roll del arp muestra el color del ultimo acorde tocado
    c->velocity = velocity;
    c->transpose = transpose;
    for (int n : notes)
        if (c->numNotes < maxNotes && n + transpose >= 0 && n + transpose <= 127)
            c->notes[(size_t) c->numNotes++] = n + transpose;


    switch (c->rhythm)
    {
        case chord::Strum:
        {
            const double gap = s.strumMs * 0.001 * sampleRateHz;
            for (int i = 0; i < c->numNotes; ++i)
            {
                const int order = s.strumDown ? (c->numNotes - 1 - i) : i;
                c->onTime[(size_t) order] = sampleCounter + pos + (juce::int64) std::llround (gap * i);
            }
            break;
        }
        case chord::Arpegio:
        {
            bool otherClocked = false;
            for (auto& o : chords)
                if (o.used && &o != c && o.rhythm == chord::Arpegio) otherClocked = true;

            // Un solo arp a la vez: el acorde nuevo reemplaza a los otros arps (tecla todavia apretada,
            // recien soltada o en latch); el reloj sigue, asi el ritmo no se corta
            for (auto& o : chords)
                if (o.used && &o != c && o.rhythm == chord::Arpegio)
                {
                    arpNotesOff (o, pos);
                    o.used = false;
                }

            // Sin transporte: el arp arranca justo cuando tocas
            if (! t.playing && ! otherClocked)
                t.ppqStart = -pos / t.samplesPerBeat;

            c->pressPpq = t.ppqAt (pos);
            c->prevPpqEnd = t.ppqStart;
            arpDegree = degree;

            // Si tocas apenas despues de un paso, ese paso suena igual (desde ahora)
            const double len = s.arpStepBeats;
            const double k = std::floor (c->pressPpq / len + 1e-9);
            const double start = k * len;
            const bool fireNow = c->pressPpq - start < juce::jmin (0.125, len * 0.5);
            // El patron arranca del paso 1 en el paso de la grilla donde tocaste (o el siguiente)
            c->patternOrigin = (long long) k + (fireNow ? 0 : 1);
            if (fireNow)
            {
                queueArpStep (*c, s, (long long) k, c->pressPpq);
                c->lastFiredPpq = start;
            }
            break;
        }
        case chord::Sostenido:
        default:
            for (int i = 0; i < c->numNotes; ++i)
            {
                emitNote (pos, true, channel, c->notes[(size_t) i], velocity);
                c->sounded[(size_t) i] = true;
            }
            break;
    }

    updateDegreeMask();
}

// "Solo escala": corre la nota a la de la escala mas cercana (si empata, a la de abajo)
int ChordAdictoProcessor::snapToScale (const Settings& s, int note)
{
    auto inScale = [&s] (int n)
    {
        const int pc = ((n - s.key) % 12 + 12) % 12;
        for (int st : chord::scaleSteps (s.scale)) if (st == pc) return true;
        return s.majorV && s.scale != chord::Mayor && pc == 11;   // con V mayor, la sensible tambien
    };
    for (int d = 0; d <= 6; ++d)
    {
        if (note - d >= 0 && inScale (note - d)) return note - d;
        if (note + d <= 127 && inScale (note + d)) return note + d;
    }
    return note;
}

// Notas de una tecla negra: pentatonica, bajo del ultimo acorde o acorde prestado
std::vector<int> ChordAdictoProcessor::blackKeyNotes (const Settings& s, int note) const
{
    const int idx = blackKeyIndex (note % 12);
    if (idx < 0) return {};
    const int octaveC = 48 + s.soundShift;   // el C de la octava donde suenan los acordes
    std::vector<int> out;
    auto add = [&out] (int n) { if (n >= 0 && n <= 127) out.push_back (n); };

    if (s.blackKeys == BlackPentatonic)
    {
        static const int major[5] = { 0, 2, 4, 7, 9 }, minor[5] = { 0, 3, 5, 7, 10 };
        const int* penta = s.scale == chord::Mayor ? major : minor;
        add (octaveC + 12 + s.key + penta[idx]);   // una octava arriba de la de acordes: zona de melodia
    }
    else if (s.blackKeys == BlackBass)   // Fund, 3ra, 5ta, 7ma y 8va del ultimo acorde tocado
    {
        const int degree = juce::jlimit (0, numDegrees - 1, arpDegree.load());
        const auto ch = chord::buildChord (s.key, s.scale, degree, chord::Septima, s.majorV);
        const int iv[5] = { 0, ch.intervals[1], ch.intervals[2], ch.intervals[3], 12 };
        add (octaveC + ch.rootPc + iv[idx]);
    }
    else if (s.blackKeys == BlackBorrowed)
    {
        const Borrowed* table = s.scale == chord::Mayor ? borrowedMajor : borrowedMinor;
        const auto& b = table[idx];
        chord::Chord ch;
        ch.rootPc = (s.key + b.offset) % 12;
        ch.intervals = { 0, b.minor ? 3 : 4, 7 };
        ch.colour = chord::Triada;
        auto vs = s.voicing;
        vs.leading = chord::LeadFixed;   // la inversion mas cercana al i, como el voice leading
        vs.fold = false;
        const auto home = chord::buildChord (s.key, s.scale, 0, s.homeColour);
        std::vector<int> prev;
        for (int n : chord::voice (ch, vs, prev, &home)) add (n + s.soundShift);
    }
    return out;
}

// Notas sueltas (teclas negras): suenan mientras la tecla esta apretada
void ChordAdictoProcessor::pressNotes (int id, int channel, const std::vector<int>& notes, int velocity, int pos)
{
    releaseChord (id, pos, true);
    if (notes.empty()) return;
    ActiveChord* c = nullptr;
    for (auto& slot : chords) if (! slot.used) { c = &slot; break; }
    if (c == nullptr) return;
    *c = ActiveChord {};
    c->used = true;
    c->id = id;
    c->channel = channel;
    c->degree = -1;
    c->rhythm = chord::Sostenido;
    c->velocity = velocity;
    for (int n : notes)
        if (c->numNotes < maxNotes) c->notes[(size_t) c->numNotes++] = n;
    for (int i = 0; i < c->numNotes; ++i)
    {
        emitNote (pos, true, channel, c->notes[(size_t) i], velocity);
        c->sounded[(size_t) i] = true;
    }
}

void ChordAdictoProcessor::arpNotesOff (ActiveChord& c, int pos)
{
    for (int i = 0; i < c.numArpNotes; ++i)
        if (c.arpNotes[(size_t) i].started) emitNote (pos, false, c.channel, c.arpNotes[(size_t) i].note, 0);
    c.numArpNotes = 0;
}

void ChordAdictoProcessor::releaseChord (int id, int pos, bool force)
{
    for (auto& c : chords)
    {
        if (! c.used || c.id != id) continue;

        if (c.rhythm == chord::Arpegio)
        {
            // Latch: al soltar la tecla el arp sigue sonando (salvo la progresion automatica)
            if (latchOn && ! force && ! c.latched)
            {
                c.latched = true;
                continue;
            }
            // Al soltar con el transporte andando (MIDI grabado), el arp sigue media negra mas: si en ese rato
            // entra otro acorde, empalma sin hueco. Con el transporte parado se corta al soltar (en vivo, y porque
            // el DAW puede dejar de procesar el plugin cuando no entra MIDI: la ultima nota quedaria colgada).
            if (! force && curTiming != nullptr && curTiming->playing && ! c.releasing)
            {
                c.releasing = true;
                c.releasePpq = curTiming->ppqAt (pos) + arpReleaseGrace;
                c.id = -1 - c.id;   // la tecla ya se solto: un nuevo "apretar" de la misma tecla es otro acorde
                continue;
            }
            arpNotesOff (c, pos);
            c.used = false;
            continue;
        }

        for (int i = 0; i < c.numNotes; ++i)
        {
            if (c.sounded[(size_t) i]) emitNote (pos, false, c.channel, c.notes[(size_t) i], 0);
        }
        c.used = false;
    }
    updateDegreeMask();
}

void ChordAdictoProcessor::releaseAll (int pos)
{
    for (auto& c : chords)
        if (c.used) releaseChord (c.id, pos, true);
}

void ChordAdictoProcessor::scheduleStrums (const BlockTiming& t)
{
    const juce::int64 blockEnd = sampleCounter + t.numSamples;
    for (auto& c : chords)
    {
        if (! c.used || c.rhythm != chord::Strum) continue;
        for (int i = 0; i < c.numNotes; ++i)
        {
            if (c.sounded[(size_t) i] || c.onTime[(size_t) i] >= blockEnd) continue;
            const int pos = (int) juce::jlimit<juce::int64> (0, t.numSamples - 1, c.onTime[(size_t) i] - sampleCounter);
            emitNote (pos, true, c.channel, c.notes[(size_t) i], c.velocity);
            c.sounded[(size_t) i] = true;
        }
    }
}

// Voicing del acorde segun su renglon Registro:
//  Normal: posicion fundamental en orden del i al VII; Voice leading: la inversion mas cercana al i.
//  "Octava de acordes" corre todo de octava (C2 = como esta armado).
std::vector<int> ChordAdictoProcessor::voiceFor (const Settings& s, int degree, std::vector<int>& prev) const
{
    const int place = s.placement[(size_t) juce::jlimit (0, numDegrees - 1, degree)];
    auto vs = s.voicing;
    vs.bass = s.bass[(size_t) juce::jlimit (0, numDegrees - 1, degree)];   // Bajo por acorde
    vs.leading = isVoiceLeading (place) ? chord::LeadFixed : chord::LeadOff;
    vs.fold = false;

    const auto ch = chord::buildChord (s.key, s.scale, degree, s.colour[(size_t) degree], s.majorV);
    const auto home = chord::buildChord (s.key, s.scale, 0, s.homeColour);
    const auto offsets = totalOffsets (s, degree);   // lo tuyo + lo de Abierto
    auto notes = chord::voice (ch, vs, prev, &home, &offsets);

    std::vector<int> out;
    for (int n : notes)
        if (n + s.soundShift >= 0 && n + s.soundShift <= 127) out.push_back (n + s.soundShift);
    return out;
}

// Nota de un paso del arp (en negras desde el inicio del paso). Si el color del acorde
// no tiene esa nota, el paso no suena.
int ChordAdictoProcessor::arpHits (const Settings& s, int degree, int colour, int place, const std::vector<int>&,
                                   long long k, chord::arp::Hit* out, int maxOut) const
{
    if (k < 0) k = 0;
    if (maxOut < 1) return 0;
    const int len = s.arpSteps;
    const int col = (int) (k % len);
    const auto st = getArpStep (col);
    if (! st.on || ! chord::arp::toneInColour (st.note, colour)) return 0;

    const int octaveShift = 12 * (int) ((k / len) % s.arpOctaves);   // Octavas: cada vuelta, una octava mas arriba

    // El arp sigue el renglon Registro del acorde
    auto as = s.arp;
    as.fold = isVoiceLeading (place);          // grave cerca del i
    as.commonTones = isVoiceLeading (place);   // notas de arriba cerca de las del i

    // El arp sigue el editor de voicing del pad: si subiste la 3ra una octava, la 3ra del arp tambien sube
    const auto voicingOffsets = totalOffsets (s, degree);
    const int voicingShift = 12 * voicingOffsets[(size_t) juce::jlimit (0, 6, st.note)];

    const int pitch = chord::arp::pitchForTone (s.key, s.scale, degree, as, st.note)
                    + 12 * st.octave + octaveShift + s.soundShift + voicingShift;
    if (pitch < 0 || pitch > 127) return 0;

    double dur = s.arpStepBeats * st.len / 4.0;
    if (st.len == chord::arp::lenLegato)   // ligado: hasta el proximo paso prendido (un poquito mas, para que pegue)
    {
        int dist = 1;
        while (dist < len && ! getArpStep ((col + dist) % len).on) ++dist;
        dur = s.arpStepBeats * (dist + 0.05);
    }
    out[0] = { pitch, 0.0, dur };
    return 1;
}

// Programa las notas del paso k; las que empiezan antes de 'fromPpq' arrancan en 'fromPpq'
void ChordAdictoProcessor::queueArpStep (ActiveChord& c, const Settings& s, long long k, double fromPpq)
{
    std::vector<int> chordNotes (c.notes.begin(), c.notes.begin() + c.numNotes);
    chord::arp::Hit hits[2];
    const long long rel = juce::jmax (0LL, k - c.patternOrigin);   // paso del patron, contado desde que tocaste
    const int n = arpHits (s, c.degree, c.colour, c.placement, chordNotes, rel, hits, 2);
    const double stepStart = (double) k * s.arpStepBeats;
    arpStepNow = rel;
    arpDegree = c.degree;

    for (int i = 0; i < n && c.numArpNotes < (int) c.arpNotes.size(); ++i)
    {
        const int note = hits[i].note + c.transpose;
        if (note < 0 || note > 127) continue;
        const double on = juce::jmax (fromPpq, stepStart + hits[i].start);
        const double off = stepStart + hits[i].start + hits[i].dur;
        if (off - on < 1.0 / 128.0) continue;
        c.arpNotes[(size_t) c.numArpNotes++] = { note, on, off, false };
    }
}

void ChordAdictoProcessor::scheduleArps (const Settings& s, const BlockTiming& t)
{
    const double len = s.arpStepBeats;
    const double ppqStart = t.ppqStart, ppqEnd = t.ppqEnd();

    for (auto& c : chords)
    {
        if (! c.used || c.rhythm != chord::Arpegio) continue;

        // El transporte salto para atras (loop) o cambio de reloj
        // Salto del transporte (loop, reubicacion): solo si vuelve atras de verdad. Los DAW (Logic) informan la
        // posicion con pequenas diferencias entre bloques; tomarlas como salto cortaba todas las notas.
        if (ppqStart < c.prevPpqEnd - jumpTolerance)
        {
            // Se corren todos los tiempos del arp junto con el salto: lo que esta sonando sigue y termina
            // cuando le toca, y el paso que ya sono no se repite. (Logic puede hacer el salto del loop a
            // mitad de un bloque: la nota del principio del loop llega "despues" del final; cortar ahi
            // dejaba la primera nota del loop cortada o muda.)
            if (c.releasing)   // ya estaba soltado: la cola termina en el salto
            {
                arpNotesOff (c, 0);
                c.used = false;
                updateDegreeMask();
                continue;
            }
            // El salto se redondea a pasos enteros: Logic informa la posicion con pequenas diferencias y un salto
            // de "casi" una vuelta dejaba el patron corrido un paso (la vuelta arrancaba en el paso 2).
            const double stepLen = s.arpStepBeats;
            const long long steps = (long long) std::llround ((ppqStart - c.prevPpqEnd) / stepLen);
            const double delta = (double) steps * stepLen;
            for (int i = 0; i < c.numArpNotes; ++i)
            {
                c.arpNotes[(size_t) i].onPpq  += delta;
                c.arpNotes[(size_t) i].offPpq += delta;
            }
            c.pressPpq += delta;
            // el patron sigue donde iba (el paso siguiente al ultimo que sono)
            if (c.lastFiredPpq > -1.0e8)
            {
                c.lastFiredPpq += delta;
                c.patternOrigin += steps;
            }
            else
                c.patternOrigin = (long long) std::ceil (ppqStart / stepLen - 1e-9);
        }

        // Pasos que empiezan en este bloque. Si la posicion que informa el DAW salto un poquito para adelante
        // (Logic "tiembla"), un paso puede caer en el hueco entre el final del bloque anterior y el principio
        // de este: tambien se toca (al principio del bloque). Antes se perdia, y si era el paso 1 del loop,
        // la vuelta arrancaba en el paso 2.
        double from = ppqStart;
        if (c.prevPpqEnd < ppqStart && ppqStart - c.prevPpqEnd < juce::jmax (jumpTolerance, len))
            from = c.prevPpqEnd;
        for (double k = std::ceil (from / len - 1e-9); k * len < ppqEnd; k += 1.0)
        {
            const double start = k * len;
            if (start <= c.lastFiredPpq + 1e-9 || start < c.pressPpq - 1e-9) continue;
            if (c.releasing && start >= c.releasePpq - 1e-9) break;   // soltado: no arranca pasos nuevos
            queueArpStep (c, s, (long long) k, start);
            c.lastFiredPpq = start;
        }

        // Notas que arrancan o terminan en este bloque
        int keep = 0;
        for (int i = 0; i < c.numArpNotes; ++i)
        {
            auto nn = c.arpNotes[(size_t) i];
            if (! nn.started && nn.onPpq < ppqEnd)
            {
                emitNote (t.sampleOf (juce::jmax (nn.onPpq, ppqStart)), true, c.channel, nn.note, c.velocity);
                nn.started = true;
            }
            if (nn.started && nn.offPpq < ppqEnd)
            {
                emitNote (t.sampleOf (juce::jmax (nn.offPpq, ppqStart)), false, c.channel, nn.note, 0);
                continue;   // terminada
            }
            c.arpNotes[(size_t) keep++] = nn;
        }
        c.numArpNotes = keep;

        c.prevPpqEnd = ppqEnd;

        // Soltado y ya sin notas: se libera
        if (c.releasing && ppqEnd >= c.releasePpq && c.numArpNotes == 0)
        {
            c.used = false;
            updateDegreeMask();
        }
    }
}

// ============================================================================
void ChordAdictoProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    const auto s = readSettings();

    // --- Tiempo ---------------------------------------------------------------
    BlockTiming t;
    t.numSamples = buffer.getNumSamples();
    double bpm = 120.0;
    bool hostPpq = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);
            if (auto ts = pos->getTimeSignature())
                if (ts->numerator > 0 && ts->denominator > 0)
                    t.barBeats = ts->numerator * 4.0 / ts->denominator;
            t.playing = pos->getIsPlaying();
            if (t.playing)
                if (auto q = pos->getPpqPosition()) { t.ppqStart = *q; hostPpq = true; }
        }
    }
    t.playing = t.playing && hostPpq;

    // Latch apagado: se sueltan los arps que habian quedado enganchados
    latchOn = s.arpLatch;
    bool releaseLatched = ! latchOn;
    lastBpm = bpm;
    t.samplesPerBeat = sampleRateHz * 60.0 / bpm;
    if (! t.playing) t.ppqStart = freePpq;

    // --- Eventos de entrada en orden --------------------------------------------
    struct InEvent { int pos; int type; int degree; juce::MidiMessage msg; };   // type 0 midi, 1 pad on, 2 pad off, 3 prog on, 4 prog off
    juce::Array<InEvent> in;   // pocos eventos por bloque
    in.ensureStorageAllocated (64);

    {
        const auto scope = uiFifo.read (uiFifo.getNumReady());
        auto take = [&] (int start, int size)
        {
            for (int i = start; i < start + size; ++i)
            {
                const int v = uiEvents[(size_t) i];
                in.add ({ 0, v > 0 ? 1 : 2, std::abs (v) - 1, {} });
            }
        };
        take (scope.startIndex1, scope.blockSize1);
        take (scope.startIndex2, scope.blockSize2);
    }

    for (const auto meta : midi)
        in.add ({ meta.samplePosition, 0, 0, meta.getMessage() });

    // En el mismo instante, primero lo que se suelta y despues lo que se aprieta
    // (si no, una tecla repetida soltaria el acorde que acaba de empezar)
    auto isRelease = [] (const InEvent& e) { return e.type == 2 || e.type == 4 || (e.type == 0 && e.msg.isNoteOff()); };
    std::stable_sort (in.begin(), in.end(), [&] (const InEvent& a, const InEvent& b)
                      { return a.pos != b.pos ? a.pos < b.pos : (isRelease (a) && ! isRelease (b)); });
    curTiming = &t;
    midi.clear();
    raw.clear();

    if (releaseLatched)
    {
        for (auto& c : chords)
            if (c.used && c.latched) { arpNotesOff (c, 0); c.used = false; c.latched = false; }
        updateDegreeMask();
    }

    for (auto& e : in)
    {
        const int pos = juce::jlimit (0, juce::jmax (0, t.numSamples - 1), e.pos);
        switch (e.type)
        {
            case 1: pressChord (idUiBase + e.degree, 1, e.degree, 100, pos, s, t, true); break;
            case 2: releaseChord (idUiBase + e.degree, pos); break;
            default:
            {
                const auto& m = e.msg;
                if (m.isNoteOnOrOff())
                {
                    const int note = m.getNoteNumber();
                    const int ch = m.getChannel();
                    // Solo la octava de C3: blancas = acordes, negras = segun "Teclas negras".
                    // El resto del teclado pasa tal cual (para tocar la melodia en la misma pista).
                    // Al soltar se deshace lo que se hizo al apretar (aunque mientras tanto cambie la octava
                    // de acordes o el modo de las negras): si no, quedaban notas colgadas.
                    const int id = ch * 128 + note;
                    auto& route = keyRoute[(size_t) juce::jlimit (0, 15, ch - 1)][(size_t) note];
                    if (m.isNoteOn())
                    {
                        // la misma tecla otra vez sin haberla soltado: primero se suelta lo anterior
                        auto& thruNote = keyThruNote[(size_t) juce::jlimit (0, 15, ch - 1)][(size_t) note];
                        if (route == RouteThru)       emitNote (pos, false, ch, thruNote, 0);
                        else if (route != RouteNone)  releaseChord (id, pos, true);
                        auto passThru = [&]
                        {
                            thruNote = (uint8_t) (s.scaleLock ? snapToScale (s, note) : note);
                            emitNote (pos, true, ch, thruNote, m.getVelocity());
                            route = RouteThru;
                        };

                        const int rel = note - s.triggerBase;
                        const int deg = (rel >= 0 && rel < 12) ? whiteKeyIndex (rel) : -1;
                        if (rel < 0 || rel >= 12)
                            passThru();
                        else if (deg >= 0)
                        {
                            pressChord (id, ch, deg, m.getVelocity(), pos, s, t, true);
                            route = RouteChord;
                        }
                        else if (s.blackKeys == BlackThru)
                            passThru();
                        else if (s.blackKeys != BlackOff)
                        {
                            pressNotes (id, ch, blackKeyNotes (s, note), m.getVelocity(), pos);
                            route = RouteChord;
                        }
                        else route = RouteNone;
                    }
                    else
                    {
                        if (route == RouteThru)        emitNote (pos, false, ch, keyThruNote[(size_t) juce::jlimit (0, 15, ch - 1)][(size_t) note], 0);
                        else if (route == RouteChord)  releaseChord (id, pos);
                        route = RouteNone;
                    }
                }
                else
                {
                    if (m.isAllNotesOff() || m.isAllSoundOff())
                        releaseAll (pos);
                    if (raw.size() < raw.capacity())
                        raw.push_back ({ pos, 2, 0, 0, 0, m });
                }
                break;
            }
        }
    }

    curTiming = nullptr;
    scheduleStrums (t);
    scheduleArps (s, t);

    {
        bool anyArp = false;
        for (auto& c : chords) anyArp |= c.used && c.rhythm == chord::Arpegio;
        if (! anyArp) arpStepNow = -1;
    }

    // --- Orden final: por tiempo, y en el mismo instante primero los note off ------
    std::stable_sort (raw.begin(), raw.end(), [] (const RawEvent& a, const RawEvent& b)
    {
        if (a.pos != b.pos) return a.pos < b.pos;
        return a.kind == 0 && b.kind != 0;
    });

    for (const auto& r : raw)
    {
        if (r.kind == 2) { midi.addEvent (r.msg, r.pos); continue; }

        const int ch = juce::jlimit (1, 16, r.channel);
        auto& count = noteCount[(size_t) ch - 1][(size_t) juce::jlimit (0, 127, r.note)];
        if (r.kind == 1)
        {
            if (count > 0)   // la nota ya suena por otro acorde: se re-ataca
                midi.addEvent (juce::MidiMessage::noteOff (ch, r.note), r.pos);
            midi.addEvent (juce::MidiMessage::noteOn (ch, r.note, (juce::uint8) juce::jlimit (1, 127, r.velocity)), r.pos);
            if (count < 255) ++count;
        }
        else if (count > 0)
        {
            if (--count == 0)
                midi.addEvent (juce::MidiMessage::noteOff (ch, r.note), r.pos);
        }
    }

    sampleCounter += t.numSamples;
    freePpq = t.playing ? t.ppqEnd() : t.ppqStart + t.numSamples / t.samplesPerBeat;

    // Notas que quedaron sonando al final del bloque (para el tecladito)
    {
        uint64_t m[2] = { 0, 0 };
        for (auto& ch : noteCount)
            for (int n = 0; n < 128; ++n)
                if (ch[(size_t) n] > 0) m[n / 64] |= (uint64_t) 1 << (n % 64);
        soundingNotes[0] = m[0];
        soundingNotes[1] = m[1];
    }
}

// ============================================================================
//  Exportar la progresion a .mid
// ============================================================================
namespace
{
    constexpr int exportPpq = 960;
    double exportTicks (double beats) { return std::round (beats * exportPpq); }

    bool writeMidiFile (juce::MidiMessageSequence& seq, const juce::File& file)
    {
        seq.updateMatchedPairs();
        seq.sort();
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (exportPpq);
        mf.addTrack (seq);

        file.getParentDirectory().createDirectory();
        file.deleteFile();
        juce::FileOutputStream out (file);
        if (! out.openedOk()) return false;
        return mf.writeTo (out);
    }
}

// Un compas del acorde 'deg' en el compas 'bar', con su voicing y su ritmo
void ChordAdictoProcessor::appendChordBar (juce::MidiMessageSequence& seq, const Settings& s,
                                           int deg, int bar, std::vector<int>& prev, int transpose) const
{
    constexpr double barBeats = 4.0;

    const auto notes = voiceFor (s, deg, prev);
    const double barStart = bar * barBeats, barEnd = barStart + barBeats;
    const int rhythm = s.rhythm[(size_t) deg];

    auto add = [&] (int note, double on, double off)
    {
        note += transpose;
        if (note < 0 || note > 127) return;
        off = juce::jmin (off, barEnd);
        if (off - on < 1.0 / 64.0) return;
        seq.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), exportTicks (on));
        seq.addEvent (juce::MidiMessage::noteOff (1, note), exportTicks (off) - 1);
    };

    if (rhythm == chord::Arpegio)
    {
        const double len = s.arpStepBeats;
        chord::arp::Hit hits[8];
        for (double k = std::round (barStart / len); k * len < barEnd - 1e-9; k += 1.0)
        {
            const int n = arpHits (s, deg, s.colour[(size_t) deg], s.placement[(size_t) deg], notes, (long long) k, hits, 8);
            for (int i = 0; i < n; ++i)
                add (hits[i].note, k * len + hits[i].start, k * len + hits[i].start + hits[i].dur);
        }
    }
    else
    {
        const double gapBeats = rhythm == chord::Strum ? s.strumMs * 0.001 * lastBpm.load() / 60.0 : 0.0;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const size_t order = s.strumDown ? notes.size() - 1 - i : i;
            add (notes[order], barStart + gapBeats * (double) i, barEnd);
        }
    }
}

// ---- Grilla del arpegiador (interfaz) -----------------------------------------
uint32_t ChordAdictoProcessor::packStep (const chord::arp::LaneStep& st)
{
    const auto v = chord::arp::sanitize (st);
    return (v.on ? 1u : 0u) | ((uint32_t) v.note << 1) | ((uint32_t) (v.octave + 2) << 4) | ((uint32_t) v.len << 7);
}

chord::arp::LaneStep ChordAdictoProcessor::unpackStep (uint32_t v)
{
    return chord::arp::sanitize ({ (v & 1u) != 0, (int) ((v >> 1) & 7u), (int) ((v >> 4) & 7u) - 2, (int) ((v >> 7) & 7u) });
}

void ChordAdictoProcessor::loadLanes (const chord::arp::Lanes& l)
{
    for (int i = 0; i < chord::arp::maxSteps; ++i) arpLaneSteps[(size_t) i] = packStep (l[(size_t) i]);
}

chord::arp::LaneStep ChordAdictoProcessor::getArpStep (int step) const
{
    if (step < 0 || step >= chord::arp::maxSteps) return { false, 0, 0, 4 };
    return unpackStep (arpLaneSteps[(size_t) step].load());
}

void ChordAdictoProcessor::setArpStep (int step, const chord::arp::LaneStep& st)
{
    if (step < 0 || step >= chord::arp::maxSteps) return;
    arpLaneSteps[(size_t) step] = packStep (st);
    ++arpGridVersion;
}

chord::arp::Lanes ChordAdictoProcessor::getArpLanes() const
{
    chord::arp::Lanes l {};
    for (int i = 0; i < chord::arp::maxSteps; ++i) l[(size_t) i] = getArpStep (i);
    return l;
}

void ChordAdictoProcessor::setArpLanes (const chord::arp::Lanes& l, int length)
{
    loadLanes (l);
    setArpLength (length);
}

int ChordAdictoProcessor::arpLength() const { return readSettings().arpSteps; }

void ChordAdictoProcessor::setArpLength (int len)
{
    if (auto* p = apvts.getParameter ("arpSteps"))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (1, chord::arp::maxSteps, len)));
        p->endChangeGesture();
    }
    ++arpGridVersion;
}

void ChordAdictoProcessor::arpApply (int function)
{
    arpHistoryCommit();
    auto g = getArpLanes();
    const int len = chord::arp::applyLanes (function, g, arpLength(), (unsigned) juce::Time::getMillisecondCounter(),
                                            colourOf (juce::jlimit (0, numDegrees - 1, arpDegree.load())));
    setArpLanes (g, len);
    arpHistoryCommit();
}

// ---- Deshacer / rehacer ------------------------------------------------------------
void ChordAdictoProcessor::arpHistoryPoll (bool mouseDown)
{
    const auto now = arpSnapshot();
    if (! arpHasStable) { arpStable = now; arpHasStable = true; return; }
    if (now == arpStable) { arpPendingSince = 0; return; }
    if (mouseDown) { arpPendingSince = 0; return; }   // arrastrando: todo el gesto es un solo paso
    const auto ms = juce::Time::getMillisecondCounter();
    if (arpPendingSince == 0) { arpPendingSince = ms; return; }
    if (ms - arpPendingSince >= 300) arpHistoryCommit();   // la rueda: varios giros seguidos son un solo paso
}

void ChordAdictoProcessor::arpHistoryCommit()
{
    const auto now = arpSnapshot();
    arpPendingSince = 0;
    if (! arpHasStable) { arpStable = now; arpHasStable = true; return; }
    if (now == arpStable) return;
    arpUndoStack.push_back (arpStable);
    if (arpUndoStack.size() > 200) arpUndoStack.erase (arpUndoStack.begin());
    arpRedoStack.clear();
    arpStable = now;
}

bool ChordAdictoProcessor::arpCanUndo() const
{
    return ! arpUndoStack.empty() || (arpHasStable && arpSnapshot() != arpStable);
}

bool ChordAdictoProcessor::arpUndo()
{
    arpHistoryCommit();
    if (arpUndoStack.empty()) return false;
    arpRedoStack.push_back (arpSnapshot());
    const auto prev = arpUndoStack.back();
    arpUndoStack.pop_back();
    arpRestore (prev);
    return true;
}

bool ChordAdictoProcessor::arpRedo()
{
    arpHistoryCommit();
    if (arpRedoStack.empty()) return false;
    arpUndoStack.push_back (arpSnapshot());
    const auto next = arpRedoStack.back();
    arpRedoStack.pop_back();
    arpRestore (next);
    return true;
}

// ---- Copiar / pegar el patron (como texto, sirve entre instancias del plugin) ------------
juce::String ChordAdictoProcessor::arpPatternToText() const
{
    return "ChordAdictoArp:" + juce::String (arpLength()) + ":" + juce::String (chord::arp::lanesToString (getArpLanes()));
}

bool ChordAdictoProcessor::arpPatternFromText (const juce::String& text)
{
    const auto t = text.trim();
    if (! t.startsWith ("ChordAdictoArp:")) return false;
    const auto rest = t.fromFirstOccurrenceOf ("ChordAdictoArp:", false, false);
    const int len = rest.upToFirstOccurrenceOf (":", false, false).getIntValue();
    const auto lanes = rest.fromFirstOccurrenceOf (":", false, false);
    if (len < 1 || lanes.isEmpty()) return false;
    arpHistoryCommit();
    setArpLanes (chord::arp::lanesFromString (lanes.toStdString()), len);
    arpHistoryCommit();
    return true;
}

// ---- Presets del arp ------------------------------------------------------------
namespace { const juce::String arpPresetExt (".chordarp"); }

juce::File ChordAdictoProcessor::arpPresetFolder()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Application Support/ChordAdicto/Presets Arp");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("ChordAdicto/Presets Arp");
   #endif
}

static juce::File arpPresetFile (const juce::String& name)
{
    return ChordAdictoProcessor::arpPresetFolder().getChildFile (juce::File::createLegalFileName (name.trim()) + arpPresetExt);
}

juce::StringArray ChordAdictoProcessor::arpPresetNames()
{
    juce::StringArray names;
    for (auto& f : arpPresetFolder().findChildFiles (juce::File::findFiles, false, "*" + arpPresetExt))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

bool ChordAdictoProcessor::arpPresetExists (const juce::String& name)
{
    return name.trim().isNotEmpty() && arpPresetFile (name).existsAsFile();
}

int ChordAdictoProcessor::arpPresetColour (const juce::String& name)
{
    const auto xml = juce::XmlDocument::parse (arpPresetFile (name));
    if (xml == nullptr || ! xml->hasAttribute ("colour")) return -1;
    return juce::jlimit (0, chord::numColours - 1, xml->getIntAttribute ("colour"));
}

bool ChordAdictoProcessor::saveArpPreset (const juce::String& name)
{
    if (juce::File::createLegalFileName (name.trim()).isEmpty()) return false;
    const auto s = readSettings();
    juce::XmlElement xml ("ChordAdictoArp");
    xml.setAttribute ("version", 3);   // 3 = renglones (paso, nota, octava, largo)
    xml.setAttribute ("steps", s.arpSteps);
    xml.setAttribute ("rate", (int) apvts.getRawParameterValue ("arpRate")->load());
    xml.setAttribute ("octaves", s.arpOctaves);
    // el color con el que se armo (el del acorde que muestra el piano roll): al cargarlo se aplica a los 7 pads
    xml.setAttribute ("colour", s.colour[(size_t) juce::jlimit (0, numDegrees - 1, arpDegree.load())]);
    xml.setAttribute ("lanes", juce::String (chord::arp::lanesToString (getArpLanes())));

    const auto f = arpPresetFile (name);
    if (! f.getParentDirectory().createDirectory()) return false;
    if (! xml.writeTo (f)) return false;
    arpPresetName = f.getFileNameWithoutExtension();
    return true;
}

bool ChordAdictoProcessor::loadArpPreset (const juce::String& name)
{
    const auto xml = juce::XmlDocument::parse (arpPresetFile (name));
    if (xml == nullptr || ! xml->hasTagName ("ChordAdictoArp")) return false;
    arpHistoryCommit();   // cargar un preset se puede deshacer (la grilla)

    chord::arp::Lanes lanes {};
    chord::arp::Roll roll {};
    bool fromRoll = true;
    int length = 16;
    if (xml->hasAttribute ("lanes"))
    {
        lanes = chord::arp::lanesFromString (xml->getStringAttribute ("lanes").toStdString());
        length = xml->getIntAttribute ("steps", 16);
        fromRoll = false;
    }
    else if (xml->hasAttribute ("roll"))   // preset del piano roll
    {
        roll = chord::arp::rollFromString (xml->getStringAttribute ("roll").toStdString());
        length = xml->getIntAttribute ("steps", 16);
    }
    else   // preset del formato anterior (un tono por paso)
    {
        const auto grid = juce::StringArray::fromTokens (xml->getStringAttribute ("grid"), ",", "");
        if (grid.isEmpty()) return false;
        std::vector<uint32_t> packed;
        for (auto& g : grid) packed.push_back ((uint32_t) g.getLargeIntValue());
        roll = chord::arp::rollFromLegacy (packed);
        length = xml->getIntAttribute ("steps", grid.size());
    }
    length = juce::jlimit (1, chord::arp::maxSteps, length);
    if (fromRoll) lanes = chord::arp::lanesFromRoll (roll);

    auto setPlain = [this] (const char* id, float v)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (v));
            p->endChangeGesture();
        }
    };
    setPlain ("arpRate", (float) juce::jlimit (0, (int) chord::arp::rates().size() - 1, xml->getIntAttribute ("rate", 2)));
    setPlain ("arpOctaves", (float) juce::jlimit (1, 4, xml->getIntAttribute ("octaves", 1)));
    setArpLanes (lanes, length);
    if (xml->hasAttribute ("colour"))
    {
        const int colour = juce::jlimit (0, chord::numColours - 1, xml->getIntAttribute ("colour"));
        for (int d = 0; d < numDegrees; ++d)
            setPlain (degreeId ("chordCol", d).toRawUTF8(), (float) colour);
    }
    arpPresetName = name.trim();
    arpHistoryCommit();
    return true;
}

bool ChordAdictoProcessor::deleteArpPreset (const juce::String& name)
{
    const auto f = arpPresetFile (name);
    return f.existsAsFile() && (f.moveToTrash() || f.deleteFile());
}

bool ChordAdictoProcessor::exportChordMidi (int degree, const juce::File& file) const
{
    if (degree < 0 || degree >= numDegrees) return false;
    const auto s = readSettings();
    juce::MidiMessageSequence seq;
    std::vector<int> prev;
    appendChordBar (seq, s, degree, 0, prev);
    return seq.getNumEvents() > 0 && writeMidiFile (seq, file);
}

// ============================================================================
void ChordAdictoProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    juce::StringArray pv;
    for (auto& v : padVoicing) pv.add (juce::String (v.load()));
    state.setProperty ("padVoicing", pv.joinIntoString (","), nullptr);
    juce::StringArray pm;
    for (auto& m : padManual) pm.add (juce::String (m.load()));
    state.setProperty ("padManual", pm.joinIntoString (","), nullptr);
    state.setProperty ("arpLanes", juce::String (chord::arp::lanesToString (getArpLanes())), nullptr);
    state.setProperty ("arpPreset", arpPresetName, nullptr);
    state.setProperty ("rhythmVersion", 2, nullptr);   // 2 = sin Stab (Sostenido, Strum, Arpegio)
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void ChordAdictoProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (! state.hasType (apvts.state.getType())) return;

        {
            const auto pv = juce::StringArray::fromTokens (state.getProperty ("padVoicing").toString(), ",", "");
            for (int d = 0; d < numDegrees; ++d)
                padVoicing[(size_t) d] = d < pv.size() ? pv[d].getIntValue() : neutralVoicing;
            const auto pm = juce::StringArray::fromTokens (state.getProperty ("padManual").toString(), ",", "");
            for (int d = 0; d < numDegrees; ++d)
                padManual[(size_t) d] = d < pm.size() ? (pm[d].getIntValue() & 127) : 0;
        }
        if (state.hasProperty ("arpLanes"))
            loadLanes (chord::arp::lanesFromString (state.getProperty ("arpLanes").toString().toStdString()));
        else if (state.hasProperty ("arpRoll"))   // sesion del piano roll
            loadLanes (chord::arp::lanesFromRoll (chord::arp::rollFromString (state.getProperty ("arpRoll").toString().toStdString())));
        else   // sesion de la grilla original (un tono por paso)
        {
            const auto grid = juce::StringArray::fromTokens (state.getProperty ("arpGrid").toString(), ",", "");
            if (grid.size() == chord::arp::maxSteps)
            {
                std::vector<uint32_t> packed;
                for (auto& g : grid) packed.push_back ((uint32_t) g.getLargeIntValue());
                loadLanes (chord::arp::lanesFromRoll (chord::arp::rollFromLegacy (packed)));
            }
        }
        arpPresetName = state.getProperty ("arpPreset").toString();
        ++arpGridVersion;

        state.removeProperty ("progression", nullptr);
        state.removeProperty ("arpPreset", nullptr);

        // Sesiones viejas (Sostenido, Strum, Stab, Arpegio): el Stab pasa a Sostenido y el Arpegio se corre
        if ((int) state.getProperty ("rhythmVersion", 1) < 2)
            for (auto child : state)
                if (child.getProperty ("id").toString().startsWith ("rhy"))
                {
                    const int v = juce::roundToInt ((float) child.getProperty ("value"));
                    child.setProperty ("value", v == 3 ? chord::Arpegio : v == 2 ? chord::Sostenido : v, nullptr);
                }
        state.removeProperty ("rhythmVersion", nullptr);

        // Sesiones con el interruptor viejo "Otras notas pasan": prendido -> Pasan tal cual, apagado -> Apagadas
        {
            juce::ValueTree thru, black;
            for (auto child : state)
            {
                if (child.getProperty ("id").toString() == "thru")      thru = child;
                if (child.getProperty ("id").toString() == "blackKeys") black = child;
            }
            if (thru.isValid() && ! black.isValid())
            {
                juce::ValueTree p ("PARAM");
                p.setProperty ("id", "blackKeys", nullptr);
                p.setProperty ("value", (float) thru.getProperty ("value") > 0.5f ? (int) BlackThru : (int) BlackOff, nullptr);
                state.appendChild (p, nullptr);
            }
        }
        state.removeProperty ("progStyle", nullptr);
        state.removeProperty ("progVoicing", nullptr);
        state.removeProperty ("progOctave", nullptr);
        state.removeProperty ("padVoicing", nullptr);
        state.removeProperty ("padManual", nullptr);
        state.removeProperty ("openRoles", nullptr);
        state.removeProperty ("openApplied", nullptr);
        state.removeProperty ("cursor", nullptr);
        state.removeProperty ("arpGrid", nullptr);
        state.removeProperty ("arpRoll", nullptr);
        state.removeProperty ("arpLanes", nullptr);
        state.removeProperty ("arpFillIndex", nullptr);
        apvts.replaceState (state);
    }
}

juce::AudioProcessorEditor* ChordAdictoProcessor::createEditor() { return new ChordAdictoEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChordAdictoProcessor(); }
