// ユーザーシェーダーを使う 3D の描画( DrawPrimitive3DToShader 系 )
// PSO の保存と LoadPSO 系は draw_setting_shader.cpp( 2D と共通 )
// 定数バッファの番号と並びは、本家( D3D11 )と同じ。フォグとシャドウマップは未対応なので 0

#include <vector>
#include <cstring>

#include "../../graphic_internal.h"
#include "../../screen/screen_internal.h"
#include "../../draw_setting/draw_setting.h"
#include "../../draw_setting/draw_setting_internal.h"
#include "../../image/image.h"
#include "../../image/image_internal.h"
#include "../../../system/math/math.h"
#include "../../../system/log/log.h"
#include "../camera/camera.h"
#include "../light/light_internal.h"
#include "../3d_internal.h"
#include "polygon.h"

using Microsoft::WRL::ComPtr;

namespace
{
	// ---- 定数バッファ( 本家の DX_D3D11_*_CONST_BUFFER_* と同じ並び ) ----
	struct ConstLight
	{
		int Type, Padding1[3];
		float Position[3], RangePow2;
		float Direction[3], FallOff;
		float Diffuse[3], SpotParam0;
		float Specular[3], SpotParam1;
		float Ambient[4];
		float Attenuation[3], Padding2;
	};
	struct ConstMaterial
	{
		COLOR_F Diffuse, Specular, AmbientEmissive;
		float Power, TypeParam[3];
	};
	struct ConstFog { float Value[16]; };
	struct ConstCommon
	{
		ConstLight Light[6];
		ConstMaterial Material;
		ConstFog Fog, VerticalFog;
	};
	struct ConstVSBase
	{
		float AntiViewport[4][4];
		float Projection[4][4];
		float View[3][4];
		float LocalWorld[3][4];
		float ToonOutLineSize[4];
		float DiffuseSource, SpecularSource, MulSpecularColor, Padding;
	};
	struct ConstVSOtherMatrix
	{
		float ShadowMap[3][4][4];
		float Texture[3][2][4];
	};
	struct ConstPSBase
	{
		float FactorColor[4];
		float MulAlphaColor, AlphaTestRef, Padding1[2];
		int AlphaTestCmpMode, NoLightAngleAttenuation, UseHalfLambert, Padding2;
		float IgnoreTextureColor[4];
		float DrawAddColor[4];
	};
	static_assert(sizeof(ConstCommon) == 864, "ConstCommon");
	static_assert(sizeof(ConstVSBase) == 256, "ConstVSBase");
	static_assert(sizeof(ConstVSOtherMatrix) == 288, "ConstVSOtherMatrix");
	static_assert(sizeof(ConstPSBase) == 80, "ConstPSBase");
	static_assert(sizeof(VERTEX3DSHADER) == 88, "VERTEX3DSHADER");

	const UINT CommonSize = 1024, VSBaseSize = 256, OtherMatrixSize = 512, PSBaseSize = 256;
	const UINT ConstantTotal = CommonSize + VSBaseSize + OtherMatrixSize + PSBaseSize;
	// 中身が 0 の定数バッファ( VS b3 は float4 x 54 x 3、PS b2 はシャドウマップ )
	const UINT ZeroBufferSize = 2816;

	// ルートパラメータ：0～3 が VS の b0～b3、4～6 が PS の b0～b2、7 以降が PS の t0～t15
	const UINT ParamTexture = 7;

	ComPtr<ID3D12RootSignature> g_RootSignature[3];	// サンプラー：点、線形、異方性
	ComPtr<ID3D12Resource> g_ZeroBuffer;
	bool g_NullSrvReady = false;

	ID3D12RootSignature* RootSignature(int Filter)
	{
		if (g_RootSignature[Filter]) return g_RootSignature[Filter].Get();

		D3D12_ROOT_PARAMETER params[ParamTexture + SHADER_TEXTURE_STAGE_NUM] = {};
		for (UINT i = 0; i < ParamTexture; i++)
		{
			params[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
			params[i].Descriptor.ShaderRegister = i < 4 ? i : i - 4;
			params[i].ShaderVisibility = i < 4 ? D3D12_SHADER_VISIBILITY_VERTEX : D3D12_SHADER_VISIBILITY_PIXEL;
		}
		D3D12_DESCRIPTOR_RANGE ranges[SHADER_TEXTURE_STAGE_NUM] = {};
		D3D12_STATIC_SAMPLER_DESC samplers[SHADER_TEXTURE_STAGE_NUM] = {};
		const D3D12_FILTER filters[3] = { D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_FILTER_ANISOTROPIC };
		for (UINT i = 0; i < SHADER_TEXTURE_STAGE_NUM; i++)
		{
			ranges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
			ranges[i].NumDescriptors = 1;
			ranges[i].BaseShaderRegister = i;
			D3D12_ROOT_PARAMETER& p = params[ParamTexture + i];
			p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
			p.DescriptorTable.NumDescriptorRanges = 1;
			p.DescriptorTable.pDescriptorRanges = &ranges[i];
			p.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

			samplers[i].Filter = filters[Filter];
			samplers[i].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
			samplers[i].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
			samplers[i].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
			samplers[i].MaxAnisotropy = 16;
			samplers[i].MaxLOD = D3D12_FLOAT32_MAX;
			samplers[i].ShaderRegister = i;
			samplers[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
		}

		D3D12_ROOT_SIGNATURE_DESC desc = {};
		desc.NumParameters = ParamTexture + SHADER_TEXTURE_STAGE_NUM;
		desc.pParameters = params;
		desc.NumStaticSamplers = SHADER_TEXTURE_STAGE_NUM;
		desc.pStaticSamplers = samplers;
		desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

		ComPtr<ID3DBlob> blob, error;
		if (FAILED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error))) return nullptr;
		if (FAILED(g_pDevice->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&g_RootSignature[Filter])))) return nullptr;
		return g_RootSignature[Filter].Get();
	}

	int CurrentFilter()
	{
		const int mode = DrawSetting_GetDrawMode();
		return mode == DX_DRAWMODE_NEAREST ? 0 : mode == DX_DRAWMODE_ANISOTROPIC ? 2 : 1;
	}

	// 点、線、三角形以外( TRIANGLEFAN など )は false
	bool TopologyTypeOf(int PrimitiveType, D3D12_PRIMITIVE_TOPOLOGY_TYPE* Out)
	{
		switch (PrimitiveType)
		{
		case DX_PRIMTYPE_POINTLIST:		*Out = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT; return true;
		case DX_PRIMTYPE_LINELIST:
		case DX_PRIMTYPE_LINESTRIP:		*Out = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE; return true;
		case DX_PRIMTYPE_TRIANGLELIST:
		case DX_PRIMTYPE_TRIANGLESTRIP:	*Out = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; return true;
		default: return false;
		}
	}

	// 今の描画の設定に合う PSO( なければ作る )。作れなければ nullptr
	ID3D12PipelineState* GetPSO(ShaderProgram& program, D3D12_PRIMITIVE_TOPOLOGY_TYPE Topology, unsigned long long ZKey, int DepthFormat)
	{
		ID3D12RootSignature* rootSignature = RootSignature(CurrentFilter());
		if (rootSignature == nullptr) return nullptr;

		const int blend = DrawSetting_GetRenderBlend(false);
		const int cull = Topology == D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE ? Culling_GetDrawMode() : 0;
		// サンプラーが違うルートシグネチャは別の PSO
		const ShaderPsoKey key(Topology * 4 + CurrentFilter(), blend, g_CurrentTargetFormat, g_CurrentTargetSamples, ZKey, DepthFormat, cull);
		auto found = program.Pso.find(key);
		if (found != program.Pso.end()) return found->second.Get();

		// 本家の入力レイアウトと同じ
		static const D3D12_INPUT_ELEMENT_DESC layout[] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "POSITION", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TANGENT",  0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "BINORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 52, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "COLOR",    0, DXGI_FORMAT_R8G8B8A8_UNORM,     0, 64, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "COLOR",    1, DXGI_FORMAT_R8G8B8A8_UNORM,     0, 68, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 72, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT,       0, 80, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};

		D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
		desc.pRootSignature = rootSignature;
		desc.VS = { program.VS.data(), program.VS.size() };
		desc.PS = { program.PS.data(), program.PS.size() };
		desc.InputLayout = { layout, _countof(layout) };
		desc.SampleMask = UINT_MAX;
		desc.NumRenderTargets = 1;
		desc.RTVFormats[0] = Graphic_FormatToDxgi(g_CurrentTargetFormat);
		desc.SampleDesc.Count = g_CurrentTargetSamples;
		desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
		desc.RasterizerState.CullMode = cull == 1 ? D3D12_CULL_MODE_BACK : cull == 2 ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE;
		desc.RasterizerState.DepthClipEnable = TRUE;
		if (ZKey != 0)
		{
			bool write = false;
			int cmpType = DX_CMP_LESSEQUAL;
			int bias = 0;
			DrawSetting_DecodeZKey(ZKey, &write, &cmpType, &bias);
			desc.DSVFormat = Screen_DepthFormatOf(DepthFormat);
			desc.DepthStencilState.DepthEnable = TRUE;
			desc.DepthStencilState.DepthWriteMask = write ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
			desc.DepthStencilState.DepthFunc = (D3D12_COMPARISON_FUNC)cmpType;
			desc.RasterizerState.DepthBias = bias;
		}
		desc.PrimitiveTopologyType = Topology;
		desc.BlendState.RenderTarget[0] = Graphic_MakeBlendDesc(blend);

		ComPtr<ID3D12PipelineState>& slot = program.Pso[key];
		if (FAILED(g_pDevice->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&slot))))
		{
			slot.Reset();
			LogFileAdd_Internal(1, "Shader PSO creation failed (check vertex shader output and pixel shader input)\n");
		}
		return slot.Get();
	}

	unsigned long long ZKey3D()
	{
		if (!g_ZEnable3D) return 0;
		return 1ULL | (g_ZWrite3D ? 2ULL : 0ULL) | ((unsigned long long)(g_ZCmpType3D & 15) << 2) | ((unsigned long long)(unsigned int)g_ZBias3D << 8);
	}

	void TransposeRows(float (*Out)[4], const MATRIX& m, int Rows)
	{
		for (int r = 0; r < Rows; r++)
			for (int c = 0; c < 4; c++) Out[r][c] = m.m[c][r];
	}

	void WriteConstants(unsigned char* Dest, const Polygon3DDirectDraw& Draw)
	{
		ConstCommon common = {};
		MATRIX view;
		GetTransformToViewMatrix(&view);
		LightShaderParam lights[LIGHT_SHADER_NUM];
		const int lightNum = Light_BuildShaderParam(lights, view);
		for (int i = 0; i < lightNum; i++)
		{
			const LightShaderParam& s = lights[i];
			ConstLight& d = common.Light[i];
			d.Type = s.Type;
			std::memcpy(d.Position, s.Position, sizeof(d.Position));
			d.RangePow2 = s.RangePow2;
			std::memcpy(d.Direction, s.Direction, sizeof(d.Direction));
			d.FallOff = s.FallOff;
			std::memcpy(d.Diffuse, s.Diffuse, sizeof(d.Diffuse));
			d.SpotParam0 = s.SpotParam0;
			std::memcpy(d.Specular, s.Specular, sizeof(d.Specular));
			d.SpotParam1 = s.SpotParam1;
			std::memcpy(d.Ambient, s.Ambient, sizeof(d.Ambient));
			std::memcpy(d.Attenuation, s.Attenuation, sizeof(d.Attenuation));
		}
		const COLOR_F &amb = g_Light.Material.Ambient, &emi = g_Light.Material.Emissive, &global = g_Light.GlobalAmbient;
		common.Material.Diffuse = g_Light.Material.Diffuse;
		common.Material.Specular = g_Light.Material.Specular;
		common.Material.AmbientEmissive.r = global.r * amb.r + emi.r;
		common.Material.AmbientEmissive.g = global.g * amb.g + emi.g;
		common.Material.AmbientEmissive.b = global.b * amb.b + emi.b;
		common.Material.AmbientEmissive.a = global.a * amb.a + emi.a;
		common.Material.Power = g_Light.Material.Power < 0.00000000001f ? 0.00000000001f : g_Light.Material.Power;

		ConstVSBase base = {};
		MATRIX_D apiViewport, anti;
		MATRIX antiF;
		GetTransformToAPIViewportMatrixD(&apiViewport);
		CreateInverseMatrixD(&anti, &apiViewport);
		ConvertMatrixDtoF(&antiF, &anti);
		TransposeRows(base.AntiViewport, antiF, 4);
		std::memcpy(base.Projection, Draw.Projection, sizeof(base.Projection));
		std::memcpy(base.View, Draw.View, sizeof(base.View));
		std::memcpy(base.LocalWorld, Draw.World, sizeof(base.LocalWorld));
		base.DiffuseSource = g_Light.MaterialNotUseVertexDiffuseColor ? 0.0f : 1.0f;
		base.SpecularSource = g_Light.MaterialNotUseVertexSpecularColor ? 0.0f : 1.0f;
		base.MulSpecularColor = g_Light.NotUseSpecular ? 0.0f : 1.0f;

		ConstVSOtherMatrix other = {};
		for (int i = 0; i < 3; i++)
		{
			other.Texture[i][0][0] = 1.0f;
			other.Texture[i][1][1] = 1.0f;
		}
		if (g_TextureAddressTransformUse) TransposeRows(other.Texture[0], g_TextureAddressTransformMatrix, 2);

		ConstPSBase ps = {};
		ps.FactorColor[0] = ps.FactorColor[1] = ps.FactorColor[2] = 1.0f;
		ps.FactorColor[3] = DrawSetting_GetBlendAlpha();
		const int alphaTest = DrawSetting_GetAlphaTestKey();
		ps.AlphaTestCmpMode = alphaTest != 0 ? alphaTest >> 8 : DX_CMP_GREATER;
		ps.AlphaTestRef = alphaTest != 0 ? (alphaTest & 0xff) / 255.0f : -1.0f / 255.0f;
		ps.NoLightAngleAttenuation = g_Light.NoLightAngleAttenuation ? 1 : 0;
		ps.UseHalfLambert = g_Light.UseHalfLambert ? 1 : 0;
		if (GetIgnoreDrawGraphColor()) ps.IgnoreTextureColor[0] = ps.IgnoreTextureColor[1] = ps.IgnoreTextureColor[2] = 1.0f;

		std::memset(Dest, 0, ConstantTotal);
		std::memcpy(Dest, &common, sizeof(common));
		std::memcpy(Dest + CommonSize, &base, sizeof(base));
		std::memcpy(Dest + CommonSize + VSBaseSize, &other, sizeof(other));
		std::memcpy(Dest + CommonSize + VSBaseSize + OtherMatrixSize, &ps, sizeof(ps));
	}

	// SetUseTextureToShader の画像を t0～t15 に設定する。指定のない番号は、空の SRV
	void SetTextures()
	{
		D3D12_CPU_DESCRIPTOR_HANDLE cpu = g_pHeapSRV->GetCPUDescriptorHandleForHeapStart();
		D3D12_GPU_DESCRIPTOR_HANDLE null = g_pHeapSRV->GetGPUDescriptorHandleForHeapStart();
		cpu.ptr += (SIZE_T)g_SrvDescriptorSize * MaxTextureCount;
		null.ptr += (UINT64)g_SrvDescriptorSize * MaxTextureCount;
		if (!g_NullSrvReady)
		{
			D3D12_SHADER_RESOURCE_VIEW_DESC desc = {};
			desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
			desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
			desc.Texture2D.MipLevels = 1;
			g_pDevice->CreateShaderResourceView(nullptr, &desc, cpu);
			g_NullSrvReady = true;
		}

		ID3D12DescriptorHeap* heaps[] = { GraphicImage_GetSrvHeap() };
		g_pCmdList->SetDescriptorHeaps(1, heaps);
		for (int i = 0; i < SHADER_TEXTURE_STAGE_NUM; i++)
		{
			const int handle = g_ShaderRenderInfo.TextureGraphHandle[i];
			D3D12_GPU_DESCRIPTOR_HANDLE srv = null;
			// 今の描画先は読めない
			if (handle > 0 && handle != g_DrawScreen)
			{
				GraphicHandleData* image = GraphicImage_Find(handle);
				if (image != nullptr)
				{
					GraphicImage_TransitionScreenToShaderResourceP(handle, image);
					srv = image->SrvGpuHandle;
				}
			}
			g_pCmdList->SetGraphicsRootDescriptorTable(ParamTexture + i, srv);
		}
	}

}

void PolygonShader_Initialize()
{
	// 前のデバイスで作ったものは、使わない
	Shader_ProgramInitialize();
	for (auto& signature : g_RootSignature) signature.Reset();
	g_ZeroBuffer.Reset();
	g_NullSrvReady = false;
}

void PolygonShader_ReleaseRetired(unsigned int FrameSlot)
{
	Shader_ReleaseRetired(FrameSlot);
}

// LoadPSO 系から。今の設定で PSO を作っておく
bool PolygonShader_Prebuild(ShaderProgram& program, int PrimitiveType)
{
	D3D12_PRIMITIVE_TOPOLOGY_TYPE topology;
	if (!TopologyTypeOf(PrimitiveType, &topology)) return false;

	const unsigned long long zKey = ZKey3D();
	bool useDepth = false;
	if (zKey != 0 && g_CmdListOpen)
	{
		FlushCurrentBatch();
		useDepth = Screen_BindTargetWithDepth();
	}
	const ID3D12PipelineState* pso = GetPSO(program, topology, useDepth ? zKey : 0, useDepth ? Screen_GetBoundDepthFormat() : 0);
	if (useDepth) Screen_RestoreBoundTarget();
	return pso != nullptr;
}

// ------------------------------------------------------------------------------------------------
// 描画( 本家と同じく、SetDrawBright は頂点の色に掛けない )
// ------------------------------------------------------------------------------------------------
int DrawPrimitive3DToShader(const VERTEX3DSHADER* Vertex, int VertexNum, int PrimitiveType)
{
	if (g_pDevice == nullptr || !g_CmdListOpen) return -1;
	if (Vertex == nullptr || VertexNum < 0) return -1;

	// 本家の D3D11 は TRIANGLEFAN を変換せずに渡すので、何も描かれない
	if (PrimitiveType == DX_PRIMTYPE_TRIANGLEFAN) return 0;
	D3D12_PRIMITIVE_TOPOLOGY_TYPE topology;
	if (!TopologyTypeOf(PrimitiveType, &topology)) return -1;
	if (VertexNum == 0) return 0;

	ShaderProgram* program = Shader_CurrentProgram(FALSE);
	if (program == nullptr) return 0;	// VS か PS が未指定なら描かない

	if (!g_ZeroBuffer)
	{
		D3D12_HEAP_PROPERTIES heap = {};
		heap.Type = D3D12_HEAP_TYPE_UPLOAD;
		D3D12_RESOURCE_DESC desc = {};
		desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		desc.Width = ZeroBufferSize;
		desc.Height = 1;
		desc.DepthOrArraySize = 1;
		desc.MipLevels = 1;
		desc.SampleDesc.Count = 1;
		desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		if (FAILED(g_pDevice->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
			D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_ZeroBuffer)))) return -1;
		void* mapped = nullptr;
		const D3D12_RANGE noRead = { 0, 0 };
		if (FAILED(g_ZeroBuffer->Map(0, &noRead, &mapped))) { g_ZeroBuffer.Reset(); return -1; }
		std::memset(mapped, 0, ZeroBufferSize);
		g_ZeroBuffer->Unmap(0, nullptr);
	}

	const size_t vertexBytes = sizeof(VERTEX3DSHADER) * (size_t)VertexNum;
	if (vertexBytes > Polygon3DLightBytesPerFrame) return -1;
	Polygon3DDirectDraw draw;
	if (!Polygon3D_AllocDirectDraw(ConstantTotal + (unsigned int)vertexBytes, &draw)) return 0;

	WriteConstants(g_pPolygon3DLightMapped + draw.Offset, draw);
	std::memcpy(g_pPolygon3DLightMapped + draw.Offset + ConstantTotal, Vertex, vertexBytes);

	const unsigned long long zKey = ZKey3D();
	const bool useDepth = zKey != 0 && Screen_BindTargetWithDepth();
	ID3D12PipelineState* pso = GetPSO(*program, topology, useDepth ? zKey : 0, useDepth ? Screen_GetBoundDepthFormat() : 0);
	if (pso != nullptr)
	{
		const D3D12_GPU_VIRTUAL_ADDRESS base = Polygon3D_GetLightBuffer()->GetGPUVirtualAddress() + draw.Offset;
		const D3D12_GPU_VIRTUAL_ADDRESS zero = g_ZeroBuffer->GetGPUVirtualAddress();
		const D3D12_GPU_VIRTUAL_ADDRESS common = base;
		const D3D12_GPU_VIRTUAL_ADDRESS vsBase = common + CommonSize;
		const D3D12_GPU_VIRTUAL_ADDRESS other = vsBase + VSBaseSize;
		const D3D12_GPU_VIRTUAL_ADDRESS psBase = other + OtherMatrixSize;

		g_pCmdList->SetGraphicsRootSignature(RootSignature(CurrentFilter()));
		g_pCmdList->SetPipelineState(pso);
		const D3D12_GPU_VIRTUAL_ADDRESS constants[ParamTexture] = { common, vsBase, other, zero, common, psBase, zero };
		for (UINT i = 0; i < ParamTexture; i++) g_pCmdList->SetGraphicsRootConstantBufferView(i, constants[i]);
		SetTextures();

		D3D12_VERTEX_BUFFER_VIEW vbv = {};
		vbv.BufferLocation = base + ConstantTotal;
		vbv.SizeInBytes = (UINT)vertexBytes;
		vbv.StrideInBytes = sizeof(VERTEX3DSHADER);

		const D3D12_VIEWPORT viewport = { (float)draw.Left, (float)draw.Top,
			(float)(draw.Right - draw.Left), (float)(draw.Bottom - draw.Top), 0.0f, 1.0f };
		g_pCmdList->RSSetViewports(1, &viewport);
		// DX_PRIMTYPE_* の 1～5 は D3D の番号と同じ
		g_pCmdList->IASetPrimitiveTopology((D3D_PRIMITIVE_TOPOLOGY)PrimitiveType);
		g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
		g_pCmdList->DrawInstanced((UINT)VertexNum, 1, 0, 0);

		const D3D12_VIEWPORT full = { 0.0f, 0.0f, (float)g_CurrentTargetWidth, (float)g_CurrentTargetHeight, 0.0f, 1.0f };
		g_pCmdList->RSSetViewports(1, &full);
	}
	if (useDepth) Screen_RestoreBoundTarget();
	return pso != nullptr ? 0 : -1;
}

int DrawPolygon3DToShader(const VERTEX3DSHADER* Vertex, int PolygonNum)
{
	return DrawPrimitive3DToShader(Vertex, PolygonNum * 3, DX_PRIMTYPE_TRIANGLELIST);
}

