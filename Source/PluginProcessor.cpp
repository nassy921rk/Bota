#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
// ノート番号 ↔ 音名(60 が C3)
juce::String noteText (float v) { return juce::MidiMessage::getMidiNoteName (juce::roundToInt (v), true, true, 3); }

float noteFromText (const juce::String& text)
{
    const auto s = text.trim().toUpperCase();
    if (s.isEmpty()) return 62.0f;
    if (s.containsOnly ("0123456789")) return static_cast<float> (s.getIntValue());

    const int letter = juce::String ("C D EF G A B").indexOfChar (s[0]);   // 位置がそのまま半音の数(C=0 D=2 E=4 F=5 G=7 A=9 B=11)
    if (letter < 0 || letter == 1 || letter == 3 || letter == 6 || letter == 8 || letter == 10) return 62.0f;
    int semitone = letter, position = 1;
    if (s.length() > 1 && s[1] == '#') { ++semitone; ++position; }
    const int octave = s.substring (position).getIntValue();
    return static_cast<float> ((octave + 2) * 12 + semitone);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout BotaProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto defaults = bota::getPresetParams (0);

    for (int i = 0; i < bota::kNumParams; ++i)
    {
        const auto& info = bota::kParams[i];
        const juce::ParameterID id { juce::String (info.id), 1 };
        const juce::String name (info.label);
        const float initial = i < bota::kNumSoundParams ? defaults.*info.field : info.def;
        const juce::String key (info.id);

        if (key == "tuning")
        {
            layout.add (std::make_unique<juce::AudioParameterChoice> (id, name, juce::StringArray { "NORMAL", "ANEMOIA" }, 1));
            continue;
        }
        if (key == "keys")
        {
            layout.add (std::make_unique<juce::AudioParameterChoice> (id, name, juce::StringArray { "DRUM", "TUNED" }, 0));
            continue;
        }
        if (key == "patLen")
        {
            juce::StringArray lengths;
            for (int n = 1; n <= bota::kNumSteps; ++n) lengths.add (juce::String (n));
            layout.add (std::make_unique<juce::AudioParameterChoice> (id, name, lengths, 15));
            continue;
        }
        if (key == "stepType")
        {
            juce::StringArray types;
            for (auto* t : bota::kStepTypeNames) types.add (t);
            layout.add (std::make_unique<juce::AudioParameterChoice> (id, name, types, 1));
            continue;
        }
        if (key == "play" || key == "seqSound")
        {
            layout.add (std::make_unique<juce::AudioParameterBool> (id, name, info.def > 0.5f));
            continue;
        }
        if (key == "tune")
        {
            const auto attributes = juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return noteText (v); })
                .withValueFromStringFunction ([] (const juce::String& t) { return noteFromText (t); });
            layout.add (std::make_unique<juce::AudioParameterFloat> (id, name, juce::NormalisableRange<float> (info.min, info.max, 1.0f), initial, attributes));
            continue;
        }

        juce::NormalisableRange<float> range (info.min, info.max, key == "tempo" ? 1.0f : 0.0f);
        if (info.mid > 0.0f) range.setSkewForCentre (info.mid);
        const juce::String unit (info.unit);
        const bool plain = unit == "ms" || unit == "bpm";   // 単位つきの数(それ以外は 0〜100 %)
        const juce::String suffix = unit == "ms" ? " ms" : " BPM";

        const auto attributes = juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([plain, suffix] (float v, int) { return plain ? juce::String (juce::roundToInt (v)) + suffix
                                                                                         : juce::String (juce::roundToInt (v * 100.0f)) + " %"; })
            .withValueFromStringFunction ([plain] (const juce::String& t) { return plain ? t.getFloatValue() : t.getFloatValue() / 100.0f; });

        layout.add (std::make_unique<juce::AudioParameterFloat> (id, name, range, initial, attributes));
    }
    return layout;
}

BotaProcessor::BotaProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "BOTA", createLayout())
{
    for (int i = 0; i < bota::kNumParams; ++i)
    {
        rawValues[static_cast<size_t> (i)] = state.getRawParameterValue (bota::kParams[i].id);
        parameters[static_cast<size_t> (i)] = state.getParameter (bota::kParams[i].id);
        if (juce::String (bota::kParams[i].id) == "press") pressIndex = i;
    }

    // 最初のパターン(ステップだけ。SWING などの初期値は、このパターンに合わせてあります)
    const auto first = bota::toPattern (bota::kPatterns[kDefaultPattern]);
    for (int t = 0; t < bota::kNumStrokes; ++t)
        for (int n = 0; n < bota::kNumSteps; ++n)
            setStep (t, n, first[static_cast<size_t> (t)][static_cast<size_t> (n)]);
}

void BotaProcessor::updateEngineParams()
{
    bota::Params p;
    for (int i = 0; i < bota::kNumParams; ++i)
        p.*(bota::kParams[i].field) = rawValues[static_cast<size_t> (i)]->load (std::memory_order_relaxed);
    engine.setParams (p);
}

void BotaProcessor::prepareToPlay (double sampleRate, int)
{
    currentRate = sampleRate;
    pendingOffCount = 0;
    updateEngineParams();
    engine.prepare (sampleRate);
}

bool BotaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void BotaProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const int target = learnTarget.load();
        if (target >= kLearnActionBase)
        {
            learnTarget = -1;
            midiMap->assignNote (m.getNoteNumber(), target - kLearnActionBase);
            return;   // 覚えたときは、操作も音も出さない
        }
        const int action = midiMap->actionFor (m.getNoteNumber());
        if (action >= 0) { pendingActions.fetch_or (1 << action); triggerAsyncUpdate(); }
        else engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    }
    else if (m.isNoteOff())     engine.noteOff (m.getNoteNumber());
    else if (m.isAllSoundOff()) engine.allSoundOff();
    else if (m.isAllNotesOff()) engine.releaseAll();
    else if (m.isPitchWheel())  engine.setPitchBend (2.0f * static_cast<float> (m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isController())
    {
        const int cc = m.getControllerNumber(), value = m.getControllerValue();
        if (cc == 64) return;   // サステインペダルは使わない(叩く楽器なので)
        if (cc == 1)            // モジュレーションホイール = 低い太鼓を押す
        {
            parameters[static_cast<size_t> (pressIndex)]->setValueNotifyingHost (static_cast<float> (value) / 127.0f);
            updateEngineParams();
            return;
        }
        if (! MidiMap::canAssign (cc)) return;

        const int target = learnTarget.load();
        if (target >= 0 && target < kLearnActionBase) { learnTarget = -1; midiMap->assign (cc, target); }

        const int param = midiMap->paramFor (cc);
        if (param >= 0)
        {
            parameters[static_cast<size_t> (param)]->setValueNotifyingHost (static_cast<float> (value) / 127.0f);
            updateEngineParams();
        }
    }
}

void BotaProcessor::handleAsyncUpdate()
{
    const int actions = pendingActions.exchange (0);
    if (actions & (1 << kPrevPreset))   stepPreset (-1);
    if (actions & (1 << kNextPreset))   stepPreset (1);
    if (actions & (1 << kToggleTuning)) toggleTuning();
    if (actions & (1 << kToggleKeys))   toggleKeys();
    if (actions & (1 << kPrevPattern))  stepPattern (-1);
    if (actions & (1 << kNextPattern))  stepPattern (1);
    if (actions & (1 << kTogglePlay))   togglePlay();
}

// DAW のテンポ・再生状態・位置をエンジンに伝える
void BotaProcessor::updateTransport()
{
    double bpm = 0.0, ppq = 0.0;
    bool playing = false;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            if (const auto t = position->getBpm())         bpm = *t;
            const auto p = position->getPpqPosition();
            if (p) ppq = *p;
            playing = position->getIsPlaying() && p.hasValue();
        }
    engine.setTransport (bpm, playing, ppq);
    hostTempo.store (static_cast<float> (bpm), std::memory_order_relaxed);
    hostPlaying.store (playing, std::memory_order_relaxed);
}

// シーケンサが鳴らした音を、MIDI として出す(音を止める合図は 80 ミリ秒あと)
void BotaProcessor::writeSeqMidi (juce::MidiBuffer& midi, int total)
{
    const int offAfter = juce::roundToInt (0.08 * currentRate);
    for (int i = 0; i < engine.getSeqEventCount(); ++i)
    {
        const auto& e = engine.getSeqEvent (i);
        const int note = bota::kSeqNote[e.stroke];
        const int at = juce::jlimit (0, juce::jmax (0, total - 1), e.sample);
        midi.addEvent (juce::MidiMessage::noteOn (1, note, e.velocity), at);
        if (pendingOffCount < static_cast<int> (pendingOffs.size()))
            pendingOffs[static_cast<size_t> (pendingOffCount++)] = { note, at + offAfter };
    }
    for (int i = 0; i < pendingOffCount;)
    {
        auto& off = pendingOffs[static_cast<size_t> (i)];
        if (off.due < total)
        {
            midi.addEvent (juce::MidiMessage::noteOff (1, off.note), off.due);
            off = pendingOffs[static_cast<size_t> (--pendingOffCount)];
        }
        else { off.due -= total; ++i; }
    }
}

void BotaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2) { buffer.clear(); return; }

    updateEngineParams();

    // シーケンサの準備(ステップ・ミュート・DAW の時計)
    bota::Pattern pattern {};
    for (int t = 0; t < bota::kNumStrokes; ++t)
        for (int n = 0; n < bota::kNumSteps; ++n)
            pattern[static_cast<size_t> (t)][static_cast<size_t> (n)] = static_cast<std::uint8_t> (getStep (t, n));
    engine.setPattern (pattern);
    engine.setMuteMask (muteMask.load());
    engine.beginBlock();
    updateTransport();

    const int strikes = uiStrikes.exchange (0);
    for (int s = 0; s < bota::kNumStrokes; ++s)
        if ((strikes >> s) & 1) engine.strike (s, 0.8f);

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    // MIDI が届いた位置でぴったり区切って音を作る
    int done = 0;
    for (const auto metadata : midi)
    {
        const int at = juce::jlimit (done, total, metadata.samplePosition);
        if (at > done) { engine.render (left + done, right + done, at - done); done = at; }
        handleMidi (metadata.getMessage());
    }
    if (total > done) engine.render (left + done, right + done, total - done);
    midi.clear();
    writeSeqMidi (midi, total);

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, total);

    // 画面用の情報
    float high = 0.0f, low = 0.0f;
    engine.forEachVoice ([&] (int stroke, float level)
    {
        float& target = bota::isHigh (stroke) ? high : low;
        target = std::max (target, level);
    });
    for (int s = 0; s < bota::kNumStrokes; ++s)
        strikeSeen[static_cast<size_t> (s)].store (engine.getStrikeCount (s), std::memory_order_relaxed);
    shownStep.store (engine.getCurrentStep(), std::memory_order_relaxed);
    followingHost.store (engine.isFollowingHost(), std::memory_order_relaxed);
    highLevel.store (high, std::memory_order_relaxed);
    lowLevel.store (low, std::memory_order_relaxed);
    pressShown.store (engine.getPress(), std::memory_order_relaxed);
}

void BotaProcessor::loadPreset (int index)
{
    if (index < 0 || index >= bota::kNumPresets) return;
    currentPreset = index;
    const auto preset = bota::getPresetParams (index);

    // 音色の項目だけを書き換える(TUNE / PRESS / KEYS / TUNING / VOLUME は残す)
    for (int i = 0; i < bota::kNumSoundParams; ++i)
    {
        auto* p = parameters[static_cast<size_t> (i)];
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (preset.*(bota::kParams[i].field)));
        p->endChangeGesture();
    }
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void BotaProcessor::toggleTuning()
{
    auto* p = state.getParameter ("tuning");
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
    p->endChangeGesture();
}

void BotaProcessor::toggleKeys()
{
    auto* p = state.getParameter ("keys");
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
    p->endChangeGesture();
}

// いまのパターン(ステップ・長さ・STEP・SWING・TEMPO・ミュート)を、そのまま MIDI ファイルにする。LOOSE は入れない
juce::File BotaProcessor::exportPatternMidi (const juce::File& folder) const
{
    constexpr int ticksPerQuarter = 480;
    const auto raw = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
    const int stepType = juce::jlimit (0, bota::kNumStepTypes - 1, juce::roundToInt (raw ("stepType")));
    const int ticksPerStep = ticksPerQuarter / bota::kStepsPerBeat[stepType];
    const int length = juce::jlimit (1, bota::kNumSteps, juce::roundToInt (raw ("patLen")) + 1);
    const float swing = raw ("swing");
    const float tempo = raw ("tempo");

    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / juce::jmax (30.0f, tempo))), 0.0);
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);   // 拍子は DAW 側で合わせる

    for (int t = 0; t < bota::kNumStrokes; ++t)
    {
        if (isMuted (t)) continue;
        for (int n = 0; n < length; ++n)
        {
            const int level = juce::jlimit (0, 3, getStep (t, n));
            if (level <= 0) continue;
            // 裏のマスは SWING の分だけ後ろへ(エンジンと同じ: 1マスの 1/3 まで)
            const double start = n * ticksPerStep + ((n & 1) != 0 ? static_cast<double> (swing) / 3.0 * ticksPerStep : 0.0);
            const auto velocity = static_cast<juce::uint8> (juce::jlimit (1, 127, juce::roundToInt (bota::kStepVelocity[level] * 127.0f)));
            track.addEvent (juce::MidiMessage::noteOn (1, bota::kSeqNote[t], velocity), start);
            track.addEvent (juce::MidiMessage::noteOff (1, bota::kSeqNote[t]), start + ticksPerStep * 0.5);
        }
    }
    track.addEvent (juce::MidiMessage::endOfTrack(), length * ticksPerStep);
    track.updateMatchedPairs();

    juce::MidiFile file;
    file.setTicksPerQuarterNote (ticksPerQuarter);
    file.addTrack (track);

    const auto name = juce::File::createLegalFileName (juce::String ("Bota ") + bota::kPatterns[juce::jlimit (0, bota::kNumPatterns - 1, currentPattern.load())].name);
    folder.createDirectory();
    const auto target = folder.getChildFile (name + ".mid");
    juce::TemporaryFile temp (target);
    if (auto stream = temp.getFile().createOutputStream())
    {
        file.writeTo (*stream);
        stream.reset();
        if (temp.overwriteTargetFileWithTemporary()) return target;
    }
    return {};
}

void BotaProcessor::togglePlay()
{
    auto* p = state.getParameter ("play");
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
    p->endChangeGesture();
}

// パターンを選ぶ。ステップのほかに、SWING・TEMPO・LEN・STEP も入れ替わる(LOOSE・PLAY・SEQ は残る)
void BotaProcessor::loadPattern (int index)
{
    if (index < 0 || index >= bota::kNumPatterns) return;
    currentPattern = index;
    const auto& preset = bota::kPatterns[index];
    const auto pattern = bota::toPattern (preset);
    for (int t = 0; t < bota::kNumStrokes; ++t)
        for (int n = 0; n < bota::kNumSteps; ++n)
            setStep (t, n, pattern[static_cast<size_t> (t)][static_cast<size_t> (n)]);

    const auto set = [this] (const char* id, float value)
    {
        auto* p = state.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    };
    set ("swing", preset.swing);
    set ("tempo", preset.tempo);
    set ("patLen", static_cast<float> (preset.length - 1));
    set ("stepType", static_cast<float> (preset.stepType));
}

const juce::String BotaProcessor::getProgramName (int index)
{
    if (index < 0 || index >= bota::kNumPresets) return {};
    return bota::kPresets[index].name;
}

void BotaProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    auto tree = state.copyState();
    tree.setProperty ("preset", currentPreset.load(), nullptr);
    tree.setProperty ("pattern", currentPattern.load(), nullptr);
    tree.setProperty ("mute", muteMask.load(), nullptr);
    juce::String text;
    for (int t = 0; t < bota::kNumStrokes; ++t)
        for (int n = 0; n < bota::kNumSteps; ++n)
            text << ".oxX"[juce::jlimit (0, 3, getStep (t, n))];
    tree.setProperty ("steps", text, nullptr);
    if (auto xml = tree.createXml()) copyXmlToBinary (*xml, destination);
}

void BotaProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            currentPreset = juce::jlimit (0, bota::kNumPresets - 1, static_cast<int> (tree.getProperty ("preset", 0)));
            currentPattern = juce::jlimit (0, bota::kNumPatterns - 1, static_cast<int> (tree.getProperty ("pattern", kDefaultPattern)));
            muteMask = static_cast<int> (tree.getProperty ("mute", 0)) & ((1 << bota::kNumStrokes) - 1);
            const auto text = tree.getProperty ("steps").toString();
            if (text.length() == bota::kNumStrokes * bota::kNumSteps)
                for (int t = 0; t < bota::kNumStrokes; ++t)
                    for (int n = 0; n < bota::kNumSteps; ++n)
                        setStep (t, n, juce::jmax (0, juce::String (".oxX").indexOfChar (text[t * bota::kNumSteps + n])));
            state.replaceState (tree);
        }
}

juce::AudioProcessorEditor* BotaProcessor::createEditor() { return new BotaEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BotaProcessor(); }
