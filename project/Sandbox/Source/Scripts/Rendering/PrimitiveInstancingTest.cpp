#include "PrimitiveInstancingTest.h"

#include <array>
#include <cmath>
#include <format>
#include <algorithm>

#include <HTTEngine/Graphics/Renderer/Renderer.h>
#include <HTTEngine/Scene/SceneManager.h>
#include <HTTEngine/Systems/Camera/CameraSystem.h>
#include <HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.h>

SCRIPT(PrimitiveInstancingTest, "Rendering"); // クラス名が保存の名前なので後から変えない

namespace {
// 体の色（sRGB）。同じ色の物は1回の描画にまとまる
constexpr std::array<Vector4, 6> kPalette = {{
    {0.85f, 0.25f, 0.25f, 1.0f}, // 赤
    {0.25f, 0.45f, 0.85f, 1.0f}, // 青
    {0.95f, 0.8f, 0.25f, 1.0f},  // 黄
    {0.3f, 0.75f, 0.4f, 1.0f},   // 緑
    {0.75f, 0.4f, 0.8f, 1.0f},   // 紫
    {0.9f, 0.55f, 0.25f, 1.0f},  // 橙
}};
constexpr int kPaletteSize = static_cast<int>(kPalette.size());
constexpr Vector4 kHeadColor = {0.95f, 0.8f, 0.68f, 1.0f}; // 頭の色（みんな同じ。頭は全部で1回の描画になる）

constexpr Vector3 kBodyScale = {0.55f, 0.45f, 0.55f}; // 体（Capsule は Scale 1 で直径 1・高さ 2 なので、直径 0.55・高さ 0.9）
constexpr float kBodyHalfHeight = 0.45f;              // 体の高さの半分（Capsule の高さ 2 × Scale の Y 0.45 ÷ 2）
constexpr float kHeadDiameter = 0.4f;                 // 頭の直径（Sphere は Scale 1 で直径 1）
constexpr float kHeadOffsetY = kBodyHalfHeight + kHeadDiameter * 0.5f; // 体の真ん中から頭の真ん中まで
constexpr float kPhaseStep = 0.37f;                   // 1 体ごとの揺れのずれ（ラジアン）

// ===== 大きさと位置だけの行列（回さない）=====
// 行ベクトルなので「大きさ × 位置」の順に掛ける
Matrix4x4 MakeScaleTranslate(const Vector3& scale, const Vector3& translation) {
	return MakeScaleMatrix(scale) * MakeTranslateMatrix(translation);
}
} // namespace


//=============================================================================
// 毎フレーム
//=============================================================================
// ===== 始まり：並べる =====
void PrimitiveInstancingTest::Start() {
	const int rows = (std::max)(rows_, 1);
	const int columns = (std::max)(columns_, 1);
	const int colorCount = std::clamp(colorCount_, 1, kPaletteSize);
	members_.clear();
	members_.reserve(static_cast<size_t>(rows) * static_cast<size_t>(columns));

	// 自分を真ん中にして、横は X、奥は +Z へ並べる
	const Vector3 origin = gameObject.transform.translation;
	const float startX = -0.5f * spacing_ * static_cast<float>(columns - 1);
	for (int row = 0; row < rows; ++row) {
		for (int column = 0; column < columns; ++column) {
			const int index = row * columns + column;
			Member member;
			member.basePosition = {startX + spacing_ * static_cast<float>(column), kBodyHalfHeight + rowRise_ * static_cast<float>(row), spacing_ * static_cast<float>(row)};
			member.phase = kPhaseStep * static_cast<float>(index);
			member.colorIndex = index % colorCount;

			// --- 比べる用：1体ずつ Entity ＋ Primitive Renderer にする（自分の子なので、位置は自分から見た位置）---
			if (useEntities_) {
				PrimitiveRendererComponent body;
				body.shape = PrimitiveShape::Capsule;
				body.material = MakeMaterial(kPalette[member.colorIndex]);
				member.body = GameObject::Create(std::format("Body {}", index), gameObject);
				member.body.transform.translation = member.basePosition;
				member.body.transform.scale = kBodyScale;
				member.body.AddComponent(body);

				PrimitiveRendererComponent head;
				head.shape = PrimitiveShape::Sphere;
				head.material = MakeMaterial(kHeadColor);
				member.head = GameObject::Create(std::format("Head {}", index), gameObject);
				member.head.transform.translation = {member.basePosition.x, member.basePosition.y + kHeadOffsetY, member.basePosition.z};
				member.head.transform.scale = {kHeadDiameter, kHeadDiameter, kHeadDiameter};
				member.head.AddComponent(head);
			} else {
				// 行列の配列で描くときは、自分の位置を足してワールドの位置にする（Entity が無いので親の行列は掛からない）
				member.basePosition = member.basePosition + origin;
			}
			members_.push_back(member);
		}
	}

	// --- 行列の入れ物（色ごと）。毎フレーム中身だけ書き換える ---
	bodyMatrices_.assign(static_cast<size_t>(colorCount), {});
	headMatrices_.clear();
}

// ===== 毎フレーム：全部を上下に揺らす =====
void PrimitiveInstancingTest::Update() {
	elapsedTime_ += Time::GetDeltaTime();

	// --- 比べる用：Entity の Transform を動かす ---
	if (useEntities_) {
		for (const Member& member : members_) {
			if (!member.body || !member.head) {
				continue; // 消された物は飛ばす
			}
			// 上にだけ跳ねる（sin の絶対値。床にめり込まない）
			const float bodyY = member.basePosition.y + bobHeight_ * std::abs(std::sin(elapsedTime_ * bobSpeed_ + member.phase));
			member.body.transform.translation.y = bodyY;
			member.head.transform.translation.y = bodyY + kHeadOffsetY;
		}
		return;
	}

	// --- 行列の配列を作り直す（Draw はこれを渡すだけ。一時停止中は Update が止まるので、前の行列のまま描かれる）---
	for (std::vector<Matrix4x4>& matrices : bodyMatrices_) {
		matrices.clear(); // clear は確保した場所を残すので、毎フレーム確保し直さない
	}
	headMatrices_.clear();
	for (const Member& member : members_) {
		const float bob = bobHeight_ * std::abs(std::sin(elapsedTime_ * bobSpeed_ + member.phase));
		const Vector3 bodyPosition = {member.basePosition.x, member.basePosition.y + bob, member.basePosition.z};
		bodyMatrices_[member.colorIndex].push_back(MakeScaleTranslate(kBodyScale, bodyPosition));
		headMatrices_.push_back(MakeScaleTranslate({kHeadDiameter, kHeadDiameter, kHeadDiameter}, {bodyPosition.x, bodyPosition.y + kHeadOffsetY, bodyPosition.z}));
	}
}

// ===== 描画の依頼：色ごとに1回、頭で1回 =====
void PrimitiveInstancingTest::Draw() {
	if (useEntities_) {
		return; // Entity の Primitive Renderer が描く
	}
	// 環境光は PBR のときだけ要る（無ければ Half Lambert で描かれる）。カメラは半透明の並び順に使う
	SceneManager* sceneManager = SceneManager::GetMain();
	IScene* scene = sceneManager ? sceneManager->GetCurrentScene() : nullptr;
	IBLEnvironment* environment = scene ? scene->GetEnvironment() : nullptr;
	Camera* camera = CameraSystem::GetMainCamera();

	// 見た目は Primitive Renderer と同じ PrimitiveMaterial から入れる（material は DrawPrimitiveInstances の中で写すので、ここの変数でよい）
	Renderer::PrimitiveInstancesConfig config;
	config.camera = camera;

	// --- 体（色ごと）---
	config.shape = PrimitiveMeshCache::Shape::Capsule;
	config.subdivision = 24;
	for (size_t color = 0; color < bodyMatrices_.size(); ++color) {
		const PrimitiveMaterial material = MakeMaterial(kPalette[color]);
		PrimitiveRenderSystem::ApplyMaterial(config, material, environment);
		config.worldMatrices = bodyMatrices_[color];
		Renderer::DrawPrimitiveInstances(config);
	}

	// --- 頭 ---
	config.shape = PrimitiveMeshCache::Shape::Sphere;
	config.subdivision = 16;
	const PrimitiveMaterial headMaterial = MakeMaterial(kHeadColor);
	PrimitiveRenderSystem::ApplyMaterial(config, headMaterial, environment);
	config.worldMatrices = headMatrices_;
	Renderer::DrawPrimitiveInstances(config);
}

// ===== 体・頭の見た目 =====
PrimitiveMaterial PrimitiveInstancingTest::MakeMaterial(const Vector4& color) const {
	PrimitiveMaterial material;
	material.color = color;
	material.shadingType = shadingType_;
	material.surface = surface_;
	if (surface_ != SurfaceType::Opaque) {
		material.color.w = alpha_;
	}
	material.params.outline.width = outlineWidth_;
	material.castsShadows = castsShadows_;
	return material;
}


//=============================================================================
// Inspector に出す・保存する値
//=============================================================================
void PrimitiveInstancingTest::Fields(ComponentUI& ui) {
	ui.Field("Use Entities", useEntities_, Tip("比べる用。true なら 1 体ずつ Entity ＋ Primitive Renderer で並べる（始まったときだけ読む）。false なら行列の配列で DrawPrimitiveInstances"));
	ui.Field("Rows", rows_, AtLeast(1.0f).Tip("奥行きの列の数（始まったときに並べる。体と頭で 1 体 2 個）"));
	ui.Field("Columns", columns_, AtLeast(1.0f).Tip("横の数"));
	ui.Field("Spacing", spacing_, AtLeast(0.1f).Tip("隣との間（m）"));
	ui.Field("Row Rise", rowRise_, AtLeast(0.0f).Tip("1 列奥へ行くごとに上がる高さ（m）"));
	ui.Field("Color Count", colorCount_, Range(1.0f, static_cast<float>(kPaletteSize)).Tip("体の色の数。同じ形・同じ色の物は1回の描画にまとまるので、Draw Calls はこの数 ＋ 頭の 1 くらいになる"));
	ui.Field("Bob Height", bobHeight_, AtLeast(0.0f).Tip("上下に揺れる高さ（m）"));
	ui.Field("Bob Speed", bobSpeed_, AtLeast(0.0f).Tip("揺れの速さ（ラジアン/秒）"));
	ui.Field("Shading", shadingType_, Tip("陰の付け方（Use Entities のときは、始まったときだけ読む）"));
	ui.Field("Surface", surface_, Tip("透け方（Transparent・Additive は Alpha の分だけ透ける）"));
	ui.Field("Alpha", alpha_, Range(0.0f, 1.0f).Tip("Transparent・Additive のときの色の A"));
	ui.Field("Outline Width", outlineWidth_, AtLeast(0.0f).Tip("輪郭線の太さ（0 なら無し。Opaque のときだけ。カメラから 1m の所での太さ（m））"));
	ui.Field("Casts Shadows", castsShadows_, Tip("影を落とす（Opaque のときだけ）"));
}
