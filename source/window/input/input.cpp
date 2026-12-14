#include "input.h"
#include "input_internal.h"

#include <climits>
#include <cmath>
#include <cstring>

// ------------------------------------------------------------------------------------------------
// 状態（すべてメインスレッドで使う。GLFW のコールバックも glfwPollEvents を呼んだスレッドで動く）
// ------------------------------------------------------------------------------------------------
#define MOUSEINPUT_LOG_NUM 64
#define MOUSE_WHEEL_UNIT   120      // 1ノッチの量（Windows の WHEEL_DELTA と同じ）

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
static MouseLogData g_MouseDownLog[MOUSEINPUT_LOG_NUM];     // GetMouseInputLog 用（押した情報だけ）
static int          g_MouseDownLogNum = 0;
static int          g_WheelZ = 0;               // 垂直ホイールの移動量
static int          g_WheelHZ = 0;              // 水平ホイールの移動量
static int          g_MouseDispFlag = 1;
static int          g_MouseDispIgnoreMenuFlag = 0;          // 本家と同じく、初期化し直しても残す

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

// マウスの履歴とホイールの移動量を空にする（表示フラグは触らない）
static void ClearMouseHistory(void)
{
    g_MouseLogNum = 0;
    std::memset(g_MouseLog, 0, sizeof(g_MouseLog));
    std::memset(g_MouseLogPrev, 0, sizeof(g_MouseLogPrev));
    std::memset(g_MouseLogPrevEnable, 0, sizeof(g_MouseLogPrevEnable));
    g_MouseDownLogNum = 0;
    std::memset(g_MouseDownLog, 0, sizeof(g_MouseDownLog));
    g_WheelZ = 0;
    g_WheelHZ = 0;
}

// ------------------------------------------------------------------------------------------------
// タッチの履歴( 本家の AddTouchInputData )
// ------------------------------------------------------------------------------------------------
namespace
{
    const int TOUCH_LOG_NUM = 120;

    // 古いものから順に持つ輪。満杯なら、一番古いものを捨てる
    template <typename T>
    struct TouchRing
    {
        T Data[TOUCH_LOG_NUM];
        int Num;
        int Start;
    };

    template <typename T>
    void TouchRing_Clear(TouchRing<T>* Ring)
    {
        Ring->Num = 0;
        Ring->Start = 0;
    }

    template <typename T>
    void TouchRing_Add(TouchRing<T>* Ring, const T& Value)
    {
        if (Ring->Num == TOUCH_LOG_NUM)
        {
            Ring->Data[Ring->Start] = Value;
            Ring->Start = (Ring->Start + 1) % TOUCH_LOG_NUM;
            return;
        }
        Ring->Data[(Ring->Start + Ring->Num) % TOUCH_LOG_NUM] = Value;
        Ring->Num++;
    }

    template <typename T>
    int TouchRing_Get(TouchRing<T>* Ring, T* Out, int GetNum, int PeekFlag)
    {
        if (Ring->Num < GetNum) GetNum = Ring->Num;
        if (GetNum <= 0 || Out == nullptr) return 0;
        for (int i = 0; i < GetNum; i++) Out[i] = Ring->Data[(Ring->Start + i) % TOUCH_LOG_NUM];
        if (!PeekFlag)
        {
            Ring->Num -= GetNum;
            Ring->Start = (Ring->Start + GetNum) % TOUCH_LOG_NUM;
        }
        return GetNum;
    }

    // 無ければ、全て 0
    template <typename T>
    T TouchRing_GetOne(TouchRing<T>* Ring, int PeekFlag)
    {
        T value = {};
        TouchRing_Get(Ring, &value, 1, PeekFlag);
        return value;
    }

    TouchRing<TOUCHINPUTDATA> g_TouchLog;
    TouchRing<TOUCHINPUTPOINT> g_TouchDownLog;
    TouchRing<TOUCHINPUTPOINT> g_TouchUpLog;
    TOUCHINPUTDATA g_TouchNow;

    bool HasTouchID(const TOUCHINPUTDATA& Data, unsigned long ID)
    {
        for (int i = 0; i < Data.PointNum; i++)
            if (Data.Point[i].ID == ID) return true;
        return false;
    }
}

void Input_AddTouchData(const TOUCHINPUTDATA& Data)
{
    // 本家と同じく、履歴が空のときは、すべての点を「触れ始めた」とし、「離した」は調べない
    const bool hasLog = g_TouchLog.Num != 0;
    for (int i = 0; i < Data.PointNum; i++)
        if (!hasLog || !HasTouchID(g_TouchNow, Data.Point[i].ID)) TouchRing_Add(&g_TouchDownLog, Data.Point[i]);
    if (hasLog)
        for (int i = 0; i < g_TouchNow.PointNum; i++)
            if (!HasTouchID(Data, g_TouchNow.Point[i].ID)) TouchRing_Add(&g_TouchUpLog, g_TouchNow.Point[i]);
    TouchRing_Add(&g_TouchLog, Data);
    g_TouchNow = Data;
}

int GetTouchInputLogNum(void) { return g_TouchLog.Num; }
int ClearTouchInputLog(void) { TouchRing_Clear(&g_TouchLog); return 0; }
TOUCHINPUTDATA GetTouchInputLogOne(int PeekFlag) { return TouchRing_GetOne(&g_TouchLog, PeekFlag); }
int GetTouchInputLog(TOUCHINPUTDATA* TouchData, int GetNum, int PeekFlag) { return TouchRing_Get(&g_TouchLog, TouchData, GetNum, PeekFlag); }
int GetTouchInputDownLogNum(void) { return g_TouchDownLog.Num; }
int ClearTouchInputDownLog(void) { TouchRing_Clear(&g_TouchDownLog); return 0; }
TOUCHINPUTPOINT GetTouchInputDownLogOne(int PeekFlag) { return TouchRing_GetOne(&g_TouchDownLog, PeekFlag); }
int GetTouchInputDownLog(TOUCHINPUTPOINT* PointData, int GetNum, int PeekFlag) { return TouchRing_Get(&g_TouchDownLog, PointData, GetNum, PeekFlag); }
int GetTouchInputUpLogNum(void) { return g_TouchUpLog.Num; }
int ClearTouchInputUpLog(void) { TouchRing_Clear(&g_TouchUpLog); return 0; }
TOUCHINPUTPOINT GetTouchInputUpLogOne(int PeekFlag) { return TouchRing_GetOne(&g_TouchUpLog, PeekFlag); }
int GetTouchInputUpLog(TOUCHINPUTPOINT* PointData, int GetNum, int PeekFlag) { return TouchRing_Get(&g_TouchUpLog, PointData, GetNum, PeekFlag); }

void Input_Reset(void)
{
    ClearMouseHistory();
    TouchRing_Clear(&g_TouchLog);
    TouchRing_Clear(&g_TouchDownLog);
    TouchRing_Clear(&g_TouchUpLog);
    g_TouchNow = TOUCHINPUTDATA();
    g_MouseDispFlag = 1;
}

// 本家は、終了処理のあとに初期化処理を行い、入力の状態をゼロに戻す。
// 残すもの：デッドゾーンの既定値、パッドとキーの割り当て、マウスの表示（本家ではウインドウ側のデータ）
// 触らないもの：キー入力ハンドル、IME、文字バッファ（本家でも別のデータ）
int ReSetupInputSystem(void)
{
    ClearMouseHistory();

    // パッドの一覧と状態を作り直す（個別のデッドゾーンは既定値に戻る）。
    // 読み取り口が無いときは失敗するが、本家も、パッドが 0 台のときは初期化に成功する
    ReSetupJoypad();

    return 0;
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

    // ジョイパッド
    if (CheckType & DX_CHECKINPUT_PAD)
    {
        const int PadNum = GetJoypadNum();
        for (int i = 0; i < PadNum; i++)
        {
            if (GetJoypadInputState(i + 1) != 0) return -1;
        }
    }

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

int GetHitKeyStateAllEx(int* KeyStateArray)
{
    if (KeyStateArray == nullptr) return -1;
    for (int i = 0; i < 256; i++)
    {
        int& Count = KeyStateArray[i];
        if (CheckHitKey(i) != 0)
        {
            if (Count <= 0) Count = 1;
            else if (Count < INT_MAX) Count++;
        }
        else
        {
            if (Count > 0) Count = -1;
            else if (Count < 0 && Count > -INT_MAX) Count--;
        }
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

int SetMouseDispIgnoreMenuFlag(int IgnoreMenuFlag)
{
    if (g_MouseDispIgnoreMenuFlag == IgnoreMenuFlag) return 0;
    g_MouseDispIgnoreMenuFlag = IgnoreMenuFlag;
    SetMouseDispFlag(g_MouseDispFlag);      // 状態を反映（メニューが無いので、このフラグで表示は変わらない）
    return 0;
}

// ------------------------------------------------------------------------------------------------
// マウスホイール
// ------------------------------------------------------------------------------------------------
// 今までの移動と向きが違う場合は、仕切り直す（本家の WM_MOUSEWHEEL の処理と同じ）
static void AddWheelMove(int* Total, double Offset)
{
    const int Move = (int)std::lround(Offset * MOUSE_WHEEL_UNIT);
    if ((Move < 0 && *Total > 0) || (Move > 0 && *Total < 0)) *Total = Move;
    else *Total += Move;
}

// 整数版：1ノッチに満たない分は残す
static int TakeWheelVol(int* Total, int CounterReset)
{
    const int Vol = *Total / MOUSE_WHEEL_UNIT;
    if (CounterReset) *Total -= Vol * MOUSE_WHEEL_UNIT;
    return Vol;
}

// float 版：リセットは全部を捨てる
static float TakeWheelVolF(int* Total, int CounterReset)
{
    const float Vol = (float)*Total / MOUSE_WHEEL_UNIT;
    if (CounterReset) *Total = 0;
    return Vol;
}

int   GetMouseWheelRotVol(int CounterReset)   { return TakeWheelVol(&g_WheelZ, CounterReset); }
int   GetMouseHWheelRotVol(int CounterReset)  { return TakeWheelVol(&g_WheelHZ, CounterReset); }
float GetMouseWheelRotVolF(int CounterReset)  { return TakeWheelVolF(&g_WheelZ, CounterReset); }
float GetMouseHWheelRotVolF(int CounterReset) { return TakeWheelVolF(&g_WheelHZ, CounterReset); }

void Input_OnScroll(double YOffset)
{
    AddWheelMove(&g_WheelZ, YOffset);
}

void Input_OnHScroll(double XOffset)
{
    AddWheelMove(&g_WheelHZ, XOffset);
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

static void StockMouseDownLog(int Button, int ClickX, int ClickY)
{
    if (ButtonToIndex(Button) < 0) return;                      // 左・右・中以外は履歴に入れない
    if (g_MouseDownLogNum >= MOUSEINPUT_LOG_NUM) return;        // 満杯なら捨てる
    MouseLogData* M = &g_MouseDownLog[g_MouseDownLogNum];
    M->ClickX = ClickX; M->ClickY = ClickY; M->Button = Button; M->LogType = MOUSE_INPUT_LOG_DOWN; M->IsDummy = 0;
    g_MouseDownLogNum++;
}

void Input_OnMouseButton(int Button, int IsDown, int X, int Y)
{
    if (IsDown) StockMouseDownLog(Button, X, Y);
    StockMouseLog(Button, X, Y, IsDown ? MOUSE_INPUT_LOG_DOWN : MOUSE_INPUT_LOG_UP);
}

int GetMouseInputLog(int* Button, int* ClickX, int* ClickY, int LogDelete)
{
    if (g_MouseDownLogNum == 0) return -1;

    const MouseLogData* M = &g_MouseDownLog[0];
    if (Button != nullptr) *Button = M->Button;
    if (ClickX != nullptr) *ClickX = M->ClickX;
    if (ClickY != nullptr) *ClickY = M->ClickY;

    if (LogDelete)
    {
        g_MouseDownLogNum--;
        if (g_MouseDownLogNum > 0) std::memmove(g_MouseDownLog, &g_MouseDownLog[1], sizeof(MouseLogData) * g_MouseDownLogNum);
    }
    return 0;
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



