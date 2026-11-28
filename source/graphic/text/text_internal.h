#pragma once

#include "text.h"
#include <cstdarg>
#include <unordered_map>
#include <vector>
#include "../../system/handle/handle.h"
#include "../../system/handle/handle_internal.h"

// 同時に持てるフォントハンドルの最大数( 本家と同じ )
#define MAX_FONT_NUM 256

// フォント名の最大バイト数( ヌル文字を含む。UTF-8 )
#define FONT_NAME_BUFFER_SIZE 256

// カーニングペア1組( 本家の FONTDATAFILEKERNINGPAIRDATA )
struct FontKerningPair
{
	unsigned int First;                 // 前の文字
	unsigned int Second;                // 後の文字
	int KernAmount;                     // ずらす量
};

// 文字のキャッシュ( 中身は、このファイルの下に書いてある )
struct FontGlyphCache;

// 代替フォントの最大数( 本家の FONT_SUBSTITUTION_MAXNUM )
const int FONT_SUBSTITUTION_MAXNUM = 16;

// 代替フォント1つ分の情報( 本家の FONTSUBSTITUTIONINFO )
struct FontSubstitutionInfo
{
	int FontHandle;                     // 代替フォントのハンドル
	int DrawX;                          // 代替フォントの文字を描くときの、X のずれ
	int DrawY;                          // Y のずれ
};

// 文字を画像に置き換える最大数( 本家の FONT_GRAPHICHANDLE_IMAGE_MAXNUM )
const int FONT_GRAPHICHANDLE_IMAGE_MAXNUM = 256;

// 文字1つを画像に置き換える情報( AddFontImageToHandle。本家の GraphHandleFontImage。値の型も本家と同じ )
struct FontImageInfo
{
	unsigned int Code;                  // 置き換える文字のコード
	short DrawX;                        // 描画位置のずれ( 左 )
	short DrawY;                        // 描画位置のずれ( 上 )
	short AddX;                         // 次の文字までの送り幅
	unsigned short SizeX;               // 画像の幅( 登録したときの大きさ )
	unsigned short SizeY;               // 画像の高さ
	int GraphHandle;                    // 画像のグラフィックハンドル
};

// フォントハンドル1つ分の情報
// ( ハンドルテーブルが std::calloc で確保するため、メンバの既定値は効かない )
struct FontHandleData
{
	HandleInfo Info;                    // 共通ヘッダ( 必ず先頭 )

	char FontName[FONT_NAME_BUFFER_SIZE]; // フォント名( UTF-8 )。空なら、システムの既定のフォント
	char FontNameT[FONT_NAME_BUFFER_SIZE]; // フォント名( 作成時の SetUseCharCodeFormat の形式。本家の FontNameT。GetFontNameToHandle が返す )
	int Size;                           // サイズ
	int Thick;                          // 太さ( 0〜9 )
	int FontType;                       // DX_FONTTYPE_*
	int CharSet;                        // DX_CHARSET_*
	int EdgeSize;                       // 縁の太さ( 縁なしのフォントは 0 )
	int Italic;                         // イタリック( 0 か 1 )
	int DefaultCharSet;                  // 作成のとき、文字セットの指定が無かったか( 1：無かった。本家の DefaultCharSet )

	// ---- 作成後に決まる情報( 本家の FONTMANAGE の BaseInfo など。フォントを作るときに、text_font_create.cpp が決める ) ----
	int FontHeight;                     // 文字の高さ
	int MaxWidth;                       // 文字1つの最大幅
	int Ascent;                         // ベースラインから上端までの高さ
	int FontAddHeight;                  // サイズ補正で足した高さ
	int Space;                          // 字間( 本家の ManageData->Space。既定 0 )
	int UseTextOut;                     // 1：TextOut 方式で文字の絵を作る( GetGlyphOutline が使えないフォント )
	int SampleScale;                    // 大きく作って縮小する倍率( 1、4、8、16 )
	int UsePremulAlpha;                 // 文字のキャッシュを、乗算済みαにするか( SetFontCacheUsePremulAlphaFlag を、作成時に覚える )
	int TextureCacheFlag;               // 文字のキャッシュをテクスチャにするか( SetFontCacheToTextureFlag を、作成時に覚える。本家の TextureCacheFlag )
	FontKerningPair* KerningPairData;   // カーニング表( First、Second の昇順 )
	unsigned int KerningPairNum;        // カーニング表の数
	FontGlyphCache* GlyphCache;         // 文字のキャッシュ
	void* PF;                           // 環境依存の情報( Windows：GDI のフォント )
	int LineSpaceValid;                 // 1：LineSpace が有効( SetFontLineSpace された )
	int LineSpace;                      // 行間( 改行で下がる量 )
	int* LostFlag;                      // 削除したときに TRUE を入れる変数( SetFontLostFlag )。無ければ nullptr
	int DisableAdjustSize;              // 作ったときの、サイズの補正をしない設定
	int UseCharCodeFormat;              // このフォントに渡す文字列の文字コード形式( SetFontCharCodeFormatToHandle。-1：全体設定 SetUseCharCodeFormat に従う。本家の UseCharCodeFormat )
	int SubstitutionInfoNum;             // 代替フォントの数( AddSubstitutionFontToHandle )
	FontSubstitutionInfo SubstitutionInfo[FONT_SUBSTITUTION_MAXNUM]; // 代替フォント情報
	int ImageNum;                       // 画像に置き換えている文字の数( AddFontImageToHandle )
	FontImageInfo Image[FONT_GRAPHICHANDLE_IMAGE_MAXNUM]; // 画像に置き換えている文字の情報
};

// テキスト( 文字描画 )領域の初期化と終了( DirectX_Init / DirectX_End から呼ぶ )
// 初期化では、フォントハンドルの管理テーブルと、既定のフォントを作る。失敗で -1
int GraphicText_Init();
// 終了。全フォントハンドルを削除し、既定の設定も初期値に戻す
void GraphicText_End();

// フォントハンドルの管理テーブルを取得する
HandleTable* GraphicText_GetTable();

// フォントハンドルのデータを取得する。無効なハンドルなら nullptr
// FontHandle が DX_DEFAULT_FONT_HANDLE のときは、既定のフォントのハンドルを使う( 設定が変わっていれば、作り直す )
FontHandleData* GraphicText_Find(int FontHandle);

// SetFontCacheUsePremulAlphaFlag の設定を取得する( 0 か 1 )
int GraphicText_GetUsePremulAlphaFlag();

// ------------------------------------------------------------------------------------------------
// 文字のキャッシュ( 実装は text_font_create.cpp )と、文字列の幅( 実装は text_info.cpp )
// ------------------------------------------------------------------------------------------------

// 文字1つの情報( 本家の FONTCHARDATA )
struct FontGlyph
{
	int AddX;                           // 次の文字までの送り幅
	int SizeX;                          // 絵の幅( 絵が無い文字は 0 )
	int SizeY;                          // 絵の高さ( 絵が無い文字は 0 )
	int DrawX;                          // 描画位置のずれ( 左 )
	int DrawY;                          // 描画位置のずれ( 上 )
	int GraphIndexX;                    // キャッシュのテクスチャの中の、マスの列( 横 )
	int GraphIndexY;                    // キャッシュのテクスチャの中の、マスの行( 縦 )
	bool IsImage = false;               // 画像に置き換えた文字か( 真なら GraphHandle の画像を、そのまま描く。キャッシュのマスは使わない )
	int GraphHandle = -1;               // IsImage が真のときの、画像のグラフィックハンドル
};

// フォントを作った直後に呼ぶ( ハンドルの作成から )。環境依存の情報を決めて、キャッシュを作る。失敗で -1
int TextGlyph_Setup(FontHandleData* Font);

// フォントを削除するときに呼ぶ( ハンドルの終了処理から )。持っているものを全部解放する
void TextGlyph_Cleanup(FontHandleData* Font);

// 文字の情報を得る( キャッシュに無ければ作る )。作れなければ false
bool TextGlyph_Get(FontHandleData* Font, unsigned int CharCode, FontGlyph* Glyph);

// 描画に使う文字の情報を得る( 本家の GetFontCacheChar_Inline。text_font_substitute.cpp )
// Font のキャッシュに入れられなければ、代替フォントを、登録順に試す。見つかったら true
// UseFont：実際に使うフォント( 元のフォントか、代替フォント。失敗のときは、最後に試したフォント。本家と同じ )
// DrawOffsetX、DrawOffsetY：代替フォントを使ったときの、描画位置のずれ( 代替フォントの値 + 登録時の DrawX、DrawY )
// EnableImage：画像に置き換えた文字( AddFontImageToHandle )も探すか( 探すときは、キャッシュより先。見つかると Glyph.IsImage が真 )
bool TextGlyph_Resolve(FontHandleData* Font, unsigned int CharCode, bool EnableImage, FontHandleData** UseFont, int* DrawOffsetX, int* DrawOffsetY, FontGlyph* Glyph);

// 文字が、画像に置き換えられているか( そのフォント自身の登録だけ見る。本家の FontCacheStringAddToHandle が、キャッシュに入れない文字を決めるのと同じ。text_font_substitute.cpp )
bool TextGlyph_IsImageChar(const FontHandleData* Font, unsigned int CharCode);

// 文字1つを描く位置のずれを求める( 本家の「描画座標の準備」。text_font_substitute.cpp )
// 使うフォントが元と同じなら、FontAddHeight の補正。違うなら、DrawOffset × 倍率 と、使うフォントの FontAddHeight の補正
// 縦書きは、補正が X 側。PosInt が真なら整数に切り捨てる( 本家の _DTOL )、偽なら float にする
void TextGlyph_CharShift(const FontHandleData* Font, const FontHandleData* UseFont, int DrawOffsetX, int DrawOffsetY, bool Vertical, bool PosInt, double ExRateX, double ExRateY, double* ShiftX, double* ShiftY);

// 描く文字のマスに、「今のフレームで使った」印を付ける( text_font_substitute.cpp。マスの番号 = 列 × 縦の数 + 行 )
void TextGlyph_MarkUsed(FontGlyphCache* Cache, const FontGlyph& Glyph);

// キャッシュに書いた文字の絵を、テクスチャへ反映する( 描画の前、幅の計算の最後に呼ぶ )
void TextGlyph_Flush(FontHandleData* Font);

// 文字のキャッシュのテクスチャ( 画像ハンドル )を得る。まだ作られていなければ -1( 動作確認用 )
int TextGlyph_GetCacheGraph(FontHandleData* Font);

// 文字列の幅を求める( 本家の FontCacheStringDrawToHandleST の、幅だけを求める枝 )
// String は UTF-8。Length はバイト数( 負なら、ヌル文字まで )。戻り値は幅( 単位：ドット )
int TextGlyph_StringWidth(FontHandleData* Font, const char* String, int Length, int VerticalFlag);

// 文字のキャッシュ( 本家の FONTMANAGE の、キャッシュ関係 )
//   1枚のテクスチャに、MaxWidth 四方のマスを、縦に並べて( 縦が埋まったら右の列へ )貯める。
//   文字は、Index の位置のマスに入れ、前にあった文字は無効にする( 一周したら 0 に戻る )
struct FontGlyphSlot
{
	bool Valid;                         // 文字が入っているか
	unsigned int Code;                  // 入っている文字
	FontGlyph Glyph;                    // その文字の情報
	unsigned int UsedFrame;             // 最後に描いたフレーム( g_GraphicFrameSerial )。0 なら、まだ描いていない
};

struct FontGlyphCache
{
	std::unordered_map<unsigned int, int> Map;   // 文字コード → マスの番号
	std::vector<FontGlyphSlot> Slots;            // マス
	int Index;                                   // 次に文字を入れるマス
	int CacheWidth;                              // テクスチャの幅( px )。縁つきのフォントは、CacheHalf の 2 倍
	int CacheHalf;                               // 左半分( 本体 )の幅( px )。縁つきのフォントは、右半分( 縁 )が、この分だけ右にある
	int CacheHeight;                             // テクスチャの高さ( px )
	int LengthCharNum;                           // 縦1列に入る文字の数
	bool LayoutReady;                            // 大きさと数を決めたか
	int Graph;                                   // テクスチャ( 画像ハンドル )。未作成は -1
	std::vector<unsigned char> Pixels;           // テクスチャの内容の控え( RGBA )
	bool Dirty;                                  // テクスチャへ反映していない変更があるか
	int DirtyLeft, DirtyTop, DirtyRight, DirtyBottom;
};

// ------------------------------------------------------------------------------------------------
// text 関係の .cpp で共有する部品( text_init.cpp、text_font_create.cpp、text_info.cpp、text_draw.cpp )
// ------------------------------------------------------------------------------------------------
// 設定( 定義は text_init.cpp )
extern int g_DefaultFontHandle;
extern int g_UserDefaultFontHandle;
extern int g_UsePremulAlphaFlag;
extern int g_FontNotTextureFlag;
extern int g_FontTextureCacheBitDepth16Flag;
extern int g_DefaultFontSpace;
extern int g_DefaultFontLineSpaceValid;
extern int g_DefaultFontLineSpace;
extern int g_CacheCharNum;
extern int g_DisableAdjustFontSize;
extern int g_OnlyDrawType;
extern int g_IgnoreLFFlag;

// 部品( 定義の場所は、右の注釈のとおり )
int RefreshDefaultFont();   // text_init.cpp
bool SetupCacheLayout(FontHandleData* Font, FontGlyphCache* Cache);   // text_font_create.cpp
// ByteLengths を渡すと、1文字ごとのバイト数も入る( 壊れたバイトは 1 )
void DecodeUtf8(const char* String, int Length, std::vector<unsigned int>* Codes, std::vector<int>* ByteLengths = nullptr);   // text_info.cpp
// このフォントに渡す文字列の文字コード形式( UseCharCodeFormat が 0 以上ならそれ、-1 なら SetUseCharCodeFormat の値。text_info.cpp )
int GetFontDataCharCodeFormat(const FontHandleData* Font);
// 文字コード形式の文字列の、ヌル文字の手前までのバイト数( 本家の CL_strlen 相当。UTF-16 は 2 バイト、UTF-32 は 4 バイトのヌルまで )。MaxBytes で切る
size_t StrLenCharCode(int CharCodeFormat, const char* String, size_t MaxBytes = (size_t)-1);   // text_info.cpp
int CharCodeUnitBytes(int CharCodeFormat);                  // 文字コード形式の、コード単位のバイト数( 1、2、4 )。text_info.cpp
char* CopyFontNameByUnits(const char* Src, size_t Length);  // 名前を、SetUseCharCodeFormat の形式のコード単位で Length 個まで写した、ヌル終端の文字列( free で解放。失敗は NULL )。text_init.cpp
int GraphicText_GetWinCharSet(int CharSet);                 // DX_CHARSET_* → GDI の文字セット( 範囲外は DEFAULT_CHARSET )。text_font_create.cpp
// 文字コード形式の文字列( Length バイト )を、1文字ずつのコード( Unicode )にする。壊れた文字は '?' 1文字。UTF-8 は DecodeUtf8 と同じ
void DecodeCharCode(int CharCodeFormat, const char* String, int Length, std::vector<unsigned int>* Codes, std::vector<int>* ByteLengths = nullptr);   // text_info.cpp
int FindKerning(const FontHandleData* Font, unsigned int First, unsigned int Second);   // text_info.cpp
void FormatToBuffer(char* Buffer, size_t BufferSize, const char* FormatString, va_list VaList);   // text_draw.cpp

