// 3D の描画の設定( Zバッファ、カリング、テクスチャ座標変換 )

#include "../../draw_setting/draw_setting.h"
#include "../../draw_setting/draw_setting_internal.h"
#include "../../screen/screen.h"
#include "../../graphic_internal.h"
#include "../../image/image_internal.h"
#include "../../screen/screen_internal.h"
#include "../../../system/math/math.h"
#include "polygon.h"
#include "../3d_internal.h"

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

// 大きな座標値の描画の崩れを抑える処理を使うか( 初期化前のみ有効。値は渡されたまま持つ )
// 本家の Windows は SetUseFPUPreserveFlag( TRUE ) も呼ぶが、その関数は未実装
int SetUseLarge3DPositionSupport(int UseFlag)
{
	if (g_pDevice != nullptr) return -1;
	g_Large3DPositionSupport = UseFlag;
	return 0;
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

// ------------------------------------------------------------------------------------------------
// ポリゴンカリング( 値は、描画を積むときに使う。違う値の描画は、別のバッチになる )
// ------------------------------------------------------------------------------------------------
int SetUseCullingFlag(int Flag)
{
	g_CullMode = Flag;
	return 0;
}

int SetUseBackCulling(int Flag)
{
	return SetUseCullingFlag(Flag);
}

int GetUseBackCulling(void)
{
	return g_CullMode;
}

// ------------------------------------------------------------------------------------------------
// テクスチャ座標変換( 値は、3D の描画で使う。2D の描画には使わない )
// ------------------------------------------------------------------------------------------------
int SetTextureAddressTransform(float TransU, float TransV, float ScaleU, float ScaleV, float RotCenterU, float RotCenterV, float Rotate)
{
	MATRIX Transform, Temp1, Temp2, Temp3;
	int UseFlag = FALSE;

	if (Rotate != 0.0f)
	{
		CreateTranslationMatrix(&Temp1, -RotCenterU, -RotCenterV, 0.0f);
		CreateRotationZMatrix(&Temp2, Rotate);
		CreateTranslationMatrix(&Temp3, RotCenterU, RotCenterV, 0.0f);
		CreateMultiplyMatrix(&Transform, &Temp1, &Temp2);
		CreateMultiplyMatrix(&Transform, &Transform, &Temp3);
		UseFlag = TRUE;
	}
	else
	{
		CreateIdentityMatrix(&Transform);
	}

	if (TransU != 0.0f || TransV != 0.0f)
	{
		CreateTranslationMatrix(&Temp1, TransU, TransV, 0.0f);
		CreateMultiplyMatrix(&Transform, &Transform, &Temp1);
		UseFlag = TRUE;
	}

	if (ScaleU != 1.0f || ScaleV != 1.0f)
	{
		CreateScalingMatrix(&Temp1, ScaleU, ScaleV, 1.0f);
		CreateMultiplyMatrix(&Transform, &Transform, &Temp1);
		UseFlag = TRUE;
	}

	// 元から使用しない場合は何もしない
	if (g_TextureAddressTransformUse == UseFlag && UseFlag == FALSE) return 0;

	g_TextureAddressTransformUse = UseFlag;
	g_TextureAddressTransformMatrix = Transform;
	return 0;
}

int SetTextureAddressTransformMatrix(MATRIX Matrix)
{
	g_TextureAddressTransformUse = TRUE;
	g_TextureAddressTransformMatrix = Matrix;
	return 0;
}

int ResetTextureAddressTransform(void)
{
	return SetTextureAddressTransform(0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f);
}
