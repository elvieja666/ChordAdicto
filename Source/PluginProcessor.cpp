#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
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
    }

    l.add (std::make_unique<AudioParameterInt> (ParameterID { "voices", 1 }, "Voces", 3, 5, 4));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "register", 1 }, "Registro", 40, 80, 60,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return String (chord::noteName (v)); })));
    toggle ("open",      "Abierto", false);
    toggle ("bass",      "Bajo", true);
    choice ("leading",   "Voice leading", namesOf (chord::numLeadings, chord::leadingName), chord::LeadFixed);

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

    // Arpegio
    StringArray arpPatterns;
    for (auto& p : chord::arp::patterns()) arpPatterns.add (p.name);
    choice ("arpPattern", "Arp patron",  arpPatterns, 0);
    choice ("arpMelody",  "Arp melodia", namesOf (4, chord::arp::melodyName), 1);
    choice ("arpTop",     "Arp nota de arriba", namesOf (4, chord::arp::topName), 2);
    choice ("arpReg",     "Arp registro", namesOf (3, chord::arp::registerName), 1);
    choice ("arpCommon",  "Arp arriba", { "Notas comunes", "Sigue acorde" }, 0);
    choice ("arpFill",    "Arp remate", { "No", "Cada compas", "Cada 2", "Cada 4" }, 0);
    choice ("arpRate",    "Arp velocidad", { "1/16", "1/8" }, 0);
    choice ("arpLength",  "Arp largo", { "Ligado", "Corto" }, 0);
    toggle ("arpGap",     "Arp hueco", false);

    choice ("progLen", "Largo", { "4 compases", "8 compases" }, 0);
    toggle ("progPlay", "Tocar progresion", false);
    return l;
}

ChordAdictoProcessor::ChordAdictoProcessor()
    : AudioProcessor (BusesProperties()),
      apvts (*this, nullptr, "ChordAdicto", createLayout())
{
    for (auto& s : slots) s.store (-1);
    raw.reserve (2048);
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
    }
    s.voicing.voices    = (int) get ("voices");
    s.voicing.centre    = (int) get ("register");
    s.voicing.open      = get ("open") > 0.5f;
    s.voicing.bass      = get ("bass") > 0.5f;
    s.voicing.leading   = (int) get ("leading");
    s.strumMs   = get ("strum");
    s.strumDown = get ("strumDir") > 0.5f;
    s.pattern   = juce::jlimit (0, (int) chord::patterns().size() - 1, (int) get ("pattern"));
    s.gate      = get ("gate") / 100.0;
    s.swing     = get ("swing") / 100.0;
    s.progLen   = get ("progLen") > 0.5f ? 8 : 4;
    s.progPlay  = get ("progPlay") > 0.5f;

    static const int fills[] = { 0, 1, 2, 4 };
    s.arp.pattern     = juce::jlimit (0, (int) chord::arp::patterns().size() - 1, (int) get ("arpPattern"));
    s.arp.melody      = (int) get ("arpMelody");
    s.arp.top         = (int) get ("arpTop");
    s.arp.reg         = (int) get ("arpReg");
    s.arp.commonTones = get ("arpCommon") < 0.5f;
    s.arp.fillEvery   = fills[juce::jlimit (0, 3, (int) get ("arpFill"))];
    s.arp.eighths     = get ("arpRate") > 0.5f;
    s.arp.shortNotes  = get ("arpLength") > 0.5f;
    s.arp.gap         = get ("arpGap") > 0.5f;
    s.arp.majorV      = s.majorV;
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
    releaseChord (id, pos);

    ActiveChord* c = nullptr;
    for (auto& slot : chords) if (! slot.used) { c = &slot; break; }
    if (c == nullptr) return;

    const auto ch = chord::buildChord (s.key, s.scale, degree, s.colour[(size_t) degree], s.majorV);
    const auto home = chord::buildChord (s.key, s.scale, 0, s.colour[0]);
    const auto notes = chord::voice (ch, s.voicing, previousVoicing, &home);

    *c = ActiveChord {};
    c->used = true;
    c->id = id;
    c->channel = channel;
    c->degree = degree;
    c->rhythm = s.rhythm[(size_t) degree];
    c->velocity = velocity;
    c->numNotes = juce::jmin ((int) notes.size(), maxNotes);
    for (int i = 0; i < c->numNotes; ++i) c->notes[(size_t) i] = notes[(size_t) i];

    if (fromUser && recording.load())
    {
        const int len = s.progLen;
        const int cur = juce::jlimit (0, len - 1, cursorSlot.load());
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

            // Si tocas apenas despues de un paso, ese paso suena igual
            const double len = chord::arp::stepBeats (s.arp);
            const double k = std::floor (c->pressPpq / len + 1e-9);
            const double start = k * len;
            if (c->pressPpq - start < juce::jmin (0.125, len * 0.5))
            {
                const int n = chord::arp::noteAt (s.key, s.scale, degree, s.arp, (long long) k, s.colour[(size_t) degree]);
                arpStepNow = (long long) k;
                if (n >= 0)
                {
                    emitNote (pos, true, channel, n, velocity);
                    c->arpSounding = true;
                    c->arpNote = n;
                    c->arpOffPpq = start + len * chord::arp::gateOf (s.arp);
                }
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

void ChordAdictoProcessor::releaseChord (int id, int pos)
{
    for (auto& c : chords)
    {
        if (! c.used || c.id != id) continue;

        if (c.rhythm == chord::Arpegio)
        {
            if (c.arpSounding) emitNote (pos, false, c.channel, c.arpNote, 0);
            c.arpSounding = false;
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
        if (c.used) releaseChord (c.id, pos);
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

void ChordAdictoProcessor::scheduleArps (const Settings& s, const BlockTiming& t)
{
    const double len = chord::arp::stepBeats (s.arp);
    const double gate = chord::arp::gateOf (s.arp);
    const double ppqStart = t.ppqStart, ppqEnd = t.ppqEnd();

    for (auto& c : chords)
    {
        if (! c.used || c.rhythm != chord::Arpegio) continue;

        auto noteOff = [&] (int pos)
        {
            if (c.arpSounding) emitNote (pos, false, c.channel, c.arpNote, 0);
            c.arpSounding = false;
        };

        // El transporte salto para atras (loop) o cambio de reloj
        if (ppqStart < c.prevPpqEnd - 1e-6 || (c.arpSounding && c.arpOffPpq > ppqEnd + 16.0))
        {
            noteOff (0);
            c.lastFiredPpq = -1.0e9;
            c.pressPpq = -1.0e9;
        }

        for (double k = std::ceil (ppqStart / len - 1e-9); k * len < ppqEnd; k += 1.0)
        {
            const double start = k * len;
            if (start <= c.lastFiredPpq + 1e-9 || start < c.pressPpq - 1e-9) continue;

            if (c.arpSounding)
                noteOff (t.sampleOf (juce::jmax (ppqStart, juce::jmin (c.arpOffPpq, start))));

            const int n = chord::arp::noteAt (s.key, s.scale, c.degree, s.arp, (long long) k, s.colour[(size_t) c.degree]);
            arpStepNow = (long long) k;
            arpDegree = c.degree;
            if (n >= 0)
            {
                emitNote (t.sampleOf (start), true, c.channel, n, c.velocity);
                c.arpSounding = true;
                c.arpNote = n;
                c.arpOffPpq = start + len * gate;
            }
            c.lastFiredPpq = start;
        }

        if (c.arpSounding && c.arpOffPpq < ppqEnd)
            noteOff (t.sampleOf (juce::jmax (c.arpOffPpq, ppqStart)));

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
                const int deg = slots[(size_t) e.degree].load();
                if (deg >= 0) pressChord (idProgression, 1, deg, 100, pos, s, t, false);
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

    const auto ch = chord::buildChord (s.key, s.scale, deg, s.colour[(size_t) deg], s.majorV);
    const auto home = chord::buildChord (s.key, s.scale, 0, s.colour[0]);
    const auto notes = chord::voice (ch, s.voicing, prev, &home);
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
        const double len = chord::arp::stepBeats (s.arp);
        const double gate = chord::arp::gateOf (s.arp);
        for (double k = std::round (barStart / len); k * len < barEnd - 1e-9; k += 1.0)
        {
            const int n = chord::arp::noteAt (s.key, s.scale, deg, s.arp, (long long) k, s.colour[(size_t) deg]);
            if (n >= 0) add (n, k * len, k * len + len * gate);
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
        const int deg = slots[(size_t) slot].load();
        if (deg < 0) continue;
        any = true;
        appendChordBar (seq, s, deg, slot, prev);
    }

    return any && writeMidiFile (seq, file);
}

std::array<ChordAdictoProcessor::ArpCell, 16> ChordAdictoProcessor::arpBar (int degree, long long firstStep) const
{
    const auto s = readSettings();
    std::array<ArpCell, 16> out {};
    for (int i = 0; i < 16; ++i)
    {
        const long long step = firstStep + i;
        const auto r = chord::arp::roleAt (s.arp, step);
        const int n = chord::arp::noteAt (s.key, s.scale, degree, s.arp, step, s.colour[(size_t) degree]);
        int kind = 0;
        if (n < 0)                       kind = 3;
        else if (r.role == chord::arp::B) kind = 1;
        else if (r.isTop)                kind = 2;

        // grado respecto de la fundamental (en pasos de escala, sin octava)
        int steps = 0;
        if (r.role != chord::arp::B && r.role != chord::arp::R)
            steps = r.isTop ? chord::arp::topBase (s.arp.top) + r.melodic : r.role;
        int shown = chord::arp::shownDegree (steps, s.colour[(size_t) degree]);
        if (shown == 1 && n >= 0)   // dentro de la primera octava sobre el grave es una 2da, no una 9na
        {
            const int bass = chord::arp::bassPitch ((s.key + chord::scaleSteps (s.scale)[(size_t) degree]) % 12, s.arp.reg);
            if (n - bass < 12) shown = 7;
        }
        out[(size_t) i] = { n, kind, shown };
    }
    return out;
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
    state.setProperty ("cursor", cursorSlot.load(), nullptr);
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
        cursorSlot = juce::jlimit (0, maxSlots - 1, (int) state.getProperty ("cursor", 0));
        state.removeProperty ("progression", nullptr);
        state.removeProperty ("cursor", nullptr);
        apvts.replaceState (state);
        ++progressionVersion;
    }
}

juce::AudioProcessorEditor* ChordAdictoProcessor::createEditor() { return new ChordAdictoEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChordAdictoProcessor(); }
