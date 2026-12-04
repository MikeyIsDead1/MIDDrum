#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace middrum
{
const DrumInfo kDrums[kNumSlots] = {
    { "KICK",       "BOOM!"   },
    { "SNARE",      "CRACK!"  },
    { "CLOSED HAT", "tss"     },
    { "OPEN HAT",   "TSSSH!"  },
    { "TOM 1",      "DUM!"    },
    { "TOM 2",      "DOOM!"   },
    { "CRASH",      "KRAASH!" },
    { "RIDE",       "PING!"   }
};

// Generic General MIDI drum map (what most drum MIDI files use). Several notes can share one drum.
// Use LEARN on a drum to add any extra notes your MIDI uses.
static const std::vector<int> kDefaultNotes[kNumSlots] = {
    { 35, 36 },         // Kick: acoustic bass drum, bass drum 1
    { 37, 38, 40 },     // Snare: side stick, acoustic snare, electric snare
    { 42, 44 },         // Closed hat + pedal hat
    { 46 },             // Open hat
    { 50, 48, 47 },     // Tom 1: high tom, hi-mid tom, low-mid tom
    { 45, 43, 41 },     // Tom 2: low tom, high floor tom, low floor tom
    { 49, 57 },         // Crash 1, Crash 2
    { 51, 53, 59 }      // Ride 1, ride bell, ride 2
};
} // namespace middrum

using namespace middrum;

//==============================================================================
static juce::String slotId (const char* prefix, int i) { return juce::String (prefix) + juce::String (i); }

juce::AudioProcessorValueTreeState::ParameterLayout MIDDrumProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (int i = 0; i < kNumSlots; ++i)
    {
        const juce::String n (kDrums[i].name);

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { slotId ("vol", i), 1 }, n + " volume",
            juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { slotId ("pan", i), 1 }, n + " pan",
            juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f));

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { slotId ("pitch", i), 1 }, n + " pitch",
            juce::NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("st")));

        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { slotId ("mute", i), 1 }, n + " mute", false));

        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { slotId ("solo", i), 1 }, n + " solo", false));
    }
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "mainmix", 1 }, "Main mix", true));
    return layout;
}

juce::AudioProcessor::BusesProperties MIDDrumProcessor::makeBuses()
{
    auto b = BusesProperties().withOutput ("Main Mix", juce::AudioChannelSet::stereo(), true);
    for (int i = 0; i < kNumSlots; ++i)
        b = b.withOutput (kDrums[i].name, juce::AudioChannelSet::stereo(), true);
    return b;
}

MIDDrumProcessor::MIDDrumProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    formatManager.registerBasicFormats();

    for (auto& n : noteToSlot) n.store (-1);
    for (auto& h : hitCount)   h.store (0);

    for (int i = 0; i < kNumSlots; ++i)
    {
        volP[(size_t) i]   = apvts.getRawParameterValue (slotId ("vol", i));
        panP[(size_t) i]   = apvts.getRawParameterValue (slotId ("pan", i));
        pitchP[(size_t) i] = apvts.getRawParameterValue (slotId ("pitch", i));
        muteP[(size_t) i]  = apvts.getRawParameterValue (slotId ("mute", i));
        soloP[(size_t) i]  = apvts.getRawParameterValue (slotId ("solo", i));
    }

    mainMixP = apvts.getRawParameterValue ("mainmix");
    slotBuf.setSize (kNumSlots * 2, 1024);
    setDefaultNotes();
    startTimer (50);
}

MIDDrumProcessor::~MIDDrumProcessor()
{
    stopTimer();
}

void MIDDrumProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    slotBuf.setSize (kNumSlots * 2, juce::jmax (1, samplesPerBlock), false, true, true);
    for (auto& v : voices) v.active = false;
}

bool MIDDrumProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i)
    {
        const auto s = l.getChannelSet (false, i);
        if (! s.isDisabled() && s != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

juce::AudioProcessorEditor* MIDDrumProcessor::createEditor()
{
    return new MIDDrumEditor (*this);
}

//==============================================================================
// Audio
//==============================================================================
void MIDDrumProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (slotBuf.getNumSamples() < numSamples)
        slotBuf.setSize (kNumSlots * 2, numSamples, false, false, true);   // only if the host exceeds its promised block size
    slotBuf.clear (0, numSamples);

    const int audition = auditionRequest.exchange (-1);
    if (audition >= 0 && audition < kNumSlots)
        trigger (audition, 1.0f);

    int pos = 0;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int t = juce::jlimit (pos, numSamples, meta.samplePosition);
        render (pos, t - pos);
        pos = t;

        if (m.isNoteOn())
        {
            const int note = m.getNoteNumber();
            lastNote.store (note);

            if (learnSlot.load() >= 0)
            {
                learnedNote.store (note);   // captured here, applied on the message thread
                continue;
            }

            const int slot = noteToSlot[(size_t) note].load();
            if (slot >= 0)
                trigger (slot, m.getFloatVelocity());
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            for (int i = 0; i < kNumSlots; ++i) chokeSlot (i);
        }
    }
    render (pos, numSamples - pos);

    // route: main mix = all drums (if switched on); each drum also has its own stereo output
    if (mainMixP->load() > 0.5f)
        if (auto* bus = getBus (false, 0); bus != nullptr && bus->isEnabled())
        {
            auto mb = getBusBuffer (buffer, false, 0);
            for (int s = 0; s < kNumSlots; ++s)
                for (int ch = 0; ch < juce::jmin (2, mb.getNumChannels()); ++ch)
                    mb.addFrom (ch, 0, slotBuf, s * 2 + ch, 0, numSamples);
        }

    for (int s = 0; s < kNumSlots; ++s)
        if (auto* bus = getBus (false, s + 1); bus != nullptr && bus->isEnabled())
        {
            auto sb = getBusBuffer (buffer, false, s + 1);
            for (int ch = 0; ch < juce::jmin (2, sb.getNumChannels()); ++ch)
                sb.copyFrom (ch, 0, slotBuf, s * 2 + ch, 0, numSamples);
        }
}

void MIDDrumProcessor::chokeSlot (int slot)
{
    const float step = 1.0f / (float) juce::jmax (1.0, 0.01 * currentSampleRate);   // ~10 ms fade
    for (auto& v : voices)
        if (v.active && v.slot == slot && ! v.choking)
        {
            v.choking = true;
            v.chokeStep = step;
        }
}

void MIDDrumProcessor::trigger (int slot, float velocity)
{
    hitCount[(size_t) slot].fetch_add (1);

    // closed / pedal hat chokes the open hat
    if (slot == ClosedHat)
        chokeSlot (OpenHat);

    std::shared_ptr<const SampleData> d;
    {
        const juce::SpinLock::ScopedTryLockType lock (sampleLock);
        if (! lock.isLocked()) return;
        d = audioData[(size_t) slot];
    }
    if (d == nullptr || d->audio.getNumSamples() == 0) return;

    Voice* target = nullptr;
    for (auto& v : voices) if (! v.active) { target = &v; break; }
    if (target == nullptr)
    {
        target = &voices[0];
        for (auto& v : voices) if (v.age < target->age) target = &v;
    }

    target->active = true;
    target->slot = slot;
    target->sample = std::move (d);
    target->pos = 0.0;
    const float semis = pitchP[(size_t) slot]->load();
    target->ratio = (target->sample->sampleRate / currentSampleRate) * std::pow (2.0, (double) semis / 12.0);
    target->velGain = juce::jlimit (0.0f, 1.0f, velocity);
    target->chokeGain = 1.0f;
    target->choking = false;
    target->chokeStep = 0.0f;
    target->age = ++voiceCounter;
}

void MIDDrumProcessor::render (int start, int num)
{
    if (num <= 0) return;

    bool anySolo = false;
    for (int i = 0; i < kNumSlots; ++i)
        if (soloP[(size_t) i]->load() > 0.5f) anySolo = true;

    float gainL[kNumSlots], gainR[kNumSlots];
    for (int i = 0; i < kNumSlots; ++i)
    {
        const bool muted = muteP[(size_t) i]->load() > 0.5f;
        const bool solo  = soloP[(size_t) i]->load() > 0.5f;
        const bool audible = ! muted && (! anySolo || solo);

        const float db = volP[(size_t) i]->load();
        const float vol = (audible && db > -59.9f) ? juce::Decibels::decibelsToGain (db) : 0.0f;
        const float pan = juce::jlimit (-1.0f, 1.0f, panP[(size_t) i]->load());

        gainL[i] = vol * (pan > 0.0f ? 1.0f - pan : 1.0f);
        gainR[i] = vol * (pan < 0.0f ? 1.0f + pan : 1.0f);
    }

    for (auto& v : voices)
    {
        if (! v.active) continue;

        const auto& audio = v.sample->audio;
        const int len = audio.getNumSamples();
        const float* l = audio.getReadPointer (0);
        const float* r = audio.getNumChannels() > 1 ? audio.getReadPointer (1) : l;
        const float gl = gainL[v.slot] * v.velGain;
        const float gr = gainR[v.slot] * v.velGain;
        auto* outL = slotBuf.getWritePointer (v.slot * 2, start);
        auto* outR = slotBuf.getWritePointer (v.slot * 2 + 1, start);

        for (int i = 0; i < num; ++i)
        {
            const int idx = (int) v.pos;
            if (idx >= len) { v.active = false; break; }

            const float frac = (float) (v.pos - (double) idx);
            const int idx2 = idx + 1 < len ? idx + 1 : idx;
            const float sl = l[idx] + (l[idx2] - l[idx]) * frac;
            const float sr = r[idx] + (r[idx2] - r[idx]) * frac;

            if (v.choking)
            {
                v.chokeGain -= v.chokeStep;
                if (v.chokeGain <= 0.0f) { v.active = false; break; }
            }

            outL[i] += sl * gl * v.chokeGain;
            outR[i] += sr * gr * v.chokeGain;

            v.pos += v.ratio;
        }

        if (! v.active) v.sample.reset();   // safe: 'retired' / slot list still hold the data
    }
}

//==============================================================================
// Samples
//==============================================================================
std::shared_ptr<const SampleData> MIDDrumProcessor::readSample (const juce::File& file, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr)
    {
        error = "Couldn't read " + file.getFileName() + " (unsupported or damaged audio file)";
        return nullptr;
    }

    const juce::int64 maxLen = (juce::int64) (reader->sampleRate * 60.0);   // cap at 60 s per sample
    const int len = (int) juce::jmin (reader->lengthInSamples, maxLen);
    if (len <= 0)
    {
        error = file.getFileName() + " is empty";
        return nullptr;
    }

    const int chans = reader->numChannels >= 2 ? 2 : 1;
    auto d = std::make_shared<SampleData>();
    d->audio.setSize (chans, len);
    d->sampleRate = reader->sampleRate;
    reader->read (&d->audio, 0, len, 0, true, chans == 2);
    return d;
}

void MIDDrumProcessor::setAudioData (int slot, std::shared_ptr<const SampleData> d)
{
    std::shared_ptr<const SampleData> old;
    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        old = std::move (audioData[(size_t) slot]);
        audioData[(size_t) slot] = d;
    }
    slots[(size_t) slot].data = d;
    if (old != nullptr) retired.push_back (std::move (old));
}

juce::String MIDDrumProcessor::loadSample (int slot, const juce::File& file)
{
    jassert (juce::isPositiveAndBelow (slot, kNumSlots));
    auto& s = slots[(size_t) slot];
    s.file = file;

    juce::String error;
    std::shared_ptr<const SampleData> d;

    if (! file.existsAsFile())  error = "File not found: " + file.getFullPathName();
    else                        d = readSample (file, error);

    s.missing = (d == nullptr);
    setAudioData (slot, d);
    sendChangeMessage();
    return error;
}

void MIDDrumProcessor::clearSlot (int slot)
{
    auto& s = slots[(size_t) slot];
    s.file = juce::File();
    s.missing = false;
    setAudioData (slot, nullptr);
    sendChangeMessage();
}

int MIDDrumProcessor::getNumMissing() const
{
    int n = 0;
    for (auto& s : slots) if (s.missing) ++n;
    return n;
}

void MIDDrumProcessor::timerCallback()
{
    applyPendingLearn();

    for (size_t i = retired.size(); i-- > 0;)
        if (retired[i].use_count() == 1)
            retired.erase (retired.begin() + (std::ptrdiff_t) i);
}

//==============================================================================
// MIDI map
//==============================================================================
void MIDDrumProcessor::setDefaultNotes()
{
    for (int i = 0; i < kNumSlots; ++i)
        slots[(size_t) i].notes = kDefaultNotes[i];
    rebuildNoteMap();
}

void MIDDrumProcessor::rebuildNoteMap()
{
    for (auto& n : noteToSlot) n.store (-1);
    for (int i = 0; i < kNumSlots; ++i)
        for (int note : slots[(size_t) i].notes)
            if (juce::isPositiveAndBelow (note, 128))
                noteToSlot[(size_t) note].store (i);
}

void MIDDrumProcessor::resetMidiMap()
{
    setDefaultNotes();
    sendChangeMessage();
}

void MIDDrumProcessor::assignNote (int slot, int note)
{
    if (! juce::isPositiveAndBelow (note, 128)) return;

    for (auto& s : slots)
        s.notes.erase (std::remove (s.notes.begin(), s.notes.end(), note), s.notes.end());

    auto& n = slots[(size_t) slot].notes;
    n.push_back (note);
    std::sort (n.begin(), n.end());
    rebuildNoteMap();
    sendChangeMessage();
}

void MIDDrumProcessor::clearNotes (int slot)
{
    slots[(size_t) slot].notes.clear();
    rebuildNoteMap();
    sendChangeMessage();
}

int MIDDrumProcessor::getSlotForNote (int note) const
{
    return juce::isPositiveAndBelow (note, 128) ? noteToSlot[(size_t) note].load() : -1;
}

void MIDDrumProcessor::applyPendingLearn()
{
    const int note = learnedNote.exchange (-1);
    const int slot = learnSlot.load();
    if (note >= 0 && slot >= 0)
    {
        assignNote (slot, note);
        learnSlot.store (-1);
    }
}

juce::String MIDDrumProcessor::getNotesText (int slot) const
{
    const auto& n = slots[(size_t) slot].notes;
    if (n.empty()) return "no MIDI notes";

    juce::StringArray parts;
    for (int x : n) parts.add (juce::String (x));
    return "MIDI " + parts.joinIntoString (", ");
}

//==============================================================================
// State + kits
//==============================================================================
juce::File MIDDrumProcessor::getKitsFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("MIDDrum").getChildFile ("Kits");
}

juce::ValueTree MIDDrumProcessor::buildKitTree (const juce::File& baseDir)
{
    juce::ValueTree root ("MIDDRUM");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("kitName", kitName, nullptr);
    root.addChild (apvts.copyState(), -1, nullptr);

    juce::ValueTree list ("SLOTS");
    for (int i = 0; i < kNumSlots; ++i)
    {
        const auto& s = slots[(size_t) i];
        juce::ValueTree t ("SLOT");
        t.setProperty ("index", i, nullptr);
        t.setProperty ("path", s.file == juce::File() ? juce::String() : s.file.getFullPathName(), nullptr);
        t.setProperty ("name", s.file.getFileName(), nullptr);

        if (baseDir != juce::File() && s.file != juce::File() && s.file.isAChildOf (baseDir))
            t.setProperty ("rel", s.file.getRelativePathFrom (baseDir).replaceCharacter ('\\', '/'), nullptr);

        juce::StringArray notes;
        for (int n : s.notes) notes.add (juce::String (n));
        t.setProperty ("notes", notes.joinIntoString (","), nullptr);
        list.addChild (t, -1, nullptr);
    }
    root.addChild (list, -1, nullptr);
    return root;
}

int MIDDrumProcessor::applyKitTree (const juce::ValueTree& tree, const juce::File& baseDir)
{
    if (! tree.hasType ("MIDDRUM")) return -1;

    kitName = tree.getProperty ("kitName").toString();

    auto params = tree.getChildWithName ("PARAMS");
    if (params.isValid())
        apvts.replaceState (params);

    auto list = tree.getChildWithName ("SLOTS");
    if (list.isValid())
    {
        for (auto t : list)
        {
            const int i = (int) t.getProperty ("index", -1);
            if (! juce::isPositiveAndBelow (i, kNumSlots)) continue;

            // notes
            auto& notes = slots[(size_t) i].notes;
            notes.clear();
            for (auto& tok : juce::StringArray::fromTokens (t.getProperty ("notes").toString(), ",", ""))
                if (tok.trim().isNotEmpty() && juce::isPositiveAndBelow (tok.getIntValue(), 128))
                    notes.push_back (tok.getIntValue());

            // sample: stored path, then path relative to the kit file, then the kit folder by file name
            const juce::String path = t.getProperty ("path").toString();
            if (path.isEmpty()) { clearSlot (i); continue; }

            juce::File f (path);
            if (! f.existsAsFile())
            {
                const juce::String rel = t.getProperty ("rel").toString();
                const juce::String name = path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);

                if (baseDir != juce::File())
                {
                    juce::File candidates[] = { rel.isNotEmpty() ? baseDir.getChildFile (rel) : juce::File(),
                                                baseDir.getChildFile ("Samples").getChildFile (name),
                                                baseDir.getChildFile (name) };
                    for (auto& c : candidates)
                        if (c != juce::File() && c.existsAsFile()) { f = c; break; }
                }
            }
            loadSample (i, f);
        }
    }
    rebuildNoteMap();
    sendChangeMessage();
    return getNumMissing();
}

void MIDDrumProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = buildKitTree ({}).createXml())
        copyXmlToBinary (*xml, dest);
}

void MIDDrumProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName ("MIDDRUM"))
            applyKitTree (juce::ValueTree::fromXml (*xml), {});
}

juce::Result MIDDrumProcessor::saveKit (const juce::File& file)
{
    auto target = file.withFileExtension ("midkit");
    target.getParentDirectory().createDirectory();
    kitName = target.getFileNameWithoutExtension();

    auto xml = buildKitTree (target.getParentDirectory()).createXml();
    if (xml == nullptr || ! xml->writeTo (target))
        return juce::Result::fail ("Couldn't write " + target.getFullPathName());

    kitFile = target;
    sendChangeMessage();
    return juce::Result::ok();
}

juce::Result MIDDrumProcessor::loadKit (const juce::File& file, int& numMissing)
{
    numMissing = 0;
    auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName ("MIDDRUM"))
        return juce::Result::fail (file.getFileName() + " isn't a MIDDrum kit");

    kitFile = file;
    numMissing = applyKitTree (juce::ValueTree::fromXml (*xml), file.getParentDirectory());
    kitName = file.getFileNameWithoutExtension();
    return juce::Result::ok();
}

int MIDDrumProcessor::relinkFromFolder (const juce::File& folder)
{
    int found = 0;
    for (int i = 0; i < kNumSlots; ++i)
    {
        if (! slots[(size_t) i].missing || slots[(size_t) i].file == juce::File()) continue;

        const auto name = slots[(size_t) i].file.getFileName();
        auto matches = folder.findChildFiles (juce::File::findFiles, true, name);
        if (matches.isEmpty()) continue;

        if (loadSample (i, matches.getFirst()).isEmpty())
            ++found;
    }
    return found;
}

juce::Result MIDDrumProcessor::collectSamples (const juce::File& folder, int& numCopied)
{
    numCopied = 0;
    auto samplesDir = folder.getChildFile ("Samples");
    if (! samplesDir.createDirectory())
        return juce::Result::fail ("Couldn't create " + samplesDir.getFullPathName());

    for (int i = 0; i < kNumSlots; ++i)
    {
        auto& s = slots[(size_t) i];
        if (s.file == juce::File() || ! s.file.existsAsFile()) continue;

        // slot number prefix keeps two different samples with the same name apart
        auto dest = samplesDir.getChildFile (juce::String::formatted ("%02d_", i + 1) + s.file.getFileName());
        if (dest != s.file && ! s.file.copyFileTo (dest))
            return juce::Result::fail ("Couldn't copy " + s.file.getFileName());

        loadSample (i, dest);
        ++numCopied;
    }

    return saveKit (folder.getChildFile (folder.getFileName() + ".midkit"));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MIDDrumProcessor();
}
