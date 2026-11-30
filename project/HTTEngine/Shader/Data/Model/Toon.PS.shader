#META
stage:   PS
profile: ps_6_0
#META_END

#PROGRAM
category: Model
shading:  Toon
vs:       Object3dVS
#PROGRAM_END

#HLSL
#include "Object3d.hlsli"
#include "ModelSurface.hlsli"
#include "Buffers/Camera.hlsli"
#include "Buffers/Light.hlsli"
#include "Shadow/ShadowReceiver.hlsli"
#include "Fog/Fog.hlsli"

// アニメ調の陰（トゥーン）
// 光の当たり具合を「光の側」と「陰の側」の2段に分ける。陰の側は、物の色に Shade Color を掛けた色になる
// 1つのライトの明るさ = 物の色 × lerp(Shade Color, 1, 光の側の割合) × ライトの色 × 強さ（× 減衰）


// ===== 光の側の割合（0：陰 1：光）=====
// lightAmount は光の当たり具合（Half Lambert の 0〜1。0.5 で光に真横）
// Threshold の前後 Softness の幅だけ、なめらかにつなぐ（smoothstep は、幅の間を S 字の曲線で 0 → 1 にする）
float ToonRamp(float lightAmount)
{
    float halfWidth = max(gMaterial.toonSoftness * 0.5f, 0.0001f); // 0 だと smoothstep が 0 で割るので、ごく小さい幅にする
    return smoothstep(gMaterial.toonThreshold - halfWidth, gMaterial.toonThreshold + halfWidth, lightAmount);
}

// ===== 1つのライトから、物の色に掛ける色 =====
// N：面の向き L：光の来る向き shadow：光が届く割合（平行光源の影。1：届く 0：影）
// 影の量は2段にした後で掛ける（影の Strength がそのまま効く。影の中は陰の色になる）
float32_t3 ToonShade(float32_t3 N, float32_t3 L, float shadow)
{
    float lightAmount = dot(N, L) * 0.5f + 0.5f; // -1〜1 を 0〜1 に（Half Lambert と同じ。2乗はしない）
    float lit = ToonRamp(lightAmount) * shadow;
    return lerp(gMaterial.toonShadeColor, float32_t3(1.0f, 1.0f, 1.0f), lit);
}


PixelShaderOutput main(VertexShaderOutput input)
{
    // 面の色（tint × マテリアルの色 × テクスチャ。切り抜いたピクセルは、光の計算の前に捨てる）
    ModelSurface surface = GetModelSurface(input.texcoord);

    PixelShaderOutput output;
    float32_t3 N = normalize(input.normal);
    // 物の色に掛ける光（全部のライトを足す）
    float32_t3 lighting = { 0.0f, 0.0f, 0.0f };

    // ===== DirectionalLight =====
    {
        float32_t3 L = normalize(-gDirectionalLight.direction);
        float shadow = GetDirectionalShadow(input.position);
        lighting += ToonShade(N, L, shadow) * gDirectionalLight.color.rgb * gDirectionalLight.intensity;
    }

    // ===== PointLights =====
    {
        for (int i = 0; i < gPointLights.count; ++i)
        {
            PointLight light = gPointLights.lights[i];
            float32_t3 L = normalize(light.position - input.worldPosition);
            // 減衰（HalfLambert と同じ）
            float radius = max(light.radius, 0.0001f);
            float decay = max(light.decay, 0.0f);
            float distance = length(light.position - input.worldPosition);
            float factor = pow(saturate(-distance / radius + 1.0f), decay);

            lighting += ToonShade(N, L, 1.0f) * light.color.rgb * light.intensity * factor;
        }
    }

    // ===== SpotLights =====
    {
        for (int i = 0; i < gSpotLights.count; ++i)
        {
            SpotLight light = gSpotLights.lights[i];
            float32_t3 toLight = light.position - input.worldPosition;
            float distance = length(toLight);
            float32_t3 L = toLight / max(distance, 0.0001f);
            // 減衰（距離と円錐）
            float factor = SpotLightFactor(light, L, distance);

            lighting += ToonShade(N, L, 1.0f) * light.color.rgb * light.intensity * factor;
        }
    }

    // ===== Output =====
    output.color.rgb = surface.baseColor * lighting + surface.emissive;
    output.color.rgb = ApplyFog(output.color.rgb, input.worldPosition); // 霧（色が決まった後に混ぜる）
    output.color.a = surface.alpha;
    if (output.color.a == 0.0)
    {
        discard;
    }

    return output;
}

#HLSL_END
