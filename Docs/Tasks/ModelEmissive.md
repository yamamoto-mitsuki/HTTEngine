参照：[ModelMaterialImporter.cpp](../../project/HTTEngine/Graphics/Model/ModelMaterialImporter.cpp)・[ModelManager.h](../../project/HTTEngine/Graphics/Model/ModelManager.h)・[ModelManager.cpp](../../project/HTTEngine/Graphics/Model/ModelManager.cpp)・[ShaderConstants.h](../../project/HTTEngine/Graphics/Pipeline/ShaderConstants.h)・[ModelSurface.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/ModelSurface.hlsli.shader)・[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)・[ModelRendererEditor.cpp](../../project/HTTEngine/Editor/Inspector/ModelRendererEditor.cpp)・[8章 描画](../Reference/08-Rendering.md)・[glTF 2.0 の material（emissiveFactor・emissiveTexture）](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#reference-material)・[KHR_materials_emissive_strength](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_materials_emissive_strength/README.md)・assimp 6.0.4 の `material.h`（`AI_MATKEY_EMISSIVE_INTENSITY`・`aiTextureType_EMISSIVE`）・前の作業 [GlbEmbeddedTexture.md](GlbEmbeddedTexture.md)

# モデルの自己発光（Emissive）を、強さとテクスチャまで読む

ブランチ：`feature/ModelEmissive`（`develop` 2deeaae から）。答え合わせの写しは scratchpad の worktree（ブランチ `answer-model-emissive`）。

## 1. 頼まれたこと
- `.glb` の Emissive を読めるようにする。

## 2. 今の形と、足りない物
glTF の自己発光は「色 × 強さ × テクスチャ」の3つでできている。今のエンジンが読んでいるのは色だけ。

| glTF の中身 | assimp のキー | 今 |
|---|---|---|
| `emissiveFactor`（色。0〜1） | `AI_MATKEY_COLOR_EMISSIVE` | 読んでいる（`ParseMaterial`）→ `ImportedMaterial::emissive` → PS で `+ gMaterial.emissive` |
| `KHR_materials_emissive_strength`（強さ） | `AI_MATKEY_EMISSIVE_INTENSITY` | **読んでいない** |
| `emissiveTexture`（どこが光るかの絵） | `aiTextureType_EMISSIVE` | **読んでいない** |

- `emissiveFactor` は決まりで 0〜1 まで。Blender で Emission Strength を 1 より大きくすると、色は 0〜1 のまま、強さが拡張（`KHR_materials_emissive_strength`）の方に書かれる。だから今は「Blender では光っているのに、エンジンでは暗い・ブルームが出ない」になる。
- Blender でテクスチャを Emission につなぐと `emissiveTexture` になり、`emissiveFactor` は白（1, 1, 1）になる。今はテクスチャを読まないので、全面が白く光る。
- OBJ の `map_Ke`・FBX の自己発光のテクスチャも、assimp では同じ `aiTextureType_EMISSIVE` に入る。なので、ここを読めば OBJ・FBX も一緒に読める。

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| 強さの持ち方 | 色（`emissive`）とは別に `emissiveIntensity`（既定 1）で持つ。読み込みで色に掛けない | Inspector の色の欄（`ColorEdit3`）は 0〜1 で、sRGB ⇄ リニアの直しも 0〜1 の前提。掛けてしまうと、Copy で上書きに写したときに 1 を超えた分が消える。Model Renderer の Color と Intensity が分かれているのと同じ形 |
| テクスチャの番号 | `ImportedMaterial` に `emissiveTexturePath`・`emissiveTextureHandle` を足す。番号に直すのは `ModelManager::Load` | baseColor のテクスチャと同じ流れ（Importer は GPU に触らない。埋め込みの画像も同じ表で引く） |
| `Load` の同じ処理 | 「パス → 番号」をラムダ（`loadTexture`）にまとめ、baseColor と emissive の両方に使う | 同じ5行をコピーしない |
| GPU に送る形 | `Material3dData` の `padA`・`padB` を `emissiveTextureIndex`・`emissiveIntensity` にする | 空いていた 8 バイトにちょうど入るので、160 バイトのまま（static_assert も変わらない） |
| テクスチャが無いとき | 白のテクスチャの番号（`ResolveTextureIndex` と同じ） | シェーダーで「あるか」を分けずに、いつも掛けられる。白 × 色 × 強さ ＝ 今までと同じ見た目 |
| シェーダーの置き場所 | `ModelSurface` に `emissive` を足し、`GetModelSurface` で「色 × 強さ × テクスチャ」を作る。5つの PS は `surface.emissive` を足すだけ | 計算を1か所にまとめる（PS ごとに同じ3行を書かない）。深度だけのパス（ModelDepth.PS）は emissive を使わないので、コンパイラが読み込みごと消す |
| UV | 物の色のテクスチャと同じ UV（`uvTransform` を掛けた物） | glTF の emissiveTexture も、ふつうは同じ UV（TEXCOORD_0）。2つ目の UV はエンジンが持っていない |
| tint（Color × Intensity）| 自己発光には掛けない | 今までと同じ。Model Renderer の Intensity を上げると、物の色だけが明るくなる |
| Model Renderer の Texture の欄 | 物の色のテクスチャだけを差し替える。自己発光のテクスチャはモデルの物のまま | 欄の説明どおり（物の色の差し替え） |
| Override（上書き） | `MaterialParams` に `emissiveIntensity` を足して、Inspector に「Emissive Intensity」を出す。Copy で強さも写す | 上書きでも強さを変えられるように。テクスチャは、ほかと同じく読み込んだ物のまま |
| Primitive | `MaterialParams` を使っているので、Primitive Renderer・Elastic Surface・Polygon Renderer にも「Emissive Intensity」が出る | 同じ形の値なので、そろえる。前から Primitive の Emissive は 1 までしか光らなかった |
| 前に保存したシーン | `emissiveIntensity` のキーが無いときは既定の 1 のまま（`ComponentSerializer` は無いキーを飛ばす） | 前の見た目のまま読める |

## 4. 写経
どのパートから写してもよい。ただし、C++ とシェーダーの両方がそろうまでは、正しく描かれない（`Material3dData` と `ModelMaterial` の並びを同時に変えるため）。

### パート A：読み込み（ImportedMaterial・ParseMaterial）

**[ModelManager.h](../../project/HTTEngine/Graphics/Model/ModelManager.h)** の `ImportedMaterial`。`emissive` の行を直して、その下に1行足す。
```cpp
		Vector3 emissive = {0.0f, 0.0f, 0.0f};        // Ke: 自己発光色（OBJ の Ke・glTF の emissiveFactor。0〜1）
		float emissiveIntensity = 1.0f;               // 自己発光の強さ（glTF の KHR_materials_emissive_strength。emissive に掛ける。1 より大きいと HDR の明るさ）
```
同じ struct の終わりの方。`bumpTexFilePath` の下と、`baseColorTextureHandle` の下に1行ずつ足す。
```cpp
		std::string bumpTexFilePath;                  // map_bump/bump: バンプマップ
		std::string emissiveTexturePath;              // 自己発光のテクスチャ（OBJ の map_Ke・glTF の emissiveTexture）。emissive × emissiveIntensity に掛ける
		uint32_t baseColorTextureHandle = 0;          // baseColorTexturePath を TextureManager で読んだ番号（0 はテクスチャ無し。埋め込みの画像が読めなかったときも 0）
		uint32_t emissiveTextureHandle = 0;           // emissiveTexturePath を TextureManager で読んだ番号（0 はテクスチャ無し＝白）
	};
```

**[ModelMaterialImporter.cpp](../../project/HTTEngine/Graphics/Model/ModelMaterialImporter.cpp)** の `ParseMaterial`。`AI_MATKEY_COLOR_EMISSIVE` の if の下に足す。
```cpp
	if (material->Get(AI_MATKEY_COLOR_EMISSIVE, color) == AI_SUCCESS) {
		mtl.emissive = {color.r, color.g, color.b};
	}
	// 自己発光の強さ（glTF の KHR_materials_emissive_strength。無いファイルでは 1 のまま）
	// glTF の emissiveFactor は 0〜1 までなので、Blender で Emission Strength を 1 より大きくすると、強さはこちらに入る
	material->Get(AI_MATKEY_EMISSIVE_INTENSITY, mtl.emissiveIntensity);
```
同じ関数の最後。bump の if の下、`return mtl;` の前に足す。
```cpp
	// 自己発光（OBJ の map_Ke・glTF の emissiveTexture。どちらも EMISSIVE に入る）
	if (material->GetTexture(aiTextureType_EMISSIVE, 0, &texPath) == AI_SUCCESS) {
		mtl.emissiveTexturePath = texturePaths.Resolve(texPath);
	}
	return mtl;
```
- `Get` は、キーが無いと値を書き換えずに失敗を返す。なので、初めに入れた 1 が残る（`AI_MATKEY_SHININESS` などと同じ書き方）。
- `texturePaths.Resolve` は、外のファイル・埋め込みの画像（`*0`）のどちらも、エンジンのパスにそろえる（前の作業の物をそのまま使う）。

### パート B：テクスチャの番号（ModelManager.cpp）

**`OnAssetMoved`**：bump の行の下に1行足す（ファイルの名前を変えたときに、パスを付け替える）。
```cpp
			moved.Apply(material.bumpTexFilePath);
			moved.Apply(material.emissiveTexturePath);
```

**`Load`**：「マテリアルのテクスチャ」の for を、丸ごと差し替える。
```cpp
	// マテリアルのテクスチャのパス → 番号（空なら 0＝テクスチャ無し。埋め込みの画像はその番号、外のファイルは TextureManager で読む。パスは UTF-8 の文字で持っているので ToPath を通す）
	const auto loadTexture = [&embeddedHandles](const std::string& path) -> uint32_t {
		if (path.empty()) {
			return 0;
		}
		if (const auto embedded = embeddedHandles.find(path); embedded != embeddedHandles.end()) {
			return embedded->second;
		}
		return TextureManager::Load(ToPath(path));
	};
	for (ImportedMaterial& mat : modelAsset.materials) {
		mat.baseColorTextureHandle = loadTexture(mat.baseColorTexturePath);
		mat.emissiveTextureHandle = loadTexture(mat.emissiveTexturePath);
	}
```
- 中身は前の for と同じ（`continue` が `return 0` になっただけ）。テクスチャの種類が増えても、1行足すだけになる。
- 自己発光のテクスチャも、glTF の決まりでは sRGB。`TextureManager` は sRGB として読むので、物の色と同じ読み方でよい（読んだ色はリニアになって PS に届く）。

### パート C：GPU に送る形（ShaderConstants.h・ModelSurface.hlsli）

**[ShaderConstants.h](../../project/HTTEngine/Graphics/Pipeline/ShaderConstants.h)** の `Material3dData`。最後の2行（`padA`・`padB`）を差し替える。
```cpp
	float roughness = 0.5f;                       // 表面の粗さ（0=鏡面, 1=完全拡散）
	uint32_t emissiveTextureIndex = 0;            // 自己発光のテクスチャ（gTextures の番号。無いときは白の番号を入れる）
	float emissiveIntensity = 1.0f;               // 自己発光の強さ（emissive × これ × 自己発光のテクスチャ）
};
```
並び（バイトの位置）：`emissive` 128〜140・`textureIndex` 140〜144・`metallic` 144・`roughness` 148・**`emissiveTextureIndex` 152・`emissiveIntensity` 156** → 160。16 バイトの区切りをまたがないので、HLSL と同じ並びになる。

**[ModelSurface.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/ModelSurface.hlsli.shader)**：4か所。

① 上のコメント（物の色の行の下に1行足す）
```hlsl
// 物の色 = tint（物ごとの色）× baseColor（マテリアルの色）× テクスチャ（glTF の baseColorFactor × baseColorTexture と同じ形）
// 自己発光 = emissive × emissiveIntensity × 自己発光のテクスチャ（glTF の emissiveFactor × emissive_strength × emissiveTexture と同じ形）
```
② `ModelMaterial` の最後（`float2 pad;` を差し替える）
```hlsl
    float roughness;         // 表面の粗さ（PBR）
    uint emissiveTextureIndex; // 自己発光のテクスチャ（gTextures の番号。無いときは白）
    float emissiveIntensity;   // 自己発光の強さ（emissive に掛ける。1 より大きいと HDR の明るさ）
};
```
③ `ModelSurface` に1つ足す
```hlsl
struct ModelSurface
{
    float32_t3 baseColor; // tint × マテリアルの色 × テクスチャ（リニア）。光を当てる前の色
    float alpha;          // tint の A × マテリアルの A × テクスチャの A
    float32_t3 emissive;  // 自己発光（emissive × 強さ × 自己発光のテクスチャ。リニア）。光の計算の後に足す（ライトが無くても光る）
};
```
④ `GetModelSurface` の最後（`return surface;` の前に足す）
```hlsl
    surface.alpha = gMaterial.tint.a * materialAlpha;
    // 自己発光のテクスチャは物の色と同じ UV で読む（glTF の emissiveTexture も、ふつうは同じ UV）。tint は掛けない（今までと同じ）
    float32_t3 emissiveTex = gTextures[gMaterial.emissiveTextureIndex].Sample(gSampler, uv).rgb;
    surface.emissive = gMaterial.emissive * gMaterial.emissiveIntensity * emissiveTex;
    return surface;
```

### パート D：5つの PS（`gMaterial.emissive` → `surface.emissive`）
どれも1行だけ。`Shader/Data/Model/` の下。

| ファイル | 直した後の行 |
|---|---|
| `Lambert.PS.shader` | `finalColor.rgb = surface.baseColor * diffuseLighting + surface.emissive;` |
| `HalfLambert.PS.shader` | `output.color.rgb = surface.baseColor * diffuseLighting + surface.emissive;` |
| `Phong.PS.shader` | `output.color.rgb = (diffuseLighting + specularLighting) + surface.emissive; // 拡散反射 + 鏡面反射 + 自己発光` |
| `BlinnPhong.PS.shader` | `output.color.rgb = diffuseLighting + specularLighting + surface.emissive; // 拡散反射 + 鏡面反射 + 自己発光` |
| `PBR.PS.shader` | `output.color = float32_t4(Lo + ambient + surface.emissive, surface.alpha);` |

- Phong はコメントに「自己発光」が抜けていたので、ついでに足した。
- Unlit は今までどおり自己発光を足さない（「光を使わず色そのまま」なので）。ModelDepth.PS（深度だけ）も触らない。
- `gMaterial.emissive` を直接読む所が残っていないかは、`Shader/Data` を `gMaterial.emissive` で grep して、`ModelSurface.hlsli.shader` の1か所だけになっていれば OK。

### パート E：Renderer（MaterialParams・MaterialValues）

**[RenderStates.h](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)** の `MaterialParams`。`emissive` の下に1行足す。
```cpp
	Vector3 emissive = {0.0f, 0.0f, 0.0f};        // Ke: 自己発光色
	float emissiveIntensity = 1.0f;               // 自己発光の強さ（emissive に掛ける。1 より大きいと HDR の明るさになり、ブルームで光る）
```

**[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)** の `MaterialValues`。2行足す。
```cpp
		Vector3 emissive = {0.0f, 0.0f, 0.0f};        // Ke: 自己発光色
		float emissiveIntensity = 1.0f;               // 自己発光の強さ（emissive に掛ける）
		float shininess = 1.0f;                       // Ns: 鏡面反射指数
		float metallic = 0.0f;                        // 0=非金属 1=金属
		float roughness = 0.5f;                       // 表面の粗さ
		uint32_t baseColorTexture = 0;                // 物の色のテクスチャ（TextureManager の番号。0 は白）
		uint32_t emissiveTexture = 0;                 // 自己発光のテクスチャ（TextureManager の番号。0 は白）
	};
```

**[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)**：3つの関数。

`ToMaterialValues`：emissive の行の下に足す。
```cpp
	values.emissive = SrgbToLinear(params.emissive);   // Ke: Emissive  自己発光（光源がなくても発光する色）
	values.emissiveIntensity = params.emissiveIntensity; // 自己発光の強さ（色ではないので、直さない）
```

`ResolveModelMaterial`：else の中と、テクスチャの if の中に1行ずつ足し、その下のコメントを直す。
```cpp
	} else {
		values.baseColor = imported->baseColor; // 読み込みでリニアにそろえてある
		values.ambient = imported->ambient;
		values.specular = imported->specular;
		values.emissive = imported->emissive;
		values.emissiveIntensity = imported->emissiveIntensity;
		values.shininess = imported->shininess;
		values.metallic = imported->metallic;
		values.roughness = imported->roughness;
	}
	// --- テクスチャ（Inspector の上書きにテクスチャは無いので、Override でも読み込んだ物を使う）---
	if (imported != nullptr) {
		values.baseColorTexture = imported->baseColorTextureHandle;
		values.emissiveTexture = imported->emissiveTextureHandle;
	}
	// Model Renderer の Texture を選んでいれば、全部の枠の物の色のテクスチャを差し替える（マテリアルの色はそのまま掛かる。自己発光のテクスチャはそのまま）
```

`MakeMaterial3dData`：`return material;` の前に2行足す。
```cpp
	material.roughness = values.roughness;
	material.emissiveTextureIndex = ResolveTextureIndex(values.emissiveTexture); // 無いときは白（emissive × 強さがそのまま出る）
	material.emissiveIntensity = values.emissiveIntensity;
	return material;
```
- `ResolveTextureIndex` は「0 なら白のテクスチャの番号」にする、ファイルの上の方にある関数（物の色と同じ物）。
- Primitive（`PushMesh`）も `ToMaterialValues` → `MakeMaterial3dData` を通るので、Primitive の側は直さなくても強さが効く（テクスチャは 0 のまま＝白）。

### パート F：Inspector と保存

**[ModelRendererEditor.cpp](../../project/HTTEngine/Editor/Inspector/ModelRendererEditor.cpp)**：3か所。

① `CopyImportedMaterial`：emissive の下に足す。
```cpp
	params.emissive = LinearToSrgb(imported.emissive);
	params.emissiveIntensity = imported.emissiveIntensity; // 強さは色ではないので、そのまま
```
② `DrawImportedMaterials` の「番号・名前・テクスチャの有無」を差し替える（自己発光のテクスチャがあれば `(Emissive)` と出し、マウスを乗せると2つのパスを出す）。
```cpp
		// --- 番号・名前・テクスチャの有無（マウスを乗せると、テクスチャのパスが出る）---
		const bool hasBaseColorTexture = !imported.baseColorTexturePath.empty();
		const bool hasEmissiveTexture = !imported.emissiveTexturePath.empty();
		const std::string label = std::format("{}  {}{}{}", index, imported.name, hasBaseColorTexture ? "  (Texture)" : "", hasEmissiveTexture ? "  (Emissive)" : "");
		ImGui::TextUnformatted(label.c_str());
		if (hasBaseColorTexture || hasEmissiveTexture) {
			const std::string paths = std::format("{}{}{}", imported.baseColorTexturePath, (hasBaseColorTexture && hasEmissiveTexture) ? "\n" : "", imported.emissiveTexturePath);
			ImGui::SetItemTooltip("%s", paths.c_str());
		}
```
③ 上書きの値の Emissive の下（Tooltip を直して、欄を1つ足す）。
```cpp
		isEdited |= ImGui::ColorEdit3("Emissive", &render.material.emissive.x);
		ImGui::SetItemTooltip("自己発光の色（Unlit 以外。ライトが無くても光る）。モデルに自己発光のテクスチャがあれば、それに掛ける");
		isEdited |= ImGui::DragFloat("Emissive Intensity", &render.material.emissiveIntensity, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("自己発光の強さ（Emissive の色に掛ける）。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る");
```
- 範囲・刻みは、すぐ上の Model Renderer の Intensity と同じ（0〜100・0.01）。

**[EngineComponents.cpp](../../project/HTTEngine/Components/EngineComponents.cpp)** の `DescribeModelRenderer`（シーンへの保存）。emissive の下に足す。
```cpp
	ui.ColorField("emissive", value.material.emissive);
	ui.Field("emissiveIntensity", value.material.emissiveIntensity); // 前のシーンには無いキーなので、読むときは既定の 1 のまま
```

**[PrimitiveRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)** の `DescribeMaterial`（Primitive の Inspector と保存の両方）。Emissive の下に足す。
```cpp
	ui.ColorField(label("Emissive", "emissive").c_str(), material.params.emissive); // 自己発光（Unlit 以外。ライトが無くても光る）
	ui.Field(label("Emissive Intensity", "emissiveIntensity").c_str(), material.params.emissiveIntensity, AtLeast(0.0f).Tip("自己発光の強さ（Emissive の色に掛ける）。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る"));
```

### パート G：Reference（[08-Rendering.md](../Reference/08-Rendering.md)）
- 「マテリアルのどの値をどのシェーダーが使うか」の表の下（「色は〜」の行の下）に足す：
  > 自己発光は「Emissive（mtl の Ke・glTF の emissiveFactor）× Emissive Intensity（glTF の KHR_materials_emissive_strength）× 自己発光のテクスチャ（mtl の map_Ke・glTF の emissiveTexture）」。光の計算の後に足すので、ライトが無くても光る。Emissive Intensity を 1 より大きくすると HDR の明るさになり、ブルームで光る（Blender の Emission Strength がそのまま入る）。`color`・`intensity` は掛からない。
- Primitive の表の `Material → Specular〜Emissive` を `Material → Specular〜Emissive Intensity` にする。

## 5. 確かめ方
1. Debug・Development・Release でビルドが通る（新しい警告なし）。
2. Blender で板を1枚作り、マテリアルを3つ作って、`project/Sandbox/Resources/Model/Emissive/` に `.glb` で書き出す。
   - A：Emission の色を赤、Strength 1（色だけ。前から光っていた形）
   - B：Emission の色を青、Strength 8（強さ。前は青 1 までしか光らなかった）
   - C：Emission に模様の画像（市松など）をつなぐ、Strength 4（テクスチャ。前は全面が白く光った）
3. Sandbox で新しいシーン（`EmissiveTest`）に置く。平行光源を弱く（または Enabled を外して）、Bloom の Threshold を 1 にする。
   - A は赤く見えるが、ブルームはほとんど出ない。
   - B は青くにじむ（ブルーム）。
   - C は模様の白い所だけが光る。
4. Model Renderer の Material → Model Materials で、C の行に `(Emissive)` が出て、マウスを乗せると画像のパスが出る。Copy すると Emissive Intensity に 4 が写る。
5. Primitive Renderer の球で Emissive を白・Emissive Intensity を 5 にすると、ブルームで光る。シーンを保存して開き直しても 5 のまま。前に保存したシーン（SampleScene など）は、開いても見た目が変わらない。

### 確かめたこと（2026-11-24。ユーザーの指示で本体の `feature/modelEmissive` に直接入れた）
- Debug・Release のビルドが通る（新しい警告なし）。Release の Sandbox も起動して止まらない。
- テスト用の glb：`project/Sandbox/Resources/Model/Emissive/EmissiveTest.glb`（Blender 5.2 を `--background` で動かして作った。箱3つ）。中の JSON は、A が `emissiveFactor` だけ、B が `KHR_materials_emissive_strength` 8、C が `emissiveTexture`（市松の画像を埋め込み）＋強さ 4。
- テストシーン：`project/Sandbox/Resources/scenes/EmissiveTest.scene.json`（背景は暗い1色・平行光源 0.2・Shading は BlinnPhong。上に Primitive の球：Emissive 白・Emissive Intensity 5）。Debug の Scene ビューで見た：
  - A（色だけ）：赤いまま、ブルームはほとんど無い（前と同じ）。
  - B（強さ 8）：白に近いほど明るくなり、青くにじむ（前は青 1 までしか光らなかった）。
  - C（テクスチャ）：市松の白い所だけが光り、黒い所は光らない（前は全面が白く光った）。
  - Primitive の球（Emissive Intensity 5）：白く光ってにじむ。シーンのファイルの `emissiveIntensity` を読めている。
- Development のビルド、Inspector の `(Emissive)` の表示・Copy は、まだ見ていない。

## 6. 残り
- 自己発光のテクスチャの UV は物の色と同じ物を使う。glTF で emissiveTexture だけ別の UV（TEXCOORD_1）や `KHR_texture_transform` を使っているファイルは、ずれる（エンジンは2つ目の UV を持っていない）。
- Unlit は自己発光を足さない（今までどおり）。
- 自己発光は光源にはならない（周りを照らさない）。照らしたいときは、Point Light を一緒に置く。
