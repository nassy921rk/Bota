// つまみ(パラメーター)の一覧。音の部分と画面の両方がここを参照します。
#pragma once
#include <array>
#include <cstdint>

namespace bota
{

// X(変数名, 画面の表示名, 日本語メモ(画面には出ません), 最小, 最大, 初期値, つまみ中央の値, 単位)
//   単位 "note" は、値が MIDI のノート番号(整数)で、画面には音名(D3 など)が出ます。
#define BOTA_PARAMS(X) \
    X(fade,    "FADE",    "退廃の度合い",                   0.0f,    1.0f,    0.35f,  0.0f,    "")     \
    X(hit,     "HIT",     "叩く硬さ",                       0.0f,    1.0f,    0.5f,   0.0f,    "")     \
    X(ring,    "RING",    "高い太鼓の黒い円の響き",         0.0f,    1.0f,    0.6f,   0.0f,    "")     \
    X(length,  "LENGTH",  "余韻の長さ",                     0.0f,    1.0f,    0.5f,   0.0f,    "")     \
    X(bend,    "BEND",    "低い太鼓の、叩いたあとの音程の上がり", 0.0f, 1.0f, 0.4f,   0.0f,    "")     \
    X(sag,     "SAG",     "皮のゆるみ(音程の下がり)",       0.0f,    1.0f,    0.3f,   0.0f,    "")     \
    X(buzz,    "BUZZ",    "皮のびりつき",                   0.0f,    1.0f,    0.15f,  0.0f,    "")     \
    X(wobble,  "WOBBLE",  "テープ揺れ",                     0.0f,    1.0f,    0.2f,   0.0f,    "")     \
    X(haze,    "HAZE",    "もや",                           0.0f,    1.0f,    0.3f,   0.0f,    "")     \
    X(hiss,    "HISS",    "砂嵐",                           0.0f,    1.0f,    0.02f,  0.0f,    "")     \
    X(chorus,  "CHORUS",  "にじみ",                         0.0f,    1.0f,    0.2f,   0.0f,    "")     \
    X(dlyTime, "TIME",    "こだま間隔",                    40.0f, 1000.0f,    420.0f, 300.0f,  "ms")   \
    X(dlyFb,   "REPEAT",  "こだま回数",                     0.0f,    0.9f,    0.3f,   0.0f,    "")     \
    X(dlyMix,  "ECHO",    "こだま量",                       0.0f,    1.0f,    0.15f,  0.0f,    "")     \
    X(revSize, "SIZE",    "部屋の広さ",                     0.0f,    1.0f,    0.65f,  0.0f,    "")     \
    X(revMix,  "GLOW",    "残響量",                         0.0f,    1.0f,    0.3f,   0.0f,    "")     \
    /* ここから下は演奏用の設定。音色を切り替えても変わりません */                              \
    X(tune,    "TUNE",    "高い太鼓の高さ(ノート番号)",    48.0f,   72.0f,   62.0f,  0.0f,    "note") \
    X(press,   "PRESS",   "低い太鼓を手のひらで押す(モジュレーションホイール)", 0.0f, 1.0f, 0.0f, 0.0f, "") \
    X(keys,    "KEYS",    "鍵盤の割り当て(0 DRUM / 1 TUNED)", 0.0f,    1.0f,    0.0f,   0.0f,    "")     \
    X(tuning,  "TUNING",  "anemoia の音階(0 NORMAL / 1 ANEMOIA)", 0.0f, 1.0f,   1.0f,   0.0f,    "")     \
    /* ここから下はリズムパターン(シーケンサ)の設定。パターンを選ぶと、SWING TEMPO LENGTH STEP も入れ替わります */ \
    X(swing,   "SWING",   "裏拍のはずみ",                   0.0f,    1.0f,    0.35f,  0.0f,    "")     \
    X(loose,   "LOOSE",   "叩くタイミングと強さのばらつき", 0.0f,    1.0f,    0.0f,   0.0f,    "")     \
    X(tempo,   "TEMPO",   "シーケンサの速さ(DAW が動いているときは DAW に従う)", 40.0f, 240.0f, 66.0f, 0.0f, "bpm") \
    X(play,    "PLAY",    "シーケンサの再生(0 止める / 1 動かす)", 0.0f, 1.0f,   0.0f,   0.0f,    "")     \
    X(patLen,  "LEN",     "パターンの長さ(1〜16。値は 0〜15)", 0.0f,   15.0f,   15.0f,  0.0f,    "")     \
    X(stepType,"STEP",    "1ステップの長さ(1/8 1/16 1/8T 1/16T)", 0.0f, 3.0f,   1.0f,   0.0f,    "")     \
    X(seqSound,"SEQ",     "シーケンサの音を内蔵音源で鳴らす(0 切る / 1 鳴らす)", 0.0f, 1.0f, 1.0f, 0.0f, "") \
    X(volume,  "VOLUME",  "音量",                           0.0f,    1.0f,    0.7f,   0.0f,    "")

struct Params
{
#define BOTA_FIELD(id, label, jp, lo, hi, def, mid, unit) float id = def;
    BOTA_PARAMS (BOTA_FIELD)
#undef BOTA_FIELD
};

struct ParamInfo
{
    const char* id;
    const char* label;
    float min, max, def, mid;
    const char* unit;
    float Params::* field;
};

inline constexpr ParamInfo kParams[] =
{
#define BOTA_INFO(id, label, jp, lo, hi, def, mid, unit) { #id, label, lo, hi, def, mid, unit, &Params::id },
    BOTA_PARAMS (BOTA_INFO)
#undef BOTA_INFO
};

inline constexpr int kNumParams = static_cast<int> (sizeof (kParams) / sizeof (kParams[0]));
inline constexpr int kNumSoundParams = kNumParams - 12;   // 音色(プリセット)に含まれる数(TUNE 以降の演奏用の設定は含まない)

// 叩き方。高い太鼓は 0〜2、低い太鼓は 3〜4
enum Stroke { kHiRim = 0, kHiRing = 1, kHiMute = 2, kLoOpen = 3, kLoMute = 4, kNumStrokes = 5 };
inline constexpr const char* kStrokeNames[kNumStrokes] = { "HI RIM", "HI RING", "HI MUTE", "LO OPEN", "LO MUTE" };
inline constexpr bool isHigh (int stroke) { return stroke <= kHiMute; }

// ---- リズムパターン ----
inline constexpr int kNumSteps = 16;
inline constexpr int kNumStepTypes = 4;
inline constexpr const char* kStepTypeNames[kNumStepTypes] = { "1/8", "1/16", "1/8T", "1/16T" };
inline constexpr int kStepsPerBeat[kNumStepTypes] = { 2, 4, 3, 6 };
inline constexpr float kStepVelocity[4] = { 0.0f, 0.5f, 0.82f, 1.0f };   // 0 なし / 1 弱い / 2 ふつう / 3 強い
using Pattern = std::array<std::array<std::uint8_t, kNumSteps>, kNumStrokes>;

// シーケンサが送り出す MIDI ノート(鍵盤 DRUM の割り当てと同じ)
inline constexpr int kSeqNote[kNumStrokes] = { 43, 40, 45, 36, 38 };

} // namespace bota
