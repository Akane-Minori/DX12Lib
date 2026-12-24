// 3D の図形描画の頂点シェーダー( 本家の Base_3D_Simple_VS.hlsl の VS3D_Normal と同じ計算 )
// ピクセルシェーダーは、2D の図形描画( primitive.hlsl )と同じものを使う

// 行列は、本家と同じく、列と行を入れ替えて受け取る
cbuffer Matrix3DConstants : register(b1)
{
	float4 g_World[3];
	float4 g_View[3];
	float4 g_Projection[4];
};

struct VSInput
{
	float3 pos : POSITION;
	float4 color : COLOR;
};

struct PSInput
{
	float4 pos : SV_POSITION;
	float4 color : COLOR;
};

PSInput VSMain(VSInput input)
{
	const float4 localPos = float4(input.pos, 1.0f);
	float4 worldPos;
	worldPos.x = dot(localPos, g_World[0]);
	worldPos.y = dot(localPos, g_World[1]);
	worldPos.z = dot(localPos, g_World[2]);
	worldPos.w = 1.0f;

	float4 viewPos;
	viewPos.x = dot(worldPos, g_View[0]);
	viewPos.y = dot(worldPos, g_View[1]);
	viewPos.z = dot(worldPos, g_View[2]);
	viewPos.w = 1.0f;

	PSInput output;
	output.pos.x = dot(viewPos, g_Projection[0]);
	output.pos.y = dot(viewPos, g_Projection[1]);
	output.pos.z = dot(viewPos, g_Projection[2]);
	output.pos.w = dot(viewPos, g_Projection[3]);
	output.color = input.color;
	return output;
}


// ------------------------------------------------------------------------------------------------
// 頂点ライティング( 本家の Base_3D_VertexLighting_VS.hlsl と同じ計算。テクスチャ、フォグは未対応 )
// ------------------------------------------------------------------------------------------------
struct LightParam
{
	float3 Position; float RangePow2;
	float3 Direction; float FallOff;
	float3 Diffuse; float SpotParam0;
	float3 Specular; float SpotParam1;
	float4 Ambient;
	float3 Attenuation; int Type;
};

cbuffer Light3DConstants : register(b2)
{
	float4 g_LWorld[3];
	float4 g_LView[3];
	float4 g_LProjection[4];
	float4 g_MatDiffuse;
	float4 g_MatSpecular;
	float4 g_MatAmbientEmissive;
	float g_MatPower;
	float g_MulSpecularColor;
	float g_DiffuseSource;
	float g_SpecularSource;
	int g_Lighting;
	int g_LightNum;
	// 画像を貼るとき：x は、画像の α を無視するなら 1。y は、描画モード
	float2 g_TexInfo;
	LightParam g_Light[3];
};

struct VSLightInput
{
	float3 pos : POSITION;
	float3 norm : NORMAL;
	float4 dif : COLOR0;
	float4 spc : COLOR1;
};

// 位置、色、足し込むスペキュラ色を求める
void Lighting(VSLightInput input, out float4 outPos, out float4 outColor, out float3 outSpecular)
{
	const float4 localPos = float4(input.pos, 1.0f);
	const float4 worldPos = float4(dot(localPos, g_LWorld[0]), dot(localPos, g_LWorld[1]), dot(localPos, g_LWorld[2]), 1.0f);
	const float4 viewPos = float4(dot(worldPos, g_LView[0]), dot(worldPos, g_LView[1]), dot(worldPos, g_LView[2]), 1.0f);

	outSpecular = 0.0f;
	outPos.x = dot(viewPos, g_LProjection[0]);
	outPos.y = dot(viewPos, g_LProjection[1]);
	outPos.z = dot(viewPos, g_LProjection[2]);
	outPos.w = dot(viewPos, g_LProjection[3]);

	// ライティングなし
	if (g_Lighting == 0)
	{
		outColor = input.dif;
		return;
	}

	const float4 difColor = g_DiffuseSource > 0.5f ? input.dif : g_MatDiffuse;
	const float4 speColor = (g_SpecularSource > 0.5f ? input.spc : g_MatSpecular) * g_MulSpecularColor;

	// 有効なライトが無ければ、そのまま出力
	if (g_LightNum == 0)
	{
		outColor = difColor;
		outSpecular = speColor.rgb;
		return;
	}

	const float3 worldNrm = float3(dot(input.norm, g_LWorld[0].xyz), dot(input.norm, g_LWorld[1].xyz), dot(input.norm, g_LWorld[2].xyz));
	const float3 viewNrm = float3(dot(worldNrm, g_LView[0].xyz), dot(worldNrm, g_LView[1].xyz), dot(worldNrm, g_LView[2].xyz));

	float3 totalDiffuse = 0.0f;
	float3 totalSpecular = 0.0f;
	for (int i = 0; i < g_LightNum; i++)
	{
		const LightParam light = g_Light[i];
		const bool isDir = light.Type == 3;
		const float3 lightDir = isDir ? light.Direction : normalize(viewPos.xyz - light.Position);

		float gen = 1.0f;
		if (!isDir)
		{
			const float3 temp = viewPos.xyz - light.Position;
			const float distPow2 = dot(temp, temp);
			gen = 1.0f / (light.Attenuation.x + light.Attenuation.y * sqrt(distPow2) + light.Attenuation.z * distPow2);
			if (light.Type == 2)
			{
				const float cosA = dot(lightDir, light.Direction);
				gen *= saturate(pow(abs(max(cosA - light.SpotParam0, 0.0f) * light.SpotParam1), light.FallOff));
			}
			gen *= step(distPow2, light.RangePow2);
		}

		const float3 halfVec = normalize(normalize(-viewPos.xyz) - lightDir);
		const float4 litDest = lit(dot(viewNrm, -lightDir), dot(halfVec, viewNrm), g_MatPower);

		totalDiffuse += gen * (litDest.y * light.Diffuse * difColor.xyz + light.Ambient.xyz);
		totalSpecular += gen * litDest.z * light.Specular;
	}

	outColor = float4(totalDiffuse + g_MatAmbientEmissive.rgb, difColor.a);
	outSpecular = totalSpecular * speColor.rgb;
}

PSInput VSLight(VSLightInput input)
{
	PSInput output;
	float3 specular;
	Lighting(input, output.pos, output.color, specular);
	// 本家はピクセルシェーダーで足すが、ここで足しても補間の結果は同じ
	output.color.rgb += specular;
	return output;
}

// ------------------------------------------------------------------------------------------------
// 画像を貼るとき( ピクセルシェーダーは polygon.hlsl の PS3D。並びを合わせる )
// ------------------------------------------------------------------------------------------------
struct VSTexInput
{
	VSLightInput light;
	float2 uv : TEXCOORD0;
};

struct PSTexInput
{
	float4 pos : SV_POSITION;
	float2 uv : TEXCOORD0;
	float4 color : COLOR0;
	nointerpolation float2 info : TEXCOORD1;
	float3 specular : TEXCOORD2;
};

PSTexInput VSLightTex(VSTexInput input)
{
	PSTexInput output;
	Lighting(input.light, output.pos, output.color, output.specular);
	output.uv = input.uv;
	output.info = g_TexInfo;
	return output;
}
