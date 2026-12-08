#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // Renglon "Registro" de cada pad
    enum Placement { PlaceNormal = 0, PlaceUp, PlaceDown, PlaceVoiceLeading, PlaceVLUp, PlaceVLDown, numPlacements };
    const juce::StringArray placementNames { "Normal", juce::String::fromUTF8 ("Normal \xe2\x86\x91"),
                                             juce::String::fromUTF8 ("Normal \xe2\x86\x93"), "Voice leading",
                                             juce::String::fromUTF8 ("Voice leading \xe2\x86\x91"),
                                             juce::String::fromUTF8 ("Voice leading \xe2\x86\x93") };
    const juce::StringArray placementShort { "Normal", juce::String::fromUTF8 ("Normal \xe2\x86\x91"),
                                             juce::String::fromUTF8 ("Normal \xe2\x86\x93"), "VL",
                                             juce::String::fromUTF8 ("VL \xe2\x86\x91"), juce::String::fromUTF8 ("VL \xe2\x86\x93") };
    bool isVoiceLeading (int p) { return p >= PlaceVoiceLeading; }
    int placementShift (int p) { return (p == PlaceUp || p == PlaceVLUp) ? 12 : (p == PlaceDown || p == PlaceVLDown) ? -12 : 0; }

    int packStyle (int colour, int rhythm, int place) { return (colour & 15) | ((rhythm & 15) << 4) | ((place & 15) << 8); }

    const juce::StringArray keyNames { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    const juce::StringArray triggerOctaves { "C1", "C2", "C3", "C4" };   // como en Logic: C3 = 60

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
    toggle ("thru",    "Otras notas pasan", true);

    // Color de cada pad (el selector "todos" de la interfaz los cambia a todos juntos)
    const auto colours = namesOf (chord::numColours, chord::colourName);
    const auto rhythms = namesOf (chord::numRhythms, chord::rhythmName);
    for (int d = 0; d < numDegrees; ++d)
    {
        choice (degreeId ("chordCol", d), "Color " + String (d + 1), colours, chord::Triada);
        choice (degreeId ("rhy", d), "Ritmo " + String (d + 1), rhythms, chord::Sostenido);
        choice (degreeId ("place", d), "Registro " + String (d + 1), placementNames, PlaceNormal);
    }

    l.add (std::make_unique<AudioParameterInt> (ParameterID { "voices", 1 }, "Voces", 3, 5, 4));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "register", 1 }, "Registro", 40, 80, 60,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return String (chord::noteName (v)); })));
    toggle ("open",      "Abierto", false);
    toggle ("bass",      "Bajo", true);

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "strum", 1 }, "Strum",
        NormalisableRange<float> (5.0f, 150.0f, 1.0f), 30.0f, AudioParameterFloatAttributes().withLabel ("ms")
            .withStringFromValueFunction ([] (float v, int) { return String ((int) v) + " ms"; })));
    choice ("strumDir", "Direccion", { "Arriba", "Abajo" }, 0);

    StringArray patternNames;
    for (auto& p : chord::patterns()) patternNames.add (p.name);
    choice ("pattern", "Patron", patternNames, 4);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gate", 1 }, "Gate",
        NormalisableRange<float> (10.0f, 100.0f, 1.0f), 60.0f, AudioParameterFloatAttributes().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return String ((int) v) + "%"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "swing", 1 }, "Swing",
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f, AudioParameterFloatAttributes().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return String ((int) v) + "%"; })));

    // Arpegiador por pasos
    StringArray arpRates;
    for (auto& rt : chord::arp::rates()) arpRates.add (rt.first);
    choice ("arpRate",    "Arp velocidad", arpRates, 2);
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "arpSteps", 1 }, "Arp pasos", 1, chord::arp::maxSteps, 32));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "arpOctaves", 1 }, "Arp octavas", 1, 4, 1));
    choice ("arpReg",     "Arp registro", namesOf (3, chord::arp::registerName), 1);
    toggle ("arpLatch",   "Arp latch", false);

    choice ("progLen", "Largo", { "4 compases", "8 compases" }, 0);
    toggle ("progPlay", "Tocar progresion", false);
    return l;
}

ChordAdictoProcessor::ChordAdictoProcessor()
    : AudioProcessor (BusesProperties()),
      apvts (*this, nullptr, "ChordAdicto", createLayout())
{
    for (auto& s : slots) s.store (-1);
    for (auto& s : slotStyle) s.store (-1);
    raw.reserve (2048);

    std::array<chord::arp::Step, chord::arp::maxSteps> g {};
    chord::arp::defaultGrid (g);
    for (int i = 0; i < chord::arp::maxSteps; ++i) arpGrid[(size_t) i] = chord::arp::pack (g[(size_t) i]);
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
    s.thru         = get ("thru") > 0.5f;
    for (int d = 0; d < numDegrees; ++d)
    {
        s.colour[(size_t) d] = (int) get (degreeId ("chordCol", d));
        s.rhythm[(size_t) d] = (int) get (degreeId ("rhy", d));
        s.placement[(size_t) d] = juce::jlimit (0, numPlacements - 1, (int) get (degreeId ("place", d)));
    }
    s.homeColour = s.colour[0];
    s.voicing.voices    = (int) get ("voices");
    s.voicing.centre    = (int) get ("register");
    s.voicing.open      = get ("open") > 0.5f;
    s.voicing.bass      = get ("bass") > 0.5f;
    s.voicing.leading   = chord::LeadOff;   // se define por acorde (renglon Registro)
    s.voicing.fold      = false;
    s.strumMs   = get ("strum");
    s.strumDown = get ("strumDir") > 0.5f;
    s.pattern   = juce::jlimit (0, (int) chord::patterns().size() - 1, (int) get ("pattern"));
    s.gate      = get ("gate") / 100.0;
    s.swing     = get ("swing") / 100.0;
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
    }
    else
    {
        si.colour    = juce::jlimit (0, chord::numColours - 1, st & 15);
        si.rhythm    = juce::jlimit (0, chord::numRhythms - 1, (st >> 4) & 15);
        si.placement = juce::jlimit (0, numPlacements - 1, (st >> 8) & 15);
    }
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
    }
    return s;
}

void ChordAdictoProcessor::setSlot (int slot, int degree)
{
    if (slot < 0 || slot >= maxSlots) return;
    if (degree < 0 || degree >= numDegrees) { slots[(size_t) slot] = -1; slotStyle[(size_t) slot] = -1; ++progressionVersion; return; }
    const auto s = readSettings();
    slotStyle[(size_t) slot] = packStyle (s.colour[(size_t) degree], s.rhythm[(size_t) degree], s.placement[(size_t) degree]);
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
         + placementShort[si.placement];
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
        if (c.used && c.id != idProgression) m |= 1u << c.degree;
    activeDegreeMask = m;
}

void ChordAdictoProcessor::pressChord (int id, int channel, int degree, int velocity, int pos,
                                       const Settings& s, BlockTiming& t, bool fromUser)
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
    c->velocity = velocity;
    c->numNotes = juce::jmin ((int) notes.size(), maxNotes);
    for (int i = 0; i < c->numNotes; ++i) c->notes[(size_t) i] = notes[(size_t) i];

    if (fromUser && recording.load())
    {
        const int len = s.progLen;
        const int cur = juce::jlimit (0, len - 1, cursorSlot.load());
        slotStyle[(size_t) cur] = packStyle (s.colour[(size_t) degree], s.rhythm[(size_t) degree], s.placement[(size_t) degree]);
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
                if (o.used && &o != c && (o.rhythm == chord::Stab || o.rhythm == chord::Arpegio)) otherClocked = true;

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
        case chord::Stab:
        {
            bool otherStab = false;
            for (auto& o : chords)
                if (o.used && &o != c && (o.rhythm == chord::Stab || o.rhythm == chord::Arpegio)) otherStab = true;

            // Sin transporte: el patron arranca justo cuando tocas
            if (! t.playing && ! otherStab)
                t.ppqStart = -pos / t.samplesPerBeat;

            c->pressPpq = t.ppqAt (pos);
            c->prevPpqEnd = t.ppqStart;

            // Si tocas apenas despues de un golpe, suena igual (no se pierde)
            const auto& p = chord::patterns()[(size_t) s.pattern];
            const double k = std::floor (c->pressPpq / p.lengthBeats);
            for (int kk = -1; kk <= 0; ++kk)
                for (auto& st : p.steps)
                {
                    const double start = (k + kk) * p.lengthBeats + st.start + chord::swingShift (st.start, s.swing);
                    if (start <= c->pressPpq + 1e-9 && c->pressPpq - start < 0.125)
                    {
                        for (int i = 0; i < c->numNotes; ++i) emitNote (pos, true, channel, c->notes[(size_t) i], velocity);
                        c->stabSounding = true;
                        c->stabOffPpq = start + st.length * s.gate;
                        c->lastFiredPpq = start;
                    }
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
            arpNotesOff (c, pos);
            c.used = false;
            continue;
        }

        for (int i = 0; i < c.numNotes; ++i)
        {
            const bool on = c.rhythm == chord::Stab ? c.stabSounding : c.sounded[(size_t) i];
            if (on) emitNote (pos, false, c.channel, c.notes[(size_t) i], 0);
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

void ChordAdictoProcessor::scheduleStabs (const Settings& s, const BlockTiming& t)
{
    const auto& p = chord::patterns()[(size_t) s.pattern];
    const double ppqStart = t.ppqStart, ppqEnd = t.ppqEnd();

    for (auto& c : chords)
    {
        if (! c.used || c.rhythm != chord::Stab) continue;

        auto allOff = [&] (int pos)
        {
            for (int i = 0; i < c.numNotes; ++i) emitNote (pos, false, c.channel, c.notes[(size_t) i], 0);
            c.stabSounding = false;
        };

        // El transporte salto para atras (loop) o cambio de reloj
        if (ppqStart < c.prevPpqEnd - 1e-6 || (c.stabSounding && c.stabOffPpq > ppqEnd + 16.0))
        {
            if (c.stabSounding) allOff (0);
            c.lastFiredPpq = -1.0e9;
            c.pressPpq = -1.0e9;
        }

        const double L = p.lengthBeats;
        for (double k = std::floor (ppqStart / L) - 1.0; k * L <= ppqEnd; k += 1.0)
        {
            for (auto& st : p.steps)
            {
                const double start = k * L + st.start + chord::swingShift (st.start, s.swing);
                if (start < ppqStart || start >= ppqEnd) continue;
                if (start <= c.lastFiredPpq + 1e-9 || start < c.pressPpq - 1e-9) continue;

                if (c.stabSounding && c.stabOffPpq <= start)
                    allOff (t.sampleOf (juce::jmax (c.stabOffPpq, ppqStart)));
                if (c.stabSounding)
                    allOff (t.sampleOf (start));

                const int pos = t.sampleOf (start);
                for (int i = 0; i < c.numNotes; ++i) emitNote (pos, true, c.channel, c.notes[(size_t) i], c.velocity);
                c.stabSounding = true;
                c.stabOffPpq = start + st.length * s.gate;
                c.lastFiredPpq = start;
            }
        }

        if (c.stabSounding && c.stabOffPpq < ppqEnd)
            allOff (t.sampleOf (juce::jmax (c.stabOffPpq, ppqStart)));

        c.prevPpqEnd = ppqEnd;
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
    auto notes = chord::voice (ch, vs, prev, &home);

    const int shift = placementShift (place);
    for (auto& n : notes) n = juce::jlimit (0, 127, n + shift);
    return notes;
}

// Notas de un paso del arp (en negras desde el inicio del paso)
int ChordAdictoProcessor::arpHits (const Settings& s, int degree, int colour, int place, const std::vector<int>& chordNotes,
                                   long long k, chord::arp::Hit* out, int maxOut) const
{
    if (k < 0) k = 0;
    const int len = s.arpSteps;
    const auto st = chord::arp::unpack (arpGrid[(size_t) (k % len)].load());
    if (! st.on) return 0;

    const int octaveShift = 12 * (int) ((k / len) % s.arpOctaves);   // Octavas: cada vuelta, una octava mas arriba
    const int tone = chord::arp::snapToChord (st.tone, colour);   // solo notas del acorde

    // El arp sigue el renglon Registro del acorde
    auto as = s.arp;
    as.fold = isVoiceLeading (place);          // grave cerca del i
    as.commonTones = isVoiceLeading (place);   // notas de arriba cerca de las del i
    const int base = chord::arp::pitchForTone (s.key, s.scale, degree, as, tone, colour) + placementShift (place);
    const int n = chord::arp::hitsFor (st, base, chordNotes, s.arpStepBeats, out, maxOut);
    for (int i = 0; i < n; ++i) out[i].note = juce::jlimit (0, 127, out[i].note + octaveShift);
    return n;
}

// Programa las notas del paso k; las que empiezan antes de 'fromPpq' arrancan en 'fromPpq'
void ChordAdictoProcessor::queueArpStep (ActiveChord& c, const Settings& s, long long k, double fromPpq)
{
    std::vector<int> chordNotes (c.notes.begin(), c.notes.begin() + c.numNotes);
    chord::arp::Hit hits[8];
    const int n = arpHits (s, c.degree, c.colour, c.placement, chordNotes, k, hits, 8);
    const double stepStart = (double) k * s.arpStepBeats;
    arpStepNow = k;
    arpDegree = c.degree;

    for (int i = 0; i < n && c.numArpNotes < (int) c.arpNotes.size(); ++i)
    {
        const double on = juce::jmax (fromPpq, stepStart + hits[i].start);
        const double off = stepStart + hits[i].start + hits[i].dur;
        if (off - on < 1.0 / 128.0) continue;
        c.arpNotes[(size_t) c.numArpNotes++] = { hits[i].note, on, off, false };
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
        if (ppqStart < c.prevPpqEnd - 1e-6)
        {
            arpNotesOff (c, 0);
            c.lastFiredPpq = -1.0e9;
            c.pressPpq = -1.0e9;
        }

        // Pasos que empiezan en este bloque
        for (double k = std::ceil (ppqStart / len - 1e-9); k * len < ppqEnd; k += 1.0)
        {
            const double start = k * len;
            if (start <= c.lastFiredPpq + 1e-9 || start < c.pressPpq - 1e-9) continue;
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

        const auto first = barAt (t.ppqStart);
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

    std::stable_sort (in.begin(), in.end(), [] (const InEvent& a, const InEvent& b) { return a.pos < b.pos; });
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
                if (si.degree >= 0) pressChord (idProgression, 1, si.degree, 100, pos, withSlot (s, si), t, false);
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
                    const int rel = note - s.triggerBase;
                    if (rel >= 0 && rel < 12)
                    {
                        const int deg = whiteKeyIndex (rel);
                        if (deg >= 0)
                        {
                            const int id = ch * 128 + note;
                            if (m.isNoteOn()) pressChord (id, ch, deg, m.getVelocity(), pos, s, t, true);
                            else              releaseChord (id, pos);
                        }
                        // las negras de la octava de acordes no suenan
                    }
                    else if (s.thru)
                    {
                        emitNote (pos, m.isNoteOn(), ch, note, m.getVelocity());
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

    scheduleStrums (t);
    scheduleStabs (s, t);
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
                                           int deg, int bar, std::vector<int>& prev) const
{
    constexpr double barBeats = 4.0;
    const auto& pat = chord::patterns()[(size_t) s.pattern];

    const auto notes = voiceFor (s, deg, prev);
    const double barStart = bar * barBeats, barEnd = barStart + barBeats;
    const int rhythm = s.rhythm[(size_t) deg];

    auto add = [&] (int note, double on, double off)
    {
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
    else if (rhythm == chord::Stab)
    {
        for (double k = std::floor (barStart / pat.lengthBeats); k * pat.lengthBeats < barEnd; k += 1.0)
            for (auto& st : pat.steps)
            {
                const double on = k * pat.lengthBeats + st.start + chord::swingShift (st.start, s.swing);
                if (on < barStart || on >= barEnd) continue;
                for (int n : notes) add (n, on, on + st.length * s.gate);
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
        appendChordBar (seq, withSlot (s, si), si.degree, slot, prev);
    }

    return any && writeMidiFile (seq, file);
}

// ---- Grilla del arpegiador (interfaz) -----------------------------------------
chord::arp::Step ChordAdictoProcessor::getArpStep (int i) const
{
    return chord::arp::unpack (arpGrid[(size_t) juce::jlimit (0, chord::arp::maxSteps - 1, i)].load());
}

void ChordAdictoProcessor::setArpStep (int i, const chord::arp::Step& st)
{
    arpGrid[(size_t) juce::jlimit (0, chord::arp::maxSteps - 1, i)] = chord::arp::pack (st);
    ++arpGridVersion;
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

void ChordAdictoProcessor::setArpPattern (const std::vector<chord::arp::Step>& steps)
{
    const int len = juce::jlimit (1, chord::arp::maxSteps, (int) steps.size());
    for (int i = 0; i < chord::arp::maxSteps; ++i)
        arpGrid[(size_t) i] = chord::arp::pack (i < (int) steps.size() ? steps[(size_t) i] : chord::arp::Step { false, 0, 4, 0 });
    setArpLength (len);
}

void ChordAdictoProcessor::arpApply (int function)
{
    std::array<chord::arp::Step, chord::arp::maxSteps> g {};
    for (int i = 0; i < chord::arp::maxSteps; ++i) g[(size_t) i] = chord::arp::unpack (arpGrid[(size_t) i].load());
    const int len = chord::arp::apply (function, g, arpLength(), (unsigned) juce::Time::getMillisecondCounter());
    for (int i = 0; i < chord::arp::maxSteps; ++i) arpGrid[(size_t) i] = chord::arp::pack (g[(size_t) i]);
    setArpLength (len);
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

bool ChordAdictoProcessor::saveArpPreset (const juce::String& name)
{
    if (juce::File::createLegalFileName (name.trim()).isEmpty()) return false;
    const auto s = readSettings();
    juce::XmlElement xml ("ChordAdictoArp");
    xml.setAttribute ("version", 1);
    xml.setAttribute ("steps", s.arpSteps);
    xml.setAttribute ("rate", (int) apvts.getRawParameterValue ("arpRate")->load());
    xml.setAttribute ("octaves", s.arpOctaves);
    juce::StringArray grid;
    for (int i = 0; i < s.arpSteps; ++i) grid.add (juce::String ((juce::int64) arpGrid[(size_t) i].load()));
    xml.setAttribute ("grid", grid.joinIntoString (","));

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

    const auto grid = juce::StringArray::fromTokens (xml->getStringAttribute ("grid"), ",", "");
    if (grid.isEmpty()) return false;
    std::vector<chord::arp::Step> steps;
    for (auto& g : grid) steps.push_back (chord::arp::unpack ((uint32_t) g.getLargeIntValue()));
    steps.resize ((size_t) juce::jlimit (1, chord::arp::maxSteps, xml->getIntAttribute ("steps", (int) steps.size())),
                  chord::arp::Step { false, 0, 4, 0 });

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
    setArpPattern (steps);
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
    state.setProperty ("cursor", cursorSlot.load(), nullptr);
    juce::StringArray grid;
    for (auto& g : arpGrid) grid.add (juce::String ((juce::int64) g.load()));
    state.setProperty ("arpGrid", grid.joinIntoString (","), nullptr);
    state.setProperty ("arpPreset", arpPresetName, nullptr);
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
        cursorSlot = juce::jlimit (0, maxSlots - 1, (int) state.getProperty ("cursor", 0));
        const auto grid = juce::StringArray::fromTokens (state.getProperty ("arpGrid").toString(), ",", "");
        if (grid.size() == chord::arp::maxSteps)
            for (int i = 0; i < chord::arp::maxSteps; ++i)
                arpGrid[(size_t) i] = (uint32_t) grid[i].getLargeIntValue();
        arpPresetName = state.getProperty ("arpPreset").toString();
        ++arpGridVersion;

        state.removeProperty ("progression", nullptr);
        state.removeProperty ("arpPreset", nullptr);
        state.removeProperty ("progStyle", nullptr);
        state.removeProperty ("cursor", nullptr);
        state.removeProperty ("arpGrid", nullptr);
        state.removeProperty ("arpFillIndex", nullptr);
        apvts.replaceState (state);
        ++progressionVersion;
    }
}

juce::AudioProcessorEditor* ChordAdictoProcessor::createEditor() { return new ChordAdictoEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChordAdictoProcessor(); }
