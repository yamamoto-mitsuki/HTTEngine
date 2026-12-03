#pragma once
#include <string>

#include "HTTEngine/Timeline/TimelineTrack.h"

/// <summary>
/// 振動のクリップ。この時間の間、パッドを振動させる
/// <para>強さは Fade In の間に 0 から上がり、終わった後の Fade Out の間に 0 へ下がる</para>
/// </summary>
struct TimelineVibrationClip : TimelineClip {
	float left = 0.5f;    // 低い・ドスンと響くモーターの強さ（0〜1）
	float right = 0.5f;   // 高い・ブルブル震えるモーターの強さ（0〜1）
	float fadeIn = 0.0f;  // 始まりから、この秒をかけて 0 から強くする（0 ならすぐ。クリップの長さに入る）
	float fadeOut = 0.0f; // 終わった後、この秒をかけて 0 へ弱くする（0 ならすぐ止まる。Timeline の長さに入る）

	void Fields(ComponentUI& ui);

	// 振動が終わる時間（クリップの終わり ＋ Fade Out）
	float GetFadeEnd() const { return GetEnd() + fadeOut; }

	/// <summary>
	/// time 秒（Timeline の時間）の強さの割合（0〜1）。クリップの前・Fade Out の後は 0
	/// </summary>
	float CalcWeight(float time) const;
};


/// <summary>
/// クリップの時間の間、パッドを振動させるトラック（InputManager::PlayVibration を 0 秒＝そのフレームの分だけ、毎フレーム頼む）
/// <para>重なったクリップ・ゲームが頼んだ振動とは、モーターごとに強い方を出す</para>
/// <para>再生中（Playing）だけ振動させる。Timeline を止める・一時停止する・Entity を消すと、そのフレームから振動も止まる。プレビューでは振動させない</para>
/// <para>ヒットストップ中は（Time Mode が Game なら）Timeline の時間が止まり、その時間の強さのまま振動を続ける</para>
/// </summary>
class TimelineVibrationTrack : public TimelineTrackOf<TimelineVibrationClip> {
public:
	int gamepad = 0; // 振動させるパッドの番号（1P が 0）

	TimelineVibrationTrack() { name = "Vibration"; }

	void Fields(ComponentUI& ui) override;
	float GetEndTime() const override;
	void Evaluate(const TimelineFrame& frame, TimelineTrackState& state) const override;
	std::string GetClipLabel(size_t index) const override;
	TimelineClipFade GetClipFade(size_t index) const override;
	bool UsesTarget() const override { return false; }
	bool EvaluatesEveryFrame() const override { return true; }
};
