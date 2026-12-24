#pragma once
#include <stddef.h>

#include "../../system/types.h"

// ブレンドモード定数(DxLib互換)
// 通常(不透明)
#define DX_BLENDMODE_NOBLEND 0
// 半透明合成
#define DX_BLENDMODE_ALPHA   1
// 加算ブレンド
#define DX_BLENDMODE_ADD 2
// 減算ブレンド
#define DX_BLENDMODE_SUB 3
// 乗算ブレンド
#define DX_BLENDMODE_MUL 4
// カラーは更新されない( ZBuffer への描画で使う )
#define DX_BLENDMODE_DESTCOLOR 8
// カスタムブレンドモード( SetDrawCustomBlendMode が設定する )
#define DX_BLENDMODE_CUSTOM 32
// 上記以外のブレンドモード( 本家の値 )
#define DX_BLENDMODE_SUB2 (5)
#define DX_BLENDMODE_XOR (6)
#define DX_BLENDMODE_INVDESTCOLOR (9)
#define DX_BLENDMODE_INVSRC (10)
#define DX_BLENDMODE_MULA (11)
#define DX_BLENDMODE_ALPHA_X4 (12)
#define DX_BLENDMODE_ADD_X4 (13)
#define DX_BLENDMODE_SRCCOLOR (14)
#define DX_BLENDMODE_HALF_ADD (15)
#define DX_BLENDMODE_SUB1 (16)
#define DX_BLENDMODE_PMA_ALPHA (17)
#define DX_BLENDMODE_PMA_ADD (18)
#define DX_BLENDMODE_PMA_SUB (19)
#define DX_BLENDMODE_PMA_INVSRC (20)
#define DX_BLENDMODE_PMA_ALPHA_X4 (21)
#define DX_BLENDMODE_PMA_ADD_X4 (22)
#define DX_BLENDMODE_LIVE2D_ZERO (23)
#define DX_BLENDMODE_LIVE2D_NORMAL (24)
#define DX_BLENDMODE_LIVE2D_ADD (25)
#define DX_BLENDMODE_LIVE2D_MULT (26)
#define DX_BLENDMODE_LIVE2D_MASK (27)
#define DX_BLENDMODE_SPINE_NORMAL (28)
#define DX_BLENDMODE_SPINE_ADDITIVE (29)
#define DX_BLENDMODE_SPINE_MULTIPLY (30)
#define DX_BLENDMODE_SPINE_SCREEN (31)
#define DX_BLENDMODE_DST_RGB_SRC_A (33)
#define DX_BLENDMODE_INVDESTCOLOR_A (34)
#define DX_BLENDMODE_MUL_A (35)
#define DX_BLENDMODE_PMA_INVDESTCOLOR_A (36)
#define DX_BLENDMODE_PMA_MUL_A (37)
#define DX_BLENDMODE_NUM (38)

// カスタムブレンドモード用のブレンド要素タイプ( 本家の値 )
// 0
#define DX_BLEND_ZERO           (0)
// 1
#define DX_BLEND_ONE            (1)
// Cs
#define DX_BLEND_SRC_COLOR      (2)
// 1 - Cs
#define DX_BLEND_INV_SRC_COLOR  (3)
// As
#define DX_BLEND_SRC_ALPHA      (4)
// 1 - As
#define DX_BLEND_INV_SRC_ALPHA  (5)
// Cd
#define DX_BLEND_DEST_COLOR     (6)
// 1 - Cd
#define DX_BLEND_INV_DEST_COLOR (7)
// Ad
#define DX_BLEND_DEST_ALPHA     (8)
// 1 - Ad
#define DX_BLEND_INV_DEST_ALPHA (9)
// min( As, 1 - Ad )
#define DX_BLEND_SRC_ALPHA_SAT  (10)
#define DX_BLEND_NUM            (11)

// カスタムブレンドモード用のブレンド処理タイプ( 本家の値 )
// 加算
#define DX_BLENDOP_ADD          (0)
// Src - Dest
#define DX_BLENDOP_SUBTRACT     (1)
// Dest - Src
#define DX_BLENDOP_REV_SUBTRACT (2)
// 小さい方( D3D の MIN )
#define DX_BLENDOP_MIX          (3)
// 大きい方
#define DX_BLENDOP_MAX          (4)
#define DX_BLENDOP_NUM          (5)

// グラフィックなしハンドル
#define DX_NONE_GRAPH 0xfffffffb

// 現在のブレンドモードを設定する(以後のDrawGraph等に影響。NOBLEND、ALPHA、ADD、SUB、MUL、DESTCOLOR に対応。それ以外の値は保存するだけで、ブレンドしない。BlendParam は 0〜255 に丸める。常に 0 を返す)
int SetDrawBlendMode(int BlendMode, int BlendParam);

// カスタムブレンドモードを設定する( BlendMode が DX_BLENDMODE_CUSTOM になる。BlendEnable：ブレンドするか、Src / Dest：DX_BLEND_*、Op：DX_BLENDOP_*、
// RGB と A を別々に指定する。BlendParam は 0〜255 に丸める( 描く色のαに使う )。値が表の範囲外のときは、DX_BLEND_SRC_ALPHA と DX_BLEND_INV_SRC_ALPHA の ADD で描く。常に 0 を返す )
int SetDrawCustomBlendMode(int BlendEnable, int SrcBlendRGB, int DestBlendRGB, int BlendOpRGB, int SrcBlendA, int DestBlendA, int BlendOpA, int BlendParam);
// カスタムブレンドモードの設定を取得する( NULL の引数は飛ばす。常に 0 を返す )
int GetDrawCustomBlendMode(int* BlendEnable, int* SrcBlendRGB, int* DestBlendRGB, int* BlendOpRGB, int* SrcBlendA, int* DestBlendA, int* BlendOpA, int* BlendParam);

// 比較の種類( 本家の値 )
#ifndef DX_CMP_NEVER
// FALSE
#define DX_CMP_NEVER        1
// Src < Dest
#define DX_CMP_LESS         2
// Src == Dest
#define DX_CMP_EQUAL        3
// Src <= Dest
#define DX_CMP_LESSEQUAL    4
// Src > Dest
#define DX_CMP_GREATER      5
// Src != Dest
#define DX_CMP_NOTEQUAL     6
// Src >= Dest
#define DX_CMP_GREATEREQUAL 7
// TRUE
#define DX_CMP_ALWAYS       8
#endif

// 描画時のアルファテストを設定する( TestMode：DX_CMP_GREATER 等( -1：テストしない( 既定 ) )、TestParam：描く画素のα( 0〜255 )と比べる値。
// 比べて通らない画素は描かない。TestMode は範囲を確かめずに保存する( 範囲外は、テストしない )。TestParam は 0〜255 に丸める。常に 0 を返す )
int SetDrawAlphaTest(int TestMode, int TestParam);
// 描画時のアルファテストの設定を取得する( NULL の引数は飛ばす。常に 0 を返す )
int GetDrawAlphaTest(int* TestMode, int* TestParam);

// 描画する画像の RGB 成分を無視するかどうかを設定する( TRUE：無視する( 画像の色を白として扱い、αだけを使う )  FALSE：無視しない( 既定 )。
// 画像・ポリゴンの描画( DrawGraph、DrawPolygon 系など )に効く。値は渡されたまま持つ。常に 0 を返す )
int SetIgnoreDrawGraphColor(int EnableFlag);
// 描画する画像の RGB 成分を無視するかどうかを取得する( SetIgnoreDrawGraphColor で渡した値 )
int GetIgnoreDrawGraphColor(void);

// 色コード( 0xRRGGBB )を取得する( 各値は 0〜255 に丸める )
unsigned int GetColor(int Red, int Green, int Blue);

// 画面の背景色を設定する( 各値は 0〜255。次の ClearDrawScreen から有効。Alpha は今は使わない )
int SetBackgroundColor(int Red, int Green, int Blue, int Alpha = 0);

// 描画可能領域を設定する( 範囲の外には描かれない。x2、y2 は範囲に含まない )
int SetDrawArea(int x1, int y1, int x2, int y2);

// 描画可能領域を取得する
int GetDrawArea(RECT* Rect);

// 描画可能領域を描画先全体にする
int SetDrawAreaFull(void);

// ---- Zバッファ ----
// 2D描画のZ値( 既定 0.2 )
int SetDrawZ(float Z);

// ToZBuffer 系関数の WriteZMode
// 書き込めないようにマスクする
#define DX_ZWRITE_MASK  (0)
// 書き込めるようにマスクをクリアする
#define DX_ZWRITE_CLEAR (1)

// 描画モード( 画像を描くときの補間方法 )
// ネアレストネイバー法( 既定 )
#define DX_DRAWMODE_NEAREST     (0)
// バイリニア法
#define DX_DRAWMODE_BILINEAR    (1)
// 異方性フィルタリング法
#define DX_DRAWMODE_ANISOTROPIC (2)
// それ以外
#define DX_DRAWMODE_OTHER       (3)
// 描画モードの数
#define DX_DRAWMODE_NUM         (4)

// ブレンド画像の種類( SetBlendGraphParam の BlendType )
// 通常合成( 追加の引数：合成の割合 0〜255 )
#define DX_BLENDGRAPHTYPE_NORMAL (0)
// ワイプ( 追加の引数：境界位置 BorderParam 0〜255、境界幅 BorderRange 0〜255 )
#define DX_BLENDGRAPHTYPE_WIPE   (1)
// ブレンド画像のα値を、描く画像のα値に掛ける
#define DX_BLENDGRAPHTYPE_ALPHA  (2)
#define DX_BLENDGRAPHTYPE_NUM    (3)

// ブレンド画像の座標モード( SetBlendGraphPositionMode )
// 描く画像の左上を基準にする
#define DX_BLENDGRAPH_POSMODE_DRAWGRAPH (0)
// 画面の左上を基準にする
#define DX_BLENDGRAPH_POSMODE_SCREEN    (1)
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

// 現在の設定を得る( 出力先が NULL の項目は飛ばす )
int GetDrawBlendMode(int* BlendMode, int* BlendParam);
int GetDrawBright(int* Red, int* Green, int* Blue);
int GetDrawMode(void);
int GetBackgroundColor(int* Red, int* Green, int* Blue, int* Alpha);

// Zバッファの設定( 2D描画と3D描画の両方に反映する。前と同じ値なら何もしない )
// Zバッファを有効にするか( 既定 FALSE )
int SetUseZBufferFlag(int Flag);
// Zバッファに書き込むか( 既定 FALSE )
int SetWriteZBufferFlag(int Flag);
// Z値の比較モード( DX_CMP_* 。既定 DX_CMP_LESSEQUAL )
int SetZBufferCmpType(int CmpType);
// Zバイアス( 既定 0 )
int SetZBias(int Bias);

// ユーザーシェーダー( 本家のシェーダーハンドル )。ファイル名は UTF-8

int LoadVertexShader(const char* FileName);
int LoadVertexShaderWithStrLen(const char* FileName, size_t FileNameLength);
int LoadPixelShader(const char* FileName);
int LoadPixelShaderWithStrLen(const char* FileName, size_t FileNameLength);
// 非同期読み込みのときは、読み込みが終わるまで ImageAddress を解放しないこと( 本家と同じ )
int LoadVertexShaderFromMem(const void* ImageAddress, int ImageSize);
int LoadPixelShaderFromMem(const void* ImageAddress, int ImageSize);
int DeleteShader(int ShaderHandle);
int InitShader(void);

// シェーダー描画( ToShader 系 )で使う画像とシェーダーの指定( -1 で解除 )
int SetUseTextureToShader(int StageIndex, int GraphHandle);
int SetUseVertexShader(int ShaderHandle);
int SetUsePixelShader(int ShaderHandle);

// ---- PSO( 独自の関数。定義は draw_setting_shader.cpp ) ----
// VS と PS の組から、今の描画の設定で PSO を作って、ハンドルを返す( 失敗は -1 )。PrimitiveType の 4 は DX_PRIMTYPE_TRIANGLELIST
// Use2DFlag：TRUE は 2D の ToShader 用( 2D は未対応なので -1 )、FALSE は 3D 用
int LoadPSO(const char* VSFileName, const char* PSFileName, int PrimitiveType = 4, int Use2DFlag = 0);
int LoadPSOToMem(int VertexShader, int PixelShader, int PrimitiveType = 4, int Use2DFlag = 0);
// ToShader 系で使う PSO を指定する( -1 で解除して、SetUseVertexShader、SetUsePixelShader の指定に戻る )
int SetUsePSO(int PSOHandle);
int DeletePSO(int PSOHandle);

