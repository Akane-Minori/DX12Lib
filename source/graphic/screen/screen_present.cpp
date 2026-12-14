// screen_present.cpp : 裏画面( ゲーム画面の大きさのテクスチャ )を、ウィンドウのスワップチェーンへ写す
// ( 本家の D3D11 の「サブバックバッファをバックバッファに拡大して転送する」に当たる )
#include "screen_internal.h"
#include "../graphic_internal.h"
#include "../../system/system_internal.h"
#include "../../window/window_internal.h"

#include "present_vs.h"
#include "present_ps.h"

using Microsoft::WRL::ComPtr;

static ComPtr<ID3D12Resource> g_pSwapBuffer[FrameCount];
static ComPtr<ID3D12DescriptorHeap> g_HeapRtv; // スワップチェーンの RTV
static ComPtr<ID3D12DescriptorHeap> g_HeapSrv; // シェーダーから見える。裏画面の SRV
static ComPtr<ID3D12RootSignature> g_RootSignature;
static ComPtr<ID3D12PipelineState> g_Pso;
static int g_SwapWidth = 0;
static int g_SwapHeight = 0;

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
static bool SetupSwapBuffers()
{
	D3D12_CPU_DESCRIPTOR_HANDLE handle = g_HeapRtv->GetCPUDescriptorHandleForHeapStart();
	const UINT increment = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	for (UINT i = 0; i < FrameCount; ++i)
	{
		if (FAILED(g_pSwapChain->GetBuffer(i, IID_PPV_ARGS(&g_pSwapBuffer[i])))) return false;
		g_pDevice->CreateRenderTargetView(g_pSwapBuffer[i].Get(), nullptr, handle);
		handle.ptr += increment;
	}
	return true;
}

// ------------------------------------------------------------------------------------------------
// 初期化( スワップチェーンと裏画面を作ったあとに呼ぶ )
// ------------------------------------------------------------------------------------------------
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

	D3D12_CPU_DESCRIPTOR_HANDLE srvHandle = g_HeapSrv->GetCPUDescriptorHandleForHeapStart();
	for (UINT i = 0; i < FrameCount; ++i)
	{
		g_pDevice->CreateShaderResourceView(g_pColorBuffer[i].Get(), nullptr, srvHandle);
		srvHandle.ptr += g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	}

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
	for (UINT i = 0; i < FrameCount; ++i) g_pSwapBuffer[i].Reset();
	g_HeapRtv.Reset();
	g_HeapSrv.Reset();
	g_RootSignature.Reset();
	g_Pso.Reset();
}

// ------------------------------------------------------------------------------------------------
// ウィンドウの大きさが変わっていたら、スワップチェーンを作り直す
// ( GPU の完了を待ったあと、スワップチェーンを参照するコマンドを積む前に呼ぶこと )
// ------------------------------------------------------------------------------------------------
void GraphicPresent_Resize()
{
	int width = 0, height = 0;
	Window_GetClientSize(&width, &height);
	if (width <= 0 || height <= 0) return; // 最小化中
	if (width == g_SwapWidth && height == g_SwapHeight && g_pSwapBuffer[0]) return;

	for (UINT i = 0; i < FrameCount; ++i) g_pSwapBuffer[i].Reset();
	if (SUCCEEDED(g_pSwapChain->ResizeBuffers(FrameCount, (UINT)width, (UINT)height, DXGI_FORMAT_R8G8B8A8_UNORM, 0)))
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
	const UINT dstIndex = g_pSwapChain->GetCurrentBackBufferIndex();
	ID3D12Resource* pDst = g_pSwapBuffer[dstIndex].Get();
	ID3D12Resource* pSrc = g_pColorBuffer[SrcIndex].Get();
	if (pDst == nullptr)
	{
		Barrier(pSrc, SrcState, D3D12_RESOURCE_STATE_PRESENT);
		return;
	}

	Barrier(pSrc, SrcState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	Barrier(pDst, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);

	D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_HeapRtv->GetCPUDescriptorHandleForHeapStart();
	rtv.ptr += (SIZE_T)g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV) * dstIndex;
	g_pCmdList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

	// 写らない部分( 黒帯 )は黒
	const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	g_pCmdList->ClearRenderTargetView(rtv, black, 0, nullptr);

	int x = 0, y = 0, width = 0, height = 0;
	Window_GetDrawDestRect(&x, &y, &width, &height);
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
		const D3D12_RECT scissor = { 0, 0, g_SwapWidth, g_SwapHeight };
		g_pCmdList->RSSetViewports(1, &viewport);
		g_pCmdList->RSSetScissorRects(1, &scissor);
		g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		g_pCmdList->DrawInstanced(3, 1, 0, 0);
	}

	Barrier(pDst, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
	Barrier(pSrc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_PRESENT);
}
