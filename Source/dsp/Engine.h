// BOTA の音: 2つの太鼓(高い・低い)を、皮の震え方(いくつかの共鳴の組み合わせ)で作る + 胴の響き + 効果
#pragma once
#include <array>
#include "Common.h"
#include "Effects.h"
#include "../Params.h"

namespace bota
{

inline constexpr int kTunedFrom = 60;          // KEYS が TUNED のとき、このノート以上は高い太鼓の音程を弾く
inline constexpr int kLowBelow = 17;           // 低い太鼓は、高い太鼓より半音 17 個ぶん下
inline constexpr float kBendRange = 5.0f;      // BEND を最大にしたとき、叩いたあとに上がる音程(半音)
inline constexpr float kPressRange = 6.0f;     // PRESS を最大にしたときの音程の上がり(半音)
inline constexpr float kVoiceGain = 0.3f;      // 1音の大きさ(強く叩いて 1 つ鳴らしたとき、音量つまみの初期値でほどよく大きくなる)

// anemoia の音階: 12の音をそれぞれ少しだけずらす(単位はセント。100 で半音)
inline constexpr float kAnemoiaCents[12] = { 0, -8, 6, -14, 9, -4, 11, -3, -12, 5, -16, 7 };

inline float noteToHz (int note, bool anemoia)
{
    const float cents = anemoia ? kAnemoiaCents[((note % 12) + 12) % 12] : 0.0f;
    return 440.0f * std::exp2 ((static_cast<float> (note - 69) + cents / 100.0f) / 12.0f);
}

// 鍵盤の音名 → 叩き方(オクターブごとに同じ)
//   C C# = LO OPEN / D D# = LO MUTE / E F F# = HI RING / G G# = HI RIM / A A# B = HI MUTE
inline constexpr int kKeyStroke[12] = { kLoOpen, kLoOpen, kLoMute, kLoMute, kHiRing, kHiRing,
                                        kHiRing, kHiRim, kHiRim, kHiMute, kHiMute, kHiMute };

inline int strokeForNote (int note, bool tuned)
{
    if (tuned && note >= kTunedFrom) return kHiRing;
    return kKeyStroke[((note % 12) + 12) % 12];
}

// 叩き方ごとの、皮の震え方(8つの共鳴の強さ・消える早さ(60dB 下がるまでの秒数))と、叩いた瞬間の「パッ」という音
struct StrokeDef
{
    float amp[8], t60[8];
    float noise, noiseSec, noiseLow, noiseHigh;   // 量、長さ(秒)、通す高さの下限・上限(Hz)
    float gain, pan;
};

inline constexpr StrokeDef kDefs[kNumStrokes] =
{
    // HI RIM: ふちを叩く硬い「カン」
    { { 0.45f, 0.80f, 0.90f, 0.80f, 0.65f, 0.50f, 0.35f, 0.22f }, { 0.32f, 0.26f, 0.20f, 0.16f, 0.12f, 0.10f, 0.08f, 0.06f },
      0.30f, 0.004f, 2500.0f, 9000.0f, 0.55f, 0.66f },
    // HI RING: 黒い円のふちを叩く、のびる「ポーン」
    { { 1.00f, 0.60f, 0.42f, 0.28f, 0.18f, 0.11f, 0.07f, 0.04f }, { 1.40f, 0.90f, 0.60f, 0.42f, 0.30f, 0.22f, 0.16f, 0.12f },
      0.12f, 0.006f, 1200.0f, 6000.0f, 0.62f, 0.62f },
    // HI MUTE: 真ん中をおさえて叩く、詰まった「タッ」
    { { 0.85f, 0.55f, 0.40f, 0.28f, 0.18f, 0.10f, 0.06f, 0.03f }, { 0.085f, 0.070f, 0.055f, 0.045f, 0.035f, 0.030f, 0.025f, 0.020f },
      0.25f, 0.010f, 600.0f, 3500.0f, 0.75f, 0.62f },
    // LO OPEN: のびる低い「ボーン」
    { { 1.00f, 0.50f, 0.30f, 0.20f, 0.12f, 0.08f, 0.05f, 0.03f }, { 1.00f, 0.55f, 0.38f, 0.28f, 0.20f, 0.15f, 0.11f, 0.08f },
      0.18f, 0.012f, 80.0f, 900.0f, 0.50f, 0.38f },
    // LO MUTE: 手のひらで平らに叩く「ケッ」
    { { 0.70f, 0.60f, 0.55f, 0.50f, 0.40f, 0.30f, 0.20f, 0.10f }, { 0.070f, 0.060f, 0.050f, 0.045f, 0.040f, 0.035f, 0.030f, 0.025f },
      0.50f, 0.022f, 300.0f, 4500.0f, 0.62f, 0.38f },
};

// 理想的な丸い皮の震え方の比(ふつうの太鼓)と、きれいに整数倍になる比(タブラの黒い円のある皮)
inline constexpr float kMembrane[8]    = { 1.000f, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.500f };
inline constexpr float kLowOpenRatio[8] = { 1.0f, 1.5f, 2.0f, 2.5f, 3.0f, 3.5f, 4.0f, 4.5f };

// 1回叩いた音(皮の共鳴を、回り続ける点で作る。音程の変化もそのまま計算できる)
struct Voice
{
    static constexpr int kModes = 8;

    bool active = false;
    int stroke = 0;
    float f0 = 200.0f, velocity = 1.0f, pan = 0.5f, age = 0.0f, level = 0.0f, damp = 1.0f;
    float sagDepth = 0.0f, sagTime = 0.5f, bendDepth = 0.0f, bendTime = 0.22f, drift = 0.0f;
    float noiseAmp = 0.0f, noiseDecay = 0.99f;
    OnePoleLP noiseHigh, noiseLow;
    int counter = 0;
    float ratio[kModes] {}, amp[kModes] {}, decay[kModes] {};
    float re[kModes] {}, im[kModes] {}, rr[kModes] {}, ri[kModes] {};

    // いまの音程のずれ(セント)。叩いたあとの上がり下がりと、FADE のふらつき
    float shiftCents() const
    {
        return -sagDepth * (1.0f - std::exp (-age / sagTime))
               + bendDepth * (1.0f - std::exp (-age / bendTime))
               + drift * std::sin (kTwoPi * 0.8f * age);
    }

    void updatePitch (float sampleRate, float extraCents)
    {
        const float base = f0 * std::exp2 ((shiftCents() + extraCents) / 1200.0f);
        for (int k = 0; k < kModes; ++k)
        {
            if (amp[k] <= 0.0f) continue;
            const float f = base * ratio[k];
            if (f >= sampleRate * 0.45f) { amp[k] = 0.0f; continue; }   // 高すぎる共鳴は鳴らさない
            const float w = kTwoPi * f / sampleRate;
            rr[k] = std::cos (w);
            ri[k] = std::sin (w);
            const float m = std::sqrt (re[k] * re[k] + im[k] * im[k]);   // 回る点の大きさを 1 に保つ
            if (m > 1.0e-9f) { re[k] /= m; im[k] /= m; }
        }
    }

    void start (int s, float vel, float hz, const Params& p, float sampleRate, Random& rng)
    {
        const StrokeDef& def = kDefs[s];
        stroke = s; velocity = vel; f0 = hz; active = true; age = 0.0f; counter = 0; damp = 1.0f; level = 1.0f;
        pan = def.pan;

        const float fade = p.fade;
        const float lengthMul = 0.25f + 1.75f * std::pow (p.length, 1.3f);
        const float ring = clampf (p.ring * (1.0f - 0.75f * fade), 0.0f, 1.0f);   // FADE で黒い円の響きがくずれる
        const float bright = clampf (0.5f + 0.55f * p.hit * (0.55f + 0.45f * vel) - 0.25f * fade, 0.2f, 1.02f);
        const bool damped = (s == kHiMute || s == kLoMute);

        float timeMul = damped ? 0.7f + 0.3f * lengthMul : lengthMul;
        if (s == kHiRing) timeMul *= 0.35f + 1.4f * ring;
        if (s == kHiRim)  timeMul *= 0.6f + 0.4f * ring;
        timeMul *= 1.0f - 0.3f * fade;

        const float velGain = std::pow (vel, 1.25f) * def.gain * kVoiceGain;
        for (int k = 0; k < kModes; ++k)
        {
            const float harmonic = static_cast<float> (k + 1);
            float r;
            switch (s)
            {
                case kHiRing: r = lerp (kMembrane[k], harmonic, clampf (0.12f + 0.88f * ring, 0.0f, 1.0f)); break;
                case kHiRim:  r = lerp (kMembrane[k], harmonic, 0.3f + 0.2f * ring); break;
                case kLoOpen: r = lerp (kLowOpenRatio[k], kMembrane[k], 0.2f + 0.5f * fade); break;
                default:      r = kMembrane[k]; break;
            }
            ratio[k] = r * (1.0f + fade * 0.012f * rng.nextBipolar() + 0.001f * rng.nextBipolar());
            amp[k] = def.amp[k] * velGain * std::pow (bright, static_cast<float> (k));
            const float t60 = clampf (def.t60[k] * timeMul, 0.01f, 6.0f);
            decay[k] = std::exp (-6.9078f / (t60 * sampleRate));
            re[k] = 1.0f; im[k] = 0.0f; rr[k] = 1.0f; ri[k] = 0.0f;
        }

        // 叩いた瞬間の「パッ」(帯域を絞ったノイズ)
        noiseAmp = def.noise * vel * (0.5f + 0.5f * bright) * kVoiceGain * 1.6f;
        noiseDecay = std::exp (-6.9078f / (def.noiseSec * sampleRate));
        noiseLow.setCutoff (def.noiseLow, sampleRate);
        noiseHigh.setCutoff (def.noiseHigh * (0.5f + bright), sampleRate);
        noiseLow.reset(); noiseHigh.reset();

        // 皮のゆるみで音程が下がる / 低い太鼓は、叩いたあとに手のひらで押されて上がる
        const float sagScale = (s == kHiRing || s == kLoOpen) ? 1.0f : 0.5f;
        sagDepth = (p.sag * p.sag * 140.0f + fade * 50.0f) * sagScale * (0.85f + 0.3f * rng.next01());
        sagTime = (isHigh (s) ? 0.5f : 0.7f) * (1.0f - 0.5f * fade);
        bendDepth = (s == kLoOpen) ? p.bend * kBendRange * 100.0f : 0.0f;
        bendTime = 0.22f;
        drift = fade * 8.0f * rng.next01();

        updatePitch (sampleRate, 0.0f);
    }

    float process (float buzz, float sampleRate, float extraCents, Random& rng)
    {
        age += 1.0f / sampleRate;
        if (++counter >= 16) { counter = 0; updatePitch (sampleRate, extraCents); }

        float y = 0.0f, loudest = 0.0f;
        for (int k = 0; k < kModes; ++k)
        {
            const float a = amp[k];
            if (a < 1.0e-6f) { amp[k] = 0.0f; continue; }
            const float nr = re[k] * rr[k] - im[k] * ri[k];
            im[k] = re[k] * ri[k] + im[k] * rr[k];
            re[k] = nr;
            y += a * im[k];
            loudest = std::max (loudest, a);
            amp[k] = a * decay[k] * damp;
        }

        // びりつき: 大きく振れたところだけ、皮がどこかに触れたような音を足す
        float out = y;
        const float edge = 0.18f * velocity;
        if (buzz > 0.001f && std::fabs (y) > edge)
            out += (y > 0.0f ? y - edge : y + edge) * buzz * 1.6f * ((static_cast<int> (age * 2300.0f) & 1) ? 1.0f : -0.6f);

        if (noiseAmp > 1.0e-5f)
        {
            const float n = rng.nextBipolar();
            out += noiseAmp * (noiseHigh.process (n) - noiseLow.process (n)) * 2.0f;
            noiseAmp *= noiseDecay;
        }

        level = std::max (std::fabs (out), level * 0.9995f);
        if (age > 0.02f && loudest < 1.0e-4f && noiseAmp < 1.0e-5f) active = false;
        return out;
    }
};

// 胴の響き(2つの共振)
struct Resonator
{
    float a1 = 0, a2 = 0, b = 0, y1 = 0, y2 = 0;
    void set (float hz, float width, float sampleRate)
    {
        const float r = std::exp (-kPi * width / sampleRate);
        a1 = 2.0f * r * std::cos (kTwoPi * hz / sampleRate);
        a2 = -r * r;
        b = (1.0f - r * r) * 0.5f;
    }
    float process (float x)
    {
        const float y = flush (b * x + a1 * y1 + a2 * y2);
        y2 = y1; y1 = y;
        return y;
    }
};

class Engine
{
public:
    static constexpr int kNumVoices = 12;

    void prepare (double rate)
    {
        sampleRate = static_cast<float> (rate);
        for (auto& v : voices) v.active = false;
        body1.set (190.0f, 110.0f, sampleRate);
        body2.set (470.0f, 240.0f, sampleRate);
        chorus.prepare (sampleRate);
        tape.prepare (sampleRate);
        echo.prepare (sampleRate);
        reverb.prepare (sampleRate);
        hazeL.reset(); hazeR.reset(); haze2L.reset(); haze2R.reset();
        volume.setTime (0.02f, sampleRate);
        pressCoeff = 1.0f - std::exp (-1.0f / (0.03f * sampleRate));
        muteDamp = std::exp (-6.9078f / (0.045f * sampleRate));
        snapToParams();
    }

    void setParams (const Params& p) { params = p; volume.target = p.volume * p.volume * 1.8f; echo.time.target = p.dlyTime; }
    void snapToParams() { setParams (params); volume.snap (volume.target); echo.time.snap (params.dlyTime); pressNow = params.press; }

    // 高い太鼓・低い太鼓の、いまの TUNE での基本の高さ
    float baseHz (int stroke) const
    {
        const int tuneNote = static_cast<int> (std::lround (params.tune));
        return noteToHz (isHigh (stroke) ? tuneNote : tuneNote - kLowBelow, params.tuning > 0.5f);
    }

    // 画面を叩いたとき(高さは TUNE のまま)
    void strike (int stroke, float velocity) { strike (stroke, velocity, baseHz (stroke)); }

    void strike (int stroke, float velocity, float hz)
    {
        if (stroke < 0 || stroke >= kNumStrokes) return;
        if (inSeq && seqCount < kMaxSeqEvents) seqEvents[static_cast<size_t> (seqCount++)] = { stroke, velocity, blockPos };
        if (inSeq && params.seqSound < 0.5f) return;   // SEQ が切れているときは、MIDI 出力と画面表示だけ続けて、内蔵の音は鳴らさない

        // 手でおさえる叩き方は、同じ太鼓の鳴っている音を止める
        if (stroke == kHiMute || stroke == kLoMute)
            for (auto& v : voices)
                if (v.active && isHigh (v.stroke) == isHigh (stroke)) v.damp = muteDamp;

        Voice* chosen = nullptr;
        for (auto& v : voices) if (! v.active) { chosen = &v; break; }
        if (chosen == nullptr)
        {
            chosen = &voices[0];
            for (auto& v : voices) if (v.age > chosen->age) chosen = &v;
        }
        chosen->start (stroke, clampf (velocity, 0.02f, 1.0f), hz, params, sampleRate, rng);
        ++strikeCount[static_cast<size_t> (stroke)];
    }

    void noteOn (int note, float velocity)
    {
        const bool tuned = params.keys > 0.5f;
        const int stroke = strokeForNote (note, tuned);
        if (tuned && note >= kTunedFrom) strike (stroke, velocity, noteToHz (note, params.tuning > 0.5f));
        else                              strike (stroke, velocity);
    }

    void noteOff (int) {}   // 叩く楽器なので、鍵盤を離しても音は切れません

    void setPitchBend (float semitones) { bendCents = semitones * 100.0f; }

    void releaseAll() {}

    void allSoundOff()
    {
        for (auto& v : voices) v.active = false;
        pendingCount = 0; running = false; currentStep = -1;
        chorus.reset(); tape.reset(); echo.reset(); reverb.reset();
        hazeL.reset(); hazeR.reset(); haze2L.reset(); haze2R.reset();   // 「もや」のフィルターも空にする(止めた直後に、小さな「プツ」が残るのを防ぐ)
        body1.y1 = body1.y2 = body2.y1 = body2.y2 = 0.0f;
    }

    void render (float* left, float* right, int n)
    {
        const float fade = params.fade;
        const float cutoff = 16000.0f * std::pow (0.07f, clampf (params.haze + 0.3f * fade, 0.0f, 1.0f));
        hazeL.setCutoff (cutoff, sampleRate);
        hazeR.a = haze2L.a = haze2R.a = hazeL.a;
        const float buzz = clampf (params.buzz + 0.25f * fade, 0.0f, 1.0f);
        const float wobble = clampf (params.wobble + 0.35f * fade, 0.0f, 1.0f);

        for (int i = 0; i < n; ++i)
        {
            inSeq = true;
            tickSequencer();
            tickPending();
            inSeq = false;
            ++blockPos;

            pressNow += pressCoeff * (params.press - pressNow);
            const float lowCents = bendCents + pressNow * kPressRange * 100.0f;

            float l = 0.0f, r = 0.0f;
            for (auto& v : voices)
            {
                if (! v.active) continue;
                const float s = v.process (buzz, sampleRate, isHigh (v.stroke) ? bendCents : lowCents, rng);
                l += s * (1.0f - v.pan);
                r += s * v.pan;
            }

            const float mono = l + r;
            const float shell = body1.process (mono) + 0.6f * body2.process (mono);
            l += shell * 0.35f;
            r += shell * 0.35f;

            const float noise = rng.nextBipolar() * params.hiss * params.hiss * 0.12f + rng.nextBipolar() * params.hiss * 0.006f;
            l += noise;
            r += noise;

            if (params.chorus > 0.001f) chorus.process (l, r, params.chorus, sampleRate);
            tape.process (l, r, wobble, fade * 0.55f, sampleRate);
            l = haze2L.process (hazeL.process (l));
            r = haze2R.process (hazeR.process (r));
            echo.process (l, r, params.dlyFb, params.dlyMix, sampleRate);
            reverb.process (l, r, params.revSize, params.revMix);

            const float g = volume.next();
            left[i]  = softClip (l * g);
            right[i] = softClip (r * g);
        }
    }

    // 画面用: 鳴っている音ごとに (叩き方, 振れの大きさ) を渡す
    template <typename Fn>
    void forEachVoice (Fn&& fn) const
    {
        for (const auto& v : voices) if (v.active) fn (v.stroke, v.level);
    }


    // ---- リズムパターン(シーケンサ) ----
    void setPattern (const Pattern& newPattern) { pattern = newPattern; }
    void setMuteMask (int mask) { muteMask = mask; }

    // DAW のテンポ・再生状態・位置(拍の単位)。音の区切りごとの先頭で呼ぶ。
    //   hostPlaying のときは DAW の位置にぴったり合わせる。止まっていても PLAY が入っていれば TEMPO で動く
    void setTransport (double bpm, bool hostPlaying, double positionInBeats)
    {
        hostBpm = bpm;
        const double spb = getStepsPerBeat();
        if (std::fabs (spb - lastStepsPerBeat) > 1.0e-9)
        {
            if (running) { pos *= spb / lastStepsPerBeat; resync (pos); }
            lastStepsPerBeat = spb;
        }
        const bool hostRun = hostPlaying && positionInBeats >= 0.0;
        const bool wantRun = hostRun || params.play > 0.5f;

        if (! wantRun) running = false;
        else if (hostRun)
        {
            const double hostPos = positionInBeats * spb;
            if (! running || ! followingHost) resyncAtStart (hostPos);   // 再生を始めた瞬間: 先頭のごくわずかなずれは鳴らす
            else if (std::fabs (pos - hostPos) > 0.05) resync (hostPos);
            running = true;
        }
        else
        {
            if (! running || followingHost) resync (0.0);
            running = true;
        }
        followingHost = hostRun;
    }

    // MIDI 出力用: シーケンサが鳴らした音を、ブロックごとに集める
    struct SeqEvent { int stroke; float velocity; int sample; };
    static constexpr int kMaxSeqEvents = 256;
    void beginBlock() { seqCount = 0; blockPos = 0; }
    int getSeqEventCount() const { return seqCount; }
    const SeqEvent& getSeqEvent (int i) const { return seqEvents[static_cast<size_t> (i)]; }
    int getCurrentStep() const { return currentStep; }
    bool isRunning() const { return running; }
    bool isFollowingHost() const { return running && followingHost; }

    int getStrikeCount (int stroke) const { return strikeCount[static_cast<size_t> (stroke)]; }
    float getPress() const { return pressNow; }

private:
    int getLength() const { return std::min (kNumSteps, std::max (1, static_cast<int> (params.patLen + 0.5f) + 1)); }
    double getStepsPerBeat() const
    {
        const int type = std::min (kNumStepTypes - 1, std::max (0, static_cast<int> (params.stepType + 0.5f)));
        return static_cast<double> (kStepsPerBeat[type]);
    }
    // n 番目のステップが鳴る時刻(ステップの単位)。奇数番目(裏)を SWING だけ後ろにずらす
    double stepTime (long long n) const
    {
        return static_cast<double> (n) + ((n & 1) != 0 ? static_cast<double> (params.swing) * (1.0 / 3.0) : 0.0);
    }
    // 再生の開始時。DAW は最初の位置をほんの少しずらして伝えることがある。30ミリ秒までのずれは、先頭の拍を鳴らす
    void resyncAtStart (double position)
    {
        const double bpm = hostBpm > 0.0 ? hostBpm : static_cast<double> (params.tempo);
        const double tolerance = 0.030 * bpm / 60.0 * getStepsPerBeat();
        pos = position;
        nextStep = static_cast<long long> (std::floor (position));
        if (stepTime (nextStep) < position - tolerance) ++nextStep;
    }
    void resync (double position)
    {
        pos = position;
        nextStep = static_cast<long long> (std::floor (position));
        if (stepTime (nextStep) < position - 1.0e-9) ++nextStep;
    }
    void tickSequencer()
    {
        if (! running) { currentStep = -1; return; }
        const double bpm = (followingHost && hostBpm > 0.0) ? hostBpm : static_cast<double> (params.tempo);
        pos += bpm / 60.0 * getStepsPerBeat() / static_cast<double> (sampleRate);
        while (pos >= stepTime (nextStep)) { fireStep (nextStep); ++nextStep; }
    }
    void fireStep (long long n)
    {
        const int length = getLength();
        const int index = static_cast<int> (((n % length) + length) % length);
        currentStep = index;
        for (int t = 0; t < kNumStrokes; ++t)
        {
            const int level = std::min<int> (3, pattern[static_cast<size_t> (t)][static_cast<size_t> (index)]);
            if (level <= 0 || ((muteMask >> t) & 1) != 0) continue;
            float velocity = kStepVelocity[level];
            int delay = 0;
            if (params.loose > 0.001f)
            {
                // LOOSE: 人が叩いたように、少し遅れて、少し強さがばらつく
                delay = static_cast<int> (looseRng.next01() * params.loose * 0.035f * sampleRate);
                velocity *= 1.0f - params.loose * 0.45f * looseRng.next01();
            }
            if (delay <= 0 || pendingCount >= kMaxPending) strike (t, velocity);
            else pending[static_cast<size_t> (pendingCount++)] = { t, velocity, delay };
        }
    }
    void tickPending()
    {
        for (int i = 0; i < pendingCount;)
        {
            auto& p = pending[static_cast<size_t> (i)];
            if (--p.delay <= 0) { const int t = p.stroke; const float v = p.velocity; p = pending[static_cast<size_t> (--pendingCount)]; strike (t, v); }
            else ++i;
        }
    }

    struct Pending { int stroke; float velocity; int delay; };
    static constexpr int kMaxPending = 64;
    Pattern pattern {};
    int muteMask = 0;
    bool running = false, followingHost = false, inSeq = false;
    double pos = 0.0, hostBpm = 0.0, lastStepsPerBeat = 4.0;
    long long nextStep = 0;
    int currentStep = -1, pendingCount = 0, seqCount = 0, blockPos = 0;
    std::array<Pending, kMaxPending> pending {};
    std::array<SeqEvent, kMaxSeqEvents> seqEvents {};
    Random looseRng;

    float sampleRate = 44100.0f, bendCents = 0.0f, pressNow = 0.0f, pressCoeff = 0.01f, muteDamp = 0.999f;
    Params params;
    std::array<Voice, kNumVoices> voices;
    std::array<int, kNumStrokes> strikeCount {};
    Resonator body1, body2;
    Chorus chorus;
    Tape tape;
    Echo echo;
    Reverb reverb;
    OnePoleLP hazeL, hazeR, haze2L, haze2R;
    Smooth volume;
    Random rng;
};

} // namespace bota
