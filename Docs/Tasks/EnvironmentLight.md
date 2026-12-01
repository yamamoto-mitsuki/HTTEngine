参考：
- Unity の Lighting ウィンドウ（Environment の Intensity Multiplier・Reflection Intensity Multiplier）：https://docs.unity3d.com/Manual/lighting-window.html
- Unreal の Sky Light（空から来る光の強さを Intensity で決める）：https://dev.epicgames.com/documentation/en-us/unreal-engine/sky-lights-in-unreal-engine
- IBL の拡散（irradiance）・鏡面（split-sum）の考え方（LearnOpenGL）：https://learnopengl.com/PBR/IBL/Diffuse-irradiance ・ https://learnopengl.com/PBR/IBL/Specular-IBL
- 手本にした作り：`Systems/Rendering3D/FogSystem.cpp`（シーンに1つの Component → System → SceneRenderer → カメラの定数バッファ）

# 環境光（空の光）の強さ

シーンに物を置いて見回すと、かなりまぶしい。調べると、原因は3つあった。

| 原因 | 中身 | どう直すか |
|---|---|---|
| **空の光が強すぎる**（一番大きい） | 既定の `skybox.hdr` は、上半分の明るさの平均が 0.78。PBR の環境光（IBL）は「色 × 0.78」くらいで全部の面に当たる。平行光源（強さ 1）は最大でも「色 × 0.32」なので、**空の光が太陽の 2〜2.5 倍**。どの向きの面も明るく、影もできないので白っぽくのっぺりする | **この md で、強さを決める Component を足す** |
| トーンマップが None | 1 を超えた所は 1 で切るだけなので、明るい所が白く飛ぶ | Settings の値だけ（パートI） |
| ブルームがかかりやすい | 0.75 より明るい所が光る。空の真ん中の明るさが 0.42、上半分の平均が 0.78 なので、空の多くと明るい物が光ってにじむ | Settings の値だけ（パートI） |

- **パートA ShaderConstants**：`EnvironmentLightData`（新しい）をカメラの定数バッファの最後に足す
- **パートB Camera.hlsli**：同じ並びを HLSL にも足す
- **パートC PBR.PS**：環境光に強さを掛ける
- **パートD SceneRenderer**：値を預かって、カメラの定数バッファへ書く
- **パートE EnvironmentLightComponent（新しい）**
- **パートF EnvironmentLightSystem（新しい）**
- **パートG EngineSystems**：登録・毎フレーム
- **パートH vcxproj**
- **パートI 確かめ方**（Sandbox の ShadowTest・Settings のトーンマップとブルーム）
- **パートJ Reference**

**A → B → C → D → E → F → G** の順に写すとビルドが通る（E・F を作ったら、そのたびに H の行を足す）。I・J は最後。

ブランチは `feature/EnvironmentLight`（`develop` 2deeaae から切った）。

## 0章 決めたこと

### 0.1 強さの値をどこに持つか

| 候補 | 選ばない理由・選ぶ理由 |
|---|---|
| `IBLEnvironment` に `SetIntensity` を足す | `IBLEnvironment` は「空の画像から焼いたキューブ」という**素材**。強さは「このシーンでどう使うか」という**設定**なので層が違う。それに IBL の定数バッファは焼いたときに1回書くだけで、毎フレーム書き換えると GPU が読んでいる途中の値を上書きしてしまう（リングバッファが要る） |
| Directional Light の Component に「環境光の強さ」を足す | 平行光源が無いシーン（夜・屋内）で環境光を決められなくなる。Unity・Unreal でも空の光は太陽とは別の設定 |
| `DefaultScene` などシーンのコードに書く | ゲームごと・シーンごとにエディタで変えられない。保存もされない |
| **シーンに1つの Component（`EnvironmentLightComponent`）を足す（選ぶ）** | Fog と同じ形。エディタで値を変えてすぐ見られ、シーンのファイルに保存される。Unity の Lighting の Environment・Unreal の Sky Light と同じ「シーンの空の光」の置き場所。この先「シーンごとに空の画像を変える」（SceneFlow.md の SF4）・空を回す、を足すときもここに足せばよい |

### 0.2 シェーダーへの渡し方

値は**カメラの定数バッファ（b0）の最後**に足す。霧と同じ所。

- カメラの定数バッファは、ビューごとに毎フレーム書き直すリングバッファなので、毎フレーム値が変わっても GPU とぶつからない。
- PBR.PS はもう `Buffers/Camera.hlsli` を読んでいる（`gCamera.worldPosition`）。新しいレジスタ・ルートシグネチャの変更が要らない。
- 最後に足すので、ほかの項目の位置は変わらない（`CameraData` は 224 → 240 バイト。1つの枠は 256 バイトなので収まる）。

### 0.3 項目

| 項目 | 掛ける所 | Unity で言うと |
|---|---|---|
| `intensity` | IBL の拡散（空から来る、ぼんやりした光）。IBL が無いときの Ambient にも掛ける | Environment Lighting の Intensity Multiplier |
| `reflectionIntensity` | IBL の鏡面（空の映り込み） | Environment Reflections の Intensity Multiplier |
| `skyIntensity` | 空の絵の明るさ（Camera の Background が Skybox のとき）。**物を照らす光は変わらない** | Skybox の Material の Exposure |

`Skybox` はもう `intensity_` と `SetIntensity` を持っていて、シェーダーも掛けている（`Skybox.PS` の 66 行）。今まで誰も呼んでいなかったので、ここから呼ぶ。

### 0.4 既定の値は変えない

- **Component が無いシーンは、全部 1（今までの見た目）**。今あるシーン（Sandbox・AL4_01・TD2_2）の見た目を変えないため。
- Component を付けたときの初期値も 1。付けただけでは何も変わらず、そこから下げる。
- トーンマップの初期値（None）・ブルームの Threshold（0.75）・平行光源の強さ（1）も、コードの初期値は変えない（共有の値。どのゲームの見た目も変わってしまう）。プロジェクトの Settings の値で直す（パートI）。

### 0.5 やらないこと（この先）

- 空を回したとき（`Skybox::SetRotationY`）に、IBL の光も一緒に回すこと。今は空の絵だけが回る。回す項目を足すときに、IBL の向きも合わせる。
- シーンごとに空の画像を変えること（SF4）。

## パートA ShaderConstants

`project/HTTEngine/Graphics/Pipeline/ShaderConstants.h`

`FogData` の `static_assert` の下（`// ===== カメラ =====` の上）に足す：

```cpp
// ===== 環境光（空から来る光）の強さ =====
// EnvironmentLightSystem が、シーンの Environment Light Component から毎フレーム書く（無ければ全部 1 ＝ 今までの見た目）
struct EnvironmentLightData {
	float intensity = 1.0f;           // 拡散（空から来る、ぼんやりした光）に掛ける。IBL が無いときの Ambient にも掛ける
	float reflectionIntensity = 1.0f; // 鏡面（空の映り込み）に掛ける
	float padA = 0.0f;
	float padB = 0.0f;
};
static_assert(sizeof(EnvironmentLightData) == 16, "HLSLのCameraの環境光の所と大きさが違います");
```

`CameraData` の最後（`inverseViewProj` の下）に1行足し、`static_assert` の大きさを 240 にする：

```cpp
// ===== カメラ =====
struct CameraData {
	Matrix4x4 viewProj;
	Vector3 worldPosition;
	float padA = 0.0f;
	Vector3 right; // ビルボード用
	float padB = 0.0f;
	Vector3 up; // ビルボード用
	float padC = 0.0f;
	FogData fog;                // 霧（3D のシェーダーの最後で、色に混ぜる。Fog.hlsli の ApplyFog）
	Matrix4x4 inverseViewProj;  // viewProj の逆行列（画面の位置と深度から、ワールドの位置へ戻す。デカールが使う）
	EnvironmentLightData environment; // 環境光の強さ（PBR の IBL に掛ける）
};
static_assert(sizeof(CameraData) == 240, "HLSLのCameraと大きさが違います");
```

- 最後に足すので、ほかの項目の位置は変わらない。
- `ShadowRenderer.cpp` の `CameraData lightCamera{};` は、`{}` で作るので `environment` は初期値の 1 が入る（ライトから見た深度だけを描くので、どちらでも絵は変わらない）。

## パートB Camera.hlsli

`project/HTTEngine/Shader/Data/Buffers/Camera.hlsli.shader`

`inverseViewProj` の下に足す：

```hlsl
    // --- 画面から戻す（C++ の inverseViewProj）---
    float4x4 inverseViewProj;  // viewProj の逆行列（画面の位置と深度から、ワールドの位置へ戻す。デカールが使う）
    // --- 環境光（C++ の EnvironmentLightData と同じ並び。使うのは PBR.PS）---
    float environmentIntensity;           // 拡散（空から来る、ぼんやりした光）に掛ける
    float environmentReflectionIntensity; // 鏡面（空の映り込み）に掛ける
    float environmentPadA;
    float environmentPadB;
};
ConstantBuffer<Camera> gCamera : register(b0);
```

## パートC PBR.PS

`project/HTTEngine/Shader/Data/Model/PBR.PS.shader`

### C.1 `CalcIBL` の最後

拡散と鏡面に、それぞれの強さを掛ける：

```hlsl
    // 鏡面：prefilterをR＋roughness→mipで、brdfを(NdotV,roughness)で引く
    float maxMip = float(gIBL.prefilterMipCount - 1);
    float32_t3 prefiltered = gTexturesCube[gIBL.prefilterIndex].SampleLevel(gSampler, R, roughness * maxMip).rgb;
    float2 brdf = gTextures[gIBL.brdfLutIndex].Sample(gSampler, float2(NdotV, roughness)).rg;
    float32_t3 specular = prefiltered * (F * brdf.x + brdf.y);

    // シーンの環境光の強さ（Environment Light Component。無ければ 1）
    return kD * diffuse * gCamera.environmentIntensity + specular * gCamera.environmentReflectionIntensity;
}
```

### C.2 `main` の環境光

IBL が無いときの Ambient にも、拡散の強さを掛ける（「環境光の強さ」が IBL のあるなしで効いたり効かなかったりしないように）。
上の古いコメント「環境光は今は定数で代用」は今の中身と合わないので消す：

```hlsl
    // 環境光（IBL。無効時はマテリアルの Ambient。どちらもシーンの環境光の強さを掛ける）
    float32_t3 ambient;
    if (gIBL.enabled != 0)
    {
        ambient = CalcIBL(N, V, albedo, F0, gMaterial.metallic, gMaterial.roughness);
    }
    else
    {
        ambient = gMaterial.ambient * albedo * gCamera.environmentIntensity;
    }
```

- 環境光を使うのは PBR だけ（Lambert・Half Lambert・Phong・Blinn Phong は環境光を持たない）なので、ほかの PS は直さない。

## パートD SceneRenderer

`project/HTTEngine/Graphics/Renderer/SceneRenderer.h`

### D.1 セッター

霧の `SetFog` の下に足す：

```cpp
	// --- 環境光（カメラの定数バッファに入れて、PBR のシェーダーが IBL に掛ける）---
	// 環境光の強さ（EnvironmentLightSystem が、シーンの Environment Light Component から毎フレーム書く。無ければ全部 1 を書く）
	static void SetEnvironmentLight(const EnvironmentLightData& environment) { instance_->environment_ = environment; }
```

### D.2 メンバー

`FogData fog_;` の下に足す：

```cpp
	FogData fog_;                                 // 霧の値（初期値は霧なし）
	EnvironmentLightData environment_;            // 環境光の強さ（初期値は全部 1 ＝ 今までの見た目）
```

`project/HTTEngine/Graphics/Renderer/SceneRenderer.cpp`

### D.3 `UploadCameraCB`

霧の行の下に足す：

```cpp
	// 霧：切ってあるビュー（エディタの Scene ビュー）には「霧なし」（濃さの上限が 0）を送る
	dst->fog = instance_->viewOptions_.fog ? instance_->fog_ : FogData{};
	// 環境光：どのビューにも同じ値（Scene ビューでも、ゲームと同じ明るさで見る）
	dst->environment = instance_->environment_;
	return instance_->cameraCB_->GetGPUVirtualAddress() + slot * kCameraSlotSize;
```

- 霧と違って View メニューで切れるようにはしない。Scene ビューで環境光だけ変わると、置いた物の色をゲームと違う明るさで決めてしまうため。

## パートE EnvironmentLightComponent（新しい）

`project/HTTEngine/Components/Lighting/EnvironmentLightComponent.h`

```cpp
#pragma once
#include <type_traits>

// 環境光（空から来る光）の強さ。シーンに1つ、どの Entity に付けてもよい Component（カテゴリ：Lighting）
// 値は EnvironmentLightSystem が毎フレーム SceneRenderer へ渡す（光の強さはカメラの定数バッファ、空の絵の明るさは Skybox）
// 有効な物が2つ以上あれば、先に見つかった1つだけを使う。1つも無ければ全部 1（空の画像の明るさのまま）。停止中のエディタでも掛かる

/// <summary>
/// 環境光（Unity の Lighting の Environment・Unreal の Sky Light の小さい版）
/// <para>空の画像（IBL）から来る光を、平行光源とは別に強めたり弱めたりする</para>
/// </summary>
struct EnvironmentLightComponent {
	bool enabled = true;              // false の間は全部 1（付けていないのと同じ）
	float intensity = 1.0f;           // 空から来る、ぼんやりした光の強さ（PBR の物の全部の面に当たる。下げると、平行光源の当たる面と影の差が出る）
	float reflectionIntensity = 1.0f; // 空の映り込みの強さ（つるつるした物・金属に写る空）
	float skyIntensity = 1.0f;        // 空の絵の明るさ（Camera の Background が Skybox のとき。物を照らす光は変わらない）
};

static_assert(std::is_trivially_copyable_v<EnvironmentLightComponent>);
```

- `skyIntensity` は光ではないが、「このシーンの空」の設定なのでここに置く（0.1 のとおり、空の画像・空の向きもこの先ここに足す）。

## パートF EnvironmentLightSystem（新しい）

### F.1 `project/HTTEngine/Systems/Lighting/EnvironmentLightSystem.h`

```cpp
#pragma once
#include "HTTEngine/Components/Lighting/EnvironmentLightComponent.h"

/// <summary>
/// Environment Light（環境光）を登録し、シーンの Environment Light Component の値を、毎フレーム SceneRenderer へ渡す
/// <para>光の強さはカメラの定数バッファ（b0）に入り、PBR.PS が IBL に掛ける。空の絵の明るさは Skybox へ渡す</para>
/// </summary>
class EnvironmentLightSystem {
public:
	// EnvironmentLightComponent を登録する（置き場所・保存・Inspector）。EntityManager::Initialize の後に呼ぶ
	static void Initialize();
	static void Release();

	/// <summary>
	/// 有効な Environment Light Component を探して、SceneRenderer へ渡す（無ければ全部 1）。停止中も呼ぶ（エディタで値を変えて、すぐ見られるように）
	/// </summary>
	static void Update();
};
```

### F.2 `project/HTTEngine/Systems/Lighting/EnvironmentLightSystem.cpp`

```cpp
#include "EnvironmentLightSystem.h"

#include <algorithm>
#include <memory>

#include "HTTEngine/ECS/ComponentSerializer.h"
#include "HTTEngine/ECS/ComponentUI.h"
#include "HTTEngine/ECS/EntityManager.h"
#include "HTTEngine/ECS/GameComponent.h"
#include "HTTEngine/Editor/Inspector/ComponentEditor.h"
#include "HTTEngine/Graphics/Pipeline/ShaderConstants.h"
#include "HTTEngine/Graphics/Renderer/SceneRenderer.h"
#include "HTTEngine/Scene/Skybox.h"

namespace {
//=============================================================================
// Inspector と 保存
//=============================================================================
void DescribeEnvironmentLight(ComponentUI& ui, EnvironmentLightComponent& value) {
	ui.Field("Enabled###enabled", value.enabled, Tip("外すと全部 1（空の画像の明るさのまま）"));
	ui.Label("シーンに1つ。空の画像から来る光（PBR の物）と、空の絵の明るさを決める");
	// ===== 物を照らす光 =====
	ui.Separator("Lighting");
	ui.Field("Intensity###intensity", value.intensity, AtLeast(0.0f).Tip("空から来る、ぼんやりした光の強さ。全部の面に当たるので、下げると平行光源の当たる面と影の差が出る（1 で空の画像のまま）"));
	ui.Field("Reflection Intensity###reflectionIntensity", value.reflectionIntensity, AtLeast(0.0f).Tip("空の映り込みの強さ。つるつるした物・金属に写る空の明るさ（1 で空の画像のまま）"));
	// ===== 空の絵 =====
	ui.Separator("Sky");
	ui.Field("Sky Intensity###skyIntensity", value.skyIntensity, AtLeast(0.0f).Tip("空の絵の明るさ（Camera の Background が Skybox のとき）。物を照らす光は変わらない。下げるとブルームで光る所が減る"));
}

// Environment Light Component の値を、シェーダーへ送る形にする（マイナスは 0 にする）
EnvironmentLightData ToEnvironmentLightData(const EnvironmentLightComponent& environment) {
	EnvironmentLightData data;
	data.intensity = (std::max)(environment.intensity, 0.0f);
	data.reflectionIntensity = (std::max)(environment.reflectionIntensity, 0.0f);
	return data;
}
} // namespace


//=============================================================================
// 初期化 / 解放
//=============================================================================
void EnvironmentLightSystem::Initialize() {
	// Environment Light の置き場所・保存・Inspector を登録する（見せ方は DescribeEnvironmentLight 1つで、保存と Inspector の両方に使う）
	EntityManager::RegisterComponent<EnvironmentLightComponent>();
	ComponentSerializer::Register<EnvironmentLightComponent>("EnvironmentLight", &DescribeEnvironmentLight);
	ComponentEditorRegistry::Register(std::make_unique<DescribedComponentEditor<EnvironmentLightComponent>>(
	    "Environment Light", "Lighting", &DescribeEnvironmentLight, "環境光（空の画像から来る光）と空の絵の明るさ。シーンに1つ、どの Entity に付けてもよい"));
}

void EnvironmentLightSystem::Release() {} // 持っている物は無い（SceneRenderer は先に消えていることがあるので、ここでは触らない）

//=============================================================================
// 毎フレーム
//=============================================================================
void EnvironmentLightSystem::Update() {
	// 有効な Environment Light を1つ探す（先に見つかった物。無ければ全部 1）
	// ForEach は途中で止められないので、見つけたら印を付けて、後の物は飛ばす
	EnvironmentLightData data;
	float skyIntensity = 1.0f;
	bool isFound = false;
	EntityManager::ForEach<EnvironmentLightComponent>([&data, &skyIntensity, &isFound](Handle<Entity> entity, const EnvironmentLightComponent& environment) {
		if (isFound || !environment.enabled || !EntityManager::IsActiveInHierarchy(entity)) {
			return;
		}
		data = ToEnvironmentLightData(environment);
		skyIntensity = (std::max)(environment.skyIntensity, 0.0f);
		isFound = true;
	});
	SceneRenderer::SetEnvironmentLight(data); // 見つからなければ、初期値（全部 1）のまま
	// 空の絵の明るさ（Skybox は SceneRenderer が持っている。無ければ 1 に戻す＝付けた物を消したときに元へ戻る）
	if (Skybox* skybox = SceneRenderer::GetSkybox()) {
		skybox->SetIntensity(skyIntensity);
	}
}
```

- 毎フレーム 1 を書き直すので、Component を消したり Enabled を外したりすると、すぐ元の明るさに戻る。
- 保存の名前は `"EnvironmentLight"`（シーンのファイルの中の名前。あとで変えると前のファイルが読めなくなるので、ここで決める）。

## パートG EngineSystems

`project/HTTEngine/Systems/EngineSystems.cpp`

### G.1 include

`LightSystem.h` の下に足す：

```cpp
#include "HTTEngine/Systems/Lighting/LightSystem.h"
#include "HTTEngine/Systems/Lighting/EnvironmentLightSystem.h"
```

### G.2 Initialize

```cpp
	LightSystem::Initialize();            // ライト
	EnvironmentLightSystem::Initialize(); // 環境光
```

### G.3 Release

```cpp
	LightSystem::Release();
	EnvironmentLightSystem::Release();
```

### G.4 Update

```cpp
	LightSystem::Update();                  // ライト更新
	EnvironmentLightSystem::Update();       // 環境光更新
	FogSystem::Update();                    // 霧更新
```

## パートH vcxproj

`project/HTTEngine.vcxproj`

`LightSystem.cpp` の行の下：

```xml
    <ClCompile Include="HTTEngine\Systems\Lighting\EnvironmentLightSystem.cpp" />
```

`LightComponent.h` の行の下：

```xml
    <ClInclude Include="HTTEngine\Components\Lighting\EnvironmentLightComponent.h" />
```

`LightSystem.h` の行の下：

```xml
    <ClInclude Include="HTTEngine\Systems\Lighting\EnvironmentLightSystem.h" />
```

`project/HTTEngine.vcxproj.filters`（それぞれ `LightSystem.cpp`・`LightComponent.h`・`LightSystem.h` のかたまりの下）：

```xml
    <ClCompile Include="HTTEngine\Systems\Lighting\EnvironmentLightSystem.cpp">
      <Filter>HTTEngine\Systems\Lighting</Filter>
    </ClCompile>
```

```xml
    <ClInclude Include="HTTEngine\Components\Lighting\EnvironmentLightComponent.h">
      <Filter>HTTEngine\Components\Lighting</Filter>
    </ClInclude>
```

```xml
    <ClInclude Include="HTTEngine\Systems\Lighting\EnvironmentLightSystem.h">
      <Filter>HTTEngine\Systems\Lighting</Filter>
    </ClInclude>
```

## パートI 確かめ方

### I.1 何も付けないときは今までと同じ

1. Debug・Development・Release でビルドする。
2. Sandbox を起動し、`ShadowTest` シーンを開く。**今までと同じ見た目**（Component が無いので全部 1）。

### I.2 Environment Light を付ける

1. `Directional Light` の Entity を選び、**Add Component → Lighting → Environment Light**。付けただけでは変わらない。
2. 値を動かして、次のとおりになるかを見る：

| 項目 | 動かすと |
|---|---|
| Intensity を 0 | PBR の物の、光が当たっていない面と影がほぼ黒になる（環境光が無い） |
| Intensity を 0.4 | 平行光源の当たる面と影の差がはっきり出る |
| Reflection Intensity を 0 | 金属・つるつるした物（Metallic が高い・Roughness が低い）に空が写らなくなる |
| Sky Intensity を 0.5 | 空の絵だけが暗くなる。物の明るさは変わらない |
| Enabled を外す | すぐ元の明るさに戻る |

3. Save → シーンを開き直して、値が残っているか。
4. Scene ビューと Game ビューで同じ明るさか。

### I.3 まぶしくない値の目安

Settings（プロジェクトの設定）と Component を合わせて、次の値から始める：

| 置き場所 | 項目 | 値 | 理由 |
|---|---|---|---|
| Environment Light | Intensity | 0.4 | 空の光を太陽より弱くする（下の平行光源と合わせて、だいたい 3：1） |
| Environment Light | Reflection Intensity | 0.5 | 映り込みも拡散に合わせて下げる |
| Environment Light | Sky Intensity | 0.6 | 空の絵がブルームで光りすぎないように |
| Directional Light | Intensity | 3 | 光が太陽の向きから来るようにして、物に立体感を出す |
| Settings → PostEffect → ToneMap | Mode | GT（アニメ調向き）か ACES | 明るい所が白く飛ばず、柔らかく 1 に近づく |
| Settings → PostEffect → Bloom | Threshold | 1.0〜1.5 | 空・白い物の全部が光らないように |

暗すぎ・明るすぎは最後に ToneMap の Exposure でまとめて合わせる（光の比を崩さずに全体を動かせる）。

- Settings の値は、プロジェクトのファイルに保存される（コードの初期値は変えない。0.4）。

## パートJ Reference

`Docs/Reference/09-Light.md` の最後（「影（平行光源）」の章の後）に足す：

````markdown
## 環境光（空の光）

**Add Component → Lighting → Environment Light**（`EnvironmentLightComponent`）。シーンに1つ（どの Entity でもよい。2つ以上あれば先に見つかった物）。
空の画像（IBL）から来る光と、空の絵の明るさを決める。**無ければ全部 1**（空の画像の明るさのまま）。

| 項目 | 意味 |
|---|---|
| `intensity` | 空から来る、ぼんやりした光の強さ（PBR の物の全部の面に当たる）。下げると、平行光源の当たる面と影の差が出る |
| `reflectionIntensity` | 空の映り込みの強さ（金属・つるつるした物） |
| `skyIntensity` | 空の絵の明るさ（Camera の Background が Skybox のとき）。物を照らす光は変わらない |

```cpp
EnvironmentLightComponent* environment = EntityManager::Get<EnvironmentLightComponent>(sun);
environment->intensity = 0.4f; // 空の光を弱めて、太陽の光を目立たせる
```

- 効くのは PBR の物だけ（ほかの Shader は環境光を持たない）。
- 空を回しても（`Skybox::SetRotationY`）、空の光の向きはまだ回らない。

```cpp
// ✗ だめな例
sunLight->intensity = 0.3f; // ✗ 全体がまぶしいのに太陽を弱める（空の光が勝って、もっとのっぺりする。environment->intensity を下げる）
```
````

`Docs/Reference/08-Rendering.md` の 45 行目（PBR は IBL が要る、の所）の後ろに1文足す：

```markdown
空の光の強さは Environment Light Component で決める（9章「環境光（空の光）」）。
```
