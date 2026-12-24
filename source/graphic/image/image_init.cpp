#include "image_internal.h"
#include "../graphic_internal.h" 
#include "../screen/screen.h"
#include <graphic/screen/screen_internal.h>
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include <map>
#include <tuple>


Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pImageRootSignature;
// [ブレンドの種類][形式][サンプル数]
static Microsoft::WRL::ComPtr<ID3D12PipelineState> g_ImagePsoCache[RenderBlend_Count][ScreenFormat_Count][GraphicSampleIndexCount];
// 軽いシェーダー版( アルファブレンド、Zバッファなし )
static Microsoft::WRL::ComPtr<ID3D12PipelineState> g_ImageSimplePsoCache[ScreenFormat_Count][GraphicSampleIndexCount];
// Zバッファを使う PSO( 設定の組み合わせが多いので、使うときに作って、map に入れる )。キー：[ブレンドの種類][形式][サンプル数][ZKey][Zバッファの形式]
static std::map<std::tuple<int, int, int, unsigned long long, int>, Microsoft::WRL::ComPtr<ID3D12PipelineState>> g_ImageZPsoCache;
Microsoft::WRL::ComPtr<ID3D12Resource> g_pImageInstanceVB;
UINT g_ImageInstanceVBUsed = 0;

ImageInstanceData* g_pImageInstanceMapped = nullptr;
UINT g_ImageInstanceCount = 0;





// ------------------------------------------------------------------------------------------------
// 画像描画用のルートシグネチャ・PSO・インスタンスバッファを作る
// ------------------------------------------------------------------------------------------------
static int CreateImageRootSignatureAndPSO()
{
	// ( 頂点自体はSV_VertexIDで4隅を生成し、位置・回転・拡縮等は「1枚描くごとに1つ進む」
	//   インスタンスデータとして渡す。回転計算は全て頂点シェーダー側(GPU)で行う )
	// ルート定数(b0): ScreenSize(2個、NDC変換に使う)
	D3D12_ROOT_PARAMETER rootParams[6] = {};
	rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	rootParams[0].Constants.ShaderRegister = 0;
	rootParams[0].Constants.RegisterSpace = 0;
	rootParams[0].Constants.Num32BitValues = 2;
	rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

	// SRVディスクリプタテーブル(t0): 1枚分
	D3D12_DESCRIPTOR_RANGE srvRange = {};
	srvRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	srvRange.NumDescriptors = 1;
	srvRange.BaseShaderRegister = 0;

	rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParams[1].DescriptorTable.NumDescriptorRanges = 1;
	rootParams[1].DescriptorTable.pDescriptorRanges = &srvRange;
	rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	// SRVディスクリプタテーブル(t1): ブレンド画像( SetBlendGraph )。使わないときは、t0 と同じものを入れる
	D3D12_DESCRIPTOR_RANGE blendRange = srvRange;
	blendRange.BaseShaderRegister = 1;
	rootParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParams[2].DescriptorTable.NumDescriptorRanges = 1;
	rootParams[2].DescriptorTable.pDescriptorRanges = &blendRange;
	rootParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	// ルート定数(b1)：アルファテスト( モード、値 )。ピクセルシェーダーで使う
	rootParams[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	rootParams[3].Constants.ShaderRegister = 1;
	rootParams[3].Constants.RegisterSpace = 0;
	rootParams[3].Constants.Num32BitValues = 2;
	rootParams[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	// ルート定数(b2)：2D描画のZ値( SetDrawZ )。頂点シェーダーで使う
	rootParams[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	rootParams[4].Constants.ShaderRegister = 2;
	rootParams[4].Constants.RegisterSpace = 0;
	rootParams[4].Constants.Num32BitValues = 1;
	rootParams[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

	// ルート定数(b3)：2D描画の変換行列( SetTransformTo2D )。頂点シェーダーで使う
	rootParams[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	rootParams[5].Constants.ShaderRegister = 3;
	rootParams[5].Constants.RegisterSpace = 0;
	rootParams[5].Constants.Num32BitValues = 16;
	rootParams[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

	// 静的サンプラーは3つ( s0:点、s1:線形、s2:異方性 )。ピクセルシェーダーが、描画モードで選ぶ
	D3D12_STATIC_SAMPLER_DESC samplers[3] = {};
	const D3D12_FILTER filters[3] = { D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_FILTER_ANISOTROPIC };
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

	D3D12_ROOT_SIGNATURE_DESC rsDesc = {};
	rsDesc.NumParameters = 6;
	rsDesc.pParameters = rootParams;
	rsDesc.NumStaticSamplers = 3;
	rsDesc.pStaticSamplers = samplers;
	rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	Microsoft::WRL::ComPtr<ID3DBlob> sigBlob, errorBlob;
	HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errorBlob);
	if (FAILED(hr))
	{
		const wchar_t* msg = L"詳細不明";
		if (errorBlob) msg = (const wchar_t*)errorBlob->GetBufferPointer();
		MessageBoxW(nullptr, msg, L"SerializeRootSignature失敗", MB_OK);
		return -1;
	}
	hr = g_pDevice->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(),
		IID_PPV_ARGS(&g_pImageRootSignature));
	if (FAILED(hr)) return -1;

	// 裏画面用( RGBA8 )は、よく使うブレンドの種類( 以前からの 6 種 )を、ここで作っておく( 失敗をすぐ知るため )。ほかの種類と形式は、使うときに作る
	static const int preWarmBlends[] = { RenderBlend_None, RenderBlend_Alpha, RenderBlend_Add, RenderBlend_Sub, RenderBlend_Mul, RenderBlend_DestColor };
	for (int blend : preWarmBlends)
		if (GraphicImage_GetPSO(blend, ScreenFormat_RGBA8, 1) == nullptr) return -1;

	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC bufDesc = {};
	bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	bufDesc.Width = (UINT64)sizeof(ImageInstanceData) * MaxFrameImageInstanceCount * FrameSlotCount;
	bufDesc.Height = 1;
	bufDesc.DepthOrArraySize = 1;
	bufDesc.MipLevels = 1;
	bufDesc.SampleDesc.Count = 1;
	bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	HRESULT hr3 = g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_pImageInstanceVB));
	if (FAILED(hr3)) return -1;

	// アップロードヒープは、Map したままにできる( バッファの解放で、Map も解ける )。CPU からは読まない
	const D3D12_RANGE noRead = { 0, 0 };
	void* mapped = nullptr;
	if (FAILED(g_pImageInstanceVB->Map(0, &noRead, &mapped))) return -1;
	g_pImageInstanceMapped = (ImageInstanceData*)mapped;
	g_ImageInstanceCount = 0;

	return 0;
}


// ------------------------------------------------------------------------------------------------
// 画像ハンドルの種類ごとの関数(ハンドルテーブルから呼ばれる)
// ------------------------------------------------------------------------------------------------
// 作成直後に呼ばれる。calloc でゼロクリアされているので、0 でない初期値だけを設定する
static int GraphicHandle_Initialize(HandleInfo* Info)
{
	GraphicHandleData* data = (GraphicHandleData*)Info;
	data->CurrentState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	return 0;
}

// 削除直前に呼ばれる。calloc で確保した領域はデストラクタが走らないので、ComPtr はここで解放する
static int GraphicHandle_Terminate(HandleInfo* Info)
{
	GraphicHandleData* data = (GraphicHandleData*)Info;

	// 画面は、記録中のコマンドリストが参照している場合があるので、GPU が使い終わってから解放する
	if (data->IsScreen && g_pQueue != nullptr && g_pFence != nullptr) Screen_SyncGpu();
	// GPU が実行中のフレームが、この画像を使っているかもしれないので、そのフレームが終わってから解放する
	else if (g_pQueue != nullptr && g_pFence != nullptr) Screen_WaitPendingFrame();

	data->Texture.Reset();
	data->MsTexture.Reset();
	data->DepthTexture.Reset();
	data->ReadBase.reset();

	// SetDrawZBuffer で指定されていた画像なら、裏画面に戻す( 本家と同じ )
	if (g_TargetZBuffer == data->Info.Handle) g_TargetZBuffer = DX_SCREEN_BACK;

	// MakeScreenで使っていた RTV スロットを返す
	if (data->IsScreen)
		g_ScreenRtvUsed[data->ScreenRtvIndex] = false;

	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像アセット管理の初期化
// ------------------------------------------------------------------------------------------------
int GraphicImage_Init()
{
	// 画像ハンドルの管理テーブル(最大数は SRV ヒープの大きさと同じ。SRV のスロットはハンドルの添字)
	if (HandleTable_Initialize(GraphicImage_GetTable(), DX_HANDLETYPE_GRAPH, sizeof(GraphicHandleData), (int)MaxTextureCount,
		GraphicHandle_Initialize, GraphicHandle_Terminate, nullptr, "Graph") != 0) return -1;

	// SRV用ディスクリプタヒープ（シェーダーから見える=SHADER_VISIBLE）
	D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
	srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	srvHeapDesc.NumDescriptors = MaxTextureCount + 1;	// 末尾は、ToShader 系で使う空の SRV
	srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	g_pDevice->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&g_pHeapSRV));
	g_SrvDescriptorSize = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

	// MakeScreen用のRTVディスクリプタヒープ(こちらはシェーダーから直接見る必要が無いのでSHADER_VISIBLE無し)
	D3D12_DESCRIPTOR_HEAP_DESC screenRtvHeapDesc = {};
	screenRtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	screenRtvHeapDesc.NumDescriptors = MaxScreenCount;
	screenRtvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	g_pDevice->CreateDescriptorHeap(&screenRtvHeapDesc, IID_PPV_ARGS(&g_pHeapScreenRTV));
	g_ScreenRtvDescriptorSize = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

	// アップロード専用のコマンドアロケータ・コマンドリスト・フェンス
	g_pDevice->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_pUploadCmdAllocator));
	g_pDevice->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
		g_pUploadCmdAllocator.Get(), nullptr, IID_PPV_ARGS(&g_pUploadCmdList));
	g_pUploadCmdList->Close();

	g_pDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_pUploadFence));
	g_UploadFenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);

	if (CreateImageRootSignatureAndPSO() != 0)
	{
		// 失敗時は GraphicImage_End が呼ばれないので、ここで閉じる
		HandleTable_Terminate(GraphicImage_GetTable());
		return -1;
	}

	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像アセット管理の終了
// ------------------------------------------------------------------------------------------------
void GraphicImage_End()
{
	HandleTable_Terminate(GraphicImage_GetTable());
}


// ------------------------------------------------------------------------------------------------
// 画像描画用の描画設定(PSO)を取得する。形式ごとに、初めて使うときに作る
// ------------------------------------------------------------------------------------------------
// 入力レイアウト: 頂点(4隅)は実体を持たずSV_VertexIDで生成するので、
// 全て「1枚描くごとに1個進む」インスタンス単位のデータのみ
static const D3D12_INPUT_ELEMENT_DESC g_ImageInputLayout[] = {
	{ "TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0,  D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
	{ "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
	{ "TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
	{ "TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
	{ "TEXCOORD", 4, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 64, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
	{ "TEXCOORD", 5, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 80, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
	{ "TEXCOORD", 6, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 96, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
	{ "TEXCOORD", 7, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 112, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1 },
};

ID3D12PipelineState* GraphicImage_GetPSO(int Blend, ScreenFormat Format, int Samples, unsigned long long ZKey, int DepthFormat, bool Simple)
{
	const int sampleIndex = Graphic_SampleIndex(Samples);
	if ((int)Format < 0 || Format >= ScreenFormat_Count || sampleIndex < 0 || Blend < 0 || Blend >= RenderBlend_Count + Graphic_GetCustomBlendCount()) return nullptr;
	if (DepthFormat < 0 || DepthFormat > 2) return nullptr;
	const bool useSimple = Simple && ZKey == 0 && Blend == RenderBlend_Alpha;
	Microsoft::WRL::ComPtr<ID3D12PipelineState>& slot = useSimple ? g_ImageSimplePsoCache[Format][sampleIndex]
		: (ZKey == 0 && Blend < RenderBlend_Count)
		? g_ImagePsoCache[Blend][Format][sampleIndex]
		: g_ImageZPsoCache[std::make_tuple(Blend, (int)Format, sampleIndex, ZKey, DepthFormat)];
	if (slot) return slot.Get();

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_pImageRootSignature.Get();
	psoDesc.VS = { g_ImageVS, sizeof(g_ImageVS) };
	if (useSimple) psoDesc.PS = { g_ImageSimplePS, sizeof(g_ImageSimplePS) };
	else psoDesc.PS = GraphicImage_SelectPS(Blend);
	psoDesc.InputLayout = { g_ImageInputLayout, _countof(g_ImageInputLayout) };
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = Graphic_FormatToDxgi(Format);
	psoDesc.SampleDesc.Count = Samples;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	psoDesc.DepthStencilState.DepthEnable = FALSE;
	psoDesc.DepthStencilState.StencilEnable = FALSE;
	if (ZKey != 0)
	{
		// Zバッファを使う( 図形と同じ：書き込みと比較は設定のとおり。バイアスは、そのまま DepthBias に入れる )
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

	psoDesc.BlendState.RenderTarget[0] = Graphic_MakeBlendDesc(Blend);

	const HRESULT hr = g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&slot));
	if (FAILED(hr))
	{
		MessageBoxA(nullptr, "画像描画用PSOの作成に失敗", "PSOエラー", MB_OK);
		return nullptr;
	}
	return slot.Get();
}














