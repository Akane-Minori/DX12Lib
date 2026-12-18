#pragma once
#include <windows.h>

// 描画先画面指定用定義
// フロントバッファ(未対応、指定するとエラーになります)
#define DX_SCREEN_FRONT 0xfffffffc
// バックバッファ(通常はこれを指定します)
#define DX_SCREEN_BACK 0xfffffffe
// ワークバッファ(未対応、指定するとエラーになります)
#define DX_SCREEN_WORK 0xfffffffd
#define DX_SCREEN_TEMPFRONT 0xfffffff0
#define DX_SCREEN_OTHER 0xfffffffa

int ClearDrawScreen(void);
int ScreenFlip(void);
// 裏画面の内容を表画面に反映する( 本家の Direct3D11 版は、ScreenFlip と同じ動き。ScreenFlip の戻り値を返す )
int ScreenCopy(void);

// ScreenFlip で、垂直同期を待つかを設定する( 既定 TRUE。初期化の後でも有効。常に 0 を返す )
int SetWaitVSyncFlag(int Flag);
// ScreenFlip で、垂直同期を待つかを取得する
int GetWaitVSyncFlag(void);

// ScreenFlip で画像を転送する先のウインドウを設定する( NULL か、メインウインドウのハンドルで解除 )
// メインウインドウ以外を指定すると、メインウインドウには写さず、転送先の左上に( ゲーム画面の大きさ × SetWindowSizeExtendRate × ScaleX、ScaleY )の大きさで写す
// 転送先が無効なウインドウなら -1( 設定は変えない )。DX12Lib_Init の前も -1。成功は 0
int SetScreenFlipTargetWindow(HWND TargetWindow, double ScaleX = 1.0, double ScaleY = 1.0);


// 描画先画面を設定する
// ( DX_SCREEN_BACK、またはMakeScreenで作成したグラフィックハンドルを渡せます )
int SetDrawScreen(int DrawScreen);
// 描画先画面を取得する
int GetDrawScreen(void);

// SetDrawScreen実行時にカメラや描画範囲の設定をリセットするかを設定する
// ( UseFlag  TRUE:リセットする(デフォルト)  FALSE:リセットしない )
int SetUseSetDrawScreenSettingReset(int UseFlag);
// SetDrawScreen実行時にカメラや描画範囲の設定をリセットするかを取得する
int GetUseSetDrawScreenSettingReset(void);

// 描画先(現在SetDrawScreenで指定している画面)のサイズを取得する
int GetDrawScreenSize(int* XBuf, int* YBuf);

// 同時に描画を行うことができる画面の数を取得する
int GetMultiDrawScreenNum(void);

// 現在の画面の大きさとカラービット数を得る( 色ビット数は常に 32 )
int GetScreenState(int* SizeX, int* SizeY, int* ColorBitDepth);

// 深度バッファをクリアする( ClearRect は使わず、描画先が使うZバッファの全体をクリアする。無ければ作る )
int ClearDrawScreenZBuffer(const RECT* ClearRect = nullptr);

// 描画先が使うZバッファを、指定した画像( 専用のZバッファを持つ MakeScreen の画面 )のものにする( DX_SCREEN_BACK で、元に戻す )
// 描画先が画像のとき：指定した画像が、描画先以上の大きさのときだけ、そのZバッファを使う。そうでなければ、描画先の専用のZバッファを使う
// 描画先が裏画面のとき：指定した画像が、裏画面と同じ大きさのときだけ、そのZバッファを使う
// 指定した画像を DeleteGraph すると、DX_SCREEN_BACK に戻る。SetDrawScreen では戻らない。DX12Lib_Init の前は -1
int SetDrawZBuffer(int DrawScreen);

// 画面用のZバッファの大きさ。本家( D3D11 )と同じく、何もしない( 常に 0 )
int SetZBufferSize(int ZBufferSizeX, int ZBufferSizeY);

// 画面用のZバッファのビット深度( 16、24、32 )。DX12Lib_Init の前だけ有効( 後は、何もせず 0 )。0 より大きく、16、24、32 以外なら -1
int SetZBufferBitDepth(int BitDepth);

// MakeScreen で作った画面が、専用のZバッファを持つか、持つなら何ビットかを変える( BitDepth が 0 未満で、すでに持っているなら、今の値のまま )
// ハンドルが無効、または MakeScreen の画面ではないときは -1。変えると、Zバッファの中身は消える( 色は残る )
int SetUseGraphZBuffer(int GrHandle, int UseFlag, int BitDepth = -1);

// 画像のZバッファを、別の画像にコピーする。本家( D3D11 )は、コピーを行わない( 入口の確認だけして 0 を返す )。こちらも同じ
int CopyGraphZBufferImage(int DestGrHandle, int SrcGrHandle);

// 描画先の画面から、指定領域(x2、y2 は含まない)をグラフィックハンドルへコピーする
// ( 画像の大きさは、領域の大きさと同じであること。UseClientFlag は使わない )
int GetDrawScreenGraph(int x1, int y1, int x2, int y2, int GrHandle, int UseClientFlag = 1);

// MakeScreen で作った画面から、指定領域を別のグラフィックハンドルの (DestX, DestY) へコピーする
int BltDrawValidGraph(int TargetDrawValidGrHandle, int x1, int y1, int x2, int y2, int DestX, int DestY, int DestGrHandle);


// 画像の保存形式
#define DX_IMAGESAVETYPE_BMP  (0)
#define DX_IMAGESAVETYPE_JPEG (1)
#define DX_IMAGESAVETYPE_PNG  (2)
#define DX_IMAGESAVETYPE_DDS  (3)

// 画面の指定領域(x2、y2 は含まない)を保存する。SaveDrawScreen は今の描画先、SaveDrawValidGraph は MakeScreen の画面
// ( 領域やハンドルが不正なら -1。ファイルの書き込みに失敗しても 0( 本家と同じ )。BMP と DDS の形式は、本家と同じか未確認。PNG は、αを持つ画面ならαも保存する。Jpeg_Sample2x1 は使わない( 本家と同じ ) )
int SaveDrawScreen(int x1, int y1, int x2, int y2, const char* FileName, int SaveType = DX_IMAGESAVETYPE_BMP, int Jpeg_Quality = 80, int Jpeg_Sample2x1 = TRUE, int Png_CompressionLevel = -1);
int SaveDrawScreenWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int SaveType = DX_IMAGESAVETYPE_BMP, int Jpeg_Quality = 80, int Jpeg_Sample2x1 = TRUE, int Png_CompressionLevel = -1);
int SaveDrawScreenToJPEG(int x1, int y1, int x2, int y2, const char* FileName, int Quality = 80, int Sample2x1 = TRUE);
int SaveDrawScreenToJPEGWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int Quality = 80, int Sample2x1 = TRUE);
int SaveDrawScreenToPNG(int x1, int y1, int x2, int y2, const char* FileName, int CompressionLevel = -1);
int SaveDrawScreenToPNGWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int CompressionLevel = -1);
int SaveDrawValidGraph(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, int SaveType = DX_IMAGESAVETYPE_BMP, int Jpeg_Quality = 80, int Jpeg_Sample2x1 = TRUE, int Png_CompressionLevel = -1);
int SaveDrawValidGraphWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int SaveType = DX_IMAGESAVETYPE_BMP, int Jpeg_Quality = 80, int Jpeg_Sample2x1 = TRUE, int Png_CompressionLevel = -1);
int SaveDrawValidGraphToJPEG(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, int Quality = 80, int Sample2x1 = TRUE);
int SaveDrawValidGraphToJPEGWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int Quality = 80, int Sample2x1 = TRUE);
int SaveDrawValidGraphToPNG(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, int CompressionLevel = -1);
int SaveDrawValidGraphToPNGWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength, int CompressionLevel = -1);
int SaveDrawScreenToBMP(int x1, int y1, int x2, int y2, const char* FileName);
int SaveDrawScreenToBMPWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength);
int SaveDrawScreenToDDS(int x1, int y1, int x2, int y2, const char* FileName);
int SaveDrawScreenToDDSWithStrLen(int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength);
int SaveDrawValidGraphToBMP(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName);
int SaveDrawValidGraphToBMPWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength);
int SaveDrawValidGraphToDDS(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName);
int SaveDrawValidGraphToDDSWithStrLen(int GrHandle, int x1, int y1, int x2, int y2, const char* FileName, size_t FileNameLength);



