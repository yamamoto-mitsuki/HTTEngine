参照：[RenderStates.h](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)・[ShaderConstants.h](../../project/HTTEngine/Graphics/Pipeline/ShaderConstants.h)・[ModelSurface.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/ModelSurface.hlsli.shader)・[HalfLambert.PS.shader](../../project/HTTEngine/Shader/Data/Model/HalfLambert.PS.shader)・[ShadowReceiver.hlsli.shader](../../project/HTTEngine/Shader/Data/Shadow/ShadowReceiver.hlsli.shader)・[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)・[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)・[EngineComponents.cpp](../../project/HTTEngine/Components/EngineComponents.cpp)・[ModelRendererEditor.cpp](../../project/HTTEngine/Editor/Inspector/ModelRendererEditor.cpp)・[PrimitiveRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)・[8章 描画](../Reference/08-Rendering.md)・見た目の参考 [BAKUDO（Steam のスクリーンショット）](https://store.steampowered.com/app/2275860/BAKUDO/)・陰の色の考え方の参考 [VRM MToon（shadeColorFactor・shadingShiftFactor・shadingToonyFactor）](https://github.com/vrm-c/vrm-specification/blob/master/specification/VRMC_materials_mtoon-1.0/README.md)・前の作業 [ModelEmissive.md](ModelEmissive.md)・[ShadowMap.md](ShadowMap.md)

# トゥーンの陰（ShadingType：Toon）

ブランチ：`feature/ToonShading`（`develop` 821fedd から）。答え合わせの写しは scratchpad の worktree（ブランチ `answer-toon-shading`）。
写しでは、この md のコードのまま Debug のビルドが通り（エラー・エンジンの警告なし）、Sandbox の ToonShadingTest で見た目まで確かめた（Toon の球が2段になる・地面の影が黒でなく青紫になる・歩く人も2段になる）。
11-30：頼まれて、写経せずに本体（`feature/ToonShading`）へ直接入れた。Debug のビルドは通った（本体での起動・見た目は未確認）。Reference の 8章にも「トゥーンの陰」を足した。コミットはまだ。

## 1. 頼まれたこと
- アニメ調のシェーダーを入れたい。見た目の目標は BAKUDO。
- いくつかある中で、まず「トゥーンの陰」から入れる（輪郭線・リムライトはその後）。

## 2. 今の形と、足りない物
BAKUDO のキャラの陰は、次の3つでできている。

| 見た目 | 今のエンジン |
|---|---|
| 光の側と陰の側の **2段**。境目は少しだけぼける | 無い。Lambert・HalfLambert・Phong・PBR は、明るさがなめらかに変わる |
| 陰は黒くならず、**色が付く**（赤い服の陰は暗い赤紫） | 無い。今の陰は「物の色 × 光の強さ」なので、暗くなるほど黒に近づく |
| 地面に落ちた影も、陰と**同じ色** | 影の量（`GetDirectionalShadow`）は読めるので、使えばそろう |

- 陰の付け方（PS）は `#PROGRAM` の `shading:` で選ばれる。`ShaderPackageLoader` がフォルダの `.shader` を全部読み、`(category, shading)` の組で引く。なので、**enum に `Toon` を足して、`shading: Toon` と書いた PS を置けば、Shading の欄から選べる**。
- 面の色（tint × マテリアルの色 × テクスチャ・自己発光・ディゾルブ）は `GetModelSurface` が作っている。Toon の PS もこれを通すので、テクスチャ・自己発光・ディゾルブはそのまま効く。

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| どこに足すか | `ShadingType` に `Toon` を足し、`Toon.PS.shader` を1つ置く | 今の陰の付け方（Lambert・PBR など）と同じ並び。Renderer・PSO・ルートシグネチャは変えなくてよい |
| 陰の作り方 | 光の当たり具合（Half Lambert の 0〜1）を、`Threshold` の前後 `Softness` の幅で `smoothstep` して「光の側の割合」にする。色は `lerp(陰の色, 白, 光の側の割合)` を物の色に掛ける | 2段・境目のぼかし・陰の色の3つを、値3つで決められる（VRM の MToon と同じ考え方） |
| 陰の色 | **物の色に掛ける色**（`Shade Color`。既定は少し青紫の (0.7, 0.65, 0.85)） | 掛ける形なら、テクスチャの模様が陰の中でも残る。1つの値で、どの色の物にも合う陰になる |
| 地面に落ちた影 | 光の側の割合に、影の量を掛ける | 影の中は陰の色と同じになる（黒くならない）。Directional Light の Shadow Strength もそのまま効く |
| 点光源・スポットライト | 同じ2段にして、減衰を掛けて足す | どのライトでも、同じ見た目の陰になる |
| 値の置き場所 | `ToonParams`（陰の色・Threshold・Softness）を作り、`MaterialParams` の中に `toon` として持つ | 陰の色はマテリアルの性質（肌と服で変えたい）。`MaterialParams` に入れると、Primitive Renderer・Elastic Surface・Polygon Renderer は何もしなくても値が届く。後でマテリアルの枠（.material）を作るときも、そのまま入る |
| Model Renderer で Override を入れていないとき | トゥーンの値は、Override に関係なくいつも Inspector の値を使う | glTF のマテリアルにはトゥーンの値が無い。今の Alpha Cutoff と同じ扱い |
| GPU に送る形 | `Material3dData` の終わりに16バイト×2を足す（陰の色・Threshold・Softness と余り3つ）。192 → 224 バイト | 空きが無いので足す。余りの3つは、次のリムライトで使える |
| 色の直し | 陰の色は sRGB で持ち、`Renderer::ApplyToon` でリニアに直す | 今の Ambient・Specular と同じ（Inspector の色は sRGB） |
| 環境光（IBL） | 入れない | 今の HalfLambert も入れていない。陰の色をマテリアルで決めるので、無くても真っ黒にならない。要るなら後で |
| 保存 | Model Renderer は `toonShadeColor`・`toonThreshold`・`toonSoftness` のキーで保存。Primitive は `DescribeMaterial` に同じ名前で足す | 前のシーンにはキーが無いので、読むときは既定の値のまま。Timeline の値のトラックからも、この名前で動かせる |

## 4. 写経
**パート A〜D が全部そろうまでは、正しく描かれない**（`Material3dData` とシェーダーの `ModelMaterial` の並びを同時に変えるため）。

### パート A：値（RenderStates.h・ShaderConstants.h・ModelSurface.hlsli）

**[RenderStates.h](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)**。`// ===== モデルマテリアルの調整用パラメータ` の上に足す。
```cpp
// ===== トゥーンの陰（ShadingType::Toon で使う。色はInspectorで選ぶsRGB。Rendererがリニアに直す）=====
// 光の当たり具合を「光の側」と「陰の側」の2段に分ける。陰の側は、物の色に shadeColor を掛けた色になる
struct ToonParams {
	Vector3 shadeColor = {0.7f, 0.65f, 0.85f}; // 陰の側で物の色に掛ける色（sRGB。白なら陰が無い。少し青紫に寄せると、黒く濁らないアニメらしい陰になる）
	float threshold = 0.5f;                    // 光と陰の境目（0〜1。光の当たり具合がこれより小さい所が陰。0.5 で光に真横の所。大きいほど陰が広い）
	float softness = 0.05f;                    // 境目のぼかしの幅（0 でくっきり。大きいほどなめらか）
};

```
同じファイルの `MaterialParams`。`alphaCutoff` の下に1行足す。
```cpp
	float alphaCutoff = 0.0f;                     // これ以下のアルファのピクセルを捨てる
	ToonParams toon;                              // トゥーンの陰（Toon のときだけ使う。読み込んだマテリアルに無いので、Model Renderer では Override に関係なくいつも効く）
};
```
同じファイルの `ShadingType`。`PBR` の下に `Toon` を足し、説明にも1行足す。
```cpp
	PBR,         // Cook-Torrance（GGX）物理ベース
	Toon,        // 光と陰の2段（アニメ調）
};
```
```cpp
	    {PBR, "物理ベース（Metallic・Roughness で、金属らしさ・ざらざら具合を決める）"},
	    {Toon, "アニメ調。光と陰の2段に分ける（Toon の Shade Color・Threshold・Softness）"},
	});
```

**[ShaderConstants.h](../../project/HTTEngine/Graphics/Pipeline/ShaderConstants.h)** の `Material3dData`。`dissolvePad` の下に足し、`static_assert` の 192 を 224 にする。
```cpp
	float dissolvePad = 0.0f;                       // 16 バイトにそろえる余り
	// --- トゥーンの陰（ToonParams を詰めた物。Toon の PS だけが読む）---
	Vector3 toonShadeColor = {1.0f, 1.0f, 1.0f};    // 陰の側で物の色に掛ける色（リニア）
	float toonThreshold = 0.5f;                     // 光と陰の境目（光の当たり具合 0〜1 の上の位置）
	float toonSoftness = 0.05f;                     // 境目のぼかしの幅
	float toonPad[3] = {};                          // 16 バイトにそろえる余り（後でリムライトなどを入れる）
};
// HLSL の定数バッファは 16 バイトずつに詰めるので、並びを変えたら .hlsli も同じに直す（大きさがずれたら、ここで止まる）
static_assert(sizeof(Material3dData) == 224,"Material3dData の大きさが ModelSurface.hlsli の ModelMaterial と違います");
```
- `float` 1つと `float[3]` で16バイト。HLSL では `float` の後の `float3` は、同じ16バイトの残り12バイトに入る（16バイトの境目をまたがない）ので、C++ と同じ並びになる。

**[ModelSurface.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/ModelSurface.hlsli.shader)** の `ModelMaterial`。C++ と同じ並びで、`dissolvePad` の下に足す。上のコメントの「192 バイト」も「224 バイト」にする。
```hlsl
    float dissolvePad;            // 16 バイトにそろえる余り
    // --- トゥーンの陰（C++ の Material3dData と同じ並び。Toon の PS だけが読む）---
    float32_t3 toonShadeColor;    // 陰の側で物の色に掛ける色（リニア）
    float toonThreshold;          // 光と陰の境目（光の当たり具合 0〜1 の上の位置）
    float toonSoftness;           // 境目のぼかしの幅
    float32_t3 toonPad;           // 16 バイトにそろえる余り
};
```

### パート B：シェーダー（Toon.PS.shader）

**新しいファイル** `project/HTTEngine/Shader/Data/Model/Toon.PS.shader`。[HalfLambert.PS.shader](../../project/HTTEngine/Shader/Data/Model/HalfLambert.PS.shader) と同じ形で、光の計算だけが違う。
```hlsl
#META
stage:   PS
profile: ps_6_0
#META_END

#PROGRAM
category: Model
shading:  Toon
vs:       Object3dVS
#PROGRAM_END

#HLSL
#include "Object3d.hlsli"
#include "ModelSurface.hlsli"
#include "Buffers/Camera.hlsli"
#include "Buffers/Light.hlsli"
#include "Shadow/ShadowReceiver.hlsli"
#include "Fog/Fog.hlsli"

// アニメ調の陰（トゥーン）
// 光の当たり具合を「光の側」と「陰の側」の2段に分ける。陰の側は、物の色に Shade Color を掛けた色になる
// 1つのライトの明るさ = 物の色 × lerp(Shade Color, 1, 光の側の割合) × ライトの色 × 強さ（× 減衰）


// ===== 光の側の割合（0：陰 1：光）=====
// lightAmount は光の当たり具合（Half Lambert の 0〜1。0.5 で光に真横）
// Threshold の前後 Softness の幅だけ、なめらかにつなぐ（smoothstep は、幅の間を S 字の曲線で 0 → 1 にする）
float ToonRamp(float lightAmount)
{
    float halfWidth = max(gMaterial.toonSoftness * 0.5f, 0.0001f); // 0 だと smoothstep が 0 で割るので、ごく小さい幅にする
    return smoothstep(gMaterial.toonThreshold - halfWidth, gMaterial.toonThreshold + halfWidth, lightAmount);
}

// ===== 1つのライトから、物の色に掛ける色 =====
// N：面の向き L：光の来る向き shadow：光が届く割合（平行光源の影。1：届く 0：影）
// 影の量は2段にした後で掛ける（影の Strength がそのまま効く。影の中は陰の色になる）
float32_t3 ToonShade(float32_t3 N, float32_t3 L, float shadow)
{
    float lightAmount = dot(N, L) * 0.5f + 0.5f; // -1〜1 を 0〜1 に（Half Lambert と同じ。2乗はしない）
    float lit = ToonRamp(lightAmount) * shadow;
    return lerp(gMaterial.toonShadeColor, float32_t3(1.0f, 1.0f, 1.0f), lit);
}


PixelShaderOutput main(VertexShaderOutput input)
{
    // 面の色（tint × マテリアルの色 × テクスチャ。切り抜いたピクセルは、光の計算の前に捨てる）
    ModelSurface surface = GetModelSurface(input.texcoord);

    PixelShaderOutput output;
    float32_t3 N = normalize(input.normal);
    // 物の色に掛ける光（全部のライトを足す）
    float32_t3 lighting = { 0.0f, 0.0f, 0.0f };

    // ===== DirectionalLight =====
    {
        float32_t3 L = normalize(-gDirectionalLight.direction);
        float shadow = GetDirectionalShadow(input.position);
        lighting += ToonShade(N, L, shadow) * gDirectionalLight.color.rgb * gDirectionalLight.intensity;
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

            lighting += ToonShade(N, L, 1.0f) * light.color.rgb * light.intensity * factor;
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

            lighting += ToonShade(N, L, 1.0f) * light.color.rgb * light.intensity * factor;
        }
    }

    // ===== Output =====
    output.color.rgb = surface.baseColor * lighting + surface.emissive;
    output.color.rgb = ApplyFog(output.color.rgb, input.worldPosition); // 霧（色が決まった後に混ぜる）
    output.color.a = surface.alpha;
    if (output.color.a == 0.0)
    {
        discard;
    }

    return output;
}

#HLSL_END
```
- `lightAmount` は Half Lambert の 0〜1（光に正面 1・真横 0.5・真後ろ 0）。HalfLambert.PS のような2乗はしない（2乗すると、Threshold の 0.5 が真横からずれて分かりにくい）。
- 陰の側でも `lighting` は 0 にならず `Shade Color × ライト` になる。なので、ライトの色を変えると陰の色も一緒に変わる。
- 点光源の影は、今のエンジンには無いので 1（いつも届く）を渡す。

**ファイルを足したので、プロジェクトにも足す**（AGENTS.md の決まり）。Visual Studio のソリューションエクスプローラーで `HTTEngine/Shader/Data/Model` のフィルターを右クリック →「追加」→「既存の項目」で `Toon.PS.shader` を選ぶ。`.vcxproj` と `.vcxproj.filters` の両方に入る。
手で書くなら、`Phong.PS.shader` の行の下にそれぞれ足す。
```xml
    <None Include="HTTEngine\Shader\Data\Model\Toon.PS.shader" />
```
```xml
    <None Include="HTTEngine\Shader\Data\Model\Toon.PS.shader">
      <Filter>HTTEngine\Shader\Data\Model</Filter>
    </None>
```

### パート C：GPU に送る（Renderer）

**[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)** の `MaterialValues`。`emissiveTexture` の下に足す。
```cpp
		uint32_t emissiveTexture = 0;                 // 自己発光のテクスチャ（TextureManager の番号。0 は白）
		// --- トゥーンの陰（MaterialParams::toon から。Config が material を持たないときは陰なし）---
		Vector3 toonShadeColor = {1.0f, 1.0f, 1.0f};  // 陰の側で物の色に掛ける色（リニア。白なら陰なし）
		float toonThreshold = 0.5f;                   // 光と陰の境目
		float toonSoftness = 0.05f;                   // 境目のぼかしの幅
	};
```
同じファイル。`ToMaterialValues` の宣言の下に足す。
```cpp
	static MaterialValues ToMaterialValues(const MaterialParams& params);
	// トゥーンの陰を MaterialValues に詰める（陰の色は sRGB → リニア。読み込んだマテリアルには無いので、モデルでもいつも Inspector の値から）
	static void ApplyToon(MaterialValues& values, const ToonParams& toon);
```

**[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)**。`ToMaterialValues` の最後に1行足し、その下に `ApplyToon` を足す。
```cpp
	values.roughness = params.roughness;
	ApplyToon(values, params.toon);
	return values;
}

// ===== トゥーンの陰を詰める（陰の色は sRGB → リニア）=====
void Renderer::ApplyToon(MaterialValues& values, const ToonParams& toon) {
	values.toonShadeColor = SrgbToLinear(toon.shadeColor);
	values.toonThreshold = std::clamp(toon.threshold, 0.0f, 1.0f);
	values.toonSoftness = (std::max)(toon.softness, 0.0f);
}
```
`ResolveModelMaterial` の else（読み込んだ値を使う方）の終わりに足す。Override の方は `ToMaterialValues` の中で詰めている。
```cpp
		values.roughness = imported->roughness;
		// トゥーンの陰は読み込んだマテリアルに無いので、Override に関係なくいつも Inspector の値（切り抜きと同じ）
		ApplyToon(values, config.material.toon);
	}
```
`MakeMaterial3dData` の最後に足す。
```cpp
	material.emissiveIntensity = values.emissiveIntensity;
	material.toonShadeColor = values.toonShadeColor;
	material.toonThreshold = values.toonThreshold;
	material.toonSoftness = values.toonSoftness;
	return material;
```
- Primitive は `PrimitiveRenderSystem::ApplyMaterial` が `config.material = &material.params` を入れているので、`PushMesh` の `ToMaterialValues` を通って届く。足す所は無い。
- `(std::max)` の括弧は、`Windows.h` の `max` マクロとぶつからないようにするため（このファイルは `Windows.h` を読んでいる）。

### パート D：Inspector と保存

**[EngineComponents.cpp](../../project/HTTEngine/Components/EngineComponents.cpp)** の `DescribeModelRenderer`（保存の並び）。`alphaCutoff` の下に足す。
```cpp
	ui.Field("alphaCutoff", value.material.alphaCutoff);
	// --- トゥーンの陰（前のシーンには無いキーなので、読むときは既定のまま）---
	ui.ColorField("toonShadeColor", value.material.toon.shadeColor);
	ui.Field("toonThreshold", value.material.toon.threshold);
	ui.Field("toonSoftness", value.material.toon.softness);
```

**[ModelRendererEditor.cpp](../../project/HTTEngine/Editor/Inspector/ModelRendererEditor.cpp)** の `DrawComponent`。`Material` の `TreeNode` が閉じた後、`// --- ディゾルブ` の上に足す。
```cpp
	// --- トゥーンの陰（Shading が Toon のときだけ使う。読み込んだマテリアルに無いので、Override に関係なくいつも効く）---
	if (ImGui::TreeNode("Toon")) {
		ToonParams& toon = render.material.toon;
		ui.ColorField("Shade Color", toon.shadeColor, Tip("陰の側で物の色に掛ける色（白なら陰が無い）。黒に近づけず、少し青紫などに寄せると、濁らないアニメらしい陰になる"));
		ui.Field("Threshold", toon.threshold, Range(0.0f, 1.0f).Tip("光と陰の境目。光の当たり具合（光に正面 1・真横 0.5・真後ろ 0）がこれより小さい所が陰になる。大きいほど陰が広い"));
		ui.Field("Softness", toon.softness, Range(0.0f, 1.0f).Tip("境目のぼかしの幅（0 でくっきり。大きいほどなめらか）"));
		ImGui::TreePop();
	}

```
- `ui` は関数の初めにある `GetInspectorUI()`（Model・Texture の欄と同じ物）。`Range`・`Tip` で、Primitive と同じ範囲と説明の出し方にそろう。

**[PrimitiveRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)** の `DescribeMaterial`。`Emissive Intensity` の下、`// ===== デカール =====` の上に足す。
```cpp
	// ===== トゥーンの陰（Toon のときだけ使う）=====
	ToonParams& toon = material.params.toon;
	ui.ColorField(label("Toon Shade Color", "toonShadeColor").c_str(), toon.shadeColor, Tip("Toon の陰の側で物の色に掛ける色（白なら陰が無い）。黒に近づけず、少し青紫などに寄せると、濁らないアニメらしい陰になる"));
	ui.Field(label("Toon Threshold", "toonThreshold").c_str(), toon.threshold, Range(0.0f, 1.0f).Tip("Toon の光と陰の境目。光の当たり具合（光に正面 1・真横 0.5・真後ろ 0）がこれより小さい所が陰になる。大きいほど陰が広い"));
	ui.Field(label("Toon Softness", "toonSoftness").c_str(), toon.softness, Range(0.0f, 1.0f).Tip("Toon の境目のぼかしの幅（0 でくっきり。大きいほどなめらか）"));
```
- ここは Primitive Renderer・Elastic Surface・Polygon Renderer で共通なので、3つ全部に欄が出る。

## 5. 確かめ方
1. Debug でビルドし、Sandbox を起動する。
2. `project/Sandbox/Resources/scenes/ToonShadingTest.scene.json` を開く（置いてある）。
   - 左から HalfLambert の球・Toon の球（既定の値）・Toon の球（くっきり・陰を広く・陰の色を濃い紫）・Toon の歩く人。地面も Toon。
3. 見る所
   - Toon の球が、光の側と陰の側の2段に分かれ、陰が黒ではなく紫寄りになっている。
   - 球の影が落ちた地面が、地面の陰と同じ色になっている（黒く抜けない）。
   - Inspector の Toon の Threshold を動かすと境目が動き、Softness を 0 にするとくっきりする。
   - 歩く人（スキンのあるモデル）も2段になる。
   - 前のシーン（ShadowTest など）を開いても、見た目が変わっていない（Material3dData を大きくしたので、ずれていないかの確認）。

## 6. この後（今回はやらない）
| 何 | メモ |
|---|---|
| リムライト（縁の明るい線） | `Material3dData` の `toonPad` の所に、色と幅を入れる。Toon の PS の中で、視線と面の向きの角度から足すだけ |
| 輪郭線 | 背面法（法線の向きに少し膨らませて裏面だけを描く）を先に。背景にも欲しくなったら、深度の差で画面全体の線を足す |
| 環境光（IBL） | 陰の側が暗すぎる場面が出たら、陰の色に空の光を少し足す |
| 陰の色のテクスチャ | 肌・服で陰の色を変えたいとき（MToon の shadeMultiplyTexture） |
| 顔の影 | 法線を書き換える・SDF の顔の影。モデルの作り方（Blender）も関わる |
| マテリアルごとの値 | 今は物（Entity）ごとに1つ。マテリアルの枠（.material）を作るときに、枠ごとに持てるようにする |
