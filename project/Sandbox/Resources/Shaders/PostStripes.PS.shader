#META
stage:   PS
profile: ps_6_0
#META_END

#PROGRAM
category: PostEffect
vs:       FullscreenVS
#PROGRAM_END

#PROPERTIES
color:   Color  "Color"    "縞の色" 1, 0.3, 0.1, 1
count:   Float  "Count"    "画面の高さに入る縞の数" 12
speed:   Float  "Speed"    "流れる速さ（縞/秒）" 1
skyOnly: Toggle "Sky Only" "入れると、何も描いていない所（深度が一番奥）にだけ縞を出す" 0
#PROPERTIES_END

#HLSL
// テスト用：時間で斜めに流れる縞を足す（Post Effect Renderer の確かめ。time・aspect・深度を読む）
#include "Post/PostEffect.hlsli"

struct Material
{
    float32_t4 color; // 縞の色（リニア）
    float count;      // 画面の高さに入る縞の数
    float speed;      // 流れる速さ（縞/秒）
    uint32_t skyOnly; // 1 なら深度が一番奥の所だけ
};
ConstantBuffer<Material> gMaterial : register(b20);

float32_t4 main(PostEffectInput input) : SV_TARGET
{
    float32_t3 source = SampleSource(input.texcoord);
    // 縦横の比をそろえた斜めの座標（画面の高さが 1）を、時間でずらして縞にする
    float along = input.texcoord.x * gPostEffect.aspect + input.texcoord.y;
    float stripe = step(0.5f, frac(along * gMaterial.count - gPostEffect.time * gMaterial.speed));
    // 深度が一番奥（空）でない所は、Sky Only なら縞を出さない
    if (gMaterial.skyOnly != 0 && LoadDepth(input.texcoord) < 1.0f)
    {
        stripe = 0.0f;
    }
    float32_t3 striped = lerp(source, gMaterial.color.rgb, stripe);
    return float32_t4(ApplyWeight(source, striped), 1.0f);
}
#HLSL_END
