#include "HTTEngine/ECS/ComponentSerializer.h"

#include <algorithm>
#include <cstdint>

#include "HTTEngine/Components/Core/FolderComponent.h"
#include "HTTEngine/Components/Core/PrefabInstanceComponent.h"
#include "HTTEngine/Components/Rendering3D/ModelRendererComponent.h"
#include "HTTEngine/Components/Core/TransformComponent.h"
#include "HTTEngine/Components/Lighting/LightComponent.h"
#include "HTTEngine/Scene/Prefab/PrefabManager.h"
#include "HTTEngine/String/ConvertString.h"

// エンジンのComponentの「保存する項目」。書き方は COMPONENT(...) の中身と同じ
// Inspectorは Editor/Inspector の手書きのEditorのまま（度で見せる・Resetボタンなど、細かく作り込んでいるため）
// ここは保存の名前を決めるだけなので、ラベルはメンバ変数の名前にそろえる
// Componentに項目を足したら、ここにも1行足す（足し忘れると、その項目は保存されず、Stopで初期値に戻る）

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
//=============================================================================
// Transform
//=============================================================================
void DescribeTransform(ComponentUI& ui, TransformComponent& value) {
	ui.Field("translation", value.translation);
	// 回転は、中はクォータニオンだが、ファイルには Inspector と同じオイラー角（度。Z → X → Y の順）で書く（人が読める・手で直せる）
	// Inspector の角度（eulerHint）は度のまま持っているので、保存と読み込みを何回くり返しても数字はずれない
	Vector3 euler = GetEulerAngles(value); // 書くときは、この値がファイルへ。読むときは、ファイルの値で上書きされる
	const Vector3 before = euler;
	ui.Field("rotation", euler);
	if (euler != before) {
		SetEulerAngles(value, euler); // 読んだときだけ変わる（書くときは Component を何も変えない）
	}
	ui.Field("scale", value.scale);
	// worldMatrix は毎フレーム計算する結果なので書かない
}

//=============================================================================
// フォルダ
//=============================================================================
// 項目は無い（"Folder": {} と書かれているだけで、フォルダだと分かる）
void DescribeFolder(ComponentUI& /*ui*/, FolderComponent& /*value*/) {}

//=============================================================================
// Prefab から置いた物の印
//=============================================================================
void DescribePrefabInstance(ComponentUI& ui, PrefabInstanceComponent& value) {
	const FixedString<256> before = value.path;
	ui.Field("path", value.path);
	// 読んだときだけ（path が変わったとき）番号を引く。書くときは何も変えない（Transform の回転と同じやり方）
	// Play の退避から戻すときもここを通るので、番号はいつも path に合う
	if (value.path != before) {
		value.prefab = value.path.Empty() ? 0 : PrefabManager::Load(ToPath(value.path.ToString()));
	}
}

//=============================================================================
// ModelRenderer
//=============================================================================
void DescribeModelRenderer(ComponentUI& ui, ModelRendererComponent& value) {
	ui.Field("enabled", value.enabled);
	// --- 使うファイル（パスで書く。番号は起動するたびに変わる）---
	ui.AssetField("model", value.modelHandle, AssetType::Model);
	ui.AssetField("texture", value.textureHandle, AssetType::Texture); // 未選択＝モデルのマテリアルのテクスチャ
	// --- 描画の設定（enumは名前で書く）---
	ui.Field("shadingType", value.shadingType);
	ui.Field("blendMode", value.blendMode);
	ui.Field("rasterizerType", value.rasterizerType);
	ui.Field("depthMode", value.depthMode);
	ui.Field("billboard", value.billboard);
	ui.Field("receivesDecals", value.receivesDecals);
	ui.Field("castsShadows", value.castsShadows);
	// --- 色（sRGB。保存の形は前と同じ [r, g, b, a]）---
	ui.ColorField("color", value.color);
	ui.Field("intensity", value.intensity);
	// --- マテリアル ---
	ui.Field("overrideMaterial", value.overrideMaterial);
	ui.ListField("slotOverrides", value.slotOverrides, &DescribeMaterialSlotOverride, &MakeMaterialSlotOverrideTitle); // 前のシーンには無いキーなので、読むときは空のまま
	ui.ColorField("ambient", value.material.ambient);
	ui.ColorField("baseColor", value.material.baseColor);
	ui.ColorField("specular", value.material.specular);
	ui.ColorField("emissive", value.material.emissive);
	ui.Field("emissiveIntensity", value.material.emissiveIntensity); // 前のシーンには無いキーなので、読むときは既定の 1 のまま
	ui.Field("shininess", value.material.shininess);
	ui.Field("metallic", value.material.metallic);
	ui.Field("roughness", value.material.roughness);
	ui.Field("alphaCutoff", value.material.alphaCutoff);
	// --- トゥーンの陰（前のシーンには無いキーなので、読むときは既定のまま）---
	ui.ColorField("toonShadeColor", value.material.toon.shadeColor);
	ui.Field("toonThreshold", value.material.toon.threshold);
	ui.Field("toonSoftness", value.material.toon.softness);
	ui.ColorField("rimColor", value.material.toon.rimColor);
	ui.Field("rimIntensity", value.material.toon.rimIntensity); // Timeline の値のトラックからは、この名前で動かす（光らせる・消す）
	ui.Field("rimWidth", value.material.toon.rimWidth);
	ui.Field("rimSoftness", value.material.toon.rimSoftness);
	ui.Field("rimLightMix", value.material.toon.rimLightMix);
	// --- 輪郭線（前のシーンには無いキーなので、読むときは既定のまま＝線なし）---
	ui.Field("outlineWidth", value.material.outline.width); // Timeline の値のトラックからは、この名前で動かす
	ui.ColorField("outlineColor", value.material.outline.color);
	ui.Field("outlineBaseColorMix", value.material.outline.baseColorMix);
	ui.Field("outlineKeepScreenWidth", value.material.outline.keepScreenWidth);
	// --- ディゾルブ（前のシーンには無いキーなので、読むときは既定のまま＝消えない）---
	ui.Field("dissolve", value.dissolve.amount); // Timeline の値のトラックからは、この名前で動かす
	ui.Field("dissolveEdgeWidth", value.dissolve.edgeWidth);
	ui.ColorField("dissolveEdgeColor", value.dissolve.edgeColor);
	ui.Field("dissolveEdgeIntensity", value.dissolve.edgeIntensity);
	ui.Field("dissolveScale", value.dissolve.scale);
	ui.AssetField("dissolveNoise", value.dissolve.noiseTextureHandle, AssetType::NoiseTexture); // 未選択＝既定の画像
	// --- UV ---
	ui.Field("uvTranslation", value.uvTransform.translation);
	ui.Field("uvRotation", value.uvTransform.rotation);
	ui.Field("uvScale", value.uvTransform.scale);
}

//=============================================================================
// ライト
//=============================================================================
// ギズモの表示（3種類で共通）
void DescribeGizmo(ComponentUI& ui, LightGizmoFlags& gizmo) {
	ui.Field("showIcon", gizmo.showIcon);
	ui.Field("showRange", gizmo.showRange);
}

void DescribeDirectionalLight(ComponentUI& ui, DirectionalLightComponent& value) {
	ui.ColorField("color", value.color);
	ui.Field("intensity", value.intensity);
	// --- 影 ---
	ui.Field("castsShadows", value.shadow.castsShadows);
	ui.Field("shadowMapSize", value.shadow.mapSize);
	ui.Field("shadowDistance", value.shadow.distance);
	ui.Field("shadowStrength", value.shadow.strength);
	ui.Field("shadowBias", value.shadow.bias);
	DescribeGizmo(ui, value.gizmo);
}

void DescribePointLight(ComponentUI& ui, PointLightComponent& value) {
	ui.ColorField("color", value.color);
	ui.Field("intensity", value.intensity);
	ui.Field("radius", value.radius);
	ui.Field("decay", value.decay);
	DescribeGizmo(ui, value.gizmo);
}

void DescribeSpotLight(ComponentUI& ui, SpotLightComponent& value) {
	ui.ColorField("color", value.color);
	ui.Field("intensity", value.intensity);
	ui.Field("range", value.range);
	ui.Field("decay", value.decay);
	ui.Field("outerAngle", value.outerAngle); // 度
	ui.Field("innerAngle", value.innerAngle); // 度
	DescribeGizmo(ui, value.gizmo);
}
} // namespace

//=============================================================================
// エンジンのComponentを登録する（Engine::Initialize から1回。Releaseでも呼ぶ）
// 名前はInspectorの見出しと同じにしておく（ファイルを開いたときに、どのComponentか分かるように）
//=============================================================================
void ComponentSerializer::RegisterEngineComponents() {
	Register<TransformComponent>("Transform", &DescribeTransform);
	Register<FolderComponent>("Folder", &DescribeFolder);
	Register<PrefabInstanceComponent>("Prefab Instance", &DescribePrefabInstance);
	Register<ModelRendererComponent>("Model Renderer", &DescribeModelRenderer);
	Register<DirectionalLightComponent>("Directional Light", &DescribeDirectionalLight);
	Register<PointLightComponent>("Point Light", &DescribePointLight);
	Register<SpotLightComponent>("Spot Light", &DescribeSpotLight);
}