#include "graphic_internal.h"
#include "primitive/primitive_internal.h"
#include "image/image_internal.h"
#include "filter/filter_internal.h"
#include "text/text_internal.h"
#include "mask/mask_internal.h"
#include "screen/screen_internal.h"
#include "draw_setting/draw_setting_internal.h"
#include "3d/camera/camera_internal.h"
#include "3d/3d_internal.h"

#include "../system/system_internal.h"
#include "../system/system.h"
#include "../system/log/log.h"
#include "../window/window_internal.h"

#include <vector>
#include <cmath>
#include <string>



Microsoft::WRL::ComPtr<ID3D12Device> g_pDevice;
Microsoft::WRL::ComPtr<ID3D12CommandQueue> g_pQueue;
Microsoft::WRL::ComPtr<IDXGISwapChain3> g_pSwapChain;
UINT g_SwapChainFlags = 0;
Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapRTV;
Microsoft::WRL::ComPtr<ID3D12Resource> g_pColorBuffer[FrameCount];
Microsoft::WRL::ComPtr<ID3D12CommandAllocator> g_pCmdAllocator[FrameCount];
Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> g_pCmdList;
Microsoft::WRL::ComPtr<ID3D12Fence> g_pFence;
// 最後に Signal したフェンスの値(1つのフェンスに対して、単調に増やす)
UINT64 g_FenceValue = 0;
HANDLE g_FenceEvent = nullptr;
UINT g_FrameIndex = 0;
int g_CurrentTargetWidth = DEFAULT_SCREEN_SIZE_X;
int g_CurrentTargetHeight = DEFAULT_SCREEN_SIZE_Y;
ScreenFormat g_CurrentTargetFormat = ScreenFormat_RGBA8;
int g_CurrentTargetSamples = 1;

DXGI_FORMAT Graphic_FormatToDxgi(ScreenFormat Format)
{
	switch (Format)
	{
	case ScreenFormat_R8:      return DXGI_FORMAT_R8_UNORM;
	case ScreenFormat_RG8:     return DXGI_FORMAT_R8G8_UNORM;
	case ScreenFormat_RGBA16F: return DXGI_FORMAT_R16G16B16A16_FLOAT;
	case ScreenFormat_R16F:    return DXGI_FORMAT_R16_FLOAT;
	case ScreenFormat_RG16F:   return DXGI_FORMAT_R16G16_FLOAT;
	default:                   return DXGI_FORMAT_R8G8B8A8_UNORM;
	}
}

UINT Graphic_FormatBytesPerPixel(ScreenFormat Format)
{
	switch (Format)
	{
	case ScreenFormat_R8:      return 1;
	case ScreenFormat_RG8:     return 2;
	case ScreenFormat_RGBA16F: return 8;
	case ScreenFormat_R16F:    return 2;
	case ScreenFormat_RG16F:   return 4;
	default:                   return 4;
	}
}


BatchKind g_BatchKind = BatchKind::None;
int g_BatchBlend = RenderBlend_None;
int g_BatchAlphaTest = 0;
int g_BatchCull = 0;

void Graphic_SetAlphaTestConstants(UINT RootIndex, int Key)
{
	const UINT values[2] = { (UINT)(Key >> 8), (UINT)(Key & 255) };
	g_pCmdList->SetGraphicsRoot32BitConstants(RootIndex, 2, values, 0);
}

// ------------------------------------------------------------------------------------------------
// ブレンドの種類に対応する、出力先のブレンド設定( 本家の g_DefaultBlendDescArray と同じ。ALPHA のα側だけ今までのまま )
// ------------------------------------------------------------------------------------------------
// カスタムブレンド( SetDrawCustomBlendMode )の登録表
struct CustomBlendInfo
{
	int Enable, SrcRGB, DestRGB, OpRGB, SrcA, DestA, OpA;
	int RenderType;  // 使うシェーダーの種類
};
static const int MaxCustomBlendCount = 256;
static CustomBlendInfo g_CustomBlends[MaxCustomBlendCount];
static int g_CustomBlendCount = 0;

// DX_BLEND_*( 0〜10 )を D3D12 の値に変える( 本家の DxBlendTypeToD3D11Table と同じ )
static const D3D12_BLEND g_DxBlendToD3D12[] =
{
	D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_SRC_COLOR, D3D12_BLEND_INV_SRC_COLOR,
	D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_DEST_COLOR, D3D12_BLEND_INV_DEST_COLOR,
	D3D12_BLEND_DEST_ALPHA, D3D12_BLEND_INV_DEST_ALPHA, D3D12_BLEND_SRC_ALPHA_SAT
};
// DX_BLENDOP_*( 0〜4 )を D3D12 の値に変える( 本家の DxBlendOpToD3D11Table と同じ )
static const D3D12_BLEND_OP g_DxBlendOpToD3D12[] =
{
	D3D12_BLEND_OP_ADD, D3D12_BLEND_OP_SUBTRACT, D3D12_BLEND_OP_REV_SUBTRACT, D3D12_BLEND_OP_MIN, D3D12_BLEND_OP_MAX
};

D3D12_RENDER_TARGET_BLEND_DESC Graphic_MakeBlendDesc(int Blend);

int Graphic_RegisterCustomBlend(int Enable, int SrcRGB, int DestRGB, int OpRGB, int SrcA, int DestA, int OpA, int RenderType)
{
	const int blendNum = (int)(sizeof(g_DxBlendToD3D12) / sizeof(g_DxBlendToD3D12[0]));
	const int opNum = (int)(sizeof(g_DxBlendOpToD3D12) / sizeof(g_DxBlendOpToD3D12[0]));
	if (SrcRGB < 0 || SrcRGB >= blendNum || DestRGB < 0 || DestRGB >= blendNum || SrcA < 0 || SrcA >= blendNum || DestA < 0 || DestA >= blendNum ||
		OpRGB < 0 || OpRGB >= opNum || OpA < 0 || OpA >= opNum) return RenderBlend_Alpha;

	const CustomBlendInfo key = { Enable ? 1 : 0, SrcRGB, DestRGB, OpRGB, SrcA, DestA, OpA, RenderType };
	for (int i = 0; i < g_CustomBlendCount; i++)
	{
		const CustomBlendInfo& c = g_CustomBlends[i];
		if (c.Enable == key.Enable && c.SrcRGB == key.SrcRGB && c.DestRGB == key.DestRGB && c.OpRGB == key.OpRGB &&
			c.SrcA == key.SrcA && c.DestA == key.DestA && c.OpA == key.OpA && c.RenderType == key.RenderType) return RenderBlend_Count + i;
	}
	if (g_CustomBlendCount >= MaxCustomBlendCount) return RenderBlend_Alpha;
	g_CustomBlends[g_CustomBlendCount] = key;
	return RenderBlend_Count + g_CustomBlendCount++;
}

int Graphic_GetCustomBlendCount() { return g_CustomBlendCount; }

// 本家( D3D11 )は、ブレンドステートの作成に失敗すると -1 を返すだけで、デバイスには前の設定が残る。
// α側に COLOR 系の指定がある設定( SPINE_SCREEN など )は作れないので、シェーダーは通常のまま、前のブレンド設定で描く。
static int g_LastAppliedBlend = RenderBlend_None;

static bool IsColorFactor(D3D12_BLEND b)
{
	return b == D3D12_BLEND_SRC_COLOR || b == D3D12_BLEND_INV_SRC_COLOR || b == D3D12_BLEND_DEST_COLOR || b == D3D12_BLEND_INV_DEST_COLOR;
}

static int ToDxBlend(D3D12_BLEND b)
{
	const int num = (int)(sizeof(g_DxBlendToD3D12) / sizeof(g_DxBlendToD3D12[0]));
	for (int i = 0; i < num; i++) if (g_DxBlendToD3D12[i] == b) return i;
	return 0;
}

static int ToDxBlendOp(D3D12_BLEND_OP op)
{
	const int num = (int)(sizeof(g_DxBlendOpToD3D12) / sizeof(g_DxBlendOpToD3D12[0]));
	for (int i = 0; i < num; i++) if (g_DxBlendOpToD3D12[i] == op) return i;
	return 0;
}

int Graphic_GetBlendRenderType(int Blend);

int Graphic_WithNoBlendState(int Blend)
{
	// シェーダーの種類はそのままで、ブレンドだけ切る( 1：ONE、0：ZERO、ADD )
	const int index = Graphic_RegisterCustomBlend(0, 1, 0, 0, 1, 0, 0, Graphic_GetBlendRenderType(Blend));
	g_LastAppliedBlend = index;
	return index;
}

int Graphic_ResolveBlend(int Blend)
{
	const D3D12_RENDER_TARGET_BLEND_DESC want = Graphic_MakeBlendDesc(Blend);
	if (!want.BlendEnable || (!IsColorFactor(want.SrcBlendAlpha) && !IsColorFactor(want.DestBlendAlpha)))
	{
		g_LastAppliedBlend = Blend;
		return Blend;
	}

	// 前の設定を、通常のシェーダーを使う番号( カスタムと同じ扱い )にして返す
	const D3D12_RENDER_TARGET_BLEND_DESC last = Graphic_MakeBlendDesc(g_LastAppliedBlend);
	return Graphic_RegisterCustomBlend(last.BlendEnable,
		ToDxBlend(last.SrcBlend), ToDxBlend(last.DestBlend), ToDxBlendOp(last.BlendOp),
		ToDxBlend(last.SrcBlendAlpha), ToDxBlend(last.DestBlendAlpha), ToDxBlendOp(last.BlendOpAlpha));
}

// 本家の D3D11 の表( g_DefaultBlendDescArray )と同じ。番号は DX_BLENDMODE_*( 7 番は欠番 )
// RenderType：0 通常、1 乗算、2 RGB 反転、3 輝度 4 倍、4 乗算済みα通常、5 乗算済みα反転、6 乗算済みα 4 倍
struct BlendTableEntry
{
	unsigned char RenderType;
	BOOL Enable;
	D3D12_BLEND Src;
	D3D12_BLEND Dest;
	D3D12_BLEND_OP Op;
	D3D12_BLEND SrcA;
	D3D12_BLEND DestA;
	D3D12_BLEND_OP OpA;
	BOOL AlphaZeroNotDraw;
};

static const BlendTableEntry g_BlendTable[RenderBlend_Count] =
{
	{ 0, FALSE, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, TRUE },  // 0 DX_BLENDMODE_NOBLEND
	{ 0, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, TRUE },  // 1 DX_BLENDMODE_ALPHA
	{ 0, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, TRUE },  // 2 DX_BLENDMODE_ADD
	{ 0, TRUE, D3D12_BLEND_INV_DEST_COLOR, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_INV_DEST_ALPHA, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, TRUE },  // 3 DX_BLENDMODE_SUB
	{ 0, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_SRC_COLOR, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_OP_ADD, FALSE },  // 4 DX_BLENDMODE_MUL
	{ 0, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, TRUE },  // 5 DX_BLENDMODE_SUB2
	{ 0, FALSE, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, TRUE },  // 6 DX_BLENDMODE_XOR
	{ 0, FALSE, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, TRUE },  // 7 欠番
	{ 0, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, FALSE },  // 8 DX_BLENDMODE_DESTCOLOR
	{ 0, TRUE, D3D12_BLEND_INV_DEST_COLOR, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_INV_DEST_ALPHA, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, FALSE },  // 9 DX_BLENDMODE_INVDESTCOLOR
	{ 2, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, TRUE },  // 10 DX_BLENDMODE_INVSRC
	{ 1, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_SRC_COLOR, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_OP_ADD, TRUE },  // 11 DX_BLENDMODE_MULA
	{ 3, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, TRUE },  // 12 DX_BLENDMODE_ALPHA_X4
	{ 3, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, TRUE },  // 13 DX_BLENDMODE_ADD_X4
	{ 0, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, FALSE },  // 14 DX_BLENDMODE_SRCCOLOR
	{ 0, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, FALSE },  // 15 DX_BLENDMODE_HALF_ADD
	{ 0, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_REV_SUBTRACT, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_REV_SUBTRACT, TRUE },  // 16 DX_BLENDMODE_SUB1
	{ 4, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, TRUE },  // 17 DX_BLENDMODE_PMA_ALPHA
	{ 4, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, TRUE },  // 18 DX_BLENDMODE_PMA_ADD
	{ 4, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_ONE, D3D12_BLEND_OP_REV_SUBTRACT, D3D12_BLEND_ONE, D3D12_BLEND_ONE, D3D12_BLEND_OP_REV_SUBTRACT, TRUE },  // 19 DX_BLENDMODE_PMA_SUB
	{ 5, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, TRUE },  // 20 DX_BLENDMODE_PMA_INVSRC
	{ 6, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, TRUE },  // 21 DX_BLENDMODE_PMA_ALPHA_X4
	{ 6, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, TRUE },  // 22 DX_BLENDMODE_PMA_ADD_X4
	{ 0, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, FALSE },  // 23 DX_BLENDMODE_LIVE2D_ZERO
	{ 0, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, FALSE },  // 24 DX_BLENDMODE_LIVE2D_NORMAL
	{ 0, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, FALSE },  // 25 DX_BLENDMODE_LIVE2D_ADD
	{ 0, TRUE, D3D12_BLEND_DEST_COLOR, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, FALSE },  // 26 DX_BLENDMODE_LIVE2D_MULT
	{ 0, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_INV_SRC_COLOR, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, FALSE },  // 27 DX_BLENDMODE_LIVE2D_MASK
	{ 0, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, FALSE },  // 28 DX_BLENDMODE_SPINE_NORMAL
	{ 0, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, FALSE },  // 29 DX_BLENDMODE_SPINE_ADDITIVE
	{ 0, TRUE, D3D12_BLEND_DEST_COLOR, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, FALSE },  // 30 DX_BLENDMODE_SPINE_MULTIPLY
	{ 0, TRUE, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_COLOR, D3D12_BLEND_OP_ADD, D3D12_BLEND_INV_SRC_COLOR, D3D12_BLEND_INV_SRC_COLOR, D3D12_BLEND_OP_ADD, FALSE },  // 31 DX_BLENDMODE_SPINE_SCREEN
	{ 0, TRUE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, FALSE },  // 32 DX_BLENDMODE_CUSTOM
	{ 0, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, FALSE },  // 33 DX_BLENDMODE_DST_RGB_SRC_A
	{ 0, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_INV_DEST_ALPHA, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, FALSE },  // 34 DX_BLENDMODE_INVDESTCOLOR_A
	{ 0, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_OP_ADD, FALSE },  // 35 DX_BLENDMODE_MUL_A
	{ 0, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_INV_DEST_ALPHA, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, FALSE },  // 36 DX_BLENDMODE_PMA_INVDESTCOLOR_A
	{ 0, TRUE, D3D12_BLEND_ZERO, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_OP_ADD, FALSE },  // 37 DX_BLENDMODE_PMA_MUL_A
};

int Graphic_GetBlendRenderType(int Blend)
{
	if (Blend >= RenderBlend_Count && Blend - RenderBlend_Count < g_CustomBlendCount) return g_CustomBlends[Blend - RenderBlend_Count].RenderType;
	return (Blend >= 0 && Blend < RenderBlend_Count) ? g_BlendTable[Blend].RenderType : 0;
}

bool Graphic_GetBlendAlphaZeroNotDraw(int Blend)
{
	return (Blend >= 0 && Blend < RenderBlend_Count) && g_BlendTable[Blend].AlphaZeroNotDraw != FALSE;
}

D3D12_RENDER_TARGET_BLEND_DESC Graphic_MakeBlendDesc(int Blend)
{
	D3D12_RENDER_TARGET_BLEND_DESC d = {};
	d.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	d.BlendOp = D3D12_BLEND_OP_ADD;
	d.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	if (Blend >= RenderBlend_Count)
	{
		// カスタムブレンド：登録した設定のとおりにする( 本家の Graphics_D3D11_DeviceState_SetupBlendState の CUSTOM と同じ )
		const int index = Blend - RenderBlend_Count;
		if (index >= g_CustomBlendCount) return d;
		const CustomBlendInfo& c = g_CustomBlends[index];
		d.BlendEnable = c.Enable ? TRUE : FALSE;
		d.SrcBlend = g_DxBlendToD3D12[c.SrcRGB];
		d.DestBlend = g_DxBlendToD3D12[c.DestRGB];
		d.BlendOp = g_DxBlendOpToD3D12[c.OpRGB];
		d.SrcBlendAlpha = g_DxBlendToD3D12[c.SrcA];
		d.DestBlendAlpha = g_DxBlendToD3D12[c.DestA];
		d.BlendOpAlpha = g_DxBlendOpToD3D12[c.OpA];
		return d;
	}
	// 範囲外はブレンドしない
	if (Blend < 0) return d;
	const BlendTableEntry& t = g_BlendTable[Blend];
	d.BlendEnable = t.Enable;
	d.SrcBlend = t.Src;
	d.DestBlend = t.Dest;
	d.BlendOp = t.Op;
	d.SrcBlendAlpha = t.SrcA;
	d.DestBlendAlpha = t.DestA;
	d.BlendOpAlpha = t.OpA;
	return d;
}
D3D12_GPU_DESCRIPTOR_HANDLE g_BatchImageSrv = {};
D3D12_GPU_DESCRIPTOR_HANDLE g_BatchBlendSrv = {};
UINT g_BatchImageVertexCount = 6;
bool g_BatchImageSimple = false;




// ------------------------------------------------------------------------------------------------
// Direct3D12の初期化
// ------------------------------------------------------------------------------------------------
// 裏画面( ゲーム画面の大きさ )を作って、RTV に登録する。状態 PRESENT は COMMON と同じ値
bool Graphic_CreateColorBuffers()
{
	UINT incrementSize = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	D3D12_CPU_DESCRIPTOR_HANDLE handle = g_pHeapRTV->GetCPUDescriptorHandleForHeapStart();

	for (UINT i = 0; i < FrameCount; ++i) {
		D3D12_HEAP_PROPERTIES heapProps = {};
		heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
		D3D12_RESOURCE_DESC resDesc = {};
		resDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		resDesc.Width = (UINT64)g_WindowWidth;
		resDesc.Height = (UINT)g_WindowHeight;
		resDesc.DepthOrArraySize = 1;
		resDesc.MipLevels = 1;
		resDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		resDesc.SampleDesc.Count = 1;
		resDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
		const HRESULT hr = g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &resDesc,
			D3D12_RESOURCE_STATE_PRESENT, nullptr, IID_PPV_ARGS(&g_pColorBuffer[i]));
		if (FAILED(hr)) return false;

		g_pDevice->CreateRenderTargetView(g_pColorBuffer[i].Get(), nullptr, handle);
		handle.ptr += incrementSize;
	}
	return true;
}

// ------------------------------------------------------------------------------------------------
// ログ出力( 本家の Log.txt と同じ形式で、実際に行った処理を書く )
// ------------------------------------------------------------------------------------------------
// UTF-16 を UTF-8 にする
static std::string LogWideToUtf8(const wchar_t* Text)
{
	const int Bytes = WideCharToMultiByte(CP_UTF8, 0, Text, -1, nullptr, 0, nullptr, nullptr);
	if (Bytes <= 1) return std::string();
	std::string Result(static_cast<size_t>(Bytes), '\0');
	WideCharToMultiByte(CP_UTF8, 0, Text, -1, &Result[0], Bytes, nullptr, nullptr);
	Result.resize(static_cast<size_t>(Bytes - 1));
	return Result;
}

// アダプタと、つながっているモニタの一覧
static void LogAdapters(IDXGIFactory4* pFactory)
{
	LogFileFmtAdd("IDXGIAdapter を列挙");
	LogFileTabAdd();
	Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
	for (UINT i = 0; pFactory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; i++)
	{
		DXGI_ADAPTER_DESC1 desc = {};
		adapter->GetDesc1(&desc);
		LogFileFmtAdd("Adapter No.%d Desc:%s  VRAM:%dMB", (int)i, LogWideToUtf8(desc.Description).c_str(), (int)(desc.DedicatedVideoMemory / (1024 * 1024)));

		LogFileTabAdd();
		Microsoft::WRL::ComPtr<IDXGIOutput> output;
		for (UINT j = 0; adapter->EnumOutputs(j, &output) != DXGI_ERROR_NOT_FOUND; j++)
		{
			DXGI_OUTPUT_DESC outDesc = {};
			output->GetDesc(&outDesc);
			LogFileFmtAdd("Output Device No.%d Name:%s ( %d, %d )-( %d, %d )", (int)j, LogWideToUtf8(outDesc.DeviceName).c_str(),
				(int)outDesc.DesktopCoordinates.left, (int)outDesc.DesktopCoordinates.top, (int)outDesc.DesktopCoordinates.right, (int)outDesc.DesktopCoordinates.bottom);
			output.Reset();
		}
		LogFileTabSub();
		adapter.Reset();
	}
	LogFileTabSub();
}

// 使えるフォーマットの一覧
struct FormatLogInfo
{
	const char* Label;
	DXGI_FORMAT Format;
	const char* Name;
	// 必要な機能( D3D12_FORMAT_SUPPORT1_* )
	UINT Need;
};
#define FORMAT_LOG(Label, Format, Need) { Label, DXGI_FORMAT_##Format, "DXGI_FORMAT_" #Format, Need }

static void LogFormats()
{
	const UINT depth = D3D12_FORMAT_SUPPORT1_DEPTH_STENCIL;
	const UINT tex = D3D12_FORMAT_SUPPORT1_TEXTURE2D | D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE;
	const UINT target = D3D12_FORMAT_SUPPORT1_TEXTURE2D | D3D12_FORMAT_SUPPORT1_RENDER_TARGET;
	static const char* const Unusable[] = { "ＤＸＴ２テクスチャフォーマット", "ＤＸＴ４テクスチャフォーマット" };
	const FormatLogInfo list[] = {
		FORMAT_LOG("画面のフォーマット", R8G8B8A8_UNORM, target),
		FORMAT_LOG("16bit Zバッファフォーマット", D16_UNORM, depth),
		FORMAT_LOG("24bit Zバッファフォーマット", D24_UNORM_S8_UINT, depth),
		FORMAT_LOG("32bit Zバッファフォーマット", D32_FLOAT, depth),
		FORMAT_LOG("16bit カラーフォーマット", B5G6R5_UNORM, tex),
		FORMAT_LOG("32bit カラーフォーマット", B8G8R8X8_UNORM, tex),
		FORMAT_LOG("アルファ付き 16bit カラーフォーマット", B4G4R4A4_UNORM, tex),
		FORMAT_LOG("アルファ付き 32bit カラーフォーマット", R8G8B8A8_UNORM, tex),
		FORMAT_LOG("アルファテスト用 16bit カラーフォーマット", B5G5R5A1_UNORM, tex),
		FORMAT_LOG("アルファテスト用 32bit カラーフォーマット", R8G8B8A8_UNORM, tex),
		FORMAT_LOG("ＤＸＴ１テクスチャフォーマット", BC1_UNORM, tex),
		FORMAT_LOG("ＤＸＴ３テクスチャフォーマット", BC2_UNORM, tex),
		FORMAT_LOG("ＤＸＴ５テクスチャフォーマット", BC3_UNORM, tex),
		FORMAT_LOG("BC7_UNORM テクスチャフォーマット", BC7_UNORM, tex),
		FORMAT_LOG("BC7_UNORM_SRGB テクスチャフォーマット", BC7_UNORM_SRGB, tex),
		FORMAT_LOG("ABGR 整数 16 ビット型カラーフォーマット", R16G16B16A16_UNORM, tex),
		FORMAT_LOG("ABGR 浮動小数点 16 ビット型カラーフォーマット", R16G16B16A16_FLOAT, tex),
		FORMAT_LOG("ABGR 浮動小数点 32 ビット型カラーフォーマット", R32G32B32A32_FLOAT, tex),
		FORMAT_LOG("１チャンネル整数 8 ビット型カラーフォーマット", R8_UNORM, tex),
		FORMAT_LOG("１チャンネル整数 16 ビット型カラーフォーマット", R16_UNORM, tex),
		FORMAT_LOG("１チャンネル浮動小数点 16 ビット型カラーフォーマット", R16_FLOAT, tex),
		FORMAT_LOG("１チャンネル浮動小数点 32 ビット型カラーフォーマット", R32_FLOAT, tex),
		FORMAT_LOG("２チャンネル整数 8 ビット型カラーフォーマット", R8G8_UNORM, tex),
		FORMAT_LOG("２チャンネル整数 16 ビット型カラーフォーマット", R16G16_UNORM, tex),
		FORMAT_LOG("２チャンネル浮動小数点 16 ビット型カラーフォーマット", R16G16_FLOAT, tex),
		FORMAT_LOG("２チャンネル浮動小数点 32 ビット型カラーフォーマット", R32G32_FLOAT, tex),
		FORMAT_LOG("描画用 16bit カラーフォーマット", B5G6R5_UNORM, target),
		FORMAT_LOG("描画用 32bit カラーフォーマット", B8G8R8X8_UNORM, target),
		FORMAT_LOG("描画用アルファ付き 32bit カラーフォーマット", R8G8B8A8_UNORM, target),
		FORMAT_LOG("描画用 ABGR 整数 16 ビット型カラーフォーマット", R16G16B16A16_UNORM, target),
		FORMAT_LOG("描画用 ABGR 浮動小数点 16 ビット型カラーフォーマット", R16G16B16A16_FLOAT, target),
		FORMAT_LOG("描画用 ABGR 浮動小数点 32 ビット型カラーフォーマット", R32G32B32A32_FLOAT, target),
		FORMAT_LOG("描画用１チャンネル整数 8 ビット型カラーフォーマット", R8_UNORM, target),
		FORMAT_LOG("描画用１チャンネル整数 16 ビット型カラーフォーマット", R16_UNORM, target),
		FORMAT_LOG("描画用１チャンネル浮動小数点 16 ビット型カラーフォーマット", R16_FLOAT, target),
		FORMAT_LOG("描画用１チャンネル浮動小数点 32 ビット型カラーフォーマット", R32_FLOAT, target),
		FORMAT_LOG("描画用２チャンネル整数 8 ビット型カラーフォーマット", R8G8_UNORM, target),
		FORMAT_LOG("描画用２チャンネル整数 16 ビット型カラーフォーマット", R16G16_UNORM, target),
		FORMAT_LOG("描画用２チャンネル浮動小数点 16 ビット型カラーフォーマット", R16G16_FLOAT, target),
		FORMAT_LOG("描画用２チャンネル浮動小数点 32 ビット型カラーフォーマット", R32G32_FLOAT, target),
	};

	for (const FormatLogInfo& info : list)
	{
		D3D12_FEATURE_DATA_FORMAT_SUPPORT support = {};
		support.Format = info.Format;
		const bool usable = SUCCEEDED(g_pDevice->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support))) && (support.Support1 & info.Need) == info.Need;
		if (usable) LogFileFmtAdd("%sは %s です", info.Label, info.Name);
		else LogFileFmtAdd("%sは使えません", info.Label);
		// ( DXT2、DXT4 は、DXT3、DXT5 の次に出す。Direct3D 10 以降に、専用のフォーマットは無い )
		if (info.Format == DXGI_FORMAT_BC1_UNORM) LogFileFmtAdd("%sは使えません", Unusable[0]);
		if (info.Format == DXGI_FORMAT_BC2_UNORM) LogFileFmtAdd("%sは使えません", Unusable[1]);
	}
}

// 使える機能レベルの名前
static const char* GetFeatureLevelName()
{
	static const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_12_2, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
	static const char* const names[] = { "D3D_FEATURE_LEVEL_12_2", "D3D_FEATURE_LEVEL_12_1", "D3D_FEATURE_LEVEL_12_0", "D3D_FEATURE_LEVEL_11_1", "D3D_FEATURE_LEVEL_11_0" };
	D3D12_FEATURE_DATA_FEATURE_LEVELS data = {};
	data.NumFeatureLevels = (UINT)(sizeof(levels) / sizeof(levels[0]));
	data.pFeatureLevelsRequested = levels;
	if (FAILED(g_pDevice->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS, &data, sizeof(data)))) return "D3D_FEATURE_LEVEL_11_0";
	for (int i = 0; i < (int)(sizeof(levels) / sizeof(levels[0])); i++)
		if (levels[i] == data.MaxSupportedFeatureLevel) return names[i];
	return "D3D_FEATURE_LEVEL_11_0";
}

// 初期化の 1 手順を、結果つきで書く( 例：「〇〇.... 成功」 )
static int LogInitStep(const char* Label, int (*Init)())
{
	LogFileAdd(Label);
	const int result = Init();
	LogFileFmtAdd(result == 0 ? "成功" : "失敗");
	return result;
}

int DirectX_Init()
{
	// ファクトリーとアダプタの一覧( ログ用 )
	{
		Microsoft::WRL::ComPtr<IDXGIFactory4> pLogFactory;
		LogFileAdd("IDXGIFactory4 を作成します.... ");
		if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&pLogFactory))))
		{
			LogFileFmtAdd("成功");
			LogAdapters(pLogFactory.Get());
		}
		else
		{
			LogFileFmtAdd("失敗");
		}
	}

	// デバイス作成
	LogFileFmtAdd("Direct3D 12 FeatureLevel 11_0 以上を対象とします");
	LogFileAdd("ID3D12Device を作成します.... ");
	HRESULT hr = D3D12CreateDevice(
		nullptr,
		D3D_FEATURE_LEVEL_11_0,
		IID_PPV_ARGS(&g_pDevice)
	);
	if (FAILED(hr))
	{
		LogFileFmtAdd("失敗( 0x%08X )", (unsigned int)hr);
		return -1;
	}
	LogFileFmtAdd("成功");

	// コマンドキュー作成
	{
		D3D12_COMMAND_QUEUE_DESC desc = {};
		desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
		desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
		desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
		desc.NodeMask = 0;

		hr = g_pDevice->CreateCommandQueue(&desc, IID_PPV_ARGS(&g_pQueue));
		if (FAILED(hr)) return -1;
	}

	// スワップチェーン作成
	{
		Microsoft::WRL::ComPtr<IDXGIFactory4> pFactory;
		hr = CreateDXGIFactory1(IID_PPV_ARGS(&pFactory));
		if (FAILED(hr)) return -1;

		DXGI_SWAP_CHAIN_DESC1 desc = {};
		// スワップチェーンは、ウィンドウのクライアント領域の大きさ( ゲーム画面は、別のテクスチャに描いてから写す )
		int clientWidth = 0, clientHeight = 0;
		Window_GetClientSize(&clientWidth, &clientHeight);
		desc.Width = clientWidth > 0 ? clientWidth : g_WindowWidth;
		desc.Height = clientHeight > 0 ? clientHeight : g_WindowHeight;
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		desc.SampleDesc.Count = 1;
		desc.SampleDesc.Quality = 0;
		desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		desc.BufferCount = FrameCount;
		desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
		desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;

		// 垂直同期を待たない設定( SetWaitVSyncFlag( FALSE ) )のために、ティアリングを許可する( 使えない環境では付けない )
		{
			Microsoft::WRL::ComPtr<IDXGIFactory5> pFactory5;
			BOOL allowTearing = FALSE;
			if (SUCCEEDED(pFactory.As(&pFactory5)) &&
				SUCCEEDED(pFactory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowTearing, sizeof(allowTearing))) && allowTearing)
				g_SwapChainFlags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
		}
		desc.Flags = g_SwapChainFlags;

		// 作るスワップチェーンの大きさと位置( ウインドウモードは、描画領域。そうでなければ、フルスクリーン )
		{
			POINT origin = { 0, 0 };
			ClientToScreen(g_MainWindowHandle, &origin);
			const bool windowMode = (GetWindowLongW(g_MainWindowHandle, GWL_STYLE) & WS_CAPTION) != 0;
			LogFileFmtAdd("[%s %dx%d ( %d, %d )-( %d, %d )]", windowMode ? "ウインドウモード" : "フルスクリーンモード", g_WindowWidth, g_WindowHeight,
				(int)origin.x, (int)origin.y, (int)origin.x + (int)desc.Width, (int)origin.y + (int)desc.Height);
		}
		LogFileAdd("IDXGISwapChain3 を作成します.... ");
		Microsoft::WRL::ComPtr<IDXGISwapChain1> pSwapChain1;
		hr = pFactory->CreateSwapChainForHwnd(
			// スワップチェーンはコマンドキューに紐付ける
			g_pQueue.Get(),
			g_MainWindowHandle,
			&desc,
			nullptr,
			nullptr,
			&pSwapChain1
		);
		LogFileFmtAdd(SUCCEEDED(hr) ? "成功" : "失敗");
		LogFileFmtAdd("IDXGIFactory4->CreateSwapChainForHwnd の戻り値：0x%08X", (unsigned int)hr);
		if (FAILED(hr)) return -1;

		// 使っているアダプタの名前
		{
			Microsoft::WRL::ComPtr<IDXGIAdapter1> pAdapter;
			if (SUCCEEDED(pFactory->EnumAdapterByLuid(g_pDevice->GetAdapterLuid(), IID_PPV_ARGS(&pAdapter))))
			{
				DXGI_ADAPTER_DESC1 adapterDesc = {};
				pAdapter->GetDesc1(&adapterDesc);
				LogFileFmtAdd("Graphics Device:%s", LogWideToUtf8(adapterDesc.Description).c_str());
			}
		}

		// Alt+Enter による、DXGI の切り替えは使わない
		pFactory->MakeWindowAssociation(g_MainWindowHandle, DXGI_MWA_NO_ALT_ENTER);

		// IDXGISwapChain3(拡張インターフェース)にキャストしておく
		hr = pSwapChain1.As(&g_pSwapChain);
		if (FAILED(hr)) return -1;
	}

	// RTV用ディスクリプタヒープ作成
	{
		D3D12_DESCRIPTOR_HEAP_DESC desc = {};
		desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
		desc.NumDescriptors = FrameCount;
		desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

		hr = g_pDevice->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&g_pHeapRTV));
		if (FAILED(hr)) return -1;
	}

	// 各バッファをRTVとして登録
	if (!Graphic_CreateColorBuffers()) return -1;

	SYSTEM_INFO sysInfo;
	GetSystemInfo(&sysInfo);

	// 論理プロセッサ数を取得
	const DWORD thread_count = sysInfo.dwNumberOfProcessors;

	// コマンドアロケータ作成（フレームごとに1つ）
	{
		for (UINT i = 0; i < FrameCount; ++i) {
			hr = g_pDevice->CreateCommandAllocator(
				D3D12_COMMAND_LIST_TYPE_DIRECT,
				IID_PPV_ARGS(&g_pCmdAllocator[i])
			);
			if (FAILED(hr)) return -1;
		}
	}

	// コマンドリスト作成
	{
		hr = g_pDevice->CreateCommandList(
			0,
			D3D12_COMMAND_LIST_TYPE_DIRECT,
			g_pCmdAllocator[0].Get(),
			// 初期PSO(まだ無いのでnullptr)
			nullptr,
			IID_PPV_ARGS(&g_pCmdList)
		);
		if (FAILED(hr)) return -1;

		g_pCmdList->Close();
	}

	// フェンス作成
	{
		hr = g_pDevice->CreateFence(
			0,
			D3D12_FENCE_FLAG_NONE,
			IID_PPV_ARGS(&g_pFence)
		);
		if (FAILED(hr)) return -1;

		// フェンスの値変化をCPUに通知するためのWindowsイベントオブジェクト
		g_FenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
		if (g_FenceEvent == nullptr) return -1;
	}

	// 使えるフォーマットと、機能レベル
	LogFormats();
	LogFileFmtAdd("使用する機能レベル:%s", GetFeatureLevelName());
	LogFileFmtAdd("同時にレンダリングできるバッファの数:%d", (int)D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT);
	LogFileFmtAdd("最大テクスチャサイズ　幅:%d 高さ:%d", (int)D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION, (int)D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION);

	if (LogInitStep("画像の単純転送処理の初期化... ", GraphicPresent_Init) != 0) return -1;
	if (LogInitStep("標準描画用の頂点バッファの作成.... ", GraphicPrimitive_Init) != 0) return -1;
	if (LogInitStep("画像描画用のパイプラインの作成.... ", GraphicImage_Init) != 0) return -1;
	if (LogInitStep("フィルター用のパイプラインの作成.... ", GraphicFilter_Init) != 0) return -1;
	LogFileFmtAdd("フォントの初期化を行います");
	if (GraphicText_Init() != 0) return -1;
	LogFileFmtAdd("フォントの初期化は正常に終了しました");
	if (LogInitStep("マスク用のパイプラインの作成.... ", GraphicMask_Init) != 0) return -1;
	if (LogInitStep("3D図形描画用のパイプラインの作成.... ", Polygon3D_Init) != 0) return -1;

	return 0;
}


void DirectX_End()
{
	// GPU が実行中のフレームがあれば、終わるのを待ってから、リソースを解放する
	Screen_WaitPendingFrame();
	GraphicMask_End();
	GraphicText_End();
	GraphicFilter_End();
	GraphicImage_End();
	GraphicPresent_End();
}





// ------------------------------------------------------------------------------------------------
// スクリーン座標とNDC座標を変換(共通)
// ------------------------------------------------------------------------------------------------
void Graphic_ScreenToNDC(float x, float y, float& ndcX, float& ndcY)
{
	ndcX = (x / (float)g_CurrentTargetWidth) * 2.0f - 1.0f;
	ndcY = 1.0f - (y / (float)g_CurrentTargetHeight) * 2.0f;
}



// 1フレームの容量を超えたときのログを、1フレームに1回だけ出すためのフラグ
static bool g_FrameBufferOverflowLogged = false;

static void LogFrameBufferOverflow(const char* Message)
{
	if (g_FrameBufferOverflowLogged) return;
	g_FrameBufferOverflowLogged = true;
	LogFileAdd_Internal(1, Message);
}

// ------------------------------------------------------------------------------------------------
// 1フレーム分の頂点バッファの使用量を戻す
// ------------------------------------------------------------------------------------------------
unsigned int g_GraphicFrameSerial = 1;

// 今のフレームが使う頂点バッファの番号。バッファは FrameSlotCount 個ぶんの大きさで作ってあり、番号ごとに別の領域を使う
UINT g_FrameSlot = 0;

// 今の番号の領域の先頭に、書き込み位置を戻す
static void ResetFrameBufferPositions()
{
	g_TriangleVBUsed = g_FrameSlot * MaxFrameTriangleVertexCount;
	g_LineVBUsed = g_FrameSlot * MaxFrameLineVertexCount;
	g_ImageInstanceVBUsed = g_FrameSlot * MaxFrameImageInstanceCount;
	g_PolyVBUsed = g_FrameSlot * MaxFramePolyVertexCount;
	Polygon3D_ResetFrameBuffer(g_FrameSlot);
	g_FrameBufferOverflowLogged = false;
}

// GPU がすべて完了しているときに呼ぶ( 今の番号の領域を、先頭から使い直す )
void Graphic_ResetFrameBuffers()
{
	g_GraphicFrameSerial++;
	ResetFrameBufferPositions();
	GraphicMaskDraw_ResetFrame();
}

// GPU が前のフレームを実行している間に、次のフレームへ進む( 前のフレームの領域は、まだ GPU が読んでいるので、別の番号の領域を使う )
void Graphic_AdvanceFrame()
{
	g_GraphicFrameSerial++;
	g_FrameSlot = (g_FrameSlot + 1) % FrameSlotCount;
	ResetFrameBufferPositions();
}

// ------------------------------------------------------------------------------------------------
// 今溜めているバッチを実際に発行する
// ------------------------------------------------------------------------------------------------
void FlushCurrentBatch()
{
	// ( 書き込み位置は、1フレームの間だけずらしていく。同じバッファの先頭に書き直すと、
	//   まだ実行されていない前のバッチの頂点まで書き換わってしまう )
	// マスクが有効なら、マスクを使って出す( 前処理、描画、後処理は、mask_draw.cpp。描画の本体は、下の Graphic_FlushBatchNoMask )
	if (g_BatchKind != BatchKind::None && GraphicMask_IsValid()) GraphicMaskDraw_FlushBatch();
	else Graphic_FlushBatchNoMask();
}

// 点、線、三角形の描画に、2D の変換行列を渡す
static void SetPrimitive2DMatrixConstants()
{
	struct { MATRIX Matrix; float ScreenWidth, ScreenHeight; UINT Use; } constants;
	constants.Use = Camera_Get2DMatrix(&constants.Matrix) ? 1 : 0;
	constants.ScreenWidth = (float)g_CurrentTargetWidth;
	constants.ScreenHeight = (float)g_CurrentTargetHeight;
	g_pCmdList->SetGraphicsRoot32BitConstants(2, 19, &constants, 0);
}

// 画像と多角形の描画に、2D の変換行列を渡す
static void SetImage2DMatrixConstants()
{
	MATRIX matrix;
	Camera_Get2DMatrix(&matrix);
	g_pCmdList->SetGraphicsRoot32BitConstants(5, 16, &matrix, 0);
}

// マスクを使わずに、今溜めているバッチを実際に発行する
void Graphic_FlushBatchNoMask()
{
	switch (g_BatchKind)
	{
	case BatchKind::Triangle:
		if (g_TriangleBatchCount != 0)
		{
			// 頂点は、積むときに、GPU のバッファへ直接書いてある( ここでは、描くだけ )
			const UINT count = g_TriangleBatchCount;
			g_TriangleBatchCount = 0;
			if (g_TriangleVBUsed + count > (g_FrameSlot + 1) * MaxFrameTriangleVertexCount)
			{
				LogFrameBufferOverflow("Draw batch dropped: per-frame triangle buffer is full\n");
				break;
			}
			const UINT64 offsetBytes = sizeof(ColorVertex2D) * (UINT64)g_TriangleVBUsed;
			const UINT sizeBytes = (UINT)(sizeof(ColorVertex2D) * count);

			D3D12_VERTEX_BUFFER_VIEW vbv = {};
			vbv.BufferLocation = g_pTriangleVB->GetGPUVirtualAddress() + offsetBytes;
			vbv.SizeInBytes = sizeBytes;
			vbv.StrideInBytes = sizeof(ColorVertex2D);

			g_pCmdList->SetGraphicsRootSignature(g_pDrawRootSignature.Get());
			// Zバッファを使う設定なら、深度バッファも描画先に束ねる( 描き終わったら、深度なしに戻す )
			DrawSettingZBuffer zSetting;
			DrawSetting_GetZBuffer(&zSetting);
			const unsigned long long zKey = DrawSetting_GetZKey2D();
			const bool useDepth = zKey != 0 && Screen_BindTargetWithDepth();
			g_pCmdList->SetPipelineState(GraphicPrimitive_GetPSO(false, g_BatchBlend, g_CurrentTargetFormat, g_CurrentTargetSamples, useDepth ? zKey : 0, Screen_GetBoundDepthFormat(), g_BatchCull));
			Graphic_SetAlphaTestConstants(0, g_BatchAlphaTest);
			g_pCmdList->SetGraphicsRoot32BitConstants(1, 1, &zSetting.DrawZ, 0);
			SetPrimitive2DMatrixConstants();
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
			g_pCmdList->DrawInstanced(count, 1, 0, 0);
			if (useDepth) Screen_RestoreBoundTarget();
			g_TriangleVBUsed += count;
		}
		break;

	case BatchKind::Line:
		if (g_LineBatchCount != 0)
		{
			// 頂点は、積むときに、GPU のバッファへ直接書いてある( ここでは、描くだけ )
			const UINT count = g_LineBatchCount;
			g_LineBatchCount = 0;
			if (g_LineVBUsed + count > (g_FrameSlot + 1) * MaxFrameLineVertexCount)
			{
				LogFrameBufferOverflow("Draw batch dropped: per-frame line buffer is full\n");
				break;
			}
			const UINT64 offsetBytes = sizeof(ColorVertex2D) * (UINT64)g_LineVBUsed;
			const UINT sizeBytes = (UINT)(sizeof(ColorVertex2D) * count);

			D3D12_VERTEX_BUFFER_VIEW vbv = {};
			vbv.BufferLocation = g_pLineVB->GetGPUVirtualAddress() + offsetBytes;
			vbv.SizeInBytes = sizeBytes;
			vbv.StrideInBytes = sizeof(ColorVertex2D);

			g_pCmdList->SetGraphicsRootSignature(g_pDrawRootSignature.Get());
			// Zバッファを使う設定なら、深度バッファも描画先に束ねる( 描き終わったら、深度なしに戻す )
			DrawSettingZBuffer zSetting;
			DrawSetting_GetZBuffer(&zSetting);
			const unsigned long long zKey = DrawSetting_GetZKey2D();
			const bool useDepth = zKey != 0 && Screen_BindTargetWithDepth();
			g_pCmdList->SetPipelineState(GraphicPrimitive_GetPSO(true, g_BatchBlend, g_CurrentTargetFormat, g_CurrentTargetSamples, useDepth ? zKey : 0, Screen_GetBoundDepthFormat()));
			Graphic_SetAlphaTestConstants(0, g_BatchAlphaTest);
			g_pCmdList->SetGraphicsRoot32BitConstants(1, 1, &zSetting.DrawZ, 0);
			SetPrimitive2DMatrixConstants();
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
			g_pCmdList->DrawInstanced(count, 1, 0, 0);
			if (useDepth) Screen_RestoreBoundTarget();
			g_LineVBUsed += count;
		}
		break;

	case BatchKind::Image:
		if (g_ImageInstanceCount != 0)
		{
			const UINT count = g_ImageInstanceCount;
			if (g_ImageInstanceVBUsed + count > (g_FrameSlot + 1) * MaxFrameImageInstanceCount)
			{
				LogFrameBufferOverflow("Draw batch dropped: per-frame image buffer is full\n");
				g_ImageInstanceCount = 0;
				break;
			}
			const UINT64 offsetBytes = sizeof(ImageInstanceData) * (UINT64)g_ImageInstanceVBUsed;
			const UINT sizeBytes = (UINT)(sizeof(ImageInstanceData) * count);

			D3D12_VERTEX_BUFFER_VIEW vbv = {};
			vbv.BufferLocation = g_pImageInstanceVB->GetGPUVirtualAddress() + offsetBytes;
			vbv.SizeInBytes = sizeBytes;
			vbv.StrideInBytes = sizeof(ImageInstanceData);

			g_pCmdList->SetGraphicsRootSignature(g_pImageRootSignature.Get());
			// Zバッファを使う設定なら、深度バッファも描画先に束ねる( 描き終わったら、深度なしに戻す )
			DrawSettingZBuffer zSetting;
			DrawSetting_GetZBuffer(&zSetting);
			const unsigned long long zKey = DrawSetting_GetZKey2D();
			const bool useDepth = zKey != 0 && Screen_BindTargetWithDepth();
			g_pCmdList->SetPipelineState(GraphicImage_GetPSO(g_BatchBlend, g_CurrentTargetFormat, g_CurrentTargetSamples, useDepth ? zKey : 0, Screen_GetBoundDepthFormat(),
				g_BatchImageSimple && g_BatchAlphaTest == 0));
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);

			float screenSize[2] = { (float)g_CurrentTargetWidth, (float)g_CurrentTargetHeight };
			g_pCmdList->SetGraphicsRoot32BitConstants(0, 2, screenSize, 0);
			Graphic_SetAlphaTestConstants(3, g_BatchAlphaTest);
			g_pCmdList->SetGraphicsRoot32BitConstants(4, 1, &zSetting.DrawZ, 0);
			SetImage2DMatrixConstants();

			ID3D12DescriptorHeap* heaps[] = { GraphicImage_GetSrvHeap() };
			g_pCmdList->SetDescriptorHeaps(1, heaps);
			g_pCmdList->SetGraphicsRootDescriptorTable(1, g_BatchImageSrv);
			g_pCmdList->SetGraphicsRootDescriptorTable(2, g_BatchBlendSrv);

			g_pCmdList->DrawInstanced(g_BatchImageVertexCount, count, 0, 0);
			if (useDepth) Screen_RestoreBoundTarget();
			g_ImageInstanceVBUsed += count;
			g_ImageInstanceCount = 0;
		}
		break;

	case BatchKind::Poly:
		if (!g_PolyVertices.empty())
		{
			const UINT count = (UINT)g_PolyVertices.size();
			if (g_PolyVBUsed + count > (g_FrameSlot + 1) * MaxFramePolyVertexCount)
			{
				LogFrameBufferOverflow("Draw batch dropped: per-frame polygon buffer is full\n");
				g_PolyVertices.clear();
				break;
			}
			const UINT64 offsetBytes = sizeof(PolyVertex) * (UINT64)g_PolyVBUsed;
			const UINT sizeBytes = (UINT)(sizeof(PolyVertex) * count);

			void* mapped = nullptr;
			g_pPolyVB->Map(0, nullptr, &mapped);
			memcpy((char*)mapped + offsetBytes, g_PolyVertices.data(), sizeBytes);
			g_pPolyVB->Unmap(0, nullptr);

			D3D12_VERTEX_BUFFER_VIEW vbv = {};
			vbv.BufferLocation = g_pPolyVB->GetGPUVirtualAddress() + offsetBytes;
			vbv.SizeInBytes = sizeBytes;
			vbv.StrideInBytes = sizeof(PolyVertex);

			g_pCmdList->SetGraphicsRootSignature(g_pImageRootSignature.Get());
			// Zバッファを使う設定なら、深度バッファも描画先に束ねる( 描き終わったら、深度なしに戻す )
			DrawSettingZBuffer zSetting;
			DrawSetting_GetZBuffer(&zSetting);
			const unsigned long long zKey = DrawSetting_GetZKey2D();
			const bool useDepth = zKey != 0 && Screen_BindTargetWithDepth();
			g_pCmdList->SetPipelineState(GraphicPoly_GetPSO(g_BatchBlend, g_CurrentTargetFormat, g_CurrentTargetSamples, useDepth ? zKey : 0, Screen_GetBoundDepthFormat(), g_BatchCull));
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);

			float screenSize[2] = { (float)g_CurrentTargetWidth, (float)g_CurrentTargetHeight };
			g_pCmdList->SetGraphicsRoot32BitConstants(0, 2, screenSize, 0);
			Graphic_SetAlphaTestConstants(3, g_BatchAlphaTest);
			g_pCmdList->SetGraphicsRoot32BitConstants(4, 1, &zSetting.DrawZ, 0);
			SetImage2DMatrixConstants();

			ID3D12DescriptorHeap* heaps[] = { GraphicImage_GetSrvHeap() };
			g_pCmdList->SetDescriptorHeaps(1, heaps);
			g_pCmdList->SetGraphicsRootDescriptorTable(1, g_BatchPolySrv);
			// ブレンド画像は使わない( 何か入れておく必要がある )
			g_pCmdList->SetGraphicsRootDescriptorTable(2, g_BatchPolySrv);

			g_pCmdList->DrawInstanced(count, 1, 0, 0);
			if (useDepth) Screen_RestoreBoundTarget();
			g_PolyVBUsed += count;
			g_PolyVertices.clear();
		}
		break;

	case BatchKind::Polygon3D:
		Polygon3D_FlushBatch();
		break;

	default:
		break;
	}

	g_BatchKind = BatchKind::None;
}



