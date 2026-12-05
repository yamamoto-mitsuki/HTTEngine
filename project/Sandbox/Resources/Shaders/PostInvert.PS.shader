#META
stage:   PS
profile: ps_6_0
#META_END

#PROGRAM
category: PostEffect
vs:       FullscreenVS
#PROGRAM_END

#PROPERTIES
tint: Color "Tint" "反転した色に掛ける色" 1, 1, 1, 1
#PROPERTIES_END

#HLSL
// テスト用：画面の色を反転する（Post Effect Renderer の確かめ）
#include "Post/PostEffect.hlsli"

struct Material
{
    float32_t4 tint; // 反転した色に掛ける色（リニア）
};
ConstantBuffer<Material> gMaterial : register(b20);

float32_t4 main(PostEffectInput input) : SV_TARGET
{
    float32_t3 source = SampleSource(input.texcoord);
    float32_t3 inverted = (1.0f - saturate(source)) * gMaterial.tint.rgb;
    return float32_t4(ApplyWeight(source, inverted), 1.0f);
}
#HLSL_END
