// 3D 全体の共通の土台( 3D で共有する変数の定義。宣言は 3d_internal.h )

#include "../draw_setting/draw_setting.h"
#include "3d.h"
#include "3d_internal.h"

// 3D の Zバッファの設定( 値は、渡されたまま持つ。3d_internal.h に extern がある )
int g_ZEnable3D = FALSE, g_ZWrite3D = FALSE, g_ZCmpType3D = DX_CMP_LESSEQUAL, g_ZBias3D = 0;

// SetUseBackCulling の値
int g_CullMode = DX_CULLING_NONE;

// テクスチャ座標変換の値( 初期値は、変換なし )
int g_TextureAddressTransformUse = FALSE;
MATRIX g_TextureAddressTransformMatrix =
{
	{
		{ 1.0f, 0.0f, 0.0f, 0.0f },
		{ 0.0f, 1.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 1.0f, 0.0f },
		{ 0.0f, 0.0f, 0.0f, 1.0f }
	}
};

// SetUseLarge3DPositionSupport の値( 3D の図形とモデルの描画で使う。描画は未実装 )
int g_Large3DPositionSupport = FALSE;
