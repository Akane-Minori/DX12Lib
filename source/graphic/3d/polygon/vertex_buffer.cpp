// 頂点バッファとインデックスバッファの管理( 本家の NS_CreateVertexBuffer 等と同じ戻り値 )

#include "polygon.h"
#include "vertex_buffer_internal.h"
#include "../../../system/handle/handle.h"

#include <cstdlib>
#include <cstring>
#include <windows.h>

namespace
{
	// 本家と同じ最大数
	const int VERTEX_BUFFER_MAX_NUM = 16384;
	const int INDEX_BUFFER_MAX_NUM = 16384;

	HandleTable *VertexTable() { return HandleManager_GetTable(DX_HANDLETYPE_VERTEX_BUFFER); }
	HandleTable *IndexTable() { return HandleManager_GetTable(DX_HANDLETYPE_INDEX_BUFFER); }

	VertexBufferData *Find(HandleTable *Table, int Handle)
	{
		return reinterpret_cast<VertexBufferData *>(HandleTable_Find(Table, Handle));
	}

	int Terminate(HandleInfo *Info)
	{
		std::free(reinterpret_cast<VertexBufferData *>(Info)->Buffer);
		return 0;
	}

	int Create(HandleTable *Table, int Num, int Type, int UnitSize)
	{
		if (Num <= 0 || (size_t)Num > (size_t)0x7fffffff / UnitSize) return -1;
		const int handle = HandleTable_Add(Table, FALSE, -1);
		VertexBufferData *data = Find(Table, handle);
		if (data == nullptr) return -1;
		data->Type = Type;
		data->Num = Num;
		data->UnitSize = UnitSize;
		data->Buffer = static_cast<unsigned char *>(std::calloc(Num, UnitSize));
		if (data->Buffer == nullptr)
		{
			HandleTable_Sub(Table, handle, FALSE, FALSE);
			return -1;
		}
		return handle;
	}

	int Delete(HandleTable *Table, int Handle)
	{
		if (Find(Table, Handle) == nullptr) return -1;
		return HandleTable_Sub(Table, Handle, FALSE, FALSE);
	}

	bool InRange(const VertexBufferData *Data, int Start, int Num)
	{
		return Data != nullptr && Start >= 0 && Num >= 0 && Num <= Data->Num - Start;
	}

	int SetData(VertexBufferData *Data, int SetIndex, const void *Source, int Num)
	{
		if (!InRange(Data, SetIndex, Num) || Source == nullptr) return -1;
		std::memcpy(Data->Buffer + (size_t)SetIndex * Data->UnitSize, Source, (size_t)Num * Data->UnitSize);
		return 0;
	}
}

VertexBufferData *VertexBuffer_Find(int VertexBufHandle) { return Find(VertexTable(), VertexBufHandle); }
VertexBufferData *IndexBuffer_Find(int IndexBufHandle) { return Find(IndexTable(), IndexBufHandle); }

int VertexBuffer_Initialize()
{
	if (HandleTable_Initialize(VertexTable(), DX_HANDLETYPE_VERTEX_BUFFER, sizeof(VertexBufferData), VERTEX_BUFFER_MAX_NUM,
		nullptr, Terminate, nullptr, "VertexBuffer") == -1) return -1;
	return HandleTable_Initialize(IndexTable(), DX_HANDLETYPE_INDEX_BUFFER, sizeof(VertexBufferData), INDEX_BUFFER_MAX_NUM,
		nullptr, Terminate, nullptr, "IndexBuffer");
}

void VertexBuffer_Terminate()
{
	HandleTable_Terminate(VertexTable());
	HandleTable_Terminate(IndexTable());
}

// シェーダー用の頂点( DX_VERTEX_TYPE_SHADER_3D )は、ToShader 系を作るときに対応する
int CreateVertexBuffer(int VertexNum, int VertexType)
{
	if (VertexType != DX_VERTEX_TYPE_NORMAL_3D) return -1;
	return Create(VertexTable(), VertexNum, VertexType, (int)sizeof(VERTEX3D));
}

int DeleteVertexBuffer(int VertexBufHandle) { return Delete(VertexTable(), VertexBufHandle); }

int InitVertexBuffer(void) { return HandleTable_SubAll(VertexTable(), nullptr); }

int SetVertexBufferData(int SetIndex, const void *VertexData, int VertexNum, int VertexBufHandle)
{
	return SetData(VertexBuffer_Find(VertexBufHandle), SetIndex, VertexData, VertexNum);
}

void *GetBufferVertexBuffer(int VertexBufHandle)
{
	VertexBufferData *data = VertexBuffer_Find(VertexBufHandle);
	return data != nullptr ? data->Buffer : nullptr;
}

// 描くときに毎回 CPU 側の中身を読むので、範囲の確認だけ
int UpdateVertexBuffer(int VertexBufHandle, int UpdateStartIndex, int UpdateVertexNum)
{
	return InRange(VertexBuffer_Find(VertexBufHandle), UpdateStartIndex, UpdateVertexNum) ? 0 : -1;
}

int CreateIndexBuffer(int IndexNum, int IndexType)
{
	if (IndexType != DX_INDEX_TYPE_16BIT && IndexType != DX_INDEX_TYPE_32BIT) return -1;
	return Create(IndexTable(), IndexNum, IndexType, IndexType == DX_INDEX_TYPE_16BIT ? 2 : 4);
}

int DeleteIndexBuffer(int IndexBufHandle) { return Delete(IndexTable(), IndexBufHandle); }

int InitIndexBuffer(void) { return HandleTable_SubAll(IndexTable(), nullptr); }

int SetIndexBufferData(int SetIndex, const void *IndexData, int IndexNum, int IndexBufHandle)
{
	return SetData(IndexBuffer_Find(IndexBufHandle), SetIndex, IndexData, IndexNum);
}

void *GetBufferIndexBuffer(int IndexBufHandle)
{
	VertexBufferData *data = IndexBuffer_Find(IndexBufHandle);
	return data != nullptr ? data->Buffer : nullptr;
}

int UpdateIndexBuffer(int IndexBufHandle, int UpdateStartIndex, int UpdateIndexNum)
{
	return InRange(IndexBuffer_Find(IndexBufHandle), UpdateStartIndex, UpdateIndexNum) ? 0 : -1;
}
