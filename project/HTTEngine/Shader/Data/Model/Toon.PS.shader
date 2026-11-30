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
// リムライト（縁の明るい線）は、カメラから見て面が横を向いている所に Rim Color を足す（光の計算の後。自己発光と同じ足し方）


// ===== 光の側の割合（0：陰 1：光）=====
// lightAmount は光の当たり具合（Half Lambert の 0〜1。0.5 で光に真横）
// Threshold の前後 Softness の幅だけ、なめらかにつなぐ（smoothstep は、幅の間を S 字の曲線で 0 → 1 にする）
float ToonRamp(float lightAmount)
{
    float halfWidth = max(gMaterial.toonSoftness * 0.5f, 0.0001f); // 0 だと smoothstep が 0 で割るので、ごく小さい幅にする
    return smoothstep(gMaterial.toonThreshold - halfWidth, gMaterial.toonThreshold + halfWidth, lightAmount);
}

// ===== 1つのライトの、光の側の割合（0：陰 1：光）=====
// N：面の向き L：光の来る向き shadow：光が届く割合（平行光源の影。1：届く 0：影）
// 影の量は2段にした後で掛ける（影の Strength がそのまま効く。影の中は陰の色になる）
float ToonLit(float32_t3 N, float32_t3 L, float shadow)
{
    float lightAmount = dot(N, L) * 0.5f + 0.5f; // -1〜1 を 0〜1 に（Half Lambert と同じ。2乗はしない）
    return ToonRamp(lightAmount) * shadow;
}

// ===== 光の側の割合から、物の色に掛ける色 =====
float32_t3 ToonShade(float lit)
{
    return lerp(gMaterial.toonShadeColor, float32_t3(1.0f, 1.0f, 1.0f), lit);
}

// ===== 縁の割合（0：縁でない 1：縁）=====
// N：面の向き V：カメラへの向き
// 面がカメラに正面なら dot(N, V) が 1、横を向くほど 0 に近づく。1 - dot(N, V) が 1 - Rim Width を超えた所を縁にする
float ToonRim(float32_t3 N, float32_t3 V)
{
    if (gMaterial.rimWidth <= 0.0f) // 幅 0 なら縁は無い（物ごとに同じ値なので、分かれても遅くならない）
    {
        return 0.0f;
    }
    float edge = 1.0f - saturate(dot(N, V));
    float start = 1.0f - gMaterial.rimWidth;
    float halfWidth = max(gMaterial.rimSoftness * 0.5f, 0.0001f); // 0 だと smoothstep が 0 で割るので、ごく小さい幅にする
    return smoothstep(start - halfWidth, start + halfWidth, edge);
}


PixelShaderOutput main(VertexShaderOutput input)
{
    // 面の色（tint × マテリアルの色 × テクスチャ。切り抜いたピクセルは、光の計算の前に捨てる）
    ModelSurface surface = GetModelSurface(input.texcoord);

    PixelShaderOutput output;
    float32_t3 N = normalize(input.normal);
    float32_t3 V = normalize(gCamera.worldPosition - input.worldPosition); // カメラへの向き（リムライトに使う）
    // 物の色に掛ける光（全部のライトを足す）
    float32_t3 lighting = { 0.0f, 0.0f, 0.0f };
    // リムライトに掛ける平行光源の光（Rim Light Mix 1 のとき。光の側の割合 × 光の色 × 強さ）
    float32_t3 rimLight = { 0.0f, 0.0f, 0.0f };

    // ===== DirectionalLight =====
    {
        float32_t3 L = normalize(-gDirectionalLight.direction);
        float shadow = GetDirectionalShadow(input.position);
        float lit = ToonLit(N, L, shadow);
        float32_t3 lightColor = gDirectionalLight.color.rgb * gDirectionalLight.intensity;
        lighting += ToonShade(lit) * lightColor;
        rimLight = lit * lightColor;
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

            lighting += ToonShade(ToonLit(N, L, 1.0f)) * light.color.rgb * light.intensity * factor;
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

            lighting += ToonShade(ToonLit(N, L, 1.0f)) * light.color.rgb * light.intensity * factor;
        }
    }

    // ===== RimLight =====
    // Rim Light Mix 0：縁の色そのまま（どの向きの縁にも出る） 1：平行光源の光を掛ける（光の当たる側の縁だけ。影の中には出ない）
    float32_t3 rim = gMaterial.rimColor * ToonRim(N, V) * lerp(float32_t3(1.0f, 1.0f, 1.0f), rimLight, gMaterial.rimLightMix);

    // ===== Output =====
    output.color.rgb = surface.baseColor * lighting + rim + surface.emissive;
    output.color.rgb = ApplyFog(output.color.rgb, input.worldPosition); // 霧（色が決まった後に混ぜる）
    output.color.a = surface.alpha;
    if (output.color.a == 0.0)
    {
        discard;
    }

    return output;
}

#HLSL_END
