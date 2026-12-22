#pragma once

// 算術演算( 本家の DxMath 部分。VECTOR、MATRIX の計算 )
// 本家と同じ値になるように、足す順、掛ける順を変えない。速くするため、小さい関数は inline にしている。
// 3D だけでなく、サウンドなどでも使うので、system に置く。

#include <cmath>
#include <cstring>
#include <emmintrin.h>
#include "../types.h"

// ------------------------------------------------------------------------------------------------
// ベクトル( 本家 DxLib.h の __inline と同じ )
// ------------------------------------------------------------------------------------------------
inline VECTOR VGet(float x, float y, float z)
{
	VECTOR Result;
	Result.x = x;
	Result.y = y;
	Result.z = z;
	return Result;
}

inline VECTOR VAdd(const VECTOR& In1, const VECTOR& In2)
{
	VECTOR Result;
	Result.x = In1.x + In2.x;
	Result.y = In1.y + In2.y;
	Result.z = In1.z + In2.z;
	return Result;
}

inline VECTOR VSub(const VECTOR& In1, const VECTOR& In2)
{
	VECTOR Result;
	Result.x = In1.x - In2.x;
	Result.y = In1.y - In2.y;
	Result.z = In1.z - In2.z;
	return Result;
}

inline float VDot(const VECTOR& In1, const VECTOR& In2)
{
	return In1.x * In2.x + In1.y * In2.y + In1.z * In2.z;
}

inline VECTOR VCross(const VECTOR& In1, const VECTOR& In2)
{
	VECTOR Result;
	Result.x = In1.y * In2.z - In1.z * In2.y;
	Result.y = In1.z * In2.x - In1.x * In2.z;
	Result.z = In1.x * In2.y - In1.y * In2.x;
	return Result;
}

inline VECTOR VScale(const VECTOR& In, float Scale)
{
	VECTOR Result;
	Result.x = In.x * Scale;
	Result.y = In.y * Scale;
	Result.z = In.z * Scale;
	return Result;
}

inline float VSquareSize(const VECTOR& In)
{
	return In.x * In.x + In.y * In.y + In.z * In.z;
}

// 行列を使った座標変換
inline VECTOR VTransform(const VECTOR& InV, const MATRIX& InM)
{
	VECTOR Result;
	Result.x = InV.x * InM.m[0][0] + InV.y * InM.m[1][0] + InV.z * InM.m[2][0] + InM.m[3][0];
	Result.y = InV.x * InM.m[0][1] + InV.y * InM.m[1][1] + InV.z * InM.m[2][1] + InM.m[3][1];
	Result.z = InV.x * InM.m[0][2] + InV.y * InM.m[1][2] + InV.z * InM.m[2][2] + InM.m[3][2];
	return Result;
}

// 行列を使った座標変換( スケーリング＋回転成分のみ )
inline VECTOR VTransformSR(const VECTOR& InV, const MATRIX& InM)
{
	VECTOR Result;
	Result.x = InV.x * InM.m[0][0] + InV.y * InM.m[1][0] + InV.z * InM.m[2][0];
	Result.y = InV.x * InM.m[0][1] + InV.y * InM.m[1][1] + InV.z * InM.m[2][1];
	Result.z = InV.x * InM.m[0][2] + InV.y * InM.m[1][2] + InV.z * InM.m[2][2];
	return Result;
}

// ベクトルの正規化( 本家と同じ：長さが小さすぎるときは (-1,-1,-1) )
inline VECTOR VNorm(VECTOR In)
{
	float Square = In.x * In.x + In.y * In.y + In.z * In.z;
	if (Square < 0.0000001f)
	{
		return VGet(-1.0f, -1.0f, -1.0f);
	}

	float Size = sqrtf(Square);
	VECTOR Result = { In.x / Size, In.y / Size, In.z / Size };
	return Result;
}

// ベクトルのサイズ( 本家と同じ：小さすぎるときは 0 )
inline float VSize(VECTOR In)
{
	float Square = In.x * In.x + In.y * In.y + In.z * In.z;
	return Square < 0.0000001f ? 0.0f : sqrtf(Square);
}

// ------------------------------------------------------------------------------------------------
// 行列
// ------------------------------------------------------------------------------------------------
inline MATRIX MGetIdent(void)
{
	MATRIX Result =
	{
		{
			{ 1.0f, 0.0f, 0.0f, 0.0f },
			{ 0.0f, 1.0f, 0.0f, 0.0f },
			{ 0.0f, 0.0f, 1.0f, 0.0f },
			{ 0.0f, 0.0f, 0.0f, 1.0f }
		}
	};
	return Result;
}

inline MATRIX MGetScale(VECTOR Scale)
{
	MATRIX Result =
	{
		{
			{ Scale.x,    0.0f,    0.0f, 0.0f },
			{    0.0f, Scale.y,    0.0f, 0.0f },
			{    0.0f,    0.0f, Scale.z, 0.0f },
			{    0.0f,    0.0f,    0.0f, 1.0f }
		}
	};
	return Result;
}

inline MATRIX MGetTranslate(VECTOR Trans)
{
	MATRIX Result =
	{
		{
			{ 1.0f, 0.0f, 0.0f, 0.0f },
			{ 0.0f, 1.0f, 0.0f, 0.0f },
			{ 0.0f, 0.0f, 1.0f, 0.0f },
			{ Trans.x, Trans.y, Trans.z, 1.0f }
		}
	};
	return Result;
}

// 指定の３軸ローカルのベクトルを基本軸上のベクトルに変換する行列
inline MATRIX MGetAxis1(VECTOR XAxis, VECTOR YAxis, VECTOR ZAxis, VECTOR Pos)
{
	MATRIX Result =
	{
		{
			{ XAxis.x, XAxis.y, XAxis.z, 0.0f },
			{ YAxis.x, YAxis.y, YAxis.z, 0.0f },
			{ ZAxis.x, ZAxis.y, ZAxis.z, 0.0f },
			{ Pos.x,   Pos.y,   Pos.z,   1.0f },
		}
	};
	return Result;
}

// 基本軸上のベクトルを指定の３軸上に投影したベクトルに変換する行列
inline MATRIX MGetAxis2(VECTOR XAxis, VECTOR YAxis, VECTOR ZAxis, VECTOR Pos)
{
	MATRIX Result =
	{
		{
			{ XAxis.x, YAxis.x, ZAxis.x, 0.0f },
			{ XAxis.y, YAxis.y, ZAxis.y, 0.0f },
			{ XAxis.z, YAxis.z, ZAxis.z, 0.0f },
			{
				-(Pos.x * XAxis.x + Pos.y * XAxis.y + Pos.z * XAxis.z),
				-(Pos.x * YAxis.x + Pos.y * YAxis.y + Pos.z * YAxis.z),
				-(Pos.x * ZAxis.x + Pos.y * ZAxis.y + Pos.z * ZAxis.z), 1.0f
			}
		}
	};
	return Result;
}

inline MATRIX MAdd(MATRIX In1, MATRIX In2)
{
	MATRIX Result;
	for (int i = 0; i < 4; i++)
	{
		_mm_storeu_ps(Result.m[i], _mm_add_ps(_mm_loadu_ps(In1.m[i]), _mm_loadu_ps(In2.m[i])));
	}
	return Result;
}

inline MATRIX MScale(MATRIX InM, float Scale)
{
	MATRIX Result;
	__m128 s = _mm_set1_ps(Scale);
	for (int i = 0; i < 4; i++)
	{
		_mm_storeu_ps(Result.m[i], _mm_mul_ps(_mm_loadu_ps(InM.m[i]), s));
	}
	return Result;
}

inline MATRIX MTranspose(MATRIX InM)
{
	MATRIX Result;
	__m128 r0 = _mm_loadu_ps(InM.m[0]);
	__m128 r1 = _mm_loadu_ps(InM.m[1]);
	__m128 r2 = _mm_loadu_ps(InM.m[2]);
	__m128 r3 = _mm_loadu_ps(InM.m[3]);
	_MM_TRANSPOSE4_PS(r0, r1, r2, r3);
	_mm_storeu_ps(Result.m[0], r0);
	_mm_storeu_ps(Result.m[1], r1);
	_mm_storeu_ps(Result.m[2], r2);
	_mm_storeu_ps(Result.m[3], r3);
	return Result;
}

// 行列の乗算( 本家と同じ値：各成分を ((a0*b0 + a1*b1) + a2*b2) + a3*b3 の順で足す。FMA は使わない )
inline MATRIX MMult(MATRIX In1, MATRIX In2)
{
	MATRIX Result;
	__m128 b0 = _mm_loadu_ps(In2.m[0]);
	__m128 b1 = _mm_loadu_ps(In2.m[1]);
	__m128 b2 = _mm_loadu_ps(In2.m[2]);
	__m128 b3 = _mm_loadu_ps(In2.m[3]);
	for (int i = 0; i < 4; i++)
	{
		__m128 r = _mm_mul_ps(_mm_set1_ps(In1.m[i][0]), b0);
		r = _mm_add_ps(r, _mm_mul_ps(_mm_set1_ps(In1.m[i][1]), b1));
		r = _mm_add_ps(r, _mm_mul_ps(_mm_set1_ps(In1.m[i][2]), b2));
		r = _mm_add_ps(r, _mm_mul_ps(_mm_set1_ps(In1.m[i][3]), b3));
		_mm_storeu_ps(Result.m[i], r);
	}
	return Result;
}

// 回転行列( 本家は float の sin、cos を double で計算して float に戻す )
inline MATRIX MGetRotX(float XAxisRotate)
{
	float Sin = (float)sin((double)XAxisRotate);
	float Cos = (float)cos((double)XAxisRotate);
	MATRIX Result =
	{
		{
			{ 1.0f, 0.0f, 0.0f, 0.0f },
			{ 0.0f,  Cos,  Sin, 0.0f },
			{ 0.0f, -Sin,  Cos, 0.0f },
			{ 0.0f, 0.0f, 0.0f, 1.0f }
		}
	};
	return Result;
}

inline MATRIX MGetRotY(float YAxisRotate)
{
	float Sin = (float)sin((double)YAxisRotate);
	float Cos = (float)cos((double)YAxisRotate);
	MATRIX Result =
	{
		{
			{  Cos, 0.0f, -Sin, 0.0f },
			{ 0.0f, 1.0f, 0.0f, 0.0f },
			{  Sin, 0.0f,  Cos, 0.0f },
			{ 0.0f, 0.0f, 0.0f, 1.0f }
		}
	};
	return Result;
}

inline MATRIX MGetRotZ(float ZAxisRotate)
{
	float Sin = (float)sin((double)ZAxisRotate);
	float Cos = (float)cos((double)ZAxisRotate);
	MATRIX Result =
	{
		{
			{  Cos,  Sin, 0.0f, 0.0f },
			{ -Sin,  Cos, 0.0f, 0.0f },
			{ 0.0f, 0.0f, 1.0f, 0.0f },
			{ 0.0f, 0.0f, 0.0f, 1.0f }
		}
	};
	return Result;
}

// ------------------------------------------------------------------------------------------------
// double 版、ポインタを渡す版( 本家 DxMath.cpp の式のまま。小さいもの )
// ------------------------------------------------------------------------------------------------
inline int VectorConvertFtoD( VECTOR_D *Out, const VECTOR   *In )
{
	Out->x = In->x ;
	Out->y = In->y ;
	Out->z = In->z ;

	return 0 ;
}

inline int VectorConvertDtoF( VECTOR   *Out, const VECTOR_D *In )
{
	Out->x = ( float )In->x ;
	Out->y = ( float )In->y ;
	Out->z = ( float )In->z ;

	return 0 ;
}

inline int VectorScale( VECTOR *Out, const VECTOR *In, float Scale )
{
	Out->x = In->x * Scale ;
	Out->y = In->y * Scale ;
	Out->z = In->z * Scale ;

	// 終了
	return 0 ;
}

inline int VectorScaleD( VECTOR_D *Out, const VECTOR_D *In, double Scale )
{
	Out->x = In->x * Scale ;
	Out->y = In->y * Scale ;
	Out->z = In->z * Scale ;

	// 終了
	return 0 ;
}

inline int VectorMultiply( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 )
{
	Out->x = In1->x * In2->x ;
	Out->y = In1->y * In2->y ;
	Out->z = In1->z * In2->z ;

	// 終了
	return 0 ;
}

inline int VectorMultiplyD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 )
{
	Out->x = In1->x * In2->x ;
	Out->y = In1->y * In2->y ;
	Out->z = In1->z * In2->z ;

	// 終了
	return 0 ;
}

inline int VectorSub( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 ) 
{
	Out->x = In1->x - In2->x ;
	Out->y = In1->y - In2->y ;
	Out->z = In1->z - In2->z ;

	// 終了
	return 0 ;
}

inline int VectorSubD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 ) 
{
	Out->x = In1->x - In2->x ;
	Out->y = In1->y - In2->y ;
	Out->z = In1->z - In2->z ;

	// 終了
	return 0 ;
}

inline int VectorAdd( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 )
{
	Out->x = In1->x + In2->x ;
	Out->y = In1->y + In2->y ;
	Out->z = In1->z + In2->z ;

	// 終了
	return 0 ;
}

inline int VectorAddD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 )
{
	Out->x = In1->x + In2->x ;
	Out->y = In1->y + In2->y ;
	Out->z = In1->z + In2->z ;

	// 終了
	return 0 ;
}

inline int VectorOuterProduct( VECTOR *Out, const VECTOR *In1, const VECTOR *In2 )
{
	VECTOR in1 = *In1 ;
	VECTOR in2 = *In2 ;
	
	Out->x = in1.y * in2.z - in1.z * in2.y ;
	Out->y = in1.z * in2.x - in1.x * in2.z ;
	Out->z = in1.x * in2.y - in1.y * in2.x ;
	
	// 終了
	return 0 ;
}

inline int VectorOuterProductD( VECTOR_D *Out, const VECTOR_D *In1, const VECTOR_D *In2 )
{
	VECTOR_D in1 = *In1 ;
	VECTOR_D in2 = *In2 ;
	
	Out->x = in1.y * in2.z - in1.z * in2.y ;
	Out->y = in1.z * in2.x - in1.x * in2.z ;
	Out->z = in1.x * in2.y - in1.y * in2.x ;
	
	// 終了
	return 0 ;
}

inline float VectorInnerProduct( const VECTOR *In1, const VECTOR *In2 )
{
	return In1->x * In2->x + In1->y * In2->y + In1->z * In2->z ;
}

inline double VectorInnerProductD( const VECTOR_D *In1, const VECTOR_D *In2 )
{
	return In1->x * In2->x + In1->y * In2->y + In1->z * In2->z ;
}

inline int VectorTransform( VECTOR *Out, const VECTOR *InVec, const MATRIX *InMatrix )
{
	VECTOR InV = *InVec ;

	Out->x = InV.x * InMatrix->m[0][0] + InV.y * InMatrix->m[1][0] + InV.z * InMatrix->m[2][0] + InMatrix->m[3][0] ;
	Out->y = InV.x * InMatrix->m[0][1] + InV.y * InMatrix->m[1][1] + InV.z * InMatrix->m[2][1] + InMatrix->m[3][1] ;
	Out->z = InV.x * InMatrix->m[0][2] + InV.y * InMatrix->m[1][2] + InV.z * InMatrix->m[2][2] + InMatrix->m[3][2] ;

	return 0 ;
}

inline int VectorTransformD( VECTOR_D *Out, const VECTOR_D *InVec, const MATRIX_D *InMatrix )
{
	VECTOR_D InV = *InVec ;

	Out->x = InV.x * InMatrix->m[0][0] + InV.y * InMatrix->m[1][0] + InV.z * InMatrix->m[2][0] + InMatrix->m[3][0] ;
	Out->y = InV.x * InMatrix->m[0][1] + InV.y * InMatrix->m[1][1] + InV.z * InMatrix->m[2][1] + InMatrix->m[3][1] ;
	Out->z = InV.x * InMatrix->m[0][2] + InV.y * InMatrix->m[1][2] + InV.z * InMatrix->m[2][2] + InMatrix->m[3][2] ;

	return 0 ;
}

inline int VectorTransformSR( VECTOR *Out, const VECTOR *InVec, const MATRIX *InMatrix )
{
	VECTOR InV = *InVec ;

	Out->x = InV.x * InMatrix->m[0][0] + InV.y * InMatrix->m[1][0] + InV.z * InMatrix->m[2][0] ;
	Out->y = InV.x * InMatrix->m[0][1] + InV.y * InMatrix->m[1][1] + InV.z * InMatrix->m[2][1] ;
	Out->z = InV.x * InMatrix->m[0][2] + InV.y * InMatrix->m[1][2] + InV.z * InMatrix->m[2][2] ;

	return 0 ;
}

inline int VectorTransformSRD( VECTOR_D *Out, const VECTOR_D *InVec, const MATRIX_D *InMatrix )
{
	VECTOR_D InV = *InVec ;

	Out->x = InV.x * InMatrix->m[0][0] + InV.y * InMatrix->m[1][0] + InV.z * InMatrix->m[2][0] ;
	Out->y = InV.x * InMatrix->m[0][1] + InV.y * InMatrix->m[1][1] + InV.z * InMatrix->m[2][1] ;
	Out->z = InV.x * InMatrix->m[0][2] + InV.y * InMatrix->m[1][2] + InV.z * InMatrix->m[2][2] ;

	return 0 ;
}

inline int VectorTransform4( VECTOR *Out, float *V4Out, const VECTOR *InVec, const float *V4In, const MATRIX *InMatrix )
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

inline int VectorTransform4D( VECTOR_D *Out, double *V4Out, const VECTOR_D *InVec, const double *V4In, const MATRIX_D *InMatrix )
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

inline MATRIX_D MGetIdentD( void )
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

inline MATRIX_D MMultD( MATRIX_D In1, MATRIX_D In2 )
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

inline MATRIX_D MScaleD( MATRIX_D InM, double Scale )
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

inline MATRIX_D MAddD( MATRIX_D In1, MATRIX_D In2 )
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

inline MATRIX_D MGetScaleD( VECTOR_D Scale )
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

inline MATRIX_D MGetTranslateD( VECTOR_D Trans )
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

inline MATRIX_D MGetAxis1D( VECTOR_D XAxis, VECTOR_D YAxis, VECTOR_D ZAxis, VECTOR_D Pos )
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

inline MATRIX_D MGetAxis2D( VECTOR_D XAxis, VECTOR_D YAxis, VECTOR_D ZAxis, VECTOR_D Pos )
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

inline MATRIX_D MTransposeD( MATRIX_D InM )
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

inline MATRIX MGetRotElem( MATRIX InM )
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

inline MATRIX_D MGetRotElemD( MATRIX_D InM )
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

inline int ConvertMatrixFtoD( MATRIX_D *Out, const MATRIX *In )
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

inline int ConvertMatrixDtoF( MATRIX *Out, const MATRIX_D *In )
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

inline int CreateIdentityMatrix( MATRIX *Out )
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

inline int CreateIdentityMatrixD( MATRIX_D *Out )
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

inline int CreateMultiplyMatrix( MATRIX *Out, const MATRIX *In1, const MATRIX *In2 )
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

inline int CreateMultiplyMatrixD( MATRIX_D *Out, const MATRIX_D *In1, const MATRIX_D *In2 )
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

inline int CreateScalingMatrix( MATRIX *Out, float sx, float sy, float sz )
{
	std::memset( Out, 0, sizeof( MATRIX ) ) ;

	Out->m[0][0] = sx ;
	Out->m[1][1] = sy ;
	Out->m[2][2] = sz ;
	Out->m[3][3] = 1.0f ;

	// 終了
	return 0 ;
}

inline int CreateScalingMatrixD( MATRIX_D *Out, double sx, double sy, double sz )
{
	std::memset( Out, 0, sizeof( MATRIX_D ) ) ;

	Out->m[0][0] = sx ;
	Out->m[1][1] = sy ;
	Out->m[2][2] = sz ;
	Out->m[3][3] = 1.0 ;

	// 終了
	return 0 ;
}

inline int CreateTranslationMatrix( MATRIX *Out, float x, float y, float z )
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

inline int CreateTranslationMatrixD( MATRIX_D *Out, double x, double y, double z )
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

inline int CreateTransposeMatrix( MATRIX *Out, const MATRIX *In )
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

inline int CreateTransposeMatrixD( MATRIX_D *Out, const MATRIX_D *In )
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

inline int CreateInverseMatrixD( MATRIX_D *Out, const MATRIX_D *In )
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

inline int CreateViewportMatrix( MATRIX *Out, float CenterX, float CenterY, float Width, float Height )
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

inline int CreateViewportMatrixD( MATRIX_D *Out, double CenterX, double CenterY, double Width, double Height )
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

// ------------------------------------------------------------------------------------------------
// math.cpp にあるもの
// ------------------------------------------------------------------------------------------------
float  VCos(VECTOR In1, VECTOR In2);
float  VRad(VECTOR In1, VECTOR In2);
MATRIX MGetRotAxis(VECTOR RotateAxis, float Rotate);
MATRIX MGetRotVec2(VECTOR In1, VECTOR In2);
int    CreateInverseMatrix(MATRIX* Out, const MATRIX* In);
MATRIX MInverse(MATRIX InM);

// ここから下は、double 版、ポインタを渡す版
int VectorNormalize( VECTOR *Out, const VECTOR *In );
int VectorNormalizeD( VECTOR_D *Out, const VECTOR_D *In );
int VectorRotationX( VECTOR *Out, const VECTOR *In, double Angle );
int VectorRotationXD( VECTOR_D *Out, const VECTOR_D *In, double Angle );
int VectorRotationY( VECTOR *Out, const VECTOR *In, double Angle );
int VectorRotationYD( VECTOR_D *Out, const VECTOR_D *In, double Angle );
int VectorRotationZ( VECTOR *Out, const VECTOR *In, double Angle );
int VectorRotationZD( VECTOR_D *Out, const VECTOR_D *In, double Angle );
MATRIX_D MGetRotXD( double XAxisRotate );
MATRIX_D MGetRotYD( double YAxisRotate );
MATRIX_D MGetRotZD( double ZAxisRotate );
MATRIX_D MGetRotAxisD( VECTOR_D RotateAxis, double Rotate );
MATRIX_D MGetRotVec2D( VECTOR_D In1, VECTOR_D In2 );
MATRIX_D MInverseD( MATRIX_D InM );
VECTOR MGetSize( MATRIX InM );
VECTOR_D MGetSizeD( MATRIX_D InM );
int CreateLookAtMatrix( MATRIX *Out, const VECTOR *Eye, const VECTOR *At, const VECTOR *Up );
int CreateLookAtMatrixD( MATRIX_D *Out, const VECTOR_D *Eye, const VECTOR_D *At, const VECTOR_D *Up );
int CreateLookAtMatrix2( MATRIX *Out, const VECTOR *Eye, double XZAngle, double Oira );
int CreateLookAtMatrix2D( MATRIX_D *Out, const VECTOR_D *Eye, double XZAngle, double Oira );
int CreateLookAtMatrixRH( MATRIX *Out, const VECTOR *Eye, const VECTOR *At, const VECTOR *Up );
int CreateLookAtMatrixRHD( MATRIX_D *Out, const VECTOR_D *Eye, const VECTOR_D *At, const VECTOR_D *Up );
int CreatePerspectiveFovMatrix( MATRIX *Out, float fov, float zn, float zf, float aspect = -1.0f );
int CreatePerspectiveFovMatrixD( MATRIX_D *Out, double fov, double zn, double zf, double aspect = -1.0 );
int CreatePerspectiveFovMatrixRH( MATRIX *Out, float fov, float zn, float zf, float aspect = -1.0f );
int CreatePerspectiveFovMatrixRHD( MATRIX_D *Out, double fov, double zn, double zf, double aspect = -1.0 );
int CreateOrthoMatrix( MATRIX *Out, float size, float zn, float zf, float aspect = -1.0f );
int CreateOrthoMatrixD( MATRIX_D *Out, double size, double zn, double zf, double aspect = -1.0 );
int CreateOrthoMatrixRH( MATRIX *Out, float size, float zn, float zf, float aspect = -1.0f );
int CreateOrthoMatrixRHD( MATRIX_D *Out, double size, double zn, double zf, double aspect = -1.0 );
int CreateRotationXMatrix( MATRIX *Out, float Angle );
int CreateRotationXMatrixD( MATRIX_D *Out, double Angle );
int CreateRotationYMatrix( MATRIX *Out, float Angle );
int CreateRotationYMatrixD( MATRIX_D *Out, double Angle );
int CreateRotationZMatrix( MATRIX *Out, float Angle );
int CreateRotationZMatrixD( MATRIX_D *Out, double Angle );
int CreateRotationXYZMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int CreateRotationXYZMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int CreateRotationXZYMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int CreateRotationXZYMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int CreateRotationYXZMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int CreateRotationYXZMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int CreateRotationYZXMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int CreateRotationYZXMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int CreateRotationZXYMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int CreateRotationZXYMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int CreateRotationZYXMatrix( MATRIX *Out, float XRot, float YRot, float ZRot );
int CreateRotationZYXMatrixD( MATRIX_D *Out, double XRot, double YRot, double ZRot );
int GetMatrixXYZRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int GetMatrixXYZRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int GetMatrixXZYRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int GetMatrixXZYRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int GetMatrixYXZRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int GetMatrixYXZRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int GetMatrixYZXRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int GetMatrixYZXRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int GetMatrixZXYRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int GetMatrixZXYRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );
int GetMatrixZYXRotation( const MATRIX *In, float *OutXRot, float *OutYRot, float *OutZRot );
int GetMatrixZYXRotationD( const MATRIX_D *In, double *OutXRot, double *OutYRot, double *OutZRot );

// 射影行列の aspect を省略したときに使う画面の大きさ( 本家の SetMathScreenSize。ライブラリの内部用 )
void SetMathScreenSize(int SizeX, int SizeY);
