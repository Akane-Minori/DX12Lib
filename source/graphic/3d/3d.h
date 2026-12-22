#pragma once

#include "../../system/types.h"
#include "camera/camera.h"

struct VERTEX3D
{
    // 座標
    VECTOR pos;
    // 法線
    VECTOR norm;
    // ディフューズカラー
    COLOR_U8 dif;
    // スペキュラカラー
    COLOR_U8 spc;
    // テクスチャ座標
    float u, v;
};
