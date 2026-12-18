#pragma once
#include <wrl/client.h>
#include <d3d12.h>
#include <vector>
#include "../graphic_internal.h"

extern int g_DrawScreen;
extern int g_UseSetDrawScreenSettingReset;

// コマンドリストが記録中(Reset済み・Close前)かどうか
extern bool g_CmdListOpen;
// 裏画面(スワップチェインの現在のバッファ)の今のリソース状態
extern D3D12_RESOURCE_STATES g_BackBufferState;

// MakeScreen用のRTVディスクリプタヒープ(同時に作成できる画面数の上限も仮で決め打ち)
extern const UINT MaxScreenCount;
extern Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapScreenRTV;
extern UINT g_ScreenRtvDescriptorSize;
// 要素数は MaxScreenCount
extern bool g_ScreenRtvUsed[];

// 現在の描画先の1ピクセルを読み戻す( GetPixel 用。GPUの完了を待つ )。成功なら true。rgba は R,G,B,A の順
bool Screen_ReadPixel(int x, int y, unsigned char rgba[4]);

// 画面( DX_SCREEN_BACK か MakeScreen の画面 )の矩形を読み戻す。rgba は R,G,B,A の順。成功なら true
bool Screen_ReadRect(int Screen, int x1, int y1, int x2, int y2, std::vector<unsigned char>& rgba);

// MakeScreen の画面の矩形を、色( 0〜255 )で塗る( ブレンドなし )。成功なら true
bool Screen_FillRect(int GrHandle, int x, int y, int Width, int Height, int Red, int Green, int Blue, int Alpha);

// 描画可能領域( SetDrawArea )を反映した、シザー矩形を作る( Width、Height は描画先の大きさ )
D3D12_RECT Screen_MakeScissorRect(int Width, int Height);
// 今の描画可能領域を、記録中のコマンドリストに反映する( 記録中でなければ、何もしない )
void Screen_ApplyScissor();

// 記録中の描画をGPUに実行させて、完了を待つ( 描画の途中でも、そのまま描画を続けられる )
void Screen_SyncGpu();

// GPU が実行中の前のフレームがあれば、その完了を待つ( 画像の削除、スワップチェーンの作り直し、終了の前に呼ぶ )
void Screen_WaitPendingFrame();

// マルチサンプルの画面を、通常のテクスチャへ変換( Resolve )する( 変換が必要なときだけ。そうでない画面なら、何もしない )
// ( 画像として使う前、GetPixel、コピーの前に呼ぶ。コマンドリストが閉じていれば、開く )
void Screen_ResolveIfNeeded(int GrHandle);

// 形式とサンプル数を指定して、描画対象にできるグラフィックハンドルを作る( MakeScreen の内部版。作成設定は読まない )
int Screen_MakeWithFormat(int SizeX, int SizeY, int UseAlphaChannel, ScreenFormat Format, int Samples);

// コマンドリストを使う作業( フィルターなど )の、前後の処理
// Screen_BeginCommands：記録中でなければ開く。戻り値は「呼ぶ前から記録中だったか」( Screen_EndCommands に渡す )
// Screen_EndCommands ：呼ぶ前から記録中でなかった場合だけ、実行して GPU の完了を待つ
bool Screen_BeginCommands();
void Screen_EndCommands(bool WasOpen);
// 実際の描画先( ClearDrawScreen で設定したもの )を、記録中のコマンドリストに設定し直す( 別の画面に描いたあとに呼ぶ )
void Screen_RestoreBoundTarget();

// マスク用：実際の描画先の情報
//   pResource：描画先のテクスチャ( 描画中は RENDER_TARGET の状態 )、Rtv：その RTV。マルチサンプルの画面や、描画先として使えない状態のときは、取得できない( false )
struct ScreenBoundTargetInfo
{
	ID3D12Resource* pResource;
	D3D12_CPU_DESCRIPTOR_HANDLE Rtv;
	ScreenFormat Format;
	int Width;
	int Height;
};
bool Screen_GetBoundTargetInfo(ScreenBoundTargetInfo* pInfo);
// マスク用：実際の描画先の RTV を、別のものに差し替える( Screen_RestoreBoundTarget と Screen_BindTargetWithDepth が、差し替えたものを使う )。nullptr で元に戻す
void Screen_SetTargetOverride(const D3D12_CPU_DESCRIPTOR_HANDLE* pRtv);
// いまの描画先( SetDrawScreen で指定した画面 )を、実際の描画先として設定する( クリアはしない )。無効な描画先なら -1
int Screen_BindDrawTarget(D3D12_CPU_DESCRIPTOR_HANDLE* pRtv);

// Zバッファの形式番号( 0：16ビット、1：24ビット、2：32ビット )。ビット数が 24、32 以外( 16、0、ほかの値 )なら 0( 本家と同じ )
int Screen_ZFormatIndex(int BitDepth);
// 形式番号から、DXGI の形式( 0：D16_UNORM、1：D24_UNORM_S8_UINT、2：D32_FLOAT )
DXGI_FORMAT Screen_DepthFormatOf(int FormatIndex);

// SetDrawZBuffer で指定した画像( 既定は DX_SCREEN_BACK )。描画先ごとに、どのZバッファを使うかを決めるのに使う
extern int g_TargetZBuffer;
// SetZBufferBitDepth で指定した、裏画面のZバッファのビット深度( 0：指定なし。16 として使う )
extern int g_MainZBufferBitDepth;

// Zバッファの持ち主( DX_SCREEN_BACK か、専用のZバッファを持つ MakeScreen の画面 )の DSV を取得する。成功なら true
// Create が true なら、まだ無いときに作る。false なら、作ってあるときだけ取得する( 無ければ false )
bool Screen_GetDepthDSV(int Screen, bool Create, D3D12_CPU_DESCRIPTOR_HANDLE* pDsv);
// 描画先( Screen )が使うZバッファをクリアする( リバースZなら 0.0、そうでなければ 1.0 )。記録中のコマンドリストに積む
// 使うZバッファは、本家の規則で決まる( SetDrawZBuffer の指定、描画先の専用のもの、裏画面のもの )。無ければ何もせず 0
// Create が false なら、作ってあるときだけクリアする( 作ってなければ何もせず 0 )。作れなかったら -1
int Screen_ClearDepth(int Screen, bool Create);
// 実際の描画先に、使うZバッファも一緒に束ねる( Zバッファが無ければ、作ってクリアする )。成功なら true( 使うZバッファが無いときは false )
// 束ねたあとは、描く前に PSO の深度の設定が、これと合っている必要がある( 形式は Screen_GetBoundDepthFormat )。描き終わったら、Screen_RestoreBoundTarget で、深度なしに戻す
bool Screen_BindTargetWithDepth();
// 今束ねているZバッファの形式番号( Screen_BindTargetWithDepth が true を返した直後だけ有効 )
int Screen_GetBoundDepthFormat();
// 画面の専用のZバッファを捨てる( GPU の完了を待ってから。次に使うときに、作り直される )
void Screen_ReleaseDepth(int GrHandle);




