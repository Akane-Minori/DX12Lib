#include "system.h"
#include "system_internal.h"
#include "graphic/graphic_internal.h"
#include "graphic/image/image_internal.h"
#include "graphic/image/image.h"

#include "../window/window_internal.h"
#include <wrl/client.h>

#include "../graphic/screen/screen.h"
#include "../graphic/3d/camera/camera_internal.h"
#include "../graphic/3d/light/light_internal.h"
#include "../graphic/3d/polygon/vertex_buffer_internal.h"
#include "../graphic/draw_setting/draw_setting_internal.h"

#include "../sound/sound_internal.h"

#include "../window/window.h"
// ProcessActKeyInput
#include "../window/input/input.h"
#include "handle/handle.h"
#include "handle/handle_internal.h"
#include "handle/async_loader_internal.h"
#include "log/log.h"

#include <thread>
#include <chrono>
#include <mmsystem.h>
#include <intrin.h>
#include <cstring>

int DxLib_InitializeFlag;
int DxLib_RunInitializeFlag;

int NotWinFlag;
int NotDrawFlag;
int NotSoundFlag;
int NotInputFlag;

int EndRequestFlag;
int ASyncLoadFlag;

// timeBeginPeriod を呼んだかどうか（timeEndPeriod と対にするため）
static int g_TimerPeriodSetFlag = FALSE;


int g_WindowWidth = DEFAULT_SCREEN_SIZE_X;
int g_WindowHeight = DEFAULT_SCREEN_SIZE_Y;
HWND g_MainWindowHandle;



// ------------------------------------------------------------------------------------------------
// ウィンドウサイズの事前設定
// ------------------------------------------------------------------------------------------------
// SetGraphMode で指定された色ビット深度( 0：未設定 )
static int g_ColorBitDepth = 0;
// SetEmulation320x240 の値( 保存するだけ )
static int g_Emulation320x240Flag = FALSE;
// SetGraphMode で指定されたリフレッシュレート( 変更の判定にだけ使う )
static int g_RefreshRate = 0;

int SetGraphMode(int ScreenSizeX, int ScreenSizeY, int ColorBitDepth, int RefreshRate)
{
    const bool sizeChanged = g_WindowWidth != ScreenSizeX || g_WindowHeight != ScreenSizeY;
    // 本家は、大きさが同じでも、色ビット深度かリフレッシュレートが変われば、画面モードを変更する
    const int newDepth = ColorBitDepth == 0 ? DEFAULT_COLOR_BITDEPTH : ColorBitDepth;
    const bool modeChanged = sizeChanged || GetColorBitDepth() != newDepth || g_RefreshRate != RefreshRate;
    g_WindowWidth = ScreenSizeX;
    g_WindowHeight = ScreenSizeY;
    g_ColorBitDepth = ColorBitDepth;
    g_RefreshRate = RefreshRate;
    // 射影行列の aspect の省略値( 本家の Graphics_Screen_SetMainScreenSize と同じ )
    SetMathScreenSize(ScreenSizeX == 0 ? DEFAULT_SCREEN_SIZE_X : ScreenSizeX, ScreenSizeY == 0 ? DEFAULT_SCREEN_SIZE_Y : ScreenSizeY);
    // 初期化後に画面の大きさを変えたら、ウインドウと裏画面も変える( 本家と同じ )
    if (DxLib_InitializeFlag == TRUE && sizeChanged)
    {
        Window_ApplyGraphMode();
        // 画面の大きさが変わったら、カメラを既定の状態にする( 本家は SetDrawScreen をやり直す )
        Camera_SetupDefault();
    }
    // ハンドルを削除しない設定なら、画面モードの変更で復元する( 本家と同じ )
    if (DxLib_InitializeFlag == TRUE && modeChanged && !Window_GetChangeScreenModeResetFlag())
    {
        RunRestoreShred();
    }
    // RefreshRate は、画面モードには今のところ反映しない(将来のフルスクリーン対応時に使用予定)
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 画面の色ビット深度を取得する( 本家と同じ：SetGraphMode で指定が無ければ DEFAULT_COLOR_BITDEPTH )
// ------------------------------------------------------------------------------------------------
int GetColorBitDepth(void)
{
    return g_ColorBitDepth == 0 ? DEFAULT_COLOR_BITDEPTH : g_ColorBitDepth;
}

// ------------------------------------------------------------------------------------------------
// 320x240 の画面でエミュレーションするかを設定する( 本家と同じ：初期化後は -1。TRUE なら、画面を 320x240 にする )
// ------------------------------------------------------------------------------------------------
int SetEmulation320x240(int Flag)
{
	// 本家は、拡大の方式も NEAREST にするが、こちらにはフルスクリーンの拡大の設定が無い
    if (DxLib_InitializeFlag == TRUE) return -1;
    g_Emulation320x240Flag = Flag;
    if (Flag != FALSE) SetGraphMode(320, 240, g_ColorBitDepth);
    return 0;
}


// ------------------------------------------------------------------------------------------------
// メッセージ処理（本家の ProcessMessage。本家は DxSystem にある）
// ------------------------------------------------------------------------------------------------
int ProcessMessage(void)
{
    for (;;)
    {
        // ウィンドウのイベントを処理して、終了要求（ウィンドウを閉じる）が出ていたら -1 を返す
        if (Window_ProcessEvents() != 0)
        {
            return -1;
        }

        // 終了要求が出ていないときは、サウンドの周期的な処理、削除リクエスト、非同期読み込みの依頼を処理する
        // 再生が終わった「自動削除」のサウンドハンドルを削除する
        Sound_ProcessPlayFinishDelete();
        // アクティブな入力ハンドルの編集（本家と同じく、ここで呼ぶ）
        ProcessActKeyInput();
        DeleteRequestHandleDelete(0);
        AsyncLoader_ProcessMainThreadRequests();

        // LoadPauseGraph の画像を出す( 本家の WM_ACTIVATE と WM_PAINT の DrawBackGraph )
        GraphicImage_PauseGraphUpdate();

        // 非アクティブの間は、ここで待つ（SetAlwaysRunFlag が FALSE のとき。本家と同じ）
        if (!Window_IsStopRequired()) return 0;
        Window_WaitEvents();
    }
}

// ------------------------------------------------------------------------------------------------
// 指定の時間だけ処理をとめる
// ------------------------------------------------------------------------------------------------
int WaitTimer(int WaitTime)
{
	const std::chrono::steady_clock::time_point endTime =
		std::chrono::steady_clock::now() + std::chrono::milliseconds(WaitTime);

	// 4msec前までは、メッセージ処理をしながら寝る
	if (WaitTime > 4)
	{
		const std::chrono::steady_clock::time_point sleepEndTime = endTime - std::chrono::milliseconds(4);
		while (std::chrono::steady_clock::now() < sleepEndTime)
		{
			// ウィンドウが閉じられた場合は即座に終了
			if (ProcessMessage() != 0)
			{
				return 0;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}

	// 4msec以下の分は、正確に待つ
	while (std::chrono::steady_clock::now() < endTime)
	{
	}

	return 0;
}


// ------------------------------------------------------------------------------------------------
// 指定の時間（ミリ秒）だけスレッドを眠らせる（本家の NS_SleepThread。メッセージ処理はしない）
// ------------------------------------------------------------------------------------------------
int SleepThread(int WaitTime)
{
	if (WaitTime < 0) WaitTime = 0;
	std::this_thread::sleep_for(std::chrono::milliseconds(WaitTime));
	return 0;
}

// ------------------------------------------------------------------------------------------------
// ディスプレイの垂直同期信号を、指定の回数だけ待つ( 本家の D3D11 と同じく、常に 0 )
// ------------------------------------------------------------------------------------------------
int WaitVSync(int SyncNum)
{
	if (g_pSwapChain == nullptr) return 0;

	// ウィンドウが今ある画面( モニター )を調べて待つ
	Microsoft::WRL::ComPtr<IDXGIOutput> pOutput;
	if (FAILED(g_pSwapChain->GetContainingOutput(&pOutput))) return 0;

	for (int i = 0; i < SyncNum; i++)
	{
		pOutput->WaitForVBlank();
	}
	return 0;
}


// ＤＸライブラリの初期化が完了しているかどうかを取得する( TRUE:完了している )
int DxLib_IsInit(void)
{
	return DxLib_InitializeFlag;
}

// ------------------------------------------------------------------------------------------------
// CRC32 のハッシュ値（一般的な CRC-32。本家は本体が分からないので、同じ値かは確認していない）
// ------------------------------------------------------------------------------------------------
unsigned int HashCRC32(const void* SrcData, size_t SrcDataSize)
{
	// SrcData が NULL のときは 0
	if (SrcData == nullptr) return 0;

	const unsigned char* data = static_cast<const unsigned char*>(SrcData);
	unsigned int crc = 0xffffffffu;
	for (size_t i = 0; i < SrcDataSize; i++)
	{
		crc ^= data[i];
		for (int bit = 0; bit < 8; bit++)
		{
			crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
		}
	}
	return crc ^ 0xffffffffu;
}


// ------------------------------------------------------------------------------------------------
// ログ出力( 本家の Log.txt と同じ形式で、実際に行った処理を書く )
// ------------------------------------------------------------------------------------------------
// システムの情報を書く( 本家の OutSystemInfo 相当 )
static void OutSystemInfo()
{
    LogFileFmtAdd("システムの情報を出力します");
    LogFileTabAdd();

    LogFileFmtAdd("ＤＸライブラリ互換 DX12Lib ( 本家 Ver3.24f 準拠 )");

    SYSTEM_INFO sysInfo = {};
    GetSystemInfo(&sysInfo);
    LogFileFmtAdd("論理プロセッサの数 : %d", (int)sysInfo.dwNumberOfProcessors);

    // OS の版( RtlGetVersion は、互換モードの影響を受けない )
    {
        typedef LONG(WINAPI* RtlGetVersionFunc)(PRTL_OSVERSIONINFOW);
        RTL_OSVERSIONINFOW info = {};
        info.dwOSVersionInfoSize = sizeof(info);
        const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        const RtlGetVersionFunc func = ntdll != nullptr ? (RtlGetVersionFunc)GetProcAddress(ntdll, "RtlGetVersion") : nullptr;
        if (func != nullptr && func(&info) == 0)
        {
            if (info.dwMajorVersion == 10 && info.dwBuildNumber >= 22000) LogFileFmtAdd("ＯＳ  Windows11 ( Build %d  )", (int)info.dwBuildNumber);
            else if (info.dwMajorVersion == 10) LogFileFmtAdd("ＯＳ  Windows10 ( Build %d  )", (int)info.dwBuildNumber);
            else LogFileFmtAdd("ＯＳ  Windows %d.%d ( Build %d  )", (int)info.dwMajorVersion, (int)info.dwMinorVersion, (int)info.dwBuildNumber);
        }
    }

    // CPU の動作速度( レジストリの値 )
    {
        DWORD mhz = 0, size = sizeof(mhz);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", RRF_RT_REG_DWORD, nullptr, &mhz, &size) == ERROR_SUCCESS)
            LogFileFmtAdd("現時点のＣＰＵ動作速度：大体%.2fGHz", mhz / 1000.0);
    }

    LogFileFmtAdd(IsProcessorFeaturePresent(PF_MMX_INSTRUCTIONS_AVAILABLE) ? "ＭＭＸ命令を使用します" : "ＭＭＸ命令は使用できません");
    LogFileFmtAdd(IsProcessorFeaturePresent(PF_XMMI_INSTRUCTIONS_AVAILABLE) ? "ＳＳＥ命令が使用可能です" : "ＳＳＥ命令は使用できません");
    LogFileFmtAdd(IsProcessorFeaturePresent(PF_XMMI64_INSTRUCTIONS_AVAILABLE) ? "ＳＳＥ２命令が使用可能です" : "ＳＳＥ２命令は使用できません");

    // CPU のベンダ名と名前( CPUID )
    {
        int r[4] = {};
        __cpuid(r, 0);
        char vendor[13] = {};
        memcpy(vendor, &r[1], 4);
        memcpy(vendor + 4, &r[3], 4);
        memcpy(vendor + 8, &r[2], 4);
        LogFileFmtAdd("ＣＰＵベンダ：%s", vendor);

        __cpuid(r, (int)0x80000000);
        if ((unsigned int)r[0] >= 0x80000004u)
        {
            char brand[49] = {};
            for (int i = 0; i < 3; i++)
            {
                __cpuid(r, (int)(0x80000002 + i));
                memcpy(brand + i * 16, r, 16);
            }
            const char* name = brand;
            while (*name == ' ') name++;
            LogFileFmtAdd("ＣＰＵ名：%s", name);
        }
    }

    LogFileTabSub();
}

// メモリとタイマーの情報を書く
static void OutMemoryAndTimerInfo()
{
    MEMORYSTATUSEX memory = {};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory))
        LogFileFmtAdd("メモリ総量:%.2fMB  空きメモリ領域:%.2fMB ", memory.ullTotalPhys / 1048576.0, memory.ullAvailPhys / 1048576.0);

    LARGE_INTEGER frequency = {};
    LogFileFmtAdd("タイマーの精度を検査します");
    if (QueryPerformanceFrequency(&frequency) && frequency.QuadPart != 0)
        LogFileFmtAdd(" パフォーマンスカウンターを使用します タイマー精度 : %f KHz ", frequency.QuadPart / 1000.0);
}

// ------------------------------------------------------------------------------------------------
// DX12Libの初期化
// ------------------------------------------------------------------------------------------------
int DX12Lib_Init()
{
    // 既に初期化済みの場合は何もせず終了


    // 初期化中フラグを立てる
    DxLib_RunInitializeFlag = TRUE;

    // ログファイルの初期化( 本家と同じ：初期化の開始を書く。Log.txt は、ここで作られる )
    LogFileFmtAdd("ＤＸライブラリの初期化処理開始");
    LogFileTabAdd();

    // システムの情報
    OutSystemInfo();

    // タイマーの精度を 1ms にする（WaitTimer の 1ms スリープが、本来の時間で戻るようにする）
    if (g_TimerPeriodSetFlag == FALSE && timeBeginPeriod(1) == TIMERR_NOERROR)
    {
        g_TimerPeriodSetFlag = TRUE;
    }

    // 乱数の初期値を、現在の時間で設定する（本家と同じ）
    srandMT(static_cast<unsigned int>(GetNowCount(FALSE)));

    // ハンドル管理と非同期ローダーの初期化（メインスレッドは、今のスレッド）
    HandleManager_SetMainThread();
    if (AsyncLoader_Initialize(std::this_thread::get_id()) == -1)
    {
        LogFileFmtAdd("非同期読み込み処理の初期化...失敗");
        goto ERROR_DX;
    }
    LogFileFmtAdd("非同期読み込み処理の初期化...成功");

    // メモリとタイマーの情報
    OutMemoryAndTimerInfo();

    // QuitMessage を飛ばしたフラグを倒す
    // QuitMessageFlag = FALSE;

    // DxSysData の共通初期化処理
    

    // キャラクターコード関係の初期化を行う
    

    // DxBaseFunc の初期化
    

    // 使用する文字セットをセット


    // Theora 用の初期化
	// TheoraDecode_GrobalInitialize();

    // ストリームデータ読み込み制御用ポインタ構造体のデフォルト値をセット

    // カレントディレクトリ保存

    // ログファイルの初期化


	// フルスクリーンモードの場合は指定の画面解像度が使用可能かどうかを調べる
	/*
	if (WinData.WindowModeFlag == FALSE && NS_GetUseFullScreenResolutionMode() != DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW)
	{
		int Num, i, Width, Height, ColorBitDepth;
		int Use32BitColor = FALSE;
		int DisplayIndex;
		DISPLAYMODEDATA Mode;

	SCREENMODECHECK:
		ColorBitDepth = GetColorBitDepth();
		GetDrawScreenSize(&Width, &Height);

		// 設定されている画面設定を表示

		// 画面情報がセットアップされていなかったらセットアップ
		if (GSYS.Screen.DisplayInfo == NULL)
		{
			Graphics_SetupDisplayInfo_PF();
		}

		DisplayIndex = GSYS.Screen.ValidUseDisplayIndex ? GSYS.Screen.UseDisplayIndex : GSYS.Screen.PrimaryDisplayIndex;

		Num = GetDisplayModeNum(DisplayIndex);
		for (i = 0; i < Num; i++)
		{
			Mode = GetDisplayMode(i, DisplayIndex);
			//			DXST_LOGFILEFMT_ADDUTF16LE(( L"%dx%d %dbit color", Mode.Width, Mode.Height, Mode.ColorBitDepth ) ) ;
			if (Mode.Width == Width && Mode.Height == Height && ((Use32BitColor && Mode.ColorBitDepth == 32) || Mode.ColorBitDepth == ColorBitDepth))
				break;
		}
		if (i == Num)
		{
			// 対応している画面モードが無かった場合

			// 640x480 16bitがだめだった場合は 32bitを試してみる
			if (Width == 640 && Height == 480 && ColorBitDepth == 16)
			{
				// ソフトウェアレンダリングモードの場合はチェックする対象のみを 32bitにする
				if (GSYS.Setting.NotUseHardware)
				{
					Use32BitColor = TRUE;
				}
				else
				{
					NS_SetGraphMode(Width, Height, 32, GSYS.Screen.MainScreenRefreshRate);
				}
				goto SCREENMODECHECK;
			}
		}
	}
	*/

	// 24ビットカラーチェック
	if (NotWinFlag == FALSE)
	{
		int CrBitNum;

		/*
		// 現在の画面モードでの色の数を取得
		{
			HDC hdc;
			hdc = WinAPIData.Win32Func.GetDCFunc(NULL);
			CrBitNum = WinAPIData.Win32Func.GetDeviceCapsFunc(hdc, PLANES) * WinAPIData.Win32Func.GetDeviceCapsFunc(hdc, BITSPIXEL);
			WinAPIData.Win32Func.ReleaseDCFunc(NULL, hdc);
		}

		if ((CrBitNum == 24 && (WinData.WindowModeFlag == TRUE || GetUseFullScreenResolutionMode() == DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW)) ||
			(GetColorBitDepth() == 24))
		{
			DXST_LOGFILE_TABSUB;
			// 初期化処理失敗
			return -1;
		}
		*/
	}


	// パフォーマンスカウンター情報の初期化
	{
		// パフォーマンスカウンターの周波数を取得する
		// WinAPIData.Win32Func.QueryPerformanceFrequencyFunc((LARGE_INTEGER*)&WinData.PerformanceTimerFrequency);

		// 使えるかどうかを保存しておく
		// WinData.PerformanceTimerFlag = WinData.PerformanceTimerFrequency != 0;
	}

	// システムログを出力
	// OutSystemInfo();

	// デフォルトのグラフィック復元関数を登録
	// SetRestoreGraphCallback(NULL);

	// 各処理系の初期化
	// ＣＯＭの初期化
	// InitializeCom();
	// ウインドウ関係の初期化
	if (Window_Init() == -1) goto ERROR_DX;





	if (NotInputFlag == FALSE)
	{
		// 入力システムの初期化
		// if (InitializeInputSystem() == -1) goto ERROR_DX;
	}

	if (NotSoundFlag == FALSE)
	{
		if (Sound_Init() == -1) goto ERROR_DX;
	}
	if (NotDrawFlag == FALSE)
	{

		// InitializeMovieManage();


		if (DirectX_Init() == -1) goto ERROR_DX;

		// GetFPS の値を安定させるために、ScreenFlip を 6 回実行する( 本家と同じ )
		for (int i = 0; i < 6; i++)
		{
			ClearDrawScreen();
			ScreenFlip();
		}
	}
	// 文字コードバッファの初期化
	// InitializeInputCharBuf();

	// 非同期読み込みのワーカーを作る
	if (AsyncLoader_Setup(static_cast<int>(std::thread::hardware_concurrency())) == -1) goto ERROR_DX;

	// 待ちループの中でも、ウィンドウのメッセージを処理できるようにする
	AsyncLoader_SetMessageFunction(ProcessMessage);

	// ＤＸライブラリ初期化完了フラグをたてる
	DxLib_InitializeFlag = TRUE;


	// フルスクリーンモードだった場合ウインドウを最前面に持ってくる
	/*
	if ((WinData.WindowModeFlag == FALSE && NS_GetUseFullScreenResolutionMode() != DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW) && WinData.UserWindowFlag == FALSE)
		SetAbsoluteForegroundWindow(WinData.MainWindow);
	*/

	// ログ出力処理の初期化を行う

	// カメラの設定を初期値にする( 既定のカメラは、次の SetDrawScreen で作る )
	Camera_Initialize();
	if (Light_Initialize() == -1) goto ERROR_DX;
	if (VertexBuffer_Initialize() == -1) goto ERROR_DX;
	if (Shader_Initialize() == -1) goto ERROR_DX;

	// 描画先の変更
	SetDrawScreen(DX_SCREEN_BACK);
	SetDrawScreen(DX_SCREEN_FRONT);

	if (NotDrawFlag == FALSE)
	{
		/*
		// モデルバージョン１の初期化
		if (MV1Initialize() < 0)
		{
			goto ERROR_DX;
		}
		*/

		// Spine関連の初期化
		
	}

	// 初期化中フラグを倒す
	DxLib_RunInitializeFlag = FALSE;

	// ウインドウのサイズが有効かどうかのフラグを倒すリクエストがされていたらフラグを倒す
	/*
	if (WindowSizeValidResetRequest == TRUE)
	{
		WindowSizeValid = FALSE;
	}
	*/

	LogFileTabSub();
	LogFileFmtAdd("ＤＸライブラリの初期化処理終了");

	// 終了
	return 0;

ERROR_DX:
	// ( DX12Lib_End がログファイルを閉じるので、失敗の行は先に書く )
	LogFileTabSub();
	LogFileFmtAdd("ＤＸライブラリの初期化処理失敗");
	DX12Lib_End();

	// 初期化中フラグを倒す
	DxLib_RunInitializeFlag = FALSE;

	return -1;
}

// ------------------------------------------------------------------------------------------------
// 終了処理（DxLibのDxLib_End相当）
// ------------------------------------------------------------------------------------------------
int DX12Lib_End()
{
    // 非同期読み込みを止める（DirectX などを片付ける前に行う）
    // 新しい非同期読み込みを受け付けない
    ASyncLoadFlag = FALSE;
    // 終了時は、ウィンドウが閉じられていて ProcessMessage が -1 を返すので、待ちには使わない
    AsyncLoader_SetMessageFunction(nullptr);
    // 全ての非同期読み込みが終わるまで待つ
    WaitHandleASyncLoadAll();
    // 削除リクエストを全て処理する
    DeleteRequestHandleDelete(TRUE);

    // 音を止めてから、他を片付ける
    LogFileAdd("サウンド関連の終了処理... ");
    Sound_End();
    LogFileFmtAdd("完了");
    LogFileAdd("DirectX12 関連の終了処理... ");
    Light_Terminate();
    Shader_Terminate();
    VertexBuffer_Terminate();
    DirectX_End();
    LogFileFmtAdd("完了");
    // ワーカーを終了させる
    AsyncLoader_Close();
    AsyncLoader_Terminate();
    Window_End();

    // タイマーの精度を元に戻す（初期化に失敗してここへ来た場合も、対にして戻す）
    if (g_TimerPeriodSetFlag == TRUE)
    {
        timeEndPeriod(1);
        g_TimerPeriodSetFlag = FALSE;
    }

    // ログファイルの後始末（次に書くときは、ファイルを作り直す）
    LogFileTerminate();


	// 既に終了処理が行われているか、そもそも初期化されていない場合は何もしない
	if (DxLib_InitializeFlag == FALSE) return 0;

	// SETUP_WIN_API

#ifndef DX_NON_ASYNCLOAD
		/*
		// 非同期読み込みをしない
		NS_SetUseASyncLoadFlag(FALSE);

	// 全ての非同期読み込みの終了待ち
	while (NS_GetASyncLoadNum() > 0)
	{
		// 削除リクエストが来ているハンドルを削除する
		DeleteRequestHandleDelete(FALSE);

		// メインスレッドが処理する非同期読み込みの処理を行う
		ProcessASyncLoadRequestMainThread();
		Thread_Sleep(1);
	}
	*/

	// 削除リクエストが来ているハンドルを全て削除する
	// DeleteRequestHandleDelete(TRUE);
// DX_NON_ASYNCLOAD
#endif

	// WinData.AltF4_EndFlag = 1;


	// 各処理系の終了
#if !defined( DX_NON_LOG ) && !defined( DX_NON_PRINTF_DX )
	// TerminateLog();			// ログ処理の後始末
#endif

#ifndef DX_NON_NETWORK
#if 0
	// HTTP_Terminate();			// HTTP 関係の処理の後始末を行う
#endif
	// TerminateNetWork();		// ＷｉｎＳｏｃｋｅｔｓ関係の終了
#endif


#ifndef DX_NON_SOUND
	// StopMusic();			// ＭＩＤＩが演奏されている状態の場合それを止める
// DX_NON_SOUND
#endif

#ifndef DX_NON_MODEL
	// MV1Terminate();			// モデルバージョン１の後始末
#if 0
	// NS_InitModel();			// モデルデータの削除
#endif
#endif

#ifndef DX_NON_GRAPHICS
	// Graphics_Terminate();
#endif

#ifndef DX_NON_MOVIE
	// TerminateMovieManage();
#endif

#ifndef DX_NON_INPUT
	// TerminateInputSystem();	// 入力システムの終了
// DX_NON_INPUT
#endif

#ifndef DX_NON_INPUTSTRING
	// TerminateInputCharBuf();
// DX_NON_INPUTSTRING
#endif

#ifndef DX_NON_SOUND
	// TerminateSoundSystem();	// サウンドシステムの後始末
	// TerminateSoundConvert();	// サウンド変換処理の終了
// DX_NON_SOUND
#endif

#ifndef DX_NON_WINDOW
	// TerminateWindow();			// Ｗｉｎｄｏｗ関係の終了処理
// DX_NON_WINDOW
#endif

	// TerminateCom();			// ＣＯＭの終了

	// ＤＸライブラリ初期化完了フラグを倒す
	DxLib_InitializeFlag = FALSE;

#ifndef DX_NON_WINDOW
	// ＱＵＩＴメッセージが来るまでループ
	// if (DxSysData.NotWinFlag == FALSE)
		// while (ProcessMessage() == 0 && WinData.QuitMessageFlag == FALSE && WinData.DestroyMessageCatchFlag == FALSE) {}

	// ウインドウクラスの登録を抹消
	// UnregisterClassWFunc(WinData.ClassName, WinData.Instance);

	// ウインドウ閉じ待ち
	/*
	while (DxSysData.NotWinFlag == FALSE && FindWindowWFunc(WinData.ClassName, NULL) == WinData.MainWindow)
	{
		WinAPIData.Win32Func.DestroyWindowFunc(WinData.MainWindow);
		WinAPIData.Win32Func.SleepFunc(100);
	}
	*/
// DX_NON_WINDOW
#endif

	// カレントディレクトリを元に戻す
	// DX_FSETDIR(WinData.CurrentDirectory);

	// アーカイブファイルアクセス用のデータの後始末
#ifndef DX_NON_DXA
	// DXA_DIR_Terminate();
#endif

#ifdef DX_USE_DXLIB_MEM_DUMP
	// メモリダンプを行う
	// NS_DxDumpAlloc();
#endif

#ifndef DX_NON_LOG
	// ログファイルの後始末
	// LogFileTerminate();
#endif

	// メモリの後始末を行う
	// MemoryTerminate();

	// WinAPI を解放する
	// ReleaseWinAPI();

	// 終了
	return 0;

}






// 読み込み処理系の関数で非同期読み込みを行うかどうかを設定する( 非同期読み込みに対応している関数のみ有効 )( TRUE:非同期読み込みを行う  FALSE:非同期読み込みを行わない( デフォルト ) )
int SetUseASyncLoadFlag(int Flag)
{
	ASyncLoadFlag = Flag;

	// 終了
	return 0;
}

// 読み込み処理系の関数で非同期読み込みを行うかどうかを取得する( 非同期読み込みに対応している関数のみ有効 )( TRUE:非同期読み込みを行う  FALSE:非同期読み込みを行わない( デフォルト ) )
int GetUseASyncLoadFlag(void)
{
	return GetASyncLoadFlag();
}

// 非同期読み込みを行うかどうかを取得する( TRUE:非同期読み込みを行う   FALSE:非同期読み込みを行わない )
int GetASyncLoadFlag(void)
{
	return ASyncLoadFlag ? TRUE : FALSE;
}

// ＤＸライブラリのウインドウ関連の機能を使用しないフラグ
int SetNotWinFlag(int Flag)
{
	if (Flag == TRUE) NotDrawFlag = TRUE;
	NotWinFlag = Flag;

	return 0;
}

// 描画機能を使うかどうかのフラグをセットする
int SetNotDrawFlag(int Flag)
{
	NotDrawFlag = Flag;

	return 0;
}

// 描画機能を使うかどうかのフラグを取得する
int GetNotDrawFlag(void)
{
	return NotDrawFlag;
}

// サウンド機能を使うかどうかのフラグをセットする
int SetNotSoundFlag(int Flag)
{
	NotSoundFlag = Flag;

	return 0;
}

// 入力状態取得機能を使うかどうかのフラグをセットする
int SetNotInputFlag(int Flag)
{
	NotInputFlag = Flag;

	return 0;
}

// 矩形のクリッピング( 本家 RectClipping と同じ式 )
int RectClipping(RECT* Rect, const RECT* ClippuRect)
{
	if (Rect == NULL || ClippuRect == NULL)
	{
		return -1;
	}

	if( Rect->left   > Rect->right        ) Rect->right  = Rect->left ;
	else if( Rect->right  < Rect->left         ) Rect->left   = Rect->right ;

	if( Rect->top    > Rect->bottom       ) Rect->bottom = Rect->top ;
	else if( Rect->bottom < Rect->top          ) Rect->top    = Rect->bottom ;

	if( Rect->bottom > ClippuRect->bottom ) Rect->bottom = ClippuRect->bottom ;
	else if( Rect->bottom < ClippuRect->top    ) Rect->bottom = ClippuRect->top ;

	if( Rect->top    > ClippuRect->bottom ) Rect->top    = ClippuRect->bottom ;
	else if( Rect->top    < ClippuRect->top    ) Rect->top    = ClippuRect->top ;

	if( Rect->right  > ClippuRect->right  ) Rect->right  = ClippuRect->right ;
	else if( Rect->right  < ClippuRect->left   ) Rect->right  = ClippuRect->left ;

	if( Rect->left   > ClippuRect->right  ) Rect->left   = ClippuRect->right ;
	else if( Rect->left   < ClippuRect->left   ) Rect->left   = ClippuRect->left ;

	return 0;
}

// 矩形の left が right より値が大きい場合などの誤りを補正する( 本家 RectAdjust )
int RectAdjust(RECT* Rect)
{
	int Temp;

	if (Rect == NULL)
	{
		return -1;
	}

	if (Rect->left > Rect->right ) { Temp = Rect->left; Rect->left = Rect->right;  Rect->right  = Temp; }
	if (Rect->top  > Rect->bottom) { Temp = Rect->top;  Rect->top  = Rect->bottom; Rect->bottom = Temp; }

	return 0;
}

// 矩形の幅と高さを求める( 本家 GetRectSize )
int GetRectSize(const RECT* Rect, int* Width, int* Height)
{
	if (Rect == NULL)
	{
		return -1;
	}

	if (Width  != NULL) *Width  = Rect->right  - Rect->left;
	if (Height != NULL) *Height = Rect->bottom - Rect->top;

	return 0;
}

