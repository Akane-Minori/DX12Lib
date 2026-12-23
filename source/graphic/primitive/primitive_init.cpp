#include "primitive_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen_internal.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include <map>
#include <tuple>


// ---- 図形描画用 ----
Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pDrawRootSignature;
// [線か][ブレンドの種類][形式][サンプル数]
static Microsoft::WRL::ComPtr<ID3D12PipelineState> g_PrimitivePsoCache[2][RenderBlend_Count][ScreenFormat_Count][GraphicSampleIndexCount];
// Zバッファを使う PSO( 設定の組み合わせが多いので、使うときに作って、map に入れる )。キー：[線か][ブレンドの種類][形式][サンプル数][ZKey][Zバッファの形式]
static std::map<std::tuple<int, int, int, int, unsigned long long, int, int>, Microsoft::WRL::ComPtr<ID3D12PipelineState>> g_PrimitiveZPsoCache;
Microsoft::WRL::ComPtr<ID3D12Resource> g_pTriangleVB;
Microsoft::WRL::ComPtr<ID3D12Resource> g_pLineVB;
UINT g_TriangleVBUsed = 0;
UINT g_LineVBUsed = 0;

ColorVertex2D* g_pTriangleVBMapped = nullptr;
ColorVertex2D* g_pLineVBMapped = nullptr;
UINT g_TriangleBatchCount = 0;
UINT g_LineBatchCount = 0;


// ------------------------------------------------------------------------------------------------
// 図形描画用のルートシグネチャ・PSO・頂点バッファを作る
// ------------------------------------------------------------------------------------------------
static int CreateDrawRootSignatureAndPSOs()
{
	HRESULT hr;

	// ルート定数(b0)：アルファテスト( モード、値 )。ピクセルシェーダーで使う
	D3D12_ROOT_PARAMETER rootParams[3] = {};
	rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	rootParams[0].Constants.ShaderRegister = 0;
	rootParams[0].Constants.RegisterSpace = 0;
	rootParams[0].Constants.Num32BitValues = 2;
	rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	// ルート定数(b1)：2D描画のZ値( SetDrawZ )。頂点シェーダーで使う
	rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	rootParams[1].Constants.ShaderRegister = 1;
	rootParams[1].Constants.RegisterSpace = 0;
	rootParams[1].Constants.Num32BitValues = 1;
	rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

	// ルート定数(b2)：2D描画の変換行列( SetTransformTo2D )と、描画先の大きさ、行列を使うか
	rootParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	rootParams[2].Constants.ShaderRegister = 2;
	rootParams[2].Constants.RegisterSpace = 0;
	rootParams[2].Constants.Num32BitValues = 19;
	rootParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

	D3D12_ROOT_SIGNATURE_DESC rsDesc = {};
	rsDesc.NumParameters = 3;
	rsDesc.pParameters = rootParams;
	rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	Microsoft::WRL::ComPtr<ID3DBlob> sigBlob, sigErrorBlob;
	hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &sigErrorBlob);
	if (FAILED(hr)) return -1;

	hr = g_pDevice->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(),
		IID_PPV_ARGS(&g_pDrawRootSignature));
	if (FAILED(hr)) return -1;

	// 裏画面用( RGBA8 )は、線か・ブレンドの種類ごとに、ここで作っておく( 失敗をすぐ知るため )。ほかの形式は、使うときに作る
	static const int preWarmBlends[] = { RenderBlend_None, RenderBlend_Alpha, RenderBlend_Add, RenderBlend_Sub, RenderBlend_Mul, RenderBlend_DestColor };
	for (int isLine = 0; isLine < 2; isLine++)
		for (int blend : preWarmBlends)
			if (GraphicPrimitive_GetPSO(isLine != 0, blend, ScreenFormat_RGBA8, 1) == nullptr) return -1;

	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC bufDesc = {};
	bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	bufDesc.Width = (UINT64)sizeof(ColorVertex2D) * MaxFrameTriangleVertexCount * FrameSlotCount;
	bufDesc.Height = 1;
	bufDesc.DepthOrArraySize = 1;
	bufDesc.MipLevels = 1;
	bufDesc.SampleDesc.Count = 1;
	bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	hr = g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_pTriangleVB));
	if (FAILED(hr)) return -1;

	bufDesc.Width = (UINT64)sizeof(ColorVertex2D) * MaxFrameLineVertexCount * FrameSlotCount;
	hr = g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_pLineVB));
	if (FAILED(hr)) return -1;

	// アップロードヒープは、Map したままにできる( バッファの解放で、Map も解ける )。CPU からは読まない
	const D3D12_RANGE noRead = { 0, 0 };
	void* mapped = nullptr;
	if (FAILED(g_pTriangleVB->Map(0, &noRead, &mapped))) return -1;
	g_pTriangleVBMapped = (ColorVertex2D*)mapped;
	mapped = nullptr;
	if (FAILED(g_pLineVB->Map(0, &noRead, &mapped))) return -1;
	g_pLineVBMapped = (ColorVertex2D*)mapped;
	g_TriangleBatchCount = 0;
	g_LineBatchCount = 0;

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

ID3D12PipelineState* GraphicPrimitive_GetPSO(bool IsLine, int Blend, ScreenFormat Format, int Samples, unsigned long long ZKey, int DepthFormat, int Cull)
{
	const int sampleIndex = Graphic_SampleIndex(Samples);
	if ((int)Format < 0 || Format >= ScreenFormat_Count || sampleIndex < 0 || Blend < 0 || Blend >= RenderBlend_Count + Graphic_GetCustomBlendCount()) return nullptr;
	if (DepthFormat < 0 || DepthFormat > 2) return nullptr;
	Microsoft::WRL::ComPtr<ID3D12PipelineState>& slot = (ZKey == 0 && Cull == 0 && Blend < RenderBlend_Count)
		? g_PrimitivePsoCache[IsLine ? 1 : 0][Blend][Format][sampleIndex]
		: g_PrimitiveZPsoCache[std::make_tuple(IsLine ? 1 : 0, Blend, (int)Format, sampleIndex, ZKey, DepthFormat, Cull)];
	if (slot) return slot.Get();

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_pDrawRootSignature.Get();
	psoDesc.VS = { g_PrimitiveVS, sizeof(g_PrimitiveVS) };
	psoDesc.PS = GraphicPrimitive_SelectPS(Blend);
	psoDesc.InputLayout = { g_PrimitiveInputLayout, _countof(g_PrimitiveInputLayout) };
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = Graphic_FormatToDxgi(Format);
	psoDesc.SampleDesc.Count = Samples;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	// FrontCounterClockwise は FALSE( 右回りが表 )。1 は裏( 左回り )、2 は表( 右回り )を消す( 本家と同じ )
	psoDesc.RasterizerState.CullMode = Cull == 1 ? D3D12_CULL_MODE_BACK : Cull == 2 ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE;
	psoDesc.DepthStencilState.DepthEnable = FALSE;
	psoDesc.DepthStencilState.StencilEnable = FALSE;
	if (ZKey != 0)
	{
		// Zバッファを使う( 本家と同じ：書き込みと比較は設定のとおり。バイアスは、そのまま DepthBias に入れる )
		bool write = false;
		int cmpType = DX_CMP_LESSEQUAL;
		int bias = 0;
		DrawSetting_DecodeZKey(ZKey, &write, &cmpType, &bias);
		psoDesc.DSVFormat = Screen_DepthFormatOf(DepthFormat);
		psoDesc.DepthStencilState.DepthEnable = TRUE;
		psoDesc.DepthStencilState.DepthWriteMask = write ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
		// DX_CMP_* と D3D12_COMPARISON_FUNC は、同じ番号( 1：NEVER 〜 8：ALWAYS )
		psoDesc.DepthStencilState.DepthFunc = (D3D12_COMPARISON_FUNC)cmpType;
		psoDesc.RasterizerState.DepthBias = bias;
		psoDesc.RasterizerState.DepthBiasClamp = 0.0f;
		psoDesc.RasterizerState.SlopeScaledDepthBias = 0.0f;
	}
	psoDesc.PrimitiveTopologyType = IsLine ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

	psoDesc.BlendState.RenderTarget[0] = Graphic_MakeBlendDesc(Blend);

	const HRESULT hr = g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&slot));
	if (FAILED(hr))
	{
		MessageBoxA(nullptr, "図形描画用PSOの作成に失敗", "PSOエラー", MB_OK);
		return nullptr;
	}
	return slot.Get();
}










