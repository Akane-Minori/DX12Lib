#include "window.h"
#include "../system/system_internal.h"
#include "../system/charcode/charcode.h"
#include "window_internal.h"
#include "input/input_internal.h"

#define GLFW_EXPOSE_NATIVE_WIN32
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <GLFW/glfw3native.h>

#include <vector>
#include <cwchar>
#include <cstring>
#include <climits>


GLFWwindow* g_pWindow;

// フルスクリーン関係の設定値( フルスクリーン対応時に使う。今は保存するだけ )
static int g_FullScreenResolutionMode = DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW;
static int g_ChangeScreenModeResetFlag = TRUE;               // 画面モード変更時にリセットするか( 本家の初期値はリセットする )
static int g_ValidUseDisplayIndex = FALSE;                  // g_UseDisplayIndex が有効か
static int g_UseDisplayIndex = 0;                           // SetUseDisplayIndex で設定したディスプレイの番号
static int g_FullScreenScalingMode = DX_FSSCALINGMODE_BILINEAR;
static int g_FullScreenFitScaling = FALSE;
static int g_FSAASamples = 0;
static int g_FSAAQuality = 0;

// ウインドウのタイトルとアイコン
#define WINDOW_TEXT_LENGTH  (256)           // タイトルのバッファの大きさ( ヌル文字を含む )
#define WIN_DEFAULT_TITLE   L"DxLib"        // タイトルが未設定のときに使う名前

static wchar_t g_WindowText[WINDOW_TEXT_LENGTH];
static int g_EnableWindowText = FALSE;      // SetMainWindowText が呼ばれたか
static int g_IconID = 0;

// ディスプレイの情報( 最初に必要になったときに調べる )
struct DisplayData
{
    int IsPrimary;
    RECT DesktopRect;                       // デスクトップ上でのモニタ領域
    int DesktopRefreshRate;
    wchar_t Name[CCHDEVICENAME];
    std::vector<DISPLAYMODEDATA> Modes;     // 変更可能なディスプレイモード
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
// ウィンドウ作成
// ------------------------------------------------------------------------------------------------
int Window_Init()
{
    if (!glfwInit()) return -1;

    // glfwInit で DPI の扱いが変わるので、それより前に調べた情報は捨てる
    ReleaseDisplayInfo();

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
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
    g_MainWindowHandle = nullptr;       // 壊したウィンドウを、設定の関数が触らないようにする
    glfwTerminate();
    ReleaseDisplayInfo();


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

    Input_ProcessJoypadChange();        // 接続が変わっていたら、ジョイパッドを調べ直す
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
// フルスクリーンモードで使っているディスプレイモード( 本家は、ウインドウモードならエラー値。今は常にウインドウモード )
// ------------------------------------------------------------------------------------------------
DISPLAYMODEDATA GetFullScreenUseDisplayMode(void)
{
    const DISPLAYMODEDATA ErrorResult = { -1, -1, -1, -1 };
    return ErrorResult;
}

// ------------------------------------------------------------------------------------------------
// 画面モード変更時にグラフィックスシステムをリセットするかの設定( 今は、値を保存するだけ )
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
