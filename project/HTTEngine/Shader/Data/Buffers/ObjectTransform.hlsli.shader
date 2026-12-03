#META
stage: Include
#META_END

#HLSL
// 物ごとのワールド行列（C++ の ObjectTransformData と同じ並び。144 バイト）
struct ObjectTransform
{
    float4x4 world;
    float4x4 normalMatrix;
    uint billboardMode; // 0=なし 1=全方向 2=Y軸だけ（C++の BillboardMode と同じ並び）
    float3 padA;
};
// 1回の描画で描く物の分だけ並ぶ（インスタンシング。同じ形・同じ見た目の物を、RenderQueue が1回の描画にまとめる）
// VS は SV_InstanceID 番目を読む。1つだけ描くときは 1 個だけ入っている
// レジスタの space2：gTextures（t0, space0）・gTexturesCube（t0, space1）と重ならないように
StructuredBuffer<ObjectTransform> gObjectTransforms : register(t0, space2);
#HLSL_END
