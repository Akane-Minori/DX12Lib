
// 定義---------------------------------------------------------------------------

// π
#define DX_PI(3.1415926535897932384626433832795 )
#define DX_PI_F(3.1415926535897932384626433832795f)
#define DX_TWO_PI(3.1415926535897932384626433832795  * 2.0 )
#define DX_TWO_PI_F(3.1415926535897932384626433832795f * 2.0f)

#define DX_CHARchar

#define DX_DEFINE_START

/*

#define MAX_IMAGE_NUM(0x40000)// 同時に持てるグラフィックハンドルの最大数( ハンドルエラーチェックのマスクに使用しているので 0x40000 以下の 2 のべき乗にして下さい )
#define MAX_IMAGE_DIVNUM(64)// 画像分割の最大数
#define MAX_SHADOWMAP_NUM(8192)// シャドウマップデータの最大数
#define MAX_SOFTIMAGE_NUM(8192)// 同時に持てるソフトイメージハンドルの最大数( ハンドルエラーチェックのマスクに使用しているので 0x40000 以下の 2 のべき乗にして下さい )

#define MAX_SOUND_NUM(32768)// 同時に持てるサウンドハンドルの最大数
#define MAX_SOFTSOUND_NUM(8192)// 同時に持てるソフトウエアサウンドハンドルの最大数
#define MAX_MUSIC_NUM(256)// 同時に持てるミュージックハンドルの最大数
#define MAX_MOVIE_NUM(100)// 同時に持てるムービーハンドルの最大数
#define MAX_MASK_NUM(32768)// 同時に持てるマスクハンドルの最大数
#define MAX_FONT_NUM(256)// 同時に持てるフォントハンドルの最大数
#define MAX_INPUT_NUM(256)// 同時に持てる文字列入力ハンドルの最大数
#define MAX_SOCKET_NUM(8192)// 同時に持てる通信ハンドルの最大数
#define MAX_LIGHT_NUM(4096)// 同時に持てるライトハンドルの最大数
#define MAX_SHADER_NUM(4096)// 同時に持てるシェーダーハンドルの最大数
#define MAX_CONSTANT_BUFFER_NUM(32768)// 同時に持てる定数バッファハンドルの最大数
#define MAX_MODEL_BASE_NUM(32768)// 同時に持てる３Ｄモデル基本データハンドルの最大数
#define MAX_MODEL_NUM(32768)// 同時に持てる３Ｄモデルデータハンドルの最大数
#define MAX_VERTEX_BUFFER_NUM(16384)// 同時に持てる頂点バッファハンドルの最大数
#define MAX_INDEX_BUFFER_NUM(16384)// 同時に持てるインデックスバッファの最大数
#define MAX_FILE_NUM(32768)// 同時に持てるファイルハンドルの最大数
#define MAX_LIVE2D_CUBISM4_MODEL_NUM(32768)// 同時に持てる Live2D Cubism 4 Model ハンドルの最大数

// ハンドルタイプ定義
#define DX_HANDLETYPE_NONE(0)// ハンドルタイプ０は未使用
#define DX_HANDLETYPE_GRAPH(1)// グラフィックハンドル
#define DX_HANDLETYPE_SOFTIMAGE(2)// ソフトウエアで扱うイメージハンドル
#define DX_HANDLETYPE_SOUND(3)// サウンドハンドル
#define DX_HANDLETYPE_SOFTSOUND(4)// ソフトサウンドハンドル
#define DX_HANDLETYPE_MUSIC(5)// ミュージックハンドル
#define DX_HANDLETYPE_MOVIE(6)// ムービーハンドル
#define DX_HANDLETYPE_GMASK(7)// マスクハンドル
#define DX_HANDLETYPE_FONT(8)// フォントハンドル
#define DX_HANDLETYPE_KEYINPUT(9)// 文字列入力ハンドル
#define DX_HANDLETYPE_NETWORK(10)// ネットワークハンドル
#define DX_HANDLETYPE_LIGHT(11)// ライト
#define DX_HANDLETYPE_SHADER(12)// シェーダーハンドル
#define DX_HANDLETYPE_MODEL_BASE(13)// ３Ｄモデル基本データ
#define DX_HANDLETYPE_MODEL(14)// ３Ｄモデル
#define DX_HANDLETYPE_VERTEX_BUFFER(15)// 頂点バッファハンドル
#define DX_HANDLETYPE_INDEX_BUFFER(16)// インデックスバッファハンドル
#define DX_HANDLETYPE_FILE(17)// ファイルハンドル
#define DX_HANDLETYPE_SHADOWMAP(18)// シャドウマップハンドル
#define DX_HANDLETYPE_SHADER_CONSTANT_BUFFER(19)// シェーダー用定数バッファハンドル
#define DX_HANDLETYPE_LIVE2D_CUBISM4_MODEL(20)// Live2D Cubism 4 モデルハンドル

#define MAX_JOYPAD_NUM(16)// ジョイパッドの最大数

*/


#define DEFAULT_FOV(60.0F * 3.1415926535897932384626433832795F / 180.0F)// デフォルトの視野角
#define DEFAULT_TAN_FOV_HALF(0.57735026918962576450914878050196F) // tan( FOV * 0.5 )
#define DEFAULT_NEAR(0.0F)// NEARクリップ面
#define DEFAULT_FAR(20000.0F)// FARクリップ面


#define MAX_USERIMAGEREAD_FUNCNUM(10)// ユーザーが登録できるグラフィックロード関数の最大数

/*

// ＷＩＮＤＯＷＳのバージョンマクロ
#define DX_WINDOWSVERSION_31(0x000)
#define DX_WINDOWSVERSION_95(0x001)
#define DX_WINDOWSVERSION_98(0x002)
#define DX_WINDOWSVERSION_ME(0x003)
#define DX_WINDOWSVERSION_NT31(0x104)
#define DX_WINDOWSVERSION_NT40(0x105)
#define DX_WINDOWSVERSION_2000(0x106)
#define DX_WINDOWSVERSION_XP(0x107)
#define DX_WINDOWSVERSION_VISTA(0x108)
#define DX_WINDOWSVERSION_7(0x109)
#define DX_WINDOWSVERSION_8(0x10A)
#define DX_WINDOWSVERSION_8_1(0x10B)
#define DX_WINDOWSVERSION_10(0x10C)
#define DX_WINDOWSVERSION_11(0x10D)
#define DX_WINDOWSVERSION_NT_TYPE(0x100)

// DirectXのバージョン
#define DX_DIRECTXVERSION_NON(0)
#define DX_DIRECTXVERSION_1(0x10000)
#define DX_DIRECTXVERSION_2(0x20000)
#define DX_DIRECTXVERSION_3(0x30000)
#define DX_DIRECTXVERSION_4(0x40000)
#define DX_DIRECTXVERSION_5(0x50000)
#define DX_DIRECTXVERSION_6(0x60000)
#define DX_DIRECTXVERSION_6_1(0x60100)
#define DX_DIRECTXVERSION_7(0x70000)
#define DX_DIRECTXVERSION_8(0x80000)
#define DX_DIRECTXVERSION_8_1(0x80100)

// Direct3Dのバージョン
#define DX_DIRECT3D_NONE(0)
#define DX_DIRECT3D_9(1)
#define DX_DIRECT3D_9EX(2)
#define DX_DIRECT3D_11(3)

// Direct3D11 の Feature Level
#define DX_DIRECT3D_11_FEATURE_LEVEL_9_1(0x9100)
#define DX_DIRECT3D_11_FEATURE_LEVEL_9_2(0x9200)
#define DX_DIRECT3D_11_FEATURE_LEVEL_9_3(0x9300)
#define DX_DIRECT3D_11_FEATURE_LEVEL_10_0(0xa000)
#define DX_DIRECT3D_11_FEATURE_LEVEL_10_1(0xa100)
#define DX_DIRECT3D_11_FEATURE_LEVEL_11_0(0xb000)
#define DX_DIRECT3D_11_FEATURE_LEVEL_11_1(0xb100)

*/


// ＭＩＤＩの演奏モード定義
#define DX_MIDIMODE_MCI(0)// ＭＣＩによる演奏
#define DX_MIDIMODE_DM(1)// ＤｉｒｅｃｔＭｕｓｉｃによる演奏
#define DX_MIDIMODE_DIRECT_MUSIC_REVERB(1)// ＤｉｒｅｃｔＭｕｓｉｃ(リバーブあり)による演奏
#define DX_MIDIMODE_DIRECT_MUSIC_NORMAL(2)// ＤｉｒｅｃｔＭｕｓｉｃ(リバーブなし)による演奏
#define DX_MIDIMODE_NUM(3)// ＭＩＤＩの演奏モードの数

// 描画モード定義
#define DX_DRAWMODE_NEAREST(0)// ネアレストネイバー法で描画
#define DX_DRAWMODE_BILINEAR(1)// バイリニア法で描画する
#define DX_DRAWMODE_ANISOTROPIC(2)// 異方性フィルタリング法で描画する
#define DX_DRAWMODE_OTHER(3)// それ以外
#define DX_DRAWMODE_NUM(4)// 描画モードの数


// フォント画像の階調ビット数
#define DX_FONTIMAGE_BIT_1(0)
#define DX_FONTIMAGE_BIT_4(1)
#define DX_FONTIMAGE_BIT_8(2)

// 描画ブレンドモード定義
#define DX_BLENDMODE_NOBLEND(0)// ノーブレンド
#define DX_BLENDMODE_ALPHA(1)// αブレンド
#define DX_BLENDMODE_ADD(2)// 加算ブレンド
#define DX_BLENDMODE_SUB(3)// 減算ブレンド
#define DX_BLENDMODE_MUL(4)// 乗算ブレンド
   // (内部処理用)
#define DX_BLENDMODE_SUB2(5)// 内部処理用減算ブレンド２
//#define DX_BLENDMODE_BLINEALPHA(7)// 境界線ぼかし
#define DX_BLENDMODE_XOR(6)// XORブレンド( ソフトウエアレンダリングモードでのみ有効 )
#define DX_BLENDMODE_DESTCOLOR(8)// カラーは更新されない
#define DX_BLENDMODE_INVDESTCOLOR(9)// 描画先の色の反転値を掛ける
#define DX_BLENDMODE_INVSRC(10)// 描画元の色を反転する
#define DX_BLENDMODE_MULA(11)// アルファチャンネル考慮付き乗算ブレンド
#define DX_BLENDMODE_ALPHA_X4(12)// αブレンドの描画元の輝度を最大４倍にできるモード
#define DX_BLENDMODE_ADD_X4(13)// 加算ブレンドの描画元の輝度を最大４倍にできるモード
#define DX_BLENDMODE_SRCCOLOR(14)// 描画元のカラーでそのまま描画される
#define DX_BLENDMODE_HALF_ADD(15)// 半加算ブレンド
#define DX_BLENDMODE_SUB1(16)// 内部処理用減算ブレンド１
#define DX_BLENDMODE_PMA_ALPHA(17)// 乗算済みαブレンドモードのαブレンド
#define DX_BLENDMODE_PMA_ADD(18)// 乗算済みαブレンドモードの加算ブレンド
#define DX_BLENDMODE_PMA_SUB(19)// 乗算済みαブレンドモードの減算ブレンド
#define DX_BLENDMODE_PMA_INVSRC(20)// 乗算済みαブレンドモードの描画元の色を反転する
#define DX_BLENDMODE_PMA_ALPHA_X4(21)// 乗算済みαブレンドモードのαブレンドの描画元の輝度を最大４倍にできるモード
#define DX_BLENDMODE_PMA_ADD_X4(22)// 乗算済みαブレンドモードの加算ブレンドの描画元の輝度を最大４倍にできるモード
#define DX_BLENDMODE_LIVE2D_ZERO(23)// Live2D のブレンドモード Zero 用
#define DX_BLENDMODE_LIVE2D_NORMAL(24)// Live2D のブレンドモード Normal 用
#define DX_BLENDMODE_LIVE2D_ADD(25)// Live2D のブレンドモード Add 用
#define DX_BLENDMODE_LIVE2D_MULT(26)// Live2D のブレンドモード Mult 用
#define DX_BLENDMODE_LIVE2D_MASK(27)// Live2D のブレンドモード Mask 用
#define DX_BLENDMODE_SPINE_NORMAL(28)// Spine のブレンドモード Normal 用
#define DX_BLENDMODE_SPINE_ADDITIVE(29)// Spine のブレンドモード Additive 用
#define DX_BLENDMODE_SPINE_MULTIPLY(30)// Spine のブレンドモード Multiply 用
#define DX_BLENDMODE_SPINE_SCREEN(31)// Spine のブレンドモード Screen 用
#define DX_BLENDMODE_CUSTOM(32)// カスタムブレンドモード
#define DX_BLENDMODE_DST_RGB_SRC_A(33)// 描画元の A のみを書き込む( 描画先の RGB は変更されない )
#define DX_BLENDMODE_INVDESTCOLOR_A(34)// 描画先の A の反転値を掛ける( 描画先の RGB は変更されない )
#define DX_BLENDMODE_MUL_A(35)// A のみの乗算ブレンド( 描画先の RGB は変更されない )
#define DX_BLENDMODE_PMA_INVDESTCOLOR_A(36)// 乗算済みα用の DX_BLENDMODE_INVDESTCOLOR_A
#define DX_BLENDMODE_PMA_MUL_A(37)// 乗算済みα用の DX_BLENDMODE_MUL_A
#define DX_BLENDMODE_NUM(38)// ブレンドモードの数

// カスタムブレンドモード用のブレンド要素タイプ
// Rs = 描画元のR   Rg = 描画元のG   Rb = 描画元のB   Ra = 描画元のA
// Rd = 描画先のR   Rd = 描画先のG   Rd = 描画先のB   Rd = 描画先のA
#define DX_BLEND_ZERO(0)// R = 0         G = 0         B = 0         A = 0
#define DX_BLEND_ONE(1)// R = 255       G = 255       B = 255       A = 255
#define DX_BLEND_SRC_COLOR(2)// R = Rs        G = Gs        B = Gs        A = As
#define DX_BLEND_INV_SRC_COLOR(3)// R = 255 - Rs  G = 255 - Gs  B = 255 - Gs  A = 255 - As
#define DX_BLEND_SRC_ALPHA(4)// R = As        G = As        B = As        A = As
#define DX_BLEND_INV_SRC_ALPHA(5)// R = 255 - As  G = 255 - As  B = 255 - As  A = 255 - As
#define DX_BLEND_DEST_COLOR(6)// R = Rd        G = Gd        B = Bd        A = Ad
#define DX_BLEND_INV_DEST_COLOR(7)// R = 255 - Rd  G = 255 - Gd  B = 255 - Bd  A = 255 - Ad
#define DX_BLEND_DEST_ALPHA(8)// R = Ad        G = Ad        B = Ad        A = Ad
#define DX_BLEND_INV_DEST_ALPHA(9)// R = 255 - Ad  G = 255 - Ad  B = 255 - Ad  A = 255 - Ad
#define DX_BLEND_SRC_ALPHA_SAT(10)// R = f         G = f         B = f         A = 255        f = min( As, 255 - Ad )
#define DX_BLEND_NUM(11)// ブレンド要素タイプの数

// カスタムブレンドモード用のブレンド処理タイプ
#define DX_BLENDOP_ADD(0)// ブレンドソース1とブレンドソース2を加算
#define DX_BLENDOP_SUBTRACT(1)// ブレンドソース1からブレンドソース2を減算
#define DX_BLENDOP_REV_SUBTRACT(2)// ブレンドソース2からブレンドソース2を減算
#define DX_BLENDOP_MIX(3)// ブレンドソース1とブレンドソース2の最小値
#define DX_BLENDOP_MAX(4)// ブレンドソース1とブレンドソース2の最大値
#define DX_BLENDOP_NUM(5)// ブレンド処理タイプの数

// DrawGraphF 等の浮動小数点値で座標を指定する関数における座標タイプ
#define DX_DRAWFLOATCOORDTYPE_DIRECT3D9(0)// Direct3D9タイプ( -0.5f の補正を行わないとテクスチャのピクセルが綺麗にマップされないタイプ )
#define DX_DRAWFLOATCOORDTYPE_DIRECT3D10(1)// Direct3D10タイプ( -0.5f の補正を行わななくてもテクスチャのピクセルが綺麗にマップされるタイプ )

// 画像合成タイプ
#define DX_BLENDGRAPHTYPE_NORMAL(0)// 通常合成
#define DX_BLENDGRAPHTYPE_WIPE(1)// ワイプ処理
#define DX_BLENDGRAPHTYPE_ALPHA(2)// ブレンド画像のα値と元画像のα値を掛け合わせる
#define DX_BLENDGRAPHTYPE_NUM(3)

// 画像合成座標タイプ
#define DX_BLENDGRAPH_POSMODE_DRAWGRAPH(0)// 描画する画像基準で合成画像の座標を決定
#define DX_BLENDGRAPH_POSMODE_SCREEN(1)// スクリーン座標基準で合成画像の座標を決定
#define DX_BLENDGRAPH_POSMODE_NUM(2)

// グラフィックフィルタータイプ
#define DX_GRAPH_FILTER_MONO(0)// モノトーンフィルタ
#define DX_GRAPH_FILTER_GAUSS(1)// ガウスフィルタ
#define DX_GRAPH_FILTER_DOWN_SCALE(2)// 縮小フィルタ
#define DX_GRAPH_FILTER_BRIGHT_CLIP(3)// 明るさクリップフィルタ
#define DX_GRAPH_FILTER_BRIGHT_SCALE(4)// 指定の明るさ領域を拡大するフィルタ
#define DX_GRAPH_FILTER_HSB(5)// 色相・彩度・明度フィルタ
#define DX_GRAPH_FILTER_INVERT(6)// 階調の反転フィルタ
#define DX_GRAPH_FILTER_LEVEL(7)// レベル補正フィルタ
#define DX_GRAPH_FILTER_TWO_COLOR(8)// ２階調化フィルタ
#define DX_GRAPH_FILTER_GRADIENT_MAP(9)// グラデーションマップフィルタ
#define DX_GRAPH_FILTER_REPLACEMENT(10)// 色の置換
#define DX_GRAPH_FILTER_BILATERAL_BLUR(11)// バイラテラルブラー
#define DX_GRAPH_FILTER_PREMUL_ALPHA(12)// 通常のアルファチャンネル付き画像を乗算済みアルファ画像に変換するフィルタ
#define DX_GRAPH_FILTER_INTERP_ALPHA(13)// 乗算済みα画像を通常のアルファチャンネル付き画像に変換するフィルタ
#define DX_GRAPH_FILTER_YUV_TO_RGB(14)// YUVカラーをRGBカラーに変換するフィルタ
#define DX_GRAPH_FILTER_Y2UV1_TO_RGB(15)// YUVカラーをRGBカラーに変換するフィルタ( UV成分が Y成分の半分・又は４分の１( 横・縦片方若しくは両方 )の解像度しかない場合用 )
#define DX_GRAPH_FILTER_YUV_TO_RGB_RRA(16)// YUVカラーをRGBカラーに変換するフィルタ( 且つ右側半分のRの値をアルファ値として扱う )
#define DX_GRAPH_FILTER_Y2UV1_TO_RGB_RRA(17)// YUVカラーをRGBカラーに変換するフィルタ( UV成分が Y成分の半分・又は４分の１( 横・縦片方若しくは両方 )の解像度しかない場合用 )( 且つ右側半分のRの値をアルファ値として扱う )
#define DX_GRAPH_FILTER_BICUBIC_SCALE(18)// バイキュービックを使用した拡大・縮小フィルタ
#define DX_GRAPH_FILTER_LANCZOS3_SCALE(19)// Lanczos-3を使用した拡大・縮小フィルタ
#define DX_GRAPH_FILTER_SSAO(20)// Screen-Space Ambient Occlusionフィルタ
#define DX_GRAPH_FILTER_FLOAT_COLOR_SCALE(21)// float型の色のスケーリング
#define DX_GRAPH_FILTER_PMA_BRIGHT_CLIP(22)// 明るさクリップフィルタ(乗算済みアルファ画像用)
#define DX_GRAPH_FILTER_PMA_BRIGHT_SCALE(23)// 指定の明るさ領域を拡大するフィルタ(乗算済みアルファ画像用)
#define DX_GRAPH_FILTER_PMA_HSB(24)// 色相・彩度・明度フィルタ(乗算済みアルファ画像用)
#define DX_GRAPH_FILTER_PMA_INVERT(25)// 階調の反転フィルタ(乗算済みアルファ画像用)
#define DX_GRAPH_FILTER_PMA_LEVEL(26)// レベル補正フィルタ(乗算済みアルファ画像用)
#define DX_GRAPH_FILTER_PMA_TWO_COLOR(27)// ２階調化フィルタ(乗算済みアルファ画像用)
#define DX_GRAPH_FILTER_PMA_GRADIENT_MAP(28)// グラデーションマップフィルタ(乗算済みアルファ画像用)
#define DX_GRAPH_FILTER_PMA_REPLACEMENT(29)// 色の置換(乗算済みアルファ画像用)
#define DX_GRAPH_FILTER_PMA_BILATERAL_BLUR(30)// バイラテラルブラー(乗算済みアルファ画像用)
#define DX_GRAPH_FILTER_NUM(31)

// グラフィックブレンドタイプ
#define DX_GRAPH_BLEND_NORMAL(0)// 通常
#define DX_GRAPH_BLEND_RGBA_SELECT_MIX(1)// RGBAの要素を選択して合成
#define DX_GRAPH_BLEND_MULTIPLE(2)// 乗算
#define DX_GRAPH_BLEND_DIFFERENCE(3)// 減算
#define DX_GRAPH_BLEND_ADD(4)// 加算
#define DX_GRAPH_BLEND_SCREEN(5)// スクリーン
#define DX_GRAPH_BLEND_OVERLAY(6)// オーバーレイ
#define DX_GRAPH_BLEND_DODGE(7)// 覆い焼き
#define DX_GRAPH_BLEND_BURN(8)// 焼き込み
#define DX_GRAPH_BLEND_DARKEN(9)// 比較(暗)
#define DX_GRAPH_BLEND_LIGHTEN(10)// 比較(明)
#define DX_GRAPH_BLEND_SOFTLIGHT(11)// ソフトライト
#define DX_GRAPH_BLEND_HARDLIGHT(12)// ハードライト
#define DX_GRAPH_BLEND_EXCLUSION(13)// 除外
#define DX_GRAPH_BLEND_NORMAL_ALPHACH(14)// αチャンネル付き画像の通常合成
#define DX_GRAPH_BLEND_ADD_ALPHACH(15)// αチャンネル付き画像の加算合成
#define DX_GRAPH_BLEND_MULTIPLE_A_ONLY(16)// アルファチャンネルのみの乗算
#define DX_GRAPH_BLEND_PMA_NORMAL(17)// 通常( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_RGBA_SELECT_MIX(18)// RGBAの要素を選択して合成( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_MULTIPLE(19)// 乗算( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_DIFFERENCE(20)// 減算( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_ADD(21)// 加算( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_SCREEN(22)// スクリーン( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_OVERLAY(23)// オーバーレイ( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_DODGE(24)// 覆い焼き( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_BURN(25)// 焼き込み( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_DARKEN(26)// 比較(暗)( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_LIGHTEN(27)// 比較(明)( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_SOFTLIGHT(28)// ソフトライト( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_HARDLIGHT(29)// ハードライト( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_EXCLUSION(30)// 除外( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_NORMAL_ALPHACH(31)// αチャンネル付き画像の通常合成( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_ADD_ALPHACH(32)// αチャンネル付き画像の加算合成( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_PMA_MULTIPLE_A_ONLY(33)// アルファチャンネルのみの乗算( 乗算済みα画像用 )
#define DX_GRAPH_BLEND_MASK(34)// マスク( SrcGrHandle に BlendGrHandle を通常描画した上で、SrcGrHandle の A を優先 )
#define DX_GRAPH_BLEND_PMA_MASK(35)// マスク( DX_GRAPH_BLEND_MASK の乗算済みα画像用 )
#define DX_GRAPH_BLEND_NUM(36)

// DX_GRAPH_BLEND_RGBA_SELECT_MIX 用の色選択用定義
#define DX_RGBA_SELECT_SRC_R(0)// 元画像の赤成分
#define DX_RGBA_SELECT_SRC_G(1)// 元画像の緑成分
#define DX_RGBA_SELECT_SRC_B(2)// 元画像の青成分
#define DX_RGBA_SELECT_SRC_A(3)// 元画像のα成分
#define DX_RGBA_SELECT_BLEND_R(4)// ブレンド画像の赤成分
#define DX_RGBA_SELECT_BLEND_G(5)// ブレンド画像の緑成分
#define DX_RGBA_SELECT_BLEND_B(6)// ブレンド画像の青成分
#define DX_RGBA_SELECT_BLEND_A(7)// ブレンド画像のα成分
#define DX_RGBA_SELECT_SRC_INV_R(8)// 元画像の赤成分を反転したもの
#define DX_RGBA_SELECT_SRC_INV_G(9)// 元画像の緑成分を反転したもの
#define DX_RGBA_SELECT_SRC_INV_B(10)// 元画像の青成分を反転したもの
#define DX_RGBA_SELECT_SRC_INV_A(11)// 元画像のα成分を反転したもの
#define DX_RGBA_SELECT_BLEND_INV_R(12)// ブレンド画像の赤成分を反転したもの
#define DX_RGBA_SELECT_BLEND_INV_G(13)// ブレンド画像の緑成分を反転したもの
#define DX_RGBA_SELECT_BLEND_INV_B(14)// ブレンド画像の青成分を反転したもの
#define DX_RGBA_SELECT_BLEND_INV_A(15)// ブレンド画像のα成分を反転したもの

// フィルモード
#define DX_FILL_WIREFRAME(2)// ワイヤーフレーム
#define DX_FILL_SOLID(3)// ポリゴン

// ポリゴンカリングモード
#define DX_CULLING_NONE(0)// カリングなし
#define DX_CULLING_LEFT(1)// 背面を左回りでカリング
#define DX_CULLING_RIGHT(2)// 背面を右回りでカリング
#define DX_CULLING_NUM(3)// カリングモードの数

// クリッピング方向
#define DX_CAMERACLIP_LEFT(0x01)// 画面左方向にクリップ
#define DX_CAMERACLIP_RIGHT(0x02)// 画面右方向にクリップ
#define DX_CAMERACLIP_BOTTOM(0x04)// 画面下方向にクリップ
#define DX_CAMERACLIP_TOP(0x08)// 画面上方向にクリップ
#define DX_CAMERACLIP_BACK(0x10)// 画面後方向にクリップ
#define DX_CAMERACLIP_FRONT(0x20)// 画面前方向にクリップ

// MV1モデルの描画モード
#define DX_MV1_DRAWMODE_NORMAL(0)// 通常描画
#define DX_MV1_DRAWMODE_NORMAL_DEPTH(1)// 法線と深度を描画

// MV1モデルの頂点タイプ
#define DX_MV1_VERTEX_TYPE_1FRAME(0)// １フレームの影響を受ける頂点
#define DX_MV1_VERTEX_TYPE_4FRAME(1)// １～４フレームの影響を受ける頂点
#define DX_MV1_VERTEX_TYPE_8FRAME(2)// ５～８フレームの影響を受ける頂点
#define DX_MV1_VERTEX_TYPE_FREE_FRAME(3)// ９フレーム以上の影響を受ける頂点
#define DX_MV1_VERTEX_TYPE_NMAP_1FRAME(4)// 法線マップ用の情報が含まれる１フレームの影響を受ける頂点
#define DX_MV1_VERTEX_TYPE_NMAP_4FRAME(5)// 法線マップ用の情報が含まれる１～４フレームの影響を受ける頂点
#define DX_MV1_VERTEX_TYPE_NMAP_8FRAME(6)// 法線マップ用の情報が含まれる５～８フレームの影響を受ける頂点
#define DX_MV1_VERTEX_TYPE_NMAP_FREE_FRAME(7)// 法線マップ用の情報が含まれる９フレーム以上の影響を受ける頂点
#define DX_MV1_VERTEX_TYPE_NUM(8)// 頂点タイプの数

// メッシュの種類
#define DX_MV1_MESHCATEGORY_NORMAL(0)// 普通のメッシュ
#define DX_MV1_MESHCATEGORY_OUTLINE(1)// 輪郭線描画用メッシュ
#define DX_MV1_MESHCATEGORY_OUTLINE_ORIG_SHADER(2)// 輪郭線描画用メッシュ( オリジナルシェーダーでの描画用 )
#define DX_MV1_MESHCATEGORY_NUM(3)// メッシュの種類の数

// シェイプ率の適用タイプ
#define DX_MV1_SHAPERATE_ADD(0)// 元の値に加算
#define DX_MV1_SHAPERATE_OVERWRITE(1)// 元の値に上書き

// MV1ファイルの保存タイプ
#define MV1_SAVETYPE_MESH(0x0001)// メッシュ情報のみ保存
#define MV1_SAVETYPE_ANIM(0x0002)// アニメーション情報のみ保存
#define MV1_SAVETYPE_NORMAL( MV1_SAVETYPE_MESH | MV1_SAVETYPE_ANIM )// 通常保存

// アニメーションキーデータタイプ
#define MV1_ANIMKEY_DATATYPE_ROTATE(0)// 回転
#define MV1_ANIMKEY_DATATYPE_ROTATE_X(1)// 回転Ｘ
#define MV1_ANIMKEY_DATATYPE_ROTATE_Y(2)// 回転Ｙ
#define MV1_ANIMKEY_DATATYPE_ROTATE_Z(3)// 回転Ｚ
#define MV1_ANIMKEY_DATATYPE_SCALE(5)// 拡大
#define MV1_ANIMKEY_DATATYPE_SCALE_X(6)// スケールＸ
#define MV1_ANIMKEY_DATATYPE_SCALE_Y(7)// スケールＹ
#define MV1_ANIMKEY_DATATYPE_SCALE_Z(8)// スケールＺ
#define MV1_ANIMKEY_DATATYPE_TRANSLATE(10)// 平行移動
#define MV1_ANIMKEY_DATATYPE_TRANSLATE_X(11)// 平行移動Ｘ
#define MV1_ANIMKEY_DATATYPE_TRANSLATE_Y(12)// 平行移動Ｙ
#define MV1_ANIMKEY_DATATYPE_TRANSLATE_Z(13)// 平行移動Ｚ
#define MV1_ANIMKEY_DATATYPE_MATRIX4X4C(15)// ４×４行列の４列目( 0,0,0,1 )固定版
#define MV1_ANIMKEY_DATATYPE_MATRIX3X3(17)// ３×３行列
#define MV1_ANIMKEY_DATATYPE_SHAPE(18)// シェイプ
#define MV1_ANIMKEY_DATATYPE_OTHRE(20)// その他

// タイムタイプ
#define MV1_ANIMKEY_TIME_TYPE_ONE(0)// 時間情報は全体で一つ
#define MV1_ANIMKEY_TIME_TYPE_KEY(1)// 時間情報は各キーに一つ

// アニメーションキータイプ
#define MV1_ANIMKEY_TYPE_QUATERNION_X(0)// クォータニオン( Xファイルタイプ )
#define MV1_ANIMKEY_TYPE_VECTOR(1)// ベクター
#define MV1_ANIMKEY_TYPE_MATRIX4X4C(2)// ４×４行列の４列目( 0,0,0,1 )固定版
#define MV1_ANIMKEY_TYPE_MATRIX3X3(3)// ３×３行列
#define MV1_ANIMKEY_TYPE_FLAT(4)// フラット
#define MV1_ANIMKEY_TYPE_LINEAR(5)// 線形補間
#define MV1_ANIMKEY_TYPE_BLEND(6)// 混合
#define MV1_ANIMKEY_TYPE_QUATERNION_VMD(7)// クォータニオン( VMDタイプ )


// グラフィック減色時の画像劣化緩和処理モード
#define DX_SHAVEDMODE_NONE(0)// 画像劣化緩和処理を行わない
#define DX_SHAVEDMODE_DITHER(1)// ディザリング
#define DX_SHAVEDMODE_DIFFUS(2)// 誤差拡散

// 画像の保存タイプ
#define DX_IMAGESAVETYPE_BMP(0)// bitmap
#define DX_IMAGESAVETYPE_JPEG(1)// jpeg
#define DX_IMAGESAVETYPE_PNG(2)// Png
#define DX_IMAGESAVETYPE_DDS(3)// Direct Draw Surface

// サウンド再生形態指定用定義
#define DX_PLAYTYPE_LOOPBIT(0x0002)// ループ再生ビット
#define DX_PLAYTYPE_BACKBIT(0x0001)// バックグラウンド再生ビット

#define DX_PLAYTYPE_NORMAL(0)// ノーマル再生
#define DX_PLAYTYPE_BACK  ( DX_PLAYTYPE_BACKBIT )// バックグラウンド再生
#define DX_PLAYTYPE_LOOP( DX_PLAYTYPE_LOOPBIT | DX_PLAYTYPE_BACKBIT )// ループ再生

// 動画再生タイプ定義
#define DX_MOVIEPLAYTYPE_BCANCEL(0)// ボタンキャンセルあり
#define DX_MOVIEPLAYTYPE_NORMAL(1)// ボタンキャンセルなし

// サウンドのタイプ
#define DX_SOUNDTYPE_NORMAL(0)// ノーマルサウンド形式
#define DX_SOUNDTYPE_STREAMSTYLE(1)// ストリーム風サウンド形式

// サウンドデータタイプのマクロ
#define DX_SOUNDDATATYPE_MEMNOPRESS(0)// 圧縮された全データは再生が始まる前にサウンドメモリにすべて解凍され、格納される
#define DX_SOUNDDATATYPE_MEMNOPRESS_PLUS(1)// 圧縮された全データはシステムメモリに格納され、再生しながら逐次解凍され、最終的にすべてサウンドメモリに格納される(その後システムメモリに存在する圧縮データは破棄される)
#define DX_SOUNDDATATYPE_MEMPRESS(2)// 圧縮された全データはシステムメモリに格納され、再生する部分だけ逐次解凍しながらサウンドメモリに格納する(鳴らし終わると解凍したデータは破棄されるので何度も解凍処理が行われる)
#define DX_SOUNDDATATYPE_FILE(3)// 圧縮されたデータの再生する部分だけファイルから逐次読み込み解凍され、サウンドメモリに格納される(鳴らし終わると解凍したデータは破棄されるので何度も解凍処理が行われる)

// サウンドの取得する再生時間タイプ
#define DX_SOUNDCURRENTTIME_TYPE_LOW_LEVEL(0)// 低レベルAPIを使用してより正確な再生時間を取得する
#define DX_SOUNDCURRENTTIME_TYPE_SOFT(1)// APIは使用せず、ソフトウェア処理レベルでの再生時間を取得する

// 読み込み処理のタイプ
#define DX_READSOUNDFUNCTION_PCM(1 << 0)// PCM の読み込み処理
#define DX_READSOUNDFUNCTION_OGG(1 << 1)// Ogg Vorbis の読み込み処理
#define DX_READSOUNDFUNCTION_OPUS(1 << 2)// Opus の読み込み処理
#define DX_READSOUNDFUNCTION_DEFAULT_NUM(3)// 環境非依存の読み込み処理タイプの数

// ３Ｄサウンドリバーブエフェクトのプリセット
#define DX_REVERB_PRESET_DEFAULT(0)// デフォルト
#define DX_REVERB_PRESET_GENERIC(1)// 一般的な空間
#define DX_REVERB_PRESET_PADDEDCELL(2)// 精神病患者室(？)
#define DX_REVERB_PRESET_ROOM(3)// 部屋
#define DX_REVERB_PRESET_BATHROOM(4)// バスルーム
#define DX_REVERB_PRESET_LIVINGROOM(5)// リビングルーム
#define DX_REVERB_PRESET_STONEROOM(6)// 石の部屋
#define DX_REVERB_PRESET_AUDITORIUM(7)// 講堂
#define DX_REVERB_PRESET_CONCERTHALL(8)// コンサートホール
#define DX_REVERB_PRESET_CAVE(9)// 洞穴
#define DX_REVERB_PRESET_ARENA(10)// 舞台
#define DX_REVERB_PRESET_HANGAR(11)// 格納庫
#define DX_REVERB_PRESET_CARPETEDHALLWAY(12)// カーペットが敷かれた玄関
#define DX_REVERB_PRESET_HALLWAY(13)// 玄関
#define DX_REVERB_PRESET_STONECORRIDOR(14)// 石の廊下
#define DX_REVERB_PRESET_ALLEY(15)// 裏通り
#define DX_REVERB_PRESET_FOREST(16)// 森
#define DX_REVERB_PRESET_CITY(17)// 都市
#define DX_REVERB_PRESET_MOUNTAINS(18)// 山
#define DX_REVERB_PRESET_QUARRY(19)// 採石場
#define DX_REVERB_PRESET_PLAIN(20)// 平原
#define DX_REVERB_PRESET_PARKINGLOT(21)// 駐車場
#define DX_REVERB_PRESET_SEWERPIPE(22)// 下水管
#define DX_REVERB_PRESET_UNDERWATER(23)// 水面下
#define DX_REVERB_PRESET_SMALLROOM(24)// 小部屋
#define DX_REVERB_PRESET_MEDIUMROOM(25)// 中部屋
#define DX_REVERB_PRESET_LARGEROOM(26)// 大部屋
#define DX_REVERB_PRESET_MEDIUMHALL(27)// 中ホール
#define DX_REVERB_PRESET_LARGEHALL(28)// 大ホール
#define DX_REVERB_PRESET_PLATE(29)// 板

#define DX_REVERB_PRESET_NUM(30)// プリセットの数

// マスク透過色モード
#define DX_MASKTRANS_WHITE(0)// マスク画像の白い部分を透過色とする
#define DX_MASKTRANS_BLACK(1)// マスク画像の黒い部分を透過色とする
#define DX_MASKTRANS_NONE(2) // 透過色なし

// マスク画像チャンネル
#define DX_MASKGRAPH_CH_A(0)// アルファ
#define DX_MASKGRAPH_CH_R(1)// 赤
#define DX_MASKGRAPH_CH_G(2)// 緑
#define DX_MASKGRAPH_CH_B(3)// 青

// Ｚバッファ書き込みモード
#define DX_ZWRITE_MASK(0)// 書き込めないようにマスクする
#define DX_ZWRITE_CLEAR(1)// 書き込めるようにマスクをクリアする

// 比較モード
#define DX_CMP_NEVER(1)// FALSE
#define DX_CMP_LESS(2)// Src <  DestDrawAlpha <  TestParam
#define DX_CMP_EQUAL(3)// Src == DestDrawAlpha == TestParam
#define DX_CMP_LESSEQUAL(4)// Src <= DestDrawAlpha <= TestParam
#define DX_CMP_GREATER(5)// Src >  DestDrawAlpha >  TestParam
#define DX_CMP_NOTEQUAL(6)// Src != DestDrawAlpha != TestParam
#define DX_CMP_GREATEREQUAL(7)// Src >= DestDrawAlpha >= TestParam
#define DX_CMP_ALWAYS(8)// TRUE
#define DX_ZCMP_DEFAULT( DX_CMP_LESSEQUAL )
#define DX_ZCMP_REVERSE( DX_CMP_GREATEREQUAL )

// シェーディングモード
#define DX_SHADEMODE_FLAT(1)// D_D3DSHADE_FLAT
#define DX_SHADEMODE_GOURAUD(2)// D_D3DSHADE_GOURAUD

// フォグモード
#define DX_FOGMODE_NONE(0)// D_D3DFOG_NONE
#define DX_FOGMODE_EXP(1)// D_D3DFOG_EXP
#define DX_FOGMODE_EXP2(2)// D_D3DFOG_EXP2
#define DX_FOGMODE_LINEAR(3)// D_D3DFOG_LINEAR

// マテリアルタイプ
#define DX_MATERIAL_TYPE_NORMAL(0)// 標準マテリアル
#define DX_MATERIAL_TYPE_TOON(1)// トゥーンレンダリング用マテリアル
#define DX_MATERIAL_TYPE_TOON_2(2)// トゥーンレンダリング用マテリアル_タイプ２( MMD互換 )
#define DX_MATERIAL_TYPE_MAT_SPEC_LUMINANCE_UNORM(3)// マテリアルのスペキュラ色の輝度の指定の範囲の値を 0.0f ～ 1.0f の値に正規化して書き込むマテリアル
#define DX_MATERIAL_TYPE_MAT_SPEC_LUMINANCE_CLIP_UNORM(4)// DX_MATERIAL_TYPE_MAT_SPEC_LUMINANCE_UNORM に『指定の値未満の場合は書き込む値を 0.0f にする』という処理を加えたマテリアル
#define DX_MATERIAL_TYPE_MAT_SPEC_LUMINANCE_CMP_GREATEREQUAL(5)// マテリアルのスペキュラ色の輝度が指定の閾値以上 の場合は 1.0f を、未満の場合は 0.0f を書き込むマテリアル
#define DX_MATERIAL_TYPE_MAT_SPEC_POWER_UNORM(6)// マテリアルのスペキュラハイライトの鮮明度の指定の範囲の値を 0.0f ～ 1.0f の値に正規化して書き込むマテリアル
#define DX_MATERIAL_TYPE_MAT_SPEC_POWER_CLIP_UNORM(7)// DX_MATERIAL_TYPE_MAT_SPEC_POWER_UNORM に『指定の値未満の場合は書き込む値を 0.0f にする』という処理を加えたマテリアル
#define DX_MATERIAL_TYPE_MAT_SPEC_POWER_CMP_GREATEREQUAL(8)// マテリアルのスペキュラハイライトの鮮明度が指定の閾値以上 の場合は 1.0f を、未満の場合は 0.0f を書き込むマテリアル
#define DX_MATERIAL_TYPE_NUM(9)

// マテリアルブレンドタイプ
#define DX_MATERIAL_BLENDTYPE_TRANSLUCENT(0)// アルファ合成
#define DX_MATERIAL_BLENDTYPE_ADDITIVE(1)// 加算
#define DX_MATERIAL_BLENDTYPE_MODULATE(2)// 乗算
#define DX_MATERIAL_BLENDTYPE_NONE(3)// 無効

// テクスチャアドレスタイプ
#define DX_TEXADDRESS_WRAP(1)// D_D3DTADDRESS_WRAP
#define DX_TEXADDRESS_MIRROR(2)// D_D3DTADDRESS_MIRROR
#define DX_TEXADDRESS_CLAMP(3)// D_D3DTADDRESS_CLAMP
#define DX_TEXADDRESS_BORDER(4)// D_D3DTADDRESS_BORDER
#define DX_TEXADDRESS_NUM(5)// テクスチャアドレスタイプの数

// シェーダータイプ
#define DX_SHADERTYPE_VERTEX(0)// 頂点シェーダー
#define DX_SHADERTYPE_PIXEL(1)// ピクセルシェーダー
#define DX_SHADERTYPE_GEOMETRY(2)// ジオメトリシェーダー
#define DX_SHADERTYPE_COMPUTE(3)// コンピュートシェーダー
#define DX_SHADERTYPE_DOMAIN(4)// ドメインシェーダー
#define DX_SHADERTYPE_HULL(5)// ハルシェーダー

// 頂点データタイプ
#define DX_VERTEX_TYPE_NORMAL_3D(0)// VERTEX3D構造体形式
#define DX_VERTEX_TYPE_SHADER_3D(1)// VERTEX3DSHADER構造体形式
#define DX_VERTEX_TYPE_NUM(2)

// インデックスデータタイプ
#define DX_INDEX_TYPE_16BIT(0)// 16bitインデックス
#define DX_INDEX_TYPE_32BIT(1)// 32bitインデックス

// モデルファイル読み込み時の物理演算モード
#define DX_LOADMODEL_PHYSICS_DISABLE(1)// 物理演算を使用しない
#define DX_LOADMODEL_PHYSICS_LOADCALC(0)// 読み込み時に計算
#define DX_LOADMODEL_PHYSICS_REALTIME(2)// 実行時計算

// モデルファイル読み込み時の物理演算無効名前ワードのモード
#define DX_LOADMODEL_PHYSICS_DISABLENAMEWORD_ALWAYS(0)// 全てのファイルに対して無効名ワードを適用する
#define DX_LOADMODEL_PHYSICS_DISABLENAMEWORD_DISABLEPHYSICSFILEONLY(1)// vmdファイル名に NP を含めた「物理演算無効」のファイルに対してのみ無効名ワードを適用する( この場合、無効名ワードが適用されない剛体については物理演算が行われる )
#define DX_LOADMODEL_PHYSICS_DISABLENAMEWORD_NUM(2)

// PMD, PMX ファイル読み込み時のアニメーションの FPS モード( 主に IK 部分の精度に影響します )
#define DX_LOADMODEL_PMD_PMX_ANIMATION_FPSMODE_30(0)// アニメーションを 30FPS で読み込む( IK部分の精度:低  データサイズ:小 )( デフォルト )
#define DX_LOADMODEL_PMD_PMX_ANIMATION_FPSMODE_60(1)// アニメーションを 60FPS で読み込む( IK部分の精度:高  データサイズ:大 )

// モデルの半透明要素がある箇所に関する描画モード
#define DX_SEMITRANSDRAWMODE_ALWAYS(0)// 半透明かどうか関係なく描画する
#define DX_SEMITRANSDRAWMODE_SEMITRANS_ONLY(1)// 半透明のもののみ描画する
#define DX_SEMITRANSDRAWMODE_NOT_SEMITRANS_ONLY(2)// 半透明ではないもののみ描画する

// キューブマップの面番号
#define DX_CUBEMAP_FACE_POSITIVE_X(0)
#define DX_CUBEMAP_FACE_NEGATIVE_X(1)
#define DX_CUBEMAP_FACE_POSITIVE_Y(2)
#define DX_CUBEMAP_FACE_NEGATIVE_Y(3)
#define DX_CUBEMAP_FACE_POSITIVE_Z(4)
#define DX_CUBEMAP_FACE_NEGATIVE_Z(5)

// ポリゴン描画タイプ
#define DX_PRIMTYPE_POINTLIST(1)// D_D3DPT_POINTLIST
#define DX_PRIMTYPE_LINELIST(2)// D_D3DPT_LINELIST
#define DX_PRIMTYPE_LINESTRIP(3)// D_D3DPT_LINESTRIP
#define DX_PRIMTYPE_TRIANGLELIST(4)// D_D3DPT_TRIANGLELIST
#define DX_PRIMTYPE_TRIANGLESTRIP(5)// D_D3DPT_TRIANGLESTRIP
#define DX_PRIMTYPE_TRIANGLEFAN(6)// D_D3DPT_TRIANGLEFAN
#define DX_PRIMTYPE_MIN(1)
#define DX_PRIMTYPE_MAX(6)

// ライトタイプ
#define DX_LIGHTTYPE_D3DLIGHT_POINT(1)// D_D3DLIGHT_POINT
#define DX_LIGHTTYPE_D3DLIGHT_SPOT(2)// D_D3DLIGHT_SPOT
#define DX_LIGHTTYPE_D3DLIGHT_DIRECTIONAL(3)// D_D3DLIGHT_DIRECTIONAL
#define DX_LIGHTTYPE_POINT(1)// D_D3DLIGHT_POINT
#define DX_LIGHTTYPE_SPOT(2)// D_D3DLIGHT_SPOT
#define DX_LIGHTTYPE_DIRECTIONAL(3)// D_D3DLIGHT_DIRECTIONAL

// Live2D のシェーダー
#define DX_LIVE2D_SHADER_SETUP_MASK_VERTEX(0)// マスク画像生成用頂点シェーダー
#define DX_LIVE2D_SHADER_SETUP_MASK_PIXEL(1)// マスク画像生成用ピクセルシェーダー
#define DX_LIVE2D_SHADER_NORMAL_VERTEX(2)// 標準の頂点シェーダー
#define DX_LIVE2D_SHADER_NORMAL_VERTEX_MASKED(3)// 標準の頂点シェーダー + マスク画像
#define DX_LIVE2D_SHADER_NORMAL_PIXEL(4)// 標準のピクセルシェーダー
#define DX_LIVE2D_SHADER_NORMAL_PIXEL_MASKED(5)// 標準のピクセルシェーダー + マスク画像
#define DX_LIVE2D_SHADER_NORMAL_PIXEL_MASKED_INVERTED(6)// 標準のピクセルシェーダー + マスク画像( マスク画像の値を反転して使用 )
#define DX_LIVE2D_SHADER_NORMAL_PIXEL_PREMULALPHA(7)// 標準のピクセルシェーダー + テクスチャ画像が乗算済みアルファ
#define DX_LIVE2D_SHADER_NORMAL_PIXEL_MASKED_PREMULALPHA(8)// 標準のピクセルシェーダー + テクスチャ画像が乗算済みアルファ + マスク画像
#define DX_LIVE2D_SHADER_NORMAL_PIXEL_MASKED_INVERTEX_PREMULALPHA(9)// 標準のピクセルシェーダー + テクスチャ画像が乗算済みアルファ + マスク画像( マスク画像の値を反転して使用 )
#define DX_LIVE2D_SHADER_NUM(10)// シェーダーの数

/*
// グラフィックイメージフォーマットの定義
#define DX_GRAPHICSIMAGE_FORMAT_3D_PAL4(0)// １６色パレットカラー標準
#define DX_GRAPHICSIMAGE_FORMAT_3D_PAL8(1)// ２５６色パレットカラー標準
#define DX_GRAPHICSIMAGE_FORMAT_3D_ALPHA_PAL4(2)// αチャンネルつき１６色パレットカラー標準
#define DX_GRAPHICSIMAGE_FORMAT_3D_ALPHA_PAL8(3)// αチャンネルつき２５６色パレットカラー標準
#define DX_GRAPHICSIMAGE_FORMAT_3D_ALPHATEST_PAL4(4)// αテストつき１６色パレットカラー標準
#define DX_GRAPHICSIMAGE_FORMAT_3D_ALPHATEST_PAL8(5)// αテストつき２５６色パレットカラー標準
#define DX_GRAPHICSIMAGE_FORMAT_3D_RGB16(6)// １６ビットカラー標準
#define DX_GRAPHICSIMAGE_FORMAT_3D_RGB32(7)// ３２ビットカラー標準
#define DX_GRAPHICSIMAGE_FORMAT_3D_ALPHA_RGB16(8)// αチャンネル付き１６ビットカラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_ALPHA_RGB32(9)// αチャンネル付き３２ビットカラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_ALPHATEST_RGB16(10)// αテスト付き１６ビットカラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_ALPHATEST_RGB32(11)// αテスト付き３２ビットカラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DXT1(12)// DXT1
#define DX_GRAPHICSIMAGE_FORMAT_3D_DXT2(13)// DXT2
#define DX_GRAPHICSIMAGE_FORMAT_3D_DXT3(14)// DXT3
#define DX_GRAPHICSIMAGE_FORMAT_3D_DXT4(15)// DXT4
#define DX_GRAPHICSIMAGE_FORMAT_3D_DXT5 (16)// DXT5
#define DX_GRAPHICSIMAGE_FORMAT_3D_BC7_UNORM (17)// BC7 UNORM
#define DX_GRAPHICSIMAGE_FORMAT_3D_BC7_UNORM_SRGB(18)// BC7 UNORM SRGB
#define DX_GRAPHICSIMAGE_FORMAT_3D_PLATFORM0(19)// プラットフォーム依存フォーマット０
#define DX_GRAPHICSIMAGE_FORMAT_3D_PLATFORM1(20)// プラットフォーム依存フォーマット１
#define DX_GRAPHICSIMAGE_FORMAT_3D_PLATFORM2(21)// プラットフォーム依存フォーマット２
#define DX_GRAPHICSIMAGE_FORMAT_3D_PLATFORM3(22)// プラットフォーム依存フォーマット３
#define DX_GRAPHICSIMAGE_FORMAT_3D_YUV (23)// ＹＵＶフォーマット
#define DX_GRAPHICSIMAGE_FORMAT_3D_ABGR_I16(24)// ARGB整数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_ABGR_F16(25)// ARGB浮動小数点16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_ABGR_F32(26)// ARGB浮動小数点32ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_ONE_I8(27)// １チャンネル整数8ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_ONE_I16(28)// １チャンネル整数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_ONE_F16(29)// １チャンネル浮動少数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_ONE_F32(30)// １チャンネル浮動少数32ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_TWO_I8(31)// ２チャンネル整数8ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_TWO_I16(32)// ２チャンネル整数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_TWO_F16(33)// ２チャンネル浮動少数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_TWO_F32(34)// ２チャンネル浮動少数32ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_RGB16(35)// 描画可能１６ビットカラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_RGB32(36)// 描画可能３２ビットカラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_ALPHA_RGB32(37)// 描画可能α付き３２ビットカラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_ABGR_I16(38)// 描画可能ARGB整数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_ABGR_F16(39)// 描画可能ARGB浮動小数点16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_ABGR_F32(40)// 描画可能ARGB浮動小数点32ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_ONE_I8(41)// 描画可能１チャンネル整数8ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_ONE_I16(42)// 描画可能１チャンネル整数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_ONE_F16(43)// 描画可能１チャンネル浮動少数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_ONE_F32(44)// 描画可能１チャンネル浮動少数32ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_TWO_I8(45)// 描画可能２チャンネル整数8ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_TWO_I16(46)// 描画可能２チャンネル整数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_TWO_F16(47)// 描画可能２チャンネル浮動少数16ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_DRAWVALID_TWO_F32(48)// 描画可能２チャンネル浮動少数32ビット型カラー
#define DX_GRAPHICSIMAGE_FORMAT_3D_NUM(49)
#define DX_GRAPHICSIMAGE_FORMAT_2D(50)// 標準( DirectDrawSurface の場合はこれのみ )
#define DX_GRAPHICSIMAGE_FORMAT_R5G6B5(51)// R5G6B5( MEMIMG 用 )
#define DX_GRAPHICSIMAGE_FORMAT_X8A8R5G6B5(52)// X8A8R5G6B5( MEMIMG 用 )
#define DX_GRAPHICSIMAGE_FORMAT_X8R8G8B8(53)// X8R8G8B8( MEMIMG 用 )
#define DX_GRAPHICSIMAGE_FORMAT_A8R8G8B8(54)// A8R8G8B8( MEMIMG 用 )

#define DX_GRAPHICSIMAGE_FORMAT_NUM(55)// グラフィックフォーマットの種類の数

// 基本イメージのピクセルフォーマット
#define DX_BASEIMAGE_FORMAT_NORMAL(0)// 普通の画像
#define DX_BASEIMAGE_FORMAT_DXT1(1)// ＤＸＴ１
#define DX_BASEIMAGE_FORMAT_DXT2(2)// ＤＸＴ２
#define DX_BASEIMAGE_FORMAT_DXT3(3)// ＤＸＴ３
#define DX_BASEIMAGE_FORMAT_DXT4(4)// ＤＸＴ４
#define DX_BASEIMAGE_FORMAT_DXT5(5)// ＤＸＴ５
#define DX_BASEIMAGE_FORMAT_BC7_UNORM(6)// ＢＣ７ UNORM
#define DX_BASEIMAGE_FORMAT_BC7_UNORM_SRGB(7)// ＢＣ７ UNORM SRGB
#define DX_BASEIMAGE_FORMAT_PLATFORM0(8)// プラットフォーム依存フォーマット０
#define DX_BASEIMAGE_FORMAT_PLATFORM1(9)// プラットフォーム依存フォーマット１
#define DX_BASEIMAGE_FORMAT_PLATFORM2(10)// プラットフォーム依存フォーマット２
#define DX_BASEIMAGE_FORMAT_PLATFORM3(11)// プラットフォーム依存フォーマット３
#define DX_BASEIMAGE_FORMAT_YUV(12)// ＹＵＶ
*/


// ムービーのサーフェスモード
#define DX_MOVIESURFACE_NORMAL(0)
#define DX_MOVIESURFACE_OVERLAY(1)
#define DX_MOVIESURFACE_FULLCOLOR(2)

/*
// SetUserScreenImage で渡す画面のピクセルフォーマット
#define DX_USER_SCREEN_PIXEL_FORMAT_R5G6B5(0)// R5G6B5( ＤＸライブラリの描画関数も使用できます( ソフトウェアレンダリングモード相当 ) )
#define DX_USER_SCREEN_PIXEL_FORMAT_R5G5B5X1(1)// R5G5B5X1( ＤＸライブラリの描画関数は使用できなくなります )
#define DX_USER_SCREEN_PIXEL_FORMAT_X1R5G5B5(2)// X1R5G5B5( ＤＸライブラリの描画関数は使用できなくなります )
#define DX_USER_SCREEN_PIXEL_FORMAT_X8B8G8R8(3)// X8B8G8R8( ＤＸライブラリの描画関数は使用できなくなります )
#define DX_USER_SCREEN_PIXEL_FORMAT_X8R8G8B8(4)// X8R8G8B8( ＤＸライブラリの描画関数も使用できます( ソフトウェアレンダリングモード相当 ) )
#define DX_USER_SCREEN_PIXEL_FORMAT_NUM(5)
*/

// ウインドウの奥行き位置設定タイプ
#define DX_WIN_ZTYPE_NORMAL(0)// 通常設定
#define DX_WIN_ZTYPE_BOTTOM(1)// 全てのウインドウの一番奥に配置する
#define DX_WIN_ZTYPE_TOP(2)// 全てのウインドウの一番手前に配置する
#define DX_WIN_ZTYPE_TOPMOST(3)// 全てのウインドウの一番手前に配置する( ウインドウがアクティブではないときも最前面に表示される )

// ツールバーのボタンの状態
#define TOOLBUTTON_STATE_ENABLE(0)// 入力可能な状態
#define TOOLBUTTON_STATE_PRESSED(1)// 押されている状態
#define TOOLBUTTON_STATE_DISABLE(2)// 入力不可能な状態
#define TOOLBUTTON_STATE_PRESSED_DISABLE(3)// 押されている状態で、入力不可能な状態
#define TOOLBUTTON_STATE_NUM(4)// ツールバーのボタンの状態の数

// ツールバーのボタンのタイプ
#define TOOLBUTTON_TYPE_NORMAL(0)// 普通のボタン
#define TOOLBUTTON_TYPE_CHECK(1)// 押すごとにＯＮ／ＯＦＦが切り替わるボタン
#define TOOLBUTTON_TYPE_GROUP(2)// 別の TOOLBUTTON_TYPE_GROUP タイプのボタンが押されるとＯＦＦになるタイプのボタン(グループの区切りは隙間で)
#define TOOLBUTTON_TYPE_SEP(3)// 隙間(ボタンではありません)
#define TOOLBUTTON_TYPE_NUM(4)// ツールバーのボタンのタイプの数

// 親メニューのＩＤ
#define MENUITEM_IDTOP(0xabababab)

// メニューに追加する際のタイプ
#define MENUITEM_ADD_CHILD(0)// 指定の項目の子として追加する
#define MENUITEM_ADD_INSERT(1)// 指定の項目と指定の項目より一つ上の項目の間に追加する

// メニューの横に付くマークタイプ
#define MENUITEM_MARK_NONE(0)// 何も付け無い
#define MENUITEM_MARK_CHECK(1)// チェックマーク
#define MENUITEM_MARK_RADIO(2)// ラジオボタン

// 文字変換タイプ定義
#define DX_NUMMODE_10(0)// １０進数
#define DX_NUMMODE_16(1)// １６進数
#define DX_STRMODE_NOT0(2)// 空きを０で埋めない
#define DX_STRMODE_USE0(3)// 空きを０で埋める


// SetKeyInputStringColor2 に渡す色変更対象を指定するための識別子
#define DX_KEYINPSTRCOLOR_NORMAL_STR(0)// 入力文字列の色
#define DX_KEYINPSTRCOLOR_NORMAL_STR_EDGE(1)// 入力文字列の縁の色
#define DX_KEYINPSTRCOLOR_NORMAL_CURSOR(2)// ＩＭＥ非使用時のカーソルの色
#define DX_KEYINPSTRCOLOR_SELECT_STR(3)// 入力文字列の選択部分( SHIFTキーを押しながら左右キーで選択 )の色
#define DX_KEYINPSTRCOLOR_SELECT_STR_EDGE(4)// 入力文字列の選択部分( SHIFTキーを押しながら左右キーで選択 )の縁の色
#define DX_KEYINPSTRCOLOR_SELECT_STR_BACK(5)// 入力文字列の選択部分( SHIFTキーを押しながら左右キーで選択 )の周りの色
#define DX_KEYINPSTRCOLOR_IME_STR(6)// ＩＭＥ使用時の入力文字列の色
#define DX_KEYINPSTRCOLOR_IME_STR_EDGE(7)// ＩＭＥ使用時の入力文字列の縁の色
#define DX_KEYINPSTRCOLOR_IME_STR_BACK(8)// ＩＭＥ使用時の入力文字列の周りの色
#define DX_KEYINPSTRCOLOR_IME_CURSOR(9)// ＩＭＥ使用時のカーソルの色
#define DX_KEYINPSTRCOLOR_IME_LINE(10)// ＩＭＥ使用時の変換文字列の下線の色
#define DX_KEYINPSTRCOLOR_IME_SELECT_STR(11)// ＩＭＥ使用時の選択対象の変換候補文字列の色
#define DX_KEYINPSTRCOLOR_IME_SELECT_STR_EDGE(12)// ＩＭＥ使用時の選択対象の変換候補文字列の縁の色
#define DX_KEYINPSTRCOLOR_IME_SELECT_STR_BACK(13)// ＩＭＥ使用時の選択対象の変換候補文字列の周りの色
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_STR(14)// ＩＭＥ使用時の変換候補ウインドウ内の文字列の色
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_STR_EDGE(15)// ＩＭＥ使用時の変換候補ウインドウ内の文字列の縁の色
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR(16)// ＩＭＥ使用時の変換候補ウインドウ内で選択している文字列の色
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR_EDGE(17)// ＩＭＥ使用時の変換候補ウインドウ内で選択している文字列の縁の色
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR_BACK(18)// ＩＭＥ使用時の変換候補ウインドウ内で選択している文字列の周りの色
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_EDGE(19)// ＩＭＥ使用時の変換候補ウインドウの縁の色
#define DX_KEYINPSTRCOLOR_IME_CONV_WIN_BACK(20)// ＩＭＥ使用時の変換候補ウインドウの下地の色
#define DX_KEYINPSTRCOLOR_IME_MODE_STR(21)// ＩＭＥ使用時の入力モード文字列の色(『全角ひらがな』等)
#define DX_KEYINPSTRCOLOR_IME_MODE_STR_EDGE(22)// ＩＭＥ使用時の入力モード文字列の縁の色
#define DX_KEYINPSTRCOLOR_NUM(23)

// 文字列入力処理の入力文字数が限界に達している状態で、文字列の末端部分で入力が行われた場合の処理モード
#define DX_KEYINPSTR_ENDCHARAMODE_OVERWRITE(0)// 文字数が限界に達している状態で文字列の末端で文字が入力された場合は、最後の文字を上書き( デフォルト )
#define DX_KEYINPSTR_ENDCHARAMODE_NOTCHANGE(1)// 文字数が限界に達している状態で文字列の末端で文字が入力された場合は、何も変化しない

// タッチパネルデータのツールタイプ
#define DX_TOUCHINPUT_TOOL_TYPE_UNKNOWN(0)// 不明
#define DX_TOUCHINPUT_TOOL_TYPE_FINGER(1)// 指
#define DX_TOUCHINPUT_TOOL_TYPE_STYLUS(2)// スタイラスペン
#define DX_TOUCHINPUT_TOOL_TYPE_MOUSE(3)// マウス
#define DX_TOUCHINPUT_TOOL_TYPE_ERASER(4)// 消しゴム

// フルスクリーン解像度モード定義
#define DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW(0)// 仮想フルスクリーンモード( 実際にはフルスクリーンモードにせず、ボーダーレスウィンドウをデスクトップ画面いっぱいに拡大して仮想的にフルスクリーンモードを実現するモード )
#define DX_FSRESOLUTIONMODE_DESKTOP(1)// モニターの画面モードをデスクトップ画面と同じにしてＤＸライブラリ画面を拡大して表示するモード
#define DX_FSRESOLUTIONMODE_NATIVE(2)// モニターの解像度をＤＸライブラリ画面の解像度に合わせるモード
#define DX_FSRESOLUTIONMODE_MAXIMUM(3)// モニターの解像度を最大にしてＤＸライブラリ画面を拡大して表示するモード

// フルスクリーン拡大モード定義
#define DX_FSSCALINGMODE_BILINEAR(0)// バイリニアモード( ピクセルが滲んでピクセルとピクセルの区切りがはっきりしない )
#define DX_FSSCALINGMODE_NEAREST(1)// 最近点モード( ピクセルが四角くくっきり表示される )

// SetGraphMode 戻り値定義
#define DX_CHANGESCREEN_OK(0)// 画面変更は成功した
#define DX_CHANGESCREEN_RETURN(-1)// 画面の変更は失敗し、元の画面モードに戻された
#define DX_CHANGESCREEN_DEFAULT(-2)// 画面の変更は失敗しデフォルトの画面モードに変更された
#define DX_CHANGESCREEN_REFRESHNORMAL(-3)// 画面の変更は成功したが、リフレッシュレートの変更は失敗した

// ストリームデータ読み込み処理コード簡略化関連
#define STTELL( st )((st)->ReadShred.Tell( (st)->DataPoint ))
#define STSEEK( st, pos, type )((st)->ReadShred.Seek( (st)->DataPoint, (pos), (type) ))
#define STREAD( buf, length, num, st )((st)->ReadShred.Read( (buf), (length), (num), (st)->DataPoint ))
#define STWRITE( buf, length, num, st )((st)->ReadShred.Write( (buf), (length), (num), (st)->DataPoint ))
#define STEOF( st )((st)->ReadShred.Eof( (st)->DataPoint ))
#define STCLOSE( st )((st)->ReadShred.Close( (st)->DataPoint ))

// ストリームデータ制御のシークタイプ定義
#define STREAM_SEEKTYPE_SET(SEEK_SET)
#define STREAM_SEEKTYPE_END(SEEK_END)
#define STREAM_SEEKTYPE_CUR(SEEK_CUR)

// グラフィックロード時のイメージタイプ
#define LOADIMAGE_TYPE_FILE(0)// イメージはファイルである
#define LOADIMAGE_TYPE_MEM(1)// イメージはメモリである
#define LOADIMAGE_TYPE_NONE(-1)// イメージは無い



#ifndef DX_NON_NETWORK

// HTTP エラー
#define HTTP_ERR_SERVER(0)// サーバーエラー
#define HTTP_ERR_NOTFOUND(1)// ファイルが見つからなかった
#define HTTP_ERR_MEMORY(2)// メモリ確保の失敗
#define HTTP_ERR_LOST(3)// 途中で切断された
#define HTTP_ERR_NONE(-1)// エラーは報告されていない

// HTTP 処理の結果
#define HTTP_RES_COMPLETE(0)// 処理完了
#define HTTP_RES_STOP(1)// 処理中止
#define HTTP_RES_ERROR(2)// エラー終了
#define HTTP_RES_NOW(-1)// 現在進行中

#endif // DX_NON_NETWORK