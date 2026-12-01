参照：[Toon.PS.shader](../../project/HTTEngine/Shader/Data/Model/Toon.PS.shader)・[ModelSurface.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/ModelSurface.hlsli.shader)・[Camera.hlsli.shader](../../project/HTTEngine/Shader/Data/Buffers/Camera.hlsli.shader)・[RenderStates.h](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)・[ShaderConstants.h](../../project/HTTEngine/Graphics/Pipeline/ShaderConstants.h)・[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)・[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)・[EngineComponents.cpp](../../project/HTTEngine/Components/EngineComponents.cpp)・[ModelRendererEditor.cpp](../../project/HTTEngine/Editor/Inspector/ModelRendererEditor.cpp)・[PrimitiveRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)・[8章 描画（トゥーンの陰）](../Reference/08-Rendering.md)・見た目の参考 [BAKUDO（Steam のスクリーンショット）](https://store.steampowered.com/app/2275860/BAKUDO/)・考え方の参考 [VRM MToon（parametricRimColorFactor・rimLightingMixFactor）](https://github.com/vrm-c/vrm-specification/blob/master/specification/VRMC_materials_mtoon-1.0/README.md)・前の作業 [ToonShading.md](ToonShading.md)

# リムライト（Toon の縁の明るい線）

ブランチ：`feature/ToonShading` の続き（3d10bdf の上）。答え合わせの写しは scratchpad の worktree（ブランチ `answer-rim-light`）。
写しでは、この md のコードのまま Debug のビルドが通り（エラー・エンジンの警告なし）、Sandbox の ToonShadingTest で見た目まで確かめた（Mix 1 の球は光の当たる側の縁だけ白く光り、Mix 0 の球は縁の全体が緑に光ってブルームが出る）。
11-30：頼まれて、写経せずに本体（`feature/ToonShading`）へ直接入れた。Debug のビルドは通った（本体での起動・見た目は未確認）。Reference の 8章にも Rim を足した。コミットはまだ。

## 1. 頼まれたこと
- トゥーンの陰の次の段。BAKUDO のキャラのように、体の縁に明るい線を入れて、背景から浮いて見えるようにする。

## 2. 今の形と、足りない物
- Toon の PS は、光の当たり具合（面の向きと光の向き）だけで色を決めている。**カメラから見た向き**は使っていない。
- 縁（輪郭の近く）は「カメラから見て、面が横を向いている所」。面の向き N とカメラへの向き V の内積 `dot(N, V)` が、正面で 1、横を向くほど 0 に近づく。これで縁が分かる。
- カメラの位置は `gCamera.worldPosition`（[Camera.hlsli](../../project/HTTEngine/Shader/Data/Buffers/Camera.hlsli.shader)）にもうある。BlinnPhong のハイライトも同じ物を使っている。Toon.PS も Camera.hlsli を読んでいるので、足す物は無い。
- 前の作業で `Material3dData` の終わりに余り（`toonPad[3]`）を取っておいた。ここにリムの値を入れる。

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| 縁の作り方 | `1 - dot(N, V)` が `1 - Rim Width` を超えた所を縁にする。境目は `Rim Softness` の幅で smoothstep | 陰の2段と同じ「しきい値＋ぼかし」の形。アニメ調なので、なめらかに広がる縁（pow のフレネル）ではなく、幅がはっきりした線にする |
| 足し方 | 光の計算の後に色を足す（自己発光と同じ） | 物の色が暗くても縁は光る。`Rim Intensity` を 1 より大きくすると HDR の明るさになり、ブルームで光る |
| 光に合わせるか | `Rim Light Mix`（0〜1）。0：どの向きの縁にも同じ色で出る。1：平行光源の「光の側の割合 × 光の色 × 強さ」を掛ける＝光の当たる側の縁だけに出て、影の中には出ない | BAKUDO のキャラの縁は光の当たる側に出ている（1）。必殺技などで全体を光らせたいときは 0 |
| 既定の値 | `Rim Intensity` 0（縁は無い）。ほかは Color 白・Width 0.3・Softness 0.05・Light Mix 1 | 前に Toon にした物の見た目が変わらない |
| 値の置き場所 | `ToonParams` に足す（`rimColor`・`rimIntensity`・`rimWidth`・`rimSoftness`・`rimLightMix`） | Toon の値と同じ所。Primitive・Model の両方に届く道は前の作業で通してある |
| GPU に送る形 | 色は `Rim Color × Rim Intensity` をリニアにして1つ（`rimColor`）にする。`toonPad[3]` を `rimWidth`・`rimSoftness`・`rimLightMix` にし、`rimColor` と余り1つの16バイトを足す。224 → 240 バイト | ディゾルブの境目の色と同じ詰め方（`ApplyDissolve`）。色の行は float3 なので、16バイトの頭から始める |
| PS の分け方 | 前の `ToonShade(N, L, shadow)` を、`ToonLit`（光の側の割合）と `ToonShade(lit)`（掛ける色）に分ける | 平行光源の「光の側の割合」を、陰とリムの両方に使うため（同じ計算を2回しない） |
| 点光源・スポットライト | リムには入れない | 縁の線は主の光（平行光源）に合わせる物。点光源ごとに縁が出ると、うるさくなる |
| 幅 0 | PS で分けて 0 を返す | smoothstep の始まりが 1 になり、ちょうど輪郭の1点だけ半分光るのを防ぐ |

**分かっている弱い所**：縁は面の向きで決まるので、**平らな面**（箱の面）は面全体が同じ値になる。斜めから見ると、面全体が光ることがある。丸いモデル（キャラ）向けの機能。

## 4. 写経
前と同じく、**パート A〜D が全部そろうまでは、正しく描かれない**（`Material3dData` とシェーダーの `ModelMaterial` の並びを同時に変えるため）。

### パート A：値（RenderStates.h・ShaderConstants.h・ModelSurface.hlsli）

**[RenderStates.h](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)** の `ToonParams`。`softness` の下に足す。
```cpp
	float softness = 0.05f;                    // 境目のぼかしの幅（0 でくっきり。大きいほどなめらか）
	// --- リムライト（縁の明るい線。物の縁＝カメラから見て面が横を向いている所に、色を足す）---
	Vector3 rimColor = {1.0f, 1.0f, 1.0f};     // 縁に足す色（sRGB）
	float rimIntensity = 0.0f;                 // 縁の明るさ（色に掛ける。0 なら縁は無い。1 より大きいと HDR の明るさになり、ブルームで光る）
	float rimWidth = 0.3f;                     // 縁の幅（0〜1。大きいほど内側まで広がる）
	float rimSoftness = 0.05f;                 // 縁の内側の境目のぼかしの幅（0 でくっきり）
	float rimLightMix = 1.0f;                  // 平行光源にどれだけ合わせるか（0：どの向きの縁にも出る 1：光の当たる側の縁だけに出て、光の色が掛かる）
};
```

**[ShaderConstants.h](../../project/HTTEngine/Graphics/Pipeline/ShaderConstants.h)** の `Material3dData`。`toonPad` の行を消して、代わりに下を入れる。`static_assert` の 224 を 240 にする。
```cpp
	float toonSoftness = 0.05f;                     // 境目のぼかしの幅
	float rimWidth = 0.3f;                          // リムライトの幅（0〜1）
	float rimSoftness = 0.05f;                      // リムライトの内側の境目のぼかしの幅
	float rimLightMix = 1.0f;                       // 平行光源に合わせる割合（0：どこでも 1：光の当たる側だけ）
	Vector3 rimColor = {0.0f, 0.0f, 0.0f};          // リムライトの色（リニア。Rim Color × Rim Intensity。黒なら縁は無い）
	float rimPad = 0.0f;                            // 16 バイトにそろえる余り
};
// HLSL の定数バッファは 16 バイトずつに詰めるので、並びを変えたら .hlsli も同じに直す（大きさがずれたら、ここで止まる）
static_assert(sizeof(Material3dData) == 240,"Material3dData の大きさが ModelSurface.hlsli の ModelMaterial と違います");
```
- `toonSoftness` と `rim〜` の3つで16バイト。`rimColor`（float3）と `rimPad` でもう16バイト。

**[ModelSurface.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/ModelSurface.hlsli.shader)** の `ModelMaterial`。C++ と同じに、`toonPad` の行を消して下を入れる。上のコメントの「224 バイト」も「240 バイト」にする。
```hlsl
    float toonSoftness;           // 境目のぼかしの幅
    float rimWidth;               // リムライトの幅（0〜1）
    float rimSoftness;            // リムライトの内側の境目のぼかしの幅
    float rimLightMix;            // 平行光源に合わせる割合（0：どこでも 1：光の当たる側だけ）
    float32_t3 rimColor;          // リムライトの色（リニア。Rim Color × Rim Intensity。黒なら縁は無い）
    float rimPad;                 // 16 バイトにそろえる余り
};
```

### パート B：シェーダー（Toon.PS.shader）

**[Toon.PS.shader](../../project/HTTEngine/Shader/Data/Model/Toon.PS.shader)**。直す所が多いので、`// アニメ調の陰（トゥーン）` の行から `#HLSL_END` の前までを、下と丸ごと入れ替える（上の `#META`〜`#include` はそのまま）。
```hlsl
// アニメ調の陰（トゥーン）
// 光の当たり具合を「光の側」と「陰の側」の2段に分ける。陰の側は、物の色に Shade Color を掛けた色になる
// 1つのライトの明るさ = 物の色 × lerp(Shade Color, 1, 光の側の割合) × ライトの色 × 強さ（× 減衰）
// リムライト（縁の明るい線）は、カメラから見て面が横を向いている所に Rim Color を足す（光の計算の後。自己発光と同じ足し方）


// ===== 光の側の割合（0：陰 1：光）=====
// lightAmount は光の当たり具合（Half Lambert の 0〜1。0.5 で光に真横）
// Threshold の前後 Softness の幅だけ、なめらかにつなぐ（smoothstep は、幅の間を S 字の曲線で 0 → 1 にする）
float ToonRamp(float lightAmount)
{
    float halfWidth = max(gMaterial.toonSoftness * 0.5f, 0.0001f); // 0 だと smoothstep が 0 で割るので、ごく小さい幅にする
    return smoothstep(gMaterial.toonThreshold - halfWidth, gMaterial.toonThreshold + halfWidth, lightAmount);
}

// ===== 1つのライトの、光の側の割合（0：陰 1：光）=====
// N：面の向き L：光の来る向き shadow：光が届く割合（平行光源の影。1：届く 0：影）
// 影の量は2段にした後で掛ける（影の Strength がそのまま効く。影の中は陰の色になる）
float ToonLit(float32_t3 N, float32_t3 L, float shadow)
{
    float lightAmount = dot(N, L) * 0.5f + 0.5f; // -1〜1 を 0〜1 に（Half Lambert と同じ。2乗はしない）
    return ToonRamp(lightAmount) * shadow;
}

// ===== 光の側の割合から、物の色に掛ける色 =====
float32_t3 ToonShade(float lit)
{
    return lerp(gMaterial.toonShadeColor, float32_t3(1.0f, 1.0f, 1.0f), lit);
}

// ===== 縁の割合（0：縁でない 1：縁）=====
// N：面の向き V：カメラへの向き
// 面がカメラに正面なら dot(N, V) が 1、横を向くほど 0 に近づく。1 - dot(N, V) が 1 - Rim Width を超えた所を縁にする
float ToonRim(float32_t3 N, float32_t3 V)
{
    if (gMaterial.rimWidth <= 0.0f) // 幅 0 なら縁は無い（物ごとに同じ値なので、分かれても遅くならない）
    {
        return 0.0f;
    }
    float edge = 1.0f - saturate(dot(N, V));
    float start = 1.0f - gMaterial.rimWidth;
    float halfWidth = max(gMaterial.rimSoftness * 0.5f, 0.0001f); // 0 だと smoothstep が 0 で割るので、ごく小さい幅にする
    return smoothstep(start - halfWidth, start + halfWidth, edge);
}


PixelShaderOutput main(VertexShaderOutput input)
{
    // 面の色（tint × マテリアルの色 × テクスチャ。切り抜いたピクセルは、光の計算の前に捨てる）
    ModelSurface surface = GetModelSurface(input.texcoord);

    PixelShaderOutput output;
    float32_t3 N = normalize(input.normal);
    float32_t3 V = normalize(gCamera.worldPosition - input.worldPosition); // カメラへの向き（リムライトに使う）
    // 物の色に掛ける光（全部のライトを足す）
    float32_t3 lighting = { 0.0f, 0.0f, 0.0f };
    // リムライトに掛ける平行光源の光（Rim Light Mix 1 のとき。光の側の割合 × 光の色 × 強さ）
    float32_t3 rimLight = { 0.0f, 0.0f, 0.0f };

    // ===== DirectionalLight =====
    {
        float32_t3 L = normalize(-gDirectionalLight.direction);
        float shadow = GetDirectionalShadow(input.position);
        float lit = ToonLit(N, L, shadow);
        float32_t3 lightColor = gDirectionalLight.color.rgb * gDirectionalLight.intensity;
        lighting += ToonShade(lit) * lightColor;
        rimLight = lit * lightColor;
    }

    // ===== PointLights =====
    {
        for (int i = 0; i < gPointLights.count; ++i)
        {
            PointLight light = gPointLights.lights[i];
            float32_t3 L = normalize(light.position - input.worldPosition);
            // 減衰（HalfLambert と同じ）
            float radius = max(light.radius, 0.0001f);
            float decay = max(light.decay, 0.0f);
            float distance = length(light.position - input.worldPosition);
            float factor = pow(saturate(-distance / radius + 1.0f), decay);

            lighting += ToonShade(ToonLit(N, L, 1.0f)) * light.color.rgb * light.intensity * factor;
        }
    }

    // ===== SpotLights =====
    {
        for (int i = 0; i < gSpotLights.count; ++i)
        {
            SpotLight light = gSpotLights.lights[i];
            float32_t3 toLight = light.position - input.worldPosition;
            float distance = length(toLight);
            float32_t3 L = toLight / max(distance, 0.0001f);
            // 減衰（距離と円錐）
            float factor = SpotLightFactor(light, L, distance);

            lighting += ToonShade(ToonLit(N, L, 1.0f)) * light.color.rgb * light.intensity * factor;
        }
    }

    // ===== RimLight =====
    // Rim Light Mix 0：縁の色そのまま（どの向きの縁にも出る） 1：平行光源の光を掛ける（光の当たる側の縁だけ。影の中には出ない）
    float32_t3 rim = gMaterial.rimColor * ToonRim(N, V) * lerp(float32_t3(1.0f, 1.0f, 1.0f), rimLight, gMaterial.rimLightMix);

    // ===== Output =====
    output.color.rgb = surface.baseColor * lighting + rim + surface.emissive;
    output.color.rgb = ApplyFog(output.color.rgb, input.worldPosition); // 霧（色が決まった後に混ぜる）
    output.color.a = surface.alpha;
    if (output.color.a == 0.0)
    {
        discard;
    }

    return output;
}

```
前から変わった所：
- `ToonShade(N, L, shadow)` を `ToonLit`（割合を返す）と `ToonShade(lit)`（色を返す）の2つに分けた。点光源・スポットライトの行は `ToonShade(ToonLit(N, L, 1.0f))` になる。
- `ToonRim` と、`main` の `V`・`rimLight`・`// ===== RimLight =====` を足した。`Output` で `+ rim` を足す。
- リムは物の色（`surface.baseColor`）に掛けない。縁の色そのものを足す（暗い服でも同じ明るさの線になる）。

### パート C：GPU に送る（Renderer）

**[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)** の `MaterialValues`。`toonSoftness` の下に足す。
```cpp
		float toonSoftness = 0.05f;                   // 境目のぼかしの幅
		Vector3 rimColor = {0.0f, 0.0f, 0.0f};        // リムライトの色（リニア。色 × 強さ。黒なら縁は無い）
		float rimWidth = 0.3f;                        // リムライトの幅
		float rimSoftness = 0.05f;                    // リムライトの内側の境目のぼかしの幅
		float rimLightMix = 1.0f;                     // 平行光源に合わせる割合
	};
```

**[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)** の `ApplyToon`。最後に足す。
```cpp
	values.toonSoftness = (std::max)(toon.softness, 0.0f);
	// リムライトの色は、Model Renderer の Color・Intensity と同じく「sRGB の色 × 明るさの倍率（リニアで掛ける）」→ リニア
	const Vector4 rim = SrgbToLinear(ApplyIntensity({toon.rimColor.x, toon.rimColor.y, toon.rimColor.z, 1.0f}, (std::max)(toon.rimIntensity, 0.0f)));
	values.rimColor = {rim.x, rim.y, rim.z};
	values.rimWidth = std::clamp(toon.rimWidth, 0.0f, 1.0f);
	values.rimSoftness = (std::max)(toon.rimSoftness, 0.0f);
	values.rimLightMix = std::clamp(toon.rimLightMix, 0.0f, 1.0f);
}
```
`MakeMaterial3dData` の最後に足す。
```cpp
	material.toonSoftness = values.toonSoftness;
	material.rimColor = values.rimColor;
	material.rimWidth = values.rimWidth;
	material.rimSoftness = values.rimSoftness;
	material.rimLightMix = values.rimLightMix;
	return material;
```
- `ApplyIntensity`・`SrgbToLinear(Vector4)` は `ApplyDissolve` の境目の色と同じ物（Color.h）。Intensity が 0 なら黒＝縁は無い。

### パート D：Inspector と保存

**[EngineComponents.cpp](../../project/HTTEngine/Components/EngineComponents.cpp)** の `DescribeModelRenderer`。`toonSoftness` の下に足す。
```cpp
	ui.Field("toonSoftness", value.material.toon.softness);
	ui.ColorField("rimColor", value.material.toon.rimColor);
	ui.Field("rimIntensity", value.material.toon.rimIntensity); // Timeline の値のトラックからは、この名前で動かす（光らせる・消す）
	ui.Field("rimWidth", value.material.toon.rimWidth);
	ui.Field("rimSoftness", value.material.toon.rimSoftness);
	ui.Field("rimLightMix", value.material.toon.rimLightMix);
```

**[ModelRendererEditor.cpp](../../project/HTTEngine/Editor/Inspector/ModelRendererEditor.cpp)** の `Toon` の `TreeNode`。`Softness` の下、`ImGui::TreePop();` の前に足す。
```cpp
		// --- リムライト（縁の明るい線）---
		ImGui::SeparatorText("Rim Light");
		ui.ColorField("Rim Color", toon.rimColor, Tip("縁に足す色"));
		ui.Field("Rim Intensity", toon.rimIntensity, AtLeast(0.0f).Tip("縁の明るさ（Rim Color に掛ける）。0 なら縁は無い。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る"));
		ui.Field("Rim Width", toon.rimWidth, Range(0.0f, 1.0f).Tip("縁の幅。カメラから見て面が横を向いている所ほど縁になる。大きいほど内側まで広がる"));
		ui.Field("Rim Softness", toon.rimSoftness, Range(0.0f, 1.0f).Tip("縁の内側の境目のぼかしの幅（0 でくっきり）"));
		ui.Field("Rim Light Mix", toon.rimLightMix, Range(0.0f, 1.0f).Tip("平行光源にどれだけ合わせるか。0：どの向きの縁にも同じ色で出る 1：光の当たる側の縁だけに出て、光の色と影が掛かる"));
```

**[PrimitiveRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)** の `DescribeMaterial`。`Toon Softness` の下に足す。
```cpp
	ui.ColorField(label("Rim Color", "rimColor").c_str(), toon.rimColor, Tip("Toon のリムライト（縁の明るい線）の色"));
	ui.Field(label("Rim Intensity", "rimIntensity").c_str(), toon.rimIntensity, AtLeast(0.0f).Tip("Toon の縁の明るさ（Rim Color に掛ける）。0 なら縁は無い。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る"));
	ui.Field(label("Rim Width", "rimWidth").c_str(), toon.rimWidth, Range(0.0f, 1.0f).Tip("Toon の縁の幅。カメラから見て面が横を向いている所ほど縁になる。大きいほど内側まで広がる"));
	ui.Field(label("Rim Softness", "rimSoftness").c_str(), toon.rimSoftness, Range(0.0f, 1.0f).Tip("Toon の縁の内側の境目のぼかしの幅（0 でくっきり）"));
	ui.Field(label("Rim Light Mix", "rimLightMix").c_str(), toon.rimLightMix, Range(0.0f, 1.0f).Tip("Toon の縁を平行光源にどれだけ合わせるか。0：どの向きの縁にも同じ色で出る 1：光の当たる側の縁だけに出て、光の色と影が掛かる"));
```

## 5. 確かめ方
1. Debug でビルドし、Sandbox で `ToonShadingTest` を開く（シーンはもう直してある。手前に青い球を2つ足し、歩く人にも縁を入れた）。
2. 見る所
   - 左手前の青い球（Rim Light Mix 1）：光の当たる側の縁だけが白く光り、陰の側の縁には出ない。
   - 右手前の青い球（Rim Light Mix 0）：縁の全体が緑に光り、Intensity 3 なのでブルームが出る。
   - 歩く人：体の縁に、少し黄色い線が出る。
   - 奥の赤い球（Rim Intensity 0 のまま）：前と同じ見た目（縁が出ない）。
   - Inspector で Rim Width・Rim Softness を動かすと、縁の太さ・ぼけ方が変わる。
3. 終わったら Reference の 8章「トゥーンの陰」に Rim の表を足す（こちらでやる）。

## 6. この後（今回はやらない）
| 何 | メモ |
|---|---|
| 輪郭線 | 次の段。背面法（法線の向きに少し膨らませて、裏面だけを線の色で描く）から。モデルごとに太さ・色 |
| 縁の幅を画面の大きさでそろえる | 今は面の向きだけで決まるので、遠くの物ほど縁が細く見える。気になったら深度の差を使う画面空間のリムにする |
| 縁を物の色に寄せる | 「縁の色 × 物の色」を混ぜる値（MToon の rim の乗算）。今は縁の色そのものを足す |
| 点光源のリム | 今は平行光源だけ |
