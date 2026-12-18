// screen_present.cpp : 裏画面( ゲーム画面の大きさのテクスチャ )を、ウィンドウのスワップチェーンへ写す
// ( 本家の D3D11 の「サブバックバッファをバックバッファに拡大して転送する」に当たる )
#include "screen.h"
#include "screen_internal.h"
#include "../graphic_internal.h"
#include "../../system/system_internal.h"
#include "../../window/window_internal.h"

#include <vector>
#include "present_vs.h"
#include "present_ps.h"

using Microsoft::WRL::ComPtr;

static ComPtr<ID3D12Resource> g_pSwapBuffer[FrameCount];
// スワップチェーンの RTV
static ComPtr<ID3D12DescriptorHeap> g_HeapRtv;
// シェーダーから見える。裏画面の SRV
static ComPtr<ID3D12DescriptorHeap> g_HeapSrv;
static ComPtr<ID3D12RootSignature> g_RootSignature;
static ComPtr<ID3D12PipelineState> g_Pso;
static int g_SwapWidth = 0;
static int g_SwapHeight = 0;

// ScreenFlip の転送先ウインドウ( SetScreenFlipTargetWindow )。メインウインドウ以外のときだけ、専用のスワップチェーンを持つ
static HWND g_TargetWindow = nullptr;
static double g_TargetScaleX = 1.0;
static double g_TargetScaleY = 1.0;
static ComPtr<IDXGISwapChain3> g_pTargetChain;
static ComPtr<ID3D12Resource> g_pTargetBuffer[FrameCount];
// 転送先のスワップチェーンの RTV
static ComPtr<ID3D12DescriptorHeap> g_HeapTargetRtv;
static int g_TargetWidth = 0;
static int g_TargetHeight = 0;

static void Barrier(ID3D12Resource* pResource, D3D12_RESOURCE_STATES Before, D3D12_RESOURCE_STATES After)
{
	if (Before == After) return;
	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = pResource;
	barrier.Transition.StateBefore = Before;
	barrier.Transition.StateAfter = After;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	g_pCmdList->ResourceBarrier(1, &barrier);
}

// スワップチェーンのバッファを取得して、RTV を作る
static bool SetupBuffers(IDXGISwapChain3* pChain, ComPtr<ID3D12Resource>(&Buffers)[FrameCount], ID3D12DescriptorHeap* pHeapRtv)
{
	D3D12_CPU_DESCRIPTOR_HANDLE handle = pHeapRtv->GetCPUDescriptorHandleForHeapStart();
	const UINT increment = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	for (UINT i = 0; i < FrameCount; ++i)
	{
		if (FAILED(pChain->GetBuffer(i, IID_PPV_ARGS(&Buffers[i])))) return false;
		g_pDevice->CreateRenderTargetView(Buffers[i].Get(), nullptr, handle);
		handle.ptr += increment;
	}
	return true;
}

static bool SetupSwapBuffers()
{
	return SetupBuffers(g_pSwapChain.Get(), g_pSwapBuffer, g_HeapRtv.Get());
}

// 転送先ウインドウを解除する( メインウインドウに戻る )。ScreenFlip ごとに GPU の完了を待っているので、ここでは待たない
static void ReleaseTarget()
{
	for (UINT i = 0; i < FrameCount; ++i) g_pTargetBuffer[i].Reset();
	g_pTargetChain.Reset();
	g_HeapTargetRtv.Reset();
	g_TargetWindow = nullptr;
	g_TargetWidth = 0;
	g_TargetHeight = 0;
}

// 使っていない( 転送先に選ばれていない )転送先ウインドウのスワップチェーン
// 本家と同じく、ウインドウごとに 1 回だけ作って、使い回す( 切り替えのたびに作り直すと、とても遅い )
struct TargetCache
{
	HWND Window = nullptr;
	ComPtr<IDXGISwapChain3> Chain;
	ComPtr<ID3D12Resource> Buffer[FrameCount];
	ComPtr<ID3D12DescriptorHeap> HeapRtv;
	int Width = 0;
	int Height = 0;
};
static const size_t TARGET_CACHE_MAX = 8;
static std::vector<TargetCache> g_TargetCache;

// 今の転送先を、使い回すために取っておく( メインウインドウに戻るとき、別のウインドウに切り替えるとき )
//   ScreenFlip ごとに GPU の完了を待っているので、ここでは待たない
static void ParkTarget()
{
	if (!g_pTargetChain) return;

	// 閉じられたウインドウのものは捨てる
	for (size_t i = 0; i < g_TargetCache.size();)
	{
		if (IsWindow(g_TargetCache[i].Window) == FALSE) g_TargetCache.erase(g_TargetCache.begin() + i);
		else ++i;
	}
	if (IsWindow(g_TargetWindow) == FALSE)
	{
		ReleaseTarget();
		return;
	}
	if (g_TargetCache.size() >= TARGET_CACHE_MAX) g_TargetCache.erase(g_TargetCache.begin());

	TargetCache c;
	c.Window = g_TargetWindow;
	c.Chain = std::move(g_pTargetChain);
	for (UINT i = 0; i < FrameCount; ++i) c.Buffer[i] = std::move(g_pTargetBuffer[i]);
	c.HeapRtv = std::move(g_HeapTargetRtv);
	c.Width = g_TargetWidth;
	c.Height = g_TargetHeight;
	g_TargetCache.push_back(std::move(c));

	g_pTargetChain.Reset();
	g_HeapTargetRtv.Reset();
	g_TargetWindow = nullptr;
	g_TargetWidth = 0;
	g_TargetHeight = 0;
}

// 取っておいたスワップチェーンがあれば、転送先に戻す( 大きさの変化は、GraphicPresent_Resize が直す )
static bool RestoreTarget(HWND Window)
{
	for (size_t i = 0; i < g_TargetCache.size(); ++i)
	{
		if (g_TargetCache[i].Window != Window) continue;
		TargetCache& c = g_TargetCache[i];
		g_pTargetChain = std::move(c.Chain);
		for (UINT k = 0; k < FrameCount; ++k) g_pTargetBuffer[k] = std::move(c.Buffer[k]);
		g_HeapTargetRtv = std::move(c.HeapRtv);
		g_TargetWindow = Window;
		g_TargetWidth = c.Width;
		g_TargetHeight = c.Height;
		g_TargetCache.erase(g_TargetCache.begin() + i);
		return true;
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// 初期化( スワップチェーンと裏画面を作ったあとに呼ぶ )
// ------------------------------------------------------------------------------------------------
// 裏画面( g_pColorBuffer )の SRV を、g_HeapSrv に作る( 裏画面を作り直したあとにも呼ぶ )
void GraphicPresent_RefreshColorSrv()
{
	if (!g_HeapSrv) return;
	D3D12_CPU_DESCRIPTOR_HANDLE srvHandle = g_HeapSrv->GetCPUDescriptorHandleForHeapStart();
	for (UINT i = 0; i < FrameCount; ++i)
	{
		g_pDevice->CreateShaderResourceView(g_pColorBuffer[i].Get(), nullptr, srvHandle);
		srvHandle.ptr += g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	}
}

int GraphicPresent_Init()
{
	DXGI_SWAP_CHAIN_DESC1 swapDesc = {};
	if (FAILED(g_pSwapChain->GetDesc1(&swapDesc))) return -1;
	g_SwapWidth = (int)swapDesc.Width;
	g_SwapHeight = (int)swapDesc.Height;

	D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
	heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	heapDesc.NumDescriptors = FrameCount;
	if (FAILED(g_pDevice->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_HeapRtv)))) return -1;
	heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	if (FAILED(g_pDevice->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_HeapSrv)))) return -1;
	if (!SetupSwapBuffers()) return -1;

	GraphicPresent_RefreshColorSrv();

	D3D12_DESCRIPTOR_RANGE range = {};
	range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	range.NumDescriptors = 1;

	D3D12_ROOT_PARAMETER params[2] = {};
	params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	params[0].DescriptorTable.NumDescriptorRanges = 1;
	params[0].DescriptorTable.pDescriptorRanges = &range;
	params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	params[1].Constants.Num32BitValues = 1;
	params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	D3D12_STATIC_SAMPLER_DESC samplers[2] = {};
	for (int i = 0; i < 2; i++)
	{
		samplers[i].Filter = i == 0 ? D3D12_FILTER_MIN_MAG_MIP_LINEAR : D3D12_FILTER_MIN_MAG_MIP_POINT;
		samplers[i].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		samplers[i].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		samplers[i].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		samplers[i].MaxLOD = D3D12_FLOAT32_MAX;
		samplers[i].ShaderRegister = (UINT)i;
		samplers[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	}

	D3D12_ROOT_SIGNATURE_DESC rsDesc = {};
	rsDesc.NumParameters = 2;
	rsDesc.pParameters = params;
	rsDesc.NumStaticSamplers = 2;
	rsDesc.pStaticSamplers = samplers;

	ComPtr<ID3DBlob> sigBlob, errorBlob;
	if (FAILED(D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errorBlob))) return -1;
	if (FAILED(g_pDevice->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&g_RootSignature)))) return -1;

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_RootSignature.Get();
	psoDesc.VS = { g_PresentVS, sizeof(g_PresentVS) };
	psoDesc.PS = { g_PresentPS, sizeof(g_PresentPS) };
	psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
	psoDesc.SampleDesc.Count = 1;
	if (FAILED(g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&g_Pso)))) return -1;

	return 0;
}

void GraphicPresent_End()
{
	ReleaseTarget();
	g_TargetCache.clear();
	for (UINT i = 0; i < FrameCount; ++i) g_pSwapBuffer[i].Reset();
	g_HeapRtv.Reset();
	g_HeapSrv.Reset();
	g_RootSignature.Reset();
	g_Pso.Reset();
}

// ------------------------------------------------------------------------------------------------
// ウィンドウの大きさが変わっていたら、スワップチェーンを作り直す
// ------------------------------------------------------------------------------------------------
void GraphicPresent_Resize()
{
	// ( GPU の完了を待ったあと、スワップチェーンを参照するコマンドを積む前に呼ぶこと )
	// 転送先ウインドウ( SetScreenFlipTargetWindow )のスワップチェーン
	if (g_pTargetChain)
	{
		RECT rect = {};
		if (IsWindow(g_TargetWindow) == FALSE)
		{
			// 転送先が閉じられた：メインウインドウに戻る
			ReleaseTarget();
		}
		else if (GetClientRect(g_TargetWindow, &rect) && rect.right > 0 && rect.bottom > 0 && (rect.right != g_TargetWidth || rect.bottom != g_TargetHeight || !g_pTargetBuffer[0]))
		{
			Screen_WaitPendingFrame();
			for (UINT i = 0; i < FrameCount; ++i) g_pTargetBuffer[i].Reset();
			if (SUCCEEDED(g_pTargetChain->ResizeBuffers(FrameCount, (UINT)rect.right, (UINT)rect.bottom, DXGI_FORMAT_R8G8B8A8_UNORM, 0)))
			{
				g_TargetWidth = rect.right;
				g_TargetHeight = rect.bottom;
			}
			SetupBuffers(g_pTargetChain.Get(), g_pTargetBuffer, g_HeapTargetRtv.Get());
		}
	}

	int width = 0, height = 0;
	Window_GetClientSize(&width, &height);
	// 最小化中
	if (width <= 0 || height <= 0) return;
	if (width == g_SwapWidth && height == g_SwapHeight && g_pSwapBuffer[0]) return;

	Screen_WaitPendingFrame();
	for (UINT i = 0; i < FrameCount; ++i) g_pSwapBuffer[i].Reset();
	if (SUCCEEDED(g_pSwapChain->ResizeBuffers(FrameCount, (UINT)width, (UINT)height, DXGI_FORMAT_R8G8B8A8_UNORM, g_SwapChainFlags)))
	{
		g_SwapWidth = width;
		g_SwapHeight = height;
	}
	SetupSwapBuffers();
}

// ------------------------------------------------------------------------------------------------
// 裏画面 SrcIndex をウィンドウに写すコマンドを積む。裏画面は、PRESENT( COMMON )の状態にして終わる
// ------------------------------------------------------------------------------------------------
void GraphicPresent_Record(UINT SrcIndex, D3D12_RESOURCE_STATES SrcState)
{
	// 転送先ウインドウが設定されていれば、そちらのスワップチェーンへ写す( メインウインドウには写さない )
	const bool useTarget = g_pTargetChain != nullptr;
	const UINT dstIndex = (useTarget ? g_pTargetChain : g_pSwapChain)->GetCurrentBackBufferIndex();
	ID3D12Resource* pDst = (useTarget ? g_pTargetBuffer[dstIndex] : g_pSwapBuffer[dstIndex]).Get();
	ID3D12Resource* pSrc = g_pColorBuffer[SrcIndex].Get();
	if (pDst == nullptr)
	{
		Barrier(pSrc, SrcState, D3D12_RESOURCE_STATE_PRESENT);
		return;
	}

	Barrier(pSrc, SrcState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	Barrier(pDst, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);

	D3D12_CPU_DESCRIPTOR_HANDLE rtv = (useTarget ? g_HeapTargetRtv : g_HeapRtv)->GetCPUDescriptorHandleForHeapStart();
	rtv.ptr += (SIZE_T)g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV) * dstIndex;
	g_pCmdList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

	// 写らない部分( 黒帯 )は黒
	const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	g_pCmdList->ClearRenderTargetView(rtv, black, 0, nullptr);

	int x = 0, y = 0, width = 0, height = 0;
	int dstWidth = g_SwapWidth, dstHeight = g_SwapHeight;
	if (useTarget)
	{
		// 転送先ウインドウの左上に、ゲーム画面 × ウインドウの拡大率 × SetScreenFlipTargetWindow の拡大率 の大きさで写す( 本家と同じ )
		double exRateX = 1.0, exRateY = 1.0;
		Window_GetExtendRate(&exRateX, &exRateY);
		width = (int)(g_WindowWidth * exRateX * g_TargetScaleX);
		height = (int)(g_WindowHeight * exRateY * g_TargetScaleY);
		dstWidth = g_TargetWidth;
		dstHeight = g_TargetHeight;
	}
	else
	{
		Window_GetDrawDestRect(&x, &y, &width, &height);
	}
	if (width > 0 && height > 0)
	{
		ID3D12DescriptorHeap* heaps[] = { g_HeapSrv.Get() };
		g_pCmdList->SetDescriptorHeaps(1, heaps);
		g_pCmdList->SetGraphicsRootSignature(g_RootSignature.Get());
		g_pCmdList->SetPipelineState(g_Pso.Get());
		D3D12_GPU_DESCRIPTOR_HANDLE srv = g_HeapSrv->GetGPUDescriptorHandleForHeapStart();
		srv.ptr += (UINT64)g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) * SrcIndex;
		g_pCmdList->SetGraphicsRootDescriptorTable(0, srv);
		g_pCmdList->SetGraphicsRoot32BitConstant(1, (UINT)Window_GetUseNearestScaling(), 0);

		const D3D12_VIEWPORT viewport = { (float)x, (float)y, (float)width, (float)height, 0.0f, 1.0f };
		const D3D12_RECT scissor = { 0, 0, dstWidth, dstHeight };
		g_pCmdList->RSSetViewports(1, &viewport);
		g_pCmdList->RSSetScissorRects(1, &scissor);
		g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		g_pCmdList->DrawInstanced(3, 1, 0, 0);
	}

	Barrier(pDst, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
	Barrier(pSrc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_PRESENT);
}

// ------------------------------------------------------------------------------------------------
// 裏画面を写し終えたスワップチェーンを、画面に出す( 転送先ウインドウが設定されていれば、そちら )
// ------------------------------------------------------------------------------------------------
bool GraphicPresent_UsesTarget()
{
	return g_pTargetChain != nullptr;
}

void GraphicPresent_Present(UINT SyncInterval)
{
	// 垂直同期を待たないときは、ティアリングを許可して、すぐに戻る( 許可しないと、ウインドウでは垂直同期に合わされる )
	// ( 転送先ウインドウのスワップチェーンは、ティアリングを許可して作っていないので、メインのスワップチェーンだけ )
	if (g_pTargetChain != nullptr)
	{
		g_pTargetChain->Present(SyncInterval, 0);
		return;
	}
	g_pSwapChain->Present(SyncInterval, (SyncInterval == 0 && (g_SwapChainFlags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING)) ? DXGI_PRESENT_ALLOW_TEARING : 0);
}

// ------------------------------------------------------------------------------------------------
// ScreenFlip で画像を転送する先のウインドウを設定する
// ------------------------------------------------------------------------------------------------
int SetScreenFlipTargetWindow(HWND TargetWindow, double ScaleX, double ScaleY)
{
	// ScreenFlip で画像を転送する先のウインドウを設定する( NULL か、メインウインドウのハンドルで解除 )
	// 本家の D3D11 版と同じ：
	//   ・転送先が無効なウインドウ( IsWindow が FALSE )なら -1( 設定は変えない )
	//   ・メインウインドウ以外のときは、メインウインドウには写さず、転送先の左上に
	//     ( ゲーム画面の大きさ × SetWindowSizeExtendRate × ScaleX、ScaleY )の大きさで写す
	// DX12Lib_Init の前は設定できない( -1 )
	if (TargetWindow != nullptr && IsWindow(TargetWindow) == FALSE) return -1;
	if (g_pSwapChain == nullptr) return -1;

	if (TargetWindow == g_MainWindowHandle) TargetWindow = nullptr;
	if (TargetWindow == nullptr)
	{
		ParkTarget();
		return 0;
	}

	g_TargetScaleX = ScaleX;
	g_TargetScaleY = ScaleY;
	// 同じウインドウ：拡大率だけ更新
	if (TargetWindow == g_TargetWindow && g_pTargetChain) return 0;

	ParkTarget();
	// 前に使ったウインドウ：作り直さずに、使い回す
	if (RestoreTarget(TargetWindow)) return 0;

	ComPtr<IDXGIFactory2> pFactory;
	if (FAILED(g_pSwapChain->GetParent(IID_PPV_ARGS(&pFactory)))) return -1;

	RECT rect = {};
	GetClientRect(TargetWindow, &rect);
	DXGI_SWAP_CHAIN_DESC1 desc = {};
	desc.Width = rect.right > 0 ? (UINT)rect.right : 1;
	desc.Height = rect.bottom > 0 ? (UINT)rect.bottom : 1;
	desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	desc.SampleDesc.Count = 1;
	desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	desc.BufferCount = FrameCount;
	desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;

	ComPtr<IDXGISwapChain1> pChain1;
	if (FAILED(pFactory->CreateSwapChainForHwnd(g_pQueue.Get(), TargetWindow, &desc, nullptr, nullptr, &pChain1))) return -1;
	pFactory->MakeWindowAssociation(TargetWindow, DXGI_MWA_NO_ALT_ENTER);
	if (FAILED(pChain1.As(&g_pTargetChain))) return -1;

	D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
	heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	heapDesc.NumDescriptors = FrameCount;
	if (FAILED(g_pDevice->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&g_HeapTargetRtv))) ||
		!SetupBuffers(g_pTargetChain.Get(), g_pTargetBuffer, g_HeapTargetRtv.Get()))
	{
		ReleaseTarget();
		return -1;
	}

	g_TargetWindow = TargetWindow;
	g_TargetWidth = (int)desc.Width;
	g_TargetHeight = (int)desc.Height;
	return 0;
}



