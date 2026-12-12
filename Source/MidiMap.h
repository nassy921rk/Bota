// MIDI LEARN の割り当て表
//   ・CC(ノブやフェーダー) → つまみ
//   ・ノート(パッド・鍵盤)  → 操作(前の音色 / 次の音色 / 音階の切り替え / 鍵盤の割り当ての切り替え)
//
// ・割り当てはキーボード側の設定なので、曲ごとではなくパソコンに1つ保存します。
//   Windows の保存先: %APPDATA%\BedroomLab\Bota\midi-map.xml
#pragma once
#include <array>
#include <atomic>
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include "Params.h"

// MIDI LEARN の対象を表す番号: 0〜(つまみの数-1) はつまみ、kLearnActionBase + 番号 は操作
inline constexpr int kLearnActionBase = 1000;
enum Action { kPrevPreset = 0, kNextPreset = 1, kToggleTuning = 2, kToggleKeys = 3, kPrevPattern = 4, kNextPattern = 5, kTogglePlay = 6, kNumActions = 7 };
inline constexpr const char* kActionNames[kNumActions] = { "SOUND <", "SOUND >", "TUNING", "KEYS", "PAT <", "PAT >", "PLAY" };

class MidiMap final : private juce::AsyncUpdater
{
public:
    MidiMap()
    {
        for (auto& s : ccToParam) s = -1;
        for (auto& s : noteToAction) s = -1;
        load();
    }

    ~MidiMap() override { cancelPendingUpdate(); saveIfChanged(); }

    // モジュレーションホイール(1。低い太鼓を押す PRESS に使う)、サステインペダル(64)、全消音などの特別な番号(120以上)は割り当てない
    static bool canAssign (int cc) { return cc >= 0 && cc < 120 && cc != 1 && cc != 64; }

    int paramFor (int cc) const    { return cc >= 0 && cc < 128 ? ccToParam[static_cast<size_t> (cc)].load() : -1; }
    int actionFor (int note) const { return note >= 0 && note < 128 ? noteToAction[static_cast<size_t> (note)].load() : -1; }
    int ccFor (int param) const    { return find (ccToParam, param); }
    int noteFor (int action) const { return find (noteToAction, action); }

    void assign (int cc, int param)
    {
        if (! canAssign (cc) || param < 0 || param >= bota::kNumParams) return;
        erase (ccToParam, param);
        ccToParam[static_cast<size_t> (cc)] = param;
        markChanged();
    }

    void assignNote (int note, int action)
    {
        if (note < 0 || note >= 128 || action < 0 || action >= kNumActions) return;
        erase (noteToAction, action);
        noteToAction[static_cast<size_t> (note)] = action;
        markChanged();
    }

    void remove (int param)      { erase (ccToParam, param); markChanged(); }
    void removeNote (int action) { erase (noteToAction, action); markChanged(); }

    void clear()
    {
        for (auto& s : ccToParam) s = -1;
        for (auto& s : noteToAction) s = -1;
        markChanged();
    }

    int getVersion() const { return version.load(); }
    static juce::String noteName (int note) { return juce::MidiMessage::getMidiNoteName (note, true, true, 3); }

private:
    using Table = std::array<std::atomic<int>, 128>;

    static int find (const Table& table, int value)
    {
        for (int i = 0; i < 128; ++i)
            if (table[static_cast<size_t> (i)].load() == value) return i;
        return -1;
    }

    static void erase (Table& table, int value)
    {
        for (auto& slot : table)
        {
            int expected = value;
            slot.compare_exchange_strong (expected, -1);
        }
    }

    static juce::File getFile()
    {
        auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        folder = folder.getChildFile ("Application Support");
       #endif
        return folder.getChildFile ("BedroomLab").getChildFile ("Bota").getChildFile ("midi-map.xml");
    }

    void markChanged()
    {
        ++version;
        unsaved = true;
        triggerAsyncUpdate(); // ファイルへの保存は、音の処理の外で行う
    }

    void handleAsyncUpdate() override { saveIfChanged(); }

    void saveIfChanged()
    {
        if (! unsaved.exchange (false)) return;
        juce::XmlElement xml ("BOTA_MIDI_MAP");
        for (int i = 0; i < 128; ++i)
        {
            if (const int param = ccToParam[static_cast<size_t> (i)].load(); param >= 0)
            {
                auto* e = xml.createNewChildElement ("MAP");
                e->setAttribute ("cc", i);
                e->setAttribute ("param", bota::kParams[param].id);
            }
            if (const int action = noteToAction[static_cast<size_t> (i)].load(); action >= 0)
            {
                auto* e = xml.createNewChildElement ("NOTE");
                e->setAttribute ("note", i);
                e->setAttribute ("action", action);
            }
        }
        const auto file = getFile();
        if (file.getParentDirectory().createDirectory().wasOk())
            xml.writeTo (file);
    }

    void load()
    {
        const auto xml = juce::parseXML (getFile());
        if (xml == nullptr || ! xml->hasTagName ("BOTA_MIDI_MAP")) return;
        for (auto* e : xml->getChildIterator())
        {
            if (e->hasTagName ("MAP"))
            {
                const int cc = e->getIntAttribute ("cc", -1);
                const auto id = e->getStringAttribute ("param");
                for (int i = 0; i < bota::kNumParams; ++i)
                    if (id == bota::kParams[i].id && canAssign (cc))
                        ccToParam[static_cast<size_t> (cc)] = i;
            }
            else if (e->hasTagName ("NOTE"))
            {
                const int note = e->getIntAttribute ("note", -1);
                const int action = e->getIntAttribute ("action", -1);
                if (note >= 0 && note < 128 && action >= 0 && action < kNumActions)
                    noteToAction[static_cast<size_t> (note)] = action;
            }
        }
    }

    Table ccToParam, noteToAction;
    std::atomic<int> version { 0 };
    std::atomic<bool> unsaved { false };
};
