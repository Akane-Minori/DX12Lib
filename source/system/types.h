#pragma once

// 基本の構造体( 本家 DxLib.h の MATRIX、VECTOR、FLOAT2、COLOR_F、COLOR_U8、FLOAT4、DOUBLE4、INT4 と同じ )
// ３Ｄ、サウンド、そのほかで共通に使う

// 行列( float )
typedef struct tagMATRIX
{
	float m[4][4];
} MATRIX, *LPMATRIX;

// 行列( double )
typedef struct tagMATRIX_D
{
	double m[4][4];
} MATRIX_D, *LPMATRIX_D;

// ベクトル( float )
typedef struct tagVECTOR
{
	float x, y, z;
} VECTOR, *LPVECTOR, FLOAT3, *LPFLOAT3;

// ベクトルを取得する
inline VECTOR VGet(float x, float y, float z)
{
	VECTOR Result;
	Result.x = x;
	Result.y = y;
	Result.z = z;
	return Result;
}

// ベクトル( double )
typedef struct tagVECTOR_D
{
	double x, y, z;
} VECTOR_D, *LPVECTOR_D, DOUBLE3, *LPDOUBLE3;

// float 2 個
typedef struct tagFLOAT2
{
	float u, v;
} FLOAT2;

// 色( float )
typedef struct tagCOLOR_F
{
	float r, g, b, a;
} COLOR_F, *LPCOLOR_F;

// 色( 各 8 ビット。並びは B、G、R、A )
typedef struct tagCOLOR_U8
{
	unsigned char b, g, r, a;
} COLOR_U8;

// COLOR_U8 の値を作る( 各成分は 0〜255 )
inline COLOR_U8 GetColorU8(int Red, int Green, int Blue, int Alpha)
{
	COLOR_U8 Result;
	Result.r = (unsigned char)Red;
	Result.g = (unsigned char)Green;
	Result.b = (unsigned char)Blue;
	Result.a = (unsigned char)Alpha;
	return Result;
}

// float 4 個
typedef struct tagFLOAT4
{
	float x, y, z, w;
} FLOAT4, *LPFLOAT4;

// double 4 個
typedef struct tagDOUBLE4
{
	double x, y, z, w;
} DOUBLE4, *LPDOUBLE4;

// int 4 個
typedef struct tagINT4
{
	int x, y, z, w;
} INT4;

// 矩形( 本家 DxLib.h の RECT。Windows では windows.h の RECT と同じもの。Windows 以外では同じ形を定義する )
#ifdef _WIN32
struct tagRECT;
typedef struct tagRECT RECT;
#else
typedef struct tagRECT
{
	long left, top, right, bottom;
} RECT;
#endif

