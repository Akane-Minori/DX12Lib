#pragma once

#include "input/input.h"
// RECT
#include "../system/types.h"
// size_t
#include <stddef.h>



// フルスクリーン解像度モード
// 仮想フルスクリーン( ボーダーレスウィンドウをデスクトップいっぱいに拡大 )
#define DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW (0)
// モニターの画面モードをデスクトップと同じにして、拡大して表示
#define DX_FSRESOLUTIONMODE_DESKTOP           (1)
// モニターの解像度を、画面の解像度に合わせる
#define DX_FSRESOLUTIONMODE_NATIVE            (2)
// モニターの解像度を最大にして、拡大して表示
#define DX_FSRESOLUTIONMODE_MAXIMUM           (3)

// フルスクリーン拡大モード
// バイリニア( 滲む )
#define DX_FSSCALINGMODE_BILINEAR (0)
// 最近点( くっきり )
#define DX_FSSCALINGMODE_NEAREST  (1)

// メインウインドウのタイトルを変更する( 文字列の形式は SetUseCharCodeFormat。255 単位( UTF-16 )を超える分は切り捨て。DX12Lib_Init の前でも有効 )
int SetMainWindowText(const char* WindowText);
// 使用するアイコンのリソース ID をセットする( 0 は標準のアイコン。DX12Lib_Init の前でも有効 )
int SetWindowIconID(int ID);

// ウインドウモードを変更する( TRUE:ウインドウ  FALSE:フルスクリーン( 既定 ) )
// 初期化後に切り替えると、SetChangeScreenModeGraphicsSystemResetFlag が TRUE( 既定 )なら、画像、フォント、マスクのハンドルをすべて削除する( 本家と同じ )
int ChangeWindowMode(int Flag);
// ウインドウの端をつかんで大きさを変えられるようにするか( 既定 FALSE )。FitScreen が TRUE なら、画面をウインドウに合わせて拡大する
int SetWindowSizeChangeEnableFlag(int Flag, int FitScreen = 1);
// 描画画面に対するウインドウの大きさの比率( ExRateY が 0 以下なら ExRateX を使う。比率が 0 以下なら 1.0 )
int SetWindowSizeExtendRate(double ExRateX, double ExRateY = -1.0);
// 非アクティブでも処理を続けるか( 既定 FALSE。FALSE の間は、ProcessMessage の中で待つ )
int SetAlwaysRunFlag(int Flag);
// メインウィンドウのハンドルを取得する( まだ無ければ NULL )
struct HWND__;
typedef struct HWND__* HWND;
HWND GetMainWindowHandle(void);
// メインウインドウのデスクトップ上の左上端座標を取得する( 枠も含める。要らない項目は NULL。常に 0 を返す )
int GetWindowPosition(int* x, int* y);

// ディスプレイモードの情報
typedef struct tagDISPLAYMODEDATA
{
    // 水平解像度
    int Width;
    // 垂直解像度
    int Height;
    // 色ビット深度
    int ColorBitDepth;
    // リフレッシュレート
    int RefreshRate;
} DISPLAYMODEDATA, *LPDISPLAYMODEDATA;

// ディスプレイの数を取得する
// ( ディスプレイの情報は、最初に調べた内容を DX12Lib_End まで使う。DX12Lib_Init の中で一度捨てる )
int GetDisplayNum(void);
// ディスプレイのデスクトップ上での矩形位置などを取得する( 要らない項目は NULL )
int GetDisplayInfo(int DisplayIndex, int* DesktopRectX, int* DesktopRectY, int* DesktopSizeX, int* DesktopSizeY, int* IsPrimary, int* DesktopRefreshRate = nullptr);
// 変更可能なディスプレイモードの数を取得する
int GetDisplayModeNum(int DisplayIndex = 0);
// 変更可能なディスプレイモードの情報を取得する( ModeIndex は 0 ～ GetDisplayModeNum の戻り値-1。失敗は全て -1 )
DISPLAYMODEDATA GetDisplayMode(int ModeIndex, int DisplayIndex = 0);
// ディスプレイの最大解像度( 面積が最大のモード )を取得する
int GetDisplayMaxResolution(int* SizeX, int* SizeY, int DisplayIndex = 0);

// フルスクリーンモード時の解像度モードを設定する( 今は、値を保存するだけ )
int SetFullScreenResolutionMode(int ResolutionMode);
// フルスクリーンモード時の画面拡大モードを設定する( フルスクリーンの拡大に使う )
int SetFullScreenScalingMode(int ScalingMode, int FitScaling = 0);
// 画面のフルスクリーンアンチエイリアスモードを設定する( DX12Lib_Init の前でのみ有効。今は、値を保存するだけ )
int SetFullSceneAntiAliasingMode(int Samples, int Quality);

// フルスクリーン解像度モードを取得する( UseResolutionMode は実際に使うモード。今はフルスクリーンが無いので ResolutionMode と同じ。要らない項目は NULL )
int GetFullScreenResolutionMode(int* ResolutionMode, int* UseResolutionMode);
// フルスクリーン解像度モードを取得する( GetFullScreenResolutionMode の UseResolutionMode で取れる値 )
int GetUseFullScreenResolutionMode(void);
// フルスクリーンモードで使っているディスプレイモードを取得する( ウインドウモードでは全て -1。今は常にウインドウモード )
DISPLAYMODEDATA GetFullScreenUseDisplayMode(void);
// 画面モード変更時にグラフィックスシステムの設定やハンドルをリセットするかを設定する( TRUE:する  FALSE:しない。ChangeWindowMode で、ハンドルを削除するかに使う )
int SetChangeScreenModeGraphicsSystemResetFlag(int Flag);
// 通常使用しない( 本家も何もしない )
int SetWindowDrawRect(const RECT* DrawRect);
// ウインドウを表示するディスプレイを設定する( 負の値は、カーソルがあるディスプレイ。範囲外は -1。今は、値を保存するだけ )
int SetUseDisplayIndex(int Index);

// ------------------------------------------------------------------------------------------------
// クリップボード（文字列の形式は SetUseCharCodeFormat。DX12Lib_Init の前は使えない）
// ------------------------------------------------------------------------------------------------
// 文字列を読み出す。文字がなければ -1。
// DestBuffer が NULL なら必要なバイト数（ヌル文字を含む）を返す。コピーしたときは 0
// DestBufferBytes が負なら制限なし。足りないときは切り捨てる
int GetClipboardText(char* DestBuffer, int DestBufferBytes = -1);
// 文字列を格納する（NULL のときは -1。書き込みの失敗は分からない）
int SetClipboardText(const char* Text);
// 長さ指定版（TextLength は、文字コードの単位の数）
int SetClipboardTextWithStrLen(const char* Text, size_t TextLength);



