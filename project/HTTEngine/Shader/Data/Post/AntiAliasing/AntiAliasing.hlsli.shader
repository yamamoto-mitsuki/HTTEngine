#META
stage: Include
#META_END

#HLSL
// ===== HDR の色 ⇔ 0〜1 の色（アンチエイリアスは 0〜1 の、見た目に近い色で掛ける）=====
// HDR のまま混ぜると、明るさ 10 の縁と 0.1 の背景を半分ずつ混ぜても 5 になり、トーンマップの後ではどちらも白に近い＝縁が直らない
// そこで、明るさで割って 0〜1 未満に縮め（Karis の戻せるトーンマップ）、ガンマ 2 を掛けてから掛け、後で戻す

// HDR → 0〜1（exposure は画面で見える明るさにそろえる倍率）
float32_t3 EncodeForAntiAliasing(float32_t3 hdr, float exposure)
{
    float32_t3 c = max(hdr * exposure, 0.0f); // 負の値は 0 に
    c /= 1.0f + max(c.r, max(c.g, c.b));      // どんなに明るくても 1 未満に収まる
    return sqrt(c);                           // 暗い所の差も縁として拾えるように
}

// 0〜1 → HDR（EncodeForAntiAliasing の逆）
float32_t3 DecodeFromAntiAliasing(float32_t3 encoded, float exposure)
{
    float32_t3 c = encoded * encoded;
    c /= max(1.0f - max(c.r, max(c.g, c.b)), 1.0e-4f); // 1 に近い所で割りすぎないように
    return c / exposure;
}

// 縮めた色の明るさ（目が感じる明るさに近い重み）
float LumaOf(float32_t3 encoded)
{
    return dot(encoded, float32_t3(0.299f, 0.587f, 0.114f));
}
#HLSL_END
