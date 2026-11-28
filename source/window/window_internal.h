#pragma once
#include <GLFW/glfw3.h>


extern GLFWwindow* g_pWindow;

// ウィンドウの作成(DX12Lib_Initから呼ぶ)
int Window_Init();
// ウィンドウの終了処理(DX12Lib_Endから呼ぶ)
void Window_End();
// ウィンドウのイベントを処理する(ProcessMessage から呼ぶ)。閉じる要求が出ていたら -1、出ていなければ 0
int Window_ProcessEvents();