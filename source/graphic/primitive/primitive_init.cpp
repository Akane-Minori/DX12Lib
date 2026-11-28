#include "primitive_internal.h"
#include "../graphic_internal.h"


// ---- 図形描画用 ----
Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pDrawRootSignature;
static Microsoft::WRL::ComPtr<ID3D12PipelineState> g_PrimitivePsoCache[2][2][ScreenFormat_Count][GraphicSampleIndexCount]; // [線か][アルファか][形式][サンプル数]
Microsoft::WRL::ComPtr<ID3D12Resource> g_pTriangleVB;
Microsoft::WRL::ComPtr<ID3D12Resource> g_pLineVB;
UINT g_TriangleVBUsed = 0;
UINT g_LineVBUsed = 0;

std::vector<ColorVertex2D> g_TriangleVertices;
std::vector<ColorVertex2D> g_LineVertices;


// ------------------------------------------------------------------------------------------------
// 図形描画用のルートシグネチャ・PSO・頂点バッファを作る
// ------------------------------------------------------------------------------------------------
static int CreateDrawRootSignatureAndPSOs()
{
	HRESULT hr;

	D3D12_ROOT_SIGNATURE_DESC rsDesc = {};
	rsDesc.NumParameters = 0;
	rsDesc.pParameters = nullptr;
	rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	Microsoft::WRL::ComPtr<ID3DBlob> sigBlob, sigErrorBlob;
	hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &sigErrorBlob);
	if (FAILED(hr)) return -1;

	hr = g_pDevice->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(),
		IID_PPV_ARGS(&g_pDrawRootSignature));
	if (FAILED(hr)) return -1;

	// 裏画面用( RGBA8 )の4つは、ここで作っておく( 失敗をすぐ知るため )。ほかの形式は、使うときに作る
	for (int isLine = 0; isLine < 2; isLine++)
		for (int useAlpha = 0; useAlpha < 2; useAlpha++)
			if (GraphicPrimitive_GetPSO(isLine != 0, useAlpha != 0, ScreenFormat_RGBA8, 1) == nullptr) return -1;

	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC bufDesc = {};
	bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	bufDesc.Width = sizeof(ColorVertex2D) * MaxFrameTriangleVertexCount;
	bufDesc.Height = 1;
	bufDesc.DepthOrArraySize = 1;
	bufDesc.MipLevels = 1;
	bufDesc.SampleDesc.Count = 1;
	bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	hr = g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_pTriangleVB));
	if (FAILED(hr)) return -1;

	bufDesc.Width = sizeof(ColorVertex2D) * MaxFrameLineVertexCount;
	hr = g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_pLineVB));
	if (FAILED(hr)) return -1;

	return 0;
}


// ------------------------------------------------------------------------------------------------
// 初期化
// ------------------------------------------------------------------------------------------------
int GraphicPrimitive_Init()
{
	if (CreateDrawRootSignatureAndPSOs() != 0) return -1;
	return 0;
}


// ------------------------------------------------------------------------------------------------
// 描画設定(PSO)を取得する。形式ごとに、初めて使うときに作る
// ------------------------------------------------------------------------------------------------
static const D3D12_INPUT_ELEMENT_DESC g_PrimitiveInputLayout[] = {
	{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 8,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
};

ID3D12PipelineState* GraphicPrimitive_GetPSO(bool IsLine, bool UseAlpha, ScreenFormat Format, int Samples)
{
	const int sampleIndex = Graphic_SampleIndex(Samples);
	if ((int)Format < 0 || Format >= ScreenFormat_Count || sampleIndex < 0) return nullptr;
	Microsoft::WRL::ComPtr<ID3D12PipelineState>& slot = g_PrimitivePsoCache[IsLine ? 1 : 0][UseAlpha ? 1 : 0][Format][sampleIndex];
	if (slot) return slot.Get();

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_pDrawRootSignature.Get();
	psoDesc.VS = { g_PrimitiveVS, sizeof(g_PrimitiveVS) };
	psoDesc.PS = { g_PrimitivePS, sizeof(g_PrimitivePS) };
	psoDesc.InputLayout = { g_PrimitiveInputLayout, _countof(g_PrimitiveInputLayout) };
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = Graphic_FormatToDxgi(Format);
	psoDesc.SampleDesc.Count = Samples;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	psoDesc.DepthStencilState.DepthEnable = FALSE;
	psoDesc.DepthStencilState.StencilEnable = FALSE;
	psoDesc.PrimitiveTopologyType = IsLine ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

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
		MessageBoxA(nullptr, "図形描画用PSOの作成に失敗", "PSOエラー", MB_OK);
		return nullptr;
	}
	return slot.Get();
}
