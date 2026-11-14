#pragma once
#include <d3d12.h>
#include <vector>
#include <wrl/client.h>

#include "../../system/handle/handle.h"
#include "../../system/handle/handle_internal.h"

#include "image_vs.h"
#include "image_ps.h"

const UINT MaxImageInstanceCount = 8192; // 1回のバッチで連続描画できる画像の上限(仮)

// 画像1枚分の描画パラメータ(インスタンスバッファに積む。回転等の計算はGPU側で行う)
struct ImageInstanceData
{
	float PosX, PosY, SizeX, SizeY;        // instData0
	float CenterX, CenterY, ExRate, Angle; // instData1
	float FlipX, FlipY, Alpha, _Pad;       // instData2
};

// 読み込んだ画像1枚分の情報
// ( ハンドルテーブル(DX_HANDLETYPE_GRAPH)が std::calloc で確保するため、メンバの既定値は効かない。
//   初期値が 0 でないものは GraphicHandle_Initialize(image_init.cpp)で設定する )
struct GraphicHandleData
{
	HandleInfo Info; // 共通ヘッダ(必ず先頭)

	Microsoft::WRL::ComPtr<ID3D12Resource> Texture;
	D3D12_GPU_DESCRIPTOR_HANDLE SrvGpuHandle;
	int Width;
	int Height;

	// MakeScreenで作成した「描画対象にできるグラフィックハンドル」の場合のみ使用
	bool IsScreen;
	D3D12_CPU_DESCRIPTOR_HANDLE ScreenRtvHandle;
	UINT ScreenRtvIndex; // RTVヒープ内のスロット番号(削除時に g_ScreenRtvUsed へ返却する)
	D3D12_RESOURCE_STATES CurrentState;
};

// 画像ハンドルの管理テーブルを取得する(種類は DX_HANDLETYPE_GRAPH。GraphicImage_Init で初期化する)
HandleTable* GraphicImage_GetTable();

// 画像ハンドルのデータを取得する。無効なハンドルなら nullptr
// ( DeleteGraph 済みのハンドルや、種類の違うハンドルも nullptr になる )
GraphicHandleData* GraphicImage_Find(int GrHandle);

// ---- 画像描画用(インスタンシング) ----
extern Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pImageRootSignature;
extern Microsoft::WRL::ComPtr<ID3D12PipelineState> g_pImagePSO_NoBlend, g_pImagePSO_Alpha;
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pImageInstanceVB;

// SRV用ディスクリプタヒープ(全LoadGraph/MakeScreenで共有、最大枚数は仮で決め打ち)
extern const UINT MaxTextureCount;
extern Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapSRV;
extern UINT g_SrvDescriptorSize;



// テクスチャアップロード用の一時コマンドリスト・アロケータ(LoadGraph専用)
extern Microsoft::WRL::ComPtr<ID3D12CommandAllocator> g_pUploadCmdAllocator;
extern Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> g_pUploadCmdList;
extern Microsoft::WRL::ComPtr<ID3D12Fence> g_pUploadFence;
extern HANDLE g_UploadFenceEvent;
extern UINT64 g_UploadFenceValue;



extern std::vector<ImageInstanceData> g_ImageInstances;




// 画像アセット管理の初期化・終了(dx12lib.cppから呼ぶ)
int  GraphicImage_Init();
void GraphicImage_End();

// 全LoadGraph/MakeScreenで共有しているSRVディスクリプタヒープを取得する
// ( graphic.cppがバッチ描画発行時にディスクリプタヒープをバインドするために使う )
ID3D12DescriptorHeap* GraphicImage_GetSrvHeap();

// MakeScreenで作成した「描画対象にできるグラフィックハンドル」の情報を取得する
// ( GrHandleがMakeScreenで作成した画面でない場合はfalseを返す。出力引数はnullptrでも可 )
bool GraphicImage_GetScreenTarget(int GrHandle, ID3D12Resource** ppResource,
	D3D12_CPU_DESCRIPTOR_HANDLE* pRtvHandle, int* pWidth, int* pHeight);
// MakeScreenの画面をレンダーターゲット状態に遷移させる(screen.cppのClearDrawScreenから呼ぶ)
void GraphicImage_TransitionScreenToRenderTarget(int GrHandle);
// MakeScreenの画面をシェーダーリソース状態に遷移させる(画像として使う直前に呼ぶ)
void GraphicImage_TransitionScreenToShaderResource(int GrHandle);


// 画像描画用のバッチに矩形を積む(image.cppから呼ぶ)
// ( 直前と同じテクスチャ・同じブレンド設定の場合は自動的に1回のDrawInstancedにまとめられる。
//   回転・拡縮・平行移動の計算はCPUでは行わず、頂点シェーダー側でインスタンス単位に行う )
void Graphic_PushImageQuad(D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, bool useAlpha, float globalAlpha,
	float x, float y, float width, float height,
	bool flipX, bool flipY, float centerX, float centerY, float exRate, float angle);
