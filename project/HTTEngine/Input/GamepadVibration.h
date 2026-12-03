#pragma once
#include <vector>

/// <summary>
/// 振動の強さ（左右のモーター。0〜1）
/// </summary>
struct VibrationMotors {
	float left = 0.0f;  // 低い・ドスンと響くモーター
	float right = 0.0f; // 高い・ブルブル震えるモーター
};


/// <summary>
/// パッド1台分の振動を混ぜる係（XInput は知らない。混ぜた強さを返すだけ）
/// <para>頼まれた振動を全部覚えておき、モーターごとに一番強い物を出す。秒の来た振動は消える
/// （弱く長い振動の上に短く強い振動を重ねても、短い方が終われば長い方に戻る）</para>
/// <para>止めるまで続く振動（Hold）も、1つの振動として一緒に混ぜる</para>
/// </summary>
class GamepadVibration {
public:
	/// <summary>
	/// seconds 秒だけ振動させる
	/// <para>0 秒なら、次の Update で消える＝頼んだフレームだけ（毎フレーム頼んで、強さを変えながら鳴らすときに）</para>
	/// </summary>
	void Play(const VibrationMotors& motors, float seconds);

	// 止めるまで続く振動（Clear まで）。もう一度呼ぶと置き換える
	void Hold(const VibrationMotors& motors);

	// 全部消す（Play の分も Hold の分も）
	void Clear();

	/// <summary>
	/// deltaTime 秒進めて、秒の来た振動を消す。フレームの終わりに1回
	/// <para>前の Update の後に頼まれた振動は、この Update では減らさない（頼んだフレームの秒を数えないように）</para>
	/// </summary>
	void Update(float deltaTime);

	// 今出す強さ（モーターごとに一番強い物）
	VibrationMotors GetMotors() const;

private:
	// 秒の決まった振動1つ
	struct Timed {
		VibrationMotors motors;
		float remaining = 0.0f; // 残りの秒
	};

	std::vector<Timed> timed_;   // 秒を数えている振動
	std::vector<Timed> started_; // 前の Update の後に頼まれた振動（次の Update で timed_ へ移す）
	VibrationMotors held_;       // 止めるまで続く振動
};
