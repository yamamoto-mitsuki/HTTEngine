#META
stage:   VS
profile: vs_6_0
#META_END

#HLSL
#include "Object3d.hlsli"
#include "Buffers/Camera.hlsli"
#include "Buffers/ObjectTransform.hlsli"
#include "Object3dWorld.hlsli"


VertexShaderOutput main(VertexShaderInput input) {
    VertexShaderOutput output;

    // ワールドの位置と法線（ビルボードもここで。Object3dWorld.hlsli）
    float4 worldPos;
    float3 worldNormal;
    ToWorld(input.position, input.normal, worldPos, worldNormal);

    output.position = mul(worldPos, gCamera.viewProj);
    output.texcoord = input.texcoord;
    output.normal = worldNormal;
    output.worldPosition = worldPos.xyz;
    return output;
}
#HLSL_END
