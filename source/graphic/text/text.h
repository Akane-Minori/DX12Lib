#pragma once

#include "../../system/charcode/charcode.h"

// TRUE/FALSEが未定義の場合のみ定義
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif



#define DX_DEFAULT_FONT_HANDLE -2// デフォルトフォントを示す値

#define DEFAULT_FONT_SIZE 16 // フォントのデフォルトのサイズ
#define DEFAULT_FONT_THICKNESS 6 // フォントのデフォルトの太さ
#define DEFAULT_FONT_TYPE DX_FONTTYPE_NORMAL // フォントのデフォルトの形態
#define DEFAULT_FONT_EDGESIZE 1 // フォントのデフォルトの太さ



// フォントのタイプ
#define DX_FONTTYPE_NORMAL 0x00 // ノーマルフォント
#define DX_FONTTYPE_EDGE 0x01 // エッジつきフォント
#define DX_FONTTYPE_ANTIALIASING 0x02 // アンチエイリアスフォント( 標準機能アンチエイリアス )
#define DX_FONTTYPE_ANTIALIASING_4X4 0x12 // アンチエイリアスフォント( 4x4サンプリング )
#define DX_FONTTYPE_ANTIALIASING_8X8 0x22 // アンチエイリアスフォント( 8x8サンプリング )
#define DX_FONTTYPE_ANTIALIASING_16X16 0x32 // アンチエイリアスフォント( 16x16サンプリング )
#define DX_FONTTYPE_ANTIALIASING_EDGE 0x03 // アンチエイリアス＆エッジ付きフォント( 標準機能アンチエイリアス )
#define DX_FONTTYPE_ANTIALIASING_EDGE_4X4 0x13 // アンチエイリアス＆エッジ付きフォント( 4x4サンプリング )
#define DX_FONTTYPE_ANTIALIASING_EDGE_8X8 0x23 // アンチエイリアス＆エッジ付きフォント( 8x8サンプリング )
#define DX_FONTTYPE_ANTIALIASING_EDGE_16X16 0x33 // アンチエイリアス＆エッジ付きフォント( 16x16サンプリング )


// 文字セット
#define DX_CHARSET_DEFAULT 0 // デフォルト文字セット
#define DX_CHARSET_SHFTJIS 1 // シフトJIS
#define DX_CHARSET_HANGEUL 2 // ハングル文字セット
#define DX_CHARSET_BIG5 3 // 繁体文字セット
#define DX_CHARSET_GB2312 4 // 簡体文字セット
#define DX_CHARSET_WINDOWS_1252 5 // 欧文(ラテン文字の文字コード)
#define DX_CHARSET_ISO_IEC_8859_15 6 // 欧文(ラテン文字の文字コード)
#define DX_CHARSET_UTF8 7 // UTF-8
#define DX_CHARSET_NUM 8 // 文字セットの数

// 文字コード形式( DX_CHARCODEFORMAT_* )は、charcode.h にある


// ------------------------------------------------------------------------------------------------
// 既定のフォントの設定( 文字列はすべて UTF-8 )
// ------------------------------------------------------------------------------------------------

// フォントのサイズを設定する( -1 で既定の値 )
int SetFontSize(int FontSize);

// フォントの太さを設定する( 0〜9。-1 で既定の値 )
int SetFontThickness(int ThickPal);

// 既定のフォントで使うフォントを変更する( FontName が NULL か空なら、システムの既定のフォント。CharSet が -1 で既定の文字セット )
int ChangeFont(const char* FontName, int CharSet = -1);

// フォントのタイプを変更する( DX_FONTTYPE_*。-1 で既定の値 )
int ChangeFontType(int FontType);

// フォントキャッシュの画像を、乗算済みアルファの形式にするかを設定する( 0 以外：する )
int SetFontCacheUsePremulAlphaFlag(int Flag);
// フォントのキャッシュの、テクスチャの設定( 覚えて返すだけ。描画は、いつもテクスチャ )
int SetFontCacheToTextureFlag(int Flag);
int SetFontChacheToTextureFlag(int Flag);
int GetFontCacheToTextureFlag(void);
int GetFontChacheToTextureFlag(void);
int CheckFontCacheToTextureFlag(int FontHandle);
int CheckFontChacheToTextureFlag(int FontHandle);
int SetFontCacheTextureColorBitDepth(int ColorBitDepth);
int GetFontCacheTextureColorBitDepth(void);

// ------------------------------------------------------------------------------------------------
// フォントハンドル
// ------------------------------------------------------------------------------------------------

// フォントハンドルを作成する( 失敗で -1。サイズ・太さ・タイプ・縁の太さが -1 なら、既定の値。Handle は作りたいハンドル値の指定で、-1 なら自動 )
int CreateFontToHandle(const char* FontName, int Size, int Thick, int FontType = -1, int CharSet = -1, int EdgeSize = -1, int Italic = 0, int Handle = -1);

// フォントハンドルを削除する( DX_DEFAULT_FONT_HANDLE は指定できない )
int DeleteFontToHandle(int FontHandle);

// 全てのフォントハンドルを削除して、既定のフォントを、今の設定で作り直す
int InitFontToHandle(void);

// フォントの情報を得る( FontName は 256 バイト以上の領域が必要。使わないものは NULL。DX_DEFAULT_FONT_HANDLE を指定できる )
int GetFontStateToHandle(char* FontName, int* Size, int* Thick, int FontHandle, int* FontType = nullptr, int* CharSet = nullptr, int* EdgeSize = nullptr, int* Italic = nullptr);

// ------------------------------------------------------------------------------------------------
// 文字列の幅( 文字列は UTF-8。単位：ドット )
// ------------------------------------------------------------------------------------------------

// 既定のフォントで描画する文字列の幅を得る( StrLen はバイト数。負なら、ヌル文字まで。VerticalFlag は縦書き )
int GetDrawStringWidth(const char* String, int StrLen, int VerticalFlag = 0);

// 指定のフォントで描画する文字列の幅を得る( フォントハンドルが無効なら -1 )
int GetDrawStringWidthToHandle(const char* String, int StrLen, int FontHandle, int VerticalFlag = 0);
int GetDrawFormatStringWidth(const char* FormatString, ...);
int GetDrawFormatStringWidthToHandle(int FontHandle, const char* FormatString, ...);
// 2 バイト文字か( TRUE / FALSE )。CharSet( DX_CHARSET_* )が範囲外なら -1
int MultiByteCharCheck(const char* Buf, int CharSet);

// 既定のフォントで描画する文字列の幅を得る( 長さをバイト数で指定する )
int GetDrawNStringWidth(const char* String, size_t StringLength, int VerticalFlag = 0);

// 指定のフォントで描画する文字列の幅を得る( 長さをバイト数で指定する )
int GetDrawNStringWidthToHandle(const char* String, size_t StringLength, int FontHandle, int VerticalFlag = 0);

// 文字列の幅・高さ・行数( 本家の GetDrawStringSize 系 )。戻り値は幅、フォントが無効なら -1
int GetDrawStringSize(int* SizeX, int* SizeY, int* LineCount, const char* String, int StrLen, int VerticalFlag = FALSE);
int GetDrawNStringSize(int* SizeX, int* SizeY, int* LineCount, const char* String, size_t StringLength, int VerticalFlag = FALSE);
int GetDrawFormatStringSize(int* SizeX, int* SizeY, int* LineCount, const char* FormatString, ...);
int GetDrawStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, const char* String, int StrLen, int FontHandle, int VerticalFlag = FALSE);
int GetDrawNStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, const char* String, size_t StringLength, int FontHandle, int VerticalFlag = FALSE);
int GetDrawFormatStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, int FontHandle, const char* FormatString, ...);

// 二つの文字のペアのカーニング量( PairChar の先頭の2文字を使う )。2文字目が無い、NULL、フォントが無効なら -1
int GetDrawStringKerningPairInfo(const char* PairChar, int* KernAmount);
int GetDrawStringKerningPairInfoWithStrLen(const char* PairChar, size_t PairCharLength, int* KernAmount);
int GetDrawStringKerningPairInfoToHandle(const char* PairChar, int* KernAmount, int FontHandle);
int GetDrawStringKerningPairInfoToHandleWithStrLen(const char* PairChar, size_t PairCharLength, int* KernAmount, int FontHandle);

// 描画文字列一文字の情報( 本家の DRAWCHARINFO )
typedef struct tagDRAWCHARINFO
{
	char					Char[14];						// 文字
	unsigned short			Bytes;							// 文字のバイト数
	float					DrawX, DrawY;					// 描画位置
	float					SizeX, SizeY;					// 描画サイズ
} DRAWCHARINFO, *LPDRAWCHARINFO;

// 文字列の1文字ごとの情報。戻り値は文字数( バッファが足りなくても、数は返る )。フォントが無効なら -1
int GetDrawStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* String, int StrLen, int VerticalFlag = FALSE);
int GetDrawNStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* String, size_t StringLength, int VerticalFlag = FALSE);
int GetDrawFormatStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* FormatString, ...);
int GetDrawStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* String, int StrLen, int FontHandle, int VerticalFlag = FALSE);
int GetDrawNStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const char* String, size_t StringLength, int FontHandle, int VerticalFlag = FALSE);
int GetDrawFormatStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, int FontHandle, const char* FormatString, ...);

// 拡大率つきの幅・サイズ・文字情報( 本家の GetDrawExtend... 系 )。幅は ExRateX だけ( 縦書きでは、拡大率が効かない )
int GetDrawExtendStringWidth(double ExRateX, const char* String, int StrLen, int VerticalFlag = FALSE);
int GetDrawExtendNStringWidth(double ExRateX, const char* String, size_t StringLength, int VerticalFlag = FALSE);
int GetDrawExtendFormatStringWidth(double ExRateX, const char* FormatString, ...);
int GetDrawExtendStringWidthToHandle(double ExRateX, const char* String, int StrLen, int FontHandle, int VerticalFlag = FALSE);
int GetDrawExtendNStringWidthToHandle(double ExRateX, const char* String, size_t StringLength, int FontHandle, int VerticalFlag = FALSE);
int GetDrawExtendFormatStringWidthToHandle(double ExRateX, int FontHandle, const char* FormatString, ...);
int GetDrawExtendStringSize(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* String, int StrLen, int VerticalFlag = FALSE);
int GetDrawExtendNStringSize(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* String, size_t StringLength, int VerticalFlag = FALSE);
int GetDrawExtendFormatStringSize(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* FormatString, ...);
int GetDrawExtendStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* String, int StrLen, int FontHandle, int VerticalFlag = FALSE);
int GetDrawExtendNStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const char* String, size_t StringLength, int FontHandle, int VerticalFlag = FALSE);
int GetDrawExtendFormatStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, int FontHandle, const char* FormatString, ...);
int GetDrawExtendStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* String, int StrLen, int VerticalFlag = FALSE);
int GetDrawExtendNStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* String, size_t StringLength, int VerticalFlag = FALSE);
int GetDrawExtendFormatStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* FormatString, ...);
int GetDrawExtendStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* String, int StrLen, int FontHandle, int VerticalFlag = FALSE);
int GetDrawExtendNStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const char* String, size_t StringLength, int FontHandle, int VerticalFlag = FALSE);
int GetDrawExtendFormatStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, int FontHandle, const char* FormatString, ...);

// 1文字の描画情報( 本家の GetFontCharInfo。Char は、フォントの文字コード形式の文字で、先頭の1文字だけ見る )
//   DrawX、DrawY = 描画位置のずれ、NextCharX = 次の文字までの送り幅、SizeX、SizeY = 絵の大きさ。フォントが無効、文字が無いときは -1
int GetFontCharInfo(int FontHandle, const char* Char, int* DrawX, int* DrawY, int* NextCharX, int* SizeX, int* SizeY);
int GetFontCharInfoWithStrLen(int FontHandle, const char* Char, size_t CharLength, int* DrawX, int* DrawY, int* NextCharX, int* SizeX, int* SizeY);

// 文字列を描画する( 本家の DrawString、DrawFormatString、DrawStringToHandle、DrawFormatStringToHandle )
// Color は 0xRRGGBB。EdgeColor は、縁つきのフォントで使う( 縁つきで絵が出るのは、通常のフォントの、縁の太さ 1〜4 だけ )。
// VerticalFlag が真( 縦書き )は、文字を右上から下へ並べ、改行で左へ進む( 縦書きは、縁つきも対応。縮小方式・斜体は未対応 )。String が無い・空なら 0、フォントが無効なら -1
int DrawString(int x, int y, const char* String, unsigned int Color, unsigned int EdgeColor = 0);
int DrawFormatString(int x, int y, unsigned int Color, const char* FormatString, ...);
int DrawStringToHandle(int x, int y, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = 0);
int DrawFormatStringToHandle(int x, int y, unsigned int Color, int FontHandle, const char* FormatString, ...);

// 縦書きの描画( 本家の DrawVString、DrawVStringToHandle、DrawFormatVString、DrawFormatVStringToHandle )
int DrawVString(int x, int y, const char* String, unsigned int Color, unsigned int EdgeColor = 0);
int DrawVStringToHandle(int x, int y, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawFormatVString(int x, int y, unsigned int Color, const char* FormatString, ...);
int DrawFormatVStringToHandle(int x, int y, unsigned int Color, int FontHandle, const char* FormatString, ...);

// float 座標版( 本家の DrawStringF 系。位置を切り捨てずに、float のまま描く )
int DrawStringF(float x, float y, const char* String, unsigned int Color, unsigned int EdgeColor = 0);
int DrawVStringF(float x, float y, const char* String, unsigned int Color, unsigned int EdgeColor = 0);
int DrawFormatStringF(float x, float y, unsigned int Color, const char* FormatString, ...);
int DrawFormatVStringF(float x, float y, unsigned int Color, const char* FormatString, ...);
int DrawStringFToHandle(float x, float y, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE);
int DrawVStringFToHandle(float x, float y, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawFormatStringFToHandle(float x, float y, unsigned int Color, int FontHandle, const char* FormatString, ...);
int DrawFormatVStringFToHandle(float x, float y, unsigned int Color, int FontHandle, const char* FormatString, ...);

// 文字列の長さ指定版と、縁の色引数つきの書式指定版( 本家の DrawNString 系、DrawFormatString2 系 )
int DrawNString(int x, int y, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor = 0);
int DrawNVString(int x, int y, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor = 0);
int DrawNStringToHandle(int x, int y, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE);
int DrawNVStringToHandle(int x, int y, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawNStringF(float x, float y, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor = 0);
int DrawNVStringF(float x, float y, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor = 0);
int DrawNStringFToHandle(float x, float y, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE);
int DrawNVStringFToHandle(float x, float y, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawFormatString2(int x, int y, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...);
int DrawFormatVString2(int x, int y, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...);
int DrawFormatString2ToHandle(int x, int y, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...);
int DrawFormatVString2ToHandle(int x, int y, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...);
int DrawFormatString2F(float x, float y, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...);
int DrawFormatVString2F(float x, float y, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...);
int DrawFormatString2FToHandle(float x, float y, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...);
int DrawFormatVString2FToHandle(float x, float y, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...);

// 数値の描画( 本家の DrawNumber 系 )。RisesNum = 進数( 2〜40。範囲外は -1 )、Length = 小数点以下の桁数
//   Plus 付きは、「説明の文字列=数値」を描く( 説明の文字列が長すぎると -1 )
int DrawNumberToI(int x, int y, int Num, int RisesNum, unsigned int Color, unsigned int EdgeColor = 0);
int DrawNumberToF(int x, int y, double Num, int Length, unsigned int Color, unsigned int EdgeColor = 0);
int DrawNumberPlusToI(int x, int y, const char* NoteString, int Num, int RisesNum, unsigned int Color, unsigned int EdgeColor = 0);
int DrawNumberPlusToF(int x, int y, const char* NoteString, double Num, int Length, unsigned int Color, unsigned int EdgeColor = 0);
int DrawNumberToIToHandle(int x, int y, int Num, int RisesNum, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawNumberToFToHandle(int x, int y, double Num, int Length, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawNumberPlusToIToHandle(int x, int y, const char* NoteString, int Num, int RisesNum, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawNumberPlusToFToHandle(int x, int y, const char* NoteString, double Num, int Length, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);

// 文字列をマスク画面へ描く( 本家の DrawStringMask 系 )。Flag = 0 なら 0、それ以外なら 0xff を書く( 縁も同じ値 )。戻り値は、最後の行の幅
//   マスク画面が無ければ -1。FontHandle は、SetFontCacheToTextureFlag( FALSE ) で作ったフォントだけ( そうでなければ -1 )
//   書くのは、縁なし( DX_FONTTYPE_NORMAL )と、縁つき( DX_FONTTYPE_EDGE )のフォントだけ。アンチエイリアスのフォントは、何も書かない( 本家と同じ )
int DrawStringMask(int x, int y, int Flag, const char* String);
int DrawNStringMask(int x, int y, int Flag, const char* String, size_t StringLength);
int DrawStringMaskToHandle(int x, int y, int Flag, int FontHandle, const char* String);
int DrawNStringMaskToHandle(int x, int y, int Flag, int FontHandle, const char* String, size_t StringLength);
int DrawFormatStringMask(int x, int y, int Flag, const char* FormatString, ...);
int DrawFormatStringMaskToHandle(int x, int y, int Flag, int FontHandle, const char* FormatString, ...);

// フォントの取得・設定( FontHandle が DX_DEFAULT_FONT_HANDLE のときは、既定のフォント )
int SetFontSpaceToHandle(int Pixel, int FontHandle);                   // 字間
int SetFontLineSpaceToHandle(int Pixel, int FontHandle);               // 行間( 改行で下がる量 )
int SetFontSpace(int Pixel);
int SetFontLineSpace(int Pixel);
int GetFontSpaceToHandle(int FontHandle);
int GetFontLineSpaceToHandle(int FontHandle);                          // 設定が無ければ、文字の高さ - サイズ補正の分
int SetFontCharCodeFormatToHandle(int CharCodeFormat, int FontHandle);   // このフォントに渡す文字列の文字コード形式( 本家のまま。文字列は、この形式で読む )
int SetFontCharCodeFormat(int CharCodeFormat);                           // 既定のフォントに対する SetFontCharCodeFormatToHandle
int GetFontHandleCharCodeFormat(int FontHandle);                         // このフォントの文字コード形式( -1：無効なハンドル。指定が無ければ、SetUseCharCodeFormat の値 )
int GetFontSizeToHandle(int FontHandle);
int GetFontEdgeSizeToHandle(int FontHandle);
int GetFontMaxWidthToHandle(int FontHandle);                           // 文字1つの最大幅
int GetFontAscentToHandle(int FontHandle);                             // 描画位置からベースラインまでの高さ
int GetFontMaxCacheCharNumToHandle(int FontHandle);                    // キャッシュできる文字の数
int GetFontSpace(void);
int GetFontLineSpace(void);
int GetFontSize(void);
int GetFontEdgeSize(void);
int GetFontMaxWidth(void);
int GetFontAscent(void);
int GetFontMaxCacheCharNum(void);
int GetDefaultFontHandle(void);
int ChangeFontFromHandle(int FontHandle);                              // デフォルトフォントハンドルとして使用するフォントハンドルを変更する( 0 以下で指定なし )
const char* GetFontNameToHandle(int FontHandle);                       // フォントハンドルのフォント名( SetUseCharCodeFormat の形式。無効なハンドルは NULL )
const char* GetFontName(void);                                         // デフォルトフォントハンドルのフォント名
int SetDefaultFontState(const char* FontName, int Size, int Thick, int FontType = -1, int CharSet = -1, int EdgeSize = -1, int Italic = 0);   // デフォルトフォントの設定を一括で変更する
// 名前の長さ指定版( FontNameLength は、SetUseCharCodeFormat の形式のコード単位の数。NULL は、システムの既定のフォント )
int CreateFontToHandleWithStrLen(const char* FontName, size_t FontNameLength, int Size, int Thick, int FontType = -1, int CharSet = -1, int EdgeSize = -1, int Italic = 0, int Handle = -1);
int ChangeFontWithStrLen(const char* FontName, size_t FontNameLength, int CharSet = -1);
int SetDefaultFontStateWithStrLen(const char* FontName, size_t FontNameLength, int Size, int Thick, int FontType = -1, int CharSet = -1, int EdgeSize = -1, int Italic = 0);

// システムにあるフォントの名前を列挙する( text_font_list.cpp )
//   名前は、SetUseCharCodeFormat の形式で、NameBuffer に 64 バイトごとに入る。戻り値は個数
//   NameBuffer が NULL なら数だけ。NameBufferNum が 0 なら、上限なし
int EnumFontName(char* NameBuffer, int NameBufferNum, int JapanOnlyFlag = TRUE);
int EnumFontNameEx(char* NameBuffer, int NameBufferNum, int CharSet = -1);
int EnumFontNameEx2(char* NameBuffer, int NameBufferNum, const char* EnumFontName, int CharSet = -1);
int EnumFontNameEx2WithStrLen(char* NameBuffer, int NameBufferNum, const char* EnumFontName, size_t EnumFontNameLength, int CharSet = -1);
// 指定の名前のフォントが存在するか( 1：ある、0：ない )
int CheckFontName(const char* FontName, int CharSet = -1);
int CheckFontNameWithStrLen(const char* FontName, size_t FontNameLength, int CharSet = -1);
// 文字を画像に置き換える( 指定の文字の代わりに、グラフィックハンドルの画像を描く。text_font_substitute.cpp )
//   Char の最初の 1 文字だけを使う。同じ文字が登録済みなら上書き。登録は 256 文字まで。失敗で -1
int AddFontImageToHandle(int FontHandle, const char* Char, int GrHandle, int DrawX, int DrawY, int AddX);
int AddFontImageToHandleWithStrLen(int FontHandle, const char* Char, size_t CharLength, int GrHandle, int DrawX, int DrawY, int AddX);
int SubFontImageToHandle(int FontHandle, const char* Char);
int SubFontImageToHandleWithStrLen(int FontHandle, const char* Char, size_t CharLength);
// 代替フォント( FontHandle に無い文字を描くときに、代わりに使うフォント。text_font_substitute.cpp )
//   DrawX、DrawY：代替フォントの文字を描く位置のずれ。登録は 16 個まで、登録順に試す。失敗で -1
int AddSubstitutionFontToHandle(int FontHandle, int SubstitutionFontHandle, int DrawX, int DrawY);
int SubSubstitutionFontToHandle(int FontHandle, int SubstitutionFontHandle);
int CheckFontHandleValid(int FontHandle);                              // 有効なら 1、無効なら 0
int ClearFontCacheToHandle(int FontHandle);                            // キャッシュに入っている文字を全部無効にする
int SetFontCacheCharNum(int CharNum);
int GetFontCacheCharNum(void);
int GetFontCacheUsePremulAlphaFlag(void);
int SetFontUseAdjustSizeFlag(int Flag);                                // 偽にすると、以降に作るフォントのサイズを補正しない
int GetFontUseAdjustSizeFlag(void);
int SetFontOnlyDrawType(int OnlyType);                                 // 0：通常、1：本体のみ、2：縁のみ
int GetFontOnlyDrawType(void);
int SetFontIgnoreLFFlag(int Flag);                                     // 真にすると、描画と幅の計算で \n を無視する
int GetFontIgnoreLFFlag(void);
int SetFontLostFlag(int FontHandle, int* LostFlag);                    // フォントを削除したときに、*LostFlag に TRUE を入れる

// 描画可能領域に収まるように、折り返しながら文字列を描画( 本家の DrawObtainsString 系 )
//   AddY = 折り返し( 改行 )で下がる量。SelectStart、SelectEnd = 選択範囲( 文字の位置は UTF-16 の位置。-1 なら選択なし )
//   N 付きの StringLength は、バイト数。LineCount は、行数を受け取る( 不要なら NULL )
//   _CharClip は文字単位、_WordClip は単語単位で折り返す
int DrawObtainsBox(int x1, int y1, int x2, int y2, int AddY, unsigned int Color, int FillFlag);
int DrawObtainsString(int x, int y, int AddY, const char* String, unsigned int StrColor, unsigned int StrEdgeColor = 0, int FontHandle = -1, unsigned int SelectBackColor = 0xffffffff, unsigned int SelectStrColor = 0, unsigned int SelectStrEdgeColor = 0xffffffff, int SelectStart = -1, int SelectEnd = -1, int* LineCount = nullptr);
int DrawObtainsNString(int x, int y, int AddY, const char* String, size_t StringLength, unsigned int StrColor, unsigned int StrEdgeColor = 0, int FontHandle = -1, unsigned int SelectBackColor = 0xffffffff, unsigned int SelectStrColor = 0, unsigned int SelectStrEdgeColor = 0xffffffff, int SelectStart = -1, int SelectEnd = -1, int* LineCount = nullptr);
int DrawObtainsString_CharClip(int x, int y, int AddY, const char* String, unsigned int StrColor, unsigned int StrEdgeColor = 0, int FontHandle = -1, unsigned int SelectBackColor = 0xffffffff, unsigned int SelectStrColor = 0, unsigned int SelectStrEdgeColor = 0xffffffff, int SelectStart = -1, int SelectEnd = -1, int* LineCount = nullptr);
int DrawObtainsNString_CharClip(int x, int y, int AddY, const char* String, size_t StringLength, unsigned int StrColor, unsigned int StrEdgeColor = 0, int FontHandle = -1, unsigned int SelectBackColor = 0xffffffff, unsigned int SelectStrColor = 0, unsigned int SelectStrEdgeColor = 0xffffffff, int SelectStart = -1, int SelectEnd = -1, int* LineCount = nullptr);
int DrawObtainsString_WordClip(int x, int y, int AddY, const char* String, unsigned int StrColor, unsigned int StrEdgeColor = 0, int FontHandle = -1, unsigned int SelectBackColor = 0xffffffff, unsigned int SelectStrColor = 0, unsigned int SelectStrEdgeColor = 0xffffffff, int SelectStart = -1, int SelectEnd = -1, int* LineCount = nullptr);
int DrawObtainsNString_WordClip(int x, int y, int AddY, const char* String, size_t StringLength, unsigned int StrColor, unsigned int StrEdgeColor = 0, int FontHandle = -1, unsigned int SelectBackColor = 0xffffffff, unsigned int SelectStrColor = 0, unsigned int SelectStrEdgeColor = 0xffffffff, int SelectStart = -1, int SelectEnd = -1, int* LineCount = nullptr);

// 描画可能領域に収まるように折り返しながら文字列を描画した場合の、文字列の末尾の位置を得る( 描かない )。StrLen は UTF-16 の位置( 負なら最後まで )
int GetObtainsStringCharPosition(int x, int y, int AddY, const char* String, int StrLen, int* PosX, int* PosY, int FontHandle = -1, int* LineCount = nullptr);
int GetObtainsStringCharPosition_CharClip(int x, int y, int AddY, const char* String, int StrLen, int* PosX, int* PosY, int FontHandle = -1, int* LineCount = nullptr);
int GetObtainsStringCharPosition_WordClip(int x, int y, int AddY, const char* String, int StrLen, int* PosX, int* PosY, int FontHandle = -1, int* LineCount = nullptr);

// 文字列の拡大描画( 本家の DrawExtend 系 )。ExRateX、ExRateY = 拡大率。縦書きの V 付きは、縦書き。N 付きの StringLength は、バイト数
int DrawExtendString(int x, int y, double ExRateX, double ExRateY, const char* String, unsigned int Color, unsigned int EdgeColor = 0);
int DrawExtendVString(int x, int y, double ExRateX, double ExRateY, const char* String, unsigned int Color, unsigned int EdgeColor = 0);
int DrawExtendNString(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor = 0);
int DrawExtendNVString(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor = 0);
int DrawExtendFormatString(int x, int y, double ExRateX, double ExRateY, unsigned int Color, const char* FormatString, ...);
int DrawExtendFormatVString(int x, int y, double ExRateX, double ExRateY, unsigned int Color, const char* FormatString, ...);
int DrawExtendFormatString2(int x, int y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...);
int DrawExtendFormatVString2(int x, int y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...);
int DrawExtendStringF(float x, float y, double ExRateX, double ExRateY, const char* String, unsigned int Color, unsigned int EdgeColor = 0);
int DrawExtendVStringF(float x, float y, double ExRateX, double ExRateY, const char* String, unsigned int Color, unsigned int EdgeColor = 0);
int DrawExtendNStringF(float x, float y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor = 0);
int DrawExtendNVStringF(float x, float y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, unsigned int EdgeColor = 0);
int DrawExtendFormatStringF(float x, float y, double ExRateX, double ExRateY, unsigned int Color, const char* FormatString, ...);
int DrawExtendFormatVStringF(float x, float y, double ExRateX, double ExRateY, unsigned int Color, const char* FormatString, ...);
int DrawExtendFormatString2F(float x, float y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...);
int DrawExtendFormatVString2F(float x, float y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, const char* FormatString, ...);
int DrawExtendStringToHandle(int x, int y, double ExRateX, double ExRateY, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE);
int DrawExtendVStringToHandle(int x, int y, double ExRateX, double ExRateY, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawExtendNStringToHandle(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE);
int DrawExtendNVStringToHandle(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawExtendFormatStringToHandle(int x, int y, double ExRateX, double ExRateY, unsigned int Color, int FontHandle, const char* FormatString, ...);
int DrawExtendFormatVStringToHandle(int x, int y, double ExRateX, double ExRateY, unsigned int Color, int FontHandle, const char* FormatString, ...);
int DrawExtendFormatString2ToHandle(int x, int y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...);
int DrawExtendFormatVString2ToHandle(int x, int y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...);
int DrawExtendStringFToHandle(float x, float y, double ExRateX, double ExRateY, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE);
int DrawExtendVStringFToHandle(float x, float y, double ExRateX, double ExRateY, const char* String, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawExtendNStringFToHandle(float x, float y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE);
int DrawExtendNVStringFToHandle(float x, float y, double ExRateX, double ExRateY, const char* String, size_t StringLength, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0);
int DrawExtendFormatStringFToHandle(float x, float y, double ExRateX, double ExRateY, unsigned int Color, int FontHandle, const char* FormatString, ...);
int DrawExtendFormatVStringFToHandle(float x, float y, double ExRateX, double ExRateY, unsigned int Color, int FontHandle, const char* FormatString, ...);
int DrawExtendFormatString2FToHandle(float x, float y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...);
int DrawExtendFormatVString2FToHandle(float x, float y, double ExRateX, double ExRateY, unsigned int Color, unsigned int EdgeColor, int FontHandle, const char* FormatString, ...);

// 文字列の回転描画( 本家の DrawRota 系 )。RotCenterX、RotCenterY = 回転の中心( 拡大前の位置 )、RotAngle = 角度( ラジアン )
int DrawRotaString(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr);
int DrawRotaNString(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr, size_t StringLength = 0);
int DrawRotaFormatString(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* FormatString = nullptr, ...);
int DrawRotaStringToHandle(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String);
int DrawRotaNStringToHandle(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength);
int DrawRotaFormatStringToHandle(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...);
int DrawRotaStringF(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr);
int DrawRotaNStringF(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr, size_t StringLength = 0);
int DrawRotaFormatStringF(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* FormatString = nullptr, ...);
int DrawRotaStringFToHandle(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr);
int DrawRotaNStringFToHandle(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr, size_t StringLength = 0);
int DrawRotaFormatStringFToHandle(float x, float y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, unsigned int Color, int FontHandle, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* FormatString = nullptr, ...);

// 文字列の変形描画( 本家の DrawModi 系 )。x1〜y4 = 変形後の 4 点( 左上、右上、右下、左下の順 )
int DrawModiString(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr);
int DrawModiNString(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr, size_t StringLength = 0);
int DrawModiFormatString(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* FormatString = nullptr, ...);
int DrawModiStringToHandle(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String);
int DrawModiNStringToHandle(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength);
int DrawModiFormatStringToHandle(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...);
int DrawModiStringF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr);
int DrawModiNStringF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* String = nullptr, size_t StringLength = 0);
int DrawModiFormatStringF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, unsigned int EdgeColor = 0, int VerticalFlag = FALSE, const char* FormatString = nullptr, ...);
int DrawModiStringFToHandle(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String);
int DrawModiNStringFToHandle(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* String, size_t StringLength);
int DrawModiFormatStringFToHandle(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, int FontHandle, unsigned int EdgeColor, int VerticalFlag, const char* FormatString, ...);


// ------------------------------------------------------------------------------------------------
// Zバッファへ文字列を描く( 本家の ToZBuffer 系 36 個。WriteZMode は DX_ZWRITE_MASK / DX_ZWRITE_CLEAR )
//   本家と同じ：設定を切り替えて、白( 縁は黒、書式指定版は 0 )で通常の文字描画を行い、設定を戻す。戻り値は常に 0
// ------------------------------------------------------------------------------------------------
int DrawStringToZBuffer(int x, int y, const char* String, int WriteZMode);
int DrawNStringToZBuffer(int x, int y, const char* String, size_t StringLength, int WriteZMode);
int DrawVStringToZBuffer(int x, int y, const char* String, int WriteZMode);
int DrawNVStringToZBuffer(int x, int y, const char* String, size_t StringLength, int WriteZMode);
int DrawFormatStringToZBuffer(int x, int y, int WriteZMode, const char* FormatString, ...);
int DrawFormatVStringToZBuffer(int x, int y, int WriteZMode, const char* FormatString, ...);
int DrawExtendStringToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, int WriteZMode);
int DrawExtendNStringToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, int WriteZMode);
int DrawExtendVStringToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, int WriteZMode);
int DrawExtendNVStringToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, int WriteZMode);
int DrawExtendFormatStringToZBuffer(int x, int y, double ExRateX, double ExRateY, int WriteZMode, const char* FormatString, ...);
int DrawExtendFormatVStringToZBuffer(int x, int y, double ExRateX, double ExRateY, int WriteZMode, const char* FormatString, ...);
int DrawRotaStringToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int WriteZMode, int VerticalFlag, const char* String);
int DrawRotaNStringToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int WriteZMode, int VerticalFlag, const char* String, size_t StringLength);
int DrawRotaFormatStringToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int WriteZMode, int VerticalFlag, const char* FormatString, ...);
int DrawModiStringToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int WriteZMode, int VerticalFlag, const char* String);
int DrawModiNStringToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int WriteZMode, int VerticalFlag, const char* String, size_t StringLength);
int DrawModiFormatStringToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int WriteZMode, int VerticalFlag, const char* FormatString, ...);
int DrawStringToHandleToZBuffer(int x, int y, const char* String, int FontHandle, int WriteZMode, int VerticalFlag = FALSE);
int DrawNStringToHandleToZBuffer(int x, int y, const char* String, size_t StringLength, int FontHandle, int WriteZMode, int VerticalFlag = FALSE);
int DrawVStringToHandleToZBuffer(int x, int y, const char* String, int FontHandle, int WriteZMode);
int DrawNVStringToHandleToZBuffer(int x, int y, const char* String, size_t StringLength, int FontHandle, int WriteZMode);
int DrawFormatStringToHandleToZBuffer(int x, int y, int FontHandle, int WriteZMode, const char* FormatString, ...);
int DrawFormatVStringToHandleToZBuffer(int x, int y, int FontHandle, int WriteZMode, const char* FormatString, ...);
int DrawExtendStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, int FontHandle, int WriteZMode, int VerticalFlag = FALSE);
int DrawExtendNStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, int FontHandle, int WriteZMode, int VerticalFlag = FALSE);
int DrawExtendVStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, int FontHandle, int WriteZMode);
int DrawExtendNVStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, const char* String, size_t StringLength, int FontHandle, int WriteZMode);
int DrawExtendFormatStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, int FontHandle, int WriteZMode, const char* FormatString, ...);
int DrawExtendFormatVStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, int FontHandle, int WriteZMode, const char* FormatString, ...);
int DrawRotaStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int FontHandle, int WriteZMode, int VerticalFlag, const char* String);
int DrawRotaNStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int FontHandle, int WriteZMode, int VerticalFlag, const char* String, size_t StringLength);
int DrawRotaFormatStringToHandleToZBuffer(int x, int y, double ExRateX, double ExRateY, double RotCenterX, double RotCenterY, double RotAngle, int FontHandle, int WriteZMode, int VerticalFlag, const char* FormatString, ...);
int DrawModiStringToHandleToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int FontHandle, int WriteZMode, int VerticalFlag, const char* String);
int DrawModiNStringToHandleToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int FontHandle, int WriteZMode, int VerticalFlag, const char* String, size_t StringLength);
int DrawModiFormatStringToHandleToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int FontHandle, int WriteZMode, int VerticalFlag, const char* FormatString, ...);
