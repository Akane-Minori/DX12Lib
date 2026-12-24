#pragma once

// ハンドルの種類（本家と同じ値）
// グラフィックハンドル
#define DX_HANDLETYPE_GRAPH 1
// マスクハンドル
#define DX_HANDLETYPE_GMASK 7
// フォントハンドル
#define DX_HANDLETYPE_FONT 8
// ライトハンドル
#define DX_HANDLETYPE_LIGHT 11
// シェーダーハンドル
#define DX_HANDLETYPE_SHADER 12
// 頂点バッファハンドル
#define DX_HANDLETYPE_VERTEX_BUFFER 15
// インデックスバッファハンドル
#define DX_HANDLETYPE_INDEX_BUFFER 16


// ハンドルが削除されたときに－１が設定される変数を登録する
int SetDeleteHandleFlag(int Handle, int* DeleteFlag);

// 指定のタイプのハンドルの数を取得する
int GetHandleNum(int HandleType /* DX_HANDLETYPE_GRAPH等 */);

// 指定のタイプのハンドルが最大で幾つ作成できるかを取得する
int GetMaxHandleNum(int HandleType /* DX_HANDLETYPE_GRAPH等 */);

// 指定のタイプの全ハンドルの情報をログに出力する
int DumpHandleInfo(int HandleType /* DX_HANDLETYPE_GRAPH等 */);

// ------------------------------------------------------------------------------------------------
// 非同期読み込み
// ------------------------------------------------------------------------------------------------

// ハンドルの非同期読み込みが完了しているかを取得する（0:完了 1:読み込み中 -1:ハンドルが無効）
int CheckHandleASyncLoad(int Handle);

// ハンドルの非同期読み込みの結果を取得する（読み込み中は、一つ前の結果）。ハンドルが無効なら -1
int GetHandleASyncLoadResult(int Handle);

// 非同期読み込みが完了したらハンドルを削除する。既に完了していれば、この場で削除する
int SetASyncLoadFinishDeleteFlag(int Handle);

// 非同期読み込みが完了したら呼ばれる関数を登録する。既に完了していれば、この場で呼ぶ
int SetASyncLoadFinishCallback(int Handle, void (*Callback)(int Handle, void* Data), void* Data);

// ハンドルの非同期読み込みが完了するまで待つ（メインスレッド専用）
int WaitHandleASyncLoad(int Handle);

// 全ての非同期読み込みが完了するまで待つ
int WaitHandleASyncLoadAll(void);

// 同時に動かす非同期読み込みのスレッド数の上限を設定する（1〜32）
int SetASyncLoadThreadNum(int ThreadNum);

// 行っている非同期読み込みの数を取得する
int GetASyncLoadNum(void);

