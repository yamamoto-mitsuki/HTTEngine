#META
stage:   VS
profile: vs_6_0
#META_END

#HLSL
// 輪郭線のパスの VS（背面法）
// 頂点を法線の向きに Outline Width だけ外へ出す。PSO は表の面を描かないので、膨らんだ形の裏の面だけが残り、元の面より外にはみ出た所が線に見える
// 物の Shader に関係なく、Model の輪郭線はみんなこの VS を使う（RootSignature は物の Shader と同じ物。PSOManager が足している）
#include "Object3d.hlsli"
#include "Buffers/Camera.hlsli"
#include "Buffers/ObjectTransform.hlsli"
#include "Object3dWorld.hlsli"
#include "ModelSurface.hlsli"


VertexShaderOutput main(VertexShaderInput input) {
    VertexShaderOutput output;

    // ワールドの位置と法線（色を塗る VS と同じ。Object3dWorld.hlsli）
    float4 worldPos;
    float3 worldNormal;
    ToWorld(input.position, input.normal, worldPos, worldNormal);

    // --- 法線の向きに膨らませる ---
    // Keep Screen Width：カメラからの距離を掛ける。遠いほど太く出すと、画面の上では同じ太さに見える（Width はカメラから 1m の所での太さ）
    float width = gMaterial.outlineWidth;
    if (gMaterial.outlineKeepScreenWidth != 0)
    {
        width *= length(gCamera.worldPosition - worldPos.xyz);
    }
    worldPos.xyz += worldNormal * width;

    output.position = mul(worldPos, gCamera.viewProj);
    output.texcoord = input.texcoord;
    output.normal = worldNormal;
    output.worldPosition = worldPos.xyz;
    return output;
}
#HLSL_END
