#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Themes.h"

// A 90s hi-fi tuner face over a strip of station, air, interference, cassette and master controls. All controls live in a fixed-size content component that is scaled to the window.
class PirateSignalContent : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1440, H = 400;

    explicit PirateSignalContent (PirateSignalProcessor&);
    ~PirateSignalContent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // the snapshot tool uses these to show a moving meter in still images
    void setMeterPreview (float grDb, float strength, float dial, bool stereo, float burst);

private:
    struct Knob
    {
        int param = 0;
        juce::String label;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };
    struct Section
    {
        juce::String title;
        int onParam = -1, typeParam = -1, cols = 1;
        float natural = 120;               // natural width before scaling to the strip
        juce::Colour Theme::* cap = &Theme::capGlobal;
        std::vector<Knob*> knobs;
        juce::Rectangle<int> bounds, extra;   // extra: VU or LED ladder area
        juce::ToggleButton power;
        juce::ComboBox type;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAttach;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAttach;
    };

    Section& addSection (const juce::String& title, int onParam, int typeParam, int cols, float natural,
                         juce::Colour Theme::* cap, std::initializer_list<std::pair<int, const char*>> knobs);
    void applyTheme (int index);
    void showPresetMenu();
    void savePresetDialog();
    void timerCallback() override;
    void drawRack (juce::Graphics&);
    void drawVu (juce::Graphics&, juce::Rectangle<float>);
    void drawTuner (juce::Graphics&, juce::Rectangle<float>);

    PirateSignalProcessor& proc;
    PirateLookAndFeel lnf;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Section>> sections;
    Section* station = nullptr;
    Section* air = nullptr;

    juce::TextButton presetButton, prevButton { "<" }, nextButton { ">" }, saveButton { "SAVE" };
    juce::ComboBox themeBox;
    float needle = 0, grShown = 0, strengthShown = 1, dialShown = 0, stereoShown = 1, burstShown = 0, outMeter = -60;
    bool frozen = false;
    juce::String shownPreset;
    std::unique_ptr<juce::AlertWindow> saveWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PirateSignalContent)
};

class PirateSignalEditor : public juce::AudioProcessorEditor
{
public:
    explicit PirateSignalEditor (PirateSignalProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    PirateSignalContent& getContent() { return content; }

private:
    PirateSignalProcessor& proc;
    PirateSignalContent content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PirateSignalEditor)
};
