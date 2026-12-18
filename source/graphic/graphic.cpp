#include "graphic_internal.h"
#include "primitive/primitive_internal.h"
#include "image/image_internal.h"
#include "filter/filter_internal.h"
#include "text/text_internal.h"
#include "mask/mask_internal.h"
#include "screen/screen_internal.h"
#include "draw_setting/draw_setting_internal.h"

#include "../system/system_internal.h"
#include "../system/system.h"
#include "../system/log/log.h"
#include "../window/window_internal.h"

#include <vector>
#include <cmath>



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

int Graphic_RegisterCustomBlend(int Enable, int SrcRGB, int DestRGB, int OpRGB, int SrcA, int DestA, int OpA)
{
	const int blendNum = (int)(sizeof(g_DxBlendToD3D12) / sizeof(g_DxBlendToD3D12[0]));
	const int opNum = (int)(sizeof(g_DxBlendOpToD3D12) / sizeof(g_DxBlendOpToD3D12[0]));
	if (SrcRGB < 0 || SrcRGB >= blendNum || DestRGB < 0 || DestRGB >= blendNum || SrcA < 0 || SrcA >= blendNum || DestA < 0 || DestA >= blendNum ||
		OpRGB < 0 || OpRGB >= opNum || OpA < 0 || OpA >= opNum) return RenderBlend_Alpha;

	const CustomBlendInfo key = { Enable ? 1 : 0, SrcRGB, DestRGB, OpRGB, SrcA, DestA, OpA };
	for (int i = 0; i < g_CustomBlendCount; i++)
	{
		const CustomBlendInfo& c = g_CustomBlends[i];
		if (c.Enable == key.Enable && c.SrcRGB == key.SrcRGB && c.DestRGB == key.DestRGB && c.OpRGB == key.OpRGB &&
			c.SrcA == key.SrcA && c.DestA == key.DestA && c.OpA == key.OpA) return RenderBlend_Count + i;
	}
	if (g_CustomBlendCount >= MaxCustomBlendCount) return RenderBlend_Alpha;
	g_CustomBlends[g_CustomBlendCount] = key;
	return RenderBlend_Count + g_CustomBlendCount++;
}

int Graphic_GetCustomBlendCount() { return g_CustomBlendCount; }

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
	switch (Blend)
	{
	case RenderBlend_Alpha:
		d.BlendEnable = TRUE;
		d.SrcBlend = D3D12_BLEND_SRC_ALPHA;      d.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
		d.SrcBlendAlpha = D3D12_BLEND_ONE;       d.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
		break;
	case RenderBlend_Add:
		d.BlendEnable = TRUE;
		d.SrcBlend = D3D12_BLEND_SRC_ALPHA;      d.DestBlend = D3D12_BLEND_ONE;
		d.SrcBlendAlpha = D3D12_BLEND_SRC_ALPHA; d.DestBlendAlpha = D3D12_BLEND_ONE;
		break;
	case RenderBlend_Sub:
		// 本家は DX_BLENDMODE_SUB を、描画準備で DX_BLENDMODE_SUB1( REV_SUBTRACT )に置き換える
		d.BlendEnable = TRUE;
		d.SrcBlend = D3D12_BLEND_SRC_ALPHA;      d.DestBlend = D3D12_BLEND_ONE;       d.BlendOp = D3D12_BLEND_OP_REV_SUBTRACT;
		d.SrcBlendAlpha = D3D12_BLEND_SRC_ALPHA; d.DestBlendAlpha = D3D12_BLEND_ONE;  d.BlendOpAlpha = D3D12_BLEND_OP_REV_SUBTRACT;
		break;
	case RenderBlend_Mul:
		d.BlendEnable = TRUE;
		d.SrcBlend = D3D12_BLEND_ZERO;           d.DestBlend = D3D12_BLEND_SRC_COLOR;
		d.SrcBlendAlpha = D3D12_BLEND_ZERO;      d.DestBlendAlpha = D3D12_BLEND_SRC_ALPHA;
		break;
	case RenderBlend_DestColor:
		d.BlendEnable = TRUE;
		d.SrcBlend = D3D12_BLEND_ZERO;           d.DestBlend = D3D12_BLEND_ONE;
		d.SrcBlendAlpha = D3D12_BLEND_ZERO;      d.DestBlendAlpha = D3D12_BLEND_ONE;
		break;
	default:
		// RenderBlend_None：ブレンドしない
		break;
	}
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

int DirectX_Init()
{
	// デバイス作成
	HRESULT hr = D3D12CreateDevice(
		nullptr,
		D3D_FEATURE_LEVEL_11_0,
		IID_PPV_ARGS(&g_pDevice)
	);
	if (FAILED(hr))
	{
		return -1;
	}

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
		if (FAILED(hr)) return -1;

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

	if (GraphicPresent_Init() != 0) return -1;
	if (GraphicPrimitive_Init() != 0) return -1;
	if (GraphicImage_Init() != 0) return -1;
	if (GraphicFilter_Init() != 0) return -1;
	if (GraphicText_Init() != 0) return -1;
	if (GraphicMask_Init() != 0) return -1;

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

// マスクを使わずに、今溜めているバッチを実際に発行する
void Graphic_FlushBatchNoMask()
{
	switch (g_BatchKind)
	{
	case BatchKind::Triangle:
		if (!g_TriangleVertices.empty())
		{
			const UINT count = (UINT)g_TriangleVertices.size();
			if (g_TriangleVBUsed + count > (g_FrameSlot + 1) * MaxFrameTriangleVertexCount)
			{
				LogFrameBufferOverflow("Draw batch dropped: per-frame triangle buffer is full\n");
				g_TriangleVertices.clear();
				break;
			}
			const UINT64 offsetBytes = sizeof(ColorVertex2D) * (UINT64)g_TriangleVBUsed;
			const UINT sizeBytes = (UINT)(sizeof(ColorVertex2D) * count);

			void* mapped = nullptr;
			g_pTriangleVB->Map(0, nullptr, &mapped);
			memcpy((char*)mapped + offsetBytes, g_TriangleVertices.data(), sizeBytes);
			g_pTriangleVB->Unmap(0, nullptr);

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
			g_pCmdList->SetPipelineState(GraphicPrimitive_GetPSO(false, g_BatchBlend, g_CurrentTargetFormat, g_CurrentTargetSamples, useDepth ? zKey : 0, Screen_GetBoundDepthFormat()));
			Graphic_SetAlphaTestConstants(0, g_BatchAlphaTest);
			g_pCmdList->SetGraphicsRoot32BitConstants(1, 1, &zSetting.DrawZ, 0);
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
			g_pCmdList->DrawInstanced(count, 1, 0, 0);
			if (useDepth) Screen_RestoreBoundTarget();
			g_TriangleVBUsed += count;
			g_TriangleVertices.clear();
		}
		break;

	case BatchKind::Line:
		if (!g_LineVertices.empty())
		{
			const UINT count = (UINT)g_LineVertices.size();
			if (g_LineVBUsed + count > (g_FrameSlot + 1) * MaxFrameLineVertexCount)
			{
				LogFrameBufferOverflow("Draw batch dropped: per-frame line buffer is full\n");
				g_LineVertices.clear();
				break;
			}
			const UINT64 offsetBytes = sizeof(ColorVertex2D) * (UINT64)g_LineVBUsed;
			const UINT sizeBytes = (UINT)(sizeof(ColorVertex2D) * count);

			void* mapped = nullptr;
			g_pLineVB->Map(0, nullptr, &mapped);
			memcpy((char*)mapped + offsetBytes, g_LineVertices.data(), sizeBytes);
			g_pLineVB->Unmap(0, nullptr);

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
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
			g_pCmdList->DrawInstanced(count, 1, 0, 0);
			if (useDepth) Screen_RestoreBoundTarget();
			g_LineVBUsed += count;
			g_LineVertices.clear();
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
			g_pCmdList->SetPipelineState(GraphicPoly_GetPSO(g_BatchBlend, g_CurrentTargetFormat, g_CurrentTargetSamples, useDepth ? zKey : 0, Screen_GetBoundDepthFormat()));
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);

			float screenSize[2] = { (float)g_CurrentTargetWidth, (float)g_CurrentTargetHeight };
			g_pCmdList->SetGraphicsRoot32BitConstants(0, 2, screenSize, 0);
			Graphic_SetAlphaTestConstants(3, g_BatchAlphaTest);
			g_pCmdList->SetGraphicsRoot32BitConstants(4, 1, &zSetting.DrawZ, 0);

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

	default:
		break;
	}

	g_BatchKind = BatchKind::None;
}






