#pragma once

#include "../../../system/types.h"

// ライティング計算に使うマテリアル
typedef struct tagMATERIALPARAM
{
	COLOR_F Diffuse;
	COLOR_F Ambient;
	COLOR_F Specular;
	COLOR_F Emissive;
	float Power;
} MATERIALPARAM;

// ライトのタイプ
#define DX_LIGHTTYPE_POINT			(1)
#define DX_LIGHTTYPE_SPOT			(2)
#define DX_LIGHTTYPE_DIRECTIONAL	(3)

// ライトの設定
int SetUseLighting(int Flag);
int SetMaterialUseVertDifColor(int UseFlag);
int SetMaterialUseVertSpcColor(int UseFlag);
int SetUseSpecular(int UseFlag);
int SetUseLightAngleAttenuation(int UseFlag);
int SetUseHalfLambertLighting(int UseFlag);
int SetMaterialParam(MATERIALPARAM Material);
int SetGlobalAmbientLight(COLOR_F Color);
int ChangeLightTypeDir(VECTOR Direction);
int ChangeLightTypeSpot(VECTOR Position, VECTOR Direction, float OutAngle, float InAngle, float Range, float Atten0, float Atten1, float Atten2);
int ChangeLightTypePoint(VECTOR Position, float Range, float Atten0, float Atten1, float Atten2);
int CreateDirLightHandle(VECTOR Direction);
int CreateSpotLightHandle(VECTOR Position, VECTOR Direction, float OutAngle, float InAngle, float Range, float Atten0, float Atten1, float Atten2);
int CreatePointLightHandle(VECTOR Position, float Range, float Atten0, float Atten1, float Atten2);
int DeleteLightHandle(int LHandle);
int DeleteLightHandleAll(void);
int SetLightTypeHandle(int LHandle, int LightType);
int SetLightEnable(int EnableFlag);
int SetLightEnableHandle(int LHandle, int EnableFlag);
int SetLightDifColor(COLOR_F Color);
int SetLightDifColorHandle(int LHandle, COLOR_F Color);
int SetLightSpcColor(COLOR_F Color);
int SetLightSpcColorHandle(int LHandle, COLOR_F Color);
int SetLightAmbColor(COLOR_F Color);
int SetLightAmbColorHandle(int LHandle, COLOR_F Color);
int SetLightDirection(VECTOR Direction);
int SetLightDirectionHandle(int LHandle, VECTOR Direction);
int SetLightPosition(VECTOR Position);
int SetLightPositionHandle(int LHandle, VECTOR Position);
int SetLightRangeAtten(float Range, float Atten0, float Atten1, float Atten2);
int SetLightRangeAttenHandle(int LHandle, float Range, float Atten0, float Atten1, float Atten2);
int SetLightAngle(float OutAngle, float InAngle);
int SetLightAngleHandle(int LHandle, float OutAngle, float InAngle);
int GetLightType(void);
int GetLightTypeHandle(int LHandle);
int GetLightEnable(void);
int GetLightEnableHandle(int LHandle);
COLOR_F GetLightDifColor(void);
COLOR_F GetLightDifColorHandle(int LHandle);
COLOR_F GetLightSpcColor(void);
COLOR_F GetLightSpcColorHandle(int LHandle);
COLOR_F GetLightAmbColor(void);
COLOR_F GetLightAmbColorHandle(int LHandle);
VECTOR GetLightDirection(void);
VECTOR GetLightDirectionHandle(int LHandle);
VECTOR GetLightPosition(void);
VECTOR GetLightPositionHandle(int LHandle);
int GetLightRangeAtten(float* Range, float* Atten0, float* Atten1, float* Atten2);
int GetLightRangeAttenHandle(int LHandle, float* Range, float* Atten0, float* Atten1, float* Atten2);
int GetLightAngle(float* OutAngle, float* InAngle);
int GetLightAngleHandle(int LHandle, float* OutAngle, float* InAngle);
