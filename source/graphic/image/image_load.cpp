#include <cmath>
#include <cstring>
#include <windows.h>
#include <string>
#include <vector>
#include "image.h"
#include "image_internal.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../../system/system_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen.h"
#include "../screen/screen_internal.h"
#include "../../window/window_internal.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

// 画像ハンドルの管理テーブル(種類 DX_HANDLETYPE_GRAPH)
HandleTable* GraphicImage_GetTable()
{
	return HandleManager_GetTable(DX_HANDLETYPE_GRAPH);
}

GraphicHandleData* GraphicImage_Find(int GrHandle)
{
	GraphicHandleData* data = (GraphicHandleData*)HandleTable_FindNoLock(GraphicImage_GetTable(), GrHandle);

	// 削除リクエスト済み(実際の削除は次の ProcessMessage)のハンドルは、無効として扱う
	if (data == nullptr || data->Info.DeleteRequestFlag) return nullptr;
	return data;
}

// SRV用ディスクリプタヒープ(全LoadGraph/MakeScreenで共有、最大枚数は仮で決め打ち)
const UINT MaxTextureCount = 65536;
Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapSRV;
UINT g_SrvDescriptorSize = 0;


// テクスチャアップロード用の一時コマンドリスト・アロケータ(LoadGraph専用)
Microsoft::WRL::ComPtr<ID3D12CommandAllocator> g_pUploadCmdAllocator;
Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> g_pUploadCmdList;
Microsoft::WRL::ComPtr<ID3D12Fence> g_pUploadFence;
HANDLE g_UploadFenceEvent;
UINT64 g_UploadFenceValue;

// ------------------------------------------------------------------------------------------------
// SRVディスクリプタヒープを取得する(内部専用、graphic.cppがバッチ発行時に使う)
// ------------------------------------------------------------------------------------------------
ID3D12DescriptorHeap* GraphicImage_GetSrvHeap()
{
	return g_pHeapSRV.Get();
}


// ------------------------------------------------------------------------------------------------
// 画像読み込みの設定( 以降に読み込む画像に効く )
// ------------------------------------------------------------------------------------------------
// 透過色( 既定は黒 )
static int g_TransColorRed = 0;
static int g_TransColorGreen = 0;
static int g_TransColorBlue = 0;
// 乗算済みアルファ画像に変換するか
static int g_UsePremulAlphaConvertLoad = FALSE;
// 透過色機能を使うか
static int g_UseTransColor = TRUE;
// 読み込み元を控えるか
static int g_UseGraphBaseDataBackup = TRUE;

int SetUseTransColor(int Flag)
{
	g_UseTransColor = Flag ? TRUE : FALSE;
	return 0;
}

int SetUseGraphBaseDataBackup(int Flag)
{
	g_UseGraphBaseDataBackup = Flag ? TRUE : FALSE;
	return 0;
}

int GetUseGraphBaseDataBackup(void)
{
	return g_UseGraphBaseDataBackup;
}

int SetTransColor(int Red, int Green, int Blue)
{
	// 本家と同じく、下位8ビットだけを使う
	g_TransColorRed = Red & 0xff;
	g_TransColorGreen = Green & 0xff;
	g_TransColorBlue = Blue & 0xff;
	return 0;
}

int GetTransColor(int* Red, int* Green, int* Blue)
{
	if (Red) *Red = g_TransColorRed;
	if (Green) *Green = g_TransColorGreen;
	if (Blue) *Blue = g_TransColorBlue;
	return 0;
}

int SetUsePremulAlphaConvertLoad(int UseFlag)
{
	g_UsePremulAlphaConvertLoad = UseFlag ? TRUE : FALSE;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像読み込み
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
// 作成設定( SetCreate~ 系 )。値を保存するだけ。MakeScreen が読む
// ------------------------------------------------------------------------------------------------
static GraphicCreateSetting g_CreateSetting = {};

const GraphicCreateSetting* GraphicImage_GetCreateSetting()
{
	return &g_CreateSetting;
}

int SetCreateGraphColorBitDepth(int BitDepth)
{
	g_CreateSetting.ColorBitDepth = BitDepth;
	return 0;
}

int SetDrawValidFloatTypeGraphCreateFlag(int Flag)
{
	g_CreateSetting.DrawValidFloatType = Flag;
	return 0;
}

int SetCreateDrawValidGraphChannelNum(int ChannelNum)
{
	g_CreateSetting.DrawValidChannelNum = ChannelNum;
	return 0;
}

int SetCreateDrawValidGraphMultiSample(int Samples, int Quality)
{
	if (Samples > 16) Samples = 16;
	g_CreateSetting.DrawValidMSSamples = Samples;
	g_CreateSetting.DrawValidMSQuality = Quality;
	return 0;
}

int SetDrawValidGraphCreateZBufferFlag(int Flag)
{
	g_CreateSetting.NotDrawValidCreateZBuffer = Flag ? FALSE : TRUE;
	return 0;
}

int GetDrawValidGraphCreateZBufferFlag(void)
{
	return g_CreateSetting.NotDrawValidCreateZBuffer ? FALSE : TRUE;
}

int SetCreateDrawValidGraphZBufferBitDepth(int BitDepth)
{
	// 検証はしない( 本家と同じ。16、24、32 以外の値は、使うときに 16 になる )
	g_CreateSetting.DrawValidZBufferBitDepth = BitDepth;
	return 0;
}

int GetCreateDrawValidGraphZBufferBitDepth(void)
{
	return g_CreateSetting.DrawValidZBufferBitDepth == 0 ? 16 : g_CreateSetting.DrawValidZBufferBitDepth;
}

// ------------------------------------------------------------------------------------------------
// 空のグラフィックハンドルを作成する( RGBA 8bit。中身は 0。描画先にはできない )
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
// テクスチャの一部の書き換え( 文字のキャッシュ用 )
// ------------------------------------------------------------------------------------------------
int GraphicImage_UpdateRegion(int GrHandle, int X, int Y, int Width, int Height, const unsigned char* Rgba, int SrcPitch)
{
	// LoadGraph と同じ方式( アップロード用バッファ → CopyTextureRegion → フェンス待ち )で、
	// 指定の範囲だけを書き込む
	GraphicHandleData* data = GraphicImage_Find(GrHandle);
	if (data == nullptr || data->Texture == nullptr || Rgba == nullptr) return -1;
	if (X < 0 || Y < 0 || Width <= 0 || Height <= 0) return -1;
	if (X + Width > data->Width || Y + Height > data->Height) return -1;

	// 書き込む範囲だけの大きさのテクスチャとして、行の並べ方を問い合わせる
	D3D12_RESOURCE_DESC regionDesc = data->Texture->GetDesc();
	regionDesc.Width = (UINT64)Width;
	regionDesc.Height = (UINT)Height;

	D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint = {};
	UINT numRows = 0;
	UINT64 rowSizeInBytes = 0, totalBytes = 0;
	g_pDevice->GetCopyableFootprints(&regionDesc, 0, 1, 0, &footprint, &numRows, &rowSizeInBytes, &totalBytes);

	D3D12_HEAP_PROPERTIES uploadHeapProps = {};
	uploadHeapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC uploadDesc = {};
	uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	uploadDesc.Width = totalBytes;
	uploadDesc.Height = 1;
	uploadDesc.DepthOrArraySize = 1;
	uploadDesc.MipLevels = 1;
	uploadDesc.SampleDesc.Count = 1;
	uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	Microsoft::WRL::ComPtr<ID3D12Resource> uploadBuffer;
	HRESULT hr = g_pDevice->CreateCommittedResource(&uploadHeapProps, D3D12_HEAP_FLAG_NONE,
		&uploadDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBuffer));
	if (FAILED(hr)) return -1;

	UINT8* mapped = nullptr;
	if (FAILED(uploadBuffer->Map(0, nullptr, reinterpret_cast<void**>(&mapped)))) return -1;
	for (UINT row = 0; row < numRows; ++row)
	{
		memcpy(mapped + footprint.Offset + (size_t)footprint.Footprint.RowPitch * row,
			Rgba + (size_t)SrcPitch * row,
			(size_t)Width * 4);
	}
	uploadBuffer->Unmap(0, nullptr);

	g_pUploadCmdAllocator->Reset();
	g_pUploadCmdList->Reset(g_pUploadCmdAllocator.Get(), nullptr);

	// 画像として読める状態 → コピー先の状態 → 画像として読める状態
	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = data->Texture.Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	g_pUploadCmdList->ResourceBarrier(1, &barrier);

	D3D12_TEXTURE_COPY_LOCATION dst = { data->Texture.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX };
	dst.SubresourceIndex = 0;
	D3D12_TEXTURE_COPY_LOCATION src = { uploadBuffer.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT };
	src.PlacedFootprint = footprint;
	// 派生ハンドルは、テクスチャ内の位置を足す
	g_pUploadCmdList->CopyTextureRegion(&dst, (UINT)(X + data->SrcX), (UINT)(Y + data->SrcY), 0, &src, nullptr);

	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	g_pUploadCmdList->ResourceBarrier(1, &barrier);
	g_pUploadCmdList->Close();

	ID3D12CommandList* lists[] = { g_pUploadCmdList.Get() };
	g_pQueue->ExecuteCommandLists(1, lists);

	const UINT64 fenceValue = ++g_UploadFenceValue;
	g_pQueue->Signal(g_pUploadFence.Get(), fenceValue);
	if (g_pUploadFence->GetCompletedValue() < fenceValue)
	{
		g_pUploadFence->SetEventOnCompletion(fenceValue, g_UploadFenceEvent);
		WaitForSingleObject(g_UploadFenceEvent, INFINITE);
	}
	return 0;
}

int MakeGraph(int SizeX, int SizeY, int NotUse3DFlag)
{
	(void)NotUse3DFlag;
	if (SizeX <= 0 || SizeY <= 0) return -1;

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

	// 普段は「画像」として読める状態にしておく( 作成直後のテクスチャは 0 で埋まっている )
	Microsoft::WRL::ComPtr<ID3D12Resource> texture;
	HRESULT hr = g_pDevice->CreateCommittedResource(&defaultHeapProps, D3D12_HEAP_FLAG_NONE,
		&texDesc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&texture));
	if (FAILED(hr)) return -1;

	const int grHandle = HandleTable_Add(GraphicImage_GetTable(), 0, -1);
	if (grHandle < 0) return -1;
	GraphicHandleData* data = GraphicImage_Find(grHandle);
	// SRVのスロットはハンドルの添字
	const UINT index = (UINT)HandleValue_GetIndex(grHandle);

	D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle = g_pHeapSRV->GetCPUDescriptorHandleForHeapStart();
	cpuHandle.ptr += (SIZE_T)g_SrvDescriptorSize * index;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Texture2D.MipLevels = 1;
	g_pDevice->CreateShaderResourceView(texture.Get(), &srvDesc, cpuHandle);

	D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = g_pHeapSRV->GetGPUDescriptorHandleForHeapStart();
	gpuHandle.ptr += (UINT64)g_SrvDescriptorSize * index;

	data->Texture = texture;
	data->SrvGpuHandle = gpuHandle;
	data->Width = SizeX;
	data->Height = SizeY;
	// 読み直し( Reload 系 )で使う透過色は、作ったときの値
	GraphicImage_SetCreateColorInfo(data);
	return grHandle;
}

// ブレンド画像として読み込むか( TRUE：画像の赤成分を、α成分にする )
static int g_UseBlendGraphCreateFlag = FALSE;

int SetUseBlendGraphCreateFlag(int Flag)
{
	g_UseBlendGraphCreateFlag = Flag ? TRUE : FALSE;
	return 0;
}

int GetUseBlendGraphCreateFlag(void)
{
	return g_UseBlendGraphCreateFlag;
}

// 画像を RGBA8 で読み込み、反転・透過色・ブレンド画像・乗算済みαの処理までを行う
// 戻り値は stbi_image_free で解放する。失敗は nullptr( LoadGraphCore と Reload 系で共通 )
unsigned char* GraphicImage_LoadPixels(const char* FileName, bool Reverse, const void* FileImage, int FileImageSize, int* pWidth, int* pHeight)
{
	// 1. stb_imageでRGBA8として読み込む（チャンネル数を強制的に4に指定）
	int width, height, channels;
	unsigned char* pixels = FileImage != nullptr
		? stbi_load_from_memory((const unsigned char*)FileImage, FileImageSize, &width, &height, &channels, 4)
		: stbi_load(FileName, &width, &height, &channels, 4);
	if (!pixels) return nullptr;

	if (Reverse)
	{
		for (int y = 0; y < height; y++)
		{
			unsigned char* row = pixels + (size_t)y * (size_t)width * 4;
			for (int left = 0, right = width - 1; left < right; left++, right--)
			{
				for (int c = 0; c < 4; c++)
				{
					const unsigned char t = row[left * 4 + c];
					row[left * 4 + c] = row[right * 4 + c];
					row[right * 4 + c] = t;
				}
			}
		}
	}

	// 透過色：元の画像にアルファチャンネルがない( チャンネル数が 1 か 3 )場合だけ、透過色の画素のアルファを 0 にする
	if (g_UseTransColor && (channels == 1 || channels == 3))
	{
		const size_t pixelCount = (size_t)width * (size_t)height;
		for (size_t i = 0; i < pixelCount; i++)
		{
			unsigned char* p = pixels + i * 4;
			if (p[0] == g_TransColorRed && p[1] == g_TransColorGreen && p[2] == g_TransColorBlue) p[3] = 0;
		}
	}

	// ブレンド画像として読み込む場合：赤成分を、α成分にする( RGB は、そのまま )
	if (g_UseBlendGraphCreateFlag)
	{
		const size_t pixelCount = (size_t)width * (size_t)height;
		for (size_t i = 0; i < pixelCount; i++)
		{
			unsigned char* p = pixels + i * 4;
			p[3] = p[0];
		}
	}

	// 乗算済みアルファ画像への変換：RGB に A/255 を掛ける( 四捨五入 )
	if (g_UsePremulAlphaConvertLoad)
	{
		const size_t pixelCount = (size_t)width * (size_t)height;
		for (size_t i = 0; i < pixelCount; i++)
		{
			unsigned char* p = pixels + i * 4;
			const unsigned int a = p[3];
			p[0] = (unsigned char)((p[0] * a + 127) / 255);
			p[1] = (unsigned char)((p[1] * a + 127) / 255);
			p[2] = (unsigned char)((p[2] * a + 127) / 255);
		}
	}

	*pWidth = width;
	*pHeight = height;
	return pixels;
}

std::shared_ptr<const GraphicImageReadBase> GraphicImage_MakeReadBase(const char* FileName, bool Reverse, const void* FileImage, int FileImageSize)
{
	if (!g_UseGraphBaseDataBackup) return nullptr;
	std::shared_ptr<GraphicImageReadBase> base = std::make_shared<GraphicImageReadBase>();
	if (FileImage != nullptr)
	{
		const unsigned char* p = (const unsigned char*)FileImage;
		base->MemImage.assign(p, p + FileImageSize);
	}
	else
	{
		// 本家と同じく、フルパスで持つ( 復元までに、カレントディレクトリが変わっても読めるように )
		char path[1024];
		const DWORD length = GetFullPathNameA(FileName, (DWORD)sizeof(path), path, nullptr);
		base->FileName = (length > 0 && length < sizeof(path)) ? path : FileName;
	}
	base->ReverseFlag = Reverse;
	base->ConvertPremultipliedAlpha = g_UsePremulAlphaConvertLoad != FALSE;
	return base;
}

void GraphicImage_SetCreateColorInfo(GraphicHandleData* pHandle)
{
	pHandle->TransColor = (g_TransColorRed << 16) | (g_TransColorGreen << 8) | g_TransColorBlue;
	pHandle->BlendGraphFlag = g_UseBlendGraphCreateFlag != FALSE;
}

unsigned char* GraphicImage_LoadHandlePixels(const GraphicHandleData& Handle, const char* FileName, bool Reverse, const void* FileImage, int FileImageSize, int* pWidth, int* pHeight)
{
	// 今の設定を控えてから、このハンドルの値にする
	const int red = g_TransColorRed, green = g_TransColorGreen, blue = g_TransColorBlue;
	const int blend = g_UseBlendGraphCreateFlag;
	SetTransColor(Handle.TransColor >> 16, Handle.TransColor >> 8, Handle.TransColor);
	g_UseBlendGraphCreateFlag = Handle.BlendGraphFlag ? TRUE : FALSE;

	unsigned char* pixels = GraphicImage_LoadPixels(FileName, Reverse, FileImage, FileImageSize, pWidth, pHeight);

	SetTransColor(red, green, blue);
	g_UseBlendGraphCreateFlag = blend;
	return pixels;
}

unsigned char* GraphicImage_LoadReadBasePixels(const GraphicHandleData& Handle, int* pWidth, int* pHeight)
{
	const GraphicImageReadBase& base = *Handle.ReadBase;

	// 乗算済みαは、読み込んだときの値にする
	const int premul = g_UsePremulAlphaConvertLoad;
	g_UsePremulAlphaConvertLoad = base.ConvertPremultipliedAlpha ? TRUE : FALSE;

	const bool fromMemory = !base.MemImage.empty();
	unsigned char* pixels = GraphicImage_LoadHandlePixels(Handle,
		fromMemory ? nullptr : base.FileName.c_str(), base.ReverseFlag,
		fromMemory ? base.MemImage.data() : nullptr, (int)base.MemImage.size(), pWidth, pHeight);

	g_UsePremulAlphaConvertLoad = premul;
	return pixels;
}

// 画像ファイルを読み込んで、ハンドルを作る( Reverse なら、画像全体を左右反転する )
static int LoadGraphCore(const char* FileName, bool Reverse, const void* FileImage = nullptr, int FileImageSize = 0)
{
	int width = 0, height = 0;
	unsigned char* pixels = GraphicImage_LoadPixels(FileName, Reverse, FileImage, FileImageSize, &width, &height);
	if (!pixels) return -1;

	// 2. GPU専用メモリ（デフォルトヒープ）にテクスチャ本体を作成
	D3D12_HEAP_PROPERTIES defaultHeapProps = {};
	defaultHeapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_RESOURCE_DESC texDesc = {};
	texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	texDesc.Width = width;
	texDesc.Height = height;
	texDesc.DepthOrArraySize = 1;
	texDesc.MipLevels = 1;
	texDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	texDesc.SampleDesc.Count = 1;

	Microsoft::WRL::ComPtr<ID3D12Resource> texture;
	HRESULT hr = g_pDevice->CreateCommittedResource(&defaultHeapProps, D3D12_HEAP_FLAG_NONE,
		&texDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&texture));
	if (FAILED(hr)) { stbi_image_free(pixels); return -1; }

	// 3. GPUがテクスチャの行データをどう並べたいか（パディング等）を問い合わせる
	D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint = {};
	UINT numRows = 0;
	UINT64 rowSizeInBytes = 0, totalBytes = 0;
	g_pDevice->GetCopyableFootprints(&texDesc, 0, 1, 0, &footprint, &numRows, &rowSizeInBytes, &totalBytes);

	// 4. CPUから書き込める一時バッファ（アップロードヒープ）を作成
	D3D12_HEAP_PROPERTIES uploadHeapProps = {};
	uploadHeapProps.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC uploadDesc = {};
	uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	uploadDesc.Width = totalBytes;
	uploadDesc.Height = 1;
	uploadDesc.DepthOrArraySize = 1;
	uploadDesc.MipLevels = 1;
	uploadDesc.SampleDesc.Count = 1;
	uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	Microsoft::WRL::ComPtr<ID3D12Resource> uploadBuffer;
	g_pDevice->CreateCommittedResource(&uploadHeapProps, D3D12_HEAP_FLAG_NONE,
		&uploadDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBuffer));

	// 5. 行ごとにコピー（GPU側は256byte境界でパディングされることがあるため、1行ずつ書く）
	{
		UINT8* mapped = nullptr;
		uploadBuffer->Map(0, nullptr, reinterpret_cast<void**>(&mapped));
		const UINT64 srcRowPitch = (UINT64)width * 4;
		for (UINT row = 0; row < numRows; ++row)
		{
			memcpy(mapped + footprint.Offset + footprint.Footprint.RowPitch * row,
				pixels + srcRowPitch * row,
				(size_t)srcRowPitch);
		}
		uploadBuffer->Unmap(0, nullptr);
	}
	stbi_image_free(pixels);

	// 6. アップロード専用コマンドリストでGPUにコピー実行
	g_pUploadCmdAllocator->Reset();
	g_pUploadCmdList->Reset(g_pUploadCmdAllocator.Get(), nullptr);

	D3D12_TEXTURE_COPY_LOCATION dst = { texture.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX };
	dst.SubresourceIndex = 0;
	D3D12_TEXTURE_COPY_LOCATION src = { uploadBuffer.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT };
	src.PlacedFootprint = footprint;
	g_pUploadCmdList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);

	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = texture.Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	g_pUploadCmdList->ResourceBarrier(1, &barrier);
	g_pUploadCmdList->Close();

	ID3D12CommandList* lists[] = { g_pUploadCmdList.Get() };
	g_pQueue->ExecuteCommandLists(1, lists);

	const UINT64 fenceValue = ++g_UploadFenceValue;
	g_pQueue->Signal(g_pUploadFence.Get(), fenceValue);
	if (g_pUploadFence->GetCompletedValue() < fenceValue)
	{
		g_pUploadFence->SetEventOnCompletion(fenceValue, g_UploadFenceEvent);
		WaitForSingleObject(g_UploadFenceEvent, INFINITE);
	}

	// 7. SRV(このテクスチャを画像として読むための窓口)を作成してハンドルテーブルに登録
	const int grHandle = HandleTable_Add(GraphicImage_GetTable(), 0, -1);
	// ハンドルを作れなかった(texture は自動的に解放される)
	if (grHandle < 0) return -1;
	GraphicHandleData* data = GraphicImage_Find(grHandle);
	// SRVのスロットはハンドルの添字
	const UINT index = (UINT)HandleValue_GetIndex(grHandle);
	D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle = g_pHeapSRV->GetCPUDescriptorHandleForHeapStart();
	cpuHandle.ptr += (SIZE_T)g_SrvDescriptorSize * index;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Texture2D.MipLevels = 1;
	g_pDevice->CreateShaderResourceView(texture.Get(), &srvDesc, cpuHandle);

	D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = g_pHeapSRV->GetGPUDescriptorHandleForHeapStart();
	gpuHandle.ptr += (UINT64)g_SrvDescriptorSize * index;

	data->Texture = texture;
	data->SrvGpuHandle = gpuHandle;
	data->Width = width;
	data->Height = height;

	// 復元のための読み込み元
	GraphicImage_SetCreateColorInfo(data);
	data->ReadBase = GraphicImage_MakeReadBase(FileName, Reverse, FileImage, FileImageSize);

	return grHandle;
}

// ------------------------------------------------------------------------------------------------
// 画像削除
// ------------------------------------------------------------------------------------------------
int DeleteGraph(int GrHandle)
{
	if (GraphicImage_Find(GrHandle) == nullptr) return -1;

	// 削除するハンドルが現在の描画先になっている場合は、事故防止のため裏画面に戻しておく
	if (GetDrawScreen() == GrHandle)
		SetDrawScreen(DX_SCREEN_BACK);

	// GPUが記録済みのコマンドでこの画像を使っている可能性があるので、すぐには削除しない。
	// 削除リクエストにして、フリップ後(GPUが空)に行われる ProcessMessage で実際に削除する。
	// テクスチャの解放と、SRV・RTVスロットの返却は、そのときの GraphicHandle_Terminate で行う
	return HandleTable_Sub(GraphicImage_GetTable(), GrHandle, 1, 0);
}

// ------------------------------------------------------------------------------------------------
// 画像ファイルを読みこんで画面に描画する
// ------------------------------------------------------------------------------------------------
int LoadGraphScreen(int x, int y, const char* GraphName, int TransFlag)
{
	const int grHandle = LoadGraph(GraphName);
	if (grHandle < 0) return -1;

	DrawGraph(x, y, grHandle, TransFlag);

	// 削除は削除リクエストになり、フリップ後(GPUが描画を終えたあと)に実際に行われる
	DeleteGraph(grHandle);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// グラフィックハンドルが持つ画像のサイズを得る
// ------------------------------------------------------------------------------------------------
int GetGraphSize(int GrHandle, int* SizeXBuf, int* SizeYBuf)
{
	if (GrHandle == DX_SCREEN_BACK || GrHandle == DX_SCREEN_FRONT)
	{
		if (SizeXBuf) *SizeXBuf = g_WindowWidth;
		if (SizeYBuf) *SizeYBuf = g_WindowHeight;
		return 0;
	}

	const GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;

	if (SizeXBuf) *SizeXBuf = pHandle->Width;
	if (SizeYBuf) *SizeYBuf = pHandle->Height;
	return 0;
}

int GetGraphSizeF(int GrHandle, float* SizeXBuf, float* SizeYBuf)
{
	int width = 0, height = 0;
	if (GetGraphSize(GrHandle, &width, &height) != 0) return -1;

	float widthF = static_cast<float>(width), heightF = static_cast<float>(height);
	// float で切り出した派生ハンドルは、float の大きさを返す
	const GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle != nullptr)
	{
		widthF = GraphicHandle_GetWidthF(*pHandle);
		heightF = GraphicHandle_GetHeightF(*pHandle);
	}

	if (SizeXBuf) *SizeXBuf = widthF;
	if (SizeYBuf) *SizeYBuf = heightF;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// グラフィックハンドルの数を得る
// ------------------------------------------------------------------------------------------------
int GetGraphNum(void)
{
	// 削除リクエスト中のハンドルと、内部で使う白い画像( ポリゴン用 )は数えない
	HandleTable* table = GraphicImage_GetTable();
	std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);
	return table->Num - table->DeleteRequestHandleNum - (GraphicPoly_HasWhiteImage() ? 1 : 0);
}

// ------------------------------------------------------------------------------------------------
// すべてのグラフィックハンドルを削除する
// ------------------------------------------------------------------------------------------------
int InitGraph(void)
{
	// 描画先が画像の場合は、削除で消えてしまうので、先に描画を確定させて、裏画面に戻す
	if (GetDrawScreen() != DX_SCREEN_BACK)
	{
		FlushCurrentBatch();
		SetDrawScreen(DX_SCREEN_BACK);
	}

	// 記録済みの描画をGPUに実行させて、完了を待つ( 消すテクスチャを、GPUが使っていない状態にする )
	Screen_SyncGpu();

	return HandleTable_SubAll(GraphicImage_GetTable(), nullptr);
}

// ------------------------------------------------------------------------------------------------
// 指定の画像の指定部分だけを抜き出して、新たなグラフィックハンドルを作成する
// ------------------------------------------------------------------------------------------------
// 整数と float の両方の値で、範囲を見て切り出す( 本家の Graphics_Image_DerivationGraphBase )。
// IsFloat が false のときは、float の値は、整数の値と同じにして渡す
static int DerivationGraphCore(bool IsFloat, int SrcX, float SrcXF, int SrcY, float SrcYF, int Width, float WidthF, int Height, float HeightF, int SrcGraphHandle)
{
	const GraphicHandleData* pSrc = GraphicImage_Find(SrcGraphHandle);
	if (pSrc == nullptr) return -1;

	// MakeScreen の画面からは派生できない( 画面は状態( CurrentState )をハンドルごとに追跡するため )
	if (pSrc->IsScreen) return -1;

	// 範囲外なら失敗。はみ出した分は丸める( 整数と float の、両方で見る )
	const float srcWidthF = GraphicHandle_GetWidthF(*pSrc);
	const float srcHeightF = GraphicHandle_GetHeightF(*pSrc);
	if (SrcX < 0 || SrcY < 0 || SrcX >= pSrc->Width || SrcY >= pSrc->Height) return -1;
	if (SrcXF < 0.0f || SrcYF < 0.0f || SrcXF >= srcWidthF || SrcYF >= srcHeightF) return -1;
	if (SrcX + Width > pSrc->Width) Width = pSrc->Width - SrcX;
	if (SrcY + Height > pSrc->Height) Height = pSrc->Height - SrcY;
	if (SrcXF + WidthF > srcWidthF) WidthF = srcWidthF - SrcXF;
	if (SrcYF + HeightF > srcHeightF) HeightF = srcHeightF - SrcYF;
	if (IsFloat ? (WidthF <= 0.0f || HeightF <= 0.0f) : (Width <= 0 || Height <= 0)) return -1;

	// 新しいハンドルを作る前に、必要な値を控えておく
	Microsoft::WRL::ComPtr<ID3D12Resource> texture = pSrc->Texture;
	const int texWidth = pSrc->TexWidth != 0 ? pSrc->TexWidth : pSrc->Width;
	const int texHeight = pSrc->TexHeight != 0 ? pSrc->TexHeight : pSrc->Height;
	const int baseX = pSrc->SrcX + SrcX;
	const int baseY = pSrc->SrcY + SrcY;
	// 元が float の派生ハンドルなら、float の派生ハンドルになる
	const bool isFloat = IsFloat || pSrc->IsFloat;
	const float baseXF = GraphicHandle_GetSrcXF(*pSrc) + SrcXF;
	const float baseYF = GraphicHandle_GetSrcYF(*pSrc) + SrcYF;

	// 読み込み元は共有する。位置は、元のハンドルの位置からの相対
	std::shared_ptr<const GraphicImageReadBase> readBase = pSrc->ReadBase;
	const int useBaseX = pSrc->UseBaseXI + SrcX;
	const int useBaseY = pSrc->UseBaseYI + SrcY;
	const int transColor = pSrc->TransColor;
	const bool blendGraphFlag = pSrc->BlendGraphFlag;

	const int grHandle = HandleTable_Add(GraphicImage_GetTable(), 0, -1);
	if (grHandle < 0) return -1;
	GraphicHandleData* data = GraphicImage_Find(grHandle);

	// SRV のスロットはハンドルの添字なので、同じテクスチャを指す SRV を、このハンドル用に作る
	const UINT index = (UINT)HandleValue_GetIndex(grHandle);
	D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle = g_pHeapSRV->GetCPUDescriptorHandleForHeapStart();
	cpuHandle.ptr += (SIZE_T)g_SrvDescriptorSize * index;

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.Texture2D.MipLevels = 1;
	g_pDevice->CreateShaderResourceView(texture.Get(), &srvDesc, cpuHandle);

	D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = g_pHeapSRV->GetGPUDescriptorHandleForHeapStart();
	gpuHandle.ptr += (UINT64)g_SrvDescriptorSize * index;

	data->Texture = texture;
	data->SrvGpuHandle = gpuHandle;
	data->Width = Width;
	data->Height = Height;
	data->TexWidth = texWidth;
	data->TexHeight = texHeight;
	data->SrcX = baseX;
	data->SrcY = baseY;
	data->ReadBase = readBase;
	data->UseBaseXI = useBaseX;
	data->UseBaseYI = useBaseY;
	data->TransColor = transColor;
	data->BlendGraphFlag = blendGraphFlag;
	if (isFloat)
	{
		data->IsFloat = true;
		data->SrcXF = baseXF;
		data->SrcYF = baseYF;
		data->WidthF = WidthF;
		data->HeightF = HeightF;
	}
	return grHandle;
}

int DerivationGraph(int SrcX, int SrcY, int Width, int Height, int SrcGraphHandle)
{
	return DerivationGraphCore(false, SrcX, (float)SrcX, SrcY, (float)SrcY, Width, (float)Width, Height, (float)Height, SrcGraphHandle);
}

// ------------------------------------------------------------------------------------------------
// 画像ファイルを読みこんで、分割したグラフィックハンドルを作成する
// ------------------------------------------------------------------------------------------------
// Reverse なら、画像全体を左右反転してから、横は右の列から順に分割する( 本家と同じ。各コマが鏡像になり、番号の順は変わらない )
static int LoadDivGraphCoreEx(const char* FileName, int AllNum, int XNum, int YNum, bool IsFloat,
	int XSize, float XSizeF, int YSize, float YSizeF, int* HandleArray,
	int XStride, float XStrideF, int YStride, float YStrideF, bool Reverse, const void* FileImage = nullptr, int FileImageSize = 0)
{
	if (HandleArray == nullptr || AllNum <= 0) return -1;
	if (XNum <= 0 || YNum <= 0) return -1;
	if (IsFloat ? (XSizeF <= 0.0f || YSizeF <= 0.0f) : (XSize <= 0 || YSize <= 0)) return -1;
	// 分割数が足りない
	if (XNum * YNum < AllNum) return -1;
	if (XStride == 0) XStride = XSize;
	if (YStride == 0) YStride = YSize;
	if (XStrideF == 0.0f) XStrideF = XSizeF;
	if (YStrideF == 0.0f) YStrideF = YSizeF;

	// 元の画像を読み込む
	const int baseHandle = LoadGraphCore(FileName, Reverse, FileImage, FileImageSize);
	if (baseHandle < 0) return -1;

	int baseWidth = 0, baseHeight = 0;
	GetGraphSize(baseHandle, &baseWidth, &baseHeight);

	// 横の始まりと進む量( Reverse なら、右の列から左へ )
	const int   baseXI = Reverse ? (XNum - 1) * XStride : 0;
	const float baseXF = Reverse ? (XNum - 1) * XStrideF : 0.0f;
	const int   addXI = Reverse ? -XStride : XStride;
	const float addXF = Reverse ? -XStrideF : XStrideF;

	// 左から右、上から下の順に、AllNum 個に分割する
	int k = 0;
	bool failed = false;
	for (int i = 0; !failed && k < AllNum && i < YNum; i++)
	{
		for (int j = 0; k < AllNum && j < XNum; j++, k++)
		{
			const int srcX = baseXI + addXI * j;

			// 分割後の大きさが、元の画像より大きくなる場合は失敗( 本家と同じ判定。float でも、整数の値で見る )
			if (baseWidth < srcX + XStride || baseHeight < YStride * i + YStride)
			{
				failed = true;
				break;
			}
			HandleArray[k] = DerivationGraphCore(IsFloat, srcX, baseXF + addXF * j, YStride * i, YStrideF * i,
				XSize, XSizeF, YSize, YSizeF, baseHandle);
			if (HandleArray[k] < 0)
			{
				failed = true;
				break;
			}
		}
	}

	if (failed)
	{
		// 作ったハンドルをすべて削除する
		for (int n = 0; n < AllNum; n++)
		{
			if (n < k && HandleArray[n] >= 0) DeleteGraph(HandleArray[n]);
			HandleArray[n] = -1;
		}
	}

	// 元のハンドルは削除する( テクスチャは、派生したハンドルが持っているので残る )
	DeleteGraph(baseHandle);
	return failed ? -1 : 0;
}

static int LoadDivGraphCore(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int XStride, int YStride, bool Reverse, const void* FileImage = nullptr, int FileImageSize = 0)
{
	return LoadDivGraphCoreEx(FileName, AllNum, XNum, YNum, false, XSize, (float)XSize, YSize, (float)YSize, HandleArray,
		XStride, (float)XStride, YStride, (float)YStride, Reverse, FileImage, FileImageSize);
}

// ------------------------------------------------------------------------------------------------
// ブレンド画像( SetBlendGraph と組み合わせて使う )
// ------------------------------------------------------------------------------------------------
// 画像ファイルを、ブレンド画像として読み込む( 赤成分が、α成分になる )
int LoadBlendGraph(const char* FileName)
{
	const int prev = g_UseBlendGraphCreateFlag;
	g_UseBlendGraphCreateFlag = TRUE;
	const int handle = LoadGraph(FileName);
	g_UseBlendGraphCreateFlag = prev;
	return handle;
}

// 画像ファイルを、ブレンド画像として読み込む( 文字列の長さを指定する版。長さの手前に \0 があれば、そこまで )
int LoadBlendGraphWithStrLen(const char* FileName, size_t FileNameLength)
{
	if (FileName == nullptr) return -1;
	size_t length = 0;
	while (length < FileNameLength && FileName[length] != '\0') length++;
	const std::string fileName(FileName, length);
	return LoadBlendGraph(fileName.c_str());
}


// ------------------------------------------------------------------------------------------------
// 画像の読み込み( 反転、文字列の長さを指定する版 )
// ------------------------------------------------------------------------------------------------
// 長さの手前に \0 があれば、そこまでをファイル名にする
static std::string ClipFileName(const char* FileName, size_t FileNameLength)
{
	// TextureFlag、SurfaceMode、NotUse3DFlag は使わない
	size_t length = 0;
	while (length < FileNameLength && FileName[length] != '\0') length++;
	return std::string(FileName, length);
}

int GraphicImage_CreateFromMemory(const void* FileImage, int FileImageSize)
{
	if (FileImage == nullptr || FileImageSize <= 0) return -1;
	return LoadGraphCore(nullptr, false, FileImage, FileImageSize);
}

int LoadGraph(const char* FileName)
{
	return LoadGraphCore(FileName, false);
}

int LoadGraphWithStrLen(const char* FileName, size_t FileNameLength, int NotUse3DFlag)
{
	(void)NotUse3DFlag;
	if (FileName == nullptr) return -1;
	return LoadGraphCore(ClipFileName(FileName, FileNameLength).c_str(), false);
}

int LoadBmpToGraph(const char* FileName, int TextureFlag, int ReverseFlag, int SurfaceMode)
{
	(void)TextureFlag;
	(void)SurfaceMode;
	return LoadGraphCore(FileName, ReverseFlag == TRUE);
}

int LoadBmpToGraphWithStrLen(const char* FileName, size_t FileNameLength, int TextureFlag, int ReverseFlag, int SurfaceMode)
{
	if (FileName == nullptr) return -1;
	return LoadBmpToGraph(ClipFileName(FileName, FileNameLength).c_str(), TextureFlag, ReverseFlag, SurfaceMode);
}

int LoadReverseGraph(const char* FileName, int NotUse3DFlag)
{
	(void)NotUse3DFlag;
	return LoadGraphCore(FileName, true);
}

int LoadReverseGraphWithStrLen(const char* FileName, size_t FileNameLength, int NotUse3DFlag)
{
	(void)NotUse3DFlag;
	if (FileName == nullptr) return -1;
	return LoadGraphCore(ClipFileName(FileName, FileNameLength).c_str(), true);
}

int LoadGraphScreenWithStrLen(int x, int y, const char* GraphName, size_t GraphNameLength, int TransFlag)
{
	if (GraphName == nullptr) return -1;
	return LoadGraphScreen(x, y, ClipFileName(GraphName, GraphNameLength).c_str(), TransFlag);
}

int LoadDivGraph(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int NotUse3DFlag, int XStride, int YStride)
{
	(void)NotUse3DFlag;
	return LoadDivGraphCore(FileName, AllNum, XNum, YNum, XSize, YSize, HandleArray, XStride, YStride, false);
}

int LoadDivGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int NotUse3DFlag, int XStride, int YStride)
{
	(void)NotUse3DFlag;
	if (FileName == nullptr) return -1;
	return LoadDivGraphCore(ClipFileName(FileName, FileNameLength).c_str(), AllNum, XNum, YNum, XSize, YSize, HandleArray, XStride, YStride, false);
}

int LoadDivBmpToGraph(const char* FileName, int AllNum, int XNum, int YNum, int SizeX, int SizeY, int* HandleArray, int TextureFlag, int ReverseFlag, int XStride, int YStride)
{
	(void)TextureFlag;
	return LoadDivGraphCore(FileName, AllNum, XNum, YNum, SizeX, SizeY, HandleArray, XStride, YStride, ReverseFlag == TRUE);
}

int LoadDivBmpToGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int SizeX, int SizeY, int* HandleArray, int TextureFlag, int ReverseFlag, int XStride, int YStride)
{
	if (FileName == nullptr) return -1;
	return LoadDivBmpToGraph(ClipFileName(FileName, FileNameLength).c_str(), AllNum, XNum, YNum, SizeX, SizeY, HandleArray, TextureFlag, ReverseFlag, XStride, YStride);
}

int LoadReverseDivGraph(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int NotUse3DFlag, int XStride, int YStride)
{
	(void)NotUse3DFlag;
	return LoadDivGraphCore(FileName, AllNum, XNum, YNum, XSize, YSize, HandleArray, XStride, YStride, true);
}

int LoadReverseDivGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int NotUse3DFlag, int XStride, int YStride)
{
	(void)NotUse3DFlag;
	if (FileName == nullptr) return -1;
	return LoadDivGraphCore(ClipFileName(FileName, FileNameLength).c_str(), AllNum, XNum, YNum, XSize, YSize, HandleArray, XStride, YStride, true);
}

// float 版：分割の大きさと間隔を float で受け取る( 整数の値は、小数を切り捨てたもの。本家の _FTOL と同じ )
int LoadDivBmpToGraphF(const char* FileName, int AllNum, int XNum, int YNum, float SizeX, float SizeY, int* HandleArray, int TextureFlag, int ReverseFlag, float XStride, float YStride)
{
	(void)TextureFlag;
	return LoadDivGraphCoreEx(FileName, AllNum, XNum, YNum, true, (int)SizeX, SizeX, (int)SizeY, SizeY, HandleArray,
		(int)XStride, XStride, (int)YStride, YStride, ReverseFlag == TRUE);
}

int LoadDivBmpToGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float SizeX, float SizeY, int* HandleArray, int TextureFlag, int ReverseFlag, float XStride, float YStride)
{
	if (FileName == nullptr) return -1;
	return LoadDivBmpToGraphF(ClipFileName(FileName, FileNameLength).c_str(), AllNum, XNum, YNum, SizeX, SizeY, HandleArray, TextureFlag, ReverseFlag, XStride, YStride);
}

int LoadDivGraphF(const char* FileName, int AllNum, int XNum, int YNum, float XSize, float YSize, int* HandleArray, int NotUse3DFlag, float XStride, float YStride)
{
	return LoadDivBmpToGraphF(FileName, AllNum, XNum, YNum, XSize, YSize, HandleArray, NotUse3DFlag == FALSE, FALSE, XStride, YStride);
}

int LoadDivGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float XSize, float YSize, int* HandleArray, int NotUse3DFlag, float XStride, float YStride)
{
	if (FileName == nullptr) return -1;
	return LoadDivGraphF(ClipFileName(FileName, FileNameLength).c_str(), AllNum, XNum, YNum, XSize, YSize, HandleArray, NotUse3DFlag, XStride, YStride);
}

int LoadReverseDivGraphF(const char* FileName, int AllNum, int XNum, int YNum, float XSize, float YSize, int* HandleArray, int NotUse3DFlag, float XStride, float YStride)
{
	return LoadDivBmpToGraphF(FileName, AllNum, XNum, YNum, XSize, YSize, HandleArray, NotUse3DFlag == FALSE, TRUE, XStride, YStride);
}

int LoadReverseDivGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float XSize, float YSize, int* HandleArray, int NotUse3DFlag, float XStride, float YStride)
{
	if (FileName == nullptr) return -1;
	return LoadReverseDivGraphF(ClipFileName(FileName, FileNameLength).c_str(), AllNum, XNum, YNum, XSize, YSize, HandleArray, NotUse3DFlag, XStride, YStride);
}

// ------------------------------------------------------------------------------------------------
// 作成設定を得る
// ------------------------------------------------------------------------------------------------
int GetCreateDrawValidGraphMultiSample(int* Samples, int* Quality)
{
	if (Samples) *Samples = g_CreateSetting.DrawValidMSSamples;
	if (Quality) *Quality = g_CreateSetting.DrawValidMSQuality;
	return 0;
}

int GetCreateGraphColorBitDepth(void)
{
	return g_CreateSetting.ColorBitDepth;
}

int GetDrawValidFloatTypeGraphCreateFlag(void)
{
	return g_CreateSetting.DrawValidFloatType;
}

int GetCreateDrawValidGraphChannelNum(void)
{
	return g_CreateSetting.DrawValidChannelNum;
}

// ------------------------------------------------------------------------------------------------
// 画像を指定の色で塗りつぶす
// ------------------------------------------------------------------------------------------------
static int ClampColor(int Value)
{
	return Value < 0 ? 0 : (Value > 255 ? 255 : Value);
}

// 派生ハンドルで、テクスチャの一部だけを指すものか
static bool IsPartOfTexture(const GraphicHandleData* pHandle)
{
	return pHandle->TexWidth != 0 && (pHandle->TexWidth != pHandle->Width || pHandle->TexHeight != pHandle->Height);
}

// 画面でない画像の矩形を、色で書き換える
static int FillTextureRect(int GrHandle, int x, int y, int Width, int Height, int Red, int Green, int Blue, int Alpha)
{
	std::vector<unsigned char> pixels((size_t)Width * Height * 4);
	for (size_t i = 0; i < (size_t)Width * Height; i++)
	{
		pixels[i * 4 + 0] = (unsigned char)Red;
		pixels[i * 4 + 1] = (unsigned char)Green;
		pixels[i * 4 + 2] = (unsigned char)Blue;
		pixels[i * 4 + 3] = (unsigned char)Alpha;
	}
	// 溜まっている描画は、書き換える前の画像で描く
	Screen_SyncGpu();
	return GraphicImage_UpdateRegion(GrHandle, x, y, Width, Height, pixels.data(), Width * 4);
}

int FillGraph(int GrHandle, int Red, int Green, int Blue, int Alpha)
{
	const GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const int width = pHandle->Width, height = pHandle->Height;

	if (IsPartOfTexture(pHandle)) return FillRectGraph(GrHandle, 0, 0, width, height, Red, Green, Blue, Alpha);

	Red = ClampColor(Red); Green = ClampColor(Green); Blue = ClampColor(Blue); Alpha = ClampColor(Alpha);
	if (pHandle->IsScreen)
	{
		return Screen_FillRect(GrHandle, 0, 0, width, height, Red, Green, Blue, Alpha) ? 0 : -1;
	}
	return FillTextureRect(GrHandle, 0, 0, width, height, Red, Green, Blue, Alpha);
}

int FillRectGraph(int GrHandle, int x, int y, int Width, int Height, int Red, int Green, int Blue, int Alpha)
{
	const GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	if (x < 0 || y < 0 || Width <= 0 || Height <= 0 || x + Width > pHandle->Width || y + Height > pHandle->Height) return -1;

	Red = ClampColor(Red); Green = ClampColor(Green); Blue = ClampColor(Blue); Alpha = ClampColor(Alpha);
	if (!IsPartOfTexture(pHandle) && Width == pHandle->Width && Height == pHandle->Height)
	{
		return FillGraph(GrHandle, Red, Green, Blue, Alpha);
	}
	if (pHandle->IsScreen)
	{
		// 画面の一部は、本家では DrawBox で塗るので、描画輝度が掛かる
		int brightRed = 255, brightGreen = 255, brightBlue = 255;
		DrawSetting_GetBright(&brightRed, &brightGreen, &brightBlue);
		return Screen_FillRect(GrHandle, x, y, Width, Height,
			Red * brightRed / 255, Green * brightGreen / 255, Blue * brightBlue / 255, Alpha) ? 0 : -1;
	}
	return FillTextureRect(GrHandle, x, y, Width, Height, Red, Green, Blue, Alpha);
}


// ------------------------------------------------------------------------------------------------
// LoadPauseGraph：アプリが非アクティブのときに出す画像
// ------------------------------------------------------------------------------------------------
// 空なら、画像なし
static std::vector<unsigned char> g_PauseGraphRgba;
static int g_PauseGraphWidth = 0, g_PauseGraphHeight = 0;
static int g_PauseGraphHandle = -1;
// GraphicImage_DrawPauseGraph の実行中
static bool g_DrawBackGraphFlag = false;
// 前に調べたときのアクティブ状態
static bool g_PauseGraphPrevActive = true;

int LoadPauseGraph(const char* FileName)
{
	// LoadPauseGraph：アプリが非アクティブのときに出す画像( 本家の WinData.PauseGraph と PauseGraphHandle )
	//   本家と同じく、画像のデータ( RGBA )を持ち続け、描くときにハンドルが無効なら作り直す。読み込んだ時点では、ハンドルは作らない
	// 本家と同じ：画像の指定がなければ何もしない( 解除はできない )。初期化前も何もしない
	if (FileName == nullptr) return 0;
	if (DxLib_InitializeFlag != TRUE) return 0;

	int width = 0, height = 0, channels = 0;
	unsigned char* pixels = stbi_load(FileName, &width, &height, &channels, 4);
	if (pixels == nullptr) return -1;

	// すでに画像がある場合は破棄
	if (!g_PauseGraphRgba.empty() && g_PauseGraphHandle >= 0 && GraphicImage_Find(g_PauseGraphHandle) != nullptr)
		DeleteGraph(g_PauseGraphHandle);
	g_PauseGraphHandle = -1;

	g_PauseGraphRgba.assign(pixels, pixels + (size_t)width * (size_t)height * 4);
	g_PauseGraphWidth = width;
	g_PauseGraphHeight = height;
	stbi_image_free(pixels);
	return 0;
}

int GraphicImage_DrawPauseGraph()
{
	if (g_PauseGraphRgba.empty()) return -1;

	// ハンドルが無効になっていたら作り直す
	if (g_PauseGraphHandle < 0 || GraphicImage_Find(g_PauseGraphHandle) == nullptr)
	{
		g_PauseGraphHandle = MakeGraph(g_PauseGraphWidth, g_PauseGraphHeight);
		if (g_PauseGraphHandle < 0) return -1;
		GraphicImage_UpdateRegion(g_PauseGraphHandle, 0, 0, g_PauseGraphWidth, g_PauseGraphHeight, g_PauseGraphRgba.data(), g_PauseGraphWidth * 4);
	}

	g_DrawBackGraphFlag = true;

	// 描画の設定を保存する( 本家の Graphics_DrawSetting_GetScreenDrawSettingInfo )
	const int oldScreen = GetDrawScreen();
	int blendMode = 0, blendParam = 0, red = 255, green = 255, blue = 255, alphaTestMode = -1, alphaTestParam = 0;
	GetDrawBlendMode(&blendMode, &blendParam);
	GetDrawBright(&red, &green, &blue);
	GetDrawAlphaTest(&alphaTestMode, &alphaTestParam);
	const int drawMode = GetDrawMode();
	const int waitVSync = GetWaitVSyncFlag();
	RECT area = {};
	const bool hasArea = DrawSetting_GetDrawArea(&area);

	SetDrawScreen(DX_SCREEN_BACK);
	SetDrawMode(DX_DRAWMODE_BILINEAR);
	SetWaitVSyncFlag(FALSE);

	int screenW = 0, screenH = 0;
	GetDrawScreenSize(&screenW, &screenH);

	// 裏画面を、一時的な画像に保存する
	const int backUp = MakeGraph(screenW, screenH);
	if (backUp >= 0) GetDrawScreenGraph(0, 0, screenW, screenH, backUp, TRUE);

	// 画面一杯に描く
	if (g_PauseGraphWidth == screenW && g_PauseGraphHeight == screenH) DrawGraph(0, 0, g_PauseGraphHandle, FALSE);
	else DrawExtendGraph(0, 0, screenW, screenH, g_PauseGraphHandle, FALSE);

	// 表画面にコピーして、裏画面を元に戻す
	ScreenCopy();
	if (backUp >= 0)
	{
		DrawGraph(0, 0, backUp, FALSE);
		DeleteGraph(backUp);
	}

	// 描画の設定を戻す
	SetDrawScreen(oldScreen);
	if (hasArea) SetDrawArea(area.left, area.top, area.right, area.bottom);
	SetDrawBlendMode(blendMode, blendParam);
	SetDrawBright(red, green, blue);
	SetDrawAlphaTest(alphaTestMode, alphaTestParam);
	SetDrawMode(drawMode);
	SetWaitVSyncFlag(waitVSync);

	g_DrawBackGraphFlag = false;
	return 0;
}

// 本家の ScreenFlip の取りやめ条件：アプリが非アクティブで、DrawBackGraph の実行中ではなく、画像がある( SetAlwaysRunFlag は見ない )
int GraphicImage_PauseGraphFlipCancel()
{
	if (g_PauseGraphRgba.empty() || g_DrawBackGraphFlag) return FALSE;
	return Window_GetActiveFlag() ? FALSE : TRUE;
}

void GraphicImage_PauseGraphUpdate()
{
	const bool active = Window_GetActiveFlag() != FALSE;
	const bool paint = Window_TakePaintRequest() != FALSE;
	const bool deactivated = g_PauseGraphPrevActive && !active;
	g_PauseGraphPrevActive = active;
	if (g_PauseGraphRgba.empty() || g_DrawBackGraphFlag) return;

	// 本家：非アクティブになったとき( WM_ACTIVATE )は必ず出す。非アクティブの間の WM_PAINT は、SetAlwaysRunFlag が FALSE で、最小化されていないときだけ出す
	if (deactivated || (!active && paint && !Window_GetAlwaysRunFlag() && !Window_IsMinimized()))
		GraphicImage_DrawPauseGraph();
}


// ------------------------------------------------------------------------------------------------
// リソースからの読み込み( 本家の LoadGraphToResource 系。リソースは、実行ファイルのものを使う )
// ------------------------------------------------------------------------------------------------

// リソースのデータを取り出す( 名前と種類は、MAKEINTRESOURCE の整数でもよい )。見つからなければ nullptr
static const unsigned char* GetResourceData(const char* ResourceName, const char* ResourceType, int* Size)
{
	const HMODULE module = GetModuleHandleA(nullptr);
	const HRSRC resource = FindResourceA(module, ResourceName, ResourceType);
	if (resource == nullptr) return nullptr;
	const HGLOBAL global = LoadResource(module, resource);
	if (global == nullptr) return nullptr;
	*Size = (int)SizeofResource(module, resource);
	return (const unsigned char*)LockResource(global);
}

// ビットマップリソース( BITMAPFILEHEADER の無い DIB )に、ファイルヘッダを付けて、ＢＭＰファイルのデータにする
static bool MakeBmpFileFromResource(int ResourceID, std::vector<unsigned char>* File)
{
	int size = 0;
	const unsigned char* dib = GetResourceData(MAKEINTRESOURCEA(ResourceID), RT_BITMAP, &size);
	if (dib == nullptr || size < (int)sizeof(BITMAPINFOHEADER)) return false;

	BITMAPINFOHEADER header;
	std::memcpy(&header, dib, sizeof(header));
	// 画素データまでの大きさ：ヘッダ、( ビットフィールドのマスク )、パレット
	unsigned int paletteNum = header.biClrUsed;
	if (paletteNum == 0 && header.biBitCount <= 8) paletteNum = 1u << header.biBitCount;
	unsigned int offset = 14 + header.biSize + paletteNum * 4;
	if (header.biCompression == BI_BITFIELDS && header.biSize == sizeof(BITMAPINFOHEADER)) offset += 12;

	File->assign(14 + (size_t)size, 0);
	(*File)[0] = 'B';
	(*File)[1] = 'M';
	const unsigned int fileSize = 14 + (unsigned int)size;
	std::memcpy(&(*File)[2], &fileSize, 4);
	std::memcpy(&(*File)[10], &offset, 4);
	std::memcpy(File->data() + 14, dib, (size_t)size);
	return true;
}

int LoadGraphToResource(int ResourceID)
{
	std::vector<unsigned char> file;
	if (!MakeBmpFileFromResource(ResourceID, &file)) return -1;
	return LoadGraphCore(nullptr, false, file.data(), (int)file.size());
}

int LoadGraphToResource(const char* ResourceName, const char* ResourceType)
{
	int size = 0;
	const unsigned char* data = GetResourceData(ResourceName, ResourceType, &size);
	if (data == nullptr) return -1;
	return LoadGraphCore(nullptr, false, data, size);
}

int LoadDivGraphToResource(int ResourceID, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray)
{
	std::vector<unsigned char> file;
	if (!MakeBmpFileFromResource(ResourceID, &file)) return -1;
	// 本家と同じ：分割の結果は見ず、リソースがあれば 0 を返す
	LoadDivGraphCore(nullptr, AllNum, XNum, YNum, XSize, YSize, HandleArray, 0, 0, false, file.data(), (int)file.size());
	return 0;
}

int LoadDivGraphToResource(const char* ResourceName, const char* ResourceType, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray)
{
	int size = 0;
	const unsigned char* data = GetResourceData(ResourceName, ResourceType, &size);
	if (data == nullptr) return -1;
	return LoadDivGraphCore(nullptr, AllNum, XNum, YNum, XSize, YSize, HandleArray, 0, 0, false, data, size);
}


