#include "draw_setting.h"
#include "draw_setting_internal.h" // シグネチャの整合性チェックのため
#include "../graphic_internal.h"
#include "../screen/screen.h"
#include "../screen/screen_internal.h"
#include "../image/image_internal.h"
#include <cstdarg>

static int g_BlendMode = DX_BLENDMODE_NOBLEND;
static int g_BlendParam = 0;

// 明るさ( 既定は 255 )
static int g_BrightRed = 255;
static int g_BrightGreen = 255;
static int g_BrightBlue = 255;

// 描画モード( 既定は NEAREST )
static int g_DrawMode = DX_DRAWMODE_NEAREST;

// 背景色( 既定は黒 )
static int g_BackgroundRed = 0;
static int g_BackgroundGreen = 0;
static int g_BackgroundBlue = 0;
static int g_BackgroundAlpha = 0;

// 描画可能領域( g_DrawAreaIsFull が true の間は、描画先全体 )
static bool g_DrawAreaIsFull = true;
static RECT g_DrawArea = { 0, 0, 0, 0 };

// ブレンド画像( 既定は、なし )
static BlendGraphSetting g_BlendGraph = { -1, DX_BLENDGRAPHTYPE_NORMAL, 0, 0, 0, 0, DX_BLENDGRAPH_POSMODE_DRAWGRAPH };

static int ClampInt(int Value, int Min, int Max)
{
	return Value < Min ? Min : (Value > Max ? Max : Value);
}

// ------------------------------------------------------------------------------------------------
// 画像合成の方式変更
// ------------------------------------------------------------------------------------------------
int SetDrawBlendMode(int BlendMode, int BlendParam)
{
	g_BlendMode = BlendMode;
	g_BlendParam = BlendParam;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 描画する画像や図形の明るさを設定する
// ------------------------------------------------------------------------------------------------
int SetDrawBright(int RedBright, int GreenBright, int BlueBright)
{
	g_BrightRed = ClampInt(RedBright, 0, 255);
	g_BrightGreen = ClampInt(GreenBright, 0, 255);
	g_BrightBlue = ClampInt(BlueBright, 0, 255);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像を描くときの補間方法を設定する
// ------------------------------------------------------------------------------------------------
int SetDrawMode(int DrawMode)
{
	if (DrawMode != DX_DRAWMODE_NEAREST && DrawMode != DX_DRAWMODE_BILINEAR && DrawMode != DX_DRAWMODE_ANISOTROPIC) return -1;
	g_DrawMode = DrawMode;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画面の背景色を設定する
// ------------------------------------------------------------------------------------------------
int SetBackgroundColor(int Red, int Green, int Blue, int Alpha)
{
	g_BackgroundRed = ClampInt(Red, 0, 255);
	g_BackgroundGreen = ClampInt(Green, 0, 255);
	g_BackgroundBlue = ClampInt(Blue, 0, 255);
	g_BackgroundAlpha = ClampInt(Alpha, 0, 255);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 描画可能領域を設定する
// ------------------------------------------------------------------------------------------------
int SetDrawArea(int x1, int y1, int x2, int y2)
{
	// 溜まっている描画は、今までの領域のまま確定させる
	FlushCurrentBatch();

	// 描画先の大きさを取得する(取得できなければ、描画先が無効)
	int sizeX = 0, sizeY = 0;
	if (GetDrawScreenSize(&sizeX, &sizeY) != 0) return -1;

	// 左右・上下が逆なら入れ替える
	if (x1 > x2) { const int t = x1; x1 = x2; x2 = t; }
	if (y1 > y2) { const int t = y1; y1 = y2; y2 = t; }

	// 描画先からはみ出した分を丸める
	g_DrawArea.left = ClampInt(x1, 0, sizeX);
	g_DrawArea.top = ClampInt(y1, 0, sizeY);
	g_DrawArea.right = ClampInt(x2, 0, sizeX);
	g_DrawArea.bottom = ClampInt(y2, 0, sizeY);
	g_DrawAreaIsFull = false;

	// 記録中のコマンドリストにも反映する( x1==x2 などで面積が0なら、何も描かれなくなる )
	Screen_ApplyScissor();
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 色コードを取得する( 0xRRGGBB )
// ------------------------------------------------------------------------------------------------
unsigned int GetColor(int Red, int Green, int Blue)
{
	if (Red < 0) Red = 0; else if (Red > 255) Red = 255;
	if (Green < 0) Green = 0; else if (Green > 255) Green = 255;
	if (Blue < 0) Blue = 0; else if (Blue > 255) Blue = 255;
	return ((unsigned int)Red << 16) | ((unsigned int)Green << 8) | (unsigned int)Blue;
}

// ------------------------------------------------------------------------------------------------
// ゲッター（内部関数）
// ------------------------------------------------------------------------------------------------
int DrawSetting_GetBlendMode() { return g_BlendMode; }
int DrawSetting_GetBlendParam() { return g_BlendParam; }

void DrawSetting_GetBackgroundColor(int* Red, int* Green, int* Blue, int* Alpha)
{
	if (Red) *Red = g_BackgroundRed;
	if (Green) *Green = g_BackgroundGreen;
	if (Blue) *Blue = g_BackgroundBlue;
	if (Alpha) *Alpha = g_BackgroundAlpha;
}

bool DrawSetting_GetDrawArea(RECT* Rect)
{
	if (g_DrawAreaIsFull) return false;
	if (Rect) *Rect = g_DrawArea;
	return true;
}

void DrawSetting_ResetDrawArea()
{
	g_DrawAreaIsFull = true;
}

void DrawSetting_GetBright(int* Red, int* Green, int* Blue)
{
	if (Red) *Red = g_BrightRed;
	if (Green) *Green = g_BrightGreen;
	if (Blue) *Blue = g_BrightBlue;
}

int DrawSetting_GetDrawMode()
{
	return g_DrawMode;
}

// ------------------------------------------------------------------------------------------------
// ブレンド画像( 描く画像と、ブレンド画像を合成する )
// ------------------------------------------------------------------------------------------------
int SetBlendGraphParam(int BlendGraph, int BlendType, ...)
{
	if (BlendType < 0 || BlendType >= DX_BLENDGRAPHTYPE_NUM) return -1;

	// 0 以下は、解除( 本家と同じ )
	if (BlendGraph <= 0)
	{
		g_BlendGraph.Handle = -1;
		return 0;
	}
	if (GraphicImage_Find(BlendGraph) == nullptr) return -1;

	va_list ap;
	va_start(ap, BlendType);
	int param0 = 0, param1 = 0;
	if (BlendType == DX_BLENDGRAPHTYPE_NORMAL)
	{
		param0 = ClampInt(va_arg(ap, int), 0, 255);
	}
	else if (BlendType == DX_BLENDGRAPHTYPE_WIPE)
	{
		param0 = ClampInt(va_arg(ap, int), 0, 255);
		param1 = ClampInt(va_arg(ap, int), 0, 255);
	}
	va_end(ap);

	g_BlendGraph.Handle = BlendGraph;
	g_BlendGraph.Type = BlendType;
	g_BlendGraph.Param0 = param0;
	g_BlendGraph.Param1 = param1;
	return 0;
}

int SetBlendGraph(int BlendGraph, int BorderParam, int BorderRange)
{
	return SetBlendGraphParam(BlendGraph, DX_BLENDGRAPHTYPE_WIPE, BorderParam, BorderRange);
}

int SetBlendGraphPosition(int x, int y)
{
	g_BlendGraph.X = x;
	g_BlendGraph.Y = y;
	return 0;
}

int SetBlendGraphPositionMode(int BlendGraphPositionMode)
{
	if (BlendGraphPositionMode < 0 || BlendGraphPositionMode >= DX_BLENDGRAPH_POSMODE_NUM) return -1;
	g_BlendGraph.PosMode = BlendGraphPositionMode;
	return 0;
}

bool DrawSetting_GetBlendGraph(BlendGraphSetting* Setting)
{
	// 設定したあとに、ブレンド画像が削除されていたら、なしとして扱う
	if (g_BlendGraph.Handle < 0 || GraphicImage_Find(g_BlendGraph.Handle) == nullptr) return false;
	*Setting = g_BlendGraph;
	return true;
}

void DrawSetting_GetBlendGraphRaw(BlendGraphSetting* Setting) { *Setting = g_BlendGraph; }
void DrawSetting_SetBlendGraphRaw(const BlendGraphSetting& Setting) { g_BlendGraph = Setting; }
