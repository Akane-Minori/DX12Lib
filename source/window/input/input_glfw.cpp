// 入力の GLFW 側の実装（バックエンド、コールバック、WaitKey）。
// ロジックは input.cpp と input_joypad.cpp にある。ここは GLFW を呼ぶだけ。
#include "../window_internal.h"
#include "input.h"
#include "input_internal.h"
#include "../window.h"
#include "../../system/system.h"
#include "../../system/log/log.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <chrono>
#include <cstring>
#include <thread>

static GLFWwindow* g_InputWindow = nullptr;
static int         g_DikToGlfw[256];

// DirectInput のキーコード → GLFW のキー。
// GLFW のキーは「キーの物理的な位置」で決まるので、DirectInput のスキャンコード（= 位置）と同じ考え方で対応づける。
// 日本語キーボード専用のキー（￥、＾、＠、：、漢字、変換、無変換、カナ）は GLFW にないので、常に「押されていない」。
struct KeyPair { int Dik; int Glfw; };
static const KeyPair g_KeyTable[] =
{
    { KEY_INPUT_BACK, GLFW_KEY_BACKSPACE },   { KEY_INPUT_TAB, GLFW_KEY_TAB },
    { KEY_INPUT_RETURN, GLFW_KEY_ENTER },     { KEY_INPUT_ESCAPE, GLFW_KEY_ESCAPE },
    { KEY_INPUT_SPACE, GLFW_KEY_SPACE },
    { KEY_INPUT_LSHIFT, GLFW_KEY_LEFT_SHIFT },     { KEY_INPUT_RSHIFT, GLFW_KEY_RIGHT_SHIFT },
    { KEY_INPUT_LCONTROL, GLFW_KEY_LEFT_CONTROL }, { KEY_INPUT_RCONTROL, GLFW_KEY_RIGHT_CONTROL },
    { KEY_INPUT_LALT, GLFW_KEY_LEFT_ALT },         { KEY_INPUT_RALT, GLFW_KEY_RIGHT_ALT },
    { KEY_INPUT_PGUP, GLFW_KEY_PAGE_UP },     { KEY_INPUT_PGDN, GLFW_KEY_PAGE_DOWN },
    { KEY_INPUT_END, GLFW_KEY_END },          { KEY_INPUT_HOME, GLFW_KEY_HOME },
    { KEY_INPUT_LEFT, GLFW_KEY_LEFT },        { KEY_INPUT_UP, GLFW_KEY_UP },
    { KEY_INPUT_RIGHT, GLFW_KEY_RIGHT },      { KEY_INPUT_DOWN, GLFW_KEY_DOWN },
    { KEY_INPUT_INSERT, GLFW_KEY_INSERT },    { KEY_INPUT_DELETE, GLFW_KEY_DELETE },
    { KEY_INPUT_MINUS, GLFW_KEY_MINUS },      { KEY_INPUT_PERIOD, GLFW_KEY_PERIOD },
    { KEY_INPUT_SLASH, GLFW_KEY_SLASH },      { KEY_INPUT_COMMA, GLFW_KEY_COMMA },
    { KEY_INPUT_SEMICOLON, GLFW_KEY_SEMICOLON },
    { KEY_INPUT_LBRACKET, GLFW_KEY_LEFT_BRACKET },   { KEY_INPUT_RBRACKET, GLFW_KEY_RIGHT_BRACKET },
    { KEY_INPUT_BACKSLASH, GLFW_KEY_BACKSLASH },
    { KEY_INPUT_SCROLL, GLFW_KEY_SCROLL_LOCK }, { KEY_INPUT_CAPSLOCK, GLFW_KEY_CAPS_LOCK },
    { KEY_INPUT_SYSRQ, GLFW_KEY_PRINT_SCREEN }, { KEY_INPUT_PAUSE, GLFW_KEY_PAUSE },
    { KEY_INPUT_APPS, GLFW_KEY_MENU },
    { KEY_INPUT_LWIN, GLFW_KEY_LEFT_SUPER },    { KEY_INPUT_RWIN, GLFW_KEY_RIGHT_SUPER },
    { KEY_INPUT_NUMLOCK, GLFW_KEY_NUM_LOCK },
    { KEY_INPUT_NUMPAD0, GLFW_KEY_KP_0 }, { KEY_INPUT_NUMPAD1, GLFW_KEY_KP_1 }, { KEY_INPUT_NUMPAD2, GLFW_KEY_KP_2 },
    { KEY_INPUT_NUMPAD3, GLFW_KEY_KP_3 }, { KEY_INPUT_NUMPAD4, GLFW_KEY_KP_4 }, { KEY_INPUT_NUMPAD5, GLFW_KEY_KP_5 },
    { KEY_INPUT_NUMPAD6, GLFW_KEY_KP_6 }, { KEY_INPUT_NUMPAD7, GLFW_KEY_KP_7 }, { KEY_INPUT_NUMPAD8, GLFW_KEY_KP_8 },
    { KEY_INPUT_NUMPAD9, GLFW_KEY_KP_9 },
    { KEY_INPUT_MULTIPLY, GLFW_KEY_KP_MULTIPLY }, { KEY_INPUT_ADD, GLFW_KEY_KP_ADD },
    { KEY_INPUT_SUBTRACT, GLFW_KEY_KP_SUBTRACT }, { KEY_INPUT_DECIMAL, GLFW_KEY_KP_DECIMAL },
    { KEY_INPUT_DIVIDE, GLFW_KEY_KP_DIVIDE },     { KEY_INPUT_NUMPADENTER, GLFW_KEY_KP_ENTER },
    { KEY_INPUT_F1, GLFW_KEY_F1 }, { KEY_INPUT_F2, GLFW_KEY_F2 },   { KEY_INPUT_F3, GLFW_KEY_F3 },
    { KEY_INPUT_F4, GLFW_KEY_F4 }, { KEY_INPUT_F5, GLFW_KEY_F5 },   { KEY_INPUT_F6, GLFW_KEY_F6 },
    { KEY_INPUT_F7, GLFW_KEY_F7 }, { KEY_INPUT_F8, GLFW_KEY_F8 },   { KEY_INPUT_F9, GLFW_KEY_F9 },
    { KEY_INPUT_F10, GLFW_KEY_F10 }, { KEY_INPUT_F11, GLFW_KEY_F11 }, { KEY_INPUT_F12, GLFW_KEY_F12 },
    { KEY_INPUT_A, GLFW_KEY_A }, { KEY_INPUT_B, GLFW_KEY_B }, { KEY_INPUT_C, GLFW_KEY_C }, { KEY_INPUT_D, GLFW_KEY_D },
    { KEY_INPUT_E, GLFW_KEY_E }, { KEY_INPUT_F, GLFW_KEY_F }, { KEY_INPUT_G, GLFW_KEY_G }, { KEY_INPUT_H, GLFW_KEY_H },
    { KEY_INPUT_I, GLFW_KEY_I }, { KEY_INPUT_J, GLFW_KEY_J }, { KEY_INPUT_K, GLFW_KEY_K }, { KEY_INPUT_L, GLFW_KEY_L },
    { KEY_INPUT_M, GLFW_KEY_M }, { KEY_INPUT_N, GLFW_KEY_N }, { KEY_INPUT_O, GLFW_KEY_O }, { KEY_INPUT_P, GLFW_KEY_P },
    { KEY_INPUT_Q, GLFW_KEY_Q }, { KEY_INPUT_R, GLFW_KEY_R }, { KEY_INPUT_S, GLFW_KEY_S }, { KEY_INPUT_T, GLFW_KEY_T },
    { KEY_INPUT_U, GLFW_KEY_U }, { KEY_INPUT_V, GLFW_KEY_V }, { KEY_INPUT_W, GLFW_KEY_W }, { KEY_INPUT_X, GLFW_KEY_X },
    { KEY_INPUT_Y, GLFW_KEY_Y }, { KEY_INPUT_Z, GLFW_KEY_Z },
    { KEY_INPUT_0, GLFW_KEY_0 }, { KEY_INPUT_1, GLFW_KEY_1 }, { KEY_INPUT_2, GLFW_KEY_2 }, { KEY_INPUT_3, GLFW_KEY_3 },
    { KEY_INPUT_4, GLFW_KEY_4 }, { KEY_INPUT_5, GLFW_KEY_5 }, { KEY_INPUT_6, GLFW_KEY_6 }, { KEY_INPUT_7, GLFW_KEY_7 },
    { KEY_INPUT_8, GLFW_KEY_8 }, { KEY_INPUT_9, GLFW_KEY_9 },
};

// ------------------------------------------------------------------------------------------------
// バックエンド（input.cpp から呼ばれる）
// ------------------------------------------------------------------------------------------------
static int BackendGetKeyState(int Dik)
{
    if (g_InputWindow == nullptr || Dik < 0 || Dik > 255 || g_DikToGlfw[Dik] < 0) return 0;
    return glfwGetKey(g_InputWindow, g_DikToGlfw[Dik]) == GLFW_PRESS ? 1 : 0;
}

static int BackendGetMouseButtons(void)
{
    if (g_InputWindow == nullptr) return 0;
    int Result = 0;
    // GLFW のボタン 0〜7 → MOUSE_INPUT_1〜8（ビット 1<<i）
    for (int i = 0; i < 8; i++)
    {
        if (glfwGetMouseButton(g_InputWindow, i) == GLFW_PRESS) Result |= (1 << i);
    }
    return Result;
}

static void BackendGetCursorPos(int* X, int* Y)
{
    double Px = 0.0, Py = 0.0;
    if (g_InputWindow != nullptr) glfwGetCursorPos(g_InputWindow, &Px, &Py);
    // ゲーム画面の座標にする
    Window_ClientToScreenPos(Px, Py, X, Y);
}

static void BackendSetCursorPos(int X, int Y)
{
    if (g_InputWindow == nullptr) return;
    double Px = 0.0, Py = 0.0;
    Window_ScreenToClientPos(X, Y, &Px, &Py);
    glfwSetCursorPos(g_InputWindow, Px, Py);
}

static void BackendSetCursorVisible(int Visible)
{
    if (g_InputWindow != nullptr) glfwSetInputMode(g_InputWindow, GLFW_CURSOR, Visible ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_HIDDEN);
}

static int BackendIsMouseInClient(void)
{
    if (g_InputWindow == nullptr || glfwGetWindowAttrib(g_InputWindow, GLFW_FOCUSED) == 0) return 0;
    double Px, Py;
    int W, H;
    glfwGetCursorPos(g_InputWindow, &Px, &Py);
    glfwGetWindowSize(g_InputWindow, &W, &H);
    return (Px >= 0.0 && Py >= 0.0 && Px <= (double)W && Py <= (double)H) ? 1 : 0;
}

// ------------------------------------------------------------------------------------------------
// ジョイパッドの読み取り口（input_joypad.cpp から呼ばれる）
// ------------------------------------------------------------------------------------------------
static_assert(GLFW_JOYSTICK_LAST + 1 == INPUT_JOYPAD_ID_NUM, "joystick id num");

// GLFW は XInput の番号を返さないので、XInput のパッドの中で何番目かを渡す
static void BackendJoypadSetVibration(int Id, unsigned short Left, unsigned short Right)
{
    int Order = 0;
    for (int i = 0; i < Id; i++)
    {
        if (glfwJoystickPresent(i) == GLFW_FALSE) continue;
        const char* Guid = glfwGetJoystickGUID(i);
        if (Guid != nullptr && std::strncmp(Guid, "78696e707574", 12) == 0) Order++;
    }
    Input_SetXInputVibration(Order, Left, Right);
}

static int BackendJoypadIsActive(void)
{
    return (g_InputWindow != nullptr && glfwGetWindowAttrib(g_InputWindow, GLFW_FOCUSED) != 0) ? 1 : 0;
}

static int BackendJoypadIsPresent(int Id)
{
    return glfwJoystickPresent(Id) == GLFW_TRUE ? 1 : 0;
}

static const char* BackendJoypadGetGUID(int Id)
{
    return glfwGetJoystickGUID(Id);
}

static const float* BackendJoypadGetAxes(int Id, int* Count)
{
    return glfwGetJoystickAxes(Id, Count);
}

static const unsigned char* BackendJoypadGetButtons(int Id, int* Count)
{
    // ボタンの配列の後ろには、ハット 1 つにつき 4 個が足される（GLFW_JOYSTICK_HAT_BUTTONS の既定値）ので、数から引く。
    // 先にハットの数を調べる（後に呼ぶと、切断が分かったときに、ボタンの配列が解放されるかもしれない）
    int HatNum = 0;
    glfwGetJoystickHats(Id, &HatNum);

    int Num = 0;
    const unsigned char* Buttons = glfwGetJoystickButtons(Id, &Num);
    *Count = (Buttons != nullptr && Num >= HatNum * 4) ? Num - HatNum * 4 : 0;
    return Buttons;
}

static const unsigned char* BackendJoypadGetHats(int Id, int* Count)
{
    return glfwGetJoystickHats(Id, Count);
}

static unsigned int BackendJoypadGetTimeMs(void)
{
    using namespace std::chrono;
    return (unsigned int)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// 軸の種類は GLFW で分からないので、名前と GUID で装置を探して調べる
static int BackendJoypadGetAxisKinds(int Id, int* Kinds, int MaxNum)
{
    const char* Name = glfwGetJoystickName(Id);
    const char* Guid = glfwGetJoystickGUID(Id);
    return Input_FindJoypadAxisKinds(Name, Guid, Kinds, MaxNum);
}

// 接続と切断の通知（glfwPollEvents の中か、読み取り中に呼ばれる）
static void OnJoystick(int /*Id*/, int /*Event*/)
{
    Input_OnJoypadConnectionChange();
}

// ------------------------------------------------------------------------------------------------
// コールバック（glfwPollEvents を呼んだスレッド = メインスレッドで動く）
// ------------------------------------------------------------------------------------------------
static void OnMouseButton(GLFWwindow* Window, int Button, int Action, int /*Mods*/)
{
    int Dx = 0;
    switch (Button)
    {
    case GLFW_MOUSE_BUTTON_LEFT:   Dx = MOUSE_INPUT_LEFT;   break;
    case GLFW_MOUSE_BUTTON_RIGHT:  Dx = MOUSE_INPUT_RIGHT;  break;
    case GLFW_MOUSE_BUTTON_MIDDLE: Dx = MOUSE_INPUT_MIDDLE; break;
    default: return;
    }
    double Px, Py;
    glfwGetCursorPos(Window, &Px, &Py);
    int X = 0, Y = 0;
    Window_ClientToScreenPos(Px, Py, &X, &Y);
    Input_OnMouseButton(Dx, Action == GLFW_PRESS ? 1 : 0, X, Y);
}

static void OnScroll(GLFWwindow* /*Window*/, double XOffset, double YOffset)
{
    // GLFW は、1回の呼び出しで、片方の軸だけが 0 でない（0 の軸は何もしない）
    Input_OnScroll(YOffset);
    // GLFW の Windows 版は、横の向きを反転して渡す
    Input_OnHScroll(-XOffset);
}

// ------------------------------------------------------------------------------------------------
// 組み込み
// ------------------------------------------------------------------------------------------------
void Input_AttachWindow(void* GlfwWindow)
{
    LogFileFmtAdd("入力関係初期化処理");
    LogFileTabAdd();
    g_InputWindow = (GLFWwindow*)GlfwWindow;

    for (int i = 0; i < 256; i++) g_DikToGlfw[i] = -1;
    for (const KeyPair& Pair : g_KeyTable) g_DikToGlfw[Pair.Dik] = Pair.Glfw;

    InputBackend Backend;
    Backend.GetKeyState       = BackendGetKeyState;
    Backend.GetMouseButtons   = BackendGetMouseButtons;
    Backend.GetCursorPos      = BackendGetCursorPos;
    Backend.SetCursorPos      = BackendSetCursorPos;
    Backend.SetCursorVisible  = BackendSetCursorVisible;
    Backend.IsMouseInClient   = BackendIsMouseInClient;
    Input_SetBackend(&Backend);
    Input_Reset();

    glfwSetMouseButtonCallback(g_InputWindow, OnMouseButton);
    glfwSetScrollCallback(g_InputWindow, OnScroll);

    // ジョイパッド
    glfwSetJoystickCallback(OnJoystick);

    InputJoypadBackend Joypad = {};
    Joypad.IsPresent  = BackendJoypadIsPresent;
    Joypad.GetGUID    = BackendJoypadGetGUID;
    Joypad.GetAxes    = BackendJoypadGetAxes;
    Joypad.GetButtons = BackendJoypadGetButtons;
    Joypad.GetHats    = BackendJoypadGetHats;
    Joypad.GetTimeMs  = BackendJoypadGetTimeMs;
    Joypad.GetAxisKinds = BackendJoypadGetAxisKinds;
    Joypad.SetVibration = BackendJoypadSetVibration;
    Joypad.IsActive     = BackendJoypadIsActive;
    Joypad.GetAlwaysRun = Window_GetAlwaysRunFlag;
    Input_SetJoypadBackend(&Joypad);

    LogFileFmtAdd("マウスデバイスの初期化... 初期化成功");
    LogFileFmtAdd("キーボードデバイスの初期化... 初期化成功");

    // 文字入力
    InputString_Reset();
    Input_AttachCharReceiver(GlfwWindow);

    LogFileTabSub();
    LogFileFmtAdd("入力関連の初期化は正常に終了しました");
}

void Input_DetachWindow(void)
{
    LogFileFmtAdd("入力関連の終了処理... 完了");
    Input_DetachCharReceiver();
    if (g_InputWindow != nullptr)
    {
        glfwSetMouseButtonCallback(g_InputWindow, nullptr);
        glfwSetScrollCallback(g_InputWindow, nullptr);
    }
    glfwSetJoystickCallback(nullptr);
    Input_SetJoypadBackend(nullptr);
    Input_SetBackend(nullptr);
    g_InputWindow = nullptr;
}

// ------------------------------------------------------------------------------------------------
// WaitKey：まず全部のキーが離されるのを待ち、次に何かが押されるのを待つ（本家と同じ）
// ------------------------------------------------------------------------------------------------
int WaitKey(void)
{
    int BackCode = 0;

    while (ProcessMessage() == 0 && CheckHitKeyAll(DX_CHECKINPUT_ALL) != 0)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    while (ProcessMessage() == 0 && (BackCode = CheckHitKeyAll(DX_CHECKINPUT_ALL)) == 0)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return BackCode;
}






