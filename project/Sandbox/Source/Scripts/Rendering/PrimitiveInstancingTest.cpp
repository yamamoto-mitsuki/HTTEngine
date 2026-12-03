#include "PrimitiveInstancingTest.h"

#include <array>
#include <cmath>
#include <format>
#include <algorithm>

#include <HTTEngine/Components/Rendering3D/PrimitiveRendererComponent.h>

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
constexpr float kPhaseStep = 0.37f;                   // 1 体ごとの揺れのずれ（ラジアン）

// ===== Primitive Renderer の初めの値（形と色だけ変える）=====
PrimitiveRendererComponent MakeRenderer(PrimitiveShape shape, const Vector4& color) {
	PrimitiveRendererComponent renderer;
	renderer.shape = shape;
	renderer.material.color = color;
	renderer.material.shadingType = ShadingType::Unlit;
	renderer.material.castsShadows = false;
	return renderer;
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
	const float startX = -0.5f * spacing_ * static_cast<float>(columns - 1);
	for (int row = 0; row < rows; ++row) {
		for (int column = 0; column < columns; ++column) {
			const int index = row * columns + column;
			Member member;
			member.baseY = kBodyHalfHeight + rowRise_ * static_cast<float>(row);
			member.phase = kPhaseStep * static_cast<float>(index);
			const Vector3 position = {startX + spacing_ * static_cast<float>(column), member.baseY, spacing_ * static_cast<float>(row)};

			// --- 体（Capsule。色は列と番号で、Color Count 通りに分ける）---
			member.body = GameObject::Create(std::format("Body {}", index), gameObject);
			member.body.transform.translation = position;
			member.body.transform.scale = kBodyScale;
			member.body.AddComponent(MakeRenderer(PrimitiveShape::Capsule, kPalette[index % colorCount]));

			// --- 頭（Sphere。体の上に乗せる）---
			member.head = GameObject::Create(std::format("Head {}", index), gameObject);
			member.head.transform.translation = {position.x, position.y + kBodyHalfHeight + kHeadDiameter * 0.5f, position.z};
			member.head.transform.scale = {kHeadDiameter, kHeadDiameter, kHeadDiameter};
			member.head.AddComponent(MakeRenderer(PrimitiveShape::Sphere, kHeadColor));

			members_.push_back(member);
		}
	}
}

// ===== 毎フレーム：全部を上下に揺らす =====
void PrimitiveInstancingTest::Update() {
	elapsedTime_ += Time::GetDeltaTime();
	for (const Member& member : members_) {
		if (!member.body || !member.head) {
			continue; // 消された物は飛ばす
		}
		// 上にだけ跳ねる（sin の絶対値。床にめり込まない）
		const float bob = bobHeight_ * std::abs(std::sin(elapsedTime_ * bobSpeed_ + member.phase));
		const float bodyY = member.baseY + bob;
		member.body.transform.translation.y = bodyY;
		member.head.transform.translation.y = bodyY + kBodyHalfHeight + kHeadDiameter * 0.5f;
	}
}


//=============================================================================
// Inspector に出す・保存する値
//=============================================================================
void PrimitiveInstancingTest::Fields(ComponentUI& ui) {
	ui.Field("Rows", rows_, AtLeast(1.0f).Tip("奥行きの列の数（始まったときに並べる。体と頭で 1 体 2 個）"));
	ui.Field("Columns", columns_, AtLeast(1.0f).Tip("横の数"));
	ui.Field("Spacing", spacing_, AtLeast(0.1f).Tip("隣との間（m）"));
	ui.Field("Row Rise", rowRise_, AtLeast(0.0f).Tip("1 列奥へ行くごとに上がる高さ（m）"));
	ui.Field("Color Count", colorCount_, Range(1.0f, static_cast<float>(kPaletteSize)).Tip("体の色の数。同じ形・同じ色の物は1回の描画にまとまるので、Draw Calls はこの数 ＋ 頭の 1 くらいになる"));
	ui.Field("Bob Height", bobHeight_, AtLeast(0.0f).Tip("上下に揺れる高さ（m）"));
	ui.Field("Bob Speed", bobSpeed_, AtLeast(0.0f).Tip("揺れの速さ（ラジアン/秒）"));
}
