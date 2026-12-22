// 算術演算( 本家の DxMath 部分 )
// 本家と同じ値になるように、足す順、掛ける順を変えない。

// 浮動小数点の結合( a*b+c を FMA にまとめる最適化 )をしない。本家と同じ丸めにするため
#pragma fp_contract(off)

#include <cmath>
#include <cstring>
#include "math.h"

// 本家の定数
#define DX_PI					(3.1415926535897932384626433832795 )
#define DEFAULT_SCREEN_SIZE_X	(640)
#define DEFAULT_SCREEN_SIZE_Y	(480)

// 射影行列の aspect を省略したときに使う画面の大きさ
static int MathScreenSizeX;
static int MathScreenSizeY;

void SetMathScreenSize(int SizeX, int SizeY)
{
	MathScreenSizeX = SizeX;
	MathScreenSizeY = SizeY;
}

// 本家の _SINCOS、_SINCOSD、_SQRT、_ATAN2( sin、cos の式は、上の MGetRotX などと同じ )
static inline void SinCos(float Angle, float* Sin, float* Cos)
{
	*Sin = (float)sin((double)Angle);
	*Cos = (float)cos((double)Angle);
}

static inline void SinCosD(double Angle, double* Sin, double* Cos)
{
	*Sin = sin(Angle);
	*Cos = cos(Angle);
}

static inline float SqrtF(float Real)
{
	return (float)sqrt((double)Real);
}

static inline float Atan2F(float y, float x)
{
	return (float)atan2((double)y, (double)x);
}

static inline VECTOR VectorGaiseki( const VECTOR &a, const VECTOR &b )
{
	VECTOR out ;

	out.x = a.y * b.z - a.z * b.y ;
	out.y = -( a.x * b.z - a.z * b.x ) ;
	out.z = a.x * b.y - a.y * b.x ;

	return out ;
}

static inline VECTOR_D VectorGaisekiD( const VECTOR_D &a, const VECTOR_D &b )
{
	VECTOR_D out ;

	out.x = a.y * b.z - a.z * b.y ;
	out.y = -( a.x * b.z - a.z * b.x ) ;
	out.z = a.x * b.y - a.y * b.x ;

	return out ;
}

static inline VECTOR VectorSa( const VECTOR &a, const VECTOR &b )
{
	VECTOR out ;

	out.x = a.x - b.x ;
	out.y = a.y - b.y ;
	out.z = a.z - b.z ;

	return out ;
}

static inline VECTOR_D VectorSaD( const VECTOR_D &a, const VECTOR_D &b )
{
	VECTOR_D out ;

	out.x = a.x - b.x ;
	out.y = a.y - b.y ;
	out.z = a.z - b.z ;

	return out ;
}

static inline VECTOR_D VGetD( double x, double y, double z )
{
	VECTOR_D Result;
	Result.x = x ;
	Result.y = y ;
	Result.z = z ;
	return Result ;
}

static inline double		VDotD( const VECTOR_D &In1, const VECTOR_D &In2 )
{
	return In1.x * In2.x + In1.y * In2.y + In1.z * In2.z ;
}

static inline VECTOR_D	VCrossD( const VECTOR_D &In1, const VECTOR_D &In2 )
{
	VECTOR_D Result ;
	Result.x = In1.y * In2.z - In1.z * In2.y ;
	Result.y = In1.z * In2.x - In1.x * In2.z ;
	Result.z = In1.x * In2.y - In1.y * In2.x ;
	return Result ;
}

static inline double		VSquareSizeD( const VECTOR_D &In )
{
	return In.x * In.x + In.y * In.y + In.z * In.z ;
}

static VECTOR_D VNormD( VECTOR_D In )
{
	double Square ;
	double Size ;

	Square = In.x * In.x + In.y * In.y + In.z * In.z ;
	if( Square < 0.000000001 )
	{
		return VGetD( -1.0, -1.0, -1.0 ) ;
	}

	Size = sqrt( Square ) ;
	VECTOR_D Result = { In.x / Size, In.y / Size, In.z / Size } ;
	return Result ;
}

static double VCosD( VECTOR_D In1, VECTOR_D In2 )
{
	double Result ;

	Result = VDotD( VNormD( In1 ), VNormD( In2 ) ) ;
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

static double VRadD( VECTOR_D In1, VECTOR_D In2 )
{
	return acos( VCosD( In1, In2 ) ) ;
}

// 二つのベクトルが成す角のコサイン値
float VCos(VECTOR In1, VECTOR In2)
{
	float Result = VDot(VNorm(In1), VNorm(In2));
	if (Result < -1.0f)
	{
		return -1.0f;
	}
	else
	if (Result > 1.0f)
	{
		return 1.0f;
	}
	return Result;
}

// 二つのベクトルが成す角( ラジアン )
float VRad(VECTOR In1, VECTOR In2)
{
	return (float)acos((double)VCos(In1, In2));
}

// 指定軸で指定角度回転する行列
MATRIX MGetRotAxis(VECTOR RotateAxis, float Rotate)
{
	MATRIX Result;
	VECTOR xv = { 1.0f, 0.0f, 0.0f }, yv = { 0.0f, 1.0f, 0.0f }, zv = { 0.0f, 0.0f, 1.0f };
	VECTOR xv2, yv2, zv2, xv3, yv3, zv3;
	float f, Sin, Cos;

	zv2 = VNorm(RotateAxis);
	yv2 = VGet(0.0f, 1.0f, 0.0f);
	if (VSquareSize(VCross(yv2, zv2)) < 0.00001f)
		yv2 = VGet(0.0f, 0.0f, 1.0f);
	xv2 = VCross(zv2, yv2);
	yv2 = VNorm(VCross(xv2, zv2));
	xv2 = VNorm(xv2);

	xv3.x = xv2.x * xv.x + xv2.y * xv.y + xv2.z * xv.z;
	xv3.y = yv2.x * xv.x + yv2.y * xv.y + yv2.z * xv.z;
	xv3.z = zv2.x * xv.x + zv2.y * xv.y + zv2.z * xv.z;

	yv3.x = xv2.x * yv.x + xv2.y * yv.y + xv2.z * yv.z;
	yv3.y = yv2.x * yv.x + yv2.y * yv.y + yv2.z * yv.z;
	yv3.z = zv2.x * yv.x + zv2.y * yv.y + zv2.z * yv.z;

	zv3.x = xv2.x * zv.x + xv2.y * zv.y + xv2.z * zv.z;
	zv3.y = yv2.x * zv.x + yv2.y * zv.y + yv2.z * zv.z;
	zv3.z = zv2.x * zv.x + zv2.y * zv.y + zv2.z * zv.z;

	Sin = (float)sin((double)Rotate);
	Cos = (float)cos((double)Rotate);
	f = xv3.x * Cos - xv3.y * Sin;
	xv3.y = xv3.x * Sin + xv3.y * Cos;
	xv3.x = f;

	f = yv3.x * Cos - yv3.y * Sin;
	yv3.y = yv3.x * Sin + yv3.y * Cos;
	yv3.x = f;

	f = zv3.x * Cos - zv3.y * Sin;
	zv3.y = zv3.x * Sin + zv3.y * Cos;
	zv3.x = f;

	xv.x = xv2.x * xv3.x + yv2.x * xv3.y + zv2.x * xv3.z;
	xv.y = xv2.y * xv3.x + yv2.y * xv3.y + zv2.y * xv3.z;
	xv.z = xv2.z * xv3.x + yv2.z * xv3.y + zv2.z * xv3.z;

	yv.x = xv2.x * yv3.x + yv2.x * yv3.y + zv2.x * yv3.z;
	yv.y = xv2.y * yv3.x + yv2.y * yv3.y + zv2.y * yv3.z;
	yv.z = xv2.z * yv3.x + yv2.z * yv3.y + zv2.z * yv3.z;

	zv.x = xv2.x * zv3.x + yv2.x * zv3.y + zv2.x * zv3.z;
	zv.y = xv2.y * zv3.x + yv2.y * zv3.y + zv2.y * zv3.z;
	zv.z = xv2.z * zv3.x + yv2.z * zv3.y + zv2.z * zv3.z;

	Result.m[0][0] = xv.x;
	Result.m[1][0] = xv.y;
	Result.m[2][0] = xv.z;
	Result.m[3][0] = 0.0f;

	Result.m[0][1] = yv.x;
	Result.m[1][1] = yv.y;
	Result.m[2][1] = yv.z;
	Result.m[3][1] = 0.0f;

	Result.m[0][2] = zv.x;
	Result.m[1][2] = zv.y;
	Result.m[2][2] = zv.z;
	Result.m[3][2] = 0.0f;

	Result.m[0][3] = 0.0f;
	Result.m[1][3] = 0.0f;
	Result.m[2][3] = 0.0f;
	Result.m[3][3] = 1.0f;

	return Result;
}

// In1 の向きから In2 の向きへ変換する回転行列
MATRIX MGetRotVec2(VECTOR In1, VECTOR In2)
{
	VECTOR av;
	float rad;

	av = VCross(In1, In2);
	if (VSquareSize(av) < 0.0000001f)
		av = VGet(1.0f, 0.0f, 0.0f);
	rad = VRad(In1, In2);
	return MGetRotAxis(av, rad);
}

// 逆行列( 本家と同じ：行列式が 0 に近いときは -1 を返し、Out は変えない )
int CreateInverseMatrix(MATRIX* Out, const MATRIX* In)
{
	MATRIX InT;
	float detA;

	InT = *In;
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

	if (detA < 0.0000001f && detA > -0.0000001f)
	{
		return -1;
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

	return 0;
}

// 逆行列を得る( 求められないときは単位行列 )
MATRIX MInverse(MATRIX InM)
{
	MATRIX Result;

	if (CreateInverseMatrix(&Result, &InM) < 0)
	{
		return MGetIdent();
	}

	return Result;
}

int VectorNormalize( VECTOR *Out, const VECTOR *In )
{
	float r ;

	r = ( float )SqrtF( In->x * In->x + In->y * In->y + In->z * In->z ) ;
	Out->x = In->x / r ;
	Out->y = In->y / r ;
	Out->z = In->z / r ;

	// 終了
	return 0 ;
}

int VectorNormalizeD( VECTOR_D *Out, const VECTOR_D *In )
{
	double r ;

	r = sqrt( In->x * In->x + In->y * In->y + In->z * In->z ) ;
	Out->x = In->x / r ;
	Out->y = In->y / r ;
	Out->z = In->z / r ;

	// 終了
	return 0 ;
}

int VectorRotationX( VECTOR *Out, const VECTOR *In, double Angle )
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

int VectorRotationXD( VECTOR_D *Out, const VECTOR_D *In, double Angle )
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

int VectorRotationY( VECTOR *Out, const VECTOR *In, double Angle )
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

int VectorRotationYD( VECTOR_D *Out, const VECTOR_D *In, double Angle )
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

int VectorRotationZ( VECTOR *Out, const VECTOR *In, double Angle )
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

int VectorRotationZD( VECTOR_D *Out, const VECTOR_D *In, double Angle )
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

MATRIX_D MGetRotXD( double XAxisRotate )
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

MATRIX_D MGetRotYD( double YAxisRotate )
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

MATRIX_D MGetRotZD( double ZAxisRotate )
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

MATRIX_D MGetRotAxisD( VECTOR_D RotateAxis, double Rotate )
{
	MATRIX_D Result ;
	VECTOR_D xv = { 1.0, 0.0, 0.0 }, yv = { 0.0, 1.0, 0.0 }, zv = { 0.0, 0.0, 1.0 } ;
	VECTOR_D xv2, yv2, zv2, xv3, yv3, zv3 ;
	double f, Sin, Cos ;

	zv2 = VNormD( RotateAxis ) ;
	yv2 = VGetD( 0.0, 1.0, 0.0 ) ;
	if( VSquareSizeD( VCrossD( yv2, zv2 ) ) < 0.00001 )
		yv2 = VGetD( 0.0, 0.0, 1.0 ) ;
	xv2 = VCrossD( zv2, yv2 ) ;
	yv2 = VNormD( VCrossD( xv2, zv2 ) ) ;
	xv2 = VNormD( xv2 ) ;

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

MATRIX_D MGetRotVec2D( VECTOR_D In1, VECTOR_D In2 )
{
	VECTOR_D av ;
	double rad ;

	av = VCrossD( In1, In2 ) ;
	if( VSquareSizeD( av ) < 0.0000001 )
		av = VGetD( 1.0, 0.0, 0.0 ) ;
	rad = VRadD( In1, In2 ) ;
	return MGetRotAxisD( av, rad ) ;
}

MATRIX_D MInverseD( MATRIX_D InM )
{
	MATRIX_D Result ;

	if( CreateInverseMatrixD( &Result, &InM ) < 0 )
	{
		return MGetIdentD() ;
	}
	
	return Result ;
}

VECTOR MGetSize( MATRIX InM )
{
	VECTOR Result ;

	Result.x = SqrtF( InM.m[ 0 ][ 0 ] * InM.m[ 0 ][ 0 ] + InM.m[ 1 ][ 0 ] * InM.m[ 1 ][ 0 ] + InM.m[ 2 ][ 0 ] * InM.m[ 2 ][ 0 ] ) ;
	Result.y = SqrtF( InM.m[ 0 ][ 1 ] * InM.m[ 0 ][ 1 ] + InM.m[ 1 ][ 1 ] * InM.m[ 1 ][ 1 ] + InM.m[ 2 ][ 1 ] * InM.m[ 2 ][ 1 ] ) ;
	Result.z = SqrtF( InM.m[ 0 ][ 2 ] * InM.m[ 0 ][ 2 ] + InM.m[ 1 ][ 2 ] * InM.m[ 1 ][ 2 ] + InM.m[ 2 ][ 2 ] * InM.m[ 2 ][ 2 ] ) ;

	return Result ;
}

VECTOR_D MGetSizeD( MATRIX_D InM )
{
	VECTOR_D Result ;

	Result.x = sqrt( InM.m[ 0 ][ 0 ] * InM.m[ 0 ][ 0 ] + InM.m[ 1 ][ 0 ] * InM.m[ 1 ][ 0 ] + InM.m[ 2 ][ 0 ] * InM.m[ 2 ][ 0 ] ) ;
	Result.y = sqrt( InM.m[ 0 ][ 1 ] * InM.m[ 0 ][ 1 ] + InM.m[ 1 ][ 1 ] * InM.m[ 1 ][ 1 ] + InM.m[ 2 ][ 1 ] * InM.m[ 2 ][ 1 ] ) ;
	Result.z = sqrt( InM.m[ 0 ][ 2 ] * InM.m[ 0 ][ 2 ] + InM.m[ 1 ][ 2 ] * InM.m[ 1 ][ 2 ] + InM.m[ 2 ][ 2 ] * InM.m[ 2 ][ 2 ] ) ;

	return Result ;
}

int CreateLookAtMatrix( MATRIX *Out, const VECTOR *Eye, const VECTOR *At, const VECTOR *Up )
{
	VECTOR va, vu, vx, vy, vz ;

	// 視点→注視点のベクトルを得る
	va = VectorSa( *At, *Eye ) ;

	// 視点に垂直なベクトルを得る
	vu = *Up ;

	// 新Ｘ軸のベクトルを算出
	vx = VectorGaiseki( vu, va ) ;

	// 新Ｙ軸のベクトルを算出
	vy = VectorGaiseki( va, vx ) ;

	// 新Ｚ軸のベクトルをセット
	vz = va ;

	// 各ベクトルの正規化
	VectorNormalize( &vx, &vx ) ;
	VectorNormalize( &vy, &vy ) ;
	VectorNormalize( &vz, &vz ) ;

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

int CreateLookAtMatrixD( MATRIX_D *Out, const VECTOR_D *Eye, const VECTOR_D *At, const VECTOR_D *Up )
{
	VECTOR_D va, vu, vx, vy, vz ;

	// 視点→注視点のベクトルを得る
	va = VectorSaD( *At, *Eye ) ;

	// 視点に垂直なベクトルを得る
	vu = *Up ;

	// 新Ｘ軸のベクトルを算出
	vx = VectorGaisekiD( vu, va ) ;

	// 新Ｙ軸のベクトルを算出
	vy = VectorGaisekiD( va, vx ) ;

	// 新Ｚ軸のベクトルをセット
	vz = va ;

	// 各ベクトルの正規化
	VectorNormalizeD( &vx, &vx ) ;
	VectorNormalizeD( &vy, &vy ) ;
	VectorNormalizeD( &vz, &vz ) ;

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

int CreateLookAtMatrix2( MATRIX *Out, const VECTOR *Eye, double XZAngle, double Oira )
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
	return CreateLookAtMatrix( Out, Eye, &At, &Up ) ; 
}

int CreateLookAtMatrix2D( MATRIX_D *Out, const VECTOR_D *Eye, double XZAngle, double Oira )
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
	return CreateLookAtMatrixD( Out, Eye, &At, &Up ) ; 
}

int CreateLookAtMatrixRH( MATRIX *Out, const VECTOR *Eye, const VECTOR *At, const VECTOR *Up )
{
	VECTOR va, vu, vx, vy, vz ;

	// 視点→注視点のベクトルを得る
	va = VectorSa( *Eye, *At ) ;

	// 視点に垂直なベクトルを得る
	vu = *Up ;

	// 新Ｘ軸のベクトルを算出
	vx = VectorGaiseki( vu, va ) ;

	// 新Ｙ軸のベクトルを算出
	vy = VectorGaiseki( va, vx ) ;

	// 新Ｚ軸のベクトルをセット
	vz = va ;

	// 各ベクトルの正規化
	VectorNormalize( &vx, &vx ) ;
	VectorNormalize( &vy, &vy ) ;
	VectorNormalize( &vz, &vz ) ;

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

int CreateLookAtMatrixRHD( MATRIX_D *Out, const VECTOR_D *Eye, const VECTOR_D *At, const VECTOR_D *Up )
{
	VECTOR_D va, vu, vx, vy, vz ;

	// 視点→注視点のベクトルを得る
	va = VectorSaD( *Eye, *At ) ;

	// 視点に垂直なベクトルを得る
	vu = *Up ;

	// 新Ｘ軸のベクトルを算出
	vx = VectorGaisekiD( vu, va ) ;

	// 新Ｙ軸のベクトルを算出
	vy = VectorGaisekiD( va, vx ) ;

	// 新Ｚ軸のベクトルをセット
	vz = va ;

	// 各ベクトルの正規化
	VectorNormalizeD( &vx, &vx ) ;
	VectorNormalizeD( &vy, &vy ) ;
	VectorNormalizeD( &vz, &vz ) ;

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

int CreatePerspectiveFovMatrix( MATRIX *Out, float fov, float zn, float zf, float aspect  )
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

int CreatePerspectiveFovMatrixD( MATRIX_D *Out, double fov, double zn, double zf, double aspect  )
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

int CreatePerspectiveFovMatrixRH( MATRIX *Out, float fov, float zn, float zf, float aspect )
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

int CreatePerspectiveFovMatrixRHD( MATRIX_D *Out, double fov, double zn, double zf, double aspect )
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

int CreateOrthoMatrix( MATRIX *Out, float size, float zn, float zf, float aspect )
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

int CreateOrthoMatrixD( MATRIX_D *Out, double size, double zn, double zf, double aspect )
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

int CreateOrthoMatrixRH( MATRIX *Out, float size, float zn, float zf, float aspect )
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

int CreateOrthoMatrixRHD( MATRIX_D *Out, double size, double zn, double zf, double aspect )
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

int CreateRotationXMatrix( MATRIX *Out, float Angle )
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

int CreateRotationXMatrixD( MATRIX_D *Out, double Angle )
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

int CreateRotationYMatrix( MATRIX *Out, float Angle )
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

int CreateRotationYMatrixD( MATRIX_D *Out, double Angle )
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

int CreateRotationZMatrix( MATRIX *Out, float Angle )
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

int CreateRotationZMatrixD( MATRIX_D *Out, double Angle )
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

int CreateRotationXYZMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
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

int CreateRotationXYZMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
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

int CreateRotationXZYMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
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

int CreateRotationXZYMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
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

int CreateRotationYXZMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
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

int CreateRotationYXZMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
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

int CreateRotationYZXMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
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

int CreateRotationYZXMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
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

int CreateRotationZXYMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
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

int CreateRotationZXYMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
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

int CreateRotationZYXMatrix( MATRIX *Out, float XRot, float YRot, float ZRot )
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

int CreateRotationZYXMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot )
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

int GetMatrixXYZRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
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

int GetMatrixXYZRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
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

int GetMatrixXZYRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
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

int GetMatrixXZYRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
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

int GetMatrixYXZRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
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

int GetMatrixYXZRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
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

int GetMatrixYZXRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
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

int GetMatrixYZXRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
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

int GetMatrixZXYRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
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

int GetMatrixZXYRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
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

int GetMatrixZYXRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot )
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

int GetMatrixZYXRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot )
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
