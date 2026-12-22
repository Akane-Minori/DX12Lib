#include <cmath>
#include <memory>
#include "screen.h"
#include "screen_internal.h"
#include "../mask/mask_internal.h"
#include "../graphic_internal.h"
#include "../../system/system_internal.h"
#include "../image/image_internal.h"
#include "../draw_setting/draw_setting_internal.h"

int g_DrawScreen = DX_SCREEN_BACK;
int g_UseSetDrawScreenSettingReset = TRUE;
int g_TargetZBuffer = DX_SCREEN_BACK;
int g_MainZBufferBitDepth = 0;
// 今束ねているZバッファの形式番号
static int g_BoundDepthFormat = 0;

// 実際に描画先として設定されている画面( SetDrawScreen と ClearDrawScreen で更新 )
static int g_BoundTargetHandle = DX_SCREEN_BACK;
// マスク用：実際の描画先の RTV の差し替え( Screen_SetTargetOverride )
static bool g_HasTargetOverride = false;
static D3D12_CPU_DESCRIPTOR_HANDLE g_TargetOverrideRtv = {};

// コマンドリストが記録中(Reset済み・Close前)かどうか
bool g_CmdListOpen = false;
// 裏画面(スワップチェインの現在のバッファ)の今のリソース状態
D3D12_RESOURCE_STATES g_BackBufferState = D3D12_RESOURCE_STATE_PRESENT;

// MakeScreen用のRTVディスクリプタヒープ(同時に作成できる画面数の上限も仮で決め打ち)
const UINT MaxScreenCount = 32;
Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapScreenRTV;
UINT g_ScreenRtvDescriptorSize = 0;
// RTVスロットの使用状況(DeleteGraphで返却され、再利用される)
bool g_ScreenRtvUsed[MaxScreenCount] = {};


// ------------------------------------------------------------------------------------------------
// GPUの処理がすべて終わるまで待つ(コマンドリストを実行したあとに呼ぶ)
// ------------------------------------------------------------------------------------------------
// GPU が実行中の、前のフレームのフェンスの値( 0 なら、実行中のフレームはない )
static UINT64 g_PendingFenceValue = 0;

// フェンスが、その値になるまで待つ
static void WaitFenceValue(UINT64 fenceValue)
{
	if (g_pFence->GetCompletedValue() < fenceValue)
	{
		g_pFence->SetEventOnCompletion(fenceValue, g_FenceEvent);
		WaitForSingleObject(g_FenceEvent, INFINITE);
	}
}

static void WaitForGpu()
{
	const UINT64 fenceValue = ++g_FenceValue;
	g_pQueue->Signal(g_pFence.Get(), fenceValue);
	WaitFenceValue(fenceValue);
	// すべて完了したので、実行中のフレームもない
	g_PendingFenceValue = 0;
}

// ------------------------------------------------------------------------------------------------
// GPU が実行中のフレームがあれば、その完了を待つ( 画像の削除、スワップチェーンの作り直し、終了の前に呼ぶ )
// ------------------------------------------------------------------------------------------------
void Screen_WaitPendingFrame()
{
	if (g_PendingFenceValue == 0) return;
	WaitFenceValue(g_PendingFenceValue);
	g_PendingFenceValue = 0;
}

// ------------------------------------------------------------------------------------------------
// 描画可能領域( SetDrawArea )を反映した、シザー矩形を作る
// ------------------------------------------------------------------------------------------------
D3D12_RECT Screen_MakeScissorRect(int Width, int Height)
{
	D3D12_RECT rect = { 0, 0, (LONG)Width, (LONG)Height };

	RECT area;
	if (DrawSetting_GetDrawArea(&area))
	{
		// 描画先より大きくならないようにする( SetDrawScreen で描画先が変わった場合に備える )
		rect.left = area.left < Width ? area.left : (LONG)Width;
		rect.top = area.top < Height ? area.top : (LONG)Height;
		rect.right = area.right < Width ? area.right : (LONG)Width;
		rect.bottom = area.bottom < Height ? area.bottom : (LONG)Height;
	}
	return rect;
}

// ------------------------------------------------------------------------------------------------
// 今の描画可能領域を、記録中のコマンドリストに反映する
// ------------------------------------------------------------------------------------------------
void Screen_ApplyScissor()
{
	if (!g_CmdListOpen) return;

	const D3D12_RECT scissorRect = Screen_MakeScissorRect(g_CurrentTargetWidth, g_CurrentTargetHeight);
	g_pCmdList->RSSetScissorRects(1, &scissorRect);
}

// ------------------------------------------------------------------------------------------------
// Zバッファ( 深度バッファ )
// ------------------------------------------------------------------------------------------------
// 0 番：裏画面、1 + ScreenRtvIndex 番：MakeScreen の画面
static Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapDSV;
static Microsoft::WRL::ComPtr<ID3D12Resource> g_pBackDepth;
static UINT g_DsvDescriptorSize = 0;

static bool EnsureDsvHeap()
{
	// 持ち主ごとに 1 枚。裏画面は 1 枚( 裏画面の大きさ )、MakeScreen の画面は、専用のZバッファを持つ画面ごと( 大きさもサンプル数も画面と同じ )
	// 使う設定になったとき、または ClearDrawScreenZBuffer で、初めて作る。形式は、裏画面が SetZBufferBitDepth( 既定 16 )、画面が作成設定( 既定 16 )
	// 描画先が使うZバッファは、本家と同じ規則で決める( ResolveDepthOwner )
	if (g_pHeapDSV) return true;
	D3D12_DESCRIPTOR_HEAP_DESC desc = {};
	desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
	desc.NumDescriptors = MaxScreenCount + 1;
	desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	if (FAILED(g_pDevice->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&g_pHeapDSV)))) return false;
	g_DsvDescriptorSize = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	return true;
}

static D3D12_CPU_DESCRIPTOR_HANDLE DsvHandleAt(UINT Slot)
{
	D3D12_CPU_DESCRIPTOR_HANDLE handle = g_pHeapDSV->GetCPUDescriptorHandleForHeapStart();
	handle.ptr += (SIZE_T)g_DsvDescriptorSize * Slot;
	return handle;
}

int Screen_ZFormatIndex(int BitDepth)
{
	switch (BitDepth)
	{
	case 24: return 1;
	case 32: return 2;
	// 16、0、ほかの値
	default: return 0;
	}
}

DXGI_FORMAT Screen_DepthFormatOf(int FormatIndex)
{
	switch (FormatIndex)
	{
	case 1: return DXGI_FORMAT_D24_UNORM_S8_UINT;
	case 2: return DXGI_FORMAT_D32_FLOAT;
	default: return DXGI_FORMAT_D16_UNORM;
	}
}

// Zバッファの持ち主の、Zバッファの形式番号
static int OwnerDepthFormatIndex(int Owner)
{
	if (Owner == DX_SCREEN_BACK) return Screen_ZFormatIndex(g_MainZBufferBitDepth);
	const GraphicHandleData* pOwner = GraphicImage_Find(Owner);
	return pOwner != nullptr ? pOwner->ZBufferFormat : 0;
}

// 描画先( Target )が使うZバッファの持ち主を決める( 本家の Graphics_Hardware_D3D11_SetupUseZBuffer_PF_Base と同じ規則 )
// 戻り値：DX_SCREEN_BACK( 裏画面のZバッファ )、専用のZバッファを持つ MakeScreen の画面のハンドル、または -1( 使うZバッファなし )
//   描画先が MakeScreen の画面：SetDrawZBuffer の画像が、描画先以上の大きさなら、その画像。なければ、描画先の専用のもの。
//                               それも無ければ、大きさが裏画面と同じなら裏画面のもの、違えばなし
//   描画先が裏画面：SetDrawZBuffer の画像が、裏画面と同じ大きさなら、その画像。なければ、裏画面のもの
//   ( SetDrawZBuffer の画像が、専用のZバッファを持たないときは、なし )
//   ( 独自：持ち主と描画先で、サンプル数が違うときも、なし。合わないと D3D12 では描けないため )
static int ResolveDepthOwner(int Target)
{
	GraphicHandleData* pTarget = nullptr;
	int targetWidth = g_WindowWidth;
	int targetHeight = g_WindowHeight;
	int targetSamples = 1;
	if (Target != DX_SCREEN_BACK)
	{
		pTarget = GraphicImage_Find(Target);
		if (pTarget == nullptr || !pTarget->IsScreen) return -1;
		targetWidth = pTarget->Width;
		targetHeight = pTarget->Height;
		targetSamples = pTarget->Samples >= 2 ? pTarget->Samples : 1;
	}

	const GraphicHandleData* pZ = g_TargetZBuffer != DX_SCREEN_BACK ? GraphicImage_Find(g_TargetZBuffer) : nullptr;

	int owner = DX_SCREEN_BACK;
	if (pTarget != nullptr)
	{
		if (pZ != nullptr && pZ->Width >= targetWidth && pZ->Height >= targetHeight) owner = g_TargetZBuffer;
		else if (pTarget->ZBufferFlag) owner = Target;
		else if (targetWidth != g_WindowWidth || targetHeight != g_WindowHeight) return -1;
	}
	else
	{
		if (pZ != nullptr && pZ->Width == g_WindowWidth && pZ->Height == g_WindowHeight) owner = g_TargetZBuffer;
	}

	if (owner == DX_SCREEN_BACK) return targetSamples == 1 ? DX_SCREEN_BACK : -1;

	const GraphicHandleData* pOwner = GraphicImage_Find(owner);
	if (pOwner == nullptr || !pOwner->IsScreen || !pOwner->ZBufferFlag) return -1;
	const int ownerSamples = pOwner->Samples >= 2 ? pOwner->Samples : 1;
	return ownerSamples == targetSamples ? owner : -1;
}

bool Screen_GetDepthDSV(int Screen, bool Create, D3D12_CPU_DESCRIPTOR_HANDLE* pDsv)
{
	Microsoft::WRL::ComPtr<ID3D12Resource>* pDepth = nullptr;
	UINT slot = 0;
	int width = 0, height = 0, samples = 1;
	int formatIndex = Screen_ZFormatIndex(g_MainZBufferBitDepth);
	if (Screen == DX_SCREEN_BACK)
	{
		pDepth = std::addressof(g_pBackDepth);
		width = g_WindowWidth;
		height = g_WindowHeight;
	}
	else
	{
		GraphicHandleData* pScreen = GraphicImage_Find(Screen);
		if (pScreen == nullptr || !pScreen->IsScreen || !pScreen->Texture) return false;
		// 専用のZバッファを持たない画面
		if (!pScreen->ZBufferFlag) return false;
		formatIndex = pScreen->ZBufferFormat;
		pDepth = std::addressof(pScreen->DepthTexture);
		slot = 1 + pScreen->ScreenRtvIndex;
		width = pScreen->Width;
		height = pScreen->Height;
		samples = pScreen->Samples >= 2 ? pScreen->Samples : 1;
	}

	if (!(*pDepth))
	{
		if (!Create) return false;
		if (!EnsureDsvHeap()) return false;

		DrawSettingZBuffer zSetting;
		DrawSetting_GetZBuffer(&zSetting);

		D3D12_HEAP_PROPERTIES heapProps = {};
		heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
		D3D12_RESOURCE_DESC resDesc = {};
		resDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		resDesc.Width = (UINT64)width;
		resDesc.Height = (UINT)height;
		resDesc.DepthOrArraySize = 1;
		resDesc.MipLevels = 1;
		const DXGI_FORMAT depthFormat = Screen_DepthFormatOf(formatIndex);
		resDesc.Format = depthFormat;
		resDesc.SampleDesc.Count = (UINT)samples;
		resDesc.SampleDesc.Quality = 0;
		resDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
		resDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
		D3D12_CLEAR_VALUE clearValue = {};
		clearValue.Format = depthFormat;
		clearValue.DepthStencil.Depth = zSetting.ReversedZ ? 0.0f : 1.0f;
		clearValue.DepthStencil.Stencil = 0;
		if (FAILED(g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &resDesc,
			D3D12_RESOURCE_STATE_DEPTH_WRITE, &clearValue, IID_PPV_ARGS(pDepth->GetAddressOf())))) return false;
		(*pDepth)->SetName(Screen == DX_SCREEN_BACK ? L"DepthBuffer_Back" : L"DepthBuffer_Screen");

		D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
		dsvDesc.Format = depthFormat;
		dsvDesc.ViewDimension = samples > 1 ? D3D12_DSV_DIMENSION_TEXTURE2DMS : D3D12_DSV_DIMENSION_TEXTURE2D;
		dsvDesc.Flags = D3D12_DSV_FLAG_NONE;
		g_pDevice->CreateDepthStencilView(pDepth->Get(), &dsvDesc, DsvHandleAt(slot));
	}

	if (!EnsureDsvHeap()) return false;
	*pDsv = DsvHandleAt(slot);
	return true;
}

int Screen_ClearDepth(int Screen, bool Create)
{
	D3D12_CPU_DESCRIPTOR_HANDLE dsv = {};
	const int owner = ResolveDepthOwner(Screen);
	// 使うZバッファが無い( 本家も、何もクリアしない )
	if (owner == -1) return 0;
	if (!Screen_GetDepthDSV(owner, Create, &dsv)) return Create ? -1 : 0;

	DrawSettingZBuffer zSetting;
	DrawSetting_GetZBuffer(&zSetting);
	g_pCmdList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, zSetting.ReversedZ ? 0.0f : 1.0f, 0, 0, nullptr);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// いまの描画先を、実際の描画先として設定する
// ------------------------------------------------------------------------------------------------
int Screen_BindDrawTarget(D3D12_CPU_DESCRIPTOR_HANDLE* pRtv)
{
	// いまの描画先( SetDrawScreen で指定した画面 )を、実際の描画先として設定する( クリアはしない )
	//   SetDrawScreen と ClearDrawScreen から呼ぶ。本家の SetDrawScreen は、すぐに描画先が切り替わる。
	//   pRtv が nullptr でなければ、描画先の RTV を返す。無効な描画先なら -1
	// 描画先が変わる前に、溜まっている描画を出し切る( 描画設定は、描画先の形式で選ぶため )
	// ( コマンドリストが閉じているときは、まだ何も出せないので、そのまま )
	if (g_CmdListOpen) FlushCurrentBatch();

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

	ScreenFormat targetFormat = ScreenFormat_RGBA8;
	int targetSamples = 1;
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
			// 無効な描画先ハンドル
			return -1;

		// 既にRENDER_TARGETなら何もしない
		GraphicImage_TransitionScreenToRenderTarget(drawScreen);
		GraphicHandleData* pScreen = GraphicImage_Find(drawScreen);
		targetFormat = pScreen->Format;
		if (pScreen->MsTexture)
		{
			targetSamples = pScreen->Samples;
			// これから描くので、変換( Resolve )が必要になる
			pScreen->MsDirty = true;
		}
	}

	g_BoundTargetHandle = drawScreen;
	g_CurrentTargetFormat = targetFormat;
	g_CurrentTargetSamples = targetSamples;
	g_CurrentTargetWidth = targetWidth;
	g_CurrentTargetHeight = targetHeight;

	g_pCmdList->OMSetRenderTargets(1, &targetRtvHandle, FALSE, nullptr);

	D3D12_VIEWPORT viewport = { 0.0f, 0.0f, (float)targetWidth, (float)targetHeight, 0.0f, 1.0f };
	D3D12_RECT scissorRect = Screen_MakeScissorRect(targetWidth, targetHeight);
	g_pCmdList->RSSetViewports(1, &viewport);
	g_pCmdList->RSSetScissorRects(1, &scissorRect);

	if (pRtv != nullptr) *pRtv = targetRtvHandle;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 指定した描画先をクリアする(SetDrawScreenで指定している画面が対象)
// ------------------------------------------------------------------------------------------------
int ClearDrawScreen(void)
{
	const int drawScreen = GetDrawScreen();
	D3D12_CPU_DESCRIPTOR_HANDLE targetRtvHandle = {};
	// 無効な描画先ハンドル
	if (Screen_BindDrawTarget(&targetRtvHandle) != 0) return -1;

	// 背景色( SetBackgroundColor )でクリアする
	// αは、αのある MakeScreen の画面だけ、背景色のα( 既定 0 )を使う( 本家と同じ )。裏画面と、αのない画面は、不透明
	int backgroundRed = 0, backgroundGreen = 0, backgroundBlue = 0, backgroundAlpha = 0;
	DrawSetting_GetBackgroundColor(&backgroundRed, &backgroundGreen, &backgroundBlue, &backgroundAlpha);
	float clearAlpha = 1.0f;
	if (drawScreen != DX_SCREEN_BACK)
	{
		const GraphicHandleData* pScreen = GraphicImage_Find(drawScreen);
		if (pScreen != nullptr && pScreen->ScreenHasAlpha) clearAlpha = backgroundAlpha / 255.0f;
	}
	const float clearColor[4] = { backgroundRed / 255.0f, backgroundGreen / 255.0f, backgroundBlue / 255.0f, clearAlpha };
	g_pCmdList->ClearRenderTargetView(targetRtvHandle, clearColor, 0, nullptr);

	// 深度バッファもクリアする( 本家と同じ。Zバッファを使う設定なら、まだ無くても作る。使わない設定なら、作ってあるときだけ )
	Screen_ClearDepth(drawScreen, DrawSetting_UseZBuffer());
	// ClearRectが指定された場合の部分クリアは、後で対応予定

	return 0;
}

// ScreenFlip で、垂直同期を待つか( 既定 TRUE )
static int g_WaitVSyncFlag = 1;

// ------------------------------------------------------------------------------------------------
// ScreenFlip で、垂直同期を待つかを設定する( 本家の D3D11 と同じ：初期化の後でも有効。常に 0 )
// ------------------------------------------------------------------------------------------------
int SetWaitVSyncFlag(int Flag)
{
	g_WaitVSyncFlag = Flag ? 1 : 0;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// ScreenFlip で、垂直同期を待つかを取得する
// ------------------------------------------------------------------------------------------------
int GetWaitVSyncFlag(void)
{
	return g_WaitVSyncFlag;
}

// ------------------------------------------------------------------------------------------------
// 裏画面を表画面に反映する( ScreenFlip と ScreenCopy )。
// ------------------------------------------------------------------------------------------------
static void TransitionResource(ID3D12Resource* pResource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);

// ScreenCopy 用：表画面に写した裏画面( SrcIndex )の内容を、いまの裏画面へ写して、そのまま描き続けられる状態にする
//   ( Present で裏画面の番号が入れ替わるので、写さないと、別の古い内容の画面になってしまう )
static void KeepBackBuffer(UINT SrcIndex)
{
	const UINT dstIndex = g_pSwapChain->GetCurrentBackBufferIndex();
	g_FrameIndex = dstIndex;
	g_pCmdAllocator[g_FrameIndex]->Reset();
	g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);
	g_CmdListOpen = true;

	ID3D12Resource* pDst = g_pColorBuffer[dstIndex].Get();
	if (dstIndex != SrcIndex)
	{
		ID3D12Resource* pSrc = g_pColorBuffer[SrcIndex].Get();
		TransitionResource(pSrc, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE);
		TransitionResource(pDst, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST);
		g_pCmdList->CopyResource(pDst, pSrc);
		TransitionResource(pSrc, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT);
		TransitionResource(pDst, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
	}
	else
	{
		TransitionResource(pDst, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
	}
	g_BackBufferState = D3D12_RESOURCE_STATE_RENDER_TARGET;

	// 描画先を、記録中のコマンドリストに設定し直す( このあと、クリアしなくても描ける )
	Screen_RestoreBoundTarget();
}

// ScreenFlip を取りやめるとき：溜まっている描画を実行して、完了を待つ( 表画面には出さない。裏画面の内容は、そのまま残る )
static void ExecutePendingWithoutPresent()
{
	FlushCurrentBatch();
	// 開いているコマンドリストがなければ、溜まっているものはない
	if (!g_CmdListOpen) return;

	g_pCmdList->Close();
	ID3D12CommandList* lists[] = { g_pCmdList.Get() };
	g_pQueue->ExecuteCommandLists(1, lists);
	g_CmdListOpen = false;

	const UINT64 fenceValue = ++g_FenceValue;
	g_pQueue->Signal(g_pFence.Get(), fenceValue);
	WaitFenceValue(fenceValue);
	g_PendingFenceValue = 0;
	// GPU が読み終えたので、頂点バッファの書き込み位置を先頭に戻す
	Graphic_ResetFrameBuffers();
}

// SetGraphMode で画面の大きさが変わったとき：描画を終わらせてから、裏画面と、裏画面のZバッファを、新しい大きさで作り直す
void Graphic_ResizeBackBuffer()
{
	if (!g_pSwapChain) return;
	// 溜まっている描画を実行して、GPU の完了を待つ( 古い裏画面を使うものを、残さない )
	ExecutePendingWithoutPresent();
	WaitForGpu();
	Graphic_ResetFrameBuffers();

	g_pBackDepth.Reset();
	for (UINT i = 0; i < FrameCount; ++i) g_pColorBuffer[i].Reset();
	Graphic_CreateColorBuffers();
	// 裏画面を写す処理が持っている SRV も、新しい裏画面に向ける
	GraphicPresent_RefreshColorSrv();
	g_BackBufferState = D3D12_RESOURCE_STATE_PRESENT;
	g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
}

// KeepBack が TRUE なら、ScreenCopy( 裏画面は、そのまま )。FALSE なら、ScreenFlip
static int ScreenFlipCore(bool KeepBack)
{
	// LoadPauseGraph の画像があって、アプリが非アクティブなら、フリップしない( 本家と同じ：表画面には出さない )
	// 本家は描画をすぐ実行するので溜まらないが、D3D12 は実行しないとコマンドが溜まり続けるので、ここで実行しておく
	if (GraphicImage_PauseGraphFlipCancel())
	{
		ExecutePendingWithoutPresent();
		return 0;
	}

	FlushCurrentBatch();

	// 写す裏画面の番号( このフレームで裏画面に描いていれば、それ )
	const UINT srcIndex = (g_BackBufferState == D3D12_RESOURCE_STATE_RENDER_TARGET) ? g_FrameIndex : g_pSwapChain->GetCurrentBackBufferIndex();

	// ウィンドウの大きさが変わっていたら、スワップチェーンを作り直す
	GraphicPresent_Resize();

	if (!g_CmdListOpen)
	{
		g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
		g_pCmdAllocator[g_FrameIndex]->Reset();
		g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);
		g_CmdListOpen = true;
	}

	// 裏画面をウィンドウに写す
	GraphicPresent_Record(srcIndex, g_BackBufferState);
	g_BackBufferState = D3D12_RESOURCE_STATE_PRESENT;

	g_pCmdList->Close();
	ID3D12CommandList* lists[] = { g_pCmdList.Get() };
	g_pQueue->ExecuteCommandLists(1, lists);
	g_CmdListOpen = false;

	GraphicPresent_Present(g_WaitVSyncFlag ? 1 : 0);

	// GPU の完了を待つ。ただし、今のフレームではなく、1つ前のフレームの完了だけ待つ( CPU が次のフレームを作っている間に、GPU が今のフレームを実行する )
	// 次のフレームが、今のフレームと同じ頂点バッファ・裏画面・コマンドアロケータを使わないときだけ、そうする。
	// 使うとき( 転送先ウインドウがある、マスクを使った、裏画面の番号が変わらない )は、今のフレームの完了を待つ
	const UINT64 fenceValue = ++g_FenceValue;
	g_pQueue->Signal(g_pFence.Get(), fenceValue);
	const bool overlap = !GraphicPresent_UsesTarget() && !GraphicMaskDraw_IsUsedInFrame()
		&& g_pSwapChain->GetCurrentBackBufferIndex() != srcIndex;
	if (overlap)
	{
		// 1つ前のフレームが終わっていれば、その頂点バッファの領域を、次の次のフレームで使い直せる
		if (g_PendingFenceValue != 0) WaitFenceValue(g_PendingFenceValue);
		g_PendingFenceValue = fenceValue;
		Graphic_AdvanceFrame();
	}
	else
	{
		WaitFenceValue(fenceValue);
		g_PendingFenceValue = 0;
		// GPUが読み終えたので、頂点バッファの書き込み位置を先頭に戻す
		Graphic_ResetFrameBuffers();
	}

	// GetFPS 用
	Clock_RecordScreenFlipTime();

	if (KeepBack) KeepBackBuffer(srcIndex);

	return 0;
}

int ScreenFlip(void)
{
	return ScreenFlipCore(false);
}

int ScreenCopy(void)
{
	return ScreenFlipCore(true);
}


// ------------------------------------------------------------------------------------------------
// 現在の描画先の1ピクセルを読み戻す( GetPixel 用 )
// ------------------------------------------------------------------------------------------------
// 読み戻し用のバッファ(1ピクセル分。テクスチャのコピー先は、1行を256バイトに揃える決まり)
static Microsoft::WRL::ComPtr<ID3D12Resource> g_pPixelReadback;

static void TransitionResource(ID3D12Resource* pResource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
{
	// 溜まっている描画を出し、1ピクセルを読み戻し用バッファへコピーして、GPUの完了を待つ。
	// 描画の途中(コマンドリストが開いていた場合)は、実行のあとにリストを開き直して、描画先を設定し直す。
	if (before == after) return;
	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = pResource;
	barrier.Transition.StateBefore = before;
	barrier.Transition.StateAfter = after;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	g_pCmdList->ResourceBarrier(1, &barrier);
}

// 今の描画先の情報
struct DrawTargetInfo
{
	ID3D12Resource* pResource;
	D3D12_RESOURCE_STATES State;
	D3D12_CPU_DESCRIPTOR_HANDLE RtvHandle;
	int Width;
	int Height;
	ScreenFormat Format;
	// 実行のあとにリストを開き直すとき、描画先( RTV )を設定し直すか
	bool RebindRtv;
};

// 今の描画先の情報を取得する。描画先が無効なら false( 裏画面の場合は、g_FrameIndex も更新する )
static bool GetDrawTargetInfo(DrawTargetInfo* pInfo)
{
	pInfo->pResource = nullptr;
	pInfo->State = D3D12_RESOURCE_STATE_PRESENT;
	pInfo->RtvHandle = {};
	pInfo->Width = g_WindowWidth;
	pInfo->Height = g_WindowHeight;
	pInfo->Format = ScreenFormat_RGBA8;
	pInfo->RebindRtv = false;

	if (g_DrawScreen == DX_SCREEN_BACK)
	{
		g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
		pInfo->pResource = g_pColorBuffer[g_FrameIndex].Get();
		pInfo->State = g_BackBufferState;
		pInfo->RtvHandle = g_pHeapRTV->GetCPUDescriptorHandleForHeapStart();
		pInfo->RtvHandle.ptr += g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV) * g_FrameIndex;
		pInfo->RebindRtv = (pInfo->State == D3D12_RESOURCE_STATE_RENDER_TARGET);
		return true;
	}

	GraphicHandleData* pHandle = GraphicImage_Find(g_DrawScreen);
	if (pHandle == nullptr || !pHandle->IsScreen || !pHandle->Texture) return false;
	pInfo->pResource = pHandle->Texture.Get();
	pInfo->State = pHandle->CurrentState;
	pInfo->RtvHandle = pHandle->ScreenRtvHandle;
	pInfo->Width = pHandle->Width;
	pInfo->Height = pHandle->Height;
	pInfo->Format = pHandle->Format;
	// マルチサンプルの画面は、Texture が常に PIXEL_SHADER_RESOURCE なので、状態では判断できない( 描画先として設定中かで決める )
	pInfo->RebindRtv = pHandle->MsTexture ? (g_BoundTargetHandle == g_DrawScreen) : (pHandle->CurrentState == D3D12_RESOURCE_STATE_RENDER_TARGET);
	return true;
}

// コマンドリストを閉じて実行し、GPUの完了を待つ
static void ExecuteAndWaitGpu()
{
	g_pCmdList->Close();
	ID3D12CommandList* lists[] = { g_pCmdList.Get() };
	g_pQueue->ExecuteCommandLists(1, lists);
	g_CmdListOpen = false;
	WaitForGpu();
	// GPUが読み終えたので、頂点バッファの書き込み位置を先頭に戻す
	Graphic_ResetFrameBuffers();
}

// ------------------------------------------------------------------------------------------------
// マルチサンプルの画面を、通常のテクスチャへ変換( Resolve )する
// ------------------------------------------------------------------------------------------------
void Screen_ResolveIfNeeded(int GrHandle)
{
	// 変換が必要なのは、描画のあと( MsDirty )か、今まさに描いている画面のとき。
	// コマンドリストに記録するだけで、GPUの完了は待たない。
	if (GrHandle == (int)DX_SCREEN_BACK) return;
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr || !pHandle->IsScreen || !pHandle->MsTexture || !pHandle->Texture) return;

	const bool isBound = (g_BoundTargetHandle == GrHandle);
	if (!pHandle->MsDirty && !isBound) return;

	// 今描いている画面なら、溜まっている描画を先に出す( 変換に含めるため )
	if (isBound && g_CmdListOpen) FlushCurrentBatch();

	if (!g_CmdListOpen)
	{
		g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
		g_pCmdAllocator[g_FrameIndex]->Reset();
		g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);
		g_CmdListOpen = true;
	}

	ID3D12Resource* pMs = pHandle->MsTexture.Get();
	ID3D12Resource* pDest = pHandle->Texture.Get();
	const D3D12_RESOURCE_STATES destState = pHandle->CurrentState;

	TransitionResource(pMs, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
	TransitionResource(pDest, destState, D3D12_RESOURCE_STATE_RESOLVE_DEST);
	g_pCmdList->ResolveSubresource(pDest, 0, pMs, 0, Graphic_FormatToDxgi(pHandle->Format));
	TransitionResource(pDest, D3D12_RESOURCE_STATE_RESOLVE_DEST, destState);
	TransitionResource(pMs, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);

	// 今描いている画面は、このあとも描かれるので、変換が必要なまま( 描画先から外れたあとも、この印で変換される )
	pHandle->MsDirty = isBound;
}

// 描画の途中だった場合に、リストを開き直して、描画先を設定し直す( このあとも、そのまま描画を続けられるように )
static void ReopenCommandList(const DrawTargetInfo& Info)
{
	g_pCmdAllocator[g_FrameIndex]->Reset();
	g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);
	g_CmdListOpen = true;

	if (Info.RebindRtv)
	{
		g_pCmdList->OMSetRenderTargets(1, &Info.RtvHandle, FALSE, nullptr);

		D3D12_VIEWPORT viewport = { 0.0f, 0.0f, (float)Info.Width, (float)Info.Height, 0.0f, 1.0f };
		D3D12_RECT scissorRect = Screen_MakeScissorRect(Info.Width, Info.Height);
		g_pCmdList->RSSetViewports(1, &viewport);
		g_pCmdList->RSSetScissorRects(1, &scissorRect);
	}
}

// ------------------------------------------------------------------------------------------------
// コマンドリストを使う作業の、前後の処理
// ------------------------------------------------------------------------------------------------
bool Screen_BeginCommands()
{
	const bool wasOpen = g_CmdListOpen;
	if (!wasOpen)
	{
		// ScreenFlip の直後の g_FrameIndex は、GPU が実行中のフレームの番号のまま。そのアロケータをリセットしないよう、今の裏画面の番号にする
		g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
		g_pCmdAllocator[g_FrameIndex]->Reset();
		g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);
		g_CmdListOpen = true;
	}
	return wasOpen;
}

void Screen_EndCommands(bool WasOpen)
{
	if (!WasOpen) ExecuteAndWaitGpu();
}

// ------------------------------------------------------------------------------------------------
// 実際の描画先を、記録中のコマンドリストに設定し直す
// ------------------------------------------------------------------------------------------------
// 実際の描画先の RTV を取得する( 画像として使われたあとなら、描画先の状態へ戻す )。取得できなければ false
static bool GetBoundTargetRtv(D3D12_CPU_DESCRIPTOR_HANDLE* pRtv)
{
	// ( 別の画面に描いたあと、普段の描画に戻すために呼ぶ。描画先が設定されていなければ、何もしない )
	if (g_HasTargetOverride)
	{
		*pRtv = g_TargetOverrideRtv;
		return true;
	}

	if (g_BoundTargetHandle == DX_SCREEN_BACK)
	{
		// まだ描画先になっていない
		if (g_BackBufferState != D3D12_RESOURCE_STATE_RENDER_TARGET) return false;
		*pRtv = g_pHeapRTV->GetCPUDescriptorHandleForHeapStart();
		pRtv->ptr += g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV) * g_FrameIndex;
		return true;
	}

	GraphicHandleData* pHandle = GraphicImage_Find(g_BoundTargetHandle);
	if (pHandle == nullptr || !pHandle->IsScreen || !pHandle->Texture) return false;
	// 画像として使われたあとなら、描画先の状態へ戻す
	GraphicImage_TransitionScreenToRenderTarget(g_BoundTargetHandle);
	*pRtv = pHandle->ScreenRtvHandle;
	return true;
}

void Screen_SetTargetOverride(const D3D12_CPU_DESCRIPTOR_HANDLE* pRtv)
{
	g_HasTargetOverride = (pRtv != nullptr);
	if (pRtv != nullptr) g_TargetOverrideRtv = *pRtv;
}

// マスク用：実際の描画先の情報
bool Screen_GetBoundTargetInfo(ScreenBoundTargetInfo* pInfo)
{
	if (!g_CmdListOpen) return false;

	if (g_BoundTargetHandle == DX_SCREEN_BACK)
	{
		// まだ描画先になっていない
		if (g_BackBufferState != D3D12_RESOURCE_STATE_RENDER_TARGET) return false;
		pInfo->pResource = g_pColorBuffer[g_FrameIndex].Get();
		pInfo->Rtv = g_pHeapRTV->GetCPUDescriptorHandleForHeapStart();
		pInfo->Rtv.ptr += g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV) * g_FrameIndex;
	}
	else
	{
		GraphicHandleData* pHandle = GraphicImage_Find(g_BoundTargetHandle);
		if (pHandle == nullptr || !pHandle->IsScreen || !pHandle->Texture) return false;
		// マルチサンプルの画面は、まだ対応しない
		if (pHandle->MsTexture) return false;
		// 画像として使われたあとなら、描画先の状態へ戻す
		GraphicImage_TransitionScreenToRenderTarget(g_BoundTargetHandle);
		pInfo->pResource = pHandle->Texture.Get();
		pInfo->Rtv = pHandle->ScreenRtvHandle;
	}
	pInfo->Format = g_CurrentTargetFormat;
	pInfo->Width = g_CurrentTargetWidth;
	pInfo->Height = g_CurrentTargetHeight;
	return true;
}

void Screen_RestoreBoundTarget()
{
	if (!g_CmdListOpen) return;

	D3D12_CPU_DESCRIPTOR_HANDLE rtv = {};
	if (!GetBoundTargetRtv(&rtv)) return;

	g_pCmdList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
	D3D12_VIEWPORT viewport = { 0.0f, 0.0f, (float)g_CurrentTargetWidth, (float)g_CurrentTargetHeight, 0.0f, 1.0f };
	D3D12_RECT scissorRect = Screen_MakeScissorRect(g_CurrentTargetWidth, g_CurrentTargetHeight);
	g_pCmdList->RSSetViewports(1, &viewport);
	g_pCmdList->RSSetScissorRects(1, &scissorRect);
}

// ------------------------------------------------------------------------------------------------
// 実際の描画先に、深度バッファも一緒に束ねる( ビューポートとシザーは、そのまま )
// ------------------------------------------------------------------------------------------------
bool Screen_BindTargetWithDepth()
{
	if (!g_CmdListOpen) return false;

	D3D12_CPU_DESCRIPTOR_HANDLE rtv = {};
	if (!GetBoundTargetRtv(&rtv)) return false;

	// 使うZバッファの持ち主を決める( 無ければ、Zなしで描く )
	const int owner = ResolveDepthOwner(g_BoundTargetHandle);
	if (owner == -1) return false;

	D3D12_CPU_DESCRIPTOR_HANDLE dsv = {};
	if (!Screen_GetDepthDSV(owner, false, &dsv))
	{
		// まだ無いので、作ってクリアする( 作ったばかりの深度バッファは、中身が決まっていない )
		if (Screen_ClearDepth(g_BoundTargetHandle, true) != 0) return false;
		if (!Screen_GetDepthDSV(owner, false, &dsv)) return false;
	}

	g_BoundDepthFormat = OwnerDepthFormatIndex(owner);
	g_pCmdList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
	return true;
}

// ------------------------------------------------------------------------------------------------
// 今束ねているZバッファの形式番号
// ------------------------------------------------------------------------------------------------
int Screen_GetBoundDepthFormat()
{
	return g_BoundDepthFormat;
}

// ------------------------------------------------------------------------------------------------
// 画面の専用のZバッファを捨てる( 溜まっている描画を出して、GPU の完了を待ってから )
// ------------------------------------------------------------------------------------------------
void Screen_ReleaseDepth(int GrHandle)
{
	GraphicHandleData* pScreen = GraphicImage_Find(GrHandle);
	if (pScreen == nullptr || !pScreen->DepthTexture) return;
	Screen_SyncGpu();
	pScreen->DepthTexture.Reset();
}

// ------------------------------------------------------------------------------------------------
// 記録中の描画をGPUに実行させて、完了を待つ
// ------------------------------------------------------------------------------------------------
void Screen_SyncGpu()
{
	// 溜まっている描画を、コマンドリストに出す
	FlushCurrentBatch();

	// 記録中でなければ、GPUが前の実行を終えるのを待つだけ
	if (!g_CmdListOpen)
	{
		WaitForGpu();
		return;
	}

	// 描画先が無効でも、実行と完了待ちは行う( 開き直したあとの描画先設定だけ、行わない )
	DrawTargetInfo info = {};
	const bool validTarget = GetDrawTargetInfo(&info);

	ExecuteAndWaitGpu();

	// 描画の途中だったので、リストを開き直す
	if (validTarget) ReopenCommandList(info);
	else
	{
		g_pCmdAllocator[g_FrameIndex]->Reset();
		g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);
		g_CmdListOpen = true;
	}
}

// 16bit 浮動小数点( half )を float にする
static float HalfToFloat(unsigned short h)
{
	const unsigned int sign = (h >> 15) & 1u;
	const unsigned int exponent = (h >> 10) & 0x1fu;
	const unsigned int mantissa = h & 0x3ffu;
	float value;
	if (exponent == 0) value = std::ldexp((float)mantissa, -24);
	// NaN は 0、無限大は大きな値( 下で 255 に丸める )
	else if (exponent == 31) value = mantissa ? 0.0f : 1.0e30f;
	else value = std::ldexp((float)(mantissa | 0x400u), (int)exponent - 25);
	return sign ? -value : value;
}

// 0〜1 の値を 0〜255 にする( 範囲外は丸める )
static unsigned char FloatToByte(float v)
{
	if (!(v > 0.0f)) return 0;
	if (v >= 1.0f) return 255;
	return (unsigned char)(v * 255.0f + 0.5f);
}

// 読み戻した1ピクセル分のデータを、RGBA 8bit にする( 足りないチャンネルは、G、B が 0、A が 255 )
static void ConvertPixelToRgba8(ScreenFormat Format, const unsigned char* pData, unsigned char rgba[4])
{
	rgba[0] = rgba[1] = rgba[2] = 0;
	rgba[3] = 255;
	switch (Format)
	{
	case ScreenFormat_R8:
		rgba[0] = pData[0];
		break;
	case ScreenFormat_RG8:
		rgba[0] = pData[0]; rgba[1] = pData[1];
		break;
	case ScreenFormat_R16F:
	case ScreenFormat_RG16F:
	case ScreenFormat_RGBA16F:
	{
		const unsigned short* pHalf = (const unsigned short*)pData;
		const UINT channels = Graphic_FormatBytesPerPixel(Format) / 2;
		for (UINT i = 0; i < channels; i++) rgba[i] = FloatToByte(HalfToFloat(pHalf[i]));
		break;
	}
	default:
		memcpy(rgba, pData, 4);
		break;
	}
}

bool Screen_ReadPixel(int x, int y, unsigned char rgba[4])
{
	// 描画先の情報
	DrawTargetInfo info;
	if (!GetDrawTargetInfo(&info)) return false;
	ID3D12Resource* pTarget = info.pResource;
	const D3D12_RESOURCE_STATES state = info.State;
	const int width = info.Width;
	const int height = info.Height;

	if (x < 0 || y < 0 || x >= width || y >= height) return false;

	// 読み戻し用のバッファ(最初の1回だけ作る)
	if (!g_pPixelReadback)
	{
		D3D12_HEAP_PROPERTIES heapProps = {};
		heapProps.Type = D3D12_HEAP_TYPE_READBACK;

		D3D12_RESOURCE_DESC bufDesc = {};
		bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		bufDesc.Width = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
		bufDesc.Height = 1;
		bufDesc.DepthOrArraySize = 1;
		bufDesc.MipLevels = 1;
		bufDesc.Format = DXGI_FORMAT_UNKNOWN;
		bufDesc.SampleDesc.Count = 1;
		bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

		HRESULT hr = g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
			D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&g_pPixelReadback));
		if (FAILED(hr)) return false;
	}

	// 溜まっている描画を、コマンドリストに出す
	FlushCurrentBatch();

	const bool wasOpen = g_CmdListOpen;
	if (!wasOpen)
	{
		// ScreenFlip の直後の g_FrameIndex は、GPU が実行中のフレームの番号のまま。そのアロケータをリセットしないよう、今の裏画面の番号にする
		g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
		g_pCmdAllocator[g_FrameIndex]->Reset();
		g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);
		g_CmdListOpen = true;
	}

	// マルチサンプルの画面なら、読む前に通常のテクスチャへ変換する
	Screen_ResolveIfNeeded(g_DrawScreen);

	// 1ピクセルをコピーする( 描画先は、コピー元の状態にして、あとで元の状態に戻す )
	TransitionResource(pTarget, state, D3D12_RESOURCE_STATE_COPY_SOURCE);

	D3D12_TEXTURE_COPY_LOCATION src = {};
	src.pResource = pTarget;
	src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
	src.SubresourceIndex = 0;

	D3D12_TEXTURE_COPY_LOCATION dst = {};
	dst.pResource = g_pPixelReadback.Get();
	dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
	dst.PlacedFootprint.Offset = 0;
	dst.PlacedFootprint.Footprint.Format = Graphic_FormatToDxgi(info.Format);
	dst.PlacedFootprint.Footprint.Width = 1;
	dst.PlacedFootprint.Footprint.Height = 1;
	dst.PlacedFootprint.Footprint.Depth = 1;
	dst.PlacedFootprint.Footprint.RowPitch = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;

	const D3D12_BOX box = { (UINT)x, (UINT)y, 0, (UINT)x + 1, (UINT)y + 1, 1 };
	g_pCmdList->CopyTextureRegion(&dst, 0, 0, 0, &src, &box);

	TransitionResource(pTarget, D3D12_RESOURCE_STATE_COPY_SOURCE, state);

	// 実行して、GPUの完了を待つ
	ExecuteAndWaitGpu();

	// 読み取る
	bool result = false;
	void* mapped = nullptr;
	const D3D12_RANGE readRange = { 0, Graphic_FormatBytesPerPixel(info.Format) };
	if (SUCCEEDED(g_pPixelReadback->Map(0, &readRange, &mapped)) && mapped != nullptr)
	{
		ConvertPixelToRgba8(info.Format, (const unsigned char*)mapped, rgba);
		result = true;
		const D3D12_RANGE noWrite = { 0, 0 };
		g_pPixelReadback->Unmap(0, &noWrite);
	}

	// 描画の途中だった場合は、リストを開き直して、描画先を設定し直す( このあとも、そのまま描画を続けられるように )
	if (wasOpen) ReopenCommandList(info);

	return result;
}

// ------------------------------------------------------------------------------------------------
// 画面の矩形を読み戻す( 画面の保存用 )。Screen は DX_SCREEN_BACK か MakeScreen の画面
// ------------------------------------------------------------------------------------------------
bool Screen_ReadRect(int Screen, int x1, int y1, int x2, int y2, std::vector<unsigned char>& rgba)
{
	// rgba には、左上から右へ、1画素 4 バイト( R,G,B,A )で入る
	DrawTargetInfo drawInfo;
	if (!GetDrawTargetInfo(&drawInfo)) return false;

	DrawTargetInfo info = drawInfo;
	if (Screen != g_DrawScreen)
	{
		if (Screen == (int)DX_SCREEN_BACK)
		{
			g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
			info.pResource = g_pColorBuffer[g_FrameIndex].Get();
			info.State = g_BackBufferState;
			info.Width = g_WindowWidth;
			info.Height = g_WindowHeight;
			info.Format = ScreenFormat_RGBA8;
		}
		else
		{
			const GraphicHandleData* pHandle = GraphicImage_Find(Screen);
			if (pHandle == nullptr || !pHandle->IsScreen || !pHandle->Texture) return false;
			info.pResource = pHandle->Texture.Get();
			info.State = pHandle->CurrentState;
			info.Width = pHandle->Width;
			info.Height = pHandle->Height;
			info.Format = pHandle->Format;
		}
	}
	if (x1 < 0 || y1 < 0 || x1 >= x2 || y1 >= y2 || x2 > info.Width || y2 > info.Height) return false;

	const UINT width = (UINT)(x2 - x1);
	const UINT height = (UINT)(y2 - y1);
	const UINT bytes = Graphic_FormatBytesPerPixel(info.Format);
	const UINT pitch = (width * bytes + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) / D3D12_TEXTURE_DATA_PITCH_ALIGNMENT * D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;

	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_READBACK;

	D3D12_RESOURCE_DESC bufDesc = {};
	bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	bufDesc.Width = (UINT64)pitch * height;
	bufDesc.Height = 1;
	bufDesc.DepthOrArraySize = 1;
	bufDesc.MipLevels = 1;
	bufDesc.Format = DXGI_FORMAT_UNKNOWN;
	bufDesc.SampleDesc.Count = 1;
	bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	Microsoft::WRL::ComPtr<ID3D12Resource> readback;
	if (FAILED(g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback)))) return false;

	FlushCurrentBatch();
	const bool wasOpen = Screen_BeginCommands();
	Screen_ResolveIfNeeded(Screen);

	TransitionResource(info.pResource, info.State, D3D12_RESOURCE_STATE_COPY_SOURCE);

	D3D12_TEXTURE_COPY_LOCATION src = {};
	src.pResource = info.pResource;
	src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
	src.SubresourceIndex = 0;

	D3D12_TEXTURE_COPY_LOCATION dst = {};
	dst.pResource = readback.Get();
	dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
	dst.PlacedFootprint.Footprint.Format = Graphic_FormatToDxgi(info.Format);
	dst.PlacedFootprint.Footprint.Width = width;
	dst.PlacedFootprint.Footprint.Height = height;
	dst.PlacedFootprint.Footprint.Depth = 1;
	dst.PlacedFootprint.Footprint.RowPitch = pitch;

	const D3D12_BOX box = { (UINT)x1, (UINT)y1, 0, (UINT)x2, (UINT)y2, 1 };
	g_pCmdList->CopyTextureRegion(&dst, 0, 0, 0, &src, &box);

	TransitionResource(info.pResource, D3D12_RESOURCE_STATE_COPY_SOURCE, info.State);
	ExecuteAndWaitGpu();

	bool result = false;
	void* mapped = nullptr;
	const D3D12_RANGE readRange = { 0, (SIZE_T)pitch * height };
	if (SUCCEEDED(readback->Map(0, &readRange, &mapped)) && mapped != nullptr)
	{
		rgba.resize((size_t)width * height * 4);
		for (UINT y = 0; y < height; y++)
		{
			const unsigned char* row = (const unsigned char*)mapped + (size_t)pitch * y;
			for (UINT x = 0; x < width; x++)
			{
				ConvertPixelToRgba8(info.Format, row + (size_t)x * bytes, &rgba[((size_t)y * width + x) * 4]);
			}
		}
		result = true;
		const D3D12_RANGE noWrite = { 0, 0 };
		readback->Unmap(0, &noWrite);
	}

	// 描画の途中だった場合は、今の描画先に戻して、続けられるようにする
	if (wasOpen) ReopenCommandList(drawInfo);
	return result;
}

// ------------------------------------------------------------------------------------------------
// MakeScreen の画面の矩形を塗る( FillGraph 用 )
// ------------------------------------------------------------------------------------------------
bool Screen_FillRect(int GrHandle, int x, int y, int Width, int Height, int Red, int Green, int Blue, int Alpha)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr || !pHandle->IsScreen || !pHandle->Texture) return false;

	FlushCurrentBatch();
	const bool wasOpen = Screen_BeginCommands();

	// マルチサンプルの画面は、MsTexture( 常に RENDER_TARGET )を塗る
	const bool ms = (bool)pHandle->MsTexture;
	if (!ms) TransitionResource(pHandle->Texture.Get(), pHandle->CurrentState, D3D12_RESOURCE_STATE_RENDER_TARGET);

	const float color[4] = { Red / 255.0f, Green / 255.0f, Blue / 255.0f, Alpha / 255.0f };
	const D3D12_RECT rect = { x, y, x + Width, y + Height };
	g_pCmdList->ClearRenderTargetView(pHandle->ScreenRtvHandle, color, 1, &rect);

	if (!ms) TransitionResource(pHandle->Texture.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, pHandle->CurrentState);
	else pHandle->MsDirty = true;

	Screen_EndCommands(wasOpen);
	return true;
}

// ------------------------------------------------------------------------------------------------
// 画面から画像へのコピー( GetDrawScreenGraph、BltDrawValidGraph の共通処理 )
// ------------------------------------------------------------------------------------------------
static int CopyScreenToGraph(const DrawTargetInfo& Src, int SrcHandle, int x1, int y1, int x2, int y2, int DestX, int DestY, int DestGrHandle)
{
	// コピーはコマンドリストに記録するだけで、GPUの完了は待たない( 記録中でなかった場合だけ、実行して待つ )。
	// 画面の状態は、コピーのあとに元へ戻す。
	GraphicHandleData* pDest = GraphicImage_Find(DestGrHandle);
	if (pDest == nullptr || !pDest->Texture) return -1;
	// 派生ハンドルへのコピーは未対応
	if (pDest->TexWidth != 0) return -1;
	// 同じ画面どうしのコピーはできない
	if (pDest->Texture.Get() == Src.pResource) return -1;
	// 形式が違うコピーは未対応( MakeGraph は RGBA8 )
	if (Src.Format != pDest->Format) return -1;

	// 領域が不正なら、エラー( 本家と同じ )
	if (x1 < 0 || x1 >= x2 || y1 < 0 || y1 >= y2 || x2 > Src.Width || y2 > Src.Height) return -1;

	// コピー先が、画像をはみ出す場合は、エラー
	const int width = x2 - x1;
	const int height = y2 - y1;
	if (DestX < 0 || DestY < 0 || pDest->Width < width + DestX || pDest->Height < height + DestY) return -1;

	const bool wasOpen = g_CmdListOpen;
	if (!wasOpen)
	{
		// ScreenFlip の直後の g_FrameIndex は、GPU が実行中のフレームの番号のまま。そのアロケータをリセットしないよう、今の裏画面の番号にする
		g_FrameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
		g_pCmdAllocator[g_FrameIndex]->Reset();
		g_pCmdList->Reset(g_pCmdAllocator[g_FrameIndex].Get(), nullptr);
		g_CmdListOpen = true;
	}

	// マルチサンプルの画面なら、コピーの前に通常のテクスチャへ変換する
	Screen_ResolveIfNeeded(SrcHandle);

	ID3D12Resource* pDestResource = pDest->Texture.Get();
	const D3D12_RESOURCE_STATES destState = pDest->CurrentState;

	TransitionResource(Src.pResource, Src.State, D3D12_RESOURCE_STATE_COPY_SOURCE);
	TransitionResource(pDestResource, destState, D3D12_RESOURCE_STATE_COPY_DEST);

	D3D12_TEXTURE_COPY_LOCATION src = {};
	src.pResource = Src.pResource;
	src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
	src.SubresourceIndex = 0;

	D3D12_TEXTURE_COPY_LOCATION dst = {};
	dst.pResource = pDestResource;
	dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
	dst.SubresourceIndex = 0;

	const D3D12_BOX box = { (UINT)x1, (UINT)y1, 0, (UINT)x2, (UINT)y2, 1 };
	g_pCmdList->CopyTextureRegion(&dst, (UINT)DestX, (UINT)DestY, 0, &src, &box);

	TransitionResource(pDestResource, D3D12_RESOURCE_STATE_COPY_DEST, destState);
	TransitionResource(Src.pResource, D3D12_RESOURCE_STATE_COPY_SOURCE, Src.State);

	// 記録中でなかった場合は、ここで実行して、リストを閉じておく
	if (!wasOpen) ExecuteAndWaitGpu();

	return 0;
}

// ------------------------------------------------------------------------------------------------
// 描画先の画面から、指定領域をグラフィックハンドルへコピーする
// ------------------------------------------------------------------------------------------------
int GetDrawScreenGraph(int x1, int y1, int x2, int y2, int GrHandle, int UseClientFlag)
{
	(void)UseClientFlag;

	GraphicHandleData* pImage = GraphicImage_Find(GrHandle);
	if (pImage == nullptr) return -1;

	// 取り込みサイズと画像サイズが違う場合は、エラー( 本家と同じ )
	if (pImage->Width != x2 - x1 || pImage->Height != y2 - y1) return -1;

	// 溜まっている描画を先に出す( コピーに含めるため )
	FlushCurrentBatch();

	DrawTargetInfo info;
	if (!GetDrawTargetInfo(&info)) return -1;

	return CopyScreenToGraph(info, g_DrawScreen, x1, y1, x2, y2, 0, 0, GrHandle);
}

// ------------------------------------------------------------------------------------------------
// MakeScreen で作った画面から、指定領域を別の画像へコピーする
// ------------------------------------------------------------------------------------------------
int BltDrawValidGraph(int TargetDrawValidGrHandle, int x1, int y1, int x2, int y2, int DestX, int DestY, int DestGrHandle)
{
	// 溜まっている描画を先に出す( 元の画面が、今の描画先の場合に備える )
	FlushCurrentBatch();

	GraphicHandleData* pTarget = GraphicImage_Find(TargetDrawValidGrHandle);
	if (pTarget == nullptr || !pTarget->IsScreen || !pTarget->Texture) return -1;

	DrawTargetInfo info = {};
	info.pResource = pTarget->Texture.Get();
	info.State = pTarget->CurrentState;
	info.RtvHandle = pTarget->ScreenRtvHandle;
	info.Width = pTarget->Width;
	info.Height = pTarget->Height;
	info.Format = pTarget->Format;

	return CopyScreenToGraph(info, TargetDrawValidGrHandle, x1, y1, x2, y2, DestX, DestY, DestGrHandle);
}










