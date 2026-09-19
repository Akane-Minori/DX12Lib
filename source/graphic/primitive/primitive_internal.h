#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <vector>

#include "primitive_vs.h"
#include "primitive_ps.h"

const UINT MaxPrimitiveVertexCount = 65536;

// ---- 図形描画用 ----
extern Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pDrawRootSignature;
extern Microsoft::WRL::ComPtr<ID3D12PipelineState> g_pTrianglePSO, g_pTrianglePSO_Alpha;
extern Microsoft::WRL::ComPtr<ID3D12PipelineState> g_pLinePSO, g_pLinePSO_Alpha;
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pTriangleVB;
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pLineVB;


// 色付き図形の頂点フォーマット(primitive.cppが積む)
struct ColorVertex2D { float x, y, r, g, b, a; };


extern std::vector<ColorVertex2D> g_TriangleVertices;
extern std::vector<ColorVertex2D> g_LineVertices;

// パイプライン・頂点バッファ一式の初期化(DX12Lib_Initから呼ぶ)
int GraphicPrimitive_Init();


// 直前のバッチと種類・ブレンド設定が違う場合は自動でその場でバッチが確定・発行される
void GraphicPrimitive_PushTriangles(const ColorVertex2D* vertices, size_t vertexCount, bool useAlpha);
void GraphicPrimitive_PushLines(const ColorVertex2D* vertices, size_t vertexCount, bool useAlpha);
