#include "draw_setting.h"
// シグネチャの整合性チェックのため
#include "draw_setting_internal.h"
#include "../3d/3d.h"
#include "../3d/3d_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen.h"
#include "../screen/screen_internal.h"
#include "../image/image_internal.h"
#include <cstdarg>

static int g_BlendMode = DX_BLENDMODE_NOBLEND;
static int g_BlendParam = 0;
// カスタムブレンドの設定( SetDrawCustomBlendMode が設定する )
static int g_CustomBlendEnable = 0, g_CustomBlendRGBSrc = 0, g_CustomBlendRGBDest = 0, g_CustomBlendRGBOp = 0;
static int g_CustomBlendASrc = 0, g_CustomBlendADest = 0, g_CustomBlendAOp = 0;
// SetDrawAlphaTest の TestMode( -1：テストしない )
static int g_AlphaTestMode = -1;
// SetDrawAlphaTest の TestParam( 0〜255 )
static int g_AlphaTestParam = 0;
// SetIgnoreDrawGraphColor の値( 0 以外：画像の RGB を無視する )
static int g_IgnoreGraphColor = FALSE;

// 2D の Zバッファの設定( 3D は別に持つ。定義は graphic/3d/polygon/polygon.cpp。値は、渡されたまま持つ )
// ( 設定する関数は、このファイルと graphic/3d/polygon/polygon.cpp にある。draw_setting_internal.h に extern がある )
int g_ZEnable2D = FALSE, g_ZWrite2D = FALSE, g_ZCmpType2D = DX_CMP_LESSEQUAL, g_ZBias2D = 0;
static float g_DrawZ = 0.2f;
int g_ReversedZ = FALSE;

// 明るさ( 既定は 255 )
static int g_BrightRed = 255;
static int g_BrightGreen = 255;
static int g_BrightBlue = 255;

// 描画モード( 既定は NEAREST )
static int g_DrawMode = DX_DRAWMODE_NEAREST;
// 画像描画に渡す形( 明るさ RGB は 0〜1、最後は描画モード )。SetDrawBright と SetDrawMode で作り直す
static float g_ImageColor[4] = { 1.0f, 1.0f, 1.0f, (float)DX_DRAWMODE_NEAREST };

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
	// 本家と同じ：モードの範囲は確かめない。BlendParam は 0〜255 に丸める
	g_BlendMode = BlendMode;
	g_BlendParam = ClampInt(BlendParam, 0, 255);
	return 0;
}

int SetDrawCustomBlendMode(int BlendEnable, int SrcBlendRGB, int DestBlendRGB, int BlendOpRGB, int SrcBlendA, int DestBlendA, int BlendOpA, int BlendParam)
{
	// 本家と同じ：モードの範囲は確かめずに保存する( 範囲外の値は、描くときに既定値になる )
	g_BlendMode = DX_BLENDMODE_CUSTOM;
	g_CustomBlendEnable = BlendEnable;
	g_CustomBlendRGBSrc = SrcBlendRGB;
	g_CustomBlendRGBDest = DestBlendRGB;
	g_CustomBlendRGBOp = BlendOpRGB;
	g_CustomBlendASrc = SrcBlendA;
	g_CustomBlendADest = DestBlendA;
	g_CustomBlendAOp = BlendOpA;
	g_BlendParam = ClampInt(BlendParam, 0, 255);
	return 0;
}

int GetDrawCustomBlendMode(int* BlendEnable, int* SrcBlendRGB, int* DestBlendRGB, int* BlendOpRGB, int* SrcBlendA, int* DestBlendA, int* BlendOpA, int* BlendParam)
{
	if (BlendEnable) *BlendEnable = g_CustomBlendEnable;
	if (SrcBlendRGB) *SrcBlendRGB = g_CustomBlendRGBSrc;
	if (DestBlendRGB) *DestBlendRGB = g_CustomBlendRGBDest;
	if (BlendOpRGB) *BlendOpRGB = g_CustomBlendRGBOp;
	if (SrcBlendA) *SrcBlendA = g_CustomBlendASrc;
	if (DestBlendA) *DestBlendA = g_CustomBlendADest;
	if (BlendOpA) *BlendOpA = g_CustomBlendAOp;
	if (BlendParam) *BlendParam = g_BlendParam;
	return 0;
}

// 描画時のアルファテストを設定する( 本家と同じ：前と同じ値なら何もしない。モードは確かめずに保存、TestParam は 0〜255 に丸める )
int SetDrawAlphaTest(int TestMode, int TestParam)
{
	if (g_AlphaTestMode == TestMode && g_AlphaTestParam == TestParam) return 0;
	g_AlphaTestMode = TestMode;
	g_AlphaTestParam = ClampInt(TestParam, 0, 255);
	return 0;
}

// 描画時のアルファテストの設定を取得する( NULL の引数は飛ばす )
int GetDrawAlphaTest(int* TestMode, int* TestParam)
{
	if (TestMode != nullptr) *TestMode = g_AlphaTestMode;
	if (TestParam != nullptr) *TestParam = g_AlphaTestParam;
	return 0;
}

// 描画する画像の RGB 成分を無視するかどうかを設定する( 本家と同じ：前と同じ値なら何もしない。値は渡されたまま持つ )
// 溜まっている描画は、バッチの区切り( DrawSetting_GetTextureKey )で、変える前の設定のまま出る
int SetIgnoreDrawGraphColor(int EnableFlag)
{
	g_IgnoreGraphColor = EnableFlag;
	return 0;
}

// 描画する画像の RGB 成分を無視するかどうかを取得する
int GetIgnoreDrawGraphColor(void)
{
	return g_IgnoreGraphColor;
}

// 2D描画のZ値( 本家と同じ：確かめずに保存する )
int SetDrawZ(float Z)
{
	// 本家と同じ：確かめずに保存する。変えるときは、溜めている描画を、今の Z 値のまま先に出す
	if (g_DrawZ != Z)
	{
		FlushCurrentBatch();
		g_DrawZ = Z;
	}
	return 0;
}

void DrawSetting_GetZBuffer(DrawSettingZBuffer* Setting)
{
	Setting->Enable2D = g_ZEnable2D;  Setting->Write2D = g_ZWrite2D;
	Setting->CmpType2D = g_ZCmpType2D; Setting->Bias2D = g_ZBias2D;
	Setting->Enable3D = g_ZEnable3D;  Setting->Write3D = g_ZWrite3D;
	Setting->CmpType3D = g_ZCmpType3D; Setting->Bias3D = g_ZBias3D;
	Setting->DrawZ = g_DrawZ;
	Setting->ReversedZ = g_ReversedZ;
}

// ------------------------------------------------------------------------------------------------
// ToZBuffer 系関数の前後の設定切り替え
// ------------------------------------------------------------------------------------------------
static struct
{
	float DrawZ;
	int BlendMode, BlendParam;
	int AlphaTestMode, AlphaTestParam;
	int ZCmpType2D, ZWrite2D;
	int ZCmpType3D, ZWrite3D;
} g_ZBufferDrawSaved;

void DrawSetting_ZBufferDrawBegin(int WriteZMode)
{
	// 本家と同じ：保存するのは、DrawZ、ブレンド、アルファテスト、Z書き込み、比較( 2D と 3D )。
	// 「Zバッファの有効」は触らない( 有効が FALSE なら、書き込まれない )
	g_ZBufferDrawSaved.DrawZ = g_DrawZ;
	g_ZBufferDrawSaved.BlendMode = g_BlendMode;
	g_ZBufferDrawSaved.BlendParam = g_BlendParam;
	g_ZBufferDrawSaved.AlphaTestMode = g_AlphaTestMode;
	g_ZBufferDrawSaved.AlphaTestParam = g_AlphaTestParam;
	g_ZBufferDrawSaved.ZWrite2D = g_ZWrite2D;
	g_ZBufferDrawSaved.ZWrite3D = g_ZWrite3D;
	g_ZBufferDrawSaved.ZCmpType2D = g_ZCmpType2D;
	g_ZBufferDrawSaved.ZCmpType3D = g_ZCmpType3D;

	SetDrawZ(WriteZMode == DX_ZWRITE_MASK ? 0.0f : 0.9f);
	SetDrawBlendMode(DX_BLENDMODE_DESTCOLOR, 255);
	SetDrawAlphaTest(DX_CMP_GREATER, 0);
	SetWriteZBufferFlag(TRUE);
	SetZBufferCmpType(DX_CMP_ALWAYS);
}

void DrawSetting_ZBufferDrawEnd()
{
	SetZBufferCmpType(g_ZBufferDrawSaved.ZCmpType2D);
	SetWriteZBufferFlag(g_ZBufferDrawSaved.ZWrite2D);
	SetDrawAlphaTest(g_ZBufferDrawSaved.AlphaTestMode, g_ZBufferDrawSaved.AlphaTestParam);
	SetDrawBlendMode(g_ZBufferDrawSaved.BlendMode, g_ZBufferDrawSaved.BlendParam);
	SetDrawZ(g_ZBufferDrawSaved.DrawZ);

	SetZBufferCmpType3D(g_ZBufferDrawSaved.ZCmpType3D);
	SetWriteZBuffer3D(g_ZBufferDrawSaved.ZWrite3D);
}

// 2D描画のZバッファの状態を、1 つの値にまとめる( 0：使わない )
// 本家と同じ：有効が FALSE なら、書き込みも比較もしない( 書き込みが TRUE でも、書かない )
// bit0：有効、bit1：書き込み、bit2〜5：比較モード、bit8〜39：バイアス
unsigned long long DrawSetting_GetZKey2D()
{
	if (!g_ZEnable2D) return 0;
	return 1ULL | (g_ZWrite2D ? 2ULL : 0ULL) | ((unsigned long long)(g_ZCmpType2D & 15) << 2) | ((unsigned long long)(unsigned int)g_ZBias2D << 8);
}

void DrawSetting_DecodeZKey(unsigned long long Key, bool* Write, int* CmpType, int* Bias)
{
	*Write = (Key & 2ULL) != 0;
	const int cmp = (int)((Key >> 2) & 15ULL);
	// 範囲外は、LESSEQUAL とみなす
	*CmpType = (cmp >= 1 && cmp <= 8) ? cmp : DX_CMP_LESSEQUAL;
	*Bias = (int)(unsigned int)((Key >> 8) & 0xFFFFFFFFULL);
}

bool DrawSetting_UseZBuffer()
{
	return g_ZEnable2D || g_ZWrite2D || g_ZEnable3D || g_ZWrite3D;
}

// ------------------------------------------------------------------------------------------------
// 描画する画像や図形の明るさを設定する
// ------------------------------------------------------------------------------------------------
int SetDrawBright(int RedBright, int GreenBright, int BlueBright)
{
	g_BrightRed = ClampInt(RedBright, 0, 255);
	g_BrightGreen = ClampInt(GreenBright, 0, 255);
	g_BrightBlue = ClampInt(BlueBright, 0, 255);
	g_ImageColor[0] = g_BrightRed / 255.0f;
	g_ImageColor[1] = g_BrightGreen / 255.0f;
	g_ImageColor[2] = g_BrightBlue / 255.0f;
	return 0;
}

// 描画ブレンドモード、描画輝度、描画モード、背景色を得る( 出力先が nullptr の項目は飛ばす )
int GetDrawBlendMode(int* BlendMode, int* BlendParam)
{
	if (BlendMode) *BlendMode = g_BlendMode;
	if (BlendParam) *BlendParam = g_BlendParam;
	return 0;
}

int GetDrawBright(int* Red, int* Green, int* Blue)
{
	DrawSetting_GetBright(Red, Green, Blue);
	return 0;
}

int GetDrawMode(void)
{
	return g_DrawMode;
}

int GetBackgroundColor(int* Red, int* Green, int* Blue, int* Alpha)
{
	DrawSetting_GetBackgroundColor(Red, Green, Blue, Alpha);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像を描くときの補間方法を設定する
// ------------------------------------------------------------------------------------------------
int SetDrawMode(int DrawMode)
{
	if (DrawMode != DX_DRAWMODE_NEAREST && DrawMode != DX_DRAWMODE_BILINEAR && DrawMode != DX_DRAWMODE_ANISOTROPIC) return -1;
	g_DrawMode = DrawMode;
	g_ImageColor[3] = (float)DrawMode;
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

// 実際に使うブレンドの種類を決める( 本家の描画準備と同じ：SUB は SUB1 に置き換え、NOBLEND は、描く元にαがあるときだけ ALPHA にする。
// それ以外のモードは、本家の表の番号のまま使う。範囲外の値はブレンドしない )
static int GetRequestedBlend(bool SrcHasAlpha)
{
	const int mode = g_BlendMode;
	if (mode == DX_BLENDMODE_CUSTOM)
	{
		return Graphic_RegisterCustomBlend(g_CustomBlendEnable, g_CustomBlendRGBSrc, g_CustomBlendRGBDest, g_CustomBlendRGBOp,
			g_CustomBlendASrc, g_CustomBlendADest, g_CustomBlendAOp);
	}
	if (mode == DX_BLENDMODE_NOBLEND)
	{
		if (SrcHasAlpha) return RenderBlend_Alpha;
		// 描画先にαがあるときは、SRCCOLOR にする( 裏画面は対象外 )
		if (g_DrawScreen != DX_SCREEN_BACK)
		{
			const GraphicHandleData* pScreen = GraphicImage_Find(g_DrawScreen);
			if (pScreen != nullptr && pScreen->ScreenHasAlpha) return DX_BLENDMODE_SRCCOLOR;
		}
		return RenderBlend_None;
	}
	if (mode == DX_BLENDMODE_SUB) return RenderBlend_Sub;
	if (mode >= 0 && mode < RenderBlend_Count) return mode;
	return RenderBlend_None;
}

int DrawSetting_GetRenderBlend(bool SrcHasAlpha)
{
	return Graphic_ResolveBlend(GetRequestedBlend(SrcHasAlpha));
}

// 頂点のα値( 0〜1 )。本家の GetDiffuseColor と同じ：NOBLEND 以外は BlendParam、NOBLEND は 1
float DrawSetting_GetBlendAlpha()
{
	return g_BlendMode != DX_BLENDMODE_NOBLEND ? g_BlendParam / 255.0f : 1.0f;
}

// アルファテストの状態( バッチの区切りと、シェーダーへの受け渡しに使う )。0：テストしない、それ以外：( モード << 8 ) | 値
// モードが DX_CMP_NEVER〜DX_CMP_ALWAYS の範囲外のときは、テストしない
int DrawSetting_GetAlphaTestKey()
{
	if (g_AlphaTestMode < DX_CMP_NEVER || g_AlphaTestMode > DX_CMP_ALWAYS) return 0;
	return (g_AlphaTestMode << 8) | g_AlphaTestParam;
}

// 画像・ポリゴンの描画用のキー( バッチの区切りと、シェーダーへの受け渡しに使う )
// アルファテストのキーに、「画像の RGB を無視する」を、16 ビット目( シェーダーでは、モードの 8 ビット目 )として足したもの。
// SetDrawAlphaTest が無いときは、本家の描画準備と同じに、ブレンドが有効なモードで α が 0 の画素を描かないよう、「α > 0」のテストにする。
//   RenderBlend：DrawSetting_GetRenderBlend が決めた、実際に使うブレンド
//   BlendImage：通常か α のブレンド画像( SetBlendGraph )があるとき真。本家は、このとき「AlphaZeroNotDrawFlag」を見ずに、ブレンドが有効なら「α > 0」にする
int DrawSetting_GetTextureKey(int RenderBlend, bool BlendImage)
{
	int key = DrawSetting_GetAlphaTestKey();
	if (key == 0 && RenderBlend >= 0 && RenderBlend < RenderBlend_Count
		&& Graphic_MakeBlendDesc(RenderBlend).BlendEnable != FALSE
		&& (BlendImage || Graphic_GetBlendAlphaZeroNotDraw(RenderBlend)))
	{
		key = (DX_CMP_GREATER << 8) | 0;
	}
	return key | (g_IgnoreGraphColor != 0 ? (1 << 16) : 0);
}

// ------------------------------------------------------------------------------------------------
// 描画可能領域を取得する、描画先全体にする
// ------------------------------------------------------------------------------------------------
int GetDrawArea(RECT* Rect)
{
	if (g_DrawAreaIsFull)
	{
		int sizeX = 0, sizeY = 0;
		GetDrawScreenSize(&sizeX, &sizeY);
		Rect->left = 0;
		Rect->top = 0;
		Rect->right = sizeX;
		Rect->bottom = sizeY;
	}
	else
	{
		*Rect = g_DrawArea;
	}
	return 0;
}

int SetDrawAreaFull(void)
{
	int sizeX = 0, sizeY = 0;
	GetDrawScreenSize(&sizeX, &sizeY);
	return SetDrawArea(0, 0, sizeX, sizeY);
}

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

const float* DrawSetting_GetImageColor()
{
	return g_ImageColor;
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

// ------------------------------------------------------------------------------------------------
// Zバッファの設定( 本家と同じ：前と同じ値なら何もしない。変えるときは、溜まっている描画を先に出す。2D と 3D の両方に反映する )
// ------------------------------------------------------------------------------------------------
int SetUseZBufferFlag(int Flag)
{
	if (g_ZEnable2D == Flag && g_ZEnable3D == Flag) return 0;
	FlushCurrentBatch();
	g_ZEnable2D = Flag;
	g_ZEnable3D = Flag;
	return 0;
}

int SetWriteZBufferFlag(int Flag)
{
	if (g_ZWrite2D == Flag && g_ZWrite3D == Flag) return 0;
	FlushCurrentBatch();
	g_ZWrite2D = Flag;
	g_ZWrite3D = Flag;
	return 0;
}

int SetZBufferCmpType(int CmpType)
{
	if (g_ZCmpType2D == CmpType && g_ZCmpType3D == CmpType) return 0;
	FlushCurrentBatch();
	g_ZCmpType2D = CmpType;
	g_ZCmpType3D = CmpType;
	return 0;
}

int SetZBias(int Bias)
{
	if (g_ZBias2D == Bias && g_ZBias3D == Bias) return 0;
	FlushCurrentBatch();
	g_ZBias2D = Bias;
	g_ZBias3D = Bias;
	return 0;
}
