#pragma once
#include <array>
#include <string>

#include <HTTEngine/ECS/Script.h>

//=============================================================================
// パッドの振動の確かめ（InputManager::PlayVibration・SetVibration・StopVibration と、Timeline の振動のトラック）
//=============================================================================
// 1 / A ：弱く長い振動（3 秒）　2 / B ：短く強い振動（0.25 秒）。1 の間に 2 を押すと、2 が終われば 1 に戻る
// 3 / X ：ヒットストップ（0.5 秒）と一緒に短い振動（0.3 秒）。ヒットストップ中も振動は続く
// 4 / Y ：止めるまで続く振動（SetVibration）　5 / LB ：全部止める（StopVibration）
// 6 / RB ：この Entity の Timeline を最初から再生する（振動のトラック）
// 左上に、今パッドへ出している強さ（InputManager::GetVibrationOutput）を出す。パッドが無くても混ぜ方を確かめられる


class VibrationTest : public Script {
public:
	void Start() override;
	void Update() override;

private:
	// 文字を書き直す
	void Refresh();

	// ===== 実行中のみ使用 =====
	static constexpr size_t kLineCount = 7; // 出す行の数（Text は改行できないので、1行に1つ）
	std::array<GameObject, kLineCount> lines_;
	std::string last_ = "まだ何も押していません"; // 最後に押した物
};
