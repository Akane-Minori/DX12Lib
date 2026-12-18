#include "filter_internal.h"
#include "../image/image.h"
#include "../image/image_internal.h"
#include "../screen/screen_internal.h"
#include "filter_vs.h"
#include "filter_ps.h"

Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pFilterRootSignature;
// [アルファか][形式]
static Microsoft::WRL::ComPtr<ID3D12PipelineState> g_FilterPsoCache[2][ScreenFormat_Count];

// 作業用の画面( スロットごとに1枚。大きさの余裕を持たせて、作り直しを減らす )
static const int WorkSlotCount = 3;
static int g_WorkHandle[WorkSlotCount] = { -1, -1, -1 };
static int g_WorkWidth[WorkSlotCount] = {};
static int g_WorkHeight[WorkSlotCount] = {};
static ScreenFormat g_WorkFormat[WorkSlotCount] = {};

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
	for (int a = 0; a < 2; a++)
		for (int f = 0; f < ScreenFormat_Count; f++) g_FilterPsoCache[a][f].Reset();
	g_pFilterRootSignature.Reset();
}

ID3D12PipelineState* GraphicFilter_GetPSO(bool UseAlpha, ScreenFormat Format)
{
	if ((int)Format < 0 || Format >= ScreenFormat_Count) return nullptr;
	Microsoft::WRL::ComPtr<ID3D12PipelineState>& slot = g_FilterPsoCache[UseAlpha ? 1 : 0][Format];
	if (slot) return slot.Get();

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_pFilterRootSignature.Get();
	psoDesc.VS = { g_FilterVS, sizeof(g_FilterVS) };
	psoDesc.PS = { g_FilterPS, sizeof(g_FilterPS) };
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

