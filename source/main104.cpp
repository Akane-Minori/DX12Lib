// ================================================================================================
// DX12Lib の確認用プログラム( 3D のカメラと変換行列。本家の式との全ビット比較 )
// 引数なしで 1 回実行して、「camera:」の行を貼ってください( リバースＺ と通常の両方を確認します )。
// ================================================================================================
#include "DxLib.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <process.h>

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
	DX12Lib_End();
	if (!reversed)
	{
		const bool ok = ng == 0 && reverseResult == 0;
		printf("camera: total ( normal = %d, reverse = %d ) : %s\n", ng, reverseResult, ok ? "OK" : "NG");
		return ok ? 0 : 1;
	}
	return ng;
}

