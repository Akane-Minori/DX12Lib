#pragma once
#include "windows.h"

// ScreenFlip が呼ばれた時間を記録する( GetFPS 用。実体は clock.cpp )
void Clock_RecordScreenFlipTime(void);

// ウィンドウサイズ
extern int g_WindowWidth;
extern int g_WindowHeight;
// ウィンドウハンドル
extern HWND g_MainWindowHandle;

extern int DxLib_InitializeFlag;			// ＤＸライブラリの初期化が完了しているかフラグ
extern int DxLib_RunInitializeFlag;			// ＤＸライブラリの初期化中か、フラグ
		   
extern int NotWinFlag;						// ＤＸライブラリのウインドウ関連機能を使用しないフラグ
extern int NotDrawFlag;						// 描画機能を使用しないフラグ
extern int NotSoundFlag;					// サウンド機能を使用しないフラグ
extern int NotInputFlag;					// 入力状態取得機能を使用しないフラグ
		   
extern int EndRequestFlag;					// 終了リクエストフラグ
extern int ASyncLoadFlag;					// 非同期読み込みフラグ
