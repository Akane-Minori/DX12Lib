#pragma once

#include <stddef.h>

// ------------------------------------------------------------------------------------------------
// 文字コード形式（本家 DxLib の DX_CHARCODEFORMAT_* と同じ値）
// ------------------------------------------------------------------------------------------------
#define DX_CHARCODEFORMAT_SHIFTJIS			(932)		// シフトJISコード
#define DX_CHARCODEFORMAT_GB2312			(936)		// 簡体字文字コード
#define DX_CHARCODEFORMAT_UHC				(949)		// ハングル文字コード
#define DX_CHARCODEFORMAT_BIG5				(950)		// 繁体文字コード
#define DX_CHARCODEFORMAT_UTF16LE			(1200)		// UTF-16 リトルエンディアン
#define DX_CHARCODEFORMAT_UTF16BE			(1201)		// UTF-16 ビッグエンディアン
#define DX_CHARCODEFORMAT_WINDOWS_1252		(1252)		// 欧文(ラテン文字の文字コード)
#define DX_CHARCODEFORMAT_ISO_IEC_8859_15	(32764)		// 欧文(ラテン文字の文字コード)
#define DX_CHARCODEFORMAT_UTF8				(65001)		// UTF-8
#define DX_CHARCODEFORMAT_ASCII				(32765)		// アスキー文字コード
#define DX_CHARCODEFORMAT_UTF32LE			(32766)		// UTF-32 リトルエンディアン
#define DX_CHARCODEFORMAT_UTF32BE			(32767)		// UTF-32 ビッグエンディアン

// ConvString の BufferBytes に渡すと、バッファサイズの制限なしになる
#define BUFFERBYTES_CANCEL					((size_t)-1)

// ------------------------------------------------------------------------------------------------
// 公開関数
// ------------------------------------------------------------------------------------------------

// 文字列の先頭の文字のバイト数を取得する（対応していない形式や String が NULL のときは -1）
int GetCharBytes(int CharCodeFormat, const void* String);

// 文字列の文字コード形式を別の文字コード形式に変換する
// ( 戻り値：変換後のサイズ、ヌル文字を含む( 単位：バイト )、失敗は -1 )
// 変換できない文字は '?' に置き換わる。DestStringBuffer が NULL のときは、サイズだけを返す
int ConvertStringCharCodeFormat(int SrcCharCodeFormat, const void* SrcString, int DestCharCodeFormat, void* DestStringBuffer);

// 文字列の引数の文字コード形式を設定する( 文字列描画系関数とその他一部関数を除く )
int SetUseCharCodeFormat(int CharCodeFormat);

// 文字列の引数の文字コード形式を取得する( 戻り値：文字コード形式( DX_CHARCODEFORMAT_SHIFTJIS 等 ) )
int GetUseCharCodeFormat(void);

// wchar_t型の文字コード形式を取得する( 戻り値： DX_CHARCODEFORMAT_UTF16LE など )
int Get_wchar_t_CharCodeFormat(void);

// 文字数と位置( 本家の GetStringPoint など。文字の長さは、SetUseCharCodeFormat で設定した形式で数える )
// 指定の文字数での、位置( バイト数 )を得る。文字列の終わりで止まる
int GetStringPoint(const char* String, int Point);
int GetStringPointWithStrLen(const char* String, size_t StringLength, int Point);
// 指定のバイト数での、文字数を得る。最後の文字が、指定のバイト数をまたいでいれば、その文字も数える
int GetStringPoint2(const char* String, int Point);
int GetStringPoint2WithStrLen(const char* String, size_t StringLength, int Point);
// 文字数を得る
int GetStringLength(const char* String);

// ------------------------------------------------------------------------------------------------
// 内部用（DxLog やフォントなど、ライブラリの中から使う）
// ------------------------------------------------------------------------------------------------

// 文字列を指定の文字コード形式の文字列に変換する( 戻り値：変換後のサイズ、ヌル文字含む( 単位：バイト ) )
// SrcStrLength は文字数ではなく「コード単位の数」（-1 でヌル終端まで）。Dest が NULL ならサイズだけを返す。
// BufferBytes が足りないときは、文字の途中で切れないように詰めて、ヌル文字を付ける
int ConvString(const char* Src, int SrcStrLength, int SrcCharCodeFormat, char* Dest, size_t BufferBytes, int DestCharCodeFormat);
