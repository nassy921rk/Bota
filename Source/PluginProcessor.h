// DAW とやりとりする部分
#pragma once
#include <array>
#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"
#include "Presets.h"
#include "MidiMap.h"

class BotaProcessor final : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    BotaProcessor();
    ~BotaProcessor() override { cancelPendingUpdate(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { engine.allSoundOff(); }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Bota"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 12.0; }

    // DAW から見える「プログラム」はプリセット音色
    int getNumPrograms() override    { return bota::kNumPresets; }
    int getCurrentProgram() override { return currentPreset.load(); }
    void setCurrentProgram (int index) override { if (index != currentPreset.load()) loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    void loadPreset (int index);
    void stepPreset (int delta) { loadPreset ((currentPreset.load() + delta + bota::kNumPresets) % bota::kNumPresets); }
    void toggleTuning();
    void toggleKeys();
    void togglePlay();
    juce::File exportPatternMidi (const juce::File& folder) const;   // いまのパターンを MIDI ファイルにする

    // ---- リズムパターン ----
    static constexpr int kDefaultPattern = 36;   // SLOW CARAVAN
    void loadPattern (int index);
    void stepPattern (int delta) { loadPattern ((currentPattern.load() + delta + bota::kNumPatterns) % bota::kNumPatterns); }
    int getCurrentPattern() const { return currentPattern.load(); }
    int getStep (int stroke, int step) const { return steps[static_cast<size_t> (stroke)][static_cast<size_t> (step)].load (std::memory_order_relaxed); }
    void setStep (int stroke, int step, int value) { steps[static_cast<size_t> (stroke)][static_cast<size_t> (step)].store (static_cast<std::uint8_t> (value), std::memory_order_relaxed); }
    void clearPattern() { for (auto& row : steps) for (auto& v : row) v.store (0); }
    bool isMuted (int stroke) const { return ((muteMask.load() >> stroke) & 1) != 0; }
    void setMuted (int stroke, bool m) { if (m) muteMask.fetch_or (1 << stroke); else muteMask.fetch_and (~(1 << stroke)); }

    // 画面の太鼓を叩いた(次の音の処理で鳴る)
    void strikeFromUi (int stroke) { uiStrikes.fetch_or (1 << stroke); }

    // MIDI LEARN: 対象が、次に届く CC / ノートを覚える。-1 で中止
    void setLearnTarget (int target) { learnTarget = target; }
    int getLearnTarget() const       { return learnTarget.load(); }
    MidiMap& getMidiMap()            { return *midiMap; }

    juce::AudioProcessorValueTreeState state;

    // 画面表示用: 叩いた回数(増えたら光らせる)、太鼓ごとの振れ、低い太鼓を押している量
    std::array<std::atomic<int>, bota::kNumStrokes> strikeSeen {};
    std::atomic<float> highLevel { 0.0f }, lowLevel { 0.0f }, pressShown { 0.0f };

    // 画面表示用: いまのステップ(止まっていれば -1)、DAW のテンポ(なければ 0)、DAW が再生中か、DAW に合わせて動いているか
    std::atomic<int> shownStep { -1 };
    std::atomic<float> hostTempo { 0.0f };
    std::atomic<bool> hostPlaying { false }, followingHost { false };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void updateEngineParams();
    void handleMidi (const juce::MidiMessage&);
    void handleAsyncUpdate() override;
    void updateTransport();
    void writeSeqMidi (juce::MidiBuffer&, int total);

    bota::Engine engine;
    std::array<std::atomic<float>*, bota::kNumParams> rawValues {};
    std::array<juce::RangedAudioParameter*, bota::kNumParams> parameters {};
    int pressIndex = 0;
    std::atomic<int> currentPreset { 0 };
    std::atomic<int> uiStrikes { 0 };
    std::array<std::array<std::atomic<std::uint8_t>, bota::kNumSteps>, bota::kNumStrokes> steps {};
    std::atomic<int> muteMask { 0 };
    std::atomic<int> currentPattern { kDefaultPattern };
    struct PendingOff { int note; int due; };   // MIDI 出力の、音を止める予定(ブロックの先頭からのサンプル数)
    std::array<PendingOff, 64> pendingOffs {};
    int pendingOffCount = 0;
    double currentRate = 44100.0;
    std::atomic<int> pendingActions { 0 };

    juce::SharedResourcePointer<MidiMap> midiMap;
    std::atomic<int> learnTarget { -1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BotaProcessor)
};
