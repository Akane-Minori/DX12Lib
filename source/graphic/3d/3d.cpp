// 3D 用の関数( 本家の「３Ｄ関係関数」「プリミティブ描画」など、docs の 3D 側に載っているもの )
// Zバッファの設定、Zバッファの大きさ、同時描画画面数など。値を持つ変数は、3D の Zバッファの設定はこのファイル、2D の設定は draw_setting.cpp、ほかは screen_base.cpp にある

#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../graphic_internal.h"
#include "../image/image.h"
#include "../image/image_internal.h"
#include "../screen/screen.h"
#include "../screen/screen_internal.h"

// 3D の Zバッファの設定( 値は、渡されたまま持つ。draw_setting_internal.h に extern がある )
int g_ZEnable3D = FALSE, g_ZWrite3D = FALSE, g_ZCmpType3D = DX_CMP_LESSEQUAL, g_ZBias3D = 0;

// ------------------------------------------------------------------------------------------------
// Zバッファの設定( 本家と同じ：前と同じ値なら何もしない。変えるときは、溜まっている描画を先に出す )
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

int SetUseZBuffer3D(int Flag)
{
	if (g_ZEnable3D == Flag) return 0;
	FlushCurrentBatch();
	g_ZEnable3D = Flag;
	return 0;
}

int SetWriteZBuffer3D(int Flag)
{
	if (g_ZWrite3D == Flag) return 0;
	FlushCurrentBatch();
	g_ZWrite3D = Flag;
	return 0;
}

int SetZBufferCmpType3D(int CmpType)
{
	if (g_ZCmpType3D == CmpType) return 0;
	FlushCurrentBatch();
	g_ZCmpType3D = CmpType;
	return 0;
}

int SetZBias3D(int Bias)
{
	if (g_ZBias3D == Bias) return 0;
	FlushCurrentBatch();
	g_ZBias3D = Bias;
	return 0;
}

// リバースZ( 初期化前のみ有効 )。本家は、初期化のときに、比較モードの既定値を、この設定で決める
int SetUseReversedZ(int Flag)
{
	if (g_pDevice != nullptr) return -1;
	g_ReversedZ = Flag;
	g_ZCmpType2D = Flag ? DX_CMP_GREATEREQUAL : DX_CMP_LESSEQUAL;
	g_ZCmpType3D = g_ZCmpType2D;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 同時描画可能な画面数を取得する
// ------------------------------------------------------------------------------------------------
int GetMultiDrawScreenNum(void)
{
	// 現状は同時に1画面のみ描画可能(裏画面 or MakeScreenの画面のどちらか一方)
	return 1;
}

// ------------------------------------------------------------------------------------------------
// 描画先が使うZバッファの指定( 本家と同じ：指定した画像を保存するだけ。使うZバッファは、描画のときに決まる )
// ------------------------------------------------------------------------------------------------
int SetDrawZBuffer(int DrawScreen)
{
	// 初期化前
	if (!g_pDevice) return -1;

	// 溜まっている描画は、今までの指定で出す( 描画のときに、使うZバッファを決めるため )
	if (g_CmdListOpen) FlushCurrentBatch();

	// 無効なハンドルも、そのまま保存する( 本家と同じ。使うときに、無効なら裏画面のものになる )
	g_TargetZBuffer = DrawScreen;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画面用のZバッファのビット深度( 初期化前だけ有効 )
// ------------------------------------------------------------------------------------------------
int SetZBufferBitDepth(int BitDepth)
{
	// 初期化後は、何もしない( 本家と同じ )
	if (g_pDevice) return 0;

	if (BitDepth > 0)
	{
		if (BitDepth != 16 && BitDepth != 24 && BitDepth != 32) return -1;
		g_MainZBufferBitDepth = BitDepth;
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画面用のZバッファの大きさ( 本家の D3D11 は、何もしない )
// ------------------------------------------------------------------------------------------------
int SetZBufferSize(int ZBufferSizeX, int ZBufferSizeY)
{
	(void)ZBufferSizeX;
	(void)ZBufferSizeY;
	return 0;
}

int DrawPrimitive2D(const VERTEX2D* VertexArray, int VertexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	return PolyDraw2D(VertexArray, VertexNum, nullptr, false, 0, PrimitiveType, GrHandle, TransFlag);
}
