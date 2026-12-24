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

// シェーダーの種類
#define DX_SHADERTYPE_VERTEX	(0)
#define DX_SHADERTYPE_PIXEL		(1)

// ToShader 系の２Ｄ描画に使う頂点( 本家と同じ並び )
typedef struct tagVERTEX2DSHADER
{
	VECTOR		pos;
	float		rhw;
	COLOR_U8	dif;
	COLOR_U8	spc;
	float		u, v;
	float		su, sv;
} VERTEX2DSHADER, *LPVERTEX2DSHADER;

// ToShader 系の３Ｄ描画に使う頂点( 本家と同じ並び )
typedef struct tagVERTEX3DSHADER
{
	VECTOR		pos;		// 座標
	FLOAT4		spos;		// 補助座標
	VECTOR		norm;		// 法線
	VECTOR		tan;		// 接線
	VECTOR		binorm;		// 従法線
	COLOR_U8	dif;		// ディフューズカラー
	COLOR_U8	spc;		// スペキュラカラー
	float		u, v;		// テクスチャ座標
	float		su, sv;		// 補助テクスチャ座標
} VERTEX3DSHADER, *LPVERTEX3DSHADER;
