#include "input.h"
#include "input_internal.h"

#include <cstring>

// ------------------------------------------------------------------------------------------------
// 状態（すべてメインスレッドで使う。GLFW のコールバックも glfwPollEvents を呼んだスレッドで動く）
// ------------------------------------------------------------------------------------------------
#define MOUSEINPUT_LOG_NUM 64

struct MouseLogData
{
    int Button;
    int ClickX;
    int ClickY;
    int LogType;
    int IsDummy;
};

static InputBackend g_Backend;
static int          g_HasBackend = 0;

static MouseLogData g_MouseLog[MOUSEINPUT_LOG_NUM];
static int          g_MouseLogNum = 0;
static MouseLogData g_MouseLogPrev[3];          // 左・右・中の直近のログ
static int          g_MouseLogPrevEnable[3];
static double       g_WheelAccum = 0.0;
static int          g_MouseDispFlag = 1;

void Input_SetBackend(const InputBackend* Backend)
{
    if (Backend == nullptr)
    {
        std::memset(&g_Backend, 0, sizeof(g_Backend));
        g_HasBackend = 0;
        return;
    }
    g_Backend = *Backend;
    g_HasBackend = 1;
}

void Input_Reset(void)
{
    g_MouseLogNum = 0;
    std::memset(g_MouseLog, 0, sizeof(g_MouseLog));
    std::memset(g_MouseLogPrev, 0, sizeof(g_MouseLogPrev));
    std::memset(g_MouseLogPrevEnable, 0, sizeof(g_MouseLogPrevEnable));
    g_WheelAccum = 0.0;
    g_MouseDispFlag = 1;
}

// ------------------------------------------------------------------------------------------------
// キーボード
// ------------------------------------------------------------------------------------------------
int CheckHitKey(int KeyCode)
{
    if (KeyCode < 0 || KeyCode > 255) return 0;
    if (!g_HasBackend || g_Backend.GetKeyState == nullptr) return 0;
    return g_Backend.GetKeyState(KeyCode) != 0 ? 1 : 0;
}

int CheckHitKeyAll(int CheckType)
{
    if (!g_HasBackend) return 0;

    // キーボード（漢字・CapsLock・カナは、本家と同じく調べない）
    if ((CheckType & DX_CHECKINPUT_KEY) && g_Backend.GetKeyState != nullptr)
    {
        for (int i = 0; i < 256; i++)
        {
            if (i == KEY_INPUT_KANJI || i == KEY_INPUT_CAPSLOCK || i == KEY_INPUT_KANA) continue;
            if (g_Backend.GetKeyState(i) != 0) return i;
        }
    }

    // ジョイパッドは未対応

    // マウスボタン（ウィンドウがアクティブで、カーソルがウィンドウ内のときだけ）
    if ((CheckType & DX_CHECKINPUT_MOUSE) && g_Backend.GetMouseButtons != nullptr)
    {
        const int InClient = (g_Backend.IsMouseInClient == nullptr) ? 1 : g_Backend.IsMouseInClient();
        if (InClient != 0 && g_Backend.GetMouseButtons() != 0) return -1;
    }
    return 0;
}

int GetHitKeyStateAll(char* KeyStateArray)
{
    if (KeyStateArray == nullptr) return -1;
    for (int i = 0; i < 256; i++)
    {
        KeyStateArray[i] = (char)CheckHitKey(i);
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// マウス
// ------------------------------------------------------------------------------------------------
int GetMousePoint(int* XBuf, int* YBuf)
{
    int X = 0, Y = 0;
    if (g_HasBackend && g_Backend.GetCursorPos != nullptr) g_Backend.GetCursorPos(&X, &Y);
    if (XBuf != nullptr) *XBuf = X;
    if (YBuf != nullptr) *YBuf = Y;
    return 0;
}

int SetMousePoint(int PointX, int PointY)
{
    if (g_HasBackend && g_Backend.SetCursorPos != nullptr) g_Backend.SetCursorPos(PointX, PointY);
    return 0;
}

int GetMouseInput(void)
{
    if (!g_HasBackend || g_Backend.GetMouseButtons == nullptr) return 0;
    return g_Backend.GetMouseButtons();
}

int SetMouseDispFlag(int DispFlag)
{
    if (DispFlag != -1) g_MouseDispFlag = (DispFlag != 0) ? 1 : 0;
    if (g_HasBackend && g_Backend.SetCursorVisible != nullptr) g_Backend.SetCursorVisible(g_MouseDispFlag);
    return 0;
}

int GetMouseWheelRotVol(int CounterReset)
{
    const int Vol = (int)g_WheelAccum;      // 0 に向かって切り捨て（本家の整数除算と同じ）
    if (CounterReset) g_WheelAccum -= Vol;
    return Vol;
}

void Input_OnScroll(double YOffset)
{
    g_WheelAccum += YOffset;
}

// ------------------------------------------------------------------------------------------------
// マウスの履歴（本家 StockMouseInputLogData2 の移植。IsDummy 引数は、呼び出し元がないので省いた）
// ------------------------------------------------------------------------------------------------
static int ButtonToIndex(int Button)
{
    switch (Button)
    {
    case MOUSE_INPUT_LEFT:   return 0;
    case MOUSE_INPUT_RIGHT:  return 1;
    case MOUSE_INPUT_MIDDLE: return 2;
    }
    return -1;
}

static void StockMouseLog(int Button, int ClickX, int ClickY, int LogType)
{
    const int Index = ButtonToIndex(Button);
    if (Index < 0) return;                                  // 左・右・中以外は履歴に入れない
    if (g_MouseLogNum >= MOUSEINPUT_LOG_NUM) return;        // 満杯なら捨てる

    // 同じボタン・同じ種類の最新のログがダミーだったら、直近情報だけ更新して終わる
    // （本家はここで、ログ数を増やさずに書き込んでいる。同じ動作にしてある）
    for (int i = g_MouseLogNum - 1; i >= 0; i--)
    {
        if (g_MouseLog[i].Button != Button || g_MouseLog[i].LogType != LogType) continue;
        if (g_MouseLog[i].IsDummy)
        {
            MouseLogData* M = &g_MouseLog[g_MouseLogNum];
            M->ClickX = ClickX; M->ClickY = ClickY; M->Button = Button; M->LogType = LogType; M->IsDummy = 0;
            g_MouseLogPrevEnable[Index] = 1;
            g_MouseLogPrev[Index] = *M;
            return;
        }
        break;
    }

    // 同じボタンで同じ種類が続いたら、対の操作がウィンドウ外で行われたとみなし、ダミーを1件はさむ
    if (g_MouseLogPrevEnable[Index] && g_MouseLogPrev[Index].LogType == LogType)
    {
        MouseLogData* M = &g_MouseLog[g_MouseLogNum];
        M->ClickX = -100; M->ClickY = -100; M->Button = Button;
        M->LogType = (LogType == MOUSE_INPUT_LOG_DOWN) ? MOUSE_INPUT_LOG_UP : MOUSE_INPUT_LOG_DOWN;
        M->IsDummy = 1;
        g_MouseLogPrevEnable[Index] = 1;
        g_MouseLogPrev[Index] = *M;
        g_MouseLogNum++;
        if (g_MouseLogNum >= MOUSEINPUT_LOG_NUM) return;
    }

    MouseLogData* M = &g_MouseLog[g_MouseLogNum];
    M->ClickX = ClickX; M->ClickY = ClickY; M->Button = Button; M->LogType = LogType; M->IsDummy = 0;
    g_MouseLogNum++;
    g_MouseLogPrevEnable[Index] = 1;
    g_MouseLogPrev[Index] = *M;
}

void Input_OnMouseButton(int Button, int IsDown, int X, int Y)
{
    StockMouseLog(Button, X, Y, IsDown ? MOUSE_INPUT_LOG_DOWN : MOUSE_INPUT_LOG_UP);
}

int GetMouseInputLog2(int* Button, int* ClickX, int* ClickY, int* LogType, int LogDelete)
{
    // 補助処理：現在のボタン状態と直近のログを比べて、取りこぼした押下・離しを補う
    {
        static const int ButtonTable[3] = { MOUSE_INPUT_LEFT, MOUSE_INPUT_RIGHT, MOUSE_INPUT_MIDDLE };
        const int NowInput = GetMouseInput();
        for (int i = 0; i < 3; i++)
        {
            if (g_MouseLogPrevEnable[i] && g_MouseLogPrev[i].LogType == MOUSE_INPUT_LOG_DOWN && (NowInput & ButtonTable[i]) == 0)
            {
                int mx, my;
                GetMousePoint(&mx, &my);
                StockMouseLog(ButtonTable[i], mx, my, MOUSE_INPUT_LOG_UP);
            }
            if ((!g_MouseLogPrevEnable[i] || g_MouseLogPrev[i].LogType == MOUSE_INPUT_LOG_UP) && (NowInput & ButtonTable[i]) != 0)
            {
                int mx, my;
                GetMousePoint(&mx, &my);
                StockMouseLog(ButtonTable[i], mx, my, MOUSE_INPUT_LOG_DOWN);
            }
        }
    }

    if (g_MouseLogNum == 0) return -1;

    const MouseLogData* M = &g_MouseLog[0];
    if (Button  != nullptr) *Button  = M->Button;
    if (ClickX  != nullptr) *ClickX  = M->ClickX;
    if (ClickY  != nullptr) *ClickY  = M->ClickY;
    if (LogType != nullptr) *LogType = M->LogType;

    if (LogDelete)
    {
        g_MouseLogNum--;
        if (g_MouseLogNum > 0) std::memmove(g_MouseLog, &g_MouseLog[1], sizeof(MouseLogData) * g_MouseLogNum);
    }
    return 0;
}
