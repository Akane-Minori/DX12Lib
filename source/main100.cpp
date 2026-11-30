// ================================================================================================
// DX12Lib の確認用プログラム( ブレンドモード：NOBLEND、ALPHA、ADD、SUB、MUL、DESTCOLOR。アルファテスト、Zバッファの設定と深度バッファ、Zバッファを使った図形の描画 )
// 起動して 3 フレーム目に確認を実行して、結果をコンソールに出す。W キーで、もう一度実行する。ESC で終了。
// 期待値は、本家の D3D11 のブレンド表( g_DefaultBlendDescArray )と、描画準備のブレンドモードの決め方から出した。
// 行頭は「blend:」。行末の「(expected ...)」と合わない行には「<-- NG」が付く。
// ================================================================================================
#include "dx12lib.h"
#include "graphic/draw_setting/draw_setting_internal.h"
#include <cstdio>
#include <cstring>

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

	// 画像は、まだ深度に関わらない。図形と画像を交互に描いても、図形の深度は保たれる
	CellPos(8, &x, &y);
	ZBox(x, y, 0.5f, red);
	SetDrawZ(0.9f);
	DrawGraph(x, y, img, FALSE);
	CheckPixel("zdraw image drawn over( ignores depth )", x + 4, y + 4, GetColor(100, 150, 200));
	ZBox(x, y, 0.7f, blue);
	CheckPixel("zdraw box after image: depth of box kept( 0.7 fails )", x + 4, y + 4, GetColor(100, 150, 200));

	SetUseZBufferFlag(FALSE);
	SetWriteZBufferFlag(FALSE);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);
	SetZBias(0);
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

int main()
{
	SetGraphMode(1280, 720, 32);
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}

	char prevKeys[256];
	char nowKeys[256];
	std::memset(prevKeys, 0, sizeof(prevKeys));
	int frame = 0;
	while (ProcessMessage() == 0)
	{
		GetHitKeyStateAll(nowKeys);
		if (nowKeys[KEY_INPUT_ESCAPE]) break;
		const bool run = frame == 2 || (nowKeys[KEY_INPUT_W] && !prevKeys[KEY_INPUT_W]);
		std::memcpy(prevKeys, nowKeys, sizeof(prevKeys));

		ClearDrawScreen();
		if (run)
		{
			g_NgCount = 0;
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
			SetDrawBright(255, 255, 255);

			// 画像に使う元( 8x8、不透明、色は 100, 150, 200 )。描く前に作っておく( 確認の途中で描画先を切り替えない )
			const int img = MakeScreen(8, 8, FALSE);
			SetDrawScreen(img);
			ClearDrawScreen(); // MakeScreen の画面は、ClearDrawScreen で描画用の状態になる。次の ClearDrawScreen( scr )で、ここまでの描画が img に出る
			DrawBox(0, 0, 8, 8, GetColor(100, 150, 200), TRUE);

			const int scr = MakeScreen(320, 200, FALSE);
			SetDrawScreen(scr);
			ClearDrawScreen();
			CheckSetting();
			CheckPrimitive();
			CheckImage(img);
			CheckAlphaTest(img);
			CheckZDraw2D(img);
			CheckZBuffer();
			printf("blend: NG count = %d (expected 0)\n", g_NgCount);
			printf("===== COMPLETE (main100) =====\n");
			SetDrawScreen(DX_SCREEN_BACK);
			DeleteGraph(scr);
			DeleteGraph(img);
		}
		ScreenFlip();
		frame++;
	}

	DX12Lib_End();
	return 0;
}

