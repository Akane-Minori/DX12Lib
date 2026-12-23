// 3D のカメラと、変換行列( 本家の DxGraphics の「カメラ関数」 )
// 式は本家のまま。足す順、掛ける順を変えない。
// ( まだ 3D の描画が無いので、3D の行列を変えたときに、溜まっている描画を出す処理は入れていない。2D の行列は出す )

#pragma fp_contract(off)

#include <cmath>
#include <cstring>
#include "camera.h"
#include "camera_internal.h"
#include "../../../system/math/math.h"
#include "../../draw_setting/draw_setting_internal.h"
#include "../../screen/screen.h"
#include "../../graphic_internal.h"

#define CAMERA_PI			(3.1415926535897932384626433832795 )
#define DEFAULT_FOV			(60.0F * 3.1415926535897932384626433832795F / 180.0F)
#define DEFAULT_TAN_FOV_HALF	(0.57735026918962576450914878050196F)
#define DEFAULT_NEAR		(0.0F)
#define DEFAULT_FAR			(20000.0F)
#define FOV					(60.0 * CAMERA_PI / 180.0)
#define FARZ				(1000.0)
#define TAN_FOV_HALF		(0.52359877559829887307710723054658)
#define CAMERA_SETUPTYPE_POS_TARG		0
#define CAMERA_SETUPTYPE_POS_TARG_UP	1
#define CAMERA_SETUPTYPE_POS_ANGLE		2
#define CAMERA_SETUPTYPE_MATRIX			3
#define CLIP_XP (0x01)
#define CLIP_XM (0x02)
#define CLIP_YP (0x04)
#define CLIP_YM (0x08)
#define CLIP_ZP (0x10)
#define CLIP_ZM (0x20)

struct CameraDrawSetting
{
	int DrawSizeX, DrawSizeY;				// 描画先の大きさ
	struct { float left, top, right, bottom; } DrawAreaF;
	struct { long left, top, right, bottom; } DrawArea;
	float Draw3DScale;
	int UseReversedZFlag;
	int UseRightHandClippingProcess;
	int ProjectionMatrixMode;				// 0：遠近法  1：正射影  2：行列を直接指定
	double ProjNear, ProjFar, ProjDotAspect, ProjFov, ProjSize;
	MATRIX_D ProjMatrix;
	MATRIX_D WorldMatrix, ViewMatrix, ProjectionMatrix, ViewportMatrix;
	MATRIX WorldMatrixF, ViewMatrixF, ProjectionMatrixF, ViewportMatrixF;
	MATRIX_D Direct3DViewportMatrix;
	MATRIX Direct3DViewportMatrixF;
	int ValidBlend3DMatrix, ValidInverseBlend3DMatrix;
	int ValidConvScreenPosToWorldPosMatrix;
	MATRIX_D ConvScreenPosToWorldPosMatrix;
	MATRIX_D WorldViewMatrix, ViewProjectionViewportMatrix, Blend3DMatrix, InverseBlend3DMatrix;
	MATRIX Blend3DMatrixF, InverseBlend3DMatrixF;
	MATRIX_D BillboardMatrix;
	MATRIX BillboardMatrixF;
	VECTOR_D ViewClipPos[2][2][2];
	DOUBLE4 ClippingPlane[6];
};
struct CameraSetting
{
	int SetupType;
	VECTOR_D Position, Target, Up;
	double HRotate, VRotate, TRotate;
	double ScreenCenterX, ScreenCenterY;
	MATRIX_D Matrix;
};

static CameraDrawSetting g_Draw;
static CameraSetting g_Camera;
// 行列を設定するたびに増える番号
static unsigned int g_MatrixSerial = 0;

unsigned int Camera_GetMatrixSerial() { return g_MatrixSerial; }
// SetTransformTo2D の行列
static int g_Valid2DMatrix = FALSE;
static MATRIX g_2DMatrix;

static VECTOR_D VGetD(double x, double y, double z) { VECTOR_D r = { x, y, z }; return r; }
static VECTOR_D VConvFtoD(VECTOR v) { return VGetD(v.x, v.y, v.z); }
static VECTOR VConvDtoF(VECTOR_D v) { return VGet((float)v.x, (float)v.y, (float)v.z); }
static VECTOR_D VSubD(VECTOR_D a, VECTOR_D b) { return VGetD(a.x - b.x, a.y - b.y, a.z - b.z); }
static VECTOR_D VScaleD(VECTOR_D a, double s) { return VGetD(a.x * s, a.y * s, a.z * s); }
static VECTOR_D VCrossD(VECTOR_D a, VECTOR_D b) { return VGetD(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static VECTOR_D VNormD(VECTOR_D In)
{
	const double Square = In.x * In.x + In.y * In.y + In.z * In.z;
	if (Square < 0.000000001) return VGetD(-1.0, -1.0, -1.0);
	const double Size = sqrt(Square);
	return VGetD(In.x / Size, In.y / Size, In.z / Size);
}
static void SinCosD(double Angle, double* Sin, double* Cos) { *Sin = sin(Angle); *Cos = cos(Angle); }
static void CreateNormalizePlaneD(DOUBLE4* Plane, VECTOR_D* Position, VECTOR_D* Normal)
{
	const double fDiv = Normal->x * Normal->x + Normal->y * Normal->y + Normal->z * Normal->z;
	if (fDiv < 0.000000001)
	{
		Plane->x = -1.0;
		Plane->y = -1.0;
		Plane->z = -1.0;
		Plane->w = -1.0;
	}
	else
	{
		const double fTemp = sqrt(fDiv);
		Plane->x = Normal->x / fTemp;
		Plane->y = Normal->y / fTemp;
		Plane->z = Normal->z / fTemp;
		Plane->w = -(Plane->x * Position->x + Plane->y * Position->y + Plane->z * Position->z);
	}
}

// 描画先の大きさと、描画可能領域を取り込む
static void SyncDrawTarget()
{
	int w = 0, h = 0;
	if (GetDrawScreenSize(&w, &h) != 0) { w = 0; h = 0; }
	RECT r;
	if (!DrawSetting_GetDrawArea(&r)) { r.left = 0; r.top = 0; r.right = w; r.bottom = h; }
	g_Draw.DrawSizeX = w;
	g_Draw.DrawSizeY = h;
	g_Draw.DrawArea.left = r.left;     g_Draw.DrawAreaF.left = (float)r.left;
	g_Draw.DrawArea.top = r.top;       g_Draw.DrawAreaF.top = (float)r.top;
	g_Draw.DrawArea.right = r.right;   g_Draw.DrawAreaF.right = (float)r.right;
	g_Draw.DrawArea.bottom = r.bottom; g_Draw.DrawAreaF.bottom = (float)r.bottom;
}

// Direct3D が自動で適用するビューポート行列( 本家は SetDrawArea で作る。こちらは取得するときに作る )
static void RefreshAPIViewportMatrix()
{
	SyncDrawTarget();
	CreateViewportMatrixD(&g_Draw.Direct3DViewportMatrix,
		(double)(g_Draw.DrawArea.right - g_Draw.DrawArea.left) / 2.0 + g_Draw.DrawArea.left,
		(double)(g_Draw.DrawArea.bottom - g_Draw.DrawArea.top) / 2.0 + g_Draw.DrawArea.top,
		(double)(g_Draw.DrawArea.right - g_Draw.DrawArea.left),
		(double)(g_Draw.DrawArea.bottom - g_Draw.DrawArea.top));
	ConvertMatrixDtoF(&g_Draw.Direct3DViewportMatrixF, &g_Draw.Direct3DViewportMatrix);
}

static void Graphics_DrawSetting_RefreshProjectionMatrix( void );
static void Graphics_DrawSetting_RefreshBlend3DTransformMatrix( void );
static int Graphics_DrawSetting_SetTransformToProjection_Direct( const MATRIX_D *Matrix );
static void Graphics_Camera_CalcCameraRollViewMatrix( void );
static int Graphics_Camera_CheckCameraViewClip_Box_PosDim( VECTOR *CheckBoxPos );
static int Graphics_Camera_CheckCameraViewClip_Box_PosDimD( VECTOR_D *CheckBoxPos );

// ---- 内部の関数 --------------------------------------------------------------------------------

static void Graphics_DrawSetting_RefreshProjectionMatrix( void )
{
	SyncDrawTarget() ;
	double Aspect = 1.0 ;

	if( g_Draw.ProjectionMatrixMode != 2 )
	{
		Aspect = ( double )g_Draw.DrawSizeY / ( double )g_Draw.DrawSizeX * g_Draw.ProjDotAspect ;
	}

	switch( g_Draw.ProjectionMatrixMode )
	{
	case 0 :	// 遠近法
		CreatePerspectiveFovMatrixD( &g_Draw.ProjMatrix, g_Draw.ProjFov, g_Draw.ProjNear, g_Draw.ProjFar, Aspect ) ;

		// リバースＺの場合はリバースＺ行列に変換
		if( g_ReversedZ )
		{
			MATRIX_D MulMatrix ;
			MulMatrix.m[ 0 ][ 0 ] = 1.0 ;	MulMatrix.m[ 0 ][ 1 ] = 0.0 ;	MulMatrix.m[ 0 ][ 2 ] =  0.0 ;	MulMatrix.m[ 0 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 1 ][ 0 ] = 0.0 ;	MulMatrix.m[ 1 ][ 1 ] = 1.0 ;	MulMatrix.m[ 1 ][ 2 ] =  0.0 ;	MulMatrix.m[ 1 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 2 ][ 0 ] = 0.0 ;	MulMatrix.m[ 2 ][ 1 ] = 0.0 ;	MulMatrix.m[ 2 ][ 2 ] = -1.0 ;	MulMatrix.m[ 2 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 3 ][ 0 ] = 0.0 ;	MulMatrix.m[ 3 ][ 1 ] = 0.0 ;	MulMatrix.m[ 3 ][ 2 ] =  1.0 ;	MulMatrix.m[ 3 ][ 3 ] = 1.0 ;
			CreateMultiplyMatrixD( &g_Draw.ProjMatrix, &g_Draw.ProjMatrix, &MulMatrix ) ;
		}
//		{
//			VECTOR_D VectorIn = VGetD( 0.0, 0.0, 20415.691406250000 ) ;
//			double V4In = 1.0 ;
//			VECTOR_D VectorOut ;
//			double V4Out ;
//			VectorTransform4D( &VectorOut, &V4Out, &VectorIn, &V4In, &g_Draw.ProjMatrix ) ;
//			V4In = 0.0 ;
//		}
		break ;

	case 1 :	// 正射影
		CreateOrthoMatrixD( &g_Draw.ProjMatrix, g_Draw.ProjSize, g_Draw.ProjNear, g_Draw.ProjFar, Aspect ) ;

		// リバースＺの場合はリバースＺ行列に変換
		if( g_ReversedZ )
		{
			MATRIX_D MulMatrix ;
			MulMatrix.m[ 0 ][ 0 ] = 1.0 ;	MulMatrix.m[ 0 ][ 1 ] = 0.0 ;	MulMatrix.m[ 0 ][ 2 ] =  0.0 ;	MulMatrix.m[ 0 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 1 ][ 0 ] = 0.0 ;	MulMatrix.m[ 1 ][ 1 ] = 1.0 ;	MulMatrix.m[ 1 ][ 2 ] =  0.0 ;	MulMatrix.m[ 1 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 2 ][ 0 ] = 0.0 ;	MulMatrix.m[ 2 ][ 1 ] = 0.0 ;	MulMatrix.m[ 2 ][ 2 ] = -1.0 ;	MulMatrix.m[ 2 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 3 ][ 0 ] = 0.0 ;	MulMatrix.m[ 3 ][ 1 ] = 0.0 ;	MulMatrix.m[ 3 ][ 2 ] =  1.0 ;	MulMatrix.m[ 3 ][ 3 ] = 1.0 ;
			CreateMultiplyMatrixD( &g_Draw.ProjMatrix, &g_Draw.ProjMatrix, &MulMatrix ) ;
		}
		break ;

	case 2 :	// 行列直指定
		break ;
	}

	Graphics_DrawSetting_SetTransformToProjection_Direct( &g_Draw.ProjMatrix ) ;
}

static void Graphics_DrawSetting_RefreshBlend3DTransformMatrix( void )
{
	if( g_Draw.ValidBlend3DMatrix == TRUE ) return ;
	SyncDrawTarget() ;

	CreateMultiplyMatrixD( &g_Draw.WorldViewMatrix, &g_Draw.WorldMatrix, &g_Draw.ViewMatrix ) ;
	CreateMultiplyMatrixD( &g_Draw.ViewProjectionViewportMatrix, &g_Draw.ViewMatrix, &g_Draw.ProjectionMatrix ) ;
	CreateMultiplyMatrixD( &g_Draw.ViewProjectionViewportMatrix, &g_Draw.ViewProjectionViewportMatrix, &g_Draw.ViewportMatrix ) ;
	CreateMultiplyMatrixD( &g_Draw.Blend3DMatrix, &g_Draw.WorldMatrix, &g_Draw.ViewProjectionViewportMatrix ) ;
	ConvertMatrixDtoF( &g_Draw.Blend3DMatrixF, &g_Draw.Blend3DMatrix ) ;

	g_Draw.BillboardMatrix.m[0][0] = g_Draw.ViewMatrix.m[0][0] ;
	g_Draw.BillboardMatrix.m[0][1] = g_Draw.ViewMatrix.m[1][0] ;
	g_Draw.BillboardMatrix.m[0][2] = g_Draw.ViewMatrix.m[2][0] ;
	g_Draw.BillboardMatrix.m[0][3] = 0.0F ;

	g_Draw.BillboardMatrix.m[1][0] = g_Draw.ViewMatrix.m[0][1] ;
	g_Draw.BillboardMatrix.m[1][1] = g_Draw.ViewMatrix.m[1][1] ;
	g_Draw.BillboardMatrix.m[1][2] = g_Draw.ViewMatrix.m[2][1] ;
	g_Draw.BillboardMatrix.m[1][3] = 0.0F ;

	g_Draw.BillboardMatrix.m[2][0] = g_Draw.ViewMatrix.m[0][2] ;
	g_Draw.BillboardMatrix.m[2][1] = g_Draw.ViewMatrix.m[1][2] ;
	g_Draw.BillboardMatrix.m[2][2] = g_Draw.ViewMatrix.m[2][2] ;
	g_Draw.BillboardMatrix.m[2][3] = 0.0F ;

	g_Draw.BillboardMatrix.m[3][0] =
	g_Draw.BillboardMatrix.m[3][1] =
	g_Draw.BillboardMatrix.m[3][2] =
	g_Draw.BillboardMatrix.m[3][3] = 0.0F ;

	ConvertMatrixDtoF( &g_Draw.BillboardMatrixF, &g_Draw.BillboardMatrix ) ;

	g_Draw.ValidInverseBlend3DMatrix          = FALSE ;
	g_Draw.ValidBlend3DMatrix                 = TRUE ;
	g_Draw.ValidConvScreenPosToWorldPosMatrix = FALSE ;

	if( g_Draw.DrawArea.left == g_Draw.DrawArea.right ||
		g_Draw.DrawArea.top  == g_Draw.DrawArea.bottom )
	{
		std::memset( g_Draw.ViewClipPos,   0, sizeof( g_Draw.ViewClipPos   ) ) ;
		std::memset( g_Draw.ClippingPlane, 0, sizeof( g_Draw.ClippingPlane ) ) ;
	}
	else
	{
		g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.left,  g_Draw.DrawAreaF.top,    0.0 ) ) ;
		g_Draw.ViewClipPos[ 0 ][ 0 ][ 1 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.right, g_Draw.DrawAreaF.top,    0.0 ) ) ;
		g_Draw.ViewClipPos[ 0 ][ 1 ][ 0 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.left,  g_Draw.DrawAreaF.bottom, 0.0 ) ) ;
		g_Draw.ViewClipPos[ 0 ][ 1 ][ 1 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.right, g_Draw.DrawAreaF.bottom, 0.0 ) ) ;
		if( g_Draw.UseRightHandClippingProcess )
		{
			g_Draw.ViewClipPos[ 1 ][ 0 ][ 0 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.left,  g_Draw.DrawAreaF.top,    -1.0 ) ) ;
			g_Draw.ViewClipPos[ 1 ][ 0 ][ 1 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.right, g_Draw.DrawAreaF.top,    -1.0 ) ) ;
			g_Draw.ViewClipPos[ 1 ][ 1 ][ 0 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.left,  g_Draw.DrawAreaF.bottom, -1.0 ) ) ;
			g_Draw.ViewClipPos[ 1 ][ 1 ][ 1 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.right, g_Draw.DrawAreaF.bottom, -1.0 ) ) ;
		}
		else
		{
			g_Draw.ViewClipPos[ 1 ][ 0 ][ 0 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.left,  g_Draw.DrawAreaF.top,    1.0 ) ) ;
			g_Draw.ViewClipPos[ 1 ][ 0 ][ 1 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.right, g_Draw.DrawAreaF.top,    1.0 ) ) ;
			g_Draw.ViewClipPos[ 1 ][ 1 ][ 0 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.left,  g_Draw.DrawAreaF.bottom, 1.0 ) ) ;
			g_Draw.ViewClipPos[ 1 ][ 1 ][ 1 ] = ConvScreenPosToWorldPosD( VGetD( g_Draw.DrawAreaF.right, g_Draw.DrawAreaF.bottom, 1.0 ) ) ;
		}

		VECTOR_D Normal ;

		// ＸＺ平面
		Normal = VCrossD( VSubD( g_Draw.ViewClipPos[ 1 ][ 0 ][ 0 ], g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ] ), VSubD( g_Draw.ViewClipPos[ 0 ][ 1 ][ 0 ], g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &g_Draw.ClippingPlane[ 0 ], &g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ], &Normal ) ;

		Normal = VCrossD( VSubD( g_Draw.ViewClipPos[ 0 ][ 1 ][ 1 ], g_Draw.ViewClipPos[ 0 ][ 0 ][ 1 ] ), VSubD( g_Draw.ViewClipPos[ 1 ][ 0 ][ 1 ], g_Draw.ViewClipPos[ 0 ][ 0 ][ 1 ] ) ) ;
		CreateNormalizePlaneD( &g_Draw.ClippingPlane[ 1 ], &g_Draw.ViewClipPos[ 0 ][ 0 ][ 1 ], &Normal ) ;

		// ＹＺ平面
		Normal = VCrossD( VSubD( g_Draw.ViewClipPos[ 1 ][ 1 ][ 0 ], g_Draw.ViewClipPos[ 0 ][ 1 ][ 0 ] ), VSubD( g_Draw.ViewClipPos[ 0 ][ 1 ][ 1 ], g_Draw.ViewClipPos[ 0 ][ 1 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &g_Draw.ClippingPlane[ 2 ], &g_Draw.ViewClipPos[ 0 ][ 1 ][ 0 ], &Normal ) ;

		Normal = VCrossD( VSubD( g_Draw.ViewClipPos[ 0 ][ 0 ][ 1 ], g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ] ), VSubD( g_Draw.ViewClipPos[ 1 ][ 0 ][ 0 ], g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &g_Draw.ClippingPlane[ 3 ], &g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ], &Normal ) ;

		// ＸＹ平面
		Normal = VCrossD( VSubD( g_Draw.ViewClipPos[ 0 ][ 1 ][ 0 ], g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ] ), VSubD( g_Draw.ViewClipPos[ 0 ][ 0 ][ 1 ], g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &g_Draw.ClippingPlane[ 4 ], &g_Draw.ViewClipPos[ 0 ][ 0 ][ 0 ], &Normal ) ;

		Normal = VCrossD( VSubD( g_Draw.ViewClipPos[ 1 ][ 0 ][ 1 ], g_Draw.ViewClipPos[ 1 ][ 0 ][ 0 ] ), VSubD( g_Draw.ViewClipPos[ 1 ][ 1 ][ 0 ], g_Draw.ViewClipPos[ 1 ][ 0 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &g_Draw.ClippingPlane[ 5 ], &g_Draw.ViewClipPos[ 1 ][ 0 ][ 0 ], &Normal ) ;
	}
}

static int Graphics_DrawSetting_SetTransformToProjection_Direct( const MATRIX_D *Matrix )
{

	// データを保存
	g_Draw.ProjectionMatrix = *Matrix ;
	ConvertMatrixDtoF( &g_Draw.ProjectionMatrixF, &g_Draw.ProjectionMatrix ) ;
	g_MatrixSerial++ ;
	g_Draw.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}

static void Graphics_Camera_CalcCameraRollViewMatrix( void )
{
	VECTOR_D XVec, YVec, ZVec ;
	double Sin, Cos, f ;

	XVec.x = g_Draw.ViewMatrix.m[ 0 ][ 0 ] ;
	XVec.y = g_Draw.ViewMatrix.m[ 1 ][ 0 ] ;
	XVec.z = g_Draw.ViewMatrix.m[ 2 ][ 0 ] ;

	YVec.x = g_Draw.ViewMatrix.m[ 0 ][ 1 ] ;
	YVec.y = g_Draw.ViewMatrix.m[ 1 ][ 1 ] ;
	YVec.z = g_Draw.ViewMatrix.m[ 2 ][ 1 ] ;

	ZVec.x = g_Draw.ViewMatrix.m[ 0 ][ 2 ] ;
	ZVec.y = g_Draw.ViewMatrix.m[ 1 ][ 2 ] ;
	ZVec.z = g_Draw.ViewMatrix.m[ 2 ][ 2 ] ;

	if( ZVec.x < 0.00000001 && ZVec.x > -0.00000001 &&
		ZVec.z < 0.00000001 && ZVec.z > -0.00000001 )
	{
		g_Camera.HRotate = 0.0 ;
		if( ZVec.y < 0.0 )
		{
			g_Camera.VRotate =  CAMERA_PI / 2.0 ;
			g_Camera.TRotate = atan2( -YVec.x, YVec.z ) ;
		}
		else
		{
			g_Camera.VRotate = -CAMERA_PI / 2.0 ;
			g_Camera.TRotate = atan2( -YVec.x, -YVec.z ) ;
		}
	}
	else
	{
		if( YVec.y < 0.0 )
		{
			g_Camera.HRotate = atan2( -ZVec.x, -ZVec.z ) ;

			SinCosD( -g_Camera.HRotate, &Sin, &Cos ) ;
			f      = XVec.z * Cos - XVec.x * Sin ;
			XVec.x = XVec.z * Sin + XVec.x * Cos ;
			XVec.z = f ;

			f      = ZVec.z * Cos - ZVec.x * Sin ;
			ZVec.x = ZVec.z * Sin + ZVec.x * Cos ;
			ZVec.z = f ;

			if( ZVec.y > 0.0 )
			{
				g_Camera.VRotate = -atan2( -ZVec.z,  ZVec.y ) - CAMERA_PI / 2.0 ;
			}
			else
			{
				g_Camera.VRotate =  atan2( -ZVec.z, -ZVec.y ) + CAMERA_PI / 2.0 ;
			}

			SinCosD( -g_Camera.VRotate, &Sin, &Cos ) ;
			f      = XVec.y * Cos - XVec.z * Sin ;
			XVec.z = XVec.y * Sin + XVec.z * Cos ;
			XVec.y = f ;

			f      = ZVec.y * Cos - ZVec.z * Sin ;
			ZVec.z = ZVec.y * Sin + ZVec.z * Cos ;
			ZVec.y = f ;

			g_Camera.TRotate = atan2( XVec.y, XVec.x ) ;
		}
		else
		{
			g_Camera.HRotate = atan2( ZVec.x, ZVec.z ) ;

			SinCosD( -g_Camera.HRotate, &Sin, &Cos ) ;
			f      = XVec.z * Cos - XVec.x * Sin ;
			XVec.x = XVec.z * Sin + XVec.x * Cos ;
			XVec.z = f ;

			f      = ZVec.z * Cos - ZVec.x * Sin ;
			ZVec.x = ZVec.z * Sin + ZVec.x * Cos ;
			ZVec.z = f ;

			g_Camera.VRotate = atan2( -ZVec.y, ZVec.z ) ;

			SinCosD( -g_Camera.VRotate, &Sin, &Cos ) ;
			f      = XVec.y * Cos - XVec.z * Sin ;
			XVec.z = XVec.y * Sin + XVec.z * Cos ;
			XVec.y = f ;

			f      = ZVec.y * Cos - ZVec.z * Sin ;
			ZVec.z = ZVec.y * Sin + ZVec.z * Cos ;
			ZVec.y = f ;

			g_Camera.TRotate = atan2( XVec.y, XVec.x ) ;
		}
	}

//	DrawFormatString( 0, 20, GetColor( 255,255,255 ), "H:%.3f V:%.3f T:%.3f", g_Camera.HRotate, g_Camera.VRotate, g_Camera.TRotate ) ;

}

static int Graphics_Camera_CheckCameraViewClip_Box_PosDim( VECTOR *CheckBoxPos )
{
	unsigned char clip[ 8 ] ;
	VECTOR *pos ;
	int i ;

	// 各頂点が可視領域に入っているかどうかを調べる
	pos = CheckBoxPos ;
	for( i = 0 ; i < 8 ; i ++, pos ++ )
	{
		clip[ i ] = 0 ;
		if( g_Draw.ClippingPlane[ 0 ].x * pos->x + g_Draw.ClippingPlane[ 0 ].y * pos->y + g_Draw.ClippingPlane[ 0 ].z * pos->z + g_Draw.ClippingPlane[ 0 ].w < 0.0f ) clip[ i ] |= CLIP_XM ;
		if( g_Draw.ClippingPlane[ 1 ].x * pos->x + g_Draw.ClippingPlane[ 1 ].y * pos->y + g_Draw.ClippingPlane[ 1 ].z * pos->z + g_Draw.ClippingPlane[ 1 ].w < 0.0f ) clip[ i ] |= CLIP_XP ;
		if( g_Draw.ClippingPlane[ 2 ].x * pos->x + g_Draw.ClippingPlane[ 2 ].y * pos->y + g_Draw.ClippingPlane[ 2 ].z * pos->z + g_Draw.ClippingPlane[ 2 ].w < 0.0f ) clip[ i ] |= CLIP_YM ;
		if( g_Draw.ClippingPlane[ 3 ].x * pos->x + g_Draw.ClippingPlane[ 3 ].y * pos->y + g_Draw.ClippingPlane[ 3 ].z * pos->z + g_Draw.ClippingPlane[ 3 ].w < 0.0f ) clip[ i ] |= CLIP_YP ;
		if( g_Draw.ClippingPlane[ 4 ].x * pos->x + g_Draw.ClippingPlane[ 4 ].y * pos->y + g_Draw.ClippingPlane[ 4 ].z * pos->z + g_Draw.ClippingPlane[ 4 ].w < 0.0f ) clip[ i ] |= CLIP_ZM ;
		if( g_Draw.ClippingPlane[ 5 ].x * pos->x + g_Draw.ClippingPlane[ 5 ].y * pos->y + g_Draw.ClippingPlane[ 5 ].z * pos->z + g_Draw.ClippingPlane[ 5 ].w < 0.0f ) clip[ i ] |= CLIP_ZP ;
		if( clip[ i ] == 0 ) return FALSE ;
	}

	// どれかの側に全ての頂点が寄っている場合は１００％可視領域に入っていない
	if( ( ( clip[0] & CLIP_XP ) && ( clip[1] & CLIP_XP ) &&
		  ( clip[2] & CLIP_XP ) && ( clip[3] & CLIP_XP ) &&
		  ( clip[4] & CLIP_XP ) && ( clip[5] & CLIP_XP ) &&
		  ( clip[6] & CLIP_XP ) && ( clip[7] & CLIP_XP ) ) ||
		( ( clip[0] & CLIP_XM ) && ( clip[1] & CLIP_XM ) &&
		  ( clip[2] & CLIP_XM ) && ( clip[3] & CLIP_XM ) &&
		  ( clip[4] & CLIP_XM ) && ( clip[5] & CLIP_XM ) &&
		  ( clip[6] & CLIP_XM ) && ( clip[7] & CLIP_XM ) ) ||
		( ( clip[0] & CLIP_YP ) && ( clip[1] & CLIP_YP ) &&
		  ( clip[2] & CLIP_YP ) && ( clip[3] & CLIP_YP ) &&
		  ( clip[4] & CLIP_YP ) && ( clip[5] & CLIP_YP ) &&
		  ( clip[6] & CLIP_YP ) && ( clip[7] & CLIP_YP ) ) ||
		( ( clip[0] & CLIP_YM ) && ( clip[1] & CLIP_YM ) &&
		  ( clip[2] & CLIP_YM ) && ( clip[3] & CLIP_YM ) &&
		  ( clip[4] & CLIP_YM ) && ( clip[5] & CLIP_YM ) &&
		  ( clip[6] & CLIP_YM ) && ( clip[7] & CLIP_YM ) ) ||
		( ( clip[0] & CLIP_ZP ) && ( clip[1] & CLIP_ZP ) &&
		  ( clip[2] & CLIP_ZP ) && ( clip[3] & CLIP_ZP ) &&
		  ( clip[4] & CLIP_ZP ) && ( clip[5] & CLIP_ZP ) &&
		  ( clip[6] & CLIP_ZP ) && ( clip[7] & CLIP_ZP ) ) ||
		( ( clip[0] & CLIP_ZM ) && ( clip[1] & CLIP_ZM ) &&
		  ( clip[2] & CLIP_ZM ) && ( clip[3] & CLIP_ZM ) &&
		  ( clip[4] & CLIP_ZM ) && ( clip[5] & CLIP_ZM ) &&
		  ( clip[6] & CLIP_ZM ) && ( clip[7] & CLIP_ZM ) ) )
		  return TRUE ;

	// ここにきたら見えているということ
	return FALSE ;
}

static int Graphics_Camera_CheckCameraViewClip_Box_PosDimD( VECTOR_D *CheckBoxPos )
{
	unsigned char clip[ 8 ] ;
	VECTOR_D *pos ;
	int i ;

	// 各頂点が可視領域に入っているかどうかを調べる
	pos = CheckBoxPos ;
	for( i = 0 ; i < 8 ; i ++, pos ++ )
	{
		clip[ i ] = 0 ;
		if( g_Draw.ClippingPlane[ 0 ].x * pos->x + g_Draw.ClippingPlane[ 0 ].y * pos->y + g_Draw.ClippingPlane[ 0 ].z * pos->z + g_Draw.ClippingPlane[ 0 ].w < 0.0 ) clip[ i ] |= CLIP_XM ;
		if( g_Draw.ClippingPlane[ 1 ].x * pos->x + g_Draw.ClippingPlane[ 1 ].y * pos->y + g_Draw.ClippingPlane[ 1 ].z * pos->z + g_Draw.ClippingPlane[ 1 ].w < 0.0 ) clip[ i ] |= CLIP_XP ;
		if( g_Draw.ClippingPlane[ 2 ].x * pos->x + g_Draw.ClippingPlane[ 2 ].y * pos->y + g_Draw.ClippingPlane[ 2 ].z * pos->z + g_Draw.ClippingPlane[ 2 ].w < 0.0 ) clip[ i ] |= CLIP_YM ;
		if( g_Draw.ClippingPlane[ 3 ].x * pos->x + g_Draw.ClippingPlane[ 3 ].y * pos->y + g_Draw.ClippingPlane[ 3 ].z * pos->z + g_Draw.ClippingPlane[ 3 ].w < 0.0 ) clip[ i ] |= CLIP_YP ;
		if( g_Draw.ClippingPlane[ 4 ].x * pos->x + g_Draw.ClippingPlane[ 4 ].y * pos->y + g_Draw.ClippingPlane[ 4 ].z * pos->z + g_Draw.ClippingPlane[ 4 ].w < 0.0 ) clip[ i ] |= CLIP_ZM ;
		if( g_Draw.ClippingPlane[ 5 ].x * pos->x + g_Draw.ClippingPlane[ 5 ].y * pos->y + g_Draw.ClippingPlane[ 5 ].z * pos->z + g_Draw.ClippingPlane[ 5 ].w < 0.0 ) clip[ i ] |= CLIP_ZP ;
		if( clip[ i ] == 0 ) return FALSE ;
	}

	// どれかの側に全ての頂点が寄っている場合は１００％可視領域に入っていない
	if( ( ( clip[0] & CLIP_XP ) && ( clip[1] & CLIP_XP ) &&
		  ( clip[2] & CLIP_XP ) && ( clip[3] & CLIP_XP ) &&
		  ( clip[4] & CLIP_XP ) && ( clip[5] & CLIP_XP ) &&
		  ( clip[6] & CLIP_XP ) && ( clip[7] & CLIP_XP ) ) ||
		( ( clip[0] & CLIP_XM ) && ( clip[1] & CLIP_XM ) &&
		  ( clip[2] & CLIP_XM ) && ( clip[3] & CLIP_XM ) &&
		  ( clip[4] & CLIP_XM ) && ( clip[5] & CLIP_XM ) &&
		  ( clip[6] & CLIP_XM ) && ( clip[7] & CLIP_XM ) ) ||
		( ( clip[0] & CLIP_YP ) && ( clip[1] & CLIP_YP ) &&
		  ( clip[2] & CLIP_YP ) && ( clip[3] & CLIP_YP ) &&
		  ( clip[4] & CLIP_YP ) && ( clip[5] & CLIP_YP ) &&
		  ( clip[6] & CLIP_YP ) && ( clip[7] & CLIP_YP ) ) ||
		( ( clip[0] & CLIP_YM ) && ( clip[1] & CLIP_YM ) &&
		  ( clip[2] & CLIP_YM ) && ( clip[3] & CLIP_YM ) &&
		  ( clip[4] & CLIP_YM ) && ( clip[5] & CLIP_YM ) &&
		  ( clip[6] & CLIP_YM ) && ( clip[7] & CLIP_YM ) ) ||
		( ( clip[0] & CLIP_ZP ) && ( clip[1] & CLIP_ZP ) &&
		  ( clip[2] & CLIP_ZP ) && ( clip[3] & CLIP_ZP ) &&
		  ( clip[4] & CLIP_ZP ) && ( clip[5] & CLIP_ZP ) &&
		  ( clip[6] & CLIP_ZP ) && ( clip[7] & CLIP_ZP ) ) ||
		( ( clip[0] & CLIP_ZM ) && ( clip[1] & CLIP_ZM ) &&
		  ( clip[2] & CLIP_ZM ) && ( clip[3] & CLIP_ZM ) &&
		  ( clip[4] & CLIP_ZM ) && ( clip[5] & CLIP_ZM ) &&
		  ( clip[6] & CLIP_ZM ) && ( clip[7] & CLIP_ZM ) ) )
		  return TRUE ;

	// ここにきたら見えているということ
	return FALSE ;
}

// ---- 公開する関数 --------------------------------------------------------------------------------

int SetCameraNearFar( float Near, float Far )
{
	return SetCameraNearFarD( Near, Far ) ;
}

int SetCameraPositionAndTarget_UpVecY( VECTOR Position, VECTOR Target )
{
	return SetCameraPositionAndTarget_UpVecYD( VConvFtoD( Position ), VConvFtoD( Target ) ) ;
}

int SetCameraPositionAndTargetAndUpVec( VECTOR Position, VECTOR Target, VECTOR Up )
{
	return SetCameraPositionAndTargetAndUpVecD( VConvFtoD( Position ), VConvFtoD( Target ), VConvFtoD( Up ) ) ;
}

int SetCameraPositionAndAngle( VECTOR Position, float VRotate, float HRotate, float TRotate )
{
	return SetCameraPositionAndAngleD( VConvFtoD( Position ), VRotate, HRotate, TRotate ) ;
}

int SetCameraViewMatrix( MATRIX ViewMatrix )
{
	MATRIX_D ViewMatrixD ;

	ConvertMatrixFtoD( &ViewMatrixD, &ViewMatrix ) ;

	// ビュー行列にセット
	SetCameraViewMatrixD( ViewMatrixD ) ;

	// 終了
	return 0 ;
}

int SetupCamera_Perspective( float Fov )
{
	return SetupCamera_PerspectiveD( Fov ) ;
}

int SetupCamera_Ortho( float Size )
{
	return SetupCamera_OrthoD( Size ) ;
}

int SetupCamera_ProjectionMatrix( MATRIX ProjectionMatrix )
{
	MATRIX_D ProjectionMatrixD ;

	ConvertMatrixFtoD( &ProjectionMatrixD, &ProjectionMatrix ) ;

	return SetupCamera_ProjectionMatrixD( ProjectionMatrixD ) ;
}

int SetCameraDotAspect( float DotAspect )
{
	return SetCameraDotAspectD( DotAspect ) ;
}

VECTOR ConvWorldPosToScreenPos( VECTOR WorldPos )
{
	float w ;
	VECTOR ScreenPos ;

	// 座標変換
	w = 1.0F ;
	VectorTransform4( &ScreenPos, &w, &WorldPos, &w, &g_Draw.Blend3DMatrixF ) ;

	// 画面座標を返す
	w = 1.0F / w ;
	ScreenPos.x *= w ;
	ScreenPos.y *= w ;
	ScreenPos.z *= w ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( g_ReversedZ )
	{
		ScreenPos.z = 1.0f - ScreenPos.z ;
	}

	return ScreenPos ;
}

VECTOR ConvScreenPosToWorldPos( VECTOR ScreenPos )
{
	float w ;
	VECTOR WorldPos ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( g_ReversedZ )
	{
		ScreenPos.z = 1.0f - ScreenPos.z ;
	}

	// ブレンド行列の逆行列が有効ではなかったら逆行列を構築する
	if( g_Draw.ValidInverseBlend3DMatrix == FALSE )
	{
		if( CreateInverseMatrixD( &g_Draw.InverseBlend3DMatrix, &g_Draw.Blend3DMatrix ) < 0 )
		{
			return VGet( -1.0f, -1.0f, -1.0f ) ;
		}
		ConvertMatrixDtoF( &g_Draw.InverseBlend3DMatrixF, &g_Draw.InverseBlend3DMatrix ) ;
		g_Draw.ValidInverseBlend3DMatrix = TRUE ;
	}

	// 座標変換
	w = 1.0F ;
	VectorTransform4( &WorldPos, &w, &ScreenPos, &w, &g_Draw.InverseBlend3DMatrixF ) ;

	// ワールド座標を返す
	w = 1.0F / w ;
	WorldPos.x *= w ;
	WorldPos.y *= w ;
	WorldPos.z *= w ;
	return WorldPos ;
}

int SetCameraScreenCenter( float x, float y )
{
	return SetCameraScreenCenterD( x, y ) ;
}

int CheckCameraViewClip( VECTOR CheckPos )
{
	if( g_Draw.ClippingPlane[ 0 ].x * CheckPos.x + g_Draw.ClippingPlane[ 0 ].y * CheckPos.y + g_Draw.ClippingPlane[ 0 ].z * CheckPos.z + g_Draw.ClippingPlane[ 0 ].w < 0.0f ||
		g_Draw.ClippingPlane[ 1 ].x * CheckPos.x + g_Draw.ClippingPlane[ 1 ].y * CheckPos.y + g_Draw.ClippingPlane[ 1 ].z * CheckPos.z + g_Draw.ClippingPlane[ 1 ].w < 0.0f ||
		g_Draw.ClippingPlane[ 2 ].x * CheckPos.x + g_Draw.ClippingPlane[ 2 ].y * CheckPos.y + g_Draw.ClippingPlane[ 2 ].z * CheckPos.z + g_Draw.ClippingPlane[ 2 ].w < 0.0f ||
		g_Draw.ClippingPlane[ 3 ].x * CheckPos.x + g_Draw.ClippingPlane[ 3 ].y * CheckPos.y + g_Draw.ClippingPlane[ 3 ].z * CheckPos.z + g_Draw.ClippingPlane[ 3 ].w < 0.0f ||
		g_Draw.ClippingPlane[ 4 ].x * CheckPos.x + g_Draw.ClippingPlane[ 4 ].y * CheckPos.y + g_Draw.ClippingPlane[ 4 ].z * CheckPos.z + g_Draw.ClippingPlane[ 4 ].w < 0.0f ||
		g_Draw.ClippingPlane[ 5 ].x * CheckPos.x + g_Draw.ClippingPlane[ 5 ].y * CheckPos.y + g_Draw.ClippingPlane[ 5 ].z * CheckPos.z + g_Draw.ClippingPlane[ 5 ].w < 0.0f )
		return TRUE ;

	return FALSE ;
}

int CheckCameraViewClip_Box( VECTOR BoxPos1, VECTOR BoxPos2 )
{
	VECTOR CheckBoxPos[ 8 ] ;
	VECTOR Tmp ;

	Tmp   = BoxPos2   ; CheckBoxPos[ 0 ] = Tmp ;
	Tmp.x = BoxPos1.x ; CheckBoxPos[ 1 ] = Tmp ;
	Tmp.y = BoxPos1.y ; CheckBoxPos[ 2 ] = Tmp ;
	Tmp.x = BoxPos2.x ; CheckBoxPos[ 3 ] = Tmp ;
	Tmp.z = BoxPos1.z ; CheckBoxPos[ 4 ] = Tmp ;
	Tmp.y = BoxPos2.y ; CheckBoxPos[ 5 ] = Tmp ;
	Tmp.x = BoxPos1.x ; CheckBoxPos[ 6 ] = Tmp ;
	Tmp.y = BoxPos1.y ; CheckBoxPos[ 7 ] = Tmp ;

	return Graphics_Camera_CheckCameraViewClip_Box_PosDim( CheckBoxPos ) ;
}

MATRIX GetCameraViewMatrix( void )
{
	MATRIX Result ;

	ConvertMatrixDtoF( &Result, &g_Draw.ViewMatrix ) ;
	return Result ;
}

MATRIX GetCameraProjectionMatrix( void )
{
	return g_Draw.ProjectionMatrixF ;
}

float GetBillboardPixelSize( VECTOR WorldPos, float WorldSize )
{
	return ( float )GetBillboardPixelSizeD( VConvFtoD( WorldPos ), WorldSize ) ;
}

double GetBillboardPixelSizeD( VECTOR_D WorldPos, double WorldSize )
{
	VECTOR_D ScreenPos, ScreenLeft, ScreenRightDirection ;

	ScreenPos            = ConvWorldPosToScreenPosD( WorldPos ) ;
	ScreenRightDirection = VNormD( VGetD( g_Draw.ViewMatrix.m[ 0 ][ 0 ], g_Draw.ViewMatrix.m[ 1 ][ 0 ], g_Draw.ViewMatrix.m[ 2 ][ 0 ] ) ) ;
	ScreenLeft           = ConvWorldPosToScreenPosD( VSubD( WorldPos, VScaleD( ScreenRightDirection, WorldSize / 2.0 ) ) ) ;
	return VSubD( ScreenPos, ScreenLeft ).x * 2.0 ;
}

int SetUseRightHandClippingProcess( int Flag )
{
	Flag = Flag == FALSE ? FALSE : TRUE ;

	if( g_Draw.UseRightHandClippingProcess == Flag )
	{
		return 0 ;
	}

	// フラグを保存
	g_Draw.UseRightHandClippingProcess = Flag ;

	// クリッピング行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}

int GetUseRightHandClippingProcess( void )
{
	return g_Draw.UseRightHandClippingProcess ;
}

int SetDraw3DScale( float Scale )
{
	// スケール値を補正
	if( Scale < 0.00001f && Scale > -0.00001f )
		Scale = 1.0f ;

	// スケール値を保存
	g_Draw.Draw3DScale = Scale ;

	// 消失点の再計算
	SetCameraScreenCenterD( g_Camera.ScreenCenterX, g_Camera.ScreenCenterY ) ;

	// 終了
	return 0 ;
}

int SetTransformToWorld( const MATRIX *Matrix )
{

	// データを保存
	g_Draw.WorldMatrixF = *Matrix ;
	ConvertMatrixFtoD( &g_Draw.WorldMatrix, &g_Draw.WorldMatrixF ) ;
	g_MatrixSerial++ ;
	g_Draw.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}

int SetTransformToWorldD( const MATRIX_D *Matrix )
{

	// データを保存
	g_Draw.WorldMatrix = *Matrix ;
	ConvertMatrixDtoF( &g_Draw.WorldMatrixF, &g_Draw.WorldMatrix ) ;
	g_MatrixSerial++ ;
	g_Draw.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}

int GetTransformToWorldMatrix( MATRIX *MatBuf )
{
	ConvertMatrixDtoF( MatBuf, &g_Draw.WorldMatrix ) ;

	// 終了
	return 0 ;
}

int GetTransformToWorldMatrixD( MATRIX_D *MatBuf )
{
	*MatBuf = g_Draw.WorldMatrix ;

	// 終了
	return 0 ;
}

int SetTransformToView( const MATRIX *Matrix )
{

	// データを保存
	g_Draw.ViewMatrixF      = *Matrix ;
	ConvertMatrixFtoD( &g_Draw.ViewMatrix, &g_Draw.ViewMatrixF ) ;
	g_MatrixSerial++ ;
	g_Draw.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}

int SetTransformToViewD( const MATRIX_D *Matrix )
{

	// データを保存
	g_Draw.ViewMatrix       = *Matrix ;
	ConvertMatrixDtoF( &g_Draw.ViewMatrixF, &g_Draw.ViewMatrix ) ;
	g_MatrixSerial++ ;
	g_Draw.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}

int GetTransformToViewMatrix( MATRIX *MatBuf )
{
	ConvertMatrixDtoF( MatBuf, &g_Draw.ViewMatrix ) ;

	// 終了
	return 0 ;
}

int GetTransformToViewMatrixD( MATRIX_D *MatBuf )
{
	*MatBuf = g_Draw.ViewMatrix ;

	// 終了
	return 0 ;
}

int SetTransformToProjection( const MATRIX *Matrix )
{
	return SetupCamera_ProjectionMatrix( *Matrix ) ;
}

int SetTransformToProjectionD( const MATRIX_D *Matrix )
{
	return SetupCamera_ProjectionMatrixD( *Matrix ) ;
}

int GetTransformToProjectionMatrix( MATRIX *MatBuf )
{
	*MatBuf = g_Draw.ProjectionMatrixF ;

	// 終了
	return 0 ;
}

int GetTransformToProjectionMatrixD( MATRIX_D *MatBuf )
{
	*MatBuf = g_Draw.ProjectionMatrix ;

	// 終了
	return 0 ;
}

int SetTransformToViewport( const MATRIX *Matrix )
{

	// データを保存
	g_Draw.ViewportMatrixF   = *Matrix ;
	ConvertMatrixFtoD( &g_Draw.ViewportMatrix, &g_Draw.ViewportMatrixF ) ;
	g_MatrixSerial++ ;
	g_Draw.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}

int SetTransformToViewportD( const MATRIX_D *Matrix )
{

	// データを保存
	g_Draw.ViewportMatrix   = *Matrix ;
	ConvertMatrixDtoF( &g_Draw.ViewportMatrixF, &g_Draw.ViewportMatrix ) ;
	g_MatrixSerial++ ;
	g_Draw.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}

int GetTransformToViewportMatrix( MATRIX *MatBuf )
{
	*MatBuf = g_Draw.ViewportMatrixF ;

	// 終了
	return 0 ;
}

int GetTransformToViewportMatrixD( MATRIX_D *MatBuf )
{
	*MatBuf = g_Draw.ViewportMatrix ;

	// 終了
	return 0 ;
}

int GetTransformToAPIViewportMatrix( MATRIX *MatBuf )
{
	RefreshAPIViewportMatrix() ;
	*MatBuf = g_Draw.Direct3DViewportMatrixF ;

	// 終了
	return 0 ;
}

int GetTransformToAPIViewportMatrixD( MATRIX_D *MatBuf )
{
	RefreshAPIViewportMatrix() ;
	*MatBuf = g_Draw.Direct3DViewportMatrix ;

	// 終了
	return 0 ;
}

int SetDefTransformMatrix( void )
{
	SyncDrawTarget() ;
	MATRIX_D mat ;
	double D ;

	// ワールド変換行列は単位行列
	CreateIdentityMatrixD( &mat ) ;
	SetTransformToWorldD( &mat ) ;

	// ビューポート行列のセット
	CreateViewportMatrixD(
		&mat,
		( double )g_Draw.DrawSizeX / 2,
		( double )g_Draw.DrawSizeY / 2,
		( double )( g_Draw.DrawSizeX * g_Draw.Draw3DScale ),
		( double )( g_Draw.DrawSizeY * g_Draw.Draw3DScale )
	) ;
	SetTransformToViewportD( &mat ) ;

	// ビュー行列は z = 0.0 の時に丁度スクリーン全体が写る位置と方向を持つカメラを
	{
		VECTOR_D up, at, eye ;
		int w, h ;

		w = g_Draw.DrawSizeX ;
		h = g_Draw.DrawSizeY ;
		D = ( double )( ( h / 2 ) / TAN_FOV_HALF ) ;
		eye.x = ( double )w / 2 ;
		eye.y = ( double )h / 2 ;
		eye.z = -D ;

		at.x = eye.x ;
		at.y = eye.y ;
		at.z = eye.z + 1.0 ;

		up.x = 0.0 ;
		up.y = 1.0 ;
		up.z = 0.0 ;

		CreateLookAtMatrixD( &mat, &eye, &at, &up ) ;
		SetTransformToViewD( &mat ) ;
	}

	// プロジェクション行列は普通に
	CreatePerspectiveFovMatrixD( &mat, FOV, D * 0.1, D + FARZ, -1.0f ) ;
	SetTransformToProjectionD( &mat ) ;

	// 終了
	return 0 ;
}

int GetTransformPosition( VECTOR *LocalPos, float *x, float *y )
{
	float w ;
	VECTOR ScreenPos ;

	if( LocalPos == NULL ) return -1 ;

	// 座標変換
	w = 1.0F ;
	VectorTransform4(
		&ScreenPos, &w,
		LocalPos,   &w,
		&g_Draw.Blend3DMatrixF
	) ;
	w = 1.0F / w ;

	// Ｚ値が０以下の場合は正常なＸＹ値は導けないのでエラー
	if( ScreenPos.z * w < 0.0F )
	{
		return -1 ;
	}

	if( x != NULL )
	{
		*x = ScreenPos.x * w ;
	}

	if( y != NULL )
	{
		*y = ScreenPos.y * w ;
	}

	// 正常終了
	return 0 ;
}

int GetTransformPositionD( VECTOR_D *LocalPos, double *x, double *y )
{
	double w ;
	VECTOR_D ScreenPos ;

	if( LocalPos == NULL ) return -1 ;

	// 座標変換
	w = 1.0 ;
	VectorTransform4D(
		&ScreenPos, &w,
		LocalPos,   &w,
		&g_Draw.Blend3DMatrix
	) ;
	w = 1.0 / w ;

	// Ｚ値が０以下の場合は正常なＸＹ値は導けないのでエラー
	if( ScreenPos.z * w < 0.0 )
	{
		return -1 ;
	}

	if( x != NULL )
	{
		*x = ScreenPos.x * w ;
	}

	if( y != NULL )
	{
		*y = ScreenPos.y * w ;
	}

	// 正常終了
	return 0 ;
}

int SetCameraNearFarD( double Near, double Far )
{
	// パラメータの保存
	g_Draw.ProjNear = Near ;
	g_Draw.ProjFar = Far ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}

int SetCameraPositionAndTarget_UpVecYD( VECTOR_D Position, VECTOR_D Target )
{
	VECTOR_D Up = { 0.0, 1.0, 0.0 }, Side, Dir ;
	MATRIX_D LookAt ;

	// セットアップタイプをセット
	g_Camera.SetupType = CAMERA_SETUPTYPE_POS_TARG ;

	// 視点と注視点を保存
	g_Camera.Position = Position ;
	g_Camera.Target   = Target ;

	// アップベクトルを算出
	VectorSubD( &Dir, &g_Camera.Target, &g_Camera.Position ) ;
	VectorOuterProductD( &Side, &Dir, &Up ) ;
	VectorOuterProductD( &g_Camera.Up, &Side, &Dir ) ;
	VectorNormalizeD( &g_Camera.Up, &g_Camera.Up ) ;

	// 行列の作成
	CreateLookAtMatrixD( &LookAt, &g_Camera.Position, &g_Camera.Target, &g_Camera.Up ) ;

	// ビュー行列にセット
	SetTransformToViewD( &LookAt ) ;
	g_Camera.Matrix = LookAt ;

	// 回転角度を算出
	Graphics_Camera_CalcCameraRollViewMatrix() ;

	// 終了
	return 0 ;
}

int SetCameraPositionAndTargetAndUpVecD( VECTOR_D Position, VECTOR_D Target, VECTOR_D Up )
{
	VECTOR_D Side, Dir ;
	MATRIX_D LookAt ;

	// セットアップタイプをセット
	g_Camera.SetupType = CAMERA_SETUPTYPE_POS_TARG_UP ;

	// 視点と注視点を保存
	g_Camera.Position = Position ;
	g_Camera.Target   = Target ;

	// アップベクトルを算出
	VectorSubD( &Dir, &Target, &Position ) ;
	VectorOuterProductD( &Side, &Dir, &Up ) ;
	VectorOuterProductD( &g_Camera.Up, &Side, &Dir ) ;
	VectorNormalizeD( &g_Camera.Up, &g_Camera.Up ) ;

	// 行列の作成
	CreateLookAtMatrixD( &LookAt, &g_Camera.Position, &g_Camera.Target, &g_Camera.Up ) ;

	// ビュー行列にセット
	SetTransformToViewD( &LookAt ) ;
	g_Camera.Matrix = LookAt ;

	// 回転角度を算出
	Graphics_Camera_CalcCameraRollViewMatrix() ;

	// 終了
	return 0 ;
}

int SetCameraPositionAndAngleD( VECTOR_D Position, double VRotate, double HRotate, double TRotate )
{
	VECTOR_D ZVec, YVec, XVec, TVec, Target ;
	MATRIX_D LookAt ;
	double Sin, Cos ;

	// セットアップタイプをセット
	g_Camera.SetupType = CAMERA_SETUPTYPE_POS_ANGLE ;

	// 水平回転角度、垂直回転角度、捻り回転角度、視点を保存する
	g_Camera.HRotate = HRotate ;
	g_Camera.VRotate = VRotate ;
	g_Camera.TRotate = TRotate ;
	g_Camera.Position = Position ;

	// 行列の作成
	SinCosD( VRotate, &Sin, &Cos ) ;
	ZVec.x  =  0.0 ;
	ZVec.y  = -Sin ;
	ZVec.z  =  Cos ;

	YVec.z  =  Sin ;
	YVec.y  =  Cos ;
	YVec.x  =  0.0 ;

	SinCosD( HRotate, &Sin, &Cos ) ;
	ZVec.x  =  Sin * ZVec.z ;
	ZVec.z *=  Cos ;

	YVec.x  =  Sin * YVec.z ;
	YVec.z *=  Cos ;

	XVec.x  =  Cos ;
	XVec.y  =  0.0 ;
	XVec.z  = -Sin ;

	SinCosD( TRotate, &Sin, &Cos ) ;
	TVec.x = -Sin * XVec.x + Cos * YVec.x ;
	TVec.y = -Sin * XVec.y + Cos * YVec.y ;
	TVec.z = -Sin * XVec.z + Cos * YVec.z ;

	VectorAddD( &Target, &Position, &ZVec ) ;
	CreateLookAtMatrixD( &LookAt, &Position, &Target, &TVec ) ;

	// ビュー行列にセット
	SetTransformToViewD( &LookAt ) ;
	g_Camera.Matrix = LookAt ;

	// 視点と注視点を保存
	g_Camera.Position = Position ;
	g_Camera.Target   = Target ;
	g_Camera.Up       = TVec ;

//	Graphics_Camera_CalcCameraRollViewMatrix() ;

	// 終了
	return 0 ;
}

int SetCameraViewMatrixD( MATRIX_D ViewMatrix )
{
	// セットアップタイプをセット
	g_Camera.SetupType = CAMERA_SETUPTYPE_MATRIX ;

	// パラメータを保存
	g_Camera.Matrix = ViewMatrix ;

	// ビュー行列にセット
	SetTransformToViewD( &ViewMatrix ) ;

	// 終了
	return 0 ;
}

int SetCameraScreenCenterD( double x, double y )
{
	SyncDrawTarget() ;
	MATRIX_D ViewportMatrix ;

	// 値を保存
	g_Camera.ScreenCenterX = x ;
	g_Camera.ScreenCenterY = y ;

	// ビューポート行列の作成
	CreateViewportMatrixD(
		&ViewportMatrix,
		x,
		y,
		g_Draw.DrawSizeX * g_Draw.Draw3DScale,
		g_Draw.DrawSizeY * g_Draw.Draw3DScale ) ;

	// ビューポー行列としてセット
	SetTransformToViewportD( &ViewportMatrix ) ;

	// 終了
	return 0 ;
}

int SetupCamera_PerspectiveD( double Fov )
{
	// パラメータの保存
	g_Draw.ProjectionMatrixMode = 0 ;
	g_Draw.ProjFov = Fov ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}

int SetupCamera_OrthoD( double Size )
{
	// パラメータの保存
	g_Draw.ProjectionMatrixMode = 1 ;
	g_Draw.ProjSize = Size ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}

int SetupCamera_ProjectionMatrixD( MATRIX_D ProjectionMatrix )
{
	// パラメータの保存
	g_Draw.ProjectionMatrixMode = 2 ;
	g_Draw.ProjMatrix = ProjectionMatrix ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}

int SetCameraDotAspectD( double DotAspect )
{
	// パラメータの保存
	g_Draw.ProjDotAspect = DotAspect ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}

int CheckCameraViewClipD( VECTOR_D CheckPos )
{
	if( g_Draw.ClippingPlane[ 0 ].x * CheckPos.x + g_Draw.ClippingPlane[ 0 ].y * CheckPos.y + g_Draw.ClippingPlane[ 0 ].z * CheckPos.z + g_Draw.ClippingPlane[ 0 ].w < 0.0 ||
		g_Draw.ClippingPlane[ 1 ].x * CheckPos.x + g_Draw.ClippingPlane[ 1 ].y * CheckPos.y + g_Draw.ClippingPlane[ 1 ].z * CheckPos.z + g_Draw.ClippingPlane[ 1 ].w < 0.0 ||
		g_Draw.ClippingPlane[ 2 ].x * CheckPos.x + g_Draw.ClippingPlane[ 2 ].y * CheckPos.y + g_Draw.ClippingPlane[ 2 ].z * CheckPos.z + g_Draw.ClippingPlane[ 2 ].w < 0.0 ||
		g_Draw.ClippingPlane[ 3 ].x * CheckPos.x + g_Draw.ClippingPlane[ 3 ].y * CheckPos.y + g_Draw.ClippingPlane[ 3 ].z * CheckPos.z + g_Draw.ClippingPlane[ 3 ].w < 0.0 ||
		g_Draw.ClippingPlane[ 4 ].x * CheckPos.x + g_Draw.ClippingPlane[ 4 ].y * CheckPos.y + g_Draw.ClippingPlane[ 4 ].z * CheckPos.z + g_Draw.ClippingPlane[ 4 ].w < 0.0 ||
		g_Draw.ClippingPlane[ 5 ].x * CheckPos.x + g_Draw.ClippingPlane[ 5 ].y * CheckPos.y + g_Draw.ClippingPlane[ 5 ].z * CheckPos.z + g_Draw.ClippingPlane[ 5 ].w < 0.0 )
		return TRUE ;

	return FALSE ;
}

int CheckCameraViewClip_Dir( VECTOR CheckPos )
{
	int clip ;

	clip = 0 ;
	if( g_Draw.ClippingPlane[ 0 ].x * CheckPos.x + g_Draw.ClippingPlane[ 0 ].y * CheckPos.y + g_Draw.ClippingPlane[ 0 ].z * CheckPos.z + g_Draw.ClippingPlane[ 0 ].w < 0.0f ) clip |= DX_CAMERACLIP_LEFT ;
	if( g_Draw.ClippingPlane[ 1 ].x * CheckPos.x + g_Draw.ClippingPlane[ 1 ].y * CheckPos.y + g_Draw.ClippingPlane[ 1 ].z * CheckPos.z + g_Draw.ClippingPlane[ 1 ].w < 0.0f ) clip |= DX_CAMERACLIP_RIGHT ;
	if( g_Draw.ClippingPlane[ 2 ].x * CheckPos.x + g_Draw.ClippingPlane[ 2 ].y * CheckPos.y + g_Draw.ClippingPlane[ 2 ].z * CheckPos.z + g_Draw.ClippingPlane[ 2 ].w < 0.0f ) clip |= DX_CAMERACLIP_BOTTOM ;
	if( g_Draw.ClippingPlane[ 3 ].x * CheckPos.x + g_Draw.ClippingPlane[ 3 ].y * CheckPos.y + g_Draw.ClippingPlane[ 3 ].z * CheckPos.z + g_Draw.ClippingPlane[ 3 ].w < 0.0f ) clip |= DX_CAMERACLIP_TOP ;
	if( g_Draw.ClippingPlane[ 4 ].x * CheckPos.x + g_Draw.ClippingPlane[ 4 ].y * CheckPos.y + g_Draw.ClippingPlane[ 4 ].z * CheckPos.z + g_Draw.ClippingPlane[ 4 ].w < 0.0f ) clip |= DX_CAMERACLIP_BACK ;
	if( g_Draw.ClippingPlane[ 5 ].x * CheckPos.x + g_Draw.ClippingPlane[ 5 ].y * CheckPos.y + g_Draw.ClippingPlane[ 5 ].z * CheckPos.z + g_Draw.ClippingPlane[ 5 ].w < 0.0f ) clip |= DX_CAMERACLIP_FRONT ;

	return clip ;
}

int CheckCameraViewClip_DirD( VECTOR_D CheckPos )
{
	int clip ;

	clip = 0 ;
	if( g_Draw.ClippingPlane[ 0 ].x * CheckPos.x + g_Draw.ClippingPlane[ 0 ].y * CheckPos.y + g_Draw.ClippingPlane[ 0 ].z * CheckPos.z + g_Draw.ClippingPlane[ 0 ].w < 0.0 ) clip |= DX_CAMERACLIP_LEFT ;
	if( g_Draw.ClippingPlane[ 1 ].x * CheckPos.x + g_Draw.ClippingPlane[ 1 ].y * CheckPos.y + g_Draw.ClippingPlane[ 1 ].z * CheckPos.z + g_Draw.ClippingPlane[ 1 ].w < 0.0 ) clip |= DX_CAMERACLIP_RIGHT ;
	if( g_Draw.ClippingPlane[ 2 ].x * CheckPos.x + g_Draw.ClippingPlane[ 2 ].y * CheckPos.y + g_Draw.ClippingPlane[ 2 ].z * CheckPos.z + g_Draw.ClippingPlane[ 2 ].w < 0.0 ) clip |= DX_CAMERACLIP_BOTTOM ;
	if( g_Draw.ClippingPlane[ 3 ].x * CheckPos.x + g_Draw.ClippingPlane[ 3 ].y * CheckPos.y + g_Draw.ClippingPlane[ 3 ].z * CheckPos.z + g_Draw.ClippingPlane[ 3 ].w < 0.0 ) clip |= DX_CAMERACLIP_TOP ;
	if( g_Draw.ClippingPlane[ 4 ].x * CheckPos.x + g_Draw.ClippingPlane[ 4 ].y * CheckPos.y + g_Draw.ClippingPlane[ 4 ].z * CheckPos.z + g_Draw.ClippingPlane[ 4 ].w < 0.0 ) clip |= DX_CAMERACLIP_BACK ;
	if( g_Draw.ClippingPlane[ 5 ].x * CheckPos.x + g_Draw.ClippingPlane[ 5 ].y * CheckPos.y + g_Draw.ClippingPlane[ 5 ].z * CheckPos.z + g_Draw.ClippingPlane[ 5 ].w < 0.0 ) clip |= DX_CAMERACLIP_FRONT ;

	return clip ;
}

int CheckCameraViewClip_BoxD( VECTOR_D BoxPos1, VECTOR_D BoxPos2 )
{
	VECTOR_D CheckBoxPos[ 8 ] ;
	VECTOR_D Tmp ;

	Tmp   = BoxPos2   ; CheckBoxPos[ 0 ] = Tmp ;
	Tmp.x = BoxPos1.x ; CheckBoxPos[ 1 ] = Tmp ;
	Tmp.y = BoxPos1.y ; CheckBoxPos[ 2 ] = Tmp ;
	Tmp.x = BoxPos2.x ; CheckBoxPos[ 3 ] = Tmp ;
	Tmp.z = BoxPos1.z ; CheckBoxPos[ 4 ] = Tmp ;
	Tmp.y = BoxPos2.y ; CheckBoxPos[ 5 ] = Tmp ;
	Tmp.x = BoxPos1.x ; CheckBoxPos[ 6 ] = Tmp ;
	Tmp.y = BoxPos1.y ; CheckBoxPos[ 7 ] = Tmp ;

	return Graphics_Camera_CheckCameraViewClip_Box_PosDimD( CheckBoxPos ) ;
}

float GetCameraNear( void )
{
	return ( float )g_Draw.ProjNear ;
}

double GetCameraNearD( void )
{
	return g_Draw.ProjNear ;
}

float GetCameraFar( void )
{
	return ( float )g_Draw.ProjFar ;
}

double GetCameraFarD( void )
{
	return g_Draw.ProjFar ;
}

VECTOR	GetCameraPosition( void )
{
	return VConvDtoF( g_Camera.Position ) ;
}

VECTOR_D GetCameraPositionD( void )
{
	return g_Camera.Position ;
}

VECTOR	GetCameraTarget( void )
{
	return VConvDtoF( g_Camera.Target ) ;
}

VECTOR_D GetCameraTargetD( void )
{
	return g_Camera.Target ;
}

VECTOR	GetCameraUpVector( void )
{
	return VConvDtoF( g_Camera.Up ) ;
}

VECTOR_D GetCameraUpVectorD( void )
{
	return g_Camera.Up ;
}

VECTOR	GetCameraDownVector( void )
{
	return VConvDtoF( VScaleD( g_Camera.Up, -1.0 ) ) ;
}

VECTOR_D GetCameraDownVectorD( void )
{
	return VScaleD( g_Camera.Up, -1.0f ) ;
}

VECTOR	GetCameraRightVector( void )
{
	return VConvDtoF( VNormD( VCrossD( g_Camera.Up, VSubD( g_Camera.Target, g_Camera.Position ) ) ) ) ;
}

VECTOR_D GetCameraRightVectorD( void )
{
	return VNormD( VCrossD( g_Camera.Up, VSubD( g_Camera.Target, g_Camera.Position ) ) ) ;
}

VECTOR	GetCameraLeftVector( void )
{
	return VConvDtoF( VNormD( VCrossD( g_Camera.Up, VSubD( g_Camera.Position, g_Camera.Target ) ) ) ) ;
}

VECTOR_D GetCameraLeftVectorD( void )
{
	return VNormD( VCrossD( g_Camera.Up, VSubD( g_Camera.Position, g_Camera.Target ) ) ) ;
}

VECTOR GetCameraFrontVector( void )
{
	return VConvDtoF( VNormD( VSubD( g_Camera.Target, g_Camera.Position ) ) ) ;
}

VECTOR_D GetCameraFrontVectorD( void )
{
	return VNormD( VSubD( g_Camera.Target, g_Camera.Position ) ) ;
}

VECTOR GetCameraBackVector( void )
{
	return VConvDtoF( VNormD( VSubD( g_Camera.Position, g_Camera.Target ) ) ) ;
}

VECTOR_D GetCameraBackVectorD( void )
{
	return VNormD( VSubD( g_Camera.Position, g_Camera.Target ) ) ;
}

float	GetCameraAngleHRotate( void )
{
	return ( float )g_Camera.HRotate ;
}

double GetCameraAngleHRotateD( void )
{
	return g_Camera.HRotate ;
}

float	GetCameraAngleVRotate( void )
{
	return ( float )g_Camera.VRotate ;
}

double GetCameraAngleVRotateD( void )
{
	return g_Camera.VRotate ;
}

float	GetCameraAngleTRotate( void )
{
	return ( float )g_Camera.TRotate ;
}

double GetCameraAngleTRotateD( void )
{
	return g_Camera.TRotate ;
}

MATRIX_D GetCameraViewMatrixD( void )
{
	return g_Draw.ViewMatrix ;
}

MATRIX GetCameraBillboardMatrix( void )
{
	return g_Draw.BillboardMatrixF ;
}

MATRIX_D GetCameraBillboardMatrixD( void )
{
	return g_Draw.BillboardMatrix ;
}

int GetCameraScreenCenter( float  *x, float  *y )
{
	if( x != NULL )
	{
		*x = ( float )g_Camera.ScreenCenterX ;
	}

	if( y != NULL )
	{
		*y = ( float )g_Camera.ScreenCenterY ;
	}

	return 0 ;
}

int GetCameraScreenCenterD( double *x, double *y )
{
	if( x != NULL )
	{
		*x = g_Camera.ScreenCenterX ;
	}

	if( y != NULL )
	{
		*y = g_Camera.ScreenCenterY ;
	}

	return 0 ;
}

float GetCameraFov( void )
{
	return ( float )g_Draw.ProjFov ;
}

double GetCameraFovD( void )
{
	return g_Draw.ProjFov ;
}

float GetCameraSize( void )
{
	return ( float )g_Draw.ProjSize ;
}

double GetCameraSizeD( void )
{
	return g_Draw.ProjSize ;
}

MATRIX_D GetCameraProjectionMatrixD( void )
{
	return g_Draw.ProjectionMatrix ;
}

float GetCameraDotAspect( void )
{
	return ( float )g_Draw.ProjDotAspect ;
}

double GetCameraDotAspectD( void )
{
	return g_Draw.ProjDotAspect ;
}

MATRIX GetCameraViewportMatrix( void )
{
	return g_Draw.ViewportMatrixF ;
}

MATRIX_D GetCameraViewportMatrixD( void )
{
	return g_Draw.ViewportMatrix ;
}

MATRIX GetCameraAPIViewportMatrix( void )
{
	RefreshAPIViewportMatrix() ;
	return g_Draw.Direct3DViewportMatrixF ;
}

MATRIX_D GetCameraAPIViewportMatrixD( void )
{
	RefreshAPIViewportMatrix() ;
	return g_Draw.Direct3DViewportMatrix ;
}

VECTOR ConvWorldPosToViewPos( VECTOR WorldPos )
{
	return VConvDtoF( ConvWorldPosToViewPosD( VConvFtoD( WorldPos ) ) ) ;
}

VECTOR_D ConvWorldPosToViewPosD( VECTOR_D WorldPos )
{
	VECTOR_D ViewPos ;

	VectorTransformD( &ViewPos, &WorldPos, &g_Draw.ViewMatrix ) ;

	return ViewPos ;
}

VECTOR_D ConvWorldPosToScreenPosD( VECTOR_D WorldPos )
{
	double   w ;
	VECTOR_D ScreenPos ;

	// 座標変換
	w = 1.0 ;
	VectorTransform4D( &ScreenPos, &w, &WorldPos, &w, &g_Draw.Blend3DMatrix ) ;

	// 画面座標を返す
	w = 1.0 / w ;
	ScreenPos.x *= w ;
	ScreenPos.y *= w ;
	ScreenPos.z *= w ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( g_ReversedZ )
	{
		ScreenPos.z = 1.0 - ScreenPos.z ;
	}

	return ScreenPos ;
}

FLOAT4 ConvWorldPosToScreenPosPlusW( VECTOR WorldPos )
{
	VECTOR ScreenPos ;
	float w ;
	FLOAT4 Result ;

	// 座標変換
	w = 1.0f ;
	VectorTransform4( &ScreenPos, &w, &WorldPos, &w, &g_Draw.Blend3DMatrixF ) ;

	Result.x = ScreenPos.x ;
	Result.y = ScreenPos.y ;
	Result.z = ScreenPos.z ;
	Result.w = w ;

	return Result ;
}

DOUBLE4 ConvWorldPosToScreenPosPlusWD( VECTOR_D WorldPos )
{
	VECTOR_D ScreenPos ;
	double   w ;
	DOUBLE4 Result ;

	// 座標変換
	w = 1.0 ;
	VectorTransform4D( &ScreenPos, &w, &WorldPos, &w, &g_Draw.Blend3DMatrix ) ;

	Result.x = ScreenPos.x ;
	Result.y = ScreenPos.y ;
	Result.z = ScreenPos.z ;
	Result.w = w ;

	return Result ;
}

VECTOR_D ConvScreenPosToWorldPosD( VECTOR_D ScreenPos )
{
	double w ;
	VECTOR_D WorldPos ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( g_ReversedZ )
	{
		ScreenPos.z = 1.0 - ScreenPos.z ;
	}

	// ブレンド行列の逆行列が有効ではなかったら逆行列を構築する
	if( g_Draw.ValidInverseBlend3DMatrix == FALSE )
	{
		if( CreateInverseMatrixD( &g_Draw.InverseBlend3DMatrix, &g_Draw.Blend3DMatrix ) < 0 )
		{
			return VGetD( -1.0, -1.0, -1.0 ) ;
		}
		ConvertMatrixDtoF( &g_Draw.InverseBlend3DMatrixF, &g_Draw.InverseBlend3DMatrix ) ;
		g_Draw.ValidInverseBlend3DMatrix = TRUE ;
	}

	// 座標変換
	w = 1.0 ;
	VectorTransform4D( &WorldPos, &w, &ScreenPos, &w, &g_Draw.InverseBlend3DMatrix ) ;

	// ワールド座標を返す
	w = 1.0 / w ;
	WorldPos.x *= w ;
	WorldPos.y *= w ;
	WorldPos.z *= w ;
	return WorldPos ;
}

VECTOR ConvScreenPosToWorldPos_ZLinear( VECTOR ScreenPos )
{
	return VConvDtoF( ConvScreenPosToWorldPos_ZLinearD( VConvFtoD( ScreenPos ) ) ) ;
}

VECTOR_D ConvScreenPosToWorldPos_ZLinearD( VECTOR_D ScreenPos )
{
	double w, inz ;
	VECTOR_D WorldPos ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( g_ReversedZ )
	{
		ScreenPos.z = 1.0 - ScreenPos.z ;
	}

	// ブレンド行列の逆行列が有効ではなかったら逆行列を構築する
	if( g_Draw.ValidInverseBlend3DMatrix == FALSE )
	{
		if( CreateInverseMatrixD( &g_Draw.InverseBlend3DMatrix, &g_Draw.Blend3DMatrix ) < 0 )
		{
			return VGetD( -1.0, -1.0, -1.0 ) ;
		}
		ConvertMatrixDtoF( &g_Draw.InverseBlend3DMatrixF, &g_Draw.InverseBlend3DMatrix ) ;
		g_Draw.ValidInverseBlend3DMatrix = TRUE ;
	}

	// スクリーン座標をワールド座標に変換する際に使用する行列が有効ではなかったら構築する
	if( g_Draw.ValidConvScreenPosToWorldPosMatrix == FALSE )
	{
		MATRIX_D TempMatrix ;

		CreateMultiplyMatrixD( &TempMatrix, &g_Draw.ProjectionMatrix, &g_Draw.ViewportMatrix ) ;
		if( CreateInverseMatrixD( &g_Draw.ConvScreenPosToWorldPosMatrix, &TempMatrix ) < 0 )
		{
			return VGetD( -1.0, -1.0, -1.0 ) ;
		}
		g_Draw.ValidConvScreenPosToWorldPosMatrix = TRUE ;
	}

	// VectorTransform4 に渡すべき z 値を求める
	{
		double k1, k2, resz, testz, minz, maxz, sa, target, sikii_plus, sikii_minus ;
		int num ;

		k1 = ScreenPos.x * g_Draw.ConvScreenPosToWorldPosMatrix.m[0][2] + ScreenPos.y * g_Draw.ConvScreenPosToWorldPosMatrix.m[1][2] + g_Draw.ConvScreenPosToWorldPosMatrix.m[3][2] ;
		k2 = ScreenPos.x * g_Draw.ConvScreenPosToWorldPosMatrix.m[0][3] + ScreenPos.y * g_Draw.ConvScreenPosToWorldPosMatrix.m[1][3] + g_Draw.ConvScreenPosToWorldPosMatrix.m[3][3] ;
		target = ScreenPos.z * ( g_Draw.ProjFar - g_Draw.ProjNear ) + g_Draw.ProjNear ;
		testz = 0.5 ;
		sikii_plus  =  ( g_Draw.ProjFar - g_Draw.ProjNear ) / 100000.0 ;
		sikii_minus = -sikii_plus ;
		minz = 0.0 ;
		maxz = 1.0 ;
		for( num = 0 ; num < 20 ; num ++ )
		{
			resz = ( k1 + testz * g_Draw.ConvScreenPosToWorldPosMatrix.m[2][2] ) / ( k2 + testz * g_Draw.ConvScreenPosToWorldPosMatrix.m[2][3] ) ;
			if( resz > target )
			{
				maxz = testz ;
			}
			else
			{
				minz = testz ;
			}
			sa = resz - target ;
			if( sa < 0.0 )
			{
				if( sa > sikii_minus ) break ;
			}
			else
			{
				if( sa < sikii_plus  ) break ;
			}
			testz = ( maxz + minz ) * 0.5 ;
		}
		inz = testz ;
	}

	// 座標変換
	w = 1.0 ;
	ScreenPos.z = inz ;
	VectorTransform4D( &WorldPos, &w, &ScreenPos, &w, &g_Draw.InverseBlend3DMatrix ) ;

	// ワールド座標を返す
	w = 1.0 / w ;
	WorldPos.x *= w ;
	WorldPos.y *= w ;
	WorldPos.z *= w ;
	return WorldPos ;
}

// ---- 2D 描画の変換行列 ---------------------------------------------------------------------

int SetTransformTo2D( const MATRIX *Matrix )
{
	// 描画待機している描画物を、変える前の行列で描く
	FlushCurrentBatch();
	g_Valid2DMatrix = TRUE;
	g_2DMatrix = *Matrix;
	return 0;
}

int SetTransformTo2DD( const MATRIX_D *Matrix )
{
	MATRIX MatrixF;
	ConvertMatrixDtoF( &MatrixF, Matrix );
	return SetTransformTo2D( &MatrixF );
}

int ResetTransformTo2D( void )
{
	FlushCurrentBatch();
	g_Valid2DMatrix = FALSE;
	CreateIdentityMatrix( &g_2DMatrix );
	return 0;
}

bool Camera_Get2DMatrix( MATRIX *Out )
{
	if (g_Valid2DMatrix) *Out = g_2DMatrix;
	else CreateIdentityMatrix( Out );
	return g_Valid2DMatrix != FALSE;
}

// ---- 初期化 --------------------------------------------------------------------------------

void Camera_Initialize()
{
	std::memset(&g_Draw, 0, sizeof(g_Draw));
	g_MatrixSerial++;
	std::memset(&g_Camera, 0, sizeof(g_Camera));
	g_Draw.ProjectionMatrixMode = 0;
	g_Draw.ProjNear = 10.0;
	g_Draw.ProjFar = 10000.0;
	g_Draw.ProjDotAspect = 1.0;
	g_Draw.ProjFov = DEFAULT_FOV;
	g_Draw.ProjSize = 1.0;
	CreateIdentityMatrixD(&g_Draw.ProjMatrix);
	g_Draw.Draw3DScale = 1.0f;
	g_Valid2DMatrix = FALSE;
	CreateIdentityMatrix(&g_2DMatrix);
}

void Camera_SetupDefault()
{
	MATRIX mat;
	float D;
	SyncDrawTarget();
	SetCameraDotAspect(1.0f);
	CreateIdentityMatrix(&mat);
	SetTransformToWorld(&mat);
	g_Camera.ScreenCenterX = (double)g_Draw.DrawSizeX / 2.0;
	g_Camera.ScreenCenterY = (double)g_Draw.DrawSizeY / 2.0;
	SetCameraScreenCenterD(g_Camera.ScreenCenterX, g_Camera.ScreenCenterY);
	// z = 0.0 の位置で、ちょうど画面全体が写るカメラ
	{
		VECTOR up, at, eye;
		D = (float)((g_Draw.DrawSizeY / 2) / DEFAULT_TAN_FOV_HALF);
		eye.x = (float)g_Draw.DrawSizeX / 2;
		eye.y = (float)g_Draw.DrawSizeY / 2;
		eye.z = -D;
		at.x = eye.x;
		at.y = eye.y;
		at.z = eye.z + 1.0F;
		up.x = 0.0f;
		up.y = 1.0F;
		up.z = 0.0f;
		SetCameraPositionAndTargetAndUpVec(eye, at, up);
	}
	SetupCamera_Perspective(DEFAULT_FOV);
	SetCameraNearFar(D * 0.1f + DEFAULT_NEAR, D + DEFAULT_FAR);
}


