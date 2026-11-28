#pragma once

// ブレンドモード定数(DxLib互換の一部のみ、必要に応じて追加)
#define DX_BLENDMODE_NOBLEND 0  // 通常(不透明)
#define DX_BLENDMODE_ALPHA   1  // 半透明合成


#define DX_NONE_GRAPH 0xfffffffb // グラフィックなしハンドル

// 現在のブレンドモードを設定する(以後のDrawGraph等に影響)
int SetDrawBlendMode(int BlendMode, int BlendParam);

// 色コード( 0xRRGGBB )を取得する( 各値は 0〜255 に丸める )
unsigned int GetColor(int Red, int Green, int Blue);

// 画面の背景色を設定する( 各値は 0〜255。次の ClearDrawScreen から有効。Alpha は今は使わない )
int SetBackgroundColor(int Red, int Green, int Blue, int Alpha = 0);

// 描画可能領域を設定する( 範囲の外には描かれない。x2、y2 は範囲に含まない )
int SetDrawArea(int x1, int y1, int x2, int y2);

// 描画モード( 画像を描くときの補間方法 )
#define DX_DRAWMODE_NEAREST     (0) // ネアレストネイバー法( 既定 )
#define DX_DRAWMODE_BILINEAR    (1) // バイリニア法
#define DX_DRAWMODE_ANISOTROPIC (2) // 異方性フィルタリング法
#define DX_DRAWMODE_OTHER       (3) // それ以外
#define DX_DRAWMODE_NUM         (4) // 描画モードの数

// ブレンド画像の種類( SetBlendGraphParam の BlendType )
#define DX_BLENDGRAPHTYPE_NORMAL (0) // 通常合成( 追加の引数：合成の割合 0〜255 )
#define DX_BLENDGRAPHTYPE_WIPE   (1) // ワイプ( 追加の引数：境界位置 BorderParam 0〜255、境界幅 BorderRange 0〜255 )
#define DX_BLENDGRAPHTYPE_ALPHA  (2) // ブレンド画像のα値を、描く画像のα値に掛ける
#define DX_BLENDGRAPHTYPE_NUM    (3)

// ブレンド画像の座標モード( SetBlendGraphPositionMode )
#define DX_BLENDGRAPH_POSMODE_DRAWGRAPH (0) // 描く画像の左上を基準にする
#define DX_BLENDGRAPH_POSMODE_SCREEN    (1) // 画面の左上を基準にする
#define DX_BLENDGRAPH_POSMODE_NUM       (2)

// 以降に描く画像と、ブレンド画像を合成する( BlendGraph を -1 にすると解除。BlendType の後ろの引数は、種類ごとに決まる )
int SetBlendGraphParam(int BlendGraph, int BlendType, ...);
// SetBlendGraphParam の DX_BLENDGRAPHTYPE_WIPE を設定する旧関数
int SetBlendGraph(int BlendGraph, int BorderParam, int BorderRange);
// ブレンド画像の起点座標( 既定は 0, 0 )
int SetBlendGraphPosition(int x, int y);
// ブレンド画像の座標モード( 既定は DX_BLENDGRAPH_POSMODE_DRAWGRAPH )
int SetBlendGraphPositionMode(int BlendGraphPositionMode);

// 描く画像や図形の明るさを設定する( 各値は 0〜255、既定は 255。RGB に 値/255 を掛けて描く )
int SetDrawBright(int RedBright, int GreenBright, int BlueBright);

// 画像を描くときの補間方法を設定する( DX_DRAWMODE_NEAREST、BILINEAR、ANISOTROPIC のどれか。範囲外は -1 )
int SetDrawMode(int DrawMode);
