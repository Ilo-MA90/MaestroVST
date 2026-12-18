#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Skin.h"

//==============================================================================
class MaestroLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MaestroLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override {}
    juce::Font getSliderPopupFont (juce::Slider&) override { return Skin::heavyFont (12.0f); }
    juce::Font getPopupMenuFont() override { return Skin::heavyFont (13.0f); }

private:
    std::map<int, juce::Image> knobCache;
};

//==============================================================================
// Chicken-head selector with a backlit window. Drag to change, or click the window for a menu.
class SelectorSlider : public juce::Slider
{
public:
    SelectorSlider();
    void mouseDown (const juce::MouseEvent&) override;
protected:
    virtual void addExtraMenuItems (juce::PopupMenu&) {}
    virtual void extraMenuItemChosen (int) {}
};

// A channel's sound picker: the menu also offers to load your own sample.
class SoundSelector : public SelectorSlider
{
public:
    SoundSelector (MaestroProcessor& p, int channel);
private:
    void addExtraMenuItems (juce::PopupMenu&) override;
    void extraMenuItemChosen (int) override;
    MaestroProcessor& processor;
    int channel;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
// An LCD number with - and + keys: drag the digits, scroll, or tap the keys.
class NumberBox : public juce::Component
{
public:
    NumberBox (juce::RangedAudioParameter& param, juce::UndoManager* um = nullptr);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void setActive (bool a) { if (a != active) { active = a; repaint(); } }

private:
    void step (int delta);
    int value() const;
    void setValue (int v);

    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    juce::TextButton minus, plus;
    juce::Rectangle<float> lcd;
    bool active = true;
    int dragStart = 0;
};

//==============================================================================
// The beat keys: click a key to step it ACCENT > OFF > BEAT, drag across keys to set them alike,
// right-click a key for its own subdivision and more.
class PatternGrid : public juce::Component
{
public:
    explicit PatternGrid (MaestroProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    Skin::BeatView view;
    void refreshFromPattern (int beats);

private:
    int findBeat (juce::Point<float> panelPos) const;
    void showBeatMenu (int beat);

    MaestroProcessor& processor;
    int paintState = -1;     // while dragging: the state being painted
};

//==============================================================================
class HitArea : public juce::Component
{
public:
    std::function<void()> onClick;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

//==============================================================================
// The 1200 x 780 front panel; the editor scales it to the window.
class FrontPanel : public juce::Component
{
public:
    explicit FrontPanel (MaestroProcessor&);
    ~FrontPanel() override;
    void paint (juce::Graphics&) override;
    void tick();

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    MaestroProcessor& processor;
    MaestroLookAndFeel lnf;

    std::vector<std::unique_ptr<juce::Component>> widgets;
    std::vector<std::unique_ptr<APVTS::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> buttonAttachments;
    NumberBox* waitBox = nullptr;
    NumberBox* entryBox = nullptr;
    PatternGrid grid;
    HitArea groupArea;
    juce::String lastGrouping;
    int lastGroupNum = -1;
    void showGroupMenu();
    void chooseGrouping (const juce::Array<int>& groups);

    juce::Image background;
    float backgroundScale = 0.0f;

    Skin::ConductorPose pose;
    Skin::Status status;
    bool lampOn[4] {};
    bool tempoLamp = false, wasAnimating = true;
    int lastPatternVersion = -1, lastPresetVersion = -1, lastBeats = -1, lastSub = -1;
    int lastDen = -1;
    double startMs = 0.0, nextBlinkMs = 0.0;
    juce::Random random;
};

//==============================================================================
class MaestroEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MaestroEditor (MaestroProcessor&);
    ~MaestroEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }

private:
    void timerCallback() override { panel.tick(); }
    FrontPanel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MaestroEditor)
};
