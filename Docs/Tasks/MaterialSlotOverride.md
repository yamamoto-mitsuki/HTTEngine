参照：[RenderStates.h](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)・[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)・[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)・[ModelRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/ModelRenderSystem.cpp)・[ModelRendererComponent.h](../../project/HTTEngine/Components/Rendering3D/ModelRendererComponent.h)・[EngineComponents.cpp](../../project/HTTEngine/Components/EngineComponents.cpp)・[ModelRendererEditor.cpp](../../project/HTTEngine/Editor/Inspector/ModelRendererEditor.cpp)・[FixedList.h](../../project/HTTEngine/Core/FixedList.h)・[FixedString.h](../../project/HTTEngine/String/FixedString.h)・[8章 描画](../Reference/08-Rendering.md)・前の作業 [ListField.md](ListField.md)（ui.ListField・FixedList）・[ModelEmissive.md](ModelEmissive.md)（emissiveIntensity）
- Unity の Renderer.materials（マテリアルの枠ごとに差し替える）：https://docs.unity3d.com/ScriptReference/Renderer-materials.html
- Unity の MaterialPropertyBlock（物ごとに値だけ上書きする）：https://docs.unity3d.com/ScriptReference/MaterialPropertyBlock.html
- Unreal の Dynamic Material Instance（枠ごとに実行中に値を変える）：https://dev.epicgames.com/documentation/en-us/unreal-engine/instanced-materials-in-unreal-engine
- `std::ranges::find_if`：https://en.cppreference.com/w/cpp/algorithm/ranges/find
- Dear ImGui の BeginDisabled：https://github.com/ocornut/imgui/blob/master/imgui.h （`BeginDisabled` の所）

# マテリアルの名前ごとの上書き（Material Slot Override）

ブランチ：`feature/MaterialSlotOverride`（`develop` 0c307ff から）。

## 1. 頼まれたこと
- 1つのモデルの中の、**決まったマテリアルだけ**色を変えたい。
- 使い道：ボスの背中のクリスタル（`BetaJagd_Body.glb` のマテリアル `BOSS_Crystal`）を、攻撃が当たるたびに違う色にする。

## 2. 今の形と、足りない物
- Model Renderer で色を変える道は、物ごとの `color`・`intensity` と、`overrideMaterial`（`material` の値を使う）。**どちらもモデルの全部のメッシュに同じ値**が入る（`Renderer::DrawModel` のメッシュの for で、`config.color`・`config.material` をそのまま使っている）。
- `color` は自己発光（Emissive）に掛からない。クリスタルのように**光で見えている物は、`color` では色が変わらない**。
- `overrideMaterial` で Emissive を変えると、ほかのマテリアル（体・目・ブースター）まで全部同じ値になる。

`BetaJagd_Body.glb` のマテリアル：

| 番号 | 名前 | 使っている所 |
|---|---|---|
| 0 | `beta_jagd_body` | 体のほとんど（テクスチャ）。クリスタルの枠も |
| 1 | `BOSS_Eye` | 目・肩の光（オレンジ。Emissive） |
| 2 | `BOSS_Crystal` | **クリスタルの光る本体だけ**（紫。Emissive） |
| 3 | `BOSS_Beam` | 脚のブースター（ピンク。Emissive） |

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| 何で選ぶか | **マテリアルの名前** | メッシュの番号は、glb を出し直すと変わる。名前は Blender で変えない限り同じで、Inspector の Model Materials の一覧にも同じ名前で出る。1つの glTF メッシュは assimp がマテリアルごとに分けて読むが、分けた物はどれも同じ名前なので、メッシュの名前では本体と枠を見分けられない |
| 同じ名前のマテリアルが2つあるとき | 両方変わる | `ImportedMaterial::name` の説明どおり、名前はぶつかることがある。ぶつかったら Blender で名前を分ける |
| 持ち方 | `ModelRendererComponent` に `FixedList<MaterialSlotOverride, 8> slotOverrides` | Component は memcpy で写せる型しか持てない（std::vector・std::string は持てない）。FixedList・FixedString なら写せて、`ui.ListField` で Inspector・保存がそのまま使える |
| 名前の長さ | `FixedString<64>`（63 バイトまで） | マテリアルの名前は短い。長すぎる名前は切れて合わなくなる（Inspector で切れた名前が見える） |
| 何を上書きするか | Base Color と Emissive（色・強さ）だけ。それぞれ入れる・入れないを選べる | 今の使い道は「色を変える」だけ。Specular〜Roughness まで持つと 1 つが大きくなり、8 つで Component が太る。要るようになったら足す |
| 上書きの順番 | 読み込んだ値 → `overrideMaterial`（全部） → **名前ごとの上書き** | 名前で指した方が細かい指定なので、後に掛けて勝たせる |
| テクスチャ | そのまま | Base Color はテクスチャに掛ける色（今までと同じ）。クリスタルはテクスチャが無いので、色がそのまま出る |
| 置き場所の型 | `MaterialSlotOverride` は `RenderStates.h`（`MaterialParams` の隣） | Renderer（Graphics の層）が Component を知らないで済むように。`MaterialParams` と同じ考え方 |
| 名前で探す関数 | `FindMaterialSlotOverride`（`RenderStates.h` の inline） | Renderer・Inspector・ゲームの Script の3か所が同じ探し方をする |
| 保存と Inspector | 要素1つの見せ方 `DescribeMaterialSlotOverride` を1つだけ書き、保存（`EngineComponents.cpp`）と Inspector（`ModelRendererEditor.cpp`）で使い回す | 同じ並びを2回書かない。ラベルは `"表示名###保存のキー"` にして、Inspector では読みやすい名前、ファイルではメンバ変数の名前にする |
| 足し方 | Model Materials の一覧の各行に **Slot** ボタン。押すと、そのマテリアルの今の値から始まる上書きを足す | 名前を手で打たずに済む。足した直後は見た目が変わらないので、そこから色を触ればよい |
| 前に保存したシーン | `slotOverrides` のキーが無ければ空のまま | 前の見た目のまま読める |

新しいファイルは無い（vcxproj は直さない）。

## 4. 写経

パートは **A → B → C → D の順に写す**。A の後・B の後・C の後の、どこでもビルドできる（B までで描けるが、C までは Inspector に出ず保存もされない）。

### パート A：上書き1つの形（RenderStates.h）

`project/HTTEngine/Graphics/Pipeline/RenderStates.h`

#### A-1 include を足す

```cpp
#pragma once
#include <array>
#include <string>
#include <compare>
#include <cstdint>
#include <algorithm>   // ← 足す（std::ranges::find_if）
#include <string_view> // ← 足す

#include <d3d12.h>

#include "HTTEngine/Core/EnumTips.h"
#include "HTTEngine/Core/FixedList.h"     // ← 足す
#include "HTTEngine/Math/MathIncludes.h"
#include "HTTEngine/String/FixedString.h" // ← 足す
```

#### A-2 `MaterialParams` の `};` の後（`DissolveParams` の前）に足す

```cpp
// ===== マテリアルの名前ごとの上書き（Model Renderer。読み込んだマテリアルのうち、名前が合う物だけ色と自己発光を差し替える）=====
// 色は Inspector で選ぶ sRGB。Renderer がリニアに直す。overrideMaterial（全部のメッシュに同じ値）より後に掛ける
struct MaterialSlotOverride {
	FixedString<64> name;                         // 上書きするマテリアルの名前（Inspector の Model Materials に出る名前＝Blender のマテリアル名）。同じ名前の物が2つあれば両方変わる
	bool overrideBaseColor = false;               // true：baseColor を、読み込んだ物の色の代わりに使う
	Vector4 baseColor = {1.0f, 1.0f, 1.0f, 1.0f}; // 物の色（sRGB。A は不透明度。Model Renderer の Color とテクスチャに掛ける）
	bool overrideEmissive = false;                // true：emissive・emissiveIntensity を、読み込んだ自己発光の代わりに使う
	Vector3 emissive = {0.0f, 0.0f, 0.0f};        // 自己発光の色（sRGB）
	float emissiveIntensity = 1.0f;               // 自己発光の強さ（emissive に掛ける。1 より大きいと HDR の明るさになり、ブルームで光る）
};

// 1つのモデルで上書きできるマテリアルの数
inline constexpr size_t kMaxMaterialSlotOverrides = 8;
using MaterialSlotOverrides = FixedList<MaterialSlotOverride, kMaxMaterialSlotOverrides>;

// ===== 名前で上書きを探す（無ければ nullptr）=====
// std::ranges::find_if：条件に合う最初の要素を探す（無ければ end を返す）。FixedList の begin・end は要素のポインタなので、見つけた物はそのままポインタになる
inline MaterialSlotOverride* FindMaterialSlotOverride(MaterialSlotOverrides& overrides, std::string_view name) {
	MaterialSlotOverride* found = std::ranges::find_if(overrides, [name](const MaterialSlotOverride& slot) { return slot.name == name; });
	return found != overrides.end() ? found : nullptr;
}
inline const MaterialSlotOverride* FindMaterialSlotOverride(const MaterialSlotOverrides& overrides, std::string_view name) {
	const MaterialSlotOverride* found = std::ranges::find_if(overrides, [name](const MaterialSlotOverride& slot) { return slot.name == name; });
	return found != overrides.end() ? found : nullptr;
}
```

- `slot.name == name` は `FixedString::operator==(std::string_view)`。
- `MaterialSlotOverride` は FixedString・bool・Vector・float だけなので memcpy で写せる（FixedList の static_assert を通る）。

### パート B：描く所（Renderer・ModelRenderSystem）

#### B-1 `ModelConfig` に足す（`Renderer.h`）

`overrideMaterial` の行の下に足す。

```cpp
		bool overrideMaterial = false;                             // true：material を、読み込んだマテリアルの値の代わりに使う（全部のメッシュに同じ値。テクスチャは読み込んだ物のまま）
		const MaterialSlotOverrides* slotOverrides = nullptr;      // マテリアルの名前ごとの上書き（nullptr なら無し。overrideMaterial の後に掛ける）
```

#### B-2 関数の宣言を足す（`Renderer.h`）

`ApplyOutline` の宣言の下に足し、`ResolveModelMaterial` の説明を直す。

```cpp
	// 輪郭線を MaterialValues に詰める（線の色は sRGB → リニア。読み込んだマテリアルには無いので、モデルでもいつも Inspector の値から）
	static void ApplyOutline(MaterialValues& values, const OutlineParams& outline);
	// マテリアルの名前ごとの上書き1つを MaterialValues に詰める（入れた所だけ。色は sRGB → リニア）
	static void ApplyMaterialSlotOverride(MaterialValues& values, const MaterialSlotOverride& slot);

	// モデルのマテリアルの枠1つ（= メッシュが使うマテリアルの番号）に使うマテリアルを決める
	// 「Override なら Inspector の値、でなければ読み込んだ値」の後に、名前が合う上書き（slotOverrides）があれば、その色と自己発光を差し替える
	// Model Renderer の Texture を選んでいれば、テクスチャだけ差し替える
	// 後でマテリアルの枠（.material）を作るときは、ここに「枠に .material があればそれ」を足す
	static MaterialValues ResolveModelMaterial(const ModelConfig& config, uint32_t materialIndex);
```

#### B-3 `ApplyMaterialSlotOverride` を書く（`Renderer.cpp`）

`ApplyToon` の後（`ResolveModelMaterial` の前）に足す。

```cpp
// ===== マテリアルの名前ごとの上書きを詰める（色は sRGB → リニア）=====
void Renderer::ApplyMaterialSlotOverride(MaterialValues& values, const MaterialSlotOverride& slot) {
	if (slot.overrideBaseColor) {
		values.baseColor = SrgbToLinear(slot.baseColor); // A（不透明度）はそのまま
	}
	if (slot.overrideEmissive) {
		values.emissive = SrgbToLinear(slot.emissive);
		values.emissiveIntensity = (std::max)(slot.emissiveIntensity, 0.0f); // 強さは色ではないので直さない（Windows.h の max マクロを避けて括弧で囲む）
	}
}
```

#### B-4 `ResolveModelMaterial` で呼ぶ（`Renderer.cpp`）

「どのマテリアルか」の `if 〜 else` の後、「テクスチャ」の前に足す。

```cpp
	// --- どのマテリアルか（Override なら Inspector の値、でなければ読み込んだ値）---
	if (config.overrideMaterial || imported == nullptr) {
		values = ToMaterialValues(config.material);
	} else {
		// （今のまま）
	}
	// --- マテリアルの名前ごとの上書き（Override の後に掛ける。名前が合う枠だけ、色と自己発光を差し替える）---
	if (imported != nullptr && config.slotOverrides != nullptr) {
		if (const MaterialSlotOverride* slot = FindMaterialSlotOverride(*config.slotOverrides, imported->name)) {
			ApplyMaterialSlotOverride(values, *slot);
		}
	}
	// --- テクスチャ（Inspector の上書きにテクスチャは無いので、Override でも読み込んだ物を使う）---
```

- 名前を比べるのは「メッシュ1つにつき、上書きの数（8 まで）」回。メッシュは多くても数十なので、毎フレームでも軽い。

#### B-5 Component の値を渡す（`ModelRenderSystem.cpp`）

```cpp
		config.overrideMaterial = render.overrideMaterial;
		config.slotOverrides = &render.slotOverrides; // ← 足す（DrawModel の中で読み終わるので、指したままでよい）
```

`render.slotOverrides` は B のままでは無いので、**C-1 を先に写すか、C-1 と一緒にビルドする**（B-5 だけはパート C の Component が要る）。

### パート C：Component・保存・Inspector

#### C-1 Component に持たせる（`ModelRendererComponent.h`）

```cpp
#pragma once
#include <string>  // ← 足す
#include <cstdint>
#include <type_traits>

#include "HTTEngine/Graphics/Pipeline/RenderStates.h"
#include "HTTEngine/Math/Transform.h"

class ComponentUI; // ← 足す

// 3Dモデルを描くためのデータだけを持つ（カテゴリ：Rendering3D）。処理とGPUリソースは持たない。
struct ModelRendererComponent {
	// （略）
	MaterialParams material;
	bool overrideMaterial = false;       // true：material を、読み込んだマテリアルの値の代わりに使う（全部のメッシュに同じ値）
	MaterialSlotOverrides slotOverrides; // ← 足す。マテリアルの名前ごとの上書き（名前が合うマテリアルだけ、色と自己発光を差し替える。overrideMaterial の後に掛ける）
	DissolveParams dissolve;             // 一部だけ消す（Amount 0 なら何もしない）
	// （略）
};

static_assert(std::is_trivially_copyable_v<ModelRendererComponent>);

// ===== マテリアルの名前ごとの上書き1つの見せ方（EngineComponents.cpp。保存と Inspector（ModelRendererEditor）で同じ物を使う）=====
void DescribeMaterialSlotOverride(ComponentUI& ui, MaterialSlotOverride& value);
// 一覧の要素の見出し（マテリアルの名前。折りたたんだままでも、どのマテリアルか分かるように）
std::string MakeMaterialSlotOverrideTitle(const MaterialSlotOverride& value);
```

- 関数の宣言を Component の .h に置くのは、`Systems/Camera/CameraFollow.h` の `Describe(ComponentUI&, CameraFollowComponent&)` と同じ形（ComponentUI は前方宣言だけ）。

#### C-2 保存の項目（`EngineComponents.cpp`）

`namespace {` の**前**（include の後）に、2つの関数を書く。Inspector からも呼ぶので、無名の namespace には入れない。

```cpp
//=============================================================================
// ModelRenderer のマテリアルの名前ごとの上書き（Inspector の ModelRendererEditor からも使う）
//=============================================================================
// ===== 要素1つの見せ方（"表示名###保存のキー"。保存のキーはメンバ変数の名前にそろえる）=====
void DescribeMaterialSlotOverride(ComponentUI& ui, MaterialSlotOverride& value) {
	ui.Field("Material###name", value.name, Tip("上書きするマテリアルの名前（Model Materials の一覧に出る名前）。同じ名前のマテリアルが2つあれば両方変わる"));
	ui.Field("Override Base Color###overrideBaseColor", value.overrideBaseColor, Tip("入れると、下の Base Color を読み込んだ色の代わりに使う"));
	ui.ColorField("Base Color###baseColor", value.baseColor, Tip("物の色（Model Renderer の Color とテクスチャに掛ける）。A は不透明度"));
	ui.Field("Override Emissive###overrideEmissive", value.overrideEmissive, Tip("入れると、下の Emissive・Emissive Intensity を読み込んだ自己発光の代わりに使う"));
	ui.ColorField("Emissive###emissive", value.emissive, Tip("自己発光の色（Unlit 以外。ライトが無くても光る）"));
	ui.Field("Emissive Intensity###emissiveIntensity", value.emissiveIntensity,
	         AtLeast(0.0f).Tip("自己発光の強さ（Emissive の色に掛ける）。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る"));
}

// ===== 要素の見出し =====
std::string MakeMaterialSlotOverrideTitle(const MaterialSlotOverride& value) {
	return value.name.Empty() ? std::string("(名前なし)") : value.name.ToString();
}

namespace {
```

`DescribeModelRenderer` の「マテリアル」の所、`overrideMaterial` の下に1行足す。

```cpp
	// --- マテリアル ---
	ui.Field("overrideMaterial", value.overrideMaterial);
	ui.ListField("slotOverrides", value.slotOverrides, &DescribeMaterialSlotOverride, &MakeMaterialSlotOverrideTitle); // 前のシーンには無いキーなので、読むときは空のまま
```

- ファイルには `"slotOverrides": [ { "name": "BOSS_Crystal", "overrideBaseColor": true, ... } ]` の形で書かれる。
- Prefab の置いた所ごとの上書きは、一覧を丸ごと（ListField の決まり）。

#### C-3 Inspector（`ModelRendererEditor.cpp`）

無名の namespace の `CopyImportedMaterial` の後に、足す関数を書く。

```cpp
// ===== 名前ごとの上書きに1つ足す =====
// 値は読み込んだマテリアルから始める（足した直後は見た目が変わらず、そこから色を触ればよい）。読み込んだ色はリニア、欄は sRGB なので直して写す
void AddMaterialSlotOverride(const ModelManager::ImportedMaterial& imported, MaterialSlotOverrides& overrides) {
	MaterialSlotOverride slot;
	slot.name = std::string_view(imported.name); // 63 バイトを超える名前は切れる（切れると合わなくなる）
	slot.overrideBaseColor = true;
	slot.baseColor = LinearToSrgb(imported.baseColor); // A（不透明度）はそのまま
	slot.overrideEmissive = true;
	slot.emissive = LinearToSrgb(imported.emissive);
	slot.emissiveIntensity = imported.emissiveIntensity; // 強さは色ではないので、そのまま
	overrides.PushBack(slot); // 一杯なら足さない（ボタンを押せなくしてある）
}
```

`DrawImportedMaterials` の **Copy の後**（`ImGui::PopID();` の前）に、Slot ボタンを足す。

```cpp
		ImGui::SetItemTooltip("このマテリアルの値を下の上書きの値に写して、Override を入れる");
		// --- 名前ごとの上書きに足す（もう同じ名前があるか、一杯なら押せない）---
		ImGui::SameLine();
		const bool hasSlot = FindMaterialSlotOverride(render.slotOverrides, imported.name) != nullptr;
		ImGui::BeginDisabled(hasSlot || render.slotOverrides.IsFull()); // BeginDisabled〜EndDisabled の間の物を押せなくして、薄く描く
		if (ImGui::SmallButton("Slot")) {
			AddMaterialSlotOverride(imported, render.slotOverrides);
		}
		ImGui::SetItemTooltip("このマテリアルだけの上書き（Slot Overrides）を、今の値から足す（ほかのマテリアルは変わらない）");
		ImGui::EndDisabled();
		ImGui::PopID();
```

- `SetItemTooltip` は既定で押せない物にも出る（`style.HoverFlagsForTooltipMouse` に `AllowWhenDisabled` が入っている）。

`DrawComponent` の Material のツリーの中、**Alpha Cutoff の後**（`ImGui::TreePop();` の前）に一覧を足す。

```cpp
		ImGui::SetItemTooltip("これ以下のアルファ（マテリアルの A × テクスチャの A。Color の A は入らない）のピクセルを捨てる（Override に関係なく効く）");

		// ===== マテリアルの名前ごとの上書き（Override の後に掛ける）=====
		ImGui::SeparatorText("Slot Overrides");
		ui.ListField("Slot Overrides", render.slotOverrides, &DescribeMaterialSlotOverride, &MakeMaterialSlotOverrideTitle,
		             Tip("名前が合うマテリアルだけ、色と自己発光を差し替える（Override の後に掛ける）。上の Model Materials の Slot で足せる"));
		ImGui::TreePop();
```

### パート D：Reference（[08-Rendering.md](../Reference/08-Rendering.md)）

Model Renderer の表の `material`・`overrideMaterial` の行の下に足す。

```md
| `slotOverrides` | **マテリアルの名前ごとの上書き**（8 つまで）。名前が合うマテリアルだけ、Base Color と Emissive（色・強さ）を差し替える（入れた所だけ。`overrideMaterial` の後に掛ける。テクスチャはそのまま）。Inspector の Material → Model Materials の **Slot** で、そのマテリアルの今の値から足せる。同じ名前のマテリアルが2つあれば両方変わる。Script は `if (MaterialSlotOverride* slot = FindMaterialSlotOverride(renderer->slotOverrides, "Crystal")) { slot->emissive = {...}; }` |
```

その下の「色は〜」の行も直す。

```md
色は「マテリアルの Base Color（mtl の Kd・glTF の baseColorFactor。`overrideMaterial`・`slotOverrides` で差し替えられる）× `color` × テクスチャ」。
```

## 5. ゲーム側での使い方（TD2_2 のクリスタル）

1. エディタでボスの Model Renderer を開き、Material → Model Materials の `BOSS_Crystal` の行の **Slot** を押す（Prefab ならその Prefab で）。Slot Overrides に `BOSS_Crystal` が1つ入り、Override Base Color・Override Emissive が入った状態になる。
2. 攻撃が当たったら、Script でその値を変える。光で見えている物なので、**Emissive を変えるのが本命**（Base Color も同じ色にそろえると、光の弱い所も同じ色になる）。

```cpp
// 攻撃が当たるたびに、クリスタルを次の色にする（色は sRGB）
static constexpr std::array<Vector3, 3> kCrystalColors = {{
    {0.55f, 0.05f, 1.0f}, // 紫（最初の色）
    {0.05f, 0.6f, 1.0f},  // 青
    {1.0f, 0.1f, 0.2f},   // 赤
}};
if (MaterialSlotOverride* crystal = FindMaterialSlotOverride(renderer->slotOverrides, "BOSS_Crystal")) {
	const Vector3& color = kCrystalColors[hitCount_ % kCrystalColors.size()];
	crystal->emissive = color;
	crystal->baseColor = {color.x, color.y, color.z, 1.0f};
}
```

- `renderer` は、その Entity の `ModelRendererComponent` を毎回取り出した物（フレームをまたいで持たない）。
- 見つからない（nullptr）ときは、1 の Slot を足し忘れているか、Blender でマテリアルの名前が変わっている。

## 6. 確かめ方

Sandbox（Development）で：

1. マテリアルが2つ以上あるモデル（Emissive のある物だとよい）を置いたシーンを開く。
2. Model Renderer → Material → Model Materials で、1つの行の **Slot** を押す。押した行の Slot が押せなくなり、Slot Overrides に1つ入る。**見た目は変わらない**こと。
3. Slot Overrides の Base Color・Emissive を変える。**そのマテリアルの所だけ**色が変わり、ほかのマテリアルは変わらないこと。
4. Override Base Color・Override Emissive を外すと、その値だけモデルの物に戻ること。
5. Override（全部の上書き）を入れても、名前ごとの上書きの所は名前ごとの値のままであること（後に掛けているので）。
6. Material の名前を1文字変える → 元の色に戻る（合わなくなる）。戻すとまた変わる。
7. 保存して開き直す・Play → Stop・Undo で、一覧と色が残ること。前に保存したシーン（`slotOverrides` の無い物）が今までどおり読めること。
8. Debug・Development・Release の3つでビルドが通り、警告が増えていないこと。

TD2_2 では、エンジンを上げた後に 5 の手順でボスのクリスタルの色が変わることを確かめる。

### 確かめたこと（2026-12-01。ユーザーの指示で本体の `feature/ToonShading` に直接入れた）
- Debug・Development・Release の3つでビルドが通り、エラー・警告は 0。
- テストシーン `MaterialSlotOverrideTest`（EmissiveTest.glb を3つ。左：上書き無し／中：`B_Strength8` の Emissive を緑・`A_ColorOnly` の Base Color を黄色／右：Override で全部灰色＋`B_Strength8` だけ緑）を Development で開いた。中は B だけ緑に光り A だけ黄色、右は全体が灰色で B だけ緑に光り、左は元の色のまま。ログに警告は出ていない（`slotOverrides` を読めている）。
- Inspector の Slot ボタン・一覧の操作・保存し直しは、まだ手で触って確かめていない。

## 7. 残り
- **Timeline の値のトラックからは動かせない**（ListField の中の値は SetValue で書けない決まり）。色をアニメーションさせたいときは Script で書く。要るようになったら、Timeline で一覧の中の値を指す道を考える。
- 上書きできるのは Base Color と Emissive だけ。Metallic・Roughness なども要るようになったら、`MaterialSlotOverride` に足す（`ApplyMaterialSlotOverride`・`DescribeMaterialSlotOverride`・`AddMaterialSlotOverride` の3か所）。
- マテリアルの枠ごとに `.material`（Shader ごと差し替え）を選べるようにするときは、この一覧の要素に `.material` の欄を足す形にできる（`ResolveModelMaterial` の説明にある予定）。
