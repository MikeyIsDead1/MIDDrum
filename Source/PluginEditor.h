#pragma once
#include "PluginProcessor.h"

class MIDDrumEditor;

/** The dashed "+ add a sample" tile after the last drum. */
class AddCell : public juce::Component
{
public:
    std::function<void()> onClick;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override  { if (onClick && contains (e.getPosition())) onClick(); }
private:
    bool hover = false;
};

//==============================================================================
/** Wobbly crayon look for knobs and buttons. */
class CrayonLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CrayonLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
};

//==============================================================================
/** One hand-drawn drum: drop target, audition button, knobs, mute/solo/learn. */
class DrumCell : public juce::Component,
                 public juce::FileDragAndDropTarget
{
public:
    DrumCell (MIDDrumProcessor&, int slot);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    /** called ~30x/second by the editor */
    void tick();

private:
    void browse();
    void rename();
    void confirmRemove();
    void load (const juce::File&);

    MIDDrumProcessor& proc;
    const int slot;
    float flash = 0.0f;
    uint32_t lastHits = 0;
    bool dragOver = false;
    juce::String lastNotesText, lastLearnText, lastName;

    juce::Slider vol, pan, pitch;
    juce::ToggleButton mute { "M" }, solo { "S" }, learn { "LEARN" };
    juce::TextButton loadBtn { "LOAD" }, renameBtn { "NAME" }, removeBtn { "X" };
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SA> volA, panA, pitchA;
    std::unique_ptr<BA> muteA, soloA;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumCell)
};

//==============================================================================
class MIDDrumEditor : public juce::AudioProcessorEditor,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    explicit MIDDrumEditor (MIDDrumProcessor&);
    ~MIDDrumEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;

    void refresh();
    void layoutCells();
    void refreshKitList();
    void loadKitFile (const juce::File&);
    void promptRelink (int numMissing);
    void chooseRelinkFolder();
    void openKit();
    void saveKit();
    void saveKitAs();
    void deleteKit();
    void collectSamples();
    void showError (const juce::String& title, const juce::String& msg);

    MIDDrumProcessor& proc;
    CrayonLookAndFeel lnf;
    juce::Viewport viewport;
    juce::Component panel;
    AddCell addCell;
    uint32_t lastActiveMask = 0;
    bool scrollToEnd = false;
    std::array<std::unique_ptr<DrumCell>, middrum::kNumSlots> cells;

    juce::ComboBox kitBox;
    juce::Array<juce::File> kitFiles;
    bool refreshingList = false;
    juce::TextButton openBtn { "Open..." }, saveBtn { "Save" }, saveAsBtn { "Save As..." },
                     deleteBtn { "Delete" }, collectBtn { "Collect" }, resetBtn { "Reset MIDI" },
                     fixBtn { "Fix missing samples" };
    juce::ToggleButton mainMixBtn { "MAIN MIX" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> mainMixA;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String lastFooter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MIDDrumEditor)
};
