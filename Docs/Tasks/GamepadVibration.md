参照：[InputManager.h](../../project/HTTEngine/Input/InputManager.h)・[XInputGamepad.cpp](../../project/HTTEngine/Input/XInputGamepad.cpp)・[EngineTime.h（HitStop・ポーズ）](../../project/HTTEngine/Time/EngineTime.h)・[WindowManager.cpp（UpdateCursor と同じ所）](../../project/HTTEngine/Window/WindowManager.cpp)・[SceneManager.cpp（ChangeScene）](../../project/HTTEngine/Scene/SceneManager.cpp)・[TimelineTrack.h](../../project/HTTEngine/Timeline/TimelineTrack.h)・[TimelineCameraShakeTrack.cpp（まねる形）](../../project/HTTEngine/Timeline/Camera/TimelineCameraShakeTrack.cpp)・[TimelineCameraTrack.cpp（GetClipFade・EvaluatesEveryFrame）](../../project/HTTEngine/Timeline/Camera/TimelineCameraTrack.cpp)・[11章 入力](../Reference/11-Input.md)・[21章 カーブと Timeline](../Reference/21-CurveTimeline.md)

# パッドの振動（秒で止まる振動・自動で止まる場面・Timeline の振動トラック）

ブランチ：`feature/GamepadVibration`（`develop` の bf0403b から）。答え合わせの写しは scratchpad の worktree（ブランチ `answer-gamepad-vibration`）。
写しでは、この md のコードのまま Debug・Release のビルドが通るのを確かめた（結果は 5章）。本物のパッドが震えるかは手で確かめる。

12-03：頼まれて、写経せずに本体（`feature/GamepadVibration`）へ直接入れた（Sandbox の VibrationTest の Script・シーン・Timeline も）。本体の Debug のビルドはエラー 0・警告 0。起動・パッドでの確かめはまだ。コミットはまだ。

## 1. 頼まれたこと
1. **秒で自動で止まる振動** `InputManager::PlayVibration(左, 右, 秒, パッドの番号)`
   - 振動中にもう一度呼んだら、モーターごとに強い方を残す。それぞれの振動は自分の秒が来たら消える（弱く長い雄たけびの上に短く強いダメージが重なっても、ダメージが終われば雄たけびに戻る）。
   - 秒は何も掛かっていない時間で数える（`Time::HitStop` と同じ）。ヒットストップ中も振動は続く。
   - 今の `SetVibration` / `StopVibration` は残す。`StopVibration` は `PlayVibration` の分も止める。
2. **自動で止まる場面**：Play／Stop／Restart・シーンの切り替え、ゲームのポーズ（`Time::SetGamePaused(true)`）とエディタの一時停止、ウィンドウが手前に無いとき。
3. （あると良い）**Timeline の振動トラック**：カメラの揺れと同じように、振動を時間の上に置く。1 つのクリップに左・右・長さ。だんだん強く・弱くできるとさらに良い。

## 2. 今の形と、足りない物
- `InputManager::SetVibration` はそのまま `XInputSetState` を呼ぶだけ。**止めるまで鳴り続ける**ので、止めるのはゲームの仕事になっている（止め忘れ・シーンを変えても鳴ったまま、が起きる）。
- 振動を「重ねる」所が無い。2 つの物が別々に `SetVibration` を呼ぶと、後から呼んだ方で上書きされ、先に鳴っていた方は戻らない。
- 止める場面（Stop・一時停止・ポーズ・手前でない）を、エンジンのどこも見ていない。`XInputSetState` はウィンドウに関係なく効くので、ほかのアプリを触っている間も震える。
- Timeline には振動のトラックが無い。

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| 混ぜる係をどこに置くか | `Input/GamepadVibration`（新しいクラス）。パッド1台分の「頼まれた振動の一覧」を持ち、モーターごとに一番強い値を返すだけ。XInput は知らない | 混ぜ方（秒の数え方・強い方を残す）と、機械へ送る事（`XInputGamepad`）を分ける。XInput 以外のパッド（SDL など）にしても、混ぜる係はそのまま使える |
| 持ち主 | `InputManager` がパッドの数（4）だけ持つ | パッドの入力を持っているのと同じ所。ゲームから見る窓口は今までどおり `InputManager` |
| いつ送るか | **フレームの終わりに1回**（`WindowManager::UpdateAll` の最後、`UpdateCursor` の後）に混ぜて送る。`PlayVibration` などは頼みを覚えるだけ | Script・SYSTEM・Timeline の頼みが全部そろってから混ぜる。何度呼ばれても `XInputSetState` は1フレーム1回 |
| 止める場面の判断 | `WindowManager::UpdateVibration` が「メインのウィンドウのシーンが Playing でない、か `Time::IsGamePaused()`」を `isPaused` にして渡す | OS のカーソル（`UpdateCursor`）と同じ考え：頼みは InputManager、Play 中かは SceneManager、ポーズは Time が持つので、両方を知っている WindowManager でつなぐ。InputManager に SceneManager を知らせない |
| 止まっている間の振動 | **出さず、秒も数えない。戻ると続きから**（Unity の `InputSystem.PauseHaptics`・`ResumeHaptics` と同じ） | 消す方と手間は同じ（`Update` に 0 秒を渡すだけ）。ポーズを開いて閉じたら、雄たけびの続きが鳴る方が自然 |
| 手前に無いとき | 出さないが、**秒は数える** | ゲームは動き続けているので、戻ったときに「もう終わっているはずの振動」が残らないように。キーボード・パッドを読まないのと同じ判断（メインのウィンドウが手前か） |
| シーンを変えたとき | `SceneManager::ChangeScene` で `InputManager::ResetVibration()`（全部のパッドの全部の振動を消す）。`Time::ResetGameTime`・`ResetCursorRequests` の隣 | Play／Stop／Restart・シーンの切り替えは全部ここを通る。スロー・ヒットストップが戻る所と同じ |
| 秒の数え方 | `Time::GetUnscaleDeltaTime()`（何も掛かっていない秒）。止まっている間は 0 | ヒットストップ・スロー中も同じ長さ（`Time::HitStop` と同じ）。ヒットストップ中も振動は続く |
| 頼んだフレームの秒 | 頼まれた振動はいったん `started_` に入れ、**次のフレームの終わりから**数える | フレームの終わりに「減らす → 出す」の順なので、頼んだフレームの秒を引くと、0.25 秒が1フレーム短くなる |
| `SetVibration` | 「止めるまで続く振動」1つとして一緒に混ぜる（`Hold`）。もう一度呼ぶと置き換える | 今までの使い方のまま、`PlayVibration` と重ねられる。`StopVibration` は両方とも消す |
| 0 秒 | 「このフレームだけ」。次のフレームの終わりに消える | Timeline のトラックや、速さに合わせて強さを変えるエンジンの音のような「毎フレーム頼む」使い方ができる。止まっている間（秒を数えない間）も消えるので、毎フレーム頼んでも一覧が増え続けない |
| 同じ値を毎フレーム送らない | `XInputGamepad` が最後に送った値を覚えておき、同じなら `XInputSetState` を呼ばない。つないだ・抜いたときは 0 に戻す | 毎フレーム送ると、何も変わっていないのに機械へ書き込む。抜いて差し直したパッドは止まっているので、覚えた値も 0 にしないと送り直さない |
| 今の強さを読む | `InputManager::GetVibrationOutput(番号)` を足す（前のフレームの終わりに出した値） | パッドが無くても、混ぜ方が正しいかを画面で確かめられる。振動に合わせて絵（UI）を揺らすのにも使える |
| Timeline のトラック | `TimelineVibrationTrack`（`Timeline/Input/`）。クリップの間、毎フレーム `PlayVibration(..., 0 秒)` を頼む（`EvaluatesEveryFrame`） | 「秒を決めて1回頼む」形にすると、Timeline を止めた・一時停止した・Entity が消えたときに振動だけ残る。毎フレーム頼めば、頼むのをやめた次のフレームに止まる（カメラのトラックの `RequestOverride` と同じ考え） |
| トラックが鳴るのは | `TimelineFrame` に `isPlaying`（再生中か）を足し、Playing のときだけ | 一時停止中・最後まで行った後も `EvaluatesEveryFrame` の種類は呼ばれるので、止まった時間の強さで鳴り続けないように |
| だんだん強く・弱く | クリップに **Fade In**（始まりから、この秒で 0 → 強さ）・**Fade Out**（終わった後、この秒で強さ → 0）。Timeline ウィンドウでは、カメラのクリップの補間と同じ斜めの線で見える | `TimelineClipFade` で、今の Timeline ウィンドウがそのまま描ける。カーブにすると、Timeline ウィンドウのカーブの欄（値のトラックの x・y・z・w の決まり）を作り直す事になるので、今回はしない（6章） |
| Fade Out の置き場所 | クリップの**終わった後**（Timeline の長さに入る。`GetEndTime` を上書き） | カメラのクリップの Exit と同じ見せ方（Timeline ウィンドウは、終わりの補間をクリップの右に描く） |
| プレビュー | しない（`CanPreview` は false のまま） | 停止中にシークするたびに震えると困る |
| パッドの番号 | トラックの設定（`Gamepad`、1P が 0） | 1 つのトラックは 1 台。2P も震わせたいなら、トラックを2つ置く |

**分かっている弱い所**
- ポーズ画面（UI Screen）の中で、カーソルを動かしたときに短く震わせる、はできない（ポーズ中は振動を出さない）。要るようになったら、`PlayVibration` に「ポーズ中も鳴らす」の印を足す（Unreal の Force Feedback の bPlayWhilePaused と同じ）。
- エディタの ImGui の窓を外に出して（マルチビューポート）そこを触っている間は「手前でない」になり、振動が止まる（カーソルを閉じ込めるのと同じ）。
- 強さの途中の変化は Fade In・Fade Out だけ。2 回の山のような形は、クリップを並べる（重なった所は強い方が出る）。
- Preset のトラックの中に振動のトラックを入れた場合の動きは確かめていない（Preset の中の時間はクリップの長さで止まるので、Preset のクリップの終わりちょうどまで振動のクリップがあると、そこで止まる）。

## 4. 写経
順番：**A → B → C → D** は続けて入れる（C が A の型を使い、D が C の関数を呼ぶ）。**E → F** は Timeline の分で、A〜D の後。**G** は Sandbox の確かめ。
ファイルを足すパート（A・F・G）は、**vcxproj と .vcxproj.filters の両方に足す**。

### パート A：振動を混ぜる係（GamepadVibration.h・GamepadVibration.cpp。新しいファイル）

`project/HTTEngine/Input/` に2つ足す。
- `HTTEngine.vcxproj`：`XInputGamepad.cpp` の行の下に `<ClCompile Include="HTTEngine\Input\GamepadVibration.cpp" />`、`XInputGamepad.h` の行の下に `<ClInclude Include="HTTEngine\Input\GamepadVibration.h" />`
- `.vcxproj.filters`：同じ所に、`<Filter>HTTEngine\Input</Filter>` で足す

**GamepadVibration.h**
```cpp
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
```

**GamepadVibration.cpp**
```cpp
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
```
- `std::erase_if`（C++20）：条件に合う要素を vector から全部消す。`remove_if` ＋ `erase` を1行で書ける。
- 0.25 秒の振動を頼んだフレームを N とすると、N の終わりに `started_` → `timed_` へ移って出し始め、N+1 から毎フレーム秒を引き、0 以下になったフレームの終わりに消える。60fps なら 15 フレーム（0.25 秒）出る。

### パート B：同じ値を送らない（XInputGamepad.h・XInputGamepad.cpp）

**[XInputGamepad.h](../../project/HTTEngine/Input/XInputGamepad.h)**
`SetVibration` の説明に1行足す。
```cpp
	/// <summary>
	/// 振動をセットする。
	/// leftMotor  : 低周波モーター(ドスン系) 0.0f〜1.0f
	/// rightMotor : 高周波モーター(ブルブル系) 0.0f〜1.0f
	/// <para>前に送った値と同じなら送らない（InputManager が毎フレーム、混ぜた強さで呼ぶので）</para>
	/// </summary>
	void SetVibration(float leftMotor, float rightMotor, int index = 0);
```
`ControllerState` に `vibration` を足す。
```cpp
	struct ControllerState {
		XINPUT_STATE state = {};  // 今フレームの入力状態（スティック・トリガーの量を読む）
		uint32_t buttons = 0;     // 今フレームのボタンの印（GamepadButton::***。トリガーも入る）
		uint32_t buttonsPrev = 0; // 前フレームのボタンの印（Triggered/Released判定に使う）
		XINPUT_VIBRATION vibration = {}; // 最後に送った振動（同じ値なら送らない。つないだ・抜いたときは 0 に戻す）
		bool connected = false;
	};
```

**[XInputGamepad.cpp](../../project/HTTEngine/Input/XInputGamepad.cpp)**
`Update` の、つないだ・抜いたの `if` の最後に足す。
```cpp
		if (nowConnected != controllers_[i].connected) {
			if (nowConnected) {
				LogManager::Log(std::format("[XInputGamepad] コントローラー{}番 接続", i));
			} else {
				LogManager::Log(std::format("[XInputGamepad] コントローラー{}番 切断", i));
				memset(&controllers_[i].state, 0, sizeof(XINPUT_STATE));
			}
			// つないだばかりのパッドは止まっている。抜いたパッドへは送れない。どちらも「送った振動は 0」から数え直す（次に送る値を、同じ値と間違えないように）
			controllers_[i].vibration = {};
		}
```
`SetVibration` の最後（`DWORD result = XInputSetState(index, &vib);` の行）を置き換える。
```cpp
	vib.wRightMotorSpeed = static_cast<WORD>(std::clamp(rightMotor, 0.0f, 1.0f) * 65535.0f);
	// 前に送った値と同じなら送らない（毎フレーム呼ばれるので）
	XINPUT_VIBRATION& sent = controllers_[index].vibration;
	if (vib.wLeftMotorSpeed == sent.wLeftMotorSpeed && vib.wRightMotorSpeed == sent.wRightMotorSpeed) {
		return;
	}
	if (XInputSetState(index, &vib) == ERROR_SUCCESS) {
		sent = vib; // 送れなかったら覚えない（次のフレームにまた送る）
	}
}
```

### パート C：ゲームから使う窓口（InputManager.h・InputManager.cpp）

**[InputManager.h](../../project/HTTEngine/Input/InputManager.h)**

① include に2行足す。
```cpp
#pragma once
#include <array>
#include <cstdint>
#include <optional>
```
```cpp
#include "HTTEngine/Input/XInputGamepad.h"
#include "HTTEngine/Input/GamepadVibration.h"
```

② `SetVibration`・`StopVibration` の2つを、まるごと置き換える（`GetRightTrigger` の下、`// ---- デッドゾーン設定` の上）。
```cpp
	// ---- 振動 ----
	// 頼んだ振動はフレームの終わり（WindowManager::UpdateAll の最後）にまとめて混ぜ、パッドへ送る
	// 全部止まるのは：シーンを変えたとき（Play・Stop・Restart も）。出さないのは：エディタの停止・一時停止、ゲームのポーズ、メインのウィンドウが手前に無いとき

	/// <summary>
	/// seconds 秒だけ振動させる（秒が来たら自動で止まる）。index はパッドの番号（1P が 0）
	/// <para>leftMotor：低い・ドスンと響くモーター、rightMotor：高い・ブルブル震えるモーター（0〜1）</para>
	/// <para>振動中にもう一度呼ぶと、モーターごとに強い方を出す。それぞれの振動は自分の秒が来たら消える（弱く長い振動の上に短く強い振動を重ねても、短い方が終われば長い方に戻る）</para>
	/// <para>秒は何も掛かっていない時間で数える（スロー・ヒットストップの間も同じ長さ。Time::HitStop と同じ）。エディタの一時停止・ゲームのポーズの間は止めて数えず、戻ると続きから</para>
	/// <para>ウィンドウが手前に無い間は出さない（秒は数える）。0 秒なら、このフレームだけ（毎フレーム呼んで、強さを変えながら鳴らすときに）</para>
	/// </summary>
	static void PlayVibration(float leftMotor, float rightMotor, float seconds, int index = 0);

	/// <summary>
	/// 止めるまで続く振動（StopVibration か、シーンを変えるまで）。もう一度呼ぶと置き換える
	/// <para>leftMotor：低い・ドスンと響くモーター、rightMotor：高い・ブルブル震えるモーター（0〜1）</para>
	/// <para>PlayVibration の振動とは、モーターごとに強い方を出す。止め忘れが起きやすいので、長さが決まっているなら PlayVibration を使う</para>
	/// </summary>
	static void SetVibration(float leftMotor, float rightMotor, int index = 0);

	/// <summary>
	/// 振動を止める（SetVibration の分も、PlayVibration の分も全部）
	/// </summary>
	static void StopVibration(int index = 0);

	/// <summary>
	/// 今パッドへ出している強さ（前のフレームの終わりに混ぜた値。止めている間・手前に無い間は 0。パッドがつながっていなくても混ぜた値を返す）
	/// <para>振動を画面に出して確かめるとき・振動に合わせて絵を揺らすときに</para>
	/// </summary>
	static VibrationMotors GetVibrationOutput(int index = 0);

	/// <summary>
	/// 頼まれた振動を混ぜて、パッドへ送る。WindowManager が毎フレーム（UpdateAll の最後）呼ぶ
	/// </summary>
	/// <param name="deltaTime">このフレームの秒（何も掛かっていない時間）</param>
	/// <param name="isPaused">ゲームが止まっているか（エディタの停止・一時停止、ゲームのポーズ）。止まっている間は振動を出さず、秒も数えない</param>
	static void UpdateVibration(float deltaTime, bool isPaused);

	/// <summary>
	/// 全部のパッドの振動を全部止める。シーンを変えたとき（Stop も）に SceneManager が呼ぶ。前のシーンの振動を持ち越さない
	/// </summary>
	static void ResetVibration();
```

③ private の `GetGameViewRect` の下に足し、`IsMainWindowForeground` の説明を直す。
```cpp
	static void GetGameViewRect(Vector2& topLeft, Vector2& size);
	// index 番のパッドの振動（番号が範囲の外なら nullptr）
	static GamepadVibration* FindVibration(int index);
	// メインのウィンドウが手前か（カーソルを閉じ込める・振動を出すのは、手前の間だけ）
	bool IsMainWindowForeground() const { return mainHwnd_ != nullptr && GetForegroundWindow() == mainHwnd_; }
```

④ 一番下の `gamepad_` の下に足す。
```cpp
	XInputGamepad gamepad_;  // XInput Xbox コントローラー
	std::array<GamepadVibration, XInputGamepad::kMaxControllers> vibrations_;      // パッドごとの、頼まれた振動（UpdateVibration で混ぜて gamepad_ へ送る）
	std::array<VibrationMotors, XInputGamepad::kMaxControllers> vibrationOutputs_{}; // パッドごとの、前のフレームの終わりに出した強さ（GetVibrationOutput）
```

**[InputManager.cpp](../../project/HTTEngine/Input/InputManager.cpp)**

① `---- Xbox コントローラー ----` の並びの最後、`SetVibration`・`StopVibration` の2行を置き換える（`GetRightTrigger` の下）。
```cpp
float InputManager::GetRightTrigger(int i) { return IsGamepadBlocked() ? 0.0f : GetInstance()->gamepad_.GetRightTrigger(i); }

// ---- 振動（頼みを覚えるだけ。パッドへ送るのはフレームの終わりの UpdateVibration）----
void InputManager::PlayVibration(float l, float r, float seconds, int i) {
	if (GamepadVibration* vibration = FindVibration(i)) {
		vibration->Play({l, r}, seconds);
	}
}
void InputManager::SetVibration(float l, float r, int i) {
	if (GamepadVibration* vibration = FindVibration(i)) {
		vibration->Hold({l, r});
	}
}
void InputManager::StopVibration(int i) {
	if (GamepadVibration* vibration = FindVibration(i)) {
		vibration->Clear();
	}
}
VibrationMotors InputManager::GetVibrationOutput(int i) {
	if (i < 0 || i >= XInputGamepad::kMaxControllers) {
		return {};
	}
	return GetInstance()->vibrationOutputs_[i];
}
```

② `---- トリガーのしきい値 ----` の並びの後（`// 内部ヘルパー` の大見出しの上）に足す。
```cpp
//=============================================================================
// パッドの振動
//=============================================================================
// ===== 混ぜて送る（フレームの終わり）=====
void InputManager::UpdateVibration(float deltaTime, bool isPaused) {
	InputManager* self = GetInstance();
	// メインのウィンドウが手前に無い間は出さない（キーボード・パッドを読まないのと同じ。ほかのアプリを触っている間に震えないように）
	// 秒は数える（ゲームは動いているので、戻ったときに終わっているはずの振動が残らないように）
	const bool isOutput = !isPaused && self->IsMainWindowForeground();
	for (int i = 0; i < XInputGamepad::kMaxControllers; ++i) {
		GamepadVibration& vibration = self->vibrations_[i];
		vibration.Update(isPaused ? 0.0f : deltaTime);
		const VibrationMotors motors = isOutput ? vibration.GetMotors() : VibrationMotors{};
		self->gamepad_.SetVibration(motors.left, motors.right, i); // 前に送った値と同じなら、XInput には送らない
		self->vibrationOutputs_[i] = motors;
	}
}

// ===== シーンを変えたとき =====
void InputManager::ResetVibration() {
	for (GamepadVibration& vibration : GetInstance()->vibrations_) {
		vibration.Clear();
	}
}

// ===== index 番のパッドの振動 =====
GamepadVibration* InputManager::FindVibration(int index) {
	if (index < 0 || index >= XInputGamepad::kMaxControllers) {
		return nullptr;
	}
	return &GetInstance()->vibrations_[index];
}
```
- 終了のとき（`Release` → `XInputGamepad::Finalize`）は、今までどおり `XInputGamepad` が全部のパッドを止める。

### パート D：フレームの終わりに送る・シーンを変えたら止める（WindowManager・SceneManager）

**[WindowManager.h](../../project/HTTEngine/Window/WindowManager.h)**：`UpdateCursor` の下に足す。
```cpp
	// OS のカーソルを隠すかを、メインのウィンドウへ渡す（UpdateAll の最後に呼ぶ）
	void UpdateCursor();

	// 頼まれたパッドの振動を混ぜて送る（UpdateAll の最後に呼ぶ）
	void UpdateVibration();
```

**[WindowManager.cpp](../../project/HTTEngine/Window/WindowManager.cpp)**

① include（`SceneManager.h` の下）。
```cpp
#include "HTTEngine/Scene/SceneManager.h"
#include "HTTEngine/Time/EngineTime.h"
```
② `UpdateAll` の `UpdateCursor();` の下。
```cpp
	// OS のカーソル（このフレームの Play 中かと、Script・SYSTEM の頼みがそろった後）
	UpdateCursor();
	// パッドの振動（このフレームの Script・SYSTEM・Timeline の頼みがそろった後）
	UpdateVibration();

	InputManager::SetActiveWindow(nullptr); // 入力をリセット
```
③ `UpdateCursor` の関数の下に足す。
```cpp
//=============================================================================
// パッドの振動
//=============================================================================
// 頼まれた振動を混ぜてパッドへ送る。「メインのウィンドウのシーンが Play 中でない（停止・一時停止）」か「ゲームのポーズ中」は止めておく
// 止めている間は振動を出さず、秒も数えない（戻ると続きから）。スロー・ヒットストップは見ない（振動の秒は何も掛かっていない時間で数える）
// 頼みは InputManager、Play 中かは SceneManager、ポーズは Time が持つので、ここでつなぐ（OS のカーソルと同じ）
void WindowManager::UpdateVibration() {
	if (windows_.empty()) {
		return;
	}
	const WindowSet& main = windows_[0];
	const bool isPlaying = main.sceneManager && main.sceneManager->GetPlayState() == PlayState::Playing;
	InputManager::UpdateVibration(Time::GetUnscaleDeltaTime(), !isPlaying || Time::IsGamePaused());
}
```
- 製品版（Release）は `PlayState::Playing` から始まるので、止めるのはゲームのポーズと手前でないときだけ。

**[SceneManager.cpp](../../project/HTTEngine/Scene/SceneManager.cpp)**：`ChangeScene` の `InputManager::ResetCursorRequests();` の下に足す。
```cpp
	InputManager::ResetCursorRequests();
	// パッドの振動も持ち越さない（PlayVibration・SetVibration の分も全部。実際に止まるのは、このフレームの終わり＝WindowManager::UpdateVibration）
	InputManager::ResetVibration();
	CameraSystem::ResetOutput(); // 前のシーンのカメラから補間しないように
```
- Stop を押したフレームは、`playState_` が Editing になるので、そのフレームの終わりにはもう出さない（作り直しは次のフレームの頭で、そこで全部消える）。シーンの `Initialize`・Script の `Start` で頼んだ振動は、消した後に頼むので残る。

### パート E：Timeline に「再生中か」を渡す（TimelineTrack.h・TimelineSystem.cpp）

**[TimelineTrack.h](../../project/HTTEngine/Timeline/TimelineTrack.h)**：`TimelineFrame` に1行足す。
```cpp
	bool isPreview = false;                       // エディタの停止中のプレビュー
	bool isPlaying = false;                       // 再生中か（一時停止中・最後まで行った・止まっている・プレビューは false）
	const TimelineOverrides* overrides = nullptr; // 実行中に渡した値・差し替えた対象（無ければ nullptr。プレビューも nullptr）
```

**[TimelineSystem.cpp](../../project/HTTEngine/Systems/Animation/TimelineSystem.cpp)**：`UpdateRuntime` の `frame.timeMode` の下に足す。
```cpp
	frame.timeMode = runtime.settings.timeMode;
	frame.isPlaying = (runtime.playhead.GetState() == TimelinePlayState::Playing);
	frame.overrides = FindOverrides(runtime.entity);
```
- Preset のトラックは `TimelineFrame local = frame;` で写すので、中の Timeline にも同じ値が渡る。

### パート F：振動のトラック（TimelineVibrationTrack.h・TimelineVibrationTrack.cpp。新しいファイル）

`project/HTTEngine/Timeline/Input/`（新しいフォルダ）に2つ足す。
- `HTTEngine.vcxproj`：`TimelineCameraTrack.cpp` の行の下に `<ClCompile Include="HTTEngine\Timeline\Input\TimelineVibrationTrack.cpp" />`、`TimelineCameraTrack.h` の行の下に `<ClInclude Include="HTTEngine\Timeline\Input\TimelineVibrationTrack.h" />`
- `.vcxproj.filters`：フィルタを1つ足し（`HTTEngine\Timeline\Camera` の `<Filter>` の下）、2つのファイルを `<Filter>HTTEngine\Timeline\Input</Filter>` で足す
```xml
    <Filter Include="HTTEngine\Timeline\Input">
      <UniqueIdentifier>{517a8096-3e57-4317-920c-60094d70c68f}</UniqueIdentifier>
    </Filter>
```

**TimelineVibrationTrack.h**
```cpp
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
```

**TimelineVibrationTrack.cpp**
```cpp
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
```
- `CalcWeight` は「始まり ≦ 時間 < 終わり ＋ Fade Out」の間だけ 0 より大きい（終わりちょうどは入れない）。最後まで再生した Timeline は時間が終わりで止まり、`isPlaying` も false なので鳴らない。
- 最後に Fade Out の割り算があるが、`afterEnd >= fadeOut` で先に返すので、`fadeOut` が 0 のときは割らない。

**[TimelineSystem.cpp](../../project/HTTEngine/Systems/Animation/TimelineSystem.cpp)** に登録する（エンジンの .lib の中の `TIMELINE_TRACK` はリンカに捨てられるので、ここで登録する）。

include（`TimelineCameraTrack.h` の下）：
```cpp
#include "HTTEngine/Timeline/Camera/TimelineCameraTrack.h"
#include "HTTEngine/Timeline/Input/TimelineVibrationTrack.h"
```
`Initialize` の `TimelineCameraShakeTrack` の行の下：
```cpp
	TimelineTrackRegistrar<TimelineCameraShakeTrack>("TimelineCameraShakeTrack", "指定の時間に、カメラへ衝撃を送って揺らす");
	TimelineTrackRegistrar<TimelineVibrationTrack>("TimelineVibrationTrack", "クリップの時間の間、パッドを振動させる（左右のモーターの強さ。Fade In・Fade Out で強く・弱くする）");
```

### パート G：Sandbox の確かめ（VibrationTest。Script・シーン・Timeline）

**Script**：`project/Sandbox/Source/Scripts/Input/` に2つ足す。`Sandbox.vcxproj` は `KeyConfigTest` の行の下に、`.vcxproj.filters` は `<Filter>Source\Scripts\Input</Filter>` で足す。

**VibrationTest.h**
```cpp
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
```

**VibrationTest.cpp**
```cpp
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
```

**Timeline のファイル**：`project/Sandbox/Resources/Timelines/VibrationTest.timeline`（新しいフォルダ）。エディタの Project ウィンドウで Create → Timeline から作って、Timeline ウィンドウでトラックを足してもよい（そのときは下と同じ値にする）。
- 0〜3 秒：弱く長い振動（L 0.4・R 0.1）。1.5 秒かけて強くなり、終わった後 1 秒かけて弱くなる（雄たけびのつもり）
- 1〜1.25 秒：短く強い振動（L 1.0・R 0.6）。上に重なり、終われば弱い方に戻る
- 4.5〜5 秒：高い方だけ（R 0.8）。終わった後 0.5 秒かけて弱くなる
```json
{
	"settings": {
		"length": 6.0
	},
	"tracks": [
		{
			"type": "TimelineVibrationTrack",
			"settings": {
				"name": "Vibration",
				"target": "",
				"isMuted": false,
				"gamepad": 0
			},
			"clips": [
				{
					"start": 0.0,
					"duration": 3.0,
					"left": 0.4,
					"right": 0.1,
					"fadeIn": 1.5,
					"fadeOut": 1.0
				},
				{
					"start": 1.0,
					"duration": 0.25,
					"left": 1.0,
					"right": 0.6,
					"fadeIn": 0.0,
					"fadeOut": 0.0
				},
				{
					"start": 4.5,
					"duration": 0.5,
					"left": 0.0,
					"right": 0.8,
					"fadeIn": 0.0,
					"fadeOut": 0.5
				}
			]
		}
	]
}
```

**シーン**：`project/Sandbox/Resources/scenes/VibrationTest.scene.json`。SampleScene をエディタで開いて Save As で `VibrationTest` にし、空の Entity「VibrationTest」を足して、次の2つを付ける。
- **Timeline**：Timeline に上の `VibrationTest.timeline`。**Play On Start を外す**（6 / RB で再生する）。Loop は外す。Time Mode は Game。
- **Script** の **VibrationTest**

ファイルで書くなら、SampleScene の `entities` の最後（Cube の後）にこれを足す。
```json
		{
			"id": 5,
			"name": "VibrationTest",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 0.0, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Timeline": {
					"timeline": "resources/Timelines/VibrationTest.timeline",
					"playOnStart": false,
					"loop": false,
					"speed": 1.0,
					"timeMode": "Game"
				},
				"VibrationTest": {
					"Enabled": true
				}
			}
		}
```

## 5. 確かめ方

**写しで確かめたこと（12-03）**
- Debug・Release のビルド：どちらもエラー 0。エンジンの警告も無い（出たのは Windows SDK のヘッダーの C4865 と、写しを一時フォルダに置いたための MSB8029 だけ）。
- md の新しいファイル6つ（GamepadVibration・TimelineVibrationTrack・VibrationTest の .h・.cpp）は写しと一字一句同じ。既存ファイルに足した行も全部この md に載っている。
- 起動・パッドでの確かめはまだ（下の 1〜11 を手で）。

**手で確かめること**（Sandbox の VibrationTest を Play。パッドが無くても、左上の `L`・`R` の数字で混ぜ方は分かる）
1. 1 / A：`L 0.30 R 0.10` が 3 秒出て、0 に戻る。
2. 1 / A の後すぐ 2 / B：`L 1.00 R 0.60` が 0.25 秒出て、`L 0.30 R 0.10` に戻り、1 を押してから 3 秒で 0 になる。
3. 3 / X：「（ヒットストップ中）」の間も `L 0.80 R 0.80` が出ている（0.3 秒で止まり、ヒットストップは 0.5 秒続く）。
4. 4 / Y：`0.15` が出続ける。1 / A を押すと強い方（`L 0.30`）が出て、3 秒後に `0.15` に戻る。5 / LB で全部 0。
5. 1 / A を押してすぐエディタの **Pause**：`0.00` になる。2 秒待って Pause を解くと、続きの残り（3 秒 − 押してから Pause までの秒）だけ出て止まる。
6. 1 / A を押してすぐ**ほかのアプリを手前**にする：パッドは止まる（数字は戻ったときに読む）。3 秒より後に戻ると 0。
7. 4 / Y を押して **Stop**・**Restart**：止まる。もう一度 Play しても鳴っていない。
8. 6 / RB：Timeline の 0〜1.5 秒で `L` が 0 → 0.40 へ上がり、1〜1.25 秒は `L 1.00 R 0.60`、3〜4 秒で 0.40 → 0 へ下がり、4.5 秒から `R 0.80` → 5〜5.5 秒で 0 へ。
9. 6 / RB で再生中に 3 / X：ヒットストップの間、Timeline の時間が止まり（Time Mode が Game）、その強さのまま出ている。
10. Timeline ウィンドウ：振動のクリップに `L 0.40 / R 0.10` のような名前が出て、Fade In は左上の斜め、Fade Out はクリップの右の三角で見える。停止中にシークしても震えない。
11. 本物のパッド：上の 1〜9 で、手で感じる強さが数字に合っているか。抜いて差し直した後も、次の振動がちゃんと出るか。

**ゲームのポーズ**（`Time::SetGamePaused(true)`）は、エディタの Pause と同じ所（`isPaused`）を通る。ポーズ中は Script の `Update` が呼ばれず、この Script からは戻せないので、ポーズ画面（UI Screen の Pause Game）のあるシーンで確かめる。

## 6. この後
- Reference の 11章「パッドの振動」・21章「Timeline」に書いた（この md と同じブランチ）。
- ゲーム側（TD2_2）の、ボス登場の Timeline に振動のトラックを置く・ダメージで `PlayVibration` を呼ぶ。サブモジュールを上げる。
- 要るようになったら：ポーズ中も鳴らす振動（UI のカーソルの手応え）、強さをカーブで変えるクリップ（Timeline ウィンドウのカーブの欄を、値のトラック以外でも使えるようにする）。
