#pragma once


// ハンドルが削除されたときに－１が設定される変数を登録する
int SetDeleteHandleFlag(int Handle, int* DeleteFlag);

// 指定のタイプのハンドルの数を取得する
int GetHandleNum(int HandleType /* DX_HANDLETYPE_GRAPH等 */);

// 指定のタイプのハンドルが最大で幾つ作成できるかを取得する
int GetMaxHandleNum(int HandleType /* DX_HANDLETYPE_GRAPH等 */);

// 指定のタイプの全ハンドルの情報をログに出力する
int DumpHandleInfo(int HandleType /* DX_HANDLETYPE_GRAPH等 */);