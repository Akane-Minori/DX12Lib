#include "system.h"
#include "system_internal.h"
#include "graphic/graphic_internal.h"
#include "graphic/image/image_internal.h"

#include "../window/window_internal.h"
#include <wrl/client.h>

#include "../graphic/screen/screen.h"

#include "../sound/sound_internal.h"

#include "../window/window.h"
#include "../window/input/input.h"                 // ProcessActKeyInput
#include "handle/handle.h"
#include "handle/handle_internal.h"
#include "handle/async_loader_internal.h"
#include "log/log.h"

#include <thread>
#include <chrono>
#include <mmsystem.h>

int DxLib_InitializeFlag;
int DxLib_RunInitializeFlag;

int NotWinFlag;
int NotDrawFlag;
int NotSoundFlag;
int NotInputFlag;

int EndRequestFlag;
int ASyncLoadFlag;

static int g_TimerPeriodSetFlag = FALSE;	// timeBeginPeriod を呼んだかどうか（timeEndPeriod と対にするため）


int g_WindowWidth = DEFAULT_SCREEN_SIZE_X;
int g_WindowHeight = DEFAULT_SCREEN_SIZE_Y;
HWND g_MainWindowHandle;



// ------------------------------------------------------------------------------------------------
// ウィンドウサイズの事前設定
// ------------------------------------------------------------------------------------------------
static int g_ColorBitDepth = 0;				// SetGraphMode で指定された色ビット深度( 0：未設定 )
static int g_Emulation320x240Flag = FALSE;	// SetEmulation320x240 の値( 保存するだけ )

int SetGraphMode(int ScreenSizeX, int ScreenSizeY, int ColorBitDepth, int RefreshRate)
{
    g_WindowWidth = ScreenSizeX;
    g_WindowHeight = ScreenSizeY;
    g_ColorBitDepth = ColorBitDepth;
    // RefreshRate は今のところ未使用(将来のフルスクリーン対応時に使用予定)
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
//   本家は、拡大の方式も NEAREST にするが、こちらにはフルスクリーンの拡大の設定が無い
// ------------------------------------------------------------------------------------------------
int SetEmulation320x240(int Flag)
{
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
        Sound_ProcessPlayFinishDelete();    // 再生が終わった「自動削除」のサウンドハンドルを削除する
        ProcessActKeyInput();               // アクティブな入力ハンドルの編集（本家と同じく、ここで呼ぶ）
        DeleteRequestHandleDelete(0);
        AsyncLoader_ProcessMainThreadRequests();

        GraphicImage_PauseGraphUpdate();    // LoadPauseGraph の画像を出す( 本家の WM_ACTIVATE と WM_PAINT の DrawBackGraph )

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
// SrcData が NULL のときは 0
// ------------------------------------------------------------------------------------------------
unsigned int HashCRC32(const void* SrcData, size_t SrcDataSize)
{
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
// DX12Libの初期化
// ------------------------------------------------------------------------------------------------
int DX12Lib_Init()
{
    // 既に初期化済みの場合は何もせず終了


    // 初期化中フラグを立てる
    DxLib_RunInitializeFlag = TRUE;

    // タイマーの精度を 1ms にする（WaitTimer の 1ms スリープが、本来の時間で戻るようにする）
    if (g_TimerPeriodSetFlag == FALSE && timeBeginPeriod(1) == TIMERR_NOERROR)
    {
        g_TimerPeriodSetFlag = TRUE;
    }

    // 乱数の初期値を、現在の時間で設定する（本家と同じ）
    srandMT(static_cast<unsigned int>(GetNowCount(FALSE)));

    // ハンドル管理と非同期ローダーの初期化（メインスレッドは、今のスレッド）
    HandleManager_SetMainThread();
    if (AsyncLoader_Initialize(std::this_thread::get_id()) == -1) goto ERROR_DX;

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

	// DXST_LOGFILE_TABSUB;
	// DXST_LOGFILEFMT_ADDUTF16LE(("\x24\xff\x38\xff\xe9\x30\xa4\x30\xd6\x30\xe9\x30\xea\x30\x6e\x30\x1d\x52\x1f\x67\x16\x53\xe6\x51\x06\x74\x42\x7d\x86\x4e\x00"/*@ L"ＤＸライブラリの初期化処理終了" @*/));

	// 終了
	return 0;

ERROR_DX:
	DX12Lib_End();

	// DXST_LOGFILE_TABSUB;
	// DXST_LOGFILEFMT_ADDUTF16LE(("\x24\xff\x38\xff\xe9\x30\xa4\x30\xd6\x30\xe9\x30\xea\x30\x6e\x30\x1d\x52\x1f\x67\x16\x53\xe6\x51\x06\x74\x31\x59\x57\x65\x00"/*@ L"ＤＸライブラリの初期化処理失敗" @*/));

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
    ASyncLoadFlag = FALSE;                      // 新しい非同期読み込みを受け付けない
    AsyncLoader_SetMessageFunction(nullptr);    // 終了時は、ウィンドウが閉じられていて ProcessMessage が -1 を返すので、待ちには使わない
    WaitHandleASyncLoadAll();                   // 全ての非同期読み込みが終わるまで待つ
    DeleteRequestHandleDelete(TRUE);            // 削除リクエストを全て処理する

    Sound_End();        // 音を止めてから、他を片付ける
    DirectX_End();
    AsyncLoader_Close();                        // ワーカーを終了させる
    AsyncLoader_Terminate();
    Window_End();

    // タイマーの精度を元に戻す（初期化に失敗してここへ来た場合も、対にして戻す）
    if (g_TimerPeriodSetFlag == TRUE)
    {
        timeEndPeriod(1);
        g_TimerPeriodSetFlag = FALSE;
    }

    LogFileTerminate();                         // ログファイルの後始末（次に書くときは、ファイルを作り直す）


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
#endif // DX_NON_ASYNCLOAD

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
#endif // DX_NON_SOUND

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
#endif // DX_NON_INPUT

#ifndef DX_NON_INPUTSTRING
	// TerminateInputCharBuf();
#endif // DX_NON_INPUTSTRING

#ifndef DX_NON_SOUND
	// TerminateSoundSystem();	// サウンドシステムの後始末
	// TerminateSoundConvert();	// サウンド変換処理の終了
#endif // DX_NON_SOUND

#ifndef DX_NON_WINDOW
	// TerminateWindow();			// Ｗｉｎｄｏｗ関係の終了処理
#endif // DX_NON_WINDOW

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
#endif // DX_NON_WINDOW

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


