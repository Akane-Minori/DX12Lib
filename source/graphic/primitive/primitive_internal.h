#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <memory>
#include <new>
#include <vector>

#include "../graphic_internal.h"
#include "primitive_vs.h"
#include "primitive_ps.h"

// resize で増やした要素を、0 で埋めない( すぐ後に、全部書くため )
template <class T> struct NoInitAllocator : std::allocator<T>
{
	NoInitAllocator() = default;
	template <class U> NoInitAllocator(const NoInitAllocator<U>&) {}
	template <class U> struct rebind { using other = NoInitAllocator<U>; };
	template <class U> void construct(U* p) { ::new ((void*)p) U; }
};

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
ID3D12PipelineState* GraphicPrimitive_GetPSO(bool IsLine, int Blend, ScreenFormat Format, int Samples, unsigned long long ZKey = 0, int DepthFormat = 0);
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pTriangleVB;
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pLineVB;
// 今フレームで使った頂点数(三角形)
extern UINT g_TriangleVBUsed;
// 今フレームで使った頂点数(線)
extern UINT g_LineVBUsed;


// 色付き図形の頂点フォーマット(primitive.cppが積む)
struct ColorVertex2D { float x, y, r, g, b, a; };


extern std::vector<ColorVertex2D, NoInitAllocator<ColorVertex2D>> g_TriangleVertices;
extern std::vector<ColorVertex2D> g_LineVertices;

// パイプライン・頂点バッファ一式の初期化(DX12Lib_Initから呼ぶ)
int GraphicPrimitive_Init();


// 直前のバッチと種類・ブレンド設定が違う場合は自動でその場でバッチが確定・発行される
void GraphicPrimitive_PushTriangles(const ColorVertex2D* vertices, size_t vertexCount, int blend);
void GraphicPrimitive_PushLines(const ColorVertex2D* vertices, size_t vertexCount, int blend);




