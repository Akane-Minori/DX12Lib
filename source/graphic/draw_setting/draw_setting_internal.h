#pragma once

#include "../../system/handle/handle_internal.h"
#include <map>
#include <tuple>
#include <vector>
#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>

// 現在のブレンドモードを取得する(内部専用、primitive.cpp/image_draw.cppから呼ぶ)
int DrawSetting_GetBlendMode();
// 現在のブレンドパラメータ(0~255)を取得する(内部専用)
int DrawSetting_GetBlendParam();
// 実際に使うブレンドの種類( RenderBlend_* )を決める( 内部専用 )。SrcHasAlpha：描く元にαがある( 画像の TransFlag など )
int DrawSetting_GetRenderBlend(bool SrcHasAlpha);
// 頂点のα値( 0〜1 )を取得する( 内部専用 )。NOBLEND 以外は BlendParam / 255、NOBLEND は 1
float DrawSetting_GetBlendAlpha();
// アルファテストの状態を取得する( 内部専用 )。0：テストしない、それ以外：( モード << 8 ) | 値
int DrawSetting_GetAlphaTestKey();
// 画像・ポリゴン用：アルファテストのキーに、SetIgnoreDrawGraphColor( 画像の RGB を無視する )を 16 ビット目として足したもの( 内部専用 )
int DrawSetting_GetTextureKey(int RenderBlend, bool BlendImage = false);

// Zバッファの設定( 内部専用 )
struct DrawSettingZBuffer
{
	int Enable2D, Write2D, CmpType2D, Bias2D;
	int Enable3D, Write3D, CmpType3D, Bias3D;
	float DrawZ;
	int ReversedZ;
};
void DrawSetting_GetZBuffer(DrawSettingZBuffer* Setting);
// Zバッファを使う設定になっているか( 有効か書き込みが、2D か 3D のどちらかで TRUE )。深度バッファを作るかの判断に使う
bool DrawSetting_UseZBuffer();
// 2D描画のZバッファの状態を、1 つの値にまとめる( 0：使わない。有効が FALSE のときも 0 )。PSO を選ぶのに使う
unsigned long long DrawSetting_GetZKey2D();
// まとめた値を戻す( 比較モードが範囲外なら LESSEQUAL )
void DrawSetting_DecodeZKey(unsigned long long Key, bool* Write, int* CmpType, int* Bias);

// ToZBuffer 系関数の前後で、描画の設定を切り替える( 内部専用、image_zbuffer.cpp と primitive_zbuffer.cpp から呼ぶ )
// Begin：今の設定を保存して、Zバッファに白を書く設定にする( DrawZ は MASK なら 0.0、それ以外は 0.9。ブレンドは DESTCOLOR 255、アルファテストは GREATER 0、Z書き込み ON、比較 ALWAYS )
// End：Begin で保存した設定に戻す。Begin と End は組で呼ぶ( 入れ子にしない )
void DrawSetting_ZBufferDrawBegin(int WriteZMode);
void DrawSetting_ZBufferDrawEnd();

// 背景色を取得する(内部専用、ClearDrawScreen から呼ぶ。不要な値には nullptr を渡せる)
void DrawSetting_GetBackgroundColor(int* Red, int* Green, int* Blue, int* Alpha);
// 描画可能領域を取得する(内部専用)。描画先全体のままなら false を返す
bool DrawSetting_GetDrawArea(RECT* Rect);
// 描画可能領域を、描画先全体に戻す(内部専用、SetDrawScreen から呼ぶ)
void DrawSetting_ResetDrawArea();

// 明るさを取得する(内部専用、図形の色と画像の描画から呼ぶ)。値は 0〜255
void DrawSetting_GetBright(int* Red, int* Green, int* Blue);
// 描画モードを取得する(内部専用、画像の描画から呼ぶ)
int DrawSetting_GetDrawMode();
// 画像描画に渡す 4 つの値( 明るさ RGB は 0〜1、描画モード )
const float* DrawSetting_GetImageColor();

// ブレンド画像の設定( SetBlendGraphParam など )
struct BlendGraphSetting
{
	// ブレンド画像のハンドル
	int Handle;
	// DX_BLENDGRAPHTYPE_*
	int Type;
	// NORMAL：合成の割合。WIPE：境界位置
	int Param0;
	// WIPE：境界幅
	int Param1;
	// 起点座標
	int X;
	int Y;
	// DX_BLENDGRAPH_POSMODE_*
	int PosMode;
};
// ブレンド画像が設定されていれば true( 内部専用、画像の描画から呼ぶ )
bool DrawSetting_GetBlendGraph(BlendGraphSetting* Setting);
// 設定を、そのまま入れ替える( DrawBlendGraph が、描いたあとに元へ戻すために使う )
void DrawSetting_GetBlendGraphRaw(BlendGraphSetting* Setting);
void DrawSetting_SetBlendGraphRaw(const BlendGraphSetting& Setting);

// Zバッファの設定の値( 設定する関数は draw_setting.cpp と 3d/polygon/polygon.cpp。2D と 3D は別々に持つ。定義は draw_setting.cpp。3D の値は 3d/3d_internal.h )
extern int g_ZEnable2D, g_ZWrite2D, g_ZCmpType2D, g_ZBias2D;
extern int g_ReversedZ;

#define SHADER_TEXTURE_STAGE_NUM 16		// 本家の USE_TEXTURESTAGE_NUM

struct ShaderData
{
	HandleInfo Info;
	int Type;								// DX_SHADERTYPE_VERTEX か DX_SHADERTYPE_PIXEL
	std::vector<unsigned char>* Code;		// シェーダーのバイトコード
};

// シェーダー描画の指定。0 は未指定( 本家の UserShaderRenderInfo )
struct ShaderRenderInfo
{
	int VertexShaderHandle;
	int PixelShaderHandle;
	int TextureGraphHandle[SHADER_TEXTURE_STAGE_NUM];
};

extern ShaderRenderInfo g_ShaderRenderInfo;

// 無効なハンドルなら nullptr( 非同期読み込み中は待つ )
ShaderData* Shader_Find(int ShaderHandle);

// ---- ToShader 系の PSO( 2D と 3D で共通の保存場所 ) ----
// PSO を選ぶ値( 中身は、作る側( 2D、3D )が決める )
typedef std::tuple<int, int, int, int, unsigned long long, int, int> ShaderPsoKey;

// VS と PS の組。作った PSO を持つ
struct ShaderProgram
{
	int Use2DFlag;
	std::vector<unsigned char> VS, PS;
	std::map<ShaderPsoKey, Microsoft::WRL::ComPtr<ID3D12PipelineState>> Pso;	// 作れなかった組は nullptr を持つ
};

// 今使う組。指定が足りないとき、SetUsePSO の PSO が 2D と 3D で合わないときは nullptr
ShaderProgram* Shader_CurrentProgram(int Use2DFlag);
void Shader_ProgramInitialize();							// PolygonShader_Initialize から
void Shader_ReleaseRetired(unsigned int FrameSlot);			// PolygonShader_ReleaseRetired から
// LoadPSO 系の読み込み時に、今の設定で PSO を作る( 3D。定義は polygon_shader.cpp )
bool PolygonShader_Prebuild(ShaderProgram& Program, int PrimitiveType);

int Shader_Initialize();	// DX12Lib_Init から呼ぶ
void Shader_Terminate();	// DX12Lib_End から呼ぶ

