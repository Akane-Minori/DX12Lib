#include "image.h"
#include "image_internal.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../../system/system_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen.h"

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
// 画像バッチにインスタンスを積む(座標計算は一切せず、パラメータをそのまま積むだけ)
// ------------------------------------------------------------------------------------------------
void Graphic_PushImageQuad(D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, bool useAlpha, float globalAlpha,
	float x, float y, float width, float height,
	bool flipX, bool flipY, float centerX, float centerY, float exRate, float angle)
{
	bool sameTexture = (g_BatchKind == BatchKind::Image) && (g_BatchImageSrv.ptr == srvHandle.ptr);
	bool needFlush = !sameTexture || (g_BatchUseAlpha != useAlpha)
		|| (g_ImageInstances.size() + 1 > MaxImageInstanceCount);
	if (needFlush) FlushCurrentBatch();

	g_BatchKind = BatchKind::Image;
	g_BatchUseAlpha = useAlpha;
	g_BatchImageSrv = srvHandle;

	ImageInstanceData inst;
	inst.PosX = x; inst.PosY = y; inst.SizeX = width; inst.SizeY = height;
	inst.CenterX = centerX; inst.CenterY = centerY; inst.ExRate = exRate; inst.Angle = angle;
	inst.FlipX = flipX ? 1.0f : 0.0f; inst.FlipY = flipY ? 1.0f : 0.0f; inst.Alpha = globalAlpha; inst._Pad = 0.0f;
	g_ImageInstances.push_back(inst);
}



// ------------------------------------------------------------------------------------------------
// 画像読み込み
// ------------------------------------------------------------------------------------------------
int LoadGraph(const char* FileName)
{
	// 1. stb_imageでRGBA8として読み込む（チャンネル数を強制的に4に指定）
	int width, height, channels;
	unsigned char* pixels = stbi_load(FileName, &width, &height, &channels, 4);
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
// 画像描画(内部共通処理): バッチに積むだけで、GPUへの発行はgraphic.cppがまとめて行う
// ------------------------------------------------------------------------------------------------
static int DrawGraphInternal(int x, int y, int width, int height, int GrHandle, int TransFlag,
	bool flipX = false, bool flipY = false,
	float centerX = 0.0f, float centerY = 0.0f, float exRate = 1.0f, float angle = 0.0f)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;

	// MakeScreenの画面をここで使う場合、まだ描画対象状態のままなら画像として読める状態に戻す
	GraphicImage_TransitionScreenToShaderResource(GrHandle);

	const GraphicHandleData& handle = *pHandle;

	float globalAlpha = 1.0f;
	if (DrawSetting_GetBlendMode() == DX_BLENDMODE_ALPHA)
		globalAlpha = DrawSetting_GetBlendParam() / 255.0f;

	Graphic_PushImageQuad(handle.SrvGpuHandle, TransFlag != 0, globalAlpha,
		(float)x, (float)y, (float)width, (float)height,
		flipX, flipY, centerX, centerY, exRate, angle);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像の等倍描画
// ------------------------------------------------------------------------------------------------
int DrawGraph(int x, int y, int GrHandle, int TransFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const GraphicHandleData& handle = *pHandle;
	return DrawGraphInternal(x, y, handle.Width, handle.Height, GrHandle, TransFlag);
}

// ------------------------------------------------------------------------------------------------
// 画像の拡大縮小描画
// ------------------------------------------------------------------------------------------------
int DrawExtendGraph(int x1, int y1, int x2, int y2, int GrHandle, int TransFlag)
{
	// (x1,y1)-(x2,y2)の矩形に収まるようにサイズを計算して描画
	return DrawGraphInternal(x1, y1, x2 - x1, y2 - y1, GrHandle, TransFlag);
}

// ------------------------------------------------------------------------------------------------
// 左右反転描画
// ------------------------------------------------------------------------------------------------
int DrawTurnGraph(int x, int y, int GrHandle, int TransFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const GraphicHandleData& handle = *pHandle;
	return DrawGraphInternal(x, y, handle.Width, handle.Height, GrHandle, TransFlag, /*flipX=*/true, /*flipY=*/false);
}

// ------------------------------------------------------------------------------------------------
// 反転描画(左右・上下を個別指定)
// ------------------------------------------------------------------------------------------------
int DrawReverseGraph(int x, int y, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const GraphicHandleData& handle = *pHandle;
	return DrawGraphInternal(x, y, handle.Width, handle.Height, GrHandle, TransFlag,
		ReverseXFlag != 0, ReverseYFlag != 0);
}

// ------------------------------------------------------------------------------------------------
// 回転描画(回転中心=画像の中心)
// ------------------------------------------------------------------------------------------------
int DrawRotaGraph(int x, int y, double ExRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const GraphicHandleData& handle = *pHandle;
	float centerX = handle.Width / 2.0f;
	float centerY = handle.Height / 2.0f;
	return DrawGraphInternal(x, y, handle.Width, handle.Height, GrHandle, TransFlag,
		ReverseXFlag != 0, ReverseYFlag != 0, centerX, centerY, (float)ExRate, (float)Angle);
}

// ------------------------------------------------------------------------------------------------
// 回転描画(回転中心を指定)
// ------------------------------------------------------------------------------------------------
int DrawRotaGraph2(int x, int y, int cx, int cy, double ExtRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const GraphicHandleData& handle = *pHandle;
	return DrawGraphInternal(x, y, handle.Width, handle.Height, GrHandle, TransFlag,
		ReverseXFlag != 0, ReverseYFlag != 0, (float)cx, (float)cy, (float)ExtRate, (float)Angle);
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
