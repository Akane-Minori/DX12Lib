#pragma once
#include <GLFW/glfw3.h>


extern GLFWwindow* g_pWindow;

// ウィンドウの作成(DX12Lib_Initから呼ぶ)
int Window_Init();
// ウィンドウの終了処理(DX12Lib_Endから呼ぶ)
void Window_End();
// ウィンドウのイベントを処理する(ProcessMessage から呼ぶ)。閉じる要求が出ていたら -1、出ていなければ 0
int Window_ProcessEvents();
// 非アクティブで、処理を止める状態か( SetAlwaysRunFlag が FALSE のとき )
int Window_IsStopRequired(void);
// 再描画が必要になったか( 本家の WM_PAINT。取り出すと、通知は消える )
int Window_TakePaintRequest(void);
// SetAlwaysRunFlag の値
int Window_GetAlwaysRunFlag(void);
// メインウィンドウが最小化されているか
int Window_IsMinimized(void);
// アプリがアクティブか( 本家の ActiveFlag。前面のウィンドウがこのアプリのもので、メインウィンドウが最小化されていない。ウィンドウが無ければ TRUE )
int Window_GetActiveFlag(void);
// ウィンドウのイベントを待つ( 止まっている間に使う )
void Window_WaitEvents(void);
// クライアント領域の大きさ( ウィンドウが無ければ 0 )
void Window_GetClientSize(int* Width, int* Height);
// クライアント領域の中で、ゲーム画面を写す矩形
void Window_GetDrawDestRect(int* X, int* Y, int* Width, int* Height);
// 写すときに、最近点で拡大するか( TRUE:する )
int Window_GetUseNearestScaling(void);
// クライアント座標と、ゲーム画面の座標の変換
void Window_ClientToScreenPos(double ClientX, double ClientY, int* ScreenX, int* ScreenY);
void Window_ScreenToClientPos(int ScreenX, int ScreenY, double* ClientX, double* ClientY);

// ウインドウ関係の設定を読む( テスト用 )
// SetUseDisplayIndex で設定したディスプレイの番号( 設定していなければ -1 )
int Window_GetUseDisplayIndex(void);
// SetGraphMode で画面の大きさが変わったとき：ウインドウと裏画面を新しい大きさにする
void Window_ApplyGraphMode(void);
// SetChangeScreenModeGraphicsSystemResetFlag の設定( TRUE:リセットする )
int Window_GetChangeScreenModeResetFlag(void);
// SetWindowSizeExtendRate の値( ゲーム画面に対するウインドウの大きさの比率 )
void Window_GetExtendRate(double* ExRateX, double* ExRateY);


