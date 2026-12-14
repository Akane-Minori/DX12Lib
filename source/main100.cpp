// ================================================================================================
// DX12Lib の確認用プログラム( ブレンドモード：NOBLEND、ALPHA、ADD、SUB、MUL、DESTCOLOR。アルファテスト、Zバッファの設定と深度バッファ、Zバッファを使った図形と画像の描画、Zバッファへの描画( ToZBuffer )、Zバッファの作成設定と描画先ごとのZバッファ、マスク( データとマスク画面のバッファ、描画への効果 ) )
// 起動して 3 フレーム目に確認を実行して、結果をコンソールに出す。W キーで、もう一度実行する。ESC で終了。
// 期待値は、本家の D3D11 のブレンド表( g_DefaultBlendDescArray )と、描画準備のブレンドモードの決め方から出した。
// 行頭は「blend:」。行末の「(expected ...)」と合わない行には「<-- NG」が付く。
// ================================================================================================
#include "dx12lib.h"
#include "graphic/draw_setting/draw_setting_internal.h"
#include "graphic/graphic_internal.h"
#include "graphic/screen/screen_internal.h"
#include "graphic/mask/mask.h"
#include "graphic/mask/mask_internal.h"
#include "system/handle/handle_internal.h"
#include "system/handle/async_loader_internal.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>

int SetUseASyncLoadFlag(int Flag); // system.cpp( ヘッダーには、まだ宣言が無い )

static int g_NgCount = 0;

static unsigned int PixelAt(int x, int y)
{
	return GetPixel(x, y) & 0xFFFFFF;
}

static void CheckPixel(const char* label, int x, int y, unsigned int expected)
{
	const unsigned int got = PixelAt(x, y);
	if (got != expected) g_NgCount++;
	printf("blend: %-52s = %06X (expected %06X)%s\n", label, got, expected, got == expected ? "" : " <-- NG");
}

static void CheckInt(const char* label, int got, int expected)
{
	if (got != expected) g_NgCount++;
	printf("blend: %-52s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : " <-- NG");
}

// 1 つの確認に使う場所( 8x8 の箱。cell ごとに、重ならない位置 )
static void CellPos(int cell, int* x, int* y)
{
	*x = 8 + (cell % 12) * 24;
	*y = 8 + (cell / 12) * 24;
}

// 図形：描画先の色 dest を敷いてから、モードと値を設定して、src の箱を描き、中央の画素を調べる
static void PrimTest(const char* label, int cell, unsigned int dest, int mode, int param, unsigned int src, unsigned int expected)
{
	int x = 0, y = 0;
	CellPos(cell, &x, &y);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DrawBox(x, y, x + 8, y + 8, dest, TRUE);
	SetDrawBlendMode(mode, param);
	DrawBox(x, y, x + 8, y + 8, src, TRUE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	CheckPixel(label, x + 4, y + 4, expected);
}

// 画像( 不透明 )：描画先の色 dest を敷いてから、モードと値を設定して、画像を描き、中央の画素を調べる
static void ImgTest(const char* label, int cell, int img, int transFlag, unsigned int dest, int mode, int param, unsigned int expected)
{
	int x = 0, y = 0;
	CellPos(cell, &x, &y);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DrawBox(x, y, x + 8, y + 8, dest, TRUE);
	SetDrawBlendMode(mode, param);
	DrawGraph(x, y, img, transFlag);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	CheckPixel(label, x + 4, y + 4, expected);
}

// 図形のブレンド( 本家の表：ADD = SRC_ALPHA, ONE。SUB = SRC_ALPHA, ONE の REV_SUBTRACT。MUL = ZERO, SRC_COLOR。DESTCOLOR = ZERO, ONE )
static void CheckPrimitive()
{
	const unsigned int black = GetColor(0, 0, 0);
	int c = 0;
	PrimTest("prim NOBLEND: src replaces dest", c++, GetColor(9, 9, 9), DX_BLENDMODE_NOBLEND, 0, GetColor(200, 100, 50), GetColor(200, 100, 50));
	PrimTest("prim NOBLEND, param ignored", c++, GetColor(9, 9, 9), DX_BLENDMODE_NOBLEND, 77, GetColor(200, 100, 50), GetColor(200, 100, 50));
	PrimTest("prim ALPHA 128 over black", c++, black, DX_BLENDMODE_ALPHA, 128, GetColor(200, 200, 200), GetColor(100, 100, 100));
	PrimTest("prim ALPHA 255", c++, GetColor(9, 9, 9), DX_BLENDMODE_ALPHA, 255, GetColor(200, 100, 50), GetColor(200, 100, 50));
	PrimTest("prim ADD 255", c++, GetColor(50, 60, 70), DX_BLENDMODE_ADD, 255, GetColor(100, 100, 100), GetColor(150, 160, 170));
	PrimTest("prim ADD 128", c++, GetColor(50, 60, 70), DX_BLENDMODE_ADD, 128, GetColor(100, 100, 100), GetColor(100, 110, 120));
	PrimTest("prim ADD 255: clamps at 255", c++, GetColor(200, 200, 200), DX_BLENDMODE_ADD, 255, GetColor(100, 100, 100), GetColor(255, 255, 255));
	PrimTest("prim ADD 0: no change", c++, GetColor(50, 60, 70), DX_BLENDMODE_ADD, 0, GetColor(100, 100, 100), GetColor(50, 60, 70));
	PrimTest("prim SUB 255", c++, GetColor(200, 200, 200), DX_BLENDMODE_SUB, 255, GetColor(100, 50, 0), GetColor(100, 150, 200));
	PrimTest("prim SUB 128", c++, GetColor(200, 200, 200), DX_BLENDMODE_SUB, 128, GetColor(100, 100, 100), GetColor(150, 150, 150));
	PrimTest("prim SUB 255: clamps at 0", c++, GetColor(50, 50, 50), DX_BLENDMODE_SUB, 255, GetColor(100, 100, 100), GetColor(0, 0, 0));
	PrimTest("prim MUL 255", c++, GetColor(255, 128, 0), DX_BLENDMODE_MUL, 255, GetColor(128, 255, 255), GetColor(128, 128, 0));
	PrimTest("prim MUL 255: white src keeps dest", c++, GetColor(40, 80, 120), DX_BLENDMODE_MUL, 255, GetColor(255, 255, 255), GetColor(40, 80, 120));
	PrimTest("prim DESTCOLOR 255: dest kept", c++, GetColor(10, 20, 30), DX_BLENDMODE_DESTCOLOR, 255, GetColor(255, 0, 0), GetColor(10, 20, 30));
	PrimTest("prim DESTCOLOR 0: dest kept", c++, GetColor(10, 20, 30), DX_BLENDMODE_DESTCOLOR, 0, GetColor(255, 0, 0), GetColor(10, 20, 30));
	// 対応していないモード( XOR = 6 )は、保存するだけで、ブレンドしない( 本家の表の XOR は、ブレンドなしの行 )
	PrimTest("prim XOR(6) 128: not blended", c++, black, 6, 128, GetColor(10, 20, 30), GetColor(10, 20, 30));
}

// 画像のブレンド( TransFlag が偽でも、ADD、SUB、MUL、DESTCOLOR、ALPHA は、そのモードで描く )
static void CheckImage(int img)
{
	const unsigned int black = GetColor(0, 0, 0);
	int c = 48;
	ImgTest("image NOBLEND, TransFlag FALSE", c++, img, FALSE, GetColor(9, 9, 9), DX_BLENDMODE_NOBLEND, 0, GetColor(100, 150, 200));
	ImgTest("image NOBLEND, TransFlag TRUE( opaque )", c++, img, TRUE, GetColor(9, 9, 9), DX_BLENDMODE_NOBLEND, 0, GetColor(100, 150, 200));
	ImgTest("image ALPHA 128, TransFlag FALSE", c++, img, FALSE, black, DX_BLENDMODE_ALPHA, 128, GetColor(50, 75, 100));
	ImgTest("image ALPHA 128, TransFlag TRUE", c++, img, TRUE, black, DX_BLENDMODE_ALPHA, 128, GetColor(50, 75, 100));
	ImgTest("image ADD 255, TransFlag FALSE", c++, img, FALSE, GetColor(50, 50, 50), DX_BLENDMODE_ADD, 255, GetColor(150, 200, 250));
	ImgTest("image ADD 255, TransFlag TRUE", c++, img, TRUE, GetColor(50, 50, 50), DX_BLENDMODE_ADD, 255, GetColor(150, 200, 250));
	ImgTest("image SUB 255, TransFlag FALSE", c++, img, FALSE, GetColor(255, 255, 255), DX_BLENDMODE_SUB, 255, GetColor(155, 105, 55));
	ImgTest("image MUL 255, TransFlag FALSE", c++, img, FALSE, GetColor(255, 128, 0), DX_BLENDMODE_MUL, 255, GetColor(100, 75, 0));
	ImgTest("image DESTCOLOR 255, TransFlag FALSE", c++, img, FALSE, GetColor(10, 20, 30), DX_BLENDMODE_DESTCOLOR, 255, GetColor(10, 20, 30));
	ImgTest("image DESTCOLOR 255, TransFlag TRUE", c++, img, TRUE, GetColor(10, 20, 30), DX_BLENDMODE_DESTCOLOR, 255, GetColor(10, 20, 30));
	ImgTest("image XOR(6) 128, TransFlag FALSE: not blended", c++, img, FALSE, black, 6, 128, GetColor(100, 150, 200));
}

// アルファテスト：描く画素のα( ALPHA の BlendParam = 100 )を、基準値と比べて、通らない画素は描かない
// 白( 255 )を ALPHA 100 で黒に描く。通れば 100 の灰色、通らなければ黒のまま
static void AlphaTestPrim(const char* label, int cell, int cmp, int ref, unsigned int expected)
{
	int x = 0, y = 0;
	CellPos(cell, &x, &y);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawAlphaTest(-1, 0);
	DrawBox(x, y, x + 8, y + 8, GetColor(0, 0, 0), TRUE);
	SetDrawAlphaTest(cmp, ref);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 100);
	DrawBox(x, y, x + 8, y + 8, GetColor(255, 255, 255), TRUE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawAlphaTest(-1, 0);
	CheckPixel(label, x + 4, y + 4, expected);
}

// 画像版：色は 100, 150, 200 の画像を ALPHA 100 で黒に描く。通れば ( 39, 59, 78 )、通らなければ黒のまま
static void AlphaTestImg(const char* label, int cell, int img, int transFlag, int cmp, int ref, unsigned int expected)
{
	int x = 0, y = 0;
	CellPos(cell, &x, &y);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawAlphaTest(-1, 0);
	DrawBox(x, y, x + 8, y + 8, GetColor(0, 0, 0), TRUE);
	SetDrawAlphaTest(cmp, ref);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 100);
	DrawGraph(x, y, img, transFlag);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawAlphaTest(-1, 0);
	CheckPixel(label, x + 4, y + 4, expected);
}

static void CheckAlphaTest(int img)
{
	const unsigned int pass = GetColor(100, 100, 100);
	const unsigned int fail = GetColor(0, 0, 0);
	int tm = 0, tp = 0;
	CheckInt("SetDrawAlphaTest( GREATER, 300 ): return", SetDrawAlphaTest(DX_CMP_GREATER, 300), 0);
	CheckInt("GetDrawAlphaTest: return", GetDrawAlphaTest(&tm, &tp), 0);
	CheckInt("GetDrawAlphaTest: mode", tm, DX_CMP_GREATER);
	CheckInt("GetDrawAlphaTest: param( clamped to 255 )", tp, 255);
	CheckInt("SetDrawAlphaTest( LESS, -5 ): return", SetDrawAlphaTest(DX_CMP_LESS, -5), 0);
	GetDrawAlphaTest(&tm, &tp);
	CheckInt("GetDrawAlphaTest: param( clamped to 0 )", tp, 0);
	CheckInt("GetDrawAlphaTest( NULL, NULL ): return", GetDrawAlphaTest(nullptr, nullptr), 0);
	SetDrawAlphaTest(-1, 0);
	GetDrawAlphaTest(&tm, &tp);
	CheckInt("SetDrawAlphaTest( -1, 0 ): mode", tm, -1);

	int c = 16;
	AlphaTestPrim("atest prim: off( -1 )", c++, -1, 0, pass);
	AlphaTestPrim("atest prim: NEVER", c++, DX_CMP_NEVER, 0, fail);
	AlphaTestPrim("atest prim: LESS 100 ( 100 < 100 )", c++, DX_CMP_LESS, 100, fail);
	AlphaTestPrim("atest prim: LESS 101 ( 100 < 101 )", c++, DX_CMP_LESS, 101, pass);
	AlphaTestPrim("atest prim: EQUAL 100", c++, DX_CMP_EQUAL, 100, pass);
	AlphaTestPrim("atest prim: EQUAL 101", c++, DX_CMP_EQUAL, 101, fail);
	AlphaTestPrim("atest prim: LESSEQUAL 100", c++, DX_CMP_LESSEQUAL, 100, pass);
	AlphaTestPrim("atest prim: LESSEQUAL 99", c++, DX_CMP_LESSEQUAL, 99, fail);
	AlphaTestPrim("atest prim: GREATER 100 ( 100 > 100 )", c++, DX_CMP_GREATER, 100, fail);
	AlphaTestPrim("atest prim: GREATER 99 ( 100 > 99 )", c++, DX_CMP_GREATER, 99, pass);
	AlphaTestPrim("atest prim: NOTEQUAL 100", c++, DX_CMP_NOTEQUAL, 100, fail);
	AlphaTestPrim("atest prim: NOTEQUAL 101", c++, DX_CMP_NOTEQUAL, 101, pass);
	AlphaTestPrim("atest prim: GREATEREQUAL 100", c++, DX_CMP_GREATEREQUAL, 100, pass);
	AlphaTestPrim("atest prim: GREATEREQUAL 101", c++, DX_CMP_GREATEREQUAL, 101, fail);
	AlphaTestPrim("atest prim: ALWAYS", c++, DX_CMP_ALWAYS, 0, pass);
	AlphaTestPrim("atest prim: out of range mode( 99 ): off", c++, 99, 0, pass);
	AlphaTestPrim("atest prim: out of range mode( 0 ): off", c++, 0, 255, pass);

	const unsigned int ipass = GetColor(39, 59, 78);
	c = 60;
	AlphaTestImg("atest image: off( -1 ), TransFlag TRUE", c++, img, TRUE, -1, 0, ipass);
	AlphaTestImg("atest image: GREATER 100 fails, TransFlag TRUE", c++, img, TRUE, DX_CMP_GREATER, 100, fail);
	AlphaTestImg("atest image: GREATER 99 passes, TransFlag TRUE", c++, img, TRUE, DX_CMP_GREATER, 99, ipass);
	AlphaTestImg("atest image: GREATER 100 fails, TransFlag FALSE", c++, img, FALSE, DX_CMP_GREATER, 100, fail);
	AlphaTestImg("atest image: GREATER 99 passes, TransFlag FALSE", c++, img, FALSE, DX_CMP_GREATER, 99, ipass);
	AlphaTestImg("atest image: LESS 101 passes", c++, img, TRUE, DX_CMP_LESS, 101, ipass);
	AlphaTestImg("atest image: NEVER", c++, img, TRUE, DX_CMP_NEVER, 0, fail);
	AlphaTestImg("atest image: ALWAYS", c++, img, TRUE, DX_CMP_ALWAYS, 0, ipass);
}

// SetDrawBlendMode の値の扱い( 本家：モードは確かめずに保存、BlendParam は 0〜255 に丸める、常に 0 を返す )
static void CheckSetting()
{
	CheckInt("SetDrawBlendMode( ALPHA, 128 ): return", SetDrawBlendMode(DX_BLENDMODE_ALPHA, 128), 0);
	CheckInt("SetDrawBlendMode( ALPHA, 128 ): mode", DrawSetting_GetBlendMode(), DX_BLENDMODE_ALPHA);
	CheckInt("SetDrawBlendMode( ALPHA, 128 ): param", DrawSetting_GetBlendParam(), 128);
	CheckInt("SetDrawBlendMode( ADD, 300 ): return", SetDrawBlendMode(DX_BLENDMODE_ADD, 300), 0);
	CheckInt("SetDrawBlendMode( ADD, 300 ): param", DrawSetting_GetBlendParam(), 255);
	CheckInt("SetDrawBlendMode( SUB, -5 ): return", SetDrawBlendMode(DX_BLENDMODE_SUB, -5), 0);
	CheckInt("SetDrawBlendMode( SUB, -5 ): param", DrawSetting_GetBlendParam(), 0);
	CheckInt("SetDrawBlendMode( 99, 10 ): return", SetDrawBlendMode(99, 10), 0);
	CheckInt("SetDrawBlendMode( 99, 10 ): mode", DrawSetting_GetBlendMode(), 99);
	CheckInt("SetDrawBlendMode( 99, 10 ): param", DrawSetting_GetBlendParam(), 10);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
}

// Zバッファを使った、図形の描画( 2D。DrawZ を Z 値にして、深度で描く / 捨てる )
// 期待値は、本家の動き( 有効が TRUE のとき、比較は設定のとおり、書き込みは設定のとおり。有効が FALSE のときは、書き込みもしない。
// ClearDrawScreenZBuffer は、深度を 1.0 に戻す )と、D3D12 のバイアスの式( float の深度：バイアス × 2^( Zの指数 - 23 ) )から出した。
// 色は、深度に勝てば塗られる( 同じ場所に重ねて、画素の色で、勝ったか調べる )。画像は、まだ深度に関わらない( 2b で対応 )。
static void ZBox(int x, int y, float z, unsigned int color)
{
	SetDrawZ(z);
	DrawBox(x, y, x + 8, y + 8, color, TRUE);
}

static void CheckZDraw2D(int img)
{
	const unsigned int red = GetColor(200, 0, 0);
	const unsigned int green = GetColor(0, 200, 0);
	const unsigned int blue = GetColor(0, 0, 200);
	const unsigned int black = GetColor(0, 0, 0);
	int x = 0, y = 0;

	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetUseZBufferFlag(TRUE);
	SetWriteZBufferFlag(TRUE);
	ClearDrawScreen(); // 色と深度( 1.0 )をクリアする

	// 比較 LESSEQUAL( 既定 )
	CellPos(0, &x, &y);
	ZBox(x, y, 0.5f, red);
	CheckPixel("zdraw LESSEQUAL: z 0.5 on cleared depth passes", x + 4, y + 4, red);
	ZBox(x, y, 0.7f, blue);
	CheckPixel("zdraw LESSEQUAL: z 0.7 behind 0.5 fails", x + 4, y + 4, red);
	ZBox(x, y, 0.5f, green);
	CheckPixel("zdraw LESSEQUAL: z 0.5 equal passes", x + 4, y + 4, green);
	ZBox(x, y, 0.3f, blue);
	CheckPixel("zdraw LESSEQUAL: z 0.3 in front passes", x + 4, y + 4, blue);

	// 比較 ALWAYS、NEVER、GREATER
	SetZBufferCmpType(DX_CMP_ALWAYS);
	CellPos(1, &x, &y);
	ZBox(x, y, 0.5f, red);
	ZBox(x, y, 0.7f, blue);
	CheckPixel("zdraw ALWAYS: z 0.7 behind 0.5 passes", x + 4, y + 4, blue);
	SetZBufferCmpType(DX_CMP_NEVER);
	CellPos(2, &x, &y);
	ZBox(x, y, 0.5f, red);
	CheckPixel("zdraw NEVER: fails", x + 4, y + 4, black);
	SetZBufferCmpType(DX_CMP_GREATER);
	CellPos(3, &x, &y);
	ZBox(x, y, 0.5f, red);
	CheckPixel("zdraw GREATER: z 0.5 > depth 1.0 fails", x + 4, y + 4, black);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);

	// 書き込み FALSE：深度に書かないので、あとから遠いものも通る
	SetWriteZBufferFlag(FALSE);
	CellPos(4, &x, &y);
	ZBox(x, y, 0.5f, red);
	CheckPixel("zdraw Write FALSE: z 0.5 passes", x + 4, y + 4, red);
	ZBox(x, y, 0.7f, blue);
	CheckPixel("zdraw Write FALSE: z 0.7 passes( depth not written )", x + 4, y + 4, blue);

	// 有効 FALSE、書き込み TRUE：本家は、書き込まない
	SetUseZBufferFlag(FALSE);
	SetWriteZBufferFlag(TRUE);
	CellPos(5, &x, &y);
	ZBox(x, y, 0.5f, red);
	CheckPixel("zdraw Enable FALSE: draws without test", x + 4, y + 4, red);
	SetUseZBufferFlag(TRUE);
	SetWriteZBufferFlag(FALSE);
	ZBox(x, y, 0.7f, blue);
	CheckPixel("zdraw Enable FALSE, Write TRUE: depth not written", x + 4, y + 4, blue);

	// ClearDrawScreenZBuffer：深度が 1.0 に戻る
	SetWriteZBufferFlag(TRUE);
	CellPos(6, &x, &y);
	ZBox(x, y, 0.5f, red);
	ZBox(x, y, 0.7f, blue);
	CheckPixel("zdraw before ClearDrawScreenZBuffer: z 0.7 fails", x + 4, y + 4, red);
	ClearDrawScreenZBuffer();
	ZBox(x, y, 0.7f, blue);
	CheckPixel("zdraw after ClearDrawScreenZBuffer: z 0.7 passes", x + 4, y + 4, blue);

	// バイアス：マイナスで手前に寄せる( 0.7 のとき 1 単位は 2^-24。-8000000 で、約 -0.477 )
	CellPos(7, &x, &y);
	ZBox(x, y, 0.5f, red);
	SetZBias(-8000000);
	ZBox(x, y, 0.7f, blue);
	CheckPixel("zdraw ZBias( -8000000 ): z 0.7 comes in front of 0.5", x + 4, y + 4, blue);
	SetZBias(0);

	// 画像も、図形と同じ Z の設定と DrawZ で、深度を比べる( 本家：2D は、図形も画像も同じ設定 )
	// 奥の画像( z 0.9 )は、手前の図形( z 0.5 )に隠れる。図形の深度は、画像のあとも保たれる
	CellPos(8, &x, &y);
	ZBox(x, y, 0.5f, red);
	SetDrawZ(0.9f);
	DrawGraph(x, y, img, FALSE);
	CheckPixel("zdraw image behind box( z 0.9 vs 0.5 ): fails", x + 4, y + 4, red);
	ZBox(x, y, 0.7f, blue);
	CheckPixel("zdraw box after image: depth of box kept( 0.7 fails )", x + 4, y + 4, red);

	// 手前の画像( z 0.3 )は通る。画像も深度に書くので、そのあとの奥の図形( z 0.4 )は、隠れる
	CellPos(9, &x, &y);
	ZBox(x, y, 0.5f, red);
	SetDrawZ(0.3f);
	DrawGraph(x, y, img, FALSE);
	CheckPixel("zdraw image in front( z 0.3 vs 0.5 ): passes", x + 4, y + 4, GetColor(100, 150, 200));
	ZBox(x, y, 0.4f, blue);
	CheckPixel("zdraw image writes depth: box z 0.4 behind it fails", x + 4, y + 4, GetColor(100, 150, 200));

	SetUseZBufferFlag(FALSE);
	SetWriteZBufferFlag(FALSE);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);
	SetZBias(0);
	SetDrawZ(0.2f);
}

// ---- テスト用の最小の PNG を書き出す( main.cpp の WriteTestPng と同じ。無圧縮。透明な画素を持つ画像を作るために使う ) ----
static unsigned int TestPngCrc32(const unsigned char* data, size_t len)
{
	unsigned int crc = 0xffffffffu;
	for (size_t i = 0; i < len; i++)
	{
		crc ^= data[i];
		for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return crc ^ 0xffffffffu;
}

static void TestPngPutU32(std::vector<unsigned char>& v, unsigned int x)
{
	v.push_back((unsigned char)(x >> 24)); v.push_back((unsigned char)(x >> 16));
	v.push_back((unsigned char)(x >> 8)); v.push_back((unsigned char)x);
}

static void TestPngPutChunk(std::vector<unsigned char>& out, const char type[4], const std::vector<unsigned char>& data)
{
	TestPngPutU32(out, (unsigned int)data.size());
	const size_t start = out.size();
	out.insert(out.end(), type, type + 4);
	out.insert(out.end(), data.begin(), data.end());
	const unsigned int crc = TestPngCrc32(&out[start], 4 + data.size());
	TestPngPutU32(out, crc);
}

// channels は 3( RGB )か 4( RGBA )。画像全体のサイズは 65535 バイト以下であること
static bool WriteTestPng(const char* path, int w, int h, int channels, const unsigned char* pixels)
{
	std::vector<unsigned char> raw;
	for (int y = 0; y < h; y++)
	{
		raw.push_back(0); // フィルタなし
		raw.insert(raw.end(), pixels + y * w * channels, pixels + (y + 1) * w * channels);
	}
	if (raw.size() > 65535) return false;

	// zlib( 無圧縮ブロック1つ )
	std::vector<unsigned char> z;
	z.push_back(0x78); z.push_back(0x01);
	const unsigned int len = (unsigned int)raw.size();
	z.push_back(1);
	z.push_back((unsigned char)(len & 0xff)); z.push_back((unsigned char)(len >> 8));
	z.push_back((unsigned char)(~len & 0xff)); z.push_back((unsigned char)((~len >> 8) & 0xff));
	z.insert(z.end(), raw.begin(), raw.end());
	unsigned int a = 1, b = 0;
	for (size_t i = 0; i < raw.size(); i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
	TestPngPutU32(z, (b << 16) | a);

	std::vector<unsigned char> ihdr;
	TestPngPutU32(ihdr, (unsigned int)w); TestPngPutU32(ihdr, (unsigned int)h);
	ihdr.push_back(8); ihdr.push_back(channels == 4 ? 6 : 2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);

	std::vector<unsigned char> file = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
	TestPngPutChunk(file, "IHDR", ihdr);
	TestPngPutChunk(file, "IDAT", z);
	TestPngPutChunk(file, "IEND", std::vector<unsigned char>());

	std::ofstream ofs(path, std::ios::binary);
	if (!ofs) return false;
	ofs.write((const char*)file.data(), (std::streamsize)file.size());
	return (bool)ofs;
}

// 透明な画素を持つ画像( 8x8。左半分( x 0〜3 )は不透明で色は 100, 150, 200、右半分は α 0 )を、PNG に書いて読む。失敗は -1
static int LoadAlphaTestImage()
{
	unsigned char px[8 * 8 * 4];
	for (int y = 0; y < 8; y++)
	{
		for (int x = 0; x < 8; x++)
		{
			unsigned char* p = px + (y * 8 + x) * 4;
			const bool opaque = x < 4;
			p[0] = opaque ? 100 : 0; p[1] = opaque ? 150 : 0; p[2] = opaque ? 200 : 0; p[3] = opaque ? 255 : 0;
		}
	}
	const char* path = "main100_tmp_alpha.png";
	if (!WriteTestPng(path, 8, 8, 4, px)) return -1;
	const int handle = LoadGraph(path);
	std::remove(path);
	return handle;
}

// ToZBuffer 系( Zバッファに対して描く )。期待値は、本家の DrawZBuffer_Pre / Post から出した。
// ・描く間は、DrawZ が MASK で 0.0、CLEAR で 0.9。ブレンドは DESTCOLOR( 色は変わらない )、アルファテストは GREATER 0、Z書き込み ON、比較 ALWAYS
// ・描いたあとは、設定が元に戻る
// ・Zバッファの有効が FALSE のときは、深度に書かれない
// 確かめ方：ToZBuffer のあとに、図形( z 0.5 )を描く。MASK( 深度 0.0 )なら隠れて黒のまま、CLEAR( 深度 0.9 )なら通る
static void ZBox8(int x, int y, float z, unsigned int color)
{
	SetDrawZ(z);
	DrawBox(x, y, x + 8, y + 8, color, TRUE);
}

// 画像の ToZBuffer 8 個のうち which 番目を、MASK か CLEAR で、cell の位置( 8x8 )に描く。戻り値を返す
static int ImageToZBuffer(int which, int x, int y, int img, int mode)
{
	switch (which)
	{
	case 0: return DrawGraphToZBuffer(x, y, img, mode);
	case 1: return DrawTurnGraphToZBuffer(x, y, img, mode);
	case 2: return DrawReverseGraphToZBuffer(x, y, img, mode, TRUE, FALSE);
	case 3: return DrawExtendGraphToZBuffer(x, y, x + 8, y + 8, img, mode);
	case 4: return DrawRotaGraphToZBuffer(x + 4, y + 4, 1.0, 0.0, img, mode);
	case 5: return DrawRotaGraph2ToZBuffer(x + 4, y + 4, 4, 4, 1.0, 0.0, img, mode);
	case 6: return DrawRotaGraph3ToZBuffer(x + 4, y + 4, 4, 4, 1.0, 1.0, 0.0, img, mode);
	default: return DrawModiGraphToZBuffer(x, y, x + 8, y, x + 8, y + 8, x, y + 8, img, mode);
	}
}

// 描く前に、普段と違う設定にして、ToZBuffer のあとで、すべて元に戻っているかを調べる
static void CheckZBufferDrawState(const char* label, int cell, int img, int useImage)
{
	int x = 0, y = 0;
	CellPos(cell, &x, &y);
	SetUseZBufferFlag(TRUE);
	SetWriteZBufferFlag(FALSE);
	SetZBufferCmpType(DX_CMP_GREATER);
	SetWriteZBuffer3D(TRUE);
	SetZBufferCmpType3D(DX_CMP_EQUAL);
	SetDrawZ(0.33f);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 77);
	SetDrawAlphaTest(DX_CMP_LESS, 50);

	const int ret = useImage ? DrawGraphToZBuffer(x, y, img, DX_ZWRITE_MASK) : DrawBoxToZBuffer(x, y, x + 8, y + 8, TRUE, DX_ZWRITE_MASK);
	char name[96];
	std::snprintf(name, sizeof(name), "ztozb state %s: return", label);
	CheckInt(name, ret, 0);

	DrawSettingZBuffer z;
	DrawSetting_GetZBuffer(&z);
	std::snprintf(name, sizeof(name), "ztozb state %s: Enable2D / Enable3D kept", label);
	CheckInt(name, z.Enable2D * 10 + z.Enable3D, 11);
	std::snprintf(name, sizeof(name), "ztozb state %s: Write2D", label);
	CheckInt(name, z.Write2D, 0);
	std::snprintf(name, sizeof(name), "ztozb state %s: Write3D", label);
	CheckInt(name, z.Write3D, 1);
	std::snprintf(name, sizeof(name), "ztozb state %s: CmpType2D", label);
	CheckInt(name, z.CmpType2D, DX_CMP_GREATER);
	std::snprintf(name, sizeof(name), "ztozb state %s: CmpType3D", label);
	CheckInt(name, z.CmpType3D, DX_CMP_EQUAL);
	std::snprintf(name, sizeof(name), "ztozb state %s: DrawZ x1000", label);
	CheckInt(name, (int)(z.DrawZ * 1000.0f + 0.5f), 330);
	std::snprintf(name, sizeof(name), "ztozb state %s: BlendMode", label);
	CheckInt(name, DrawSetting_GetBlendMode(), DX_BLENDMODE_ALPHA);
	std::snprintf(name, sizeof(name), "ztozb state %s: BlendParam", label);
	CheckInt(name, DrawSetting_GetBlendParam(), 77);
	int testMode = 0, testParam = 0;
	GetDrawAlphaTest(&testMode, &testParam);
	std::snprintf(name, sizeof(name), "ztozb state %s: AlphaTestMode", label);
	CheckInt(name, testMode, DX_CMP_LESS);
	std::snprintf(name, sizeof(name), "ztozb state %s: AlphaTestParam", label);
	CheckInt(name, testParam, 50);

	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawAlphaTest(-1, 0);
	SetUseZBufferFlag(FALSE);
	SetWriteZBufferFlag(FALSE);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);
	SetDrawZ(0.2f);
}

static void CheckZBufferDraw(int img, int imgA)
{
	const unsigned int red = GetColor(200, 0, 0);
	const unsigned int blue = GetColor(0, 0, 200);
	const unsigned int black = GetColor(0, 0, 0);
	const char* imageNames[8] = { "DrawGraph", "DrawTurnGraph", "DrawReverseGraph", "DrawExtendGraph", "DrawRotaGraph", "DrawRotaGraph2", "DrawRotaGraph3", "DrawModiGraph" };
	char name[96];
	int x = 0, y = 0;

	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetUseZBufferFlag(TRUE);
	SetWriteZBufferFlag(TRUE);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);
	ClearDrawScreen(); // 色と深度( 1.0 )をクリアする

	// 図形 CLEAR：z 0.5 の深度を、0.9 に書き直す。色は変わらない。そのあとの z 0.7 が通る( 書き直さなければ、通らない )
	CellPos(0, &x, &y);
	ZBox8(x, y, 0.5f, red);
	CheckInt("ztozb DrawBoxToZBuffer( CLEAR ): return", DrawBoxToZBuffer(x, y, x + 8, y + 8, TRUE, DX_ZWRITE_CLEAR), 0);
	CheckPixel("ztozb DrawBoxToZBuffer( CLEAR ): color kept", x + 4, y + 4, red);
	ZBox8(x, y, 0.7f, blue);
	CheckPixel("ztozb DrawBoxToZBuffer( CLEAR ): z 0.7 passes( depth 0.9 )", x + 4, y + 4, blue);

	// 図形 MASK：深度が 0.0 になる。色は変わらない。そのあとの z 0.5 は、隠れる
	CellPos(1, &x, &y);
	CheckInt("ztozb DrawBoxToZBuffer( MASK ): return", DrawBoxToZBuffer(x, y, x + 8, y + 8, TRUE, DX_ZWRITE_MASK), 0);
	CheckPixel("ztozb DrawBoxToZBuffer( MASK ): color kept", x + 4, y + 4, black);
	ZBox8(x, y, 0.5f, red);
	CheckPixel("ztozb DrawBoxToZBuffer( MASK ): z 0.5 fails( depth 0.0 )", x + 4, y + 4, black);

	// Zバッファの有効が FALSE：深度に書かれない
	CellPos(2, &x, &y);
	SetUseZBufferFlag(FALSE);
	DrawBoxToZBuffer(x, y, x + 8, y + 8, TRUE, DX_ZWRITE_MASK);
	SetUseZBufferFlag(TRUE);
	ZBox8(x, y, 0.5f, red);
	CheckPixel("ztozb Enable FALSE: depth not written, z 0.5 passes", x + 4, y + 4, red);

	// 円、三角形
	CellPos(3, &x, &y);
	CheckInt("ztozb DrawCircleToZBuffer( MASK ): return", DrawCircleToZBuffer(x + 4, y + 4, 3, TRUE, DX_ZWRITE_MASK), 0);
	ZBox8(x, y, 0.5f, red);
	CheckPixel("ztozb DrawCircleToZBuffer( MASK ): center hidden", x + 4, y + 4, black);
	CheckPixel("ztozb DrawCircleToZBuffer( MASK ): outside passes", x, y, red);
	CellPos(4, &x, &y);
	CheckInt("ztozb DrawTriangleToZBuffer( MASK ): return", DrawTriangleToZBuffer(x, y, x + 8, y, x, y + 8, TRUE, DX_ZWRITE_MASK), 0);
	ZBox8(x, y, 0.5f, red);
	CheckPixel("ztozb DrawTriangleToZBuffer( MASK ): inside hidden", x + 2, y + 2, black);
	CheckPixel("ztozb DrawTriangleToZBuffer( MASK ): outside passes", x + 6, y + 6, red);

	// 画像 8 個：MASK で描くと、画像の範囲の深度が 0.0 になり、z 0.5 の図形が隠れる
	for (int i = 0; i < 8; i++)
	{
		CellPos(5 + i, &x, &y);
		std::snprintf(name, sizeof(name), "ztozb %s( MASK ): return", imageNames[i]);
		CheckInt(name, ImageToZBuffer(i, x, y, img, DX_ZWRITE_MASK), 0);
		ZBox8(x, y, 0.5f, red);
		std::snprintf(name, sizeof(name), "ztozb %s( MASK ): z 0.5 hidden", imageNames[i]);
		CheckPixel(name, x + 4, y + 4, black);
	}

	// 画像 CLEAR：深度を 0.9 に書き直す。色は変わらない
	CellPos(13, &x, &y);
	ZBox8(x, y, 0.5f, red);
	DrawGraphToZBuffer(x, y, img, DX_ZWRITE_CLEAR);
	CheckPixel("ztozb DrawGraphToZBuffer( CLEAR ): color kept", x + 4, y + 4, red);
	ZBox8(x, y, 0.7f, blue);
	CheckPixel("ztozb DrawGraphToZBuffer( CLEAR ): z 0.7 passes( depth 0.9 )", x + 4, y + 4, blue);

	// 透明な画素：アルファテスト GREATER 0 で、深度に書かれない。imgA は、アルファ付きの PNG( 8x8 )。左半分( x 0〜3 )が不透明、右半分が α 0
	// 先に、その想定が合っているかを、灰色に ALPHA 255 で重ねて調べる( 透明なら灰色のまま )
	CheckInt("ztozb setup: imgA loaded", imgA >= 0 ? 1 : 0, 1);
	CellPos(14, &x, &y);
	DrawBox(x, y, x + 8, y + 8, GetColor(50, 50, 50), TRUE);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
	DrawGraph(x, y, imgA, TRUE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	CheckPixel("ztozb setup: imgA opaque half", x + 1, y + 4, GetColor(100, 150, 200));
	CheckPixel("ztozb setup: imgA transparent half", x + 6, y + 4, GetColor(50, 50, 50));
	CellPos(15, &x, &y);
	DrawGraphToZBuffer(x, y, imgA, DX_ZWRITE_MASK);
	ZBox8(x, y, 0.5f, red);
	CheckPixel("ztozb alpha test: opaque half hidden", x + 1, y + 4, black);
	CheckPixel("ztozb alpha test: transparent half not written", x + 6, y + 4, red);

	// 設定が元に戻る( 図形、画像 )
	CheckZBufferDrawState("box", 16, img, 0);
	CheckZBufferDrawState("image", 17, img, 1);

	SetUseZBufferFlag(FALSE);
	SetWriteZBufferFlag(FALSE);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);
	SetDrawZ(0.2f);
}

// ZBuffer の 4( 作成設定、SetDrawZBuffer、SetUseGraphZBuffer など )。期待値は、本家の D3D11 のコードから出した。
// ・SetZBufferSize は何もしない。SetZBufferBitDepth は初期化前だけ有効( 初期化後は、不正な値でも、何もせず 0 )
// ・CopyGraphZBufferImage は、入口の確認だけして 0( ハンドルが無効なら -1 )。本家の D3D11 は、コピーを行わない
// ・SetUseGraphZBuffer：ハンドルが無効、または描画できる画像ではないなら -1
// ・描画先が画面のとき：SetDrawZBuffer の画像が、描画先以上の大きさなら、その画像のZバッファを使う。そうでなければ、描画先の専用のZバッファ。
//   専用のZバッファが無く、大きさも裏画面と違うなら、Zバッファなしで描く( 重ねた図形は、Z に関係なく、あとのものが上になる )
// ・描画先が裏画面のとき：SetDrawZBuffer の画像が、裏画面と同じ大きさなら、その画像のZバッファを使う
// 確かめ方：16x16 の画面の同じ場所に、z 0.5 の赤、z 0.7 の青を重ねて描く。Zバッファが使われれば、青は隠れて赤。使われなければ、青
static void RedThenBlue(const char* label, unsigned int expected)
{
	ZBox8(0, 0, 0.5f, GetColor(200, 0, 0));
	ZBox8(0, 0, 0.7f, GetColor(0, 0, 200));
	CheckPixel(label, 4, 4, expected);
}

static void CheckZBufferApi(int img, int imgA)
{
	const unsigned int red = GetColor(200, 0, 0);
	const unsigned int blue = GetColor(0, 0, 200);
	const unsigned int black = GetColor(0, 0, 0);
	char name[96];

	// ---- 設定の保存と取得、戻り値 ----
	CheckInt("zbuf2 GetDrawValidGraphCreateZBufferFlag: default", GetDrawValidGraphCreateZBufferFlag(), TRUE);
	CheckInt("zbuf2 SetDrawValidGraphCreateZBufferFlag( FALSE ): return", SetDrawValidGraphCreateZBufferFlag(FALSE), 0);
	CheckInt("zbuf2 GetDrawValidGraphCreateZBufferFlag( FALSE )", GetDrawValidGraphCreateZBufferFlag(), FALSE);
	SetDrawValidGraphCreateZBufferFlag(TRUE);
	CheckInt("zbuf2 GetDrawValidGraphCreateZBufferFlag( TRUE )", GetDrawValidGraphCreateZBufferFlag(), TRUE);
	CheckInt("zbuf2 GetCreateDrawValidGraphZBufferBitDepth: default", GetCreateDrawValidGraphZBufferBitDepth(), 16);
	CheckInt("zbuf2 SetCreateDrawValidGraphZBufferBitDepth( 24 ): return", SetCreateDrawValidGraphZBufferBitDepth(24), 0);
	CheckInt("zbuf2 GetCreateDrawValidGraphZBufferBitDepth( 24 )", GetCreateDrawValidGraphZBufferBitDepth(), 24);
	SetCreateDrawValidGraphZBufferBitDepth(0);
	CheckInt("zbuf2 GetCreateDrawValidGraphZBufferBitDepth( 0 ): 16", GetCreateDrawValidGraphZBufferBitDepth(), 16);
	SetCreateDrawValidGraphZBufferBitDepth(99);
	CheckInt("zbuf2 GetCreateDrawValidGraphZBufferBitDepth( 99 ): not checked", GetCreateDrawValidGraphZBufferBitDepth(), 99);
	SetCreateDrawValidGraphZBufferBitDepth(0);
	CheckInt("zbuf2 SetZBufferSize( 640, 480 ): return", SetZBufferSize(640, 480), 0);
	CheckInt("zbuf2 SetZBufferBitDepth( 24 ) after init: return", SetZBufferBitDepth(24), 0);
	CheckInt("zbuf2 SetZBufferBitDepth( 15 ) after init: return( ignored )", SetZBufferBitDepth(15), 0);
	CheckInt("zbuf2 CopyGraphZBufferImage( invalid ): return", CopyGraphZBufferImage(-1, -1), -1);
	CheckInt("zbuf2 CopyGraphZBufferImage( valid ): return", CopyGraphZBufferImage(img, img), 0);
	CheckInt("zbuf2 SetDrawZBuffer( DX_SCREEN_BACK ): return", SetDrawZBuffer(DX_SCREEN_BACK), 0);
	CheckInt("zbuf2 SetDrawZBuffer( invalid handle ): return", SetDrawZBuffer(-1), 0);
	SetDrawZBuffer(DX_SCREEN_BACK);
	CheckInt("zbuf2 SetUseGraphZBuffer( invalid ): return", SetUseGraphZBuffer(-1, TRUE), -1);
	CheckInt("zbuf2 SetUseGraphZBuffer( not drawable ): return", SetUseGraphZBuffer(imgA, TRUE), -1);

	// ---- 描画先ごとのZバッファ ----
	int sw = 0, sh = 0;
	GetScreenState(&sw, &sh, nullptr);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetUseZBufferFlag(TRUE);
	SetWriteZBufferFlag(TRUE);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);

	const int sA = MakeScreen(16, 16, FALSE);
	const int sB = MakeScreen(16, 16, FALSE);
	const int sSmall = MakeScreen(8, 8, FALSE);

	// 専用のZバッファ( 既定 )
	SetDrawScreen(sB);
	ClearDrawScreen();
	RedThenBlue("zbuf2 own ZBuffer( default ): blue hidden", red);

	// SetDrawZBuffer( 同じ大きさの画像 )：sA のZバッファ( z 0.5 )を使うので、sB に描く z 0.7 の青は隠れる
	SetDrawScreen(sA);
	ClearDrawScreen();
	ZBox8(0, 0, 0.5f, red);
	SetDrawScreen(sB);
	ClearDrawScreen(); // 指定の前に、sB 自身のZバッファをクリアしておく( 指定後は、指定した画像のZバッファがクリアされる )
	CheckInt("zbuf2 SetDrawZBuffer( sA ): return", SetDrawZBuffer(sA), 0);
	ZBox8(0, 0, 0.7f, blue);
	CheckPixel("zbuf2 SetDrawZBuffer( sA, same size ): z 0.7 hidden", 4, 4, black);
	SetDrawZBuffer(DX_SCREEN_BACK);
	ClearDrawScreen();
	ZBox8(0, 0, 0.7f, blue);
	CheckPixel("zbuf2 SetDrawZBuffer( BACK ): own ZBuffer, z 0.7 passes", 4, 4, blue);

	// SetDrawZBuffer( 描画先より小さい画像 )：使われない( 描画先自身のZバッファを使う )
	SetDrawScreen(sSmall);
	ClearDrawScreen();
	ZBox8(0, 0, 0.5f, red);
	SetDrawScreen(sB);
	ClearDrawScreen();
	SetDrawZBuffer(sSmall);
	RedThenBlue("zbuf2 SetDrawZBuffer( smaller image ): not used", red);
	SetDrawZBuffer(DX_SCREEN_BACK);

	// SetUseGraphZBuffer( FALSE )：専用のZバッファが無く、大きさも裏画面と違うので、Zバッファなし。TRUE で、また使える
	CheckInt("zbuf2 SetUseGraphZBuffer( sB, FALSE ): return", SetUseGraphZBuffer(sB, FALSE), 0);
	ClearDrawScreen();
	RedThenBlue("zbuf2 SetUseGraphZBuffer( FALSE ): no ZBuffer, blue drawn", blue);
	CheckInt("zbuf2 SetUseGraphZBuffer( sB, TRUE ): return", SetUseGraphZBuffer(sB, TRUE), 0);
	ClearDrawScreen();
	RedThenBlue("zbuf2 SetUseGraphZBuffer( TRUE ): ZBuffer again", red);

	// ビット深度( 24、32、16 )：どれも、同じように使える
	const int depths[3] = { 24, 32, 16 };
	for (int i = 0; i < 3; i++)
	{
		std::snprintf(name, sizeof(name), "zbuf2 SetUseGraphZBuffer( sB, TRUE, %d ): return", depths[i]);
		CheckInt(name, SetUseGraphZBuffer(sB, TRUE, depths[i]), 0);
		ClearDrawScreen();
		std::snprintf(name, sizeof(name), "zbuf2 SetUseGraphZBuffer( %d bit ): ZBuffer works", depths[i]);
		RedThenBlue(name, red);
	}

	// 作成設定：専用のZバッファを作らない画面
	SetDrawValidGraphCreateZBufferFlag(FALSE);
	const int sC = MakeScreen(16, 16, FALSE);
	SetDrawValidGraphCreateZBufferFlag(TRUE);
	SetDrawScreen(sC);
	ClearDrawScreen();
	RedThenBlue("zbuf2 MakeScreen( create flag FALSE ): no ZBuffer", blue);

	// 作成設定：ビット深度 24
	SetCreateDrawValidGraphZBufferBitDepth(24);
	const int sD = MakeScreen(16, 16, FALSE);
	SetCreateDrawValidGraphZBufferBitDepth(0);
	SetDrawScreen(sD);
	ClearDrawScreen();
	RedThenBlue("zbuf2 MakeScreen( bit depth 24 ): ZBuffer works", red);

	// 描画先が裏画面：裏画面と同じ大きさの画像のZバッファを使う。違う大きさの画像は、使わない
	const int sW = MakeScreen(sw, sh, FALSE);
	SetDrawScreen(sW);
	ClearDrawScreen();
	ZBox8(0, 0, 0.5f, red);
	SetDrawScreen(DX_SCREEN_BACK);
	ClearDrawScreen();
	SetDrawZBuffer(sW);
	ZBox8(0, 0, 0.7f, blue);
	CheckPixel("zbuf2 SetDrawZBuffer( same size as back ): back uses it, z 0.7 hidden", 4, 4, black);
	SetDrawZBuffer(DX_SCREEN_BACK);
	ClearDrawScreen();
	ZBox8(0, 0, 0.7f, blue);
	CheckPixel("zbuf2 SetDrawZBuffer( BACK ): back own ZBuffer, z 0.7 passes", 4, 4, blue);
	SetDrawZBuffer(sA);
	ClearDrawScreen();
	RedThenBlue("zbuf2 SetDrawZBuffer( other size ) on back: not used", red);

	// 後始末
	SetDrawZBuffer(DX_SCREEN_BACK);
	ClearDrawScreen();
	DeleteGraph(sA);
	DeleteGraph(sB);
	DeleteGraph(sSmall);
	DeleteGraph(sC);
	DeleteGraph(sD);
	DeleteGraph(sW);
	SetUseZBufferFlag(FALSE);
	SetWriteZBufferFlag(FALSE);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);
	SetDrawZ(0.2f);
}

// Zバッファ( 設定の保存、深度バッファの作成とクリア )
// 期待値は、本家の初期値( 有効 FALSE、書き込み FALSE、比較 LESSEQUAL、バイアス 0、DrawZ 0.2、リバースZ FALSE )と、
// 設定関数の動き( 2D と 3D の両方を書く版、3D だけを書く版。常に 0 を返す。SetUseReversedZ は初期化後は -1 )から出した。
// 行頭は「blend:」のまま、ラベルは「zbuf」で始める。深度は、まだ描画先に束ねていないので、色には影響しない。
static void CheckZBuffer()
{
	DrawSettingZBuffer z;

	// 初期値( 前の確認で変えた分は、各確認の最後で戻してある )
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf default: Enable2D", z.Enable2D, 0);
	CheckInt("zbuf default: Enable3D", z.Enable3D, 0);
	CheckInt("zbuf default: Write2D", z.Write2D, 0);
	CheckInt("zbuf default: Write3D", z.Write3D, 0);
	CheckInt("zbuf default: CmpType2D( LESSEQUAL )", z.CmpType2D, DX_CMP_LESSEQUAL);
	CheckInt("zbuf default: CmpType3D( LESSEQUAL )", z.CmpType3D, DX_CMP_LESSEQUAL);
	CheckInt("zbuf default: Bias2D", z.Bias2D, 0);
	CheckInt("zbuf default: Bias3D", z.Bias3D, 0);
	CheckInt("zbuf default: DrawZ x1000", (int)(z.DrawZ * 1000.0f + 0.5f), 200);
	CheckInt("zbuf default: ReversedZ", z.ReversedZ, 0);
	CheckInt("zbuf default: UseZBuffer", DrawSetting_UseZBuffer() ? 1 : 0, 0);

	// 有効：2D と 3D の両方、3D だけ
	CheckInt("zbuf SetUseZBufferFlag( TRUE ): return", SetUseZBufferFlag(TRUE), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetUseZBufferFlag( TRUE ): Enable2D", z.Enable2D, 1);
	CheckInt("zbuf SetUseZBufferFlag( TRUE ): Enable3D", z.Enable3D, 1);
	CheckInt("zbuf SetUseZBufferFlag( TRUE ): UseZBuffer", DrawSetting_UseZBuffer() ? 1 : 0, 1);
	CheckInt("zbuf SetUseZBuffer3D( FALSE ): return", SetUseZBuffer3D(FALSE), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetUseZBuffer3D( FALSE ): Enable2D kept", z.Enable2D, 1);
	CheckInt("zbuf SetUseZBuffer3D( FALSE ): Enable3D", z.Enable3D, 0);
	CheckInt("zbuf SetUseZBufferFlag( FALSE ): return", SetUseZBufferFlag(FALSE), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetUseZBufferFlag( FALSE ): Enable2D", z.Enable2D, 0);
	CheckInt("zbuf SetUseZBufferFlag( FALSE ): Enable3D", z.Enable3D, 0);

	// 書き込み
	CheckInt("zbuf SetWriteZBufferFlag( TRUE ): return", SetWriteZBufferFlag(TRUE), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetWriteZBufferFlag( TRUE ): Write2D", z.Write2D, 1);
	CheckInt("zbuf SetWriteZBufferFlag( TRUE ): Write3D", z.Write3D, 1);
	CheckInt("zbuf SetWriteZBuffer3D( FALSE ): return", SetWriteZBuffer3D(FALSE), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetWriteZBuffer3D( FALSE ): Write2D kept", z.Write2D, 1);
	CheckInt("zbuf SetWriteZBuffer3D( FALSE ): Write3D", z.Write3D, 0);
	CheckInt("zbuf Write2D only: UseZBuffer", DrawSetting_UseZBuffer() ? 1 : 0, 1);
	CheckInt("zbuf SetWriteZBufferFlag( FALSE ): return", SetWriteZBufferFlag(FALSE), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetWriteZBufferFlag( FALSE ): Write2D", z.Write2D, 0);
	CheckInt("zbuf SetWriteZBufferFlag( FALSE ): Write3D", z.Write3D, 0);
	CheckInt("zbuf all off: UseZBuffer", DrawSetting_UseZBuffer() ? 1 : 0, 0);

	// 比較モード
	CheckInt("zbuf SetZBufferCmpType( GREATER ): return", SetZBufferCmpType(DX_CMP_GREATER), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetZBufferCmpType( GREATER ): CmpType2D", z.CmpType2D, DX_CMP_GREATER);
	CheckInt("zbuf SetZBufferCmpType( GREATER ): CmpType3D", z.CmpType3D, DX_CMP_GREATER);
	CheckInt("zbuf SetZBufferCmpType3D( LESS ): return", SetZBufferCmpType3D(DX_CMP_LESS), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetZBufferCmpType3D( LESS ): CmpType2D kept", z.CmpType2D, DX_CMP_GREATER);
	CheckInt("zbuf SetZBufferCmpType3D( LESS ): CmpType3D", z.CmpType3D, DX_CMP_LESS);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetZBufferCmpType( LESSEQUAL ): CmpType2D", z.CmpType2D, DX_CMP_LESSEQUAL);
	CheckInt("zbuf SetZBufferCmpType( LESSEQUAL ): CmpType3D", z.CmpType3D, DX_CMP_LESSEQUAL);

	// バイアス
	CheckInt("zbuf SetZBias( 7 ): return", SetZBias(7), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetZBias( 7 ): Bias2D", z.Bias2D, 7);
	CheckInt("zbuf SetZBias( 7 ): Bias3D", z.Bias3D, 7);
	CheckInt("zbuf SetZBias3D( -3 ): return", SetZBias3D(-3), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetZBias3D( -3 ): Bias2D kept", z.Bias2D, 7);
	CheckInt("zbuf SetZBias3D( -3 ): Bias3D", z.Bias3D, -3);
	SetZBias(0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetZBias( 0 ): Bias2D", z.Bias2D, 0);
	CheckInt("zbuf SetZBias( 0 ): Bias3D", z.Bias3D, 0);

	// DrawZ、リバースZ( 初期化後は変えられない )
	CheckInt("zbuf SetDrawZ( 0.75 ): return", SetDrawZ(0.75f), 0);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetDrawZ( 0.75 ): DrawZ x1000", (int)(z.DrawZ * 1000.0f + 0.5f), 750);
	SetDrawZ(0.2f);
	CheckInt("zbuf SetUseReversedZ( TRUE ) after init: return", SetUseReversedZ(TRUE), -1);
	DrawSetting_GetZBuffer(&z);
	CheckInt("zbuf SetUseReversedZ( TRUE ) after init: ReversedZ kept", z.ReversedZ, 0);
	CheckInt("zbuf SetUseReversedZ( TRUE ) after init: CmpType2D kept", z.CmpType2D, DX_CMP_LESSEQUAL);

	// 深度バッファのクリア( 今の描画先は MakeScreen の画面。色は変わらない )
	int x = 0, y = 0;
	CellPos(0, &x, &y);
	DrawBox(x, y, x + 8, y + 8, GetColor(200, 100, 50), TRUE);
	CheckInt("zbuf ClearDrawScreenZBuffer( NULL ): return", ClearDrawScreenZBuffer(), 0);
	CheckInt("zbuf ClearDrawScreenZBuffer( again ): return", ClearDrawScreenZBuffer(), 0);
	RECT negativeRect = { -1, -1, 10, 10 };
	CheckInt("zbuf ClearDrawScreenZBuffer( negative rect ): return", ClearDrawScreenZBuffer(&negativeRect), 0);
	CheckPixel("zbuf ClearDrawScreenZBuffer keeps colors", x + 4, y + 4, GetColor(200, 100, 50));

	// Zバッファを使う設定で ClearDrawScreen( 深度バッファを作ってクリアする。描画は、いつもどおり )
	SetUseZBufferFlag(TRUE);
	SetWriteZBufferFlag(TRUE);
	ClearDrawScreen();
	CheckPixel("zbuf ClearDrawScreen( Z on ): cleared", x + 4, y + 4, GetColor(0, 0, 0));
	DrawBox(x, y, x + 8, y + 8, GetColor(50, 100, 200), TRUE);
	CheckPixel("zbuf ClearDrawScreen( Z on ): draw works", x + 4, y + 4, GetColor(50, 100, 200));
	SetUseZBufferFlag(FALSE);
	SetWriteZBufferFlag(FALSE);

	// 別の画面と、削除して作り直した画面( 同じ番号の場所を使い回す )、裏画面
	const int t1 = MakeScreen(16, 16, FALSE);
	SetDrawScreen(t1);
	ClearDrawScreen();
	CheckInt("zbuf ClearDrawScreenZBuffer( MakeScreen ): return", ClearDrawScreenZBuffer(), 0);
	SetDrawScreen(DX_SCREEN_BACK);
	DeleteGraph(t1);
	const int t2 = MakeScreen(32, 16, FALSE);
	SetDrawScreen(t2);
	ClearDrawScreen();
	CheckInt("zbuf ClearDrawScreenZBuffer( MakeScreen, slot reused ): return", ClearDrawScreenZBuffer(), 0);
	SetDrawScreen(DX_SCREEN_BACK);
	DeleteGraph(t2);
	CheckInt("zbuf ClearDrawScreenZBuffer( DX_SCREEN_BACK ): return", ClearDrawScreenZBuffer(), 0);
}

// ------------------------------------------------------------------------------------------------
// マスク( 段階 1：マスクデータとマスク画面のバッファ。描画への効果は、まだ無い )
// 期待値は、本家の DxMask.cpp から出した。
// ・DrawMask：NONE は上書き、BLACK( 黒が透過 )は OR、WHITE( 白が透過 )は AND、それ以外の値は何もしない
// ・DrawMaskToDirectData：NONE は上書き、それ以外は、透過色( WHITE は 0xff、それ以外は 0 )の画素を飛ばす
// ・DrawFillMask：タイルの起点は ( x1, y1 )。描画エリアで切っても、並びはずれない
// ・FillMaskScreen：描画先の高さの分だけ塗る。LoadMask：各画素の青の値が、マスクの値になる
// 行頭は「blend:」のまま、ラベルは「mask」で始める。マスク画面の中身は、GraphicMask_GetBuffer で読む。
// ------------------------------------------------------------------------------------------------
static int MaskAt(int x, int y)
{
	int pitch = 0, sx = 0, sy = 0;
	const unsigned char* buf = GraphicMask_GetBuffer(&pitch, &sx, &sy);
	if (buf == nullptr || x < 0 || y < 0 || x >= sx || y >= sy) return -1;
	return buf[y * pitch + x];
}

// マスク画面の ( x, y ) から w x h を読んで、expected と比べる( 並べて出す )
static void CheckMaskRect(const char* label, int x, int y, int w, int h, const unsigned char* expected)
{
	char got[512], want[512];
	int ng = 0;
	for (int i = 0; i < w * h; i++)
	{
		const int v = MaskAt(x + i % w, y + i / w);
		if (v != expected[i]) ng = 1;
		std::snprintf(got + i * 3, 4, "%02X ", v & 0xff);
		std::snprintf(want + i * 3, 4, "%02X ", expected[i]);
	}
	got[w * h * 3 - 1] = '\0';
	want[w * h * 3 - 1] = '\0';
	if (ng) g_NgCount++;
	std::printf("blend: %-52s = %s (expected %s)%s\n", label, got, want, ng ? " <-- NG" : "");
}

// マスク画面の ( x, y ) の w x h( 8x8 まで )を、v で埋める( メモリ版で書く )
static void MaskPutRect(int x, int y, int w, int h, unsigned char v)
{
	unsigned char data[64];
	std::memset(data, v, sizeof(data));
	DrawMaskToDirectData(x, y, w, h, data, DX_MASKTRANS_NONE);
}

static int MakeMaskFrom(int w, int h, const unsigned char* data)
{
	const int m = MakeMask(w, h);
	if (m != -1) SetDataToMask(w, h, data, m);
	return m;
}

// 8x8 の PNG( 画素 ( x, y ) の青が x + y * 8 + 1、赤 200、緑 100 )を書く
static bool WriteMaskTestPng(const char* path)
{
	unsigned char px[8 * 8 * 3];
	for (int y = 0; y < 8; y++)
	{
		for (int x = 0; x < 8; x++)
		{
			unsigned char* p = px + (y * 8 + x) * 3;
			p[0] = 200; p[1] = 100; p[2] = (unsigned char)(x + y * 8 + 1);
		}
	}
	return WriteTestPng(path, 8, 8, 3, px);
}

// 非同期で作る( MakeMask、LoadMask、LoadDivMask )
//   非同期ローダーは、まだ DX12Lib_Init で起動されないので、ここで起動して、終わったら閉じる
static void CheckMaskASync(const char* path)
{
	const bool ownLoader = AsyncLoader_Initialize(std::this_thread::get_id()) == 0;
	if (ownLoader) CheckInt("mask async: AsyncLoader_Setup", AsyncLoader_Setup(4), 0);

	SetUseASyncLoadFlag(TRUE);
	const int ah = LoadMask(path);
	const int am = MakeMask(5, 3);
	int ad[4];
	const int adr = LoadDivMask(path, 4, 2, 2, 4, 4, ad);
	const int abad = LoadMask("main100_no_such_file.png");
	SetUseASyncLoadFlag(FALSE);

	CheckInt("mask async LoadMask: handle returned", ah != -1 ? 1 : 0, 1);
	CheckInt("mask async MakeMask: handle returned", am != -1 ? 1 : 0, 1);
	CheckInt("mask async LoadDivMask: return", adr, 0);
	CheckInt("mask async LoadMask( no file ): handle returned", abad != -1 ? 1 : 0, 1);

	WaitHandleASyncLoadAll();
	DeleteRequestHandleDelete(TRUE);

	CheckInt("mask async LoadMask: finished", CheckHandleASyncLoad(ah), 0);
	int w = 0, h = 0;
	CheckInt("mask async LoadMask: GetMaskSize return", GetMaskSize(&w, &h, ah), 0);
	CheckInt("mask async LoadMask: width", w, 8);
	CheckInt("mask async LoadMask: height", h, 8);
	FillMaskScreen(FALSE);
	DrawMask(30, 30, ah, DX_MASKTRANS_NONE);
	CheckInt("mask async LoadMask: pixel( 0, 0 )", MaskAt(30, 30), 1);
	CheckInt("mask async LoadMask: pixel( 7, 7 )", MaskAt(37, 37), 64);

	CheckInt("mask async MakeMask: GetMaskSize return", GetMaskSize(&w, &h, am), 0);
	CheckInt("mask async MakeMask: width", w, 5);
	CheckInt("mask async MakeMask: height", h, 3);

	CheckInt("mask async LoadDivMask: GetMaskSize return", GetMaskSize(&w, &h, ad[3]), 0);
	CheckInt("mask async LoadDivMask: width", w, 4);
	DrawMask(50, 40, ad[3], DX_MASKTRANS_NONE);
	CheckInt("mask async LoadDivMask: 4th block pixel( 0, 0 )", MaskAt(50, 40), 37);

	CheckInt("mask async LoadMask( no file ): deleted after failure", CheckHandleASyncLoad(abad), -1);

	DeleteMask(ah);
	DeleteMask(am);
	for (int i = 0; i < 4; i++) DeleteMask(ad[i]);

	if (ownLoader)
	{
		AsyncLoader_Close();
		AsyncLoader_Terminate();
	}
}

static void CheckMask()
{
	const char* path = "main100_tmp_mask.png";
	// FillMaskScreen は描画先の高さの分を塗る。確認は 320x200 の画面で行う( ここに来た時の描画先は、裏画面 )
	const int maskScr = MakeScreen(320, 200, FALSE);
	SetDrawScreen(maskScr);
	ClearDrawScreen();
	SetDrawArea(0, 0, 320, 200);
	DeleteMaskScreen();

	// マスクデータ( マスク画面が無い間 )
	const unsigned char d4[4] = { 0x3c, 0x00, 0xff, 0x3c };
	const int m1 = MakeMaskFrom(2, 2, d4);
	int w = 0, h = 0;
	CheckInt("mask MakeMask( 2, 2 ): valid", m1 != -1 ? 1 : 0, 1);
	CheckInt("mask GetMaskSize: return", GetMaskSize(&w, &h, m1), 0);
	CheckInt("mask GetMaskSize: width", w, 2);
	CheckInt("mask GetMaskSize: height", h, 2);
	CheckInt("mask GetMaskSize( invalid ): return", GetMaskSize(&w, &h, -1), -1);
	CheckInt("mask SetDataToMask( size differs ): return", SetDataToMask(3, 2, d4, m1), -1);
	CheckInt("mask before CreateMaskScreen: no buffer", GraphicMask_GetBuffer(nullptr, nullptr, nullptr) == nullptr ? 1 : 0, 1);
	CheckInt("mask DrawMask( no mask screen ): return", DrawMask(0, 0, m1, DX_MASKTRANS_NONE), 0);
	CheckInt("mask DrawMask( invalid handle ): return", DrawMask(0, 0, -1, DX_MASKTRANS_NONE), -1);
	CheckInt("mask FillMaskScreen( no mask screen ): return", FillMaskScreen(TRUE), -1);
	CheckInt("mask SetUseMaskScreenFlag( no mask screen ): return", SetUseMaskScreenFlag(TRUE), -1);

	// マスク画面の作成
	CheckInt("mask CreateMaskScreen: return", CreateMaskScreen(), 0);
	int pitch = 0, sx = 0, sy = 0, scrX = 0, scrY = 0;
	GraphicMask_GetBuffer(&pitch, &sx, &sy);
	GetScreenState(&scrX, &scrY, nullptr);
	CheckInt("mask CreateMaskScreen: width", sx, scrX);
	CheckInt("mask CreateMaskScreen: height", sy, scrY);
	CheckInt("mask CreateMaskScreen: pitch( multiple of 4 )", pitch >= sx && pitch % 4 == 0 ? 1 : 0, 1);
	CheckInt("mask CreateMaskScreen: first pixel is 0", MaskAt(0, 0), 0);
	CheckInt("mask CreateMaskScreen: last pixel is 0", MaskAt(sx - 1, sy - 1), 0);
	CheckInt("mask SetUseMaskScreenFlag( FALSE ): return", SetUseMaskScreenFlag(FALSE), 0);
	CheckInt("mask SetUseMaskScreenFlag( TRUE ): return", SetUseMaskScreenFlag(TRUE), 0);

	// FillMaskScreen( 描画先の高さ 200 行だけ )
	CheckInt("mask FillMaskScreen( TRUE ): return", FillMaskScreen(TRUE), 0);
	CheckInt("mask FillMaskScreen( TRUE ): first pixel", MaskAt(0, 0), 0xff);
	CheckInt("mask FillMaskScreen( TRUE ): row end( 199 )", MaskAt(sx - 1, 199), 0xff);
	CheckInt("mask FillMaskScreen( TRUE ): row 200 untouched", MaskAt(0, 200), 0);
	CheckInt("mask FillMaskScreen( FALSE ): return", FillMaskScreen(FALSE), 0);
	CheckInt("mask FillMaskScreen( FALSE ): first pixel", MaskAt(0, 0), 0);
	CheckInt("mask FillMaskScreen( FALSE ): row end( 199 )", MaskAt(sx - 1, 199), 0);

	// DrawMask：マスク画面の ( 10, 10 ) の 2x2 を 0x0f にして、マスク( 3C 00 / FF 3C )を描く。( 9, 9 ) の 4x4 を見る
	const unsigned char eNone[16] = { 0,0,0,0,  0,0x3c,0x00,0,  0,0xff,0x3c,0,  0,0,0,0 };
	const unsigned char eOr[16] =   { 0,0,0,0,  0,0x3f,0x0f,0,  0,0xff,0x3f,0,  0,0,0,0 };
	const unsigned char eAnd[16] =  { 0,0,0,0,  0,0x0c,0x00,0,  0,0x0f,0x0c,0,  0,0,0,0 };
	const unsigned char eKeep[16] = { 0,0,0,0,  0,0x0f,0x0f,0,  0,0x0f,0x0f,0,  0,0,0,0 };
	FillMaskScreen(FALSE); MaskPutRect(10, 10, 2, 2, 0x0f);
	CheckInt("mask DrawMask( NONE ): return", DrawMask(10, 10, m1, DX_MASKTRANS_NONE), 0);
	CheckMaskRect("mask DrawMask( NONE ): overwrite", 9, 9, 4, 4, eNone);
	FillMaskScreen(FALSE); MaskPutRect(10, 10, 2, 2, 0x0f);
	DrawMask(10, 10, m1, DX_MASKTRANS_BLACK);
	CheckMaskRect("mask DrawMask( BLACK ): OR", 9, 9, 4, 4, eOr);
	FillMaskScreen(FALSE); MaskPutRect(10, 10, 2, 2, 0x0f);
	DrawMask(10, 10, m1, DX_MASKTRANS_WHITE);
	CheckMaskRect("mask DrawMask( WHITE ): AND", 9, 9, 4, 4, eAnd);
	FillMaskScreen(FALSE); MaskPutRect(10, 10, 2, 2, 0x0f);
	DrawMask(10, 10, m1, 9);
	CheckMaskRect("mask DrawMask( TransMode 9 ): not changed", 9, 9, 4, 4, eKeep);

	// DrawMask：描画エリアで切る( x = 11 の列だけ )
	const unsigned char d55[4] = { 0x55, 0x55, 0x55, 0x55 };
	const int m2 = MakeMaskFrom(2, 2, d55);
	const unsigned char eClip[16] = { 0,0,0,0,  0,0,0x55,0,  0,0,0x55,0,  0,0,0,0 };
	FillMaskScreen(FALSE);
	SetDrawArea(11, 10, 12, 12);
	DrawMask(10, 10, m2, DX_MASKTRANS_NONE);
	SetDrawArea(0, 0, 320, 200);
	CheckMaskRect("mask DrawMask: clipped by DrawArea", 9, 9, 4, 4, eClip);

	// マスクの幅が 4 の倍数でないとき( 3x2 )
	const unsigned char d6[6] = { 1, 2, 3, 4, 5, 6 };
	const int m6 = MakeMaskFrom(3, 2, d6);
	const unsigned char ePitch[20] = { 0,0,0,0,0,  0,1,2,3,0,  0,4,5,6,0,  0,0,0,0,0 };
	FillMaskScreen(FALSE);
	DrawMask(20, 20, m6, DX_MASKTRANS_NONE);
	CheckMaskRect("mask DrawMask( 3x2 ): data kept without padding", 19, 19, 5, 4, ePitch);

	// DrawFillMask：2x2( 1 2 / 3 4 )を、( 5, 5 )〜( 10, 9 )にタイル状に並べる。( 4, 4 ) の 7x6 を見る
	const unsigned char d1234[4] = { 1, 2, 3, 4 };
	const int m3 = MakeMaskFrom(2, 2, d1234);
	const unsigned char eFill[42] = {
		0,0,0,0,0,0,0,
		0,1,2,1,2,1,0,
		0,3,4,3,4,3,0,
		0,1,2,1,2,1,0,
		0,3,4,3,4,3,0,
		0,0,0,0,0,0,0 };
	FillMaskScreen(FALSE);
	CheckInt("mask DrawFillMask: return", DrawFillMask(5, 5, 10, 9, m3), 0);
	CheckMaskRect("mask DrawFillMask: tile", 4, 4, 7, 6, eFill);
	// 描画エリアで切っても、並びはずれない( x 7〜8、y 6〜7 だけ。( 6, 5 ) の 4x4 を見る )
	const unsigned char eFillClip[16] = { 0,0,0,0,  0,3,4,0,  0,1,2,0,  0,0,0,0 };
	FillMaskScreen(FALSE);
	SetDrawArea(7, 6, 9, 8);
	DrawFillMask(5, 5, 10, 9, m3);
	SetDrawArea(0, 0, 320, 200);
	CheckMaskRect("mask DrawFillMask: clipped, tile phase kept", 6, 5, 4, 4, eFillClip);

	// メモリ版：DrawMaskToDirectData( NONE 以外は、透過色の画素を飛ばす。DrawMask の OR / AND とは違う )
	const unsigned char eDNone[16] = { 0,0,0,0,  0,0x3c,0x00,0,  0,0xff,0x3c,0,  0,0,0,0 };
	const unsigned char eDBlack[16] = { 0,0,0,0,  0,0x3c,0x0f,0,  0,0xff,0x3c,0,  0,0,0,0 };
	const unsigned char eDWhite[16] = { 0,0,0,0,  0,0x3c,0x00,0,  0,0x0f,0x3c,0,  0,0,0,0 };
	FillMaskScreen(FALSE); MaskPutRect(10, 10, 2, 2, 0x0f);
	CheckInt("mask DrawMaskToDirectData( NONE ): return", DrawMaskToDirectData(10, 10, 2, 2, d4, DX_MASKTRANS_NONE), 0);
	CheckMaskRect("mask DrawMaskToDirectData( NONE ): overwrite", 9, 9, 4, 4, eDNone);
	FillMaskScreen(FALSE); MaskPutRect(10, 10, 2, 2, 0x0f);
	DrawMaskToDirectData(10, 10, 2, 2, d4, DX_MASKTRANS_BLACK);
	CheckMaskRect("mask DrawMaskToDirectData( BLACK ): skips 00", 9, 9, 4, 4, eDBlack);
	FillMaskScreen(FALSE); MaskPutRect(10, 10, 2, 2, 0x0f);
	DrawMaskToDirectData(10, 10, 2, 2, d4, DX_MASKTRANS_WHITE);
	CheckMaskRect("mask DrawMaskToDirectData( WHITE ): skips FF", 9, 9, 4, 4, eDWhite);
	FillMaskScreen(FALSE);
	CheckInt("mask DrawFillMaskToDirectData: return", DrawFillMaskToDirectData(5, 5, 10, 9, 2, 2, d1234), 0);
	CheckMaskRect("mask DrawFillMaskToDirectData: same as DrawFillMask", 4, 4, 7, 6, eFill);

	// マスク画面を作り直しても、中身は残る。削除すると、バッファが無くなる
	FillMaskScreen(FALSE);
	DrawMask(20, 20, m6, DX_MASKTRANS_NONE);
	CheckInt("mask CreateMaskScreen( again ): return", CreateMaskScreen(), 0);
	CheckInt("mask CreateMaskScreen( again ): content kept", MaskAt(21, 20), 2);
	CheckInt("mask DeleteMaskScreen: return", DeleteMaskScreen(), 0);
	CheckInt("mask DeleteMaskScreen: no buffer", GraphicMask_GetBuffer(nullptr, nullptr, nullptr) == nullptr ? 1 : 0, 1);
	CheckInt("mask DeleteMaskScreen: FillMaskScreen return", FillMaskScreen(TRUE), -1);
	CheckInt("mask CreateMaskScreen( after delete ): return", CreateMaskScreen(), 0);
	CheckInt("mask CreateMaskScreen( after delete ): cleared", MaskAt(21, 20), 0);

	// DeleteMask
	const int md = MakeMask(2, 2);
	CheckInt("mask DeleteMask: return", DeleteMask(md), 0);
	CheckInt("mask DeleteMask: handle invalid", GetMaskSize(&w, &h, md), -1);

	// LoadMask、LoadDivMask( 8x8 の PNG。画素 ( x, y ) の青が x + y * 8 + 1 )
	CheckInt("mask setup: PNG written", WriteMaskTestPng(path) ? 1 : 0, 1);
	const int lm = LoadMask(path);
	CheckInt("mask LoadMask: valid", lm != -1 ? 1 : 0, 1);
	CheckInt("mask LoadMask: GetMaskSize return", GetMaskSize(&w, &h, lm), 0);
	CheckInt("mask LoadMask: width", w, 8);
	CheckInt("mask LoadMask: height", h, 8);
	FillMaskScreen(FALSE);
	DrawMask(30, 30, lm, DX_MASKTRANS_NONE);
	CheckInt("mask LoadMask: pixel( 0, 0 ) = blue", MaskAt(30, 30), 1);
	CheckInt("mask LoadMask: pixel( 7, 0 )", MaskAt(37, 30), 8);
	CheckInt("mask LoadMask: pixel( 0, 7 )", MaskAt(30, 37), 57);
	CheckInt("mask LoadMask: pixel( 7, 7 )", MaskAt(37, 37), 64);
	CheckInt("mask LoadMask( no file ): return", LoadMask("main100_no_such_file.png"), -1);

	int dv[4];
	CheckInt("mask LoadDivMask: return", LoadDivMask(path, 4, 2, 2, 4, 4, dv), 0);
	CheckInt("mask LoadDivMask: GetMaskSize return", GetMaskSize(&w, &h, dv[0]), 0);
	CheckInt("mask LoadDivMask: width", w, 4);
	CheckInt("mask LoadDivMask: height", h, 4);
	FillMaskScreen(FALSE);
	DrawMask(40, 40, dv[1], DX_MASKTRANS_NONE);
	DrawMask(50, 40, dv[3], DX_MASKTRANS_NONE);
	DrawMask(60, 40, dv[2], DX_MASKTRANS_NONE);
	CheckInt("mask LoadDivMask: 2nd block pixel( 0, 0 )", MaskAt(40, 40), 5);
	CheckInt("mask LoadDivMask: 2nd block pixel( 3, 3 )", MaskAt(43, 43), 32);
	CheckInt("mask LoadDivMask: 4th block pixel( 0, 0 )", MaskAt(50, 40), 37);
	CheckInt("mask LoadDivMask: 3rd block pixel( 0, 0 )", MaskAt(60, 40), 33);
	int dvBad[4];
	CheckInt("mask LoadDivMask( too large ): return", LoadDivMask(path, 4, 2, 2, 5, 4, dvBad), -1);
	CheckInt("mask LoadDivMask( too large ): handles are -1", dvBad[0] == -1 && dvBad[3] == -1 ? 1 : 0, 1);

	// InitMask：全てのマスクデータを消す
	CheckInt("mask InitMask: return", InitMask(), 0);
	CheckInt("mask InitMask: LoadMask handle invalid", GetMaskSize(&w, &h, lm), -1);
	CheckInt("mask InitMask: LoadDivMask handle invalid", GetMaskSize(&w, &h, dv[0]), -1);

	// 非同期( 同じ PNG を使う )
	CheckMaskASync(path);

	std::remove(path);
	InitMask();
	DeleteMaskScreen();
	SetDrawScreen(DX_SCREEN_BACK);
	DeleteGraph(maskScr);
}

// ---- 文字の描画( マスク画面への文字、数値 ) ----
// 行頭は「blend:」のまま、ラベルは「textmask」「textnum」で始める。
// ・DrawStringMask 系：白で描いた絵( 色が 0 でない画素 )と、マスク画面の 0xff の画素が、同じ位置になるか。縁なし、縁つき、改行。
//   アンチエイリアスのフォント、文字のキャッシュをテクスチャにしたフォント、無効なフォントは、書かない
// ・DrawNumber 系：同じ文字列を DrawString で描いた絵と、同じになるか
static void SnapText(int w, int h, std::vector<unsigned int>* out)
{
	out->clear();
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) out->push_back(PixelAt(x, y));
}

static int MaskCountValue(int w, int h, int value)
{
	int n = 0;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			if (MaskAt(x, y) == value) n++;
	return n;
}

// 白で描いた絵と、マスク画面の 0xff の画素が同じ位置か。マスクに書かれた画素の数を返す
static int CheckTextMaskSame(const char* label, int font, const char* str, int expectedWidth, int w, int h)
{
	char name[200];
	const unsigned int white = GetColor(255, 255, 255);
	FillMaskScreen(FALSE);
	ClearDrawScreen();
	DrawStringToHandle(2, 2, str, white, font, white);
	std::vector<unsigned int> snap;
	SnapText(w, h, &snap);
	FillMaskScreen(FALSE);
	const int ret = DrawStringMaskToHandle(2, 2, TRUE, font, str);
	int diff = 0, on = 0;
	for (int y = 0; y < h; y++)
	{
		for (int x = 0; x < w; x++)
		{
			const bool s = (snap[(size_t)y * (size_t)w + (size_t)x] & 0xFFFFFF) != 0;
			const bool m = MaskAt(x, y) == 0xff;
			if (s != m) diff++;
			if (m) on++;
		}
	}
	std::snprintf(name, sizeof(name), "textmask %s: return( width of last line )", label);
	CheckInt(name, ret, expectedWidth);
	std::snprintf(name, sizeof(name), "textmask %s: pixels written", label);
	CheckInt(name, on > 0 ? 1 : 0, 1);
	std::snprintf(name, sizeof(name), "textmask %s: same pixels as DrawString( diff )", label);
	CheckInt(name, diff, 0);
	return on;
}

static void CheckTextMask()
{
	const int maskScr = MakeScreen(320, 200, FALSE);
	SetDrawScreen(maskScr);
	ClearDrawScreen();
	SetDrawArea(0, 0, 320, 200);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);
	DeleteMaskScreen();

	// フォント( 文字のキャッシュを、テクスチャにしないものと、するもの )
	SetFontCacheToTextureFlag(FALSE);
	const int fNormal = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	const int fEdge = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_EDGE);
	const int fAA = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_ANTIALIASING);
	SetFontCacheToTextureFlag(TRUE);
	const int fTex = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	CheckInt("textmask fonts: created", fNormal >= 0 && fEdge >= 0 && fAA >= 0 && fTex >= 0 ? 1 : 0, 1);

	CheckInt("textmask no mask screen: return", DrawStringMaskToHandle(2, 2, TRUE, fNormal, "AB"), -1);
	CreateMaskScreen();
	FillMaskScreen(FALSE);

	// 書かない場合
	CheckInt("textmask texture cache font: return", DrawStringMaskToHandle(2, 2, TRUE, fTex, "AB"), -1);
	CheckInt("textmask texture cache font: nothing written", MaskCountValue(64, 24, 0xff), 0);
	CheckInt("textmask invalid font: return", DrawStringMaskToHandle(2, 2, TRUE, -1, "AB"), -1);
	CheckInt("textmask empty string: return", DrawStringMaskToHandle(2, 2, TRUE, fNormal, ""), 0);
	CheckInt("textmask NULL string: return", DrawStringMaskToHandle(2, 2, TRUE, fNormal, nullptr), 0);
	CheckInt("textmask length 0: return", DrawNStringMaskToHandle(2, 2, TRUE, fNormal, "AB", 0), 0);
	CheckInt("textmask antialiasing font: return( width )", DrawStringMaskToHandle(2, 2, TRUE, fAA, "AB"), GetDrawStringWidthToHandle("AB", 2, fAA));
	CheckInt("textmask antialiasing font: nothing written", MaskCountValue(64, 24, 0xff), 0);

	// 縁なし、縁つき
	const int wAB = GetDrawStringWidthToHandle("AB", 2, fNormal);
	const int onNormal = CheckTextMaskSame("normal \"AB\"", fNormal, "AB", wAB, 40, 24);
	const int onEdge = CheckTextMaskSame("edge \"AB\"", fEdge, "AB", GetDrawStringWidthToHandle("AB", 2, fEdge), 40, 24);
	CheckInt("textmask edge: more pixels than normal", onEdge > onNormal ? 1 : 0, 1);

	// 改行：戻り値は、最後の行の幅
	CheckTextMaskSame("normal \"AB\\nC\"", fNormal, "AB\nC", GetDrawStringWidthToHandle("C", 1, fNormal), 40, 40);

	// Flag が 0 なら、0 を書く
	FillMaskScreen(TRUE);
	CheckInt("textmask Flag FALSE: return", DrawStringMaskToHandle(2, 2, FALSE, fNormal, "AB"), wAB);
	CheckInt("textmask Flag FALSE: pixels cleared", MaskCountValue(40, 24, 0), onNormal);
	CheckInt("textmask Flag FALSE: outside kept", MaskAt(100, 100), 0xff);

	// 長さ指定
	FillMaskScreen(FALSE);
	CheckInt("textmask DrawNStringMaskToHandle( \"ABC\", 2 ): return", DrawNStringMaskToHandle(2, 2, TRUE, fNormal, "ABC", 2), wAB);
	CheckInt("textmask DrawNStringMaskToHandle( \"ABC\", 2 ): same as \"AB\"", MaskCountValue(60, 24, 0xff), onNormal);

	// 書式
	FillMaskScreen(FALSE);
	const int retStr = DrawStringMaskToHandle(2, 2, TRUE, fNormal, "A7");
	const int onStr = MaskCountValue(60, 24, 0xff);
	FillMaskScreen(FALSE);
	CheckInt("textmask DrawFormatStringMaskToHandle: return", DrawFormatStringMaskToHandle(2, 2, TRUE, fNormal, "%s%d", "A", 7), retStr);
	CheckInt("textmask DrawFormatStringMaskToHandle: same pixels as \"A7\"", MaskCountValue(60, 24, 0xff), onStr);

	// 描画可能領域で切る
	FillMaskScreen(FALSE);
	SetDrawArea(10, 0, 18, 40);
	DrawStringMaskToHandle(2, 2, TRUE, fNormal, "ABCD");
	SetDrawArea(0, 0, 320, 200);
	int inside = 0, outside = 0;
	for (int y = 0; y < 40; y++)
		for (int x = 0; x < 80; x++)
			if (MaskAt(x, y) == 0xff) (x >= 10 && x < 18 ? inside : outside)++;
	CheckInt("textmask DrawArea: pixels inside", inside > 0 ? 1 : 0, 1);
	CheckInt("textmask DrawArea: pixels outside", outside, 0);

	// 既定のフォント：文字のキャッシュをテクスチャにしない設定のときだけ
	FillMaskScreen(FALSE);
	CheckInt("textmask default font( texture cache ): return", DrawStringMask(2, 2, TRUE, "AB"), -1);
	const int baseFontSize = GetFontSize();
	SetFontCacheToTextureFlag(FALSE);
	SetFontSize(baseFontSize + 2);   // 本家の RefreshDefaultFont は、フラグだけでは作り直さない。設定を変えて作り直させる
	const int retDefault = DrawStringMask(2, 2, TRUE, "AB");
	CheckInt("textmask default font( no texture cache ): return > 0", retDefault > 0 ? 1 : 0, 1);
	CheckInt("textmask default font( no texture cache ): pixels written", MaskCountValue(40, 24, 0xff) > 0 ? 1 : 0, 1);
	FillMaskScreen(FALSE);
	CheckInt("textmask DrawStringMask: same as DrawNStringMask", DrawNStringMask(2, 2, TRUE, "AB", 2), retDefault);
	FillMaskScreen(FALSE);
	CheckInt("textmask DrawFormatStringMask: return", DrawFormatStringMask(2, 2, TRUE, "%s", "AB"), retDefault);
	SetFontCacheToTextureFlag(TRUE);
	SetFontSize(baseFontSize);       // 元に戻す( 既定フォントを作り直す )

	// マスクを使わない設定でも、マスク画面があれば書く( 本家は、バッファの有無だけ見る )
	FillMaskScreen(FALSE);
	SetUseMaskScreenFlag(FALSE);
	CheckInt("textmask SetUseMaskScreenFlag( FALSE ): return", DrawStringMaskToHandle(2, 2, TRUE, fNormal, "AB"), wAB);
	CheckInt("textmask SetUseMaskScreenFlag( FALSE ): pixels written", MaskCountValue(40, 24, 0xff), onNormal);
	SetUseMaskScreenFlag(TRUE);

	DeleteMaskScreen();
	DeleteFontToHandle(fNormal);
	DeleteFontToHandle(fEdge);
	DeleteFontToHandle(fAA);
	DeleteFontToHandle(fTex);
	SetDrawScreen(DX_SCREEN_BACK);
	DeleteGraph(maskScr);
}

// 同じ文字列を DrawStringToHandle で描いた絵と、数値の描画の絵が同じか
template <class DrawFunc>
static void CheckNumberSame(const char* label, const char* text, int font, int expectedReturn, DrawFunc drawNumber)
{
	char name[200];
	const unsigned int white = GetColor(255, 255, 255);
	const int w = 64, h = 18;
	ClearDrawScreen();
	const int retStr = DrawStringToHandle(2, 2, text, white, font);
	std::vector<unsigned int> a;
	SnapText(w, h, &a);
	ClearDrawScreen();
	const int retNum = drawNumber();
	std::vector<unsigned int> b;
	SnapText(w, h, &b);
	int diff = 0, on = 0;
	for (size_t i = 0; i < a.size(); i++)
	{
		if (a[i] != b[i]) diff++;
		if ((a[i] & 0xFFFFFF) != 0) on++;
	}
	std::snprintf(name, sizeof(name), "textnum %s: return", label);
	CheckInt(name, retNum, expectedReturn == -2 ? retStr : expectedReturn);
	std::snprintf(name, sizeof(name), "textnum %s: drawn", label);
	CheckInt(name, on > 0 ? 1 : 0, 1);
	std::snprintf(name, sizeof(name), "textnum %s: same picture as \"%s\"( diff )", label, text);
	CheckInt(name, diff, 0);
}

static void CheckTextNumber()
{
	const int scr = MakeScreen(320, 200, FALSE);
	SetDrawScreen(scr);
	ClearDrawScreen();
	SetDrawArea(0, 0, 320, 200);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);
	DeleteMaskScreen();

	const unsigned int white = GetColor(255, 255, 255);
	const int font = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	CheckNumberSame("DrawNumberToI( 255, 16 )", "ff", DX_DEFAULT_FONT_HANDLE, -2, [&]() { return DrawNumberToI(2, 2, 255, 16, white); });
	CheckNumberSame("DrawNumberToI( -255, 10 )", "-255", DX_DEFAULT_FONT_HANDLE, -2, [&]() { return DrawNumberToI(2, 2, -255, 10, white); });
	CheckNumberSame("DrawNumberToI( 5, 2 )", "101", DX_DEFAULT_FONT_HANDLE, -2, [&]() { return DrawNumberToI(2, 2, 5, 2, white); });
	CheckNumberSame("DrawNumberToI( 0, 10 )", "0", DX_DEFAULT_FONT_HANDLE, -2, [&]() { return DrawNumberToI(2, 2, 0, 10, white); });
	CheckNumberSame("DrawNumberToF( 3.14159, 2 )", "3.14", DX_DEFAULT_FONT_HANDLE, -2, [&]() { return DrawNumberToF(2, 2, 3.14159, 2, white); });
	CheckNumberSame("DrawNumberPlusToI( HP, 42 )", "HP=42", DX_DEFAULT_FONT_HANDLE, -2, [&]() { return DrawNumberPlusToI(2, 2, "HP", 42, 10, white); });
	CheckNumberSame("DrawNumberPlusToF( x, 1.5, 3 )", "x=1.500", DX_DEFAULT_FONT_HANDLE, -2, [&]() { return DrawNumberPlusToF(2, 2, "x", 1.5, 3, white); });
	CheckNumberSame("DrawNumberToIToHandle( 35, 36 )", "z", font, -2, [&]() { return DrawNumberToIToHandle(2, 2, 35, 36, white, font); });
	CheckNumberSame("DrawNumberToFToHandle( 2.5, 1 )", "2.5", font, -2, [&]() { return DrawNumberToFToHandle(2, 2, 2.5, 1, white, font); });
	CheckNumberSame("DrawNumberPlusToIToHandle( a, 7 )", "a=7", font, -2, [&]() { return DrawNumberPlusToIToHandle(2, 2, "a", 7, 10, white, font); });
	CheckNumberSame("DrawNumberPlusToFToHandle( b, 0.25, 2 )", "b=0.25", font, -2, [&]() { return DrawNumberPlusToFToHandle(2, 2, "b", 0.25, 2, white, font); });
	CheckInt("textnum DrawNumberToI( radix 1 ): return", DrawNumberToI(2, 2, 5, 1, white), -1);
	CheckInt("textnum DrawNumberToI( radix 41 ): return", DrawNumberToI(2, 2, 5, 41, white), -1);
	CheckInt("textnum DrawNumberPlusToI( NULL ): return", DrawNumberPlusToI(2, 2, nullptr, 5, 10, white), -1);
	CheckInt("textnum DrawNumberToIToHandle( invalid font ): return", DrawNumberToIToHandle(2, 2, 5, 10, white, -1), -1);

	DeleteFontToHandle(font);
	SetDrawScreen(DX_SCREEN_BACK);
	DeleteGraph(scr);
}

// ---- マスクの描画への効果 ----
// マスク画面の ( x, y ) から、幅 16、高さ h の範囲に、列ごとのマスク値を敷く( 左から、4 列：0xff、4 列：0x01、8 列：0 )
static void MaskPutPattern(int x, int y, int h)
{
	std::vector<unsigned char> data((size_t)16 * (size_t)h);
	for (int py = 0; py < h; py++)
		for (int c = 0; c < 16; c++) data[(size_t)py * 16 + (size_t)c] = (unsigned char)(c < 4 ? 0xff : (c < 8 ? 0x01 : 0x00));
	DrawMaskToDirectData(x, y, 16, h, data.data(), DX_MASKTRANS_NONE);
}

// 2 つの色が、各チャンネル Tol 以内で近いか( 1：近い )。半透明の混ざりの、丸めの違いを許すため
static int ColorNear(unsigned int A, unsigned int B, int Tol)
{
	for (int shift = 0; shift < 24; shift += 8)
	{
		const int a = (int)((A >> shift) & 0xff);
		const int b = (int)((B >> shift) & 0xff);
		if (a - b > Tol || b - a > Tol) return 0;
	}
	return 1;
}

// マスクを使わずに、元の色を敷く( 描かれなかった画素が、元の色のままか、確かめるため )
static void MaskBaseFill(int x, int y, int w, int h, unsigned int color)
{
	SetUseMaskScreenFlag(FALSE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DrawBox(x, y, x + w, y + h, color, TRUE);
	SetUseMaskScreenFlag(TRUE);
}

// マスクが描画に効くか( マスク値が 0 でない画素は描かれず、0 の画素だけ描かれる。描かれない画素は、元の色のまま )
//   前の確認で消した画面への古い参照が、記録中のコマンドに残らないように、フリップのあとの、次のフレームで呼ぶ
static void CheckMaskDraw()
{
	const unsigned int blue = GetColor(0, 0, 200);
	const unsigned int red = GetColor(200, 0, 0);
	const unsigned int green = GetColor(0, 200, 0);
	const unsigned int imgColor = GetColor(100, 150, 200);

	// 画像に使う元( 8x8、不透明、色は 100, 150, 200 )と、透明な画素を持つ画像
	const int imgA = LoadAlphaTestImage();
	const int img = MakeScreen(8, 8, FALSE);
	SetDrawScreen(img);
	ClearDrawScreen();
	DrawBox(0, 0, 8, 8, imgColor, TRUE);

	// マスク用のグラフィック( 確認 10 で使う )。y 104〜111 に、列ごとに R、G、B の値を変えて描いておく
	//   x 8〜11：( 255, 0, 128 )  x 12〜15：( 128, 255, 0 )  x 16〜23：( 0, 128, 255 )。ほかは、黒( 0, 0, 0 )で、アルファは 255
	DeleteMaskScreen(); // 描画が、前の確認のマスクの影響を受けないように
	const int maskGr = MakeScreen(320, 200, TRUE);
	SetDrawScreen(maskGr);
	ClearDrawScreen();
	SetDrawArea(0, 0, 320, 200);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DrawBox(8, 104, 12, 112, GetColor(255, 0, 128), TRUE);
	DrawBox(12, 104, 16, 112, GetColor(128, 255, 0), TRUE);
	DrawBox(16, 104, 24, 112, GetColor(0, 128, 255), TRUE);

	const int maskScr = MakeScreen(320, 200, FALSE);
	SetDrawScreen(maskScr);
	ClearDrawScreen();
	SetDrawArea(0, 0, 320, 200);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

	DeleteMaskScreen();
	CheckInt("maskdraw CreateMaskScreen: return", CreateMaskScreen(), 0);
	MaskPutPattern(8, 8, 96); // y 8〜103

	// 1. 図形
	MaskBaseFill(8, 8, 16, 8, blue);
	DrawBox(8, 8, 24, 16, red, TRUE);
	CheckPixel("maskdraw prim: mask 0xff keeps dest", 10, 12, blue);
	CheckPixel("maskdraw prim: mask 0x01 keeps dest", 14, 12, blue);
	CheckPixel("maskdraw prim: mask 0 draws", 20, 12, red);

	// 2. ブレンドモード( ALPHA 128 )。描かれる画素は、元の色と混ざる
	MaskBaseFill(8, 24, 16, 8, blue);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 128);
	DrawBox(8, 24, 24, 32, red, TRUE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	CheckPixel("maskdraw ALPHA 128: masked keeps dest", 10, 28, blue);
	CheckPixel("maskdraw ALPHA 128: blended with dest", 20, 28, GetColor(100, 0, 100));

	// 3. 画像( 画像は x 12〜19。x 12〜15 はマスク値 0x01、16〜19 は 0 )
	MaskBaseFill(8, 40, 16, 8, blue);
	DrawGraph(12, 40, img, FALSE);
	CheckPixel("maskdraw image: masked keeps dest", 13, 44, blue);
	CheckPixel("maskdraw image: mask 0 draws", 18, 44, imgColor);

	// 4. 透明な画素がある画像( 左半分が不透明、右半分が透明。x 16〜23 は、どちらもマスク値 0 )
	MaskBaseFill(8, 56, 16, 8, blue);
	DrawGraph(16, 56, imgA, TRUE);
	CheckPixel("maskdraw image alpha: opaque half draws", 17, 60, imgColor);
	CheckPixel("maskdraw image alpha: transparent half keeps dest", 22, 60, blue);

	// 5. 同じバッチに積んだ複数の描画( 2 つの箱を続けて描く )
	MaskBaseFill(8, 72, 16, 8, blue);
	DrawBox(8, 72, 24, 76, red, TRUE);
	DrawBox(8, 76, 24, 80, red, TRUE);
	CheckPixel("maskdraw batch: 1st box masked", 10, 74, blue);
	CheckPixel("maskdraw batch: 1st box drawn", 20, 74, red);
	CheckPixel("maskdraw batch: 2nd box masked", 10, 78, blue);
	CheckPixel("maskdraw batch: 2nd box drawn", 20, 78, red);

	// 6. マスクを変える前に積んだ描画は、変える前のマスクで出る
	MaskBaseFill(8, 88, 16, 8, blue);
	DrawBox(8, 88, 24, 96, red, TRUE); // まだ出ていない描画
	const std::vector<unsigned char> zeros((size_t)16 * 8, 0);
	DrawMaskToDirectData(8, 88, 16, 8, zeros.data(), DX_MASKTRANS_NONE); // マスクを、全て 0 にする
	CheckPixel("maskdraw order: draw before mask change keeps dest", 10, 92, blue);

	// 7. マスクを変えたあとの描画には、新しい値が効く( 転送の確認 )
	DrawBox(8, 88, 24, 96, green, TRUE);
	CheckPixel("maskdraw upload: mask 0 now draws", 10, 92, green);
	const std::vector<unsigned char> full((size_t)16 * 8, 0xff);
	DrawMaskToDirectData(8, 88, 16, 8, full.data(), DX_MASKTRANS_NONE); // 全て 0xff にする
	DrawBox(8, 88, 24, 96, red, TRUE);
	CheckPixel("maskdraw upload: mask 0xff now keeps dest", 20, 92, green);

	// 8. マスクを無効にすると、全面に描ける
	CheckInt("maskdraw SetUseMaskScreenFlag( FALSE ): return", SetUseMaskScreenFlag(FALSE), 0);
	DrawBox(8, 88, 24, 96, blue, TRUE);
	CheckPixel("maskdraw disabled: draws everywhere", 10, 92, blue);
	CheckInt("maskdraw SetUseMaskScreenFlag( TRUE ): return", SetUseMaskScreenFlag(TRUE), 0);
	DrawBox(8, 88, 24, 96, red, TRUE);
	CheckPixel("maskdraw enabled again: masked", 10, 92, blue);

	// 9. 反転( SetMaskReverseEffectFlag )。マスク値が 255 の画素だけ描かれる
	CheckInt("maskdraw SetMaskReverseEffectFlag( TRUE ): return", SetMaskReverseEffectFlag(TRUE), 0);
	MaskBaseFill(8, 8, 16, 8, blue);
	DrawBox(8, 8, 24, 16, red, TRUE);
	CheckPixel("maskdraw reverse prim: mask 0xff draws", 10, 12, red);
	CheckPixel("maskdraw reverse prim: mask 0x01 keeps dest", 14, 12, blue);
	CheckPixel("maskdraw reverse prim: mask 0 keeps dest", 20, 12, blue);

	MaskBaseFill(8, 24, 16, 8, blue);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 128);
	DrawBox(8, 24, 24, 32, red, TRUE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	CheckPixel("maskdraw reverse ALPHA 128: mask 0xff blended", 10, 28, GetColor(100, 0, 100));
	CheckPixel("maskdraw reverse ALPHA 128: mask 0 keeps dest", 20, 28, blue);

	// 設定を変える前に積んだ描画は、変える前の設定( 反転 )で出る
	MaskBaseFill(8, 40, 16, 8, blue);
	DrawBox(8, 40, 24, 48, red, TRUE); // まだ出ていない描画
	CheckInt("maskdraw SetMaskReverseEffectFlag( FALSE ): return", SetMaskReverseEffectFlag(FALSE), 0);
	CheckPixel("maskdraw reverse order: draw before change, mask 0xff draws", 10, 44, red);
	CheckPixel("maskdraw reverse order: draw before change, mask 0 keeps dest", 20, 44, blue);

	// 戻すと、元の動きに戻る
	MaskBaseFill(8, 56, 16, 8, blue);
	DrawBox(8, 56, 24, 64, red, TRUE);
	CheckPixel("maskdraw reverse off: mask 0xff keeps dest", 10, 60, blue);
	CheckPixel("maskdraw reverse off: mask 0 draws", 20, 60, red);

	// 0 以外なら反転( 2 でも )
	CheckInt("maskdraw SetMaskReverseEffectFlag( 2 ): return", SetMaskReverseEffectFlag(2), 0);
	MaskBaseFill(8, 72, 16, 8, blue);
	DrawBox(8, 72, 24, 80, red, TRUE);
	CheckPixel("maskdraw reverse( 2 ): mask 0xff draws", 10, 76, red);
	CheckPixel("maskdraw reverse( 2 ): mask 0 keeps dest", 20, 76, blue);
	SetMaskReverseEffectFlag(FALSE);

	// 10. マスク用のグラフィック( SetMaskScreenGraph )。マスクの値の代わりにグラフィックの 1 チャンネルを使い、描く側の割合を 1 − 値 にする( 反転なら 値 )
	CheckInt("maskgr SetMaskScreenGraph( invalid ): return", SetMaskScreenGraph(-5), -1);
	CheckInt("maskgr SetMaskScreenGraph( not a screen ): return", SetMaskScreenGraph(imgA), -1);
	CheckInt("maskgr SetMaskScreenGraph( maskGr ): return", SetMaskScreenGraph(maskGr), 0);
	CheckInt("maskgr SetMaskScreenGraph( same ): return", SetMaskScreenGraph(maskGr), 0);
	CheckInt("maskgr SetMaskScreenGraphUseChannel( 4 ): return", SetMaskScreenGraphUseChannel(4), -1);
	CheckInt("maskgr SetMaskScreenGraphUseChannel( -1 ): return", SetMaskScreenGraphUseChannel(-1), -1);

	// アルファ( 既定 )：描いた画素のアルファは 255 なので、割合は 0。どこも描かれない
	MaskBaseFill(8, 104, 16, 8, blue);
	DrawBox(8, 104, 24, 112, red, TRUE);
	CheckPixel("maskgr A( default ): value 255 keeps dest( x 10 )", 10, 108, blue);
	CheckPixel("maskgr A( default ): value 255 keeps dest( x 14 )", 14, 108, blue);
	CheckPixel("maskgr A( default ): value 255 keeps dest( x 20 )", 20, 108, blue);

	// 赤：割合 = 1 − R。R 255 の列は元のまま、R 0 の列は全て描かれ、R 128 は半々
	CheckInt("maskgr SetMaskScreenGraphUseChannel( R ): return", SetMaskScreenGraphUseChannel(DX_MASKGRAPH_CH_R), 0);
	MaskBaseFill(8, 104, 16, 8, blue);
	DrawBox(8, 104, 24, 112, red, TRUE);
	CheckPixel("maskgr R: value 255 keeps dest", 10, 108, blue);
	CheckInt("maskgr R: value 128 about half", ColorNear(PixelAt(14, 108), GetColor(100, 0, 100), 2), 1);
	CheckPixel("maskgr R: value 0 draws", 20, 108, red);

	// 緑
	CheckInt("maskgr SetMaskScreenGraphUseChannel( G ): return", SetMaskScreenGraphUseChannel(DX_MASKGRAPH_CH_G), 0);
	MaskBaseFill(8, 104, 16, 8, blue);
	DrawBox(8, 104, 24, 112, red, TRUE);
	CheckPixel("maskgr G: value 0 draws", 10, 108, red);
	CheckPixel("maskgr G: value 255 keeps dest", 14, 108, blue);
	CheckInt("maskgr G: value 128 about half", ColorNear(PixelAt(20, 108), GetColor(100, 0, 100), 2), 1);

	// 青
	CheckInt("maskgr SetMaskScreenGraphUseChannel( B ): return", SetMaskScreenGraphUseChannel(DX_MASKGRAPH_CH_B), 0);
	MaskBaseFill(8, 104, 16, 8, blue);
	DrawBox(8, 104, 24, 112, red, TRUE);
	CheckInt("maskgr B: value 128 about half", ColorNear(PixelAt(10, 108), GetColor(100, 0, 100), 2), 1);
	CheckPixel("maskgr B: value 0 draws", 14, 108, red);
	CheckPixel("maskgr B: value 255 keeps dest", 20, 108, blue);

	// 反転( 割合 = 値 )
	SetMaskScreenGraphUseChannel(DX_MASKGRAPH_CH_R);
	SetMaskReverseEffectFlag(TRUE);
	MaskBaseFill(8, 104, 16, 8, blue);
	DrawBox(8, 104, 24, 112, red, TRUE);
	CheckPixel("maskgr R reverse: value 255 draws", 10, 108, red);
	CheckInt("maskgr R reverse: value 128 about half", ColorNear(PixelAt(14, 108), GetColor(100, 0, 100), 2), 1);
	CheckPixel("maskgr R reverse: value 0 keeps dest", 20, 108, blue);
	SetMaskReverseEffectFlag(FALSE);

	// 解除する前に積んだ描画は、グラフィックを使って出る。解除すると、普通のマスク( この行は全て 0 )に戻る
	MaskBaseFill(8, 104, 16, 8, blue);
	DrawBox(8, 104, 24, 112, red, TRUE); // まだ出ていない描画
	CheckInt("maskgr SetMaskScreenGraph( -1 ): return", SetMaskScreenGraph(-1), 0);
	CheckPixel("maskgr order: draw before unset, value 255 keeps dest", 10, 108, blue);
	CheckPixel("maskgr order: draw before unset, value 0 draws", 20, 108, red);
	MaskBaseFill(8, 104, 16, 8, blue);
	DrawBox(8, 104, 24, 112, red, TRUE);
	CheckPixel("maskgr unset: plain mask( 0 ) draws everywhere( x 10 )", 10, 108, red);
	CheckPixel("maskgr unset: plain mask( 0 ) draws everywhere( x 14 )", 14, 108, red);

	// 設定を戻す
	SetMaskScreenGraphUseChannel(DX_MASKGRAPH_CH_A);

	// 有効の有無の取得
	SetUseMaskScreenFlag(FALSE);
	CheckInt("maskgr GetUseMaskScreenFlag( FALSE )", GetUseMaskScreenFlag(), 0);
	SetUseMaskScreenFlag(TRUE);
	CheckInt("maskgr GetUseMaskScreenFlag( TRUE )", GetUseMaskScreenFlag(), 1);

	DeleteMaskScreen();
	SetDrawScreen(DX_SCREEN_BACK);
	DeleteGraph(maskScr);
	DeleteGraph(maskGr);
	DeleteGraph(img);
	DeleteGraph(imgA);
}

// ------------------------------------------------------------------------------------------------
// 図形、タイル、チップ、ポリゴン、ゲージの確認( NOBLEND、明るさ 255。描いた画素の色を、座標から出した期待値と比べる )
//   端の画素( 半開区間の外側、楕円の縁など )は、本家の計算で 1 画素ずれやすいので、内側と、はっきり外側の画素だけを調べる
// ------------------------------------------------------------------------------------------------
static const unsigned int ShpRed = 0xFF0000, ShpGreen = 0x00FF00, ShpBlue = 0x0000FF, ShpBlack = 0x000000;

// 描画範囲を、描画先全体に戻す( SetDrawArea ではなく、全体の状態に戻す )
static void ShapeResetArea()
{
	FlushCurrentBatch();
	DrawSetting_ResetDrawArea();
	Screen_ApplyScissor();
}

static void ShapeBegin()
{
	ShapeResetArea();
	ClearDrawScreen();
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);
}

// 図形( primitive )
static void CheckShapePrimitive()
{
	ShapeBegin();

	// DrawFillBox：[x1,x2) x [y1,y2) を塗る。座標が逆でも同じ
	DrawFillBox(10, 10, 30, 30, ShpRed);
	DrawFillBox(70, 30, 50, 10, ShpRed); // 逆順
	CheckPixel("fillbox: inside (20,20)", 20, 20, ShpRed);
	CheckPixel("fillbox: first (10,10)", 10, 10, ShpRed);
	CheckPixel("fillbox: last (29,29)", 29, 29, ShpRed);
	CheckPixel("fillbox: outside x2 (30,20)", 30, 20, ShpBlack);
	CheckPixel("fillbox: outside y2 (20,30)", 20, 30, ShpBlack);
	CheckPixel("fillbox: outside (9,9)", 9, 9, ShpBlack);
	CheckPixel("fillbox: reversed args inside (60,20)", 60, 20, ShpRed);

	// DrawLineBox：太さ 1 は、[x1,x2) x [y1,y2) の枠
	DrawLineBox(110, 10, 130, 30, ShpGreen);
	CheckPixel("linebox: top-left (110,10)", 110, 10, ShpGreen);
	CheckPixel("linebox: top (120,10)", 120, 10, ShpGreen);
	CheckPixel("linebox: bottom-right (129,29)", 129, 29, ShpGreen);
	CheckPixel("linebox: left (110,20)", 110, 20, ShpGreen);
	CheckPixel("linebox: right (129,20)", 129, 20, ShpGreen);
	CheckPixel("linebox: inside (120,20)", 120, 20, ShpBlack);
	CheckPixel("linebox: inside next to left (111,20)", 111, 20, ShpBlack);
	CheckPixel("linebox: outside right (130,20)", 130, 20, ShpBlack);
	CheckPixel("linebox: outside bottom (120,30)", 120, 30, ShpBlack);

	// DrawLineBox：太さ 3( 外側 1、内側 2 )
	DrawLineBox(150, 10, 180, 40, ShpGreen, 3);
	CheckPixel("linebox3: outer corner (149,9)", 149, 9, ShpGreen);
	CheckPixel("linebox3: top inner row (165,11)", 165, 11, ShpGreen);
	CheckPixel("linebox3: below top band (165,12)", 165, 12, ShpBlack);
	CheckPixel("linebox3: above outer (165,8)", 165, 8, ShpBlack);
	CheckPixel("linebox3: left band (151,25)", 151, 25, ShpGreen);
	CheckPixel("linebox3: right of left band (152,25)", 152, 25, ShpBlack);
	CheckPixel("linebox3: right band (178,25)", 178, 25, ShpGreen);
	CheckPixel("linebox3: bottom band (165,40)", 165, 40, ShpGreen);
	CheckPixel("linebox3: below bottom (165,41)", 165, 41, ShpBlack);

	// DrawQuadrangle：長方形と、ひし形
	DrawQuadrangle(190, 10, 230, 10, 230, 30, 190, 30, ShpBlue, TRUE);
	CheckPixel("quad fill: center (210,20)", 210, 20, ShpBlue);
	CheckPixel("quad fill: near corner (192,12)", 192, 12, ShpBlue);
	CheckPixel("quad fill: outside left (188,20)", 188, 20, ShpBlack);
	DrawQuadrangle(240, 20, 260, 10, 280, 20, 260, 30, ShpBlue, TRUE);
	CheckPixel("quad diamond: center (260,20)", 260, 20, ShpBlue);
	CheckPixel("quad diamond: outside corner (242,12)", 242, 12, ShpBlack);
	DrawQuadrangle(240, 40, 280, 40, 280, 60, 240, 60, ShpBlue, FALSE);
	CheckPixel("quad line: center empty (260,50)", 260, 50, ShpBlack);
	CheckPixel("quad line: top edge (260,40)", 260, 40, ShpBlue);

	// DrawRoundRect：角が丸い
	DrawRoundRect(10, 50, 60, 90, 10, 10, ShpRed, TRUE);
	CheckPixel("roundrect fill: center (35,70)", 35, 70, ShpRed);
	CheckPixel("roundrect fill: top middle (35,50)", 35, 50, ShpRed);
	CheckPixel("roundrect fill: left middle (10,70)", 10, 70, ShpRed);
	CheckPixel("roundrect fill: inside corner (15,55)", 15, 55, ShpRed);
	CheckPixel("roundrect fill: cut corner (10,50)", 10, 50, ShpBlack);
	CheckPixel("roundrect fill: cut corner (11,51)", 11, 51, ShpBlack);
	CheckPixel("roundrect fill: cut corner (59,89)", 59, 89, ShpBlack);
	DrawRoundRect(70, 50, 120, 90, 10, 10, ShpRed, FALSE);
	CheckPixel("roundrect line: center empty (95,70)", 95, 70, ShpBlack);
	CheckPixel("roundrect line: top edge (95,50)", 95, 50, ShpRed);
	CheckPixel("roundrect line: left edge (70,70)", 70, 70, ShpRed);
	CheckPixel("roundrect line: cut corner (70,50)", 70, 50, ShpBlack);

	// DrawOval_Rect：四角に内接する楕円
	DrawOval_Rect(130, 50, 170, 90, ShpGreen, TRUE);
	CheckPixel("oval fill: center (150,70)", 150, 70, ShpGreen);
	CheckPixel("oval fill: near top (150,53)", 150, 53, ShpGreen);
	CheckPixel("oval fill: near left (133,70)", 133, 70, ShpGreen);
	CheckPixel("oval fill: corner (130,50)", 130, 50, ShpBlack);
	CheckPixel("oval fill: corner (131,51)", 131, 51, ShpBlack);
	DrawOval_Rect(180, 50, 220, 90, ShpGreen, FALSE);
	CheckPixel("oval line: center empty (200,70)", 200, 70, ShpBlack);
	CheckPixel("oval line: corner (180,50)", 180, 50, ShpBlack);
	int ringCount = 0;
	for (int x = 176; x < 224; x++) if (PixelAt(x, 70) == ShpGreen) ringCount++;
	CheckInt("oval line: ring found on row y=70 (>=2)", ringCount >= 2 ? 1 : 0, 1);

	// DrawPixelSet
	{
		const POINTDATA pts[3] = { { 230, 60, ShpRed, 255 }, { 232, 62, ShpGreen, 255 }, { 234, 64, ShpBlue, 255 } };
		CheckInt("pixelset: return", DrawPixelSet(pts, 3), 0);
		CheckPixel("pixelset: point 0", 230, 60, ShpRed);
		CheckPixel("pixelset: point 1", 232, 62, ShpGreen);
		CheckPixel("pixelset: point 2", 234, 64, ShpBlue);
		CheckPixel("pixelset: neighbor empty (231,60)", 231, 60, ShpBlack);
		CheckPixel("pixelset: neighbor empty (230,61)", 230, 61, ShpBlack);
		CheckInt("pixelset: Num 0 returns 0", DrawPixelSet(pts, 0), 0);
		CheckInt("pixelset: NULL returns -1", DrawPixelSet(nullptr, 3), -1);
	}

	// DrawLineSet
	{
		const LINEDATA lines[2] = { { 240, 100, 280, 100, ShpRed, 255 }, { 240, 110, 240, 140, ShpGreen, 255 } };
		CheckInt("lineset: return", DrawLineSet(lines, 2), 0);
		// 本家の DrawLineSet は +0.5 を足さないので、線は 1 画素上、1 画素左に出る
		CheckPixel("lineset: horizontal (260,99)", 260, 99, ShpRed);
		CheckPixel("lineset: horizontal below (260,100)", 260, 100, ShpBlack);
		CheckPixel("lineset: vertical (239,125)", 239, 125, ShpGreen);
		CheckPixel("lineset: vertical right (240,125)", 240, 125, ShpBlack);
		CheckInt("lineset: NULL returns -1", DrawLineSet(nullptr, 2), -1);
	}

	// DrawBoxSet
	{
		const RECTDATA boxes[2] = { { 10, 110, 30, 130, ShpRed, 255 }, { 40, 110, 60, 130, ShpGreen, 255 } };
		CheckInt("boxset: return", DrawBoxSet(boxes, 2), 0);
		CheckPixel("boxset: box 0 center", 20, 120, ShpRed);
		CheckPixel("boxset: box 0 last (29,129)", 29, 129, ShpRed);
		CheckPixel("boxset: box 0 outside (30,120)", 30, 120, ShpBlack);
		CheckPixel("boxset: box 1 center", 50, 120, ShpGreen);
		CheckPixel("boxset: between boxes (35,120)", 35, 120, ShpBlack);
		CheckInt("boxset: NULL returns -1", DrawBoxSet(nullptr, 2), -1);
	}
}

// タイルとチップ( img：8x8、色は 100, 150, 200 )
static void CheckShapeImage(int img)
{
	const unsigned int imgCol = GetColor(100, 150, 200);
	ShapeBegin();

	// DrawChipMap( 1 つ目 )：3x2 のマス。-1 は描かない
	{
		const int map[6] = { 0, -1, 0, -1, 0, -1 };
		const int chips[1] = { img };
		CheckInt("chipmap: return", DrawChipMap(10, 10, 3, 2, map, 1, 3, chips, TRUE), 0);
		CheckPixel("chipmap: (0,0) drawn", 14, 14, imgCol);
		CheckPixel("chipmap: (1,0) skipped", 22, 14, ShpBlack);
		CheckPixel("chipmap: (2,0) drawn", 30, 14, imgCol);
		CheckPixel("chipmap: (0,1) skipped", 14, 22, ShpBlack);
		CheckPixel("chipmap: (1,1) drawn", 22, 22, imgCol);
		CheckPixel("chipmap: (2,1) skipped", 30, 22, ShpBlack);
		CheckPixel("chipmap: outside right (34,14)", 34, 14, ShpBlack);
		const int badChips[1] = { -1 };
		CheckInt("chipmap: invalid handle returns -1", DrawChipMap(10, 40, 1, 1, map, 1, 3, badChips, TRUE), -1);
	}

	// DrawChipMap2：3x2 のマップの、( 1, 0 ) から 2x2 マスを、画面の ( 60, 10 ) へ
	{
		const int map[6] = { 0, -1, 0, -1, 0, -1 };
		const int chips[1] = { img };
		CheckInt("chipmap2: return", DrawChipMap2(3, 2, map, 1, chips, TRUE, 1, 0, 2, 2, 60, 10), 0);
		CheckPixel("chipmap2: (1,0) skipped", 64, 14, ShpBlack);
		CheckPixel("chipmap2: (2,0) drawn", 72, 14, imgCol);
		CheckPixel("chipmap2: (1,1) drawn", 64, 22, imgCol);
		CheckPixel("chipmap2: (2,1) skipped", 72, 22, ShpBlack);
		// 描画範囲を超える分は、マップの端で切る( 幅 5 でも、右に 1 マスしか無い )
		DrawChipMap2(3, 2, map, 1, chips, TRUE, 2, 0, 5, 1, 100, 10);
		CheckPixel("chipmap2: clipped to map, (2,0) drawn", 104, 14, imgCol);
		CheckPixel("chipmap2: clipped to map, nothing at next", 112, 14, ShpBlack);
	}

	// DrawTile：範囲を、画像で隙間なく埋める。範囲の外は描かない。描画範囲は元に戻る
	DrawTile(10, 40, 30, 54, 0, 0, 1.0, 0.0, img, TRUE);
	CheckPixel("tile: first (10,40)", 10, 40, imgCol);
	CheckPixel("tile: last (29,53)", 29, 53, imgCol);
	CheckPixel("tile: center (20,47)", 20, 47, imgCol);
	CheckPixel("tile: outside right (30,47)", 30, 47, ShpBlack);
	CheckPixel("tile: outside bottom (20,54)", 20, 54, ShpBlack);
	CheckPixel("tile: outside left (9,47)", 9, 47, ShpBlack);
	DrawFillBox(0, 100, 4, 104, ShpRed);
	CheckPixel("tile: draw area restored (2,102)", 2, 102, ShpRed);
	DrawTile(50, 40, 90, 70, 3, 5, 2.0, 0.0, img, TRUE);
	CheckPixel("tile x2: first (50,40)", 50, 40, imgCol);
	CheckPixel("tile x2: last (89,69)", 89, 69, imgCol);
	CheckPixel("tile x2: outside (90,55)", 90, 55, ShpBlack);
	DrawTile(110, 40, 150, 70, 0, 0, 1.0, 0.7853981633974483, img, TRUE);
	CheckPixel("tile rot: center (130,55)", 130, 55, imgCol);
	CheckPixel("tile rot: near corner (112,42)", 112, 42, imgCol);
	CheckPixel("tile rot: near corner (148,68)", 148, 68, imgCol);
	CheckPixel("tile rot: outside (151,55)", 151, 55, ShpBlack);
}

// ポリゴン( 画像なし：DX_NONE_GRAPH。頂点の色が、そのまま出る )
static void CheckShapePolygon()
{
	ShapeBegin();
	const int none = (int)DX_NONE_GRAPH;
	const VERTEX tri[3] = {
		{ 10.0f, 10.0f, 0.0f, 0.0f, 0, 0, 255, 255 },
		{ 50.0f, 10.0f, 1.0f, 0.0f, 0, 0, 255, 255 },
		{ 10.0f, 50.0f, 0.0f, 1.0f, 0, 0, 255, 255 },
	};
	CheckInt("polygon: return", DrawPolygon(tri, 1, none, TRUE), 0);
	CheckPixel("polygon: inside (20,20)", 20, 20, ShpRed);
	CheckPixel("polygon: outside past hypotenuse (45,45)", 45, 45, ShpBlack);
	CheckPixel("polygon: outside left (8,20)", 8, 20, ShpBlack);
	CheckPixel("polygon: outside top (20,8)", 20, 8, ShpBlack);

	// 頂点の色が補間される( 左上の赤から、右上の緑へ )
	const VERTEX grad[3] = {
		{ 70.0f, 10.0f, 0.0f, 0.0f, 0, 0, 255, 255 },
		{ 110.0f, 10.0f, 0.0f, 0.0f, 0, 255, 0, 255 },
		{ 70.0f, 50.0f, 0.0f, 0.0f, 0, 0, 255, 255 },
	};
	DrawPolygon(grad, 1, none, TRUE);
	CheckInt("polygon: left side stays red (71,30)", ((PixelAt(71, 30) >> 16) & 0xFF) > 200 ? 1 : 0, 1);
	CheckInt("polygon: color mixes toward green on the right", ((PixelAt(95, 12) >> 8) & 0xFF) > ((PixelAt(75, 12) >> 8) & 0xFF) ? 1 : 0, 1);

	// DrawPolygon2D
	const VERTEX2D v2[3] = {
		{ { 130.0f, 10.0f, 0.0f }, 1.0f, { 0, 255, 0, 255 }, 0.0f, 0.0f },
		{ { 170.0f, 10.0f, 0.0f }, 1.0f, { 0, 255, 0, 255 }, 1.0f, 0.0f },
		{ { 130.0f, 50.0f, 0.0f }, 1.0f, { 0, 255, 0, 255 }, 0.0f, 1.0f },
	};
	CheckInt("polygon2d: return", DrawPolygon2D(v2, 1, none, TRUE), 0);
	CheckPixel("polygon2d: inside (140,20)", 140, 20, ShpGreen);
	CheckPixel("polygon2d: outside (165,45)", 165, 45, ShpBlack);

	// 正方形 4 頂点( 色は青 )：インデックス付き( 16 ビット、32 ビット )
	const VERTEX2D sq[4] = {
		{ { 190.0f, 10.0f, 0.0f }, 1.0f, { 255, 0, 0, 255 }, 0.0f, 0.0f },
		{ { 230.0f, 10.0f, 0.0f }, 1.0f, { 255, 0, 0, 255 }, 1.0f, 0.0f },
		{ { 230.0f, 50.0f, 0.0f }, 1.0f, { 255, 0, 0, 255 }, 1.0f, 1.0f },
		{ { 190.0f, 50.0f, 0.0f }, 1.0f, { 255, 0, 0, 255 }, 0.0f, 1.0f },
	};
	const unsigned short idx16[6] = { 0, 1, 2, 0, 2, 3 };
	CheckInt("indexed2d: return", DrawPolygonIndexed2D(sq, 4, idx16, 2, none, TRUE), 0);
	CheckPixel("indexed2d: upper-right half (220,20)", 220, 20, ShpBlue);
	CheckPixel("indexed2d: lower-left half (200,40)", 200, 40, ShpBlue);
	CheckPixel("indexed2d: outside (232,30)", 232, 30, ShpBlack);
	CheckInt("indexed2d: out-of-range index returns -1", DrawPolygonIndexed2D(sq, 3, idx16, 2, none, TRUE), -1);

	VERTEX2D sq2[4];
	for (int i = 0; i < 4; i++) { sq2[i] = sq[i]; sq2[i].pos.x += 60.0f; sq2[i].dif.b = 0; sq2[i].dif.g = 255; }
	const unsigned int idx32[6] = { 0, 1, 2, 0, 2, 3 };
	CheckInt("indexed2d 32bit: return", DrawPolygon32bitIndexed2D(sq2, 4, idx32, 2, none, TRUE), 0);
	CheckPixel("indexed2d 32bit: upper-right half (280,20)", 280, 20, ShpGreen);
	CheckPixel("indexed2d 32bit: lower-left half (260,40)", 260, 40, ShpGreen);

	// DrawPolygonBase：扇形と帯( 4 頂点で、正方形 )
	const VERTEX quad[4] = {
		{ 10.0f, 80.0f, 0.0f, 0.0f, 0, 0, 255, 255 },
		{ 50.0f, 80.0f, 1.0f, 0.0f, 0, 0, 255, 255 },
		{ 50.0f, 120.0f, 1.0f, 1.0f, 0, 0, 255, 255 },
		{ 10.0f, 120.0f, 0.0f, 1.0f, 0, 0, 255, 255 },
	};
	CheckInt("polygonbase fan: return", DrawPolygonBase(quad, 4, DX_PRIMTYPE_TRIANGLEFAN, none, TRUE), 0);
	CheckPixel("polygonbase fan: upper-right (40,90)", 40, 90, ShpRed);
	CheckPixel("polygonbase fan: lower-left (20,110)", 20, 110, ShpRed);
	CheckPixel("polygonbase fan: outside (52,100)", 52, 100, ShpBlack);

	const VERTEX strip[4] = {
		{ 70.0f, 80.0f, 0.0f, 0.0f, 0, 0, 255, 255 },
		{ 110.0f, 80.0f, 1.0f, 0.0f, 0, 0, 255, 255 },
		{ 70.0f, 120.0f, 0.0f, 1.0f, 0, 0, 255, 255 },
		{ 110.0f, 120.0f, 1.0f, 1.0f, 0, 0, 255, 255 },
	};
	CheckInt("polygonbase strip: return", DrawPolygonBase(strip, 4, DX_PRIMTYPE_TRIANGLESTRIP, none, TRUE), 0);
	CheckPixel("polygonbase strip: first triangle (80,90)", 80, 90, ShpRed);
	CheckPixel("polygonbase strip: second triangle (100,110)", 100, 110, ShpRed);
	CheckPixel("polygonbase strip: outside (112,100)", 112, 100, ShpBlack);

	const VERTEX list[3] = {
		{ 130.0f, 80.0f, 0.0f, 0.0f, 0, 0, 255, 255 },
		{ 170.0f, 80.0f, 0.0f, 0.0f, 0, 0, 255, 255 },
		{ 130.0f, 120.0f, 0.0f, 0.0f, 0, 0, 255, 255 },
	};
	CheckInt("polygonbase list: return", DrawPolygonBase(list, 3, DX_PRIMTYPE_TRIANGLELIST, none, TRUE), 0);
	CheckPixel("polygonbase list: inside (140,90)", 140, 90, ShpRed);
	CheckInt("polygonbase: point list returns -1", DrawPolygonBase(list, 3, DX_PRIMTYPE_POINTLIST, none, TRUE), -1);
}

// 画像つきのポリゴン( img：8x8、色は 100, 150, 200 )
static void CheckShapePolygonImage(int img)
{
	const unsigned int imgCol = GetColor(100, 150, 200);
	ShapeBegin();
	const VERTEX tri[3] = {
		{ 10.0f, 10.0f, 0.0f, 0.0f, 255, 255, 255, 255 },
		{ 50.0f, 10.0f, 1.0f, 0.0f, 255, 255, 255, 255 },
		{ 10.0f, 50.0f, 0.0f, 1.0f, 255, 255, 255, 255 },
	};
	CheckInt("polygon image: return", DrawPolygon(tri, 1, img, TRUE), 0);
	CheckPixel("polygon image: inside shows image color (20,20)", 20, 20, imgCol);
	CheckPixel("polygon image: outside (45,45)", 45, 45, ShpBlack);
	CheckInt("polygon: invalid handle returns -1", DrawPolygon(tri, 1, -1, TRUE), -1);
}

// ゲージ：画像 img( 8x8 )を、Scale 5 で 40x40 に拡大。中心 ( 60, 60 ) の、左上・右上・左下・右下の 4 点で、塗られたかを調べる
//   斜め( 縁の 45 度線 )から離れた点( 中心から ±10 )を使う
static void GaugeCase(const char* label, double percent, double start, int revX, int revY, bool tl, bool tr, bool bl, bool br, int img)
{
	const unsigned int imgCol = GetColor(100, 150, 200);
	const bool want[4] = { tl, tr, bl, br };
	const int px[4] = { 50, 70, 50, 70 }, py[4] = { 50, 50, 70, 70 };
	const char* pos[4] = { "TL", "TR", "BL", "BR" };
	for (int f = 0; f < 2; f++)
	{
		ShapeBegin();
		const int ret = f ? DrawCircleGaugeF(60.0f, 60.0f, percent, img, start, 5.0, revX, revY) : DrawCircleGauge(60, 60, percent, img, start, 5.0, revX, revY);
		char name[128];
		snprintf(name, sizeof(name), "gauge%s %s: return", f ? "F" : "", label);
		CheckInt(name, ret, 0);
		for (int i = 0; i < 4; i++)
		{
			snprintf(name, sizeof(name), "gauge%s %s: %s", f ? "F" : "", label, pos[i]);
			CheckPixel(name, px[i], py[i], want[i] ? imgCol : ShpBlack);
		}
	}
}

static void CheckShapeGauge(int img)
{
	const unsigned int imgCol = GetColor(100, 150, 200);
	// 0% が真上、時計回り。25% で右上だけ、50% で右半分、75% で左上以外、100% で全部
	GaugeCase("25%", 25, 0, FALSE, FALSE, false, true, false, false, img);
	GaugeCase("50%", 50, 0, FALSE, FALSE, false, true, false, true, img);
	GaugeCase("75%", 75, 0, FALSE, FALSE, false, true, true, true, img);
	GaugeCase("100%", 100, 0, FALSE, FALSE, true, true, true, true, img);
	GaugeCase("50..75%", 75, 50, FALSE, FALSE, false, false, true, false, img);
	GaugeCase("0..25% reverse X", 25, 0, TRUE, FALSE, true, false, false, false, img);
	GaugeCase("0..25% reverse Y", 25, 0, FALSE, TRUE, false, false, false, true, img);
	GaugeCase("0..25% reverse XY", 25, 0, TRUE, TRUE, false, false, true, false, img);
	GaugeCase("start > percent: nothing", 30, 60, FALSE, FALSE, false, false, false, false, img);
	GaugeCase("start == percent: nothing", 30, 30, FALSE, FALSE, false, false, false, false, img);
	GaugeCase("150% from 0: whole circle", 150, 0, FALSE, FALSE, true, true, true, true, img);

	// 無効なハンドル
	CheckInt("gauge: invalid handle returns -1", DrawCircleGauge(60, 60, 50, -1, 0, 1.0, FALSE, FALSE), -1);
	CheckInt("gaugeF: invalid handle returns -1", DrawCircleGaugeF(60.0f, 60.0f, 50, -1, 0, 1.0, FALSE, FALSE), -1);

	// 描画範囲：描く間だけ絞り、終わったら元に戻る( 描画先全体のとき )
	ShapeBegin();
	DrawCircleGauge(60, 60, 100, img, 0, 5.0, FALSE, FALSE);
	DrawFillBox(0, 0, 6, 6, ShpRed);
	CheckPixel("gauge: draw area restored after drawing (2,2)", 2, 2, ShpRed);
	DrawCircleGaugeF(60.0f, 60.0f, 100, img, 0, 5.0, FALSE, FALSE);
	DrawFillBox(100, 100, 106, 106, ShpRed);
	CheckPixel("gaugeF: draw area restored after drawing (102,102)", 102, 102, ShpRed);

	// 元の描画範囲があるとき：その範囲の中だけに描いて、描いたあとも元の範囲に戻る
	ShapeBegin();
	SetDrawArea(55, 55, 75, 75);
	DrawCircleGauge(60, 60, 100, img, 0, 5.0, FALSE, FALSE);
	CheckPixel("gauge in area: inside area (70,70)", 70, 70, imgCol);
	CheckPixel("gauge in area: outside area (50,60)", 50, 60, ShpBlack);
	DrawFillBox(0, 0, 200, 200, ShpRed);
	CheckPixel("gauge in area: area kept after drawing, inside (60,60)", 60, 60, ShpRed);
	CheckPixel("gauge in area: area kept after drawing, outside (50,60)", 50, 60, ShpBlack);
	ShapeResetArea();
}

static void CheckShapes(int img)
{
	CheckShapePrimitive();
	CheckShapeImage(img);
	CheckShapePolygon();
	CheckShapePolygonImage(img);
	CheckShapeGauge(img);
	ShapeBegin();
}

// 値を得る関数の確認( 変えた設定は、終わりに戻す )
// 画像描画の続き( float 版、Fast、Rect )の確認。q：8x8 の画像で、左上が赤、右上が緑、左下が青、右下が黄
//   四角形 ( x, y, w, h ) の 4 つの角の近く( 縦横 1/4 の位置 )の色を、確認する
static void QuadCheck(const char* label, int x, int y, int w, int h, unsigned int tl, unsigned int tr, unsigned int bl, unsigned int br)
{
	char name[200];
	std::snprintf(name, sizeof(name), "drawv %s: TL", label); CheckPixel(name, x + w / 4, y + h / 4, tl);
	std::snprintf(name, sizeof(name), "drawv %s: TR", label); CheckPixel(name, x + w * 3 / 4, y + h / 4, tr);
	std::snprintf(name, sizeof(name), "drawv %s: BL", label); CheckPixel(name, x + w / 4, y + h * 3 / 4, bl);
	std::snprintf(name, sizeof(name), "drawv %s: BR", label); CheckPixel(name, x + w * 3 / 4, y + h * 3 / 4, br);
}

static void CheckDrawVariants(int q)
{
	const unsigned int R = 0xFF0000, G = 0x00FF00, B = 0x0000FF, Y = 0xFFFF00, K = 0x000000;
	const double PI2 = 3.14159265358979323846 / 2.0; // 90 度( 時計回り )
	ShapeBegin();

	// ---- 拡大、反転( float 版 )
	CheckInt("drawv ExtendGraphF", DrawExtendGraphF(10.0f, 10.0f, 26.0f, 26.0f, q, TRUE), 0);
	QuadCheck("ExtendGraphF", 10, 10, 16, 16, R, G, B, Y);
	CheckInt("drawv ExtendGraphF( reversed X )", DrawExtendGraphF(58.0f, 10.0f, 42.0f, 26.0f, q, TRUE), 0);
	QuadCheck("ExtendGraphF( reversed X )", 42, 10, 16, 16, G, R, Y, B);
	CheckInt("drawv ExtendGraphF( same x )", DrawExtendGraphF(70.0f, 10.0f, 70.4f, 26.0f, q, TRUE), -1);
	CheckPixel("drawv ExtendGraphF( same x ): not drawn", 70, 18, K);
	CheckInt("drawv ExtendGraph( same y )", DrawExtendGraph(80, 20, 90, 20, q, TRUE), -1);
	CheckInt("drawv ExtendGraph( bad handle )", DrawExtendGraph(80, 10, 90, 20, -1, TRUE), -1);
	CheckInt("drawv TurnGraphF", DrawTurnGraphF(100.0f, 10.0f, q, TRUE), 0);
	QuadCheck("TurnGraphF", 100, 10, 8, 8, G, R, Y, B);
	CheckInt("drawv ReverseGraphF( X, Y )", DrawReverseGraphF(120.0f, 10.0f, q, TRUE, TRUE, TRUE), 0);
	QuadCheck("ReverseGraphF( X, Y )", 120, 10, 8, 8, Y, B, G, R);
	CheckInt("drawv ReverseGraphF( Y )", DrawReverseGraphF(140.0f, 10.0f, q, TRUE, FALSE, TRUE), 0);
	QuadCheck("ReverseGraphF( Y )", 140, 10, 8, 8, B, Y, R, G);
	CheckInt("drawv TurnGraphF( bad handle )", DrawTurnGraphF(0.0f, 0.0f, -1, TRUE), -1);

	// ---- 回転( 通常版の float 版 )
	CheckInt("drawv RotaGraphF( x2 )", DrawRotaGraphF(30.0f, 50.0f, 2.0, 0.0, q, TRUE), 0);
	QuadCheck("RotaGraphF( x2 )", 22, 42, 16, 16, R, G, B, Y);
	CheckInt("drawv RotaGraphF( 90 deg )", DrawRotaGraphF(60.0f, 50.0f, 1.0, PI2, q, TRUE), 0);
	QuadCheck("RotaGraphF( 90 deg )", 56, 46, 8, 8, B, R, Y, G);
	CheckInt("drawv RotaGraphF( ExRate 0 )", DrawRotaGraphF(80.0f, 50.0f, 0.0, 0.0, q, TRUE), -1);
	CheckInt("drawv RotaGraph( ExRate 0 )", DrawRotaGraph(80, 50, 0.0, 1.0, q, TRUE), -1);
	CheckInt("drawv RotaGraph2F( 90 deg, center 0, 0 )", DrawRotaGraph2F(110.0f, 46.0f, 0.0f, 0.0f, 1.0, PI2, q, TRUE), 0);
	QuadCheck("RotaGraph2F( 90 deg, center 0, 0 )", 102, 46, 8, 8, B, R, Y, G);
	CheckInt("drawv RotaGraph2F( angle 0, ex 1 )", DrawRotaGraph2F(130.0f, 50.0f, 2.0f, 3.0f, 1.0, 0.0, q, TRUE), 0);
	QuadCheck("RotaGraph2F( angle 0, ex 1 )", 128, 47, 8, 8, R, G, B, Y);
	CheckInt("drawv RotaGraph3F( angle 0, ex 2 x 1 )", DrawRotaGraph3F(150.0f, 46.0f, 0.0f, 0.0f, 2.0, 1.0, 0.0, q, TRUE), 0);
	QuadCheck("RotaGraph3F( angle 0, ex 2 x 1 )", 150, 46, 16, 8, R, G, B, Y);
	CheckInt("drawv RotaGraph3F( angle 0, reverse X )", DrawRotaGraph3F(180.0f, 46.0f, 0.0f, 0.0f, 2.0, 1.0, 0.0, q, TRUE, TRUE, FALSE), 0);
	QuadCheck("RotaGraph3F( angle 0, reverse X )", 180, 46, 16, 8, G, R, Y, B);
	CheckInt("drawv RotaGraph3F( angle 0, width under 1 px )", DrawRotaGraph3F(200.0f, 46.0f, 0.0f, 0.0f, 0.1, 1.0, 0.0, q, TRUE), -1);
	CheckInt("drawv RotaGraph3F( angle, ex 0 )", DrawRotaGraph3F(210.0f, 46.0f, 0.0f, 0.0f, 0.0, 0.0, 1.0, q, TRUE), 0);
	CheckInt("drawv RotaGraph3( angle 0, ex 0 )", DrawRotaGraph3(210, 46, 0, 0, 0.0, 0.0, 0.0, q, TRUE), -1);
	CheckInt("drawv RotaGraph2( angle 0, ex 0 )", DrawRotaGraph2(210, 46, 0, 0, 0.0, 0.0, q, TRUE), -1);

	// ---- 回転( 高速版 )
	CheckInt("drawv RotaGraphFast( 90 deg )", DrawRotaGraphFast(240, 50, 1.0f, (float)PI2, q, TRUE), 0);
	QuadCheck("RotaGraphFast( 90 deg )", 236, 46, 8, 8, B, R, Y, G);
	CheckInt("drawv RotaGraphFastF( 90 deg )", DrawRotaGraphFastF(260.0f, 50.0f, 1.0f, (float)PI2, q, TRUE), 0);
	QuadCheck("RotaGraphFastF( 90 deg )", 256, 46, 8, 8, B, R, Y, G);
	CheckInt("drawv RotaGraphFast2( 90 deg, center 0, 0 )", DrawRotaGraphFast2(280, 46, 0, 0, 1.0f, (float)PI2, q, TRUE), 0);
	QuadCheck("RotaGraphFast2( 90 deg, center 0, 0 )", 272, 46, 8, 8, B, R, Y, G);
	CheckInt("drawv RotaGraphFast2F( angle 0, ex 1 )", DrawRotaGraphFast2F(300.0f, 50.0f, 2.0f, 3.0f, 1.0f, 0.0f, q, TRUE), 0);
	QuadCheck("RotaGraphFast2F( angle 0, ex 1 )", 298, 47, 8, 8, R, G, B, Y);
	CheckInt("drawv RotaGraphFast3( angle 0, ex 2 x 1 )", DrawRotaGraphFast3(10, 76, 0, 0, 2.0f, 1.0f, 0.0f, q, TRUE), 0);
	QuadCheck("RotaGraphFast3( angle 0, ex 2 x 1 )", 10, 76, 16, 8, R, G, B, Y);
	CheckInt("drawv RotaGraphFast3F( 90 deg, ex 2 x 1 )", DrawRotaGraphFast3F(50.0f, 80.0f, 4.0f, 4.0f, 2.0f, 1.0f, (float)PI2, q, TRUE), 0);
	QuadCheck("RotaGraphFast3F( 90 deg, ex 2 x 1 )", 46, 72, 8, 16, B, R, Y, G);
	CheckInt("drawv RotaGraphFastF( ExRate 0 )", DrawRotaGraphFastF(80.0f, 80.0f, 0.0f, 0.0f, q, TRUE), -1);
	CheckInt("drawv RotaGraphFast( bad handle )", DrawRotaGraphFast(80, 80, 1.0f, 0.0f, -1, TRUE), -1);

	// ---- 矩形指定：回転( 切り取った画像を、回す )
	CheckInt("drawv RectRotaGraphF( right half, x2 )", DrawRectRotaGraphF(30.0f, 120.0f, 4, 0, 4, 8, 2.0, 0.0, q, TRUE), 0);
	QuadCheck("RectRotaGraphF( right half, x2 )", 26, 112, 8, 16, G, G, Y, Y);
	CheckInt("drawv RectRotaGraph( bottom half )", DrawRectRotaGraph(60, 120, 0, 4, 8, 4, 1.0, 0.0, q, TRUE), 0);
	QuadCheck("RectRotaGraph( bottom half )", 56, 118, 8, 4, B, Y, B, Y);
	CheckInt("drawv RectRotaGraph( clamped to image )", DrawRectRotaGraph(90, 120, 4, 0, 99, 99, 1.0, 0.0, q, TRUE), 0);
	QuadCheck("RectRotaGraph( clamped to image )", 88, 116, 4, 8, G, G, Y, Y);
	CheckPixel("drawv RectRotaGraph( clamped to image ): left of it", 86, 120, K);
	CheckPixel("drawv RectRotaGraph( clamped to image ): right of it", 94, 120, K);
	CheckInt("drawv RectRotaGraph( outside the image )", DrawRectRotaGraph(120, 120, 30, 0, 4, 4, 1.0, 0.0, q, TRUE), 0);
	CheckPixel("drawv RectRotaGraph( outside the image ): not drawn", 120, 120, K);
	CheckInt("drawv RectRotaGraph( bad handle )", DrawRectRotaGraph(120, 120, 0, 0, 4, 4, 1.0, 0.0, -1, TRUE), 0);
	CheckInt("drawv RectRotaGraph( size 0 )", DrawRectRotaGraph(120, 120, 0, 0, 0, 4, 1.0, 0.0, q, TRUE), -1);
	CheckInt("drawv RectRotaGraph( ExtRate 0 )", DrawRectRotaGraph(120, 120, 0, 0, 4, 4, 0.0, 0.0, q, TRUE), 0);
	CheckPixel("drawv RectRotaGraph( ExtRate 0 ): not drawn", 120, 120, K);
	CheckInt("drawv RectRotaGraph2( top left, center 0, 0 )", DrawRectRotaGraph2(150, 120, 0, 0, 4, 4, 0, 0, 1.0, 0.0, q, TRUE), 0);
	QuadCheck("RectRotaGraph2( top left, center 0, 0 )", 150, 120, 4, 4, R, R, R, R);
	CheckPixel("drawv RectRotaGraph2( top left ): right of it", 155, 122, K);
	CheckInt("drawv RectRotaGraph3F( bottom right, ex 2 x 1 )", DrawRectRotaGraph3F(170.0f, 120.0f, 4, 4, 4, 4, 0.0f, 0.0f, 2.0, 1.0, 0.0, q, TRUE), 0);
	QuadCheck("RectRotaGraph3F( bottom right, ex 2 x 1 )", 170, 120, 8, 4, Y, Y, Y, Y);
	CheckPixel("drawv RectRotaGraph3F( bottom right ): right of it", 179, 122, K);
	CheckInt("drawv RectRotaGraph2F( top right, 90 deg )", DrawRectRotaGraph2F(200.0f, 120.0f, 4, 0, 4, 4, 2.0f, 2.0f, 1.0, PI2, q, TRUE), 0);
	QuadCheck("RectRotaGraph2F( top right, 90 deg )", 198, 118, 4, 4, G, G, G, G);
	CheckInt("drawv RectRotaGraphFast( bottom left )", DrawRectRotaGraphFast(230, 120, 0, 4, 4, 4, 1.0f, 0.0f, q, TRUE), 0);
	QuadCheck("RectRotaGraphFast( bottom left )", 228, 118, 4, 4, B, B, B, B);
	CheckInt("drawv RectRotaGraphFastF( top left, x2 )", DrawRectRotaGraphFastF(250.0f, 120.0f, 0, 0, 4, 4, 2.0f, 0.0f, q, TRUE), 0);
	QuadCheck("RectRotaGraphFastF( top left, x2 )", 246, 116, 8, 8, R, R, R, R);
	CheckInt("drawv RectRotaGraphFast2( 4 colors, 90 deg )", DrawRectRotaGraphFast2(280, 120, 0, 0, 8, 8, 4, 4, 1.0f, (float)PI2, q, TRUE), 0);
	QuadCheck("RectRotaGraphFast2( 4 colors, 90 deg )", 276, 116, 8, 8, B, R, Y, G);
	CheckInt("drawv RectRotaGraphFast2F( 4 colors, 90 deg )", DrawRectRotaGraphFast2F(300.0f, 120.0f, 0, 0, 8, 8, 4.0f, 4.0f, 1.0f, (float)PI2, q, TRUE), 0);
	QuadCheck("RectRotaGraphFast2F( 4 colors, 90 deg )", 296, 116, 8, 8, B, R, Y, G);
	CheckInt("drawv RectRotaGraphFast3( top left, ex 2 x 1 )", DrawRectRotaGraphFast3(10, 150, 0, 0, 4, 4, 0, 0, 2.0f, 1.0f, 0.0f, q, TRUE), 0);
	QuadCheck("RectRotaGraphFast3( top left, ex 2 x 1 )", 10, 150, 8, 4, R, R, R, R);
	CheckInt("drawv RectRotaGraphFast3F( top left, ex 2 x 1 )", DrawRectRotaGraphFast3F(40.0f, 150.0f, 0, 0, 4, 4, 0.0f, 0.0f, 2.0f, 1.0f, 0.0f, q, TRUE), 0);
	QuadCheck("RectRotaGraphFast3F( top left, ex 2 x 1 )", 40, 150, 8, 4, R, R, R, R);
	CheckInt("drawv RectRotaGraph3( bottom right, ex 1 x 2 )", DrawRectRotaGraph3(70, 150, 4, 4, 4, 4, 0, 0, 1.0, 2.0, 0.0, q, TRUE), 0);
	QuadCheck("RectRotaGraph3( bottom right, ex 1 x 2 )", 70, 150, 4, 8, Y, Y, Y, Y);
	CheckInt("drawv RectRotaGraphFast2F( size 0 )", DrawRectRotaGraphFast2F(0.0f, 0.0f, 0, 0, 4, 0, 0.0f, 0.0f, 1.0f, 0.0f, q, TRUE), -1);

	// ---- 矩形指定：拡大
	CheckInt("drawv RectExtendGraphF( clamped, whole )", DrawRectExtendGraphF(100.0f, 150.0f, 116.0f, 166.0f, 0, 0, 99, 99, q, TRUE), 0);
	QuadCheck("RectExtendGraphF( clamped, whole )", 100, 150, 16, 16, R, G, B, Y);
	CheckInt("drawv RectExtendGraphF( clamped to bottom right )", DrawRectExtendGraphF(130.0f, 150.0f, 146.0f, 166.0f, 4, 4, 99, 99, q, TRUE), 0);
	QuadCheck("RectExtendGraphF( clamped to bottom right )", 130, 150, 16, 16, Y, Y, Y, Y);
	CheckInt("drawv RectExtendGraphF( outside the image )", DrawRectExtendGraphF(160.0f, 150.0f, 176.0f, 166.0f, 30, 0, 4, 4, q, TRUE), 0);
	CheckPixel("drawv RectExtendGraphF( outside the image ): not drawn", 168, 158, K);
	CheckInt("drawv RectExtendGraphF( size 0 )", DrawRectExtendGraphF(160.0f, 150.0f, 176.0f, 166.0f, 0, 0, 0, 4, q, TRUE), -1);
	CheckInt("drawv RectExtendGraphF2( top left, 3 x 3 )", DrawRectExtendGraphF2(190.0f, 150.0f, 206.0f, 166.0f, 0.0f, 0.0f, 3.0f, 3.0f, q, TRUE), 0);
	QuadCheck("RectExtendGraphF2( top left, 3 x 3 )", 190, 150, 16, 16, R, R, R, R);
	CheckInt("drawv RectExtendGraphF2( bad handle )", DrawRectExtendGraphF2(0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, -1, TRUE), -1);
	CheckInt("drawv RectExtendGraph( whole )", DrawRectExtendGraph(220, 150, 236, 166, 0, 0, 8, 8, q, TRUE), 0);
	QuadCheck("RectExtendGraph( whole )", 220, 150, 16, 16, R, G, B, Y);
	CheckInt("drawv RectExtendGraph( right half )", DrawRectExtendGraph(250, 150, 266, 166, 4, 0, 4, 8, q, TRUE), 0);
	QuadCheck("RectExtendGraph( right half )", 250, 150, 16, 16, G, G, Y, Y);
	CheckInt("drawv RectExtendGraph( reversed X )", DrawRectExtendGraph(296, 150, 280, 166, 0, 0, 8, 8, q, TRUE), 0);
	QuadCheck("RectExtendGraph( reversed X )", 280, 150, 16, 16, G, R, Y, B);
	// 画像からはみ出す指定は、切り詰めない：( 4, 4 )から 8 x 8 のうち、画像にあるのは右下の 4 x 4 だけ( 転送先の左上の 8 x 8 に出る )
	CheckInt("drawv RectExtendGraph( beyond the image )", DrawRectExtendGraph(10, 180, 26, 196, 4, 4, 8, 8, q, TRUE), 0);
	CheckPixel("drawv RectExtendGraph( beyond the image ): top left", 14, 184, Y);
	CheckPixel("drawv RectExtendGraph( beyond the image ): top right", 22, 184, K);
	CheckPixel("drawv RectExtendGraph( beyond the image ): bottom left", 14, 192, K);
	CheckInt("drawv RectExtendGraph( size 0 )", DrawRectExtendGraph(0, 0, 10, 10, 0, 0, 4, 0, q, TRUE), -1);
	CheckInt("drawv RectExtendGraph( bad handle )", DrawRectExtendGraph(0, 0, 10, 10, 0, 0, 4, 4, -1, TRUE), -1);
	// 描画範囲は、元に戻る
	DrawFillBox(0, 100, 4, 104, 0xFF0000);
	CheckPixel("drawv RectExtendGraph: draw area restored", 2, 102, R);

	// ---- 矩形指定：等倍( 画像内の範囲も float )
	CheckInt("drawv RectGraphF2( right half )", DrawRectGraphF2(40.0f, 180.0f, 4.0f, 0.0f, 4.0f, 8.0f, q, TRUE), 0);
	QuadCheck("RectGraphF2( right half )", 40, 180, 4, 8, G, G, Y, Y);
	CheckPixel("drawv RectGraphF2( right half ): right of it", 45, 184, K);
	CheckInt("drawv RectGraphF2( reverse X, Y )", DrawRectGraphF2(60.0f, 180.0f, 0.0f, 0.0f, 8.0f, 8.0f, q, TRUE, TRUE, TRUE), 0);
	QuadCheck("RectGraphF2( reverse X, Y )", 60, 180, 8, 8, Y, B, G, R);
	CheckInt("drawv RectGraphF2( bad handle )", DrawRectGraphF2(0.0f, 0.0f, 0.0f, 0.0f, 4.0f, 4.0f, -1, TRUE), -1);
}

static void CheckGetters()
{
	int a = 0, b = 0, c = 0, d = 0;
	int oldMode, oldParam, oldR, oldG, oldB, bgR, bgG, bgB, bgA, trR, trG, trB;
	const int oldDrawMode = GetDrawMode();
	GetDrawBlendMode(&oldMode, &oldParam);
	GetDrawBright(&oldR, &oldG, &oldB);
	GetBackgroundColor(&bgR, &bgG, &bgB, &bgA);
	GetTransColor(&trR, &trG, &trB);

	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 300);
	GetDrawBlendMode(&a, &b);
	CheckInt("get blend mode", a, DX_BLENDMODE_ALPHA);
	CheckInt("get blend param (clamp)", b, 255);

	SetDrawBright(10, -5, 999);
	GetDrawBright(&a, &b, &c);
	CheckInt("get bright r", a, 10);
	CheckInt("get bright g (clamp)", b, 0);
	CheckInt("get bright b (clamp)", c, 255);

	SetDrawMode(DX_DRAWMODE_BILINEAR);
	CheckInt("get draw mode", GetDrawMode(), DX_DRAWMODE_BILINEAR);

	SetBackgroundColor(1, 2, 3, 4);
	GetBackgroundColor(&a, &b, &c, &d);
	CheckInt("get background r", a, 1);
	CheckInt("get background g", b, 2);
	CheckInt("get background b", c, 3);
	CheckInt("get background a", d, 4);

	SetTransColor(11, 22, 0x133);
	GetTransColor(&a, &b, &c);
	CheckInt("get trans r", a, 11);
	CheckInt("get trans g", b, 22);
	CheckInt("get trans b (low 8 bits)", c, 0x33);
	CheckInt("get with null", GetTransColor(nullptr, nullptr, nullptr), 0);

	const int num = GetGraphNum();
	const int graph = MakeGraph(5, 7);
	CheckInt("graph num after make", GetGraphNum(), num + 1);
	float w = 0.0f, h = 0.0f;
	CheckInt("graph size f", GetGraphSizeF(graph, &w, &h), 0);
	CheckInt("graph size f w", static_cast<int>(w), 5);
	CheckInt("graph size f h", static_cast<int>(h), 7);
	DeleteGraph(graph);
	CheckInt("graph num after delete", GetGraphNum(), num);
	CheckInt("graph size f deleted", GetGraphSizeF(graph, &w, &h), -1);

	SetDrawBlendMode(oldMode, oldParam);
	SetDrawBright(oldR, oldG, oldB);
	SetDrawMode(oldDrawMode);
	SetBackgroundColor(bgR, bgG, bgB, bgA);
	SetTransColor(trR, trG, trB);
}

// 読み込みの確認( 4x2 の画像。列の色は、左から A B C D )
static void CheckLoad()
{
	const unsigned int col[4] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00 };
	unsigned char px[4 * 2 * 4];
	for (int y = 0; y < 2; y++)
	{
		for (int x = 0; x < 4; x++)
		{
			unsigned char* p = px + (y * 4 + x) * 4;
			p[0] = (col[x] >> 16) & 0xff; p[1] = (col[x] >> 8) & 0xff; p[2] = col[x] & 0xff; p[3] = 255;
		}
	}
	const char* path = "main100_tmp_load.png";
	if (!WriteTestPng(path, 4, 2, 4, px)) { CheckInt("load: write png", 0, 1); return; }
	const size_t len = std::strlen(path);

	ShapeBegin();
	const int normal = LoadGraphWithStrLen(path, len);
	const int rev = LoadReverseGraph(path);
	const int rev2 = LoadBmpToGraphWithStrLen(path, len, TRUE, TRUE);
	DrawGraph(10, 10, normal, FALSE);
	DrawGraph(20, 10, rev, FALSE);
	DrawGraph(30, 10, rev2, FALSE);
	CheckPixel("load: normal x0 = A", 10, 10, col[0]);
	CheckPixel("load: normal x3 = D", 13, 10, col[3]);
	CheckPixel("load: reverse x0 = D", 20, 10, col[3]);
	CheckPixel("load: reverse x1 = C", 21, 10, col[2]);
	CheckPixel("load: reverse x3 = A", 23, 11, col[0]);
	CheckPixel("load: bmp reverse x0 = D", 30, 10, col[3]);

	int div[2] = { -1, -1 };
	CheckInt("load: reverse div", LoadReverseDivGraph(path, 2, 2, 1, 2, 2, div), 0);
	DrawGraph(40, 10, div[0], FALSE);
	DrawGraph(50, 10, div[1], FALSE);
	CheckPixel("load: reverse div0 x0 = B", 40, 10, col[1]);
	CheckPixel("load: reverse div0 x1 = A", 41, 10, col[0]);
	CheckPixel("load: reverse div1 x0 = D", 50, 10, col[3]);
	CheckPixel("load: reverse div1 x1 = C", 51, 10, col[2]);

	int ng[2] = { 0, 0 };
	CheckInt("load: div too large", LoadDivBmpToGraph(path, 2, 2, 1, 3, 2, ng, TRUE, FALSE), -1);
	CheckInt("load: null name", LoadGraphWithStrLen(nullptr, 0), -1);

	DeleteGraph(normal);
	DeleteGraph(rev);
	DeleteGraph(rev2);
	DeleteGraph(div[0]);
	DeleteGraph(div[1]);
	std::remove(path);
}

// 画面の保存の確認( 保存して、読み直す )
static void CheckSaveFile(const char* label, const char* path, unsigned int expected)
{
	const int g = LoadGraph(path);
	DrawGraph(100, 100, g, FALSE);
	CheckPixel(label, 101, 101, expected);
	DeleteGraph(g);
	std::remove(path);
}

// PNG の色の種類( 2：RGB、6：RGBA )
static int PngColorType(const char* path)
{
	unsigned char head[26] = {};
	std::ifstream file(path, std::ios::binary);
	file.read(reinterpret_cast<char*>(head), sizeof(head));
	return file ? head[25] : -1;
}

static void CheckSave(int img)
{
	const char* png = "main100_tmp_save.png";
	const char* jpg = "main100_tmp_save.jpg";
	const int scr = GetDrawScreen();

	ShapeBegin();
	DrawFillBox(10, 10, 18, 18, ShpRed);
	CheckInt("save: png with strlen", SaveDrawScreenToPNGWithStrLen(10, 10, 18, 18, png, std::strlen(png)), 0);
	CheckInt("save: png is RGB", PngColorType(png), 2);
	CheckSaveFile("save: png pixel", png, ShpRed);

	CheckInt("save: jpeg", SaveDrawScreenToJPEG(10, 10, 18, 18, jpg, 100), 0);
	const int j = LoadGraph(jpg);
	DrawGraph(120, 100, j, FALSE);
	CheckInt("save: jpeg pixel near red", ColorNear(PixelAt(121, 101), ShpRed, 4), 1);
	DeleteGraph(j);
	std::remove(jpg);

	// 描画先でない画面( img：色 100,150,200 )を保存する
	CheckInt("save: valid graph", SaveDrawValidGraphToPNG(img, 0, 0, 8, 8, png), 0);
	CheckSaveFile("save: valid graph pixel", png, 0x6496C8);
	CheckInt("save: valid graph (current screen)", SaveDrawValidGraph(scr, 10, 10, 18, 18, png, DX_IMAGESAVETYPE_PNG), 0);
	CheckSaveFile("save: current screen pixel", png, ShpRed);

	// αを持つ画面は、PNG にαも保存する
	const int alphaScreen = MakeScreen(8, 8, TRUE);
	CheckInt("save: alpha screen", SaveDrawValidGraphToPNG(alphaScreen, 0, 0, 8, 8, png), 0);
	CheckInt("save: png is RGBA", PngColorType(png), 6);
	std::remove(png);
	DeleteGraph(alphaScreen);

	// 保存のあとも、描画が続けられる
	DrawFillBox(40, 40, 50, 50, ShpGreen);
	CheckPixel("save: draw after save", 45, 45, ShpGreen);

	const char* bmp = "main100_tmp_save.bmp";
	const char* dds = "main100_tmp_save.dds";
	CheckInt("save: bmp (default type)", SaveDrawScreen(10, 10, 18, 18, bmp), 0);
	CheckSaveFile("save: bmp pixel", bmp, ShpRed);
	CheckInt("save: dds", SaveDrawScreenToDDS(10, 10, 18, 18, dds), 0);
	unsigned char head[132] = {};
	std::ifstream file(dds, std::ios::binary);
	file.read(reinterpret_cast<char*>(head), sizeof(head));
	CheckInt("save: dds magic", head[0] == 'D' && head[1] == 'D' && head[2] == 'S', 1);
	CheckInt("save: dds first pixel (BGRA)", head[128] == 0 && head[129] == 0 && head[130] == 255 && head[131] == 255, 1);
	file.close();
	std::remove(dds);
	CheckInt("save: empty rect", SaveDrawScreenToPNG(10, 10, 10, 18, png), -1);
	CheckInt("save: out of screen", SaveDrawScreenToPNG(0, 0, 321, 10, png), -1);
	CheckInt("save: bad handle", SaveDrawValidGraphToPNG(-1, 0, 0, 8, 8, png), -1);
}

// 作成設定の取得と、FillGraph の確認
static void CheckFill()
{
	int samples = -1, quality = -1;
	SetCreateDrawValidGraphMultiSample(20, 1);
	GetCreateDrawValidGraphMultiSample(&samples, &quality);
	CheckInt("get ms samples (clamp)", samples, 16);
	CheckInt("get ms quality", quality, 1);
	SetCreateDrawValidGraphMultiSample(0, 0);
	SetCreateGraphColorBitDepth(16);
	CheckInt("get color bit depth", GetCreateGraphColorBitDepth(), 16);
	SetCreateGraphColorBitDepth(0);
	SetDrawValidFloatTypeGraphCreateFlag(TRUE);
	CheckInt("get float type flag", GetDrawValidFloatTypeGraphCreateFlag(), TRUE);
	SetDrawValidFloatTypeGraphCreateFlag(FALSE);
	SetCreateDrawValidGraphChannelNum(2);
	CheckInt("get channel num", GetCreateDrawValidGraphChannelNum(), 2);
	SetCreateDrawValidGraphChannelNum(0);

	ShapeBegin();
	const int tex = MakeGraph(8, 8);
	CheckInt("fill: graph", FillGraph(tex, 10, 20, 300), 0);
	CheckInt("fill: rect", FillRectGraph(tex, 0, 0, 2, 2, 0, 255, 0), 0);
	const int part = DerivationGraph(4, 4, 4, 4, tex);
	CheckInt("fill: derived", FillGraph(part, 255, 0, 0), 0);
	DrawGraph(10, 10, tex, FALSE);
	CheckPixel("fill: base color (clamp)", 13, 13, 0x0A14FF);
	CheckPixel("fill: rect color", 11, 11, ShpGreen);
	CheckPixel("fill: derived area", 14, 14, ShpRed);
	CheckPixel("fill: beside derived", 13, 14, 0x0A14FF);
	CheckInt("fill: out of range", FillRectGraph(tex, 6, 0, 3, 1, 0, 0, 0), -1);

	const int screen = MakeScreen(8, 8, FALSE);
	CheckInt("fill: screen", FillGraph(screen, 0, 0, 255), 0);
	SetDrawBright(128, 255, 255);
	CheckInt("fill: screen rect", FillRectGraph(screen, 0, 0, 2, 2, 200, 0, 0), 0);
	SetDrawBright(255, 255, 255);
	DrawGraph(30, 10, screen, FALSE);
	CheckPixel("fill: screen color", 35, 15, ShpBlue);
	CheckPixel("fill: screen rect with bright", 30, 10, 0x640000);

	DeleteGraph(part);
	DeleteGraph(tex);
	DeleteGraph(screen);
}

// 画面と設定の関数( SetEmulation320x240、GetColorBitDepth、SetWaitVSyncFlag )
static void CheckSystemSetting()
{
	SetDrawScreen(DX_SCREEN_BACK);
	ClearDrawScreen();
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

	// 初期化のあとは、-1( 本家と同じ )
	CheckInt("sys SetEmulation320x240( after init ): return", SetEmulation320x240(TRUE), -1);
	// SetGraphMode( 1280, 720, 32 ) で指定した値
	CheckInt("sys GetColorBitDepth: return", GetColorBitDepth(), 32);

	// 垂直同期：待たないほうが、ScreenFlip が速い( 表示の方式によっては、差が出ない )
	const int flipNum = 20;
	CheckInt("sys SetWaitVSyncFlag( FALSE ): return", SetWaitVSyncFlag(FALSE), 0);
	std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < flipNum; i++) { ClearDrawScreen(); ScreenFlip(); }
	const double msOff = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	CheckInt("sys SetWaitVSyncFlag( TRUE ): return", SetWaitVSyncFlag(TRUE), 0);
	t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < flipNum; i++) { ClearDrawScreen(); ScreenFlip(); }
	const double msOn = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	printf("blend: sys vsync: %d flips: off = %.1f ms, on = %.1f ms\n", flipNum, msOff, msOn);
	CheckInt("sys vsync: off is faster than on", msOff < msOn ? 1 : 0, 1);
}

int main()
{
	SetGraphMode(1280, 720, 32);
	ChangeWindowMode(TRUE);  // 確認用はウインドウで実行する
	SetAlwaysRunFlag(TRUE);  // コンソールを選んでも止まらないようにする
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}

	char prevKeys[256];
	char nowKeys[256];
	std::memset(prevKeys, 0, sizeof(prevKeys));
	int frame = 0;
	int maskDrawFrame = -1; // マスクの描画の確認を走らせるフレーム
	while (ProcessMessage() == 0)
	{
		GetHitKeyStateAll(nowKeys);
		if (nowKeys[KEY_INPUT_ESCAPE]) break;
		const bool run = frame == 2 || (nowKeys[KEY_INPUT_W] && !prevKeys[KEY_INPUT_W]);
		std::memcpy(prevKeys, nowKeys, sizeof(prevKeys));

		ClearDrawScreen();
		if (frame == maskDrawFrame)
		{
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
			SetDrawBright(255, 255, 255);
			CheckMaskDraw();
			printf("blend: NG count = %d (expected 0)\n", g_NgCount);
			printf("===== COMPLETE (main100) =====\n");
		}
		if (run)
		{
			g_NgCount = 0;
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
			SetDrawBright(255, 255, 255);

			// 透明な画素を持つ画像( ToZBuffer のアルファテストの確認に使う。ClearDrawScreen は、アルファを不透明にクリアするので、PNG で作る )
			const int imgA = LoadAlphaTestImage();

			// 画像に使う元( 8x8、不透明、色は 100, 150, 200 )。描く前に作っておく( 確認の途中で描画先を切り替えない )
			const int img = MakeScreen(8, 8, FALSE);
			SetDrawScreen(img);
			ClearDrawScreen(); // MakeScreen の画面は、ClearDrawScreen で描画用の状態になる。次の ClearDrawScreen( scr )で、ここまでの描画が img に出る
			DrawBox(0, 0, 8, 8, GetColor(100, 150, 200), TRUE);

			// 4 色の画像( 左上が赤、右上が緑、左下が青、右下が黄。向きや、切り出しの確認に使う )。これも、描画先の切り替えの前に作る
			const int imgQ = MakeScreen(8, 8, FALSE);
			SetDrawScreen(imgQ);
			ClearDrawScreen();
			DrawBox(0, 0, 4, 4, 0xFF0000, TRUE);
			DrawBox(4, 0, 8, 4, 0x00FF00, TRUE);
			DrawBox(0, 4, 4, 8, 0x0000FF, TRUE);
			DrawBox(4, 4, 8, 8, 0xFFFF00, TRUE);

			const int scr = MakeScreen(320, 200, FALSE);
			SetDrawScreen(scr);
			ClearDrawScreen();
			CheckSetting();
			CheckPrimitive();
			CheckImage(img);
			CheckAlphaTest(img);
			CheckZDraw2D(img);
			CheckZBufferDraw(img, imgA);
			CheckZBufferApi(img, imgA);
			CheckZBuffer();
			CheckShapes(img);
			CheckDrawVariants(imgQ);
			CheckGetters();
			CheckLoad();
			SetDrawScreen(scr); // CheckZBuffer が描画先を DX_SCREEN_BACK に戻したままなので、保存の確認は scr( 320x200 )で行う
			CheckSave(img);
			CheckFill();
			ShapeBegin();
			CheckMask();
			CheckTextMask();
			CheckTextNumber();
			CheckSystemSetting();
			SetDrawScreen(DX_SCREEN_BACK);
			DeleteGraph(scr);
			DeleteGraph(img);
			DeleteGraph(imgQ);
			DeleteGraph(imgA);
			maskDrawFrame = frame + 1; // 画面の削除が済んだあとの、次のフレームで、マスクの描画を確認する
		}
		ScreenFlip();
		frame++;
	}

	DX12Lib_End();
	return 0;
}










