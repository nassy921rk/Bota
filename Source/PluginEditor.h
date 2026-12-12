// プラグインの画面
#pragma once
#include <array>
#include <memory>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Scene.h"

// つまみ・ボタン・一覧の見た目(角ばった面で作る)
class PolyLook final : public juce::LookAndFeel_V4
{
public:
    PolyLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox&, juce::Label&) override;
};

// 右クリックを MIDI LEARN のメニューに使うための部品
template <typename Base>
struct RightClickable final : public Base
{
    using Base::Base;
    std::function<void()> onRightClick;

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
        Base::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) Base::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (! e.mods.isPopupMenu()) Base::mouseUp (e); }
};

// いまのパターンを MIDI ファイルにして、DAW のトラックへドラッグして渡すボタン。クリックだけなら、デスクトップに保存する
struct MidiDragButton final : public juce::TextButton
{
    std::function<juce::File()> makeFile;

    void mouseDown (const juce::MouseEvent& e) override { dragged = false; TextButton::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragged && e.getDistanceFromDragStart() > 6 && makeFile)
        {
            const auto file = makeFile();
            if (file.existsAsFile())
            {
                dragged = true;
                juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
            }
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragged) { dragged = false; setState (buttonNormal); return; }
        TextButton::mouseUp (e);
    }
    bool dragged = false;
};

class BotaEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BotaEditor (BotaProcessor&);
    ~BotaEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        RightClickable<juce::Slider> slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        int param = 0;
        juce::Rectangle<int> caption;
    };

    struct Target { int target; juce::Rectangle<int> area; };

    // 背景(風景と太鼓)。太鼓をクリックすると鳴る。低い太鼓は、叩いたまま上にドラッグすると音程が上がる
    struct Canvas final : public juce::Component
    {
        explicit Canvas (BotaEditor& e) : owner (e) {}
        void paint (juce::Graphics& g) override { owner.paintCanvas (g); }
        void mouseDown (const juce::MouseEvent& e) override { owner.canvasDown (e); }
        void mouseDrag (const juce::MouseEvent& e) override { owner.canvasDrag (e); }
        void mouseUp (const juce::MouseEvent&) override     { owner.canvasUp(); }
        void mouseMove (const juce::MouseEvent& e) override { owner.hoverAt (e.position); }
        void mouseExit (const juce::MouseEvent&) override   { owner.hoverAt ({ -1.0f, -1.0f }); }
        BotaEditor& owner;
    };

    // MIDI LEARN 中に重ねて表示する枠
    struct Overlay final : public juce::Component
    {
        explicit Overlay (BotaEditor& e) : owner (e) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override { owner.paintOverlay (g); }
        void mouseDown (const juce::MouseEvent& e) override { owner.overlayClicked (e); }
        BotaEditor& owner;
    };

    void paintCanvas (juce::Graphics&);
    void paintSequencer (juce::Graphics&);
    void canvasDown (const juce::MouseEvent&);
    void canvasDrag (const juce::MouseEvent&);
    void canvasUp();
    bool cellAt (juce::Point<float>, int& stroke, int& step) const;
    bool muteAt (juce::Point<float>, int& stroke) const;
    void gridDown (const juce::MouseEvent&);
    void gridDrag (const juce::MouseEvent&);
    void paintOverlay (juce::Graphics&);
    void overlayClicked (const juce::MouseEvent&);
    void touchDown (juce::Point<float>);
    void touchDrag (juce::Point<float>);
    void hoverAt (juce::Point<float>);
    void letGo();
    void beginPress (juce::Point<float> origin);
    void endPress();
    int strokeAtPoint (juce::Point<float>) const;
    void timerCallback() override;
    void renderScene();
    void addKnob (const char* id, juce::Rectangle<int> knobArea);
    void setLearnMode (bool);
    void showLearnMenu (int target);
    void refreshActionTexts();
    juce::String targetName (int target) const;
    juce::String statusText() const;

    BotaProcessor& processor;
    PolyLook look;
    Canvas canvas { *this };
    Scene scene;
    juce::Image sceneImage;

    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ComboBox presetBox;
    RightClickable<juce::TextButton> previousButton, nextButton, tuningButton, keysButton;
    juce::TextButton learnButton;
    std::unique_ptr<juce::ParameterAttachment> tuningAttachment, keysAttachment, playAttachment, seqAttachment;

    // リズムパターン
    juce::ComboBox patternBox, stepBox, lenBox;
    RightClickable<juce::TextButton> patPrevButton, patNextButton, playButton;
    juce::TextButton clearButton, resetButton, seqButton;
    MidiDragButton midiDragButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> stepAttachment, lenAttachment;
    Knob* tempoKnob = nullptr;
    int shownPattern = 0, shownStep = -1, shownHostBpm = 0;
    bool shownFollow = false, shownRunning = false;
    int paintValue = 0, lastStroke = -1, lastStep = -1;
    bool gridPainting = false;
    Overlay overlay { *this };
    std::vector<Target> targets;

    int shownPreset = 0, heldStroke = -1, hoverStroke = -1;
    bool pressing = false;
    float pressBase = 0.0f;
    juce::Point<float> pressOrigin;
    std::array<int, bota::kNumStrokes> seenStrikes {};
    std::array<float, bota::kNumStrokes> flash {};
    bool learnMode = false;
    int waitingFor = -1, shownMapVersion = -1, assignedTarget = -1, messageTicks = 0;
    float time = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BotaEditor)
};
