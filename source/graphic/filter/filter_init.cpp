#include <cmath>
#include "filter_internal.h"
#include "../image/image.h"
#include "../image/image_internal.h"
#include "../screen/screen_internal.h"
#include "filter_vs.h"
#include "filter_ps.h"
#include "filter_gauss4_ps.h"
#include "filter_gauss8_ps.h"
#include "filter_gauss16_ps.h"
#include "filter_blend_0_ps.h"
#include "filter_blend_1_ps.h"
#include "filter_blend_2_ps.h"
#include "filter_blend_3_ps.h"
#include "filter_blend_4_ps.h"
#include "filter_blend_5_ps.h"
#include "filter_blend_6_ps.h"
#include "filter_blend_7_ps.h"
#include "filter_blend_8_ps.h"
#include "filter_blend_9_ps.h"
#include "filter_blend_10_ps.h"
#include "filter_blend_11_ps.h"
#include "filter_blend_12_ps.h"
#include "filter_blend_13_ps.h"
#include "filter_blend_14_ps.h"
#include "filter_blend_15_ps.h"
#include "filter_blend_16_ps.h"
#include "filter_blend_34_ps.h"
#include "filter_simple_0_ps.h"
#include "filter_simple_4_ps.h"
#include "filter_simple_5_ps.h"
#include "filter_simple_6_ps.h"
#include "filter_simple_7_ps.h"
#include "filter_simple_8_ps.h"
#include "filter_simple_10_ps.h"
#include "filter_simple_12_ps.h"
#include "filter_simple_13_ps.h"
#include "filter_simple_21_ps.h"

Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pFilterRootSignature;
// 種類( 0 通常、1 半透明で重ねる、2〜4 ガウス専用( 重みの数 4、8、16 )、
//       5〜22 ブレンド専用( BlendTypes の順 )、23〜32 単純なフィルター専用( SimpleTypes の順 ) )
static const int KindGauss = 2;
static const int KindBlend = 5;
static const int KindSimple = 23;
static const int FilterKindCount = 33;
static const int BlendTypes[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 34 };
static const int SimpleTypes[] = { 0, 4, 5, 6, 7, 8, 10, 12, 13, 21 };
static const int BlendTypeCount = (int)(sizeof(BlendTypes) / sizeof(BlendTypes[0]));
static const int SimpleTypeCount = (int)(sizeof(SimpleTypes) / sizeof(SimpleTypes[0]));
struct PsBlob { const void* pData; size_t Size; };
#define PS_BLOB(v) { v, sizeof(v) }
// 種類の順に、ピクセルシェーダーを並べた表
static const PsBlob g_FilterPsTable[FilterKindCount] =
{
	PS_BLOB(g_FilterPS), PS_BLOB(g_FilterPS),
	PS_BLOB(g_FilterGauss4PS), PS_BLOB(g_FilterGauss8PS), PS_BLOB(g_FilterGauss16PS),
	PS_BLOB(g_FilterBlend0PS),
	PS_BLOB(g_FilterBlend1PS),
	PS_BLOB(g_FilterBlend2PS),
	PS_BLOB(g_FilterBlend3PS),
	PS_BLOB(g_FilterBlend4PS),
	PS_BLOB(g_FilterBlend5PS),
	PS_BLOB(g_FilterBlend6PS),
	PS_BLOB(g_FilterBlend7PS),
	PS_BLOB(g_FilterBlend8PS),
	PS_BLOB(g_FilterBlend9PS),
	PS_BLOB(g_FilterBlend10PS),
	PS_BLOB(g_FilterBlend11PS),
	PS_BLOB(g_FilterBlend12PS),
	PS_BLOB(g_FilterBlend13PS),
	PS_BLOB(g_FilterBlend14PS),
	PS_BLOB(g_FilterBlend15PS),
	PS_BLOB(g_FilterBlend16PS),
	PS_BLOB(g_FilterBlend34PS),
	PS_BLOB(g_FilterSimple0PS),
	PS_BLOB(g_FilterSimple4PS),
	PS_BLOB(g_FilterSimple5PS),
	PS_BLOB(g_FilterSimple6PS),
	PS_BLOB(g_FilterSimple7PS),
	PS_BLOB(g_FilterSimple8PS),
	PS_BLOB(g_FilterSimple10PS),
	PS_BLOB(g_FilterSimple12PS),
	PS_BLOB(g_FilterSimple13PS),
	PS_BLOB(g_FilterSimple21PS),
};
static Microsoft::WRL::ComPtr<ID3D12PipelineState> g_FilterPsoCache[FilterKindCount][ScreenFormat_Count];

// 作業用の画面( スロットごとに1枚。大きさの余裕を持たせて、作り直しを減らす )
static const int WorkSlotCount = 3;
static int g_WorkHandle[WorkSlotCount] = { -1, -1, -1 };
static int g_WorkWidth[WorkSlotCount] = {};
static int g_WorkHeight[WorkSlotCount] = {};
static ScreenFormat g_WorkFormat[WorkSlotCount] = {};

// レベル補正のガンマの表( 本家と同じ。256 x 1 の画像。ガンマが変わったときだけ作り直す )
static int g_GammaHandle = -1;
static float g_PrevGamma = 0.0f;

// ルート定数の個数
static const UINT FilterConstantDwords = sizeof(FilterConstants) / 4;

int GraphicFilter_Init()
{
	// ルート定数(b0)、元画像(t0)、ブレンド画像など(t1)
	D3D12_ROOT_PARAMETER rootParams[3] = {};
	rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	rootParams[0].Constants.ShaderRegister = 0;
	rootParams[0].Constants.Num32BitValues = FilterConstantDwords;
	rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	D3D12_DESCRIPTOR_RANGE srvRanges[2] = {};
	for (UINT i = 0; i < 2; i++)
	{
		srvRanges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		srvRanges[i].NumDescriptors = 1;
		srvRanges[i].BaseShaderRegister = i;
		rootParams[1 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		rootParams[1 + i].DescriptorTable.NumDescriptorRanges = 1;
		rootParams[1 + i].DescriptorTable.pDescriptorRanges = &srvRanges[i];
		rootParams[1 + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	}

	// 静的サンプラー：s0 = 点、s1 = 線形
	D3D12_STATIC_SAMPLER_DESC samplers[2] = {};
	const D3D12_FILTER filters[2] = { D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_FILTER_MIN_MAG_MIP_LINEAR };
	for (UINT i = 0; i < 2; i++)
	{
		samplers[i].Filter = filters[i];
		samplers[i].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		samplers[i].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		samplers[i].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		samplers[i].MaxLOD = D3D12_FLOAT32_MAX;
		samplers[i].ShaderRegister = i;
		samplers[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	}

	D3D12_ROOT_SIGNATURE_DESC rsDesc = {};
	rsDesc.NumParameters = 3;
	rsDesc.pParameters = rootParams;
	rsDesc.NumStaticSamplers = 2;
	rsDesc.pStaticSamplers = samplers;
	rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

	Microsoft::WRL::ComPtr<ID3DBlob> sigBlob, errorBlob;
	HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errorBlob);
	if (FAILED(hr))
	{
		const wchar_t* msg = L"詳細不明";
		if (errorBlob) msg = (const wchar_t*)errorBlob->GetBufferPointer();
		MessageBoxW(nullptr, msg, L"フィルター用 SerializeRootSignature 失敗", MB_OK);
		return -1;
	}
	hr = g_pDevice->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&g_pFilterRootSignature));
	if (FAILED(hr)) return -1;

	// 裏画面用( RGBA8 )は、ここで作っておく( 失敗をすぐ知るため )
	if (GraphicFilter_GetPSO(false, ScreenFormat_RGBA8) == nullptr || GraphicFilter_GetPSO(true, ScreenFormat_RGBA8) == nullptr) return -1;
	return 0;
}

void GraphicFilter_End()
{
	// 作業用の画面は、画像ハンドルの終了処理で解放される
	for (int i = 0; i < WorkSlotCount; i++) g_WorkHandle[i] = -1;
	g_GammaHandle = -1;
	for (int a = 0; a < FilterKindCount; a++)
		for (int f = 0; f < ScreenFormat_Count; f++) g_FilterPsoCache[a][f].Reset();
	g_pFilterRootSignature.Reset();
}

static ID3D12PipelineState* GetPsoBase(int Kind, ScreenFormat Format)
{
	if ((int)Format < 0 || Format >= ScreenFormat_Count || Kind < 0 || Kind >= FilterKindCount) return nullptr;
	const bool UseAlpha = Kind == 1;
	Microsoft::WRL::ComPtr<ID3D12PipelineState>& slot = g_FilterPsoCache[Kind][Format];
	if (slot) return slot.Get();

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_pFilterRootSignature.Get();
	psoDesc.VS = { g_FilterVS, sizeof(g_FilterVS) };
	psoDesc.PS = { g_FilterPsTable[Kind].pData, g_FilterPsTable[Kind].Size };
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = Graphic_FormatToDxgi(Format);
	psoDesc.SampleDesc.Count = 1;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	psoDesc.DepthStencilState.DepthEnable = FALSE;
	psoDesc.DepthStencilState.StencilEnable = FALSE;

	D3D12_RENDER_TARGET_BLEND_DESC rtBlend = {};
	rtBlend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	if (UseAlpha)
	{
		rtBlend.BlendEnable = TRUE;
		rtBlend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
		rtBlend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
		rtBlend.BlendOp = D3D12_BLEND_OP_ADD;
		rtBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
		rtBlend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
		rtBlend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	}
	psoDesc.BlendState.RenderTarget[0] = rtBlend;

	const HRESULT hr = g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&slot));
	if (FAILED(hr))
	{
		MessageBoxA(nullptr, "フィルター用PSOの作成に失敗", "PSOエラー", MB_OK);
		return nullptr;
	}
	return slot.Get();
}

ID3D12PipelineState* GraphicFilter_GetPSO(bool UseAlpha, ScreenFormat Format)
{
	return GetPsoBase(UseAlpha ? 1 : 0, Format);
}

ID3D12PipelineState* GraphicFilter_GetGaussPSO(ScreenFormat Format, int WeightNum)
{
	return GetPsoBase(KindGauss + (WeightNum <= 4 ? 0 : (WeightNum <= 8 ? 1 : 2)), Format);
}

// ブレンドの Mode( 100〜 )から、種類( 乗算済みアルファ用を通常用に直した番号 )を求める( filter.hlsl の DoBlendT の type と同じ )
static int BlendTypeOf(int Mode)
{
	int type = Mode - 100;
	// 乗算済みアルファ用( 17〜33 ) → 通常用( 0〜16 )と同じ式
	if (type >= 17 && type <= 33) type -= 17;
	// PMA_MASK
	if (type == 35) type = 34;
	return type;
}

// 単純なフィルターの Mode から、種類を求める
static int SimpleTypeOf(int Mode)
{
	// 乗算済みアルファ用( 22〜30 )は、通常用と同じ式
	return (Mode >= 22 && Mode <= 30) ? Mode - 19 : Mode;
}

ID3D12PipelineState* GraphicFilter_GetBlendPSO(ScreenFormat Format, int Mode)
{
	const int type = BlendTypeOf(Mode);
	// 知らない種類は、通常( 0 )と同じ( 式の最後が、ブレンド画像の色 )
	int index = 0;
	for (int i = 0; i < BlendTypeCount; i++)
		if (BlendTypes[i] == type) index = i;
	return GetPsoBase(KindBlend + index, Format);
}

ID3D12PipelineState* GraphicFilter_GetSimplePSO(ScreenFormat Format, int Mode)
{
	const int type = SimpleTypeOf(Mode);
	for (int i = 0; i < SimpleTypeCount; i++)
		if (SimpleTypes[i] == type) return GetPsoBase(KindSimple + i, Format);
	return nullptr;
}

// 単純なフィルター専用のシェーダーで処理できる Mode か( filter.hlsl の IsSimpleFilterType と同じ対象 )
bool GraphicFilter_IsSimpleFilterMode(int Mode)
{
	const int type = SimpleTypeOf(Mode);
	for (int i = 0; i < SimpleTypeCount; i++)
		if (SimpleTypes[i] == type) return true;
	return false;
}

bool GraphicFilter_IsLevelMode(int Mode)
{
	return SimpleTypeOf(Mode) == 7;
}

GraphicHandleData* GraphicFilter_GetGammaTable(float Gamma)
{
	GraphicHandleData* pData = g_GammaHandle >= 0 ? GraphicImage_Find(g_GammaHandle) : nullptr;
	bool always = false;
	if (pData == nullptr)
	{
		// 無い、または InitGraph などで無効になっていた
		g_GammaHandle = MakeGraph(256, 1);
		if (g_GammaHandle < 0) return nullptr;
		pData = GraphicImage_Find(g_GammaHandle);
		if (pData == nullptr) return nullptr;
		always = true;
	}
	if (always || std::fabs(g_PrevGamma - Gamma) > 0.0001f)
	{
		unsigned char table[256 * 4];
		const float gammaRev = 1.0f / Gamma;
		for (int i = 0; i < 256; i++)
		{
			const float param = std::pow((float)i / 255.0f, gammaRev) * 255.0f;
			const unsigned char v = param > 255.0f ? 255 : (unsigned char)param;
			table[i * 4 + 0] = v;
			table[i * 4 + 1] = v;
			table[i * 4 + 2] = v;
			table[i * 4 + 3] = v;
		}
		if (GraphicImage_UpdateRegion(g_GammaHandle, 0, 0, 256, 1, table, 256 * 4) != 0) return nullptr;
		g_PrevGamma = Gamma;
	}
	return pData;
}

int GraphicFilter_GetWorkScreen(int Slot, int Width, int Height, ScreenFormat Format)
{
	if (Slot < 0 || Slot >= WorkSlotCount || Width <= 0 || Height <= 0) return -1;

	// 今の画面が使えるか( 無効になっていたり( InitGraph など )、足りなかったり、形式が違えば、作り直す )
	GraphicHandleData* pCurrent = g_WorkHandle[Slot] >= 0 ? GraphicImage_Find(g_WorkHandle[Slot]) : nullptr;
	if (pCurrent != nullptr && g_WorkWidth[Slot] >= Width && g_WorkHeight[Slot] >= Height && g_WorkFormat[Slot] == Format)
		return g_WorkHandle[Slot];
	if (pCurrent != nullptr) DeleteGraph(g_WorkHandle[Slot]);
	g_WorkHandle[Slot] = -1;

	// 大きさは 64 の倍数に切り上げる( 少しずつ大きくなる使い方での、作り直しを減らす )
	const int w = (Width + 63) / 64 * 64;
	const int h = (Height + 63) / 64 * 64;
	const int handle = Screen_MakeWithFormat(w, h, TRUE, Format, 1);
	if (handle < 0) return -1;
	g_WorkHandle[Slot] = handle;
	g_WorkWidth[Slot] = w;
	g_WorkHeight[Slot] = h;
	g_WorkFormat[Slot] = Format;
	return handle;
}
