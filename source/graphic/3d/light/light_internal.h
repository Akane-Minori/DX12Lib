#pragma once

#include "light.h"

// ライト全体の設定( 初期値は本家と同じ )
struct LightSetting
{
	int DefaultHandle;
	int ProcessDisable;
	int MaterialNotUseVertexDiffuseColor;
	int MaterialNotUseVertexSpecularColor;
	int NotUseSpecular;
	int NoLightAngleAttenuation;
	int UseHalfLambert;
	MATERIALPARAM Material;
	COLOR_F GlobalAmbient;
};

extern LightSetting g_Light;

// シェーダーに渡すライト 1 個分( polygon_3d.hlsl の LightParam と同じ並び。値はビュー空間 )
struct LightShaderParam
{
	float Position[3]; float RangePow2;
	float Direction[3]; float FallOff;
	float Diffuse[3]; float SpotParam0;
	float Specular[3]; float SpotParam1;
	float Ambient[4];
	float Attenuation[3]; int Type;
};

// 頂点ライティングで使うライトの最大数
const int LIGHT_SHADER_NUM = 3;

// 有効なライトを、本家と同じ順( ディレクショナル、スポット、ポイント )で詰めて、個数を返す
int Light_BuildShaderParam(LightShaderParam* Out, const MATRIX& View);

// 設定を初期値にして、デフォルトライトを作る( DX12Lib_Init から呼ぶ )
int Light_Initialize();

// 全てのライトを削除する( DX12Lib_End から呼ぶ )
void Light_Terminate();
