// ================================================================================================
// DX12Lib の確認用プログラム( 3D のカメラと変換行列。本家の式との全ビット比較 )
// 引数なしで 1 回実行して、「camera:」の行を貼ってください( リバースＺ と通常の両方を確認します )。
// ================================================================================================
#include "DxLib.h"
#include "graphic/3d/3d_internal.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <process.h>
#include <vector>
#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler.lib")

#pragma fp_contract(off)

namespace Ref
{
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
struct RDrawSetting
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
struct RCamera
{
	int SetupType;
	VECTOR_D Position, Target, Up;
	double HRotate, VRotate, TRotate;
	double ScreenCenterX, ScreenCenterY;
	MATRIX_D Matrix;
};
struct RGsys { RDrawSetting DrawSetting; RCamera Camera; };
static RGsys GSYS;
static void RefreshAPIViewport()
{
	const RDrawSetting& d = GSYS.DrawSetting;
	CreateViewportMatrixD(&GSYS.DrawSetting.Direct3DViewportMatrix,
		( double )( d.DrawArea.right  - d.DrawArea.left ) / 2.0 + d.DrawArea.left,
		( double )( d.DrawArea.bottom - d.DrawArea.top  ) / 2.0 + d.DrawArea.top,
		( double )( d.DrawArea.right  - d.DrawArea.left ),
		( double )( d.DrawArea.bottom - d.DrawArea.top  ) ) ;
	ConvertMatrixDtoF(&GSYS.DrawSetting.Direct3DViewportMatrixF, &GSYS.DrawSetting.Direct3DViewportMatrix);
}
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
static void Graphics_DrawSetting_RefreshProjectionMatrix( void );
static void Graphics_DrawSetting_RefreshBlend3DTransformMatrix( void );
static int Graphics_DrawSetting_SetTransformToProjection_Direct( const MATRIX_D *Matrix );
static void Graphics_Camera_CalcCameraRollViewMatrix( void );
static int Graphics_Camera_CheckCameraViewClip_Box_PosDim( VECTOR *CheckBoxPos );
static int Graphics_Camera_CheckCameraViewClip_Box_PosDimD( VECTOR_D *CheckBoxPos );
int R_SetCameraNearFar( float Near, float Far );
int R_SetCameraPositionAndTarget_UpVecY( VECTOR Position, VECTOR Target );
int R_SetCameraPositionAndTargetAndUpVec( VECTOR Position, VECTOR Target, VECTOR Up );
int R_SetCameraPositionAndAngle( VECTOR Position, float VRotate, float HRotate, float TRotate );
int R_SetCameraViewMatrix( MATRIX ViewMatrix );
int R_SetupCamera_Perspective( float Fov );
int R_SetupCamera_Ortho( float Size );
int R_SetupCamera_ProjectionMatrix( MATRIX ProjectionMatrix );
int R_SetCameraDotAspect( float DotAspect );
VECTOR R_ConvWorldPosToScreenPos( VECTOR WorldPos );
VECTOR R_ConvScreenPosToWorldPos( VECTOR ScreenPos );
int R_SetCameraScreenCenter( float x, float y );
int R_CheckCameraViewClip( VECTOR CheckPos );
int R_CheckCameraViewClip_Box( VECTOR BoxPos1, VECTOR BoxPos2 );
MATRIX R_GetCameraViewMatrix( void );
MATRIX R_GetCameraProjectionMatrix( void );
float R_GetBillboardPixelSize( VECTOR WorldPos, float WorldSize );
double R_GetBillboardPixelSizeD( VECTOR_D WorldPos, double WorldSize );
int R_SetUseRightHandClippingProcess( int Flag );
int R_GetUseRightHandClippingProcess( void );
int R_SetDraw3DScale( float Scale );
int R_SetTransformToWorld( const MATRIX *Matrix );
int R_SetTransformToWorldD( const MATRIX_D *Matrix );
int R_GetTransformToWorldMatrix( MATRIX *MatBuf );
int R_GetTransformToWorldMatrixD( MATRIX_D *MatBuf );
int R_SetTransformToView( const MATRIX *Matrix );
int R_SetTransformToViewD( const MATRIX_D *Matrix );
int R_GetTransformToViewMatrix( MATRIX *MatBuf );
int R_GetTransformToViewMatrixD( MATRIX_D *MatBuf );
int R_SetTransformToProjection( const MATRIX *Matrix );
int R_SetTransformToProjectionD( const MATRIX_D *Matrix );
int R_GetTransformToProjectionMatrix( MATRIX *MatBuf );
int R_GetTransformToProjectionMatrixD( MATRIX_D *MatBuf );
int R_SetTransformToViewport( const MATRIX *Matrix );
int R_SetTransformToViewportD( const MATRIX_D *Matrix );
int R_GetTransformToViewportMatrix( MATRIX *MatBuf );
int R_GetTransformToViewportMatrixD( MATRIX_D *MatBuf );
int R_GetTransformToAPIViewportMatrix( MATRIX *MatBuf );
int R_GetTransformToAPIViewportMatrixD( MATRIX_D *MatBuf );
int R_SetDefTransformMatrix( void );
int R_GetTransformPosition( VECTOR *LocalPos, float *x, float *y );
int R_GetTransformPositionD( VECTOR_D *LocalPos, double *x, double *y );
int R_SetCameraNearFarD( double Near, double Far );
int R_SetCameraPositionAndTarget_UpVecYD( VECTOR_D Position, VECTOR_D Target );
int R_SetCameraPositionAndTargetAndUpVecD( VECTOR_D Position, VECTOR_D Target, VECTOR_D Up );
int R_SetCameraPositionAndAngleD( VECTOR_D Position, double VRotate, double HRotate, double TRotate );
int R_SetCameraViewMatrixD( MATRIX_D ViewMatrix );
int R_SetCameraScreenCenterD( double x, double y );
int R_SetupCamera_PerspectiveD( double Fov );
int R_SetupCamera_OrthoD( double Size );
int R_SetupCamera_ProjectionMatrixD( MATRIX_D ProjectionMatrix );
int R_SetCameraDotAspectD( double DotAspect );
int R_CheckCameraViewClipD( VECTOR_D CheckPos );
int R_CheckCameraViewClip_Dir( VECTOR CheckPos );
int R_CheckCameraViewClip_DirD( VECTOR_D CheckPos );
int R_CheckCameraViewClip_BoxD( VECTOR_D BoxPos1, VECTOR_D BoxPos2 );
float R_GetCameraNear( void );
double R_GetCameraNearD( void );
float R_GetCameraFar( void );
double R_GetCameraFarD( void );
VECTOR R_GetCameraPosition( void );
VECTOR_D R_GetCameraPositionD( void );
VECTOR R_GetCameraTarget( void );
VECTOR_D R_GetCameraTargetD( void );
VECTOR R_GetCameraUpVector( void );
VECTOR_D R_GetCameraUpVectorD( void );
VECTOR R_GetCameraDownVector( void );
VECTOR_D R_GetCameraDownVectorD( void );
VECTOR R_GetCameraRightVector( void );
VECTOR_D R_GetCameraRightVectorD( void );
VECTOR R_GetCameraLeftVector( void );
VECTOR_D R_GetCameraLeftVectorD( void );
VECTOR R_GetCameraFrontVector( void );
VECTOR_D R_GetCameraFrontVectorD( void );
VECTOR R_GetCameraBackVector( void );
VECTOR_D R_GetCameraBackVectorD( void );
float R_GetCameraAngleHRotate( void );
double R_GetCameraAngleHRotateD( void );
float R_GetCameraAngleVRotate( void );
double R_GetCameraAngleVRotateD( void );
float R_GetCameraAngleTRotate( void );
double R_GetCameraAngleTRotateD( void );
MATRIX_D R_GetCameraViewMatrixD( void );
MATRIX R_GetCameraBillboardMatrix( void );
MATRIX_D R_GetCameraBillboardMatrixD( void );
int R_GetCameraScreenCenter( float *x, float *y );
int R_GetCameraScreenCenterD( double *x, double *y );
float R_GetCameraFov( void );
double R_GetCameraFovD( void );
float R_GetCameraSize( void );
double R_GetCameraSizeD( void );
MATRIX_D R_GetCameraProjectionMatrixD( void );
float R_GetCameraDotAspect( void );
double R_GetCameraDotAspectD( void );
MATRIX R_GetCameraViewportMatrix( void );
MATRIX_D R_GetCameraViewportMatrixD( void );
MATRIX R_GetCameraAPIViewportMatrix( void );
MATRIX_D R_GetCameraAPIViewportMatrixD( void );
VECTOR R_ConvWorldPosToViewPos( VECTOR WorldPos );
VECTOR_D R_ConvWorldPosToViewPosD( VECTOR_D WorldPos );
VECTOR_D R_ConvWorldPosToScreenPosD( VECTOR_D WorldPos );
FLOAT4 R_ConvWorldPosToScreenPosPlusW( VECTOR WorldPos );
DOUBLE4 R_ConvWorldPosToScreenPosPlusWD( VECTOR_D WorldPos );
VECTOR_D R_ConvScreenPosToWorldPosD( VECTOR_D ScreenPos );
VECTOR R_ConvScreenPosToWorldPos_ZLinear( VECTOR ScreenPos );
VECTOR_D R_ConvScreenPosToWorldPos_ZLinearD( VECTOR_D ScreenPos );

static void Graphics_DrawSetting_RefreshProjectionMatrix( void )
{
	double Aspect = 1.0 ;

	if( GSYS.DrawSetting.ProjectionMatrixMode != 2 )
	{
		Aspect = ( double )GSYS.DrawSetting.DrawSizeY / ( double )GSYS.DrawSetting.DrawSizeX * GSYS.DrawSetting.ProjDotAspect ;
	}

	switch( GSYS.DrawSetting.ProjectionMatrixMode )
	{
	case 0 :	// 遠近法
		CreatePerspectiveFovMatrixD( &GSYS.DrawSetting.ProjMatrix, GSYS.DrawSetting.ProjFov, GSYS.DrawSetting.ProjNear, GSYS.DrawSetting.ProjFar, Aspect ) ;

		// リバースＺの場合はリバースＺ行列に変換
		if( GSYS.DrawSetting.UseReversedZFlag )
		{
			MATRIX_D MulMatrix ;
			MulMatrix.m[ 0 ][ 0 ] = 1.0 ;	MulMatrix.m[ 0 ][ 1 ] = 0.0 ;	MulMatrix.m[ 0 ][ 2 ] =  0.0 ;	MulMatrix.m[ 0 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 1 ][ 0 ] = 0.0 ;	MulMatrix.m[ 1 ][ 1 ] = 1.0 ;	MulMatrix.m[ 1 ][ 2 ] =  0.0 ;	MulMatrix.m[ 1 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 2 ][ 0 ] = 0.0 ;	MulMatrix.m[ 2 ][ 1 ] = 0.0 ;	MulMatrix.m[ 2 ][ 2 ] = -1.0 ;	MulMatrix.m[ 2 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 3 ][ 0 ] = 0.0 ;	MulMatrix.m[ 3 ][ 1 ] = 0.0 ;	MulMatrix.m[ 3 ][ 2 ] =  1.0 ;	MulMatrix.m[ 3 ][ 3 ] = 1.0 ;
			CreateMultiplyMatrixD( &GSYS.DrawSetting.ProjMatrix, &GSYS.DrawSetting.ProjMatrix, &MulMatrix ) ;
		}
//		{
//			VECTOR_D VectorIn = VGetD( 0.0, 0.0, 20415.691406250000 ) ;
//			double V4In = 1.0 ;
//			VECTOR_D VectorOut ;
//			double V4Out ;
//			VectorTransform4D( &VectorOut, &V4Out, &VectorIn, &V4In, &GSYS.DrawSetting.ProjMatrix ) ;
//			V4In = 0.0 ;
//		}
		break ;

	case 1 :	// 正射影
		CreateOrthoMatrixD( &GSYS.DrawSetting.ProjMatrix, GSYS.DrawSetting.ProjSize, GSYS.DrawSetting.ProjNear, GSYS.DrawSetting.ProjFar, Aspect ) ;

		// リバースＺの場合はリバースＺ行列に変換
		if( GSYS.DrawSetting.UseReversedZFlag )
		{
			MATRIX_D MulMatrix ;
			MulMatrix.m[ 0 ][ 0 ] = 1.0 ;	MulMatrix.m[ 0 ][ 1 ] = 0.0 ;	MulMatrix.m[ 0 ][ 2 ] =  0.0 ;	MulMatrix.m[ 0 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 1 ][ 0 ] = 0.0 ;	MulMatrix.m[ 1 ][ 1 ] = 1.0 ;	MulMatrix.m[ 1 ][ 2 ] =  0.0 ;	MulMatrix.m[ 1 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 2 ][ 0 ] = 0.0 ;	MulMatrix.m[ 2 ][ 1 ] = 0.0 ;	MulMatrix.m[ 2 ][ 2 ] = -1.0 ;	MulMatrix.m[ 2 ][ 3 ] = 0.0 ;
			MulMatrix.m[ 3 ][ 0 ] = 0.0 ;	MulMatrix.m[ 3 ][ 1 ] = 0.0 ;	MulMatrix.m[ 3 ][ 2 ] =  1.0 ;	MulMatrix.m[ 3 ][ 3 ] = 1.0 ;
			CreateMultiplyMatrixD( &GSYS.DrawSetting.ProjMatrix, &GSYS.DrawSetting.ProjMatrix, &MulMatrix ) ;
		}
		break ;

	case 2 :	// 行列直指定
		break ;
	}

	Graphics_DrawSetting_SetTransformToProjection_Direct( &GSYS.DrawSetting.ProjMatrix ) ;
}
static void Graphics_DrawSetting_RefreshBlend3DTransformMatrix( void )
{
	if( GSYS.DrawSetting.ValidBlend3DMatrix == TRUE ) return ;

	CreateMultiplyMatrixD( &GSYS.DrawSetting.WorldViewMatrix, &GSYS.DrawSetting.WorldMatrix, &GSYS.DrawSetting.ViewMatrix ) ;
	CreateMultiplyMatrixD( &GSYS.DrawSetting.ViewProjectionViewportMatrix, &GSYS.DrawSetting.ViewMatrix, &GSYS.DrawSetting.ProjectionMatrix ) ;
	CreateMultiplyMatrixD( &GSYS.DrawSetting.ViewProjectionViewportMatrix, &GSYS.DrawSetting.ViewProjectionViewportMatrix, &GSYS.DrawSetting.ViewportMatrix ) ;
	CreateMultiplyMatrixD( &GSYS.DrawSetting.Blend3DMatrix, &GSYS.DrawSetting.WorldMatrix, &GSYS.DrawSetting.ViewProjectionViewportMatrix ) ;
	ConvertMatrixDtoF( &GSYS.DrawSetting.Blend3DMatrixF, &GSYS.DrawSetting.Blend3DMatrix ) ;

	GSYS.DrawSetting.BillboardMatrix.m[0][0] = GSYS.DrawSetting.ViewMatrix.m[0][0] ;
	GSYS.DrawSetting.BillboardMatrix.m[0][1] = GSYS.DrawSetting.ViewMatrix.m[1][0] ;
	GSYS.DrawSetting.BillboardMatrix.m[0][2] = GSYS.DrawSetting.ViewMatrix.m[2][0] ;
	GSYS.DrawSetting.BillboardMatrix.m[0][3] = 0.0F ;

	GSYS.DrawSetting.BillboardMatrix.m[1][0] = GSYS.DrawSetting.ViewMatrix.m[0][1] ;
	GSYS.DrawSetting.BillboardMatrix.m[1][1] = GSYS.DrawSetting.ViewMatrix.m[1][1] ;
	GSYS.DrawSetting.BillboardMatrix.m[1][2] = GSYS.DrawSetting.ViewMatrix.m[2][1] ;
	GSYS.DrawSetting.BillboardMatrix.m[1][3] = 0.0F ;

	GSYS.DrawSetting.BillboardMatrix.m[2][0] = GSYS.DrawSetting.ViewMatrix.m[0][2] ;
	GSYS.DrawSetting.BillboardMatrix.m[2][1] = GSYS.DrawSetting.ViewMatrix.m[1][2] ;
	GSYS.DrawSetting.BillboardMatrix.m[2][2] = GSYS.DrawSetting.ViewMatrix.m[2][2] ;
	GSYS.DrawSetting.BillboardMatrix.m[2][3] = 0.0F ;

	GSYS.DrawSetting.BillboardMatrix.m[3][0] =
	GSYS.DrawSetting.BillboardMatrix.m[3][1] =
	GSYS.DrawSetting.BillboardMatrix.m[3][2] =
	GSYS.DrawSetting.BillboardMatrix.m[3][3] = 0.0F ;

	ConvertMatrixDtoF( &GSYS.DrawSetting.BillboardMatrixF, &GSYS.DrawSetting.BillboardMatrix ) ;

	GSYS.DrawSetting.ValidInverseBlend3DMatrix          = FALSE ;
	GSYS.DrawSetting.ValidBlend3DMatrix                 = TRUE ;
	GSYS.DrawSetting.ValidConvScreenPosToWorldPosMatrix = FALSE ;

	if( GSYS.DrawSetting.DrawArea.left == GSYS.DrawSetting.DrawArea.right ||
		GSYS.DrawSetting.DrawArea.top  == GSYS.DrawSetting.DrawArea.bottom )
	{
		std::memset( GSYS.DrawSetting.ViewClipPos,   0, sizeof( GSYS.DrawSetting.ViewClipPos   ) ) ;
		std::memset( GSYS.DrawSetting.ClippingPlane, 0, sizeof( GSYS.DrawSetting.ClippingPlane ) ) ;
	}
	else
	{
		GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.left,  GSYS.DrawSetting.DrawAreaF.top,    0.0 ) ) ;
		GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 1 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.right, GSYS.DrawSetting.DrawAreaF.top,    0.0 ) ) ;
		GSYS.DrawSetting.ViewClipPos[ 0 ][ 1 ][ 0 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.left,  GSYS.DrawSetting.DrawAreaF.bottom, 0.0 ) ) ;
		GSYS.DrawSetting.ViewClipPos[ 0 ][ 1 ][ 1 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.right, GSYS.DrawSetting.DrawAreaF.bottom, 0.0 ) ) ;
		if( GSYS.DrawSetting.UseRightHandClippingProcess )
		{
			GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 0 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.left,  GSYS.DrawSetting.DrawAreaF.top,    -1.0 ) ) ;
			GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 1 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.right, GSYS.DrawSetting.DrawAreaF.top,    -1.0 ) ) ;
			GSYS.DrawSetting.ViewClipPos[ 1 ][ 1 ][ 0 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.left,  GSYS.DrawSetting.DrawAreaF.bottom, -1.0 ) ) ;
			GSYS.DrawSetting.ViewClipPos[ 1 ][ 1 ][ 1 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.right, GSYS.DrawSetting.DrawAreaF.bottom, -1.0 ) ) ;
		}
		else
		{
			GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 0 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.left,  GSYS.DrawSetting.DrawAreaF.top,    1.0 ) ) ;
			GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 1 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.right, GSYS.DrawSetting.DrawAreaF.top,    1.0 ) ) ;
			GSYS.DrawSetting.ViewClipPos[ 1 ][ 1 ][ 0 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.left,  GSYS.DrawSetting.DrawAreaF.bottom, 1.0 ) ) ;
			GSYS.DrawSetting.ViewClipPos[ 1 ][ 1 ][ 1 ] = R_ConvScreenPosToWorldPosD( VGetD( GSYS.DrawSetting.DrawAreaF.right, GSYS.DrawSetting.DrawAreaF.bottom, 1.0 ) ) ;
		}

		VECTOR_D Normal ;

		// ＸＺ平面
		Normal = VCrossD( VSubD( GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 0 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ] ), VSubD( GSYS.DrawSetting.ViewClipPos[ 0 ][ 1 ][ 0 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &GSYS.DrawSetting.ClippingPlane[ 0 ], &GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ], &Normal ) ;

		Normal = VCrossD( VSubD( GSYS.DrawSetting.ViewClipPos[ 0 ][ 1 ][ 1 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 1 ] ), VSubD( GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 1 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 1 ] ) ) ;
		CreateNormalizePlaneD( &GSYS.DrawSetting.ClippingPlane[ 1 ], &GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 1 ], &Normal ) ;

		// ＹＺ平面
		Normal = VCrossD( VSubD( GSYS.DrawSetting.ViewClipPos[ 1 ][ 1 ][ 0 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 1 ][ 0 ] ), VSubD( GSYS.DrawSetting.ViewClipPos[ 0 ][ 1 ][ 1 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 1 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &GSYS.DrawSetting.ClippingPlane[ 2 ], &GSYS.DrawSetting.ViewClipPos[ 0 ][ 1 ][ 0 ], &Normal ) ;

		Normal = VCrossD( VSubD( GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 1 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ] ), VSubD( GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 0 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &GSYS.DrawSetting.ClippingPlane[ 3 ], &GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ], &Normal ) ;

		// ＸＹ平面
		Normal = VCrossD( VSubD( GSYS.DrawSetting.ViewClipPos[ 0 ][ 1 ][ 0 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ] ), VSubD( GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 1 ], GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &GSYS.DrawSetting.ClippingPlane[ 4 ], &GSYS.DrawSetting.ViewClipPos[ 0 ][ 0 ][ 0 ], &Normal ) ;

		Normal = VCrossD( VSubD( GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 1 ], GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 0 ] ), VSubD( GSYS.DrawSetting.ViewClipPos[ 1 ][ 1 ][ 0 ], GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 0 ] ) ) ;
		CreateNormalizePlaneD( &GSYS.DrawSetting.ClippingPlane[ 5 ], &GSYS.DrawSetting.ViewClipPos[ 1 ][ 0 ][ 0 ], &Normal ) ;
	}
}
static int Graphics_DrawSetting_SetTransformToProjection_Direct( const MATRIX_D *Matrix )
{

	// データを保存
	GSYS.DrawSetting.ProjectionMatrix = *Matrix ;
	ConvertMatrixDtoF( &GSYS.DrawSetting.ProjectionMatrixF, &GSYS.DrawSetting.ProjectionMatrix ) ;
	GSYS.DrawSetting.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}
static void Graphics_Camera_CalcCameraRollViewMatrix( void )
{
	VECTOR_D XVec, YVec, ZVec ;
	double Sin, Cos, f ;

	XVec.x = GSYS.DrawSetting.ViewMatrix.m[ 0 ][ 0 ] ;
	XVec.y = GSYS.DrawSetting.ViewMatrix.m[ 1 ][ 0 ] ;
	XVec.z = GSYS.DrawSetting.ViewMatrix.m[ 2 ][ 0 ] ;

	YVec.x = GSYS.DrawSetting.ViewMatrix.m[ 0 ][ 1 ] ;
	YVec.y = GSYS.DrawSetting.ViewMatrix.m[ 1 ][ 1 ] ;
	YVec.z = GSYS.DrawSetting.ViewMatrix.m[ 2 ][ 1 ] ;

	ZVec.x = GSYS.DrawSetting.ViewMatrix.m[ 0 ][ 2 ] ;
	ZVec.y = GSYS.DrawSetting.ViewMatrix.m[ 1 ][ 2 ] ;
	ZVec.z = GSYS.DrawSetting.ViewMatrix.m[ 2 ][ 2 ] ;

	if( ZVec.x < 0.00000001 && ZVec.x > -0.00000001 &&
		ZVec.z < 0.00000001 && ZVec.z > -0.00000001 )
	{
		GSYS.Camera.HRotate = 0.0 ;
		if( ZVec.y < 0.0 )
		{
			GSYS.Camera.VRotate =  CAMERA_PI / 2.0 ;
			GSYS.Camera.TRotate = atan2( -YVec.x, YVec.z ) ;
		}
		else
		{
			GSYS.Camera.VRotate = -CAMERA_PI / 2.0 ;
			GSYS.Camera.TRotate = atan2( -YVec.x, -YVec.z ) ;
		}
	}
	else
	{
		if( YVec.y < 0.0 )
		{
			GSYS.Camera.HRotate = atan2( -ZVec.x, -ZVec.z ) ;

			SinCosD( -GSYS.Camera.HRotate, &Sin, &Cos ) ;
			f      = XVec.z * Cos - XVec.x * Sin ;
			XVec.x = XVec.z * Sin + XVec.x * Cos ;
			XVec.z = f ;

			f      = ZVec.z * Cos - ZVec.x * Sin ;
			ZVec.x = ZVec.z * Sin + ZVec.x * Cos ;
			ZVec.z = f ;

			if( ZVec.y > 0.0 )
			{
				GSYS.Camera.VRotate = -atan2( -ZVec.z,  ZVec.y ) - CAMERA_PI / 2.0 ;
			}
			else
			{
				GSYS.Camera.VRotate =  atan2( -ZVec.z, -ZVec.y ) + CAMERA_PI / 2.0 ;
			}

			SinCosD( -GSYS.Camera.VRotate, &Sin, &Cos ) ;
			f      = XVec.y * Cos - XVec.z * Sin ;
			XVec.z = XVec.y * Sin + XVec.z * Cos ;
			XVec.y = f ;

			f      = ZVec.y * Cos - ZVec.z * Sin ;
			ZVec.z = ZVec.y * Sin + ZVec.z * Cos ;
			ZVec.y = f ;

			GSYS.Camera.TRotate = atan2( XVec.y, XVec.x ) ;
		}
		else
		{
			GSYS.Camera.HRotate = atan2( ZVec.x, ZVec.z ) ;

			SinCosD( -GSYS.Camera.HRotate, &Sin, &Cos ) ;
			f      = XVec.z * Cos - XVec.x * Sin ;
			XVec.x = XVec.z * Sin + XVec.x * Cos ;
			XVec.z = f ;

			f      = ZVec.z * Cos - ZVec.x * Sin ;
			ZVec.x = ZVec.z * Sin + ZVec.x * Cos ;
			ZVec.z = f ;

			GSYS.Camera.VRotate = atan2( -ZVec.y, ZVec.z ) ;

			SinCosD( -GSYS.Camera.VRotate, &Sin, &Cos ) ;
			f      = XVec.y * Cos - XVec.z * Sin ;
			XVec.z = XVec.y * Sin + XVec.z * Cos ;
			XVec.y = f ;

			f      = ZVec.y * Cos - ZVec.z * Sin ;
			ZVec.z = ZVec.y * Sin + ZVec.z * Cos ;
			ZVec.y = f ;

			GSYS.Camera.TRotate = atan2( XVec.y, XVec.x ) ;
		}
	}

//	R_DrawFormatString( 0, 20, R_GetColor( 255,255,255 ), "H:%.3f V:%.3f T:%.3f", GSYS.Camera.HRotate, GSYS.Camera.VRotate, GSYS.Camera.TRotate ) ;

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
		if( GSYS.DrawSetting.ClippingPlane[ 0 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 0 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 0 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 0 ].w < 0.0f ) clip[ i ] |= CLIP_XM ;
		if( GSYS.DrawSetting.ClippingPlane[ 1 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 1 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 1 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 1 ].w < 0.0f ) clip[ i ] |= CLIP_XP ;
		if( GSYS.DrawSetting.ClippingPlane[ 2 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 2 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 2 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 2 ].w < 0.0f ) clip[ i ] |= CLIP_YM ;
		if( GSYS.DrawSetting.ClippingPlane[ 3 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 3 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 3 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 3 ].w < 0.0f ) clip[ i ] |= CLIP_YP ;
		if( GSYS.DrawSetting.ClippingPlane[ 4 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 4 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 4 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 4 ].w < 0.0f ) clip[ i ] |= CLIP_ZM ;
		if( GSYS.DrawSetting.ClippingPlane[ 5 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 5 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 5 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 5 ].w < 0.0f ) clip[ i ] |= CLIP_ZP ;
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
		if( GSYS.DrawSetting.ClippingPlane[ 0 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 0 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 0 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 0 ].w < 0.0 ) clip[ i ] |= CLIP_XM ;
		if( GSYS.DrawSetting.ClippingPlane[ 1 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 1 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 1 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 1 ].w < 0.0 ) clip[ i ] |= CLIP_XP ;
		if( GSYS.DrawSetting.ClippingPlane[ 2 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 2 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 2 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 2 ].w < 0.0 ) clip[ i ] |= CLIP_YM ;
		if( GSYS.DrawSetting.ClippingPlane[ 3 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 3 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 3 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 3 ].w < 0.0 ) clip[ i ] |= CLIP_YP ;
		if( GSYS.DrawSetting.ClippingPlane[ 4 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 4 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 4 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 4 ].w < 0.0 ) clip[ i ] |= CLIP_ZM ;
		if( GSYS.DrawSetting.ClippingPlane[ 5 ].x * pos->x + GSYS.DrawSetting.ClippingPlane[ 5 ].y * pos->y + GSYS.DrawSetting.ClippingPlane[ 5 ].z * pos->z + GSYS.DrawSetting.ClippingPlane[ 5 ].w < 0.0 ) clip[ i ] |= CLIP_ZP ;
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
int R_SetCameraNearFar( float Near, float Far )
{
	return R_SetCameraNearFarD( Near, Far ) ;
}
int R_SetCameraPositionAndTarget_UpVecY( VECTOR Position, VECTOR Target )
{
	return R_SetCameraPositionAndTarget_UpVecYD( VConvFtoD( Position ), VConvFtoD( Target ) ) ;
}
int R_SetCameraPositionAndTargetAndUpVec( VECTOR Position, VECTOR Target, VECTOR Up )
{
	return R_SetCameraPositionAndTargetAndUpVecD( VConvFtoD( Position ), VConvFtoD( Target ), VConvFtoD( Up ) ) ;
}
int R_SetCameraPositionAndAngle( VECTOR Position, float VRotate, float HRotate, float TRotate )
{
	return R_SetCameraPositionAndAngleD( VConvFtoD( Position ), VRotate, HRotate, TRotate ) ;
}
int R_SetCameraViewMatrix( MATRIX ViewMatrix )
{
	MATRIX_D ViewMatrixD ;

	ConvertMatrixFtoD( &ViewMatrixD, &ViewMatrix ) ;

	// ビュー行列にセット
	R_SetCameraViewMatrixD( ViewMatrixD ) ;

	// 終了
	return 0 ;
}
int R_SetupCamera_Perspective( float Fov )
{
	return R_SetupCamera_PerspectiveD( Fov ) ;
}
int R_SetupCamera_Ortho( float Size )
{
	return R_SetupCamera_OrthoD( Size ) ;
}
int R_SetupCamera_ProjectionMatrix( MATRIX ProjectionMatrix )
{
	MATRIX_D ProjectionMatrixD ;

	ConvertMatrixFtoD( &ProjectionMatrixD, &ProjectionMatrix ) ;

	return R_SetupCamera_ProjectionMatrixD( ProjectionMatrixD ) ;
}
int R_SetCameraDotAspect( float DotAspect )
{
	return R_SetCameraDotAspectD( DotAspect ) ;
}
VECTOR R_ConvWorldPosToScreenPos( VECTOR WorldPos )
{
	float w ;
	VECTOR ScreenPos ;

	// 座標変換
	w = 1.0F ;
	VectorTransform4( &ScreenPos, &w, &WorldPos, &w, &GSYS.DrawSetting.Blend3DMatrixF ) ;

	// 画面座標を返す
	w = 1.0F / w ;
	ScreenPos.x *= w ;
	ScreenPos.y *= w ;
	ScreenPos.z *= w ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( GSYS.DrawSetting.UseReversedZFlag )
	{
		ScreenPos.z = 1.0f - ScreenPos.z ;
	}

	return ScreenPos ;
}
VECTOR R_ConvScreenPosToWorldPos( VECTOR ScreenPos )
{
	float w ;
	VECTOR WorldPos ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( GSYS.DrawSetting.UseReversedZFlag )
	{
		ScreenPos.z = 1.0f - ScreenPos.z ;
	}

	// ブレンド行列の逆行列が有効ではなかったら逆行列を構築する
	if( GSYS.DrawSetting.ValidInverseBlend3DMatrix == FALSE )
	{
		if( CreateInverseMatrixD( &GSYS.DrawSetting.InverseBlend3DMatrix, &GSYS.DrawSetting.Blend3DMatrix ) < 0 )
		{
			return VGet( -1.0f, -1.0f, -1.0f ) ;
		}
		ConvertMatrixDtoF( &GSYS.DrawSetting.InverseBlend3DMatrixF, &GSYS.DrawSetting.InverseBlend3DMatrix ) ;
		GSYS.DrawSetting.ValidInverseBlend3DMatrix = TRUE ;
	}

	// 座標変換
	w = 1.0F ;
	VectorTransform4( &WorldPos, &w, &ScreenPos, &w, &GSYS.DrawSetting.InverseBlend3DMatrixF ) ;

	// ワールド座標を返す
	w = 1.0F / w ;
	WorldPos.x *= w ;
	WorldPos.y *= w ;
	WorldPos.z *= w ;
	return WorldPos ;
}
int R_SetCameraScreenCenter( float x, float y )
{
	return R_SetCameraScreenCenterD( x, y ) ;
}
int R_CheckCameraViewClip( VECTOR CheckPos )
{
	if( GSYS.DrawSetting.ClippingPlane[ 0 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 0 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 0 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 0 ].w < 0.0f ||
		GSYS.DrawSetting.ClippingPlane[ 1 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 1 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 1 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 1 ].w < 0.0f ||
		GSYS.DrawSetting.ClippingPlane[ 2 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 2 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 2 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 2 ].w < 0.0f ||
		GSYS.DrawSetting.ClippingPlane[ 3 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 3 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 3 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 3 ].w < 0.0f ||
		GSYS.DrawSetting.ClippingPlane[ 4 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 4 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 4 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 4 ].w < 0.0f ||
		GSYS.DrawSetting.ClippingPlane[ 5 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 5 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 5 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 5 ].w < 0.0f )
		return TRUE ;

	return FALSE ;
}
int R_CheckCameraViewClip_Box( VECTOR BoxPos1, VECTOR BoxPos2 )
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
MATRIX R_GetCameraViewMatrix( void )
{
	MATRIX Result ;

	ConvertMatrixDtoF( &Result, &GSYS.DrawSetting.ViewMatrix ) ;
	return Result ;
}
MATRIX R_GetCameraProjectionMatrix( void )
{
	return GSYS.DrawSetting.ProjectionMatrixF ;
}
float R_GetBillboardPixelSize( VECTOR WorldPos, float WorldSize )
{
	return ( float )R_GetBillboardPixelSizeD( VConvFtoD( WorldPos ), WorldSize ) ;
}
double R_GetBillboardPixelSizeD( VECTOR_D WorldPos, double WorldSize )
{
	VECTOR_D ScreenPos, ScreenLeft, ScreenRightDirection ;

	ScreenPos            = R_ConvWorldPosToScreenPosD( WorldPos ) ;
	ScreenRightDirection = VNormD( VGetD( GSYS.DrawSetting.ViewMatrix.m[ 0 ][ 0 ], GSYS.DrawSetting.ViewMatrix.m[ 1 ][ 0 ], GSYS.DrawSetting.ViewMatrix.m[ 2 ][ 0 ] ) ) ;
	ScreenLeft           = R_ConvWorldPosToScreenPosD( VSubD( WorldPos, VScaleD( ScreenRightDirection, WorldSize / 2.0 ) ) ) ;
	return VSubD( ScreenPos, ScreenLeft ).x * 2.0 ;
}
int R_SetUseRightHandClippingProcess( int Flag )
{
	Flag = Flag == FALSE ? FALSE : TRUE ;

	if( GSYS.DrawSetting.UseRightHandClippingProcess == Flag )
	{
		return 0 ;
	}

	// フラグを保存
	GSYS.DrawSetting.UseRightHandClippingProcess = Flag ;

	// クリッピング行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}
int R_GetUseRightHandClippingProcess( void )
{
	return GSYS.DrawSetting.UseRightHandClippingProcess ;
}
int R_SetDraw3DScale( float Scale )
{
	// スケール値を補正
	if( Scale < 0.00001f && Scale > -0.00001f )
		Scale = 1.0f ;

	// スケール値を保存
	GSYS.DrawSetting.Draw3DScale = Scale ;

	// 消失点の再計算
	R_SetCameraScreenCenterD( GSYS.Camera.ScreenCenterX, GSYS.Camera.ScreenCenterY ) ;

	// 終了
	return 0 ;
}
int R_SetTransformToWorld( const MATRIX *Matrix )
{

	// データを保存
	GSYS.DrawSetting.WorldMatrixF = *Matrix ;
	ConvertMatrixFtoD( &GSYS.DrawSetting.WorldMatrix, &GSYS.DrawSetting.WorldMatrixF ) ;
	GSYS.DrawSetting.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}
int R_SetTransformToWorldD( const MATRIX_D *Matrix )
{

	// データを保存
	GSYS.DrawSetting.WorldMatrix = *Matrix ;
	ConvertMatrixDtoF( &GSYS.DrawSetting.WorldMatrixF, &GSYS.DrawSetting.WorldMatrix ) ;
	GSYS.DrawSetting.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}
int R_GetTransformToWorldMatrix( MATRIX *MatBuf )
{
	ConvertMatrixDtoF( MatBuf, &GSYS.DrawSetting.WorldMatrix ) ;

	// 終了
	return 0 ;
}
int R_GetTransformToWorldMatrixD( MATRIX_D *MatBuf )
{
	*MatBuf = GSYS.DrawSetting.WorldMatrix ;

	// 終了
	return 0 ;
}
int R_SetTransformToView( const MATRIX *Matrix )
{

	// データを保存
	GSYS.DrawSetting.ViewMatrixF      = *Matrix ;
	ConvertMatrixFtoD( &GSYS.DrawSetting.ViewMatrix, &GSYS.DrawSetting.ViewMatrixF ) ;
	GSYS.DrawSetting.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}
int R_SetTransformToViewD( const MATRIX_D *Matrix )
{

	// データを保存
	GSYS.DrawSetting.ViewMatrix       = *Matrix ;
	ConvertMatrixDtoF( &GSYS.DrawSetting.ViewMatrixF, &GSYS.DrawSetting.ViewMatrix ) ;
	GSYS.DrawSetting.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}
int R_GetTransformToViewMatrix( MATRIX *MatBuf )
{
	ConvertMatrixDtoF( MatBuf, &GSYS.DrawSetting.ViewMatrix ) ;

	// 終了
	return 0 ;
}
int R_GetTransformToViewMatrixD( MATRIX_D *MatBuf )
{
	*MatBuf = GSYS.DrawSetting.ViewMatrix ;

	// 終了
	return 0 ;
}
int R_SetTransformToProjection( const MATRIX *Matrix )
{
	return R_SetupCamera_ProjectionMatrix( *Matrix ) ;
}
int R_SetTransformToProjectionD( const MATRIX_D *Matrix )
{
	return R_SetupCamera_ProjectionMatrixD( *Matrix ) ;
}
int R_GetTransformToProjectionMatrix( MATRIX *MatBuf )
{
	*MatBuf = GSYS.DrawSetting.ProjectionMatrixF ;

	// 終了
	return 0 ;
}
int R_GetTransformToProjectionMatrixD( MATRIX_D *MatBuf )
{
	*MatBuf = GSYS.DrawSetting.ProjectionMatrix ;

	// 終了
	return 0 ;
}
int R_SetTransformToViewport( const MATRIX *Matrix )
{

	// データを保存
	GSYS.DrawSetting.ViewportMatrixF   = *Matrix ;
	ConvertMatrixFtoD( &GSYS.DrawSetting.ViewportMatrix, &GSYS.DrawSetting.ViewportMatrixF ) ;
	GSYS.DrawSetting.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}
int R_SetTransformToViewportD( const MATRIX_D *Matrix )
{

	// データを保存
	GSYS.DrawSetting.ViewportMatrix   = *Matrix ;
	ConvertMatrixDtoF( &GSYS.DrawSetting.ViewportMatrixF, &GSYS.DrawSetting.ViewportMatrix ) ;
	GSYS.DrawSetting.ValidBlend3DMatrix = FALSE ;

	// 全ての３Ｄ行列を掛け合わせた行列を更新
	Graphics_DrawSetting_RefreshBlend3DTransformMatrix() ;

	// 終了
	return 0 ;
}
int R_GetTransformToViewportMatrix( MATRIX *MatBuf )
{
	*MatBuf = GSYS.DrawSetting.ViewportMatrixF ;

	// 終了
	return 0 ;
}
int R_GetTransformToViewportMatrixD( MATRIX_D *MatBuf )
{
	*MatBuf = GSYS.DrawSetting.ViewportMatrix ;

	// 終了
	return 0 ;
}
int R_GetTransformToAPIViewportMatrix( MATRIX *MatBuf )
{
	RefreshAPIViewport() ;
	*MatBuf = GSYS.DrawSetting.Direct3DViewportMatrixF ;

	// 終了
	return 0 ;
}
int R_GetTransformToAPIViewportMatrixD( MATRIX_D *MatBuf )
{
	RefreshAPIViewport() ;
	*MatBuf = GSYS.DrawSetting.Direct3DViewportMatrix ;

	// 終了
	return 0 ;
}
int R_SetDefTransformMatrix( void )
{
	MATRIX_D mat ;
	double D ;

	// ワールド変換行列は単位行列
	CreateIdentityMatrixD( &mat ) ;
	R_SetTransformToWorldD( &mat ) ;

	// ビューポート行列のセット
	CreateViewportMatrixD(
		&mat,
		( double )GSYS.DrawSetting.DrawSizeX / 2,
		( double )GSYS.DrawSetting.DrawSizeY / 2,
		( double )( GSYS.DrawSetting.DrawSizeX * GSYS.DrawSetting.Draw3DScale ),
		( double )( GSYS.DrawSetting.DrawSizeY * GSYS.DrawSetting.Draw3DScale )
	) ;
	R_SetTransformToViewportD( &mat ) ;

	// ビュー行列は z = 0.0 の時に丁度スクリーン全体が写る位置と方向を持つカメラを
	{
		VECTOR_D up, at, eye ;
		int w, h ;

		w = GSYS.DrawSetting.DrawSizeX ;
		h = GSYS.DrawSetting.DrawSizeY ;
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
		R_SetTransformToViewD( &mat ) ;
	}

	// プロジェクション行列は普通に
	CreatePerspectiveFovMatrixD( &mat, FOV, D * 0.1, D + FARZ, -1.0f ) ;
	R_SetTransformToProjectionD( &mat ) ;

	// 終了
	return 0 ;
}
int R_GetTransformPosition( VECTOR *LocalPos, float *x, float *y )
{
	float w ;
	VECTOR ScreenPos ;

	if( LocalPos == NULL ) return -1 ;

	// 座標変換
	w = 1.0F ;
	VectorTransform4(
		&ScreenPos, &w,
		LocalPos,   &w,
		&GSYS.DrawSetting.Blend3DMatrixF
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
int R_GetTransformPositionD( VECTOR_D *LocalPos, double *x, double *y )
{
	double w ;
	VECTOR_D ScreenPos ;

	if( LocalPos == NULL ) return -1 ;

	// 座標変換
	w = 1.0 ;
	VectorTransform4D(
		&ScreenPos, &w,
		LocalPos,   &w,
		&GSYS.DrawSetting.Blend3DMatrix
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
int R_SetCameraNearFarD( double Near, double Far )
{
	// パラメータの保存
	GSYS.DrawSetting.ProjNear = Near ;
	GSYS.DrawSetting.ProjFar = Far ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}
int R_SetCameraPositionAndTarget_UpVecYD( VECTOR_D Position, VECTOR_D Target )
{
	VECTOR_D Up = { 0.0, 1.0, 0.0 }, Side, Dir ;
	MATRIX_D LookAt ;

	// セットアップタイプをセット
	GSYS.Camera.SetupType = CAMERA_SETUPTYPE_POS_TARG ;

	// 視点と注視点を保存
	GSYS.Camera.Position = Position ;
	GSYS.Camera.Target   = Target ;

	// アップベクトルを算出
	VectorSubD( &Dir, &GSYS.Camera.Target, &GSYS.Camera.Position ) ;
	VectorOuterProductD( &Side, &Dir, &Up ) ;
	VectorOuterProductD( &GSYS.Camera.Up, &Side, &Dir ) ;
	VectorNormalizeD( &GSYS.Camera.Up, &GSYS.Camera.Up ) ;

	// 行列の作成
	CreateLookAtMatrixD( &LookAt, &GSYS.Camera.Position, &GSYS.Camera.Target, &GSYS.Camera.Up ) ;

	// ビュー行列にセット
	R_SetTransformToViewD( &LookAt ) ;
	GSYS.Camera.Matrix = LookAt ;

	// 回転角度を算出
	Graphics_Camera_CalcCameraRollViewMatrix() ;

	// 終了
	return 0 ;
}
int R_SetCameraPositionAndTargetAndUpVecD( VECTOR_D Position, VECTOR_D Target, VECTOR_D Up )
{
	VECTOR_D Side, Dir ;
	MATRIX_D LookAt ;

	// セットアップタイプをセット
	GSYS.Camera.SetupType = CAMERA_SETUPTYPE_POS_TARG_UP ;

	// 視点と注視点を保存
	GSYS.Camera.Position = Position ;
	GSYS.Camera.Target   = Target ;

	// アップベクトルを算出
	VectorSubD( &Dir, &Target, &Position ) ;
	VectorOuterProductD( &Side, &Dir, &Up ) ;
	VectorOuterProductD( &GSYS.Camera.Up, &Side, &Dir ) ;
	VectorNormalizeD( &GSYS.Camera.Up, &GSYS.Camera.Up ) ;

	// 行列の作成
	CreateLookAtMatrixD( &LookAt, &GSYS.Camera.Position, &GSYS.Camera.Target, &GSYS.Camera.Up ) ;

	// ビュー行列にセット
	R_SetTransformToViewD( &LookAt ) ;
	GSYS.Camera.Matrix = LookAt ;

	// 回転角度を算出
	Graphics_Camera_CalcCameraRollViewMatrix() ;

	// 終了
	return 0 ;
}
int R_SetCameraPositionAndAngleD( VECTOR_D Position, double VRotate, double HRotate, double TRotate )
{
	VECTOR_D ZVec, YVec, XVec, TVec, Target ;
	MATRIX_D LookAt ;
	double Sin, Cos ;

	// セットアップタイプをセット
	GSYS.Camera.SetupType = CAMERA_SETUPTYPE_POS_ANGLE ;

	// 水平回転角度、垂直回転角度、捻り回転角度、視点を保存する
	GSYS.Camera.HRotate = HRotate ;
	GSYS.Camera.VRotate = VRotate ;
	GSYS.Camera.TRotate = TRotate ;
	GSYS.Camera.Position = Position ;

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
	R_SetTransformToViewD( &LookAt ) ;
	GSYS.Camera.Matrix = LookAt ;

	// 視点と注視点を保存
	GSYS.Camera.Position = Position ;
	GSYS.Camera.Target   = Target ;
	GSYS.Camera.Up       = TVec ;

//	Graphics_Camera_CalcCameraRollViewMatrix() ;

	// 終了
	return 0 ;
}
int R_SetCameraViewMatrixD( MATRIX_D ViewMatrix )
{
	// セットアップタイプをセット
	GSYS.Camera.SetupType = CAMERA_SETUPTYPE_MATRIX ;

	// パラメータを保存
	GSYS.Camera.Matrix = ViewMatrix ;

	// ビュー行列にセット
	R_SetTransformToViewD( &ViewMatrix ) ;

	// 終了
	return 0 ;
}
int R_SetCameraScreenCenterD( double x, double y )
{
	MATRIX_D ViewportMatrix ;

	// 値を保存
	GSYS.Camera.ScreenCenterX = x ;
	GSYS.Camera.ScreenCenterY = y ;

	// ビューポート行列の作成
	CreateViewportMatrixD(
		&ViewportMatrix,
		x,
		y,
		GSYS.DrawSetting.DrawSizeX * GSYS.DrawSetting.Draw3DScale,
		GSYS.DrawSetting.DrawSizeY * GSYS.DrawSetting.Draw3DScale ) ;

	// ビューポー行列としてセット
	R_SetTransformToViewportD( &ViewportMatrix ) ;

	// 終了
	return 0 ;
}
int R_SetupCamera_PerspectiveD( double Fov )
{
	// パラメータの保存
	GSYS.DrawSetting.ProjectionMatrixMode = 0 ;
	GSYS.DrawSetting.ProjFov = Fov ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}
int R_SetupCamera_OrthoD( double Size )
{
	// パラメータの保存
	GSYS.DrawSetting.ProjectionMatrixMode = 1 ;
	GSYS.DrawSetting.ProjSize = Size ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}
int R_SetupCamera_ProjectionMatrixD( MATRIX_D ProjectionMatrix )
{
	// パラメータの保存
	GSYS.DrawSetting.ProjectionMatrixMode = 2 ;
	GSYS.DrawSetting.ProjMatrix = ProjectionMatrix ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}
int R_SetCameraDotAspectD( double DotAspect )
{
	// パラメータの保存
	GSYS.DrawSetting.ProjDotAspect = DotAspect ;

	// 射影行列の更新
	Graphics_DrawSetting_RefreshProjectionMatrix() ;

	// 終了
	return 0 ;
}
int R_CheckCameraViewClipD( VECTOR_D CheckPos )
{
	if( GSYS.DrawSetting.ClippingPlane[ 0 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 0 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 0 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 0 ].w < 0.0 ||
		GSYS.DrawSetting.ClippingPlane[ 1 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 1 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 1 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 1 ].w < 0.0 ||
		GSYS.DrawSetting.ClippingPlane[ 2 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 2 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 2 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 2 ].w < 0.0 ||
		GSYS.DrawSetting.ClippingPlane[ 3 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 3 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 3 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 3 ].w < 0.0 ||
		GSYS.DrawSetting.ClippingPlane[ 4 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 4 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 4 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 4 ].w < 0.0 ||
		GSYS.DrawSetting.ClippingPlane[ 5 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 5 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 5 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 5 ].w < 0.0 )
		return TRUE ;

	return FALSE ;
}
int R_CheckCameraViewClip_Dir( VECTOR CheckPos )
{
	int clip ;

	clip = 0 ;
	if( GSYS.DrawSetting.ClippingPlane[ 0 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 0 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 0 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 0 ].w < 0.0f ) clip |= DX_CAMERACLIP_LEFT ;
	if( GSYS.DrawSetting.ClippingPlane[ 1 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 1 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 1 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 1 ].w < 0.0f ) clip |= DX_CAMERACLIP_RIGHT ;
	if( GSYS.DrawSetting.ClippingPlane[ 2 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 2 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 2 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 2 ].w < 0.0f ) clip |= DX_CAMERACLIP_BOTTOM ;
	if( GSYS.DrawSetting.ClippingPlane[ 3 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 3 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 3 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 3 ].w < 0.0f ) clip |= DX_CAMERACLIP_TOP ;
	if( GSYS.DrawSetting.ClippingPlane[ 4 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 4 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 4 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 4 ].w < 0.0f ) clip |= DX_CAMERACLIP_BACK ;
	if( GSYS.DrawSetting.ClippingPlane[ 5 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 5 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 5 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 5 ].w < 0.0f ) clip |= DX_CAMERACLIP_FRONT ;

	return clip ;
}
int R_CheckCameraViewClip_DirD( VECTOR_D CheckPos )
{
	int clip ;

	clip = 0 ;
	if( GSYS.DrawSetting.ClippingPlane[ 0 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 0 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 0 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 0 ].w < 0.0 ) clip |= DX_CAMERACLIP_LEFT ;
	if( GSYS.DrawSetting.ClippingPlane[ 1 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 1 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 1 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 1 ].w < 0.0 ) clip |= DX_CAMERACLIP_RIGHT ;
	if( GSYS.DrawSetting.ClippingPlane[ 2 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 2 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 2 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 2 ].w < 0.0 ) clip |= DX_CAMERACLIP_BOTTOM ;
	if( GSYS.DrawSetting.ClippingPlane[ 3 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 3 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 3 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 3 ].w < 0.0 ) clip |= DX_CAMERACLIP_TOP ;
	if( GSYS.DrawSetting.ClippingPlane[ 4 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 4 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 4 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 4 ].w < 0.0 ) clip |= DX_CAMERACLIP_BACK ;
	if( GSYS.DrawSetting.ClippingPlane[ 5 ].x * CheckPos.x + GSYS.DrawSetting.ClippingPlane[ 5 ].y * CheckPos.y + GSYS.DrawSetting.ClippingPlane[ 5 ].z * CheckPos.z + GSYS.DrawSetting.ClippingPlane[ 5 ].w < 0.0 ) clip |= DX_CAMERACLIP_FRONT ;

	return clip ;
}
int R_CheckCameraViewClip_BoxD( VECTOR_D BoxPos1, VECTOR_D BoxPos2 )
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
float R_GetCameraNear( void )
{
	return ( float )GSYS.DrawSetting.ProjNear ;
}
double R_GetCameraNearD( void )
{
	return GSYS.DrawSetting.ProjNear ;
}
float R_GetCameraFar( void )
{
	return ( float )GSYS.DrawSetting.ProjFar ;
}
double R_GetCameraFarD( void )
{
	return GSYS.DrawSetting.ProjFar ;
}
VECTOR	R_GetCameraPosition( void )
{
	return VConvDtoF( GSYS.Camera.Position ) ;
}
VECTOR_D R_GetCameraPositionD( void )
{
	return GSYS.Camera.Position ;
}
VECTOR	R_GetCameraTarget( void )
{
	return VConvDtoF( GSYS.Camera.Target ) ;
}
VECTOR_D R_GetCameraTargetD( void )
{
	return GSYS.Camera.Target ;
}
VECTOR	R_GetCameraUpVector( void )
{
	return VConvDtoF( GSYS.Camera.Up ) ;
}
VECTOR_D R_GetCameraUpVectorD( void )
{
	return GSYS.Camera.Up ;
}
VECTOR	R_GetCameraDownVector( void )
{
	return VConvDtoF( VScaleD( GSYS.Camera.Up, -1.0 ) ) ;
}
VECTOR_D R_GetCameraDownVectorD( void )
{
	return VScaleD( GSYS.Camera.Up, -1.0f ) ;
}
VECTOR	R_GetCameraRightVector( void )
{
	return VConvDtoF( VNormD( VCrossD( GSYS.Camera.Up, VSubD( GSYS.Camera.Target, GSYS.Camera.Position ) ) ) ) ;
}
VECTOR_D R_GetCameraRightVectorD( void )
{
	return VNormD( VCrossD( GSYS.Camera.Up, VSubD( GSYS.Camera.Target, GSYS.Camera.Position ) ) ) ;
}
VECTOR	R_GetCameraLeftVector( void )
{
	return VConvDtoF( VNormD( VCrossD( GSYS.Camera.Up, VSubD( GSYS.Camera.Position, GSYS.Camera.Target ) ) ) ) ;
}
VECTOR_D R_GetCameraLeftVectorD( void )
{
	return VNormD( VCrossD( GSYS.Camera.Up, VSubD( GSYS.Camera.Position, GSYS.Camera.Target ) ) ) ;
}
VECTOR R_GetCameraFrontVector( void )
{
	return VConvDtoF( VNormD( VSubD( GSYS.Camera.Target, GSYS.Camera.Position ) ) ) ;
}
VECTOR_D R_GetCameraFrontVectorD( void )
{
	return VNormD( VSubD( GSYS.Camera.Target, GSYS.Camera.Position ) ) ;
}
VECTOR R_GetCameraBackVector( void )
{
	return VConvDtoF( VNormD( VSubD( GSYS.Camera.Position, GSYS.Camera.Target ) ) ) ;
}
VECTOR_D R_GetCameraBackVectorD( void )
{
	return VNormD( VSubD( GSYS.Camera.Position, GSYS.Camera.Target ) ) ;
}
float	R_GetCameraAngleHRotate( void )
{
	return ( float )GSYS.Camera.HRotate ;
}
double R_GetCameraAngleHRotateD( void )
{
	return GSYS.Camera.HRotate ;
}
float	R_GetCameraAngleVRotate( void )
{
	return ( float )GSYS.Camera.VRotate ;
}
double R_GetCameraAngleVRotateD( void )
{
	return GSYS.Camera.VRotate ;
}
float	R_GetCameraAngleTRotate( void )
{
	return ( float )GSYS.Camera.TRotate ;
}
double R_GetCameraAngleTRotateD( void )
{
	return GSYS.Camera.TRotate ;
}
MATRIX_D R_GetCameraViewMatrixD( void )
{
	return GSYS.DrawSetting.ViewMatrix ;
}
MATRIX R_GetCameraBillboardMatrix( void )
{
	return GSYS.DrawSetting.BillboardMatrixF ;
}
MATRIX_D R_GetCameraBillboardMatrixD( void )
{
	return GSYS.DrawSetting.BillboardMatrix ;
}
int R_GetCameraScreenCenter( float  *x, float  *y )
{
	if( x != NULL )
	{
		*x = ( float )GSYS.Camera.ScreenCenterX ;
	}

	if( y != NULL )
	{
		*y = ( float )GSYS.Camera.ScreenCenterY ;
	}

	return 0 ;
}
int R_GetCameraScreenCenterD( double *x, double *y )
{
	if( x != NULL )
	{
		*x = GSYS.Camera.ScreenCenterX ;
	}

	if( y != NULL )
	{
		*y = GSYS.Camera.ScreenCenterY ;
	}

	return 0 ;
}
float R_GetCameraFov( void )
{
	return ( float )GSYS.DrawSetting.ProjFov ;
}
double R_GetCameraFovD( void )
{
	return GSYS.DrawSetting.ProjFov ;
}
float R_GetCameraSize( void )
{
	return ( float )GSYS.DrawSetting.ProjSize ;
}
double R_GetCameraSizeD( void )
{
	return GSYS.DrawSetting.ProjSize ;
}
MATRIX_D R_GetCameraProjectionMatrixD( void )
{
	return GSYS.DrawSetting.ProjectionMatrix ;
}
float R_GetCameraDotAspect( void )
{
	return ( float )GSYS.DrawSetting.ProjDotAspect ;
}
double R_GetCameraDotAspectD( void )
{
	return GSYS.DrawSetting.ProjDotAspect ;
}
MATRIX R_GetCameraViewportMatrix( void )
{
	return GSYS.DrawSetting.ViewportMatrixF ;
}
MATRIX_D R_GetCameraViewportMatrixD( void )
{
	return GSYS.DrawSetting.ViewportMatrix ;
}
MATRIX R_GetCameraAPIViewportMatrix( void )
{
	RefreshAPIViewport() ;
	return GSYS.DrawSetting.Direct3DViewportMatrixF ;
}
MATRIX_D R_GetCameraAPIViewportMatrixD( void )
{
	RefreshAPIViewport() ;
	return GSYS.DrawSetting.Direct3DViewportMatrix ;
}
VECTOR R_ConvWorldPosToViewPos( VECTOR WorldPos )
{
	return VConvDtoF( R_ConvWorldPosToViewPosD( VConvFtoD( WorldPos ) ) ) ;
}
VECTOR_D R_ConvWorldPosToViewPosD( VECTOR_D WorldPos )
{
	VECTOR_D ViewPos ;

	VectorTransformD( &ViewPos, &WorldPos, &GSYS.DrawSetting.ViewMatrix ) ;

	return ViewPos ;
}
VECTOR_D R_ConvWorldPosToScreenPosD( VECTOR_D WorldPos )
{
	double   w ;
	VECTOR_D ScreenPos ;

	// 座標変換
	w = 1.0 ;
	VectorTransform4D( &ScreenPos, &w, &WorldPos, &w, &GSYS.DrawSetting.Blend3DMatrix ) ;

	// 画面座標を返す
	w = 1.0 / w ;
	ScreenPos.x *= w ;
	ScreenPos.y *= w ;
	ScreenPos.z *= w ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( GSYS.DrawSetting.UseReversedZFlag )
	{
		ScreenPos.z = 1.0 - ScreenPos.z ;
	}

	return ScreenPos ;
}
FLOAT4 R_ConvWorldPosToScreenPosPlusW( VECTOR WorldPos )
{
	VECTOR ScreenPos ;
	float w ;
	FLOAT4 Result ;

	// 座標変換
	w = 1.0f ;
	VectorTransform4( &ScreenPos, &w, &WorldPos, &w, &GSYS.DrawSetting.Blend3DMatrixF ) ;

	Result.x = ScreenPos.x ;
	Result.y = ScreenPos.y ;
	Result.z = ScreenPos.z ;
	Result.w = w ;

	return Result ;
}
DOUBLE4 R_ConvWorldPosToScreenPosPlusWD( VECTOR_D WorldPos )
{
	VECTOR_D ScreenPos ;
	double   w ;
	DOUBLE4 Result ;

	// 座標変換
	w = 1.0 ;
	VectorTransform4D( &ScreenPos, &w, &WorldPos, &w, &GSYS.DrawSetting.Blend3DMatrix ) ;

	Result.x = ScreenPos.x ;
	Result.y = ScreenPos.y ;
	Result.z = ScreenPos.z ;
	Result.w = w ;

	return Result ;
}
VECTOR_D R_ConvScreenPosToWorldPosD( VECTOR_D ScreenPos )
{
	double w ;
	VECTOR_D WorldPos ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( GSYS.DrawSetting.UseReversedZFlag )
	{
		ScreenPos.z = 1.0 - ScreenPos.z ;
	}

	// ブレンド行列の逆行列が有効ではなかったら逆行列を構築する
	if( GSYS.DrawSetting.ValidInverseBlend3DMatrix == FALSE )
	{
		if( CreateInverseMatrixD( &GSYS.DrawSetting.InverseBlend3DMatrix, &GSYS.DrawSetting.Blend3DMatrix ) < 0 )
		{
			return VGetD( -1.0, -1.0, -1.0 ) ;
		}
		ConvertMatrixDtoF( &GSYS.DrawSetting.InverseBlend3DMatrixF, &GSYS.DrawSetting.InverseBlend3DMatrix ) ;
		GSYS.DrawSetting.ValidInverseBlend3DMatrix = TRUE ;
	}

	// 座標変換
	w = 1.0 ;
	VectorTransform4D( &WorldPos, &w, &ScreenPos, &w, &GSYS.DrawSetting.InverseBlend3DMatrix ) ;

	// ワールド座標を返す
	w = 1.0 / w ;
	WorldPos.x *= w ;
	WorldPos.y *= w ;
	WorldPos.z *= w ;
	return WorldPos ;
}
VECTOR R_ConvScreenPosToWorldPos_ZLinear( VECTOR ScreenPos )
{
	return VConvDtoF( R_ConvScreenPosToWorldPos_ZLinearD( VConvFtoD( ScreenPos ) ) ) ;
}
VECTOR_D R_ConvScreenPosToWorldPos_ZLinearD( VECTOR_D ScreenPos )
{
	double w, inz ;
	VECTOR_D WorldPos ;

	// リバースＺが有効な場合はスクリーン座標を反転する
	if( GSYS.DrawSetting.UseReversedZFlag )
	{
		ScreenPos.z = 1.0 - ScreenPos.z ;
	}

	// ブレンド行列の逆行列が有効ではなかったら逆行列を構築する
	if( GSYS.DrawSetting.ValidInverseBlend3DMatrix == FALSE )
	{
		if( CreateInverseMatrixD( &GSYS.DrawSetting.InverseBlend3DMatrix, &GSYS.DrawSetting.Blend3DMatrix ) < 0 )
		{
			return VGetD( -1.0, -1.0, -1.0 ) ;
		}
		ConvertMatrixDtoF( &GSYS.DrawSetting.InverseBlend3DMatrixF, &GSYS.DrawSetting.InverseBlend3DMatrix ) ;
		GSYS.DrawSetting.ValidInverseBlend3DMatrix = TRUE ;
	}

	// スクリーン座標をワールド座標に変換する際に使用する行列が有効ではなかったら構築する
	if( GSYS.DrawSetting.ValidConvScreenPosToWorldPosMatrix == FALSE )
	{
		MATRIX_D TempMatrix ;

		CreateMultiplyMatrixD( &TempMatrix, &GSYS.DrawSetting.ProjectionMatrix, &GSYS.DrawSetting.ViewportMatrix ) ;
		if( CreateInverseMatrixD( &GSYS.DrawSetting.ConvScreenPosToWorldPosMatrix, &TempMatrix ) < 0 )
		{
			return VGetD( -1.0, -1.0, -1.0 ) ;
		}
		GSYS.DrawSetting.ValidConvScreenPosToWorldPosMatrix = TRUE ;
	}

	// VectorTransform4 に渡すべき z 値を求める
	{
		double k1, k2, resz, testz, minz, maxz, sa, target, sikii_plus, sikii_minus ;
		int num ;

		k1 = ScreenPos.x * GSYS.DrawSetting.ConvScreenPosToWorldPosMatrix.m[0][2] + ScreenPos.y * GSYS.DrawSetting.ConvScreenPosToWorldPosMatrix.m[1][2] + GSYS.DrawSetting.ConvScreenPosToWorldPosMatrix.m[3][2] ;
		k2 = ScreenPos.x * GSYS.DrawSetting.ConvScreenPosToWorldPosMatrix.m[0][3] + ScreenPos.y * GSYS.DrawSetting.ConvScreenPosToWorldPosMatrix.m[1][3] + GSYS.DrawSetting.ConvScreenPosToWorldPosMatrix.m[3][3] ;
		target = ScreenPos.z * ( GSYS.DrawSetting.ProjFar - GSYS.DrawSetting.ProjNear ) + GSYS.DrawSetting.ProjNear ;
		testz = 0.5 ;
		sikii_plus  =  ( GSYS.DrawSetting.ProjFar - GSYS.DrawSetting.ProjNear ) / 100000.0 ;
		sikii_minus = -sikii_plus ;
		minz = 0.0 ;
		maxz = 1.0 ;
		for( num = 0 ; num < 20 ; num ++ )
		{
			resz = ( k1 + testz * GSYS.DrawSetting.ConvScreenPosToWorldPosMatrix.m[2][2] ) / ( k2 + testz * GSYS.DrawSetting.ConvScreenPosToWorldPosMatrix.m[2][3] ) ;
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
	VectorTransform4D( &WorldPos, &w, &ScreenPos, &w, &GSYS.DrawSetting.InverseBlend3DMatrix ) ;

	// ワールド座標を返す
	w = 1.0 / w ;
	WorldPos.x *= w ;
	WorldPos.y *= w ;
	WorldPos.z *= w ;
	return WorldPos ;
}
static void SetupDefault()
	{
		MATRIX mat ;
		float D ;

		R_SetCameraDotAspect( 1.0f ) ;

		CreateIdentityMatrix( &mat ) ;
		R_SetTransformToWorld( &mat ) ;

		GSYS.Camera.ScreenCenterX = ( double )GSYS.DrawSetting.DrawSizeX / 2.0 ;
		GSYS.Camera.ScreenCenterY = ( double )GSYS.DrawSetting.DrawSizeY / 2.0 ;
		R_SetCameraScreenCenterD( GSYS.Camera.ScreenCenterX, GSYS.Camera.ScreenCenterY ) ;

		{
			VECTOR up, at, eye ;

			D = (float)( ( GSYS.DrawSetting.DrawSizeY / 2 ) / DEFAULT_TAN_FOV_HALF ) ;

			eye.x = (float)GSYS.DrawSetting.DrawSizeX / 2 ;
			eye.y = (float)GSYS.DrawSetting.DrawSizeY / 2 ;
			eye.z = -D;

			at.x = eye.x ;
			at.y = eye.y ;
			at.z = eye.z + 1.0F ;

			up.x = 0.0f ;
			up.y = 1.0F ;
			up.z = 0.0f ;

			R_SetCameraPositionAndTargetAndUpVec( eye, at, up ) ;
		}

		R_SetupCamera_Perspective( DEFAULT_FOV ) ;
		R_SetCameraNearFar( D * 0.1f + DEFAULT_NEAR, D + DEFAULT_FAR ) ;
	}
static void SetArea(int l, int t, int r, int b)
{
	RDrawSetting& d = GSYS.DrawSetting;
	d.DrawArea.left = l; d.DrawArea.top = t; d.DrawArea.right = r; d.DrawArea.bottom = b;
	d.DrawAreaF.left = (float)l; d.DrawAreaF.top = (float)t; d.DrawAreaF.right = (float)r; d.DrawAreaF.bottom = (float)b;
}
static void SetTarget(int w, int h)
{
	GSYS.DrawSetting.DrawSizeX = w;
	GSYS.DrawSetting.DrawSizeY = h;
	SetArea(0, 0, w, h);
}
static void Init(int Reversed)
{
	std::memset(&GSYS, 0, sizeof(GSYS));
	GSYS.DrawSetting.UseReversedZFlag = Reversed;
	GSYS.DrawSetting.ProjNear = 10.0;
	GSYS.DrawSetting.ProjFar = 10000.0;
	GSYS.DrawSetting.ProjDotAspect = 1.0;
	GSYS.DrawSetting.ProjFov = DEFAULT_FOV;
	GSYS.DrawSetting.ProjSize = 1.0;
	CreateIdentityMatrixD(&GSYS.DrawSetting.ProjMatrix);
	GSYS.DrawSetting.Draw3DScale = 1.0f;
}
}

static const char* const g_Names[] = { "SetCameraNearFar", "SetCameraPositionAndTarget_UpVecY", "SetCameraPositionAndTargetAndUpVec", "SetCameraPositionAndAngle", "SetCameraViewMatrix", "SetupCamera_Perspective", "SetupCamera_Ortho", "SetupCamera_ProjectionMatrix", "SetCameraDotAspect", "ConvWorldPosToScreenPos", "ConvScreenPosToWorldPos", "SetCameraScreenCenter", "CheckCameraViewClip", "CheckCameraViewClip_Box", "GetCameraViewMatrix", "GetCameraProjectionMatrix", "GetBillboardPixelSize", "GetBillboardPixelSizeD", "SetUseRightHandClippingProcess", "GetUseRightHandClippingProcess", "SetDraw3DScale", "SetTransformToWorld", "SetTransformToWorldD", "GetTransformToWorldMatrix", "GetTransformToWorldMatrixD", "SetTransformToView", "SetTransformToViewD", "GetTransformToViewMatrix", "GetTransformToViewMatrixD", "SetTransformToProjection", "SetTransformToProjectionD", "GetTransformToProjectionMatrix", "GetTransformToProjectionMatrixD", "SetTransformToViewport", "SetTransformToViewportD", "GetTransformToViewportMatrix", "GetTransformToViewportMatrixD", "GetTransformToAPIViewportMatrix", "GetTransformToAPIViewportMatrixD", "SetDefTransformMatrix", "GetTransformPosition", "GetTransformPositionD", "SetCameraNearFarD", "SetCameraPositionAndTarget_UpVecYD", "SetCameraPositionAndTargetAndUpVecD", "SetCameraPositionAndAngleD", "SetCameraViewMatrixD", "SetCameraScreenCenterD", "SetupCamera_PerspectiveD", "SetupCamera_OrthoD", "SetupCamera_ProjectionMatrixD", "SetCameraDotAspectD", "CheckCameraViewClipD", "CheckCameraViewClip_Dir", "CheckCameraViewClip_DirD", "CheckCameraViewClip_BoxD", "GetCameraNear", "GetCameraNearD", "GetCameraFar", "GetCameraFarD", "GetCameraPosition", "GetCameraPositionD", "GetCameraTarget", "GetCameraTargetD", "GetCameraUpVector", "GetCameraUpVectorD", "GetCameraDownVector", "GetCameraDownVectorD", "GetCameraRightVector", "GetCameraRightVectorD", "GetCameraLeftVector", "GetCameraLeftVectorD", "GetCameraFrontVector", "GetCameraFrontVectorD", "GetCameraBackVector", "GetCameraBackVectorD", "GetCameraAngleHRotate", "GetCameraAngleHRotateD", "GetCameraAngleVRotate", "GetCameraAngleVRotateD", "GetCameraAngleTRotate", "GetCameraAngleTRotateD", "GetCameraViewMatrixD", "GetCameraBillboardMatrix", "GetCameraBillboardMatrixD", "GetCameraScreenCenter", "GetCameraScreenCenterD", "GetCameraFov", "GetCameraFovD", "GetCameraSize", "GetCameraSizeD", "GetCameraProjectionMatrixD", "GetCameraDotAspect", "GetCameraDotAspectD", "GetCameraViewportMatrix", "GetCameraViewportMatrixD", "GetCameraAPIViewportMatrix", "GetCameraAPIViewportMatrixD", "ConvWorldPosToViewPos", "ConvWorldPosToViewPosD", "ConvWorldPosToScreenPosD", "ConvWorldPosToScreenPosPlusW", "ConvWorldPosToScreenPosPlusWD", "ConvScreenPosToWorldPosD", "ConvScreenPosToWorldPos_ZLinear", "ConvScreenPosToWorldPos_ZLinearD" };
static const int g_Num = (int)(sizeof(g_Names) / sizeof(g_Names[0]));
static int g_Count[sizeof(g_Names) / sizeof(g_Names[0])];
static int g_Ng[sizeof(g_Names) / sizeof(g_Names[0])];

static void Check(int Index, bool Ok)
{
	g_Count[Index]++;
	if (!Ok) g_Ng[Index]++;
}

template <class T> static bool Same(const T& a, const T& b) { return std::memcmp(&a, &b, sizeof(T)) == 0; }

static unsigned int g_Seed = 12345;
static int Pick(int Num)
{
	g_Seed = g_Seed * 1664525u + 1013904223u;
	return (int)((g_Seed >> 8) % (unsigned int)Num);
}
static double Range(double Min, double Max) { return Min + (Max - Min) * Pick(100001) / 100000.0; }
// 0、1、-1 も混ぜる
static double Value(double Max)
{
	const int k = Pick(10);
	if (k == 0) return 0.0;
	if (k == 1) return 1.0;
	if (k == 2) return -1.0;
	return Range(-Max, Max);
}
static VECTOR Vec() { const float x = (float)Value(2000.0), y = (float)Value(2000.0), z = (float)Value(2000.0); return VGet(x, y, z); }
static VECTOR_D VecD() { VECTOR_D v; v.x = Value(2000.0); v.y = Value(2000.0); v.z = Value(2000.0); return v; }
static MATRIX_D MatD()
{
	MATRIX_D m;
	for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) m.m[i][j] = Value(3.0);
	if (Pick(8) == 0) for (int j = 0; j < 4; j++) m.m[1][j] = m.m[0][j]; // 特異行列
	return m;
}
static MATRIX Mat() { const MATRIX_D d = MatD(); MATRIX m; ConvertMatrixDtoF(&m, &d); return m; }

static void CompareGetters()
{
	{ const VECTOR a0 = Vec();
		const auto x = ConvWorldPosToScreenPos(a0);
		const auto y = Ref::R_ConvWorldPosToScreenPos(a0);
		Check(9, Same(x, y)); }
	{ const VECTOR a0 = Vec();
		const auto x = ConvScreenPosToWorldPos(a0);
		const auto y = Ref::R_ConvScreenPosToWorldPos(a0);
		Check(10, Same(x, y)); }
	{ const VECTOR a0 = Vec();
		const auto x = CheckCameraViewClip(a0);
		const auto y = Ref::R_CheckCameraViewClip(a0);
		Check(12, Same(x, y)); }
	{ const VECTOR a0 = Vec(); const VECTOR a1 = Vec();
		const auto x = CheckCameraViewClip_Box(a0, a1);
		const auto y = Ref::R_CheckCameraViewClip_Box(a0, a1);
		Check(13, Same(x, y)); }
	{ 
		const auto x = GetCameraViewMatrix();
		const auto y = Ref::R_GetCameraViewMatrix();
		Check(14, Same(x, y)); }
	{ 
		const auto x = GetCameraProjectionMatrix();
		const auto y = Ref::R_GetCameraProjectionMatrix();
		Check(15, Same(x, y)); }
	{ const VECTOR a0 = Vec(); const float a1 = (float)Value(2000.0);
		const auto x = GetBillboardPixelSize(a0, a1);
		const auto y = Ref::R_GetBillboardPixelSize(a0, a1);
		Check(16, Same(x, y)); }
	{ const VECTOR_D a0 = VecD(); const double a1 = Value(2000.0);
		const auto x = GetBillboardPixelSizeD(a0, a1);
		const auto y = Ref::R_GetBillboardPixelSizeD(a0, a1);
		Check(17, Same(x, y)); }
	{ 
		const auto x = GetUseRightHandClippingProcess();
		const auto y = Ref::R_GetUseRightHandClippingProcess();
		Check(19, Same(x, y)); }
	{ MATRIX a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToWorldMatrix(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToWorldMatrix(null0 ? nullptr : &a0b);
		Check(23, Same(x, y) && Same(a0a, a0b)); }
	{ MATRIX_D a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToWorldMatrixD(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToWorldMatrixD(null0 ? nullptr : &a0b);
		Check(24, Same(x, y) && Same(a0a, a0b)); }
	{ MATRIX a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToViewMatrix(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToViewMatrix(null0 ? nullptr : &a0b);
		Check(27, Same(x, y) && Same(a0a, a0b)); }
	{ MATRIX_D a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToViewMatrixD(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToViewMatrixD(null0 ? nullptr : &a0b);
		Check(28, Same(x, y) && Same(a0a, a0b)); }
	{ MATRIX a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToProjectionMatrix(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToProjectionMatrix(null0 ? nullptr : &a0b);
		Check(31, Same(x, y) && Same(a0a, a0b)); }
	{ MATRIX_D a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToProjectionMatrixD(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToProjectionMatrixD(null0 ? nullptr : &a0b);
		Check(32, Same(x, y) && Same(a0a, a0b)); }
	{ MATRIX a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToViewportMatrix(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToViewportMatrix(null0 ? nullptr : &a0b);
		Check(35, Same(x, y) && Same(a0a, a0b)); }
	{ MATRIX_D a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToViewportMatrixD(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToViewportMatrixD(null0 ? nullptr : &a0b);
		Check(36, Same(x, y) && Same(a0a, a0b)); }
	{ MATRIX a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToAPIViewportMatrix(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToAPIViewportMatrix(null0 ? nullptr : &a0b);
		Check(37, Same(x, y) && Same(a0a, a0b)); }
	{ MATRIX_D a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = false;
		const auto x = GetTransformToAPIViewportMatrixD(null0 ? nullptr : &a0a);
		const auto y = Ref::R_GetTransformToAPIViewportMatrixD(null0 ? nullptr : &a0b);
		Check(38, Same(x, y) && Same(a0a, a0b)); }
	{ VECTOR a0 = Vec(); float a1a, a1b; std::memset(&a1a, 0x5a, sizeof(a1a)); std::memset(&a1b, 0x5a, sizeof(a1b)); bool null1 = Pick(8) == 0; float a2a, a2b; std::memset(&a2a, 0x5a, sizeof(a2a)); std::memset(&a2b, 0x5a, sizeof(a2b)); bool null2 = Pick(8) == 0;
		const auto x = GetTransformPosition(&a0, null1 ? nullptr : &a1a, null2 ? nullptr : &a2a);
		const auto y = Ref::R_GetTransformPosition(&a0, null1 ? nullptr : &a1b, null2 ? nullptr : &a2b);
		Check(40, Same(x, y) && Same(a1a, a1b) && Same(a2a, a2b)); }
	{ VECTOR_D a0 = VecD(); double a1a, a1b; std::memset(&a1a, 0x5a, sizeof(a1a)); std::memset(&a1b, 0x5a, sizeof(a1b)); bool null1 = Pick(8) == 0; double a2a, a2b; std::memset(&a2a, 0x5a, sizeof(a2a)); std::memset(&a2b, 0x5a, sizeof(a2b)); bool null2 = Pick(8) == 0;
		const auto x = GetTransformPositionD(&a0, null1 ? nullptr : &a1a, null2 ? nullptr : &a2a);
		const auto y = Ref::R_GetTransformPositionD(&a0, null1 ? nullptr : &a1b, null2 ? nullptr : &a2b);
		Check(41, Same(x, y) && Same(a1a, a1b) && Same(a2a, a2b)); }
	{ const VECTOR_D a0 = VecD();
		const auto x = CheckCameraViewClipD(a0);
		const auto y = Ref::R_CheckCameraViewClipD(a0);
		Check(52, Same(x, y)); }
	{ const VECTOR a0 = Vec();
		const auto x = CheckCameraViewClip_Dir(a0);
		const auto y = Ref::R_CheckCameraViewClip_Dir(a0);
		Check(53, Same(x, y)); }
	{ const VECTOR_D a0 = VecD();
		const auto x = CheckCameraViewClip_DirD(a0);
		const auto y = Ref::R_CheckCameraViewClip_DirD(a0);
		Check(54, Same(x, y)); }
	{ const VECTOR_D a0 = VecD(); const VECTOR_D a1 = VecD();
		const auto x = CheckCameraViewClip_BoxD(a0, a1);
		const auto y = Ref::R_CheckCameraViewClip_BoxD(a0, a1);
		Check(55, Same(x, y)); }
	{ 
		const auto x = GetCameraNear();
		const auto y = Ref::R_GetCameraNear();
		Check(56, Same(x, y)); }
	{ 
		const auto x = GetCameraNearD();
		const auto y = Ref::R_GetCameraNearD();
		Check(57, Same(x, y)); }
	{ 
		const auto x = GetCameraFar();
		const auto y = Ref::R_GetCameraFar();
		Check(58, Same(x, y)); }
	{ 
		const auto x = GetCameraFarD();
		const auto y = Ref::R_GetCameraFarD();
		Check(59, Same(x, y)); }
	{ 
		const auto x = GetCameraPosition();
		const auto y = Ref::R_GetCameraPosition();
		Check(60, Same(x, y)); }
	{ 
		const auto x = GetCameraPositionD();
		const auto y = Ref::R_GetCameraPositionD();
		Check(61, Same(x, y)); }
	{ 
		const auto x = GetCameraTarget();
		const auto y = Ref::R_GetCameraTarget();
		Check(62, Same(x, y)); }
	{ 
		const auto x = GetCameraTargetD();
		const auto y = Ref::R_GetCameraTargetD();
		Check(63, Same(x, y)); }
	{ 
		const auto x = GetCameraUpVector();
		const auto y = Ref::R_GetCameraUpVector();
		Check(64, Same(x, y)); }
	{ 
		const auto x = GetCameraUpVectorD();
		const auto y = Ref::R_GetCameraUpVectorD();
		Check(65, Same(x, y)); }
	{ 
		const auto x = GetCameraDownVector();
		const auto y = Ref::R_GetCameraDownVector();
		Check(66, Same(x, y)); }
	{ 
		const auto x = GetCameraDownVectorD();
		const auto y = Ref::R_GetCameraDownVectorD();
		Check(67, Same(x, y)); }
	{ 
		const auto x = GetCameraRightVector();
		const auto y = Ref::R_GetCameraRightVector();
		Check(68, Same(x, y)); }
	{ 
		const auto x = GetCameraRightVectorD();
		const auto y = Ref::R_GetCameraRightVectorD();
		Check(69, Same(x, y)); }
	{ 
		const auto x = GetCameraLeftVector();
		const auto y = Ref::R_GetCameraLeftVector();
		Check(70, Same(x, y)); }
	{ 
		const auto x = GetCameraLeftVectorD();
		const auto y = Ref::R_GetCameraLeftVectorD();
		Check(71, Same(x, y)); }
	{ 
		const auto x = GetCameraFrontVector();
		const auto y = Ref::R_GetCameraFrontVector();
		Check(72, Same(x, y)); }
	{ 
		const auto x = GetCameraFrontVectorD();
		const auto y = Ref::R_GetCameraFrontVectorD();
		Check(73, Same(x, y)); }
	{ 
		const auto x = GetCameraBackVector();
		const auto y = Ref::R_GetCameraBackVector();
		Check(74, Same(x, y)); }
	{ 
		const auto x = GetCameraBackVectorD();
		const auto y = Ref::R_GetCameraBackVectorD();
		Check(75, Same(x, y)); }
	{ 
		const auto x = GetCameraAngleHRotate();
		const auto y = Ref::R_GetCameraAngleHRotate();
		Check(76, Same(x, y)); }
	{ 
		const auto x = GetCameraAngleHRotateD();
		const auto y = Ref::R_GetCameraAngleHRotateD();
		Check(77, Same(x, y)); }
	{ 
		const auto x = GetCameraAngleVRotate();
		const auto y = Ref::R_GetCameraAngleVRotate();
		Check(78, Same(x, y)); }
	{ 
		const auto x = GetCameraAngleVRotateD();
		const auto y = Ref::R_GetCameraAngleVRotateD();
		Check(79, Same(x, y)); }
	{ 
		const auto x = GetCameraAngleTRotate();
		const auto y = Ref::R_GetCameraAngleTRotate();
		Check(80, Same(x, y)); }
	{ 
		const auto x = GetCameraAngleTRotateD();
		const auto y = Ref::R_GetCameraAngleTRotateD();
		Check(81, Same(x, y)); }
	{ 
		const auto x = GetCameraViewMatrixD();
		const auto y = Ref::R_GetCameraViewMatrixD();
		Check(82, Same(x, y)); }
	{ 
		const auto x = GetCameraBillboardMatrix();
		const auto y = Ref::R_GetCameraBillboardMatrix();
		Check(83, Same(x, y)); }
	{ 
		const auto x = GetCameraBillboardMatrixD();
		const auto y = Ref::R_GetCameraBillboardMatrixD();
		Check(84, Same(x, y)); }
	{ float a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = Pick(8) == 0; float a1a, a1b; std::memset(&a1a, 0x5a, sizeof(a1a)); std::memset(&a1b, 0x5a, sizeof(a1b)); bool null1 = Pick(8) == 0;
		const auto x = GetCameraScreenCenter(null0 ? nullptr : &a0a, null1 ? nullptr : &a1a);
		const auto y = Ref::R_GetCameraScreenCenter(null0 ? nullptr : &a0b, null1 ? nullptr : &a1b);
		Check(85, Same(x, y) && Same(a0a, a0b) && Same(a1a, a1b)); }
	{ double a0a, a0b; std::memset(&a0a, 0x5a, sizeof(a0a)); std::memset(&a0b, 0x5a, sizeof(a0b)); bool null0 = Pick(8) == 0; double a1a, a1b; std::memset(&a1a, 0x5a, sizeof(a1a)); std::memset(&a1b, 0x5a, sizeof(a1b)); bool null1 = Pick(8) == 0;
		const auto x = GetCameraScreenCenterD(null0 ? nullptr : &a0a, null1 ? nullptr : &a1a);
		const auto y = Ref::R_GetCameraScreenCenterD(null0 ? nullptr : &a0b, null1 ? nullptr : &a1b);
		Check(86, Same(x, y) && Same(a0a, a0b) && Same(a1a, a1b)); }
	{ 
		const auto x = GetCameraFov();
		const auto y = Ref::R_GetCameraFov();
		Check(87, Same(x, y)); }
	{ 
		const auto x = GetCameraFovD();
		const auto y = Ref::R_GetCameraFovD();
		Check(88, Same(x, y)); }
	{ 
		const auto x = GetCameraSize();
		const auto y = Ref::R_GetCameraSize();
		Check(89, Same(x, y)); }
	{ 
		const auto x = GetCameraSizeD();
		const auto y = Ref::R_GetCameraSizeD();
		Check(90, Same(x, y)); }
	{ 
		const auto x = GetCameraProjectionMatrixD();
		const auto y = Ref::R_GetCameraProjectionMatrixD();
		Check(91, Same(x, y)); }
	{ 
		const auto x = GetCameraDotAspect();
		const auto y = Ref::R_GetCameraDotAspect();
		Check(92, Same(x, y)); }
	{ 
		const auto x = GetCameraDotAspectD();
		const auto y = Ref::R_GetCameraDotAspectD();
		Check(93, Same(x, y)); }
	{ 
		const auto x = GetCameraViewportMatrix();
		const auto y = Ref::R_GetCameraViewportMatrix();
		Check(94, Same(x, y)); }
	{ 
		const auto x = GetCameraViewportMatrixD();
		const auto y = Ref::R_GetCameraViewportMatrixD();
		Check(95, Same(x, y)); }
	{ 
		const auto x = GetCameraAPIViewportMatrix();
		const auto y = Ref::R_GetCameraAPIViewportMatrix();
		Check(96, Same(x, y)); }
	{ 
		const auto x = GetCameraAPIViewportMatrixD();
		const auto y = Ref::R_GetCameraAPIViewportMatrixD();
		Check(97, Same(x, y)); }
	{ const VECTOR a0 = Vec();
		const auto x = ConvWorldPosToViewPos(a0);
		const auto y = Ref::R_ConvWorldPosToViewPos(a0);
		Check(98, Same(x, y)); }
	{ const VECTOR_D a0 = VecD();
		const auto x = ConvWorldPosToViewPosD(a0);
		const auto y = Ref::R_ConvWorldPosToViewPosD(a0);
		Check(99, Same(x, y)); }
	{ const VECTOR_D a0 = VecD();
		const auto x = ConvWorldPosToScreenPosD(a0);
		const auto y = Ref::R_ConvWorldPosToScreenPosD(a0);
		Check(100, Same(x, y)); }
	{ const VECTOR a0 = Vec();
		const auto x = ConvWorldPosToScreenPosPlusW(a0);
		const auto y = Ref::R_ConvWorldPosToScreenPosPlusW(a0);
		Check(101, Same(x, y)); }
	{ const VECTOR_D a0 = VecD();
		const auto x = ConvWorldPosToScreenPosPlusWD(a0);
		const auto y = Ref::R_ConvWorldPosToScreenPosPlusWD(a0);
		Check(102, Same(x, y)); }
	{ const VECTOR_D a0 = VecD();
		const auto x = ConvScreenPosToWorldPosD(a0);
		const auto y = Ref::R_ConvScreenPosToWorldPosD(a0);
		Check(103, Same(x, y)); }
	{ const VECTOR a0 = Vec();
		const auto x = ConvScreenPosToWorldPos_ZLinear(a0);
		const auto y = Ref::R_ConvScreenPosToWorldPos_ZLinear(a0);
		Check(104, Same(x, y)); }
	{ const VECTOR_D a0 = VecD();
		const auto x = ConvScreenPosToWorldPos_ZLinearD(a0);
		const auto y = Ref::R_ConvScreenPosToWorldPos_ZLinearD(a0);
		Check(105, Same(x, y)); }
}

static void CallSetter(int Index)
{
	switch (Index)
	{
	case 0: { const float a0 = (float)(Range(0.1, 100.0)); const float a1 = (float)(Range(200.0, 30000.0));
		const auto x = SetCameraNearFar(a0, a1);
		const auto y = Ref::R_SetCameraNearFar(a0, a1);
		Check(0, Same(x, y)); } break;
	case 1: { const VECTOR a0 = Vec(); const VECTOR a1 = Vec();
		const auto x = SetCameraPositionAndTarget_UpVecY(a0, a1);
		const auto y = Ref::R_SetCameraPositionAndTarget_UpVecY(a0, a1);
		Check(1, Same(x, y)); } break;
	case 2: { const VECTOR a0 = Vec(); const VECTOR a1 = Vec(); const VECTOR a2 = Vec();
		const auto x = SetCameraPositionAndTargetAndUpVec(a0, a1, a2);
		const auto y = Ref::R_SetCameraPositionAndTargetAndUpVec(a0, a1, a2);
		Check(2, Same(x, y)); } break;
	case 3: { const VECTOR a0 = Vec(); const float a1 = (float)Value(7.0); const float a2 = (float)Value(7.0); const float a3 = (float)Value(7.0);
		const auto x = SetCameraPositionAndAngle(a0, a1, a2, a3);
		const auto y = Ref::R_SetCameraPositionAndAngle(a0, a1, a2, a3);
		Check(3, Same(x, y)); } break;
	case 4: { const MATRIX a0 = Mat();
		const auto x = SetCameraViewMatrix(a0);
		const auto y = Ref::R_SetCameraViewMatrix(a0);
		Check(4, Same(x, y)); } break;
	case 5: { const float a0 = (float)Range(0.1, 2.8);
		const auto x = SetupCamera_Perspective(a0);
		const auto y = Ref::R_SetupCamera_Perspective(a0);
		Check(5, Same(x, y)); } break;
	case 6: { const float a0 = (float)Range(1.0, 2000.0);
		const auto x = SetupCamera_Ortho(a0);
		const auto y = Ref::R_SetupCamera_Ortho(a0);
		Check(6, Same(x, y)); } break;
	case 7: { const MATRIX a0 = Mat();
		const auto x = SetupCamera_ProjectionMatrix(a0);
		const auto y = Ref::R_SetupCamera_ProjectionMatrix(a0);
		Check(7, Same(x, y)); } break;
	case 8: { const float a0 = (float)Range(0.2, 3.0);
		const auto x = SetCameraDotAspect(a0);
		const auto y = Ref::R_SetCameraDotAspect(a0);
		Check(8, Same(x, y)); } break;
	case 9: { const float a0 = (float)Value(2000.0); const float a1 = (float)Value(2000.0);
		const auto x = SetCameraScreenCenter(a0, a1);
		const auto y = Ref::R_SetCameraScreenCenter(a0, a1);
		Check(11, Same(x, y)); } break;
	case 10: { const int a0 = Pick(2);
		const auto x = SetUseRightHandClippingProcess(a0);
		const auto y = Ref::R_SetUseRightHandClippingProcess(a0);
		Check(18, Same(x, y)); } break;
	case 11: { const float a0 = Pick(4) == 0 ? 0.0f : (float)Range(0.1, 3.0);
		const auto x = SetDraw3DScale(a0);
		const auto y = Ref::R_SetDraw3DScale(a0);
		Check(20, Same(x, y)); } break;
	case 12: { const MATRIX a0 = Mat();
		const auto x = SetTransformToWorld(&a0);
		const auto y = Ref::R_SetTransformToWorld(&a0);
		Check(21, Same(x, y)); } break;
	case 13: { const MATRIX_D a0 = MatD();
		const auto x = SetTransformToWorldD(&a0);
		const auto y = Ref::R_SetTransformToWorldD(&a0);
		Check(22, Same(x, y)); } break;
	case 14: { const MATRIX a0 = Mat();
		const auto x = SetTransformToView(&a0);
		const auto y = Ref::R_SetTransformToView(&a0);
		Check(25, Same(x, y)); } break;
	case 15: { const MATRIX_D a0 = MatD();
		const auto x = SetTransformToViewD(&a0);
		const auto y = Ref::R_SetTransformToViewD(&a0);
		Check(26, Same(x, y)); } break;
	case 16: { const MATRIX a0 = Mat();
		const auto x = SetTransformToProjection(&a0);
		const auto y = Ref::R_SetTransformToProjection(&a0);
		Check(29, Same(x, y)); } break;
	case 17: { const MATRIX_D a0 = MatD();
		const auto x = SetTransformToProjectionD(&a0);
		const auto y = Ref::R_SetTransformToProjectionD(&a0);
		Check(30, Same(x, y)); } break;
	case 18: { const MATRIX a0 = Mat();
		const auto x = SetTransformToViewport(&a0);
		const auto y = Ref::R_SetTransformToViewport(&a0);
		Check(33, Same(x, y)); } break;
	case 19: { const MATRIX_D a0 = MatD();
		const auto x = SetTransformToViewportD(&a0);
		const auto y = Ref::R_SetTransformToViewportD(&a0);
		Check(34, Same(x, y)); } break;
	case 20: { 
		const auto x = SetDefTransformMatrix();
		const auto y = Ref::R_SetDefTransformMatrix();
		Check(39, Same(x, y)); } break;
	case 21: { const double a0 = (double)(Range(0.1, 100.0)); const double a1 = (double)(Range(200.0, 30000.0));
		const auto x = SetCameraNearFarD(a0, a1);
		const auto y = Ref::R_SetCameraNearFarD(a0, a1);
		Check(42, Same(x, y)); } break;
	case 22: { const VECTOR_D a0 = VecD(); const VECTOR_D a1 = VecD();
		const auto x = SetCameraPositionAndTarget_UpVecYD(a0, a1);
		const auto y = Ref::R_SetCameraPositionAndTarget_UpVecYD(a0, a1);
		Check(43, Same(x, y)); } break;
	case 23: { const VECTOR_D a0 = VecD(); const VECTOR_D a1 = VecD(); const VECTOR_D a2 = VecD();
		const auto x = SetCameraPositionAndTargetAndUpVecD(a0, a1, a2);
		const auto y = Ref::R_SetCameraPositionAndTargetAndUpVecD(a0, a1, a2);
		Check(44, Same(x, y)); } break;
	case 24: { const VECTOR_D a0 = VecD(); const double a1 = (double)Value(7.0); const double a2 = (double)Value(7.0); const double a3 = (double)Value(7.0);
		const auto x = SetCameraPositionAndAngleD(a0, a1, a2, a3);
		const auto y = Ref::R_SetCameraPositionAndAngleD(a0, a1, a2, a3);
		Check(45, Same(x, y)); } break;
	case 25: { const MATRIX_D a0 = MatD();
		const auto x = SetCameraViewMatrixD(a0);
		const auto y = Ref::R_SetCameraViewMatrixD(a0);
		Check(46, Same(x, y)); } break;
	case 26: { const double a0 = Value(2000.0); const double a1 = Value(2000.0);
		const auto x = SetCameraScreenCenterD(a0, a1);
		const auto y = Ref::R_SetCameraScreenCenterD(a0, a1);
		Check(47, Same(x, y)); } break;
	case 27: { const double a0 = (double)Range(0.1, 2.8);
		const auto x = SetupCamera_PerspectiveD(a0);
		const auto y = Ref::R_SetupCamera_PerspectiveD(a0);
		Check(48, Same(x, y)); } break;
	case 28: { const double a0 = (double)Range(1.0, 2000.0);
		const auto x = SetupCamera_OrthoD(a0);
		const auto y = Ref::R_SetupCamera_OrthoD(a0);
		Check(49, Same(x, y)); } break;
	case 29: { const MATRIX_D a0 = MatD();
		const auto x = SetupCamera_ProjectionMatrixD(a0);
		const auto y = Ref::R_SetupCamera_ProjectionMatrixD(a0);
		Check(50, Same(x, y)); } break;
	case 30: { const double a0 = (double)Range(0.2, 3.0);
		const auto x = SetCameraDotAspectD(a0);
		const auto y = Ref::R_SetCameraDotAspectD(a0);
		Check(51, Same(x, y)); } break;
	}
}
static const int g_SetterNum = 31;

static int g_RestoreCalls = 0;
static void OnRestore() { g_RestoreCalls++; }

// 描画範囲の取得と全体化、ZBuffer への描画( 戻り値だけ )を確認する
static int CheckExtra(int Screen)
{
	int ng = 0;
	RECT r;
	const int targets[2] = { (int)DX_SCREEN_BACK, Screen };
	const int w[2] = { 640, 320 }, h[2] = { 480, 200 };
	for (int i = 0; i < 2; i++)
	{
		SetDrawScreen(targets[i]);
		SetDrawArea(10, 20, 100, 150);
		if (GetDrawArea(&r) != 0 || r.left != 10 || r.top != 20 || r.right != 100 || r.bottom != 150) ng++;
		if (SetDrawAreaFull() != 0) ng++;
		if (GetDrawArea(&r) != 0 || r.left != 0 || r.top != 0 || r.right != w[i] || r.bottom != h[i]) ng++;
	}
	const int image = MakeScreen(32, 32, TRUE);
	if (DrawRotaGraphFastToZBuffer(50, 50, 1.0f, 0.5f, image, DX_ZWRITE_MASK) != 0) ng++;
	if (DrawRotaGraphFast2ToZBuffer(50, 50, 16, 16, 1.0f, 0.5f, image, DX_ZWRITE_MASK) != 0) ng++;
	if (DrawRotaGraphFast3ToZBuffer(50, 50, 16, 16, 1.0f, 2.0f, 0.5f, image, DX_ZWRITE_MASK) != 0) ng++;
	if (SetRestoreGraphCallback(OnRestore) != 0 || RunRestoreShred() != 0 || g_RestoreCalls != 1) ng++;
	if (SetRestoreShredPoint(OnRestore) != 0 || RunRestoreShred() != 0 || g_RestoreCalls != 2) ng++;
	if (SetRestoreGraphCallback(nullptr) != 0 || RunRestoreShred() != 0 || g_RestoreCalls != 2) ng++;
	printf("camera: extra ( GetDrawArea, SetDrawAreaFull, DrawRotaGraphFast*ToZBuffer, RestoreGraph ) : %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// テスト用の BMP( 24 ビット、32x32。左半分が色 A、右半分が色 B )を書く
static bool WriteTestBmp(const char* Name, unsigned int A, unsigned int B)
{
	unsigned char f[54 + 32 * 32 * 3] = { 'B', 'M' };
	const unsigned int head[] = { (unsigned int)sizeof(f), 0, 54, 40, 32, 32 };
	std::memcpy(f + 2, head, sizeof(head));
	f[26] = 1; f[28] = 24;
	for (int y = 0; y < 32; y++)
		for (int x = 0; x < 32; x++)
		{
			const unsigned int c = x < 16 ? A : B;
			std::memcpy(f + 54 + (y * 32 + x) * 3, &c, 3);
		}
	FILE* fp = nullptr;
	if (fopen_s(&fp, Name, "wb") != 0) return false;
	const bool ok = fwrite(f, 1, sizeof(f), fp) == sizeof(f);
	fclose(fp);
	return ok;
}

// 画像を裏画面に描いて、左右の半分の中央の色を比べる
static int CheckColor(int GrHandle, int Width, unsigned int Left, unsigned int Right)
{
	ClearDrawScreen();
	DrawGraph(0, 0, GrHandle, FALSE);
	const unsigned int l = (unsigned int)GetPixel(Width / 4, 8) & 0xFFFFFF;
	const unsigned int r = (unsigned int)GetPixel(Width * 3 / 4, 8) & 0xFFFFFF;
	return (l == Left && r == Right) ? 0 : 1;
}

// 内部の関数( メモリ上の画像ファイルから画像を作る。image_load.cpp )
int GraphicImage_CreateFromMemory(const void* FileImage, int FileImageSize);

// 白地に透過ありで描いて、左右の色を比べる
static int CheckTrans(int GrHandle, unsigned int Left, unsigned int Right)
{
	ClearDrawScreen();
	DrawBox(0, 0, 32, 32, GetColor(255, 255, 255), TRUE);
	DrawGraph(0, 0, GrHandle, TRUE);
	const unsigned int l = (unsigned int)GetPixel(8, 8) & 0xFFFFFF;
	const unsigned int r = (unsigned int)GetPixel(24, 8) & 0xFFFFFF;
	return (l == Left && r == Right) ? 0 : 1;
}

// 読み込み元を控えない設定、透過色、ブレンド画像、メモリ、復元前の描画を確認する
static int CheckRestoreSetting()
{
	const unsigned int red = 0xFF0000, green = 0x00FF00, white = 0xFFFFFF, gray = 0x0A141E;
	const char* a = "restore104_c.bmp";
	int ng = 0;
	SetDrawScreen(DX_SCREEN_BACK);
	if (!WriteTestBmp(a, green, red)) ng++;

	// 読み込み元を控えない
	if (SetUseGraphBaseDataBackup(FALSE) != 0 || GetUseGraphBaseDataBackup() != FALSE) ng++;
	const int noBackup = LoadGraph(a);
	if (SetUseGraphBaseDataBackup(TRUE) != 0 || GetUseGraphBaseDataBackup() != TRUE) ng++;

	// 透過色( 緑 )とブレンド画像。読み込んだ後で、透過色を変える
	SetTransColor(0, 255, 0);
	const int trans = LoadGraph(a);
	const int blend = LoadBlendGraph(a);
	SetTransColor(0, 0, 0);

	// メモリから
	unsigned char file[54 + 32 * 32 * 3];
	FILE* fp = nullptr;
	if (fopen_s(&fp, a, "rb") != 0 || fread(file, 1, sizeof(file), fp) != sizeof(file)) ng++;
	if (fp != nullptr) fclose(fp);
	const int memory = GraphicImage_CreateFromMemory(file, (int)sizeof(file));
	std::memset(file, 0, sizeof(file));	// 控えから復元できること

	const int all[] = { noBackup, trans, blend, memory };
	for (const int h : all) if (FillGraph(h, 10, 20, 30, 255) != 0) ng++;

	// 復元の前に描いた絵は、変わらない
	ClearDrawScreen();
	DrawGraph(0, 0, memory, FALSE);
	if (RunRestoreShred() != 0) ng++;
	if (((unsigned int)GetPixel(8, 8) & 0xFFFFFF) != gray) ng++;

	ng += CheckColor(noBackup, 32, gray, gray);
	ng += CheckColor(memory, 32, green, red);
	ng += CheckTrans(trans, white, red);
	ng += CheckTrans(blend, white, red);

	// Reload は、作ったときの透過色( 緑 )を使う。今の透過色は黒
	SetTransColor(0, 255, 0);
	const int made = MakeGraph(32, 32);
	SetTransColor(0, 0, 0);
	if (ReloadGraph(a, trans) != 0 || ReloadGraph(a, made) != 0) ng++;
	ng += CheckTrans(trans, white, red);
	ng += CheckTrans(made, white, red);
	DeleteGraph(made);

	// 透過色を使わない設定で復元すると、透過色は抜けない
	if (SetUseTransColor(FALSE) != 0 || RunRestoreShred() != 0) ng++;
	ng += CheckTrans(trans, green, red);
	SetUseTransColor(TRUE);

	std::remove(a);
	for (const int h : all) DeleteGraph(h);
	printf("camera: restore ( setting ) : %s ( NG %d )\n", ng == 0 ? "OK" : "NG", ng);
	return ng;
}

// デフォルトの復元を、描画結果で確認する
static int CheckRestore()
{
	const unsigned int red = 0xFF0000, green = 0x00FF00, blue = 0x0000FF, white = 0xFFFFFF;
	const char* a = "restore104_a.bmp";
	const char* b = "restore104_b.bmp";
	int ng = 0;
	SetDrawScreen(DX_SCREEN_BACK);
	if (!WriteTestBmp(a, red, green) || !WriteTestBmp(b, blue, white)) ng++;

	const int plain = LoadGraph(a);
	const int reverse = LoadReverseGraph(a);
	const int derived = DerivationGraph(16, 0, 16, 32, plain);
	int div[2] = { -1, -1 };
	LoadDivGraph(a, 2, 2, 1, 16, 32, div);
	const int reloaded = LoadGraph(a);
	if (ReloadGraph(b, reloaded) != 0) ng++;

	const int all[] = { plain, reverse, div[0], div[1], reloaded };
	for (const int h : all) if (FillGraph(h, 10, 20, 30, 255) != 0) ng++;
	ng += CheckColor(plain, 32, 0x0A141E, 0x0A141E);	// 塗れていること

	if (SetRestoreGraphCallback(nullptr) != 0 || RunRestoreShred() != 0) ng++;
	ng += CheckColor(plain, 32, red, green);
	ng += CheckColor(reverse, 32, green, red);
	ng += CheckColor(derived, 16, green, green);
	ng += CheckColor(div[0], 16, red, red);
	ng += CheckColor(div[1], 16, green, green);
	ng += CheckColor(reloaded, 32, blue, white);

	// ファイルが無くなった画像は、そのまま
	std::remove(a);
	FillGraph(plain, 10, 20, 30, 255);
	if (RunRestoreShred() != 0) ng++;
	ng += CheckColor(plain, 32, 0x0A141E, 0x0A141E);
	ng += CheckColor(reloaded, 32, blue, white);
	std::remove(b);

	DeleteGraph(plain); DeleteGraph(reverse); DeleteGraph(derived);
	DeleteGraph(div[0]); DeleteGraph(div[1]); DeleteGraph(reloaded);
	printf("camera: restore ( default RunRestoreShred ) : %s ( NG %d )\n", ng == 0 ? "OK" : "NG", ng);
	return ng;
}

// 画面の左上の範囲に、黒でない点があるか
static bool HasDrawnPixel(int Width, int Height)
{
	for (int y = 0; y < Height; y++)
		for (int x = 0; x < Width; x++)
			if ((GetPixel(x, y) & 0xFFFFFF) != 0) return true;
	return false;
}

// RunRestoreShred がフォントを作り直すことを確認する
static int CheckRestoreFont()
{
	int ng = 0;
	static int lost;
	const int font = CreateFontToHandle(nullptr, 24, 4);
	if (SetFontSpaceToHandle(3, font) != 0 || SetFontLineSpaceToHandle(40, font) != 0) ng++;
	if (SetFontLostFlag(font, &lost) != 0 || lost != 0) ng++;
	const int width = GetDrawStringWidthToHandle("ABC", 3, font);
	const int defaultFont = GetDefaultFontHandle();

	if (SetRestoreGraphCallback(OnRestore) != 0 || RunRestoreShred() != 0) ng++;
	SetRestoreGraphCallback(nullptr);

	if (CheckFontHandleValid(font) != 1) ng++;
	if (GetFontSpaceToHandle(font) != 3) ng++;
	if (GetFontLineSpaceToHandle(font) != 40) ng++;
	if (GetDrawStringWidthToHandle("ABC", 3, font) != width) ng++;
	// 本家は一度削除して作り直すので、LostFlag は TRUE になる
	if (lost != 1) ng++;
	// 前の既定のフォントは普通のフォントとして残り、既定のフォントは別に作られる
	if (CheckFontHandleValid(defaultFont) != 1 || GetDefaultFontHandle() == defaultFont) ng++;

	SetDrawScreen(DX_SCREEN_BACK);
	ClearDrawScreen();
	DrawStringToHandle(0, 0, "ABC", GetColor(255, 255, 255), font);
	if (!HasDrawnPixel(64, 32)) ng++;

	DeleteFontToHandle(font);
	printf("camera: restore ( font ) : %s ( NG %d )\n", ng == 0 ? "OK" : "NG", ng);
	return ng;
}

// ( x, y ) の色が、描いた白か
static bool IsWhite(int x, int y) { return (GetPixel(x, y) & 0xFFFFFF) == 0xFFFFFF; }

// SetUseBackCulling を確認する。右回りと左回りの三角形を描いて、消える方が本家と同じかを調べる
static int CheckCulling()
{
	int ng = 0;
	const unsigned int white = GetColor(255, 255, 255);
	SetDrawScreen(DX_SCREEN_BACK);

	// 右回り( 画面上 )と、左回りの頂点
	const float pos[2][3][2] = { { { 0, 0 }, { 40, 0 }, { 0, 40 } }, { { 0, 0 }, { 0, 40 }, { 40, 0 } } };
	VERTEX2D v2[2][3];
	VERTEX v[2][3];
	std::memset(v2, 0, sizeof(v2));
	std::memset(v, 0, sizeof(v));
	for (int w = 0; w < 2; w++)
	{
		for (int i = 0; i < 3; i++)
		{
			v2[w][i].pos = VGet(pos[w][i][0], pos[w][i][1], 0.0f);
			v2[w][i].rhw = 1.0f;
			v2[w][i].dif = GetColorU8(255, 255, 255, 255);
			v[w][i].x = pos[w][i][0];
			v[w][i].y = pos[w][i][1];
			v[w][i].r = v[w][i].g = v[w][i].b = v[w][i].a = 255;
		}
	}
	const unsigned short index[3] = { 0, 1, 2 };
	const unsigned int index32[3] = { 0, 1, 2 };

	auto check = [&](const char* name, int mode, int winding, bool visible, const std::function<void()>& draw)
	{
		ClearDrawScreen();
		draw();
		if (IsWhite(10, 10) != visible)
		{
			printf("camera: culling %s ( mode %d, winding %d ) : NG\n", name, mode, winding);
			ng++;
		}
	};

	// 0：なし、1：左回りを消す、2：右回りを消す。それ以外の値は、なし
	for (int mode = 0; mode <= 3; mode++)
	{
		if (SetUseBackCulling(mode) != 0 || GetUseBackCulling() != mode) ng++;
		for (int w = 0; w < 2; w++)
		{
			const bool visible = !((mode == DX_CULLING_LEFT && w == 1) || (mode == DX_CULLING_RIGHT && w == 0));
			check("DrawPolygon", mode, w, visible, [&] { DrawPolygon(v[w], 1, DX_NONE_GRAPH, FALSE); });
			check("DrawPolygon2D", mode, w, visible, [&] { DrawPolygon2D(v2[w], 1, DX_NONE_GRAPH, FALSE); });
			check("DrawPolygonIndexed2D", mode, w, visible, [&] { DrawPolygonIndexed2D(v2[w], 3, index, 1, DX_NONE_GRAPH, FALSE); });
			check("DrawPolygon32bitIndexed2D", mode, w, visible, [&] { DrawPolygon32bitIndexed2D(v2[w], 3, index32, 1, DX_NONE_GRAPH, FALSE); });
			check("DrawPrimitive2D strip", mode, w, visible, [&] { DrawPrimitive2D(v2[w], 3, DX_PRIMTYPE_TRIANGLESTRIP, DX_NONE_GRAPH, FALSE); });
			check("DrawPrimitive2D fan", mode, w, visible, [&] { DrawPrimitive2D(v2[w], 3, DX_PRIMTYPE_TRIANGLEFAN, DX_NONE_GRAPH, FALSE); });

			// DrawBoxSet は、x1 > x2 にすると左回りになる
			RECTDATA rect = { w == 0 ? 0 : 40, 0, w == 0 ? 40 : 0, 40, white, 255 };
			check("DrawBoxSet", mode, w, visible, [&] { DrawBoxSet(&rect, 1); });

			// 効かない描画
			const float (*p)[2] = pos[w];
			check("DrawTriangle", mode, w, true, [&] { DrawTriangle(0, 0, (int)p[1][0], (int)p[1][1], (int)p[2][0], (int)p[2][1], white, TRUE); });
			check("DrawTriangleAA", mode, w, true, [&] { DrawTriangleAA(0, 0, p[1][0], p[1][1], p[2][0], p[2][1], white, TRUE); });
		}
	}

	// 描画を出す前に設定を変えても、前に描いた分は、前の設定のまま
	ClearDrawScreen();
	SetUseCullingFlag(DX_CULLING_NONE);
	DrawPolygon2D(v2[1], 1, DX_NONE_GRAPH, FALSE);
	SetUseCullingFlag(DX_CULLING_LEFT);
	if (!IsWhite(10, 10)) ng++;
	SetUseCullingFlag(DX_CULLING_NONE);

	printf("camera: culling : %s ( NG %d )\n", ng == 0 ? "OK" : "NG", ng);
	return ng;
}

// SetTextureAddressTransform 系を、本家の式と全ビットで比べる
static void RefUVMul(MATRIX* Out, const MATRIX* A, const MATRIX* B)
{
	MATRIX M;
	for (int i = 0; i < 4; i++)
		for (int j = 0; j < 4; j++)
			M.m[i][j] = A->m[i][0] * B->m[0][j] + A->m[i][1] * B->m[1][j] + A->m[i][2] * B->m[2][j] + A->m[i][3] * B->m[3][j];
	*Out = M;
}

static MATRIX RefUVMove(float x, float y)
{
	MATRIX M = {};
	M.m[0][0] = M.m[1][1] = M.m[2][2] = M.m[3][3] = 1.0f;
	M.m[3][0] = x;
	M.m[3][1] = y;
	return M;
}

static int CheckTextureTransform()
{
	int ng = 0;
	int refUse = FALSE;
	MATRIX ref = RefUVMove(0.0f, 0.0f);
	ResetTextureAddressTransform();
	unsigned int seed = 12345;
	auto next = [&]() { seed = seed * 1103515245u + 12345u; return (seed >> 8) & 0x7fff; };
	// base のときと、乱数のときを混ぜる( 分岐を全部通すため )
	auto value = [&](float base) { return next() % 3 == 0 ? base : (float)((int)next() - 16384) / 1024.0f; };

	for (int n = 0; n < 10000; n++)
	{
		const unsigned int op = next() % 8;
		if (op == 0)
		{
			MATRIX m;
			for (int i = 0; i < 4; i++)
				for (int j = 0; j < 4; j++) m.m[i][j] = value(0.0f);
			if (SetTextureAddressTransformMatrix(m) != 0) ng++;
			refUse = TRUE;
			ref = m;
		}
		else
		{
			float tu = 0.0f, tv = 0.0f, su = 1.0f, sv = 1.0f, cu = 0.0f, cv = 0.0f, rot = 0.0f;
			if (op == 1)
			{
				if (ResetTextureAddressTransform() != 0) ng++;
			}
			else
			{
				tu = value(0.0f); tv = value(0.0f);
				su = value(1.0f); sv = value(1.0f);
				cu = value(0.0f); cv = value(0.0f);
				rot = value(0.0f);
				if (SetTextureAddressTransform(tu, tv, su, sv, cu, cv, rot) != 0) ng++;
			}

			int use = FALSE;
			MATRIX m = RefUVMove(0.0f, 0.0f);
			if (rot != 0.0f)
			{
				const float s = (float)std::sin((double)rot), c = (float)std::cos((double)rot);
				MATRIX r = RefUVMove(0.0f, 0.0f);
				r.m[0][0] = c; r.m[0][1] = s;
				r.m[1][0] = -s; r.m[1][1] = c;
				const MATRIX a = RefUVMove(-cu, -cv), b = RefUVMove(cu, cv);
				RefUVMul(&m, &a, &r);
				RefUVMul(&m, &m, &b);
				use = TRUE;
			}
			if (tu != 0.0f || tv != 0.0f)
			{
				const MATRIX a = RefUVMove(tu, tv);
				RefUVMul(&m, &m, &a);
				use = TRUE;
			}
			if (su != 1.0f || sv != 1.0f)
			{
				MATRIX a = RefUVMove(0.0f, 0.0f);
				a.m[0][0] = su; a.m[1][1] = sv;
				RefUVMul(&m, &m, &a);
				use = TRUE;
			}
			if (!(refUse == use && use == FALSE))
			{
				refUse = use;
				ref = m;
			}
		}
		if (g_TextureAddressTransformUse != refUse || std::memcmp(&g_TextureAddressTransformMatrix, &ref, sizeof(MATRIX)) != 0) ng++;
	}
	ResetTextureAddressTransform();

	printf("camera: texture transform : %s ( NG %d )\n", ng == 0 ? "OK" : "NG", ng);
	return ng;
}

// SetTransformTo2D を確認する。( 100, 50 ) ずらして描き、ずれた先が白、元の場所が黒になること
static int CheckTransform2D()
{
	int ng = 0;
	const unsigned int white = GetColor(255, 255, 255);
	SetDrawScreen(DX_SCREEN_BACK);
	const int image = MakeScreen(20, 20, FALSE);
	SetDrawScreen(image);
	DrawBox(0, 0, 20, 20, white, TRUE);
	SetDrawScreen(DX_SCREEN_BACK);

	MATRIX move;
	CreateTranslationMatrix(&move, 100.0f, 50.0f, 0.0f);

	VERTEX2D v[3];
	std::memset(v, 0, sizeof(v));
	const float pos[3][2] = { { 0, 0 }, { 20, 0 }, { 0, 20 } };
	for (int i = 0; i < 3; i++)
	{
		v[i].pos = VGet(pos[i][0], pos[i][1], 0.0f);
		v[i].rhw = 1.0f;
		v[i].dif = GetColorU8(255, 255, 255, 255);
	}

	// name の描画を 1 つして、( x, y ) がずれた先で白、元の場所が黒かを調べる
	auto check = [&](const char* name, int x, int y, const std::function<void()>& draw)
	{
		ClearDrawScreen();
		if (SetTransformTo2D(&move) != 0) ng++;
		draw();
		if (ResetTransformTo2D() != 0) ng++;
		if (!IsWhite(x + 100, y + 50) || IsWhite(x, y))
		{
			printf("camera: 2D matrix %s : NG\n", name);
			ng++;
		}
	};
	check("DrawBox", 10, 10, [&] { DrawBox(0, 0, 20, 20, white, TRUE); });
	check("DrawPixel", 10, 10, [&] { DrawPixel(10, 10, white); });
	check("DrawLine", 10, 10, [&] { DrawLine(0, 10, 20, 10, white); });
	check("DrawTriangle", 5, 5, [&] { DrawTriangle(0, 0, 20, 0, 0, 20, white, TRUE); });
	check("DrawRoundRect", 10, 10, [&] { DrawRoundRect(0, 0, 20, 20, 4, 4, white, TRUE); });
	check("DrawGraph", 10, 10, [&] { DrawGraph(0, 0, image, FALSE); });
	check("DrawExtendGraph", 10, 10, [&] { DrawExtendGraph(0, 0, 20, 20, image, FALSE); });
	check("DrawRectGraph", 5, 5, [&] { DrawRectGraph(0, 0, 0, 0, 10, 10, image, FALSE); });
	check("DrawRectExtendGraph", 10, 10, [&] { DrawRectExtendGraph(0, 0, 20, 20, 0, 0, 10, 10, image, FALSE); });
	check("DrawModiGraph", 10, 10, [&] { DrawModiGraph(0, 0, 20, 0, 20, 20, 0, 20, image, FALSE); });
	check("DrawPolygon2D", 5, 5, [&] { DrawPolygon2D(v, 1, DX_NONE_GRAPH, FALSE); });

	// 拡大( D 版 )。( 10, 10 )-( 20, 20 ) が ( 20, 20 )-( 40, 40 ) になる
	MATRIX_D scale;
	CreateScalingMatrixD(&scale, 2.0, 2.0, 1.0);
	ClearDrawScreen();
	if (SetTransformTo2DD(&scale) != 0) ng++;
	DrawBox(10, 10, 20, 20, white, TRUE);
	// 行列を変える前に描いた分は、前の行列のまま出る
	ResetTransformTo2D();
	DrawBox(60, 10, 70, 20, white, TRUE);
	if (!IsWhite(30, 30) || IsWhite(15, 15) || !IsWhite(65, 15)) ng++;

	// 行列が無ければ画面の外になる描画も、ずらして画面に入れば出る
	ClearDrawScreen();
	SetTransformTo2D(&move);
	DrawBox(-60, -40, -40, -20, white, TRUE);
	ResetTransformTo2D();
	if (!IsWhite(50, 20)) ng++;

	DeleteGraph(image);
	printf("camera: 2D matrix : %s ( NG %d )\n", ng == 0 ? "OK" : "NG", ng);
	return ng;
}

// 画面モードの変更で、復元が自動で呼ばれるかを確認する( 最後に呼ぶ。TRUE の確認でハンドルが全部消える )
static int CheckRestoreTrigger()
{
	int ng = 0;
	// 呼ばれた回数の増え方を調べる
	int last = g_RestoreCalls;
	auto check = [&](const char* name, int expected)
	{
		const int added = g_RestoreCalls - last;
		last = g_RestoreCalls;
		if (added != expected)
		{
			printf("camera: restore ( trigger ) %s : NG ( %d, expected %d )\n", name, added, expected);
			ng++;
		}
	};
	SetRestoreGraphCallback(OnRestore);
	SetChangeScreenModeGraphicsSystemResetFlag(FALSE);
	SetGraphMode(640, 480, 32);	check("same mode", 0);
	SetGraphMode(800, 600, 32);	check("size", 1);
	SetGraphMode(800, 600, 16);	check("color bit depth", 1);
	SetGraphMode(800, 600, 16, 75);	check("refresh rate", 1);
	ChangeWindowMode(FALSE);	check("full screen", 1);
	ChangeWindowMode(TRUE);		check("window", 1);
	ChangeWindowMode(TRUE);		check("same window mode", 0);
	SetChangeScreenModeGraphicsSystemResetFlag(TRUE);
	SetGraphMode(640, 480, 32);	check("reset TRUE", 0);
	SetRestoreGraphCallback(nullptr);
	printf("camera: restore ( trigger ) : %s ( NG %d )\n", ng == 0 ? "OK" : "NG", ng);
	return ng;
}

// SetUseLarge3DPositionSupport( 本家：初期化前は値を保存して 0、初期化後は -1 )
static int CheckLarge3DBeforeInit()
{
	int ng = 0;
	const int values[] = { TRUE, 5, -1, FALSE };
	for (int v : values)
		if (SetUseLarge3DPositionSupport(v) != 0 || g_Large3DPositionSupport != v) ng++;
	return ng;
}

static int CheckLarge3DAfterInit(int ng)
{
	if (SetUseLarge3DPositionSupport(TRUE) != -1 || g_Large3DPositionSupport != FALSE) ng++;
	printf("camera: large 3D position : %s ( NG %d )\n", ng == 0 ? "OK" : "NG", ng);
	return ng;
}

// 立方体の手前の面の中心の色を調べる
static int CheckLightCube()
{
	int ng = 0;
	SetDrawScreen(DX_SCREEN_BACK);
	SetUseZBuffer3D(TRUE);
	SetWriteZBuffer3D(TRUE);

	auto draw = [&ng](int expected, const char* name)
	{
		ClearDrawScreen();
		DrawCube3D(VGet(100.0f, 100.0f, 0.0f), VGet(200.0f, 200.0f, 100.0f), GetColor(255, 255, 255), GetColor(0, 0, 0), TRUE);
		const int red = (GetPixel(150, 330) >> 16) & 0xff;
		if (red < expected - 2 || red > expected + 2)
		{
			printf("light cube: NG %s ( %d, expected %d )\n", name, red, expected);
			++ng;
		}
	};

	const VECTOR dir = GetLightDirection();
	draw(147, "default light");		// 255 / sqrt( 3 )
	SetLightDirection(VGet(0.0f, 0.0f, 1.0f));
	draw(255, "front light");
	SetLightDirection(VGet(0.0f, 0.0f, -1.0f));
	draw(0, "back light");
	SetUseLighting(FALSE);
	draw(255, "lighting off");
	SetUseLighting(TRUE);
	SetLightDirection(dir);

	SetUseZBuffer3D(FALSE);
	SetWriteZBuffer3D(FALSE);
	printf("light cube: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// 球の手前の中心の色を調べる
static int CheckLightSphere()
{
	int ng = 0;
	SetDrawScreen(DX_SCREEN_BACK);
	SetUseZBuffer3D(TRUE);
	SetWriteZBuffer3D(TRUE);

	auto draw = [&ng](int expected, const char* name)
	{
		ClearDrawScreen();
		DrawSphere3D(VGet(320.0f, 240.0f, 0.0f), 50.0f, 32, GetColor(255, 255, 255), GetColor(0, 0, 0), TRUE);
		const int red = (GetPixel(320, 240) >> 16) & 0xff;
		if (red < expected - 3 || red > expected + 3)
		{
			printf("light sphere: NG %s ( %d, expected %d )\n", name, red, expected);
			++ng;
		}
	};

	const VECTOR dir = GetLightDirection();
	draw(147, "default light");
	SetLightDirection(VGet(0.0f, 0.0f, 1.0f));
	draw(255, "front light");
	SetUseLighting(FALSE);
	draw(255, "lighting off");
	SetUseLighting(TRUE);
	SetLightDirection(dir);

	SetUseZBuffer3D(FALSE);
	SetWriteZBuffer3D(FALSE);
	printf("light sphere: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// カプセル、円柱、筒、円錐、立方体の集まり( 描かれる場所の色だけ。本家との画素の一致は見ない )
static int CheckLightShapes()
{
	int ng = 0;
	SetDrawScreen(DX_SCREEN_BACK);
	SetUseZBuffer3D(TRUE);
	SetWriteZBuffer3D(TRUE);

	const unsigned int white = GetColor(255, 255, 255), black = GetColor(0, 0, 0);
	CUBEDATA cube[2];
	for (int i = 0; i < 2; i++)
	{
		const float x = 150.0f + 250.0f * i;
		cube[i].Pos1 = VGet(x, 220.0f, 0.0f);
		cube[i].Pos2 = VGet(x + 50.0f, 260.0f, 40.0f);
		cube[i].DifColor = GetColorU8(255, 255, 255, 255);
		cube[i].SpcColor = GetColorU8(0, 0, 0, 0);
	}

	const char* name[5] = { "capsule", "cylinder", "tube", "cone", "cube set" };
	auto draw = [&](int shape, int fill)
	{
		ClearDrawScreen();
		const VECTOR low = VGet(320.0f, 190.0f, 0.0f), high = VGet(320.0f, 290.0f, 0.0f);
		switch (shape)
		{
		case 0: DrawCapsule3D(low, high, 30.0f, 16, white, black, fill); break;
		case 1: DrawCylinder3D(low, high, 30.0f, 16, white, black, fill); break;
		case 2: DrawTube3D(VGet(320.0f, 240.0f, -20.0f), VGet(320.0f, 240.0f, 20.0f), 30.0f, 50.0f, 16, white, black, fill); break;
		case 3: DrawCone3D(high, low, 50.0f, 16, white, black, fill); break;
		default: DrawCubeSet3D(cube, 2, fill); break;
		}
	};
	auto red = [](int x, int y) { return (int)((GetPixel(x, y) >> 16) & 0xff); };
	auto check = [&](bool ok, int shape, const char* what)
	{
		if (!ok)
		{
			printf("light shapes: NG %s %s\n", name[shape], what);
			++ng;
		}
	};

	for (int shape = 0; shape < 5; shape++)
	{
		// 塗り( ライティング無しは、頂点の色のまま )
		SetUseLighting(FALSE);
		draw(shape, TRUE);
		if (shape == 2) check(red(360, 240) == 255 && red(320, 240) == 0, shape, "fill");
		else if (shape == 4) check(red(175, 240) == 255 && red(425, 240) == 255 && red(320, 240) == 0, shape, "fill");
		else check(red(320, 240) == 255, shape, "fill");

		// 線( どこかに描かれていること )
		draw(shape, FALSE);
		bool found = false;
		for (int y = 150; y < 330 && !found; y++)
		{
			for (int x = 140; x < 460 && !found; x++) found = red(x, y) != 0;
		}
		check(found, shape, "line");

		// 塗り( ライティング有り )
		SetUseLighting(TRUE);
		draw(shape, TRUE);
		if (shape == 2) check(red(360, 240) != 0, shape, "lit");
		else if (shape == 4) check(red(175, 240) != 0 && red(425, 240) != 0, shape, "lit");
		else check(red(320, 240) != 0, shape, "lit");
	}

	SetUseZBuffer3D(FALSE);
	SetWriteZBuffer3D(FALSE);
	printf("light shapes: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// DrawPolygon3D、DrawPrimitive3D 系( 描かれる場所の色だけ。本家との画素の一致は見ない )
static int CheckPolygon3D()
{
	int ng = 0;
	const int tex = MakeScreen(16, 16, FALSE);
	SetDrawScreen(tex);
	DrawBox(0, 0, 16, 16, GetColor(255, 0, 0), TRUE);
	SetDrawScreen(DX_SCREEN_BACK);
	SetUseZBuffer3D(TRUE);
	SetWriteZBuffer3D(TRUE);

	// 左下、左上、右下、右上
	VERTEX3D v[4] = {};
	for (int i = 0; i < 4; i++)
	{
		v[i].pos = VGet((i & 2) ? 370.0f : 270.0f, (i & 1) ? 290.0f : 190.0f, 0.0f);
		v[i].norm = VGet(0.0f, 0.0f, -1.0f);
		v[i].dif = GetColorU8(255, 255, 255, 255);
		v[i].spc = GetColorU8(0, 0, 0, 0);
		v[i].u = (i & 2) ? 1.0f : 0.0f;
		v[i].v = (i & 1) ? 0.0f : 1.0f;
	}
	const VERTEX3D list[6] = { v[0], v[1], v[2], v[3], v[2], v[1] };
	const VERTEX3D fan[4] = { v[0], v[1], v[3], v[2] };
	const unsigned short index16[6] = { 0, 1, 2, 3, 2, 1 };
	const unsigned int index32[6] = { 0, 1, 2, 3, 2, 1 };

	auto check = [&ng](const char* name, int r, int g, int b)
	{
		const unsigned int c = GetPixel(320, 240);
		const int cr = (c >> 16) & 0xff, cg = (c >> 8) & 0xff, cb = c & 0xff;
		if (abs(cr - r) > 2 || abs(cg - g) > 2 || abs(cb - b) > 2)
		{
			printf("polygon 3D: NG %s ( %d, %d, %d )\n", name, cr, cg, cb);
			++ng;
		}
		ClearDrawScreen();
	};

	SetUseLighting(FALSE);
	ClearDrawScreen();
	DrawPolygon3D(list, 2, tex, FALSE);
	check("polygon", 255, 0, 0);
	DrawPolygonIndexed3D(v, 4, index16, 2, tex, TRUE);
	check("indexed", 255, 0, 0);
	DrawPolygon32bitIndexed3D(v, 4, index32, 2, tex, FALSE);
	check("indexed 32bit", 255, 0, 0);
	DrawPrimitive3D(v, 4, DX_PRIMTYPE_TRIANGLESTRIP, tex, FALSE);
	check("strip", 255, 0, 0);
	DrawPrimitive3D(fan, 4, DX_PRIMTYPE_TRIANGLEFAN, tex, FALSE);
	check("fan", 255, 0, 0);
	DrawPrimitiveIndexed3D(v, 4, index16, 6, DX_PRIMTYPE_TRIANGLELIST, DX_NONE_GRAPH, FALSE);
	check("no graph", 255, 255, 255);

	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 128);
	DrawPolygon3D(list, 2, tex, FALSE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	check("alpha", 128, 0, 0);
	SetDrawBright(128, 128, 128);
	DrawPolygon3D(list, 2, tex, FALSE);
	SetDrawBright(255, 255, 255);
	check("bright", 128, 0, 0);

	// 線と点
	VERTEX3D line[2] = { v[0], v[0] };
	line[0].pos = VGet(300.0f, 240.0f, 0.0f);
	line[1].pos = VGet(340.0f, 240.0f, 0.0f);
	DrawPrimitive3D(line, 2, DX_PRIMTYPE_LINELIST, DX_NONE_GRAPH, FALSE);
	bool found = false;
	for (int y = 238; y <= 242; y++) found = found || (GetPixel(320, y) & 0xffffff) != 0;
	if (!found) { printf("polygon 3D: NG line\n"); ++ng; }
	ClearDrawScreen();

	// ライティング有り( 赤い画像なので、緑と青は 0 )
	SetUseLighting(TRUE);
	DrawPolygon3D(list, 2, tex, FALSE);
	const unsigned int lit = GetPixel(320, 240);
	if (((lit >> 16) & 0xff) == 0 || (lit & 0xffff) != 0) { printf("polygon 3D: NG lit\n"); ++ng; }

	DeleteGraph(tex);
	SetUseZBuffer3D(FALSE);
	SetWriteZBuffer3D(FALSE);
	printf("polygon 3D: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// ビルボード( 描かれる場所の色だけ。本家との画素の一致は見ない )
static int CheckBillboard3D()
{
	int ng = 0;
	// 左上が赤、右上が緑、左下が青、右下が白
	const int tex = MakeScreen(16, 16, FALSE);
	SetDrawScreen(tex);
	DrawBox(0, 0, 8, 8, GetColor(255, 0, 0), TRUE);
	DrawBox(8, 0, 16, 8, GetColor(0, 255, 0), TRUE);
	DrawBox(0, 8, 8, 16, GetColor(0, 0, 255), TRUE);
	DrawBox(8, 8, 16, 16, GetColor(255, 255, 255), TRUE);
	SetDrawScreen(DX_SCREEN_BACK);
	SetUseLighting(TRUE);    // ビルボードはライティングしない

	const unsigned int R = 0xff0000, G = 0x00ff00, B = 0x0000ff, W = 0xffffff;
	auto pixel = [&ng](const char* name, int x, int y, unsigned int ref)
	{
		const unsigned int c = GetPixel(x, y) & 0xffffff;
		for (int s = 0; s <= 16; s += 8)
		{
			if (abs((int)((c >> s) & 0xff) - (int)((ref >> s) & 0xff)) > 2)
			{
				printf("billboard 3D: NG %s ( %d, %d ) %06x != %06x\n", name, x, y, c, ref);
				++ng;
				return;
			}
		}
	};
	// 左上、右上、左下、右下の色を調べて、画面を消す
	auto quad = [&pixel](const char* name, unsigned int tl, unsigned int tr, unsigned int bl, unsigned int br)
	{
		pixel(name, 295, 215, tl);
		pixel(name, 345, 215, tr);
		pixel(name, 295, 265, bl);
		pixel(name, 345, 265, br);
		ClearDrawScreen();
	};
	auto check = [&ng](const char* name, int result, int ref)
	{
		if (result != ref)
		{
			printf("billboard 3D: NG %s result %d\n", name, result);
			++ng;
		}
	};

	const VECTOR pos = VGet(320.0f, 240.0f, 0.0f);
	ClearDrawScreen();
	check("normal", DrawBillboard3D(pos, 0.5f, 0.5f, 100.0f, 0.0f, tex, FALSE), 0);
	quad("normal", R, G, B, W);
	DrawBillboard3D(pos, 0.5f, 0.5f, 100.0f, 0.0f, tex, FALSE, TRUE, FALSE);
	quad("reverse x", G, R, W, B);
	DrawBillboard3D(pos, 0.5f, 0.5f, 100.0f, 0.0f, tex, FALSE, FALSE, TRUE);
	quad("reverse y", B, W, R, G);
	// 90 度( 画面上で反時計回り )
	DrawBillboard3D(pos, 0.5f, 0.5f, 100.0f, (float)(3.14159265358979323846 / 2.0), tex, FALSE);
	quad("angle", G, W, R, B);
	// 中心を左下にする
	DrawBillboard3D(pos, 0.0f, 0.0f, 100.0f, 0.0f, tex, FALSE);
	pixel("center", 345, 165, R);
	pixel("center", 295, 265, 0);
	ClearDrawScreen();

	check("rect", DrawRectBillboard3D(pos, 8, 0, 8, 8, 0.5f, 0.5f, 100.0f, 0.0f, tex, FALSE), 0);
	quad("rect", G, G, G, G);
	check("modi", DrawModiBillboard3D(pos, -50.0f, 50.0f, 50.0f, 50.0f, 50.0f, -50.0f, -50.0f, -50.0f, tex, FALSE), 0);
	quad("modi", R, G, B, W);

	SetDrawBright(128, 128, 128);
	DrawBillboard3D(pos, 0.5f, 0.5f, 100.0f, 0.0f, tex, FALSE);
	SetDrawBright(255, 255, 255);
	pixel("bright", 295, 215, 0x800000);
	ClearDrawScreen();
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 128);
	DrawBillboard3D(pos, 0.5f, 0.5f, 100.0f, 0.0f, tex, FALSE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	pixel("alpha", 295, 215, 0x800000);
	ClearDrawScreen();

	// カリングは効かない
	SetUseBackCulling(DX_CULLING_LEFT);
	DrawBillboard3D(pos, 0.5f, 0.5f, 100.0f, 0.0f, tex, FALSE);
	quad("culling left", R, G, B, W);
	SetUseBackCulling(DX_CULLING_RIGHT);
	DrawBillboard3D(pos, 0.5f, 0.5f, 100.0f, 0.0f, tex, FALSE);
	quad("culling right", R, G, B, W);
	SetUseBackCulling(DX_CULLING_NONE);

	check("bad handle", DrawBillboard3D(pos, 0.5f, 0.5f, 100.0f, 0.0f, -1, FALSE), -1);
	check("bad handle modi", DrawModiBillboard3D(pos, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, -1, FALSE), -1);
	check("bad handle rect", DrawRectBillboard3D(pos, 0, 0, 8, 8, 0.5f, 0.5f, 100.0f, 0.0f, -1, FALSE), 0);
	check("bad size rect", DrawRectBillboard3D(pos, 0, 0, 0, 8, 0.5f, 0.5f, 100.0f, 0.0f, tex, FALSE), -1);

	DeleteGraph(tex);
	printf("billboard 3D: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// DrawGraph3D 系( 描かれる場所の色だけ。本家との画素の一致は見ない )
static int CheckGraph3D()
{
	int ng = 0;
	const int tex = MakeScreen(16, 16, FALSE);
	SetDrawScreen(tex);
	DrawBox(0, 0, 8, 8, GetColor(255, 0, 0), TRUE);
	DrawBox(8, 0, 16, 8, GetColor(0, 255, 0), TRUE);
	DrawBox(0, 8, 8, 16, GetColor(0, 0, 255), TRUE);
	DrawBox(8, 8, 16, 16, GetColor(255, 255, 255), TRUE);
	SetDrawScreen(DX_SCREEN_BACK);

	const unsigned int R = 0xff0000, G = 0x00ff00, B = 0x0000ff, W = 0xffffff;
	auto pixel = [&ng](const char* name, int x, int y, unsigned int ref)
	{
		const unsigned int c = GetPixel(x, y) & 0xffffff;
		for (int s = 0; s <= 16; s += 8)
		{
			if (abs((int)((c >> s) & 0xff) - (int)((ref >> s) & 0xff)) > 2)
			{
				printf("graph 3D: NG %s ( %d, %d ) %06x != %06x\n", name, x, y, c, ref);
				++ng;
				return;
			}
		}
	};
	// 中心( 320, 240 )から d ずれた、左上、右上、左下、右下の色を調べて、画面を消す
	auto quad = [&pixel](const char* name, int d, unsigned int tl, unsigned int tr, unsigned int bl, unsigned int br)
	{
		pixel(name, 320 - d, 240 - d, tl);
		pixel(name, 320 + d, 240 - d, tr);
		pixel(name, 320 - d, 240 + d, bl);
		pixel(name, 320 + d, 240 + d, br);
		ClearDrawScreen();
	};

	const double e = 6.25;    // 16 画素 -> 100
	ClearDrawScreen();
	DrawGraph3D(320.0f, 240.0f, 0.0f, tex, FALSE);
	quad("normal", 4, R, G, B, W);
	DrawGraph3D(320.0f, 240.0f, 0.0f, tex, FALSE);
	pixel("size", 331, 240, 0);
	ClearDrawScreen();
	DrawExtendGraph3D(320.0f, 240.0f, 0.0f, e, e, tex, FALSE);
	quad("extend", 25, R, G, B, W);
	DrawRotaGraph3D(320.0f, 240.0f, 0.0f, e, 0.0, tex, FALSE);
	quad("rota", 25, R, G, B, W);
	DrawRotaGraph3D(320.0f, 240.0f, 0.0f, e, 3.14159265358979323846 / 2.0, tex, FALSE);
	quad("rota angle", 25, G, W, R, B);
	DrawRotaGraph3D(320.0f, 240.0f, 0.0f, e, 0.0, tex, FALSE, TRUE, FALSE);
	quad("rota reverse x", 25, G, R, W, B);
	DrawRotaGraph3D(320.0f, 240.0f, 0.0f, e, 0.0, tex, FALSE, FALSE, TRUE);
	quad("rota reverse y", 25, B, W, R, G);
	DrawRota2Graph3D(320.0f, 240.0f, 0.0f, 8.0f, 8.0f, e, e, 0.0, tex, FALSE);
	quad("rota2", 25, R, G, B, W);
	DrawRota2Graph3D(320.0f, 240.0f, 0.0f, 8.0f, 8.0f, e, e, 0.0, tex, FALSE, TRUE, TRUE);
	quad("rota2 reverse", 25, W, B, G, R);
	DrawRota2Graph3D(320.0f, 240.0f, 0.0f, 0.0f, 0.0f, e, e, 0.0, tex, FALSE);
	pixel("rota2 center", 345, 165, R);
	pixel("rota2 center", 295, 265, 0);
	ClearDrawScreen();

	SetUseBackCulling(DX_CULLING_LEFT);
	DrawExtendGraph3D(320.0f, 240.0f, 0.0f, e, e, tex, FALSE);
	quad("culling left", 25, R, G, B, W);
	SetUseBackCulling(DX_CULLING_RIGHT);
	DrawExtendGraph3D(320.0f, 240.0f, 0.0f, e, e, tex, FALSE);
	quad("culling right", 25, R, G, B, W);
	SetUseBackCulling(DX_CULLING_NONE);

	// SetTransformTo2D の行列が掛かる
	MATRIX move = MGetTranslate(VGet(100.0f, 0.0f, 0.0f));
	SetTransformTo2D(&move);
	DrawExtendGraph3D(320.0f, 240.0f, 0.0f, e, e, tex, FALSE);
	ResetTransformTo2D();
	pixel("2D matrix", 395, 215, R);
	pixel("2D matrix", 295, 215, 0);
	ClearDrawScreen();

	// 3D の Zバッファで、奥のものは隠れる
	SetUseZBuffer3D(TRUE);
	SetWriteZBuffer3D(TRUE);
	ClearDrawScreen();
	DrawExtendGraph3D(320.0f, 240.0f, 0.0f, e, e, tex, FALSE);
	DrawRotaGraph3D(320.0f, 240.0f, 100.0f, e * 2.0, 3.14159265358979323846, tex, FALSE);
	pixel("z buffer", 295, 215, R);
	SetUseZBuffer3D(FALSE);
	SetWriteZBuffer3D(FALSE);
	ClearDrawScreen();

	if (DrawGraph3D(320.0f, 240.0f, 0.0f, -1, FALSE) != -1) { printf("graph 3D: NG bad handle\n"); ++ng; }

	DeleteGraph(tex);
	printf("graph 3D: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// 旧バージョン用の 3D ポリゴン( 描かれる場所の色だけ。本家との画素の一致は見ない )
static int CheckPolygon3DBase()
{
	int ng = 0;
	const int tex = MakeScreen(16, 16, FALSE);
	SetDrawScreen(tex);
	DrawBox(0, 0, 16, 16, GetColor(255, 0, 0), TRUE);
	SetDrawScreen(DX_SCREEN_BACK);
	SetUseLighting(TRUE);    // 旧バージョン用はライティングしない

	// 左下、左上、右下、右上。色は r = 0、g = 128、b = 255
	VERTEX_3D v[4] = {};
	VERTEX_3D white[4] = {};
	for (int i = 0; i < 4; i++)
	{
		v[i].pos = VGet((i & 2) ? 370.0f : 270.0f, (i & 1) ? 290.0f : 190.0f, 0.0f);
		v[i].r = 0; v[i].g = 128; v[i].b = 255; v[i].a = 255;
		v[i].u = (i & 2) ? 1.0f : 0.0f;
		v[i].v = (i & 1) ? 0.0f : 1.0f;
		white[i] = v[i];
		white[i].r = white[i].g = white[i].b = 255;
	}
	const VERTEX_3D list[6] = { v[0], v[1], v[2], v[3], v[2], v[1] };
	const VERTEX_3D whiteList[6] = { white[0], white[1], white[2], white[3], white[2], white[1] };
	const unsigned short index16[6] = { 0, 1, 2, 3, 2, 1 };
	const unsigned int index32[6] = { 0, 1, 2, 3, 2, 1 };
	const unsigned short bad[3] = { 0, 1, 4 };

	auto check = [&ng](const char* name, int r, int g, int b)
	{
		const unsigned int c = GetPixel(320, 240);
		const int cr = (c >> 16) & 0xff, cg = (c >> 8) & 0xff, cb = c & 0xff;
		if (abs(cr - r) > 2 || abs(cg - g) > 2 || abs(cb - b) > 2)
		{
			printf("polygon 3D base: NG %s ( %d, %d, %d )\n", name, cr, cg, cb);
			++ng;
		}
		ClearDrawScreen();
	};

	ClearDrawScreen();
	DrawPolygon3D(list, 2, DX_NONE_GRAPH, FALSE);
	check("color order", 0, 128, 255);
	DrawPolygon3D2(whiteList, 2, tex, FALSE);
	check("polygon2", 255, 0, 0);
	DrawPolygon3DBase(white, 4, DX_PRIMTYPE_TRIANGLESTRIP, tex, FALSE);
	check("base strip", 255, 0, 0);
	DrawPolygonIndexed3DBase(white, 4, index16, 6, DX_PRIMTYPE_TRIANGLELIST, tex, TRUE);
	check("indexed", 255, 0, 0);
	DrawPolygon32bitIndexed3DBase(white, 4, index32, 6, DX_PRIMTYPE_TRIANGLELIST, tex, FALSE);
	check("indexed 32bit", 255, 0, 0);

	SetDrawBright(128, 128, 128);
	DrawPolygon3D(whiteList, 2, tex, FALSE);
	SetDrawBright(255, 255, 255);
	check("bright", 128, 0, 0);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 128);
	DrawPolygon3D(whiteList, 2, tex, FALSE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	check("alpha", 128, 0, 0);

	// カリングは効く( 左回りと右回りの、どちらか片方だけで描かれる )
	int drawn = 0;
	for (int mode = DX_CULLING_LEFT; mode <= DX_CULLING_RIGHT; mode++)
	{
		SetUseBackCulling(mode);
		DrawPolygon3D(whiteList, 2, tex, FALSE);
		if ((GetPixel(320, 240) & 0xffffff) != 0) drawn++;
		ClearDrawScreen();
	}
	SetUseBackCulling(DX_CULLING_NONE);
	if (drawn != 1) { printf("polygon 3D base: NG culling %d\n", drawn); ++ng; }

	if (DrawPolygonIndexed3DBase(white, 4, bad, 3, DX_PRIMTYPE_TRIANGLELIST, tex, FALSE) != -1) { printf("polygon 3D base: NG bad index\n"); ++ng; }
	if (DrawPolygon3D(whiteList, 2, -1234, FALSE) != -1) { printf("polygon 3D base: NG bad handle\n"); ++ng; }

	DeleteGraph(tex);
	ClearDrawScreen();
	printf("polygon 3D base: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// ライトの設定値を調べる( 描画への反映はまだ無いので、値だけ )
static int CheckLightSettings()
{
	int ng = 0;
	auto check = [&ng](bool ok, const char* name)
	{
		if (!ok)
		{
			printf("light: NG %s\n", name);
			++ng;
		}
	};
	auto color = [](COLOR_F c, float r, float g, float b, float a) { return c.r == r && c.g == g && c.b == b && c.a == a; };

	const COLOR_F amb = GetLightAmbColor();
	check(color(amb, 0.33f, 0.33f, 0.33f, 0.33f), "default ambient");
	check(color(GetLightDifColor(), 1.0f, 1.0f, 1.0f, 1.0f), "default diffuse");
	check(GetLightType() == DX_LIGHTTYPE_DIRECTIONAL && GetLightEnable() == TRUE, "default type");
	const VECTOR dir = GetLightDirection();
	check(dir.x > 0.577f && dir.x < 0.578f && dir.y == -dir.x && dir.z == dir.x, "default direction");

	float range = 0, a0 = 0, a1 = 1, a2 = 1;
	const int h = CreatePointLightHandle(VGet(1, 2, 3), 100.0f, 0.5f, 0.25f, 0.125f);
	check(h != -1 && GetLightTypeHandle(h) == DX_LIGHTTYPE_POINT, "create point");
	check(GetLightRangeAttenHandle(h, &range, &a0, &a1, &a2) == 0 && range == 100.0f && a0 == 0.5f && a1 == 0.25f && a2 == 0.125f, "range atten");
	const COLOR_F c = { 0.1f, 0.2f, 0.3f, 0.4f };
	SetLightDifColorHandle(h, c);
	check(color(GetLightDifColorHandle(h), 0.1f, 0.2f, 0.3f, 0.0f), "set diffuse( alpha = 0 )");
	check(SetLightTypeHandle(h, 9) == -1, "bad type");

	check(DeleteLightHandleAll() == 0 && GetLightTypeHandle(h) == -1, "delete all");
	check(GetLightType() == DX_LIGHTTYPE_DIRECTIONAL, "default remains");
	check(GetLightDifColorHandle(h).r == -1.0f, "invalid handle");

	printf("light settings: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// 3D の図形( 点、線、三角形 )を描いて、色を調べる。初期のカメラは、z = 0 の面で ( x, 480 - y ) が画面の ( x, y ) になる
static int CheckDraw3DShapes()
{
	int ng = 0;
	SetDrawScreen(DX_SCREEN_BACK);
	const unsigned int white = GetColor(255, 255, 255), red = GetColor(255, 0, 0), green = GetColor(0, 255, 0);

	auto P = [](float x, float y) { return VGet(x + 0.5f, 480.0f - (y + 0.5f), 0.0f); };
	auto PD = [](float x, float y) { VECTOR_D r = { x + 0.5, 480.0 - (y + 0.5), 0.0 }; return r; };
	auto color = [](int x, int y) { return (unsigned int)GetPixel(x, y) & 0xFFFFFF; };
	// 点と線は、画素の丸めの違いがあるので、周りの 3x3 を調べる
	auto near3 = [&](int x, int y) {
		for (int j = -1; j <= 1; j++)
			for (int i = -1; i <= 1; i++)
				if (color(x + i, y + j) == 0xFFFFFF) return true;
		return false;
	};
	auto check = [&](const char* name, bool ok) {
		if (!ok) { printf("camera: draw 3D %s : NG\n", name); ng++; }
	};

	for (int large = 0; large < 2; large++)
	{
		g_Large3DPositionSupport = large;

		ClearDrawScreen();
		DrawPixel3D(P(100, 100), white);
		DrawPixel3DD(PD(200, 100), white);
		DrawLine3D(P(20, 200), P(120, 200), white);
		DrawLine3DD(PD(20, 250), PD(120, 250), white);
		check("pixel", near3(100, 100) && near3(200, 100) && !near3(150, 100));
		check("line", near3(70, 200) && near3(70, 250) && !near3(70, 225));

		// 右回りと左回り( 初期値は、どちらも描く )
		ClearDrawScreen();
		DrawTriangle3D(P(100, 100), P(200, 100), P(100, 200), white, TRUE);
		DrawTriangle3DD(PD(300, 100), PD(300, 200), PD(400, 100), white, TRUE);
		check("fill", color(120, 120) == 0xFFFFFF && color(320, 120) == 0xFFFFFF && color(190, 190) == 0);

		ClearDrawScreen();
		DrawTriangle3D(P(100, 100), P(200, 100), P(100, 200), white, FALSE);
		check("outline", near3(150, 100) && color(130, 130) == 0);

		ClearDrawScreen();
		SetUseBackCulling(TRUE);
		DrawTriangle3D(P(100, 100), P(200, 100), P(100, 200), white, TRUE);
		DrawTriangle3D(P(300, 100), P(300, 200), P(400, 100), white, TRUE);
		SetUseBackCulling(FALSE);
		check("culling", color(120, 120) == 0xFFFFFF && color(320, 120) == 0);

		// 手前( z = 0 )を描いたあと、奥( z = 100 )を描いても、手前が残る
		ClearDrawScreen();
		SetUseZBuffer3D(TRUE);
		SetWriteZBuffer3D(TRUE);
		DrawTriangle3D(P(200, 150), P(440, 150), P(320, 330), red, TRUE);
		DrawTriangle3D(VGet(200, 330, 100), VGet(440, 330, 100), VGet(320, 150, 100), green, TRUE);
		SetUseZBuffer3D(FALSE);
		SetWriteZBuffer3D(FALSE);
		check("zbuffer", color(320, 220) == 0xFF0000);
	}
	g_Large3DPositionSupport = FALSE;

	printf("camera: draw 3D : %s ( NG %d )\n", ng == 0 ? "OK" : "NG", ng);
	return ng;
}

// ライトとマテリアルの設定、DD 版の図形( 描かれる場所の色と、取得した値だけ。本家との画素の一致は見ない )
// デフォルトライトのディフューズのアルファは元に戻らないので、最後に呼ぶ
static int CheckLightParams()
{
	int ng = 0;
	SetDrawScreen(DX_SCREEN_BACK);
	SetUseZBuffer3D(TRUE);
	SetWriteZBuffer3D(TRUE);
	SetUseLighting(TRUE);

	auto check = [&ng](bool ok, const char* name)
	{
		if (!ok) { printf("light params: NG %s\n", name); ++ng; }
	};
	// 白い立方体( スペキュラ色は引数 )の手前の面の赤
	auto draw = [&ng](int expected, const char* name, unsigned int dif = 0xffffff, unsigned int spc = 0)
	{
		ClearDrawScreen();
		DrawCube3D(VGet(100.0f, 100.0f, 0.0f), VGet(200.0f, 200.0f, 100.0f), dif, spc, TRUE);
		const int red = (GetPixel(150, 330) >> 16) & 0xff;
		if (abs(red - expected) > 2)
		{
			printf("light params: NG %s ( %d, expected %d )\n", name, red, expected);
			++ng;
		}
	};
	auto gray = [](float v) { COLOR_F c = { v, v, v, 1.0f }; return c; };
	auto isGray = [](COLOR_F c, float v) { return c.r == v && c.g == v && c.b == v && c.a == 0.0f; };
	auto same = [](VECTOR a, float x, float y, float z) { return a.x == x && a.y == y && a.z == z; };

	const VECTOR defDir = GetLightDirection();
	const VECTOR front = VGet(0.0f, 0.0f, 1.0f), back = VGet(0.0f, 0.0f, -1.0f);
	const COLOR_F black = gray(0.0f);
	MATERIALPARAM mat = {};
	mat.Diffuse = gray(0.2f);
	mat.Ambient = gray(1.0f);
	mat.Specular = gray(0.25f);
	mat.Emissive = gray(0.0f);
	mat.Power = 0.0f;	// スペキュラが、角度によらず一定になる
	check(SetMaterialParam(mat) == 0, "material");
	SetLightDirection(front);
	SetLightAmbColor(black);
	check(isGray(GetLightAmbColor(), 0.0f), "get ambient");
	draw(255, "base");

	// ディフューズ
	SetLightDifColor(gray(0.5f));
	check(isGray(GetLightDifColor(), 0.5f), "get diffuse");
	draw(128, "diffuse");
	SetMaterialUseVertDifColor(FALSE);
	draw(26, "material diffuse");
	SetMaterialUseVertDifColor(TRUE);
	SetLightDifColor(black);

	// 発光、グローバルアンビエント、ライトのアンビエント
	mat.Emissive = gray(0.5f);
	SetMaterialParam(mat);
	draw(128, "emissive");
	mat.Emissive = gray(0.0f);
	SetMaterialParam(mat);
	SetGlobalAmbientLight(gray(0.2f));
	draw(51, "global ambient");
	SetGlobalAmbientLight(black);
	SetLightAmbColor(gray(0.25f));
	draw(64, "light ambient");
	SetLightAmbColor(black);

	// スペキュラ
	SetLightSpcColor(gray(0.5f));
	check(isGray(GetLightSpcColor(), 0.5f), "get specular");
	draw(128, "specular", 0, 0xffffff);
	SetUseSpecular(FALSE);
	draw(0, "use specular", 0, 0xffffff);
	SetUseSpecular(TRUE);
	SetMaterialUseVertSpcColor(FALSE);
	draw(32, "material specular", 0, 0);
	SetMaterialUseVertSpcColor(TRUE);
	SetLightSpcColor(black);

	// 点光源( アンビエントだけにすると、明るさは 1 / Atten0 )
	float range = 0, a0 = 0, a1 = 0, a2 = 0, outA = 0, inA = 0;
	SetLightAmbColor(gray(1.0f));
	check(ChangeLightTypePoint(VGet(150.0f, 150.0f, -500.0f), 2000.0f, 2.0f, 0.0f, 0.0f) == 0, "change point");
	check(GetLightType() == DX_LIGHTTYPE_POINT && same(GetLightPosition(), 150.0f, 150.0f, -500.0f), "get position");
	draw(128, "point");
	SetLightRangeAtten(2000.0f, 4.0f, 0.0f, 0.0f);
	check(GetLightRangeAtten(&range, &a0, &a1, &a2) == 0 && range == 2000.0f && a0 == 4.0f && a1 == 0.0f && a2 == 0.0f, "get range atten");
	draw(64, "atten");
	SetLightPosition(VGet(150.0f, 150.0f, -5000.0f));
	draw(0, "out of range");

	// スポットライト
	check(ChangeLightTypeSpot(VGet(150.0f, 150.0f, -500.0f), front, 2.0f, 1.0f, 2000.0f, 2.0f, 0.0f, 0.0f) == 0, "change spot");
	draw(128, "spot");
	SetLightDirection(back);
	draw(0, "spot back");
	SetLightDirection(front);
	SetLightAngle(0.02f, 0.01f);
	check(GetLightAngle(&outA, &inA) == 0 && outA == 0.02f && inA == 0.01f, "get angle");
	draw(0, "spot narrow");

	check(ChangeLightTypeDir(front) == 0 && GetLightType() == DX_LIGHTTYPE_DIRECTIONAL, "change dir");
	SetLightAmbColor(black);

	// ハンドル( デフォルトライトは無効にする )
	SetLightEnable(FALSE);
	check(GetLightEnable() == FALSE, "disable default");
	const int h = CreateDirLightHandle(front);
	check(h != -1 && GetLightEnableHandle(h) == TRUE, "create dir");
	SetLightAmbColorHandle(h, black);
	SetLightSpcColorHandle(h, black);
	check(isGray(GetLightAmbColorHandle(h), 0.0f) && isGray(GetLightSpcColorHandle(h), 0.0f), "get handle color");
	SetLightDifColorHandle(h, gray(0.25f));
	draw(64, "dir handle");
	SetLightDirectionHandle(h, VGet(0.0f, 0.0f, -2.0f));
	check(same(GetLightDirectionHandle(h), 0.0f, 0.0f, -1.0f), "get handle direction");
	draw(0, "handle direction");
	SetLightDirectionHandle(h, front);
	SetLightSpcColorHandle(h, gray(0.5f));
	draw(128, "handle specular", 0, 0xffffff);

	// 無効なハンドルだけだと有効なライトが 0 個になるので、別のライトを残しておく
	const int s = CreateSpotLightHandle(VGet(150.0f, 150.0f, -500.0f), front, 2.0f, 1.0f, 2000.0f, 2.0f, 0.0f, 0.0f);
	check(s != -1 && GetLightTypeHandle(s) == DX_LIGHTTYPE_SPOT, "create spot");
	SetLightDifColorHandle(s, black);
	SetLightSpcColorHandle(s, black);
	SetLightAmbColorHandle(s, gray(1.0f));
	SetLightEnableHandle(h, FALSE);
	check(GetLightEnableHandle(h) == FALSE, "get handle enable");
	draw(128, "spot handle");
	SetLightPositionHandle(s, VGet(150.0f, 150.0f, -600.0f));
	check(same(GetLightPositionHandle(s), 150.0f, 150.0f, -600.0f), "get handle position");
	SetLightRangeAttenHandle(s, 2000.0f, 4.0f, 0.0f, 0.0f);
	draw(64, "handle atten");
	SetLightAngleHandle(s, 0.02f, 0.01f);
	check(GetLightAngleHandle(s, &outA, &inA) == 0 && outA == 0.02f && inA == 0.01f, "get handle angle");
	draw(0, "handle angle");
	check(DeleteLightHandle(s) == 0 && GetLightTypeHandle(s) == -1 && DeleteLightHandle(s) == -1, "delete");
	DeleteLightHandle(h);

	// 元に戻す
	SetLightEnable(TRUE);
	SetLightDirection(defDir);
	SetLightDifColor(gray(1.0f));
	SetLightSpcColor(gray(1.0f));
	SetLightAmbColor(gray(0.33f));
	mat.Diffuse = gray(0.8f);
	mat.Specular = { 0.8f, 0.8f, 0.8f, 0.0f };
	mat.Ambient = black;
	mat.Emissive = black;
	mat.Power = 20.0f;
	SetMaterialParam(mat);

	// DD 版は、float 版と同じ絵になる( 塗りだけ。GetPixel は遅いので、4 画素おき )
	SetUseLighting(FALSE);
	const unsigned int white = GetColor(255, 255, 255);
	const VECTOR low = VGet(320.0f, 190.0f, 0.0f), high = VGet(320.0f, 290.0f, 0.0f);
	const VECTOR_D lowD = { 320.0, 190.0, 0.0 }, highD = { 320.0, 290.0, 0.0 };
	const char* shapeName[6] = { "cube DD", "sphere DD", "capsule DD", "cylinder DD", "tube DD", "cone DD" };
	auto capture = [](std::vector<unsigned int>& out)
	{
		out.clear();
		for (int y = 100; y < 380; y += 4)
			for (int x = 220; x < 420; x += 4) out.push_back((unsigned int)GetPixel(x, y) & 0xffffff);
	};
	std::vector<unsigned int> f, d;
	for (int shape = 0; shape < 6; shape++)
	{
		const int fill = TRUE;
		{
			ClearDrawScreen();
			switch (shape)
			{
			case 0: DrawCube3D(low, VGet(370.0f, 290.0f, 50.0f), white, 0, fill); break;
			case 1: DrawSphere3D(low, 30.0f, 16, white, 0, fill); break;
			case 2: DrawCapsule3D(low, high, 30.0f, 16, white, 0, fill); break;
			case 3: DrawCylinder3D(low, high, 30.0f, 16, white, 0, fill); break;
			case 4: DrawTube3D(low, high, 20.0f, 40.0f, 16, white, 0, fill); break;
			default: DrawCone3D(high, low, 50.0f, 16, white, 0, fill); break;
			}
			capture(f);
			ClearDrawScreen();
			const VECTOR_D cubeD = { 370.0, 290.0, 50.0 };
			int r = 0;
			switch (shape)
			{
			case 0: r = DrawCube3DD(lowD, cubeD, white, 0, fill); break;
			case 1: r = DrawSphere3DD(lowD, 30.0, 16, white, 0, fill); break;
			case 2: r = DrawCapsule3DD(lowD, highD, 30.0, 16, white, 0, fill); break;
			case 3: r = DrawCylinder3DD(lowD, highD, 30.0, 16, white, 0, fill); break;
			case 4: r = DrawTube3DD(lowD, highD, 20.0, 40.0, 16, white, 0, fill); break;
			default: r = DrawCone3DD(highD, lowD, 50.0, 16, white, 0, fill); break;
			}
			capture(d);
			bool drawn = false;
			for (unsigned int c : f) drawn = drawn || c != 0;
			check(r == 0 && drawn && f == d, shapeName[shape]);
		}
	}

	// DrawPrimitive32bitIndexed3D( 画像なし )
	VERTEX3D v[4] = {};
	for (int i = 0; i < 4; i++)
	{
		v[i].pos = VGet((i & 2) ? 370.0f : 270.0f, (i & 1) ? 290.0f : 190.0f, 0.0f);
		v[i].norm = VGet(0.0f, 0.0f, -1.0f);
		v[i].dif = GetColorU8(255, 255, 255, 255);
	}
	const unsigned int index32[6] = { 0, 1, 2, 3, 2, 1 };
	ClearDrawScreen();
	check(DrawPrimitive32bitIndexed3D(v, 4, index32, 6, DX_PRIMTYPE_TRIANGLELIST, DX_NONE_GRAPH, FALSE) == 0
		&& (GetPixel(320, 240) & 0xffffff) == 0xffffff, "primitive 32bit indexed");

	SetUseLighting(TRUE);
	SetUseZBuffer3D(FALSE);
	SetWriteZBuffer3D(FALSE);
	ClearDrawScreen();
	printf("light params: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// 頂点バッファの描画( 描かれる場所の色と、戻り値だけ )
static int CheckVertexBuffer()
{
	int ng = 0;
	SetDrawScreen(DX_SCREEN_BACK);
	SetUseLighting(FALSE);

	// 左下、左上、右下、右上( 先頭の 1 個は BaseVertex の確認用の詰め物 )
	VERTEX3D v[5] = {};
	for (int i = 0; i < 4; i++)
	{
		v[i].pos = VGet((i & 2) ? 370.0f : 270.0f, (i & 1) ? 290.0f : 190.0f, 0.0f);
		v[i].dif = GetColorU8(255, 255, 255, 255);
	}
	const unsigned short index16[6] = { 0, 1, 2, 3, 2, 1 };
	const unsigned int index32[6] = { 0, 1, 2, 3, 2, 1 };
	const VERTEX3D list[6] = { v[0], v[1], v[2], v[3], v[2], v[1] };

	auto check = [&ng](bool ok, const char* name)
	{
		if (!ok) { printf("vertex buffer: NG %s\n", name); ++ng; }
	};
	auto pixel = [&check](unsigned int expected, const char* name)
	{
		check((GetPixel(320, 240) & 0xffffff) == expected, name);
		ClearDrawScreen();
	};

	const int vb = CreateVertexBuffer(6, DX_VERTEX_TYPE_NORMAL_3D);
	const int vb4 = CreateVertexBuffer(5, DX_VERTEX_TYPE_NORMAL_3D);
	const int ib16 = CreateIndexBuffer(6, DX_INDEX_TYPE_16BIT);
	const int ib32 = CreateIndexBuffer(6, DX_INDEX_TYPE_32BIT);
	check(vb != -1 && vb4 != -1 && ib16 != -1 && ib32 != -1, "create");
	check(SetVertexBufferData(0, list, 6, vb) == 0 && SetVertexBufferData(1, v, 4, vb4) == 0, "set vertex");
	check(SetIndexBufferData(0, index16, 6, ib16) == 0 && SetIndexBufferData(0, index32, 6, ib32) == 0, "set index");

	ClearDrawScreen();
	check(DrawPolygon3D_UseVertexBuffer(vb, DX_NONE_GRAPH, FALSE) == 0, "polygon");
	pixel(0xffffff, "polygon pixel");
	DrawPrimitive3D_UseVertexBuffer(vb, DX_PRIMTYPE_TRIANGLELIST, DX_NONE_GRAPH, FALSE);
	pixel(0xffffff, "primitive");
	DrawPrimitive3D_UseVertexBuffer2(vb4, DX_PRIMTYPE_TRIANGLESTRIP, 1, 4, DX_NONE_GRAPH, FALSE);
	pixel(0xffffff, "primitive2");
	DrawPrimitiveIndexed3D_UseVertexBuffer2(vb4, ib16, DX_PRIMTYPE_TRIANGLELIST, 1, 0, 4, 0, 6, DX_NONE_GRAPH, FALSE);
	pixel(0xffffff, "base vertex 16");
	DrawPrimitiveIndexed3D_UseVertexBuffer2(vb4, ib32, DX_PRIMTYPE_TRIANGLELIST, 1, 0, 4, 0, 6, DX_NONE_GRAPH, FALSE);
	pixel(0xffffff, "base vertex 32");
	SetVertexBufferData(0, v, 4, vb4);
	DrawPrimitiveIndexed3D_UseVertexBuffer(vb4, ib16, DX_PRIMTYPE_TRIANGLELIST, DX_NONE_GRAPH, FALSE);
	pixel(0xffffff, "indexed");
	DrawPolygonIndexed3D_UseVertexBuffer(vb4, ib16, DX_NONE_GRAPH, FALSE);
	pixel(0xffffff, "polygon indexed");

	// SetDrawBright は掛からない
	SetDrawBright(128, 128, 128);
	DrawPolygon3D_UseVertexBuffer(vb, DX_NONE_GRAPH, FALSE);
	SetDrawBright(255, 255, 255);
	pixel(0xffffff, "bright");

	// 中身を直接書き換える
	VERTEX3D* buffer = (VERTEX3D*)GetBufferVertexBuffer(vb);
	check(buffer != nullptr && GetBufferIndexBuffer(ib16) != nullptr, "get buffer");
	for (int i = 0; buffer != nullptr && i < 6; i++) buffer[i].dif = GetColorU8(255, 0, 0, 255);
	check(UpdateVertexBuffer(vb, 0, 6) == 0 && UpdateIndexBuffer(ib16, 0, 6) == 0, "update");
	DrawPolygon3D_UseVertexBuffer(vb, DX_NONE_GRAPH, FALSE);
	pixel(0xff0000, "updated");

	check(SetVertexBufferData(1, list, 6, vb) == -1 && UpdateIndexBuffer(ib16, -1, 1) == -1, "bad range");
	check(DrawPrimitive3D_UseVertexBuffer2(vb, DX_PRIMTYPE_TRIANGLELIST, 3, 6, DX_NONE_GRAPH, FALSE) == -1, "bad draw range");
	check(DrawPolygon3D_UseVertexBuffer(ib16, DX_NONE_GRAPH, FALSE) == -1, "bad handle");
	check(CreateVertexBuffer(3, 99) == -1 && CreateIndexBuffer(0, DX_INDEX_TYPE_16BIT) == -1, "bad create");
	check(DeleteVertexBuffer(vb) == 0 && DeleteVertexBuffer(vb) == -1, "delete");
	check(DeleteIndexBuffer(ib16) == 0 && GetBufferIndexBuffer(ib16) == nullptr, "delete index");
	check(InitVertexBuffer() == 0 && GetBufferVertexBuffer(vb4) == nullptr, "init");
	check(InitIndexBuffer() == 0 && GetBufferIndexBuffer(ib32) == nullptr, "init index");

	SetUseLighting(TRUE);
	ClearDrawScreen();
	printf("vertex buffer: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// シェーダーの読み込みと指定( 戻り値だけ。描画は ToShader 系で確認する )
static int CheckShader()
{
	int ng = 0;
	auto check = [&ng](bool ok, const char* name)
	{
		if (!ok) { printf("shader: NG %s\n", name); ++ng; }
	};

	const char* vsSource = "float4 main(float3 p : POSITION) : SV_POSITION { return float4(p, 1); }";
	const char* psSource = "float4 main() : SV_TARGET { return 1; }";
	ID3DBlob* vsCode = nullptr;
	ID3DBlob* psCode = nullptr;
	D3DCompile(vsSource, std::strlen(vsSource), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, &vsCode, nullptr);
	D3DCompile(psSource, std::strlen(psSource), nullptr, nullptr, nullptr, "main", "ps_4_0", 0, 0, &psCode, nullptr);
	if (vsCode == nullptr || psCode == nullptr) { printf("shader: NG compile\n"); return 1; }

	const int vs = LoadVertexShaderFromMem(vsCode->GetBufferPointer(), (int)vsCode->GetBufferSize());
	const int ps = LoadPixelShaderFromMem(psCode->GetBufferPointer(), (int)psCode->GetBufferSize());
	check(vs != -1 && ps != -1, "load");
	check(LoadVertexShaderFromMem(psCode->GetBufferPointer(), (int)psCode->GetBufferSize()) == -1, "wrong type");
	check(LoadPixelShader("not_found.pso") == -1, "no file");
	check(SetUseVertexShader(vs) == 0 && SetUsePixelShader(ps) == 0, "set");
	check(SetUseVertexShader(ps) == -1 && SetUsePixelShader(vs) == -1, "set wrong type");
	check(SetUseVertexShader(-1) == 0 && SetUsePixelShader(-1) == 0, "reset");
	check(SetUseTextureToShader(-1, -1) == -1 && SetUseTextureToShader(16, -1) == -1, "stage range");
	const int graph = MakeScreen(16, 16, FALSE);
	check(SetUseTextureToShader(15, graph) == 0 && SetUseTextureToShader(15, -1) == 0, "texture");
	DeleteGraph(graph);
	check(SetUseTextureToShader(0, graph) == -1, "deleted graph");
	check(DeleteShader(vs) == 0 && DeleteShader(vs) == -1, "delete");
	check(InitShader() == 0 && SetUsePixelShader(ps) == -1, "init");

	vsCode->Release();
	psCode->Release();
	printf("shader: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

// ユーザーシェーダーの描画と PSO( 画素の色で確認する )
static int CheckShaderDraw()
{
	int ng = 0;
	auto check = [&ng](bool ok, const char* name)
	{
		if (!ok) { printf("shader draw: NG %s\n", name); ++ng; }
	};

	const char* vsSource = "float4 main(float3 p : POSITION) : SV_POSITION { return float4(p, 1); }";
	const char* psSource = "float4 main() : SV_TARGET { return float4(1, 0, 0, 1); }";
	ID3DBlob* vsCode = nullptr;
	ID3DBlob* psCode = nullptr;
	D3DCompile(vsSource, std::strlen(vsSource), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, &vsCode, nullptr);
	D3DCompile(psSource, std::strlen(psSource), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &psCode, nullptr);
	if (vsCode == nullptr || psCode == nullptr) { printf("shader draw: NG compile\n"); return 1; }
	const int vs = LoadVertexShaderFromMem(vsCode->GetBufferPointer(), (int)vsCode->GetBufferSize());
	const int ps = LoadPixelShaderFromMem(psCode->GetBufferPointer(), (int)psCode->GetBufferSize());

	VERTEX3DSHADER v[3] = {};
	v[0].pos = VGet(-1.0f, -1.0f, 0.5f);
	v[1].pos = VGet(-1.0f, 3.0f, 0.5f);
	v[2].pos = VGet(3.0f, -1.0f, 0.5f);

	SetDrawScreen(DX_SCREEN_BACK);
	auto drawn = [&v]()
	{
		ClearDrawScreen();
		if (DrawPolygon3DToShader(v, 1) != 0) return -1;
		return (GetPixel(8, 8) & 0xFFFFFF) == 0xFF0000 ? 1 : 0;
	};

	check(drawn() == 0, "no shader");
	SetUseVertexShader(vs);
	SetUsePixelShader(ps);
	check(drawn() == 1, "SetUseShader");
	SetUseVertexShader(-1);
	SetUsePixelShader(-1);

	const int pso = LoadPSOToMem(vs, ps);
	check(pso != -1, "LoadPSOToMem");
	check(LoadPSOToMem(ps, vs) == -1, "wrong type");
	check(LoadPSOToMem(vs, ps, DX_PRIMTYPE_TRIANGLEFAN) == -1, "fan");
	check(LoadPSO("not_found.vso", "not_found.pso") == -1, "no file");
	check(LoadPSOToMem(vs, ps, DX_PRIMTYPE_TRIANGLELIST, TRUE) == -1, "2D");
	DeleteShader(vs);
	DeleteShader(ps);
	check(SetUsePSO(pso) == 0 && drawn() == 1, "SetUsePSO");
	check(DeletePSO(pso) == 0 && DeletePSO(pso) == -1, "DeletePSO");
	check(SetUsePSO(pso) == -1 && drawn() == 0, "deleted");

	vsCode->Release();
	psCode->Release();
	printf("shader draw: %s\n", ng == 0 ? "OK" : "NG");
	return ng;
}

int main(int argc, char** argv)
{
	const int reversed = (argc > 1 && std::strcmp(argv[1], "reverse") == 0) ? TRUE : FALSE;

	// SetUseReversedZ は初期化前にしか使えないので、引数なしのときは、先にリバースＺを別プロセスで確認する
	int reverseResult = 0;
	if (!reversed)
	{
		char* path = nullptr;
		_get_pgmptr(&path);
		reverseResult = (int)_spawnl(_P_WAIT, path, "DX12LibTest104", "reverse", (char*)nullptr);
	}

	SetGraphMode(640, 480, 32);
	ChangeWindowMode(TRUE);
	SetUseReversedZ(reversed);
	const int large3DNg = CheckLarge3DBeforeInit();
	if (DX12Lib_Init() != 0) { printf("camera: DX12Lib_Init failed\n"); return -1; }
	const int screen = MakeScreen(320, 200, FALSE);

	Ref::Init(reversed);
	Ref::SetTarget(640, 480);
	Ref::SetupDefault();
	CompareGetters(); // 初期状態

	for (int i = 0; i < 20000; i++)
	{
		const int op = Pick(g_SetterNum + 4);
		if (op < g_SetterNum)
		{
			CallSetter(op);
		}
		else if (op == g_SetterNum)
		{
			const int w = Ref::GSYS.DrawSetting.DrawSizeX, h = Ref::GSYS.DrawSetting.DrawSizeY;
			const int l = Pick(w / 2), t = Pick(h / 2), r = w / 2 + Pick(w / 2) + 1, b = h / 2 + Pick(h / 2) + 1;
			SetDrawArea(l, t, r, b);
			Ref::SetArea(l, t, r, b);
		}
		else if (op == g_SetterNum + 1)
		{
			const bool useMake = Pick(2) == 0;
			SetDrawScreen(useMake ? screen : (int)DX_SCREEN_BACK);
			Ref::SetTarget(useMake ? 320 : 640, useMake ? 200 : 480);
			Ref::SetupDefault();
		}
		else if (Pick(4) == 0)
		{
			// まれに、既定の状態に戻す( 壊れた行列が残り続けないように )
			SetDrawScreen(DX_SCREEN_BACK);
			Ref::SetTarget(640, 480);
			Ref::SetupDefault();
		}
		CompareGetters();
	}

	int ng = 0, checked = 0;
	for (int i = 0; i < g_Num; i++)
	{
		if (g_Count[i] != 0) checked++;
		if (g_Ng[i] != 0 || g_Count[i] == 0) ng++;
		printf("camera: %-40s : %s ( %d / %d )\n", g_Names[i], (g_Ng[i] == 0 && g_Count[i] != 0) ? "OK" : "NG", g_Ng[i], g_Count[i]);
	}
	printf("camera: reversed = %d, functions checked = %d (expected 106)\n", reversed, checked);
	printf("camera: NG count = %d (expected 0)\n", ng);
	ng += CheckExtra(screen);
	ng += CheckRestore();
	ng += CheckRestoreSetting();
	ng += CheckRestoreFont();
	ng += CheckTransform2D();
	ng += CheckCulling();
	ng += CheckTextureTransform();
	ng += CheckLarge3DAfterInit(large3DNg);
	ng += CheckRestoreTrigger();
	ng += CheckDraw3DShapes();
	ng += CheckLightSettings();
	ng += CheckLightCube();
	ng += CheckLightSphere();
	ng += CheckLightShapes();
	ng += CheckPolygon3D();
	ng += CheckBillboard3D();
	ng += CheckGraph3D();
	ng += CheckPolygon3DBase();
	ng += CheckLightParams();
	ng += CheckVertexBuffer();
	ng += CheckShader();
	ng += CheckShaderDraw();
	DX12Lib_End();
	if (!reversed)
	{
		const bool ok = ng == 0 && reverseResult == 0;
		printf("camera: total ( normal = %d, reverse = %d ) : %s\n", ng, reverseResult, ok ? "OK" : "NG");
		return ok ? 0 : 1;
	}
	return ng;
}



