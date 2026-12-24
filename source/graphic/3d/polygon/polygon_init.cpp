// 3D の図形描画のパイプライン( ルートシグネチャ、PSO、頂点バッファ )

#include <map>
#include <tuple>

#include "../../graphic_internal.h"
#include "../../screen/screen_internal.h"
#include "../../draw_setting/draw_setting.h"
#include "../../draw_setting/draw_setting_internal.h"
#include "../../primitive/primitive_internal.h"    // ピクセルシェーダーは、2D の図形描画と同じもの
#include "../3d_internal.h"
#include "polygon_3d_vs.h"
#include "polygon_3d_light_vs.h"
#include "polygon_3d_tex_vs.h"
#include "polygon_3d_tex_ps.h"
#include "polygon_3d_tex_ps_1.h"
#include "polygon_3d_tex_ps_2.h"
#include "polygon_3d_tex_ps_3.h"
#include "polygon_3d_tex_ps_4.h"
#include "polygon_3d_tex_ps_5.h"
#include "polygon_3d_tex_ps_6.h"

static Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pLightRootSignature;
static Microsoft::WRL::ComPtr<ID3D12Resource> g_pLightBuffer;
unsigned char *g_pPolygon3DLightMapped = nullptr;
static Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pTexRootSignature;

ID3D12RootSignature *Polygon3D_GetTexRootSignature()
{
	return g_pTexRootSignature.Get();
}

// 画像を貼るときのルートシグネチャ。0：アルファテスト( b1 )、1：定数( b2 )、2：画像( t0 )。サンプラーは、点、線形、異方性
static int CreateTexRootSignature()
{
	D3D12_DESCRIPTOR_RANGE range = {};
	range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	range.NumDescriptors = 1;

	D3D12_ROOT_PARAMETER params[3] = {};
	params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	params[0].Constants.ShaderRegister = 1;
	params[0].Constants.Num32BitValues = 2;
	params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	params[1].Descriptor.ShaderRegister = 2;
	params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	params[2].DescriptorTable.NumDescriptorRanges = 1;
	params[2].DescriptorTable.pDescriptorRanges = &range;
	params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	const D3D12_FILTER filters[3] = { D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_FILTER_ANISOTROPIC };
	D3D12_STATIC_SAMPLER_DESC samplers[3] = {};
	for (UINT i = 0; i < 3; i++)
	{
		samplers[i].Filter = filters[i];
		samplers[i].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		samplers[i].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		samplers[i].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		samplers[i].MaxAnisotropy = 16;
		samplers[i].MaxLOD = D3D12_FLOAT32_MAX;
		samplers[i].ShaderRegister = i;
		samplers[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	}

	D3D12_ROOT_SIGNATURE_DESC desc = {};
	desc.NumParameters = 3;
	desc.pParameters = params;
	desc.NumStaticSamplers = 3;
	desc.pStaticSamplers = samplers;
	desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	Microsoft::WRL::ComPtr<ID3DBlob> blob, errorBlob;
	if (FAILED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errorBlob))) return -1;
	if (FAILED(g_pDevice->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&g_pTexRootSignature)))) return -1;
	return 0;
}

// 描画の種類に合った、画像を貼るピクセルシェーダー
static D3D12_SHADER_BYTECODE SelectTexPS(int Blend)
{
	switch (Graphic_GetBlendRenderType(Blend))
	{
	case 1: return { g_Polygon3DTexPS1, sizeof(g_Polygon3DTexPS1) };
	case 2: return { g_Polygon3DTexPS2, sizeof(g_Polygon3DTexPS2) };
	case 3: return { g_Polygon3DTexPS3, sizeof(g_Polygon3DTexPS3) };
	case 4: return { g_Polygon3DTexPS4, sizeof(g_Polygon3DTexPS4) };
	case 5: return { g_Polygon3DTexPS5, sizeof(g_Polygon3DTexPS5) };
	case 6: return { g_Polygon3DTexPS6, sizeof(g_Polygon3DTexPS6) };
	default: return { g_Polygon3DTexPS, sizeof(g_Polygon3DTexPS) };
	}
}

ID3D12RootSignature *Polygon3D_GetLightRootSignature()
{
	return g_pLightRootSignature.Get();
}

ID3D12Resource *Polygon3D_GetLightBuffer()
{
	return g_pLightBuffer.Get();
}

static Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pPolygon3DRootSignature;
static Microsoft::WRL::ComPtr<ID3D12Resource> g_pPolygon3DVB;
Polygon3DVertex *g_pPolygon3DVBMapped = nullptr;

// キー：[図形の種類][ブレンドの種類][形式][サンプル数][ZKey][Zバッファの形式][カリング]
static std::map<std::tuple<int, int, int, int, unsigned long long, int, int>, Microsoft::WRL::ComPtr<ID3D12PipelineState>> g_Polygon3DPsoCache;

ID3D12RootSignature *Polygon3D_GetRootSignature()
{
	return g_pPolygon3DRootSignature.Get();
}

ID3D12Resource *Polygon3D_GetVertexBuffer()
{
	return g_pPolygon3DVB.Get();
}

int Polygon3D_Init()
{
	// 前のデバイスで作ったものは、使わない
	g_Polygon3DPsoCache.clear();
	PolygonShader_Initialize();
	g_pPolygon3DVBMapped = nullptr;

	// b0：アルファテスト( ピクセルシェーダー )、b1：ワールド、ビュー、射影の行列( 頂点シェーダー )
	D3D12_ROOT_PARAMETER params[2] = {};
	params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	params[0].Constants.ShaderRegister = 0;
	params[0].Constants.Num32BitValues = 2;
	params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	params[1].Constants.ShaderRegister = 1;
	params[1].Constants.Num32BitValues = 40;
	params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

	D3D12_ROOT_SIGNATURE_DESC rsDesc = {};
	rsDesc.NumParameters = 2;
	rsDesc.pParameters = params;
	rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	Microsoft::WRL::ComPtr<ID3DBlob> blob, errorBlob;
	if (FAILED(D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errorBlob))) return -1;
	if (FAILED(g_pDevice->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&g_pPolygon3DRootSignature)))) return -1;

	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC bufDesc = {};
	bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	bufDesc.Width = (UINT64)sizeof(Polygon3DVertex) * MaxFramePolygon3DVertexCount * FrameSlotCount;
	bufDesc.Height = 1;
	bufDesc.DepthOrArraySize = 1;
	bufDesc.MipLevels = 1;
	bufDesc.SampleDesc.Count = 1;
	bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	if (FAILED(g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_pPolygon3DVB)))) return -1;

	// Map したままにする。CPU からは読まない
	const D3D12_RANGE noRead = { 0, 0 };
	void *mapped = nullptr;
	if (FAILED(g_pPolygon3DVB->Map(0, &noRead, &mapped))) return -1;
	g_pPolygon3DVBMapped = (Polygon3DVertex *)mapped;
	g_Polygon3DVBUsed = 0;

	// ライティング用は、b1 の代わりに、定数バッファ( b2 )を使う
	params[1] = {};
	params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	params[1].Descriptor.ShaderRegister = 2;
	params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	blob.Reset();
	if (FAILED(D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errorBlob))) return -1;
	if (FAILED(g_pDevice->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&g_pLightRootSignature)))) return -1;

	bufDesc.Width = (UINT64)Polygon3DLightBytesPerFrame * FrameSlotCount;
	if (FAILED(g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_pLightBuffer)))) return -1;
	if (FAILED(g_pLightBuffer->Map(0, &noRead, &mapped))) return -1;
	g_pPolygon3DLightMapped = (unsigned char *)mapped;

	if (CreateTexRootSignature() != 0) return -1;

	// 裏画面用の三角形の PSO は、ここで作っておく( 失敗をすぐ知るため )
	if (Polygon3D_GetPSO(Polygon3DType_Triangle, RenderBlend_None, ScreenFormat_RGBA8, 1, 0, 0, 0) == nullptr) return -1;

	return 0;
}

ID3D12PipelineState *Polygon3D_GetPSO(int Type, int Blend, int Format, int Samples, unsigned long long ZKey, int DepthFormat, int Cull, int Lit)
{
	Microsoft::WRL::ComPtr<ID3D12PipelineState> &slot = g_Polygon3DPsoCache[std::make_tuple(Type + Lit * 16, Blend, Format, Samples, ZKey, DepthFormat, Cull)];
	if (slot) return slot.Get();

	static const D3D12_INPUT_ELEMENT_DESC layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_B8G8R8A8_UNORM,  0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};

	static const D3D12_INPUT_ELEMENT_DESC lightLayout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_B8G8R8A8_UNORM,  0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",    1, DXGI_FORMAT_B8G8R8A8_UNORM,  0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};

	static const D3D12_INPUT_ELEMENT_DESC texLayout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_B8G8R8A8_UNORM,  0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",    1, DXGI_FORMAT_B8G8R8A8_UNORM,  0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_pPolygon3DRootSignature.Get();
	psoDesc.VS = { g_Polygon3DVS, sizeof(g_Polygon3DVS) };
	psoDesc.PS = GraphicPrimitive_SelectPS(Blend);
	psoDesc.InputLayout = { layout, _countof(layout) };
	if (Lit == 1)
	{
		psoDesc.pRootSignature = g_pLightRootSignature.Get();
		psoDesc.VS = { g_Polygon3DLightVS, sizeof(g_Polygon3DLightVS) };
		psoDesc.InputLayout = { lightLayout, _countof(lightLayout) };
	}
	else if (Lit == 2)
	{
		psoDesc.pRootSignature = g_pTexRootSignature.Get();
		psoDesc.VS = { g_Polygon3DTexVS, sizeof(g_Polygon3DTexVS) };
		psoDesc.PS = SelectTexPS(Blend);
		psoDesc.InputLayout = { texLayout, _countof(texLayout) };
	}
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = Graphic_FormatToDxgi((ScreenFormat)Format);
	psoDesc.SampleDesc.Count = Samples;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	// 右回りが表。1 は裏( 左回り )、2 は表( 右回り )を消す
	psoDesc.RasterizerState.CullMode = Cull == 1 ? D3D12_CULL_MODE_BACK : Cull == 2 ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE;
	psoDesc.RasterizerState.DepthClipEnable = TRUE;
	psoDesc.DepthStencilState.DepthEnable = FALSE;
	psoDesc.DepthStencilState.StencilEnable = FALSE;
	if (ZKey != 0)
	{
		bool write = false;
		int cmpType = DX_CMP_LESSEQUAL;
		int bias = 0;
		DrawSetting_DecodeZKey(ZKey, &write, &cmpType, &bias);
		psoDesc.DSVFormat = Screen_DepthFormatOf(DepthFormat);
		psoDesc.DepthStencilState.DepthEnable = TRUE;
		psoDesc.DepthStencilState.DepthWriteMask = write ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
		psoDesc.DepthStencilState.DepthFunc = (D3D12_COMPARISON_FUNC)cmpType;
		psoDesc.RasterizerState.DepthBias = bias;
	}
	psoDesc.PrimitiveTopologyType = Type == Polygon3DType_Point ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT
		: Type == Polygon3DType_Line ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.BlendState.RenderTarget[0] = Graphic_MakeBlendDesc(Blend);

	if (FAILED(g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&slot))))
	{
		MessageBoxA(nullptr, "3D図形描画用PSOの作成に失敗", "PSOエラー", MB_OK);
		return nullptr;
	}
	return slot.Get();
}



