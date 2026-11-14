#include "screen.h"
#include "screen_internal.h"
#include "../graphic_internal.h"
#include "../../system/system_internal.h"
#include "../image/image_internal.h"

int g_DrawScreen = DX_SCREEN_BACK;
int g_UseSetDrawScreenSettingReset = TRUE;

// コマンドリストが記録中(Reset済み・Close前)かどうか
bool g_CmdListOpen = false;
// 裏画面(スワップチェインの現在のバッファ)の今のリソース状態
D3D12_RESOURCE_STATES g_BackBufferState = D3D12_RESOURCE_STATE_PRESENT;

// MakeScreen用のRTVディスクリプタヒープ(同時に作成できる画面数の上限も仮で決め打ち)
const UINT MaxScreenCount = 32;
Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapScreenRTV;
UINT g_ScreenRtvDescriptorSize = 0;
bool g_ScreenRtvUsed[MaxScreenCount] = {}; // RTVスロットの使用状況(DeleteGraphで返却され、再利用される)


// ------------------------------------------------------------------------------------------------
// 指定した描画先をクリアする(SetDrawScreenで指定している画面が対象)
// ------------------------------------------------------------------------------------------------
int ClearDrawScreen(void)
{
	int drawScreen = GetDrawScreen();
	bool isBackBuffer = (drawScreen == DX_SCREEN_BACK);

	if (isBackBuffer)
		g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();

	// コマンドリストが閉じている場合のみRESETする(同じフレーム内の2回目以降の呼び出しでは中身を消さない)
	if (!g_CmdListOpen)
	{
		g_pCmdAllocator[g_FrameIndex]->Reset();
		g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);
		g_CmdListOpen = true;
	}

	ID3D12Resource* pTargetResource = nullptr;
	D3D12_CPU_DESCRIPTOR_HANDLE targetRtvHandle = {};
	int targetWidth = g_WindowWidth;
	int targetHeight = g_WindowHeight;

	if (isBackBuffer)
	{
		pTargetResource = g_pColorBuffer[g_FrameIndex].Get();

		UINT incrementSize = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
		targetRtvHandle = g_pHeapRTV->GetCPUDescriptorHandleForHeapStart();
		targetRtvHandle.ptr += incrementSize * g_FrameIndex;

		if (g_BackBufferState != D3D12_RESOURCE_STATE_RENDER_TARGET)
		{
			D3D12_RESOURCE_BARRIER barrier = {};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Transition.pResource = pTargetResource;
			barrier.Transition.StateBefore = g_BackBufferState;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			g_pCmdList->ResourceBarrier(1, &barrier);
			g_BackBufferState = D3D12_RESOURCE_STATE_RENDER_TARGET;
		}
	}
	else
	{
		// MakeScreenで作成した画面が描画先の場合
		if (!GraphicImage_GetScreenTarget(drawScreen, &pTargetResource, &targetRtvHandle, &targetWidth, &targetHeight))
			return -1; // 無効な描画先ハンドル

		GraphicImage_TransitionScreenToRenderTarget(drawScreen); // 既にRENDER_TARGETなら何もしない
	}

	g_CurrentTargetWidth = targetWidth;
	g_CurrentTargetHeight = targetHeight;

	g_pCmdList->OMSetRenderTargets(1, &targetRtvHandle, FALSE, nullptr);

	D3D12_VIEWPORT viewport = { 0.0f, 0.0f, (float)targetWidth, (float)targetHeight, 0.0f, 1.0f };
	D3D12_RECT scissorRect = { 0, 0, (LONG)targetWidth, (LONG)targetHeight };
	g_pCmdList->RSSetViewports(1, &viewport);
	g_pCmdList->RSSetScissorRects(1, &scissorRect);

	const float clearColor[4] = { 0.2f, 0.4f, 0.8f, 1.0f };
	g_pCmdList->ClearRenderTargetView(targetRtvHandle, clearColor, 0, nullptr);
	// ClearRectが指定された場合の部分クリアは、後で対応予定

	return 0;
}

// ------------------------------------------------------------------------------------------------
// 裏画面を表画面に反映する。
// ------------------------------------------------------------------------------------------------
int ScreenFlip(void)
{
	FlushCurrentBatch();

	if (g_CmdListOpen)
	{
		// このフレームで裏画面に何か描かれていた場合のみ、表示できる状態に戻す
		if (g_BackBufferState == D3D12_RESOURCE_STATE_RENDER_TARGET)
		{
			D3D12_RESOURCE_BARRIER barrier = {};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Transition.pResource = g_pColorBuffer[g_FrameIndex].Get();
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			g_pCmdList->ResourceBarrier(1, &barrier);
			g_BackBufferState = D3D12_RESOURCE_STATE_PRESENT;
		}

		g_pCmdList->Close();
		ID3D12CommandList* lists[] = { g_pCmdList.Get() };
		g_pQueue->ExecuteCommandLists(1, lists);
		g_CmdListOpen = false;
	}

	g_pSwapChain->Present(1, 0);

	const UINT64 fenceValue = ++g_FenceCounter[g_FrameIndex];
	g_pQueue->Signal(g_pFence.Get(), fenceValue);
	if (g_pFence->GetCompletedValue() < fenceValue)
	{
		g_pFence->SetEventOnCompletion(fenceValue, g_FenceEvent);
		WaitForSingleObject(g_FenceEvent, INFINITE);
	}

	return 0;
}

