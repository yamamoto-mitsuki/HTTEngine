#META
stage:   PS
profile: ps_6_0
#META_END

#HLSL
// 輪郭線のパスの PS。線の色で塗る（光は当てない）
// 面の色（GetModelSurface）を通すので、切り抜き・ディゾルブで消えた所は線も消える
#include "Object3d.hlsli"
#include "ModelSurface.hlsli"
#include "Buffers/Camera.hlsli"
#include "Fog/Fog.hlsli"

PixelShaderOutput main(VertexShaderOutput input) {
    ModelSurface surface = GetModelSurface(input.texcoord);
    if (surface.alpha == 0.0f) {
        discard;
    }

    PixelShaderOutput output;
    // 線の色 × 物の色（Base Color Mix の割合だけ。1 なら物の色の濃い線になる）
    float32_t3 color = gMaterial.outlineColor * lerp(float32_t3(1.0f, 1.0f, 1.0f), surface.baseColor, gMaterial.outlineBaseColorMix);
    output.color.rgb = ApplyFog(color, input.worldPosition); // 霧（物と同じく、遠いほど霧の色に寄る）
    output.color.a = 1.0f;
    return output;
}
#HLSL_END
