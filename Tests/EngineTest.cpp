// Headless test: audio engine, choke, mute/solo, MIDI learn, state, kit save/load, relink, collect.
#include "PluginProcessor.h"
#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf ("FAIL  %s  (line %d)\n", #cond, __LINE__); ++failures; } else std::printf ("ok    %s\n", #cond); } while (0)

static juce::File makeWav (const juce::File& f, double sr, int chans, float seconds, float freq, float decay)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, (unsigned) chans, 16, {}, 0));
    juce::AudioBuffer<float> b (chans, (int) (seconds * sr));
    for (int c = 0; c < chans; ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (c, i, 0.8f * std::sin (6.2831853f * freq * (float) i / (float) sr) * std::exp (-decay * (float) i / (float) sr));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

static float peak (const juce::AudioBuffer<float>& b, int from, int to)
{
    float p = 0; for (int c = 0; c < b.getNumChannels(); ++c) p = juce::jmax (p, b.getMagnitude (c, from, to - from)); return p;
}

static void run (MIDDrumProcessor& p, juce::AudioBuffer<float>& b, juce::MidiBuffer& m) { p.processBlock (b, m); m.clear(); }
static void flush (MIDDrumProcessor& p) { juce::AudioBuffer<float> b (18, 512); for (int i = 0; i < 120; ++i) { juce::MidiBuffer e; run (p, b, e); } }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("middrum_test");
    tmp.deleteRecursively(); tmp.createDirectory();

    auto kick  = makeWav (tmp.getChildFile ("kick.wav"), 44100, 1, 0.5f, 60.0f, 6.0f);
    auto snare = makeWav (tmp.getChildFile ("snare.wav"), 48000, 2, 0.4f, 200.0f, 8.0f);
    auto open  = makeWav (tmp.getChildFile ("open.wav"), 48000, 1, 3.0f, 800.0f, 0.2f);
    auto closed= makeWav (tmp.getChildFile ("closed.wav"), 48000, 1, 0.02f, 900.0f, 1.0f);

    MIDDrumProcessor p;
    p.setRateAndBufferSizeDetails (48000, 512);
    p.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> buf (18, 512);
    juce::MidiBuffer midi;

    CHECK (p.loadSample (0, kick).isEmpty());
    CHECK (p.loadSample (1, snare).isEmpty());
    CHECK (p.loadSample (2, closed).isEmpty());
    CHECK (p.loadSample (3, open).isEmpty());
    CHECK (p.loadSample (4, tmp.getChildFile ("nope.wav")).isNotEmpty());
    CHECK (p.slotIsMissing (4));
    p.clearSlot (4);

    // 1. kick at sample 100 -> silence before, signal after
    midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 127), 100);
    run (p, buf, midi);
    CHECK (peak (buf, 0, 100) == 0.0f);
    CHECK (peak (buf, 100, 512) > 0.1f);

    // 2. velocity scales level
    const float loud = peak (buf, 100, 512);
    flush (p);
    juce::AudioBuffer<float> b2 (18, 512);
    midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 32), 0);
    run (p, b2, midi);
    CHECK (peak (b2, 0, 512) < loud && peak (b2, 0, 512) > 0.01f);

    // 3. unmapped note is silent
    flush (p);
    midi.addEvent (juce::MidiMessage::noteOn (1, 100, (juce::uint8) 127), 0);
    run (p, buf, midi);
    CHECK (peak (buf, 0, 512) == 0.0f);
    CHECK (p.getLastNote() == 100);

    // 4. sidestick (37) and rimshot (40) trigger snare
    midi.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100), 0);
    run (p, buf, midi);
    CHECK (peak (buf, 0, 512) > 0.05f);

    // 5. mute
    flush (p);
    p.apvts.getParameter ("mute1")->setValueNotifyingHost (1.0f);
    midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 127), 0);
    run (p, buf, midi);
    CHECK (peak (buf, 0, 512) == 0.0f);
    p.apvts.getParameter ("mute1")->setValueNotifyingHost (0.0f);

    // 6. solo kick -> snare silent
    flush (p);
    p.apvts.getParameter ("solo0")->setValueNotifyingHost (1.0f);
    midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 127), 0);
    run (p, buf, midi);
    CHECK (peak (buf, 0, 512) == 0.0f);
    p.apvts.getParameter ("solo0")->setValueNotifyingHost (0.0f);

    // 7. pan hard left -> right channel silent
    flush (p);
    p.apvts.getParameter ("pan0")->setValueNotifyingHost (0.0f);
    midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 127), 0);
    run (p, buf, midi);
    CHECK (buf.getMagnitude (0, 0, 512) > 0.1f && buf.getMagnitude (1, 0, 512) == 0.0f);
    CHECK (buf.getMagnitude (2, 0, 512) > 0.1f && buf.getMagnitude (3, 0, 512) == 0.0f);   // kick's own output obeys pan too
    p.apvts.getParameter ("pan0")->setValueNotifyingHost (0.5f);

    // 8. closed hat chokes open hat
    flush (p);
    midi.addEvent (juce::MidiMessage::noteOn (1, 46, (juce::uint8) 127), 0);
    run (p, buf, midi);
    CHECK (peak (buf, 400, 512) > 0.1f);
    midi.addEvent (juce::MidiMessage::noteOn (1, 42, (juce::uint8) 1), 0);   // very quiet closed hat
    run (p, buf, midi);
    for (int i = 0; i < 2; ++i) { juce::MidiBuffer e; run (p, buf, e); }
    CHECK (peak (buf, 0, 512) < 0.01f);

    // 9. MIDI learn
    p.setLearnSlot (6);
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0);
    run (p, buf, midi);
    p.applyPendingLearn();
    CHECK (p.getSlotForNote (60) == 6);
    CHECK (p.getLearnSlot() == -1);
    p.assignNote (0, 60);
    CHECK (p.getSlotForNote (60) == 0);

    // 10. state round trip through the host-state path
    p.apvts.getParameter ("vol0")->setValueNotifyingHost (0.7f);
    juce::MemoryBlock state; p.getStateInformation (state);
    MIDDrumProcessor q; q.setRateAndBufferSizeDetails (48000, 512); q.prepareToPlay (48000, 512);
    q.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (q.slotHasSample (0) && q.slotHasSample (3));
    CHECK (q.getSlotFile (1) == snare);
    CHECK (q.getSlotForNote (60) == 0);
    CHECK (std::abs (q.apvts.getParameter ("vol0")->getValue() - 0.7f) < 0.01f);

    // 11. kit save, move a sample away, reload -> missing, relink
    auto kit = tmp.getChildFile ("kits/My Kit.midkit");
    CHECK (p.saveKit (kit).wasOk());
    CHECK (kit.existsAsFile());
    auto hidden = tmp.getChildFile ("elsewhere/deep"); hidden.createDirectory();
    CHECK (snare.moveFileTo (hidden.getChildFile ("snare.wav")));
    MIDDrumProcessor r; r.setRateAndBufferSizeDetails (48000, 512); r.prepareToPlay (48000, 512);
    int missing = 0;
    CHECK (r.loadKit (kit, missing).wasOk());
    CHECK (missing == 1);
    CHECK (r.slotIsMissing (1));
    CHECK (r.getSlotFile (1) == snare);          // path remembered
    CHECK (r.relinkFromFolder (tmp.getChildFile ("elsewhere")) == 1);
    CHECK (r.getNumMissing() == 0 && r.slotHasSample (1));

    // 12. collect samples -> portable kit folder
    auto pack = tmp.getChildFile ("Packed Kit");
    int copied = 0;
    CHECK (r.collectSamples (pack, copied).wasOk());
    CHECK (copied == 4);
    CHECK (pack.getChildFile ("Packed Kit.midkit").existsAsFile());
    CHECK (pack.getChildFile ("Samples/01_kick.wav").existsAsFile());

    // simulate moving the whole folder to another computer: kit still loads by relative path
    auto moved = tmp.getChildFile ("OtherPC/Packed Kit");
    moved.getParentDirectory().createDirectory();
    CHECK (pack.moveFileTo (moved));
    MIDDrumProcessor s; s.setRateAndBufferSizeDetails (48000, 512); s.prepareToPlay (48000, 512);
    CHECK (s.loadKit (moved.getChildFile ("Packed Kit.midkit"), missing).wasOk());
    CHECK (missing == 0);
    CHECK (s.slotHasSample (0) && s.slotHasSample (1) && s.slotHasSample (2) && s.slotHasSample (3));

    // 12b. separate outputs: kick only on its own bus (ch 2/3), snare bus (4/5) silent, main (0/1) has it
    flush (p);
    p.apvts.getParameter ("pan0")->setValueNotifyingHost (0.5f);
    midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 127), 0);
    run (p, buf, midi);
    CHECK (buf.getMagnitude (2, 0, 512) > 0.1f);                 // kick out
    CHECK (buf.getMagnitude (4, 0, 512) == 0.0f);                // snare out silent
    CHECK (buf.getMagnitude (0, 0, 512) > 0.1f);                 // main mix has it
    flush (p);
    midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 127), 0);
    run (p, buf, midi);
    CHECK (buf.getMagnitude (4, 0, 512) > 0.1f && buf.getMagnitude (6, 0, 512) == 0.0f);
    CHECK (buf.getMagnitude (2, 0, 512) == 0.0f);                // kick out silent for a snare hit
    flush (p);
    // main mix off: main silent, drum outs still live
    p.apvts.getParameter ("mainmix")->setValueNotifyingHost (0.0f);
    midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 127), 0);
    run (p, buf, midi);
    CHECK (buf.getMagnitude (0, 0, 512) == 0.0f && buf.getMagnitude (1, 0, 512) == 0.0f);
    CHECK (buf.getMagnitude (4, 0, 512) > 0.1f);
    p.apvts.getParameter ("mainmix")->setValueNotifyingHost (1.0f);
    CHECK (p.getTotalNumOutputChannels() == 18);
    flush (p);

    // GM map defaults
    CHECK (p.getSlotForNote (35) == 0 || p.getSlotForNote (36) == 0);
    CHECK (p.getSlotForNote (46) == 3 && p.getSlotForNote (51) == 7 && p.getSlotForNote (49) == 6);

    // 13. editor constructs
    { std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); CHECK (ed != nullptr && ed->getWidth() == 1100);
      if (auto* path = std::getenv ("MIDDRUM_SNAPSHOT"))
      {
          p.loadSample (4, tmp.getChildFile ("gone.wav"));       // shows the MISSING state
          p.auditionSlot (0);
          { juce::MidiBuffer e; run (p, buf, e); }
          for (int i = 0; i < 3; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil(40);
          auto img = ed->createComponentSnapshot (ed->getLocalBounds());
          juce::File out (path); out.deleteFile();
          juce::PNGImageFormat png; juce::FileOutputStream os (out); png.writeImageToStream (img, os);
      } }

    tmp.deleteRecursively();
    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures;
}
