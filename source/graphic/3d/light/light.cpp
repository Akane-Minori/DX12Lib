// ライトの設定( ハンドルの管理、デフォルトライト、マテリアル )

#include "light.h"
#include "light_internal.h"
#include "../../../system/handle/handle.h"
#include "../../../system/handle/handle_internal.h"

#include <cmath>
#include <windows.h>

LightSetting g_Light = { -1 };

namespace
{
	// 同時に持てるライトハンドルの最大数
	const int LIGHT_MAX_NUM = 4096;

	struct LightData
	{
		HandleInfo Info;
		int LightType;
		int EnableFlag;
		COLOR_F Diffuse, Specular, Ambient;
		VECTOR Position, Direction;
		float Range, Falloff, Attenuation0, Attenuation1, Attenuation2, Theta, Phi;
	};

	HandleTable* LightTable()
	{
		return HandleManager_GetTable(DX_HANDLETYPE_LIGHT);
	}

	LightData* FindLight(int LHandle)
	{
		return reinterpret_cast<LightData*>(HandleTable_Find(LightTable(), LHandle));
	}

	// 本家の Graphics_Light_AddHandle と同じ初期値
	int AddLight()
	{
		const int LHandle = HandleTable_Add(LightTable(), FALSE, -1);
		LightData* pLH = FindLight(LHandle);
		if (pLH == nullptr) return -1;

		pLH->Ambient = { 0.33f, 0.33f, 0.33f, 0.33f };
		pLH->Diffuse = { 1.0f, 1.0f, 1.0f, 1.0f };
		pLH->Specular = { 1.0f, 1.0f, 1.0f, 1.0f };
		pLH->Attenuation0 = 0.1f;
		pLH->Falloff = 1.0f;
		pLH->Theta = 2.0f;
		pLH->Phi = 2.0f;
		pLH->Range = 2000.0f;
		pLH->EnableFlag = TRUE;
		return LHandle;
	}

	VECTOR NormalizeDirection(VECTOR Direction)
	{
		const float Length = sqrtf(Direction.x * Direction.x + Direction.y * Direction.y + Direction.z * Direction.z);
		Direction.x /= Length;
		Direction.y /= Length;
		Direction.z /= Length;
		return Direction;
	}

	void SetRangeAtten(LightData* pLH, float Range, float Atten0, float Atten1, float Atten2)
	{
		pLH->Range = Range;
		pLH->Attenuation0 = Atten0;
		pLH->Attenuation1 = Atten1;
		pLH->Attenuation2 = Atten2;
	}

	// 全削除のとき、デフォルトライトは残す
	int IsDefaultLight(HandleInfo* Info)
	{
		return Info->Handle == g_Light.DefaultHandle;
	}
}

int Light_Initialize()
{
	if (HandleTable_Initialize(LightTable(), DX_HANDLETYPE_LIGHT, sizeof(LightData), LIGHT_MAX_NUM,
		nullptr, nullptr, nullptr, "Light") == -1) return -1;

	g_Light = {};
	g_Light.Material.Diffuse = { 0.8f, 0.8f, 0.8f, 1.0f };
	g_Light.Material.Specular = { 0.8f, 0.8f, 0.8f, 0.0f };
	g_Light.Material.Power = 20.0f;

	const VECTOR Dir = { 1.0f, -1.0f, 1.0f };
	g_Light.DefaultHandle = CreateDirLightHandle(Dir);
	return g_Light.DefaultHandle == -1 ? -1 : 0;
}

void Light_Terminate()
{
	HandleTable_Terminate(LightTable());
	g_Light.DefaultHandle = -1;
}

// 設定( 描画への反映は、ライティングありの描画を作るときに入れる )
int SetUseLighting(int Flag)
{
	g_Light.ProcessDisable = Flag ? FALSE : TRUE;
	return 0;
}

int SetMaterialUseVertDifColor(int UseFlag)
{
	g_Light.MaterialNotUseVertexDiffuseColor = UseFlag ? FALSE : TRUE;
	return 0;
}

int SetMaterialUseVertSpcColor(int UseFlag)
{
	g_Light.MaterialNotUseVertexSpecularColor = UseFlag ? FALSE : TRUE;
	return 0;
}

int SetUseSpecular(int UseFlag)
{
	g_Light.NotUseSpecular = UseFlag ? FALSE : TRUE;
	return 0;
}

int SetUseLightAngleAttenuation(int UseFlag)
{
	g_Light.NoLightAngleAttenuation = UseFlag ? FALSE : TRUE;
	return 0;
}

int SetUseHalfLambertLighting(int UseFlag)
{
	g_Light.UseHalfLambert = UseFlag ? TRUE : FALSE;
	return 0;
}

int SetMaterialParam(MATERIALPARAM Material)
{
	g_Light.Material = Material;
	return 0;
}

int SetGlobalAmbientLight(COLOR_F Color)
{
	if (Color.r < 0.0f) Color.r = 0.0f;
	else if (Color.r > 1.0f) Color.r = 1.0f;
	if (Color.g < 0.0f) Color.g = 0.0f;
	else if (Color.g > 1.0f) Color.g = 1.0f;
	if (Color.b < 0.0f) Color.b = 0.0f;
	else if (Color.b > 1.0f) Color.b = 1.0f;
	g_Light.GlobalAmbient = Color;
	return 0;
}

// デフォルトライトのタイプの変更
int ChangeLightTypeDir(VECTOR Direction)
{
	LightData* pLH = FindLight(g_Light.DefaultHandle);
	if (pLH == nullptr) return -1;
	pLH->LightType = DX_LIGHTTYPE_DIRECTIONAL;
	pLH->Direction = NormalizeDirection(Direction);
	return 0;
}

// 向きは正規化しない( 本家と同じ )
int ChangeLightTypeSpot(VECTOR Position, VECTOR Direction, float OutAngle, float InAngle, float Range, float Atten0, float Atten1, float Atten2)
{
	LightData* pLH = FindLight(g_Light.DefaultHandle);
	if (pLH == nullptr) return -1;
	pLH->LightType = DX_LIGHTTYPE_SPOT;
	pLH->Position = Position;
	pLH->Direction = Direction;
	pLH->Phi = OutAngle;
	pLH->Theta = InAngle;
	pLH->Falloff = 1.0f;
	SetRangeAtten(pLH, Range, Atten0, Atten1, Atten2);
	return 0;
}

int ChangeLightTypePoint(VECTOR Position, float Range, float Atten0, float Atten1, float Atten2)
{
	LightData* pLH = FindLight(g_Light.DefaultHandle);
	if (pLH == nullptr) return -1;
	pLH->LightType = DX_LIGHTTYPE_POINT;
	pLH->Position = Position;
	SetRangeAtten(pLH, Range, Atten0, Atten1, Atten2);
	return 0;
}

// ハンドルの作成と削除
int CreateDirLightHandle(VECTOR Direction)
{
	const int LHandle = AddLight();
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	pLH->LightType = DX_LIGHTTYPE_DIRECTIONAL;
	pLH->Direction = NormalizeDirection(Direction);
	return LHandle;
}

int CreateSpotLightHandle(VECTOR Position, VECTOR Direction, float OutAngle, float InAngle, float Range, float Atten0, float Atten1, float Atten2)
{
	const int LHandle = AddLight();
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	pLH->LightType = DX_LIGHTTYPE_SPOT;
	pLH->Position = Position;
	pLH->Direction = Direction;
	pLH->Phi = OutAngle;
	pLH->Theta = InAngle;
	pLH->Falloff = 1.0f;
	SetRangeAtten(pLH, Range, Atten0, Atten1, Atten2);
	return LHandle;
}

int CreatePointLightHandle(VECTOR Position, float Range, float Atten0, float Atten1, float Atten2)
{
	const int LHandle = AddLight();
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	pLH->LightType = DX_LIGHTTYPE_POINT;
	pLH->Position = Position;
	SetRangeAtten(pLH, Range, Atten0, Atten1, Atten2);
	return LHandle;
}

int DeleteLightHandle(int LHandle)
{
	if (FindLight(LHandle) == nullptr) return -1;
	return HandleTable_Sub(LightTable(), LHandle, FALSE, FALSE);
}

// デフォルトライトは残す
int DeleteLightHandleAll(void)
{
	HandleTable_SubAll(LightTable(), IsDefaultLight);
	return 0;
}

// ハンドルの設定
int SetLightTypeHandle(int LHandle, int LightType)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	if (LightType != DX_LIGHTTYPE_DIRECTIONAL && LightType != DX_LIGHTTYPE_SPOT && LightType != DX_LIGHTTYPE_POINT) return -1;
	pLH->LightType = LightType;
	return 0;
}

int SetLightEnable(int EnableFlag)
{
	return SetLightEnableHandle(g_Light.DefaultHandle, EnableFlag);
}

int SetLightEnableHandle(int LHandle, int EnableFlag)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	pLH->EnableFlag = EnableFlag;
	return 0;
}

int SetLightDifColor(COLOR_F Color)
{
	return SetLightDifColorHandle(g_Light.DefaultHandle, Color);
}

int SetLightDifColorHandle(int LHandle, COLOR_F Color)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	Color.a = 0.0f;
	pLH->Diffuse = Color;
	return 0;
}

int SetLightSpcColor(COLOR_F Color)
{
	return SetLightSpcColorHandle(g_Light.DefaultHandle, Color);
}

int SetLightSpcColorHandle(int LHandle, COLOR_F Color)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	Color.a = 0.0f;
	pLH->Specular = Color;
	return 0;
}

int SetLightAmbColor(COLOR_F Color)
{
	return SetLightAmbColorHandle(g_Light.DefaultHandle, Color);
}

int SetLightAmbColorHandle(int LHandle, COLOR_F Color)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	Color.a = 0.0f;
	pLH->Ambient = Color;
	return 0;
}

int SetLightDirection(VECTOR Direction)
{
	return SetLightDirectionHandle(g_Light.DefaultHandle, Direction);
}

int SetLightDirectionHandle(int LHandle, VECTOR Direction)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	pLH->Direction = NormalizeDirection(Direction);
	return 0;
}

int SetLightPosition(VECTOR Position)
{
	return SetLightPositionHandle(g_Light.DefaultHandle, Position);
}

int SetLightPositionHandle(int LHandle, VECTOR Position)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	pLH->Position = Position;
	return 0;
}

int SetLightRangeAtten(float Range, float Atten0, float Atten1, float Atten2)
{
	return SetLightRangeAttenHandle(g_Light.DefaultHandle, Range, Atten0, Atten1, Atten2);
}

int SetLightRangeAttenHandle(int LHandle, float Range, float Atten0, float Atten1, float Atten2)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	SetRangeAtten(pLH, Range, Atten0, Atten1, Atten2);
	return 0;
}

int SetLightAngle(float OutAngle, float InAngle)
{
	return SetLightAngleHandle(g_Light.DefaultHandle, OutAngle, InAngle);
}

int SetLightAngleHandle(int LHandle, float OutAngle, float InAngle)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	pLH->Phi = OutAngle;
	pLH->Theta = InAngle;
	pLH->Falloff = 1.0f;
	return 0;
}

int GetLightType(void)
{
	return GetLightTypeHandle(g_Light.DefaultHandle);
}

// ハンドルの取得
int GetLightTypeHandle(int LHandle)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	return pLH->LightType;
}

int GetLightEnable(void)
{
	return GetLightEnableHandle(g_Light.DefaultHandle);
}

int GetLightEnableHandle(int LHandle)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	return pLH->EnableFlag;
}

COLOR_F GetLightDifColor(void)
{
	return GetLightDifColorHandle(g_Light.DefaultHandle);
}

COLOR_F GetLightDifColorHandle(int LHandle)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return COLOR_F{ -1.0f, -1.0f, -1.0f, -1.0f };
	return pLH->Diffuse;
}

COLOR_F GetLightSpcColor(void)
{
	return GetLightSpcColorHandle(g_Light.DefaultHandle);
}

COLOR_F GetLightSpcColorHandle(int LHandle)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return COLOR_F{ -1.0f, -1.0f, -1.0f, -1.0f };
	return pLH->Specular;
}

COLOR_F GetLightAmbColor(void)
{
	return GetLightAmbColorHandle(g_Light.DefaultHandle);
}

COLOR_F GetLightAmbColorHandle(int LHandle)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return COLOR_F{ -1.0f, -1.0f, -1.0f, -1.0f };
	return pLH->Ambient;
}

VECTOR GetLightDirection(void)
{
	return GetLightDirectionHandle(g_Light.DefaultHandle);
}

VECTOR GetLightDirectionHandle(int LHandle)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return VECTOR{ -1.0f, -1.0f, -1.0f };
	return pLH->Direction;
}

VECTOR GetLightPosition(void)
{
	return GetLightPositionHandle(g_Light.DefaultHandle);
}

VECTOR GetLightPositionHandle(int LHandle)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return VECTOR{ -1.0f, -1.0f, -1.0f };
	return pLH->Position;
}

int GetLightRangeAtten(float* Range, float* Atten0, float* Atten1, float* Atten2)
{
	return GetLightRangeAttenHandle(g_Light.DefaultHandle, Range, Atten0, Atten1, Atten2);
}

int GetLightRangeAttenHandle(int LHandle, float* Range, float* Atten0, float* Atten1, float* Atten2)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	if (Range) *Range = pLH->Range;
	if (Atten0) *Atten0 = pLH->Attenuation0;
	if (Atten1) *Atten1 = pLH->Attenuation1;
	if (Atten2) *Atten2 = pLH->Attenuation2;
	return 0;
}

int GetLightAngle(float* OutAngle, float* InAngle)
{
	return GetLightAngleHandle(g_Light.DefaultHandle, OutAngle, InAngle);
}

int GetLightAngleHandle(int LHandle, float* OutAngle, float* InAngle)
{
	LightData* pLH = FindLight(LHandle);
	if (pLH == nullptr) return -1;
	if (OutAngle) *OutAngle = pLH->Phi;
	if (InAngle) *InAngle = pLH->Theta;
	return 0;
}

int Light_BuildShaderParam(LightShaderParam* Out, const MATRIX& View)
{
	HandleTable* table = LightTable();
	if (table->Num == 0) return 0;

	// 行ベクトルを掛ける( w = 0 なら回転と拡大だけ )
	auto transform = [&View](VECTOR v, float w, float* out)
	{
		for (int c = 0; c < 3; c++) out[c] = v.x * View.m[0][c] + v.y * View.m[1][c] + v.z * View.m[2][c] + w * View.m[3][c];
	};

	int num = 0;
	for (int type = DX_LIGHTTYPE_DIRECTIONAL; type >= DX_LIGHTTYPE_POINT; type--)
	{
		// 添字の順に調べるので、テーブルを直接読む
		for (int i = table->AreaMin; i <= table->AreaMax && num < LIGHT_SHADER_NUM; i++)
		{
			const LightData* light = reinterpret_cast<const LightData*>(table->Handle[i]);
			if (light == nullptr || light->EnableFlag == FALSE || light->LightType != type) continue;

			LightShaderParam& p = Out[num++];
			transform(light->Position, 1.0f, p.Position);
			transform(light->Direction, 0.0f, p.Direction);
			p.RangePow2 = light->Range * light->Range;
			p.FallOff = light->Falloff;

			const float thetaCos = cosf(light->Theta / 2.0f);
			const float phiCos = cosf(light->Phi / 2.0f);
			p.SpotParam0 = phiCos;
			p.SpotParam1 = fabsf(thetaCos - phiCos) < 0.0000001f ? 100000.0f : 1.0f / (thetaCos - phiCos);

			p.Diffuse[0] = light->Diffuse.r; p.Diffuse[1] = light->Diffuse.g; p.Diffuse[2] = light->Diffuse.b;
			p.Specular[0] = light->Specular.r; p.Specular[1] = light->Specular.g; p.Specular[2] = light->Specular.b;
			const COLOR_F& amb = g_Light.Material.Ambient;
			p.Ambient[0] = light->Ambient.r * amb.r; p.Ambient[1] = light->Ambient.g * amb.g;
			p.Ambient[2] = light->Ambient.b * amb.b; p.Ambient[3] = light->Ambient.a * amb.a;
			p.Attenuation[0] = light->Attenuation0; p.Attenuation[1] = light->Attenuation1; p.Attenuation[2] = light->Attenuation2;
			p.Type = type;
		}
	}
	return num;
}
