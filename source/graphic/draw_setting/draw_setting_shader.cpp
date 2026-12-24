// ユーザーシェーダーのハンドル( 本家の Graphics_Shader_CreateHandle 系と SetUse～ )
// DX12 はシェーダーのオブジェクトを作らないので、バイトコードを持っておき、描くときに使う
#include "draw_setting.h"
#include "draw_setting_internal.h"
#include "../graphic_internal.h"
#include "../image/image_internal.h"
#include "../../sound/sound_internal.h"	// File_ReadWholeFile
#include "../../system/system.h"
#include "../../system/handle/async_loader_internal.h"

#include <cstring>
#include <string>

ShaderRenderInfo g_ShaderRenderInfo;

namespace
{
	std::map<std::tuple<int, int, int>, ShaderProgram> g_ShaderPrograms;	// SetUseVertexShader、SetUsePixelShader の組と 2D、3D
	std::map<int, ShaderProgram> g_PsoPrograms;								// LoadPSO 系
	int g_NextPsoHandle = 1;
	int g_UsePso = 0;
	std::vector<Microsoft::WRL::ComPtr<ID3D12PipelineState>> g_Retired[FrameSlotCount];	// DeletePSO した PSO( GPU が使い終わるまで持つ )

	bool CopyCode(int ShaderHandle, int ShaderType, std::vector<unsigned char>* Out)
	{
		const ShaderData* shader = Shader_Find(ShaderHandle);
		if (shader == nullptr || shader->Type != ShaderType || shader->Code == nullptr) return false;
		*Out = *shader->Code;
		return true;
	}

	const int SHADER_MAX_NUM = 4096;	// 本家の MAX_SHADER_NUM

	HandleTable* Table() { return HandleManager_GetTable(DX_HANDLETYPE_SHADER); }

	unsigned int Read32(const unsigned char* p)
	{
		unsigned int v;
		std::memcpy(&v, p, 4);
		return v;
	}

	// 本家( D3D11 )で作れるものだけを通す：DXBC の 4.0、4.1、5.0 で、種類が一致するもの
	bool CheckCode(const unsigned char* Code, size_t Size, int ShaderType)
	{
		if (Size < 32 || std::memcmp(Code, "DXBC", 4) != 0 || Read32(Code + 24) != Size) return false;
		const unsigned int chunkNum = Read32(Code + 28);
		if (chunkNum > (Size - 32) / 4) return false;
		for (unsigned int i = 0; i < chunkNum; i++)
		{
			const size_t offset = Read32(Code + 32 + i * 4);
			if (offset > Size - 12) continue;
			if (std::memcmp(Code + offset, "SHDR", 4) != 0 && std::memcmp(Code + offset, "SHEX", 4) != 0) continue;

			const unsigned int token = Read32(Code + offset + 8);
			const unsigned int program = token >> 16;	// 0 : ピクセル、1 : 頂点
			const unsigned int version = token & 0xff;
			if (program != (ShaderType == DX_SHADERTYPE_VERTEX ? 1u : 0u)) return false;
			return version == 0x40 || version == 0x41 || version == 0x50;
		}
		return false;
	}

	int SetCode(int Handle, const unsigned char* Code, size_t Size, int ShaderType)
	{
		ShaderData* shader = reinterpret_cast<ShaderData*>(HandleTable_Find(Table(), Handle));
		if (shader == nullptr || Code == nullptr || !CheckCode(Code, Size, ShaderType)) return -1;
		shader->Type = ShaderType;
		shader->Code = new std::vector<unsigned char>(Code, Code + Size);
		return 0;
	}

	// ハンドルを作って Load を実行する。非同期読み込みが有効なら、ワーカーで実行する
	template <class F>
	int Create(F Load)
	{
		const int handle = HandleTable_Add(Table(), FALSE, -1);
		if (handle == -1) return -1;

		const int async = GetASyncLoadFlag();
		if (async != FALSE)
		{
			IncASyncLoadCount(handle, -1);
			const int jobId = AsyncLoader_AddJob([handle, Load]()
			{
				const int result = Load(handle);
				HandleInfo* info = HandleTable_Find(Table(), handle);
				if (info != nullptr) info->ASyncLoadResult = result;
				DecASyncLoadCount(handle);
				if (result < 0) HandleTable_Sub(Table(), handle, FALSE, TRUE);
			});
			if (jobId < 0)
			{
				DecASyncLoadCount(handle);
				HandleTable_Sub(Table(), handle, FALSE, FALSE);
				return -1;
			}
			SetASyncDataNumber(handle, jobId);
			return handle;
		}

		if (Load(handle) < 0)
		{
			HandleTable_Sub(Table(), handle, FALSE, FALSE);
			return -1;
		}
		return handle;
	}

	int LoadFile(const char* FileName, int ShaderType)
	{
		if (FileName == nullptr) return -1;
		const std::string path = FileName;
		return Create([path, ShaderType](int handle)
		{
			std::vector<unsigned char> data;
			if (File_ReadWholeFile(path.c_str(), &data) < 0) return -1;
			return SetCode(handle, data.data(), data.size(), ShaderType);
		});
	}

	int LoadMem(const void* ImageAddress, int ImageSize, int ShaderType)
	{
		if (ImageAddress == nullptr || ImageSize <= 0) return -1;
		const unsigned char* code = static_cast<const unsigned char*>(ImageAddress);
		return Create([code, ImageSize, ShaderType](int handle)
		{
			return SetCode(handle, code, static_cast<size_t>(ImageSize), ShaderType);
		});
	}

	int TerminateShader(HandleInfo* Info)
	{
		ShaderData* shader = reinterpret_cast<ShaderData*>(Info);
		delete shader->Code;
		shader->Code = nullptr;
		return 0;
	}

	int SetShader(int* Target, int ShaderHandle, int ShaderType)
	{
		if (ShaderHandle > 0)
		{
			const ShaderData* shader = Shader_Find(ShaderHandle);
			if (shader == nullptr || shader->Type != ShaderType) return -1;
		}
		*Target = ShaderHandle <= 0 ? 0 : ShaderHandle;
		return 0;
	}
}

ShaderData* Shader_Find(int ShaderHandle)
{
	return reinterpret_cast<ShaderData*>(HandleTable_Check(Table(), ShaderHandle));
}

int Shader_Initialize()
{
	g_ShaderRenderInfo = ShaderRenderInfo();
	return HandleTable_Initialize(Table(), DX_HANDLETYPE_SHADER, sizeof(ShaderData), SHADER_MAX_NUM,
		nullptr, TerminateShader, nullptr, "Shader");
}

void Shader_Terminate()
{
	HandleTable_Terminate(Table());
	g_ShaderRenderInfo = ShaderRenderInfo();
}

int LoadVertexShader(const char* FileName) { return LoadFile(FileName, DX_SHADERTYPE_VERTEX); }
int LoadPixelShader(const char* FileName) { return LoadFile(FileName, DX_SHADERTYPE_PIXEL); }

int LoadVertexShaderWithStrLen(const char* FileName, size_t FileNameLength)
{
	if (FileName == nullptr) return -1;
	return LoadVertexShader(std::string(FileName, FileNameLength).c_str());
}

int LoadPixelShaderWithStrLen(const char* FileName, size_t FileNameLength)
{
	if (FileName == nullptr) return -1;
	return LoadPixelShader(std::string(FileName, FileNameLength).c_str());
}

int LoadVertexShaderFromMem(const void* ImageAddress, int ImageSize)
{
	return LoadMem(ImageAddress, ImageSize, DX_SHADERTYPE_VERTEX);
}

int LoadPixelShaderFromMem(const void* ImageAddress, int ImageSize)
{
	return LoadMem(ImageAddress, ImageSize, DX_SHADERTYPE_PIXEL);
}

int DeleteShader(int ShaderHandle)
{
	return HandleTable_Sub(Table(), ShaderHandle, GetASyncLoadFlag(), FALSE);
}

int InitShader(void)
{
	HandleTable_SubAll(Table(), nullptr);
	return 0;
}

int SetUseTextureToShader(int StageIndex, int GraphHandle)
{
	if (StageIndex < 0 || StageIndex >= SHADER_TEXTURE_STAGE_NUM) return -1;
	if (GraphHandle != -1 && GraphicImage_Find(GraphHandle) == nullptr) return -1;
	g_ShaderRenderInfo.TextureGraphHandle[StageIndex] = GraphHandle == -1 ? 0 : GraphHandle;
	return 0;
}

int SetUseVertexShader(int ShaderHandle)
{
	return SetShader(&g_ShaderRenderInfo.VertexShaderHandle, ShaderHandle, DX_SHADERTYPE_VERTEX);
}

int SetUsePixelShader(int ShaderHandle)
{
	return SetShader(&g_ShaderRenderInfo.PixelShaderHandle, ShaderHandle, DX_SHADERTYPE_PIXEL);
}


// ------------------------------------------------------------------------------------------------
// ToShader 系の PSO( 2D と 3D で共通の保存場所 )
// ------------------------------------------------------------------------------------------------
ShaderProgram* Shader_CurrentProgram(int Use2DFlag)
{
	if (g_UsePso > 0)
	{
		auto found = g_PsoPrograms.find(g_UsePso);
		if (found == g_PsoPrograms.end() || found->second.Use2DFlag != Use2DFlag) return nullptr;
		return &found->second;
	}

	const int vs = g_ShaderRenderInfo.VertexShaderHandle;
	const int ps = g_ShaderRenderInfo.PixelShaderHandle;
	if (vs <= 0 || ps <= 0) return nullptr;
	if (Shader_Find(vs) == nullptr || Shader_Find(ps) == nullptr) return nullptr;	// 削除済み

	const std::tuple<int, int, int> key(vs, ps, Use2DFlag);
	auto found = g_ShaderPrograms.find(key);
	if (found != g_ShaderPrograms.end()) return &found->second;

	ShaderProgram program;
	program.Use2DFlag = Use2DFlag;
	if (!CopyCode(vs, DX_SHADERTYPE_VERTEX, &program.VS) || !CopyCode(ps, DX_SHADERTYPE_PIXEL, &program.PS)) return nullptr;
	return &(g_ShaderPrograms[key] = std::move(program));
}

void Shader_ProgramInitialize()
{
	// 前のデバイスで作ったものは、使わない
	g_ShaderPrograms.clear();
	g_PsoPrograms.clear();
	g_UsePso = 0;
	for (auto& list : g_Retired) list.clear();
}

void Shader_ReleaseRetired(unsigned int FrameSlot)
{
	g_Retired[FrameSlot].clear();
}

int LoadPSOToMem(int VertexShader, int PixelShader, int PrimitiveType, int Use2DFlag)
{
	if (g_pDevice == nullptr) return -1;
	if (Use2DFlag != FALSE) return -1;	// 2D の ToShader は未対応
	ShaderProgram program;
	program.Use2DFlag = FALSE;
	if (!CopyCode(VertexShader, DX_SHADERTYPE_VERTEX, &program.VS) || !CopyCode(PixelShader, DX_SHADERTYPE_PIXEL, &program.PS)) return -1;
	if (!PolygonShader_Prebuild(program, PrimitiveType)) return -1;

	const int handle = g_NextPsoHandle++;
	g_PsoPrograms[handle] = std::move(program);
	return handle;
}

int LoadPSO(const char* VSFileName, const char* PSFileName, int PrimitiveType, int Use2DFlag)
{
	if (g_pDevice == nullptr) return -1;
	const int vs = LoadVertexShader(VSFileName);
	const int ps = LoadPixelShader(PSFileName);
	const int handle = LoadPSOToMem(vs, ps, PrimitiveType, Use2DFlag);
	if (vs != -1) DeleteShader(vs);
	if (ps != -1) DeleteShader(ps);
	return handle;
}

int SetUsePSO(int PSOHandle)
{
	if (PSOHandle > 0 && g_PsoPrograms.find(PSOHandle) == g_PsoPrograms.end()) return -1;
	g_UsePso = PSOHandle <= 0 ? 0 : PSOHandle;
	return 0;
}

int DeletePSO(int PSOHandle)
{
	auto found = g_PsoPrograms.find(PSOHandle);
	if (found == g_PsoPrograms.end()) return -1;
	for (auto& pso : found->second.Pso)
		if (pso.second) g_Retired[g_FrameSlot].push_back(pso.second);
	g_PsoPrograms.erase(found);
	if (g_UsePso == PSOHandle) g_UsePso = 0;
	return 0;
}
