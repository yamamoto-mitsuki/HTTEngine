#META
stage:   VS
profile: vs_6_0
#META_END

#HLSL
// 輪郭線のパスの VS（背面法）
// 頂点を輪郭線の向き（outlineNormal）に Outline Width だけ外へ出す。PSO は表の面を描かないので、膨らんだ形の裏の面だけが残り、元の面より外にはみ出た所が線に見える
// 物の Shader に関係なく、Model の輪郭線はみんなこの VS を使う（RootSignature は物の Shader と同じ物。PSOManager が足している）
#include "Object3d.hlsli"
#include "Buffers/Camera.hlsli"
#include "Buffers/ObjectTransform.hlsli"
#include "Object3dWorld.hlsli"
#include "ModelSurface.hlsli"


VertexShaderOutput main(VertexShaderInput input, uint32_t instanceId : SV_InstanceID) {
    VertexShaderOutput output;

    // --- 押し出す向き ---
    // 法線ではなく outlineNormal（同じ位置の頂点はみんな同じ向き）。角で分かれた頂点が別々の向きへ動くと、面のつなぎ目が割れて破片のように飛び出す
    // 作っていない頂点（コードで並べた形など。0 のまま）は法線を使う
    float3 direction = (dot(input.outlineNormal, input.outlineNormal) > 0.0f) ? input.outlineNormal : input.normal;

    // ワールドの位置と押し出す向き（色を塗る VS と同じ変換。Object3dWorld.hlsli）
    float4 worldPos;
    float3 worldNormal;
    ToWorld(gObjectTransforms[instanceId], input.position, direction, worldPos, worldNormal);

    // --- 押し出す向きに膨らませる ---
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
