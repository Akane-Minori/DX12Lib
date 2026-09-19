#include "primitive_internal.h"
#include "../graphic_internal.h"


// ---- 図形描画用 ----
Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pDrawRootSignature;
Microsoft::WRL::ComPtr<ID3D12PipelineState> g_pTrianglePSO, g_pTrianglePSO_Alpha;
Microsoft::WRL::ComPtr<ID3D12PipelineState> g_pLinePSO, g_pLinePSO_Alpha;
Microsoft::WRL::ComPtr<ID3D12Resource> g_pTriangleVB;
Microsoft::WRL::ComPtr<ID3D12Resource> g_pLineVB;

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

	D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 8,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_pDrawRootSignature.Get();
	psoDesc.VS = { g_PrimitiveVS, sizeof(g_PrimitiveVS) };
	psoDesc.PS = { g_PrimitivePS, sizeof(g_PrimitivePS) };
	psoDesc.InputLayout = { inputLayout, _countof(inputLayout) };
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
	psoDesc.SampleDesc.Count = 1;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	psoDesc.DepthStencilState.DepthEnable = FALSE;
	psoDesc.DepthStencilState.StencilEnable = FALSE;

	D3D12_RENDER_TARGET_BLEND_DESC rtBlend = {};
	rtBlend.BlendEnable = FALSE;
	rtBlend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	psoDesc.BlendState.RenderTarget[0] = rtBlend;

	D3D12_RENDER_TARGET_BLEND_DESC rtBlendAlpha = {};
	rtBlendAlpha.BlendEnable = TRUE;
	rtBlendAlpha.SrcBlend = D3D12_BLEND_SRC_ALPHA;
	rtBlendAlpha.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	rtBlendAlpha.BlendOp = D3D12_BLEND_OP_ADD;
	rtBlendAlpha.SrcBlendAlpha = D3D12_BLEND_ONE;
	rtBlendAlpha.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
	rtBlendAlpha.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	rtBlendAlpha.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	hr = g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&g_pTrianglePSO));
	if (FAILED(hr)) return -1;

	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
	hr = g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&g_pLinePSO));
	if (FAILED(hr)) return -1;

	psoDesc.BlendState.RenderTarget[0] = rtBlendAlpha;

	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	hr = g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&g_pTrianglePSO_Alpha));
	if (FAILED(hr)) MessageBoxA(nullptr, "g_pTrianglePSO_Alphaの作成に失敗", "PSOエラー", MB_OK);

	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
	hr = g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&g_pLinePSO_Alpha));
	if (FAILED(hr)) MessageBoxA(nullptr, "g_pLinePSO_Alphaの作成に失敗", "PSOエラー", MB_OK);

	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC bufDesc = {};
	bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	bufDesc.Width = sizeof(ColorVertex2D) * MaxPrimitiveVertexCount;
	bufDesc.Height = 1;
	bufDesc.DepthOrArraySize = 1;
	bufDesc.MipLevels = 1;
	bufDesc.SampleDesc.Count = 1;
	bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	hr = g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_pTriangleVB));
	if (FAILED(hr)) return -1;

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