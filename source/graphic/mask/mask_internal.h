#pragma once

// マスクの管理の初期化と終了( DirectX_Init / DirectX_End から呼ぶ )
// Init：マスクハンドルの管理テーブルを作る。成功で 0、初期化済みか失敗で -1
// End ：マスク画面と、全てのマスクハンドルを削除して、管理テーブルを閉じる
int GraphicMask_Init();
void GraphicMask_End();

// 確認用：マスク画面のバッファを読む。マスク画面が無ければ NULL
//   Pitch、SizeX、SizeY には、1 行のバイト数と、マスク画面の大きさが入る( 不要なら NULL )
const unsigned char* GraphicMask_GetBuffer(int* Pitch, int* SizeX, int* SizeY);

// ------------------------------------------------------------------------------------------------
// 描画への効果
// ------------------------------------------------------------------------------------------------
// mask.cpp が状態を持ち、mask_draw.cpp が、描画の前後でコピーと合成をする( 本家の MASK_BEGIN / MASK_END に当たる )
#include <d3d12.h>

// マスクが有効か( マスク画面があり、使う設定のとき )
bool GraphicMask_IsValid();

// 合成に使うマスクの状態。マスクが有効なときだけ、取得できる
struct GraphicMaskDrawInfo
{
	// マスク画面のバッファ( 1 画素 1 バイト )
	const unsigned char* Buffer;
	// 1 行のバイト数
	int Pitch;
	// マスク画面の大きさ
	int SizeX, SizeY;
	// 反転効果( 0 でない：マスク値が 255 の画素だけ描く )
	int Reverse;
	// マスクの値の代わりに使うグラフィック( 画面 )。0：使わない
	int GraphHandle;
	// GraphHandle の、使うチャンネル( DX_MASKGRAPH_CH_ )
	int GraphChannel;
};
bool GraphicMask_GetDrawInfo(GraphicMaskDrawInfo* pInfo);

// マスク画像( GPU 側 )へ、まだ転送していない範囲を取り出す( 取り出すと、無くなる )。無ければ false
bool GraphicMask_TakeDirtyRect(RECT* pRect);
// 全体を、未転送にする( マスク画像を作り直したとき )
void GraphicMask_MarkAllDirty();

// 文字などを、マスク画面のバッファへ直接書くための口( DrawStringMask 系が使う )
//   Begin：溜まっている描画を、今のマスクで出し切ってから、書き込み用のバッファを返す。マスク画面が無ければ NULL
//   End  ：書いた範囲( 左上を含み、右下を含まない )を、マスク画像( GPU 側 )へ転送する印にする
unsigned char* GraphicMask_BeginDirectWrite(int* Pitch, int* SizeX, int* SizeY);
void GraphicMask_EndDirectWrite(int Left, int Top, int Right, int Bottom);

// ---- mask_draw.cpp ----
// 溜まっている描画を、マスクを使って出す( FlushCurrentBatch が、マスクが有効なときに呼ぶ )
//   マスクを効かせられない描画先( マルチサンプルの画面など )のときは、マスクなしで出す
void GraphicMaskDraw_FlushBatch();
// GPU の完了を待ったあとに呼ぶ( 転送用の一時リソースを捨てる )
void GraphicMaskDraw_ResetFrame();
// このフレームで、マスクを使った描画を出したか( 出していたら、GPU の完了を待たないと、マスク用の領域を使い直せない )
bool GraphicMaskDraw_IsUsedInFrame();
// 終了( GPU 側のリソースを全て解放する )
void GraphicMaskDraw_End();



