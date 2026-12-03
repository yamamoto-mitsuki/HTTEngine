#include "HTTEngine/Input/GamepadVibration.h"

#include <algorithm>

namespace {
// 0〜1 に収める（比べ方を逆にしないのは、NaN もここで 0 にするため）
float Saturate(float value) { return (value > 0.0f) ? (std::min)(value, 1.0f) : 0.0f; }

// モーターごとに強い方
VibrationMotors MaxMotors(const VibrationMotors& a, const VibrationMotors& b) { return {(std::max)(a.left, b.left), (std::max)(a.right, b.right)}; }
} // namespace


//=============================================================================
// 頼む
//=============================================================================
// ===== 秒の決まった振動 =====
void GamepadVibration::Play(const VibrationMotors& motors, float seconds) {
	Timed timed;
	timed.motors = {Saturate(motors.left), Saturate(motors.right)};
	timed.remaining = (seconds > 0.0f) ? seconds : 0.0f; // 負・NaN は 0（頼んだフレームだけ）
	started_.push_back(timed);
}

// ===== 止めるまで続く振動 =====
void GamepadVibration::Hold(const VibrationMotors& motors) { held_ = {Saturate(motors.left), Saturate(motors.right)}; }

// ===== 全部消す =====
void GamepadVibration::Clear() {
	timed_.clear();
	started_.clear();
	held_ = {};
}


//=============================================================================
// 毎フレーム
//=============================================================================
// ===== 進める =====
void GamepadVibration::Update(float deltaTime) {
	// --- 数えている振動の秒を減らし、来た物を消す（0 秒で頼んだ物は、deltaTime が 0 でもここで消える）---
	for (Timed& timed : timed_) {
		timed.remaining -= deltaTime;
	}
	std::erase_if(timed_, [](const Timed& timed) { return timed.remaining <= 0.0f; });
	// --- 頼まれたばかりの振動は、次の Update から数える ---
	timed_.insert(timed_.end(), started_.begin(), started_.end());
	started_.clear();
}

// ===== 今出す強さ =====
VibrationMotors GamepadVibration::GetMotors() const {
	VibrationMotors motors = held_;
	for (const Timed& timed : timed_) {
		motors = MaxMotors(motors, timed.motors);
	}
	for (const Timed& timed : started_) {
		motors = MaxMotors(motors, timed.motors);
	}
	return motors;
}
