#include <cmath>
#include <string>
#include "image.h"
#include "image_internal.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../../system/system_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen.h"
#include "../screen/screen_internal.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

// 画像ハンドルの管理テーブル(種類 DX_HANDLETYPE_GRAPH)
HandleTable* GraphicImage_GetTable()
{
	return HandleManager_GetTable(DX_HANDLETYPE_GRAPH);
}

GraphicHandleData* GraphicImage_Find(int GrHandle)
{
	GraphicHandleData* data = (GraphicHandleData*)HandleTable_Find(GraphicImage_GetTable(), GrHandle);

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
static int g_TransColorRed = 0;      // 透過色( 既定は黒 )
static int g_TransColorGreen = 0;
static int g_TransColorBlue = 0;
static int g_UsePremulAlphaConvertLoad = FALSE; // 乗算済みアルファ画像に変換するか

int SetTransColor(int Red, int Green, int Blue)
{
	// 本家と同じく、下位8ビットだけを使う
	g_TransColorRed = Red & 0xff;
	g_TransColorGreen = Green & 0xff;
	g_TransColorBlue = Blue & 0xff;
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
//   LoadGraph と同じ方式( アップロード用バッファ → CopyTextureRegion → フェンス待ち )で、
//   指定の範囲だけを書き込む
// ------------------------------------------------------------------------------------------------
int GraphicImage_UpdateRegion(int GrHandle, int X, int Y, int Width, int Height, const unsigned char* Rgba, int SrcPitch)
{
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
	g_pUploadCmdList->CopyTextureRegion(&dst, (UINT)X, (UINT)Y, 0, &src, nullptr);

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
	const UINT index = (UINT)HandleValue_GetIndex(grHandle); // SRVのスロットはハンドルの添字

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

int LoadGraph(const char* FileName)
{
	// 1. stb_imageでRGBA8として読み込む（チャンネル数を強制的に4に指定）
	int width, height, channels;
	unsigned char* pixels = stbi_load(FileName, &width, &height, &channels, 4);
	if (!pixels) return -1;

	// 透過色：元の画像にアルファチャンネルがない( チャンネル数が 1 か 3 )場合だけ、透過色の画素のアルファを 0 にする
	if (channels == 1 || channels == 3)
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
	if (grHandle < 0) return -1; // ハンドルを作れなかった(texture は自動的に解放される)
	GraphicHandleData* data = GraphicImage_Find(grHandle);
	const UINT index = (UINT)HandleValue_GetIndex(grHandle); // SRVのスロットはハンドルの添字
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
int DerivationGraph(int SrcX, int SrcY, int Width, int Height, int SrcGraphHandle)
{
	const GraphicHandleData* pSrc = GraphicImage_Find(SrcGraphHandle);
	if (pSrc == nullptr) return -1;

	// MakeScreen の画面からは派生できない( 画面は状態( CurrentState )をハンドルごとに追跡するため )
	if (pSrc->IsScreen) return -1;

	// 範囲外なら失敗。はみ出した分は丸める
	if (SrcX < 0 || SrcY < 0 || SrcX >= pSrc->Width || SrcY >= pSrc->Height) return -1;
	if (SrcX + Width > pSrc->Width) Width = pSrc->Width - SrcX;
	if (SrcY + Height > pSrc->Height) Height = pSrc->Height - SrcY;
	if (Width <= 0 || Height <= 0) return -1;

	// 新しいハンドルを作る前に、必要な値を控えておく
	Microsoft::WRL::ComPtr<ID3D12Resource> texture = pSrc->Texture;
	const int texWidth = pSrc->TexWidth != 0 ? pSrc->TexWidth : pSrc->Width;
	const int texHeight = pSrc->TexHeight != 0 ? pSrc->TexHeight : pSrc->Height;
	const int baseX = pSrc->SrcX + SrcX;
	const int baseY = pSrc->SrcY + SrcY;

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
	return grHandle;
}

// ------------------------------------------------------------------------------------------------
// 画像ファイルを読みこんで、分割したグラフィックハンドルを作成する
// ------------------------------------------------------------------------------------------------
int LoadDivGraph(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int NotUse3DFlag, int XStride, int YStride)
{
	(void)NotUse3DFlag;

	if (HandleArray == nullptr || AllNum <= 0) return -1;
	if (XNum <= 0 || YNum <= 0 || XSize <= 0 || YSize <= 0) return -1;
	if (XNum * YNum < AllNum) return -1; // 分割数が足りない
	if (XStride == 0) XStride = XSize;
	if (YStride == 0) YStride = YSize;

	// 元の画像を読み込む
	const int baseHandle = LoadGraph(FileName);
	if (baseHandle < 0) return -1;

	int baseWidth = 0, baseHeight = 0;
	GetGraphSize(baseHandle, &baseWidth, &baseHeight);

	// 左から右、上から下の順に、AllNum 個に分割する
	int k = 0;
	bool failed = false;
	for (int i = 0; !failed && k < AllNum && i < YNum; i++)
	{
		for (int j = 0; k < AllNum && j < XNum; j++, k++)
		{
			// 分割後の大きさが、元の画像より大きくなる場合は失敗( 本家と同じ判定 )
			if (baseWidth < XStride * j + XStride || baseHeight < YStride * i + YStride)
			{
				failed = true;
				break;
			}
			HandleArray[k] = DerivationGraph(XStride * j, YStride * i, XSize, YSize, baseHandle);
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
