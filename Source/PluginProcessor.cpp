#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // Renglon "Registro" de cada pad
    enum Placement { PlaceNormal = 0, PlaceVoiceLeading, numPlacements };
    const juce::StringArray placementNames { "Normal", "Voice leading" };
    const juce::StringArray placementShort { "Normal", "VL" };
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

    int packStyle (int colour, int rhythm, int place) { return (colour & 15) | ((rhythm & 15) << 4) | ((place & 15) << 8); }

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
    choice ("trigOct", "Teclas",  triggerOctaves, 1);
    toggle ("majorV",  "V mayor", false);
    choice ("blackKeys", "Teclas negras", blackKeyModes, BlackPentatonic);

    // Color de cada pad (el selector "todos" de la interfaz los cambia a todos juntos)
    const auto colours = namesOf (chord::numColours, chord::colourName);
    const auto rhythms = namesOf (chord::numRhythms, chord::rhythmName);
    for (int d = 0; d < numDegrees; ++d)
    {
        choice (degreeId ("chordCol", d), "Color " + String (d + 1), colours, chord::Triada);
        choice (degreeId ("rhy", d), "Ritmo " + String (d + 1), rhythms, chord::Sostenido);
        choice (degreeId ("place", d), "Registro " + String (d + 1), placementNames, PlaceNormal);
    }

    toggle ("open",      "Abierto", false);
    toggle ("bass",      "Bajo", true);

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "strum", 1 }, "Strum",
        NormalisableRange<float> (5.0f, 150.0f, 1.0f), 30.0f, AudioParameterFloatAttributes().withLabel ("ms")
            .withStringFromValueFunction ([] (float v, int) { return String ((int) v) + " ms"; })));
    choice ("strumDir", "Direccion", { "Arriba", "Abajo" }, 0);

    // Arpegiador por pasos
    StringArray arpRates;
    for (auto& rt : chord::arp::rates()) arpRates.add (rt.first);
    choice ("arpRate",    "Arp velocidad", arpRates, 2);
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "arpSteps", 1 }, "Arp pasos", 1, chord::arp::maxSteps, 16));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "arpOctaves", 1 }, "Arp octavas", 1, 4, 1));
    choice ("arpReg",     "Arp registro", namesOf (3, chord::arp::registerName), 1);
    toggle ("arpLatch",   "Arp latch", false);

    choice ("progLen", "Largo", { "4 compases", "8 compases" }, 0);
    toggle ("progPlay", "Tocar progresion", false);
    return l;
}

ChordAdictoProcessor::~ChordAdictoProcessor()
{
    cancelPendingUpdate();
    apvts.removeParameterListener ("open", this);
}

ChordAdictoProcessor::ChordAdictoProcessor()
    : AudioProcessor (BusesProperties()),
      apvts (*this, nullptr, "ChordAdicto", createLayout())
{
    for (auto& r : openRole) r.store (-1);
    apvts.addParameterListener ("open", this);
    for (auto& s : slots) s.store (-1);
    for (auto& s : slotStyle) s.store (-1);
    for (auto& s : slotVoicing) s.store (neutralVoicing);
    for (auto& s : slotOctave) s.store (0);
    for (auto& v : padVoicing) v.store (neutralVoicing);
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
    s.triggerBase  = 36 + 12 * (int) get ("trigOct");
    s.majorV       = get ("majorV") > 0.5f;
    s.blackKeys    = (int) get ("blackKeys");
    for (int d = 0; d < numDegrees; ++d)
    {
        s.colour[(size_t) d] = (int) get (degreeId ("chordCol", d));
        s.rhythm[(size_t) d] = (int) get (degreeId ("rhy", d));
        s.placement[(size_t) d] = juce::jlimit (0, numPlacements - 1, (int) get (degreeId ("place", d)));
    }
    s.homeColour = s.colour[0];
    for (int d = 0; d < numDegrees; ++d) s.noteOctaves[(size_t) d] = padVoicing[(size_t) d].load();
    s.voicing.centre    = 60;   // fijo (C3): la altura se cambia con la octava del teclado y el renglon Registro de cada pad
    s.voicing.open      = false;   // "Abierto" se aplica moviendo notas en el editor de voicing (syncOpen)
    s.voicing.bass      = get ("bass") > 0.5f;
    s.voicing.leading   = chord::LeadOff;   // se define por acorde (renglon Registro)
    s.voicing.fold      = false;
    s.strumMs   = get ("strum");
    s.strumDown = get ("strumDir") > 0.5f;
    s.progLen   = get ("progLen") > 0.5f ? 8 : 4;
    s.progPlay  = get ("progPlay") > 0.5f;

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

ChordAdictoProcessor::SlotInfo ChordAdictoProcessor::slotInfoWith (const Settings& s, int slot) const
{
    SlotInfo si;
    if (slot < 0 || slot >= maxSlots) return si;
    si.degree = slots[(size_t) slot].load();
    if (si.degree < 0 || si.degree >= numDegrees) { si.degree = -1; return si; }
    const int st = slotStyle[(size_t) slot].load();
    if (st < 0)   // casillero viejo (sin info guardada): usa el pad
    {
        si.colour    = s.colour[(size_t) si.degree];
        si.rhythm    = s.rhythm[(size_t) si.degree];
        si.placement = s.placement[(size_t) si.degree];
        si.voicing   = s.noteOctaves[(size_t) si.degree];
    }
    else
    {
        si.colour    = juce::jlimit (0, chord::numColours - 1, st & 15);
        si.rhythm    = juce::jlimit (0, chord::numRhythms - 1, (st >> 4) & 15);
        si.placement = juce::jlimit (0, numPlacements - 1, (st >> 8) & 15);
        si.voicing   = slotVoicing[(size_t) slot].load();
    }
    si.octave = slotOctave[(size_t) slot].load();
    return si;
}

ChordAdictoProcessor::SlotInfo ChordAdictoProcessor::slotInfo (int slot) const { return slotInfoWith (readSettings(), slot); }

ChordAdictoProcessor::Settings ChordAdictoProcessor::withSlot (Settings s, const SlotInfo& si)
{
    if (si.degree >= 0)
    {
        s.colour[(size_t) si.degree]    = si.colour;
        s.rhythm[(size_t) si.degree]    = si.rhythm;
        s.placement[(size_t) si.degree] = si.placement;
        s.noteOctaves[(size_t) si.degree] = si.voicing;
    }
    return s;
}

void ChordAdictoProcessor::setSlot (int slot, int degree)
{
    if (slot < 0 || slot >= maxSlots) return;
    if (degree < 0 || degree >= numDegrees) { slots[(size_t) slot] = -1; slotStyle[(size_t) slot] = -1; ++progressionVersion; return; }
    const auto s = readSettings();
    slotStyle[(size_t) slot] = packStyle (s.colour[(size_t) degree], s.rhythm[(size_t) degree], s.placement[(size_t) degree]);
    slotVoicing[(size_t) slot] = s.noteOctaves[(size_t) degree];
    slotOctave[(size_t) slot] = 0;
    slots[(size_t) slot] = degree;
    ++progressionVersion;
}

juce::String ChordAdictoProcessor::slotChordName (int slot) const
{
    const auto s = readSettings();
    const auto si = slotInfoWith (s, slot);
    if (si.degree < 0) return {};
    return chord::chordName (chord::buildChord (s.key, s.scale, si.degree, si.colour, s.majorV));
}

juce::String ChordAdictoProcessor::slotDetails (int slot) const
{
    const auto si = slotInfo (slot);
    if (si.degree < 0) return {};
    const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));
    return juce::String::fromUTF8 (chord::colourName (si.colour)) + dot
         + juce::String::fromUTF8 (chord::rhythmName (si.rhythm)) + dot
         + placementShort[si.placement]
         + (si.voicing != neutralVoicing ? juce::String ("*") : juce::String())
         + (si.octave != 0 ? dot + (si.octave > 0 ? "+" : "") + juce::String (si.octave) + " oct" : juce::String());
}

// ---- Voicing por pad (octava de cada nota del acorde) --------------------------
int ChordAdictoProcessor::padOffset (int degree, int role) const
{
    if (degree < 0 || degree >= numDegrees || role < 0 || role > 6) return 0;
    return unpackVoicing (padVoicing[(size_t) degree].load())[(size_t) role];
}

void ChordAdictoProcessor::setPadOffset (int degree, int role, int octave)
{
    if (degree < 0 || degree >= numDegrees || role < 0 || role > 6) return;
    auto o = unpackVoicing (padVoicing[(size_t) degree].load());
    o[(size_t) role] = juce::jlimit (-2, 2, octave);
    padVoicing[(size_t) degree] = packVoicing (o);
    ++voicingVersion;
}

void ChordAdictoProcessor::resetPadVoicing (int degree)
{
    if (degree < 0 || degree >= numDegrees) return;
    padVoicing[(size_t) degree] = neutralVoicing;
    openRole[(size_t) degree] = -1;   // Reset tambien deshace lo de "Abierto" en este pad
    ++voicingVersion;
}

bool ChordAdictoProcessor::padVoicingEdited (int degree) const
{
    return degree >= 0 && degree < numDegrees && padVoicing[(size_t) degree].load() != neutralVoicing;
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
        out.push_back ({ notes[i], (s.voicing.bass && i == 0) ? -1 : chord::roleOfNote (ch, notes[i]) });
    return out;
}

// Botones rapidos: mueven una nota de octava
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

void ChordAdictoProcessor::syncOpen()
{
    const bool want = apvts.getRawParameterValue ("open")->load() > 0.5f;
    if (want == openApplied.load()) return;
    for (int d = 0; d < numDegrees; ++d)
    {
        if (want)
        {
            auto notes = padVoicingNotes (d);
            notes.erase (std::remove_if (notes.begin(), notes.end(), [] (const VoicedNote& n) { return n.role < 0; }), notes.end());
            if (notes.size() < 3) { openRole[(size_t) d] = -1; continue; }
            const int role = notes[notes.size() - 2].role;   // drop 2: la segunda desde arriba baja una octava
            if (padOffset (d, role) <= -2) { openRole[(size_t) d] = -1; continue; }
            setPadOffset (d, role, padOffset (d, role) - 1);
            openRole[(size_t) d] = role;
        }
        else if (const int role = openRole[(size_t) d].load(); role >= 0)
        {
            setPadOffset (d, role, padOffset (d, role) + 1);
            openRole[(size_t) d] = -1;
        }
    }
    openApplied = want;
}

bool ChordAdictoProcessor::usesFlats() const
{
    const auto s = readSettings();
    return chord::buildChord (s.key, s.scale, 0, chord::Triada).flats;
}

int ChordAdictoProcessor::colourFor (int degree) const { return readSettings().colour[(size_t) degree]; }
int ChordAdictoProcessor::rhythmFor (int degree) const { return readSettings().rhythm[(size_t) degree]; }
int ChordAdictoProcessor::triggerBaseNote() const      { return readSettings().triggerBase; }
int ChordAdictoProcessor::progressionLength() const    { return readSettings().progLen; }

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
    previousVoicing.clear();
    progressionBar = -1;
    playingSlot = -1;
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

void ChordAdictoProcessor::clearProgression()
{
    for (auto& s : slots) s.store (-1);
    for (auto& s : slotStyle) s.store (-1);
    for (auto& s : slotVoicing) s.store (neutralVoicing);
    for (auto& s : slotOctave) s.store (0);
    cursorSlot = 0;
    ++progressionVersion;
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
        if (c.used && c.id != idProgression && c.degree >= 0 && ! c.releasing) m |= 1u << c.degree;
    activeDegreeMask = m;
}

void ChordAdictoProcessor::pressChord (int id, int channel, int degree, int velocity, int pos,
                                       const Settings& s, BlockTiming& t, bool fromUser, int transpose)
{
    releaseChord (id, pos, true);

    // Latch: el arp anterior que quedo sonando se suelta cuando tocas otro acorde
    if (id != idProgression)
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

    if (fromUser && recording.load())
    {
        const int len = s.progLen;
        const int cur = juce::jlimit (0, len - 1, cursorSlot.load());
        slotStyle[(size_t) cur] = packStyle (s.colour[(size_t) degree], s.rhythm[(size_t) degree], s.placement[(size_t) degree]);
        slotVoicing[(size_t) cur] = s.noteOctaves[(size_t) degree];
        slotOctave[(size_t) cur] = transpose / 12;   // la octava en la que tocaste
        slots[(size_t) cur] = degree;
        cursorSlot = (cur + 1) % len;
        ++progressionVersion;
    }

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
            if (c->pressPpq - start < juce::jmin (0.125, len * 0.5))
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

// Notas de una tecla negra: pentatonica, bajo del ultimo acorde o acorde prestado
std::vector<int> ChordAdictoProcessor::blackKeyNotes (const Settings& s, int note) const
{
    const int idx = blackKeyIndex (note % 12);
    if (idx < 0) return {};
    const int octaveC = note - note % 12;   // el C de la octava donde tocaste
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
        for (int n : chord::voice (ch, vs, prev, &home)) add (n);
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
            if (latchOn && ! force && id != idProgression && ! c.latched)
            {
                c.latched = true;
                continue;
            }
            // Al soltar con el transporte andando (MIDI grabado), el arp sigue media negra mas: si en ese rato
            // entra otro acorde, empalma sin hueco. Con el transporte parado se corta al soltar (en vivo, y porque
            // el DAW puede dejar de procesar el plugin cuando no entra MIDI: la ultima nota quedaria colgada).
            if (! force && id != idProgression && curTiming != nullptr && curTiming->playing && ! c.releasing)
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
//  Normal: posicion fundamental en orden del i al VII; Normal ↑ / ↓: una octava arriba / abajo;
//  Voice leading: la inversion mas cercana al i (siempre la misma).
std::vector<int> ChordAdictoProcessor::voiceFor (const Settings& s, int degree, std::vector<int>& prev) const
{
    const int place = s.placement[(size_t) juce::jlimit (0, numDegrees - 1, degree)];
    auto vs = s.voicing;
    vs.leading = isVoiceLeading (place) ? chord::LeadFixed : chord::LeadOff;
    vs.fold = false;

    const auto ch = chord::buildChord (s.key, s.scale, degree, s.colour[(size_t) degree], s.majorV);
    const auto home = chord::buildChord (s.key, s.scale, 0, s.homeColour);
    const auto offsets = unpackVoicing (s.noteOctaves[(size_t) juce::jlimit (0, numDegrees - 1, degree)]);
    auto notes = chord::voice (ch, vs, prev, &home, &offsets);

    return notes;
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

    const int pitch = chord::arp::pitchForTone (s.key, s.scale, degree, as, st.note)
                    + 12 * st.octave + octaveShift;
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
    const int n = arpHits (s, c.degree, c.colour, c.placement, chordNotes, k, hits, 2);
    const double stepStart = (double) k * s.arpStepBeats;
    arpStepNow = k;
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
            arpNotesOff (c, 0);
            c.lastFiredPpq = -1.0e9;
            c.pressPpq = -1.0e9;
            if (c.releasing) { c.used = false; updateDegreeMask(); continue; }   // ya estaba soltado: termina aca
        }

        // Pasos que empiezan en este bloque
        for (double k = std::ceil (ppqStart / len - 1e-9); k * len < ppqEnd; k += 1.0)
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

    // Progresion tocada con el proyecto: un acorde por compas
    if (s.progPlay && t.playing)
    {
        auto barAt = [&] (double ppq) { return (juce::int64) std::floor (ppq / t.barBeats + 1e-9); };
        auto slotFor = [&] (juce::int64 bar) { return (int) (((bar % s.progLen) + s.progLen) % s.progLen); };

        auto first = barAt (t.ppqStart);
        // El transporte volvio apenas para atras justo despues del borde del compas: sigue siendo el mismo compas
        if (progressionBar >= 0 && first == progressionBar - 1
            && t.ppqStart > (double) progressionBar * t.barBeats - jumpTolerance)
            first = progressionBar;
        if (first != progressionBar)
        {
            in.add ({ 0, 4, 0, {} });
            in.add ({ 0, 3, slotFor (first), {} });
            progressionBar = first;
        }
        for (auto bar = first + 1; bar * t.barBeats < t.ppqEnd(); ++bar)
        {
            const int pos = t.sampleOf (bar * t.barBeats);
            in.add ({ pos, 4, 0, {} });
            in.add ({ pos, 3, slotFor (bar), {} });
            progressionBar = bar;
        }
    }
    else if (progressionBar != -1)
    {
        in.add ({ 0, 4, 0, {} });
        progressionBar = -1;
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
            case 3:
            {
                playingSlot = e.degree;   // aca degree = casillero
                const auto si = slotInfoWith (s, e.degree);
                if (si.degree >= 0) pressChord (idProgression, 1, si.degree, 100, pos, withSlot (s, si), t, false, 12 * si.octave);
                break;
            }
            case 4: releaseChord (idProgression, pos); playingSlot = -1; break;
            default:
            {
                const auto& m = e.msg;
                if (m.isNoteOnOrOff())
                {
                    const int note = m.getNoteNumber();
                    const int ch = m.getChannel();
                    // Solo la octava de "Teclas de acordes": blancas = acordes, negras = segun "Teclas negras".
                    // El resto del teclado pasa tal cual (para tocar la melodia en la misma pista).
                    const int rel = note - s.triggerBase;
                    const int deg = (rel >= 0 && rel < 12) ? whiteKeyIndex (rel) : -1;
                    if (rel < 0 || rel >= 12)
                    {
                        emitNote (pos, m.isNoteOn(), ch, note, m.getVelocity());
                    }
                    else if (deg >= 0)
                    {
                        const int id = ch * 128 + note;
                        if (m.isNoteOn()) pressChord (id, ch, deg, m.getVelocity(), pos, s, t, true);
                        else              releaseChord (id, pos);
                    }
                    else   // teclas negras de la octava de acordes: segun "Teclas negras"
                    {
                        const int id = ch * 128 + note;
                        if (s.blackKeys == BlackThru)
                            emitNote (pos, m.isNoteOn(), ch, note, m.getVelocity());
                        else if (s.blackKeys != BlackOff)
                        {
                            if (m.isNoteOn()) pressNotes (id, ch, blackKeyNotes (s, note), m.getVelocity(), pos);
                            else              releaseChord (id, pos);
                        }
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

bool ChordAdictoProcessor::exportMidi (const juce::File& file) const
{
    const auto s = readSettings();
    juce::MidiMessageSequence seq;
    std::vector<int> prev;
    bool any = false;

    for (int slot = 0; slot < s.progLen; ++slot)
    {
        const auto si = slotInfoWith (s, slot);
        if (si.degree < 0) continue;
        any = true;
        appendChordBar (seq, withSlot (s, si), si.degree, slot, prev, 12 * si.octave);
    }

    return any && writeMidiFile (seq, file);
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
    auto g = getArpLanes();
    const int len = chord::arp::applyLanes (function, g, arpLength(), (unsigned) juce::Time::getMillisecondCounter());
    setArpLanes (g, len);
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
    juce::StringArray prog;
    for (auto& sl : slots) prog.add (juce::String (sl.load()));
    state.setProperty ("progression", prog.joinIntoString (","), nullptr);
    juce::StringArray styles;
    for (auto& st : slotStyle) styles.add (juce::String (st.load()));
    state.setProperty ("progStyle", styles.joinIntoString (","), nullptr);
    juce::StringArray sv, so, pv;
    for (auto& v : slotVoicing) sv.add (juce::String (v.load()));
    for (auto& v : slotOctave) so.add (juce::String (v.load()));
    for (auto& v : padVoicing) pv.add (juce::String (v.load()));
    state.setProperty ("progVoicing", sv.joinIntoString (","), nullptr);
    state.setProperty ("progOctave", so.joinIntoString (","), nullptr);
    state.setProperty ("padVoicing", pv.joinIntoString (","), nullptr);
    juce::StringArray orl;
    for (auto& r : openRole) orl.add (juce::String (r.load()));
    state.setProperty ("openRoles", orl.joinIntoString (","), nullptr);
    state.setProperty ("openApplied", openApplied.load(), nullptr);
    state.setProperty ("cursor", cursorSlot.load(), nullptr);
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

        auto prog = juce::StringArray::fromTokens (state.getProperty ("progression").toString(), ",", "");
        for (int i = 0; i < maxSlots; ++i)
            slots[(size_t) i] = i < prog.size() ? juce::jlimit (-1, numDegrees - 1, prog[i].getIntValue()) : -1;
        const auto styles = juce::StringArray::fromTokens (state.getProperty ("progStyle").toString(), ",", "");
        for (int i = 0; i < maxSlots; ++i)
            slotStyle[(size_t) i] = i < styles.size() ? styles[i].getIntValue() : -1;
        {
            const auto sv = juce::StringArray::fromTokens (state.getProperty ("progVoicing").toString(), ",", "");
            const auto so = juce::StringArray::fromTokens (state.getProperty ("progOctave").toString(), ",", "");
            const auto pv = juce::StringArray::fromTokens (state.getProperty ("padVoicing").toString(), ",", "");
            for (int i = 0; i < maxSlots; ++i)
            {
                slotVoicing[(size_t) i] = i < sv.size() ? sv[i].getIntValue() : neutralVoicing;
                slotOctave[(size_t) i]  = i < so.size() ? juce::jlimit (-4, 4, so[i].getIntValue()) : 0;
            }
            for (int d = 0; d < numDegrees; ++d)
                padVoicing[(size_t) d] = d < pv.size() ? pv[d].getIntValue() : neutralVoicing;
            const auto orl = juce::StringArray::fromTokens (state.getProperty ("openRoles").toString(), ",", "");
            for (int d = 0; d < numDegrees; ++d)
                openRole[(size_t) d] = d < orl.size() ? orl[d].getIntValue() : -1;
            openApplied = (bool) state.getProperty ("openApplied", false);
        }
        cursorSlot = juce::jlimit (0, maxSlots - 1, (int) state.getProperty ("cursor", 0));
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
        state.removeProperty ("openRoles", nullptr);
        state.removeProperty ("openApplied", nullptr);
        state.removeProperty ("cursor", nullptr);
        state.removeProperty ("arpGrid", nullptr);
        state.removeProperty ("arpRoll", nullptr);
        state.removeProperty ("arpLanes", nullptr);
        state.removeProperty ("arpFillIndex", nullptr);
        apvts.replaceState (state);
        ++progressionVersion;
    }
}

juce::AudioProcessorEditor* ChordAdictoProcessor::createEditor() { return new ChordAdictoEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChordAdictoProcessor(); }
