#META
stage: PS
profile : ps_6_0
#META_END

#HLSL
#include "Post/AntiAliasing/FXAA.hlsli"

// 縁に沿って端を探すときの、1 回ごとの歩幅（ピクセル）。近くは細かく、遠くは大きく進む（FXAA 3.11 の品質 39 と同じ並び）
static const uint32_t kSearchStepCount = 12;
static const float kSearchSteps[kSearchStepCount] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.5f, 2.0f, 2.0f, 2.0f, 2.0f, 4.0f, 8.0f};

static const uint32_t kDebugEdges = 1; // FXAADebugView::Edges

// 縮めた絵を読む（線形。ピクセルの間を読むと、両側の平均になる）
float32_t4 SampleEncoded(float32_t2 uv)
{
    return gTextures[gFXAA.encodedIndex].SampleLevel(gSamplerClamp, uv, 0);
}

// 隣のピクセルの明るさ
float LumaAt(float32_t2 uv, int2 offset)
{
    return gTextures[gFXAA.encodedIndex].SampleLevel(gSamplerClamp, uv, 0, offset).a;
}

// 色を HDR へ戻して書く
float32_t4 Output(float32_t3 encoded)
{
    return float32_t4(DecodeFromAntiAliasing(encoded, gFXAA.exposure), 1.0f);
}

float32_t4 main(VSOutput input) : SV_TARGET
{
    float32_t2 uv = input.texcoord;
    float32_t2 texel = gFXAA.texelSize;
    float32_t4 center = SampleEncoded(uv);

    // ===== 1. 縁か：上下左右との明るさの差が小さければ、何もしない =====
    float lumaM = center.a;
    float lumaN = LumaAt(uv, int2(0, -1));
    float lumaS = LumaAt(uv, int2(0, 1));
    float lumaW = LumaAt(uv, int2(-1, 0));
    float lumaE = LumaAt(uv, int2(1, 0));
    float lumaMax = max(lumaM, max(max(lumaN, lumaS), max(lumaW, lumaE)));
    float lumaMin = min(lumaM, min(min(lumaN, lumaS), min(lumaW, lumaE)));
    float range = lumaMax - lumaMin;
    if (range < max(gFXAA.edgeThresholdMin, lumaMax * gFXAA.edgeThreshold))
    {
        // 明るい所ほど大きな差が要る（明るい所の小さな差は目立たない）。暗い所は edgeThresholdMin で下を止める
        return (gFXAA.debugView == kDebugEdges) ? Output(center.rgb * 0.3f) : Output(center.rgb);
    }

    // ===== 2. 斜めの 4 つ =====
    float lumaNW = LumaAt(uv, int2(-1, -1));
    float lumaNE = LumaAt(uv, int2(1, -1));
    float lumaSW = LumaAt(uv, int2(-1, 1));
    float lumaSE = LumaAt(uv, int2(1, 1));

    // ===== 3. 細かいギザギザ：周りの平均と自分の差が大きいほど（1 ピクセルだけ飛び出た点・線ほど）ぼかす =====
    float lumaNS = lumaN + lumaS;
    float lumaWE = lumaW + lumaE;
    float average = (2.0f * (lumaNS + lumaWE) + (lumaNW + lumaNE + lumaSW + lumaSE)) / 12.0f;
    float subpixA = saturate(abs(average - lumaM) / range);
    float subpixB = (-2.0f * subpixA + 3.0f) * subpixA * subpixA; // smoothstep の形
    float subpixOffset = subpixB * subpixB * gFXAA.subpix;

    // ===== 4. 縁は横向きか縦向きか（上下の変わり方と、左右の変わり方を比べる）=====
    float edgeHorizontal = abs(-2.0f * lumaM + lumaNS) * 2.0f + abs(-2.0f * lumaE + lumaNE + lumaSE) + abs(-2.0f * lumaW + lumaNW + lumaSW);
    float edgeVertical = abs(-2.0f * lumaM + lumaWE) * 2.0f + abs(-2.0f * lumaN + lumaNW + lumaNE) + abs(-2.0f * lumaS + lumaSW + lumaSE);
    bool isHorizontal = edgeHorizontal >= edgeVertical; // 横向きの縁（上と下で明るさが変わる）

    // ===== 5. 縁は自分のどちら側か（差の大きい方）=====
    float luma1 = isHorizontal ? lumaN : lumaW; // 上（縦向きの縁なら左）
    float luma2 = isHorizontal ? lumaS : lumaE; // 下（縦向きの縁なら右）
    float gradient1 = abs(luma1 - lumaM);
    float gradient2 = abs(luma2 - lumaM);
    bool is1Steepest = gradient1 >= gradient2;
    float gradientScaled = 0.25f * max(gradient1, gradient2); // 端に着いたと見なす差
    float stepLength = isHorizontal ? texel.y : texel.x;      // 縁を横切る向きの 1 ピクセル
    float lumaLocalAverage;
    if (is1Steepest)
    {
        stepLength = -stepLength; // 上（左）へ
        lumaLocalAverage = 0.5f * (luma1 + lumaM);
    }
    else
    {
        lumaLocalAverage = 0.5f * (luma2 + lumaM);
    }

    // ===== 6. 縁に沿って両方向へ進み、縁の端を探す =====
    // 縁の上（自分と隣のピクセルの間）を進むので、線形で読むと両側の平均の明るさになる
    float32_t2 edgeUv = uv;
    if (isHorizontal)
    {
        edgeUv.y += stepLength * 0.5f;
    }
    else
    {
        edgeUv.x += stepLength * 0.5f;
    }
    float32_t2 along = isHorizontal ? float32_t2(texel.x, 0.0f) : float32_t2(0.0f, texel.y); // 縁に沿う向きの 1 ピクセル
    float32_t2 uv1 = edgeUv - along * kSearchSteps[0];
    float32_t2 uv2 = edgeUv + along * kSearchSteps[0];
    float lumaEnd1 = SampleEncoded(uv1).a - lumaLocalAverage;
    float lumaEnd2 = SampleEncoded(uv2).a - lumaLocalAverage;
    bool reached1 = abs(lumaEnd1) >= gradientScaled; // 平均から大きく外れた＝縁が終わった
    bool reached2 = abs(lumaEnd2) >= gradientScaled;
    [loop]
    for (uint32_t i = 1; i < kSearchStepCount && !(reached1 && reached2); ++i)
    {
        if (!reached1)
        {
            uv1 -= along * kSearchSteps[i];
            lumaEnd1 = SampleEncoded(uv1).a - lumaLocalAverage;
            reached1 = abs(lumaEnd1) >= gradientScaled;
        }
        if (!reached2)
        {
            uv2 += along * kSearchSteps[i];
            lumaEnd2 = SampleEncoded(uv2).a - lumaLocalAverage;
            reached2 = abs(lumaEnd2) >= gradientScaled;
        }
    }

    // ===== 7. 近い方の端からの距離で、隣とどれだけ混ぜるかを決める =====
    // 端に近いピクセルほど多く混ぜる（階段の一段を、斜めの線に見えるように埋める）
    float distance1 = isHorizontal ? (uv.x - uv1.x) : (uv.y - uv1.y);
    float distance2 = isHorizontal ? (uv2.x - uv.x) : (uv2.y - uv.y);
    bool isDirection1 = distance1 < distance2;
    float distanceFinal = min(distance1, distance2);
    float edgeLength = distance1 + distance2;
    float pixelOffset = 0.5f - distanceFinal / edgeLength;
    // 近い方の端の明るさの向きが、自分の向きと逆のときだけ混ぜる（階段の内側でなく、外の角の側だけ埋める）
    bool isLumaCenterSmaller = lumaM < lumaLocalAverage;
    bool isCorrectVariation = ((isDirection1 ? lumaEnd1 : lumaEnd2) < 0.0f) != isLumaCenterSmaller;
    float edgeOffset = isCorrectVariation ? pixelOffset : 0.0f;

    // ===== 8. 縁を横切る向きにずらして読む（線形で読むので、ずらした分だけ隣と混ざる）=====
    float finalOffset = max(edgeOffset, subpixOffset);
    float32_t2 finalUv = uv;
    if (isHorizontal)
    {
        finalUv.y += finalOffset * stepLength;
    }
    else
    {
        finalUv.x += finalOffset * stepLength;
    }

    // --- 目で確かめる用：混ぜた所を色で出す（赤＝横向きの縁・緑＝縦向きの縁。濃いほど多く混ぜた）---
    if (gFXAA.debugView == kDebugEdges)
    {
        float strength = saturate(finalOffset * 2.0f);
        return Output(isHorizontal ? float32_t3(strength, 0.0f, 0.0f) : float32_t3(0.0f, strength, 0.0f));
    }
    return Output(SampleEncoded(finalUv).rgb);
}
#HLSL_END
