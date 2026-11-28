#pragma once
#include <windows.h>

// 現在のブレンドモードを取得する(内部専用、primitive.cpp/image_draw.cppから呼ぶ)
int DrawSetting_GetBlendMode();
// 現在のブレンドパラメータ(0~255)を取得する(内部専用)
int DrawSetting_GetBlendParam();

// 背景色を取得する(内部専用、ClearDrawScreen から呼ぶ。不要な値には nullptr を渡せる)
void DrawSetting_GetBackgroundColor(int* Red, int* Green, int* Blue, int* Alpha);
// 描画可能領域を取得する(内部専用)。描画先全体のままなら false を返す
bool DrawSetting_GetDrawArea(RECT* Rect);
// 描画可能領域を、描画先全体に戻す(内部専用、SetDrawScreen から呼ぶ)
void DrawSetting_ResetDrawArea();

// 明るさを取得する(内部専用、図形の色と画像の描画から呼ぶ)。値は 0〜255
void DrawSetting_GetBright(int* Red, int* Green, int* Blue);
// 描画モードを取得する(内部専用、画像の描画から呼ぶ)
int DrawSetting_GetDrawMode();

// ブレンド画像の設定( SetBlendGraphParam など )
struct BlendGraphSetting
{
	int Handle;  // ブレンド画像のハンドル
	int Type;    // DX_BLENDGRAPHTYPE_*
	int Param0;  // NORMAL：合成の割合。WIPE：境界位置
	int Param1;  // WIPE：境界幅
	int X;       // 起点座標
	int Y;
	int PosMode; // DX_BLENDGRAPH_POSMODE_*
};
// ブレンド画像が設定されていれば true( 内部専用、画像の描画から呼ぶ )
bool DrawSetting_GetBlendGraph(BlendGraphSetting* Setting);
// 設定を、そのまま入れ替える( DrawBlendGraph が、描いたあとに元へ戻すために使う )
void DrawSetting_GetBlendGraphRaw(BlendGraphSetting* Setting);
void DrawSetting_SetBlendGraphRaw(const BlendGraphSetting& Setting);

