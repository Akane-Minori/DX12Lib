#pragma once

#include <cstddef>

#include "../../system/types.h"

// 3D の内部用の変数

// 3D の Zバッファの設定の値( 定義は 3d.cpp )
extern int g_ZEnable3D, g_ZWrite3D, g_ZCmpType3D, g_ZBias3D;

// SetUseBackCulling の値( 渡されたまま持つ。定義は 3d.cpp )
extern int g_CullMode;

// 描画に使うカリングの種類( 1、2 以外は、なし。本家と同じ )
static inline int Culling_GetDrawMode()
{
	return (g_CullMode == 1 || g_CullMode == 2) ? g_CullMode : 0;
}

// テクスチャ座標変換( 定義は 3d.cpp。3D の描画で使う )
extern int g_TextureAddressTransformUse;
extern MATRIX g_TextureAddressTransformMatrix;

// SetUseLarge3DPositionSupport の値( 定義は 3d.cpp )
extern int g_Large3DPositionSupport;

// ---- 3D の図形描画の土台( polygon/polygon_init.cpp、polygon/polygon_draw.cpp ) ----

// d3d12.h は、このヘッダーでは include しない( DxLib.h と一緒に include する所があるため )
struct ID3D12RootSignature;
struct ID3D12Resource;
struct ID3D12PipelineState;

// 頂点( 色の並びは B、G、R、A )
struct Polygon3DVertex
{
	VECTOR pos;
	COLOR_U8 color;
};

// 図形の種類
enum Polygon3DType { Polygon3DType_Point = 0, Polygon3DType_Line, Polygon3DType_Triangle };

// 1回のバッチの上限と、1フレーム分のバッファの大きさ( 頂点数 )
const unsigned int MaxPolygon3DBatchVertexCount = 65536;
const unsigned int MaxFramePolygon3DVertexCount = 262144;

// ルートシグネチャと頂点バッファ( polygon_init.cpp が持つ )
ID3D12RootSignature *Polygon3D_GetRootSignature() ;
ID3D12Resource *Polygon3D_GetVertexBuffer() ;
extern Polygon3DVertex *g_pPolygon3DVBMapped;
// 今フレームで使った頂点数
extern unsigned int g_Polygon3DVBUsed;

// ルートシグネチャと頂点バッファを作る( DxLib_Init から )
int Polygon3D_Init();
// PSO を取得する。組み合わせごとに、初めて使うときに作る( 失敗したら nullptr )。ZKey が 0 なら、Zバッファを使わない
ID3D12PipelineState *Polygon3D_GetPSO( int Type, int Blend, int Format, int Samples, unsigned long long ZKey, int DepthFormat, int Cull, int Lit = 0 ) ;

// バッチに頂点を VertexCount 個足して、書き込み先を返す。VertexCount は、図形の区切りの数にする。
// このフレームの領域が一杯のときは nullptr
Polygon3DVertex *Polygon3D_Reserve( int Type, size_t VertexCount, int Blend ) ;
// 溜まっているバッチを描く( graphic.cpp から )
void Polygon3D_FlushBatch() ;
// 書き込み位置を、今のフレームの領域の先頭に戻す( graphic.cpp から )
void Polygon3D_ResetFrameBuffer( unsigned int FrameSlot ) ;


// ---- ライティングありの描画 ----

// 頂点
struct Polygon3DLightVertex
{
	VECTOR pos;
	VECTOR norm;
	COLOR_U8 dif;
	COLOR_U8 spc;
};

// 画像を貼るときの頂点
struct Polygon3DTexVertex
{
	Polygon3DLightVertex base;
	float u, v;
};

// 定数と頂点を置くバッファの、1フレーム分の大きさ
const unsigned int Polygon3DLightBytesPerFrame = 8 * 1024 * 1024;

ID3D12RootSignature *Polygon3D_GetLightRootSignature();
// 画像を貼るとき( Polygon3D_GetPSO の Lit が 2 )のルートシグネチャ
ID3D12RootSignature *Polygon3D_GetTexRootSignature();
ID3D12Resource *Polygon3D_GetLightBuffer();
extern unsigned char *g_pPolygon3DLightMapped;



// ---- ユーザーシェーダーの描画( polygon_shader.cpp ) ----

struct Polygon3DDirectDraw
{
	unsigned int Offset;			// ライト用バッファの中の位置
	int Left, Top, Right, Bottom;	// 描画可能領域
	float World[3][4];				// 行列は、シェーダーに渡す並び( 転置済み )
	float View[3][4];
	float Projection[4][4];
};

bool Polygon3D_AllocDirectDraw( unsigned int Bytes, Polygon3DDirectDraw *Out ) ;
void PolygonShader_Initialize() ;								// Polygon3D_Init から
void PolygonShader_ReleaseRetired( unsigned int FrameSlot ) ;	// Polygon3D_ResetFrameBuffer から
