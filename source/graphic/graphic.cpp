#include "graphic_internal.h"
#include "primitive/primitive_internal.h"
#include "image/image_internal.h"
#include "screen/screen_internal.h"

#include "../system/system_internal.h"
#include "../system/system.h"

#include <vector>
#include <cmath>



Microsoft::WRL::ComPtr<ID3D12Device> g_pDevice;
Microsoft::WRL::ComPtr<ID3D12CommandQueue> g_pQueue;
Microsoft::WRL::ComPtr<IDXGISwapChain3> g_pSwapChain;
Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapRTV;
Microsoft::WRL::ComPtr<ID3D12Resource> g_pColorBuffer[FrameCount];
Microsoft::WRL::ComPtr<ID3D12CommandAllocator> g_pCmdAllocator[FrameCount];
Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> g_pCmdList;
Microsoft::WRL::ComPtr<ID3D12Fence> g_pFence;
UINT64 g_FenceCounter[FrameCount] = {};
HANDLE g_FenceEvent = nullptr;
UINT g_FrameIndex = 0;
int g_CurrentTargetWidth = DEFAULT_SCREEN_SIZE_X;
int g_CurrentTargetHeight = DEFAULT_SCREEN_SIZE_Y;


BatchKind g_BatchKind = BatchKind::None;
bool g_BatchUseAlpha = false;
D3D12_GPU_DESCRIPTOR_HANDLE g_BatchImageSrv = {};




// ------------------------------------------------------------------------------------------------
// Direct3D12の初期化
// ------------------------------------------------------------------------------------------------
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
		desc.Width = g_WindowWidth;
		desc.Height = g_WindowHeight;
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		desc.SampleDesc.Count = 1;
		desc.SampleDesc.Quality = 0;
		desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		desc.BufferCount = FrameCount;
		desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
		desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;

		Microsoft::WRL::ComPtr<IDXGISwapChain1> pSwapChain1;
		hr = pFactory->CreateSwapChainForHwnd(
			g_pQueue.Get(),   // スワップチェーンはコマンドキューに紐付ける
			g_MainWindowHandle,
			&desc,
			nullptr,
			nullptr,
			&pSwapChain1
		);
		if (FAILED(hr)) return -1;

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
	{
		UINT incrementSize = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
		D3D12_CPU_DESCRIPTOR_HANDLE handle = g_pHeapRTV->GetCPUDescriptorHandleForHeapStart();

		for (UINT i = 0; i < FrameCount; ++i) {
			hr = g_pSwapChain->GetBuffer(i, IID_PPV_ARGS(&g_pColorBuffer[i]));
			if (FAILED(hr)) return -1;

			g_pDevice->CreateRenderTargetView(g_pColorBuffer[i].Get(), nullptr, handle);
			handle.ptr += incrementSize;
		}
	}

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
			nullptr,                  // 初期PSO(まだ無いのでnullptr)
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

	if (GraphicPrimitive_Init() != 0) return -1;
	if (GraphicImage_Init() != 0) return -1;

	return 0;
}


void DirectX_End()
{
	GraphicImage_End();
}





// ------------------------------------------------------------------------------------------------
// スクリーン座標とNDC座標を変換(共通)
// ------------------------------------------------------------------------------------------------
void Graphic_ScreenToNDC(float x, float y, float& ndcX, float& ndcY)
{
	ndcX = (x / (float)g_CurrentTargetWidth) * 2.0f - 1.0f;
	ndcY = 1.0f - (y / (float)g_CurrentTargetHeight) * 2.0f;
}



// ------------------------------------------------------------------------------------------------
// 今溜めているバッチを実際に発行する
// ------------------------------------------------------------------------------------------------
void FlushCurrentBatch()
{
	switch (g_BatchKind)
	{
	case BatchKind::Triangle:
		if (!g_TriangleVertices.empty())
		{
			void* mapped = nullptr;
			g_pTriangleVB->Map(0, nullptr, &mapped);
			memcpy(mapped, g_TriangleVertices.data(), sizeof(ColorVertex2D) * g_TriangleVertices.size());
			g_pTriangleVB->Unmap(0, nullptr);

			D3D12_VERTEX_BUFFER_VIEW vbv = {};
			vbv.BufferLocation = g_pTriangleVB->GetGPUVirtualAddress();
			vbv.SizeInBytes = (UINT)(sizeof(ColorVertex2D) * g_TriangleVertices.size());
			vbv.StrideInBytes = sizeof(ColorVertex2D);

			g_pCmdList->SetGraphicsRootSignature(g_pDrawRootSignature.Get());
			g_pCmdList->SetPipelineState(g_BatchUseAlpha ? g_pTrianglePSO_Alpha.Get() : g_pTrianglePSO.Get());
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
			g_pCmdList->DrawInstanced((UINT)g_TriangleVertices.size(), 1, 0, 0);
			g_TriangleVertices.clear();
		}
		break;

	case BatchKind::Line:
		if (!g_LineVertices.empty())
		{
			void* mapped = nullptr;
			g_pLineVB->Map(0, nullptr, &mapped);
			memcpy(mapped, g_LineVertices.data(), sizeof(ColorVertex2D) * g_LineVertices.size());
			g_pLineVB->Unmap(0, nullptr);

			D3D12_VERTEX_BUFFER_VIEW vbv = {};
			vbv.BufferLocation = g_pLineVB->GetGPUVirtualAddress();
			vbv.SizeInBytes = (UINT)(sizeof(ColorVertex2D) * g_LineVertices.size());
			vbv.StrideInBytes = sizeof(ColorVertex2D);

			g_pCmdList->SetGraphicsRootSignature(g_pDrawRootSignature.Get());
			g_pCmdList->SetPipelineState(g_BatchUseAlpha ? g_pLinePSO_Alpha.Get() : g_pLinePSO.Get());
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
			g_pCmdList->DrawInstanced((UINT)g_LineVertices.size(), 1, 0, 0);
			g_LineVertices.clear();
		}
		break;

	case BatchKind::Image:
		if (!g_ImageInstances.empty())
		{
			void* mapped = nullptr;
			g_pImageInstanceVB->Map(0, nullptr, &mapped);
			memcpy(mapped, g_ImageInstances.data(), sizeof(ImageInstanceData) * g_ImageInstances.size());
			g_pImageInstanceVB->Unmap(0, nullptr);

			D3D12_VERTEX_BUFFER_VIEW vbv = {};
			vbv.BufferLocation = g_pImageInstanceVB->GetGPUVirtualAddress();
			vbv.SizeInBytes = (UINT)(sizeof(ImageInstanceData) * g_ImageInstances.size());
			vbv.StrideInBytes = sizeof(ImageInstanceData);

			g_pCmdList->SetGraphicsRootSignature(g_pImageRootSignature.Get());
			g_pCmdList->SetPipelineState(g_BatchUseAlpha ? g_pImagePSO_Alpha.Get() : g_pImagePSO_NoBlend.Get());
			g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			g_pCmdList->IASetVertexBuffers(0, 1, &vbv);

			float screenSize[2] = { (float)g_CurrentTargetWidth, (float)g_CurrentTargetHeight };
			g_pCmdList->SetGraphicsRoot32BitConstants(0, 2, screenSize, 0);

			ID3D12DescriptorHeap* heaps[] = { GraphicImage_GetSrvHeap() };
			g_pCmdList->SetDescriptorHeaps(1, heaps);
			g_pCmdList->SetGraphicsRootDescriptorTable(1, g_BatchImageSrv);

			g_pCmdList->DrawInstanced(6, (UINT)g_ImageInstances.size(), 0, 0);
			g_ImageInstances.clear();
		}
		break;

	default:
		break;
	}

	g_BatchKind = BatchKind::None;
}

