#pragma once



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

// 文字コード形式
#define DX_CHARCODEFORMAT_SHIFTJIS 932 // シフトJISコード
#define DX_CHARCODEFORMAT_GB2312 936 // 簡体字文字コード
#define DX_CHARCODEFORMAT_UHC 949 // ハングル文字コード
#define DX_CHARCODEFORMAT_BIG5 950 // 繁体文字コード
#define DX_CHARCODEFORMAT_UTF16LE 1200 // UTF-16 リトルエンディアン
#define DX_CHARCODEFORMAT_UTF16BE 1201 // UTF-16 ビッグエンディアン
#define DX_CHARCODEFORMAT_WINDOWS_1252 1252 // 欧文(ラテン文字の文字コード)
#define DX_CHARCODEFORMAT_ISO_IEC_8859_15 32764 // 欧文(ラテン文字の文字コード)
#define DX_CHARCODEFORMAT_UTF8 65001 // UTF-8
#define DX_CHARCODEFORMAT_ASCII 32765 // アスキー文字コード
#define DX_CHARCODEFORMAT_UTF32LE 32766 // UTF-32 リトルエンディアン
#define DX_CHARCODEFORMAT_UTF32BE 32767 // UTF-32 ビッグエンディアン