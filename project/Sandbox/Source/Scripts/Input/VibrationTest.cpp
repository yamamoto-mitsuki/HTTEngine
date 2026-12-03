#include "VibrationTest.h"

#include <format>

#include <HTTEngine/Components/UI/TextComponent.h>
#include <HTTEngine/Input/InputManager.h>
#include <HTTEngine/Systems/Animation/TimelineSystem.h>

SCRIPT(VibrationTest, "Input"); // クラス名が保存の名前なので後から変えない

namespace {
constexpr float kLeft = 40.0f;       // 文字の左端（画面の左からのピクセル）
constexpr float kTop = 40.0f;        // 一番上の文字（画面の上からのピクセル）
constexpr float kLineHeight = 30.0f; // 1行の高さ（ピクセル）
constexpr float kFontSize = 22.0f;   // 文字の大きさ

// 画面の左上から数えた位置に置く Text を作る（Component が付くのは次のフレームの頭）
GameObject CreateText(const std::string& name, GameObject parent, int line) {
	GameObject object = GameObject::Create(name, parent);
	object.transform.translation = {kLeft, -(kTop + kLineHeight * static_cast<float>(line)), 0.0f};
	TextComponent text;
	text.text = "";
	text.fontSize = kFontSize;
	text.align = TextAlign::Left;
	text.anchor = ScreenAnchor::TopLeft;
	text.pivot = {0.0f, 1.0f}; // 左上を位置に合わせる
	text.outlineWidth = 2.0f;
	object.AddComponent(text);
	return object;
}

// Text の文字（まだ Component が付いていなければ何もしない）
void SetText(GameObject object, const std::string& value) {
	TextComponent* text = object ? object.GetComponent<TextComponent>() : nullptr;
	if (text != nullptr) {
		text->text = value;
	}
}

// キーかパッドのボタンを押した瞬間か
bool IsTriggered(uint8_t key, uint32_t button) { return InputManager::IsKeyTriggered(key) || InputManager::IsButtonTriggered(button); }
} // namespace


//=============================================================================
// 初期化・更新
//=============================================================================
// ===== 初期化 =====
void VibrationTest::Start() {
	for (size_t i = 0; i < lines_.size(); ++i) {
		lines_[i] = CreateText(std::format("VibrationLine{}", i), gameObject, static_cast<int>(i));
	}
}

// ===== 更新 =====
void VibrationTest::Update() {
	if (IsTriggered(DIK_1, GamepadButton::A)) {
		InputManager::PlayVibration(0.3f, 0.1f, 3.0f);
		last_ = "1：弱く長い振動（3 秒）";
	}
	if (IsTriggered(DIK_2, GamepadButton::B)) {
		InputManager::PlayVibration(1.0f, 0.6f, 0.25f);
		last_ = "2：短く強い振動（0.25 秒）";
	}
	if (IsTriggered(DIK_3, GamepadButton::X)) {
		Time::HitStop(0.5f);
		InputManager::PlayVibration(0.8f, 0.8f, 0.3f);
		last_ = "3：ヒットストップ 0.5 秒 ＋ 振動 0.3 秒";
	}
	if (IsTriggered(DIK_4, GamepadButton::Y)) {
		InputManager::SetVibration(0.15f, 0.15f);
		last_ = "4：止めるまで続く振動（SetVibration）";
	}
	if (IsTriggered(DIK_5, GamepadButton::LeftShoulder)) {
		InputManager::StopVibration();
		last_ = "5：全部止める（StopVibration）";
	}
	if (IsTriggered(DIK_6, GamepadButton::RightShoulder)) {
		TimelineSystem::Stop(gameObject.handle);
		TimelineSystem::Play(gameObject.handle);
		last_ = "6：Timeline を最初から再生";
	}
	Refresh();
}


//=============================================================================
// 文字
//=============================================================================
void VibrationTest::Refresh() {
	// 前のフレームの終わりに出した強さ（このフレームに頼んだ分は、このフレームの終わりに混ぜる）
	const VibrationMotors motors = InputManager::GetVibrationOutput();
	SetText(lines_[0], std::format("振動  L {:.2f}  R {:.2f}{}", motors.left, motors.right, Time::IsHitStopping() ? "  （ヒットストップ中）" : ""));
	SetText(lines_[1], last_);
	SetText(lines_[2], "1/A：弱く長い（3 秒）  2/B：短く強い（0.25 秒）");
	SetText(lines_[3], "3/X：ヒットストップ ＋ 振動");
	SetText(lines_[4], "4/Y：止めるまで続く  5/LB：全部止める");
	SetText(lines_[5], "6/RB：Timeline（振動のトラック）");
	SetText(lines_[6], "エディタの Pause・ほかのアプリを手前にすると 0 になる");
}
