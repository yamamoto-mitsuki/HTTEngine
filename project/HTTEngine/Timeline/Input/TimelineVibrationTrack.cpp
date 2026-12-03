#include "TimelineVibrationTrack.h"

#include <format>
#include <algorithm>

#include "HTTEngine/ECS/ComponentUI.h"
#include "HTTEngine/Input/InputManager.h"


//=============================================================================
// クリップ
//=============================================================================
// ===== 見せ方（Inspector とファイル）=====
void TimelineVibrationClip::Fields(ComponentUI& ui) {
	TimelineClip::Fields(ui);
	ui.Field("Left###left", left, Range(0.0f, 1.0f).Tip("低い・ドスンと響くモーターの強さ（0〜1）"));
	ui.Field("Right###right", right, Range(0.0f, 1.0f).Tip("高い・ブルブル震えるモーターの強さ（0〜1）"));
	ui.Field("Fade In###fadeIn", fadeIn, AtLeast(0.0f).Tip("始まりから、この秒をかけて 0 から強くする。0 ならすぐ（クリップの長さに入る）"));
	ui.Field("Fade Out###fadeOut", fadeOut, AtLeast(0.0f).Tip("終わった後、この秒をかけて 0 へ弱くする。0 ならすぐ止まる（Timeline の長さに入る）"));
}

// ===== time 秒の強さの割合 =====
float TimelineVibrationClip::CalcWeight(float time) const {
	const float local = time - start; // クリップの始まりからの秒
	if (local < 0.0f) {
		return 0.0f;
	}
	// --- クリップの間：Fade In の秒をかけて 0 から 1 へ ---
	if (local < duration) {
		return (fadeIn > 0.0f) ? (std::min)(local / fadeIn, 1.0f) : 1.0f;
	}
	// --- 終わった後：終わったときの強さから、Fade Out の秒をかけて 0 へ（Fade In がクリップより長いと、1 まで上がりきらずに終わる）---
	const float afterEnd = local - duration;
	if (afterEnd >= fadeOut) {
		return 0.0f; // Fade Out が 0 なら、終わった時間ちょうどで止まる
	}
	const float weightAtEnd = (fadeIn > 0.0f) ? (std::min)(duration / fadeIn, 1.0f) : 1.0f;
	return weightAtEnd * (1.0f - afterEnd / fadeOut);
}


//=============================================================================
// トラック
//=============================================================================
// ===== トラックの設定 =====
void TimelineVibrationTrack::Fields(ComponentUI& ui) {
	ui.Field("Gamepad###gamepad", gamepad, Range(0.0f, static_cast<float>(XInputGamepad::kMaxControllers - 1)).Tip("振動させるパッドの番号（1P が 0）"));
}

// ===== 一番遅いクリップの終わり（Fade Out も入れる）=====
float TimelineVibrationTrack::GetEndTime() const {
	float end = 0.0f;
	for (const TimelineVibrationClip& clip : clips) {
		end = (std::max)(end, clip.GetFadeEnd());
	}
	return end;
}

// ===== 動かす =====
void TimelineVibrationTrack::Evaluate(const TimelineFrame& frame, TimelineTrackState& /*state*/) const {
	// 再生中だけ（一時停止すると時間が止まるので、その時間の強さのまま震え続けないように）。プレビューは CanPreview が false なので呼ばれない
	if (!frame.isPlaying) {
		return;
	}
	for (const TimelineVibrationClip& clip : clips) {
		if (clip.start > frame.time) {
			break; // 始まる時間の順に並んでいるので、ここから後ろはまだ始まっていない
		}
		const float weight = clip.CalcWeight(frame.time);
		if (weight > 0.0f) {
			// 0 秒＝このフレームだけ。次のフレームもクリップの中なら、また頼む（Timeline が止まれば、頼むのも止まる）
			InputManager::PlayVibration(clip.left * weight, clip.right * weight, 0.0f, gamepad);
		}
	}
}


//=============================================================================
// Timeline ウィンドウ
//=============================================================================
std::string TimelineVibrationTrack::GetClipLabel(size_t index) const {
	const TimelineVibrationClip& clip = clips[index];
	return std::format("L {:.2f} / R {:.2f}", clip.left, clip.right);
}

TimelineClipFade TimelineVibrationTrack::GetClipFade(size_t index) const {
	const TimelineVibrationClip& clip = clips[index];
	TimelineClipFade fade;
	fade.in = (std::min)(clip.fadeIn, clip.duration); // 斜めの線がクリップの外へはみ出さないように
	fade.out = clip.fadeOut;
	return fade;
}
