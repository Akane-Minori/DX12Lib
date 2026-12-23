#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <memory>
#include <new>
#include <vector>

#include "../graphic_internal.h"
#include "primitive_vs.h"
#include "primitive_ps.h"
#include "primitive_ps_1.h"
#include "primitive_ps_2.h"
#include "primitive_ps_3.h"
#include "primitive_ps_4.h"
#include "primitive_ps_5.h"
#include "primitive_ps_6.h"

// 1回のバッチの上限
const UINT MaxPrimitiveVertexCount = 65536;

// 1フレーム分のバッファの大きさ(頂点数)。
// コマンドは ScreenFlip で実行されるまでGPUが読まないので、1フレームの間は書き込み位置をずらして使い、
// ScreenFlip の最後(GPUの完了を待ったあと)で戻す。
const UINT MaxFrameTriangleVertexCount = 1048576;
const UINT MaxFrameLineVertexCount = 262144;

// ---- 図形描画用 ----
extern Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pDrawRootSignature;
// 描画設定(PSO)を取得する。形式・サンプル数・Zバッファの状態( ZKey。0 は使わない。DrawSetting_GetZKey2D の値 )・Zバッファの形式( 0：16ビット、1：24ビット、2：32ビット )ごとに、初めて使うときに作って、使い回す( 失敗したら nullptr )
ID3D12PipelineState* GraphicPrimitive_GetPSO(bool IsLine, int Blend, ScreenFormat Format, int Samples, unsigned long long ZKey = 0, int DepthFormat = 0, int Cull = 0);
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pTriangleVB;
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pLineVB;
// 今フレームで使った頂点数(三角形)
extern UINT g_TriangleVBUsed;
// 今フレームで使った頂点数(線)
extern UINT g_LineVBUsed;


// 色付き図形の頂点フォーマット(primitive.cppが積む)
struct ColorVertex2D { float x, y, r, g, b, a; };


// 頂点バッファ( Map したまま。CPU からは読まない )。バッチの頂点は、積むときに、ここへ直接書く
extern ColorVertex2D* g_pTriangleVBMapped;
extern ColorVertex2D* g_pLineVBMapped;
// 溜めているバッチの頂点数( バッチの先頭は、g_TriangleVBUsed / g_LineVBUsed の位置 )。
// このフレームの領域を超える分は、書かずに、数だけ数える( 発行のときに、バッチごと捨てる )
extern UINT g_TriangleBatchCount;
extern UINT g_LineBatchCount;

// パイプライン・頂点バッファ一式の初期化(DX12Lib_Initから呼ぶ)
int GraphicPrimitive_Init();


// 直前のバッチと種類・ブレンド設定が違う場合は自動でその場でバッチが確定・発行される
void GraphicPrimitive_PushTriangles(const ColorVertex2D* vertices, size_t vertexCount, int blend);
void GraphicPrimitive_PushLines(const ColorVertex2D* vertices, size_t vertexCount, int blend);

// バッチに頂点を vertexCount 個足して、書き込み先( GPU のバッファ )を返す。呼び出し側が、その場所に直接書く。
// 種類・ブレンド設定が違えば、先にその場でバッチを発行する。このフレームの領域が一杯のときは nullptr( 個数は数える )
ColorVertex2D* GraphicPrimitive_ReserveTriangles(size_t vertexCount, int blend, int cull = 0);
ColorVertex2D* GraphicPrimitive_ReserveLines(size_t vertexCount, int blend);

// 描画の種類( 本家の RENDER_BLEND_TYPE )に合った、ピクセルシェーダーを返す
static inline D3D12_SHADER_BYTECODE GraphicPrimitive_SelectPS(int Blend)
{
	switch (Graphic_GetBlendRenderType(Blend))
	{
	case 1: return { g_PrimitivePS1, sizeof(g_PrimitivePS1) };
	case 2: return { g_PrimitivePS2, sizeof(g_PrimitivePS2) };
	case 3: return { g_PrimitivePS3, sizeof(g_PrimitivePS3) };
	case 4: return { g_PrimitivePS4, sizeof(g_PrimitivePS4) };
	case 5: return { g_PrimitivePS5, sizeof(g_PrimitivePS5) };
	case 6: return { g_PrimitivePS6, sizeof(g_PrimitivePS6) };
	default: return { g_PrimitivePS, sizeof(g_PrimitivePS) };
	}
}

