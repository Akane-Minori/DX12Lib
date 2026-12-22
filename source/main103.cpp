// ================================================================================================
// DX12Lib の確認用プログラム( 算術演算の double 版、Create～Matrix 系。本家の式との全ビット比較 )
// ウインドウは出ない。コンソールの「math3:」の行を、そのまま貼ってください。
// ================================================================================================
#include "DxLib.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#pragma fp_contract(off)

static int g_Ng = 0;

static void Report(const char* Name, int Ng)
{
	printf("math3: %-44s : %s ( %d )\n", Name, Ng == 0 ? "OK" : "NG", Ng);
	if (Ng != 0) g_Ng++;
}

static unsigned int g_Seed = 12345;

static double Rand(double Range)
{
	g_Seed = g_Seed * 1664525u + 1013904223u;
	return (double)((int)(g_Seed >> 8) % 200001 - 100000) / 100000.0 * Range;
}

static MATRIX_D RandMatrixD()
{
	MATRIX_D m;
	for (int i = 0; i < 16; i++) (&m.m[0][0])[i] = Rand(100.0) / 7.0;
	return m;
}

// ------------------------------------------------------------------------------------------------
// 本家の式( code.md の DxMath.cpp )を、そのまま写したもの。比べる相手。関数名の頭に R_ を付けている。
// ライブラリの math.h、math.cpp とは別のファイルでコンパイルされるので、コンパイラの違いによる値のずれも見つかる。
// ------------------------------------------------------------------------------------------------
#ifndef DX_PI
#define DX_PI					(3.1415926535897932384626433832795 )
#endif
#ifndef DEFAULT_SCREEN_SIZE_X
#define DEFAULT_SCREEN_SIZE_X	(640)
#endif
#ifndef DEFAULT_SCREEN_SIZE_Y
#define DEFAULT_SCREEN_SIZE_Y	(480)
#endif

namespace Ref
{
static int MathScreenSizeX;
static int MathScreenSizeY;

static inline void SinCos(float Angle, float* Sin, float* Cos) { *Sin = (float)sin((double)Angle); *Cos = (float)cos((double)Angle); }
static inline void SinCosD(double Angle, double* Sin, double* Cos) { *Sin = sin(Angle); *Cos = cos(Angle); }
static inline float SqrtF(float Real) { return (float)sqrt((double)Real); }
static inline float Atan2F(float y, float x) { return (float)atan2((double)y, (double)x); }

// 前方宣言
int R_CreateInverseMatrix( MATRIX *Out, const MATRIX *In );
int R_VectorConvertFtoD( VECTOR_D *Out, const VECTOR   *In );
int R_VectorConvertDtoF( VECTOR   *Out, const VECTOR_D *In );
int R_VectorNormalize( VECTOR *Out, const VECTOR *In );
int R_VectorNormalizeD( VECTOR_D *Out, const VECTOR_D *In );
int R_VectorScale( VECTOR *Out, const VECTOR *In, float Scale );
int R_VectorScaleD( VECTOR_D *Out, const VECTOR_D *In, double Scale );
int R_VectorMultiply( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 );
int R_VectorMultiplyD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 );
int R_VectorSub( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 );
int R_VectorSubD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 );
int R_VectorAdd( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 );
int R_VectorAddD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 );
int R_VectorOuterProduct( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 );
int R_VectorOuterProductD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 );
float R_VectorInnerProduct( const VECTOR *In1, const VECTOR *In2 );
double R_VectorInnerProductD( const VECTOR_D *In1, const VECTOR_D *In2 );
int R_VectorRotationX( VECTOR *Out, const VECTOR *In, double Angle );
int R_VectorRotationXD( VECTOR_D *Out, const VECTOR_D *In, double Angle );
int R_VectorRotationY( VECTOR *Out, const VECTOR *In, double Angle );
int R_VectorRotationYD( VECTOR_D *Out, const VECTOR_D *In, double Angle );
int R_VectorRotationZ( VECTOR *Out, const VECTOR *In, double Angle );
int R_VectorRotationZD( VECTOR_D *Out, const VECTOR_D *In, double Angle );
int R_VectorTransform( VECTOR *Out, const VECTOR *InVec, const MATRIX *InMatrix );
int R_VectorTransformD( VECTOR_D *Out, const VECTOR_D *InVec, const MATRIX_D *InMatrix );
int R_VectorTransformSR( VECTOR *Out, const VECTOR *InVec, const MATRIX *InMatrix );
int R_VectorTransformSRD( VECTOR_D *Out, const VECTOR_D *InVec, const MATRIX_D *InMatrix );
int R_VectorTransform4( VECTOR *Out, float *V4Out, const VECTOR *InVec, const float *V4In, const MATRIX *InMatrix );
int R_VectorTransform4D( VECTOR_D *Out, double *V4Out, const VECTOR_D *InVec, const double *V4In, const MATRIX_D *InMatrix );
MATRIX_D R_MGetIdentD( void );
MATRIX_D R_MMultD( MATRIX_D In1, MATRIX_D In2 );
MATRIX_D R_MScaleD( MATRIX_D InM, double Scale );
MATRIX_D R_MAddD( MATRIX_D In1, MATRIX_D In2 );
MATRIX_D R_MGetScaleD( VECTOR_D Scale );
MATRIX_D R_MGetRotXD( double XAxisRotate );
MATRIX_D R_MGetRotYD( double YAxisRotate );
MATRIX_D R_MGetRotZD( double ZAxisRotate );
MATRIX_D R_MGetRotAxisD( VECTOR_D RotateAxis, double Rotate );
MATRIX_D R_MGetRotVec2D( VECTOR_D In1, VECTOR_D In2 );
MATRIX_D R_MGetTranslateD( VECTOR_D Trans );
MATRIX_D R_MGetAxis1D( VECTOR_D XAxis, VECTOR_D YAxis, VECTOR_D ZAxis, VECTOR_D Pos );
MATRIX_D R_MGetAxis2D( VECTOR_D XAxis, VECTOR_D YAxis, VECTOR_D ZAxis, VECTOR_D Pos );
MATRIX_D R_MTransposeD( MATRIX_D InM );
MATRIX_D R_MInverseD( MATRIX_D InM );
VECTOR R_MGetSize( MATRIX InM );
VECTOR_D R_MGetSizeD( MATRIX_D InM );
MATRIX R_MGetRotElem( MATRIX InM );
MATRIX_D R_MGetRotElemD( MATRIX_D InM );
int R_ConvertMatrixFtoD( MATRIX_D *Out, const MATRIX *In );
int R_ConvertMatrixDtoF( MATRIX *Out, const MATRIX_D *In );
int R_CreateIdentityMatrix( MATRIX *Out );
int R_CreateIdentityMatrixD( MATRIX_D *Out );
int R_CreateLookAtMatrix( MATRIX *Out, const VECTOR *Eye, const VECTOR *At, const VECTOR *Up );
int R_CreateLookAtMatrixD( MATRIX_D *Out, const VECTOR_D *Eye, const VECTOR_D *At, const VECTOR_D *Up );
int R_CreateLookAtMatrix2( MATRIX *Out, const VECTOR *Eye, double XZAngle, double Oira );
int R_CreateLookAtMatrix2D( MATRIX_D *Out, const VECTOR_D *Eye, double XZAngle, double Oira );
int R_CreateLookAtMatrixRH( MATRIX *Out, const VECTOR *Eye, const VECTOR *At, const VECTOR *Up );
int R_CreateLookAtMatrixRHD( MATRIX_D *Out, const VECTOR_D *Eye, const VECTOR_D *At, const VECTOR_D *Up );
int R_CreateMultiplyMatrix( MATRIX *Out, const MATRIX *In1, const MATRIX *In2 );
int R_CreateMultiplyMatrixD( MATRIX_D *Out, const MATRIX_D *In1, const MATRIX_D *In2 );
int R_CreatePerspectiveFovMatrix( MATRIX *Out, float fov, float zn, float zf, float aspect  );
int R_CreatePerspectiveFovMatrixD( MATRIX_D *Out, double fov, double zn, double zf, double aspect  );
int R_CreatePerspectiveFovMatrixRH( MATRIX *Out, float fov, float zn, float zf, float aspect );
int R_CreatePerspectiveFovMatrixRHD( MATRIX_D *Out, double fov, double zn, double zf, double aspect );
int R_CreateOrthoMatrix( MATRIX *Out, float size, float zn, float zf, float aspect );
int R_CreateOrthoMatrixD( MATRIX_D *Out, double size, double zn, double zf, double aspect );
int R_CreateOrthoMatrixRH( MATRIX *Out, float size, float zn, float zf, float aspect );
int R_CreateOrthoMatrixRHD( MATRIX_D *Out, double size, double zn, double zf, double aspect );
int R_CreateScalingMatrix( MATRIX *Out, float sx, float sy, float sz );
int R_CreateScalingMatrixD( MATRIX_D *Out, double sx, double sy, double sz );
int R_CreateRotationXMatrix( MATRIX *Out, float Angle );
int R_CreateRotationXMatrixD( MATRIX_D *Out, double Angle );
int R_CreateRotationYMatrix( MATRIX *Out, float Angle );
int R_CreateRotationYMatrixD( MATRIX_D *Out, double Angle );
int R_CreateRotationZMatrix( MATRIX *Out, float Angle );
int R_CreateRotationZMatrixD( MATRIX_D *Out, double Angle );
int R_CreateTranslationMatrix( MATRIX *Out, float x, float y, float z );
int R_CreateTranslationMatrixD( MATRIX_D *Out, double x, double y, double z );
int R_CreateTransposeMatrix( MATRIX *Out, const MATRIX *In );
int R_CreateTransposeMatrixD( MATRIX_D *Out, const MATRIX_D *In );
int R_CreateInverseMatrixD( MATRIX_D *Out, const MATRIX_D *In );
int R_CreateViewportMatrix( MATRIX *Out, float CenterX, float CenterY, float Width, float Height );
int R_CreateViewportMatrixD( MATRIX_D *Out, double CenterX, double CenterY, double Width, double Height );
int R_CreateRotationXYZMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int R_CreateRotationXYZMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int R_CreateRotationXZYMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int R_CreateRotationXZYMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int R_CreateRotationYXZMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int R_CreateRotationYXZMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int R_CreateRotationYZXMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int R_CreateRotationYZXMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int R_CreateRotationZXYMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int R_CreateRotationZXYMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int R_CreateRotationZYXMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int R_CreateRotationZYXMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int R_GetMatrixXYZRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int R_GetMatrixXYZRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int R_GetMatrixXZYRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int R_GetMatrixXZYRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int R_GetMatrixYXZRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int R_GetMatrixYXZRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int R_GetMatrixYZXRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int R_GetMatrixYZXRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int R_GetMatrixZXYRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int R_GetMatrixZXYRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int R_GetMatrixZYXRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int R_GetMatrixZYXRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );

static inline VECTOR R_VectorGaiseki( const VECTOR &a, const VECTOR &b )
{
	VECTOR out ;

	out.x = a.y * b.z - a.z * b.y ;
	out.y = -( a.x * b.z - a.z * b.x ) ;
	out.z = a.x * b.y - a.y * b.x ;

	return out ;
}

static inline VECTOR_D R_VectorGaisekiD( const VECTOR_D &a, const VECTOR_D &b )
{
	VECTOR_D out ;

	out.x = a.y * b.z - a.z * b.y ;
	out.y = -( a.x * b.z - a.z * b.x ) ;
	out.z = a.x * b.y - a.y * b.x ;

	return out ;
}

static inline VECTOR R_VectorSa( const VECTOR &a, const VECTOR &b )
{
	VECTOR out ;

	out.x = a.x - b.x ;
	out.y = a.y - b.y ;
	out.z = a.z - b.z ;

	return out ;
}

static inline VECTOR_D R_VectorSaD( const VECTOR_D &a, const VECTOR_D &b )
{
	VECTOR_D out ;

	out.x = a.x - b.x ;
	out.y = a.y - b.y ;
	out.z = a.z - b.z ;

	return out ;
}

static inline VECTOR_D R_VGetD( double x, double y, double z )
{
	VECTOR_D Result;
	Result.x = x ;
	Result.y = y ;
	Result.z = z ;
	return Result ;
}

static inline double		R_VDotD( const VECTOR_D &In1, const VECTOR_D &In2 )
{
	return In1.x * In2.x + In1.y * In2.y + In1.z * In2.z ;
}

static inline VECTOR_D	R_VCrossD( const VECTOR_D &In1, const VECTOR_D &In2 )
{
	VECTOR_D Result ;
	Result.x = In1.y * In2.z - In1.z * In2.y ;
	Result.y = In1.z * In2.x - In1.x * In2.z ;
	Result.z = In1.x * In2.y - In1.y * In2.x ;
	return Result ;
}

static inline double		R_VSquareSizeD( const VECTOR_D &In )
{
	return In.x * In.x + In.y * In.y + In.z * In.z ;
}

static VECTOR_D R_VNormD( VECTOR_D In )
{
	double Square ;
	double Size ;

	Square = In.x * In.x + In.y * In.y + In.z * In.z ;
	if( Square < 0.000000001 )
	{
		return R_VGetD( -1.0, -1.0, -1.0 ) ;
	}

	Size = sqrt( Square ) ;
	VECTOR_D Result = { In.x / Size, In.y / Size, In.z / Size } ;
	return Result ;
}

static double R_VCosD( VECTOR_D In1, VECTOR_D In2 )
{
	double Result ;

	Result = R_VDotD( R_VNormD( In1 ), R_VNormD( In2 ) ) ;
	if( Result < -1.0 )
	{
		return -1.0 ;
	}
	else
	if( Result > 1.0 )
	{
		return 1.0 ;
	}
	return Result ;
}

static double R_VRadD( VECTOR_D In1, VECTOR_D In2 )
{
	return acos( R_VCosD( In1, In2 ) ) ;
}

int R_VectorConvertFtoD( VECTOR_D *Out, const VECTOR   *In )
{
	Out->x = In->x ;
	Out->y = In->y ;
	Out->z = In->z ;

	return 0 ;
}

int R_VectorConvertDtoF( VECTOR   *Out, const VECTOR_D *In )
{
	Out->x = ( float )In->x ;
	Out->y = ( float )In->y ;
	Out->z = ( float )In->z ;

	return 0 ;
}

int R_VectorNormalize( VECTOR *Out, const VECTOR *In )
{
	float r ;

	r = ( float )SqrtF( In->x * In->x + In->y * In->y + In->z * In->z ) ;
	Out->x = In->x / r ;
	Out->y = In->y / r ;
	Out->z = In->z / r ;

	// 終了
	return 0 ;
}

int R_VectorNormalizeD( VECTOR_D *Out, const VECTOR_D *In )
{
	double r ;

	r = sqrt( In->x * In->x + In->y * In->y + In->z * In->z ) ;
	Out->x = In->x / r ;
	Out->y = In->y / r ;
	Out->z = In->z / r ;

	// 終了
	return 0 ;
}

int R_VectorScale( VECTOR *Out, const VECTOR *In, float Scale )
{
	Out->x = In->x * Scale ;
	Out->y = In->y * Scale ;
	Out->z = In->z * Scale ;

	// 終了
	return 0 ;
}

int R_VectorScaleD( VECTOR_D *Out, const VECTOR_D *In, double Scale )
{
	Out->x = In->x * Scale ;
	Out->y = In->y * Scale ;
	Out->z = In->z * Scale ;

	// 終了
	return 0 ;
}

int R_VectorMultiply( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 )
{
	Out->x = In1->x * In2->x ;
	Out->y = In1->y * In2->y ;
	Out->z = In1->z * In2->z ;

	// 終了
	return 0 ;
}

int R_VectorMultiplyD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 )
{
	Out->x = In1->x * In2->x ;
	Out->y = In1->y * In2->y ;
	Out->z = In1->z * In2->z ;

	// 終了
	return 0 ;
}

int R_VectorSub( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 ) 
{
	Out->x = In1->x - In2->x ;
	Out->y = In1->y - In2->y ;
	Out->z = In1->z - In2->z ;

	// 終了
	return 0 ;
}

int R_VectorSubD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 ) 
{
	Out->x = In1->x - In2->x ;
	Out->y = In1->y - In2->y ;
	Out->z = In1->z - In2->z ;

	// 終了
	return 0 ;
}

int R_VectorAdd( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 )
{
	Out->x = In1->x + In2->x ;
	Out->y = In1->y + In2->y ;
	Out->z = In1->z + In2->z ;

	// 終了
	return 0 ;
}

int R_VectorAddD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 )
{
	Out->x = In1->x + In2->x ;
	Out->y = In1->y + In2->y ;
	Out->z = In1->z + In2->z ;

	// 終了
	return 0 ;
}

int R_VectorOuterProduct( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 )
{
	VECTOR in1 = *In1 ;
	VECTOR in2 = *In2 ;
	
	Out->x = in1.y * in2.z - in1.z * in2.y ;
	Out->y = in1.z * in2.x - in1.x * in2.z ;
	Out->z = in1.x * in2.y - in1.y * in2.x ;
	
	// 終了
	return 0 ;
}

int R_VectorOuterProductD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 )
{
	VECTOR_D in1 = *In1 ;
	VECTOR_D in2 = *In2 ;
	
	Out->x = in1.y * in2.z - in1.z * in2.y ;
	Out->y = in1.z * in2.x - in1.x * in2.z ;
	Out->z = in1.x * in2.y - in1.y * in2.x ;
	
	// 終了
	return 0 ;
}

float R_VectorInnerProduct( const VECTOR *In1, const VECTOR *In2 )
{
	return In1->x * In2->x + In1->y * In2->y + In1->z * In2->z ;
}

double R_VectorInnerProductD( const VECTOR_D *In1, const VECTOR_D *In2 )
{
	return In1->x * In2->x + In1->y * In2->y + In1->z * In2->z ;
}

int R_VectorRotationX( VECTOR *Out, const VECTOR *In, double Angle )
{
	float f ;
	float Sin, Cos ;

	SinCos( (float)Angle, &Sin, &Cos ) ;
	Out->x = In->x ;
	f      = In->z * Cos - In->y * Sin ;
	Out->y = In->z * Sin + In->y * Cos ;
	Out->z = f ;

	// 終了
	return 0 ;
}

int R_VectorRotationXD( VECTOR_D *Out, const VECTOR_D *In, double Angle )
{
	double f ;
	double Sin, Cos ;

	SinCosD( Angle, &Sin, &Cos ) ;
	Out->x = In->x ;
	f      = In->z * Cos - In->y * Sin ;
	Out->y = In->z * Sin + In->y * Cos ;
	Out->z = f ;

	// 終了
	return 0 ;
}

int R_VectorRotationY( VECTOR *Out, const VECTOR *In, double Angle )
{
	float f ;
	float Sin, Cos ;

	SinCos( (float)Angle, &Sin, &Cos ) ;
	Out->y = In->y ;
	f      = In->x * Cos - In->z * Sin ;
	Out->z = In->x * Sin + In->z * Cos ;
	Out->x = f ;

	// 終了
	return 0 ;
}

int R_VectorRotationYD( VECTOR_D *Out, const VECTOR_D *In, double Angle )
{
	double f ;
	double Sin, Cos ;

	SinCosD( Angle, &Sin, &Cos ) ;
	Out->y = In->y ;
	f      = In->x * Cos - In->z * Sin ;
	Out->z = In->x * Sin + In->z * Cos ;
	Out->x = f ;

	// 終了
	return 0 ;
}

int R_VectorRotationZ( VECTOR *Out, const VECTOR *In, double Angle )
{
	float f ;
	float Sin, Cos ;

	SinCos( (float)Angle, &Sin, &Cos ) ;
	Out->z = In->z ;
	f      = In->x * Cos - In->y * Sin ;
	Out->y = In->x * Sin + In->y * Cos ;
	Out->x = f ;

	// 終了
	return 0 ;
}

int R_VectorRotationZD( VECTOR_D *Out, const VECTOR_D *In, double Angle )
{
	double f ;
	double Sin, Cos ;

	SinCosD( Angle, &Sin, &Cos ) ;
	Out->z = In->z ;
	f      = In->x * Cos - In->y * Sin ;
	Out->y = In->x * Sin + In->y * Cos ;
	Out->x = f ;

	// 終了
	return 0 ;
}

int R_VectorTransform( VECTOR *Out, const VECTOR *InVec, const MATRIX *InMatrix )
{
	VECTOR InV = *InVec ;

	Out->x = InV.x * InMatrix->m[0][0] + InV.y * InMatrix->m[1][0] + InV.z * InMatrix->m[2][0] + InMatrix->m[3][0] ;
	Out->y = InV.x * InMatrix->m[0][1] + InV.y * InMatrix->m[1][1] + InV.z * InMatrix->m[2][1] + InMatrix->m[3][1] ;
	Out->z = InV.x * InMatrix->m[0][2] + InV.y * InMatrix->m[1][2] + InV.z * InMatrix->m[2][2] + InMatrix->m[3][2] ;

	return 0 ;
}

int R_VectorTransformD( VECTOR_D *Out, const VECTOR_D *InVec, const MATRIX_D *InMatrix )
{
	VECTOR_D InV = *InVec ;

	Out->x = InV.x * InMatrix->m[0][0] + InV.y * InMatrix->m[1][0] + InV.z * InMatrix->m[2][0] + InMatrix->m[3][0] ;
	Out->y = InV.x * InMatrix->m[0][1] + InV.y * InMatrix->m[1][1] + InV.z * InMatrix->m[2][1] + InMatrix->m[3][1] ;
	Out->z = InV.x * InMatrix->m[0][2] + InV.y * InMatrix->m[1][2] + InV.z * InMatrix->m[2][2] + InMatrix->m[3][2] ;

	return 0 ;
}

int R_VectorTransformSR( VECTOR *Out, const VECTOR *InVec, const MATRIX *InMatrix )
{
	VECTOR InV = *InVec ;

	Out->x = InV.x * InMatrix->m[0][0] + InV.y * InMatrix->m[1][0] + InV.z * InMatrix->m[2][0] ;
	Out->y = InV.x * InMatrix->m[0][1] + InV.y * InMatrix->m[1][1] + InV.z * InMatrix->m[2][1] ;
	Out->z = InV.x * InMatrix->m[0][2] + InV.y * InMatrix->m[1][2] + InV.z * InMatrix->m[2][2] ;

	return 0 ;
}

int R_VectorTransformSRD( VECTOR_D *Out, const VECTOR_D *InVec, const MATRIX_D *InMatrix )
{
	VECTOR_D InV = *InVec ;

	Out->x = InV.x * InMatrix->m[0][0] + InV.y * InMatrix->m[1][0] + InV.z * InMatrix->m[2][0] ;
	Out->y = InV.x * InMatrix->m[0][1] + InV.y * InMatrix->m[1][1] + InV.z * InMatrix->m[2][1] ;
	Out->z = InV.x * InMatrix->m[0][2] + InV.y * InMatrix->m[1][2] + InV.z * InMatrix->m[2][2] ;

	return 0 ;
}

int R_VectorTransform4( VECTOR *Out, float *V4Out, const VECTOR *InVec, const float *V4In, const MATRIX *InMatrix )
{
	VECTOR invec ;
	float v4in ;

	invec = *InVec ;
	v4in = *V4In ;
	Out->x = invec.x * InMatrix->m[0][0] + invec.y * InMatrix->m[1][0] + invec.z * InMatrix->m[2][0] + v4in * InMatrix->m[3][0]  ;
	Out->y = invec.x * InMatrix->m[0][1] + invec.y * InMatrix->m[1][1] + invec.z * InMatrix->m[2][1] + v4in * InMatrix->m[3][1]  ;
	Out->z = invec.x * InMatrix->m[0][2] + invec.y * InMatrix->m[1][2] + invec.z * InMatrix->m[2][2] + v4in * InMatrix->m[3][2]  ;
	*V4Out = invec.x * InMatrix->m[0][3] + invec.y * InMatrix->m[1][3] + invec.z * InMatrix->m[2][3] + v4in * InMatrix->m[3][3]  ;

	return 0 ;
}

int R_VectorTransform4D( VECTOR_D *Out, double *V4Out, const VECTOR_D *InVec, const double *V4In, const MATRIX_D *InMatrix )
{
	VECTOR_D invec ;
	double v4in ;

	invec = *InVec ;
	v4in = *V4In ;
	Out->x = invec.x * InMatrix->m[0][0] + invec.y * InMatrix->m[1][0] + invec.z * InMatrix->m[2][0] + v4in * InMatrix->m[3][0]  ;
	Out->y = invec.x * InMatrix->m[0][1] + invec.y * InMatrix->m[1][1] + invec.z * InMatrix->m[2][1] + v4in * InMatrix->m[3][1]  ;
	Out->z = invec.x * InMatrix->m[0][2] + invec.y * InMatrix->m[1][2] + invec.z * InMatrix->m[2][2] + v4in * InMatrix->m[3][2]  ;
	*V4Out = invec.x * InMatrix->m[0][3] + invec.y * InMatrix->m[1][3] + invec.z * InMatrix->m[2][3] + v4in * InMatrix->m[3][3]  ;

	return 0 ;
}

MATRIX_D R_MGetIdentD( void )
{
	static MATRIX_D Result = 
	{
		{
			{ 1.0, 0.0, 0.0, 0.0 },
			{ 0.0, 1.0, 0.0, 0.0 },
			{ 0.0, 0.0, 1.0, 0.0 },
			{ 0.0, 0.0, 0.0, 1.0 }
		}
	} ;
	return Result ;
}

MATRIX_D R_MMultD( MATRIX_D In1, MATRIX_D In2 )
{
	MATRIX_D Result =
	{
		{
			{
				In1.m[0][0] * In2.m[0][0] + In1.m[0][1] * In2.m[1][0] + In1.m[0][2] * In2.m[2][0] + In1.m[0][3] * In2.m[3][0],
				In1.m[0][0] * In2.m[0][1] + In1.m[0][1] * In2.m[1][1] + In1.m[0][2] * In2.m[2][1] + In1.m[0][3] * In2.m[3][1],
				In1.m[0][0] * In2.m[0][2] + In1.m[0][1] * In2.m[1][2] + In1.m[0][2] * In2.m[2][2] + In1.m[0][3] * In2.m[3][2],
				In1.m[0][0] * In2.m[0][3] + In1.m[0][1] * In2.m[1][3] + In1.m[0][2] * In2.m[2][3] + In1.m[0][3] * In2.m[3][3]
			},
			{
				In1.m[1][0] * In2.m[0][0] + In1.m[1][1] * In2.m[1][0] + In1.m[1][2] * In2.m[2][0] + In1.m[1][3] * In2.m[3][0],
				In1.m[1][0] * In2.m[0][1] + In1.m[1][1] * In2.m[1][1] + In1.m[1][2] * In2.m[2][1] + In1.m[1][3] * In2.m[3][1],
				In1.m[1][0] * In2.m[0][2] + In1.m[1][1] * In2.m[1][2] + In1.m[1][2] * In2.m[2][2] + In1.m[1][3] * In2.m[3][2],
				In1.m[1][0] * In2.m[0][3] + In1.m[1][1] * In2.m[1][3] + In1.m[1][2] * In2.m[2][3] + In1.m[1][3] * In2.m[3][3],
			},
			{
				In1.m[2][0] * In2.m[0][0] + In1.m[2][1] * In2.m[1][0] + In1.m[2][2] * In2.m[2][0] + In1.m[2][3] * In2.m[3][0],
				In1.m[2][0] * In2.m[0][1] + In1.m[2][1] * In2.m[1][1] + In1.m[2][2] * In2.m[2][1] + In1.m[2][3] * In2.m[3][1],
				In1.m[2][0] * In2.m[0][2] + In1.m[2][1] * In2.m[1][2] + In1.m[2][2] * In2.m[2][2] + In1.m[2][3] * In2.m[3][2],
				In1.m[2][0] * In2.m[0][3] + In1.m[2][1] * In2.m[1][3] + In1.m[2][2] * In2.m[2][3] + In1.m[2][3] * In2.m[3][3],
			},
			{
				In1.m[3][0] * In2.m[0][0] + In1.m[3][1] * In2.m[1][0] + In1.m[3][2] * In2.m[2][0] + In1.m[3][3] * In2.m[3][0],
				In1.m[3][0] * In2.m[0][1] + In1.m[3][1] * In2.m[1][1] + In1.m[3][2] * In2.m[2][1] + In1.m[3][3] * In2.m[3][1],
				In1.m[3][0] * In2.m[0][2] + In1.m[3][1] * In2.m[1][2] + In1.m[3][2] * In2.m[2][2] + In1.m[3][3] * In2.m[3][2],
				In1.m[3][0] * In2.m[0][3] + In1.m[3][1] * In2.m[1][3] + In1.m[3][2] * In2.m[2][3] + In1.m[3][3] * In2.m[3][3]
			}
		}
	} ;
	return Result ;
}

MATRIX_D R_MScaleD( MATRIX_D InM, double Scale )
{
	MATRIX_D Result =
	{
		{
			{ InM.m[0][0] * Scale, InM.m[0][1] * Scale, InM.m[0][2] * Scale, InM.m[0][3] * Scale }, 
			{ InM.m[1][0] * Scale, InM.m[1][1] * Scale, InM.m[1][2] * Scale, InM.m[1][3] * Scale }, 
			{ InM.m[2][0] * Scale, InM.m[2][1] * Scale, InM.m[2][2] * Scale, InM.m[2][3] * Scale }, 
			{ InM.m[3][0] * Scale, InM.m[3][1] * Scale, InM.m[3][2] * Scale, InM.m[3][3] * Scale }
		}
	} ;
	return Result ;
}

MATRIX_D R_MAddD( MATRIX_D In1, MATRIX_D In2 )
{
	MATRIX_D Result =
	{
		{
			{ In1.m[0][0] + In2.m[0][0], In1.m[0][1] + In2.m[0][1], In1.m[0][2] + In2.m[0][2], In1.m[0][3] + In2.m[0][3] }, 
			{ In1.m[1][0] + In2.m[1][0], In1.m[1][1] + In2.m[1][1], In1.m[1][2] + In2.m[1][2], In1.m[1][3] + In2.m[1][3] }, 
			{ In1.m[2][0] + In2.m[2][0], In1.m[2][1] + In2.m[2][1], In1.m[2][2] + In2.m[2][2], In1.m[2][3] + In2.m[2][3] }, 
			{ In1.m[3][0] + In2.m[3][0], In1.m[3][1] + In2.m[3][1], In1.m[3][2] + In2.m[3][2], In1.m[3][3] + In2.m[3][3] }
		}
	} ;
	return Result ;
}

MATRIX_D R_MGetScaleD( VECTOR_D Scale )
{
	MATRIX_D Result =
	{
		{
			{ Scale.x,     0.0,     0.0, 0.0 },
			{ 	  0.0, Scale.y,     0.0, 0.0 },
			{ 	  0.0,     0.0, Scale.z, 0.0 },
			{ 	  0.0,     0.0,     0.0, 1.0 }
		}
	} ;
	return Result ;
}

MATRIX_D R_MGetRotXD( double XAxisRotate )
{
	double Sin, Cos ;
	SinCosD( XAxisRotate, &Sin, &Cos ) ;

	MATRIX_D Result =
	{
		{
			{ 1.0,  0.0,  0.0, 0.0 },
			{ 0.0,  Cos,  Sin, 0.0 },
			{ 0.0, -Sin,  Cos, 0.0 },
			{ 0.0,  0.0,  0.0, 1.0 }
		}
	} ;
	return Result ;
}

MATRIX_D R_MGetRotYD( double YAxisRotate )
{
	double Sin, Cos ;
	SinCosD( YAxisRotate, &Sin, &Cos ) ;

	MATRIX_D Result =
	{
		{
			{ Cos, 0.0, -Sin, 0.0 },
			{ 0.0, 1.0,  0.0, 0.0 },
			{ Sin, 0.0,  Cos, 0.0 },
			{ 0.0, 0.0,  0.0, 1.0 }
		}
	} ;
	return Result ;
}

MATRIX_D R_MGetRotZD( double ZAxisRotate )
{
	double Sin, Cos ;
	SinCosD( ZAxisRotate, &Sin, &Cos ) ;

	MATRIX_D Result =
	{
		{
			{  Cos,  Sin, 0.0, 0.0 },
			{ -Sin,  Cos, 0.0, 0.0 },
			{  0.0,  0.0, 1.0, 0.0 },
			{  0.0,  0.0, 0.0, 1.0 }
		}
	} ;
	return Result ;
}

MATRIX_D R_MGetRotAxisD( VECTOR_D RotateAxis, double Rotate )
{
	MATRIX_D Result ;
	VECTOR_D xv = { 1.0, 0.0, 0.0 }, yv = { 0.0, 1.0, 0.0 }, zv = { 0.0, 0.0, 1.0 } ;
	VECTOR_D xv2, yv2, zv2, xv3, yv3, zv3 ;
	double f, Sin, Cos ;

	zv2 = R_VNormD( RotateAxis ) ;
	yv2 = R_VGetD( 0.0, 1.0, 0.0 ) ;
	if( R_VSquareSizeD( R_VCrossD( yv2, zv2 ) ) < 0.00001 )
		yv2 = R_VGetD( 0.0, 0.0, 1.0 ) ;
	xv2 = R_VCrossD( zv2, yv2 ) ;
	yv2 = R_VNormD( R_VCrossD( xv2, zv2 ) ) ;
	xv2 = R_VNormD( xv2 ) ;

	xv3.x = xv2.x * xv.x + xv2.y * xv.y + xv2.z * xv.z ;
	xv3.y = yv2.x * xv.x + yv2.y * xv.y + yv2.z * xv.z ;
	xv3.z = zv2.x * xv.x + zv2.y * xv.y + zv2.z * xv.z ;

	yv3.x = xv2.x * yv.x + xv2.y * yv.y + xv2.z * yv.z ;
	yv3.y = yv2.x * yv.x + yv2.y * yv.y + yv2.z * yv.z ;
	yv3.z = zv2.x * yv.x + zv2.y * yv.y + zv2.z * yv.z ;

	zv3.x = xv2.x * zv.x + xv2.y * zv.y + xv2.z * zv.z ;
	zv3.y = yv2.x * zv.x + yv2.y * zv.y + yv2.z * zv.z ;
	zv3.z = zv2.x * zv.x + zv2.y * zv.y + zv2.z * zv.z ;

	SinCosD( Rotate, &Sin, &Cos ) ;
	f     = xv3.x * Cos - xv3.y * Sin ;
	xv3.y = xv3.x * Sin + xv3.y * Cos ;
	xv3.x = f ;

	f     = yv3.x * Cos - yv3.y * Sin ;
	yv3.y = yv3.x * Sin + yv3.y * Cos ;
	yv3.x = f ;

	f     = zv3.x * Cos - zv3.y * Sin ;
	zv3.y = zv3.x * Sin + zv3.y * Cos ;
	zv3.x = f ;

	xv.x = xv2.x * xv3.x + yv2.x * xv3.y + zv2.x * xv3.z ;
	xv.y = xv2.y * xv3.x + yv2.y * xv3.y + zv2.y * xv3.z ;
	xv.z = xv2.z * xv3.x + yv2.z * xv3.y + zv2.z * xv3.z ;

	yv.x = xv2.x * yv3.x + yv2.x * yv3.y + zv2.x * yv3.z ;
	yv.y = xv2.y * yv3.x + yv2.y * yv3.y + zv2.y * yv3.z ;
	yv.z = xv2.z * yv3.x + yv2.z * yv3.y + zv2.z * yv3.z ;

	zv.x = xv2.x * zv3.x + yv2.x * zv3.y + zv2.x * zv3.z ;
	zv.y = xv2.y * zv3.x + yv2.y * zv3.y + zv2.y * zv3.z ;
	zv.z = xv2.z * zv3.x + yv2.z * zv3.y + zv2.z * zv3.z ;

	Result.m[ 0 ][ 0 ] = xv.x ;
	Result.m[ 1 ][ 0 ] = xv.y ;
	Result.m[ 2 ][ 0 ] = xv.z ;
	Result.m[ 3 ][ 0 ] = 0.0 ;

	Result.m[ 0 ][ 1 ] = yv.x ;
	Result.m[ 1 ][ 1 ] = yv.y ;
	Result.m[ 2 ][ 1 ] = yv.z ;
	Result.m[ 3 ][ 1 ] = 0.0 ;

	Result.m[ 0 ][ 2 ] = zv.x ;
	Result.m[ 1 ][ 2 ] = zv.y ;
	Result.m[ 2 ][ 2 ] = zv.z ;
	Result.m[ 3 ][ 2 ] = 0.0 ;

	Result.m[ 0 ][ 3 ] = 0.0 ;
	Result.m[ 1 ][ 3 ] = 0.0 ;
	Result.m[ 2 ][ 3 ] = 0.0 ;
	Result.m[ 3 ][ 3 ] = 1.0 ;

	return Result ;
}

MATRIX_D R_MGetRotVec2D( VECTOR_D In1, VECTOR_D In2 )
{
	VECTOR_D av ;
	double rad ;

	av = R_VCrossD( In1, In2 ) ;
	if( R_VSquareSizeD( av ) < 0.0000001 )
		av = R_VGetD( 1.0, 0.0, 0.0 ) ;
	rad = R_VRadD( In1, In2 ) ;
	return R_MGetRotAxisD( av, rad ) ;
}

MATRIX_D R_MGetTranslateD( VECTOR_D Trans )
{
	MATRIX_D Result =
	{
		{
			{ 1.0, 0.0, 0.0, 0.0 },
			{ 0.0, 1.0, 0.0, 0.0 },
			{ 0.0, 0.0, 1.0, 0.0 },
			{ Trans.x, Trans.y, Trans.z, 1.0 }
		}
	} ;

	return Result ;
}

MATRIX_D R_MGetAxis1D( VECTOR_D XAxis, VECTOR_D YAxis, VECTOR_D ZAxis, VECTOR_D Pos )
{
	MATRIX_D Result =
	{
		{
			{ XAxis.x, XAxis.y, XAxis.z, 0.0 },
			{ YAxis.x, YAxis.y, YAxis.z, 0.0 },
			{ ZAxis.x, ZAxis.y, ZAxis.z, 0.0 },
			{ Pos.x,   Pos.y,   Pos.z,   1.0 },
		}
	} ;
	return Result ;
}

MATRIX_D R_MGetAxis2D( VECTOR_D XAxis, VECTOR_D YAxis, VECTOR_D ZAxis, VECTOR_D Pos )
{
	MATRIX_D Result =
	{
		{
			{ XAxis.x, YAxis.x, ZAxis.x, 0.0 },
			{ XAxis.y, YAxis.y, ZAxis.y, 0.0 },
			{ XAxis.z, YAxis.z, ZAxis.z, 0.0 },
			{
				-( Pos.x * XAxis.x + Pos.y * XAxis.y + Pos.z * XAxis.z ),
				-( Pos.x * YAxis.x + Pos.y * YAxis.y + Pos.z * YAxis.z ),
				-( Pos.x * ZAxis.x + Pos.y * ZAxis.y + Pos.z * ZAxis.z ), 1.0
			}
		}
	} ;
	return Result ;
}

MATRIX_D R_MTransposeD( MATRIX_D InM )
{
	MATRIX_D Result =
	{
		{
			{ InM.m[ 0 ][ 0 ], InM.m[ 1 ][ 0 ], InM.m[ 2 ][ 0 ], InM.m[ 3 ][ 0 ] }, 
			{ InM.m[ 0 ][ 1 ], InM.m[ 1 ][ 1 ], InM.m[ 2 ][ 1 ], InM.m[ 3 ][ 1 ] }, 
			{ InM.m[ 0 ][ 2 ], InM.m[ 1 ][ 2 ], InM.m[ 2 ][ 2 ], InM.m[ 3 ][ 2 ] }, 
			{ InM.m[ 0 ][ 3 ], InM.m[ 1 ][ 3 ], InM.m[ 2 ][ 3 ], InM.m[ 3 ][ 3 ] }
		}
	} ;
	return Result ;
}

MATRIX_D R_MInverseD( MATRIX_D InM )
{
	MATRIX_D Result ;

	if( R_CreateInverseMatrixD( &Result, &InM ) < 0 )
	{
		return R_MGetIdentD() ;
	}
	
	return Result ;
}

VECTOR R_MGetSize( MATRIX InM )
{
	VECTOR Result ;

	Result.x = SqrtF( InM.m[ 0 ][ 0 ] * InM.m[ 0 ][ 0 ] + InM.m[ 1 ][ 0 ] * InM.m[ 1 ][ 0 ] + InM.m[ 2 ][ 0 ] * InM.m[ 2 ][ 0 ] ) ;
	Result.y = SqrtF( InM.m[ 0 ][ 1 ] * InM.m[ 0 ][ 1 ] + InM.m[ 1 ][ 1 ] * InM.m[ 1 ][ 1 ] + InM.m[ 2 ][ 1 ] * InM.m[ 2 ][ 1 ] ) ;
	Result.z = SqrtF( InM.m[ 0 ][ 2 ] * InM.m[ 0 ][ 2 ] + InM.m[ 1 ][ 2 ] * InM.m[ 1 ][ 2 ] + InM.m[ 2 ][ 2 ] * InM.m[ 2 ][ 2 ] ) ;

	return Result ;
}

VECTOR_D R_MGetSizeD( MATRIX_D InM )
{
	VECTOR_D Result ;

	Result.x = sqrt( InM.m[ 0 ][ 0 ] * InM.m[ 0 ][ 0 ] + InM.m[ 1 ][ 0 ] * InM.m[ 1 ][ 0 ] + InM.m[ 2 ][ 0 ] * InM.m[ 2 ][ 0 ] ) ;
	Result.y = sqrt( InM.m[ 0 ][ 1 ] * InM.m[ 0 ][ 1 ] + InM.m[ 1 ][ 1 ] * InM.m[ 1 ][ 1 ] + InM.m[ 2 ][ 1 ] * InM.m[ 2 ][ 1 ] ) ;
	Result.z = sqrt( InM.m[ 0 ][ 2 ] * InM.m[ 0 ][ 2 ] + InM.m[ 1 ][ 2 ] * InM.m[ 1 ][ 2 ] + InM.m[ 2 ][ 2 ] * InM.m[ 2 ][ 2 ] ) ;

	return Result ;
}

MATRIX R_MGetRotElem( MATRIX InM )
{
	MATRIX Result ;

	Result.m[ 0 ][ 0 ] = InM.m[ 0 ][ 0 ] ;
	Result.m[ 1 ][ 0 ] = InM.m[ 1 ][ 0 ] ;
	Result.m[ 2 ][ 0 ] = InM.m[ 2 ][ 0 ] ;
	Result.m[ 3 ][ 0 ] = 0.0f ;

	Result.m[ 0 ][ 1 ] = InM.m[ 0 ][ 1 ] ;
	Result.m[ 1 ][ 1 ] = InM.m[ 1 ][ 1 ] ;
	Result.m[ 2 ][ 1 ] = InM.m[ 2 ][ 1 ] ;
	Result.m[ 3 ][ 1 ] = 0.0f ;

	Result.m[ 0 ][ 2 ] = InM.m[ 0 ][ 2 ] ;
	Result.m[ 1 ][ 2 ] = InM.m[ 1 ][ 2 ] ;
	Result.m[ 2 ][ 2 ] = InM.m[ 2 ][ 2 ] ;
	Result.m[ 3 ][ 2 ] = 0.0f ;

	Result.m[ 0 ][ 3 ] = 0.0f ;
	Result.m[ 1 ][ 3 ] = 0.0f ;
	Result.m[ 2 ][ 3 ] = 0.0f ;
	Result.m[ 3 ][ 3 ] = 1.0f ;

	return Result ;
}

MATRIX_D R_MGetRotElemD( MATRIX_D InM )
{
	MATRIX_D Result ;

	Result.m[ 0 ][ 0 ] = InM.m[ 0 ][ 0 ] ;
	Result.m[ 1 ][ 0 ] = InM.m[ 1 ][ 0 ] ;
	Result.m[ 2 ][ 0 ] = InM.m[ 2 ][ 0 ] ;
	Result.m[ 3 ][ 0 ] = 0.0 ;

	Result.m[ 0 ][ 1 ] = InM.m[ 0 ][ 1 ] ;
	Result.m[ 1 ][ 1 ] = InM.m[ 1 ][ 1 ] ;
	Result.m[ 2 ][ 1 ] = InM.m[ 2 ][ 1 ] ;
	Result.m[ 3 ][ 1 ] = 0.0 ;

	Result.m[ 0 ][ 2 ] = InM.m[ 0 ][ 2 ] ;
	Result.m[ 1 ][ 2 ] = InM.m[ 1 ][ 2 ] ;
	Result.m[ 2 ][ 2 ] = InM.m[ 2 ][ 2 ] ;
	Result.m[ 3 ][ 2 ] = 0.0 ;

	Result.m[ 0 ][ 3 ] = 0.0 ;
	Result.m[ 1 ][ 3 ] = 0.0 ;
	Result.m[ 2 ][ 3 ] = 0.0 ;
	Result.m[ 3 ][ 3 ] = 1.0 ;

	return Result ;
}

int R_ConvertMatrixFtoD( MATRIX_D *Out, const MATRIX *In )
{
	Out->m[ 0 ][ 0 ] = In->m[ 0 ][ 0 ] ;
	Out->m[ 0 ][ 1 ] = In->m[ 0 ][ 1 ] ;
	Out->m[ 0 ][ 2 ] = In->m[ 0 ][ 2 ] ;
	Out->m[ 0 ][ 3 ] = In->m[ 0 ][ 3 ] ;

	Out->m[ 1 ][ 0 ] = In->m[ 1 ][ 0 ] ;
	Out->m[ 1 ][ 1 ] = In->m[ 1 ][ 1 ] ;
	Out->m[ 1 ][ 2 ] = In->m[ 1 ][ 2 ] ;
	Out->m[ 1 ][ 3 ] = In->m[ 1 ][ 3 ] ;

	Out->m[ 2 ][ 0 ] = In->m[ 2 ][ 0 ] ;
	Out->m[ 2 ][ 1 ] = In->m[ 2 ][ 1 ] ;
	Out->m[ 2 ][ 2 ] = In->m[ 2 ][ 2 ] ;
	Out->m[ 2 ][ 3 ] = In->m[ 2 ][ 3 ] ;

	Out->m[ 3 ][ 0 ] = In->m[ 3 ][ 0 ] ;
	Out->m[ 3 ][ 1 ] = In->m[ 3 ][ 1 ] ;
	Out->m[ 3 ][ 2 ] = In->m[ 3 ][ 2 ] ;
	Out->m[ 3 ][ 3 ] = In->m[ 3 ][ 3 ] ;

	return 0 ;
}

int R_ConvertMatrixDtoF( MATRIX *Out, const MATRIX_D *In )
{
	Out->m[ 0 ][ 0 ] = ( float )In->m[ 0 ][ 0 ] ;
	Out->m[ 0 ][ 1 ] = ( float )In->m[ 0 ][ 1 ] ;
	Out->m[ 0 ][ 2 ] = ( float )In->m[ 0 ][ 2 ] ;
	Out->m[ 0 ][ 3 ] = ( float )In->m[ 0 ][ 3 ] ;

	Out->m[ 1 ][ 0 ] = ( float )In->m[ 1 ][ 0 ] ;
	Out->m[ 1 ][ 1 ] = ( float )In->m[ 1 ][ 1 ] ;
	Out->m[ 1 ][ 2 ] = ( float )In->m[ 1 ][ 2 ] ;
	Out->m[ 1 ][ 3 ] = ( float )In->m[ 1 ][ 3 ] ;

	Out->m[ 2 ][ 0 ] = ( float )In->m[ 2 ][ 0 ] ;
	Out->m[ 2 ][ 1 ] = ( float )In->m[ 2 ][ 1 ] ;
	Out->m[ 2 ][ 2 ] = ( float )In->m[ 2 ][ 2 ] ;
	Out->m[ 2 ][ 3 ] = ( float )In->m[ 2 ][ 3 ] ;

	Out->m[ 3 ][ 0 ] = ( float )In->m[ 3 ][ 0 ] ;
	Out->m[ 3 ][ 1 ] = ( float )In->m[ 3 ][ 1 ] ;
	Out->m[ 3 ][ 2 ] = ( float )In->m[ 3 ][ 2 ] ;
	Out->m[ 3 ][ 3 ] = ( float )In->m[ 3 ][ 3 ] ;

	return 0 ;
}

int R_CreateIdentityMatrix( MATRIX *Out )
{
	static const MATRIX m =
	{
		{
			{ 1.0f, 0.0f, 0.0f, 0.0f },
			{ 0.0f, 1.0f, 0.0f, 0.0f },
			{ 0.0f, 0.0f, 1.0f, 0.0f },
			{ 0.0f, 0.0f, 0.0f, 1.0f }
		}
	} ;

	std::memcpy( Out, &m, sizeof( MATRIX ) ) ;

	// 終了
	return 0 ;
}

int R_CreateIdentityMatrixD( MATRIX_D *Out )
{
	static const MATRIX_D m =
	{
		{
			{ 1.0, 0.0, 0.0, 0.0 },
			{ 0.0, 1.0, 0.0, 0.0 },
			{ 0.0, 0.0, 1.0, 0.0 },
			{ 0.0, 0.0, 0.0, 1.0 }
		}
	} ;

	std::memcpy( Out, &m, sizeof( MATRIX_D ) ) ;

	// 終了
	return 0 ;
}

int R_CreateLookAtMatrix( MATRIX *Out, const VECTOR *Eye, const VECTOR *At, const VECTOR *Up )
{
	VECTOR va, vu, vx, vy, vz ;

	// 視点→注視点のベクトルを得る
	va = R_VectorSa( *At, *Eye ) ;

	// 視点に垂直なベクトルを得る
	vu = *Up ;

	// 新Ｘ軸のベクトルを算出
	vx = R_VectorGaiseki( vu, va ) ;

	// 新Ｙ軸のベクトルを算出
	vy = R_VectorGaiseki( va, vx ) ;

	// 新Ｚ軸のベクトルをセット
	vz = va ;

	// 各ベクトルの正規化
	R_VectorNormalize( &vx, &vx ) ;
	R_VectorNormalize( &vy, &vy ) ;
	R_VectorNormalize( &vz, &vz ) ;

	// ビュー行列の作成
	Out->m[0][0] = vx.x ; Out->m[0][1] = vy.x ; Out->m[0][2] = vz.x ; Out->m[0][3] = 0.0f ;
	Out->m[1][0] = vx.y ; Out->m[1][1] = vy.y ; Out->m[1][2] = vz.y ; Out->m[1][3] = 0.0f ;
	Out->m[2][0] = vx.z ; Out->m[2][1] = vy.z ; Out->m[2][2] = vz.z ; Out->m[2][3] = 0.0f ;
	Out->m[3][3] = 1.0f ;

	Out->m[3][0] = - ( Eye->x * vx.x + Eye->y * vx.y + Eye->z * vx.z ) ;
	Out->m[3][1] = - ( Eye->x * vy.x + Eye->y * vy.y + Eye->z * vy.z ) ;
	Out->m[3][2] = - ( Eye->x * vz.x + Eye->y * vz.y + Eye->z * vz.z ) ;

	return 0;
}

int R_CreateLookAtMatrixD( MATRIX_D *Out, const VECTOR_D *Eye, const VECTOR_D *At, const VECTOR_D *Up )
{
	VECTOR_D va, vu, vx, vy, vz ;

	// 視点→注視点のベクトルを得る
	va = R_VectorSaD( *At, *Eye ) ;

	// 視点に垂直なベクトルを得る
	vu = *Up ;

	// 新Ｘ軸のベクトルを算出
	vx = R_VectorGaisekiD( vu, va ) ;

	// 新Ｙ軸のベクトルを算出
	vy = R_VectorGaisekiD( va, vx ) ;

	// 新Ｚ軸のベクトルをセット
	vz = va ;

	// 各ベクトルの正規化
	R_VectorNormalizeD( &vx, &vx ) ;
	R_VectorNormalizeD( &vy, &vy ) ;
	R_VectorNormalizeD( &vz, &vz ) ;

	// ビュー行列の作成
	Out->m[0][0] = vx.x ; Out->m[0][1] = vy.x ; Out->m[0][2] = vz.x ; Out->m[0][3] = 0.0 ;
	Out->m[1][0] = vx.y ; Out->m[1][1] = vy.y ; Out->m[1][2] = vz.y ; Out->m[1][3] = 0.0 ;
	Out->m[2][0] = vx.z ; Out->m[2][1] = vy.z ; Out->m[2][2] = vz.z ; Out->m[2][3] = 0.0 ;
	Out->m[3][3] = 1.0 ;

	Out->m[3][0] = - ( Eye->x * vx.x + Eye->y * vx.y + Eye->z * vx.z ) ;
	Out->m[3][1] = - ( Eye->x * vy.x + Eye->y * vy.y + Eye->z * vy.z ) ;
	Out->m[3][2] = - ( Eye->x * vz.x + Eye->y * vz.y + Eye->z * vz.z ) ;

	return 0;
}

int R_CreateLookAtMatrix2( MATRIX *Out, const VECTOR *Eye, double XZAngle, double Oira )
{
	VECTOR At, Up ;
	float Sin, Cos, x ;

	At.x = 1.0f ;
	At.y = 0.0f ;
	At.z = 0.0f ;

	Up.x = 0.0f ;
	Up.y = 1.0f ;
	Up.z = 0.0f ;

	// オイラー回転
	SinCos( (float)Oira, &Sin, &Cos ) ;

	x = At.x * Cos - At.y * Sin ;
	At.y = At.x * Sin + At.y * Cos ;
	At.x = x ;

	x = Up.x * Cos - Up.y * Sin ;
	Up.y = Up.x * Sin + Up.y * Cos ;
	Up.x = x ;

	// ＸＺ回転
	SinCos( (float)XZAngle, &Sin, &Cos ) ;

	x = At.x * Cos - At.z * Sin ;
	At.z = At.x * Sin + At.z * Cos ;
	At.x = x ;

	x = Up.x * Cos - Up.z * Sin ;
	Up.z = Up.x * Sin + Up.z * Cos ;
	Up.x = x ;

	// 平行移動
	At.x += Eye->x ;
	At.y += Eye->y ;
	At.z += Eye->z ;

	// 行列作成
	return R_CreateLookAtMatrix( Out, Eye, &At, &Up ) ; 
}

int R_CreateLookAtMatrix2D( MATRIX_D *Out, const VECTOR_D *Eye, double XZAngle, double Oira )
{
	VECTOR_D At, Up ;
	double Sin, Cos, x ;

	At.x = 1.0 ;
	At.y = 0.0 ;
	At.z = 0.0 ;

	Up.x = 0.0 ;
	Up.y = 1.0 ;
	Up.z = 0.0 ;

	// オイラー回転
	SinCosD( Oira, &Sin, &Cos ) ;

	x = At.x * Cos - At.y * Sin ;
	At.y = At.x * Sin + At.y * Cos ;
	At.x = x ;

	x = Up.x * Cos - Up.y * Sin ;
	Up.y = Up.x * Sin + Up.y * Cos ;
	Up.x = x ;

	// ＸＺ回転
	SinCosD( XZAngle, &Sin, &Cos ) ;

	x = At.x * Cos - At.z * Sin ;
	At.z = At.x * Sin + At.z * Cos ;
	At.x = x ;

	x = Up.x * Cos - Up.z * Sin ;
	Up.z = Up.x * Sin + Up.z * Cos ;
	Up.x = x ;

	// 平行移動
	At.x += Eye->x ;
	At.y += Eye->y ;
	At.z += Eye->z ;

	// 行列作成
	return R_CreateLookAtMatrixD( Out, Eye, &At, &Up ) ; 
}

int R_CreateLookAtMatrixRH( MATRIX *Out, const VECTOR *Eye, const VECTOR *At, const VECTOR *Up )
{
	VECTOR va, vu, vx, vy, vz ;

	// 視点→注視点のベクトルを得る
	va = R_VectorSa( *Eye, *At ) ;

	// 視点に垂直なベクトルを得る
	vu = *Up ;

	// 新Ｘ軸のベクトルを算出
	vx = R_VectorGaiseki( vu, va ) ;

	// 新Ｙ軸のベクトルを算出
	vy = R_VectorGaiseki( va, vx ) ;

	// 新Ｚ軸のベクトルをセット
	vz = va ;

	// 各ベクトルの正規化
	R_VectorNormalize( &vx, &vx ) ;
	R_VectorNormalize( &vy, &vy ) ;
	R_VectorNormalize( &vz, &vz ) ;

	// ビュー行列の作成
	Out->m[0][0] = vx.x ; Out->m[0][1] = vy.x ; Out->m[0][2] = vz.x ; Out->m[0][3] = 0.0f ;
	Out->m[1][0] = vx.y ; Out->m[1][1] = vy.y ; Out->m[1][2] = vz.y ; Out->m[1][3] = 0.0f ;
	Out->m[2][0] = vx.z ; Out->m[2][1] = vy.z ; Out->m[2][2] = vz.z ; Out->m[2][3] = 0.0f ;
	Out->m[3][3] = 1.0f ;

	Out->m[3][0] = - ( Eye->x * vx.x + Eye->y * vx.y + Eye->z * vx.z ) ;
	Out->m[3][1] = - ( Eye->x * vy.x + Eye->y * vy.y + Eye->z * vy.z ) ;
	Out->m[3][2] = - ( Eye->x * vz.x + Eye->y * vz.y + Eye->z * vz.z ) ;

	return 0;
}

int R_CreateLookAtMatrixRHD( MATRIX_D *Out, const VECTOR_D *Eye, const VECTOR_D *At, const VECTOR_D *Up )
{
	VECTOR_D va, vu, vx, vy, vz ;

	// 視点→注視点のベクトルを得る
	va = R_VectorSaD( *Eye, *At ) ;

	// 視点に垂直なベクトルを得る
	vu = *Up ;

	// 新Ｘ軸のベクトルを算出
	vx = R_VectorGaisekiD( vu, va ) ;

	// 新Ｙ軸のベクトルを算出
	vy = R_VectorGaisekiD( va, vx ) ;

	// 新Ｚ軸のベクトルをセット
	vz = va ;

	// 各ベクトルの正規化
	R_VectorNormalizeD( &vx, &vx ) ;
	R_VectorNormalizeD( &vy, &vy ) ;
	R_VectorNormalizeD( &vz, &vz ) ;

	// ビュー行列の作成
	Out->m[0][0] = vx.x ; Out->m[0][1] = vy.x ; Out->m[0][2] = vz.x ; Out->m[0][3] = 0.0 ;
	Out->m[1][0] = vx.y ; Out->m[1][1] = vy.y ; Out->m[1][2] = vz.y ; Out->m[1][3] = 0.0 ;
	Out->m[2][0] = vx.z ; Out->m[2][1] = vy.z ; Out->m[2][2] = vz.z ; Out->m[2][3] = 0.0 ;
	Out->m[3][3] = 1.0 ;

	Out->m[3][0] = - ( Eye->x * vx.x + Eye->y * vx.y + Eye->z * vx.z ) ;
	Out->m[3][1] = - ( Eye->x * vy.x + Eye->y * vy.y + Eye->z * vy.z ) ;
	Out->m[3][2] = - ( Eye->x * vz.x + Eye->y * vz.y + Eye->z * vz.z ) ;

	return 0;
}

int R_CreateMultiplyMatrix( MATRIX *Out, const MATRIX *In1, const MATRIX *In2 )
{
	MATRIX OM ;
	
	OM.m[0][0] = In1->m[0][0] * In2->m[0][0] + In1->m[0][1] * In2->m[1][0] + In1->m[0][2] * In2->m[2][0] + In1->m[0][3] * In2->m[3][0] ;
	OM.m[0][1] = In1->m[0][0] * In2->m[0][1] + In1->m[0][1] * In2->m[1][1] + In1->m[0][2] * In2->m[2][1] + In1->m[0][3] * In2->m[3][1] ;
	OM.m[0][2] = In1->m[0][0] * In2->m[0][2] + In1->m[0][1] * In2->m[1][2] + In1->m[0][2] * In2->m[2][2] + In1->m[0][3] * In2->m[3][2] ;
	OM.m[0][3] = In1->m[0][0] * In2->m[0][3] + In1->m[0][1] * In2->m[1][3] + In1->m[0][2] * In2->m[2][3] + In1->m[0][3] * In2->m[3][3] ;

	OM.m[1][0] = In1->m[1][0] * In2->m[0][0] + In1->m[1][1] * In2->m[1][0] + In1->m[1][2] * In2->m[2][0] + In1->m[1][3] * In2->m[3][0] ;
	OM.m[1][1] = In1->m[1][0] * In2->m[0][1] + In1->m[1][1] * In2->m[1][1] + In1->m[1][2] * In2->m[2][1] + In1->m[1][3] * In2->m[3][1] ;
	OM.m[1][2] = In1->m[1][0] * In2->m[0][2] + In1->m[1][1] * In2->m[1][2] + In1->m[1][2] * In2->m[2][2] + In1->m[1][3] * In2->m[3][2] ;
	OM.m[1][3] = In1->m[1][0] * In2->m[0][3] + In1->m[1][1] * In2->m[1][3] + In1->m[1][2] * In2->m[2][3] + In1->m[1][3] * In2->m[3][3] ;

	OM.m[2][0] = In1->m[2][0] * In2->m[0][0] + In1->m[2][1] * In2->m[1][0] + In1->m[2][2] * In2->m[2][0] + In1->m[2][3] * In2->m[3][0] ;
	OM.m[2][1] = In1->m[2][0] * In2->m[0][1] + In1->m[2][1] * In2->m[1][1] + In1->m[2][2] * In2->m[2][1] + In1->m[2][3] * In2->m[3][1] ;
	OM.m[2][2] = In1->m[2][0] * In2->m[0][2] + In1->m[2][1] * In2->m[1][2] + In1->m[2][2] * In2->m[2][2] + In1->m[2][3] * In2->m[3][2] ;
	OM.m[2][3] = In1->m[2][0] * In2->m[0][3] + In1->m[2][1] * In2->m[1][3] + In1->m[2][2] * In2->m[2][3] + In1->m[2][3] * In2->m[3][3] ;

	OM.m[3][0] = In1->m[3][0] * In2->m[0][0] + In1->m[3][1] * In2->m[1][0] + In1->m[3][2] * In2->m[2][0] + In1->m[3][3] * In2->m[3][0] ;
	OM.m[3][1] = In1->m[3][0] * In2->m[0][1] + In1->m[3][1] * In2->m[1][1] + In1->m[3][2] * In2->m[2][1] + In1->m[3][3] * In2->m[3][1] ;
	OM.m[3][2] = In1->m[3][0] * In2->m[0][2] + In1->m[3][1] * In2->m[1][2] + In1->m[3][2] * In2->m[2][2] + In1->m[3][3] * In2->m[3][2] ;
	OM.m[3][3] = In1->m[3][0] * In2->m[0][3] + In1->m[3][1] * In2->m[1][3] + In1->m[3][2] * In2->m[2][3] + In1->m[3][3] * In2->m[3][3] ;

	if( Out ) *Out = OM ;

	// 終了
	return 0 ;
}

int R_CreateMultiplyMatrixD( MATRIX_D *Out, const MATRIX_D *In1, const MATRIX_D *In2 )
{
	MATRIX_D OM ;
	
	OM.m[0][0] = In1->m[0][0] * In2->m[0][0] + In1->m[0][1] * In2->m[1][0] + In1->m[0][2] * In2->m[2][0] + In1->m[0][3] * In2->m[3][0] ;
	OM.m[0][1] = In1->m[0][0] * In2->m[0][1] + In1->m[0][1] * In2->m[1][1] + In1->m[0][2] * In2->m[2][1] + In1->m[0][3] * In2->m[3][1] ;
	OM.m[0][2] = In1->m[0][0] * In2->m[0][2] + In1->m[0][1] * In2->m[1][2] + In1->m[0][2] * In2->m[2][2] + In1->m[0][3] * In2->m[3][2] ;
	OM.m[0][3] = In1->m[0][0] * In2->m[0][3] + In1->m[0][1] * In2->m[1][3] + In1->m[0][2] * In2->m[2][3] + In1->m[0][3] * In2->m[3][3] ;

	OM.m[1][0] = In1->m[1][0] * In2->m[0][0] + In1->m[1][1] * In2->m[1][0] + In1->m[1][2] * In2->m[2][0] + In1->m[1][3] * In2->m[3][0] ;
	OM.m[1][1] = In1->m[1][0] * In2->m[0][1] + In1->m[1][1] * In2->m[1][1] + In1->m[1][2] * In2->m[2][1] + In1->m[1][3] * In2->m[3][1] ;
	OM.m[1][2] = In1->m[1][0] * In2->m[0][2] + In1->m[1][1] * In2->m[1][2] + In1->m[1][2] * In2->m[2][2] + In1->m[1][3] * In2->m[3][2] ;
	OM.m[1][3] = In1->m[1][0] * In2->m[0][3] + In1->m[1][1] * In2->m[1][3] + In1->m[1][2] * In2->m[2][3] + In1->m[1][3] * In2->m[3][3] ;

	OM.m[2][0] = In1->m[2][0] * In2->m[0][0] + In1->m[2][1] * In2->m[1][0] + In1->m[2][2] * In2->m[2][0] + In1->m[2][3] * In2->m[3][0] ;
	OM.m[2][1] = In1->m[2][0] * In2->m[0][1] + In1->m[2][1] * In2->m[1][1] + In1->m[2][2] * In2->m[2][1] + In1->m[2][3] * In2->m[3][1] ;
	OM.m[2][2] = In1->m[2][0] * In2->m[0][2] + In1->m[2][1] * In2->m[1][2] + In1->m[2][2] * In2->m[2][2] + In1->m[2][3] * In2->m[3][2] ;
	OM.m[2][3] = In1->m[2][0] * In2->m[0][3] + In1->m[2][1] * In2->m[1][3] + In1->m[2][2] * In2->m[2][3] + In1->m[2][3] * In2->m[3][3] ;

	OM.m[3][0] = In1->m[3][0] * In2->m[0][0] + In1->m[3][1] * In2->m[1][0] + In1->m[3][2] * In2->m[2][0] + In1->m[3][3] * In2->m[3][0] ;
	OM.m[3][1] = In1->m[3][0] * In2->m[0][1] + In1->m[3][1] * In2->m[1][1] + In1->m[3][2] * In2->m[2][1] + In1->m[3][3] * In2->m[3][1] ;
	OM.m[3][2] = In1->m[3][0] * In2->m[0][2] + In1->m[3][1] * In2->m[1][2] + In1->m[3][2] * In2->m[2][2] + In1->m[3][3] * In2->m[3][2] ;
	OM.m[3][3] = In1->m[3][0] * In2->m[0][3] + In1->m[3][1] * In2->m[1][3] + In1->m[3][2] * In2->m[2][3] + In1->m[3][3] * In2->m[3][3] ;

	if( Out ) *Out = OM ;

	// 終了
	return 0 ;
}

int R_CreatePerspectiveFovMatrix( MATRIX *Out, float fov, float zn, float zf, float aspect  )
{
	float Sin, Cos ;

	if( aspect < 0.0f )
	{
		if( MathScreenSizeX == 0 || MathScreenSizeY == 0 )
		{
			aspect = ( float )DEFAULT_SCREEN_SIZE_Y / ( float )DEFAULT_SCREEN_SIZE_X ;
		}
		else
		{
			aspect = ( float )MathScreenSizeY / ( float )MathScreenSizeX ;
		}
	}

	SinCos( fov / 2, &Sin, &Cos ) ;

    if( fabsf( zf - zn ) < 0.0001f ) return -1 ;
    if( fabsf( Sin )     < 0.0001f ) return -1 ;

	float w = aspect * ( Cos / Sin ) ;
	float h =   1.0f * ( Cos / Sin ) ;
    float Q = zf / ( zf - zn ) ;

    std::memset( Out, 0, sizeof(MATRIX) );
    Out->m[0][0] = w ;
    Out->m[1][1] = h ;
    Out->m[2][2] = Q ;
    Out->m[3][2] = -Q * zn ;
    Out->m[2][3] = 1.0f ;
	Out->m[3][3] = 0.0f ;

    return 0;
}

int R_CreatePerspectiveFovMatrixD( MATRIX_D *Out, double fov, double zn, double zf, double aspect  )
{
	double Sin, Cos ;

	if( aspect < 0.0 )
	{
		if( MathScreenSizeX == 0 || MathScreenSizeY == 0 )
		{
			aspect = ( float )DEFAULT_SCREEN_SIZE_Y / ( float )DEFAULT_SCREEN_SIZE_X ;
		}
		else
		{
			aspect = ( double )MathScreenSizeY / ( double )MathScreenSizeX ;
		}
	}

	SinCosD( fov / 2, &Sin, &Cos ) ;

    if( fabs( zf - zn ) < 0.0001 ) return -1 ;
    if( fabs( Sin )     < 0.0001 ) return -1 ;

	double w = aspect * ( Cos / Sin ) ;
	double h =    1.0 * ( Cos / Sin ) ;
    double Q = zf / ( zf - zn ) ;

    std::memset( Out, 0, sizeof( MATRIX_D ) );
    Out->m[0][0] = w ;
    Out->m[1][1] = h ;
    Out->m[2][2] = Q ;
    Out->m[3][2] = -Q * zn ;
    Out->m[2][3] = 1.0 ;
	Out->m[3][3] = 0.0 ;

    return 0;
}

int R_CreatePerspectiveFovMatrixRH( MATRIX *Out, float fov, float zn, float zf, float aspect )
{
	float Sin, Cos ;

	if( aspect < 0.0f )
	{
		if( MathScreenSizeX == 0 || MathScreenSizeY == 0 )
		{
			aspect = ( float )DEFAULT_SCREEN_SIZE_Y / ( float )DEFAULT_SCREEN_SIZE_X ;
		}
		else
		{
			aspect = ( float )MathScreenSizeY / ( float )MathScreenSizeX ;
		}
	}

	SinCos( fov / 2, &Sin, &Cos ) ;

    if( fabsf(zn-zf) < 0.0001f ) return -1 ;
    if( fabsf( Sin ) < 0.0001f ) return -1;

	float w = aspect * ( Cos / Sin ) ;
	float h =   1.0f * ( Cos / Sin ) ;
    float Q = zf / ( zn - zf ) ;

    std::memset( Out, 0, sizeof(MATRIX) );
    Out->m[0][0] = w;
    Out->m[1][1] = h;
    Out->m[2][2] = Q;
    Out->m[3][2] = Q*zn;
    Out->m[2][3] = -1.0f;
	Out->m[3][3] = 0.0f ;

    return 0;
}

int R_CreatePerspectiveFovMatrixRHD( MATRIX_D *Out, double fov, double zn, double zf, double aspect )
{
	double Sin, Cos ;

	if( aspect < 0.0 )
	{
		if( MathScreenSizeX == 0 || MathScreenSizeY == 0 )
		{
			aspect = ( float )DEFAULT_SCREEN_SIZE_Y / ( float )DEFAULT_SCREEN_SIZE_X ;
		}
		else
		{
			aspect = ( double )MathScreenSizeY / ( double )MathScreenSizeX ;
		}
	}

	SinCosD( fov / 2, &Sin, &Cos ) ;

    if( fabs(zn-zf) < 0.0001 ) return -1 ;
    if( fabs( Sin ) < 0.0001 ) return -1;

	double w = aspect * ( Cos / Sin ) ;
	double h =    1.0 * ( Cos / Sin ) ;
    double Q = zf / ( zn - zf ) ;

    std::memset( Out, 0, sizeof(MATRIX_D) ) ;
    Out->m[0][0] = w ;
    Out->m[1][1] = h ;
    Out->m[2][2] = Q ;
    Out->m[3][2] = Q*zn ;
    Out->m[2][3] = -1.0 ;
	Out->m[3][3] = 0.0 ;

    return 0;
}

int R_CreateOrthoMatrix( MATRIX *Out, float size, float zn, float zf, float aspect )
{
	float w, h ;

	if( aspect < 0.0f )
	{
		if( MathScreenSizeX == 0 || MathScreenSizeY == 0 )
		{
			aspect = ( float )DEFAULT_SCREEN_SIZE_Y / ( float )DEFAULT_SCREEN_SIZE_X ;
		}
		else
		{
			aspect = ( float )MathScreenSizeY / ( float )MathScreenSizeX ;
		}
	}

    if( fabsf( zn - zf ) < 0.0001f ) return -1 ;

	w = size / aspect ;
	h = size ;

    std::memset( Out, 0, sizeof( MATRIX ) ) ;
    Out->m[ 0 ][ 0 ] = 2.0f / w ;
    Out->m[ 1 ][ 1 ] = 2.0f / h ;
    Out->m[ 2 ][ 2 ] = 1.0f / ( zf - zn ) ;
    Out->m[ 3 ][ 2 ] = zn   / ( zn - zf ) ;
	Out->m[ 3 ][ 3 ] = 1.0f ;

    return 0;
}

int R_CreateOrthoMatrixD( MATRIX_D *Out, double size, double zn, double zf, double aspect )
{
	double w, h ;

	if( aspect < 0.0 )
	{
		if( MathScreenSizeX == 0 || MathScreenSizeY == 0 )
		{
			aspect = ( float )DEFAULT_SCREEN_SIZE_Y / ( float )DEFAULT_SCREEN_SIZE_X ;
		}
		else
		{
			aspect = ( double )MathScreenSizeY / ( double )MathScreenSizeX ;
		}
	}

    if( fabs( zn - zf ) < 0.0001 ) return -1 ;

	w = size / aspect ;
	h = size ;

    std::memset( Out, 0, sizeof( MATRIX_D ) ) ;
    Out->m[ 0 ][ 0 ] = 2.0 / w ;
    Out->m[ 1 ][ 1 ] = 2.0 / h ;
    Out->m[ 2 ][ 2 ] = 1.0 / ( zf - zn ) ;
    Out->m[ 3 ][ 2 ] = zn  / ( zn - zf ) ;
	Out->m[ 3 ][ 3 ] = 1.0 ;

    return 0;
}

int R_CreateOrthoMatrixRH( MATRIX *Out, float size, float zn, float zf, float aspect )
{
	float w, h ;

	if( aspect < 0.0f )
	{
		if( MathScreenSizeX == 0 || MathScreenSizeY == 0 )
		{
			aspect = ( float )DEFAULT_SCREEN_SIZE_Y / ( float )DEFAULT_SCREEN_SIZE_X ;
		}
		else
		{
			aspect = ( float )MathScreenSizeY / ( float )MathScreenSizeX ;
		}
	}

    if( fabsf( zn - zf ) < 0.0001f ) return -1 ;

	w = size / aspect ;
	h = size ;

    std::memset( Out, 0, sizeof( MATRIX ) ) ;
    Out->m[ 0 ][ 0 ] = 2.0f / w ;
    Out->m[ 1 ][ 1 ] = 2.0f / h ;
    Out->m[ 2 ][ 2 ] = 1.0f / ( zn - zf ) ;
    Out->m[ 3 ][ 2 ] = zn   / ( zn - zf ) ;
	Out->m[ 3 ][ 3 ] = 1.0f ;

    return 0;
}

int R_CreateOrthoMatrixRHD( MATRIX_D *Out, double size, double zn, double zf, double aspect )
{
	double w, h ;

	if( aspect < 0.0 )
	{
		if( MathScreenSizeX == 0 || MathScreenSizeY == 0 )
		{
			aspect = ( float )DEFAULT_SCREEN_SIZE_Y / ( float )DEFAULT_SCREEN_SIZE_X ;
		}
		else
		{
			aspect = ( double )MathScreenSizeY / ( double )MathScreenSizeX ;
		}
	}

    if( fabs( zn - zf ) < 0.0001 ) return -1 ;

	w = size / aspect ;
	h = size ;

    std::memset( Out, 0, sizeof( MATRIX_D ) ) ;
    Out->m[ 0 ][ 0 ] = 2.0 / w ;
    Out->m[ 1 ][ 1 ] = 2.0 / h ;
    Out->m[ 2 ][ 2 ] = 1.0 / ( zn - zf ) ;
    Out->m[ 3 ][ 2 ] = zn   / ( zn - zf ) ;
	Out->m[ 3 ][ 3 ] = 1.0 ;

    return 0;
}

int R_CreateScalingMatrix( MATRIX *Out, float sx, float sy, float sz )
{
	std::memset( Out, 0, sizeof( MATRIX ) ) ;

	Out->m[0][0] = sx ;
	Out->m[1][1] = sy ;
	Out->m[2][2] = sz ;
	Out->m[3][3] = 1.0f ;

	// 終了
	return 0 ;
}

int R_CreateScalingMatrixD( MATRIX_D *Out, double sx, double sy, double sz )
{
	std::memset( Out, 0, sizeof( MATRIX_D ) ) ;

	Out->m[0][0] = sx ;
	Out->m[1][1] = sy ;
	Out->m[2][2] = sz ;
	Out->m[3][3] = 1.0 ;

	// 終了
	return 0 ;
}

int R_CreateRotationXMatrix( MATRIX *Out, float Angle )
{
	float Sin, Cos ;

	SinCos( Angle, &Sin, &Cos ) ;

	std::memset( Out, 0, sizeof( MATRIX ) ) ;
	Out->m[0][0] = 1.0f ;
	Out->m[1][1] = Cos ;
	Out->m[1][2] = Sin ;
	Out->m[2][1] = -Sin ;
	Out->m[2][2] = Cos ;
	Out->m[3][3] = 1.0f ;

	return 0 ;
}

int R_CreateRotationXMatrixD( MATRIX_D *Out, double Angle )
{
	double Sin, Cos ;

	SinCosD( Angle, &Sin, &Cos ) ;

	std::memset( Out, 0, sizeof( MATRIX_D ) ) ;
	Out->m[0][0] =  1.0 ;
	Out->m[1][1] =  Cos ;
	Out->m[1][2] =  Sin ;
	Out->m[2][1] = -Sin ;
	Out->m[2][2] =  Cos ;
	Out->m[3][3] =  1.0 ;

	return 0 ;
}

int R_CreateRotationYMatrix( MATRIX *Out, float Angle )
{
	float Sin, Cos ;

	SinCos( Angle, &Sin, &Cos ) ;

	std::memset( Out, 0, sizeof( MATRIX ) ) ;
	Out->m[0][0] = Cos ;
	Out->m[0][2] = -Sin ;
	Out->m[2][0] = Sin ;
	Out->m[2][2] = Cos ;
	Out->m[1][1] = 1.0f ;
	Out->m[3][3] = 1.0f ;

	return 0 ;
}

int R_CreateRotationYMatrixD( MATRIX_D *Out, double Angle )
{
	double Sin, Cos ;

	SinCosD( Angle, &Sin, &Cos ) ;

	std::memset( Out, 0, sizeof( MATRIX_D ) ) ;
	Out->m[0][0] =  Cos ;
	Out->m[0][2] = -Sin ;
	Out->m[2][0] =  Sin ;
	Out->m[2][2] =  Cos ;
	Out->m[1][1] =  1.0 ;
	Out->m[3][3] =  1.0 ;

	return 0 ;
}

int R_CreateRotationZMatrix( MATRIX *Out, float Angle )
{
	float Sin, Cos ;

	SinCos( Angle, &Sin, &Cos ) ;

	std::memset( Out, 0, sizeof( MATRIX ) ) ;
	Out->m[0][0] = Cos ;
	Out->m[0][1] = Sin ;
	Out->m[1][0] = -Sin ;
	Out->m[1][1] = Cos ;
	Out->m[2][2] = 1.0f ;
	Out->m[3][3] = 1.0f ;

	return 0 ;
}

int R_CreateRotationZMatrixD( MATRIX_D *Out, double Angle )
{
	double Sin, Cos ;

	SinCosD( Angle, &Sin, &Cos ) ;

	std::memset( Out, 0, sizeof( MATRIX_D ) ) ;
	Out->m[0][0] =  Cos ;
	Out->m[0][1] =  Sin ;
	Out->m[1][0] = -Sin ;
	Out->m[1][1] =  Cos ;
	Out->m[2][2] =  1.0 ;
	Out->m[3][3] =  1.0 ;

	return 0 ;
}

int R_CreateTranslationMatrix( MATRIX *Out, float x, float y, float z )
{
	std::memset( Out, 0, sizeof( MATRIX ) ) ;
	Out->m[3][0] = x ;
	Out->m[3][1] = y ;
	Out->m[3][2] = z ;
	Out->m[3][3] = 1.0f ;
	Out->m[0][0] = 1.0f ;
	Out->m[1][1] = 1.0f ;
	Out->m[2][2] = 1.0f ;

	return 0 ;
}

int R_CreateTranslationMatrixD( MATRIX_D *Out, double x, double y, double z )
{
	std::memset( Out, 0, sizeof( MATRIX_D ) ) ;
	Out->m[3][0] = x ;
	Out->m[3][1] = y ;
	Out->m[3][2] = z ;
	Out->m[3][3] = 1.0 ;
	Out->m[0][0] = 1.0 ;
	Out->m[1][1] = 1.0 ;
	Out->m[2][2] = 1.0 ;

	return 0 ;
}

int R_CreateTransposeMatrix( MATRIX *Out, const MATRIX *In )
{
	MATRIX I1 = *In ;
	Out->m[0][0] = I1.m[0][0] ;
	Out->m[0][1] = I1.m[1][0] ;
	Out->m[0][2] = I1.m[2][0] ;
	Out->m[0][3] = I1.m[3][0] ;

	Out->m[1][0] = I1.m[0][1] ;
	Out->m[1][1] = I1.m[1][1] ;
	Out->m[1][2] = I1.m[2][1] ;
	Out->m[1][3] = I1.m[3][1] ;

	Out->m[2][0] = I1.m[0][2] ;
	Out->m[2][1] = I1.m[1][2] ;
	Out->m[2][2] = I1.m[2][2] ;
	Out->m[2][3] = I1.m[3][2] ;

	Out->m[3][0] = I1.m[0][3] ;
	Out->m[3][1] = I1.m[1][3] ;
	Out->m[3][2] = I1.m[2][3] ;
	Out->m[3][3] = I1.m[3][3] ;

	return 0 ;
}

int R_CreateTransposeMatrixD( MATRIX_D *Out, const MATRIX_D *In )
{
	MATRIX_D I1 = *In ;
	Out->m[0][0] = I1.m[0][0] ;
	Out->m[0][1] = I1.m[1][0] ;
	Out->m[0][2] = I1.m[2][0] ;
	Out->m[0][3] = I1.m[3][0] ;

	Out->m[1][0] = I1.m[0][1] ;
	Out->m[1][1] = I1.m[1][1] ;
	Out->m[1][2] = I1.m[2][1] ;
	Out->m[1][3] = I1.m[3][1] ;

	Out->m[2][0] = I1.m[0][2] ;
	Out->m[2][1] = I1.m[1][2] ;
	Out->m[2][2] = I1.m[2][2] ;
	Out->m[2][3] = I1.m[3][2] ;

	Out->m[3][0] = I1.m[0][3] ;
	Out->m[3][1] = I1.m[1][3] ;
	Out->m[3][2] = I1.m[2][3] ;
	Out->m[3][3] = I1.m[3][3] ;

	return 0 ;
}

int R_CreateInverseMatrixD( MATRIX_D *Out, const MATRIX_D *In )
{
	MATRIX_D InT ;
	double detA ;

	InT = *In ;
	detA = 
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] +
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] +
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] +
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] +
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] +
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] +
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] +
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] +
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ] +
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] +
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] +
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ] -

	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] -
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] -
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] -
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] -
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] -
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] -
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] -
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] -
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ] -
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] -
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] -
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ] ;

	if( detA < 0.0000001 && detA > - 0.0000001 )
	{
		return -1 ;
	}

	Out->m[ 0 ][ 0 ] =
	(
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 0 ][ 1 ] =
	(	
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ]
	) / detA ;

	Out->m[ 0 ][ 2 ] =
	(	
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 0 ][ 3 ] =
	(	
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ]
	) / detA ;

	Out->m[ 1 ][ 0 ] =
	(	
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ]
	) / detA ;

	Out->m[ 1 ][ 1 ] = 
	(	
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ]
	) / detA ;

	Out->m[ 1 ][ 2 ] = 
	(	
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 2 ]
	) / detA ;

	Out->m[ 1 ][ 3 ] = 
	(	
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ]
	) / detA ;

	Out->m[ 2 ][ 0 ] = 
	(
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] +
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ]
	) / detA ;

	Out->m[ 2 ][ 1 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 2 ][ 2 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 0 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 0 ]
	) / detA ;

	Out->m[ 2 ][ 3 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ]
	) / detA ;

	Out->m[ 3 ][ 0 ] = 
	(
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 3 ][ 1 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ]
	) / detA ;

	Out->m[ 3 ][ 2 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 3 ][ 3 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ]
	) / detA ;

	return 0 ;
}

int R_CreateViewportMatrix( MATRIX *Out, float CenterX, float CenterY, float Width, float Height )
{
	std::memset( Out, 0, sizeof( MATRIX ) ) ;
	Out->m[0][0] = Width / 2.0F ;
	Out->m[1][1] = -Height / 2.0F ;
	Out->m[2][2] = 1.0F ;
	Out->m[3][3] = 1.0F ;
	Out->m[3][0] = CenterX ;
	Out->m[3][1] = CenterY ;
	Out->m[3][2] = 0.0F ;


	return 0 ;
}

int R_CreateViewportMatrixD( MATRIX_D *Out, double CenterX, double CenterY, double Width, double Height )
{
	std::memset( Out, 0, sizeof( MATRIX_D ) ) ;
	Out->m[0][0] = Width / 2.0 ;
	Out->m[1][1] = -Height / 2.0 ;
	Out->m[2][2] = 1.0 ;
	Out->m[3][3] = 1.0 ;
	Out->m[3][0] = CenterX ;
	Out->m[3][1] = CenterY ;
	Out->m[3][2] = 0.0 ;

	return 0 ;
}

int R_CreateRotationXYZMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
{
	float SinX, CosX, SinY, CosY, SinZ, CosZ ;
	float SinXSinY, SinYCosX ;

	SinCos( XRot, &SinX, &CosX ) ;
	SinCos( YRot, &SinY, &CosY ) ;
	SinCos( ZRot, &SinZ, &CosZ ) ;

	SinXSinY = SinX * SinY ;
	SinYCosX = SinY * CosX ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ ;
	Out->m[ 0 ][ 1 ] = CosY * SinZ ;
	Out->m[ 0 ][ 2 ] = -SinY ;
	Out->m[ 0 ][ 3 ] = 0.0f ;
	Out->m[ 1 ][ 0 ] = SinXSinY * CosZ - CosX * SinZ ;
	Out->m[ 1 ][ 1 ] = SinXSinY * SinZ + CosX * CosZ ;
	Out->m[ 1 ][ 2 ] = SinX * CosY ;
	Out->m[ 1 ][ 3 ] = 0.0f ;
	Out->m[ 2 ][ 0 ] = SinYCosX * CosZ + SinX * SinZ ;
	Out->m[ 2 ][ 1 ] = SinYCosX * SinZ - SinX * CosZ ;
	Out->m[ 2 ][ 2 ] = CosX * CosY ;
	Out->m[ 2 ][ 3 ] = 0.0f ;
	Out->m[ 3 ][ 0 ] = 0.0f ;
	Out->m[ 3 ][ 1 ] = 0.0f ;
	Out->m[ 3 ][ 2 ] = 0.0f ;
	Out->m[ 3 ][ 3 ] = 1.0f ;

	return 0 ;
}

int R_CreateRotationXYZMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
{
	double SinX, CosX, SinY, CosY, SinZ, CosZ ;
	double SinXSinY, SinYCosX ;

	SinCosD( XRot, &SinX, &CosX ) ;
	SinCosD( YRot, &SinY, &CosY ) ;
	SinCosD( ZRot, &SinZ, &CosZ ) ;

	SinXSinY = SinX * SinY ;
	SinYCosX = SinY * CosX ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ ;
	Out->m[ 0 ][ 1 ] = CosY * SinZ ;
	Out->m[ 0 ][ 2 ] = -SinY ;
	Out->m[ 0 ][ 3 ] = 0.0 ;
	Out->m[ 1 ][ 0 ] = SinXSinY * CosZ - CosX * SinZ ;
	Out->m[ 1 ][ 1 ] = SinXSinY * SinZ + CosX * CosZ ;
	Out->m[ 1 ][ 2 ] = SinX * CosY ;
	Out->m[ 1 ][ 3 ] = 0.0 ;
	Out->m[ 2 ][ 0 ] = SinYCosX * CosZ + SinX * SinZ ;
	Out->m[ 2 ][ 1 ] = SinYCosX * SinZ - SinX * CosZ ;
	Out->m[ 2 ][ 2 ] = CosX * CosY ;
	Out->m[ 2 ][ 3 ] = 0.0 ;
	Out->m[ 3 ][ 0 ] = 0.0 ;
	Out->m[ 3 ][ 1 ] = 0.0 ;
	Out->m[ 3 ][ 2 ] = 0.0 ;
	Out->m[ 3 ][ 3 ] = 1.0 ;

	return 0 ;
}

int R_CreateRotationXZYMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
{
	float SinX, CosX, SinY, CosY, SinZ, CosZ ;
	float CosXSinZ, SinXSinZ ;

	SinCos( XRot, &SinX, &CosX ) ;
	SinCos( YRot, &SinY, &CosY ) ;
	SinCos( ZRot, &SinZ, &CosZ ) ;

	CosXSinZ = CosX * SinZ ;
	SinXSinZ = SinX * SinZ ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ ;
	Out->m[ 0 ][ 1 ] = SinZ ;
	Out->m[ 0 ][ 2 ] = CosZ * -SinY ;
	Out->m[ 0 ][ 3 ] = 0.0f ;
	Out->m[ 1 ][ 0 ] = CosXSinZ * -CosY + SinX * SinY ;
	Out->m[ 1 ][ 1 ] = CosX * CosZ ;
	Out->m[ 1 ][ 2 ] = CosXSinZ *  SinY + SinX * CosY ;
	Out->m[ 1 ][ 3 ] = 0.0f ;
	Out->m[ 2 ][ 0 ] = SinXSinZ *  CosY + CosX * SinY ;
	Out->m[ 2 ][ 1 ] = -SinX * CosZ ;
	Out->m[ 2 ][ 2 ] = SinXSinZ * -SinY + CosX * CosY ;
	Out->m[ 2 ][ 3 ] = 0.0f ;
	Out->m[ 3 ][ 0 ] = 0.0f ;
	Out->m[ 3 ][ 1 ] = 0.0f ;
	Out->m[ 3 ][ 2 ] = 0.0f ;
	Out->m[ 3 ][ 3 ] = 1.0f ;

	return 0 ;
}

int R_CreateRotationXZYMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
{
	double SinX, CosX, SinY, CosY, SinZ, CosZ ;
	double CosXSinZ, SinXSinZ ;

	SinCosD( XRot, &SinX, &CosX ) ;
	SinCosD( YRot, &SinY, &CosY ) ;
	SinCosD( ZRot, &SinZ, &CosZ ) ;

	CosXSinZ = CosX * SinZ ;
	SinXSinZ = SinX * SinZ ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ ;
	Out->m[ 0 ][ 1 ] = SinZ ;
	Out->m[ 0 ][ 2 ] = CosZ * -SinY ;
	Out->m[ 0 ][ 3 ] = 0.0 ;
	Out->m[ 1 ][ 0 ] = CosXSinZ * -CosY + SinX * SinY ;
	Out->m[ 1 ][ 1 ] = CosX * CosZ ;
	Out->m[ 1 ][ 2 ] = CosXSinZ *  SinY + SinX * CosY ;
	Out->m[ 1 ][ 3 ] = 0.0 ;
	Out->m[ 2 ][ 0 ] = SinXSinZ *  CosY + CosX * SinY ;
	Out->m[ 2 ][ 1 ] = -SinX * CosZ ;
	Out->m[ 2 ][ 2 ] = SinXSinZ * -SinY + CosX * CosY ;
	Out->m[ 2 ][ 3 ] = 0.0 ;
	Out->m[ 3 ][ 0 ] = 0.0 ;
	Out->m[ 3 ][ 1 ] = 0.0 ;
	Out->m[ 3 ][ 2 ] = 0.0 ;
	Out->m[ 3 ][ 3 ] = 1.0 ;

	return 0 ;
}

int R_CreateRotationYXZMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
{
	float SinX, CosX, SinY, CosY, SinZ, CosZ ;
	float SinXSinY, CosYSinX ;

	SinCos( XRot, &SinX, &CosX ) ;
	SinCos( YRot, &SinY, &CosY ) ;
	SinCos( ZRot, &SinZ, &CosZ ) ;

	SinXSinY = SinX * SinY ;
	CosYSinX = CosY * SinX ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ - SinXSinY * SinZ ;
	Out->m[ 0 ][ 1 ] = CosY * SinZ + SinXSinY * CosZ ;
	Out->m[ 0 ][ 2 ] = -SinY * CosX ;
	Out->m[ 0 ][ 3 ] = 0.0f ;
	Out->m[ 1 ][ 0 ] = CosX * -SinZ ;
	Out->m[ 1 ][ 1 ] = CosX * CosZ ;
	Out->m[ 1 ][ 2 ] = SinX ;
	Out->m[ 1 ][ 3 ] = 0.0f ;
	Out->m[ 2 ][ 0 ] = SinY * CosZ + CosYSinX * SinZ ;
	Out->m[ 2 ][ 1 ] = SinY * SinZ - CosYSinX * CosZ ;
	Out->m[ 2 ][ 2 ] = CosY * CosX ;
	Out->m[ 2 ][ 3 ] = 0.0f ;
	Out->m[ 3 ][ 0 ] = 0.0f ;
	Out->m[ 3 ][ 1 ] = 0.0f ;
	Out->m[ 3 ][ 2 ] = 0.0f ;
	Out->m[ 3 ][ 3 ] = 1.0f ;

	return 0 ;
}

int R_CreateRotationYXZMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
{
	double SinX, CosX, SinY, CosY, SinZ, CosZ ;
	double SinXSinY, CosYSinX ;

	SinCosD( XRot, &SinX, &CosX ) ;
	SinCosD( YRot, &SinY, &CosY ) ;
	SinCosD( ZRot, &SinZ, &CosZ ) ;

	SinXSinY = SinX * SinY ;
	CosYSinX = CosY * SinX ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ - SinXSinY * SinZ ;
	Out->m[ 0 ][ 1 ] = CosY * SinZ + SinXSinY * CosZ ;
	Out->m[ 0 ][ 2 ] = -SinY * CosX ;
	Out->m[ 0 ][ 3 ] = 0.0 ;
	Out->m[ 1 ][ 0 ] = CosX * -SinZ ;
	Out->m[ 1 ][ 1 ] = CosX * CosZ ;
	Out->m[ 1 ][ 2 ] = SinX ;
	Out->m[ 1 ][ 3 ] = 0.0 ;
	Out->m[ 2 ][ 0 ] = SinY * CosZ + CosYSinX * SinZ ;
	Out->m[ 2 ][ 1 ] = SinY * SinZ - CosYSinX * CosZ ;
	Out->m[ 2 ][ 2 ] = CosY * CosX ;
	Out->m[ 2 ][ 3 ] = 0.0 ;
	Out->m[ 3 ][ 0 ] = 0.0 ;
	Out->m[ 3 ][ 1 ] = 0.0 ;
	Out->m[ 3 ][ 2 ] = 0.0 ;
	Out->m[ 3 ][ 3 ] = 1.0 ;

	return 0 ;
}

int R_CreateRotationYZXMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
{
	float SinX, CosX, SinY, CosY, SinZ, CosZ ;
	float CosYSinZ, SinYSinZ ;

	SinCos( XRot, &SinX, &CosX ) ;
	SinCos( YRot, &SinY, &CosY ) ;
	SinCos( ZRot, &SinZ, &CosZ ) ;

	CosYSinZ = CosY * SinZ ;
	SinYSinZ = SinY * SinZ ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ ;
	Out->m[ 0 ][ 1 ] = CosYSinZ * CosX + SinY * SinX ;
	Out->m[ 0 ][ 2 ] = CosYSinZ * SinX - SinY * CosX ;
	Out->m[ 0 ][ 3 ] = 0.0f ;
	Out->m[ 1 ][ 0 ] = -SinZ ;
	Out->m[ 1 ][ 1 ] = CosZ * CosX ;
	Out->m[ 1 ][ 2 ] = CosZ * SinX ;
	Out->m[ 1 ][ 3 ] = 0.0f ;
	Out->m[ 2 ][ 0 ] = SinY * CosZ ;
	Out->m[ 2 ][ 1 ] = SinYSinZ * CosX - CosY * SinX ;
	Out->m[ 2 ][ 2 ] = SinYSinZ * SinX + CosY * CosX ;
	Out->m[ 2 ][ 3 ] = 0.0f ;
	Out->m[ 3 ][ 0 ] = 0.0f ;
	Out->m[ 3 ][ 1 ] = 0.0f ;
	Out->m[ 3 ][ 2 ] = 0.0f ;
	Out->m[ 3 ][ 3 ] = 1.0f ;

	return 0 ;
}

int R_CreateRotationYZXMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
{
	double SinX, CosX, SinY, CosY, SinZ, CosZ ;
	double CosYSinZ, SinYSinZ ;

	SinCosD( XRot, &SinX, &CosX ) ;
	SinCosD( YRot, &SinY, &CosY ) ;
	SinCosD( ZRot, &SinZ, &CosZ ) ;

	CosYSinZ = CosY * SinZ ;
	SinYSinZ = SinY * SinZ ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ ;
	Out->m[ 0 ][ 1 ] = CosYSinZ * CosX + SinY * SinX ;
	Out->m[ 0 ][ 2 ] = CosYSinZ * SinX - SinY * CosX ;
	Out->m[ 0 ][ 3 ] = 0.0 ;
	Out->m[ 1 ][ 0 ] = -SinZ ;
	Out->m[ 1 ][ 1 ] = CosZ * CosX ;
	Out->m[ 1 ][ 2 ] = CosZ * SinX ;
	Out->m[ 1 ][ 3 ] = 0.0 ;
	Out->m[ 2 ][ 0 ] = SinY * CosZ ;
	Out->m[ 2 ][ 1 ] = SinYSinZ * CosX - CosY * SinX ;
	Out->m[ 2 ][ 2 ] = SinYSinZ * SinX + CosY * CosX ;
	Out->m[ 2 ][ 3 ] = 0.0 ;
	Out->m[ 3 ][ 0 ] = 0.0 ;
	Out->m[ 3 ][ 1 ] = 0.0 ;
	Out->m[ 3 ][ 2 ] = 0.0 ;
	Out->m[ 3 ][ 3 ] = 1.0 ;

	return 0 ;
}

int R_CreateRotationZXYMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
{
	float SinX, CosX, SinY, CosY, SinZ, CosZ ;
	float SinXSinZ, SinXCosZ ;

	SinCos( XRot, &SinX, &CosX ) ;
	SinCos( YRot, &SinY, &CosY ) ;
	SinCos( ZRot, &SinZ, &CosZ ) ;

	SinXSinZ = SinX * SinZ ;
	SinXCosZ = SinX * CosZ ;

	Out->m[ 0 ][ 0 ] = CosY *  CosZ + SinXSinZ * SinY ;
	Out->m[ 0 ][ 1 ] = CosX * SinZ ;
	Out->m[ 0 ][ 2 ] = CosZ * -SinY + SinXSinZ * CosY ;
	Out->m[ 0 ][ 3 ] = 0.0f ;
	Out->m[ 1 ][ 0 ] = CosY * -SinZ + SinXCosZ * SinY ;
	Out->m[ 1 ][ 1 ] = CosX * CosZ ;
	Out->m[ 1 ][ 2 ] = SinZ *  SinY + SinXCosZ * CosY ;
	Out->m[ 1 ][ 3 ] = 0.0f ;
	Out->m[ 2 ][ 0 ] = CosX * SinY ;
	Out->m[ 2 ][ 1 ] = -SinX ;
	Out->m[ 2 ][ 2 ] = CosX * CosY ;
	Out->m[ 2 ][ 3 ] = 0.0f ;
	Out->m[ 3 ][ 0 ] = 0.0f ;
	Out->m[ 3 ][ 1 ] = 0.0f ;
	Out->m[ 3 ][ 2 ] = 0.0f ;
	Out->m[ 3 ][ 3 ] = 1.0f ;

	return 0 ;
}

int R_CreateRotationZXYMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
{
	double SinX, CosX, SinY, CosY, SinZ, CosZ ;
	double SinXSinZ, SinXCosZ ;

	SinCosD( XRot, &SinX, &CosX ) ;
	SinCosD( YRot, &SinY, &CosY ) ;
	SinCosD( ZRot, &SinZ, &CosZ ) ;

	SinXSinZ = SinX * SinZ ;
	SinXCosZ = SinX * CosZ ;

	Out->m[ 0 ][ 0 ] = CosY *  CosZ + SinXSinZ * SinY ;
	Out->m[ 0 ][ 1 ] = CosX * SinZ ;
	Out->m[ 0 ][ 2 ] = CosZ * -SinY + SinXSinZ * CosY ;
	Out->m[ 0 ][ 3 ] = 0.0 ;
	Out->m[ 1 ][ 0 ] = CosY * -SinZ + SinXCosZ * SinY ;
	Out->m[ 1 ][ 1 ] = CosX * CosZ ;
	Out->m[ 1 ][ 2 ] = SinZ *  SinY + SinXCosZ * CosY ;
	Out->m[ 1 ][ 3 ] = 0.0 ;
	Out->m[ 2 ][ 0 ] = CosX * SinY ;
	Out->m[ 2 ][ 1 ] = -SinX ;
	Out->m[ 2 ][ 2 ] = CosX * CosY ;
	Out->m[ 2 ][ 3 ] = 0.0 ;
	Out->m[ 3 ][ 0 ] = 0.0 ;
	Out->m[ 3 ][ 1 ] = 0.0 ;
	Out->m[ 3 ][ 2 ] = 0.0 ;
	Out->m[ 3 ][ 3 ] = 1.0 ;

	return 0 ;
}

int R_CreateRotationZYXMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
{
	float SinX, CosX, SinY, CosY, SinZ, CosZ ;
	float CosZSinY, SinZSinY ;

	SinCos( XRot, &SinX, &CosX ) ;
	SinCos( YRot, &SinY, &CosY ) ;
	SinCos( ZRot, &SinZ, &CosZ ) ;

	CosZSinY = CosZ * SinY ;
	SinZSinY = SinZ * SinY ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ ;
	Out->m[ 0 ][ 1 ] = SinZ * CosX + CosZSinY * SinX ;
	Out->m[ 0 ][ 2 ] = SinZ * SinX - CosZSinY * CosX ;
	Out->m[ 0 ][ 3 ] = 0.0f ;
	Out->m[ 1 ][ 0 ] = -SinZ * CosY ;
	Out->m[ 1 ][ 1 ] = CosZ * CosX - SinZSinY * SinX ;
	Out->m[ 1 ][ 2 ] = CosZ * SinX + SinZSinY * CosX ;
	Out->m[ 1 ][ 3 ] = 0.0f ;
	Out->m[ 2 ][ 0 ] = SinY ;
	Out->m[ 2 ][ 1 ] = CosY * -SinX ;
	Out->m[ 2 ][ 2 ] = CosY *  CosX ;
	Out->m[ 2 ][ 3 ] = 0.0f ;
	Out->m[ 3 ][ 0 ] = 0.0f ;
	Out->m[ 3 ][ 1 ] = 0.0f ;
	Out->m[ 3 ][ 2 ] = 0.0f ;
	Out->m[ 3 ][ 3 ] = 1.0f ;

	return 0 ;
}

int R_CreateRotationZYXMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
{
	double SinX, CosX, SinY, CosY, SinZ, CosZ ;
	double CosZSinY, SinZSinY ;

	SinCosD( XRot, &SinX, &CosX ) ;
	SinCosD( YRot, &SinY, &CosY ) ;
	SinCosD( ZRot, &SinZ, &CosZ ) ;

	CosZSinY = CosZ * SinY ;
	SinZSinY = SinZ * SinY ;

	Out->m[ 0 ][ 0 ] = CosY * CosZ ;
	Out->m[ 0 ][ 1 ] = SinZ * CosX + CosZSinY * SinX ;
	Out->m[ 0 ][ 2 ] = SinZ * SinX - CosZSinY * CosX ;
	Out->m[ 0 ][ 3 ] = 0.0 ;
	Out->m[ 1 ][ 0 ] = -SinZ * CosY ;
	Out->m[ 1 ][ 1 ] = CosZ * CosX - SinZSinY * SinX ;
	Out->m[ 1 ][ 2 ] = CosZ * SinX + SinZSinY * CosX ;
	Out->m[ 1 ][ 3 ] = 0.0 ;
	Out->m[ 2 ][ 0 ] = SinY ;
	Out->m[ 2 ][ 1 ] = CosY * -SinX ;
	Out->m[ 2 ][ 2 ] = CosY *  CosX ;
	Out->m[ 2 ][ 3 ] = 0.0 ;
	Out->m[ 3 ][ 0 ] = 0.0 ;
	Out->m[ 3 ][ 1 ] = 0.0 ;
	Out->m[ 3 ][ 2 ] = 0.0 ;
	Out->m[ 3 ][ 3 ] = 1.0 ;

	return 0 ;
}

int R_GetMatrixXYZRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
{
	float XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 0 ][ 2 ] >  0.99999f && In->m[ 0 ][ 2 ] <  1.000001f ) ||
		( In->m[ 0 ][ 2 ] < -0.99999f && In->m[ 0 ][ 2 ] > -1.000001f ) )
	{
		XRot = 0.0f ;
		YRot = -In->m[ 0 ][ 2 ] > 0.5f ? ( float )DX_PI / 2.0f : -( float )DX_PI / 2.0f ;
		ZRot = Atan2F( -In->m[ 1 ][ 0 ], In->m[ 1 ][ 1 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		XRot = Atan2F( In->m[ 1 ][ 2 ], In->m[ 2 ][ 2 ] ) ;
		ZRot = Atan2F( In->m[ 0 ][ 1 ], In->m[ 0 ][ 0 ] ) ;
		SinCos( ZRot, &Sin, &Cos ) ;
		if( Cos < 0.000001f && Cos > -0.000001f )
		{
			YRot = Atan2F( -In->m[ 0 ][ 2 ], In->m[ 0 ][ 1 ] / Sin ) ;
		}
		else
		{
			YRot = Atan2F( -In->m[ 0 ][ 2 ], In->m[ 0 ][ 0 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixXYZRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
{
	double XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 0 ][ 2 ] >  0.99999 && In->m[ 0 ][ 2 ] <  1.000001 ) ||
		( In->m[ 0 ][ 2 ] < -0.99999 && In->m[ 0 ][ 2 ] > -1.000001 ) )
	{
		XRot = 0.0 ;
		YRot = -In->m[ 0 ][ 2 ] > 0.5 ? DX_PI / 2.0 : -DX_PI / 2.0 ;
		ZRot = atan2( -In->m[ 1 ][ 0 ], In->m[ 1 ][ 1 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		XRot = atan2( In->m[ 1 ][ 2 ], In->m[ 2 ][ 2 ] ) ;
		ZRot = atan2( In->m[ 0 ][ 1 ], In->m[ 0 ][ 0 ] ) ;
		SinCosD( ZRot, &Sin, &Cos ) ;
		if( Cos < 0.000001 && Cos > -0.000001 )
		{
			YRot = atan2( -In->m[ 0 ][ 2 ], In->m[ 0 ][ 1 ] / Sin ) ;
		}
		else
		{
			YRot = atan2( -In->m[ 0 ][ 2 ], In->m[ 0 ][ 0 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixXZYRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
{
	float XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 0 ][ 1 ] >  0.99999f && In->m[ 0 ][ 1 ] <  1.000001f ) ||
		( In->m[ 0 ][ 1 ] < -0.99999f && In->m[ 0 ][ 1 ] > -1.000001f ) )
	{
		XRot = 0.0f ;
		ZRot = In->m[ 0 ][ 1 ] > 0.5f ? ( float )DX_PI / 2.0f : -( float )DX_PI / 2.0f ;
		YRot = Atan2F( In->m[ 2 ][ 0 ], In->m[ 2 ][ 2 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		YRot = Atan2F( -In->m[ 0 ][ 2 ], In->m[ 0 ][ 0 ] ) ;
		XRot = Atan2F( -In->m[ 2 ][ 1 ], In->m[ 1 ][ 1 ] ) ;
		SinCos( XRot, &Sin, &Cos ) ;
		if( Cos < 0.000001f && Cos > -0.000001f )
		{
			ZRot = Atan2F( In->m[ 0 ][ 1 ], -In->m[ 2 ][ 1 ] / Sin ) ;
		}
		else
		{
			ZRot = Atan2F( In->m[ 0 ][ 1 ],  In->m[ 1 ][ 1 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixXZYRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
{
	double XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 0 ][ 1 ] >  0.99999 && In->m[ 0 ][ 1 ] <  1.000001 ) ||
		( In->m[ 0 ][ 1 ] < -0.99999 && In->m[ 0 ][ 1 ] > -1.000001 ) )
	{
		XRot = 0.0 ;
		ZRot = In->m[ 0 ][ 1 ] > 0.5 ? DX_PI / 2.0 : -DX_PI / 2.0 ;
		YRot = atan2( In->m[ 2 ][ 0 ], In->m[ 2 ][ 2 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		YRot = atan2( -In->m[ 0 ][ 2 ], In->m[ 0 ][ 0 ] ) ;
		XRot = atan2( -In->m[ 2 ][ 1 ], In->m[ 1 ][ 1 ] ) ;
		SinCosD( XRot, &Sin, &Cos ) ;
		if( Cos < 0.000001 && Cos > -0.000001 )
		{
			ZRot = atan2( In->m[ 0 ][ 1 ], -In->m[ 2 ][ 1 ] / Sin ) ;
		}
		else
		{
			ZRot = atan2( In->m[ 0 ][ 1 ],  In->m[ 1 ][ 1 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixYXZRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
{
	float XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 1 ][ 2 ] >  0.99999f && In->m[ 1 ][ 2 ] <  1.000001f ) ||
		( In->m[ 1 ][ 2 ] < -0.99999f && In->m[ 1 ][ 2 ] > -1.000001f ) )
	{
		YRot = 0.0f ;
		XRot = In->m[ 1 ][ 2 ] > 0.5f ? ( float )DX_PI / 2.0f : -( float )DX_PI / 2.0f ;
		ZRot = Atan2F( In->m[ 0 ][ 1 ], In->m[ 0 ][ 0 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		ZRot = Atan2F( -In->m[ 1 ][ 0 ], In->m[ 1 ][ 1 ] ) ;
		YRot = Atan2F( -In->m[ 0 ][ 2 ], In->m[ 2 ][ 2 ] ) ;
		SinCos( YRot, &Sin, &Cos ) ;
		if( Cos < 0.000001f && Cos > -0.000001f )
		{
			XRot = Atan2F( In->m[ 1 ][ 2 ], -In->m[ 0 ][ 2 ] / Sin ) ;
		}
		else
		{
			XRot = Atan2F( In->m[ 1 ][ 2 ],  In->m[ 2 ][ 2 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixYXZRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
{
	double XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 1 ][ 2 ] >  0.99999 && In->m[ 1 ][ 2 ] <  1.000001 ) ||
		( In->m[ 1 ][ 2 ] < -0.99999 && In->m[ 1 ][ 2 ] > -1.000001 ) )
	{
		YRot = 0.0 ;
		XRot = In->m[ 1 ][ 2 ] > 0.5 ? DX_PI / 2.0 : -DX_PI / 2.0 ;
		ZRot = atan2( In->m[ 0 ][ 1 ], In->m[ 0 ][ 0 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		ZRot = atan2( -In->m[ 1 ][ 0 ], In->m[ 1 ][ 1 ] ) ;
		YRot = atan2( -In->m[ 0 ][ 2 ], In->m[ 2 ][ 2 ] ) ;
		SinCosD( YRot, &Sin, &Cos ) ;
		if( Cos < 0.000001 && Cos > -0.000001 )
		{
			XRot = atan2( In->m[ 1 ][ 2 ], -In->m[ 0 ][ 2 ] / Sin ) ;
		}
		else
		{
			XRot = atan2( In->m[ 1 ][ 2 ],  In->m[ 2 ][ 2 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixYZXRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
{
	float XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 1 ][ 0 ] >  0.99999f && In->m[ 1 ][ 0 ] <  1.000001f ) ||
		( In->m[ 1 ][ 0 ] < -0.99999f && In->m[ 1 ][ 0 ] > -1.000001f ) )
	{
		YRot = 0.0f ;
		ZRot = -In->m[ 1 ][ 0 ] > 0.5f ? ( float )DX_PI / 2.0f : -( float )DX_PI / 2.0f ;
		XRot = Atan2F( -In->m[ 2 ][ 1 ], In->m[ 2 ][ 2 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		XRot = Atan2F( In->m[ 1 ][ 2 ], In->m[ 1 ][ 1 ] ) ;
		YRot = Atan2F( In->m[ 2 ][ 0 ], In->m[ 0 ][ 0 ] ) ;
		SinCos( YRot, &Sin, &Cos ) ;
		if( Cos < 0.000001f && Cos > -0.000001f )
		{
			ZRot = Atan2F( -In->m[ 1 ][ 0 ], In->m[ 2 ][ 0 ] / Sin ) ;
		}
		else
		{
			ZRot = Atan2F( -In->m[ 1 ][ 0 ], In->m[ 0 ][ 0 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixYZXRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
{
	double XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 1 ][ 0 ] >  0.99999 && In->m[ 1 ][ 0 ] <  1.000001 ) ||
		( In->m[ 1 ][ 0 ] < -0.99999 && In->m[ 1 ][ 0 ] > -1.000001 ) )
	{
		YRot = 0.0 ;
		ZRot = -In->m[ 1 ][ 0 ] > 0.5 ? DX_PI / 2.0 : -DX_PI / 2.0 ;
		XRot = atan2( -In->m[ 2 ][ 1 ], In->m[ 2 ][ 2 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		XRot = atan2( In->m[ 1 ][ 2 ], In->m[ 1 ][ 1 ] ) ;
		YRot = atan2( In->m[ 2 ][ 0 ], In->m[ 0 ][ 0 ] ) ;
		SinCosD( YRot, &Sin, &Cos ) ;
		if( Cos < 0.000001 && Cos > -0.000001 )
		{
			ZRot = atan2( -In->m[ 1 ][ 0 ], In->m[ 2 ][ 0 ] / Sin ) ;
		}
		else
		{
			ZRot = atan2( -In->m[ 1 ][ 0 ], In->m[ 0 ][ 0 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixZXYRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
{
	float XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 2 ][ 1 ] >  0.99999f && In->m[ 2 ][ 1 ] <  1.000001f ) ||
		( In->m[ 2 ][ 1 ] < -0.99999f && In->m[ 2 ][ 1 ] > -1.000001f ) )
	{
		ZRot = 0.0f ;
		XRot = -In->m[ 2 ][ 1 ] > 0.5f ? ( float )DX_PI / 2.0f : -( float )DX_PI / 2.0f ;
		YRot = Atan2F( -In->m[ 0 ][ 2 ], In->m[ 0 ][ 0 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		YRot = Atan2F( In->m[ 2 ][ 0 ], In->m[ 2 ][ 2 ] ) ;
		ZRot = Atan2F( In->m[ 0 ][ 1 ], In->m[ 1 ][ 1 ] ) ;
		SinCos( ZRot, &Sin, &Cos ) ;
		if( Cos < 0.000001f && Cos > -0.000001f )
		{
			XRot = Atan2F( -In->m[ 2 ][ 1 ], -In->m[ 0 ][ 1 ] / Sin ) ;
		}
		else
		{
			XRot = Atan2F( -In->m[ 2 ][ 1 ],  In->m[ 1 ][ 1 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixZXYRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
{
	double XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 2 ][ 1 ] >  0.99999 && In->m[ 2 ][ 1 ] <  1.000001 ) ||
		( In->m[ 2 ][ 1 ] < -0.99999 && In->m[ 2 ][ 1 ] > -1.000001 ) )
	{
		ZRot = 0.0 ;
		XRot = -In->m[ 2 ][ 1 ] > 0.5 ? DX_PI / 2.0 : -DX_PI / 2.0 ;
		YRot = atan2( -In->m[ 0 ][ 2 ], In->m[ 0 ][ 0 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		YRot = atan2( In->m[ 2 ][ 0 ], In->m[ 2 ][ 2 ] ) ;
		ZRot = atan2( In->m[ 0 ][ 1 ], In->m[ 1 ][ 1 ] ) ;
		SinCosD( ZRot, &Sin, &Cos ) ;
		if( Cos < 0.000001 && Cos > -0.000001 )
		{
			XRot = atan2( -In->m[ 2 ][ 1 ], -In->m[ 0 ][ 1 ] / Sin ) ;
		}
		else
		{
			XRot = atan2( -In->m[ 2 ][ 1 ],  In->m[ 1 ][ 1 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixZYXRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
{
	float XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 2 ][ 0 ] >  0.99999f && In->m[ 2 ][ 0 ] <  1.000001f ) ||
		( In->m[ 2 ][ 0 ] < -0.99999f && In->m[ 2 ][ 0 ] > -1.000001f ) )
	{
		ZRot = 0.0f ;
		YRot = In->m[ 2 ][ 0 ] > 0.5f ? ( float )DX_PI / 2.0f : -( float )DX_PI / 2.0f ;
		XRot = Atan2F( In->m[ 1 ][ 2 ], In->m[ 1 ][ 1 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		XRot = Atan2F( -In->m[ 2 ][ 1 ], In->m[ 2 ][ 2 ] ) ;
		ZRot = Atan2F( -In->m[ 1 ][ 0 ], In->m[ 0 ][ 0 ] ) ;
		SinCos( ZRot, &Sin, &Cos ) ;
		if( Cos < 0.000001f && Cos > -0.000001f )
		{
			YRot = Atan2F( In->m[ 2 ][ 0 ], -In->m[ 1 ][ 0 ] / Sin ) ;
		}
		else
		{
			YRot = Atan2F( In->m[ 2 ][ 0 ],  In->m[ 0 ][ 0 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_GetMatrixZYXRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
{
	double XRot, YRot, ZRot, Sin, Cos ;

	if( ( In->m[ 2 ][ 0 ] >  0.99999 && In->m[ 2 ][ 0 ] <  1.000001 ) ||
		( In->m[ 2 ][ 0 ] < -0.99999 && In->m[ 2 ][ 0 ] > -1.000001 ) )
	{
		ZRot = 0.0 ;
		YRot = In->m[ 2 ][ 0 ] > 0.5 ? DX_PI / 2.0 : -DX_PI / 2.0 ;
		XRot = atan2( In->m[ 1 ][ 2 ], In->m[ 1 ][ 1 ] ) ;

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return -1 ;
	}
	else
	{
		XRot = atan2( -In->m[ 2 ][ 1 ], In->m[ 2 ][ 2 ] ) ;
		ZRot = atan2( -In->m[ 1 ][ 0 ], In->m[ 0 ][ 0 ] ) ;
		SinCosD( ZRot, &Sin, &Cos ) ;
		if( Cos < 0.000001 && Cos > -0.000001 )
		{
			YRot = atan2( In->m[ 2 ][ 0 ], -In->m[ 1 ][ 0 ] / Sin ) ;
		}
		else
		{
			YRot = atan2( In->m[ 2 ][ 0 ],  In->m[ 0 ][ 0 ] / Cos ) ;
		}

		if( OutXRot ) *OutXRot = XRot ;
		if( OutYRot ) *OutYRot = YRot ;
		if( OutZRot ) *OutZRot = ZRot ;
		return 0 ;
	}
}

int R_CreateInverseMatrix( MATRIX *Out, const MATRIX *In )
{
	MATRIX InT ;
	float detA ;

	InT = *In ;
	detA = 
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] +
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] +
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] +
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] +
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] +
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] +
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] +
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] +
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ] +
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] +
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] +
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ] -

	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] -
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] -
	InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] -
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] -
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] -
	InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] -
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] -
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] -
	InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ] -
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] -
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] -
	InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ] ;

	if( detA < 0.0000001f && detA > - 0.0000001f )
	{
		return -1 ;
	}

	Out->m[ 0 ][ 0 ] =
	(
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 0 ][ 1 ] =
	(	
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ]
	) / detA ;

	Out->m[ 0 ][ 2 ] =
	(	
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 0 ][ 3 ] =
	(	
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ]
	) / detA ;

	Out->m[ 1 ][ 0 ] =
	(	
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ]
	) / detA ;

	Out->m[ 1 ][ 1 ] = 
	(	
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ]
	) / detA ;

	Out->m[ 1 ][ 2 ] = 
	(	
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 2 ]
	) / detA ;

	Out->m[ 1 ][ 3 ] = 
	(	
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 3 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ]
	) / detA ;

	Out->m[ 2 ][ 0 ] = 
	(
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] +
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ]
	) / detA ;

	Out->m[ 2 ][ 1 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 3 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 2 ][ 2 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 3 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 0 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 3 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 0 ]
	) / detA ;

	Out->m[ 2 ][ 3 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 1 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 3 ] +
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 3 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 3 ] * InT.m[ 2 ][ 0 ] -
		InT.m[ 0 ][ 3 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ]
	) / detA ;

	Out->m[ 3 ][ 0 ] = 
	(
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 3 ][ 1 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 0 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 2 ][ 2 ] * InT.m[ 3 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 2 ][ 0 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 2 ][ 1 ] * InT.m[ 3 ][ 0 ]
	) / detA ;

	Out->m[ 3 ][ 2 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 1 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 2 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 3 ][ 2 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 3 ][ 0 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 3 ][ 1 ]
	) / detA ;

	Out->m[ 3 ][ 3 ] = 
	(
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 2 ] +
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 0 ] +
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 1 ] -
		InT.m[ 0 ][ 0 ] * InT.m[ 1 ][ 2 ] * InT.m[ 2 ][ 1 ] -
		InT.m[ 0 ][ 1 ] * InT.m[ 1 ][ 0 ] * InT.m[ 2 ][ 2 ] -
		InT.m[ 0 ][ 2 ] * InT.m[ 1 ][ 1 ] * InT.m[ 2 ][ 0 ]
	) / detA ;
/*
	MATRIX resmat ;

	CreateMultiplyMatrix( &resmat, &InT, Out ) ;
	if( resmat.m[ 0 ][ 0 ] <= 0.9999f   || resmat.m[ 0 ][ 0 ] >= 1.0001f ||
		resmat.m[ 1 ][ 1 ] <= 0.9999f   || resmat.m[ 1 ][ 1 ] >= 1.0001f ||
		resmat.m[ 2 ][ 2 ] <= 0.9999f   || resmat.m[ 2 ][ 2 ] >= 1.0001f ||
		resmat.m[ 3 ][ 3 ] <= 0.9999f   || resmat.m[ 3 ][ 3 ] >= 1.0001f ||

		resmat.m[ 0 ][ 1 ] <= -0.00001f || resmat.m[ 0 ][ 1 ] >= 0.0001f ||
		resmat.m[ 0 ][ 2 ] <= -0.00001f || resmat.m[ 0 ][ 2 ] >= 0.0001f ||
		resmat.m[ 0 ][ 3 ] <= -0.00001f || resmat.m[ 0 ][ 3 ] >= 0.0001f ||

		resmat.m[ 1 ][ 0 ] <= -0.00001f || resmat.m[ 1 ][ 0 ] >= 0.0001f ||
		resmat.m[ 1 ][ 2 ] <= -0.00001f || resmat.m[ 1 ][ 2 ] >= 0.0001f ||
		resmat.m[ 1 ][ 3 ] <= -0.00001f || resmat.m[ 1 ][ 3 ] >= 0.0001f ||

		resmat.m[ 2 ][ 0 ] <= -0.00001f || resmat.m[ 2 ][ 0 ] >= 0.0001f ||
		resmat.m[ 2 ][ 1 ] <= -0.00001f || resmat.m[ 2 ][ 1 ] >= 0.0001f ||
		resmat.m[ 2 ][ 3 ] <= -0.00001f || resmat.m[ 2 ][ 3 ] >= 0.0001f ||

		resmat.m[ 3 ][ 0 ] <= -0.00001f || resmat.m[ 3 ][ 0 ] >= 0.0001f ||
		resmat.m[ 3 ][ 1 ] <= -0.00001f || resmat.m[ 3 ][ 1 ] >= 0.0001f ||
		resmat.m[ 3 ][ 2 ] <= -0.00001f || resmat.m[ 3 ][ 2 ] >= 0.0001f )
	{
		detA = 0.0f ;
	}
*/
	return 0 ;

}

}
using namespace Ref;

// 比較の基準( 1 回ずつ計算して、足す順を固定する )
static double Mul(double a, double b)
{
	volatile double r = a * b;
	return r;
}

static MATRIX_D RefMultD(const MATRIX_D& a, const MATRIX_D& b)
{
	MATRIX_D r;
	for (int i = 0; i < 4; i++)
	{
		for (int j = 0; j < 4; j++)
		{
			volatile double s = Mul(a.m[i][0], b.m[0][j]);
			s = s + Mul(a.m[i][1], b.m[1][j]);
			s = s + Mul(a.m[i][2], b.m[2][j]);
			s = s + Mul(a.m[i][3], b.m[3][j]);
			r.m[i][j] = s;
		}
	}
	return r;
}

static bool NearD(const MATRIX_D& a, const MATRIX_D& b, double Eps)
{
	for (int i = 0; i < 16; i++)
		if (!(std::fabs((&a.m[0][0])[i] - (&b.m[0][0])[i]) <= Eps)) return false;
	return true;
}

static bool NearF(const MATRIX& a, const MATRIX& b, float Eps)
{
	for (int i = 0; i < 16; i++)
		if (!(std::fabs((&a.m[0][0])[i] - (&b.m[0][0])[i]) <= Eps)) return false;
	return true;
}

// float 版と double 版が、ほぼ同じ行列になるか
static bool NearFD(const MATRIX& f, const MATRIX_D& d)
{
	MATRIX t;
	ConvertMatrixDtoF(&t, &d);
	return NearF(f, t, 0.001f);
}

static void CheckMultiply()
{
	int ng = 0, ng2 = 0;
	for (int n = 0; n < 5000; n++)
	{
		const MATRIX_D a = RandMatrixD(), b = RandMatrixD();
		const MATRIX_D q = RefMultD(a, b), r = MMultD(a, b);
		MATRIX_D c;
		CreateMultiplyMatrixD(&c, &a, &b);
		if (std::memcmp(&r, &q, sizeof(q)) != 0) ng++;
		if (std::memcmp(&c, &q, sizeof(q)) != 0) ng2++;
	}
	Report("MMultD vs volatile reference", ng);
	Report("CreateMultiplyMatrixD vs volatile reference", ng2);
}

typedef int (*CreateF)(MATRIX*, float, float, float);
typedef int (*CreateD)(MATRIX_D*, double, double, double);
typedef int (*GetF)(const MATRIX*, float*, float*, float*);
typedef int (*GetD)(const MATRIX_D*, double*, double*, double*);

// 回転の 6 通り：名前の順に 1 軸ずつ掛けたものと同じか、角度を取り出して作り直すと同じになるか
static void CheckRotation(const char* Name, const char* Order, CreateF cf, CreateD cd, GetF gf, GetD gd)
{
	int ng = 0;
	for (int n = 0; n < 2000; n++)
	{
		const double a[3] = { Rand(1.4), Rand(1.4), Rand(1.4) };
		MATRIX f, f2;
		MATRIX_D d, d2, p = MGetIdentD();
		cf(&f, (float)a[0], (float)a[1], (float)a[2]);
		cd(&d, a[0], a[1], a[2]);
		for (int i = 0; i < 3; i++)
		{
			const int axis = Order[i] - 'X';
			p = MMultD(p, axis == 0 ? MGetRotXD(a[0]) : axis == 1 ? MGetRotYD(a[1]) : MGetRotZD(a[2]));
		}
		if (!NearD(d, p, 1e-9) || !NearFD(f, d)) ng++;

		float fx, fy, fz;
		double dx, dy, dz;
		if (gf(&f, &fx, &fy, &fz) != 0 || gd(&d, &dx, &dy, &dz) != 0) { ng++; continue; }
		cf(&f2, fx, fy, fz);
		cd(&d2, dx, dy, dz);
		if (!NearF(f, f2, 0.001f) || !NearD(d, d2, 1e-6)) ng++;
	}
	Report(Name, ng);
}

static void CheckVector()
{
	int ng = 0, ngRot = 0;
	for (int n = 0; n < 2000; n++)
	{
		const VECTOR_D a = { Rand(10.0), Rand(10.0), Rand(10.0) }, b = { Rand(10.0), Rand(10.0), Rand(10.0) };
		VECTOR af, bf, of;
		VECTOR_D o;
		VectorConvertDtoF(&af, &a);
		VectorConvertDtoF(&bf, &b);
		VectorAdd(&of, &af, &bf);
		if (of.x != af.x + bf.x || of.y != af.y + bf.y || of.z != af.z + bf.z) ng++;
		VectorSubD(&o, &a, &b);
		if (o.x != a.x - b.x || o.y != a.y - b.y || o.z != a.z - b.z) ng++;
		VectorMultiplyD(&o, &a, &b);
		if (o.x != a.x * b.x || o.y != a.y * b.y || o.z != a.z * b.z) ng++;
		VectorScaleD(&o, &a, 3.0);
		if (o.x != a.x * 3.0 || o.y != a.y * 3.0 || o.z != a.z * 3.0) ng++;
		VectorOuterProductD(&o, &a, &b);
		if (std::fabs(VectorInnerProductD(&o, &a)) > 1e-9) ng++;
		VectorNormalizeD(&o, &a);
		if (std::fabs(VectorInnerProductD(&o, &o) - 1.0) > 1e-9) ng++;

		const double ang = Rand(3.0);
		const MATRIX_D m[3] = { MGetRotXD(ang), MGetRotYD(ang), MGetRotZD(ang) };
		int (*rot[3])(VECTOR_D*, const VECTOR_D*, double) = { VectorRotationXD, VectorRotationYD, VectorRotationZD };
		for (int i = 0; i < 3; i++)
		{
			VECTOR_D t, r;
			VectorTransformD(&t, &a, &m[i]);
			rot[i](&r, &a, ang);
			// 回転の向きは比べず、長さが変わらないことだけを見る
			if (std::fabs(VectorInnerProductD(&r, &r) - VectorInnerProductD(&t, &t)) > 1e-9) ngRot++;
		}
	}
	Report("Vector add/sub/mul/scale/cross/normalize", ng);
	Report("VectorRotation length", ngRot);
}

static void CheckMatrixMisc()
{
	int ngInv = 0, ngAxis = 0, ngLook = 0, ngProj = 0;
	for (int n = 0; n < 2000; n++)
	{
		const MATRIX_D a = RandMatrixD();
		MATRIX_D inv;
		if (CreateInverseMatrixD(&inv, &a) == 0 && !NearD(MMultD(a, inv), MGetIdentD(), 1e-6)) ngInv++;

		const VECTOR_D axis = { Rand(1.0), Rand(1.0), Rand(1.0) };
		const double ang = Rand(3.0);
		const MATRIX_D r = MGetRotAxisD(axis, ang);
		if (!NearD(MMultD(r, MTransposeD(r)), MGetIdentD(), 1e-9)) ngAxis++;

		const VECTOR eye = { (float)Rand(50.0), (float)Rand(50.0), (float)Rand(50.0) };
		const VECTOR at = { 0.0f, 0.0f, 100.0f }, up = { 0.0f, 1.0f, 0.0f };
		MATRIX view;
		CreateLookAtMatrix(&view, &eye, &at, &up);
		const VECTOR o = VTransform(eye, view), t = VTransform(at, view);
		if (std::fabs(o.x) > 0.001f || std::fabs(o.y) > 0.001f || std::fabs(o.z) > 0.001f) ngLook++;
		if (std::fabs(t.x) > 0.001f || std::fabs(t.y) > 0.001f || !(t.z > 0.0f)) ngLook++;
	}
	{
		MATRIX p, s;
		SetGraphMode(640, 480, 32);
		if (CreatePerspectiveFovMatrix(&p, 1.0f, 1.0f, 100.0f) != 0) ngProj++;
		// 640x480 のときの aspect は 480 / 640
		if (std::fabs(p.m[0][0] - p.m[1][1] * 0.75f) > 0.000001f) ngProj++;
		SetGraphMode(1280, 720, 32);
		CreatePerspectiveFovMatrix(&s, 1.0f, 1.0f, 100.0f);
		if (std::fabs(s.m[0][0] - s.m[1][1] * 0.5625f) > 0.000001f) ngProj++;
		if (CreateOrthoMatrix(&p, 10.0f, 1.0f, 1.0f) != -1) ngProj++;
	}
	Report("CreateInverseMatrixD  M * inverse", ngInv);
	Report("MGetRotAxisD orthogonal", ngAxis);
	Report("CreateLookAtMatrix eye and target", ngLook);
	Report("Perspective aspect, Ortho error", ngProj);
}


// ------------------------------------------------------------------------------------------------
// 本家の式との全ビット比較( 107 個すべて )。戻り値と、出力先の中身を、バイト単位で比べる。
// 出力先は、あらかじめ同じ値で埋めておく( 失敗して何も書かなかったときも、同じかどうかを見る )。
// 入力には、0、1、-1、とても小さい値、とても大きい値、ゼロベクトル、特異行列、ジンバルロックの行列を混ぜる。
// ------------------------------------------------------------------------------------------------
struct Tally { const char* Name; int Ng; int Count; };
static std::vector<Tally> g_Tally;

static void Count(const char* Name, bool Same)
{
	for (size_t i = 0; i < g_Tally.size(); i++)
	{
		if (std::strcmp(g_Tally[i].Name, Name) == 0)
		{
			g_Tally[i].Count++;
			if (!Same) g_Tally[i].Ng++;
			return;
		}
	}
	Tally t = { Name, Same ? 0 : 1, 1 };
	g_Tally.push_back(t);
}

static unsigned int NextRand()
{
	g_Seed = g_Seed * 1664525u + 1013904223u;
	return g_Seed >> 8;
}

static float RF()
{
	switch (NextRand() % 12)
	{
	case 0: return 0.0f;
	case 1: return 1.0f;
	case 2: return -1.0f;
	case 3: return 1e-8f;
	case 4: return 1e6f;
	case 5: return -0.5f;
	default: return (float)((int)(NextRand() % 200001) - 100000) / 10007.0f;
	}
}

static double RD()
{
	switch (NextRand() % 12)
	{
	case 0: return 0.0;
	case 1: return 1.0;
	case 2: return -1.0;
	case 3: return 1e-12;
	case 4: return 1e9;
	case 5: return -0.5;
	default: return (double)((int)(NextRand() % 200001) - 100000) / 10007.0;
	}
}

// 角度( ジンバルロックになる ±90 度、0、180 度、とても大きい値を含む )
static double RA()
{
	switch (NextRand() % 7)
	{
	case 0: return 0.0;
	case 1: return 1.5707963267948966;
	case 2: return -1.5707963267948966;
	case 3: return 3.141592653589793;
	case 4: return 100000.0;
	default: return (double)((int)(NextRand() % 200001) - 100000) / 10000.0;
	}
}

static VECTOR RV() { VECTOR v = { RF(), RF(), RF() }; return v; }
static VECTOR_D RVD() { VECTOR_D v = { RD(), RD(), RD() }; return v; }

// 種類 Kind：0 普通、1 単位行列、2 同じ行が 2 つある( 特異 )、3 ゼロの行がある( 特異 )
static MATRIX RM(int Kind)
{
	MATRIX m;
	for (int i = 0; i < 16; i++) (&m.m[0][0])[i] = RF();
	if (Kind == 1) m = MGetIdent();
	if (Kind == 2) for (int j = 0; j < 4; j++) m.m[1][j] = m.m[0][j];
	if (Kind == 3) for (int j = 0; j < 4; j++) m.m[2][j] = 0.0f;
	return m;
}

static MATRIX_D RMD(int Kind)
{
	MATRIX_D m;
	for (int i = 0; i < 16; i++) (&m.m[0][0])[i] = RD();
	if (Kind == 1) m = MGetIdentD();
	if (Kind == 2) for (int j = 0; j < 4; j++) m.m[1][j] = m.m[0][j];
	if (Kind == 3) for (int j = 0; j < 4; j++) m.m[2][j] = 0.0;
	return m;
}

template <class A>
static bool SameV(const A& a, const A& b)
{
	return std::memcmp(&a, &b, sizeof(A)) == 0;
}

template <class O, class L, class R>
static bool Out1(L l, R r)
{
	O a, b;
	std::memset(&a, 0xCD, sizeof(O));
	std::memset(&b, 0xCD, sizeof(O));
	const int x = l(&a);
	const int y = r(&b);
	return x == y && std::memcmp(&a, &b, sizeof(O)) == 0;
}

// 戻り値が int で、出力先が 1 つの関数。call は、出力先を o、入力を変数名で書いた引数のかたまり
#define OUT1(name, O, call) Count(#name, Out1<O>([&](O* o) { return name call; }, [&](O* o) { return R_##name call; }))
// 値を返す関数
#define VAL(name, call) Count(#name, SameV(name call, R_##name call))

// 行列から角度を取り出す関数( 出力先が 3 つ。Mask の下位 3 ビットが 1 のところは、NULL を渡す )
template <class T, class M, class L, class R>
static bool Get3(L l, R r, const M& m, int Mask)
{
	T a[3], b[3];
	std::memset(a, 0xCD, sizeof(a));
	std::memset(b, 0xCD, sizeof(b));
	const int x = l(&m, (Mask & 1) ? nullptr : &a[0], (Mask & 2) ? nullptr : &a[1], (Mask & 4) ? nullptr : &a[2]);
	const int y = r(&m, (Mask & 1) ? nullptr : &b[0], (Mask & 2) ? nullptr : &b[1], (Mask & 4) ? nullptr : &b[2]);
	return x == y && std::memcmp(a, b, sizeof(a)) == 0;
}

#define GET(name, M, T, m, mask) Count(#name, Get3<T, M>(name, R_##name, m, mask))

static void SetScreen(int X, int Y)
{
	SetGraphMode(X, Y, 32);
	Ref::MathScreenSizeX = X == 0 ? DEFAULT_SCREEN_SIZE_X : X;
	Ref::MathScreenSizeY = Y == 0 ? DEFAULT_SCREEN_SIZE_Y : Y;
}

static void CheckExact()
{
	const int N = 3000;
	int invOkF = 0, invFailF = 0, invOk = 0, invFail = 0, projOk = 0, projFail = 0, gimbal = 0, getOk = 0;
	for (int n = 0; n < N; n++)
	{
		// 画面の大きさ( 射影行列の aspect を省略したときに使う )
		if (n % 750 == 0)
		{
			const int sizes[4][2] = { { 640, 480 }, { 1280, 720 }, { 800, 600 }, { 1920, 1080 } };
			SetScreen(sizes[n / 750][0], sizes[n / 750][1]);
		}
		const int kind = n % 4;
		const VECTOR a = RV(), b = RV(), c = RV(), d = RV();
		const VECTOR_D ad = RVD(), bd = RVD(), cd = RVD(), dd = RVD();
		const float s1 = RF(), s2 = RF(), s3 = RF(), s4 = RF(), w4 = RF();
		const double e1 = RD(), e2 = RD(), e3 = RD(), e4 = RD(), w4d = RD();
		const double g1 = RA(), g2 = RA(), g3 = RA();
		const MATRIX m1 = RM(kind), m2 = RM(NextRand() % 4);
		const MATRIX_D n1 = RMD(kind), n2 = RMD(NextRand() % 4);

		// ベクトル
		OUT1(VectorConvertFtoD, VECTOR_D, (o, &a));
		OUT1(VectorConvertDtoF, VECTOR, (o, &ad));
		OUT1(VectorNormalize, VECTOR, (o, &a));
		OUT1(VectorNormalizeD, VECTOR_D, (o, &ad));
		OUT1(VectorScale, VECTOR, (o, &a, s1));
		OUT1(VectorScaleD, VECTOR_D, (o, &ad, e1));
		OUT1(VectorMultiply, VECTOR, (o, &a, &b));
		OUT1(VectorMultiplyD, VECTOR_D, (o, &ad, &bd));
		OUT1(VectorSub, VECTOR, (o, &a, &b));
		OUT1(VectorSubD, VECTOR_D, (o, &ad, &bd));
		OUT1(VectorAdd, VECTOR, (o, &a, &b));
		OUT1(VectorAddD, VECTOR_D, (o, &ad, &bd));
		OUT1(VectorOuterProduct, VECTOR, (o, &a, &b));
		OUT1(VectorOuterProductD, VECTOR_D, (o, &ad, &bd));
		VAL(VectorInnerProduct, (&a, &b));
		VAL(VectorInnerProductD, (&ad, &bd));
		OUT1(VectorRotationX, VECTOR, (o, &a, g1));
		OUT1(VectorRotationXD, VECTOR_D, (o, &ad, g1));
		OUT1(VectorRotationY, VECTOR, (o, &a, g1));
		OUT1(VectorRotationYD, VECTOR_D, (o, &ad, g1));
		OUT1(VectorRotationZ, VECTOR, (o, &a, g1));
		OUT1(VectorRotationZD, VECTOR_D, (o, &ad, g1));
		OUT1(VectorTransform, VECTOR, (o, &a, &m1));
		OUT1(VectorTransformD, VECTOR_D, (o, &ad, &n1));
		OUT1(VectorTransformSR, VECTOR, (o, &a, &m1));
		OUT1(VectorTransformSRD, VECTOR_D, (o, &ad, &n1));
		{
			VECTOR o1, o2;
			float v1, v2;
			std::memset(&o1, 0xCD, sizeof(o1)); std::memset(&o2, 0xCD, sizeof(o2));
			std::memset(&v1, 0xCD, sizeof(v1)); std::memset(&v2, 0xCD, sizeof(v2));
			const int x = VectorTransform4(&o1, &v1, &a, &w4, &m1), y = R_VectorTransform4(&o2, &v2, &a, &w4, &m1);
			Count("VectorTransform4", x == y && SameV(o1, o2) && SameV(v1, v2));
		}
		{
			VECTOR_D o1, o2;
			double v1, v2;
			std::memset(&o1, 0xCD, sizeof(o1)); std::memset(&o2, 0xCD, sizeof(o2));
			std::memset(&v1, 0xCD, sizeof(v1)); std::memset(&v2, 0xCD, sizeof(v2));
			const int x = VectorTransform4D(&o1, &v1, &ad, &w4d, &n1), y = R_VectorTransform4D(&o2, &v2, &ad, &w4d, &n1);
			Count("VectorTransform4D", x == y && SameV(o1, o2) && SameV(v1, v2));
		}

		// 行列を値で返す関数
		VAL(MGetIdentD, ());
		VAL(MMultD, (n1, n2));
		VAL(MScaleD, (n1, e1));
		VAL(MAddD, (n1, n2));
		VAL(MGetScaleD, (ad));
		VAL(MGetRotXD, (g1));
		VAL(MGetRotYD, (g1));
		VAL(MGetRotZD, (g1));
		VAL(MGetRotAxisD, (ad, g1));
		VAL(MGetRotVec2D, (ad, bd));
		VAL(MGetTranslateD, (ad));
		VAL(MGetAxis1D, (ad, bd, cd, dd));
		VAL(MGetAxis2D, (ad, bd, cd, dd));
		VAL(MTransposeD, (n1));
		VAL(MInverseD, (n1));
		VAL(MGetSize, (m1));
		VAL(MGetSizeD, (n1));
		VAL(MGetRotElem, (m1));
		VAL(MGetRotElemD, (n1));

		// 行列を出力先に作る関数
		OUT1(ConvertMatrixFtoD, MATRIX_D, (o, &m1));
		OUT1(ConvertMatrixDtoF, MATRIX, (o, &n1));
		OUT1(CreateIdentityMatrix, MATRIX, (o));
		OUT1(CreateIdentityMatrixD, MATRIX_D, (o));
		OUT1(CreateLookAtMatrix, MATRIX, (o, &a, &b, &c));
		OUT1(CreateLookAtMatrixD, MATRIX_D, (o, &ad, &bd, &cd));
		OUT1(CreateLookAtMatrix2, MATRIX, (o, &a, g1, g2));
		OUT1(CreateLookAtMatrix2D, MATRIX_D, (o, &ad, g1, g2));
		OUT1(CreateLookAtMatrixRH, MATRIX, (o, &a, &b, &c));
		OUT1(CreateLookAtMatrixRHD, MATRIX_D, (o, &ad, &bd, &cd));
		OUT1(CreateMultiplyMatrix, MATRIX, (o, &m1, &m2));
		OUT1(CreateMultiplyMatrixD, MATRIX_D, (o, &n1, &n2));
		OUT1(CreatePerspectiveFovMatrix, MATRIX, (o, s1, s2, s3, s4));
		OUT1(CreatePerspectiveFovMatrixD, MATRIX_D, (o, e1, e2, e3, e4));
		OUT1(CreatePerspectiveFovMatrixRH, MATRIX, (o, s1, s2, s3, s4));
		OUT1(CreatePerspectiveFovMatrixRHD, MATRIX_D, (o, e1, e2, e3, e4));
		OUT1(CreateOrthoMatrix, MATRIX, (o, s1, s2, s3, s4));
		OUT1(CreateOrthoMatrixD, MATRIX_D, (o, e1, e2, e3, e4));
		OUT1(CreateOrthoMatrixRH, MATRIX, (o, s1, s2, s3, s4));
		OUT1(CreateOrthoMatrixRHD, MATRIX_D, (o, e1, e2, e3, e4));
		OUT1(CreateScalingMatrix, MATRIX, (o, s1, s2, s3));
		OUT1(CreateScalingMatrixD, MATRIX_D, (o, e1, e2, e3));
		OUT1(CreateRotationXMatrix, MATRIX, (o, (float)g1));
		OUT1(CreateRotationXMatrixD, MATRIX_D, (o, g1));
		OUT1(CreateRotationYMatrix, MATRIX, (o, (float)g1));
		OUT1(CreateRotationYMatrixD, MATRIX_D, (o, g1));
		OUT1(CreateRotationZMatrix, MATRIX, (o, (float)g1));
		OUT1(CreateRotationZMatrixD, MATRIX_D, (o, g1));
		OUT1(CreateTranslationMatrix, MATRIX, (o, s1, s2, s3));
		OUT1(CreateTranslationMatrixD, MATRIX_D, (o, e1, e2, e3));
		OUT1(CreateTransposeMatrix, MATRIX, (o, &m1));
		OUT1(CreateTransposeMatrixD, MATRIX_D, (o, &n1));
		OUT1(CreateInverseMatrix, MATRIX, (o, &m1));
		OUT1(CreateInverseMatrixD, MATRIX_D, (o, &n1));
		OUT1(CreateViewportMatrix, MATRIX, (o, s1, s2, s3, s4));
		OUT1(CreateViewportMatrixD, MATRIX_D, (o, e1, e2, e3, e4));
		const float f1 = (float)g1, f2 = (float)g2, f3 = (float)g3;
		OUT1(CreateRotationXYZMatrix, MATRIX, (o, f1, f2, f3));
		OUT1(CreateRotationXYZMatrixD, MATRIX_D, (o, g1, g2, g3));
		OUT1(CreateRotationXZYMatrix, MATRIX, (o, f1, f2, f3));
		OUT1(CreateRotationXZYMatrixD, MATRIX_D, (o, g1, g2, g3));
		OUT1(CreateRotationYXZMatrix, MATRIX, (o, f1, f2, f3));
		OUT1(CreateRotationYXZMatrixD, MATRIX_D, (o, g1, g2, g3));
		OUT1(CreateRotationYZXMatrix, MATRIX, (o, f1, f2, f3));
		OUT1(CreateRotationYZXMatrixD, MATRIX_D, (o, g1, g2, g3));
		OUT1(CreateRotationZXYMatrix, MATRIX, (o, f1, f2, f3));
		OUT1(CreateRotationZXYMatrixD, MATRIX_D, (o, g1, g2, g3));
		OUT1(CreateRotationZYXMatrix, MATRIX, (o, f1, f2, f3));
		OUT1(CreateRotationZYXMatrixD, MATRIX_D, (o, g1, g2, g3));

		// 行列から角度を取り出す関数( 3 回に 1 回は、回転行列ではない行列。それ以外は、同じ順の回転行列 )
		const int mask = n % 5 == 0 ? (n / 5) % 8 : 0;
		const bool any = n % 3 == 0;
		MATRIX gf[6];
		MATRIX_D gd[6];
		CreateRotationXYZMatrix(&gf[0], f1, f2, f3); CreateRotationXYZMatrixD(&gd[0], g1, g2, g3);
		CreateRotationXZYMatrix(&gf[1], f1, f2, f3); CreateRotationXZYMatrixD(&gd[1], g1, g2, g3);
		CreateRotationYXZMatrix(&gf[2], f1, f2, f3); CreateRotationYXZMatrixD(&gd[2], g1, g2, g3);
		CreateRotationYZXMatrix(&gf[3], f1, f2, f3); CreateRotationYZXMatrixD(&gd[3], g1, g2, g3);
		CreateRotationZXYMatrix(&gf[4], f1, f2, f3); CreateRotationZXYMatrixD(&gd[4], g1, g2, g3);
		CreateRotationZYXMatrix(&gf[5], f1, f2, f3); CreateRotationZYXMatrixD(&gd[5], g1, g2, g3);
		for (int i = 0; i < 6; i++) { if (any) { gf[i] = m1; gd[i] = n1; } }
		GET(GetMatrixXYZRotation, MATRIX, float, gf[0], mask);
		GET(GetMatrixXYZRotationD, MATRIX_D, double, gd[0], mask);
		GET(GetMatrixXZYRotation, MATRIX, float, gf[1], mask);
		GET(GetMatrixXZYRotationD, MATRIX_D, double, gd[1], mask);
		GET(GetMatrixYXZRotation, MATRIX, float, gf[2], mask);
		GET(GetMatrixYXZRotationD, MATRIX_D, double, gd[2], mask);
		GET(GetMatrixYZXRotation, MATRIX, float, gf[3], mask);
		GET(GetMatrixYZXRotationD, MATRIX_D, double, gd[3], mask);
		GET(GetMatrixZXYRotation, MATRIX, float, gf[4], mask);
		GET(GetMatrixZXYRotationD, MATRIX_D, double, gd[4], mask);
		GET(GetMatrixZYXRotation, MATRIX, float, gf[5], mask);
		GET(GetMatrixZYXRotationD, MATRIX_D, double, gd[5], mask);

		// 「失敗の戻り値」が、実際に出ているかの数( 比べる入力に、その場合が入っているかの確認 )
		{
			MATRIX_D t;
			if (CreateInverseMatrixD(&t, &n1) < 0) invFail++; else invOk++;
			MATRIX tf;
			if (CreateInverseMatrix(&tf, &m1) < 0) invFailF++; else invOkF++;
			MATRIX p;
			if (CreatePerspectiveFovMatrix(&p, s1, s2, s3, s4) < 0) projFail++; else projOk++;
			float x, y, z;
			if (GetMatrixXYZRotation(&gf[0], &x, &y, &z) < 0) gimbal++; else getOk++;
		}
	}

	// 一覧
	int total = 0;
	for (size_t i = 0; i < g_Tally.size(); i++)
	{
		printf("math3: exact %-36s : %s ( %d / %d )\n", g_Tally[i].Name, g_Tally[i].Ng == 0 ? "OK" : "NG", g_Tally[i].Ng, g_Tally[i].Count);
		if (g_Tally[i].Ng != 0) g_Ng++;
		total++;
	}
	printf("math3: exact functions checked = %d (expected 107)\n", total);
	if (total != 107) g_Ng++;
	printf("math3: info CreateInverseMatrixD  success %d, -1 returned %d\n", invOk, invFail);
	printf("math3: info CreateInverseMatrix( float )  success %d, -1 returned %d\n", invOkF, invFailF);
	printf("math3: info CreatePerspectiveFovMatrix  success %d, -1 returned %d\n", projOk, projFail);
	printf("math3: info GetMatrixXYZRotation  success %d, gimbal lock( -1 ) %d\n", getOk, gimbal);
	if (invFailF == 0 || invFail == 0 || projFail == 0 || gimbal == 0) { printf("math3: info cases that return -1 are missing in the input\n"); g_Ng++; }
}

int main()
{
	CheckMultiply();
	CheckExact();
	CheckRotation("RotationXYZ property", "XYZ", CreateRotationXYZMatrix, CreateRotationXYZMatrixD, GetMatrixXYZRotation, GetMatrixXYZRotationD);
	CheckRotation("RotationXZY property", "XZY", CreateRotationXZYMatrix, CreateRotationXZYMatrixD, GetMatrixXZYRotation, GetMatrixXZYRotationD);
	CheckRotation("RotationYXZ property", "YXZ", CreateRotationYXZMatrix, CreateRotationYXZMatrixD, GetMatrixYXZRotation, GetMatrixYXZRotationD);
	CheckRotation("RotationYZX property", "YZX", CreateRotationYZXMatrix, CreateRotationYZXMatrixD, GetMatrixYZXRotation, GetMatrixYZXRotationD);
	CheckRotation("RotationZXY property", "ZXY", CreateRotationZXYMatrix, CreateRotationZXYMatrixD, GetMatrixZXYRotation, GetMatrixZXYRotationD);
	CheckRotation("RotationZYX property", "ZYX", CreateRotationZYXMatrix, CreateRotationZYXMatrixD, GetMatrixZYXRotation, GetMatrixZYXRotationD);
	CheckVector();
	CheckMatrixMisc();
	printf("math3: NG count = %d (expected 0)\n", g_Ng);
	return 0;
}
