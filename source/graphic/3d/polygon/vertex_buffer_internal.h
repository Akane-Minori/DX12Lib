#pragma once

#include "../../../system/handle/handle_internal.h"

// 頂点バッファとインデックスバッファ。中身は CPU 側に持ち、描くときに DrawPrimitive3D と同じ経路へ流す
struct VertexBufferData
{
	HandleInfo Info;
	int Type;			// DX_VERTEX_TYPE_NORMAL_3D 等( インデックスは DX_INDEX_TYPE_16BIT 等 )
	int Num;
	int UnitSize;
	unsigned char *Buffer;
};

// 無効なハンドルなら nullptr
VertexBufferData *VertexBuffer_Find(int VertexBufHandle);
VertexBufferData *IndexBuffer_Find(int IndexBufHandle);

int VertexBuffer_Initialize();		// DX12Lib_Init から呼ぶ
void VertexBuffer_Terminate();		// DX12Lib_End から呼ぶ
