#include "PrimitiveRenderSystem.h"

#include <array>
#include <cctype>
#include <memory>
#include <string>

#include "HTTEngine/Components/Core/TransformComponent.h"
#include "HTTEngine/ECS/ComponentSerializer.h"
#include "HTTEngine/ECS/ComponentUI.h"
#include "HTTEngine/ECS/EntityManager.h"
#include "HTTEngine/ECS/GameComponent.h"
#include "HTTEngine/Editor/Inspector/ComponentEditor.h"
#include "HTTEngine/Editor/Viewport/SceneVisibility.h"
#include "HTTEngine/Graphics/Renderer/Renderer.h"

namespace {
constexpr float kUnitHalfSize = 0.5f; // Scale が 1 のときの、球の半径・箱の1辺の半分・円柱の半径と高さの半分・カプセルの半径と高さの1/4（直径・1辺・高さが1、カプセルは高さ2になるように）
constexpr float kMinUVScale = 0.01f;  // テクスチャ1枚の大きさの下限（0 にすると UV が無限大になるので）

// ===== 球・円柱・カプセルで共通：ワールド行列を 大きさ・回転・位置 に分けて、半径1の形を半分の大きさにし、見た目を入れる =====
template<class TConfig> void FillUnitShapeConfig(TConfig& config, const TransformComponent& transform, const PrimitiveRendererComponent& component, Camera* camera, IBLEnvironment* environment, bool isSceneHidden) {
	config.transform = DecomposeAffineMatrix(transform.worldMatrix);
	config.transform.scale = config.transform.scale * kUnitHalfSize;
	PrimitiveRenderSystem::ApplyMaterial(config, component.material, environment);
	config.camera = camera;
	config.isSceneHidden = isSceneHidden;
}

// ===== 球 =====
void DrawSphere(const TransformComponent& transform, const PrimitiveRendererComponent& component, Camera* camera, IBLEnvironment* environment, bool isSceneHidden) {
	Renderer::SphereConfig config;
	FillUnitShapeConfig(config, transform, component, camera, environment, isSceneHidden);
	Renderer::DrawSphere(config);
}

// ===== 円柱・筒（hasCaps が false なら筒）=====
void DrawCylinder(const TransformComponent& transform, const PrimitiveRendererComponent& component, bool hasCaps, Camera* camera, IBLEnvironment* environment, bool isSceneHidden) {
	Renderer::CylinderConfig config;
	config.hasCaps = hasCaps;
	FillUnitShapeConfig(config, transform, component, camera, environment, isSceneHidden);
	Renderer::DrawCylinder(config);
}

// ===== カプセル（半径 1・高さ 4 の形を半分にして、Scale 1 で直径 1・高さ 2）=====
void DrawCapsule(const TransformComponent& transform, const PrimitiveRendererComponent& component, Camera* camera, IBLEnvironment* environment, bool isSceneHidden) {
	Renderer::CapsuleConfig config;
	FillUnitShapeConfig(config, transform, component, camera, environment, isSceneHidden);
	Renderer::DrawCapsule(config);
}

// ===== 箱：ワールド行列の1〜3行目が、それぞれ X・Y・Z 軸の向き × 大きさ。向きを軸に、長さの半分を大きさ（中心から面まで）にする =====
void DrawBox(const TransformComponent& transform, const PrimitiveRendererComponent& component, Camera* camera, IBLEnvironment* environment, bool isSceneHidden) {
	const Matrix4x4& m = transform.worldMatrix;
	Renderer::OBBConfig config;
	config.obb.center = GetWorldPosition(transform);
	std::array<float, 3> halfSizes = {}; // X・Y・Z の、中心から面までの長さ
	for (int axis = 0; axis < 3; ++axis) {
		const Vector3 row = {m.m[axis][0], m.m[axis][1], m.m[axis][2]};
		const float length = Length(row);
		if (length <= 0.0f) {
			return; // 大きさが0（向きが決まらない・見えない）
		}
		config.obb.axes[axis] = row / length;
		halfSizes[axis] = length * kUnitHalfSize;
	}
	config.obb.size = {halfSizes[0], halfSizes[1], halfSizes[2]};
	PrimitiveRenderSystem::ApplyMaterial(config, component.material, environment);
	config.camera = camera;
	config.isSceneHidden = isSceneHidden;
	Renderer::DrawOBB(config);
}

// ===== 保存の名前の付いたラベル（"Color" と "color" → "Color###color"。keyPrefix が "post" なら "Color###postColor"）=====
// ### の後ろが保存の名前（ComponentSerializer の KeyOf）。頭に言葉を付けるときは、つなぎ目を大文字にする（キャメルケース）
std::string MakeLabel(std::string_view display, std::string_view keyPrefix, std::string_view key) {
	std::string label = std::string(display) + "###";
	if (keyPrefix.empty()) {
		label += key;
		return label;
	}
	label += keyPrefix;
	label += static_cast<char>(std::toupper(static_cast<unsigned char>(key.front()))); // 頭の1文字だけ大文字に
	label += key.substr(1);
	return label;
}

//=============================================================================
// Inspector と 保存
//=============================================================================
void DescribePrimitiveRenderer(ComponentUI& ui, PrimitiveRendererComponent& value) {
	ui.Field("Enabled###enabled", value.enabled, Tip("外すと描かない"));
	ui.Field("Shape###shape", value.shape, Tip("形（大きさは Transform の Scale）"));
	ui.Separator("Material");
	PrimitiveRenderSystem::DescribeMaterial(ui, value.material, ""); // 色は前と同じ "color" で保存される
}
} // namespace

//=============================================================================
// 初期化
//=============================================================================
void PrimitiveRenderSystem::Initialize() {
	// Primitive Renderer の置き場所・保存・Inspector を登録する（見せ方は DescribePrimitiveRenderer 1つ）
	EntityManager::RegisterComponent<PrimitiveRendererComponent>();
	ComponentSerializer::Register<PrimitiveRendererComponent>("Primitive Renderer", &DescribePrimitiveRenderer);
	ComponentEditorRegistry::Register(std::make_unique<DescribedComponentEditor<PrimitiveRendererComponent>>("Primitive Renderer", "Rendering3D", &DescribePrimitiveRenderer, "モデルのファイルを使わずに、球・箱・円柱・筒・カプセルを描く（仮の見た目・簡単な足場・広がる輪など）。大きさは Transform の Scale。同じ形・同じ見た目の物は1回の描画にまとまる"));
}

//=============================================================================
// 描画
//=============================================================================
void PrimitiveRenderSystem::Draw(Camera* camera, IBLEnvironment* environment) {
	EntityManager::ForEach<PrimitiveRendererComponent>([camera, environment](Handle<Entity> entity, const PrimitiveRendererComponent& component) {
		if (!component.enabled || !EntityManager::IsActiveInHierarchy(entity)) {
			return;
		}
		const TransformComponent* transform = EntityManager::Get<TransformComponent>(entity);
		if (transform == nullptr) {
			return;
		}
		const bool isSceneHidden = SceneVisibility::IsHidden(entity); // Hierarchy の目で隠した物は、Scene ビューだけ描かない
		switch (component.shape) {
		case PrimitiveShape::Sphere:
			DrawSphere(*transform, component, camera, environment, isSceneHidden);
			break;
		case PrimitiveShape::Box:
			DrawBox(*transform, component, camera, environment, isSceneHidden);
			break;
		case PrimitiveShape::Cylinder:
			DrawCylinder(*transform, component, true, camera, environment, isSceneHidden);
			break;
		case PrimitiveShape::Tube:
			DrawCylinder(*transform, component, false, camera, environment, isSceneHidden);
			break;
		case PrimitiveShape::Capsule:
			DrawCapsule(*transform, component, camera, environment, isSceneHidden);
			break;
		}
	});
}

//=============================================================================
// 見た目（PrimitiveMaterial）の見せ方
//=============================================================================
void PrimitiveRenderSystem::DescribeMaterial(ComponentUI& ui, PrimitiveMaterial& material, std::string_view keyPrefix) {
	// ラベルの文字はこの行の終わりまで生きていればよい（ui は受け取ったその場でしか使わない）ので、作った std::string の c_str() を渡す
	const auto label = [keyPrefix](std::string_view display, std::string_view key) { return MakeLabel(display, keyPrefix, key); };

	// ===== 色とテクスチャ =====
	ui.ColorField(label("Color", "color").c_str(), material.color);
	ui.Field(label("Intensity", "intensity").c_str(), material.intensity, AtLeast(0.0f).Tip("明るさの倍率（色はそのまま）。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る。Unlit・Additive だと色のまま光る"));
	ui.Field(label("Surface", "surface").c_str(), material.surface, Tip("透け方"));
	ui.AssetField(label("Texture", "texture").c_str(), material.textureHandle, AssetType::Texture, Tip("resources の下の画像。色と掛け合わせる（(none) なら色だけ）"));
	ui.Field(label("UV Scale", "uvScale").c_str(), material.uvScale, AtLeast(kMinUVScale).Tip("テクスチャ1枚の大きさ。Elastic Surface・Polygon Renderer は m、Primitive Renderer は1面を1として（0.5 なら1面に2回くり返す）"));
	// ===== 陰の付け方（どの値を使うかが変わる）=====
	ui.Field(label("Shading", "shadingType").c_str(), material.shadingType, Tip("陰の付け方"));
	ui.ColorField(label("Specular", "specular").c_str(), material.params.specular);
	ui.Field(label("Shininess", "shininess").c_str(), material.params.shininess, AtLeast(0.0f).Tip("ハイライトの鋭さ（Phong・BlinnPhong。大きいほど小さく鋭い）。Specular が黒ならハイライトは出ない"));
	ui.Field(label("Metallic", "metallic").c_str(), material.params.metallic, Range(0.0f, 1.0f).Tip("金属っぽさ（PBR。0=プラスチック・ゴム 1=金属）"));
	ui.Field(label("Roughness", "roughness").c_str(), material.params.roughness, Range(0.0f, 1.0f).Tip("表面の粗さ（PBR。0=鏡のよう 1=ざらざら）"));
	ui.ColorField(label("Emissive", "emissive").c_str(), material.params.emissive); // 自己発光（Unlit 以外。ライトが無くても光る）
	ui.Field(label("Emissive Intensity", "emissiveIntensity").c_str(), material.params.emissiveIntensity, AtLeast(0.0f).Tip("自己発光の強さ（Emissive の色に掛ける）。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る"));
	// ===== トゥーンの陰（Toon のときだけ使う）=====
	ToonParams& toon = material.params.toon;
	ui.ColorField(label("Toon Shade Color", "toonShadeColor").c_str(), toon.shadeColor, Tip("Toon の陰の側で物の色に掛ける色（白なら陰が無い）。黒に近づけず、少し青紫などに寄せると、濁らないアニメらしい陰になる"));
	ui.Field(label("Toon Threshold", "toonThreshold").c_str(), toon.threshold, Range(0.0f, 1.0f).Tip("Toon の光と陰の境目。光の当たり具合（光に正面 1・真横 0.5・真後ろ 0）がこれより小さい所が陰になる。大きいほど陰が広い"));
	ui.Field(label("Toon Softness", "toonSoftness").c_str(), toon.softness, Range(0.0f, 1.0f).Tip("Toon の境目のぼかしの幅（0 でくっきり。大きいほどなめらか）"));
	ui.ColorField(label("Rim Color", "rimColor").c_str(), toon.rimColor, Tip("Toon のリムライト（縁の明るい線）の色"));
	ui.Field(label("Rim Intensity", "rimIntensity").c_str(), toon.rimIntensity, AtLeast(0.0f).Tip("Toon の縁の明るさ（Rim Color に掛ける）。0 なら縁は無い。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る"));
	ui.Field(label("Rim Width", "rimWidth").c_str(), toon.rimWidth, Range(0.0f, 1.0f).Tip("Toon の縁の幅。カメラから見て面が横を向いている所ほど縁になる。大きいほど内側まで広がる"));
	ui.Field(label("Rim Softness", "rimSoftness").c_str(), toon.rimSoftness, Range(0.0f, 1.0f).Tip("Toon の縁の内側の境目のぼかしの幅（0 でくっきり）"));
	ui.Field(label("Rim Light Mix", "rimLightMix").c_str(), toon.rimLightMix, Range(0.0f, 1.0f).Tip("Toon の縁を平行光源にどれだけ合わせるか。0：どの向きの縁にも同じ色で出る 1：光の当たる側の縁だけに出て、光の色と影が掛かる"));
	// ===== 輪郭線（どの Shading でも使える。Opaque のときだけ）=====
	OutlineParams& outline = material.params.outline;
	ui.Field(label("Outline Width", "outlineWidth").c_str(), outline.width, AtLeast(0.0f).Drag(0.0005f).Tip("輪郭線の太さ（0 なら線は無い）。Keep Screen Width のときは、カメラから 1m の所での太さ（m。0.003〜0.006 くらい）。外すとワールドの太さ（m）。Opaque のときだけ。箱は角で法線が分かれているので、角で線が切れる"));
	ui.ColorField(label("Outline Color", "outlineColor").c_str(), outline.color, Tip("輪郭線の色"));
	ui.Field(label("Outline Base Color Mix", "outlineBaseColorMix").c_str(), outline.baseColorMix, Range(0.0f, 1.0f).Tip("輪郭線の色に物の色をどれだけ掛けるか。0：線の色そのまま 1：線の色 × 物の色（物の色の濃い線）"));
	ui.Field(label("Outline Keep Screen Width", "outlineKeepScreenWidth").c_str(), outline.keepScreenWidth, Tip("入れると、遠くても画面の上で同じ太さに見える。外すとワールドの太さで、遠いほど細い"));
	// ===== ディゾルブ（ノイズの画像で一部だけ消す。保存の名前は Model Renderer と同じ。前のシーンには無いキーなので、読むときは既定のまま＝消えない）=====
	DissolveParams& dissolve = material.dissolve;
	ui.Field(label("Dissolve Amount", "dissolve").c_str(), dissolve.amount, Range(0.0f, 1.0f).Tip("消えた割合（0：全部見える 1：全部消える）。画像の暗い所から消える。消えた所は深度・影・輪郭線も消える。Timeline の値のトラックからは dissolve で動かす"));
	ui.Field(label("Dissolve Edge Width", "dissolveEdgeWidth").c_str(), dissolve.edgeWidth, Range(0.0f, 1.0f).Tip("光る境目の幅（画像の値の幅）。0 で光らない"));
	ui.ColorField(label("Dissolve Edge Color", "dissolveEdgeColor").c_str(), dissolve.edgeColor, Tip("境目の色（Unlit でも光る）"));
	ui.Field(label("Dissolve Edge Intensity", "dissolveEdgeIntensity").c_str(), dissolve.edgeIntensity, AtLeast(0.0f).Tip("境目の明るさ（Edge Color に掛ける）。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る"));
	ui.Field(label("Dissolve Scale", "dissolveScale").c_str(), dissolve.scale, Range(1.0f, 64.0f).Tip("画像を UV の 0〜1 に何回並べるか（整数）。UV Scale は掛からない。Primitive Renderer の UV は、球・円柱・筒・カプセルが周り1周で 0〜1・縦に 0〜1、箱は1面ごとに 0〜1。Elastic Surface・Polygon Renderer は 1m が 1、Arrow Strip は矢印1つが 0〜1"));
	ui.AssetField(label("Dissolve Noise Texture", "dissolveNoise").c_str(), dissolve.noiseTextureHandle, AssetType::NoiseTexture,
	              Tip("模様の画像（灰色。暗い所から消える）。Textures/Noise のフォルダ（ゲームの resources とエンジンの Resources）から選ぶ。(none) なら既定の雲の模様"));
	// ===== デカール =====
	ui.Field(label("Receive Decals", "receivesDecals").c_str(), material.receivesDecals, Tip("外すと、デカールの箱の中にあっても、この形には塗られない（Opaque のときだけ効く）"));
	// ===== 影 =====
	ui.Field(label("Cast Shadows", "castsShadows").c_str(), material.castsShadows, Tip("外すと、この形は平行光源の影を落とさない（影を受けるのはそのまま。Opaque のときだけ落とす）"));
}