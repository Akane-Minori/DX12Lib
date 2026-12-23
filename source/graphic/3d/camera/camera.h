#pragma once

// 3D のカメラと、変換行列の関数( 本家の DxGraphics の式のまま )

#include "../../../system/types.h"

#define DX_CAMERACLIP_LEFT		(0x01)
#define DX_CAMERACLIP_RIGHT		(0x02)
#define DX_CAMERACLIP_BOTTOM	(0x04)
#define DX_CAMERACLIP_TOP		(0x08)
#define DX_CAMERACLIP_BACK		(0x10)
#define DX_CAMERACLIP_FRONT		(0x20)

int SetCameraNearFar( float Near, float Far );
int SetCameraPositionAndTarget_UpVecY( VECTOR Position, VECTOR Target );
int SetCameraPositionAndTargetAndUpVec( VECTOR Position, VECTOR Target, VECTOR Up );
int SetCameraPositionAndAngle( VECTOR Position, float VRotate, float HRotate, float TRotate );
int SetCameraViewMatrix( MATRIX ViewMatrix );
int SetupCamera_Perspective( float Fov );
int SetupCamera_Ortho( float Size );
int SetupCamera_ProjectionMatrix( MATRIX ProjectionMatrix );
int SetCameraDotAspect( float DotAspect );
VECTOR ConvWorldPosToScreenPos( VECTOR WorldPos );
VECTOR ConvScreenPosToWorldPos( VECTOR ScreenPos );
int SetCameraScreenCenter( float x, float y );
int CheckCameraViewClip( VECTOR CheckPos );
int CheckCameraViewClip_Box( VECTOR BoxPos1, VECTOR BoxPos2 );
MATRIX GetCameraViewMatrix( void );
MATRIX GetCameraProjectionMatrix( void );
float GetBillboardPixelSize( VECTOR WorldPos, float WorldSize );
double GetBillboardPixelSizeD( VECTOR_D WorldPos, double WorldSize );
int SetUseRightHandClippingProcess( int Flag );
int GetUseRightHandClippingProcess( void );
int SetDraw3DScale( float Scale );
int SetTransformToWorld( const MATRIX *Matrix );
int SetTransformToWorldD( const MATRIX_D *Matrix );
int GetTransformToWorldMatrix( MATRIX *MatBuf );
int GetTransformToWorldMatrixD( MATRIX_D *MatBuf );
int SetTransformToView( const MATRIX *Matrix );
int SetTransformToViewD( const MATRIX_D *Matrix );
int GetTransformToViewMatrix( MATRIX *MatBuf );
int GetTransformToViewMatrixD( MATRIX_D *MatBuf );
int SetTransformToProjection( const MATRIX *Matrix );
int SetTransformToProjectionD( const MATRIX_D *Matrix );
int GetTransformToProjectionMatrix( MATRIX *MatBuf );
int GetTransformToProjectionMatrixD( MATRIX_D *MatBuf );
int SetTransformToViewport( const MATRIX *Matrix );
int SetTransformToViewportD( const MATRIX_D *Matrix );
int GetTransformToViewportMatrix( MATRIX *MatBuf );
int GetTransformToViewportMatrixD( MATRIX_D *MatBuf );
int GetTransformToAPIViewportMatrix( MATRIX *MatBuf );
int GetTransformToAPIViewportMatrixD( MATRIX_D *MatBuf );
int SetDefTransformMatrix( void );
int GetTransformPosition( VECTOR *LocalPos, float *x, float *y );
int GetTransformPositionD( VECTOR_D *LocalPos, double *x, double *y );
int SetCameraNearFarD( double Near, double Far );
int SetCameraPositionAndTarget_UpVecYD( VECTOR_D Position, VECTOR_D Target );
int SetCameraPositionAndTargetAndUpVecD( VECTOR_D Position, VECTOR_D Target, VECTOR_D Up );
int SetCameraPositionAndAngleD( VECTOR_D Position, double VRotate, double HRotate, double TRotate );
int SetCameraViewMatrixD( MATRIX_D ViewMatrix );
int SetCameraScreenCenterD( double x, double y );
int SetupCamera_PerspectiveD( double Fov );
int SetupCamera_OrthoD( double Size );
int SetupCamera_ProjectionMatrixD( MATRIX_D ProjectionMatrix );
int SetCameraDotAspectD( double DotAspect );
int CheckCameraViewClipD( VECTOR_D CheckPos );
int CheckCameraViewClip_Dir( VECTOR CheckPos );
int CheckCameraViewClip_DirD( VECTOR_D CheckPos );
int CheckCameraViewClip_BoxD( VECTOR_D BoxPos1, VECTOR_D BoxPos2 );
float GetCameraNear( void );
double GetCameraNearD( void );
float GetCameraFar( void );
double GetCameraFarD( void );
VECTOR GetCameraPosition( void );
VECTOR_D GetCameraPositionD( void );
VECTOR GetCameraTarget( void );
VECTOR_D GetCameraTargetD( void );
VECTOR GetCameraUpVector( void );
VECTOR_D GetCameraUpVectorD( void );
VECTOR GetCameraDownVector( void );
VECTOR_D GetCameraDownVectorD( void );
VECTOR GetCameraRightVector( void );
VECTOR_D GetCameraRightVectorD( void );
VECTOR GetCameraLeftVector( void );
VECTOR_D GetCameraLeftVectorD( void );
VECTOR GetCameraFrontVector( void );
VECTOR_D GetCameraFrontVectorD( void );
VECTOR GetCameraBackVector( void );
VECTOR_D GetCameraBackVectorD( void );
float GetCameraAngleHRotate( void );
double GetCameraAngleHRotateD( void );
float GetCameraAngleVRotate( void );
double GetCameraAngleVRotateD( void );
float GetCameraAngleTRotate( void );
double GetCameraAngleTRotateD( void );
MATRIX_D GetCameraViewMatrixD( void );
MATRIX GetCameraBillboardMatrix( void );
MATRIX_D GetCameraBillboardMatrixD( void );
int GetCameraScreenCenter( float *x, float *y );
int GetCameraScreenCenterD( double *x, double *y );
float GetCameraFov( void );
double GetCameraFovD( void );
float GetCameraSize( void );
double GetCameraSizeD( void );
MATRIX_D GetCameraProjectionMatrixD( void );
float GetCameraDotAspect( void );
double GetCameraDotAspectD( void );
MATRIX GetCameraViewportMatrix( void );
MATRIX_D GetCameraViewportMatrixD( void );
MATRIX GetCameraAPIViewportMatrix( void );
MATRIX_D GetCameraAPIViewportMatrixD( void );
VECTOR ConvWorldPosToViewPos( VECTOR WorldPos );
VECTOR_D ConvWorldPosToViewPosD( VECTOR_D WorldPos );
VECTOR_D ConvWorldPosToScreenPosD( VECTOR_D WorldPos );
FLOAT4 ConvWorldPosToScreenPosPlusW( VECTOR WorldPos );
DOUBLE4 ConvWorldPosToScreenPosPlusWD( VECTOR_D WorldPos );
VECTOR_D ConvScreenPosToWorldPosD( VECTOR_D ScreenPos );
VECTOR ConvScreenPosToWorldPos_ZLinear( VECTOR ScreenPos );
VECTOR_D ConvScreenPosToWorldPos_ZLinearD( VECTOR_D ScreenPos );

// 2D 描画に使う変換行列( 画面の座標に掛ける )。Reset で初期状態に戻す
int SetTransformTo2D( const MATRIX *Matrix );
int SetTransformTo2DD( const MATRIX_D *Matrix );
int ResetTransformTo2D( void );

