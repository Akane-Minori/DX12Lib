// 文字入力の Windows の受け口。GLFW の文字の通知は制御コードが届かないので、
// ウィンドウプロシージャを差し込んで、本家と同じく WM_CHAR と WM_KEYDOWN を受ける。
// 日本語入力（IME）の状態は、本家と同じく Imm で WM_IME_* から読む。
// メッセージは、そのまま GLFW に渡す（本家のように IME の表示を隠したり、確定文字を自分で積んだりはしない）。
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "input.h"
#include "input_internal.h"
#include "../../system/system.h"                // TRUE, FALSE
#include "../window_internal.h"                 // Window_ClientToScreenPos

#define GLFW_EXPOSE_NATIVE_WIN32
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <imm.h>

#include <chrono>
#include <cstddef>
#include <cstring>
#include <vector>

#pragma comment(lib, "imm32.lib")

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

// ------------------------------------------------------------------------------------------------
// 日本語入力（本家 IMEProc、RefreshIMEFlag、GetIMEInputModeStr）
// ------------------------------------------------------------------------------------------------
#define IME_BUFFER_UNITS    (1024)      // 入力中の文字列の容量（本家 CHARBUFFER_SIZE）
#define IME_CLAUSE_MAX      (1024)
#define IME_ATTR_MAX        (1024)

static int g_IMEOSSet = FALSE;              // OS に設定している IME の使用状態。本家と同じく初期化をまたぐ
static HIMC g_IMEContext = nullptr;     // IME を無効にしたときに外した入力コンテキスト
static int g_IMESwitch = FALSE;             // IME が ON か（IMN_SETOPENSTATUS で更新）
static int g_IMEInputFlag = FALSE;          // 入力中か
static unsigned short g_IMEString[IME_BUFFER_UNITS + 1];
static int g_IMEInputPoint = 0;
static int g_IMEClauseData[IME_CLAUSE_MAX];
static int g_IMEClauseNum = 0;
static unsigned char g_IMECharAttr[IME_ATTR_MAX];
static int g_IMECharAttrNum = 0;
static std::vector<char> g_IMECandidateRaw;
static std::vector<const unsigned short*> g_IMECandidateStrings;
static int g_IMECandidateSelection = 0;
static InputIMEState g_IMEStateView;

static void IMEClearCandidates(void)
{
    g_IMECandidateRaw.clear();
    g_IMECandidateStrings.clear();
    g_IMECandidateSelection = 0;
}

// 本家 GetStringPoint2_WCHAR_T。UTF-16 の先頭から Point 単位のあいだにある文字数
static int CharsInUnits(const unsigned short* String, int Point)
{
    int i = 0;
    int p = 0;
    while (i < Point)
    {
        if (String[i] == 0) break;
        if (String[i] >= 0xD800 && String[i] <= 0xDBFF && String[i + 1] != 0) i += 2;
        else i++;
        p++;
    }
    return p;
}

// 初期化のときに、IME の状態を消す（本家 InitializeInputCharBuf。OSSet は消さない）
static void IMEResetState(void)
{
    g_IMESwitch = FALSE;
    g_IMEInputFlag = FALSE;
    std::memset(g_IMEString, 0, sizeof(g_IMEString));
    g_IMEInputPoint = 0;
    std::memset(g_IMEClauseData, 0, sizeof(g_IMEClauseData));
    g_IMEClauseNum = 0;
    std::memset(g_IMECharAttr, 0, sizeof(g_IMECharAttr));
    g_IMECharAttrNum = 0;
    IMEClearCandidates();
}

void Input_IME_Refresh(int NewUseFlag, int Always)
{
    NewUseFlag = NewUseFlag != FALSE ? TRUE : FALSE;

    // フラグが以前と同じ場合は何もしない
    if (NewUseFlag == g_IMEOSSet && Always == FALSE) return;
    g_IMEOSSet = NewUseFlag;

    if (g_ReceiverWindow != nullptr)
    {
        if (NewUseFlag == FALSE)
        {
            // FALSE だった場合は入力コンテキストに NULL を設定する
            HIMC Result = ImmAssociateContext(g_ReceiverWindow, nullptr);
            if (Result != nullptr) g_IMEContext = Result;
        }
        else if (g_IMEContext != nullptr)
        {
            // TRUE だった場合は入力コンテキストを元に戻す
            ImmAssociateContext(g_ReceiverWindow, g_IMEContext);
        }
    }

    // FALSE だった場合は、入力中の情報を捨てる
    if (NewUseFlag == FALSE)
    {
        IMEClearCandidates();
        std::memset(g_IMEString, 0, sizeof(g_IMEString));
        g_IMEInputFlag = FALSE;
    }
}

int Input_IME_IsEnabled(void)
{
    return g_IMEOSSet;
}

const InputIMEState* Input_IME_GetState(void)
{
    if (g_IMEOSSet == FALSE || g_IMESwitch == FALSE) return nullptr;

    g_IMEStateView.InputString = g_IMEString;
    g_IMEStateView.InputPoint = g_IMEInputPoint;
    g_IMEStateView.ClauseData = g_IMEClauseData;
    g_IMEStateView.ClauseNum = g_IMEClauseNum;
    g_IMEStateView.CharAttr = g_IMECharAttr;
    g_IMEStateView.CharAttrNum = g_IMECharAttrNum;
    g_IMEStateView.CandidateNum = (int)g_IMECandidateStrings.size();
    g_IMEStateView.CandidateStrings = g_IMECandidateStrings.empty() ? nullptr : g_IMECandidateStrings.data();
    g_IMEStateView.CandidateSelection = g_IMECandidateSelection;
    return &g_IMEStateView;
}

// 入力モードの文字列（UTF-16）
static const unsigned short g_ModeZenkakuKana[] = { 0x5168, 0x89D2, 0x30AB, 0x30BF, 0x30AB, 0x30CA, 0 };
static const unsigned short g_ModeHankakuKana[] = { 0x534A, 0x89D2, 0x30AB, 0x30BF, 0x30AB, 0x30CA, 0 };
static const unsigned short g_ModeZenkakuHira[] = { 0x5168, 0x89D2, 0x3072, 0x3089, 0x304C, 0x306A, 0 };
static const unsigned short g_ModeZenkakuEisu[] = { 0x5168, 0x89D2, 0x82F1, 0x6570, 0 };
static const unsigned short g_ModeHankakuEisu[] = { 0x534A, 0x89D2, 0x82F1, 0x6570, 0 };
static const unsigned short g_ModeFumei[] = { 0x4E0D, 0x660E, 0x306A, 0x5165, 0x529B, 0x30E2, 0x30FC, 0x30C9, 0 };

int Input_IME_GetModeStr(unsigned short* Buffer)
{
    // IME が使われていないときは -1
    if (g_IMEOSSet == FALSE || g_IMESwitch == FALSE) return -1;

    DWORD InputState = 0;
    DWORD SentenceState = 0;
    HIMC Imc = g_ReceiverWindow != nullptr ? ImmGetContext(g_ReceiverWindow) : nullptr;
    if (Imc != nullptr) ImmGetConversionStatus(Imc, &InputState, &SentenceState);

    const unsigned short* SelectStr;
    if ((InputState & (IME_CMODE_NATIVE | IME_CMODE_FULLSHAPE | IME_CMODE_KATAKANA)) == (IME_CMODE_NATIVE | IME_CMODE_FULLSHAPE | IME_CMODE_KATAKANA))
    {
        SelectStr = g_ModeZenkakuKana;
    }
    else if ((InputState & (IME_CMODE_NATIVE | IME_CMODE_KATAKANA)) == (IME_CMODE_NATIVE | IME_CMODE_KATAKANA))
    {
        SelectStr = g_ModeHankakuKana;
    }
    else if ((InputState & (IME_CMODE_NATIVE | IME_CMODE_FULLSHAPE)) == (IME_CMODE_NATIVE | IME_CMODE_FULLSHAPE))
    {
        SelectStr = g_ModeZenkakuHira;
    }
    else if ((InputState & IME_CMODE_FULLSHAPE) == IME_CMODE_FULLSHAPE)
    {
        SelectStr = g_ModeZenkakuEisu;
    }
    else if ((InputState & IME_CMODE_ALPHANUMERIC) == IME_CMODE_ALPHANUMERIC)     // 本家のまま。IME_CMODE_ALPHANUMERIC は 0 なので、常にここへ来る
    {
        SelectStr = g_ModeHankakuEisu;
    }
    else
    {
        SelectStr = g_ModeFumei;
    }

    int i = 0;
    for (; SelectStr[i] != 0; i++) Buffer[i] = SelectStr[i];
    Buffer[i] = 0;

    if (Imc != nullptr) ImmReleaseContext(g_ReceiverWindow, Imc);
    return 0;
}

void Input_IME_SetCompositionString(const unsigned short* String)
{
    if (g_ReceiverWindow == nullptr) return;

    HIMC Imc = ImmGetContext(g_ReceiverWindow);
    if (Imc == nullptr) return;

    // 本家と同じく、入力中の文字列の領域を使う（長すぎる分は切る）
    std::memset(g_IMEString, 0, sizeof(g_IMEString));
    int Length = 0;
    while (String[Length] != 0 && Length < IME_BUFFER_UNITS) { g_IMEString[Length] = String[Length]; Length++; }
    ImmSetCompositionStringW(Imc, SCS_SETSTR, g_IMEString, (DWORD)Length * sizeof(unsigned short), nullptr, 0);
    ImmReleaseContext(g_ReceiverWindow, Imc);
}

// 変換候補の取得（本家は TSF を使わないときの処理）
static void IMEReadCandidateList(HWND Window)
{
    HIMC Imc = ImmGetContext(Window);
    if (Imc == nullptr) return;

    const DWORD BufSize = ImmGetCandidateListW(Imc, 0, nullptr, 0);
    if (BufSize != 0)
    {
        g_IMECandidateRaw.assign((size_t)BufSize + 8, 0);
        if (ImmGetCandidateListW(Imc, 0, (LPCANDIDATELIST)g_IMECandidateRaw.data(), BufSize) == 0)
        {
            IMEClearCandidates();
        }
        else
        {
            const CANDIDATELIST* List = (const CANDIDATELIST*)g_IMECandidateRaw.data();
            g_IMECandidateStrings.clear();
            for (DWORD i = 0; i < List->dwCount; i++)
            {
                if (i * sizeof(DWORD) + offsetof(CANDIDATELIST, dwOffset) >= BufSize || List->dwOffset[i] >= BufSize) break;
                g_IMECandidateStrings.push_back((const unsigned short*)((const char*)List + List->dwOffset[i]));
            }
            g_IMECandidateSelection = (int)List->dwSelection;
        }
    }
    ImmReleaseContext(Window, Imc);
}

// WM_IME_COMPOSITION で、入力中の文字列などを読む
static void IMEReadComposition(HWND Window, LPARAM Flags)
{
    HIMC Imc = ImmGetContext(Window);
    if (Imc == nullptr) return;

    // 編集中文字列
    if (Flags & GCS_COMPSTR)
    {
        std::memset(g_IMEString, 0, sizeof(g_IMEString));
        ImmGetCompositionStringW(Imc, GCS_COMPSTR, g_IMEString, IME_BUFFER_UNITS);
    }

    // 編集中文字の確定（確定した文字は WM_CHAR で届くので、ここでは積まない）
    if (Flags & GCS_RESULTSTR)
    {
        std::memset(g_IMEString, 0, sizeof(g_IMEString));
        ImmGetCompositionStringW(Imc, GCS_COMPSTR, g_IMEString, IME_BUFFER_UNITS);
        IMEClearCandidates();
    }

    // カーソル位置
    if (Flags & GCS_CURSORPOS)
    {
        g_IMEInputPoint = CharsInUnits(g_IMEString, ImmGetCompositionStringW(Imc, GCS_CURSORPOS, nullptr, 0));
    }

    // 文節
    if (Flags & GCS_COMPCLAUSE)
    {
        std::memset(g_IMEClauseData, 0, sizeof(g_IMEClauseData));
        g_IMEClauseNum = ImmGetCompositionStringW(Imc, GCS_COMPCLAUSE, g_IMEClauseData, IME_CLAUSE_MAX * sizeof(int)) / 4;
    }

    // 文字の属性
    if (Flags & GCS_COMPATTR)
    {
        std::memset(g_IMECharAttr, 0, sizeof(g_IMECharAttr));
        g_IMECharAttrNum = ImmGetCompositionStringW(Imc, GCS_COMPATTR, g_IMECharAttr, IME_ATTR_MAX);
    }

    ImmReleaseContext(Window, Imc);
}

// IME のメッセージ（GLFW に渡す前に読む）
static void OnIMEMessage(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    InputKeyInput_ResetCursorBrinkCount();

    switch (Message)
    {
    case WM_IME_STARTCOMPOSITION:
        g_IMEInputPoint = 0;
        g_IMEInputFlag = TRUE;
        break;

    case WM_IME_ENDCOMPOSITION:
        std::memset(g_IMEString, 0, sizeof(g_IMEString));
        g_IMEInputFlag = FALSE;
        break;

    case WM_IME_COMPOSITION:
        IMEReadComposition(Window, lParam);
        break;

    case WM_IME_NOTIFY:
        switch (wParam)
        {
        case IMN_CHANGECANDIDATE:
        case IMN_OPENCANDIDATE:
        case IMN_SETCANDIDATEPOS:
            IMEReadCandidateList(Window);
            break;

        case IMN_CLOSECANDIDATE:
            IMEClearCandidates();
            break;
        }
        break;
    }
}

// IME の ON、OFF（IMN_SETOPENSTATUS）。GLFW に渡したあとに読む
static void OnIMEOpenStatus(HWND Window)
{
    HIMC Imc = ImmGetContext(Window);
    if (Imc == nullptr) return;

    g_IMESwitch = ImmGetOpenStatus(Imc) ? TRUE : FALSE;
    ImmReleaseContext(Window, Imc);
}

// タッチ( WM_TOUCH )。離れた点は含めない( 本家と同じ )
static bool OnTouch(HWND Window, WPARAM wParam, LPARAM lParam)
{
    const UINT num = LOWORD(wParam);
    if (num == 0) return false;
    std::vector<TOUCHINPUT> inputs(num);
    if (!GetTouchInputInfo((HTOUCHINPUT)lParam, num, inputs.data(), sizeof(TOUCHINPUT))) return false;

    TOUCHINPUTDATA data = {};
    data.Time = (long long)inputs[0].dwTime * 1000;
    for (UINT i = 0; i < num && data.PointNum < TOUCHINPUTPOINT_MAX; i++)
    {
        if (inputs[i].dwFlags & TOUCHEVENTF_UP) continue;
        POINT pos = { inputs[i].x / 100, inputs[i].y / 100 };
        ScreenToClient(Window, &pos);
        TOUCHINPUTPOINT& point = data.Point[data.PointNum++];
        point.ID = inputs[i].dwID;
        Window_ClientToScreenPos((double)pos.x, (double)pos.y, &point.PositionX, &point.PositionY);
    }
    Input_AddTouchData(data);
    CloseTouchInputHandle((HTOUCHINPUT)lParam);
    return true;
}

static LRESULT CALLBACK CharReceiverProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_TOUCH && OnTouch(Window, wParam, lParam)) return 0;

    if (Message == WM_CHAR) OnChar(wParam);
    else if (Message == WM_KEYDOWN) OnKeyDown(wParam);
    else if (Message == WM_IME_STARTCOMPOSITION || Message == WM_IME_ENDCOMPOSITION || Message == WM_IME_COMPOSITION)
    {
        OnIMEMessage(Window, Message, wParam, lParam);
    }
    else if (Message == WM_IME_NOTIFY)
    {
        if (wParam == IMN_SETOPENSTATUS)
        {
            // 本家と同じく、OS が処理したあとに ON、OFF を読む（本家のようにキーが離れるまで待ちはしない）
            const LRESULT Result = CallWindowProcW(g_PrevWindowProc, Window, Message, wParam, lParam);
            InputKeyInput_ResetCursorBrinkCount();
            OnIMEOpenStatus(Window);
            return Result;
        }
        OnIMEMessage(Window, Message, wParam, lParam);
    }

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

    // ウインドウをタッチ対応に登録する( 本家と同じ )
    if (g_ReceiverWindow != nullptr) RegisterTouchWindow(g_ReceiverWindow, 0);

    // IME の状態を消す。IME を使わない設定なら入力コンテキストを外す（本家 InitializeInputCharBuf）
    IMEResetState();
    if (g_ReceiverWindow != nullptr && g_IMEOSSet == FALSE)
    {
        HIMC Result = ImmAssociateContext(g_ReceiverWindow, nullptr);
        if (Result != nullptr) g_IMEContext = Result;
    }
}

void Input_DetachCharReceiver(void)
{
    if (g_ReceiverWindow == nullptr) return;

    SetWindowLongPtrW(g_ReceiverWindow, GWLP_WNDPROC, (LONG_PTR)g_PrevWindowProc);
    g_ReceiverWindow = nullptr;
    g_IMEContext = nullptr;      // ウィンドウと一緒に無効になる
    g_PrevWindowProc = nullptr;
}


