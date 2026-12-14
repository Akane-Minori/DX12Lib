#include "screen.h"
#include "screen_internal.h"

#include <cstdio>
#include <string>
#include <vector>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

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

	data->ScreenHasAlpha = UseAlphaChannel != 0;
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




// ------------------------------------------------------------------------------------------------
// 画面の保存
// ------------------------------------------------------------------------------------------------
// 長さの手前に \0 があれば、そこまでをファイル名にする
static std::string ClipSaveName(const char* FileName, size_t FileNameLength)
{
	size_t length = 0;
	while (length < FileNameLength && FileName[length] != '\0') length++;
	return std::string(FileName, length);
}

// 無圧縮 32 ビット( A8R8G8B8 )の DDS を書く
static void WriteDds(const char* FileName, int Width, int Height, const std::vector<unsigned char>& Rgb)
{
	unsigned int header[32] = {};
	header[0] = 0x20534444;            // "DDS "
	header[1] = 124;                   // ヘッダーの大きさ
	header[2] = 0x100F;                // CAPS | HEIGHT | WIDTH | PITCH | PIXELFORMAT
	header[3] = (unsigned int)Height;
	header[4] = (unsigned int)Width;
	header[5] = (unsigned int)Width * 4;
	header[19] = 32;                   // ピクセル形式の大きさ
	header[20] = 0x41;                 // RGB | ALPHAPIXELS
	header[22] = 32;
	header[23] = 0x00FF0000;
	header[24] = 0x0000FF00;
	header[25] = 0x000000FF;
	header[26] = 0xFF000000;
	header[27] = 0x1000;               // TEXTURE

	std::vector<unsigned char> bgra((size_t)Width * Height * 4);
	for (size_t i = 0; i < (size_t)Width * Height; i++)
	{
		bgra[i * 4 + 0] = Rgb[i * 3 + 2];
		bgra[i * 4 + 1] = Rgb[i * 3 + 1];
		bgra[i * 4 + 2] = Rgb[i * 3 + 0];
		bgra[i * 4 + 3] = 255;
	}

	FILE* fp = std::fopen(FileName, "wb");
	if (fp == nullptr) return;
	std::fwrite(header, 1, sizeof(header), fp);
	std::fwrite(bgra.data(), 1, bgra.size(), fp);
	std::fclose(fp);
}

static int SaveScreenRect(int Screen, int x1, int y1, int x2, int y2, const char* FileName, int SaveType, int Quality, int CompressionLevel)
{
	if (FileName == nullptr) return -1;

	std::vector<unsigned char> pixels;
	if (!Screen_ReadRect(Screen, x1, y1, x2, y2, pixels)) return -1;

	const int width = x2 - x1;
	const int height = y2 - y1;

	// PNG は、αを持つ画面( MakeScreen の UseAlphaChannel が TRUE )だけ、αも保存する( 本家と同じ )
	const GraphicHandleData* pScreen = Screen == (int)DX_SCREEN_BACK ? nullptr : GraphicImage_Find(Screen);
	const int channels = (SaveType == DX_IMAGESAVETYPE_PNG && pScreen != nullptr && pScreen->ScreenHasAlpha) ? 4 : 3;
	if (channels == 3)
	{
		for (size_t i = 0; i < (size_t)width * height; i++)
		{
			pixels[i * 3 + 0] = pixels[i * 4 + 0];
			pixels[i * 3 + 1] = pixels[i * 4 + 1];
			pixels[i * 3 + 2] = pixels[i * 4 + 2];
		}
	}

	// BMP と DDS の形式は、本家と同じか未確認( 本家の書き出し処理が手元に無い )
	switch (SaveType)
	{
	case DX_IMAGESAVETYPE_BMP:
		stbi_write_bmp(FileName, width, height, 3, pixels.data());
		break;
	case DX_IMAGESAVETYPE_DDS:
		WriteDds(FileName, width, height, pixels);
		break;
	case DX_IMAGESAVETYPE_JPEG:
		stbi_write_jpg(FileName, width, height, 3, pixels.data(), Quality);
		break;
	case DX_IMAGESAVETYPE_PNG:
		stbi_write_png_compression_level = CompressionLevel < 0 ? 8 : CompressionLevel;
		stbi_write_png(FileName, width, height, channels, pixels.data(), width * channels);
		break;
	}
	return 0;
}

int SaveDrawScreen(int x1, int y1, int x2, int y2, const char* FileName, int SaveType, int Jpeg_Quality, int Jpeg_Sample2x1, int Png_CompressionLevel)
{
	(void)Jpeg_Sample2x1;
	return SaveScreenRect(GetDrawScreen(), x1, y1, x2, y2, FileName, SaveType, Jpeg_Quality, Png_CompressionLevel);
}

int SaveDrawValidGraph(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, int SaveType, int Jpeg_Quality, int Jpeg_Sample2x1, int Png_CompressionLevel)
{
	(void)Jpeg_Sample2x1;
	if (GraphicImage_Find(GrHandle) == nullptr) return -1;
	return SaveScreenRect(GrHandle, x1, y1, x2, y2, FileName, SaveType, Jpeg_Quality, Png_CompressionLevel);
}

int SaveDrawScreenWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int SaveType, int Jpeg_Quality, int Jpeg_Sample2x1, int Png_CompressionLevel)
{
	if (FileName == nullptr) return -1;
	return SaveDrawScreen(x1, y1, x2, y2, ClipSaveName(FileName, FileNameLength).c_str(), SaveType, Jpeg_Quality, Jpeg_Sample2x1, Png_CompressionLevel);
}

int SaveDrawScreenToJPEG(int x1, int y1, int x2, int y2, const char* FileName, int Quality, int Sample2x1)
{
	return SaveDrawScreen(x1, y1, x2, y2, FileName, DX_IMAGESAVETYPE_JPEG, Quality, Sample2x1, -1);
}

int SaveDrawScreenToJPEGWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int Quality, int Sample2x1)
{
	return SaveDrawScreenWithStrLen(x1, y1, x2, y2, FileName, FileNameLength, DX_IMAGESAVETYPE_JPEG, Quality, Sample2x1, -1);
}

int SaveDrawScreenToPNG(int x1, int y1, int x2, int y2, const char* FileName, int CompressionLevel)
{
	return SaveDrawScreen(x1, y1, x2, y2, FileName, DX_IMAGESAVETYPE_PNG, 80, TRUE, CompressionLevel);
}

int SaveDrawScreenToPNGWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int CompressionLevel)
{
	return SaveDrawScreenWithStrLen(x1, y1, x2, y2, FileName, FileNameLength, DX_IMAGESAVETYPE_PNG, 80, TRUE, CompressionLevel);
}

int SaveDrawValidGraphWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int SaveType, int Jpeg_Quality, int Jpeg_Sample2x1, int Png_CompressionLevel)
{
	if (FileName == nullptr) return -1;
	return SaveDrawValidGraph(GrHandle, x1, y1, x2, y2, ClipSaveName(FileName, FileNameLength).c_str(), SaveType, Jpeg_Quality, Jpeg_Sample2x1, Png_CompressionLevel);
}

int SaveDrawValidGraphToJPEG(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, int Quality, int Sample2x1)
{
	return SaveDrawValidGraph(GrHandle, x1, y1, x2, y2, FileName, DX_IMAGESAVETYPE_JPEG, Quality, Sample2x1, -1);
}

int SaveDrawValidGraphToJPEGWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int Quality, int Sample2x1)
{
	return SaveDrawValidGraphWithStrLen(GrHandle, x1, y1, x2, y2, FileName, FileNameLength, DX_IMAGESAVETYPE_JPEG, Quality, Sample2x1, -1);
}

int SaveDrawValidGraphToPNG(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, int CompressionLevel)
{
	return SaveDrawValidGraph(GrHandle, x1, y1, x2, y2, FileName, DX_IMAGESAVETYPE_PNG, 80, TRUE, CompressionLevel);
}

int SaveDrawValidGraphToPNGWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int CompressionLevel)
{
	return SaveDrawValidGraphWithStrLen(GrHandle, x1, y1, x2, y2, FileName, FileNameLength, DX_IMAGESAVETYPE_PNG, 80, TRUE, CompressionLevel);
}

int SaveDrawScreenToBMP(int x1, int y1, int x2, int y2, const char* FileName)
{
	return SaveDrawScreen(x1, y1, x2, y2, FileName, DX_IMAGESAVETYPE_BMP, 80, TRUE, -1);
}

int SaveDrawScreenToBMPWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength)
{
	return SaveDrawScreenWithStrLen(x1, y1, x2, y2, FileName, FileNameLength, DX_IMAGESAVETYPE_BMP, 80, TRUE, -1);
}

int SaveDrawScreenToDDS(int x1, int y1, int x2, int y2, const char* FileName)
{
	return SaveDrawScreen(x1, y1, x2, y2, FileName, DX_IMAGESAVETYPE_DDS, 80, TRUE, -1);
}

int SaveDrawScreenToDDSWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength)
{
	return SaveDrawScreenWithStrLen(x1, y1, x2, y2, FileName, FileNameLength, DX_IMAGESAVETYPE_DDS, 80, TRUE, -1);
}

int SaveDrawValidGraphToBMP(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName)
{
	return SaveDrawValidGraph(GrHandle, x1, y1, x2, y2, FileName, DX_IMAGESAVETYPE_BMP, 80, TRUE, -1);
}

int SaveDrawValidGraphToBMPWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength)
{
	return SaveDrawValidGraphWithStrLen(GrHandle, x1, y1, x2, y2, FileName, FileNameLength, DX_IMAGESAVETYPE_BMP, 80, TRUE, -1);
}

int SaveDrawValidGraphToDDS(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName)
{
	return SaveDrawValidGraph(GrHandle, x1, y1, x2, y2, FileName, DX_IMAGESAVETYPE_DDS, 80, TRUE, -1);
}

int SaveDrawValidGraphToDDSWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength)
{
	return SaveDrawValidGraphWithStrLen(GrHandle, x1, y1, x2, y2, FileName, FileNameLength, DX_IMAGESAVETYPE_DDS, 80, TRUE, -1);
}
