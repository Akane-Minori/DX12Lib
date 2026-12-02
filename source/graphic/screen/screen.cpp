#include "screen.h"
#include "screen_internal.h"

#include "../../system/system_internal.h"
#include "../graphic_internal.h"
#include "../image/image_internal.h"
#include "../draw_setting/draw_setting_internal.h"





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
	if (!handle.IsScreen || handle.MsTexture || handle.CurrentState == D3D12_RESOURCE_STATE_RENDER_TARGET) return; // マルチサンプルの画面は、描画用テクスチャが常にレンダーターゲット状態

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
	if (handle.IsScreen && handle.MsTexture)
	{
		// マルチサンプルの画面は、画像として使う前に、通常のテクスチャへ変換する
		Screen_ResolveIfNeeded(GrHandle);
		return;
	}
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
		if (g_UseSetDrawScreenSettingReset) DrawSetting_ResetDrawArea();
		return 0;
	}

	// MakeScreenで作成した画面かどうかを確認する
	if (!GraphicImage_GetScreenTarget(DrawScreen, nullptr, nullptr, nullptr, nullptr))
		return -1; // MakeScreenで作成した画面ではない、または無効なハンドル

	g_DrawScreen = DrawScreen;
	// g_UseSetDrawScreenSettingResetがTRUEの場合、描画可能領域をリセットする
	// ( カメラのリセットは、カメラ機能自体が未実装のため、カメラ機能の実装時に対応予定 )
	if (g_UseSetDrawScreenSettingReset) DrawSetting_ResetDrawArea();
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
// 作成設定( SetCreateDrawValidGraphChannelNum、SetDrawValidFloatTypeGraphCreateFlag )から、画面の形式を決める
// ( チャンネル数は 1、2 のとき以外は 4 として扱う )
static ScreenFormat DecideScreenFormat()
{
	const GraphicCreateSetting* pSetting = GraphicImage_GetCreateSetting();
	const bool isFloat = pSetting->DrawValidFloatType != 0;
	switch (pSetting->DrawValidChannelNum)
	{
	case 1:  return isFloat ? ScreenFormat_R16F : ScreenFormat_R8;
	case 2:  return isFloat ? ScreenFormat_RG16F : ScreenFormat_RG8;
	default: return isFloat ? ScreenFormat_RGBA16F : ScreenFormat_RGBA8;
	}
}

// 作成設定( SetCreateDrawValidGraphMultiSample )から、サンプル数を決める
// ( 2 のべき乗( 2、4、8 )に切り下げて、GPU が対応していなければ、対応する数まで下げる。0、1 はマルチサンプルなし )
static int DecideSamples(DXGI_FORMAT DxgiFormat)
{
	int samples = GraphicImage_GetCreateSetting()->DrawValidMSSamples;
	if (samples <= 1) return 1;
	if (samples > 8) samples = 8;
	int power = 1;
	while (power * 2 <= samples) power *= 2;
	for (samples = power; samples > 1; samples /= 2)
	{
		D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS levels = {};
		levels.Format = DxgiFormat;
		levels.SampleCount = (UINT)samples;
		if (SUCCEEDED(g_pDevice->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &levels, sizeof(levels))) &&
			levels.NumQualityLevels > 0) return samples;
	}
	return 1;
}

int Screen_MakeWithFormat(int SizeX, int SizeY, int UseAlphaChannel, ScreenFormat format, int samples)
{
	if (SizeX <= 0 || SizeY <= 0) return -1;
	const DXGI_FORMAT dxgiFormat = Graphic_FormatToDxgi(format);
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
	texDesc.Format = dxgiFormat;
	texDesc.SampleDesc.Count = 1;
	// マルチサンプルの画面では、この Texture は画像として読む用( 描画先は、下の msTexture )
	texDesc.Flags = samples > 1 ? D3D12_RESOURCE_FLAG_NONE : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

	D3D12_CLEAR_VALUE clearValue = {};
	clearValue.Format = dxgiFormat;
	clearValue.Color[0] = 0.0f;
	clearValue.Color[1] = 0.0f;
	clearValue.Color[2] = 0.0f;
	clearValue.Color[3] = UseAlphaChannel ? 0.0f : 1.0f;

	// 普段(SetDrawScreenの対象になっていない間)は「画像」として読める状態にしておく
	Microsoft::WRL::ComPtr<ID3D12Resource> texture;
	// ( クリア値を指定できるのは、レンダーターゲットにできるテクスチャだけ。マルチサンプルの画面の Texture は指定しない )
	HRESULT hr = g_pDevice->CreateCommittedResource(&defaultHeapProps, D3D12_HEAP_FLAG_NONE,
		&texDesc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, samples > 1 ? nullptr : &clearValue, IID_PPV_ARGS(&texture));
	if (FAILED(hr)) return -1;
	texture->SetName(L"ScreenTexture");

	// マルチサンプルの描画用テクスチャ( 描画先。常にレンダーターゲット状態 )
	Microsoft::WRL::ComPtr<ID3D12Resource> msTexture;
	if (samples > 1)
	{
		D3D12_RESOURCE_DESC msDesc = texDesc;
		msDesc.SampleDesc.Count = (UINT)samples;
		msDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
		hr = g_pDevice->CreateCommittedResource(&defaultHeapProps, D3D12_HEAP_FLAG_NONE,
			&msDesc, D3D12_RESOURCE_STATE_RENDER_TARGET, &clearValue, IID_PPV_ARGS(&msTexture));
		if (FAILED(hr)) return -1;
		msTexture->SetName(L"ScreenMsTexture");
	}

	// ハンドルを作る(作れなければ、RTV を消費する前に終了する)
	const int grHandle = HandleTable_Add(GraphicImage_GetTable(), 0, -1);
	if (grHandle < 0) return -1;
	GraphicHandleData* data = GraphicImage_Find(grHandle);

	D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = g_pHeapScreenRTV->GetCPUDescriptorHandleForHeapStart();
	rtvHandle.ptr += (SIZE_T)g_ScreenRtvDescriptorSize * rtvIndex;
	g_pDevice->CreateRenderTargetView(samples > 1 ? msTexture.Get() : texture.Get(), nullptr, rtvHandle);
	g_ScreenRtvUsed[rtvIndex] = true;

	const UINT index = (UINT)HandleValue_GetIndex(grHandle); // SRVのスロットはハンドルの添字
	D3D12_CPU_DESCRIPTOR_HANDLE srvCpuHandle = g_pHeapSRV->GetCPUDescriptorHandleForHeapStart();
	srvCpuHandle.ptr += (SIZE_T)g_SrvDescriptorSize * index;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = dxgiFormat;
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
	data->Format = format;
	data->MsTexture = msTexture;
	data->Samples = samples;
	data->MsDirty = false;
	data->IsScreen = true;
	data->ScreenRtvHandle = rtvHandle;
	data->ScreenRtvIndex = rtvIndex;
	data->CurrentState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

	return grHandle;
}

int MakeScreen(int SizeX, int SizeY, int UseAlphaChannel)
{
	const ScreenFormat format = DecideScreenFormat();
	const int samples = DecideSamples(Graphic_FormatToDxgi(format));
	const int grHandle = Screen_MakeWithFormat(SizeX, SizeY, UseAlphaChannel, format, samples);
	if (grHandle < 0) return grHandle;

	// 専用のZバッファの作成設定を反映する( SetDrawValidGraphCreateZBufferFlag、SetCreateDrawValidGraphZBufferBitDepth )
	GraphicHandleData* pScreen = GraphicImage_Find(grHandle);
	if (pScreen != nullptr)
	{
		const GraphicCreateSetting* pSetting = GraphicImage_GetCreateSetting();
		pScreen->ZBufferFlag = pSetting->NotDrawValidCreateZBuffer ? false : true;
		pScreen->ZBufferFormat = Screen_ZFormatIndex(pSetting->DrawValidZBufferBitDepth);
	}
	return grHandle;
}

// ------------------------------------------------------------------------------------------------
// 現在の画面の大きさとカラービット数を得る
// ------------------------------------------------------------------------------------------------
int GetScreenState(int* SizeX, int* SizeY, int* ColorBitDepth)
{
	if (SizeX) *SizeX = g_WindowWidth;
	if (SizeY) *SizeY = g_WindowHeight;
	if (ColorBitDepth) *ColorBitDepth = 32;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 深度バッファをクリアする( 本家と同じ：ClearRect は使わず、描画先全体をクリアする。無ければ作る )
// ------------------------------------------------------------------------------------------------
int ClearDrawScreenZBuffer(const RECT* ClearRect)
{
	(void)ClearRect;
	// 溜まっている描画を出し、記録中でなければ開く( ClearDrawScreen と同じく、開いたままにする )
	if (g_CmdListOpen) FlushCurrentBatch();
	Screen_BeginCommands();
	return Screen_ClearDepth(g_DrawScreen, true);
}

// ------------------------------------------------------------------------------------------------
// 描画先が使うZバッファの指定( 本家と同じ：指定した画像を保存するだけ。使うZバッファは、描画のときに決まる )
// ------------------------------------------------------------------------------------------------
int SetDrawZBuffer(int DrawScreen)
{
	if (!g_pDevice) return -1; // 初期化前

	// 溜まっている描画は、今までの指定で出す( 描画のときに、使うZバッファを決めるため )
	if (g_CmdListOpen) FlushCurrentBatch();

	// 無効なハンドルも、そのまま保存する( 本家と同じ。使うときに、無効なら裏画面のものになる )
	g_TargetZBuffer = DrawScreen;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画面用のZバッファの大きさ( 本家の D3D11 は、何もしない )
// ------------------------------------------------------------------------------------------------
int SetZBufferSize(int ZBufferSizeX, int ZBufferSizeY)
{
	(void)ZBufferSizeX;
	(void)ZBufferSizeY;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画面用のZバッファのビット深度( 初期化前だけ有効 )
// ------------------------------------------------------------------------------------------------
int SetZBufferBitDepth(int BitDepth)
{
	// 初期化後は、何もしない( 本家と同じ )
	if (g_pDevice) return 0;

	if (BitDepth > 0)
	{
		if (BitDepth != 16 && BitDepth != 24 && BitDepth != 32) return -1;
		g_MainZBufferBitDepth = BitDepth;
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画面が専用のZバッファを持つか、何ビットかを変える
//   本家は、画像のテクスチャごと作り直す。こちらは、Zバッファだけを捨てる( 色は残る。Zバッファは、次に使うときに作り直される )
// ------------------------------------------------------------------------------------------------
int SetUseGraphZBuffer(int GrHandle, int UseFlag, int BitDepth)
{
	GraphicHandleData* pScreen = GraphicImage_Find(GrHandle);
	if (pScreen == nullptr || !pScreen->IsScreen || !pScreen->Texture) return -1; // 無効なハンドル、または描画できる画像ではない

	// すでに持っていて、ビット深度の指定が 0 未満なら、今の値のまま。それ以外は、16、24、32 から選ぶ( ほかは 16 )
	const int formatIndex = (pScreen->ZBufferFlag && BitDepth < 0) ? pScreen->ZBufferFormat : Screen_ZFormatIndex(BitDepth);
	const bool useFlag = UseFlag ? true : false;

	// 同じなら、何もしない
	if (pScreen->ZBufferFlag == useFlag && pScreen->ZBufferFormat == formatIndex) return 0;

	// 溜まっている描画は、今までの設定で出す
	if (g_CmdListOpen) FlushCurrentBatch();

	pScreen->ZBufferFlag = useFlag;
	pScreen->ZBufferFormat = formatIndex;
	Screen_ReleaseDepth(GrHandle);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像のZバッファのコピー( 本家の D3D11 は、コピーを行わない )
// ------------------------------------------------------------------------------------------------
int CopyGraphZBufferImage(int DestGrHandle, int SrcGrHandle)
{
	const GraphicHandleData* pSrc = GraphicImage_Find(SrcGrHandle);
	const GraphicHandleData* pDest = GraphicImage_Find(DestGrHandle);
	if (pSrc == nullptr || pDest == nullptr) return -1;
	if (!pSrc->Texture || !pDest->Texture) return -1;

	// 本家は、ここで環境ごとの処理を呼ぶが、D3D11 は何もしない( 未実装 )
	return 0;
}


