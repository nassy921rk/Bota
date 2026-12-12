// 画面の色の一覧。色を変えたいときは、このファイルだけ直します。(0xffRRGGBB の RRGGBB が色)
#pragma once
#include <cstdint>

namespace colour
{
// 空(上から下へ)と雲・虹
constexpr std::uint32_t skyTop      = 0xff5f7ba3;
constexpr std::uint32_t skyMiddle   = 0xffb4c2d6;
constexpr std::uint32_t skyBottom   = 0xfff1dcc6;
constexpr std::uint32_t cloud       = 0xffe9e2f1;
constexpr std::uint32_t rainbowA    = 0xffe58f9b;   // 外側から
constexpr std::uint32_t rainbowB    = 0xfff0b685;
constexpr std::uint32_t rainbowC    = 0xfff3e4a0;
constexpr std::uint32_t rainbowD    = 0xff9fd3b8;
constexpr std::uint32_t rainbowE    = 0xff8fb4e0;

// 遠くの丘と、雨上がりの地面
constexpr std::uint32_t hillFar     = 0xff8d9eb7;
constexpr std::uint32_t hillNear    = 0xff6d8296;
constexpr std::uint32_t groundA     = 0xff6a7686;
constexpr std::uint32_t groundB     = 0xff5e6a7b;
constexpr std::uint32_t shadow      = 0xff465060;
constexpr std::uint32_t puddle      = 0xffc7d4e6;
constexpr std::uint32_t puddleDeep  = 0xff93a8c7;

// 色あせた看板
constexpr std::uint32_t signPost    = 0xff565d68;
constexpr std::uint32_t signPanel   = 0xff7fa7a3;
constexpr std::uint32_t signStripe  = 0xffe7d9b5;

// 太鼓
constexpr std::uint32_t cushionA    = 0xffb9707b;   // 台の布の輪
constexpr std::uint32_t cushionB    = 0xffd9b98d;
constexpr std::uint32_t shell       = 0xff4f8a86;   // 低い太鼓の鉢
constexpr std::uint32_t shellDark   = 0xff3b6a6c;
constexpr std::uint32_t rust        = 0xffa5604a;
constexpr std::uint32_t crack       = 0xff262a36;
constexpr std::uint32_t wood        = 0xffa86a46;   // 高い太鼓の胴
constexpr std::uint32_t woodDark    = 0xff6d4033;
constexpr std::uint32_t skin        = 0xffe3d3b3;   // 皮
constexpr std::uint32_t skinEdge    = 0xffc9b894;
constexpr std::uint32_t syahi       = 0xff2f2c3f;   // 皮の真ん中の黒い円
constexpr std::uint32_t syahiShine  = 0xff4d4864;
constexpr std::uint32_t band        = 0xffd9c9a2;   // 皮のふちの輪
constexpr std::uint32_t strap       = 0xffc9755a;   // 革ひも
constexpr std::uint32_t gold        = 0xffd3a95a;
constexpr std::uint32_t flash       = 0xffffffff;   // 叩いた瞬間の光

// 下の操作する面と文字
constexpr std::uint32_t panel       = 0xffe6dccb;
constexpr std::uint32_t panelShade  = 0xffd2c4b2;
constexpr std::uint32_t ink         = 0xff3b3140;
constexpr std::uint32_t paper       = 0xfffff6e4;
constexpr std::uint32_t accent      = 0xffd9654f;
constexpr std::uint32_t knob        = 0xff4e6470;
constexpr std::uint32_t knobFade    = 0xffb4625c;
constexpr std::uint32_t menu        = 0xff3b3140;

// リズムパターンの格子(叩き方ごとの色)
constexpr std::uint32_t trackRim    = 0xffd3a95a;   // HI RIM
constexpr std::uint32_t trackRing   = 0xffc9755a;   // HI RING
constexpr std::uint32_t trackMute   = 0xff8fb4a8;   // HI MUTE
constexpr std::uint32_t trackOpen   = 0xff4f8a86;   // LO OPEN
constexpr std::uint32_t trackLoMute = 0xff7b6f93;   // LO MUTE
constexpr std::uint32_t gridEmpty   = 0xffd8ccb8;   // 空のマス
constexpr std::uint32_t gridEmptyB  = 0xffcdbfa9;   // 4つごとに交互に変える色
constexpr std::uint32_t gridLed     = 0xffd9654f;   // いま鳴っているステップの目印
}
