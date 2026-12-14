#pragma once
#include <d3d12.h>
#include <cstddef>
#include <wrl/client.h>
#include <dxgi1_4.h>





const UINT FrameCount = 2;


extern Microsoft::WRL::ComPtr<ID3D12Device> g_pDevice;
extern Microsoft::WRL::ComPtr<ID3D12CommandQueue> g_pQueue;
extern Microsoft::WRL::ComPtr<IDXGISwapChain3> g_pSwapChain;
extern Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapRTV;
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pColorBuffer[FrameCount];
extern Microsoft::WRL::ComPtr<ID3D12CommandAllocator> g_pCmdAllocator[FrameCount];
extern Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> g_pCmdList;
extern Microsoft::WRL::ComPtr<ID3D12Fence> g_pFence;
extern UINT64 g_FenceValue;
extern HANDLE g_FenceEvent;
extern UINT g_FrameIndex;

// 現在の描画先(ClearDrawScreenのたびに更新される)のサイズ
// SetDrawScreenでMakeScreenの画面を指定している場合はその画面のサイズ、
// DX_SCREEN_BACKの場合はg_WindowWidth/g_WindowHeightと同じ値になる
extern int g_CurrentTargetWidth;
extern int g_CurrentTargetHeight;

// 描画先の形式( MakeScreen の作成設定で決まる。裏画面と、MakeGraph・LoadGraph の画像は RGBA8 )
// ( ハンドルテーブルは calloc で確保するため、0 が RGBA8 になるように並べる )
enum ScreenFormat
{
	ScreenFormat_RGBA8 = 0, // R8G8B8A8_UNORM
	ScreenFormat_R8,        // R8_UNORM
	ScreenFormat_RG8,       // R8G8_UNORM
	ScreenFormat_RGBA16F,   // R16G16B16A16_FLOAT
	ScreenFormat_R16F,      // R16_FLOAT
	ScreenFormat_RG16F,     // R16G16_FLOAT
	ScreenFormat_Count
};
// 今の描画先の形式( ClearDrawScreen のたびに更新される )
extern ScreenFormat g_CurrentTargetFormat;
// 今の描画先のサンプル数( 1:マルチサンプルなし。2、4、8:マルチサンプルの画面 )。ClearDrawScreen のたびに更新される
extern int g_CurrentTargetSamples;
// サンプル数( 1、2、4、8 )を、0〜3 の番号にする( 描画設定の保存用。ほかの値は -1 )
const int GraphicSampleIndexCount = 4;
inline int Graphic_SampleIndex(int Samples)
{
	switch (Samples) { case 1: return 0; case 2: return 1; case 4: return 2; case 8: return 3; default: return -1; }
}
// 形式に対応する DXGI 形式、1ピクセルあたりのバイト数
DXGI_FORMAT Graphic_FormatToDxgi(ScreenFormat Format);
UINT Graphic_FormatBytesPerPixel(ScreenFormat Format);

// 今溜めているバッチの種類(異なる種類の描画に切り替わる瞬間にそれまでの分を発行する)
enum class BatchKind { None, Triangle, Line, Image, Poly }; // Poly：頂点ごとの UV・色を持つ三角形( DrawPolygon 系。image_polygon.cpp )
extern BatchKind g_BatchKind;
// 実際に使うブレンドの種類( パイプラインの番号。DrawSetting_GetRenderBlend が決める )
enum RenderBlend
{
	RenderBlend_None = 0,   // ブレンドしない
	RenderBlend_Alpha,      // DX_BLENDMODE_ALPHA
	RenderBlend_Add,        // DX_BLENDMODE_ADD
	RenderBlend_Sub,        // DX_BLENDMODE_SUB
	RenderBlend_Mul,        // DX_BLENDMODE_MUL
	RenderBlend_DestColor,  // DX_BLENDMODE_DESTCOLOR( 色は更新されない )
	RenderBlend_Count
};
// ブレンドの種類に対応する、出力先のブレンド設定を作る( 本家の D3D11 の表と同じ。範囲外は RenderBlend_None )
D3D12_RENDER_TARGET_BLEND_DESC Graphic_MakeBlendDesc(int Blend);
// カスタムブレンド( SetDrawCustomBlendMode )を登録し、ブレンドの種類( RenderBlend_Count + 登録番号 )を返す。同じ設定は同じ番号。
// 値が表の範囲外のとき、または登録が上限( 256 )のときは RenderBlend_Alpha を返す( 本家の DX_BLENDMODE_CUSTOM の既定値と同じ )
int Graphic_RegisterCustomBlend(int Enable, int SrcRGB, int DestRGB, int OpRGB, int SrcA, int DestA, int OpA);
// 登録済みのカスタムブレンドの数。ブレンドの種類は 0 〜 RenderBlend_Count + この数 - 1 が有効
int Graphic_GetCustomBlendCount();
extern int g_BatchBlend;
// 溜めている描画のアルファテスト( 0：なし、それ以外：( モード << 8 ) | 値 )
extern int g_BatchAlphaTest;
// アルファテストの状態を、ルート定数( 2個：モード、値 )として、ピクセルシェーダーに渡す
void Graphic_SetAlphaTestConstants(UINT RootIndex, int Key);
extern D3D12_GPU_DESCRIPTOR_HANDLE g_BatchImageSrv;
extern D3D12_GPU_DESCRIPTOR_HANDLE g_BatchBlendSrv; // 画像バッチのブレンド画像の SRV( ブレンド画像を使わないときは、g_BatchImageSrv と同じ )
extern UINT g_BatchImageVertexCount; // 画像バッチの、1枚あたりの頂点数( 通常は 6。自由変形の格子では 6 の倍数 )



// 裏画面をウィンドウに写す処理( screen_present.cpp )
int GraphicPresent_Init();
void GraphicPresent_End();
void GraphicPresent_Resize();
void GraphicPresent_Record(UINT SrcIndex, D3D12_RESOURCE_STATES SrcState);

int DirectX_Init();
void DirectX_End();



// 溜まっている描画をすべて実際にコマンドリストへ発行する
// ( ScreenFlipの先頭や、描画先を切り替える前などに呼ぶ )
void FlushCurrentBatch();
// 同じ。ただし、マスクが有効でも、マスクを使わずに出す( mask_draw.cpp が、描画先を差し替えて出すときに使う )
void Graphic_FlushBatchNoMask();

// 1フレーム分の頂点バッファの使用量を戻す( ScreenFlip の最後、GPUの完了を待ったあとに呼ぶ )
void Graphic_ResetFrameBuffers();

// フレームの通し番号( Graphic_ResetFrameBuffers のたびに 1 増える。1 から始まる )
// ( 文字のキャッシュが、「今のフレームで描いたマスを、上書きしない」ための判定に使う )
extern unsigned int g_GraphicFrameSerial;

// スクリーン座標→NDC座標変換(現在の描画先のサイズを基準にする、共通処理)
void Graphic_ScreenToNDC(float x, float y, float& ndcX, float& ndcY);


