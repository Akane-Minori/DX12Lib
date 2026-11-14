#include "window.h"
#include "../system/system_internal.h"
#include "window_internal.h"
#include "input/input_internal.h"

// ハンドル管理と非同期ローダー（毎フレームの処理で使う）
#include "../system/handle/handle_internal.h"
#include "../system/handle/async_loader_internal.h"

#define GLFW_EXPOSE_NATIVE_WIN32
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <GLFW/glfw3native.h>


GLFWwindow* g_pWindow;


// ------------------------------------------------------------------------------------------------
// ウィンドウ作成
// ------------------------------------------------------------------------------------------------
int Window_Init()
{
    if (!glfwInit()) return -1;

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    g_pWindow = glfwCreateWindow(g_WindowWidth, g_WindowHeight, "DX12Lib", nullptr, nullptr);

    g_MainWindowHandle = glfwGetWin32Window(g_pWindow);

    if (!g_pWindow)
    {
        glfwTerminate();
        return -1;
    }

    Input_AttachWindow(g_pWindow);      // 入力（キー・マウス）を使えるようにする
    return 0;
}

// ------------------------------------------------------------------------------------------------
// ウィンドウ終了処理
// ------------------------------------------------------------------------------------------------
void Window_End()
{
    Input_DetachWindow();               // ウィンドウを壊す前に、入力の後始末をする
    glfwDestroyWindow(g_pWindow);
    glfwTerminate();



}

// ------------------------------------------------------------------------------------------------
// メッセージ処理
// ------------------------------------------------------------------------------------------------
int ProcessMessage(void)
{
    glfwPollEvents();

    // 終了要求（ウィンドウを閉じる）が出ていたら、-1 を返す
    if (glfwWindowShouldClose(g_pWindow))
    {
        return -1;
    }

    // 終了要求が出ていないときは、削除リクエストと、非同期読み込みの依頼を処理する
    DeleteRequestHandleDelete(0);
    AsyncLoader_ProcessMainThreadRequests();
    return 0;
}
