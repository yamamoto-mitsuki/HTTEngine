#META
stage: Include
#META_END

#HLSL
// 自分のポストエフェクト（#PROGRAM が category: PostEffect の Shader）が使う共通の物。全部の PostEffect の Shader が include する
// VS は FullscreenVS（画面全体を覆う三角形1枚）。PS は「前の段までの絵」を読み、この効果を掛けた色を返す
// 描く先は HDR の絵（トーンマップの前）。1 を超える明るさも書ける。この後のレンズのパスで、露出・トーンマップが掛かる
// "Resources/Texture.hlsli" をここで include するので、PostEffect の Shader では include しない（2回 include すると、同じ名前が2つになって止まる）
#include "Resources/Texture.hlsli"

// 共通の値（C++ の PostEffectFrameData と同じ並び）
struct PostEffectFrame
{
    uint32_t sourceIndex;   // 前の段までの絵（HDR。gTextures[] の番号）
    uint32_t depthIndex;    // 3D の深度（0〜1。gTextures[] の番号）
    float32_t2 screenSize;  // 絵のピクセル数
    float32_t2 texelSize;   // 1ピクセルの UV（1 ÷ screenSize）
    float aspect;           // 横 ÷ 縦
    float time;             // 秒（起動からの、スロー・ポーズ・一時停止で止まらない時間）
    float weight;           // 強さ（Post Effect Renderer の Weight。0〜1）
    float3 padA;
};
ConstantBuffer<PostEffectFrame> gPostEffect : register(b25);

// VS（FullscreenVS）の出力
struct PostEffectInput
{
    float32_t4 position : SV_Position; // xy がピクセルの真ん中
    float32_t2 texcoord : TEXCOORD0;   // 画面の UV（左上が (0,0)、右下が (1,1)）
};

// 前の段までの絵を UV で読む（線形で補間。はみ出した所は端の色）
float32_t3 SampleSource(float32_t2 uv)
{
    return gTextures[gPostEffect.sourceIndex].SampleLevel(gSamplerClamp, uv, 0.0f).rgb;
}

// 前の段までの絵をピクセルで読む（補間しない）
float32_t3 LoadSource(int32_t2 pixel)
{
    return gTextures[gPostEffect.sourceIndex].Load(int32_t3(pixel, 0)).rgb;
}

// 深度を UV で読む（0 が一番手前・1 が一番奥。何も描いていない所（空）は 1）
float LoadDepth(float32_t2 uv)
{
    int32_t2 pixel = int32_t2(saturate(uv) * (gPostEffect.screenSize - 1.0f));
    return gTextures[gPostEffect.depthIndex].Load(int32_t3(pixel, 0)).r;
}

// 元の絵と、効果を掛けた色を Weight で混ぜる（Weight 0 で元の絵・1 で効果を掛けた色）
float32_t3 ApplyWeight(float32_t3 source, float32_t3 effected)
{
    return lerp(source, effected, gPostEffect.weight);
}
#HLSL_END
