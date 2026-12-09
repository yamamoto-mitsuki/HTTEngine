#META
stage: PS
profile : ps_6_0
#META_END

#HLSL
#include "Post/AntiAliasing/FXAA.hlsli"

// HDR の絵を 0〜1 に縮め、a に明るさを入れる（FXAA は明るさだけで縁を探すので、毎回計算しないよう先に入れておく）
float32_t4 main(VSOutput input) : SV_TARGET
{
    float32_t3 hdr = gTextures[gFXAA.sourceIndex].SampleLevel(gSamplerClamp, input.texcoord, 0).rgb;
    float32_t3 encoded = EncodeForAntiAliasing(hdr, gFXAA.exposure);
    return float32_t4(encoded, LumaOf(encoded));
}
#HLSL_END
