// 文字入力の Windows の受け口。GLFW の文字の通知は制御コードが届かないので、
// ウィンドウプロシージャを差し込んで、本家と同じく WM_CHAR と WM_KEYDOWN を受ける。
// メッセージは、そのまま GLFW に渡す。
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "input.h"
#include "input_internal.h"

#define GLFW_EXPOSE_NATIVE_WIN32
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <chrono>

#define CHAR_CANCEL_TIME    (40)            // 同じ文字を二重に受けないための時間（ミリ秒）

struct CtrlKeyPair { int VirtualKey; int CtrlCode; };
static const CtrlKeyPair g_CtrlKeyTable[] =
{
    { VK_DELETE, CTRL_CODE_DEL },
    { VK_LEFT, CTRL_CODE_LEFT },        { VK_RIGHT, CTRL_CODE_RIGHT },
    { VK_UP, CTRL_CODE_UP },            { VK_DOWN, CTRL_CODE_DOWN },
    { VK_HOME, CTRL_CODE_HOME },        { VK_END, CTRL_CODE_END },
    { VK_PRIOR, CTRL_CODE_PAGE_UP },    { VK_NEXT, CTRL_CODE_PAGE_DOWN },
};

static HWND g_ReceiverWindow = nullptr;
static WNDPROC g_PrevWindowProc = nullptr;

// 直前に受けた文字と時刻（WM_CHAR と WM_KEYDOWN で共通）
static long long g_PrevCharTime = 0;
static WPARAM g_PrevCharParam = 0;

static long long GetTimeMs(void)
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

static void OnChar(WPARAM Param)
{
    const long long Time = GetTimeMs();
    if (Time - g_PrevCharTime < CHAR_CANCEL_TIME && g_PrevCharParam == Param) return;
    g_PrevCharTime = Time;
    g_PrevCharParam = Param;

    if (Param == 10)
    {
        InputString_StockUTF16(CTRL_CODE_CR);
    }
    else if (Param >= 0x20 ||
             Param == CTRL_CODE_BS || Param == CTRL_CODE_TAB || Param == CTRL_CODE_CR ||
             Param == CTRL_CODE_DEL || Param == CTRL_CODE_ESC || Param == CTRL_CODE_COPY ||
             Param == CTRL_CODE_PASTE || Param == CTRL_CODE_CUT || Param == CTRL_CODE_ALL)
    {
        InputString_StockUTF16((unsigned short)Param);
    }
}

static void OnKeyDown(WPARAM VirtualKey)
{
    if (InputString_IsFull()) return;

    for (const CtrlKeyPair& Pair : g_CtrlKeyTable)
    {
        if ((WPARAM)Pair.VirtualKey != VirtualKey) continue;

        // 本家と同じく、こちらはちょうど 40 ミリ秒でも捨てる
        const long long Time = GetTimeMs();
        if (Time - g_PrevCharTime > CHAR_CANCEL_TIME || g_PrevCharParam != (WPARAM)Pair.CtrlCode)
        {
            g_PrevCharTime = Time;
            g_PrevCharParam = (WPARAM)Pair.CtrlCode;
            InputString_StockUTF16((unsigned short)Pair.CtrlCode);
        }
        return;
    }
}

static LRESULT CALLBACK CharReceiverProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_CHAR) OnChar(wParam);
    else if (Message == WM_KEYDOWN) OnKeyDown(wParam);

    return CallWindowProcW(g_PrevWindowProc, Window, Message, wParam, lParam);
}

void Input_AttachCharReceiver(void* GlfwWindow)
{
    Input_DetachCharReceiver();
    if (GlfwWindow == nullptr) return;

    g_ReceiverWindow = glfwGetWin32Window((GLFWwindow*)GlfwWindow);
    if (g_ReceiverWindow == nullptr) return;

    g_PrevCharTime = 0;
    g_PrevCharParam = 0;
    g_PrevWindowProc = (WNDPROC)SetWindowLongPtrW(g_ReceiverWindow, GWLP_WNDPROC, (LONG_PTR)CharReceiverProc);
    if (g_PrevWindowProc == nullptr) g_ReceiverWindow = nullptr;
}

void Input_DetachCharReceiver(void)
{
    if (g_ReceiverWindow == nullptr) return;

    SetWindowLongPtrW(g_ReceiverWindow, GWLP_WNDPROC, (LONG_PTR)g_PrevWindowProc);
    g_ReceiverWindow = nullptr;
    g_PrevWindowProc = nullptr;
}
