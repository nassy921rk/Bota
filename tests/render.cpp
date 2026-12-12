// 音の部分の自動テスト + 試聴用の音の書き出し(DAWは不要)
//   BotaSoundTest [出力フォルダー]
#include <cstdio>
#include <cstring>
#include <cmath>
#include <initializer_list>
#include <string>
#include <vector>
#include "../Source/dsp/Engine.h"
#include "../Source/Presets.h"

using namespace bota;

static int failures = 0;
static void check (bool ok, const std::string& what) { if (! ok) { ++failures; std::printf ("NG: %s\n", what.c_str()); } }

struct Take { std::vector<float> l, r; float peak = 0; double rms = 0; bool finite = true; };

static Take run (Engine& e, double seconds, double sr = 48000, int block = 256)
{
    Take t;
    std::vector<float> l (static_cast<size_t> (block)), r (static_cast<size_t> (block));
    for (long remain = static_cast<long> (seconds * sr); remain > 0; remain -= block)
    {
        const int n = static_cast<int> (std::min<long> (remain, block));
        e.render (l.data(), r.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const float a = l[static_cast<size_t> (i)], b = r[static_cast<size_t> (i)];
            t.finite = t.finite && std::isfinite (a) && std::isfinite (b);
            t.peak = std::max ({ t.peak, std::fabs (a), std::fabs (b) });
            t.rms += a * a;
            t.l.push_back (a); t.r.push_back (b);
        }
    }
    t.rms = std::sqrt (t.rms / static_cast<double> (std::max<size_t> (1, t.l.size())));
    return t;
}

// 区間の大きさ(RMS)
static double rmsOf (const std::vector<float>& x, double from, double to, double sr)
{
    const size_t a = static_cast<size_t> (from * sr), b = std::min (x.size(), static_cast<size_t> (to * sr));
    double s = 0;
    for (size_t i = a; i < b; ++i) s += static_cast<double> (x[i]) * x[i];
    return std::sqrt (s / static_cast<double> (std::max<size_t> (1, b - a)));
}

// 指定した範囲(Hz)でいちばん強い周波数を探す(ハン窓 + 2セント刻み + 山の頂点の補間)
static double peakHz (const std::vector<float>& x, double from, double to, double lo, double hi, double sr)
{
    const size_t a = static_cast<size_t> (from * sr), n = static_cast<size_t> ((to - from) * sr);
    std::vector<double> w (n);
    for (size_t i = 0; i < n; ++i)
        w[i] = static_cast<double> (x[a + i]) * (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * static_cast<double> (i) / static_cast<double> (n - 1)));

    std::vector<double> freqs, powers;
    for (double f = lo; f <= hi; f *= 1.0011553)
    {
        const double k = 2.0 * std::cos (2.0 * 3.14159265358979 * f / sr);
        double s1 = 0, s2 = 0;
        for (size_t i = 0; i < n; ++i) { const double s0 = w[i] + k * s1 - s2; s2 = s1; s1 = s0; }
        freqs.push_back (f);
        powers.push_back (std::log (s1 * s1 + s2 * s2 - k * s1 * s2 + 1.0e-30));
    }
    size_t best = 1;
    for (size_t i = 1; i + 1 < powers.size(); ++i) if (powers[i] > powers[best]) best = i;
    const double p0 = powers[best - 1], p1 = powers[best], p2 = powers[best + 1];
    const double d = (p0 - 2.0 * p1 + p2) != 0.0 ? 0.5 * (p0 - p2) / (p0 - 2.0 * p1 + p2) : 0.0;
    return freqs[best] * std::pow (1.0011553, d);
}

static double centsBetween (double a, double b) { return 1200.0 * std::log2 (a / b); }

// 効果を全部切った、素の音
static Params clean()
{
    Params p;
    p.fade = p.sag = p.bend = p.buzz = p.wobble = p.haze = p.hiss = p.chorus = p.dlyMix = p.revMix = 0.0f;
    p.press = 0.0f; p.keys = 0.0f; p.tuning = 0.0f;
    return p;
}

static Engine start (const Params& p, double sr = 48000)
{
    Engine e; e.prepare (sr); e.setParams (p); e.snapToParams();
    return e;
}

static void writeWav (const std::string& path, const Take& t, int sr)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) { check (false, "cannot write " + path); return; }
    auto u32 = [f] (std::uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (std::uint16_t v) { std::fwrite (&v, 2, 1, f); };
    const auto bytes = static_cast<std::uint32_t> (t.l.size() * 4);
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (1); u16 (2); u32 ((std::uint32_t) sr); u32 ((std::uint32_t) sr * 4); u16 (4); u16 (16);
    std::fwrite ("data", 1, 4, f); u32 (bytes);
    for (size_t i = 0; i < t.l.size(); ++i)
        for (float v : { t.l[i], t.r[i] }) u16 (static_cast<std::uint16_t> (static_cast<std::int16_t> (clampf (v, -1, 1) * 32767.0f)));
    std::fclose (f);
}


// ---- シーケンサ(リズムパターン)のテスト ----
struct Ev { int stroke; float vel; long at; };

// 一定の長さを、ブロックに区切って進める。block ごとに transport を呼ぶ(DAW の位置を渡す役)
template <typename Transport>
static std::vector<Ev> runSeq (Engine& e, double seconds, double sr, int block, Transport&& transport, Take* audio = nullptr)
{
    std::vector<Ev> events;
    std::vector<float> l (static_cast<size_t> (block)), r (static_cast<size_t> (block));
    long done = 0;
    for (long remain = static_cast<long> (seconds * sr); remain > 0; remain -= block, done += block)
    {
        const int n = static_cast<int> (std::min<long> (remain, block));
        e.beginBlock();
        transport (e, done, sr);
        e.render (l.data(), r.data(), n);
        for (int i = 0; i < e.getSeqEventCount(); ++i)
        {
            const auto& q = e.getSeqEvent (i);
            events.push_back ({ q.stroke, q.velocity, done + q.sample });
        }
        if (audio)
            for (int i = 0; i < n; ++i)
            {
                audio->peak = std::max ({ audio->peak, std::fabs (l[static_cast<size_t> (i)]), std::fabs (r[static_cast<size_t> (i)]) });
                audio->finite = audio->finite && std::isfinite (l[static_cast<size_t> (i)]) && std::isfinite (r[static_cast<size_t> (i)]);
            }
    }
    return events;
}

static Pattern onlyStep (int stroke, std::initializer_list<int> steps, int level = 2)
{
    Pattern p {};
    for (int s : steps) p[static_cast<size_t> (stroke)][static_cast<size_t> (s)] = static_cast<std::uint8_t> (level);
    return p;
}

static Engine seqEngine (const Params& p, const Pattern& pattern, double sr)
{
    Engine e;
    e.setParams (p);
    e.prepare (sr);
    e.setPattern (pattern);
    return e;
}

static void sequencerTests()
{
    const double sr = 48000.0;
    const auto freeRun = [] (Engine& e, long, double) { e.setTransport (0.0, false, 0.0); };
    Params base = getPresetParams (0);
    base.play = 1.0f; base.tempo = 120.0f; base.stepType = 1.0f; base.patLen = 15.0f; base.swing = 0.0f; base.loose = 0.0f; base.seqSound = 1.0f;

    // 1. 間隔: 120 bpm・1/16 刻みなら 1ステップ = 6000 サンプル。ステップ 0 と 4 を鳴らす → 0, 24000, 48000 ...
    {
        auto e = seqEngine (base, onlyStep (kLoOpen, { 0, 4 }), sr);
        const auto ev = runSeq (e, 8.5, sr, 256, freeRun);
        check (ev.size() >= 8, "SEQ: events are produced");
        bool ok = ev.size() >= 8;
        for (size_t i = 0; ok && i < 8; ++i)
        {
            const long expected = (i % 2 == 0 ? 0 : 24000) + static_cast<long> (i / 2) * 96000;   // 16 steps = 96000
            if (std::labs (ev[i].at - expected) > 2) { ok = false; std::printf ("  event %zu at %ld expected %ld\n", i, ev[i].at, expected); }
            if (ev[i].stroke != kLoOpen) ok = false;
        }
        check (ok, "SEQ: 1/16 step spacing at 120 bpm is exact (steps 0 and 4 repeat every 16 steps)");
    }

    // 2. 奇数拍子: 7ステップ・1/8 刻み(120 bpm = 12000 サンプル)。先頭は 84000 サンプルごとに戻ってくる
    {
        Params p = base; p.stepType = 0.0f; p.patLen = 6.0f;
        auto e = seqEngine (p, onlyStep (kHiRim, { 0 }), sr);
        const auto ev = runSeq (e, 6.0, sr, 333, freeRun);
        bool ok = ev.size() >= 3;
        for (size_t i = 0; ok && i < 3; ++i) if (std::labs (ev[i].at - static_cast<long> (i) * 84000) > 2) ok = false;
        check (ok, "SEQ: 7-step pattern wraps every 7 steps");
    }

    // 3. 三連(1/8T): 1拍 = 3 ステップ。120 bpm で 1ステップ = 8000 サンプル
    {
        Params p = base; p.stepType = 2.0f; p.patLen = 11.0f;
        auto e = seqEngine (p, onlyStep (kHiRing, { 0, 1 }), sr);
        const auto ev = runSeq (e, 1.0, sr, 256, freeRun);
        check (ev.size() >= 2 && std::labs (ev[1].at - 8000) <= 2, "SEQ: triplet step is 1/3 beat");
    }

    // 4. SWING: 最大で、奇数番目が 1/3 ステップ(2000 サンプル)遅れる
    {
        Params p = base; p.swing = 1.0f;
        auto e = seqEngine (p, onlyStep (kHiRing, { 0, 1 }), sr);
        const auto ev = runSeq (e, 0.5, sr, 256, freeRun);
        check (ev.size() >= 2 && std::labs (ev[1].at - 8000) <= 2, "SEQ: swing delays odd steps by 1/3 step");
    }

    // 5. LOOSE: 前には出ない。遅れは 35 ミリ秒まで
    {
        Params p = base; p.loose = 1.0f;
        auto e = seqEngine (p, onlyStep (kHiRing, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }), sr);
        const auto ev = runSeq (e, 6.0, sr, 256, freeRun);
        bool ok = ev.size() > 32, varies = false;
        for (const auto& q : ev)
        {
            const long nominal = (q.at / 6000) * 6000;
            const long late = q.at - nominal;
            if (late < 0 || late > static_cast<long> (0.036 * sr)) ok = false;
            if (late > 50) varies = true;
        }
        check (ok, "SEQ: LOOSE delays within 35 ms and never early");
        check (varies, "SEQ: LOOSE actually varies the timing");
    }

    // 6. SEQ OFF: 内蔵の音は出ないが、MIDI 用の記録は残る
    {
        Params p = base; p.seqSound = 0.0f;
        auto e = seqEngine (p, onlyStep (kLoOpen, { 0, 4, 8, 12 }, 3), sr);
        Take t;
        const auto ev = runSeq (e, 2.0, sr, 256, freeRun, &t);
        check (ev.size() >= 4, "SEQ OFF: events still logged for MIDI out");
        check (t.peak < 1.0e-4f, "SEQ OFF: internal sound is silent");
        Params on = base;
        auto e2 = seqEngine (on, onlyStep (kLoOpen, { 0, 4, 8, 12 }, 3), sr);
        Take t2;
        runSeq (e2, 2.0, sr, 256, freeRun, &t2);
        check (t2.peak > 0.05f, "SEQ ON: sound is produced");
    }

    // 7. 止まっているとき: PLAY も DAW も止まっていれば何も鳴らない
    {
        Params p = base; p.play = 0.0f;
        auto e = seqEngine (p, onlyStep (kLoOpen, { 0, 4 }), sr);
        const auto ev = runSeq (e, 1.0, sr, 256, freeRun);
        check (ev.empty(), "SEQ: nothing plays when stopped");
        check (e.getCurrentStep() == -1 && ! e.isRunning(), "SEQ: step display is off when stopped");
    }

    // 8. ミュート
    {
        auto e = seqEngine (base, onlyStep (kLoOpen, { 0, 4 }), sr);
        e.setMuteMask (1 << kLoOpen);
        const auto ev = runSeq (e, 1.0, sr, 256, freeRun);
        check (ev.empty(), "SEQ: muted track stays silent");
    }

    // 9. 強さ: 弱い / ふつう / 強い が、そのまま音の強さになる
    {
        Pattern pat {};
        pat[kHiRing][0] = 1; pat[kHiRing][1] = 2; pat[kHiRing][2] = 3;
        auto e = seqEngine (base, pat, sr);
        const auto ev = runSeq (e, 0.4, sr, 256, freeRun);
        check (ev.size() >= 3 && ev[0].vel < ev[1].vel && ev[1].vel < ev[2].vel && std::fabs (ev[2].vel - 1.0f) < 1e-4f, "SEQ: ghost < normal < accent");
    }

    // 10. DAW に合わせる: 位置 0 から再生 → 先頭が鳴る。1/16 刻み・100 bpm なら 1ステップ = 0.25 拍
    const auto hostAt = [] (double startBeat, double bpm) {
        return [startBeat, bpm] (Engine& e, long done, double rate) { e.setTransport (bpm, true, startBeat + static_cast<double> (done) / rate * bpm / 60.0); };
    };
    Params host = base; host.play = 0.0f;
    {
        auto e = seqEngine (host, onlyStep (kLoOpen, { 0, 1 }), sr);
        const auto ev = runSeq (e, 0.4, sr, 512, hostAt (0.0, 100.0));
        check (! ev.empty() && ev[0].at <= 2, "DAW: step 0 plays at the start of playback");
    }
    {   // 開始位置がほんの少し(6 ms)遅れて伝わっても、先頭の拍が抜けない
        auto e = seqEngine (host, onlyStep (kLoOpen, { 0 }), sr);
        const auto ev = runSeq (e, 0.4, sr, 512, hostAt (0.006 * 100.0 / 60.0, 100.0));
        check (! ev.empty() && ev[0].at <= 2, "DAW: 6 ms late start still plays the first step");
    }
    {   // 60 ms 遅れているなら、先頭は過ぎたことにする(1 周分あとまで鳴らない)
        auto e = seqEngine (host, onlyStep (kLoOpen, { 0 }), sr);
        const auto ev = runSeq (e, 0.4, sr, 512, hostAt (0.06 * 100.0 / 60.0, 100.0));
        check (ev.empty(), "DAW: 60 ms late start skips the first step");
    }
    {   // 途中から再生: 位置 1.0 拍(= ステップ 4)から。ステップ 4 が先頭で鳴る
        auto e = seqEngine (host, onlyStep (kLoMute, { 4 }), sr);
        const auto ev = runSeq (e, 0.3, sr, 512, hostAt (1.0, 100.0));
        check (! ev.empty() && ev[0].at <= 2 && e.isFollowingHost(), "DAW: starting mid-song plays the right step");
    }
    {   // DAW のテンポに従う(TEMPO つまみ 120 より DAW の 100 を優先)。ステップ 0,1 の間隔 = 0.25 拍 = 0.15 秒 = 7200 サンプル
        auto e = seqEngine (host, onlyStep (kLoOpen, { 0, 1 }), sr);
        const auto ev = runSeq (e, 0.5, sr, 512, hostAt (0.0, 100.0));
        check (ev.size() >= 2 && std::labs (ev[1].at - 7200) <= 3, "DAW: follows the host tempo, not the TEMPO knob");
    }
    {   // DAW が位置を飛ばしたとき(ループ)に追いつく
        auto e = seqEngine (host, onlyStep (kLoOpen, { 0 }), sr);
        const auto jump = [] (Engine& en, long done, double rate)
        {
            const double t = static_cast<double> (done) / rate;
            const double tJump = std::ceil (0.5 * rate / 512.0) * 512.0 / rate;   // 最初に 0.5 秒を過ぎるブロックの先頭で、ぴったり 8 拍(= ステップ 32)へ
            en.setTransport (120.0, true, t < tJump ? t * 2.0 : 8.0 + (t - tJump) * 2.0);
        };
        const auto ev = runSeq (e, 1.0, sr, 512, jump);
        bool jumped = false;
        for (const auto& q : ev) if (q.at >= 24000 && q.at <= 24000 + 600) jumped = true;   // ループの頭で、ステップ 0 が鳴る
        check (jumped, "DAW: follows a position jump (loop)");
    }

    // 11. 48 パターンを、ぜんぶ鳴らす(音が有限で、音が割れない)
    {
        bool allOk = true;
        for (int i = 0; i < kNumPatterns; ++i)
        {
            const auto& preset = kPatterns[i];
            Params p = getPresetParams (i % kNumPresets);
            p.play = 1.0f; p.tempo = preset.tempo; p.swing = preset.swing; p.stepType = static_cast<float> (preset.stepType);
            p.patLen = static_cast<float> (preset.length - 1); p.loose = 0.0f; p.seqSound = 1.0f;
            auto e = seqEngine (p, toPattern (preset), sr);
            Take t;
            const auto ev = runSeq (e, 8.0, sr, 480, freeRun, &t);
            const bool good = t.finite && t.peak > 0.02f && t.peak < 1.0f && ev.size() >= 4;
            if (! good) { allOk = false; std::printf ("  pattern %d (%s): finite=%d peak=%.3f events=%zu\n", i, preset.name, t.finite, static_cast<double> (t.peak), ev.size()); }
        }
        check (allOk, "SEQ: all 48 patterns are finite, audible and not clipping");
    }

    // 12. パターンのデータそのものの点検
    {
        bool ok = true;
        for (int i = 0; i < kNumPatterns; ++i)
        {
            const auto& pr = kPatterns[i];
            if (pr.length < 1 || pr.length > kNumSteps || pr.stepType < 0 || pr.stepType >= kNumStepTypes) ok = false;
            bool any = false;
            for (int t = 0; t < kNumStrokes; ++t)
            {
                if (std::strlen (pr.rows[t]) != static_cast<size_t> (kNumSteps)) ok = false;
                for (int s = 0; s < kNumSteps; ++s)
                {
                    const char c = pr.rows[t][s];
                    if (c != '.' && c != 'o' && c != 'x' && c != 'X') ok = false;
                    if (c != '.' && s >= pr.length) { ok = false; std::printf ("  pattern %s: note beyond length\n", pr.name); }
                    if (c != '.') any = true;
                }
            }
            if (! any) ok = false;
            for (int j = 0; j < i; ++j) if (std::strcmp (kPatterns[j].name, pr.name) == 0) ok = false;
            for (int j = 0; j < kNumPresets; ++j) if (std::strcmp (kPresets[j].name, pr.name) == 0) ok = false;
        }
        check (ok, "SEQ: pattern data is valid (lengths, characters, unique names)");
    }
}

int main (int argc, char** argv)
{
    // ── 鍵盤の割り当て ──
    for (int note = 0; note < 128; ++note)
        for (bool tuned : { false, true })
        {
            const int s = strokeForNote (note, tuned);
            check (s >= 0 && s < kNumStrokes, "stroke for note " + std::to_string (note));
            check (tuned && note >= kTunedFrom ? s == kHiRing : s == kKeyStroke[note % 12], "key map " + std::to_string (note));
        }
    check (strokeForNote (36, false) == kLoOpen && strokeForNote (38, false) == kLoMute && strokeForNote (40, false) == kHiRing
           && strokeForNote (43, false) == kHiRim && strokeForNote (45, false) == kHiMute, "documented drum keys");

    // ── TUNED: 鍵盤の高さどおりに高い太鼓が鳴る(3つのサンプルレート)──
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int note : { 60, 64, 69, 72, 79, 84 })
        {
            auto p = clean(); p.keys = 1.0f; p.ring = 1.0f; p.length = 0.8f;
            auto e = start (p, sr);
            e.noteOn (note, 0.8f);
            const auto t = run (e, 0.6, sr);
            const double want = noteToHz (note, false);
            const double cents = centsBetween (peakHz (t.l, 0.04, 0.24, want * 0.8, want * 1.25, sr), want);
            check (std::fabs (cents) < 12.0, "tuned pitch note " + std::to_string (note) + " sr " + std::to_string (static_cast<int> (sr)) + " off " + std::to_string (cents));
        }

    // ── DRUM: TUNE のとおりに、高い太鼓と低い太鼓(17半音下)が鳴る ──
    for (int tune : { 55, 62, 69 })
    {
        auto p = clean(); p.tune = static_cast<float> (tune); p.ring = 1.0f; p.length = 0.8f;
        {
            auto e = start (p); e.noteOn (40, 0.8f);   // E = HI RING
            const auto t = run (e, 0.6);
            const double want = noteToHz (tune, false);
            const double cents = centsBetween (peakHz (t.l, 0.04, 0.24, want * 0.8, want * 1.25, 48000), want);
            check (std::fabs (cents) < 12.0, "HI RING follows TUNE " + std::to_string (tune) + " off " + std::to_string (cents));
        }
        {
            auto e = start (p); e.noteOn (36, 0.8f);   // C = LO OPEN
            const auto t = run (e, 0.9);
            const double want = noteToHz (tune - kLowBelow, false);
            const double cents = centsBetween (peakHz (t.l, 0.03, 0.40, want * 0.8, want * 1.25, 48000), want);
            check (std::fabs (cents) < 25.0, "LO OPEN follows TUNE " + std::to_string (tune) + " off " + std::to_string (cents));
        }
    }

    // ── ANEMOIA: 少しずれる ──
    check (std::fabs (1200.0f * std::log2 (noteToHz (63, true) / noteToHz (63, false)) - kAnemoiaCents[3]) < 0.1f, "anemoia cents");

    // ── SAG: 高い太鼓は叩いたあと音程が下がる ──
    {
        auto p = clean(); p.sag = 1.0f; p.ring = 1.0f; p.length = 1.0f;
        auto e = start (p); e.noteOn (40, 0.8f);
        const auto t = run (e, 1.6);
        const double early = peakHz (t.l, 0.02, 0.22, 200, 450, 48000), late = peakHz (t.l, 1.0, 1.4, 200, 450, 48000);
        const double drop = centsBetween (early, late);
        std::printf ("sag drop: %.0f cents\n", drop);
        check (drop > 60.0, "sag does not drop");
    }

    // ── BEND: 低い太鼓は叩いたあと音程が上がる ──
    {
        auto p = clean(); p.bend = 1.0f; p.length = 1.0f;
        auto e = start (p); e.noteOn (36, 0.9f);
        const auto t = run (e, 1.2);
        const double early = peakHz (t.l, 0.02, 0.20, 70, 200, 48000), late = peakHz (t.l, 0.7, 1.1, 70, 200, 48000);
        const double rise = centsBetween (late, early);
        std::printf ("bend rise: %.0f cents\n", rise);
        check (rise > 150.0, "bend does not rise");
    }

    // ── PRESS: 低い太鼓を押すと、音程が約 6 半音上がる(高い太鼓は変わらない)──
    {
        double lo[2] = {}, hi[2] = {};
        for (int on = 0; on < 2; ++on)
        {
            auto p = clean(); p.press = on ? 1.0f : 0.0f; p.length = 1.0f; p.ring = 1.0f;
            auto e = start (p); e.noteOn (36, 0.9f); e.noteOn (40, 0.9f);
            const auto t = run (e, 0.5);
            lo[on] = peakHz (t.l, 0.03, 0.35, 70, 260, 48000);
            hi[on] = peakHz (t.l, 0.03, 0.35, 270, 450, 48000);
        }
        const double press = centsBetween (lo[1], lo[0]), hiChange = centsBetween (hi[1], hi[0]);
        std::printf ("press: low +%.0f cents, high %+.0f cents\n", press, hiChange);
        check (std::fabs (press - kPressRange * 100.0) < 80.0, "press amount");
        check (std::fabs (hiChange) < 15.0, "press changes the high drum");
    }

    // ── MUTE は、同じ太鼓の鳴っている音を止める ──
    {
        auto p = clean(); p.ring = 1.0f; p.length = 1.0f;
        auto a = start (p); a.noteOn (40, 0.8f); run (a, 0.15);
        const auto free = run (a, 0.5);                      // そのまま鳴らし続けた場合
        auto b = start (p); b.noteOn (40, 0.8f); run (b, 0.15); b.noteOn (45, 0.01f);   // 弱い MUTE
        const auto cut = run (b, 0.5);
        std::printf ("mute: ring %.4f -> %.4f\n", rmsOf (free.l, 0.1, 0.5, 48000), rmsOf (cut.l, 0.1, 0.5, 48000));
        check (rmsOf (cut.l, 0.1, 0.5, 48000) < 0.2 * rmsOf (free.l, 0.1, 0.5, 48000), "mute does not stop the ring");

        // 低い太鼓の MUTE は、高い太鼓を止めない
        auto c = start (p); c.noteOn (40, 0.8f); run (c, 0.15); c.noteOn (38, 0.01f);
        const auto other = run (c, 0.5);
        check (rmsOf (other.l, 0.1, 0.5, 48000) > 0.6 * rmsOf (free.l, 0.1, 0.5, 48000), "low mute stops the high drum");
    }

    // ── 叩き方ごとの音量・長さ ──
    {
        double length[kNumStrokes] = {};
        for (int s = 0; s < kNumStrokes; ++s)
        {
            auto p = clean();
            auto e = start (p);
            e.strike (s, 1.0f);
            const auto loud = run (e, 2.0);
            auto q = start (p);
            q.strike (s, 0.3f);
            const auto soft = run (q, 2.0);
            std::printf ("%-8s peak %.2f  rms 0-50ms %.3f  rms 1-1.5s %.5f\n", kStrokeNames[s], loud.peak,
                         rmsOf (loud.l, 0.0, 0.05, 48000), rmsOf (loud.l, 1.0, 1.5, 48000));
            check (loud.finite && loud.peak > 0.05f && loud.peak < 0.95f, std::string (kStrokeNames[s]) + " level");
            check (rmsOf (loud.l, 0.0, 0.3, 48000) > 1.5 * rmsOf (soft.l, 0.0, 0.3, 48000), std::string (kStrokeNames[s]) + " velocity");
            length[s] = rmsOf (loud.l, 0.3, 0.6, 48000) / std::max (1.0e-9, rmsOf (loud.l, 0.0, 0.1, 48000));
        }
        check (length[kHiMute] < 0.02 && length[kLoMute] < 0.02, "mutes ring too long");
        check (length[kHiRing] > 0.1, "ring is too short");
    }

    // ── 再生ブロックの大きさに関係なく、同じ音になる ──
    {
        auto p = getPresetParams (6);
        p.keys = 1.0f;
        Take a, b;
        for (int pass = 0; pass < 2; ++pass)
        {
            auto e = start (p);
            e.noteOn (36, 0.9f); e.noteOn (64, 0.7f);
            (pass ? b : a) = run (e, 1.0, 48000, pass ? 64 : 509);
        }
        double diff = 0;
        for (size_t i = 0; i < a.l.size(); ++i) diff = std::max (diff, static_cast<double> (std::fabs (a.l[i] - b.l[i])));
        check (diff < 1.0e-5, "block size changes the sound " + std::to_string (diff));
    }

    // ── 全プリセット + 全部最大で、壊れない・音が出る・最後は静かになる ──
    for (int i = 0; i <= kNumPresets; ++i)
    {
        Params p;
        if (i < kNumPresets) p = getPresetParams (i);
        else for (int k = 0; k < kNumParams; ++k) p.*(kParams[k].field) = kParams[k].max;
        if (i == kNumPresets) p.hiss = 0.0f;   // HISS はずっと鳴るノイズなので、静かになるかの確認では切る
        const std::string name = i < kNumPresets ? kPresets[i].name : "ALL MAX";
        if (i < kNumPresets)
            for (int k = 0; k < kNumSoundParams; ++k)
                check (p.*(kParams[k].field) >= kParams[k].min && p.*(kParams[k].field) <= kParams[k].max, name + " range");

        auto e = start (p);
        e.setParams (p);
        for (int n = 0; n < 16; ++n) { e.noteOn (36 + n * 4, 1.0f); run (e, 0.05); }
        for (int s = 0; s < kNumStrokes; ++s) e.strike (s, 1.0f);
        const auto a = run (e, 1.0);
        e.releaseAll();
        run (e, 20.0);
        const auto z = run (e, 0.5);
        check (a.finite && z.finite, name + " not finite");
        check (a.peak <= 1.0f && a.rms > 0.01, name + " level");
        check (z.rms < 0.05, name + " keeps ringing " + std::to_string (z.rms));
    }

    // ── 試聴用 ──
    if (argc > 1)
    {
        const std::string dir = argv[1];
        const auto save = [&] (const std::string& file, const Take& t) { writeWav (dir + "/" + file, t, 48000); };

        // 内蔵リズムパターンの試聴(パターン名, 音色の番号, LOOSE, 繰り返す回数)
        {
            struct Demo { const char* pattern; int sound; float loose; int cycles; };
            const Demo demos[] = { { "BELL RIVER", 1, 0.25f, 3 }, { "FIVE OVER THREE", 6, 0.15f, 3 }, { "DUM TAK", 12, 0.25f, 5 },
                                   { "SLOW CARAVAN", 7, 0.3f, 2 }, { "THREE TWO", 3, 0.2f, 3 }, { "LAST TURN", 13, 0.2f, 3 }, { "NINE ARCH", 5, 0.25f, 4 } };
            for (const auto& d : demos)
            {
                int index = -1;
                for (int i = 0; i < kNumPatterns; ++i) if (std::strcmp (kPatterns[i].name, d.pattern) == 0) index = i;
                if (index < 0) { check (false, std::string ("demo pattern missing: ") + d.pattern); continue; }
                const auto& pr = kPatterns[index];
                Params p = getPresetParams (d.sound);
                p.play = 1.0f; p.tempo = pr.tempo; p.swing = pr.swing; p.stepType = static_cast<float> (pr.stepType);
                p.patLen = static_cast<float> (pr.length - 1); p.loose = d.loose; p.seqSound = 1.0f;
                auto e = seqEngine (p, toPattern (pr), 48000.0);
                const double seconds = d.cycles * pr.length / (pr.tempo / 60.0 * kStepsPerBeat[pr.stepType]);
                Take all;
                const auto go = [&] (double secs)
                {
                    for (long remain = static_cast<long> (secs * 48000.0); remain > 0; remain -= 256)
                    {
                        const int n = static_cast<int> (std::min<long> (remain, 256));
                        std::vector<float> l (256), r (256);
                        e.beginBlock(); e.setTransport (0.0, false, 0.0);
                        e.render (l.data(), r.data(), n);
                        all.l.insert (all.l.end(), l.begin(), l.begin() + n); all.r.insert (all.r.end(), r.begin(), r.begin() + n);
                    }
                };
                go (seconds);
                p.play = 0.0f; e.setParams (p);
                go (2.5);
                std::string file = std::string ("bota_rhythm_") + d.pattern + ".wav";
                for (auto& ch : file) if (ch == ' ') ch = '_';
                save (file, all);
            }
        }

        // 叩き方を順に(弱く・強く)
        {
            auto e = start (getPresetParams (0));
            Take all;
            auto add = [&] (double s) { auto t = run (e, s); all.l.insert (all.l.end(), t.l.begin(), t.l.end()); all.r.insert (all.r.end(), t.r.begin(), t.r.end()); };
            for (int s = 0; s < kNumStrokes; ++s) for (float v : { 0.35f, 0.95f }) { e.strike (s, v); add (1.4); }
            save ("bota_strokes.wav", all);
        }

        // 8ビートのパターン(キー DRUM)
        for (int i : { 0, 6, 12, 16 })
        {
            auto p = getPresetParams (i);
            auto e = start (p);
            Take all;
            auto add = [&] (double s) { auto t = run (e, s); all.l.insert (all.l.end(), t.l.begin(), t.l.end()); all.r.insert (all.r.end(), t.r.begin(), t.r.end()); };
            const int pattern[16] = { 36, 40, 43, 40, 37, 40, 45, 40, 36, 41, 43, 45, 38, 40, 43, 45 };
            const double step = 60.0 / 92.0 / 2.0;
            for (int bar = 0; bar < 4; ++bar)
                for (int s = 0; s < 16; ++s) { e.noteOn (pattern[s], s % 4 == 0 ? 0.95f : 0.65f); add (step); }
            add (3.0);
            std::string file = kPresets[i].name;
            for (auto& c : file) if (c == ' ') c = '_';
            save ("bota_pattern_" + file + ".wav", all);
        }

        // 高い太鼓の旋律(キー TUNED)
        {
            auto p = getPresetParams (12); p.keys = 1.0f; p.tuning = 1.0f;
            auto e = start (p);
            Take all;
            auto add = [&] (double s) { auto t = run (e, s); all.l.insert (all.l.end(), t.l.begin(), t.l.end()); all.r.insert (all.r.end(), t.r.begin(), t.r.end()); };
            for (int n : { 62, 65, 69, 67, 65, 62, 64, 60 }) { e.noteOn (n, 0.7f); add (0.5); }
            e.noteOn (36, 0.9f); add (2.5);
            save ("bota_tuned_melody.wav", all);
        }
    }

    sequencerTests();

    std::printf (failures == 0 ? "ALL OK\n" : "%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
