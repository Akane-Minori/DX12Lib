#pragma once
#include "windows.h"

// ScreenFlip が呼ばれた時間を記録する( GetFPS 用。実体は clock.cpp )
void Clock_RecordScreenFlipTime(void);

// ウィンドウサイズ
extern int g_WindowWidth;
extern int g_WindowHeight;
// ウィンドウハンドル
extern HWND g_MainWindowHandle;

// ＤＸライブラリの初期化が完了しているかフラグ
extern int DxLib_InitializeFlag;
// ＤＸライブラリの初期化中か、フラグ
extern int DxLib_RunInitializeFlag;
		   
// ＤＸライブラリのウインドウ関連機能を使用しないフラグ
extern int NotWinFlag;
// 描画機能を使用しないフラグ
extern int NotDrawFlag;
// サウンド機能を使用しないフラグ
extern int NotSoundFlag;
// 入力状態取得機能を使用しないフラグ
extern int NotInputFlag;
		   
// 終了リクエストフラグ
extern int EndRequestFlag;
// 非同期読み込みフラグ
extern int ASyncLoadFlag;

