// text_init.cpp : 既定のフォントの設定、初期化と終了、フォントハンドル

// std::min / std::max を使うので、windows.h を読む前に、min / max のマクロを無効にしておく
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

#include "text_internal.h"
#include "../image/image.h"
#include "../screen/screen.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../../system/charcode/charcode.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include "../image/image_internal.h"
#include "../graphic_internal.h"
#else
// Windows 以外( 文法の確認用 )
unsigned int g_GraphicFrameSerial = 1;
#endif


// ------------------------------------------------------------------------------------------------
// 既定のフォントの設定( 本家の FSYS.DefaultFont* )
// ------------------------------------------------------------------------------------------------
// ChangeFont や SetFontSize で変わり、既定のフォントハンドルは、その設定で作られる。
// 初期化前に呼んでも、値は覚えておき、初期化のときに使う。
static char g_DefaultFontName[FONT_NAME_BUFFER_SIZE] = "";
static int g_DefaultFontType = DEFAULT_FONT_TYPE;
static int g_DefaultFontSize = DEFAULT_FONT_SIZE;
static int g_DefaultFontThick = DEFAULT_FONT_THICKNESS;
// 文字列は UTF-8 なので、既定の文字セットは UTF-8
static int g_DefaultFontCharSet = DX_CHARSET_UTF8;
static int g_DefaultFontEdgeSize = DEFAULT_FONT_EDGESIZE;
static int g_DefaultFontItalic = 0;
// 文字セットが変わったか( 変わったら、既定のフォントを作り直す )
static bool g_DefaultFontCharSetChanged = true;

// 既定のフォントのハンドル( 削除されたら -1 になる )
int g_DefaultFontHandle = -1;
// ChangeFontFromHandle で指定された、既定のフォントとして使うハンドル( 0：指定なし。本家の FSYS.UserDefaultFontHandle )
int g_UserDefaultFontHandle = 0;
// SetFontCacheUsePremulAlphaFlag の設定
int g_UsePremulAlphaFlag = 0;
// SetFontCacheToTextureFlag の逆( 本家の FSYS.NotTextureFlag )
int g_FontNotTextureFlag = 0;
// SetFontCacheTextureColorBitDepth( 16 のとき 1。本家の FSYS.TextureCacheColorBitDepth16Flag )
int g_FontTextureCacheBitDepth16Flag = 0;

// 既定のフォントの字間・行間( SetFontSpace、SetFontLineSpace )。既定のフォントを作り直したときも、この値を使う
int g_DefaultFontSpace = 0;
int g_DefaultFontLineSpaceValid = 0;
int g_DefaultFontLineSpace = 0;

// フォント全体の設定( 本家の FSYS )
// SetFontCacheCharNum( 本家でも、メモリのキャッシュにしか使わない )
int g_CacheCharNum = 0;
// 1：フォントのサイズの補正をしない( SetFontUseAdjustSizeFlag の逆 )
int g_DisableAdjustFontSize = 0;
// 0：通常、1：本体のみ、2：縁のみ
int g_OnlyDrawType = 0;
// 1：描画と幅の計算で、\n を無視する
int g_IgnoreLFFlag = 0;

HandleTable* GraphicText_GetTable()
{
	return HandleManager_GetTable(DX_HANDLETYPE_FONT);
}

static int FontHandle_Initialize(HandleInfo* Info)
{
	// calloc で 0 になっている。他に初期化するものは無い
	(void)Info;
	return 0;
}

static int FontHandle_Terminate(HandleInfo* Info)
{
	// フォントが持っているものを解放する( 作りかけでも呼べる )
	TextGlyph_Cleanup((FontHandleData*)Info);
	return 0;
}

// フォント名を、バッファに写す( 入りきらなければ、UTF-8 の文字の途中で切らずに詰める )
static void CopyFontName(char* Dest, const char* Src)
{
	if (Src == nullptr)
	{
		Dest[0] = '\0';
		return;
	}
	size_t length = std::strlen(Src);
	if (length > FONT_NAME_BUFFER_SIZE - 1)
	{
		length = FONT_NAME_BUFFER_SIZE - 1;
		// 切る位置の文字が、文字の途中( 0x80〜0xBF )なら、文字の先頭まで戻る
		while (length > 0 && (((unsigned char)Src[length]) & 0xC0) == 0x80) length--;
	}
	std::memcpy(Dest, Src, length);
	Dest[length] = '\0';
}

// 引数のフォント名( SetUseCharCodeFormat の形式 )を、内部の UTF-8 にしてバッファに写す( NULL は空 )
static void FontNameToUtf8(char* Dest, const char* Src)
{
	if (Src == nullptr)
	{
		Dest[0] = '\0';
		return;
	}
	ConvString(Src, -1, GetUseCharCodeFormat(), Dest, FONT_NAME_BUFFER_SIZE, DX_CHARCODEFORMAT_UTF8);
}

// WithStrLen 版用：名前を、SetUseCharCodeFormat の形式のコード単位で Length 個まで( ヌル文字で止まる )写した、ヌル終端の文字列にする
// ( 本家の TCHAR_STRING_WITH_STRLEN_TO_TCHAR_STRING_ONE_BEGIN の CL_strncpy。文字の途中で切れても、そのまま )
// 戻り値は malloc した領域( 呼び出し側で free )。確保に失敗したら NULL
char* CopyFontNameByUnits(const char* Src, size_t Length)
{
	const size_t unit = (size_t)CharCodeUnitBytes(GetUseCharCodeFormat());
	if (Length >= ((size_t)-1) / unit - 1) return nullptr;
	char* buffer = (char*)std::malloc((Length + 1) * unit);
	if (buffer == nullptr) return nullptr;

	size_t i = 0;
	for (; i < Length; i++)
	{
		bool zero = true;
		for (size_t k = 0; k < unit; k++)
		{
			if (Src[i * unit + k] != '\0') { zero = false; break; }
		}
		if (zero) break;
		for (size_t k = 0; k < unit; k++) buffer[i * unit + k] = Src[i * unit + k];
	}
	for (size_t k = 0; k < unit; k++) buffer[i * unit + k] = '\0';
	return buffer;
}

// ------------------------------------------------------------------------------------------------
// ハンドルの作成( 本家の CreateFontToHandle_UseGParam / CreateFontToHandle_Static )
// ------------------------------------------------------------------------------------------------
static int CreateFontHandle(const char* FontName, int Size, int Thick, int FontType, int CharSet, int EdgeSize, int Italic, int Handle)
{
	HandleTable* table = GraphicText_GetTable();

	const int fontHandle = HandleTable_Add(table, 0, Handle);
	if (fontHandle == -1) return -1;

	FontHandleData* data = (FontHandleData*)HandleTable_Find(table, fontHandle);
	if (data == nullptr)
	{
		HandleTable_Sub(table, fontHandle, 0, 0);
		return -1;
	}

	// 文字セットの指定が無い( 範囲外 )ときは、覚えておく( 本家の DefaultCharSet )
	const int defaultCharSet = (CharSet < 0 || CharSet >= DX_CHARSET_NUM) ? 1 : 0;

	// 指定が負( -1 )のものは、既定の値にする
	if (FontType < 0) FontType = DEFAULT_FONT_TYPE;
	if (Size < 0) Size = DEFAULT_FONT_SIZE;
	if (Thick < 0) Thick = DEFAULT_FONT_THICKNESS;
	if (EdgeSize < 0) EdgeSize = DEFAULT_FONT_EDGESIZE;
	// 文字セットが範囲外なら、既定の文字セット
	if (CharSet < 0 || CharSet >= DX_CHARSET_NUM) CharSet = DX_CHARSET_UTF8;
	// 縁なしのフォントは、縁の太さを 0 にする
	if ((FontType & DX_FONTTYPE_EDGE) == 0) EdgeSize = 0;

	// 本家は、サイズと太さを 16bit、イタリックを 8bit で持つ
	data->Size = (int)(unsigned short)Size;
	data->Thick = (int)(unsigned short)Thick;
	data->Italic = (int)(unsigned char)Italic;
	data->CharSet = CharSet;
	data->FontType = FontType;
	data->EdgeSize = EdgeSize;
	data->DefaultCharSet = defaultCharSet;
	data->LineSpaceValid = 0;
	data->LineSpace = 0;
	data->LostFlag = nullptr;
	data->UseCharCodeFormat = -1;
	// 作ったときの設定を覚える( 本家の GParam->DisableAdjustFontSize )
	data->DisableAdjustSize = g_DisableAdjustFontSize;
	// 本家は、ハードウェアが使えない、などでも 0 になる。ここは、いつも使える
	data->TextureCacheFlag = g_FontNotTextureFlag ? 0 : 1;
	CopyFontName(data->FontName, FontName);

	// 環境依存の情報( 高さ、最大幅、カーニングなど )を決める。失敗したら、ハンドルを削除する
	if (TextGlyph_Setup(data) != 0)
	{
		HandleTable_Sub(table, fontHandle, 0, 0);
		return -1;
	}

	// フォント名の、SetUseCharCodeFormat の形式の版を作る( 本家の FontNameT。作ったときの設定の形式で作り、後で設定が変わっても作り直さない )
	ConvString(data->FontName, -1, DX_CHARCODEFORMAT_UTF8, data->FontNameT, sizeof(data->FontNameT), GetUseCharCodeFormat());

	return fontHandle;
}

// ------------------------------------------------------------------------------------------------
// 既定のフォントハンドルを、設定に合わせる( 本家の RefreshDefaultFont )
// ------------------------------------------------------------------------------------------------
int RefreshDefaultFont()
{
	// 設定が変わっていなければ、そのまま。変わっていれば、作り直す
	HandleTable* table = GraphicText_GetTable();
	if (table == nullptr || table->InitializeFlag == 0) return -1;

	if (g_DefaultFontHandle > 0)
	{
		FontHandleData* data = (FontHandleData*)HandleTable_Find(table, g_DefaultFontHandle);
		if (data != nullptr)
		{
			int fontType = g_DefaultFontType;
			int size = g_DefaultFontSize;
			int thick = g_DefaultFontThick;
			int edgeSize = (g_DefaultFontType & DX_FONTTYPE_EDGE) ? g_DefaultFontEdgeSize : -1;

			if (fontType == -1) fontType = DEFAULT_FONT_TYPE;
			if (edgeSize > 1) fontType |= DX_FONTTYPE_EDGE;
			if (size == -1) size = DEFAULT_FONT_SIZE;
			if (thick == -1) thick = DEFAULT_FONT_THICKNESS;
			if (edgeSize == -1) edgeSize = DEFAULT_FONT_EDGESIZE;

			if ((g_DefaultFontName[0] == '\0' || std::strcmp(g_DefaultFontName, data->FontName) == 0) &&
				fontType == data->FontType &&
				size == data->Size &&
				thick == data->Thick &&
				!g_DefaultFontCharSetChanged &&
				((fontType & DX_FONTTYPE_EDGE) == 0 || edgeSize == data->EdgeSize) &&
				g_DefaultFontItalic == data->Italic)
			{
				return 0;
			}

			// 設定が変わっているので、削除して作り直す( 削除すると g_DefaultFontHandle は -1 になる )
			HandleTable_Sub(table, g_DefaultFontHandle, 0, 0);
		}
	}

	g_DefaultFontHandle = CreateFontHandle(
		g_DefaultFontName, g_DefaultFontSize, g_DefaultFontThick, g_DefaultFontType, g_DefaultFontCharSet,
		(g_DefaultFontType & DX_FONTTYPE_EDGE) ? g_DefaultFontEdgeSize : -1, g_DefaultFontItalic, -1);
	g_DefaultFontCharSetChanged = false;
	if (g_DefaultFontHandle == -1) return -1;

	// 削除されたら、g_DefaultFontHandle に -1 を書き込む
	HandleTable_SetDeleteFlag(table, g_DefaultFontHandle, &g_DefaultFontHandle);

	// 既定の字間・行間を、作ったフォントに適用する( 本家の RefreshDefaultFont の末尾 )
	{
		FontHandleData* created = (FontHandleData*)HandleTable_Find(table, g_DefaultFontHandle);
		if (created != nullptr)
		{
			created->Space = g_DefaultFontSpace;
			if (g_DefaultFontLineSpaceValid)
			{
				created->LineSpaceValid = 1;
				created->LineSpace = g_DefaultFontLineSpace;
			}
		}
	}
	return 0;
}

FontHandleData* GraphicText_Find(int FontHandle)
{
	HandleTable* table = GraphicText_GetTable();
	if (table == nullptr || table->InitializeFlag == 0) return nullptr;

	// 既定のフォントを指定されたら、設定に合わせた既定のフォントのハンドルにする
	if (FontHandle == DX_DEFAULT_FONT_HANDLE)
	{
		// ChangeFontFromHandle で指定されていれば、それを使う( 本家の DEFAULT_FONT_HANDLE_SETUP )
		if (g_UserDefaultFontHandle > 0)
		{
			FontHandle = g_UserDefaultFontHandle;
		}
		else
		{
			if (RefreshDefaultFont() != 0) return nullptr;
			FontHandle = g_DefaultFontHandle;
		}
	}

	return (FontHandleData*)HandleTable_Check(table, FontHandle);
}

int GraphicText_GetUsePremulAlphaFlag()
{
	return g_UsePremulAlphaFlag;
}

// ------------------------------------------------------------------------------------------------
// 初期化と終了
// ------------------------------------------------------------------------------------------------
int GraphicText_Init()
{
	if (HandleTable_Initialize(GraphicText_GetTable(), DX_HANDLETYPE_FONT, sizeof(FontHandleData), MAX_FONT_NUM,
		FontHandle_Initialize, FontHandle_Terminate, nullptr, "Font") != 0) return -1;

	// 既定のフォントを作る( 初期化前に決めた設定があれば、それを使う )
	g_DefaultFontHandle = -1;
	g_DefaultFontCharSetChanged = true;
	if (RefreshDefaultFont() != 0) return -1;
	return 0;
}

void GraphicText_End()
{
	HandleTable_Terminate(GraphicText_GetTable());

	// 既定の設定は、初期値に戻す( 次の初期化では、初期値から始まる )
	g_DefaultFontName[0] = '\0';
	g_DefaultFontType = DEFAULT_FONT_TYPE;
	g_DefaultFontSize = DEFAULT_FONT_SIZE;
	g_DefaultFontThick = DEFAULT_FONT_THICKNESS;
	g_DefaultFontCharSet = DX_CHARSET_UTF8;
	g_DefaultFontEdgeSize = DEFAULT_FONT_EDGESIZE;
	g_DefaultFontItalic = 0;
	g_DefaultFontCharSetChanged = true;
	g_DefaultFontHandle = -1;
	g_UserDefaultFontHandle = 0;
	g_UsePremulAlphaFlag = 0;
	g_FontNotTextureFlag = 0;
	g_FontTextureCacheBitDepth16Flag = 0;
	g_DefaultFontSpace = 0;
	g_DefaultFontLineSpaceValid = 0;
	g_DefaultFontLineSpace = 0;
	g_CacheCharNum = 0;
	g_DisableAdjustFontSize = 0;
	g_OnlyDrawType = 0;
	g_IgnoreLFFlag = 0;
}

// ------------------------------------------------------------------------------------------------
// 既定のフォントの設定
// ------------------------------------------------------------------------------------------------

// フォントのサイズを設定する( -1 で既定の値 )
int SetFontSize(int FontSize)
{
	if (FontSize == -1) FontSize = DEFAULT_FONT_SIZE;
	g_DefaultFontSize = FontSize;
	// 初期化前なら、何もしない( 値は覚えておく )
	RefreshDefaultFont();
	return 0;
}

// フォントの太さを設定する( -1 で既定の値 )
int SetFontThickness(int ThickPal)
{
	if (ThickPal == -1) ThickPal = DEFAULT_FONT_THICKNESS;
	g_DefaultFontThick = ThickPal;
	RefreshDefaultFont();
	return 0;
}

// 既定のフォントで使うフォントを変更する( FontName は SetUseCharCodeFormat の形式。NULL か空でシステムの既定のフォント )
int ChangeFont(const char* FontName, int CharSet)
{
	FontNameToUtf8(g_DefaultFontName, FontName);
	if (g_DefaultFontCharSet != CharSet)
	{
		g_DefaultFontCharSetChanged = true;
		g_DefaultFontCharSet = CharSet;
	}
	RefreshDefaultFont();
	return 0;
}

// フォントのタイプを変更する( -1 で既定の値 )
int ChangeFontType(int FontType)
{
	if (FontType == -1) FontType = DEFAULT_FONT_TYPE;
	g_DefaultFontType = FontType;
	RefreshDefaultFont();
	return 0;
}

// フォントキャッシュの画像を、乗算済みアルファの形式にするか( 0 以外：する )を設定する
int SetFontCacheUsePremulAlphaFlag(int Flag)
{
	g_UsePremulAlphaFlag = Flag == 0 ? 0 : 1;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// フォントのキャッシュの、テクスチャの設定( 本家の SetFontCacheToTextureFlag など )
// ------------------------------------------------------------------------------------------------
// 作成するフォントのキャッシュを、テクスチャにするかを設定する( 0 以外：する )
int SetFontCacheToTextureFlag(int Flag)
{
	// このライブラリの文字のキャッシュは、いつもテクスチャなので、設定は、覚えて返すだけ( 描画は変わらない )
	// 本家の Chache は、Cache の綴りまちがい( 別名として、同じ動きの関数がある )
	g_FontNotTextureFlag = Flag ? 0 : 1;
	return 0;
}

int SetFontChacheToTextureFlag(int Flag)
{
	return SetFontCacheToTextureFlag(Flag);
}

// 作成するフォントのキャッシュを、テクスチャにするかを取得する
int GetFontCacheToTextureFlag(void)
{
	return g_FontNotTextureFlag ? 0 : 1;
}

int GetFontChacheToTextureFlag(void)
{
	return GetFontCacheToTextureFlag();
}

// 指定のフォントのキャッシュが、テクスチャかを取得する( 戻り値：1 か 0、無効なハンドルは -1 )
int CheckFontCacheToTextureFlag(int FontHandle)
{
	FontHandleData* data = GraphicText_Find(FontHandle);
	if (data == nullptr) return -1;
	return data->TextureCacheFlag;
}

int CheckFontChacheToTextureFlag(int FontHandle)
{
	return CheckFontCacheToTextureFlag(FontHandle);
}

// 作成するフォントのキャッシュのテクスチャの、色のビット数を設定する( 16 のとき 16 ビット、それ以外は 32 ビット )
int SetFontCacheTextureColorBitDepth(int ColorBitDepth)
{
	g_FontTextureCacheBitDepth16Flag = ColorBitDepth == 16 ? 1 : 0;
	return 0;
}

// 作成するフォントのキャッシュのテクスチャの、色のビット数を取得する( 16 か 32 )
int GetFontCacheTextureColorBitDepth(void)
{
	return g_FontTextureCacheBitDepth16Flag ? 16 : 32;
}

// ------------------------------------------------------------------------------------------------
// フォントハンドル
// ------------------------------------------------------------------------------------------------

// フォントハンドルを作成する( FontName は SetUseCharCodeFormat の形式。Handle は作りたいハンドル値の指定で、-1 なら自動 )
int CreateFontToHandle(const char* FontName, int Size, int Thick, int FontType, int CharSet, int EdgeSize, int Italic, int Handle)
{
	HandleTable* table = GraphicText_GetTable();
	if (table == nullptr || table->InitializeFlag == 0) return -1;
	char name[FONT_NAME_BUFFER_SIZE];
	FontNameToUtf8(name, FontName);
	return CreateFontHandle(name, Size, Thick, FontType, CharSet, EdgeSize, Italic, Handle);
}

// フォントハンドルを削除する( DX_DEFAULT_FONT_HANDLE は指定できない。本家と同じ )
int DeleteFontToHandle(int FontHandle)
{
	return HandleTable_Sub(GraphicText_GetTable(), FontHandle, 0, 0);
}

// 全てのフォントハンドルを削除して、既定のフォントを、今の設定で作り直す
int InitCacheFontToHandle()
{
	HandleTable* table = GraphicText_GetTable();
	if (table == nullptr || table->InitializeFlag == 0) return -1;

	// 作り直すと添字の範囲が変わることがあるので、AreaMax は毎回読む( 本家と同じ )
	for (int i = table->AreaMin; i <= table->AreaMax; i++)
	{
		const FontHandleData* data = (const FontHandleData*)table->Handle[i];
		if (data == nullptr) continue;

		// 削除するとデータが無くなるので、先に控える
		char fontName[FONT_NAME_BUFFER_SIZE];
		std::memcpy(fontName, data->FontName, sizeof(fontName));
		const int handle = data->Info.Handle;
		const int size = data->Size;
		const int thick = data->Thick;
		const int fontType = data->FontType;
		const int charSet = data->CharSet;
		const int edgeSize = data->EdgeSize;
		const int italic = data->Italic;
		const int space = data->Space;
		const int lineSpaceValid = data->LineSpaceValid;
		const int lineSpace = data->LineSpace;
		const int useCharCodeFormat = data->UseCharCodeFormat;

		// 本家と同じく、一度削除する( SetFontLostFlag の変数は TRUE になる。既定のフォントは、次に使うときに別に作られる )
		HandleTable_Sub(table, handle, 0, 0);
		if (CreateFontHandle(fontName, size, thick, fontType, charSet, edgeSize, italic, handle) == -1) continue;

		FontHandleData* created = (FontHandleData*)HandleTable_Find(table, handle);
		if (created == nullptr) continue;
		created->Space = space;
		if (lineSpaceValid)
		{
			created->LineSpaceValid = 1;
			created->LineSpace = lineSpace;
		}
		created->UseCharCodeFormat = useCharCodeFormat;
	}
	return 0;
}

int InitFontToHandle(void)
{
	HandleTable* table = GraphicText_GetTable();
	if (table == nullptr || table->InitializeFlag == 0) return -1;

	// 既定のフォントも削除される( g_DefaultFontHandle は -1 になる )
	HandleTable_SubAll(table, nullptr);
	g_DefaultFontHandle = -1;
	g_DefaultFontCharSetChanged = true;
	return RefreshDefaultFont();
}

// フォントの情報を得る( FontName は 256 バイト以上の領域が必要。使わないものは NULL )
int GetFontStateToHandle(char* FontName, int* Size, int* Thick, int FontHandle, int* FontType, int* CharSet, int* EdgeSize, int* Italic)
{
	FontHandleData* data = GraphicText_Find(FontHandle);
	if (data == nullptr) return -1;

	// 名前は、そのフォントの文字コード形式で返す( 本家は GetFontHandleCharCodeFormat の形式。256 バイトで切る )
	if (FontName) ConvString(data->FontName, -1, DX_CHARCODEFORMAT_UTF8, FontName, FONT_NAME_BUFFER_SIZE, GetFontDataCharCodeFormat(data));
	if (Thick) *Thick = data->Thick;
	if (Size) *Size = data->Size;
	if (FontType) *FontType = data->FontType;
	if (CharSet) *CharSet = data->CharSet;
	if (EdgeSize) *EdgeSize = data->EdgeSize;
	if (Italic) *Italic = data->Italic;
	return 0;
}

// デフォルトフォントハンドルとして使用するフォントハンドルを変更する( 本家は、ハンドルの有効性を見ない )
int ChangeFontFromHandle(int FontHandle)
{
	g_UserDefaultFontHandle = FontHandle;
	return 0;
}

// フォントハンドルのフォント名を取得する( SetUseCharCodeFormat の形式で、作成時に作った名前。無効なハンドルは NULL )
const char* GetFontNameToHandle(int FontHandle)
{
	FontHandleData* data = GraphicText_Find(FontHandle);
	if (data == nullptr) return nullptr;
	return data->FontNameT;
}

// デフォルトフォントハンドルのフォント名を取得する
const char* GetFontName(void)
{
	return GetFontNameToHandle(DX_DEFAULT_FONT_HANDLE);
}

// デフォルトフォントの設定を一括で変更する( FontName は SetUseCharCodeFormat の形式 )
int SetDefaultFontState(const char* FontName, int Size, int Thick, int FontType, int CharSet, int EdgeSize, int Italic)
{
	if (FontType < 0) FontType = DEFAULT_FONT_TYPE;
	if (EdgeSize > 1) FontType |= DX_FONTTYPE_EDGE;

	if (Size < 0) Size = DEFAULT_FONT_SIZE;
	if (Thick < 0) Thick = DEFAULT_FONT_THICKNESS;
	if (EdgeSize < 0) EdgeSize = DEFAULT_FONT_EDGESIZE;

	FontNameToUtf8(g_DefaultFontName, FontName);
	g_DefaultFontType = FontType;
	g_DefaultFontSize = Size;
	g_DefaultFontThick = Thick;
	if (g_DefaultFontCharSet != CharSet)
	{
		g_DefaultFontCharSetChanged = true;
		g_DefaultFontCharSet = CharSet;
	}
	g_DefaultFontEdgeSize = EdgeSize;
	g_DefaultFontItalic = Italic;

	// 初期化前なら、何もしない( 値は覚えておく )
	RefreshDefaultFont();
	return 0;
}

// フォントハンドルを作成する( 名前の長さ指定版。FontNameLength は、SetUseCharCodeFormat の形式のコード単位の数 )
int CreateFontToHandleWithStrLen(const char* FontName, size_t FontNameLength, int Size, int Thick, int FontType, int CharSet, int EdgeSize, int Italic, int Handle)
{
	HandleTable* table = GraphicText_GetTable();
	if (table == nullptr || table->InitializeFlag == 0) return -1;

	// 本家は、長さの分だけを ConvString で変換する( NULL は、そのまま NULL = システムの既定のフォント )
	char name[FONT_NAME_BUFFER_SIZE];
	if (FontName != nullptr)
	{
		ConvString(FontName, (int)FontNameLength, GetUseCharCodeFormat(), name, sizeof(name), DX_CHARCODEFORMAT_UTF8);
	}
	else
	{
		name[0] = '\0';
	}
	return CreateFontHandle(name, Size, Thick, FontType, CharSet, EdgeSize, Italic, Handle);
}

// 既定のフォントで使うフォントを変更する( 名前の長さ指定版 )
int ChangeFontWithStrLen(const char* FontName, size_t FontNameLength, int CharSet)
{
	if (FontName == nullptr) return ChangeFont(nullptr, CharSet);

	char* name = CopyFontNameByUnits(FontName, FontNameLength);
	if (name == nullptr) return -1;
	const int result = ChangeFont(name, CharSet);
	std::free(name);
	return result;
}

// デフォルトフォントの設定を一括で変更する( 名前の長さ指定版 )
int SetDefaultFontStateWithStrLen(const char* FontName, size_t FontNameLength, int Size, int Thick, int FontType, int CharSet, int EdgeSize, int Italic)
{
	if (FontName == nullptr) return SetDefaultFontState(nullptr, Size, Thick, FontType, CharSet, EdgeSize, Italic);

	char* name = CopyFontNameByUnits(FontName, FontNameLength);
	if (name == nullptr) return -1;
	const int result = SetDefaultFontState(name, Size, Thick, FontType, CharSet, EdgeSize, Italic);
	std::free(name);
	return result;
}


