#include "screen.h"
#include "screen_internal.h"

#include "../../system/system_internal.h"
#include "../graphic_internal.h"
#include "../image/image_internal.h"





// ------------------------------------------------------------------------------------------------
// MakeScreenの画面情報を取得する(内部専用)
// ------------------------------------------------------------------------------------------------
bool GraphicImage_GetScreenTarget(int GrHandle, ID3D12Resource** ppResource,
	D3D12_CPU_DESCRIPTOR_HANDLE* pRtvHandle, int* pWidth, int* pHeight)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return false;
	GraphicHandleData& handle = *pHandle;
	if (!handle.IsScreen || !handle.Texture) return false;

	if (ppResource) *ppResource = handle.Texture.Get();
	if (pRtvHandle) *pRtvHandle = handle.ScreenRtvHandle;
	if (pWidth) *pWidth = handle.Width;
	if (pHeight) *pHeight = handle.Height;
	return true;
}

// ------------------------------------------------------------------------------------------------
// MakeScreenの画面をレンダーターゲット状態に遷移(内部専用、screen.cppのClearDrawScreenから呼ぶ)
// ------------------------------------------------------------------------------------------------
void GraphicImage_TransitionScreenToRenderTarget(int GrHandle)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return;
	GraphicHandleData& handle = *pHandle;
	if (!handle.IsScreen || handle.CurrentState == D3D12_RESOURCE_STATE_RENDER_TARGET) return;

	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = handle.Texture.Get();
	barrier.Transition.StateBefore = handle.CurrentState;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	g_pCmdList->ResourceBarrier(1, &barrier);
	handle.CurrentState = D3D12_RESOURCE_STATE_RENDER_TARGET;
}

// ------------------------------------------------------------------------------------------------
// MakeScreenの画面をシェーダーリソース状態に遷移(内部専用、画像として使う直前に呼ぶ)
// ------------------------------------------------------------------------------------------------
void GraphicImage_TransitionScreenToShaderResource(int GrHandle)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return;
	GraphicHandleData& handle = *pHandle;
	if (!handle.IsScreen || handle.CurrentState == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE) return;

	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = handle.Texture.Get();
	barrier.Transition.StateBefore = handle.CurrentState;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	g_pCmdList->ResourceBarrier(1, &barrier);
	handle.CurrentState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
}



// ------------------------------------------------------------------------------------------------
// 描画先画面を設定する
// ------------------------------------------------------------------------------------------------
int SetDrawScreen(int DrawScreen)
{
	if (DrawScreen == DX_SCREEN_BACK)
	{
		g_DrawScreen = DrawScreen;
		return 0;
	}

	// MakeScreenで作成した画面かどうかを確認する
	if (!GraphicImage_GetScreenTarget(DrawScreen, nullptr, nullptr, nullptr, nullptr))
		return -1; // MakeScreenで作成した画面ではない、または無効なハンドル

	g_DrawScreen = DrawScreen;
	// g_UseSetDrawScreenSettingResetがTRUEの場合、本来はここでカメラ・描画範囲をリセットするが、
	// カメラ機能自体が未実装のため現状は何もしていない(カメラ機能実装時に対応予定)
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 描画先画面を取得する
// ------------------------------------------------------------------------------------------------
int GetDrawScreen(void)
{
	return g_DrawScreen;
}

// ------------------------------------------------------------------------------------------------
// SetDrawScreen実行時の設定リセットフラグ
// ------------------------------------------------------------------------------------------------
int SetUseSetDrawScreenSettingReset(int UseFlag)
{
	g_UseSetDrawScreenSettingReset = UseFlag;
	return 0;
}

int GetUseSetDrawScreenSettingReset(void)
{
	return g_UseSetDrawScreenSettingReset;
}

// ------------------------------------------------------------------------------------------------
// 描画先のサイズを取得する
// ------------------------------------------------------------------------------------------------
int GetDrawScreenSize(int* XBuf, int* YBuf)
{
	if (g_DrawScreen == DX_SCREEN_BACK)
	{
		if (XBuf) *XBuf = g_WindowWidth;
		if (YBuf) *YBuf = g_WindowHeight;
		return 0;
	}

	int w, h;
	if (!GraphicImage_GetScreenTarget(g_DrawScreen, nullptr, nullptr, &w, &h))
		return -1;

	if (XBuf) *XBuf = w;
	if (YBuf) *YBuf = h;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 同時描画可能な画面数を取得する
// ------------------------------------------------------------------------------------------------
int GetMultiDrawScreenNum(void)
{
	// 現状は同時に1画面のみ描画可能(裏画面 or MakeScreenの画面のどちらか一方)
	return 1;
}


// ------------------------------------------------------------------------------------------------
// 描画対象にできるグラフィックハンドル(画面)を作成する
// ------------------------------------------------------------------------------------------------
int MakeScreen(int SizeX, int SizeY, int UseAlphaChannel)
{
	if (SizeX <= 0 || SizeY <= 0) return -1;
	// 空いている RTV スロットを探す(DeleteGraph で返却されたスロットも再利用する)
	UINT rtvIndex = 0;
	while (rtvIndex < MaxScreenCount && g_ScreenRtvUsed[rtvIndex]) rtvIndex++;
	if (rtvIndex >= MaxScreenCount) return -1; // 同時作成数の上限に達した

	D3D12_HEAP_PROPERTIES defaultHeapProps = {};
	defaultHeapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_RESOURCE_DESC texDesc = {};
	texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	texDesc.Width = SizeX;
	texDesc.Height = SizeY;
	texDesc.DepthOrArraySize = 1;
	texDesc.MipLevels = 1;
	texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	texDesc.SampleDesc.Count = 1;
	texDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

	D3D12_CLEAR_VALUE clearValue = {};
	clearValue.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	clearValue.Color[0] = 0.0f;
	clearValue.Color[1] = 0.0f;
	clearValue.Color[2] = 0.0f;
	clearValue.Color[3] = UseAlphaChannel ? 0.0f : 1.0f;

	// 普段(SetDrawScreenの対象になっていない間)は「画像」として読める状態にしておく
	Microsoft::WRL::ComPtr<ID3D12Resource> texture;
	HRESULT hr = g_pDevice->CreateCommittedResource(&defaultHeapProps, D3D12_HEAP_FLAG_NONE,
		&texDesc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clearValue, IID_PPV_ARGS(&texture));
	if (FAILED(hr)) return -1;

	// ハンドルを作る(作れなければ、RTV を消費する前に終了する)
	const int grHandle = HandleTable_Add(GraphicImage_GetTable(), 0, -1);
	if (grHandle < 0) return -1;
	GraphicHandleData* data = GraphicImage_Find(grHandle);

	D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = g_pHeapScreenRTV->GetCPUDescriptorHandleForHeapStart();
	rtvHandle.ptr += (SIZE_T)g_ScreenRtvDescriptorSize * rtvIndex;
	g_pDevice->CreateRenderTargetView(texture.Get(), nullptr, rtvHandle);
	g_ScreenRtvUsed[rtvIndex] = true;

	const UINT index = (UINT)HandleValue_GetIndex(grHandle); // SRVのスロットはハンドルの添字
	D3D12_CPU_DESCRIPTOR_HANDLE srvCpuHandle = g_pHeapSRV->GetCPUDescriptorHandleForHeapStart();
	srvCpuHandle.ptr += (SIZE_T)g_SrvDescriptorSize * index;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Texture2D.MipLevels = 1;
	g_pDevice->CreateShaderResourceView(texture.Get(), &srvDesc, srvCpuHandle);

	D3D12_GPU_DESCRIPTOR_HANDLE srvGpuHandle = g_pHeapSRV->GetGPUDescriptorHandleForHeapStart();
	srvGpuHandle.ptr += (UINT64)g_SrvDescriptorSize * index;

	data->Texture = texture;
	data->SrvGpuHandle = srvGpuHandle;
	data->Width = SizeX;
	data->Height = SizeY;
	data->IsScreen = true;
	data->ScreenRtvHandle = rtvHandle;
	data->ScreenRtvIndex = rtvIndex;
	data->CurrentState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

	return grHandle;
}
