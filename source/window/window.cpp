#include "window.h"
#include "../system/system_internal.h"
#include "../system/charcode/charcode.h"
#include "window_internal.h"
#include "../graphic/image/image.h"
#include "../graphic/text/text.h"
#include "../graphic/mask/mask.h"
#include "../graphic/graphic_internal.h"
#include "input/input_internal.h"
#include "../system/log/log.h"

#define GLFW_EXPOSE_NATIVE_WIN32
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <GLFW/glfw3native.h>

#include <vector>
#include <cwchar>
#include <cstring>
#include <climits>
#include <string>


GLFWwindow* g_pWindow;

// フルスクリーン関係の設定値( フルスクリーン対応時に使う。今は保存するだけ )
static int g_FullScreenResolutionMode = DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW;
// 画面モード変更時にリセットするか( 本家の初期値はリセットする )
static int g_ChangeScreenModeResetFlag = TRUE;
// g_UseDisplayIndex が有効か
static int g_ValidUseDisplayIndex = FALSE;
// SetUseDisplayIndex で設定したディスプレイの番号
static int g_UseDisplayIndex = 0;
static int g_FullScreenScalingMode = DX_FSSCALINGMODE_BILINEAR;
static int g_FullScreenFitScaling = FALSE;
static int g_FSAASamples = 0;
static int g_FSAAQuality = 0;

// ウインドウの形の設定値( 初期値は本家と同じ )
// FALSE はフルスクリーン
static int g_WindowModeFlag = FALSE;
static int g_SizeChangeEnableFlag = FALSE;
// TRUE は、画面をウインドウに合わせない
static int g_NotFitWindowSize = FALSE;
static double g_ExRateX = 1.0;
static double g_ExRateY = 1.0;
// SetWindowSizeExtendRate が( 値を変えて )呼ばれたか。FALSE の間は、ウインドウを作るときに DPI の比率を掛ける
static int g_EnableExRate = FALSE;
// 本家の DEFAULT_DPI
#define WIN_DEFAULT_DPI     (96)
static int g_AlwaysRunFlag = FALSE;
// このファイルが大きさを変えている最中
static int g_ApplyingStyle = FALSE;

// ウインドウのタイトルとアイコン
// タイトルのバッファの大きさ( ヌル文字を含む )
#define WINDOW_TEXT_LENGTH  (256)
// タイトルが未設定のときに使う名前
#define WIN_DEFAULT_TITLE   L"DxLib"

static wchar_t g_WindowText[WINDOW_TEXT_LENGTH];
// SetMainWindowText が呼ばれたか
static int g_EnableWindowText = FALSE;
static int g_IconID = 0;

// ディスプレイの情報( 最初に必要になったときに調べる )
struct DisplayData
{
    int IsPrimary;
    // デスクトップ上でのモニタ領域
    RECT DesktopRect;
    int DesktopRefreshRate;
    wchar_t Name[CCHDEVICENAME];
    // 変更可能なディスプレイモード
    std::vector<DISPLAYMODEDATA> Modes;
};

static std::vector<DisplayData> g_Displays;
static int g_DisplaysValid = FALSE;


// タイトルを保存先にコピーする( 本家の _WCSCPY_S と同じで、超えた分は単位ごとに切り捨てる )
static void CopyWindowText(const wchar_t* Src)
{
    int i = 0;
    for (; i < WINDOW_TEXT_LENGTH - 1 && Src[i] != L'\0'; i++)
    {
        g_WindowText[i] = Src[i];
    }
    g_WindowText[i] = L'\0';
}

// モニタを 1 つずつ登録する( EnumDisplayMonitors から呼ばれる )
static BOOL CALLBACK MonitorEnumProc(HMONITOR Monitor, HDC, LPRECT, LPARAM)
{
    MONITORINFOEXW Info = {};
    Info.cbSize = sizeof(Info);
    GetMonitorInfoW(Monitor, &Info);

    DisplayData Data = {};
    Data.IsPrimary = (Info.dwFlags & MONITORINFOF_PRIMARY) != 0 ? TRUE : FALSE;
    Data.DesktopRect = Info.rcMonitor;
    for (int i = 0; i < CCHDEVICENAME - 1 && Info.szDevice[i] != L'\0'; i++)
    {
        Data.Name[i] = Info.szDevice[i];
    }

    const HDC Dc = CreateDCW(Data.Name, nullptr, nullptr, nullptr);
    Data.DesktopRefreshRate = GetDeviceCaps(Dc, VREFRESH);
    DeleteDC(Dc);

    g_Displays.push_back(Data);
    return TRUE;
}

// ディスプレイのモードを集める( 16bit 以上だけ。同じ内容は 1 つにする。順番は列挙の順 )
static void SetupDisplayModes(DisplayData& Display)
{
    Display.Modes.clear();
    for (DWORD i = 0; ; i++)
    {
        DEVMODEW DevMode = {};
        DevMode.dmSize = sizeof(DevMode);
        if (EnumDisplaySettingsW(Display.Name, i, &DevMode) == 0) break;
        if (DevMode.dmBitsPerPel < 16) continue;

        DISPLAYMODEDATA Mode;
        Mode.Width         = (int)DevMode.dmPelsWidth;
        Mode.Height        = (int)DevMode.dmPelsHeight;
        Mode.ColorBitDepth = (int)DevMode.dmBitsPerPel;
        Mode.RefreshRate   = (int)DevMode.dmDisplayFrequency;

        bool Exists = false;
        for (const DISPLAYMODEDATA& Other : Display.Modes)
        {
            if (Other.Width == Mode.Width && Other.Height == Mode.Height &&
                Other.ColorBitDepth == Mode.ColorBitDepth && Other.RefreshRate == Mode.RefreshRate)
            {
                Exists = true;
                break;
            }
        }
        if (!Exists) Display.Modes.push_back(Mode);
    }
}

// ディスプレイの情報を調べる( 調べてあれば何もしない )
static void SetupDisplayInfo()
{
    if (g_DisplaysValid == TRUE) return;

    g_Displays.clear();
    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, 0);

    // 表示デバイスの名前が同じモニタに、モードを登録する
    for (DWORD i = 0; ; i++)
    {
        DISPLAY_DEVICEW Device = {};
        Device.cb = sizeof(Device);
        if (EnumDisplayDevicesW(nullptr, i, &Device, 0) == 0) break;

        for (DisplayData& Display : g_Displays)
        {
            if (wcscmp(Display.Name, Device.DeviceName) == 0)
            {
                SetupDisplayModes(Display);
                break;
            }
        }
    }

    g_DisplaysValid = TRUE;
}

// 調べたディスプレイの情報を捨てる
static void ReleaseDisplayInfo()
{
    g_Displays.clear();
    g_DisplaysValid = FALSE;
}

// 番号のディスプレイの情報を得る( 番号が範囲外なら nullptr )
static const DisplayData* GetDisplayData(int DisplayIndex)
{
    SetupDisplayInfo();
    if (DisplayIndex < 0 || DisplayIndex >= (int)g_Displays.size()) return nullptr;
    return &g_Displays[DisplayIndex];
}

// 設定されている ID のアイコンを、ウィンドウに反映する
static void ApplyWindowIcon()
{
    const LPCWSTR Name = (g_IconID == 0) ? (LPCWSTR)IDI_APPLICATION : MAKEINTRESOURCEW(g_IconID);
    SetClassLongPtrW(g_MainWindowHandle, GCLP_HICON, (LONG_PTR)LoadIconW(GetModuleHandleW(nullptr), Name));
}


// ------------------------------------------------------------------------------------------------
// ウインドウの形
// ------------------------------------------------------------------------------------------------
// フルスクリーンで使うディスプレイ( SetUseDisplayIndex の指定。無ければプライマリ )
static const DisplayData* GetTargetDisplay()
{
    SetupDisplayInfo();
    if (g_ValidUseDisplayIndex) return GetDisplayData(g_UseDisplayIndex);
    for (const DisplayData& Display : g_Displays)
    {
        if (Display.IsPrimary) return &Display;
    }
    return GetDisplayData(0);
}

// ウインドウを、作業領域の中央に置く
static void CenterWindow(int Width, int Height)
{
    const DisplayData* Display = GetTargetDisplay();
    if (Display == nullptr) return;

    MONITORINFO Info = {};
    Info.cbSize = sizeof(Info);
    if (GetMonitorInfoW(MonitorFromRect(&Display->DesktopRect, MONITOR_DEFAULTTONEAREST), &Info) == 0) return;

    int Left = 0, Top = 0, Right = 0, Bottom = 0;
    glfwGetWindowFrameSize(g_pWindow, &Left, &Top, &Right, &Bottom);
    const int X = Info.rcWork.left + (Info.rcWork.right - Info.rcWork.left - (Width + Left + Right)) / 2 + Left;
    const int Y = Info.rcWork.top + (Info.rcWork.bottom - Info.rcWork.top - (Height + Top + Bottom)) / 2 + Top;
    glfwSetWindowPos(g_pWindow, X, Y);
}

// 描画領域の左上がデスクトップの外に出ていたら、内側に押し戻す( 本家の SetWindowStyle の「補正」と同じ。大きさは変えない )
static void ClampWindowToDesktop()
{
    const DisplayData* Display = GetTargetDisplay();
    if (Display == nullptr) return;

    int X = 0, Y = 0;
    glfwGetWindowPos(g_pWindow, &X, &Y);
    const int NewX = X < Display->DesktopRect.left ? static_cast<int>(Display->DesktopRect.left) : X;
    const int NewY = Y < Display->DesktopRect.top ? static_cast<int>(Display->DesktopRect.top) : Y;
    if (NewX != X || NewY != Y) glfwSetWindowPos(g_pWindow, NewX, NewY);
}

// ウインドウのスタイルに WS_POPUP を足す( 本家のウインドウモードのスタイルは WS_POPUP | WS_CAPTION | ... )
// GLFW のウインドウは WS_POPUP ではないので、Windows の既定の最大サイズ( 画面 + 枠 )に切り詰められる。
// 画面より大きいウインドウ( SetGraphMode で画面より大きくしたとき、DPI の拡大率が 150% など )が、本家と同じ大きさにならない。
// GLFW が glfwSetWindowAttrib でスタイルを書き直すので、そのあとで呼ぶ
static void MakeWindowPopupStyle()
{
    HWND Hwnd = glfwGetWin32Window(g_pWindow);
    if (Hwnd == nullptr) return;
    const LONG_PTR Style = GetWindowLongPtrW(Hwnd, GWL_STYLE);
    if (Style & WS_POPUP) return;
    SetWindowLongPtrW(Hwnd, GWL_STYLE, Style | WS_POPUP);
    SetWindowPos(Hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

// 今の設定を、ウインドウに反映する( KeepSize は、今の大きさを保てる場合は保つ )
static void ApplyWindowStyle(bool KeepSize)
{
    if (g_pWindow == nullptr) return;
    g_ApplyingStyle = TRUE;
    LogFileAdd(g_WindowModeFlag ? "ウインドウスタイルをウインドウモード用に変更します... " : "ウインドウスタイルをフルスクリーンモード用に変更します... ");

    if (glfwGetWindowAttrib(g_pWindow, GLFW_MAXIMIZED)) glfwRestoreWindow(g_pWindow);
    glfwSetWindowAspectRatio(g_pWindow, GLFW_DONT_CARE, GLFW_DONT_CARE);

    if (g_WindowModeFlag)
    {
        int Width = static_cast<int>(g_WindowWidth * g_ExRateX);
        int Height = static_cast<int>(g_WindowHeight * g_ExRateY);
        if (KeepSize && g_NotFitWindowSize) glfwGetWindowSize(g_pWindow, &Width, &Height);

        glfwSetWindowAttrib(g_pWindow, GLFW_DECORATED, GLFW_TRUE);
        glfwSetWindowAttrib(g_pWindow, GLFW_RESIZABLE, g_SizeChangeEnableFlag ? GLFW_TRUE : GLFW_FALSE);
        MakeWindowPopupStyle();
        glfwSetWindowSize(g_pWindow, Width, Height);
        CenterWindow(Width, Height);
        ClampWindowToDesktop();
        // 画面を合わせる場合は、ドラッグしても縦横比を保つ
        if (g_SizeChangeEnableFlag && !g_NotFitWindowSize) glfwSetWindowAspectRatio(g_pWindow, Width, Height);
    }
    else
    {
        // 枠のないウインドウを、ディスプレイ全体に広げる
        const DisplayData* Display = GetTargetDisplay();
        if (Display != nullptr)
        {
            const RECT& Rect = Display->DesktopRect;
            glfwSetWindowAttrib(g_pWindow, GLFW_DECORATED, GLFW_FALSE);
            glfwSetWindowPos(g_pWindow, Rect.left, Rect.top);
            glfwSetWindowSize(g_pWindow, Rect.right - Rect.left, Rect.bottom - Rect.top);
        }
    }

    LogFileAdd("完了\n");
    g_ApplyingStyle = FALSE;
}

// ドラッグで大きさが変わったら、比率を合わせる
static void OnWindowSize(GLFWwindow* Window, int Width, int Height)
{
    if (g_ApplyingStyle || !g_WindowModeFlag || !g_SizeChangeEnableFlag || g_NotFitWindowSize) return;
    if (Width <= 0 || Height <= 0 || glfwGetWindowAttrib(Window, GLFW_MAXIMIZED)) return;
    g_ExRateX = static_cast<double>(Width) / g_WindowWidth;
    g_ExRateY = static_cast<double>(Height) / g_WindowHeight;
}

int ChangeWindowMode(int Flag)
{
    Flag = Flag ? TRUE : FALSE;
    LogFileFmtAdd("ChangeWindowMode実行 ");
    LogFileFmtAdd(Flag ? "ウインドウモードフラグが立てられました" : "ウインドウモードフラグが倒されました");
    if (Flag == g_WindowModeFlag) return 0;
    g_WindowModeFlag = Flag;

    // ウインドウがまだ無い場合は、保存だけする
    if (g_MainWindowHandle == nullptr) return 0;
    ApplyWindowStyle(false);

    // 本家と同じく、設定に応じて、ハンドルをすべて削除するか、復元する
    if (DxLib_InitializeFlag == TRUE)
    {
        if (g_ChangeScreenModeResetFlag)
        {
            FlushCurrentBatch();
            InitGraph();
            InitFontToHandle();
            InitMask();
        }
        else
        {
            RunRestoreShred();
        }
    }
    return 0;
}

// SetGraphMode で画面の大きさが変わったとき：ウインドウと裏画面を新しい大きさにする( 本家と同じ：設定に応じて、ハンドルをすべて削除する )
void Window_ApplyGraphMode(void)
{
    if (g_MainWindowHandle == nullptr) return;
    ApplyWindowStyle(false);
    Graphic_ResizeBackBuffer();

    if (g_ChangeScreenModeResetFlag)
    {
        FlushCurrentBatch();
        InitGraph();
        InitFontToHandle();
        InitMask();
    }
}

int SetWindowSizeChangeEnableFlag(int Flag, int FitScreen)
{
    const int NotFit = FitScreen == TRUE ? FALSE : TRUE;
    if (g_SizeChangeEnableFlag == Flag && g_NotFitWindowSize == NotFit) return 0;
    g_SizeChangeEnableFlag = Flag;
    g_NotFitWindowSize = NotFit;

    if (g_WindowModeFlag) ApplyWindowStyle(true);
    return 0;
}

int SetWindowSizeExtendRate(double ExRateX, double ExRateY)
{
    if (ExRateY <= 0.0) ExRateY = ExRateX;
    if (g_ExRateX == ExRateX && g_ExRateY == ExRateY) return 0;

    g_EnableExRate = TRUE;

    g_ExRateX = ExRateX <= 0.0 ? 1.0 : ExRateX;
    g_ExRateY = ExRateY <= 0.0 ? 1.0 : ExRateY;

    if (g_WindowModeFlag) ApplyWindowStyle(true);
    return 0;
}

int SetAlwaysRunFlag(int Flag)
{
    g_AlwaysRunFlag = Flag;
    return 0;
}

int Window_IsStopRequired(void)
{
    if (DxLib_InitializeFlag != TRUE || g_AlwaysRunFlag || g_pWindow == nullptr) return FALSE;
    if (glfwWindowShouldClose(g_pWindow)) return FALSE;
    return (!glfwGetWindowAttrib(g_pWindow, GLFW_FOCUSED) || glfwGetWindowAttrib(g_pWindow, GLFW_ICONIFIED)) ? TRUE : FALSE;
}

// 再描画が必要になった通知( 本家の WM_PAINT )
static int g_PaintRequested = FALSE;

static void OnWindowRefresh(GLFWwindow*)
{
    g_PaintRequested = TRUE;
}

int Window_TakePaintRequest(void)
{
    const int Result = g_PaintRequested;
    g_PaintRequested = FALSE;
    return Result;
}

HWND GetMainWindowHandle(void)
{
    return g_MainWindowHandle;
}

// メインウインドウのデスクトップ上の左上端座標を取得する( 枠も含める。要らない項目は NULL )
int GetWindowPosition(int* x, int* y)
{
    // 本家と同じ GetWindowRect。ウインドウが無いときは 0( 本家は不定 )
    RECT Rect = {};
    if (g_MainWindowHandle != nullptr) GetWindowRect(g_MainWindowHandle, &Rect);
    if (x != nullptr) *x = Rect.left;
    if (y != nullptr) *y = Rect.top;
    return 0;
}

void Window_GetExtendRate(double* ExRateX, double* ExRateY)
{
    *ExRateX = g_ExRateX;
    *ExRateY = g_ExRateY;
}

int Window_GetAlwaysRunFlag(void)
{
    return g_AlwaysRunFlag;
}

int Window_IsMinimized(void)
{
    return (g_pWindow != nullptr && glfwGetWindowAttrib(g_pWindow, GLFW_ICONIFIED)) ? TRUE : FALSE;
}

int Window_GetActiveFlag(void)
{
    if (g_pWindow == nullptr) return TRUE;
    // 本家の ActiveFlag は WM_ACTIVATEAPP で変わる：アプリ全体の状態。
    // 同じアプリの別のウィンドウが前面にあるときも、アクティブ。メインウィンドウが最小化されているときは、非アクティブ
    if (glfwGetWindowAttrib(g_pWindow, GLFW_ICONIFIED)) return FALSE;
    DWORD ForegroundProcessId = 0;
    const HWND Foreground = GetForegroundWindow();
    if (Foreground != nullptr) GetWindowThreadProcessId(Foreground, &ForegroundProcessId);
    return ForegroundProcessId == GetCurrentProcessId() ? TRUE : FALSE;
}

void Window_WaitEvents(void)
{
    glfwWaitEventsTimeout(0.01);
}

void Window_GetClientSize(int* Width, int* Height)
{
    RECT Rect = {};
    if (g_MainWindowHandle != nullptr) GetClientRect(g_MainWindowHandle, &Rect);
    *Width = Rect.right - Rect.left;
    *Height = Rect.bottom - Rect.top;
}

void Window_GetDrawDestRect(int* X, int* Y, int* Width, int* Height)
{
    int ClientWidth = 0, ClientHeight = 0;
    Window_GetClientSize(&ClientWidth, &ClientHeight);

    if (g_WindowModeFlag)
    {
        *Width = static_cast<int>(g_WindowWidth * g_ExRateX);
        *Height = static_cast<int>(g_WindowHeight * g_ExRateY);
        *X = 0;
        *Y = 0;
        // 最大化したときは中央に置く
        if (!g_NotFitWindowSize && g_pWindow != nullptr && glfwGetWindowAttrib(g_pWindow, GLFW_MAXIMIZED))
        {
            *X = (ClientWidth - *Width) / 2;
            *Y = (ClientHeight - *Height) / 2;
        }
        return;
    }

    // フルスクリーン：縦横比を保って最大に拡大する( FitScaling が TRUE なら全体に引き伸ばす )
    int SizeX = ClientWidth;
    int SizeY = ClientHeight;
    if (!g_FullScreenFitScaling)
    {
        SizeX = ClientHeight * g_WindowWidth / g_WindowHeight;
        if (SizeX >= ClientWidth)
        {
            SizeX = ClientWidth;
            SizeY = ClientWidth * g_WindowHeight / g_WindowWidth;
        }
    }
    *X = (ClientWidth - SizeX) / 2;
    *Y = (ClientHeight - SizeY) / 2;
    *Width = SizeX;
    *Height = SizeY;
}

int Window_GetUseNearestScaling(void)
{
    // 本家は、ウインドウモードでも、裏画面を写すときの補間に SetFullScreenScalingMode の設定を使う
    return g_FullScreenScalingMode == DX_FSSCALINGMODE_NEAREST ? TRUE : FALSE;
}

void Window_ClientToScreenPos(double ClientX, double ClientY, int* ScreenX, int* ScreenY)
{
    int X = 0, Y = 0, Width = 0, Height = 0;
    Window_GetDrawDestRect(&X, &Y, &Width, &Height);
    if (Width <= 0 || Height <= 0)
    {
        *ScreenX = static_cast<int>(ClientX);
        *ScreenY = static_cast<int>(ClientY);
        return;
    }
    *ScreenX = static_cast<int>((ClientX - X) * g_WindowWidth / Width);
    *ScreenY = static_cast<int>((ClientY - Y) * g_WindowHeight / Height);
}

void Window_ScreenToClientPos(int ScreenX, int ScreenY, double* ClientX, double* ClientY)
{
    int X = 0, Y = 0, Width = 0, Height = 0;
    Window_GetDrawDestRect(&X, &Y, &Width, &Height);
    *ClientX = static_cast<double>(ScreenX) * Width / g_WindowWidth + X;
    *ClientY = static_cast<double>(ScreenY) * Height / g_WindowHeight + Y;
}

// UTF-16 を UTF-8 にする( ログ用 )
static std::string LogWideToUtf8(const wchar_t* Text)
{
    const int Bytes = WideCharToMultiByte(CP_UTF8, 0, Text, -1, nullptr, 0, nullptr, nullptr);
    if (Bytes <= 1) return std::string();
    std::string Result(static_cast<size_t>(Bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, Text, -1, &Result[0], Bytes, nullptr, nullptr);
    Result.resize(static_cast<size_t>(Bytes - 1));
    return Result;
}

// ディスプレイの情報をログに書く
static void LogDisplayInfo()
{
    LogFileFmtAdd("ディスプレイ情報のセットアップ開始");
    SetupDisplayInfo();

    int DeviceNum = 0;
    for (DWORD i = 0; ; i++)
    {
        DISPLAY_DEVICEW Device = {};
        Device.cb = sizeof(Device);
        if (EnumDisplayDevicesW(nullptr, i, &Device, 0) == 0) break;
        DeviceNum++;
    }

    LogFileTabAdd();
    LogFileFmtAdd("モニターの数：%d  ディスプレイデバイスの数：%d", static_cast<int>(g_Displays.size()), DeviceNum);
    const UINT Dpi = GetDpiForSystem();
    for (size_t i = 0; i < g_Displays.size(); i++)
    {
        const DisplayData& Display = g_Displays[i];
        DEVMODEW Mode = {};
        Mode.dmSize = sizeof(Mode);
        const bool Valid = EnumDisplaySettingsW(Display.Name, ENUM_CURRENT_SETTINGS, &Mode) != 0;
        LogFileFmtAdd("No.%d  モニター名：%s　%dx%d　%dbit　%dHz  %ux%udpi", static_cast<int>(i), LogWideToUtf8(Display.Name).c_str(),
            static_cast<int>(Display.DesktopRect.right - Display.DesktopRect.left), static_cast<int>(Display.DesktopRect.bottom - Display.DesktopRect.top),
            Valid ? static_cast<int>(Mode.dmBitsPerPel) : 32, Display.DesktopRefreshRate, Dpi, Dpi);
    }
    LogFileTabSub();
    LogFileFmtAdd("ディスプレイ情報のセットアップ完了");
}

// ------------------------------------------------------------------------------------------------
// ウィンドウ作成
// ------------------------------------------------------------------------------------------------
int Window_Init()
{
    if (!glfwInit()) return -1;

    // glfwInit で DPI の扱いが変わるので、それより前に調べた情報は捨てる
    ReleaseDisplayInfo();

    // ( GLFW が、ウインドウクラスの登録を行う )
    LogFileFmtAdd("ウインドウクラスを登録します... 登録に成功しました");
    LogFileFmtAdd(g_WindowModeFlag ? "ウインドウモード起動用のウインドウを作成します" : "フルスクリーンモード用のウインドウを作成します");
    LogDisplayInfo();

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    // 形を整えてから表示する
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_RESIZABLE, g_SizeChangeEnableFlag ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED, g_WindowModeFlag ? GLFW_TRUE : GLFW_FALSE);
    g_pWindow = glfwCreateWindow(g_WindowWidth, g_WindowHeight, "", nullptr, nullptr);

    if (!g_pWindow)
    {
        glfwTerminate();
        return -1;
    }

    g_MainWindowHandle = glfwGetWin32Window(g_pWindow);

    // タイトルとアイコンを反映する
    if (g_EnableWindowText == FALSE) CopyWindowText(WIN_DEFAULT_TITLE);
    SetWindowTextW(g_MainWindowHandle, g_WindowText);
    ApplyWindowIcon();

    // 本家と同じく、拡大率を設定していなくて DPI が 96 以外なら、DPI の比率を掛ける( 150% なら 1.5 )
    if (g_EnableExRate == FALSE)
    {
        const UINT Dpi = GetDpiForSystem();
        if (Dpi != WIN_DEFAULT_DPI)
        {
            g_ExRateX = g_ExRateX * Dpi / WIN_DEFAULT_DPI;
            g_ExRateY = g_ExRateY * Dpi / WIN_DEFAULT_DPI;
        }
    }

    // 本家と同じ順番：作ったウインドウの矩形、作成の成功、表示、スタイルの変更( 最初の大きさと位置は、ApplyWindowStyle が決める )
    {
        RECT Rect = {};
        GetWindowRect(g_MainWindowHandle, &Rect);
        LogFileFmtAdd("ウインドウ矩形 ( %d, %d )-( %d, %d )", static_cast<int>(Rect.left), static_cast<int>(Rect.top), static_cast<int>(Rect.right), static_cast<int>(Rect.bottom));
    }
    LogFileFmtAdd("ウインドウの作成に成功しました");
    LogFileFmtAdd("ウインドウを表示します");
    ApplyWindowStyle(false);
    glfwSetWindowSizeCallback(g_pWindow, OnWindowSize);
    glfwSetWindowRefreshCallback(g_pWindow, OnWindowRefresh);
    glfwShowWindow(g_pWindow);

    // 入力（キー・マウス）を使えるようにする
    Input_AttachWindow(g_pWindow);
    return 0;
}

// ------------------------------------------------------------------------------------------------
// ウィンドウ終了処理
// ------------------------------------------------------------------------------------------------
void Window_End()
{
    // ウィンドウを壊す前に、入力の後始末をする
    LogFileFmtAdd("ウィンドウ関連の終了処理... ウインドウを閉じようとしています");
    Input_DetachWindow();
    LogFileFmtAdd("ウインドウが破棄されようとしています");
    glfwDestroyWindow(g_pWindow);
    g_pWindow = nullptr;
    // 壊したウィンドウを、設定の関数が触らないようにする
    g_MainWindowHandle = nullptr;
    glfwTerminate();
    ReleaseDisplayInfo();
    LogFileFmtAdd("完了");


}

// ------------------------------------------------------------------------------------------------
// ウィンドウのイベント処理（ProcessMessage は system.cpp）
// ------------------------------------------------------------------------------------------------
int Window_ProcessEvents()
{
    glfwPollEvents();

    // 終了要求（ウィンドウを閉じる）が出ていたら、-1 を返す
    if (glfwWindowShouldClose(g_pWindow))
    {
        return -1;
    }

    // 接続が変わっていたら、ジョイパッドを調べ直す
    Input_ProcessJoypadChange();
    // 振動の時間切れと、非アクティブでの停止
    Input_ProcessJoypadVibration();
    return 0;
}

// ------------------------------------------------------------------------------------------------
// メインウインドウのタイトルを変更する
// ------------------------------------------------------------------------------------------------
int SetMainWindowText(const char* WindowText)
{
    if (WindowText == nullptr) return -1;

    // 全体を UTF-16 に変換してから、保存先の大きさで切り捨てる
    const int SrcFormat = GetUseCharCodeFormat();
    const int Bytes = ConvString(WindowText, -1, SrcFormat, nullptr, BUFFERBYTES_CANCEL, DX_CHARCODEFORMAT_UTF16LE);
    if (Bytes <= 0) return -1;

    std::vector<wchar_t> Buffer(Bytes / sizeof(wchar_t) + 1, L'\0');
    ConvString(WindowText, -1, SrcFormat, reinterpret_cast<char*>(Buffer.data()), Buffer.size() * sizeof(wchar_t), DX_CHARCODEFORMAT_UTF16LE);

    CopyWindowText(Buffer.data());
    g_EnableWindowText = TRUE;

    // ウィンドウがまだ無い場合は、保存だけする
    if (g_MainWindowHandle != nullptr) SetWindowTextW(g_MainWindowHandle, g_WindowText);
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 使用するアイコンの ID をセットする
// ------------------------------------------------------------------------------------------------
int SetWindowIconID(int ID)
{
    g_IconID = ID;

    if (g_MainWindowHandle != nullptr) ApplyWindowIcon();
    return 0;
}

// ------------------------------------------------------------------------------------------------
// ディスプレイの数を取得する
// ------------------------------------------------------------------------------------------------
int GetDisplayNum(void)
{
    SetupDisplayInfo();
    return (int)g_Displays.size();
}

// ------------------------------------------------------------------------------------------------
// ディスプレイのデスクトップ上での矩形位置などを取得する
// ------------------------------------------------------------------------------------------------
int GetDisplayInfo(int DisplayIndex, int* DesktopRectX, int* DesktopRectY, int* DesktopSizeX, int* DesktopSizeY, int* IsPrimary, int* DesktopRefreshRate)
{
    const DisplayData* Display = GetDisplayData(DisplayIndex);
    if (Display == nullptr) return -1;

    const RECT& Rect = Display->DesktopRect;
    if (DesktopRectX)       *DesktopRectX       = Rect.left;
    if (DesktopRectY)       *DesktopRectY       = Rect.top;
    if (DesktopSizeX)       *DesktopSizeX       = Rect.right - Rect.left;
    if (DesktopSizeY)       *DesktopSizeY       = Rect.bottom - Rect.top;
    if (IsPrimary)          *IsPrimary          = Display->IsPrimary;
    if (DesktopRefreshRate) *DesktopRefreshRate = Display->DesktopRefreshRate;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 変更可能なディスプレイモードの数を取得する
// ------------------------------------------------------------------------------------------------
int GetDisplayModeNum(int DisplayIndex)
{
    const DisplayData* Display = GetDisplayData(DisplayIndex);
    if (Display == nullptr) return -1;
    return (int)Display->Modes.size();
}

// ------------------------------------------------------------------------------------------------
// 変更可能なディスプレイモードの情報を取得する
// ------------------------------------------------------------------------------------------------
DISPLAYMODEDATA GetDisplayMode(int ModeIndex, int DisplayIndex)
{
    const DISPLAYMODEDATA ErrorResult = { -1, -1, -1, -1 };

    const DisplayData* Display = GetDisplayData(DisplayIndex);
    if (Display == nullptr) return ErrorResult;
    if (ModeIndex < 0 || ModeIndex >= (int)Display->Modes.size()) return ErrorResult;
    return Display->Modes[ModeIndex];
}

// ------------------------------------------------------------------------------------------------
// ディスプレイの最大解像度を取得する
// ------------------------------------------------------------------------------------------------
int GetDisplayMaxResolution(int* SizeX, int* SizeY, int DisplayIndex)
{
    const DisplayData* Display = GetDisplayData(DisplayIndex);
    if (Display == nullptr) return -1;

    // 面積が最大のモード( 同じ面積なら、先にある方 )
    int MaxSizeX = 0;
    int MaxSizeY = 0;
    for (const DISPLAYMODEDATA& Mode : Display->Modes)
    {
        if (Mode.Width * Mode.Height > MaxSizeX * MaxSizeY)
        {
            MaxSizeX = Mode.Width;
            MaxSizeY = Mode.Height;
        }
    }

    if (SizeX != nullptr) *SizeX = MaxSizeX;
    if (SizeY != nullptr) *SizeY = MaxSizeY;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// フルスクリーンモード時の解像度モードを設定する
// ------------------------------------------------------------------------------------------------
int SetFullScreenResolutionMode(int ResolutionMode)
{
    // 今までと設定が同じ場合は、何もしない
    if (g_FullScreenResolutionMode == ResolutionMode) return 0;

    g_FullScreenResolutionMode = ResolutionMode;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// フルスクリーン解像度モードを取得する( 本家は、実際に使うモードをフルスクリーンへの切り替えで決める。今はフルスクリーンが無いので設定値と同じ )
// ------------------------------------------------------------------------------------------------
int GetFullScreenResolutionMode(int* ResolutionMode, int* UseResolutionMode)
{
    if (ResolutionMode != nullptr) *ResolutionMode = g_FullScreenResolutionMode;
    if (UseResolutionMode != nullptr) *UseResolutionMode = g_FullScreenResolutionMode;
    return 0;
}

int GetUseFullScreenResolutionMode(void)
{
    return g_FullScreenResolutionMode;
}

// ------------------------------------------------------------------------------------------------
// フルスクリーンモードで使っているディスプレイモード( フルスクリーンは枠なしウインドウで、モニターの設定は変えないので、常にエラー値 )
// ------------------------------------------------------------------------------------------------
DISPLAYMODEDATA GetFullScreenUseDisplayMode(void)
{
    const DISPLAYMODEDATA ErrorResult = { -1, -1, -1, -1 };
    return ErrorResult;
}

// ------------------------------------------------------------------------------------------------
// 画面モード変更時にグラフィックスシステムをリセットするかの設定( ChangeWindowMode で使う )
// ------------------------------------------------------------------------------------------------
int SetChangeScreenModeGraphicsSystemResetFlag(int Flag)
{
    g_ChangeScreenModeResetFlag = Flag ? TRUE : FALSE;
    return 0;
}

int Window_GetChangeScreenModeResetFlag(void)
{
    return g_ChangeScreenModeResetFlag;
}

// ------------------------------------------------------------------------------------------------
// 通常使用しない( 本家も何もしない )
// ------------------------------------------------------------------------------------------------
int SetWindowDrawRect(const RECT* /* DrawRect */)
{
    return 0;
}

// ------------------------------------------------------------------------------------------------
// ウインドウを表示するディスプレイを設定する( 今は、値を保存するだけ )
// ------------------------------------------------------------------------------------------------
int SetUseDisplayIndex(int Index)
{
    SetupDisplayInfo();

    // 負の値は、カーソルがあるディスプレイにする( 本家は Windows 以外では 0 )
    if (Index < 0)
    {
#ifdef _WIN32
        POINT MousePos;
        GetCursorPos(&MousePos);

        int i;
        for (i = 0; i < (int)g_Displays.size(); i++)
        {
            const RECT& Rect = g_Displays[i].DesktopRect;
            if (Rect.left <= MousePos.x && MousePos.x < Rect.right &&
                Rect.top <= MousePos.y && MousePos.y < Rect.bottom)
            {
                break;
            }
        }
        if (i != (int)g_Displays.size()) Index = i;
#else
        Index = 0;
#endif
    }

    if (Index < 0 || Index >= (int)g_Displays.size()) return -1;

    g_ValidUseDisplayIndex = TRUE;
    g_UseDisplayIndex = Index;
    return 0;
}

int Window_GetUseDisplayIndex(void)
{
    return g_ValidUseDisplayIndex ? g_UseDisplayIndex : -1;
}

// ------------------------------------------------------------------------------------------------
// フルスクリーンモード時の画面拡大モードを設定する
// ------------------------------------------------------------------------------------------------
int SetFullScreenScalingMode(int ScalingMode, int FitScaling)
{
    g_FullScreenScalingMode = ScalingMode;
    g_FullScreenFitScaling = FitScaling;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 画面のフルスクリーンアンチエイリアスモードを設定する( 設定できるのは初期化前のみ )
// ------------------------------------------------------------------------------------------------
int SetFullSceneAntiAliasingMode(int Samples, int Quality)
{
    if (DxLib_InitializeFlag == TRUE) return 0;

    g_FSAASamples = Samples;
    g_FSAAQuality = Quality;
    return 0;
}


// ------------------------------------------------------------------------------------------------
// クリップボード（GLFW は UTF-8）
// ------------------------------------------------------------------------------------------------
// 本家の CL_strcpy_s と同じコピー（Unit はコード単位のバイト数。文字の途中でも、単位で切る）
static void CopyClipboardString(char* Dest, size_t DestBytes, const char* Src, size_t Unit)
{
    if (DestBytes < Unit) return;

    size_t i;
    for (i = 0; i * Unit < DestBytes - Unit; i++)
    {
        if (std::memcmp(Src + i * Unit, "\0\0\0\0", Unit) == 0) break;
        std::memcpy(Dest + i * Unit, Src + i * Unit, Unit);
    }
    std::memset(Dest + i * Unit, 0, Unit);
}

// 今の文字コード形式の、コード単位のバイト数
static size_t GetClipboardUnitSize(int Format)
{
    if (Format == DX_CHARCODEFORMAT_UTF16LE || Format == DX_CHARCODEFORMAT_UTF16BE) return 2;
    if (Format == DX_CHARCODEFORMAT_UTF32LE || Format == DX_CHARCODEFORMAT_UTF32BE) return 4;
    return 1;
}

int GetClipboardText(char* DestBuffer, int DestBufferBytes)
{
    const char* Text = glfwGetClipboardString(nullptr);
    if (Text == nullptr) return -1;

    const int Format = GetUseCharCodeFormat();
    const int Bytes = ConvString(Text, -1, DX_CHARCODEFORMAT_UTF8, nullptr, BUFFERBYTES_CANCEL, Format);
    if (Bytes <= 0) return -1;
    if (DestBuffer == nullptr) return Bytes;

    std::vector<char> Converted(static_cast<size_t>(Bytes), 0);
    ConvString(Text, -1, DX_CHARCODEFORMAT_UTF8, Converted.data(), Converted.size(), Format);

    const size_t DestBytes = DestBufferBytes >= 0 ? static_cast<size_t>(DestBufferBytes) : Converted.size();
    CopyClipboardString(DestBuffer, DestBytes, Converted.data(), GetClipboardUnitSize(Format));
    return 0;
}

// SrcLength はコード単位の数（-1 でヌル終端まで）
static int StoreClipboardText(const char* Text, int SrcLength)
{
    const int Format = GetUseCharCodeFormat();
    const int Bytes = ConvString(Text, SrcLength, Format, nullptr, BUFFERBYTES_CANCEL, DX_CHARCODEFORMAT_UTF8);
    if (Bytes <= 0) return -1;

    std::vector<char> Utf8(static_cast<size_t>(Bytes), 0);
    ConvString(Text, SrcLength, Format, Utf8.data(), Utf8.size(), DX_CHARCODEFORMAT_UTF8);
    glfwSetClipboardString(nullptr, Utf8.data());
    return 0;
}

int SetClipboardText(const char* Text)
{
    if (Text == nullptr) return -1;
    return StoreClipboardText(Text, -1);
}

int SetClipboardTextWithStrLen(const char* Text, size_t TextLength)
{
    if (Text == nullptr || TextLength > static_cast<size_t>(INT_MAX)) return -1;
    return StoreClipboardText(Text, static_cast<int>(TextLength));
}










