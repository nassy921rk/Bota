// テープ揺れ・にじみ・こだま・残響(hazebox と同じ作り)
#pragma once
#include "Common.h"

namespace bota
{

// CHORUS: 音の輪郭をにじませる
struct Chorus
{
    DelayLine lineL, lineR;
    float p1 = 0.0f, p2 = 0.37f;

    void prepare (float sampleRate)
    {
        const int n = static_cast<int> (sampleRate * 0.04f);
        lineL.prepare (n);
        lineR.prepare (n);
    }

    void reset() { lineL.reset(); lineR.reset(); }

    void process (float& l, float& r, float amount, float sampleRate)
    {
        p1 = wrap01 (p1 + 0.53f / sampleRate);
        p2 = wrap01 (p2 + 0.81f / sampleRate);
        lineL.push (l);
        lineR.push (r);
        const float a = std::sin (kTwoPi * p1), b = std::sin (kTwoPi * p2);
        const float wetL = lineL.read ((0.011f + 0.0035f * a) * sampleRate);
        const float wetR = lineR.read ((0.014f - 0.0035f * b) * sampleRate);
        const float mix = amount * 0.6f;
        l = l * (1.0f - 0.4f * mix) + wetL * mix;
        r = r * (1.0f - 0.4f * mix) + wetR * mix;
    }
};

// WOBBLE と ROT: 伸びたカセットテープのような揺れ、音がふっと遠のく劣化
struct Tape
{
    DelayLine lineL, lineR;
    OnePoleLP toneL, toneR;
    Random rng;
    float wowPhase = 0.0f, flutterPhase = 0.0f;
    float randomValue = 0.0f, randomTarget = 0.0f;
    float dip = 0.0f, dipTarget = 0.0f;
    int randomCount = 0, dipCount = 0;

    void prepare (float sampleRate)
    {
        const int n = static_cast<int> (sampleRate * 0.03f);
        lineL.prepare (n);
        lineR.prepare (n);
        reset();
    }

    void reset()
    {
        lineL.reset(); lineR.reset(); toneL.reset(); toneR.reset();
        dip = dipTarget = 0.0f;
        dipCount = 0;
    }

    void process (float& l, float& r, float wobble, float rot, float sampleRate)
    {
        if (--randomCount <= 0)
        {
            randomCount = static_cast<int> (sampleRate * (0.15f + 0.5f * rng.next01()));
            randomTarget = rng.nextBipolar();
        }
        randomValue += (5.0f / sampleRate) * (randomTarget - randomValue);

        wowPhase     = wrap01 (wowPhase + (0.55f + 0.2f * randomValue) / sampleRate);
        flutterPhase = wrap01 (flutterPhase + 6.7f / sampleRate);

        const float depth = wobble * 0.0035f * sampleRate;
        const float mod = 0.75f * std::sin (kTwoPi * wowPhase)
                        + 0.04f * std::sin (kTwoPi * flutterPhase)
                        + 0.35f * randomValue;
        const float delay = 1.0f + depth * (1.2f + mod);

        lineL.push (l);
        lineR.push (r);
        l = lineL.read (delay);
        r = lineR.read (delay);

        // 音がときどき遠のく
        if (--dipCount <= 0)
        {
            dipCount = static_cast<int> (sampleRate * (0.08f + 0.35f * rng.next01()));
            dipTarget = rng.next01() < rot * 0.35f ? 0.4f + 0.6f * rng.next01() : 0.0f;
        }
        dip += (30.0f / sampleRate) * (dipTarget - dip);

        const float volume = 1.0f - dip * rot * 0.75f;
        const float cutoff = 18000.0f * std::pow (0.2f, rot) * (1.0f - 0.7f * dip * rot);
        toneL.setCutoff (cutoff, sampleRate);
        toneR.a = toneL.a;
        const float wet = std::min (1.0f, rot * 3.0f);
        l = lerp (l, toneL.process (l), wet) * volume;
        r = lerp (r, toneR.process (r), wet) * volume * (1.0f - 0.15f * dip * rot);
    }
};

// ECHO: 繰り返すたびに曇っていく、左右に跳ねるテープ風ディレイ
struct Echo
{
    DelayLine lineL, lineR;
    OnePoleLP lpL, lpR, hpL, hpR;
    Smooth time;

    void prepare (float sampleRate)
    {
        const int n = static_cast<int> (sampleRate * 1.05f);
        lineL.prepare (n);
        lineR.prepare (n);
        lpL.setCutoff (2800.0f, sampleRate); lpR.a = lpL.a;
        hpL.setCutoff (180.0f, sampleRate);  hpR.a = hpL.a;
        time.setTime (0.25f, sampleRate);
    }

    void reset() { lineL.reset(); lineR.reset(); lpL.reset(); lpR.reset(); hpL.reset(); hpR.reset(); }

    void process (float& l, float& r, float feedback, float mix, float sampleRate)
    {
        const float d = time.next() * 0.001f * sampleRate;
        const float echoL = lineL.read (d);
        const float echoR = lineR.read (d);

        float fbL = lpL.process (echoL); fbL -= hpL.process (fbL);
        float fbR = lpR.process (echoR); fbR -= hpR.process (fbR);

        lineL.push (softClip ((l + r) * 0.5f + fbR * feedback));
        lineR.push (softClip (fbL * feedback));

        l += echoL * mix * 0.8f;
        r += echoR * mix * 0.8f;
    }
};

// REVERB: 曇った部屋の残響(くし形フィルター8本 + オールパス4本)
struct Reverb
{
    struct Comb
    {
        DelayLine line;
        float length = 1.0f, store = 0.0f;

        float process (float x, float feedback, float damp)
        {
            const float y = line.read (length);
            store = flush (y * (1.0f - damp) + store * damp);
            line.push (x + store * feedback);
            return y;
        }
    };

    struct AllPass
    {
        DelayLine line;
        float length = 1.0f;

        float process (float x)
        {
            const float y = line.read (length);
            line.push (flush (x + y * 0.5f));
            return y - x;
        }
    };

    Comb combs[2][8];
    AllPass passes[2][4];

    void prepare (float sampleRate)
    {
        const int combTunes[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        const int passTunes[4] = { 556, 441, 341, 225 };
        const float scale = sampleRate / 44100.0f;

        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < 8; ++i)
            {
                combs[ch][i].length = std::floor (static_cast<float> (combTunes[i] + ch * 23) * scale);
                combs[ch][i].line.prepare (static_cast<int> (combs[ch][i].length) + 1);
                combs[ch][i].store = 0.0f;
            }
            for (int i = 0; i < 4; ++i)
            {
                passes[ch][i].length = std::floor (static_cast<float> (passTunes[i] + ch * 23) * scale);
                passes[ch][i].line.prepare (static_cast<int> (passes[ch][i].length) + 1);
            }
        }
    }

    void reset()
    {
        for (auto& channel : combs)
            for (auto& c : channel) { c.line.reset(); c.store = 0.0f; }
        for (auto& channel : passes)
            for (auto& p : channel) p.line.reset();
    }

    void process (float& l, float& r, float size, float mix)
    {
        const float input = (l + r) * 0.015f;
        const float feedback = 0.72f + 0.255f * size;
        float wet[2] = { 0.0f, 0.0f };

        for (int ch = 0; ch < 2; ++ch)
        {
            for (auto& c : combs[ch])  wet[ch] += c.process (input, feedback, 0.35f);
            for (auto& p : passes[ch]) wet[ch] = p.process (wet[ch]);
        }

        const float dry = 1.0f - 0.4f * mix;
        l = l * dry + wet[0] * mix * 1.6f;
        r = r * dry + wet[1] * mix * 1.6f;
    }
};

} // namespace bota
