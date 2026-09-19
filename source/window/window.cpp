#include "window.h"
#include "../system/system_internal.h"
#include "window_internal.h"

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
    return 0;
}

// ------------------------------------------------------------------------------------------------
// ウィンドウ終了処理
// ------------------------------------------------------------------------------------------------
void Window_End()
{
    glfwDestroyWindow(g_pWindow);
    glfwTerminate();



}

// ------------------------------------------------------------------------------------------------
// メッセージ処理
// ------------------------------------------------------------------------------------------------
int ProcessMessage(void)
{
    glfwPollEvents();
    return glfwWindowShouldClose(g_pWindow) ? -1 : 0;
}
