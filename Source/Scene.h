// ローポリの風景と、2つの太鼓。小さな画像に自分で三角形を塗り、拡大して表示する(昔のゲーム機風)
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <juce_graphics/juce_graphics.h>
#include "Params.h"
#include "Palette.h"

class Scene
{
public:
    static constexpr int kW = 450, kH = 200;

    struct State
    {
        float time = 0.0f, fade = 0.0f, press = 0.0f;
        float highLevel = 0.0f, lowLevel = 0.0f;                 // 太鼓の皮の振れ(0〜1)
        std::array<float, bota::kNumStrokes> flash {};           // 叩いた直後に 1 になり、すぐ 0 に戻る
        int hover = -1;                                          // マウスが乗っている叩き方
    };

    const juce::Image& render (const State& s)
    {
        state = s;
        if (image.isNull()) image = juce::Image (juce::Image::ARGB, kW, kH, true, juce::SoftwareImageType());
        juce::Image::BitmapData data (image, juce::Image::BitmapData::readWrite);
        bits = &data;
        yaw = 0.05f * std::sin (s.time * 0.21f);

        sky();
        faces.clear();
        landscape();
        flush();
        ripples();
        drums();
        flush();
        lacing();
        crack();
        bits = nullptr;
        return image;
    }

    // 小さな画像の座標で、触れている叩き方を調べる(なければ -1)
    int strokeAt (juce::Point<float> p) const
    {
        for (int s : { bota::kHiMute, bota::kHiRing, bota::kHiRim, bota::kLoOpen, bota::kLoMute })
            if (inside (zones[static_cast<size_t> (s)], p)) return s;
        return -1;
    }

private:
    // ── 場面の寸法(場面の座標: x が右、y が上、z が奥) ──
    static constexpr float kLowX = -2.6f, kLowZ = 0.3f, kLowTop = 2.12f, kLowRadius = 1.70f;
    static constexpr float kHighX = 2.55f, kHighZ = 0.0f, kHighTop = 2.74f, kHighRadius = 1.02f;
    static constexpr float kPitch = 0.21f, kCamY = 5.9f, kCamZ = 8.2f, kFocal = 236.0f, kOriginY = 62.0f;

    struct V { float x, y, z; };
    struct Face { juce::Point<float> a, b, c; juce::Colour colour; float depth; };

    static V add (V a, V b)     { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    static V sub (V a, V b)     { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    static V mul (V a, float s) { return { a.x * s, a.y * s, a.z * s }; }
    static V cross (V a, V b)   { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    static V norm (V a)         { const float n = std::sqrt (a.x * a.x + a.y * a.y + a.z * a.z); return n > 0 ? mul (a, 1.0f / n) : a; }
    static V mix (V a, V b, float t) { return add (a, mul (sub (b, a), t)); }

    // カメラ: 少し上から見下ろし、ゆっくり左右に揺れる
    V view (V p) const
    {
        const float cy = std::cos (yaw), sy = std::sin (yaw);
        const V r { p.x * cy + p.z * sy, p.y, -p.x * sy + p.z * cy };
        const float cp = std::cos (kPitch), sp = std::sin (kPitch);
        const float y = r.y - kCamY, z = r.z + kCamZ;
        return { r.x, y * cp + z * sp, -y * sp + z * cp };
    }

    // 画面の点へ。整数にそろえることで、当時のゲーム機のようなカクつきが出る
    juce::Point<float> project (V p) const
    {
        const V v = view (p);
        const float z = std::max (0.5f, v.z);
        return { std::floor (kW * 0.5f + v.x / z * kFocal), std::floor (kOriginY - v.y / z * kFocal) };
    }

    // 空の色(高さごと)
    static juce::Colour skyAt (int y)
    {
        const juce::Colour top (colour::skyTop), middle (colour::skyMiddle), bottom (colour::skyBottom);
        const float t = std::min (1.0f, static_cast<float> (y) / (kH * 0.5f));
        return t < 0.55f ? top.interpolatedWith (middle, t / 0.55f) : middle.interpolatedWith (bottom, (t - 0.55f) / 0.45f);
    }

    // 面の向きで明るさを変え、遠いほど空の色にかすませる。FADE を上げると色があせる
    void tri (V a, V b, V c, juce::Colour base, bool lit = true, float fog = 0.0f)
    {
        float shade = 1.0f;
        if (lit)
        {
            const V n = norm (cross (sub (b, a), sub (c, a)));
            const V light = norm ({ -0.5f, 0.8f, -0.55f });
            shade = 0.62f + 0.55f * std::fabs (n.x * light.x + n.y * light.y + n.z * light.z);
        }
        auto col = juce::Colour::fromFloatRGBA (std::min (1.0f, base.getFloatRed() * shade),
                                                std::min (1.0f, base.getFloatGreen() * shade),
                                                std::min (1.0f, base.getFloatBlue() * shade), 1.0f);
        col = col.interpolatedWith (juce::Colour (colour::skyMiddle), std::min (0.85f, fog + 0.28f * state.fade));
        faces.push_back ({ project (a), project (b), project (c), col, (view (a).z + view (b).z + view (c).z) / 3.0f });
    }

    void quad (V a, V b, V c, V d, juce::Colour col, bool lit = true, float fog = 0.0f)
    {
        tri (a, b, c, col, lit, fog);
        tri (a, c, d, col, lit, fog);
    }

    // 奥の面から順に塗る
    void flush()
    {
        std::stable_sort (faces.begin(), faces.end(), [] (const Face& a, const Face& b) { return a.depth > b.depth; });
        for (const auto& f : faces) fill (f);
        faces.clear();
    }

    // 色の段階を減らし、点の模様でなじませる
    void put (int x, int y, juce::Colour c)
    {
        if (x < 0 || y < 0 || x >= kW || y >= kH) return;
        static constexpr int bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
        const int d = bayer[y & 3][x & 3] / 2 - 4;
        const auto q = [d] (int v) { return static_cast<juce::uint8> (juce::jlimit (0, 255, v + d) & 0xf8); };
        reinterpret_cast<juce::PixelARGB*> (bits->getPixelPointer (x, y))->setARGB (255, q (c.getRed()), q (c.getGreen()), q (c.getBlue()));
    }

    void fill (const Face& f)
    {
        const auto edge = [] (juce::Point<float> a, juce::Point<float> b, float x, float y) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); };
        const int x0 = std::max (0, static_cast<int> (std::min ({ f.a.x, f.b.x, f.c.x })));
        const int x1 = std::min (kW - 1, static_cast<int> (std::max ({ f.a.x, f.b.x, f.c.x })));
        const int y0 = std::max (0, static_cast<int> (std::min ({ f.a.y, f.b.y, f.c.y })));
        const int y1 = std::min (kH - 1, static_cast<int> (std::max ({ f.a.y, f.b.y, f.c.y })));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
            {
                const float px = static_cast<float> (x) + 0.25f, py = static_cast<float> (y) + 0.25f;
                const float u = edge (f.a, f.b, px, py), v = edge (f.b, f.c, px, py), w = edge (f.c, f.a, px, py);
                if ((u >= -0.5f && v >= -0.5f && w >= -0.5f) || (u <= 0.5f && v <= 0.5f && w <= 0.5f))
                    put (x, y, f.colour);
            }
    }

    void line (juce::Point<float> a, juce::Point<float> b, juce::Colour c)
    {
        const int n = 1 + static_cast<int> (std::max (std::fabs (b.x - a.x), std::fabs (b.y - a.y)));
        for (int i = 0; i <= n; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (n);
            put (static_cast<int> (a.x + (b.x - a.x) * t), static_cast<int> (a.y + (b.y - a.y) * t), c);
        }
    }

    // 画面の座標のまま塗る面(空の飾り用)
    void flatTri (juce::Point<float> a, juce::Point<float> b, juce::Point<float> c, juce::Colour col, float depth)
    {
        faces.push_back ({ a, b, c, col, depth });
    }

    static bool inside (const std::vector<juce::Point<float>>& poly, juce::Point<float> p)
    {
        bool in = false;
        for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
            if (((poly[i].y > p.y) != (poly[j].y > p.y))
                && (p.x < (poly[j].x - poly[i].x) * (p.y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x))
                in = ! in;
        return in;
    }

    // ───────────── 空・風景 ─────────────
    void sky()
    {
        for (int y = 0; y < kH; ++y)
        {
            const auto c = skyAt (y);
            for (int x = 0; x < kW; ++x) put (x, y, c);
        }
    }

    // 雨上がりの、うっすらした虹と雲(画面の座標のまま塗る)
    void skyDecor()
    {
        const juce::Colour bands[5] = { juce::Colour (colour::rainbowA), juce::Colour (colour::rainbowB), juce::Colour (colour::rainbowC),
                                        juce::Colour (colour::rainbowD), juce::Colour (colour::rainbowE) };
        const float cx = 318.0f, cy = 92.0f, outer = 112.0f, width = 6.0f;
        constexpr int kSteps = 16;
        for (int b = 0; b < 5; ++b)
        {
            const float r0 = outer - width * static_cast<float> (b), r1 = r0 - width;
            for (int i = 0; i < kSteps; ++i)
            {
                const float a0 = 3.14159f + 3.14159f * 0.82f * static_cast<float> (i) / kSteps - 0.0f;
                const float a1 = 3.14159f + 3.14159f * 0.82f * static_cast<float> (i + 1) / kSteps;
                const juce::Point<float> p00 (std::floor (cx + r0 * std::cos (a0)), std::floor (cy + r0 * std::sin (a0)));
                const juce::Point<float> p01 (std::floor (cx + r0 * std::cos (a1)), std::floor (cy + r0 * std::sin (a1)));
                const juce::Point<float> p10 (std::floor (cx + r1 * std::cos (a0)), std::floor (cy + r1 * std::sin (a0)));
                const juce::Point<float> p11 (std::floor (cx + r1 * std::cos (a1)), std::floor (cy + r1 * std::sin (a1)));
                const auto c = skyAt (static_cast<int> (p00.y)).interpolatedWith (bands[b], 0.38f);
                flatTri (p00, p01, p10, c, 300.0f);
                flatTri (p01, p11, p10, c, 300.0f);
            }
        }

        // 雲(ゆっくり流れる)
        const float drift = std::fmod (state.time * 1.4f, kW + 120.0f);
        const float clouds[3][3] = { { 60.0f, 38.0f, 1.0f }, { 230.0f, 22.0f, 0.7f }, { 380.0f, 50.0f, 0.85f } };
        for (const auto& cl : clouds)
        {
            const float x = std::fmod (cl[0] + drift * cl[2] + 60.0f, kW + 120.0f) - 60.0f, y = cl[1], s = cl[2] * 1.2f;
            const juce::Point<float> pts[7] = { { x - 34 * s, y + 4 * s }, { x - 20 * s, y - 6 * s }, { x - 4 * s, y - 11 * s }, { x + 12 * s, y - 8 * s },
                                                { x + 28 * s, y - 2 * s }, { x + 36 * s, y + 4 * s }, { x, y + 5 * s } };
            const auto c = skyAt (static_cast<int> (y)).interpolatedWith (juce::Colour (colour::cloud), 0.7f);
            for (int i = 0; i < 6; ++i)
                flatTri ({ std::floor (pts[6].x), std::floor (pts[6].y) }, { std::floor (pts[i].x), std::floor (pts[i].y) },
                         { std::floor (pts[i + 1].x), std::floor (pts[i + 1].y) }, c, 290.0f);
        }
    }

    // 雨上がりの水たまり
    struct Puddle { float x, z, rx, rz, phase; };
    static constexpr int kNumPuddles = 4;
    static constexpr Puddle puddles[kNumPuddles] = { { -7.4f, 3.8f, 2.6f, 1.3f, 0.0f }, { 6.9f, 5.2f, 2.2f, 1.1f, 0.45f },
                                                      { 0.6f, -4.2f, 1.9f, 0.8f, 0.7f }, { -1.5f, 11.0f, 3.6f, 1.2f, 0.2f } };

    void landscape()
    {
        skyDecor();

        // 遠くの丘
        const float hills[][4] = { { -30, 38, 11, 4.6f }, { -14, 44, 12, 3.4f }, { 3, 46, 14, 2.6f }, { 20, 42, 11, 4.0f }, { 34, 36, 10, 3.2f }, { -22, 30, 7, 2.0f }, { 26, 28, 7, 1.7f } };
        int index = 0;
        for (const auto& h : hills)
        {
            const float x = h[0], z = h[1], r = h[2], top = h[3];
            const juce::Colour c (index < 5 ? colour::hillFar : colour::hillNear);
            const V peak { x + 0.6f, top, z };
            const V a { x - r, 0.0f, z }, b { x - r * 0.3f, 0.0f, z - r * 0.5f }, d { x + r * 0.5f, 0.0f, z - r * 0.4f }, e { x + r, 0.0f, z };
            const float fog = index < 5 ? 0.35f : 0.15f;
            tri (a, b, peak, c, true, fog);
            tri (b, d, peak, c, true, fog);
            tri (d, e, peak, c, true, fog);
            ++index;
        }

        // 地面(濡れた石のタイル)
        const float zs[] = { -7.0f, -4.6f, -2.4f, 0.0f, 2.8f, 5.8f, 9.4f, 14.0f, 20.0f, 28.0f, 40.0f };
        constexpr int kRows = 10, kCols = 14;
        for (int k = 0; k < kRows; ++k)
            for (int i = 0; i < kCols; ++i)
            {
                const float x0 = -28.0f + 4.0f * static_cast<float> (i), x1 = x0 + 4.0f;
                const juce::Colour c ((i + k) % 2 == 0 ? colour::groundA : colour::groundB);
                const float fog = std::max (0.0f, static_cast<float> (k - 3) * 0.07f);
                quad ({ x0, 0.0f, zs[k] }, { x1, 0.0f, zs[k] }, { x1, 0.0f, zs[k + 1] }, { x0, 0.0f, zs[k + 1] }, c, true, fog);
            }
        for (auto& f : faces) if (f.depth < 250.0f) f.depth += 60.0f;   // 地面と丘は、必ず太鼓より奥

        // 水たまり(空がうつる)。地面の上、太鼓より奥
        const size_t firstPuddleFace = faces.size();
        for (const auto& p : puddles)
        {
            constexpr int kSides = 10;
            const auto at = [&] (int k, float s) { const float a = 6.2832f * static_cast<float> (k) / kSides; return V { p.x + p.rx * s * std::cos (a), 0.02f, p.z + p.rz * s * std::sin (a) }; };
            for (int k = 0; k < kSides; ++k)
            {
                const V centre { p.x, 0.02f, p.z };
                tri (centre, at (k, 0.55f), at (k + 1, 0.55f), juce::Colour (colour::puddle), false);
                quad (at (k, 0.55f), at (k + 1, 0.55f), at (k + 1, 1.0f), at (k, 1.0f), juce::Colour (colour::puddleDeep), false);
            }
        }
        for (size_t i = firstPuddleFace; i < faces.size(); ++i) faces[i].depth += 40.0f;

        signPost();
    }

    // 役割を終えた、色あせた看板
    void signPost()
    {
        const float x = -10.5f, z = 12.0f;
        const auto tube6 = [&] (V a, V b, float r, juce::Colour c)
        {
            const V axis = norm (sub (b, a));
            const V side = norm (cross (axis, { 0, 0, 1 }));
            const V front = cross (side, axis);
            const auto ring = [&] (V centre, int k) { const float angle = 6.2832f * static_cast<float> (k) / 6.0f; return add (centre, add (mul (side, r * std::cos (angle)), mul (front, r * std::sin (angle)))); };
            for (int k = 0; k < 6; ++k) quad (ring (a, k), ring (a, k + 1), ring (b, k + 1), ring (b, k), c, true, 0.12f);
        };
        tube6 ({ x, 0.0f, z }, { x + 0.25f, 5.2f, z }, 0.14f, juce::Colour (colour::signPost));
        const V p0 { x - 1.5f, 3.2f, z - 0.15f }, p1 { x + 1.9f, 3.45f, z - 0.15f }, p2 { x + 1.9f, 5.0f, z - 0.15f }, p3 { x - 1.5f, 4.75f, z - 0.15f };
        quad (p0, p1, p2, p3, juce::Colour (colour::signPanel), true, 0.12f);
        quad (mix (p0, p3, 0.4f), mix (p1, p2, 0.4f), mix (p1, p2, 0.58f), mix (p0, p3, 0.58f), juce::Colour (colour::signStripe), true, 0.12f);
    }

    // ───────────── 太鼓 ─────────────
    // 回転体: profile は下から上へ (半径, 高さ)
    template <typename ColourFn>
    void lathe (float cx, float cz, const float (*profile)[2], int rings, int sides, ColourFn&& colourOf)
    {
        const auto at = [&] (int i, int k) { const float a = 6.2832f * static_cast<float> (k) / static_cast<float> (sides); return V { cx + profile[i][0] * std::cos (a), profile[i][1], cz + profile[i][0] * std::sin (a) }; };
        for (int i = 0; i + 1 < rings; ++i)
            for (int k = 0; k < sides; ++k)
                quad (at (i, k), at (i, k + 1), at (i + 1, k + 1), at (i + 1, k), colourOf (i, k));
    }

    // 台の布の輪
    void cushion (float cx, float cz, float bigR, float tubeR, float y)
    {
        constexpr int kSides = 12, kTube = 5;
        const auto at = [&] (int k, int j)
        {
            const float a = 6.2832f * static_cast<float> (k) / kSides, b = 6.2832f * static_cast<float> (j) / kTube;
            const float r = bigR + tubeR * std::cos (b);
            return V { cx + r * std::cos (a), y + tubeR * std::sin (b), cz + r * std::sin (a) };
        };
        for (int k = 0; k < kSides; ++k)
            for (int j = 0; j < kTube; ++j)
                quad (at (k, j), at (k + 1, j), at (k + 1, j + 1), at (k, j + 1), juce::Colour ((k % 4 < 2) ? colour::cushionA : colour::cushionB));
    }

    juce::Colour flashed (juce::Colour base, int stroke) const
    {
        const float f = std::max (state.flash[static_cast<size_t> (stroke)], state.hover == stroke ? 0.22f : 0.0f);
        return base.interpolatedWith (juce::Colour (colour::flash), f * 0.65f);
    }

    // 皮: 同心円の帯を、境目の割合ごとに塗り分ける
    void head (float cx, float cz, float top, float radius, float dip, float lift, float vibration, int bands,
               const float* fractions, const juce::Colour* colours, const int* strokes)
    {
        constexpr int kSides = 14;
        const auto at = [&] (float fraction, int k)
        {
            const float a = 6.2832f * static_cast<float> (k) / kSides + 0.2f;
            const float shape = 1.0f - fraction * fraction;
            return V { cx + radius * fraction * std::cos (a), top - dip * shape + (lift + vibration) * shape, cz + radius * fraction * std::sin (a) };
        };
        const V centre { cx, top - dip + lift + vibration, cz };
        for (int b = 0; b < bands; ++b)
        {
            const float f0 = b == 0 ? 0.0f : fractions[b - 1], f1 = fractions[b];
            const auto col = flashed (colours[b], strokes[b]);
            for (int k = 0; k < kSides; ++k)
            {
                if (b == 0) tri (centre, at (f1, k), at (f1, k + 1), col);
                else        quad (at (f0, k), at (f0, k + 1), at (f1, k + 1), at (f1, k), col);
            }
        }
    }

    std::vector<juce::Point<float>> circle (float cx, float cz, float y, float radius) const
    {
        std::vector<juce::Point<float>> points;
        for (int k = 0; k < 16; ++k)
        {
            const float a = 6.2832f * static_cast<float> (k) / 16.0f;
            points.push_back (project ({ cx + radius * std::cos (a), y, cz + radius * std::sin (a) }));
        }
        return points;
    }

    void drums()
    {
        const float wobble = std::sin (state.time * 38.0f);

        // 地面にのびる影
        for (const auto& d : { std::array<float, 3> { kLowX, kLowZ, 2.0f }, std::array<float, 3> { kHighX, kHighZ, 1.45f } })
        {
            constexpr int kSides = 10;
            const auto at = [&] (int k) { const float a = 6.2832f * static_cast<float> (k) / kSides; return V { d[0] + 0.45f + d[2] * 1.15f * std::cos (a), 0.03f, d[1] + 0.6f + d[2] * 0.7f * std::sin (a) }; };
            for (int k = 0; k < kSides; ++k) tri ({ d[0] + 0.45f, 0.03f, d[1] + 0.6f }, at (k), at (k + 1), juce::Colour (colour::shadow), false);
        }

        // 低い太鼓: ひびの入った鉢と、たるんだ皮
        cushion (kLowX, kLowZ, 1.42f, 0.34f, 0.34f);
        static constexpr float lowProfile[9][2] = { { 0.50f, 0.30f }, { 0.95f, 0.42f }, { 1.35f, 0.72f }, { 1.58f, 1.10f }, { 1.68f, 1.55f }, { 1.72f, 2.00f },
                                                    { 1.86f, 2.04f }, { 1.86f, 2.12f }, { 1.70f, 2.12f } };
        lathe (kLowX, kLowZ, lowProfile, 9, 12, [] (int i, int k)
        {
            if (i >= 5) return juce::Colour ((k % 2 == 0) ? colour::band : colour::gold);
            if ((i * 5 + k * 3) % 11 == 0) return juce::Colour (colour::rust);
            return juce::Colour (((k + i) % 3 == 0) ? colour::shellDark : colour::shell);
        });
        {
            const float fractions[2] = { 0.5f, 1.0f };
            const juce::Colour colours[2] = { juce::Colour (colour::syahi).interpolatedWith (juce::Colour (colour::rust), 0.35f), juce::Colour (colour::skin) };
            const int strokes[2] = { bota::kLoOpen, bota::kLoMute };
            head (kLowX, kLowZ, kLowTop, kLowRadius, 0.08f + 0.16f * state.fade, 0.16f * state.press, 0.07f * state.lowLevel * wobble, 2, fractions, colours, strokes);
        }

        // 高い太鼓: 色あせた木の胴と、黒い円のある皮
        cushion (kHighX, kHighZ, 0.92f, 0.2f, 0.2f);
        static constexpr float highProfile[9][2] = { { 0.62f, 0.28f }, { 0.72f, 0.60f }, { 0.86f, 1.15f }, { 0.98f, 1.80f }, { 1.06f, 2.42f }, { 1.10f, 2.64f },
                                                     { 1.20f, 2.68f }, { 1.20f, 2.76f }, { 1.03f, 2.76f } };
        lathe (kHighX, kHighZ, highProfile, 9, 12, [] (int i, int k)
        {
            if (i >= 5) return juce::Colour ((k % 2 == 0) ? colour::band : colour::skinEdge);
            return juce::Colour ((k % 4 == 1) ? colour::woodDark : colour::wood);
        });
        {
            const float fractions[3] = { 0.46f, 0.78f, 1.0f };
            const juce::Colour colours[3] = { juce::Colour (colour::syahi), juce::Colour (colour::skin), juce::Colour (colour::skinEdge) };
            const int strokes[3] = { bota::kHiMute, bota::kHiRing, bota::kHiRim };
            head (kHighX, kHighZ, kHighTop, kHighRadius, 0.05f + 0.08f * state.fade, 0.0f, 0.05f * state.highLevel * wobble, 3, fractions, colours, strokes);
        }

        // 叩く場所(いまの形のまま、画面の座標にしておく)
        zones[bota::kHiMute] = circle (kHighX, kHighZ, kHighTop, kHighRadius * 0.46f);
        zones[bota::kHiRing] = circle (kHighX, kHighZ, kHighTop, kHighRadius * 0.78f);
        zones[bota::kHiRim]  = circle (kHighX, kHighZ, kHighTop, kHighRadius * 1.14f);
        zones[bota::kLoOpen] = circle (kLowX, kLowZ, kLowTop, kLowRadius * 0.5f);
        zones[bota::kLoMute] = circle (kLowX, kLowZ, kLowTop, kLowRadius * 1.08f);
    }

    // 水たまりに落ちるしずくの波紋
    void ripples()
    {
        for (const auto& p : puddles)
            for (int n = 0; n < 2; ++n)
            {
                const float t = std::fmod (state.time * 0.22f + p.phase + 0.5f * static_cast<float> (n), 1.0f);
                const float s = 0.15f + 0.8f * t;
                const auto colourNow = juce::Colour (colour::puddle).interpolatedWith (juce::Colour (colour::paper), 0.9f * (1.0f - t));
                auto previous = project ({ p.x + p.rx * s, 0.03f, p.z });
                for (int k = 1; k <= 12; ++k)
                {
                    const float a = 6.2832f * static_cast<float> (k) / 12.0f;
                    const auto now = project ({ p.x + p.rx * s * std::cos (a), 0.03f, p.z + p.rz * s * std::sin (a) });
                    line (previous, now, colourNow);
                    previous = now;
                }
            }
    }

    // 高い太鼓の革ひも(手前に向いている側だけ)
    void lacing()
    {
        constexpr int kSides = 12;
        const auto point = [&] (float k, float y, float r) { const float a = 6.2832f * k / kSides; return V { kHighX + r * std::cos (a), y, kHighZ + r * std::sin (a) }; };
        for (int k = 0; k < kSides; ++k)
        {
            const float frontness = std::sin (6.2832f * (static_cast<float> (k) + 0.5f) / kSides);
            if (frontness > 0.2f) continue;   // 奥側
            const auto top0 = project (point (static_cast<float> (k), 2.5f, 1.08f)), bottom = project (point (static_cast<float> (k) + 0.5f, 0.9f, 0.86f));
            const auto top1 = project (point (static_cast<float> (k) + 1.0f, 2.5f, 1.08f));
            line (top0, bottom, juce::Colour (colour::strap));
            line (bottom, top1, juce::Colour (colour::strap));
            line (top0.translated (1, 0), bottom.translated (1, 0), juce::Colour (colour::strap));
        }
    }

    // 低い太鼓のひび
    void crack()
    {
        const float rings[7] = { 4.7f, 4.1f, 3.6f, 3.0f, 2.6f, 2.0f, 1.4f };
        const float angles[7] = { 0.15f, -0.05f, 0.12f, -0.12f, 0.05f, -0.1f, 0.0f };
        static constexpr float profile[6][2] = { { 0.50f, 0.30f }, { 0.95f, 0.42f }, { 1.35f, 0.72f }, { 1.58f, 1.10f }, { 1.68f, 1.55f }, { 1.72f, 2.00f } };
        juce::Point<float> previous;
        for (int n = 0; n < 7; ++n)
        {
            const int i = static_cast<int> (rings[n]);
            const float f = rings[n] - static_cast<float> (i);
            const float r = profile[i][0] + (profile[std::min (i + 1, 5)][0] - profile[i][0]) * f;
            const float y = profile[i][1] + (profile[std::min (i + 1, 5)][1] - profile[i][1]) * f;
            const float a = -1.5708f + angles[n] - 0.7f;
            const auto p = project ({ kLowX + (r + 0.02f) * std::cos (a), y, kLowZ + (r + 0.02f) * std::sin (a) });
            if (n > 0)
            {
                line (previous, p, juce::Colour (colour::crack));
                line (previous.translated (1, 0), p.translated (1, 0), juce::Colour (colour::crack));
            }
            previous = p;
        }
    }

    juce::Image image;
    juce::Image::BitmapData* bits = nullptr;
    std::vector<Face> faces;
    State state;
    float yaw = 0.0f;
    std::array<std::vector<juce::Point<float>>, bota::kNumStrokes> zones;
};
