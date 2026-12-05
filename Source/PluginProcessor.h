#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace middrum
{
constexpr int kNumSlots  = 16;   // 8 drawn drums + 8 user-added extras
constexpr int kNumKit    = 8;    // the drawn drums
constexpr int kMaxVoices = 64;

enum Slot { Kick = 0, Snare, ClosedHat, OpenHat, Tom1, Tom2, Crash, Ride };

struct DrumInfo { const char* name; const char* hitWord; };
extern const DrumInfo kDrums[kNumSlots];

struct SampleData
{
    juce::AudioBuffer<float> audio;
    double sampleRate = 44100.0;
};
} // namespace middrum

//==============================================================================
class MIDDrumProcessor : public juce::AudioProcessor,
                         public juce::ChangeBroadcaster,
                         private juce::Timer
{
public:
    MIDDrumProcessor();
    ~MIDDrumProcessor() override;

    //== AudioProcessor ========================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MIDDrum"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //== Samples (message thread) ===============================================
    /** Loads a file into a slot. Returns an empty string on success, otherwise an error message.
        The slot remembers the path even if loading fails, so a kit never silently forgets a sample. */
    juce::String loadSample (int slot, const juce::File& file);
    void clearSlot (int slot);

    bool slotHasSample (int slot) const   { return slots[(size_t) slot].data != nullptr; }
    bool slotIsMissing (int slot) const   { return slots[(size_t) slot].missing; }
    bool slotHasFile (int slot) const     { return slots[(size_t) slot].file != juce::File(); }
    juce::File getSlotFile (int slot) const { return slots[(size_t) slot].file; }
    int getNumMissing() const;

    //== Extra (user-added) samples ============================================
    bool isSlotActive (int slot) const { return slots[(size_t) slot].active; }
    bool isExtraSlot (int slot) const  { return slot >= middrum::kNumKit; }
    juce::String getSlotName (int slot) const;
    void setSlotName (int slot, const juce::String& newName);
    int  getNumActiveExtras() const;
    int  addExtraSlot();                    // returns the new slot, or -1 when all extras are in use
    void removeExtraSlot (int slot);

    //== MIDI map (message thread) ==============================================
    juce::String getNotesText (int slot) const;
    std::vector<int> getSlotNotes (int slot) const { return slots[(size_t) slot].notes; }
    void assignNote (int slot, int note);          // exclusive: removes the note from other slots
    void clearNotes (int slot);
    void resetMidiMap();
    int  getSlotForNote (int note) const;          // -1 if unmapped

    void setLearnSlot (int slot)  { learnSlot.store (slot); }
    int  getLearnSlot() const     { return learnSlot.load(); }
    int  getLastNote() const      { return lastNote.load(); }
    uint32_t getHitCount (int slot) const { return hitCount[(size_t) slot].load(); }
    void applyPendingLearn();                      // called by the timer; public for tests

    void auditionSlot (int slot)  { auditionRequest.store (slot); }

    //== Kits (.midkit) =========================================================
    static juce::File getKitsFolder();
    /** Saves the whole kit (sample paths, levels, MIDI map) to a .midkit file. */
    juce::Result saveKit (const juce::File& file);
    /** Loads a .midkit. numMissing is set to the number of samples that could not be found. */
    juce::Result loadKit (const juce::File& file, int& numMissing);
    /** Looks for missing samples (by file name) inside a folder and its sub-folders. Returns how many were found. */
    int relinkFromFolder (const juce::File& folder);
    /** Copies every sample into <folder>/Samples, re-points the slots at the copies and saves <folder>/<name>.midkit. */
    juce::Result collectSamples (const juce::File& folder, int& numCopied);

    juce::String getKitName() const { return kitName; }
    juce::File   getKitFile() const { return kitFile; }
    void         setKitFile (const juce::File& f) { kitFile = f; kitName = f.getFileNameWithoutExtension(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    struct SlotState
    {
        juce::File file;
        bool missing = false;
        bool active = false;        // drawn drums are always active; extras only once added
        juce::String name;          // extras only
        std::shared_ptr<const middrum::SampleData> data;   // message-thread copy
        std::vector<int> notes;
    };

    struct Voice
    {
        bool active = false;
        int slot = 0;
        std::shared_ptr<const middrum::SampleData> sample;
        double pos = 0.0, ratio = 1.0;
        float velGain = 1.0f;
        float chokeGain = 1.0f, chokeStep = 0.0f;
        bool choking = false;
        uint64_t age = 0;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;

    void setAudioData (int slot, std::shared_ptr<const middrum::SampleData> d);
    std::shared_ptr<const middrum::SampleData> readSample (const juce::File&, juce::String& error);
    void rebuildNoteMap();
    void setDefaultNotes();
    void deactivateExtra (int slot);

    juce::ValueTree buildKitTree (const juce::File& baseDir);
    int  applyKitTree (const juce::ValueTree&, const juce::File& baseDir);

    void render (int start, int num);
    static BusesProperties makeBuses();
    void trigger (int slot, float velocity);
    void chokeSlot (int slot);

    juce::AudioFormatManager formatManager;
    std::array<SlotState, middrum::kNumSlots> slots;
    juce::String kitName;
    juce::File kitFile;

    // shared with audio thread
    juce::SpinLock sampleLock;
    std::array<std::shared_ptr<const middrum::SampleData>, middrum::kNumSlots> audioData;
    std::vector<std::shared_ptr<const middrum::SampleData>> retired;   // freed on the message thread
    std::array<std::atomic<int>, 128> noteToSlot;

    std::array<std::atomic<float>*, middrum::kNumSlots> volP {}, panP {}, pitchP {}, muteP {}, soloP {};

    juce::AudioBuffer<float> slotBuf;   // 8 stereo pairs, one per drum, routed to the output buses
    std::atomic<float>* mainMixP = nullptr;
    std::array<Voice, middrum::kMaxVoices> voices;
    uint64_t voiceCounter = 0;
    double currentSampleRate = 44100.0;

    std::atomic<int> learnSlot { -1 }, learnedNote { -1 }, lastNote { -1 }, auditionRequest { -1 };
    std::array<std::atomic<uint32_t>, middrum::kNumSlots> hitCount;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MIDDrumProcessor)
};
