#META
stage: Include
#META_END

#HLSL
#include "Resources/Texture.hlsli"
#include "Post/AntiAliasing/AntiAliasing.hlsli"

// FXAAPass::Param と同じ並び（16 バイト × 3）
struct FXAAParam
{
    float32_t2 texelSize;   // 1 ピクセルの UV（1/幅, 1/高さ）
    uint32_t sourceIndex;   // HDR の絵（縮める PS が読む）
    uint32_t encodedIndex;  // 縮めた絵（FXAA の PS が読む。a に明るさ）
    float exposure;         // 縮める前に掛け、戻した後に割る
    float subpix;           // 細かいギザギザ（1 ピクセルの点・線）をぼかす強さ（0〜1）
    float edgeThreshold;    // 縁とみなす明るさの差（近くの一番明るい所に対する割合）
    float edgeThresholdMin; // これより小さい差は、暗い所でも縁としない
    uint32_t debugView;     // FXAADebugView の番号
    float32_t3 padding;
};
ConstantBuffer<FXAAParam> gFXAA : register(b0);

struct VSOutput
{
    float32_t4 position : SV_Position;
    float32_t2 texcoord : TEXCOORD0;
};
#HLSL_END
