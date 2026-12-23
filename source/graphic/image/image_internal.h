#pragma once
#include <d3d12.h>
#include <memory>
#include <string>
#include <vector>
#include <wrl/client.h>

#include "../../system/handle/handle.h"
#include "../../system/handle/handle_internal.h"

#include "../graphic_internal.h"
#include "image.h"
#include "image_vs.h"
#include "image_ps.h"
#include "image_simple_ps.h"
#include "image_ps_1.h"
#include "image_ps_2.h"
#include "image_ps_3.h"
#include "image_ps_4.h"
#include "image_ps_5.h"
#include "image_ps_6.h"

// 1回のバッチで連続描画できる画像の上限( 1024 個 = 128KB。大きいと、積む領域が CPU キャッシュから溢れて、積むのが遅くなる )
const UINT MaxImageInstanceCount = 1024;

// 1フレーム分のバッファの大きさ(画像の個数)。使い方は primitive_internal.h の MaxFrame~ と同じ
const UINT MaxFrameImageInstanceCount = 65536;

// 画像1枚分の描画パラメータ(インスタンスバッファに積む。回転等の計算はGPU側で行う)
struct ImageInstanceData
{
	// instData0
	float PosX, PosY, SizeX, SizeY;
	// instData1
	float CenterX, CenterY, ExRateX, Angle;
	// instData2
	float FlipX, FlipY, Alpha, ExRateY;
	// instData3( テクスチャ全体を 0〜1 とした割合 )
	float UvLeft, UvTop, UvWidth, UvHeight;
	// instData4( 明るさは 0〜1、DrawMode は DX_DRAWMODE_* の値 )
	float BrightRed, BrightGreen, BrightBlue, DrawMode;
	// instData5( BlendType：0 なし、1 通常、2 ワイプ、3 α。IgnoreTexAlpha：1 なら、テクスチャのαを無視する )
	float BlendType, BlendParam0, BlendParam1, IgnoreTexAlpha;
	// instData6( ブレンド画像の左上の画面座標と、大きさ(px) )
	float BlendOriginX, BlendOriginY, BlendWidth, BlendHeight;
	// instData7( ブレンド画像の、テクスチャ内の矩形。0〜1 )
	float BlendUvLeft, BlendUvTop, BlendUvWidth, BlendUvHeight;
};

// 画像の読み込み元( 本家の IMAGEDATA_READBASE。デフォルトの復元で、ここから読み直す )。派生ハンドルは、元と同じものを共有する
struct GraphicImageReadBase
{
	// ファイルから読み込んだ場合のフルパス( メモリからの場合は空 )
	std::string FileName;
	// メモリから読み込んだ場合の、ファイルイメージの控え
	std::vector<unsigned char> MemImage;
	// 読み込んだときの設定
	bool ReverseFlag;
	bool ConvertPremultipliedAlpha;
};

// 読み込んだ画像1枚分の情報
// ( ハンドルテーブル(DX_HANDLETYPE_GRAPH)が std::calloc で確保するため、メンバの既定値は効かない。
//   初期値が 0 でないものは GraphicHandle_Initialize(image_init.cpp)で設定する )
struct GraphicHandleData
{
	// 共通ヘッダ(必ず先頭)
	HandleInfo Info;

	Microsoft::WRL::ComPtr<ID3D12Resource> Texture;
	D3D12_GPU_DESCRIPTOR_HANDLE SrvGpuHandle;
	int Width;
	int Height;

	// DerivationGraph / LoadDivGraph で作った「派生ハンドル」の場合のみ使用( Texture は元のハンドルと共有 )
	// Width、Height は派生ハンドル自身の大きさ。TexWidth、TexHeight は共有しているテクスチャ全体の大きさ
	// ( 派生ハンドルでなければ 0。そのときは Width、Height がテクスチャ全体の大きさ )
	int TexWidth;
	int TexHeight;
	// テクスチャ内での左上の位置(px)。派生ハンドルでなければ 0
	int SrcX;
	int SrcY;
	// float で切り出した派生ハンドル( LoadDivGraphF 系、本家の IsFloat )の場合のみ使用。
	// IsFloat が false のときは、上の整数の値が、そのまま float の値になる( GraphicHandle_Get～F で取る )
	bool  IsFloat;
	float SrcXF;
	float SrcYF;
	float WidthF;
	float HeightF;

	// MakeScreenで作成した「描画対象にできるグラフィックハンドル」の場合のみ使用
	// MakeScreen の画面の形式( それ以外の画像は RGBA8。calloc で 0 のとき RGBA8 )
	ScreenFormat Format;
	// マルチサンプルの画面( Samples が 2 以上 )の場合のみ使用。
	// 描画は MsTexture( マルチサンプル、RTV もこちら )に行い、画像として読むときや GetPixel、コピーの前に、
	// Texture( 通常のテクスチャ )へ変換( Resolve )する。Texture の状態( CurrentState )は、普段は PIXEL_SHADER_RESOURCE のまま
	Microsoft::WRL::ComPtr<ID3D12Resource> MsTexture;
	// 0 か 1:マルチサンプルなし。2、4、8:マルチサンプルの画面
	int Samples;
	// MsTexture に、まだ Texture へ変換していない描画があるか
	bool MsDirty;
	bool IsScreen;
	// MakeScreen の UseAlphaChannel( 画面の保存で、αを書くか )
	bool ScreenHasAlpha;
	D3D12_CPU_DESCRIPTOR_HANDLE ScreenRtvHandle;
	// RTVヒープ内のスロット番号(削除時に g_ScreenRtvUsed へ返却する)
	UINT ScreenRtvIndex;
	// Zバッファ( 深度バッファ )。使う設定になったとき、または ClearDrawScreenZBuffer で、初めて作る。作ってあるときだけ有効
	// ( DSV は、画面用 DSV ヒープの「1 + ScreenRtvIndex」番。サンプル数は、画面と同じ )
	Microsoft::WRL::ComPtr<ID3D12Resource> DepthTexture;
	// 専用のZバッファを持つか( MakeScreen で、作成設定のとおりに決まる。SetUseGraphZBuffer で変えられる )
	// 持たない画面は、Zバッファを使うとき、SetDrawZBuffer で指定した画像か、裏画面のものを使う( 本家と同じ )
	bool ZBufferFlag;
	// 専用のZバッファの形式( 0：16ビット、1：24ビット、2：32ビット。calloc で 0 のとき 16 ビット )
	int ZBufferFormat;
	D3D12_RESOURCE_STATES CurrentState;
	// 読み込み元( MakeGraph、MakeScreen の画像は、空 )と、このハンドルの左上の、読み込み元の画像内の位置
	std::shared_ptr<const GraphicImageReadBase> ReadBase;
	int UseBaseXI;
	int UseBaseYI;
	// 作ったときの透過色( 0xRRGGBB )と、ブレンド画像かどうか( 本家と同じく、復元でも、この値を使う )
	int TransColor;
	bool BlendGraphFlag;
};

// 派生ハンドルの位置と大きさを float で得る( 整数の派生ハンドルは、整数の値を float にして返す )
inline float GraphicHandle_GetSrcXF(const GraphicHandleData& h) { return h.IsFloat ? h.SrcXF : (float)h.SrcX; }
inline float GraphicHandle_GetSrcYF(const GraphicHandleData& h) { return h.IsFloat ? h.SrcYF : (float)h.SrcY; }
inline float GraphicHandle_GetWidthF(const GraphicHandleData& h) { return h.IsFloat ? h.WidthF : (float)h.Width; }
inline float GraphicHandle_GetHeightF(const GraphicHandleData& h) { return h.IsFloat ? h.HeightF : (float)h.Height; }

// 画像ハンドルの管理テーブルを取得する(種類は DX_HANDLETYPE_GRAPH。GraphicImage_Init で初期化する)
HandleTable* GraphicImage_GetTable();

// 画像ハンドルのデータを取得する。無効なハンドルなら nullptr
// ( DeleteGraph 済みのハンドルや、種類の違うハンドルも nullptr になる )
GraphicHandleData* GraphicImage_Find(int GrHandle);

// ---- 画像描画用(インスタンシング) ----
extern Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pImageRootSignature;
// 画像描画用の描画設定(PSO)を取得する。形式・サンプル数ごとに、初めて使うときに作って、使い回す( 失敗したら nullptr )
// ZKey が 0 以外なら、Zバッファを使う PSO( DrawSetting_GetZKey2D の値 )。DepthFormat は、Zバッファの形式( 0：16ビット、1：24ビット、2：32ビット )
ID3D12PipelineState* GraphicImage_GetPSO(int Blend, ScreenFormat Format, int Samples, unsigned long long ZKey = 0, int DepthFormat = 0, bool Simple = false);
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pImageInstanceVB;
// 今フレームで使った個数
extern UINT g_ImageInstanceVBUsed;

// SRV用ディスクリプタヒープ(全LoadGraph/MakeScreenで共有、最大枚数は仮で決め打ち)
extern const UINT MaxTextureCount;
extern Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapSRV;
extern UINT g_SrvDescriptorSize;



// テクスチャアップロード用の一時コマンドリスト・アロケータ(LoadGraph専用)
extern Microsoft::WRL::ComPtr<ID3D12CommandAllocator> g_pUploadCmdAllocator;
extern Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> g_pUploadCmdList;
extern Microsoft::WRL::ComPtr<ID3D12Fence> g_pUploadFence;
extern HANDLE g_UploadFenceEvent;
extern UINT64 g_UploadFenceValue;



// 画像のインスタンスは、アップロード用バッファ( Map したまま )に直接書く。書き込み専用なので、読み返さない
extern ImageInstanceData* g_pImageInstanceMapped;
// 今のバッチに積んだ個数( 書く場所は g_ImageInstanceVBUsed の続き )
extern UINT g_ImageInstanceCount;




// メモリ上の画像ファイルイメージから、グラフィックハンドルを作る( LoadGraph と同じ扱い )。失敗は -1
int GraphicImage_CreateFromMemory(const void* FileImage, int FileImageSize);

// 画像アセット管理の初期化・終了(dx12lib.cppから呼ぶ)
int  GraphicImage_Init();
void GraphicImage_End();

// 全LoadGraph/MakeScreenで共有しているSRVディスクリプタヒープを取得する
// ( graphic.cppがバッチ描画発行時にディスクリプタヒープをバインドするために使う )
ID3D12DescriptorHeap* GraphicImage_GetSrvHeap();

// MakeScreenで作成した「描画対象にできるグラフィックハンドル」の情報を取得する
// ( GrHandleがMakeScreenで作成した画面でない場合はfalseを返す。出力引数はnullptrでも可 )
bool GraphicImage_GetScreenTarget(int GrHandle, ID3D12Resource** ppResource,
	D3D12_CPU_DESCRIPTOR_HANDLE* pRtvHandle, int* pWidth, int* pHeight);
// MakeScreenの画面をレンダーターゲット状態に遷移させる(screen.cppのClearDrawScreenから呼ぶ)
void GraphicImage_TransitionScreenToRenderTarget(int GrHandle);
// MakeScreenの画面をシェーダーリソース状態に遷移させる(画像として使う直前に呼ぶ)
void GraphicImage_TransitionScreenToShaderResource(int GrHandle);
// 検索済みのハンドルデータを渡す版( 描画のたびに呼ばれる。ハンドルの再検索を避ける )
void GraphicImage_TransitionScreenToShaderResourceP(int GrHandle, GraphicHandleData* pHandle);

// 画像の自由変形描画の本体( 頂点は、左上、右上、右下、左下の順 )。SrcRect が NULL なら画像全体、あれば { SrcX, SrcY, Width, Height }
// image_draw_rect.cpp
int GraphicImage_DrawModi(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int GrHandle, int TransFlag, const int* SrcRect);


// 画像のテクスチャの一部を、RGBA( 1画素 4 バイト、R,G,B,A の順 )の画素で書き換える( 文字のキャッシュ用 )
// ( 画像として読める状態のテクスチャを、一時的にコピー先の状態にして書き込む。GPU の書き込み完了まで待つ。
//   X、Y、Width、Height は画像内の範囲( px )。SrcPitch は、元の画素の1行のバイト数。失敗で -1 )
int GraphicImage_UpdateRegion(int GrHandle, int X, int Y, int Width, int Height, const unsigned char* Rgba, int SrcPitch);

// 画像を RGBA8 で読み込む( 反転・透過色・ブレンド画像・乗算済みα の処理まで済み )。戻り値は stbi_image_free で解放する。失敗は nullptr
unsigned char* GraphicImage_LoadPixels(const char* FileName, bool Reverse, const void* FileImage, int FileImageSize, int* pWidth, int* pHeight);

// 読み込み元を作る( 今の読み込み設定を控える )。FileImage が nullptr なら、FileName のファイル。控えない設定なら nullptr
std::shared_ptr<const GraphicImageReadBase> GraphicImage_MakeReadBase(const char* FileName, bool Reverse, const void* FileImage, int FileImageSize);
// 今の透過色とブレンド画像の設定を、ハンドルに控える
void GraphicImage_SetCreateColorInfo(GraphicHandleData* pHandle);
// ハンドルの透過色とブレンド画像の設定で、画素を読む( 透過色を使うかと、乗算済みαは今の設定。本家の Reload と同じ )
unsigned char* GraphicImage_LoadHandlePixels(const GraphicHandleData& Handle, const char* FileName, bool Reverse, const void* FileImage, int FileImageSize, int* pWidth, int* pHeight);
// 読み込み元から画素を読み直す( 透過色の色とブレンド画像はハンドルの値、透過色を使うかは今の設定。本家と同じ )。戻り値は stbi_image_free で解放する。失敗は nullptr
unsigned char* GraphicImage_LoadReadBasePixels(const GraphicHandleData& Handle, int* pWidth, int* pHeight);

// ---- ポリゴン描画用( DrawPolygon 系。image_polygon.cpp ) ----
// 頂点1つ分( 頂点バッファにそのまま積む。44 バイト )
struct PolyVertex
{
	// 画面の座標( px )と、Z 値
	float x, y, z;
	// テクスチャ座標( 0〜1。テクスチャ全体に対する値 )
	float u, v;
	// 頂点の色( 0〜1 )。明るさ( SetDrawBright )と α は、積むときに掛けてある
	float r, g, b, a;
	// 1：テクスチャのαを無視する( TransFlag 偽 )
	float ignoreTexAlpha;
	// DX_DRAWMODE_* の値
	float drawMode;
};
// 1回のバッチの上限
const UINT MaxPolyBatchVertexCount = 65535;
// 1フレーム分のバッファの大きさ( 頂点の個数 )
const UINT MaxFramePolyVertexCount = 524288;
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pPolyVB;
// 今フレームで使った個数
extern UINT g_PolyVBUsed;
// 今溜めている頂点( 三角形のリスト )
extern std::vector<PolyVertex> g_PolyVertices;
// 今のバッチの画像の SRV
extern D3D12_GPU_DESCRIPTOR_HANDLE g_BatchPolySrv;
// 画像なしの描画に使う白い画像が、今あるか( GetGraphNum で数から除く )
bool GraphicPoly_HasWhiteImage();
// 積み済みの頂点( 三角形のリスト )を、画像 GrHandle を貼ってそのまま積む( TransFlag は真 )。積めたら 0、画像が無いなら -1
int GraphicPoly_PushTriangles(int GrHandle, const PolyVertex* Vertices, size_t VertexNum);
// LoadPauseGraph の画像を、ウィンドウに出す( 本家の DrawBackGraph )。出せたら 0、画像が無いか出せないなら -1
int GraphicImage_DrawPauseGraph();
// LoadPauseGraph の画像があって、アプリが非アクティブなら、ScreenFlip を取りやめる( TRUE )
int GraphicImage_PauseGraphFlipCancel();
// ProcessMessage から呼ぶ：非アクティブになったとき、また、非アクティブの間に再描画が必要になったとき( SetAlwaysRunFlag が FALSE で最小化されていない )に、画像を出す
void GraphicImage_PauseGraphUpdate();
// ポリゴン描画用の描画設定(PSO)を取得する( 作り方は GraphicImage_GetPSO と同じ )
ID3D12PipelineState* GraphicPoly_GetPSO(int Blend, ScreenFormat Format, int Samples, unsigned long long ZKey = 0, int DepthFormat = 0, int Cull = 0);

// 画像描画用のバッチに矩形を積む(image_draw.cppから呼ぶ)
// ( 直前と同じテクスチャ・同じブレンド設定の場合は自動的に1回のDrawInstancedにまとめられる。
//   回転・拡縮・平行移動の計算はCPUでは行わず、頂点シェーダー側でインスタンス単位に行う )
// ( 同じテクスチャなら、SRV が別のハンドルでも1回の DrawInstanced にまとめる。
//   uvRect は { 左, 上, 幅, 高さ }( テクスチャ全体を 0〜1 とした割合 ) )
void Graphic_PushImageQuad(ID3D12Resource* pTexture, D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, bool transFlag, float globalAlpha,
	float x, float y, float width, float height,
	bool flipX, bool flipY, float centerX, float centerY, float exRateX, float exRateY, float angle,
	const float uvRect[4]);

// 画像描画用のバッチに、自由変形の1枚を積む( image_draw.cpp から呼ぶ )
// ( 頂点は、左上、右上、右下、左下の順。cells は 1辺のマス数( 1:三角形2枚、それ以上:格子に分けて描く )。
//   1枚あたりの頂点数が変わるときは、バッチを区切る )
void Graphic_PushImageModi(ID3D12Resource* pTexture, D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, bool transFlag, float globalAlpha,
	const float xy[8], int cells, const float uvRect[4]);

// 「次に作る画像」に効く作成設定( SetCreate~ 系の関数で保存する。既定値はすべて 0 / FALSE。本家と同じ )
struct GraphicCreateSetting
{
	// SetCreateGraphColorBitDepth( 0:既定 )
	int ColorBitDepth;
	// SetCreateDrawValidGraphChannelNum( 0 か 4:RGBA、1:R、2:RG )
	int DrawValidChannelNum;
	// SetDrawValidFloatTypeGraphCreateFlag( TRUE:浮動小数点型 )
	int DrawValidFloatType;
	// SetCreateDrawValidGraphMultiSample の Samples( 最大 16 )
	int DrawValidMSSamples;
	// 同 Quality
	int DrawValidMSQuality;
	// SetDrawValidGraphCreateZBufferFlag( 0：専用のZバッファを作る( 既定 )、1：作らない。本家と同じく、反転して持つ )
	int NotDrawValidCreateZBuffer;
	// SetCreateDrawValidGraphZBufferBitDepth( 0：既定( 16 ) )
	int DrawValidZBufferBitDepth;
};
const GraphicCreateSetting* GraphicImage_GetCreateSetting();

// VERTEX2D の配列を描く( DrawPolygon2D 系と DrawPrimitive2D 系の共通の処理。graphic/image/image_polygon.cpp )
int PolyDraw2D(const VERTEX2D* VertexArray, int VertexNum, const void* IndexArray, bool Index32, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag);

// 描画の種類( 本家の RENDER_BLEND_TYPE )に合った、ピクセルシェーダーを返す
static inline D3D12_SHADER_BYTECODE GraphicImage_SelectPS(int Blend)
{
	switch (Graphic_GetBlendRenderType(Blend))
	{
	case 1: return { g_ImagePS1, sizeof(g_ImagePS1) };
	case 2: return { g_ImagePS2, sizeof(g_ImagePS2) };
	case 3: return { g_ImagePS3, sizeof(g_ImagePS3) };
	case 4: return { g_ImagePS4, sizeof(g_ImagePS4) };
	case 5: return { g_ImagePS5, sizeof(g_ImagePS5) };
	case 6: return { g_ImagePS6, sizeof(g_ImagePS6) };
	default: return { g_ImagePS, sizeof(g_ImagePS) };
	}
}


