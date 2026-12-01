参考：
- Unreal Engine の Ability Task（1つの能力を、何フレームも続く小さな仕事の並びで書く。仕事は自分で終われる）：https://dev.epicgames.com/documentation/unreal-engine/gameplay-ability-tasks-in-unreal-engine
- MSVC の /INCLUDE（スタティックライブラリの中で、どこからも呼ばれない .obj はリンクされない、の説明）：https://learn.microsoft.com/en-us/cpp/build/reference/include-force-symbol-references
- 前の攻撃表の md（状態マシン・攻撃部品・3つの段階）：Docs/Tasks/AttackTable.md
- 待ちの部品の md：Docs/Tasks/IdlePart.md

# 攻撃の段（AttackStep）

攻撃を「予備動作 → 攻撃 → 硬直」の3つに決めず、**段（Step）の並び**で書けるようにする。段ごとに**部品**を何個でも置け、部品は「着いたら」「掴めなかったら」で段を早く終えられる。

- **パートA 攻撃表のデータ**：攻撃の行に「通しの部品」と「段の並び」、段に「種類（Stage）・秒・部品・行き先」。フェーズの待ちの部品も並びに。表の Sample Animation を消す。前の形のファイルを読む作りは入れない（ゲームの表は、2章で一度だけ書き換える）
- **パートB 攻撃部品**：`FinishStep()`・`FailStep()`、`OnStage` → `OnStep`（通しの部品だけ）、context の `stage〜` → `step〜`。エンジンの部品 `HitboxWindow`・`PlayAnimation`
- **パートC AttackTableSystem**：段を進める・行き先へ飛ぶ。部品の中から呼ばれた Stagger を、呼び出しが終わってから効かせる
- **パートD エディタ**：Inspector に段と部品の並び・行き先の欄。Attack Table ウィンドウに今の段。部品の Clip の候補は、表を使うシーンの敵の Animator から出す
- **パートE Sandbox**：テスト用の部品4つ・テストの表とシーン（走って掴む・跳んで叩きつける）

パートは **A → B → C → D の順に写し、D まで写してから1回ビルドする**（型を変えるので、途中ではビルドが通らない）。E は D の後。

ブランチは今の `feature/AttackStage`（develop 179d08b と同じ所から）。

写しで確かめたこと：3構成（Debug・Development・Release）のビルドで自分のファイルの警告 0。写しだけの自動テスト 25 項目（前の形の読み込み 10（この時はまだ前の形を読めた。今は読む作りを消した）・保存して読み直し 4・エンジンの部品の登録 1・段の流れ 3（掴めた・空振り・6段の跳び）・部品の中の Stagger 3・Hitbox の窓 3・着地で段が終わる 1）を Release で走らせて全部合格。Development のエディタで、Inspector の段の欄と、再生中の Attack Table ウィンドウの段の表示を撮って確かめた。本物のマウスでの Add Step・Up・Down と、プレイヤーを動かしての掴む・空振りは、まだ手で確かめていない。Sample Animation を消した分（1.6）と、前の形を読む作りを消した分（1.5）は、3構成のビルドまで。2章の書き換えた表も、まだエンジンで読ませていない（JSON として正しい事だけ確かめた）。シーンの敵から候補が出るのは、まだエディタで見ていない。

## 0章 全体の形

### 0.1 何が困っていたか

- **段が3つで決まっている**：攻撃は必ず Windup → Active → Recovery。「走って → 掴んで → 投げる」「跳んで → 空中で溜めて → 撃って → 落ちる」は3つに収まらない
- **1つの部品が全部の段を持つ**：攻撃1行に部品は1つなので、OnStage・OnUpdate の中が `switch (context.stage)` になる。TD2_2 の TackleAttack・AL4_01 の Pounce がそう。段が増えるほど switch が太る
- **秒でしか段が終わらない**：「壁に着いたら止まる」「着地したら次へ」が書けないので、部品の中に `isRunning_` のような第2の状態を持ち、段の残りの時間は何もしない形になる
- **分かれ道が無い**：掴めた・掴めなかったで後の流れを変えられない
- **部品を使い回せない**：「Hitbox の窓を開ける」「アニメを流す」のような、どの攻撃でもする事を、攻撃ごとに部品の中に書く

### 0.2 作る物・直す物

| パート | ファイル | すること |
|---|---|---|
| A | `Components/Gameplay/AttackTableComponent.h` | `AttackStage` を「段の種類の目印」にする（順番は決めない）。選択肢の説明 |
| A | `AI/AttackTableManager.h`・`.cpp` | `AttackStepData`（段）・`AttackStepLink`（行き先）。攻撃の行に `parts`（通し）と `steps`、フェーズに `idleParts`。ファイルの読み書き（前の形は読まない）。`sampleAnimation` を消す |
| B | `AI/AttackPart.h`・`.cpp` | `FinishStep`・`FailStep`・`TakeStepRequest`、`OnStep`、context の `step`・`stepName`・`stepTime`・`stepDuration`・`attackTime`。同じ名前の登録は先の方 |
| B | `AI/BuiltInAttackParts.h`・`.cpp`（新しい） | エンジンの部品 `HitboxWindow`・`PlayAnimation` と、その登録 |
| B | `HTTEngine.vcxproj`・`.filters` | 上の2つを足す |
| C | `Systems/Gameplay/AttackTableSystem.h`・`.cpp` | 段を進める・行き先・頼み・怯みの後回し。GetStatus に `step`・`stepName` |
| D | `Editor/Inspector/AttackTableEditor.cpp` | 部品の並び・段の並び・行き先の欄。Clip の候補を、この表を使うシーンの敵の Animator から探す（`FindClipSource`） |
| D | `Editor/Windows/AttackTableWindow.cpp` | 今の段・待ちの部品の並び |
| D | `ECS/ComponentUI.h`・`.cpp`・`Docs/Reference/25-HitDamage.md` | Sample Animation と書いてあった説明を直す（コメント・文だけ） |
| E | `Sandbox/Source/AttackParts/`（新しい4つ） | `FaceTarget`・`DashToTarget`・`GrabTarget`・`MoveVertical` |
| E | `Sandbox/Sandbox.vcxproj`・`.filters` | 上の4つを足す |
| E | `Sandbox/Resources/AttackTables/AttackStepTest.attacktable`・`scenes/AttackStepTest.scene.json`（新しい） | テストの表とシーン |

### 0.3 使い方

攻撃表の攻撃1行はこうなる（Inspector で書く。Seconds は段の長さの上限）。

```
攻撃 "Dash Grab"
  Attack Parts（通しの部品）：FaceTarget            … 攻撃の間ずっと相手を向く
  Steps：
    1. Crouch   Windup   0.6 秒                     … 部品なし（時間だけ）
    2. Dash     Active   1.2 秒  DashToTarget       … 着いたら FinishStep → 次へ
    3. Grab     Active   1.0 秒  GrabTarget         … 届かなければ FailStep → On Fail: Step "Miss"
    4. Release  Recovery 0.6 秒                     … Next: End（攻撃を終える）
    5. Miss     Recovery 1.5 秒                     … 空振りの長い硬直

攻撃 "Jump Slam"
  Steps：
    1. Charge   Windup   0.8 秒  HitboxWindow（Shockwave・Warning）… 床に予告
    2. Rise     Windup   0.4 秒  MoveVertical（+10 m/秒）
    3. Hover    Windup   0.6 秒
    4. Fall     Active   3.0 秒  MoveVertical（−20 m/秒）           … 着地で FinishStep（3 秒は上限）
    5. Impact   Active   0.2 秒  HitboxWindow（Shockwave・Active）
    6. Land     Recovery 0.8 秒
```

部品は小さく書く。段を終えたいときに `FinishStep()`（Next の行き先へ）か `FailStep()`（On Fail の行き先へ）を呼ぶ。

```cpp
// 相手へ走る。着いたら段を終える
class DashToTarget : public AttackPart {
public:
	void OnUpdate(const AttackPartContext& context) override {
		// …相手の方へ進める…
		if (distance <= stopDistance_) {
			FinishStep(); // Seconds を待たずに次の段へ
		}
	}
};
ATTACK_PART(DashToTarget, "相手へ走る。近づいたら段を終える");
```

- **段の部品**：その段の間だけ動く（OnBegin → OnUpdate → OnEnd）。1つの段に何個でも並べられる
- **通しの部品**（Attack Parts）：攻撃の始めから終わりまで動く。段に入るたびに `OnStep` が来る。段をまたぐ演出や「攻撃の間ずっと正面の球を取る」のような設定と、その片付けに使う
- **待ちの部品**（Idle Parts）：前と同じく Selecting の間だけ。並べられるようになった
- どの部品も同じ `AttackPart`・同じ `ATTACK_PART` で書き、3か所のどこにでも置ける
- 段の種類（`AttackStage`：Windup・Active・Recovery）は**目印**。順番も数も決めない。`GetStatus().stage` で「今は硬直の段か」を見られる（反撃が入る時間など）
- エンジンの部品が2つある：`HitboxWindow`（段の間だけ子の Hitbox の窓を開ける）・`PlayAnimation`（段に入ったらアニメを名前で流す）

### 0.4 決めたこと

| 項目 | 決めたこと | 理由 |
|---|---|---|
| 攻撃の形 | **段の並び**。段ごとに部品を並べる。前の「3段＋部品1つ」は、段が3つで通しの部品が1つの攻撃として表せる | 段の数と並びを攻撃ごとに決められる。部品が1つの段の事だけを書けば、switch が要らない。Unreal の Ability Task と同じ考え（1.2） |
| 段の終わり方 | **Seconds が過ぎたら終わる**。部品は `FinishStep`・`FailStep` で**早く**終えられる。「部品が終わるまで」の段は作らない | どの段も必ず終わる（部品の書き忘れで敵が止まらない）。着くまで・着地までの段は、Seconds が上限になる（1.3） |
| 段を終える頼み | 返り値ではなく、**`FinishStep()`・`FailStep()` を呼ぶ**。効くのはそのフレームの部品の OnUpdate を全部呼んだ後 | `OnUpdate` を void のまま残せるので、今の部品（待ちの部品・通しの部品）を書き直さずに済む。OnBegin の中からも呼べる（掴めるかを入った時に調べる） |
| 頼みがぶつかった | **失敗が勝つ** | 「着いた」と「相手が消えた」が同じフレームなら、失敗の行き先の方が安全 |
| 段の行き先 | 段ごとに **Next**（時間・FinishStep）と **On Fail**（FailStep）。選べるのは「1つ下」「攻撃を終える」「名前で選んだ段」。On Fail の初めは「攻撃を終える」 | 分かれ道（掴めた・空振り）と、決まった段を飛ばす（投げた後は空振りの段へ行かない）が書ける。上の段へ戻れば繰り返しも書ける |
| 行き先の持ち方 | 段の**名前**（番号ではなく） | 段を並べ替えても行き先が変わらない。Inspector で名前を打ち換えると、同じ攻撃の行き先も一緒に付け替える |
| 段の種類（Stage） | `AttackStage` を**段ごとの目印**として残す（None・Windup・Active・Recovery） | 確認の画面・GetStatus・SyncHitbox・ゲームの判定（硬直の間だけ反撃）が「今は何の段か」を見たい。名前だけだと攻撃ごとに名前の付け方がばらばらになる |
| 部品を置く所 | **通し・段・待ち**の3か所。どれも並び | 段をまたぐ物（向き・設定と片付け）は通しに、1つの段の物は段に。前の部品は通しに置けばそのまま動く |
| 呼ぶ順番 | 毎フレーム **通し → 段**、段に入るとき **通しの OnStep → 段の OnBegin**、終わるとき **段の OnEnd → 通しの OnEnd** | 外側（通し）が先に準備し、内側（段）が先に片付ける。入れ子のスコープと同じ順 |
| 段の間の値渡し | **今回は作らない**（掴んだ相手は context.target、分かれ道は FailStep で足りる） | 要る例がまだ無い。要るときは「攻撃1回分のメモ」を context に足す（3章） |
| 部品の中からの Stagger | **部品の呼び出しが全部終わってから**効かせる（その敵の部品から呼ばれたときだけ） | 前は OnEnd の中で Stagger を呼ぶと OnEnd が2回来た。呼び出しの途中で止めると、どの部品に OnEnd を送ったかが崩れる（1.4） |
| エンジンの部品 | `HitboxWindow`・`PlayAnimation` を**エンジンに置き、Initialize で登録する** | どのゲームでもする事。ATTACK_PART はエンジンの中では使えない（1.1） |
| 同じ名前の部品 | **先に登録した方を使う**（警告を出す） | ゲームの部品は main より前、エンジンの部品は Initialize で登録するので、ゲームが勝つ。エンジンに後から同じ名前が足されても、ゲームの表の動きが変わらない |
| 前の形のファイル | **読む作りを入れない**。ゲームの表は、サブモジュールを上げるときに一度だけ新しい形に書き換える（2章に書き換えた中身を載せた） | 一度しか使わない読み方をエンジンに残さない。ゲームの master はサブモジュールを上げるまで前のエンジンを使うので、書き換えるまで影響が無い（1.5） |
| 再生中に直せる物 | 値（名前・種類・秒・行き先・部品の値）は直せる。**行・段・部品の足し引き・並べ替え・選び直しは止める** | 敵が行・段・部品の番号で実体を持っているので（前と同じ考え） |
| Clip の候補（前の Sample Animation） | **表から消す**。候補は、開いているシーンでこの表を使う敵の Animator のファイルから出す。居なければ名前を打つ欄 | ゲームが候補のためだけのアニメのファイルを読まずに済む（Release でも読んでいた）。候補が実際に流すファイルと同じになり、「候補にあるのに流れない名前」が無くなる（1.6） |

### 0.5 部品の呼ばれ方

どれも時間が進んでいるときだけ（ポーズ・時間停止・ヒットストップ・AI 停止の間は呼ばない）。

| 場面 | 通しの部品 | 段の部品 |
|---|---|---|
| 攻撃を選んだ | **OnBegin**（step は -1）→ 最初の段へ | － |
| 段に入った | **OnStep**（context.step・stepName・stage は入った段） | **OnBegin**（OnStep の後） |
| 段の途中（毎フレーム） | **OnUpdate**（先） | **OnUpdate**（後） |
| Seconds が過ぎた・FinishStep | － | **OnEnd(Finished)** → Next の行き先へ |
| FailStep | － | **OnEnd(Finished)** → On Fail の行き先へ |
| 行き先が「攻撃を終える」・一番下の段の Next | **OnEnd(Finished)**（step は -1） | （段の OnEnd の後） |
| 段が空の攻撃 | OnBegin → すぐ **OnEnd(Finished)** | － |
| 怯み・フェーズの移行・撃破・表の作り直し・敵が消えた | **OnEnd(Interrupted)**（段の後） | **OnEnd(Interrupted)** |
| 部品の中で Stagger を呼んだ | 呼んだフレームの部品を全部呼んだ後に、上の「怯み」と同じ。段は進めない | 同じ |

- 段に入ったフレームは OnBegin（と OnStep）だけ。OnUpdate は次のフレームから（前の OnStage と同じ）
- 段から段へ移るのは1フレームに1回まで（行き先が上の段へ戻っても、同じフレームに回り続けない）
- 待ちの部品は前と同じ（IdlePart.md の 0.5）。FinishStep・FailStep を呼んでも何も起きない

### 0.6 今回やらないこと

3章にまとめた（段の間の値渡し・段の中の時刻で出す出来事・Remove したときの OnEnd など）。

## 1章 解説

### 1.1 ATTACK_PART が C++ で、ゲームの .cpp に書く理由

部品の中身（走る・弾を撃つ）は動きそのものなので、コードで書くしかない（エンジンにスクリプトの言語も、ノードで組む仕組みも無い）。表のファイル（.attacktable）に書けるのは**部品の名前と値**だけで、読み込むときに「名前 → そのクラスを作る関数」の表が要る。C++ には型を名前から探す仕組み（リフレクション）が無いので、自分で表に登録する。

`ATTACK_PART(DashToTarget)` は、`inline const AttackPartRegistrar<DashToTarget> 変数(…)` という**静的な変数**を1つ作るだけ。この変数が main より前に作られるとき、コンストラクタが `AttackPartRegistry::Register` を呼ぶ。だからマクロは「書き忘れない・main に一覧を並べなくてよい」ための便利な書き方で、`Register` を直接呼んでも同じ。

**ゲームの .cpp に書く理由**はリンカ。

- ゲームの exe の .cpp は、全部が exe に入る。だから静的な変数も必ず作られて、登録が走る
- エンジンはスタティックライブラリ（.lib）。リンカは .lib の中の .obj を、**どこかから呼ばれている物だけ**取り出す。部品の .cpp は誰からも呼ばれない（呼ぶのは表の名前だけ）ので、.obj ごと捨てられ、静的な変数も作られない＝登録が走らない（参考の /INCLUDE は、それを名指しで止める設定）
- なのでエンジンの部品（`HitboxWindow`・`PlayAnimation`）は ATTACK_PART を使わず、`AttackTableSystem::Initialize` から `BuiltInAttackParts::Register()` を呼んで登録する。Initialize はエンジンが必ず呼ぶので、.obj が捨てられない

### 1.2 段の並び＋部品 にした理由（ほかの案）

| 案 | だめな所 |
|---|---|
| 段の種類を増やす（Windup2 など） | 数がいくつあっても足りない。順番が決まったままなので、分かれ道も書けない |
| 部品1つのまま、段の数だけ自由にする | 部品の中の switch は残る。部品を使い回せない |
| 攻撃を Timeline のファイルにする | Timeline は長さの決まった時間の軸。「着くまで」「着地まで」のような、終わる時刻が決まっていない段に合わない。演出の攻撃なら、Timeline を流す部品を1つの段に置けばよい |
| 状態マシン・ビヘイビアツリーを入れる | 攻撃の選び方（攻撃表）とは別の、もっと大きな仕組み。攻撃1つの中の流れには大きすぎる。将来 AI の手法として並べるときに作る |
| **段の並び＋段ごとの部品＋行き先**（今回） | 段の数・並び・分かれ道を表で決め、部品は1つの段の1つの事だけを書く。前の形は「段3つ＋通しの部品1つ」として、そのまま表せる |

Unreal の Gameplay Ability も同じ形をしている。能力（攻撃）の中で「アニメを流す」「着地を待つ」のような小さな仕事（Ability Task）を順に動かし、仕事は自分で終われる。

### 1.3 Seconds を必ず上限にする理由

「部品が終わるまで続く段」（Seconds 0 なら無限など）も作れるが、作らない。

- 部品が FinishStep を呼び忘れる・条件が満たされない（相手が壁の向こう・床が無い）と、**敵がその段で止まったまま**になる。攻撃表の AI は、ほかの所から止まったことに気づけない
- Seconds を必ず上限にすれば、どの段も必ず終わる。「着地まで」の段は、Seconds に「着地しなかったときの最長」を書く
- Seconds 0 は、前と同じ「入った次のフレームに終わる」段（一瞬の段）

### 1.4 部品の中から呼ばれた Stagger を後回しにする理由

前のコード（AttackTable.md の作り）では、`EndAttack` が「OnEnd を呼ぶ → attack を消す」の順だったので、**攻撃部品の OnEnd の中で Stagger を呼ぶと**：

1. Stagger が今の攻撃を止める → まだ attack が残っているので、同じ部品に **OnEnd(Interrupted) がもう一度**来る
2. 怯みの状態に入る
3. 呼び出しが戻ると、元の EndAttack の続きが `EnterSelecting` を呼び、**怯みが消える**

段と部品の並びが入ると、こういう「呼び出しの途中で状態が変わる」場所がもっと増える（段の部品の OnEnd・通しの部品の OnStep・並びの途中の部品 など）。全部の場所で「呼び終わったら状態を確かめる」を書くのは漏れやすい。

そこで、**その敵の部品を呼んでいる間（`partCallDepth` が 1 以上）の Stagger は、秒を覚えるだけ**にし、Update の最後（部品の呼び出しが全部終わった所）でまとめて怯ませる。

- 部品の並びの途中で止まらないので、「OnBegin を呼んだ部品には、OnEnd を必ず1回」が崩れない
- 覚えている間は段を進めない・攻撃を始めない（`pendingStagger` を見て return する）。止めるはずの攻撃の次の段に入って、すぐ止める、をしない
- Script・Timeline・ほかの敵の部品から呼んだ Stagger は、今までどおりすぐ効く（その敵の部品を呼んでいないので）
- 印の数え方は `PartCallScope`（作ると +1、消えると −1）。return がいくつあっても、数え忘れない

あわせて、段・攻撃・待ちの「始めた印」（`step`・`attack`・`isIdleBegun`）は、**OnEnd を呼ぶ前に下ろす**ようにした。後回しがあっても、2回知らせない作りを二重にしておく。

### 1.5 前の形のファイルを読まない理由

前の .attacktable は、攻撃の行に `part`・`partFields`・`windupSeconds`・`activeSeconds`・`recoverySeconds`、フェーズに `idlePart`・`idlePartFields`、表全体に `sampleAnimation` を持っていた。

前の形を読む作り（`part` を通しの部品に、3つの秒を Windup・Active・Recovery の段に置き換えて読む）は、**エンジンに入れない**。

- 使うのは、今ある AL4_01・TD2_2 の表（2つ）を一度読むときだけ。一度保存すれば要らなくなるのに、消し忘れるとずっとエンジンに残る
- ゲームはエンジンをサブモジュールで決まったコミットに留めているので、エンジンをこう変えても、ゲームの master はサブモジュールを上げるまで前のエンジンで動く。前の形の表が読めなくなるのは、サブモジュールを上げた時から
- なので、サブモジュールを上げるコミットで、表のファイルも新しい形に書き換える（2章。書き換えた中身をそのまま載せた）

書き換え方は機械的：`part`・`partFields` → `parts` に部品1つ（名前が空なら空の並び）。3つの秒 → 段 `Windup`（Windup）・`Active`（Active）・`Recovery`（Recovery）、行き先は Next と End。`idlePart`・`idlePartFields` → `idleParts` に部品1つ。`sampleAnimation` は消す。前の部品は「context.stage で分ける」書き方なので、通しの部品に置けば、OnStep が前の OnStage の代わりに同じ時に来て、同じ動きをする。

書き換えずに前の形の表を読むと、段は既定の3段（0.5・0.5・1.0）で部品は無しになり、「読む所が無い項目」の警告が出る（敵は何もしない攻撃をする）。

### 1.6 Sample Animation を消して、シーンの敵から候補を出す理由

Sample Animation は、部品の Clip の欄（`PlayAnimation` の Clip など）に名前の候補を並べるためだけの値だった。攻撃表のエディタは Project で `.attacktable` のファイルを選んだときに出るので、どの敵の表かが分からず、候補を出す元が無い。そこで表に見本のファイルを持たせていた。

よくなかった所：

- **ゲームが使わないファイルを読む**：欄は `AssetField` なので、表を読むと `AnimationManager::Load` が走る。Release のゲームでも、候補を出すためだけのアニメを読み込んでいた
- **エディタだけの値が、ゲームのデータ（`AttackTable`・表のファイル）に入る**
- **実際に流すファイルと別に選べる**：流すのは敵の Animator のファイル。Sample に違うファイルを選ぶと、候補にあるのに流れない名前を選べてしまう

直し方：候補は**開いているシーンの中で、この表を使っている敵（`AttackTableComponent` の表がこのファイル）の Animator のファイル**から出す（`FindClipSource`）。Animator の Inspector が自分のファイルの名前を出すのと同じ考えで、候補が実際に流すファイルとそろう。

- 敵がシーンに居なければ、名前を打つ欄になる（欄の上に、その事を書いた一文が出る）
- この表を使う敵が何体も居て、Animator のファイルが違えば、最初に見つけた敵の物
- 前のファイルの `sampleAnimation` は、2章の書き換えで消す

ほかの案として、見本のファイルを表ではなくエディタの設定に持つ形もある。ただ、それでも「流すファイルと別に選べる」は残るので、敵から取る方にした。

## パートA 攻撃表のデータ

### A-1 `Components/Gameplay/AttackTableComponent.h`

全体を差し替え。`AttackStage` の説明と、選択肢の説明（`EnumTips`）を足す。`EnumTips.h` の include を足す。

```cpp
#pragma once
#include <cstdint>
#include <type_traits>

#include "HTTEngine/Core/EnumTips.h"
#include "HTTEngine/ECS/Entity.h"

// 攻撃表の AI。Entityに付けるComponent（カテゴリ：Gameplay）
// 何をするかは攻撃表のファイル（.attacktable）に書く。ここは「どの表を使うか」と、ゲームから書く値だけを持つ
// タイマー・クールタイム・攻撃部品の実体は AttackTableSystem が持つ（数が表で変わるので、バイト列で写す Component には入れられない）

/// <summary>
/// AI の状態。Attacking の間だけ、攻撃の段（Step）が進む
/// </summary>
enum class AttackTableState {
	Selecting,       // 次の攻撃を選んでいる（Min Idle Seconds が過ぎるまでと、使える攻撃が無い間は、待ちの部品を動かして待つ）
	Attacking,       // 攻撃している（攻撃の行の段を、上から順に進める。段の数と並びは行ごとに違う）
	Staggered,       // 怯んでいる（AttackTableSystem::Stagger）
	PhaseTransition, // フェーズの移行中
	Defeated,        // 撃破された（ここからは動かない）
};

/// <summary>
/// 段の種類。攻撃の段ごとに選ぶ目印で、段の数と並びは決めない（予備動作が2つ続く攻撃も、硬直の無い攻撃も書ける）
/// <para>エンジンが見るのは、確認の画面・GetStatus・AttackPart::SyncHitbox だけ。ゲームは「硬直の間だけ反撃が入る」のような判定に使う</para>
/// </summary>
enum class AttackStage {
	None,     // 目印なし（攻撃していないときもこれ）
	Windup,   // 予備動作
	Active,   // 攻撃
	Recovery, // 硬直
};

// 選択肢ごとの説明（攻撃表の段の Stage の欄）
constexpr auto EnumTips(AttackStage) {
	using enum AttackStage;
	return MakeEnumTips<AttackStage>({
	    {None, "目印なし（SyncHitbox は窓を閉じる）"},
	    {Windup, "予備動作（SyncHitbox は予告の Warning）"},
	    {Active, "攻撃（SyncHitbox は当たる Active）"},
	    {Recovery, "硬直（SyncHitbox は窓を閉じる）"},
	});
}


/// <summary>
/// 攻撃表の AI を動かす設定と、ゲームから書く値
/// </summary>
struct AttackTableComponent {
	bool enabled = true;      // false の間は AI を止める（タイマーも止まる。AttackTableSystem::SetEnabled でも変えられる）
	uint32_t table = 0;       // 攻撃表（AssetType::AttackTable の番号）
	EntityRef target;         // 狙う相手。距離の条件に使う
	float healthRatio = 1.0f; // 残りの HP の割合（0〜1）。同じ Entity に Health があれば AttackTableSystem がそこから書く（無ければゲームが書く）。フェーズの切り替えと撃破はこの値で決まる
};

static_assert(std::is_trivially_copyable_v<AttackTableComponent>);
```

### A-2 `AI/AttackTableManager.h`

全体を差し替え。

- `AttackStepJump`・`AttackStepLink`・`AttackStepData` を足す
- `AttackData` から `part`・3つの秒を消し、`parts`（通し）・`steps` を足す。初めの段は `MakeDefaultAttackSteps()`（前の3段と同じ）
- `AttackPhaseData::idlePart` → `idleParts`（並び）
- `DescribeStep` を足す。`AttackStage` を使うので `AttackTableComponent.h` を include する
- `AttackTable::sampleAnimation` を消す（1.6）

```cpp
#pragma once
#include <array>
#include <vector>
#include <cstdint>
#include <string>
#include <string_view>
#include <filesystem>

#include "HTTEngine/Components/Gameplay/AttackTableComponent.h"

// 前方宣言
class ComponentUI;

constexpr size_t kMaxAttackPhases = 8; // フェーズの数の上限（攻撃ごとの「使えるフェーズ」を決まった大きさの配列で持つため）

// 全部のフェーズで使える、の配列を作る（攻撃の初期値）
constexpr std::array<bool, kMaxAttackPhases> MakeAllPhases() {
	std::array<bool, kMaxAttackPhases> phases{};
	phases.fill(true);
	return phases;
}

/// <summary>
/// 選んだ攻撃部品1つ（部品の名前と、その部品の Fields に書いた値）。攻撃の通しの部品・段の部品・フェーズの待ちの部品が使う
/// </summary>
struct AttackPartSlot {
	std::string name;          // ATTACK_PART(...) の名前（空なら部品を使わない）
	std::string fields = "{}"; // 部品の Fields に書いた値（JSON の文字）

	bool operator==(const AttackPartSlot&) const = default;
};

/// <summary>
/// 段が終わった後の行き先の決め方
/// </summary>
enum class AttackStepJump {
	Next, // 1つ下の段（一番下の段なら、攻撃を終える）
	End,  // 攻撃を終える
	Step, // 名前で選んだ段（上の段へ戻ってもよい）
};

/// <summary>
/// 段が終わった後の行き先
/// </summary>
struct AttackStepLink {
	AttackStepJump jump = AttackStepJump::Next; // 決め方
	std::string step;                           // jump が Step のときの、行き先の段の名前

	bool operator==(const AttackStepLink&) const = default;
};

/// <summary>
/// 攻撃の段1つ（「走る」「掴む」「跳ぶ」など）。攻撃は段を上から順に進める
/// </summary>
struct AttackStepData {
	std::string name = "Step";                       // 名前（確認の画面・行き先・context.stepName に使う）
	AttackStage stage = AttackStage::Active;         // 種類の目印（確認の画面・GetStatus・SyncHitbox が見る）
	float seconds = 0.5f;                            // 長さ（秒）。部品が FinishStep・FailStep を呼べば、これより早く終わる（どの段も必ずこの秒で終わる）
	std::vector<AttackPartSlot> parts;               // 段の部品（この段の間だけ動く。並びの順に呼ぶ）
	AttackStepLink next;                             // 時間が来た・部品が FinishStep を呼んだときの行き先
	AttackStepLink fail = {AttackStepJump::End, ""}; // 部品が FailStep を呼んだときの行き先

	bool operator==(const AttackStepData&) const = default;
};

// 新しい攻撃の行の段（予備動作 → 攻撃 → 硬直。今までの3段と同じ秒）
std::vector<AttackStepData> MakeDefaultAttackSteps();

/// <summary>
/// フェーズ1つ
/// </summary>
struct AttackPhaseData {
	std::string name = "Phase";            // 名前（確認の画面に出す）
	float healthThreshold = 0.5f;          // HP の割合がこの値以下になったら、このフェーズへ移る（一番上のフェーズでは使わない）
	float transitionSeconds = 2.0f;        // このフェーズへ移るときの長さ（0 なら移行の状態を飛ばす）
	float minIdleSeconds = 0.0f;           // 次の攻撃を選ぶまでの最短の秒（Selecting に入るたびに 0 から数える。0 ならすぐ選ぶ）
	std::vector<AttackPartSlot> idleParts; // 待ちの部品（Selecting の間だけ動かす。空なら何もしない）

	bool operator==(const AttackPhaseData&) const = default;
};

/// <summary>
/// 攻撃1行
/// </summary>
struct AttackData {
	std::string name = "Attack";                                       // 名前（確認の画面・RequestAttack に使う）
	float weight = 1.0f;                                               // 抽選の重み（大きいほど選ばれやすい）
	float minDistance = 0.0f;                                          // 相手との距離がこれより近いと使わない
	float maxDistance = 0.0f;                                          // 相手との距離がこれより遠いと使わない（0 なら上限なし）
	float cooldown = 0.0f;                                             // 終わってから、次に使えるようになるまでの秒
	std::array<bool, kMaxAttackPhases> usablePhases = MakeAllPhases(); // [フェーズの番号] 使えるか
	std::vector<AttackPartSlot> parts;                                 // 通しの部品（攻撃の始めから終わりまで、どの段の間も動く）
	std::vector<AttackStepData> steps = MakeDefaultAttackSteps();      // 段（上から順に進める。空なら、選ばれたフレームに終わる）

	bool operator==(const AttackData&) const = default;
};

/// <summary>
/// 攻撃表（ファイル1つの中身）。フェーズは必ず1つ以上ある
/// </summary>
struct AttackTable {
	int maxRepeat = 2; // 同じ攻撃を続けてよい回数（これを超える攻撃は、ほかに使える攻撃がある間は選ばない。0 なら制限なし）
	std::vector<AttackPhaseData> phases = {
	    {"Phase 1", 1.0f, 0.0f}
    };
	std::vector<AttackData> attacks;

	bool operator==(const AttackTable&) const = default;
};


/// <summary>
/// 攻撃表のファイル（.attacktable）を読む・持つ・保存する（PhysicMaterialManager と同じ形）
/// <para>同じファイルを選んだ敵はみんな同じ表を見るので、ファイル1つを直すと、使っている全部に効く</para>
/// <para>中身は Inspector で直す（Project ウィンドウでファイルを選ぶ → AttackTableEditor）</para>
/// </summary>
class AttackTableManager {
public:
	static constexpr std::string_view kFileExtension = ".attacktable"; // 攻撃表のファイルの拡張子

	static void Initialize();
	static void Release();

	/// <summary>
	/// ファイルを読む。同じファイルなら、前に読んだ物の番号を返す
	/// </summary>
	/// <returns>番号（1から）。読めなければ 0</returns>
	static uint32_t Load(const std::filesystem::path& filePath);

	// 番号からパスを引く（知らない番号なら空）
	static const std::string& GetPath(uint32_t handle);

	// 中身（0・知らない番号なら nullptr）。ポインタは使い捨て
	static const AttackTable* Get(uint32_t handle);

	// 中身を書き換える（Inspector から。ファイルにはまだ書かない）。書き換えるたびに版が1つ増える
	static void Set(uint32_t handle, const AttackTable& table);

	// 中身の版（AttackTableSystem が、部品の値を読み直すかを決めるのに使う）
	static uint32_t GetRevision(uint32_t handle);

	// ファイルに書く
	static bool Save(uint32_t handle);

	// 新しいファイルを、既定の中身で作る（Project ウィンドウの Create → Attack Table）。同じ名前のファイルがあれば作らない
	static bool CreateNewFile(const std::filesystem::path& filePath);

	// ===== 見せ方（Inspector とファイルの両方がこの並びを使う）=====
	// 表全体の値・フェーズ1つ・攻撃1行・段1つ。部品と段の行き先は、形が違うので別に扱う（選択肢が実行中・表の中身で決まる）
	static void DescribeTable(ComponentUI& ui, AttackTable& value);
	static void DescribePhase(ComponentUI& ui, AttackPhaseData& value, bool isFirst);
	static void DescribeAttack(ComponentUI& ui, AttackData& value, const std::vector<AttackPhaseData>& phases);
	static void DescribeStep(ComponentUI& ui, AttackStepData& value);
};
```

### A-3 `AI/AttackTableManager.cpp`

全体を差し替え。

- 部品は `{"name", "fields"}` の並び（`PartsToJson`・`TakeParts`）、行き先は `{"jump", "step"}`（`LinkToJson`・`TakeLink`）
- `RemapPartSlot` → `RemapParts`（並びの全部・段の部品も）
- `DescribeAttack` から3つの秒を消し、`DescribeStep` を足す。`magic_enum` の include を足す
- `DescribeTable` から Sample Animation の欄を消す。`Initialize` のコメントを直す

```cpp
#include "AttackTableManager.h"

#include <set>
#include <memory>
#include <format>
#include <fstream>
#include <algorithm>

#include <externals/magic_enum/magic_enum.hpp>
#include <externals/nlohmann/json.hpp>

#include "HTTEngine/Core/AssetMoveRegistry.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/ECS/ComponentSerializer.h"
#include "HTTEngine/ECS/ComponentUI.h"
#include "HTTEngine/Scene/SceneSerializer.h"
#include "HTTEngine/String/ConvertString.h"

namespace {
constexpr std::string_view kTypeName = "Attack Table"; // 警告に出す名前

/// <summary>
/// 読み込んだファイル1つ
/// </summary>
struct AttackTableAsset {
	std::string path;      // ファイル（ToPathKey の形）
	AttackTable table;     // 中身
	uint32_t revision = 0; // 中身の版（Set のたびに増える）
};

/// <summary>
/// AttackTableManager が持つ物（Initialize で作り、Release で消す）
/// </summary>
struct AttackTableStorage {
	std::vector<AttackTableAsset> assets; // 番号 - 1 番目のファイル
};
std::unique_ptr<AttackTableStorage> state;

const std::string kEmptyPath; // 知らない番号のパス

// 番号のファイル（知らない番号なら nullptr）
AttackTableAsset* Find(uint32_t handle) {
	if (state == nullptr || handle == 0 || handle > state->assets.size()) {
		return nullptr;
	}
	return &state->assets[handle - 1];
}

//=============================================================================
// JSON にする
//=============================================================================
// ファイルの形（[ ] は並び。{ } の中身は Describe〜 の項目と、部品・段・行き先のキー）
//   { "settings": {...},
//     "phases":  [{..., "idleParts": [部品]}],
//     "attacks": [{..., "parts": [部品], "steps": [{..., "parts": [部品], "next": 行き先, "fail": 行き先}]}] }
//   部品   = { "name": "DashToTarget", "fields": {...} }
//   行き先 = { "jump": "Step", "step": "Miss" }
// 部品・段・行き先は Describe の並びに入れない（部品は選択肢が実行中に決まり、値の形も部品ごとに違う。段は入れ子の並び）

// ===== 部品の並び =====
SceneJson PartsToJson(const std::vector<AttackPartSlot>& parts) {
	SceneJson json = SceneJson::array();
	for (const AttackPartSlot& slot : parts) {
		SceneJson item;
		item["name"] = slot.name;
		item["fields"] = SceneJson::parse(slot.fields, nullptr, false);
		json.push_back(std::move(item));
	}
	return json;
}

// ===== 行き先 =====
SceneJson LinkToJson(const AttackStepLink& link) {
	SceneJson json;
	json["jump"] = std::string(magic_enum::enum_name(link.jump));
	json["step"] = link.step;
	return json;
}

// ===== 段1つ =====
SceneJson StepToJson(AttackStepData step, std::set<std::string>& warnings) {
	SceneJson json;
	ComponentSerializer::WriteFields(kTypeName, [&step](ComponentUI& ui) { AttackTableManager::DescribeStep(ui, step); }, json, warnings);
	json["parts"] = PartsToJson(step.parts);
	json["next"] = LinkToJson(step.next);
	json["fail"] = LinkToJson(step.fail);
	return json;
}

// ===== 攻撃1行 =====
SceneJson AttackToJson(AttackData attack, const std::vector<AttackPhaseData>& phases, std::set<std::string>& warnings) {
	SceneJson json;
	ComponentSerializer::WriteFields(kTypeName, [&](ComponentUI& ui) { AttackTableManager::DescribeAttack(ui, attack, phases); }, json, warnings);
	json["parts"] = PartsToJson(attack.parts);
	SceneJson steps = SceneJson::array();
	for (const AttackStepData& step : attack.steps) {
		steps.push_back(StepToJson(step, warnings));
	}
	json["steps"] = std::move(steps);
	return json;
}

SceneJson ToJson(AttackTable table) {
	std::set<std::string> warnings;
	SceneJson settings;
	ComponentSerializer::WriteFields(kTypeName, [&table](ComponentUI& ui) { AttackTableManager::DescribeTable(ui, table); }, settings, warnings);

	SceneJson phases = SceneJson::array();
	for (size_t i = 0; i < table.phases.size(); ++i) {
		AttackPhaseData phase = table.phases[i];
		SceneJson item;
		ComponentSerializer::WriteFields(kTypeName, [&](ComponentUI& ui) { AttackTableManager::DescribePhase(ui, phase, i == 0); }, item, warnings);
		item["idleParts"] = PartsToJson(phase.idleParts);
		phases.push_back(std::move(item));
	}

	SceneJson attacks = SceneJson::array();
	for (const AttackData& attack : table.attacks) {
		attacks.push_back(AttackToJson(attack, table.phases, warnings));
	}

	SceneJson root = SceneJson::object();
	root["settings"] = std::move(settings);
	root["phases"] = std::move(phases);
	root["attacks"] = std::move(attacks);
	for (const std::string& warning : warnings) {
		LogManager::Warning(warning);
	}
	return root;
}

//=============================================================================
// JSON から読む
//=============================================================================
// 読んだキーは json から消す（部品・段を除いた残りを Describe の並びで読むため。残すと「読む所がない」と警告が出る）

// ===== キーを1つ取り出す（無ければ null）=====
SceneJson TakeKey(SceneJson& json, const char* key) {
	const auto found = json.find(key);
	if (found == json.end()) {
		return nullptr;
	}
	SceneJson value = std::move(*found);
	json.erase(found);
	return value;
}

// ===== 部品の並び =====
std::vector<AttackPartSlot> TakeParts(SceneJson& json, const char* key) {
	std::vector<AttackPartSlot> parts;
	const SceneJson items = TakeKey(json, key);
	if (!items.is_array()) {
		return parts;
	}
	for (const SceneJson& item : items) {
		if (!item.is_object()) {
			continue;
		}
		AttackPartSlot slot;
		if (const auto name = item.find("name"); name != item.end() && name->is_string()) {
			slot.name = name->get<std::string>();
		}
		if (const auto fields = item.find("fields"); fields != item.end() && fields->is_object()) {
			slot.fields = fields->dump();
		}
		parts.push_back(std::move(slot));
	}
	return parts;
}

// ===== 行き先（無ければ fallback のまま）=====
AttackStepLink TakeLink(SceneJson& json, const char* key, const AttackStepLink& fallback, std::set<std::string>& warnings) {
	AttackStepLink link = fallback;
	const SceneJson item = TakeKey(json, key);
	if (!item.is_object()) {
		return link;
	}
	if (const auto jump = item.find("jump"); jump != item.end() && jump->is_string()) {
		const std::string text = jump->get<std::string>();
		if (const auto value = magic_enum::enum_cast<AttackStepJump>(text)) {
			link.jump = *value;
		} else {
			warnings.insert(std::format("段の行き先 \"{}\" を知りません。{} として読みます", text, magic_enum::enum_name(link.jump)));
		}
	}
	if (const auto step = item.find("step"); step != item.end() && step->is_string()) {
		link.step = step->get<std::string>();
	}
	return link;
}

// ===== 段1つ =====
AttackStepData StepFromJson(const SceneJson& json, std::set<std::string>& warnings) {
	AttackStepData step;
	SceneJson fields = json; // 部品・行き先を除いた残りを、Describe の並びで読む
	step.parts = TakeParts(fields, "parts");
	step.next = TakeLink(fields, "next", step.next, warnings);
	step.fail = TakeLink(fields, "fail", step.fail, warnings);
	ComponentSerializer::ReadFields(kTypeName, [&step](ComponentUI& ui) { AttackTableManager::DescribeStep(ui, step); }, fields, warnings);
	return step;
}

// ===== 攻撃1行 =====
AttackData AttackFromJson(const SceneJson& json, const std::vector<AttackPhaseData>& phases, std::set<std::string>& warnings) {
	AttackData attack;
	SceneJson fields = json; // 部品・段を除いた残りを、Describe の並びで読む
	attack.parts = TakeParts(fields, "parts");
	if (const SceneJson steps = TakeKey(fields, "steps"); steps.is_array()) {
		attack.steps.clear();
		for (const SceneJson& item : steps) {
			if (item.is_object()) {
				attack.steps.push_back(StepFromJson(item, warnings));
			}
		}
	}
	ComponentSerializer::ReadFields(kTypeName, [&](ComponentUI& ui) { AttackTableManager::DescribeAttack(ui, attack, phases); }, fields, warnings);
	return attack;
}

AttackTable FromJson(const SceneJson& root, std::set<std::string>& warnings) {
	AttackTable table;
	if (const auto settings = root.find("settings"); settings != root.end()) {
		ComponentSerializer::ReadFields(kTypeName, [&table](ComponentUI& ui) { AttackTableManager::DescribeTable(ui, table); }, *settings, warnings);
	}
	// --- フェーズ（攻撃の「使えるフェーズ」が名前を見るので、先に読む）---
	if (const auto phases = root.find("phases"); phases != root.end() && phases->is_array() && !phases->empty()) {
		table.phases.clear();
		for (const SceneJson& item : *phases) {
			if (table.phases.size() >= kMaxAttackPhases) {
				warnings.insert(std::format("フェーズは {} 個までです。後ろは読みません", kMaxAttackPhases));
				break;
			}
			const bool isFirst = table.phases.empty();
			AttackPhaseData phase = isFirst ? AttackTable{}.phases.front() : AttackPhaseData{}; // 一番上のフェーズはしきい値を書かないので、表の既定の値から始める
			SceneJson fields = item; // 待ちの部品を除いた残りを、Describe の並びで読む
			phase.idleParts = TakeParts(fields, "idleParts");
			ComponentSerializer::ReadFields(kTypeName, [&](ComponentUI& ui) { AttackTableManager::DescribePhase(ui, phase, isFirst); }, fields, warnings);
			table.phases.push_back(std::move(phase));
		}
	}
	// --- 攻撃 ---
	if (const auto attacks = root.find("attacks"); attacks != root.end() && attacks->is_array()) {
		for (const SceneJson& item : *attacks) {
			table.attacks.push_back(AttackFromJson(item, table.phases, warnings));
		}
	}
	return table;
}

// ファイルに書く（前のファイルは .bak として1つ残る）
bool WriteFile(const std::string& path, const AttackTable& table) {
	if (!SceneSerializer::WriteFile(path, ToJson(table))) {
		LogManager::Error(std::format("攻撃表を保存できませんでした: {}", path));
		return false;
	}
	return true;
}

//=============================================================================
// 名前を変えた・動かしたファイル
//=============================================================================
// ===== 部品の値の中のパス =====
// 部品の Fields にアセット（Prefab など）があると、値の JSON の文字にパスが入っている。1つでも書き換えたら true
bool RemapParts(std::vector<AttackPartSlot>& parts, const MovedPath& moved) {
	bool isChanged = false;
	for (AttackPartSlot& slot : parts) {
		SceneJson fields = SceneJson::parse(slot.fields, nullptr, false);
		if (fields.is_discarded() || !SceneSerializer::RemapPaths(fields, moved)) {
			continue;
		}
		slot.fields = fields.dump();
		isChanged = true;
	}
	return isChanged;
}

// ===== 覚えているパスを付け替える（番号はそのまま。保存は新しいパスへ）=====
void OnAssetMoved(const MovedPath& moved) {
	if (state == nullptr) {
		return;
	}
	for (AttackTableAsset& asset : state->assets) {
		moved.Apply(asset.path);
		// --- 部品の値（フェーズの待ちの部品・攻撃の通しの部品・段の部品）---
		bool isChanged = false;
		for (AttackPhaseData& phase : asset.table.phases) {
			isChanged |= RemapParts(phase.idleParts, moved);
		}
		for (AttackData& attack : asset.table.attacks) {
			isChanged |= RemapParts(attack.parts, moved);
			for (AttackStepData& step : attack.steps) {
				isChanged |= RemapParts(step.parts, moved);
			}
		}
		if (isChanged) {
			++asset.revision; // 版を上げて、AttackTableSystem に部品の値を読み直させる
		}
	}
}
} // namespace


//=============================================================================
// 新しい攻撃の行の段
//=============================================================================
std::vector<AttackStepData> MakeDefaultAttackSteps() {
	std::vector<AttackStepData> steps(3);
	steps[0].name = "Windup";
	steps[0].stage = AttackStage::Windup;
	steps[0].seconds = 0.5f;
	steps[1].name = "Active";
	steps[1].stage = AttackStage::Active;
	steps[1].seconds = 0.5f;
	steps[2].name = "Recovery";
	steps[2].stage = AttackStage::Recovery;
	steps[2].seconds = 1.0f;
	return steps;
}


//=============================================================================
// 初期化 / 解放
//=============================================================================
void AttackTableManager::Initialize() {
	HTT_ASSERT_MSG(state == nullptr, "Initialize()が2回以上呼ばれています");
	state = std::make_unique<AttackTableStorage>();
	AssetMoveRegistry::AddListener(&OnAssetMoved);
	AssetMoveRegistry::AddReferenceFileType(kFileExtension); // 部品の値にパスを書く（Prefab など）
}

void AttackTableManager::Release() { state.reset(); }

//=============================================================================
// 読み込み
//=============================================================================
uint32_t AttackTableManager::Load(const std::filesystem::path& filePath) {
	HTT_ASSERT_MSG(state != nullptr, "AttackTableManager::Initialize()を先に呼んでください");
	// --- 読み込み済みなら、同じ番号を返す ---
	const std::string key = ToPathKey(filePath);
	const auto cached = std::ranges::find(state->assets, key, &AttackTableAsset::path);
	if (cached != state->assets.end()) {
		return static_cast<uint32_t>(cached - state->assets.begin()) + 1;
	}
	// --- ファイルから読む（ファイルに無い項目は、既定の値のまま）---
	std::ifstream stream(filePath);
	if (!stream) {
		LogManager::Warning(std::format("攻撃表のファイルを開けませんでした: {}", key));
		return 0;
	}
	const SceneJson json = SceneJson::parse(stream, nullptr, false); // false: 壊れていても例外を投げず、discarded を返す
	if (json.is_discarded() || !json.is_object()) {
		LogManager::Error(std::format("攻撃表のファイルが壊れています: {}", key));
		return 0;
	}
	std::set<std::string> warnings;
	AttackTable table = FromJson(json, warnings);
	for (const std::string& warning : warnings) {
		LogManager::Warning(std::format("{}: {}", key, warning));
	}
	state->assets.push_back({key, std::move(table)});
	const uint32_t handle = static_cast<uint32_t>(state->assets.size());
	LogManager::Log(std::format("Loaded attack table: {} -> {}", key, handle));
	return handle;
}

const std::string& AttackTableManager::GetPath(uint32_t handle) {
	const AttackTableAsset* asset = Find(handle);
	return (asset != nullptr) ? asset->path : kEmptyPath;
}

const AttackTable* AttackTableManager::Get(uint32_t handle) {
	const AttackTableAsset* asset = Find(handle);
	return (asset != nullptr) ? &asset->table : nullptr;
}

//=============================================================================
// 書き換え・保存
//=============================================================================
void AttackTableManager::Set(uint32_t handle, const AttackTable& table) {
	AttackTableAsset* asset = Find(handle);
	if (asset == nullptr) {
		return;
	}
	asset->table = table;
	++asset->revision;
}

uint32_t AttackTableManager::GetRevision(uint32_t handle) {
	const AttackTableAsset* asset = Find(handle);
	return (asset != nullptr) ? asset->revision : 0;
}

bool AttackTableManager::Save(uint32_t handle) {
	const AttackTableAsset* asset = Find(handle);
	return (asset != nullptr) && WriteFile(asset->path, asset->table);
}

bool AttackTableManager::CreateNewFile(const std::filesystem::path& filePath) {
	std::error_code error;
	if (std::filesystem::exists(filePath, error)) {
		return false; // 上書きしない
	}
	return WriteFile(ToUtf8(filePath), AttackTable{});
}

//=============================================================================
// 見せ方（Inspector とファイル）
//=============================================================================
// ===== 表全体 =====
void AttackTableManager::DescribeTable(ComponentUI& ui, AttackTable& value) {
	ui.Field("Max Repeat###maxRepeat", value.maxRepeat, AtLeast(0.0f).Tip("同じ攻撃を続けてよい回数。これを超える攻撃は、ほかに使える攻撃がある間は選ばない（0 なら制限なし）"));
}

// ===== フェーズ1つ =====
void AttackTableManager::DescribePhase(ComponentUI& ui, AttackPhaseData& value, bool isFirst) {
	ui.Field("Name###name", value.name);
	// 一番上のフェーズは最初から入っているので、しきい値も移行の長さも使わない（保存もしない）
	if (!isFirst) {
		ui.Field("HP Threshold###healthThreshold", value.healthThreshold, Range(0.0f, 1.0f).Tip("HP の割合がこの値以下になったら、このフェーズへ移る（0.5 で 50%）"));
		ui.Field("Transition Seconds###transitionSeconds", value.transitionSeconds, AtLeast(0.0f).Tip("このフェーズへ移るときの長さ（秒）。0 なら移行の状態を飛ばす"));
	}
	ui.Field("Min Idle Seconds###minIdleSeconds", value.minIdleSeconds,
	         AtLeast(0.0f).Tip("次の攻撃を選ぶまでの最短の秒。攻撃の後・怯みの後・フェーズの移行の後・始めに、Selecting に入るたびに 0 から数える（0 ならすぐ選ぶ。RequestAttack は待たない）"));
}

// ===== 攻撃1行 =====
// 通しの部品と段は、AttackTableEditor が別に描く
void AttackTableManager::DescribeAttack(ComponentUI& ui, AttackData& value, const std::vector<AttackPhaseData>& phases) {
	ui.Field("Name###name", value.name);
	ui.Field("Weight###weight", value.weight, AtLeast(0.0f).Tip("抽選の重み（大きいほど選ばれやすい。0 なら RequestAttack でしか出ない）"));
	ui.Field("Min Distance###minDistance", value.minDistance, AtLeast(0.0f).Tip("相手との距離がこれより近いと使わない"));
	ui.Field("Max Distance###maxDistance", value.maxDistance, AtLeast(0.0f).Tip("相手との距離がこれより遠いと使わない（0 なら上限なし）"));
	ui.Field("Cooldown###cooldown", value.cooldown, AtLeast(0.0f).Tip("攻撃が終わってから、次に使えるようになるまでの秒"));
	// --- 使えるフェーズ（今あるフェーズの分だけ。ファイルの項目の名前は phase0, phase1, ... ）---
	ui.Separator("Usable Phases");
	for (size_t i = 0; i < phases.size() && i < kMaxAttackPhases; ++i) {
		const std::string label = std::format("{}###phase{}", phases[i].name, i);
		ui.Field(label.c_str(), value.usablePhases[i]);
	}
}

// ===== 段1つ =====
// 段の部品と行き先は、AttackTableEditor が別に描く
void AttackTableManager::DescribeStep(ComponentUI& ui, AttackStepData& value) {
	ui.Field("Name###name", value.name, Tip("段の名前（行き先・確認の画面・context.stepName に使う。同じ攻撃の中で同じ名前にしない）"));
	ui.Field("Stage###stage", value.stage, Tip("種類の目印（確認の画面・GetStatus・SyncHitbox が見る。並びの順番は決めない）"));
	ui.Field("Seconds###seconds", value.seconds, AtLeast(0.0f).Tip("段の長さ（秒）。部品が FinishStep・FailStep を呼べば、これより早く終わる（着くまで・着地までの段も、ここが長さの上限）"));
}
```

## パートB 攻撃部品

### B-1 `AI/AttackPart.h`

全体を差し替え。

- context：`stage` は「今の段の種類」。`stageTime`・`stageDuration`・`GetStageProgress` → `stepTime`・`stepDuration`・`GetStepProgress`。`step`・`stepName`・`attackTime` を足す
- `AttackStepRequest`、`FinishStep()`・`FailStep()`（protected）・`TakeStepRequest()`
- `OnStage` → `OnStep`（通しの部品だけに来る）
- `AttackPartRegistrar::Create` を public に（エンジンの部品の登録に使う）

```cpp
#pragma once
#include <vector>
#include <memory>
#include <string>
#include <string_view>
#include <algorithm>
#include <type_traits>

#include "HTTEngine/Components/Gameplay/AttackTableComponent.h"
#include "HTTEngine/ECS/GameComponent.h"
#include "HTTEngine/ECS/GameObject.h"

// 敵の攻撃の中身（攻撃部品）を書くための基底クラス。ゲーム側はこのヘッダ1つをインクルードする
//
//   // DashToTarget.cpp
//   class DashToTarget : public AttackPart {
//   public:
//       void OnUpdate(const AttackPartContext& context) override; // 相手へ走る。近づいたら FinishStep()
//       void Fields(ComponentUI& ui) override { ui.Field("Speed", speed_); } // 攻撃表に出す・保存する値
//   private:
//       float speed_ = 20.0f;
//   };
//   ATTACK_PART(DashToTarget, "相手へ走る。近づいたら段を終える"); // これで攻撃表の部品の一覧に出る（説明は省略できる）
//
// 部品は、攻撃表の3か所に置ける。どこに置いても、呼ばれ方は OnBegin → OnUpdate を毎フレーム → OnEnd
//   段の部品    ：攻撃の段（「走る」「掴む」など）1つの間だけ動く。1つの段に何個でも並べられる
//   通しの部品  ：攻撃の始めから終わりまで、どの段の間も動く（段をまたぐ演出・片付け。段に入るたびに OnStep も来る）
//   待ちの部品  ：フェーズの Idle Part。攻撃を選ぶまでの Selecting の間だけ動く
// 実体は置いた所1つにつき1つ（敵1体ごと）できるので、メンバ変数に途中の値を持ってよい。前に使ったときの値が残るので、OnBegin で初めに戻す
//
// 段は、Seconds が過ぎたら終わる。部品が FinishStep()・FailStep() を呼べば、それより早く終わる（着いたら・掴めなかったら など）


/// <summary>
/// 攻撃部品に渡す今の様子
/// </summary>
struct AttackPartContext {
	GameObject self;                                      // 自分（この敵）
	GameObject target;                                    // 狙う相手（居なければ if (context.target) が false）
	AttackTableState state = AttackTableState::Selecting; // 今の状態（段の部品・通しの部品は Attacking、待ちの部品は Selecting）
	// 段の外（待ちの部品と、通しの部品の OnBegin・OnEnd）では、stage は None・step は -1・stepName は空
	AttackStage stage = AttackStage::None;                // 今の段の種類
	int step = -1;                                        // 今の段の番号（0 から）
	std::string_view stepName;                            // 今の段の名前（表の中を指すので、呼ばれた関数の中だけで使う）
	float stepTime = 0.0f;                                // 今の段に入ってからの秒（待ちの部品は Selecting に入ってからの秒）
	float stepDuration = 0.0f;                            // 今の段の Seconds（待ちの部品はフェーズの Min Idle Seconds。通しの部品の OnBegin では 0）
	float attackTime = 0.0f;                              // 攻撃が始まってからの秒（待ちの部品は 0）
	float deltaTime = 0.0f;                               // このフレームの秒（スローが掛かった物）
	int phase = 0;                                        // 今のフェーズ（0 から）

	// 今の段がどこまで進んだか（0〜1）
	float GetStepProgress() const { return (stepDuration > 0.0f) ? (std::min)(stepTime / stepDuration, 1.0f) : 1.0f; }
};

/// <summary>
/// 部品の終わり方
/// </summary>
enum class AttackPartEnd {
	Finished,    // 置いた所が終わった（段の部品は段が、通しの部品は攻撃が終わった。待ちの部品は、攻撃を選んだ）
	Interrupted, // 途中で止められた（怯み・フェーズの移行・撃破・表の作り直し・敵が消えた）
};

/// <summary>
/// 部品から段への頼み（FinishStep・FailStep で出す）
/// </summary>
enum class AttackStepRequest {
	None,   // 頼みなし（Seconds が過ぎるまで続ける）
	Finish, // 今の段を終えて、Next の行き先へ
	Fail,   // 今の段を終えて、On Fail の行き先へ
};


/// <summary>
/// 攻撃部品。継承して、使う関数だけ override する
/// <para>呼ばれるのは時間が進んでいるときだけ（ポーズ・時間停止・ヒットストップ・AI 停止の間は呼ばれない）</para>
/// <para>攻撃の順番：①通しの部品の OnBegin ②段ごとに「通しの部品の OnStep → 段の部品の OnBegin」
/// ③毎フレーム「通しの部品の OnUpdate → 段の部品の OnUpdate」④段が終わったら段の部品の OnEnd、次の段へ ⑤最後に通しの部品の OnEnd</para>
/// <para>部品の中から AttackTableSystem::Stagger を呼んでも、怯むのは部品の呼び出しが全部終わってから（呼び出しの途中で部品が消えないように）</para>
/// </summary>
class AttackPart {
public:
	virtual ~AttackPart() = default;

	virtual void OnBegin(const AttackPartContext& /*context*/) {}                         // 置いた所が始まった（段の部品は段、通しの部品は攻撃、待ちの部品は Selecting）
	virtual void OnStep(const AttackPartContext& /*context*/) {}                          // 通しの部品だけ：段に入った（最初の段も。context.step・stage で分ける）
	virtual void OnUpdate(const AttackPartContext& /*context*/) {}                        // 毎フレーム
	virtual void OnEnd(const AttackPartContext& /*context*/, AttackPartEnd /*reason*/) {} // 終わった（途中で止められたときも、OnBegin を呼んだ部品には必ず呼ばれる）

	// 攻撃表に出す・保存する値（書き方は Script::Fields と同じ）。置いた所ごとに別の値を持てる
	// 表はシーンの外のファイルなので、Entity への参照（EntityRef・GameObject）は書けない。Prefab は AssetField で書ける
	virtual void Fields(ComponentUI& /*ui*/) {}

	// 最後に出された頼みを返して、頼みなしに戻す（AttackTableSystem が呼ぶ。ゲームからは呼ばない）
	AttackStepRequest TakeStepRequest();

protected:
	// 今の段を終えて、Next の行き先へ進む（Seconds を待たない）。段の部品・通しの部品から呼ぶ（待ちの部品では何も起きない）
	// 効くのは、そのフレームの部品の OnUpdate を全部呼んだ後（OnBegin・OnStep で呼べば、次の OnUpdate の後）
	void FinishStep();
	// 今の段を失敗で終えて、On Fail の行き先へ進む。同じフレームに FinishStep もあれば、こちらが勝つ
	void FailStep();

	/// <summary>
	/// Hitbox の窓を、今の段の種類に合わせる（通しの部品の OnStep で呼ぶ）。攻撃表と Hitbox はお互いを知らないので、つなぐのは攻撃部品
	/// <para>Windup → Warning（予告。段の残りの秒）、Active → Active（新しい攻撃の回。段の残りの秒）、Recovery・None → Off。OnEnd でも呼ぶか HitSystem::Deactivate で閉じる</para>
	/// <para>段の部品で窓を開けるなら、エンジンの部品 HitboxWindow を段に置けばよい（コードを書かずに済む）</para>
	/// </summary>
	static void SyncHitbox(GameObject hitbox, const AttackPartContext& context);

private:
	AttackStepRequest stepRequest_ = AttackStepRequest::None; // 出された頼み（TakeStepRequest で読むまで残る）
};


/// <summary>
/// 攻撃部品の種類の表（名前 → 作り方）。ATTACK_PART(...) とエンジンの部品（BuiltInAttackParts）が登録する
/// </summary>
class AttackPartRegistry {
public:
	using CreateFunction = std::unique_ptr<AttackPart> (*)();

	// 登録する（同じ名前がもうあれば、警告を出して先の方を残す）
	static void Register(const char* name, CreateFunction create, const char* description);
	// 名前から作る（知らない名前なら nullptr）
	static std::unique_ptr<AttackPart> Create(std::string_view name);
	// 名前の一覧（名前の順。攻撃表の部品の選択肢）
	static std::vector<std::string> GetNames();
	// 説明（ATTACK_PART(...) の2つ目。知らない名前・書いていなければ空）
	static const std::string& GetDescription(std::string_view name);
};



/// <summary>
/// ATTACK_PART(...) が1つ作る物。作られたときに表へ登録する
/// </summary>
template<class T>
class AttackPartRegistrar {
	static_assert(std::is_base_of_v<AttackPart, T>, "ATTACK_PART(...) に書けるのは、AttackPart を継承したクラスだけです");
	static_assert(std::is_default_constructible_v<T>, "攻撃部品は引数の無いコンストラクタで作れるようにしてください（エンジンが名前から作るため）");

public:
	AttackPartRegistrar(const char* name, const char* description) { AttackPartRegistry::Register(name, &Create, description); }

	// 作り方（エンジンの部品を Initialize で登録するときにも使う）
	static std::unique_ptr<AttackPart> Create() { return std::make_unique<T>(); }
};


/// <summary>
/// 攻撃部品を登録する。ゲームの .cpp に ATTACK_PART(クラス名); か ATTACK_PART(クラス名, "説明"); と1行書く
/// <para>クラス名がそのまま、攻撃表の部品の名前になる（変えると、前に保存した表は読めなくなる）。説明は部品の欄に出る</para>
/// <para>エンジン（スタティックライブラリ）の中では使えない（どこからも呼ばれない .obj はリンカに捨てられ、登録が走らない）。エンジンの部品は BuiltInAttackParts.cpp で登録する</para>
/// </summary>
// "" __VA_ARGS__ は、説明を書かなければ ""、書けば "" "説明" ＝ "説明"（並んだ文字列はつながる。SCRIPT と同じ）
#define ATTACK_PART(Type, ...) inline const AttackPartRegistrar<Type> attackPartRegistrarOf_##Type(#Type, "" __VA_ARGS__)
```

### B-2 `AI/AttackPart.cpp`

全体を差し替え。`Register` は同じ名前なら先の方を残す。頼みの3つの関数を足す。`SyncHitbox` は段の残りの秒で。

```cpp
#include "AttackPart.h"

#include <format>
#include <map>

#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Systems/Combat/HitSystem.h"

namespace {
// 表の1行
struct PartEntry {
	AttackPartRegistry::CreateFunction create; // 作り方
	std::string description;                   // 部品の欄に出す説明
};

// 名前 → 作り方と説明 の表
// ATTACK_PART は main より前に登録するので、ふつうの static 変数だと表の方がまだ作られていないことがある。関数の中の static にする（REGISTER_SCENE と同じ）
std::map<std::string, PartEntry, std::less<>>& PartTable() {
	static std::map<std::string, PartEntry, std::less<>> table;
	return table;
}
} // namespace


//=============================================================================
// 登録・作る
//=============================================================================
void AttackPartRegistry::Register(const char* name, CreateFunction create, const char* description) {
	// 同じ名前は先に登録した方を使う（ゲームの部品は main より前、エンジンの部品は Initialize で登録するので、ゲームの部品が勝つ）
	// 先の方を残すのは、エンジンに後から同じ名前の部品が足されても、ゲームの表の動きが変わらないようにするため
	if (PartTable().contains(name)) {
		LogManager::Warning(std::format("攻撃部品 \"{}\" はもう登録されています。先に登録した方（ゲームの部品）を使います", name));
		return;
	}
	PartTable()[name] = {create, description};
}

std::unique_ptr<AttackPart> AttackPartRegistry::Create(std::string_view name) {
	const auto found = PartTable().find(name);
	return (found != PartTable().end()) ? found->second.create() : nullptr;
}

std::vector<std::string> AttackPartRegistry::GetNames() {
	std::vector<std::string> names;
	names.reserve(PartTable().size());
	for (const auto& [name, entry] : PartTable()) {
		names.push_back(name);
	}
	return names;
}

const std::string& AttackPartRegistry::GetDescription(std::string_view name) {
	static const std::string kEmpty; // 見つからないときに返す空文字（参照で返すので static にする）
	const auto found = PartTable().find(name);
	return (found != PartTable().end()) ? found->second.description : kEmpty;
}


//=============================================================================
// 段への頼み
//=============================================================================
// ===== 頼みを読む（読んだら無しに戻す）=====
AttackStepRequest AttackPart::TakeStepRequest() {
	const AttackStepRequest request = stepRequest_;
	stepRequest_ = AttackStepRequest::None;
	return request;
}

// ===== 段を終える =====
void AttackPart::FinishStep() {
	// 同じフレームに FailStep も呼んでいたら、失敗の方を残す
	if (stepRequest_ != AttackStepRequest::Fail) {
		stepRequest_ = AttackStepRequest::Finish;
	}
}

// ===== 段を失敗で終える =====
void AttackPart::FailStep() { stepRequest_ = AttackStepRequest::Fail; }


//=============================================================================
// 攻撃部品の道具
//=============================================================================
// ===== Hitbox の窓を、今の段の種類に合わせる =====
void AttackPart::SyncHitbox(GameObject hitbox, const AttackPartContext& context) {
	const float remaining = (std::max)(context.stepDuration - context.stepTime, 0.0f); // 今の段の残りの秒
	switch (context.stage) {
	case AttackStage::Windup:
		HitSystem::Warn(hitbox.handle, remaining); // 予告。Active へは、攻撃の段に入ったときに進める（AI が止められている間に、勝手に当たらないように）
		break;
	case AttackStage::Active:
		HitSystem::Activate(hitbox.handle, remaining); // 新しい攻撃の回。段の長さが過ぎたら、Hitbox の方でも閉じる
		break;
	case AttackStage::Recovery:
	case AttackStage::None:
		HitSystem::Deactivate(hitbox.handle);
		break;
	}
}
```

### B-3 `AI/BuiltInAttackParts.h`（新しい）

```cpp
#pragma once

// エンジンが持つ攻撃部品（どのゲームでも使う、段の部品）
//   HitboxWindow  ：段の間だけ、子の Hitbox の窓を開ける（予告か当たり）
//   PlayAnimation ：段に入ったら、アニメーションを名前で流す
//
// エンジンはスタティックライブラリなので、ATTACK_PART(...) で登録できない（どこからも呼ばれない .obj はリンカに捨てられ、登録が走らない）
// そのため AttackTableSystem::Initialize から、この関数で登録する

namespace BuiltInAttackParts {
// エンジンの部品を AttackPartRegistry へ登録する（AttackTableSystem::Initialize から1回だけ呼ぶ）
void Register();
} // namespace BuiltInAttackParts
```

### B-4 `AI/BuiltInAttackParts.cpp`（新しい）

- `HitboxWindow`：OnBegin で子を探して窓を開け（段の Seconds で、Hitbox の方でも閉じる）、OnEnd で閉じる。AI を止めている間に開けっぱなしにならない。通しの部品に置くと、OnBegin の時は段の外（stepDuration が 0＝閉じる時刻なし）なので、攻撃の間ずっと開けて、攻撃の終わりに閉じる
- `PlayAnimation`：OnBegin で流す。ループしないアニメは `Restart` も呼ぶ（前の段と同じ名前でも頭から）
- クラスは無名の名前空間に入れる（ゲームの同じ名前のクラスとぶつからない）。登録の名前は文字で渡す

```cpp
#include "BuiltInAttackParts.h"

#include <format>
#include <string>

#include "HTTEngine/AI/AttackPart.h"
#include "HTTEngine/Components/Animation/AnimatorComponent.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Systems/Animation/AnimationSystem.h"
#include "HTTEngine/Systems/Combat/HitSystem.h"

namespace {
//=============================================================================
// HitboxWindow（段の間だけ、子の Hitbox の窓を開ける）
//=============================================================================
/// <summary>
/// 開ける窓の種類
/// </summary>
enum class HitboxWindowKind {
	Warning, // 予告（当たらない。Hitbox Telegraph があれば床に形を塗る）
	Active,  // 当たる（段に入るたびに新しい攻撃の回）
};

// 選択肢ごとの説明（Inspector で選択肢にマウスを乗せると出る）
constexpr auto EnumTips(HitboxWindowKind) {
	using enum HitboxWindowKind;
	return MakeEnumTips<HitboxWindowKind>({
	    {Warning, "予告（当たらない。Hitbox Telegraph があれば床に形を塗る）"},
	    {Active, "当たる（段に入るたびに新しい攻撃の回＝前に当てた相手にも、また当たる）"},
	});
}

class HitboxWindow : public AttackPart {
public:
	// ===== 段に入った：窓を開ける（段の Seconds が過ぎたら、Hitbox の方でも閉じる）=====
	void OnBegin(const AttackPartContext& context) override {
		hitbox_ = context.self.FindChild(child_);
		if (!hitbox_) {
			LogManager::Warning(std::format("HitboxWindow：子に \"{}\" がありません（段 \"{}\"）", child_, context.stepName));
			return;
		}
		switch (kind_) {
		case HitboxWindowKind::Warning:
			HitSystem::Warn(hitbox_.handle, context.stepDuration);
			break;
		case HitboxWindowKind::Active:
			HitSystem::Activate(hitbox_.handle, context.stepDuration);
			break;
		}
	}

	// ===== 段が終わった（止められたときも）：窓を閉じる =====
	void OnEnd(const AttackPartContext& /*context*/, AttackPartEnd /*reason*/) override {
		if (hitbox_) {
			HitSystem::Deactivate(hitbox_.handle);
		}
		hitbox_ = GameObject{};
	}

	void Fields(ComponentUI& ui) override {
		ui.Field("Child", child_, Tip("窓を開ける Hitbox の Entity の名前（自分の子。孫は探さない）"));
		ui.Field("Window", kind_, Tip("開ける窓の種類。予告の段と当たる段に1つずつ置くと、予告 → 当たり の順になる"));
	}

private:
	// ===== 攻撃表で変える値 =====
	std::string child_ = "Hitbox";                     // Hitbox の Entity の名前
	HitboxWindowKind kind_ = HitboxWindowKind::Active; // 開ける窓の種類

	// ===== 実行中だけの値 =====
	GameObject hitbox_; // 窓を開けた Hitbox（OnEnd で閉じる）
};


//=============================================================================
// PlayAnimation（段に入ったら、アニメーションを名前で流す）
//=============================================================================
class PlayAnimation : public AttackPart {
public:
	// ===== 段に入った：流す =====
	void OnBegin(const AttackPartContext& context) override {
		if (clip_.Empty()) {
			return;
		}
		const Handle<Entity> self = context.self.handle;
		const std::string_view clip = clip_.View();
		const float speed = fitToStep_ ? AnimationSystem::CalcSpeedToFit(self, clip, context.stepDuration) : speed_;
		AnimationSystem::Play(self, clip, loop_, speed);
		// ループしないアニメは、前の段・前の攻撃と同じ名前でも頭から流す（Play は同じ名前が流れていると、速さしか変えない）
		if (!loop_) {
			AnimationSystem::Restart(self);
		}
	}

	void Fields(ComponentUI& ui) override {
		ui.ClipField("Clip", clip_, Tip("流すアニメーションの名前（自分の Animator のファイルの中の名前。候補は、この攻撃表を使う敵がシーンに居れば、その Animator から出る）"));
		ui.Field("Loop", loop_, Tip("ループする（走る・溜める など、段の長さが決まっていない動き）"));
		ui.Field("Fit To Step", fitToStep_, Tip("段の Seconds で、ちょうど1回流しきる速さにする（Speed は使わない）"));
		ui.BeginDisabled(fitToStep_);
		ui.Field("Speed", speed_, AtLeast(0.0f).Tip("流す速さ（1 で等速）"));
		ui.EndDisabled();
	}

private:
	// ===== 攻撃表で変える値 =====
	AnimationClipName clip_; // 流すアニメーションの名前
	bool loop_ = false;      // ループするか
	bool fitToStep_ = true;  // 段の長さに合わせるか
	float speed_ = 1.0f;     // 合わせないときの速さ
};
} // namespace


//=============================================================================
// 登録
//=============================================================================
void BuiltInAttackParts::Register() {
	AttackPartRegistry::Register("HitboxWindow", &AttackPartRegistrar<HitboxWindow>::Create, "段の間だけ、子の Hitbox の窓を開ける（予告か当たり。段が終わったら閉じる）");
	AttackPartRegistry::Register("PlayAnimation", &AttackPartRegistrar<PlayAnimation>::Create, "段に入ったら、アニメーションを名前で流す（段の長さに合わせられる）");
}
```

### B-5 `HTTEngine.vcxproj`・`HTTEngine.vcxproj.filters`

`AttackPart` の行の下に足す（Visual Studio の「既存の項目を追加」で AI フォルダに足してもよい）。

`HTTEngine.vcxproj`：

```xml
    <ClCompile Include="HTTEngine\AI\AttackPart.cpp" />
    <ClCompile Include="HTTEngine\AI\BuiltInAttackParts.cpp" />
```

```xml
    <ClInclude Include="HTTEngine\AI\AttackPart.h" />
    <ClInclude Include="HTTEngine\AI\BuiltInAttackParts.h" />
```

`HTTEngine.vcxproj.filters`：

```xml
    <ClCompile Include="HTTEngine\AI\BuiltInAttackParts.cpp">
      <Filter>HTTEngine\AI</Filter>
    </ClCompile>
```

```xml
    <ClInclude Include="HTTEngine\AI\BuiltInAttackParts.h">
      <Filter>HTTEngine\AI</Filter>
    </ClInclude>
```

## パートC AttackTableSystem

### C-1 `Systems/Gameplay/AttackTableSystem.h`

全体を差し替え。`AttackTableStatus` に `step`・`stepName`。説明を段の形に。

```cpp
#pragma once
#include <vector>
#include <string>
#include <string_view>

#include "HTTEngine/Components/Gameplay/AttackTableComponent.h"
#include "HTTEngine/Core/Handle.h"
#include "HTTEngine/ECS/Entity.h"

/// <summary>
/// 敵の今の様子（AttackTableSystem::GetStatus）。読むたびに作る写しなので、持ち続けても壊れないが、値は古くなる
/// </summary>
struct AttackTableStatus {
	bool isRunning = false;                               // 動き始めている（再生中で、表が選ばれている）
	bool isEnabled = false;                               // AI が止められていない
	AttackTableState state = AttackTableState::Selecting; // 状態
	AttackStage stage = AttackStage::None;                // 今の段の種類（攻撃していなければ None）
	int phase = 0;                                        // 今のフェーズ（0 から）
	int step = -1;                                        // 今の段の番号（0 から。攻撃していなければ -1）
	std::string phaseName;                                // 今のフェーズの名前
	std::string attackName;                               // 今の攻撃の名前（攻撃していなければ空）
	std::string stepName;                                 // 今の段の名前（攻撃していなければ空）
	std::string lastAttackName;                           // 最後に選んだ攻撃の名前（1つも選んでいなければ空）
	float time = 0.0f;                                    // 今の段・状態に入ってからの秒
	float duration = 0.0f;                                // 今の段・状態の長さ（秒。段は Seconds、Selecting はフェーズの Min Idle Seconds、Defeated は 0）

	// 残りの秒
	float GetRemaining() const { return (duration > time) ? duration - time : 0.0f; }
};

/// <summary>
/// 攻撃1行を今使えるかの結果（確認の画面用）
/// </summary>
struct AttackCheck {
	bool isPhaseOk = false;         // 今のフェーズで使える
	bool isDistanceOk = false;      // 距離が範囲の中
	bool isCooldownOk = false;      // クールタイムが終わっている
	bool isRepeatOk = false;        // 続けて使いすぎていない
	float cooldownRemaining = 0.0f; // クールタイムの残りの秒
	int repeatCount = 0;            // 今何回続けて使っているか
	float probability = 0.0f;       // 今選ぶなら、選ばれる確率（0〜1）
};


/// <summary>
/// 攻撃表の AI を動かす係（状態マシン・フェーズ・攻撃の抽選・段の進行）
/// <para>流れ：Selecting → Attacking（攻撃の行の段を上から。段の行き先で飛ぶこともある）→ Selecting。怯み・フェーズの移行・撃破が、待ちと攻撃を途中で止める</para>
/// <para>段は Seconds が過ぎたら終わる。部品が FinishStep・FailStep を呼べば、それより早く終わり、Next・On Fail の行き先へ進む</para>
/// <para>Selecting の間は、フェーズの待ちの部品（Idle Parts）を動かす。Min Idle Seconds が過ぎて、使える攻撃があれば選ぶ</para>
/// <para>タイマー・クールタイム・部品の実体は、ここが敵ごとに持つ（再生が始まって最初の Update で作り、Stop で Entity と一緒に消える）</para>
/// <para>時間は Time::GetDeltaTime() だけで進める。0 の間（一時停止・ポーズ・時間停止・ヒットストップ）は、攻撃部品も含めて何も呼ばない</para>
/// </summary>
class AttackTableSystem {
public:
	// AttackTableComponent とエンジンの攻撃部品を登録する（置き場所・保存・Inspector）。EntityManager::Initialize の後に呼ぶ
	static void Initialize();
	static void Release();

	/// <summary>
	/// 全部の敵を1フレーム進める。シーンの Update・Script・SYSTEM の後、ワールド行列の計算の前に呼ぶ（攻撃部品が動かした位置を、そのフレームの描画に使うため）
	/// </summary>
	/// <param name="isGameRunning">再生中か（一時停止中も true。そのときは deltaTime が 0 なので止まる）</param>
	/// <param name="deltaTime">経過秒（Time::GetDeltaTime）</param>
	static void Update(bool isGameRunning, float deltaTime);

	// ===== 外から指示する（ゲーム・Timeline）=====
	/// <summary>
	/// 怯ませる。攻撃の途中なら止める。怯んでいる間にもう一度呼んだら、残りの長い方
	/// <para>その敵の攻撃部品の中から呼んだときは、部品の呼び出しが全部終わってから怯む（呼び出しの途中で部品を止めないため）</para>
	/// </summary>
	/// <returns>怯むか（撃破・フェーズの移行の間と、まだ動いていないときは false）</returns>
	static bool Stagger(Handle<Entity> entity, float seconds);

	// AI を止める・動かす（止めている間はタイマーも止まり、攻撃の途中ならそこから続く）
	static void SetEnabled(Handle<Entity> entity, bool isEnabled);

	/// <summary>
	/// 次の攻撃を名前で決める（条件を見ずに、次に選ぶときに必ずこの攻撃になる）
	/// <para>フェーズの Min Idle Seconds は待たない（演出の後に、すぐ大技を出すため）。攻撃の途中なら、終わってすぐ次がこの攻撃</para>
	/// </summary>
	/// <returns>その名前の攻撃があったか</returns>
	static bool RequestAttack(Handle<Entity> entity, std::string_view attackName);

	// ===== 外から読む（ゲームの判定・確認の画面）=====
	static AttackTableStatus GetStatus(Handle<Entity> entity);
	// 攻撃表の行ごとの結果を out に入れる（行の順。まだ動いていなければ空）
	static void GetAttackChecks(Handle<Entity> entity, std::vector<AttackCheck>& out);
	// 相手との距離（相手が居なければ無限大）。敵の位置の高さも含めた 3D の距離
	static float CalcTargetDistance(Handle<Entity> entity);
	// 敵が1体でも動いているか（再生中は、攻撃表の行・段・部品を増やす・消すのを止める）
	static bool IsAnyRunning();

private:
	// Entity が消える直前（EntityManager から呼ばれる）
	static void OnEntityDestroyed(Handle<Entity> entity);
};
```

### C-2 `Systems/Gameplay/AttackTableSystem.cpp`

全体を差し替え。前と変わった所：

- 実行中の値：部品の実体は `AttackPartSet`（通し＋段ごと）の並び。`stage` を消して `step`・`attackTime`・`partCallDepth`・`pendingStagger` を足す（段の種類は表から読む）
- 段：`EnterStep`（通しの OnStep → 段の OnBegin）・`EndStep`・`ResolveLink`（行き先 → 番号）・`GoToStep`。`UpdateAttacking` は部品を全部呼んでから、頼みと秒を見て段を移る
- 怯み：`Stagger` は、その敵の部品を呼んでいる途中なら `pendingStagger` に覚えるだけ。`UpdateEntity` の最後の `ApplyPendingStagger` で効かせる（1.4）。前の「OnBegin の中で Stagger を呼ばれたら」の確かめは、全部 `pendingStagger` を見る形になった
- 表の作り直し：部品の数（行・段・通し・待ち）が1つでも違えば作り直す（`IsSameShape`）。作り直す前の古い番号でも落ちないよう、表を読む所は範囲を確かめる（`FindStepData`）
- `Initialize` で `BuiltInAttackParts::Register()`
- `PrepareRuntime` を `FindOrAddRuntime`（無ければ作る）と `SyncWithTable`（作り直し・値の読み直し）に分けた。作り直しも部品を呼ぶので、`PartCallScope` の中で回す

```cpp
#include "AttackTableSystem.h"

#include <set>
#include <cmath>
#include <format>
#include <limits>
#include <memory>
#include <algorithm>

#include <externals/nlohmann/json.hpp>

#include "HTTEngine/AI/AttackTableManager.h"
#include "HTTEngine/AI/AttackPart.h"
#include "HTTEngine/AI/BuiltInAttackParts.h"
#include "HTTEngine/Components/Combat/HealthComponent.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/ECS/ComponentSerializer.h"
#include "HTTEngine/Math/RandomEngine.h"


namespace {
constexpr int kNoAttack = -1; // 攻撃を指していない番号
constexpr int kNoStep = -1;   // 段を指していない番号

using PartList = std::vector<std::unique_ptr<AttackPart>>; // 部品の並び（名前が空・知らない名前の所は nullptr）

//=============================================================================
// 敵1体分の実行中の値
//=============================================================================
/// <summary>
/// 攻撃1行の部品の実体
/// </summary>
struct AttackPartSet {
	PartList parts;              // 通しの部品
	std::vector<PartList> steps; // [段] 段の部品
};

struct AttackTableRuntime {
	Handle<Entity> entity;                // どの敵か
	uint32_t table = 0;                   // 作ったときの攻撃表（Component の表が替わったら作り直す）
	uint32_t revision = 0;                // 読んだ攻撃表の版（変わったら部品の値を読み直す）
	std::vector<AttackPartSet> attacks;   // [攻撃の行] 部品の実体
	std::vector<PartList> idleParts;      // [フェーズ] 待ちの部品
	std::vector<float> cooldowns;         // [攻撃の行] クールタイムの残りの秒

	AttackTableState state = AttackTableState::Selecting; // 状態
	int phase = 0;                                        // 今のフェーズ
	int attack = kNoAttack;                               // 今の攻撃の行
	int step = kNoStep;                                   // 今の段（段の部品の OnBegin を呼んで、まだ OnEnd を呼んでいない間だけ kNoStep 以外）
	int lastAttack = kNoAttack;                           // 最後に選んだ攻撃の行（同じ攻撃が続いた回数を数える）
	int repeatCount = 0;                                  // lastAttack を続けて選んだ回数
	int requestedAttack = kNoAttack;                      // RequestAttack で決められた次の攻撃の行
	bool isIdleBegun = false;                             // 待ちの部品の OnBegin を呼んで、まだ OnEnd を呼んでいない（Selecting の間だけ true になる）
	float time = 0.0f;                                    // 今の段・状態に入ってからの秒
	float duration = 0.0f;                                // 今の段・状態の長さ（段は Seconds、Selecting はフェーズの Min Idle Seconds）
	float attackTime = 0.0f;                              // 今の攻撃が始まってからの秒

	int partCallDepth = 0;        // 部品を呼んでいる途中なら 1 以上（PartCallScope が数える）
	float pendingStagger = 0.0f;  // 部品の中から呼ばれた Stagger の秒（部品の呼び出しが終わってから効かせる。0 なら無し）
};

std::vector<AttackTableRuntime> runtimes; // 動いている敵（数が少ないので、一列に並べて順に探す）

// ===== その敵の実行中の値（まだ動いていなければ nullptr）=====
AttackTableRuntime* FindRuntime(Handle<Entity> entity) {
	const auto found = std::ranges::find(runtimes, entity, &AttackTableRuntime::entity);
	return (found != runtimes.end()) ? &*found : nullptr;
}

/// <summary>
/// 部品を呼んでいる間の印。この間に部品から Stagger を呼ばれたら、印が外れてから怯ませる
/// <para>呼び出しの途中で怯むと、呼んでいる途中の部品の OnEnd が先に来たり、OnEnd が2回来たりするため</para>
/// </summary>
class PartCallScope {
public:
	explicit PartCallScope(AttackTableRuntime& runtime) : runtime_(runtime) { ++runtime_.partCallDepth; }
	~PartCallScope() { --runtime_.partCallDepth; }
	PartCallScope(const PartCallScope&) = delete;
	PartCallScope& operator=(const PartCallScope&) = delete;

private:
	AttackTableRuntime& runtime_;
};

// ===== 並びの部品に、順に同じことをする（nullptr は飛ばす）=====
template<class Function> void ForEachPart(const PartList& parts, Function function) {
	for (const std::unique_ptr<AttackPart>& part : parts) {
		if (part != nullptr) {
			function(*part);
		}
	}
}

// ===== 段のデータ（表に無い番号なら nullptr。表を作り直す前の古い番号でも読みに来るので、範囲を確かめる）=====
const AttackStepData* FindStepData(const AttackTable& table, int attack, int step) {
	if (attack < 0 || static_cast<size_t>(attack) >= table.attacks.size()) {
		return nullptr;
	}
	const std::vector<AttackStepData>& steps = table.attacks[attack].steps;
	return (step >= 0 && static_cast<size_t>(step) < steps.size()) ? &steps[step] : nullptr;
}

//=============================================================================
// 攻撃部品を作る・値を読む
//=============================================================================
// ===== 部品の並びを作る（知らない名前は警告を出して nullptr）=====
// owner は警告に出す置き場所（「攻撃 "Dash" の段 "Run"」など）
PartList CreateParts(const std::vector<AttackPartSlot>& slots, std::string_view owner) {
	PartList parts;
	for (const AttackPartSlot& slot : slots) {
		std::unique_ptr<AttackPart> part = AttackPartRegistry::Create(slot.name);
		if (part == nullptr && !slot.name.empty()) {
			LogManager::Warning(std::format("{}の部品 \"{}\" がありません（ATTACK_PART(...) を確かめてください）。部品なしで動かします", owner, slot.name));
		}
		parts.push_back(std::move(part));
	}
	return parts;
}

// ===== 部品の並びの値を読む（label は警告に出す名前）=====
void ReadPartFields(PartList& parts, const std::vector<AttackPartSlot>& slots, std::string_view label, std::string_view tablePath) {
	for (size_t i = 0; i < parts.size() && i < slots.size(); ++i) {
		if (parts[i] == nullptr) {
			continue;
		}
		const SceneJson json = SceneJson::parse(slots[i].fields, nullptr, false);
		std::set<std::string> warnings;
		ComponentSerializer::ReadFields(label, [&part = *parts[i]](ComponentUI& ui) { part.Fields(ui); }, json, warnings);
		for (const std::string& warning : warnings) {
			LogManager::Warning(std::format("{}: {}", tablePath, warning));
		}
	}
}

// ===== 全部の部品の値を読む =====
void ReadAllPartFields(AttackTableRuntime& runtime, const AttackTable& table) {
	const std::string& tablePath = AttackTableManager::GetPath(runtime.table);
	for (size_t i = 0; i < runtime.attacks.size(); ++i) {
		const AttackData& attack = table.attacks[i];
		AttackPartSet& set = runtime.attacks[i];
		ReadPartFields(set.parts, attack.parts, attack.name, tablePath);
		for (size_t j = 0; j < set.steps.size(); ++j) {
			ReadPartFields(set.steps[j], attack.steps[j].parts, std::format("{} / {}", attack.name, attack.steps[j].name), tablePath);
		}
	}
	for (size_t i = 0; i < runtime.idleParts.size(); ++i) {
		ReadPartFields(runtime.idleParts[i], table.phases[i].idleParts, table.phases[i].name, tablePath);
	}
}

//=============================================================================
// フェーズ
//=============================================================================
// ===== HP の割合から、今いるべきフェーズを決める（今より前には戻らない。一度に2つ越えたら、先の方）=====
int CalcPhase(const AttackTable& table, int currentPhase, float healthRatio) {
	int phase = currentPhase;
	for (int i = currentPhase + 1; i < static_cast<int>(table.phases.size()); ++i) {
		if (healthRatio <= table.phases[i].healthThreshold) {
			phase = i;
		}
	}
	return phase;
}

//=============================================================================
// 攻撃部品に渡す様子
//=============================================================================
AttackPartContext MakeContext(const AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, float deltaTime) {
	AttackPartContext context;
	context.self = GameObject{runtime.entity};
	context.target = GameObject{EntityManager::Find(component.target)};
	context.state = runtime.state;
	context.stepTime = runtime.time;
	context.stepDuration = runtime.duration;
	context.deltaTime = deltaTime;
	context.phase = runtime.phase;
	if (runtime.attack != kNoAttack) {
		context.attackTime = runtime.attackTime;
	}
	if (const AttackStepData* step = FindStepData(table, runtime.attack, runtime.step)) {
		context.step = runtime.step;
		context.stepName = step->name;
		context.stage = step->stage;
	}
	return context;
}

//=============================================================================
// 状態
//=============================================================================
// ===== 状態を変える（タイマーも最初から）=====
void EnterState(AttackTableRuntime& runtime, AttackTableState state, float duration) {
	runtime.state = state;
	runtime.time = 0.0f;
	runtime.duration = duration;
}

// ===== 選ぶ状態へ（長さはフェーズの Min Idle Seconds）=====
// 待ちの部品の OnBegin はここでは呼ばず、次に時間が進むフレームの UpdateSelecting で呼ぶ（AI が止まっている・時間が 0 のフレームに呼ばないため）
void EnterSelecting(AttackTableRuntime& runtime, const AttackTable& table) { EnterState(runtime, AttackTableState::Selecting, table.phases[runtime.phase].minIdleSeconds); }

//=============================================================================
// 待ちの部品
//=============================================================================
// ===== 今のフェーズの待ちの部品（無ければ nullptr）=====
PartList* GetIdleParts(AttackTableRuntime& runtime) {
	const size_t phase = static_cast<size_t>(runtime.phase);
	return (phase < runtime.idleParts.size()) ? &runtime.idleParts[phase] : nullptr;
}

// ===== 待ちの部品へ、終わったことを知らせる（OnBegin を呼んでいなければ何もしない）=====
void EndIdle(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, AttackPartEnd reason, float deltaTime) {
	if (!runtime.isIdleBegun) {
		return;
	}
	runtime.isIdleBegun = false; // 先に下ろす（OnEnd を2回送らないように）
	if (PartList* idle = GetIdleParts(runtime)) {
		const AttackPartContext context = MakeContext(runtime, component, table, deltaTime);
		ForEachPart(*idle, [&](AttackPart& part) { part.OnEnd(context, reason); });
	}
}

//=============================================================================
// 段・攻撃の開始と終了
//=============================================================================
// ===== 段の行き先を、段の番号にする（攻撃を終えるなら kNoStep）=====
int ResolveLink(const AttackTableRuntime& runtime, const AttackData& attack, const AttackStepLink& link, int from) {
	switch (link.jump) {
	case AttackStepJump::Next:
		return (static_cast<size_t>(from + 1) < attack.steps.size()) ? from + 1 : kNoStep;
	case AttackStepJump::End:
		return kNoStep;
	case AttackStepJump::Step: {
		const auto found = std::ranges::find(attack.steps, link.step, &AttackStepData::name);
		if (found == attack.steps.end()) {
			LogManager::Warning(std::format("{}: 攻撃 \"{}\" に行き先の段 \"{}\" がありません。攻撃を終えます", AttackTableManager::GetPath(runtime.table), attack.name, link.step));
			return kNoStep;
		}
		return static_cast<int>(found - attack.steps.begin());
	}
	}
	return kNoStep;
}

// ===== 段に入る（通しの部品の OnStep → 段の部品の OnBegin）=====
void EnterStep(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, int step, float deltaTime) {
	runtime.step = step;
	runtime.time = 0.0f;
	runtime.duration = table.attacks[runtime.attack].steps[step].seconds;
	const AttackPartContext context = MakeContext(runtime, component, table, deltaTime);
	AttackPartSet& set = runtime.attacks[runtime.attack];
	ForEachPart(set.parts, [&](AttackPart& part) { part.OnStep(context); });
	ForEachPart(set.steps[step], [&](AttackPart& part) {
		part.TakeStepRequest(); // 前に使ったときの頼みが残っていたら捨てる
		part.OnBegin(context);
	});
}

// ===== 段の部品へ、段が終わったことを知らせる（段に居なければ何もしない）=====
void EndStep(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, AttackPartEnd reason, float deltaTime) {
	if (runtime.step == kNoStep) {
		return;
	}
	const AttackPartContext context = MakeContext(runtime, component, table, deltaTime); // 段の様子が入っているうちに作る
	const int step = runtime.step;
	runtime.step = kNoStep; // 先に下ろす（OnEnd を2回送らないように）
	ForEachPart(runtime.attacks[runtime.attack].steps[step], [&](AttackPart& part) { part.OnEnd(context, reason); });
}

// ===== 攻撃を終える（段の部品 → 通しの部品の順に OnEnd。クールタイムは、終わったときから数える。攻撃していなければ何もしない）=====
void EndAttack(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, AttackPartEnd reason, float deltaTime) {
	if (runtime.attack == kNoAttack) {
		return;
	}
	EndStep(runtime, component, table, reason, deltaTime);
	const AttackPartContext context = MakeContext(runtime, component, table, deltaTime); // 段は終わっているので、step は -1
	const int attack = runtime.attack;
	runtime.attack = kNoAttack; // 先に下ろす（OnEnd を2回送らないように）
	if (static_cast<size_t>(attack) < table.attacks.size()) {
		runtime.cooldowns[attack] = table.attacks[attack].cooldown; // 表を作り直す前の古い番号なら数えない（この後で全部 0 に戻る）
	}
	ForEachPart(runtime.attacks[attack].parts, [&](AttackPart& part) { part.OnEnd(context, reason); });
}

// ===== 段へ進む（step が kNoStep なら、攻撃を終えて選ぶ状態へ）=====
void GoToStep(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, int step, float deltaTime) {
	if (step != kNoStep) {
		EnterStep(runtime, component, table, step, deltaTime);
		return;
	}
	EndAttack(runtime, component, table, AttackPartEnd::Finished, deltaTime);
	EnterSelecting(runtime, table);
}

// ===== 攻撃を始める（同じ攻撃が続いた回数も、ここで数える）=====
void BeginAttack(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, int attack, float deltaTime) {
	runtime.repeatCount = (attack == runtime.lastAttack) ? runtime.repeatCount + 1 : 1;
	runtime.lastAttack = attack;
	runtime.attack = attack;
	runtime.step = kNoStep;
	runtime.attackTime = 0.0f;
	EnterState(runtime, AttackTableState::Attacking, 0.0f);
	const AttackPartContext context = MakeContext(runtime, component, table, deltaTime);
	ForEachPart(runtime.attacks[attack].parts, [&](AttackPart& part) {
		part.TakeStepRequest(); // 前に使ったときの頼みが残っていたら捨てる
		part.OnBegin(context);
	});
	if (runtime.pendingStagger > 0.0f) {
		return; // OnBegin の中で怯まされた（段に入らずに、この後すぐ止める）
	}
	GoToStep(runtime, component, table, table.attacks[attack].steps.empty() ? kNoStep : 0, deltaTime);
}

// ===== 今動いている部品（待ちか攻撃）を止める（怯み・フェーズの移行・撃破・表の作り直し・敵が消える）=====
void InterruptCurrent(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, float deltaTime) {
	EndIdle(runtime, component, table, AttackPartEnd::Interrupted, deltaTime);
	EndAttack(runtime, component, table, AttackPartEnd::Interrupted, deltaTime);
}

//=============================================================================
// 怯み
//=============================================================================
// ===== 怯めるか =====
bool CanStagger(AttackTableState state) {
	switch (state) {
	case AttackTableState::Defeated:
	case AttackTableState::PhaseTransition:
		return false; // 撃破とフェーズの移行は、怯みで止めない
	case AttackTableState::Selecting:
	case AttackTableState::Attacking:
	case AttackTableState::Staggered:
		break;
	}
	return true;
}

// ===== 今すぐ怯ませる =====
void StaggerNow(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, float seconds) {
	switch (runtime.state) {
	case AttackTableState::Defeated:
	case AttackTableState::PhaseTransition:
		return;
	case AttackTableState::Staggered:
		runtime.duration = (std::max)(runtime.duration, runtime.time + seconds); // 残りの長い方
		return;
	case AttackTableState::Selecting:
	case AttackTableState::Attacking:
		break;
	}
	{
		const PartCallScope scope(runtime); // OnEnd の中から呼ばれた Stagger は、止め終わってから
		InterruptCurrent(runtime, component, table, 0.0f);
	}
	EnterState(runtime, AttackTableState::Staggered, seconds);
}

// ===== 部品の中から呼ばれた Stagger を効かせる（部品の呼び出しが全部終わった所で呼ぶ）=====
void ApplyPendingStagger(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table) {
	// 怯ませる途中の OnEnd で、また Stagger を呼ばれることがあるので、無くなるまで繰り返す（2回目からは怯んでいる状態なので、残りを延ばすだけ）
	while (runtime.pendingStagger > 0.0f) {
		const float seconds = runtime.pendingStagger;
		runtime.pendingStagger = 0.0f;
		StaggerNow(runtime, component, table, seconds);
	}
}

//=============================================================================
// 攻撃の抽選
//=============================================================================
// ===== 行ごとに条件を調べて、選ばれる確率まで入れる（抽選と確認の画面がこれ1つを使うので、画面の確率と本当の抽選がずれない）=====
void CheckAttacks(const AttackTableRuntime& runtime, const AttackTable& table, float distance, std::vector<AttackCheck>& out) {
	out.assign(table.attacks.size(), AttackCheck{});
	// --- 条件を調べる ---
	for (size_t i = 0; i < table.attacks.size(); ++i) {
		const AttackData& attack = table.attacks[i];
		AttackCheck& check = out[i];
		const bool isLast = (static_cast<int>(i) == runtime.lastAttack);
		check.isPhaseOk = attack.usablePhases[runtime.phase];
		check.isDistanceOk = (distance >= attack.minDistance) && (attack.maxDistance <= 0.0f || distance <= attack.maxDistance);
		check.cooldownRemaining = runtime.cooldowns[i];
		check.isCooldownOk = (check.cooldownRemaining <= 0.0f);
		check.repeatCount = isLast ? runtime.repeatCount : 0;
		check.isRepeatOk = (table.maxRepeat <= 0) || (check.repeatCount < table.maxRepeat);
	}
	// --- 重みを足す。使いすぎの攻撃を除いて候補が残らないときだけ、使いすぎの攻撃も候補にする（敵が止まらないように）---
	const auto sumWeights = [&table, &out](bool useRepeat) {
		float total = 0.0f;
		for (size_t i = 0; i < out.size(); ++i) {
			const AttackCheck& check = out[i];
			if (check.isPhaseOk && check.isDistanceOk && check.isCooldownOk && (check.isRepeatOk || !useRepeat)) {
				total += table.attacks[i].weight;
			}
		}
		return total;
	};
	const bool useRepeat = (sumWeights(true) > 0.0f);
	const float total = sumWeights(useRepeat);
	if (total <= 0.0f) {
		return; // 使える攻撃が無い
	}
	// --- 重みを確率にする ---
	for (size_t i = 0; i < out.size(); ++i) {
		AttackCheck& check = out[i];
		if (check.isPhaseOk && check.isDistanceOk && check.isCooldownOk && (check.isRepeatOk || !useRepeat)) {
			check.probability = table.attacks[i].weight / total;
		}
	}
}

// ===== 確率に合わせて1つ選ぶ（選べなければ kNoAttack）=====
int PickAttack(const std::vector<AttackCheck>& checks) {
	// 0〜1 の乱数を、確率の幅で並べた帯のどこに落ちたかで選ぶ
	const float roll = RandomEngine::GetFloat(0.0f, 1.0f);
	float sum = 0.0f;
	int last = kNoAttack; // 小数の誤差で帯の端を超えたときは、最後の候補
	for (size_t i = 0; i < checks.size(); ++i) {
		if (checks[i].probability <= 0.0f) {
			continue;
		}
		sum += checks[i].probability;
		last = static_cast<int>(i);
		if (roll < sum) {
			break;
		}
	}
	return last;
}

//=============================================================================
// 距離
//=============================================================================
float CalcDistance(Handle<Entity> entity, const AttackTableComponent& component) {
	const TransformComponent* self = EntityManager::Get<TransformComponent>(entity);
	const TransformComponent* target = EntityManager::Get<TransformComponent>(component.target);
	if (self == nullptr || target == nullptr) {
		return (std::numeric_limits<float>::infinity)(); // 相手が居ない（上限のある攻撃は使えない）
	}
	return Length(GetWorldPosition(*target) - GetWorldPosition(*self));
}

//=============================================================================
// 実行中の値を作る
//=============================================================================
// ===== 部品の数が表と同じか（違えば作り直す）=====
bool IsSameShape(const AttackTableRuntime& runtime, const AttackTable& table) {
	if (runtime.attacks.size() != table.attacks.size() || runtime.idleParts.size() != table.phases.size()) {
		return false;
	}
	for (size_t i = 0; i < table.attacks.size(); ++i) {
		const AttackPartSet& set = runtime.attacks[i];
		const AttackData& attack = table.attacks[i];
		if (set.parts.size() != attack.parts.size() || set.steps.size() != attack.steps.size()) {
			return false;
		}
		for (size_t j = 0; j < attack.steps.size(); ++j) {
			if (set.steps[j].size() != attack.steps[j].parts.size()) {
				return false;
			}
		}
	}
	for (size_t i = 0; i < table.phases.size(); ++i) {
		if (runtime.idleParts[i].size() != table.phases[i].idleParts.size()) {
			return false;
		}
	}
	return true;
}

// ===== 表に合わせて部品を作り、最初から =====
void Build(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table) {
	runtime.table = component.table;
	runtime.revision = AttackTableManager::GetRevision(component.table);
	runtime.attacks.clear();
	for (const AttackData& attack : table.attacks) {
		AttackPartSet set;
		set.parts = CreateParts(attack.parts, std::format("攻撃 \"{}\" の通し", attack.name));
		for (const AttackStepData& step : attack.steps) {
			set.steps.push_back(CreateParts(step.parts, std::format("攻撃 \"{}\" の段 \"{}\" ", attack.name, step.name)));
		}
		runtime.attacks.push_back(std::move(set));
	}
	runtime.idleParts.clear();
	for (const AttackPhaseData& phase : table.phases) {
		runtime.idleParts.push_back(CreateParts(phase.idleParts, std::format("フェーズ \"{}\" の待ち", phase.name)));
	}
	ReadAllPartFields(runtime, table);
	runtime.cooldowns.assign(table.attacks.size(), 0.0f);
	runtime.attack = kNoAttack;
	runtime.step = kNoStep;
	runtime.lastAttack = kNoAttack;
	runtime.repeatCount = 0;
	runtime.requestedAttack = kNoAttack;
	runtime.isIdleBegun = false;
	runtime.phase = CalcPhase(table, 0, component.healthRatio); // 始めから HP が減っていれば、移行の状態を飛ばしてそのフェーズから
	EnterSelecting(runtime, table);
}

// ===== その敵の実行中の値（無ければ作る）=====
AttackTableRuntime& FindOrAddRuntime(Handle<Entity> entity, const AttackTableComponent& component, const AttackTable& table) {
	if (AttackTableRuntime* runtime = FindRuntime(entity)) {
		return *runtime;
	}
	AttackTableRuntime& runtime = runtimes.emplace_back();
	runtime.entity = entity;
	Build(runtime, component, table);
	return runtime;
}

// ===== 実行中の値を、今の Component と表に合わせる =====
void SyncWithTable(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table) {
	// --- 表が替わった・行・段・部品の数が変わった：今の部品を止めて作り直す ---
	if (runtime.table != component.table || !IsSameShape(runtime, table)) {
		InterruptCurrent(runtime, component, table, 0.0f); // 表はもう新しい物なので、古い番号の所は読まない（Build でクールタイムも全部 0 に戻る）
		Build(runtime, component, table);
		return;
	}
	// --- 値が変わった（再生中に表を直した）：部品の値だけ読み直す。今の攻撃は続ける ---
	const uint32_t revision = AttackTableManager::GetRevision(component.table);
	if (runtime.revision != revision) {
		runtime.revision = revision;
		ReadAllPartFields(runtime, table);
	}
}

//=============================================================================
// 1フレーム進める
//=============================================================================
// ===== HP を見て、撃破・フェーズの移行へ =====
// 攻撃の途中でも、すぐに移る。移ったら true
bool UpdateHealth(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, float deltaTime) {
	if (runtime.state == AttackTableState::Defeated) {
		return true;
	}
	if (component.healthRatio <= 0.0f) {
		InterruptCurrent(runtime, component, table, deltaTime);
		EnterState(runtime, AttackTableState::Defeated, 0.0f);
		return true;
	}
	const int phase = CalcPhase(table, runtime.phase, component.healthRatio);
	if (phase == runtime.phase) {
		return false;
	}
	InterruptCurrent(runtime, component, table, deltaTime); // 待ちの部品は、移る前のフェーズの物を止める
	runtime.phase = phase;
	EnterState(runtime, AttackTableState::PhaseTransition, table.phases[phase].transitionSeconds);
	return true;
}

// ===== 選ぶ =====
// Min Idle Seconds が過ぎるまでと、使える攻撃が無い間は、待ちの部品を動かして待つ
void UpdateSelecting(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, float deltaTime) {
	runtime.duration = table.phases[runtime.phase].minIdleSeconds; // 再生中に秒を直しても、すぐ効くように
	PartList* idle = GetIdleParts(runtime);
	// --- Selecting の最初のフレーム：待ちの部品を始める ---
	if (!runtime.isIdleBegun) {
		runtime.isIdleBegun = true;
		if (idle != nullptr) {
			const AttackPartContext context = MakeContext(runtime, component, table, deltaTime);
			ForEachPart(*idle, [&](AttackPart& part) { part.OnBegin(context); });
		}
	}
	// --- 待ちの部品を進める ---
	runtime.time += deltaTime;
	if (idle != nullptr) {
		const AttackPartContext context = MakeContext(runtime, component, table, deltaTime);
		ForEachPart(*idle, [&](AttackPart& part) {
			part.OnUpdate(context);
			part.TakeStepRequest(); // 待ちに段は無いので、頼みは捨てる
		});
	}
	if (runtime.pendingStagger > 0.0f) {
		return; // 待ちの部品に怯まされた（攻撃を選ばずに、この後すぐ止める。RequestAttack の分は残す）
	}
	// --- 選ぶ（RequestAttack で決められた攻撃は、Min Idle Seconds を待たない）---
	int attack = runtime.requestedAttack;
	if (attack == kNoAttack && runtime.time >= runtime.duration) {
		static std::vector<AttackCheck> checks; // 毎フレーム配列を作り直さないように使い回す
		CheckAttacks(runtime, table, CalcDistance(runtime.entity, component), checks);
		attack = PickAttack(checks);
	}
	if (attack == kNoAttack) {
		return; // まだ待つ
	}
	// --- 待ちを終えてから、攻撃を始める（待ちの部品が書いた速さなどを、攻撃の OnBegin より先に片付けられるように）---
	EndIdle(runtime, component, table, AttackPartEnd::Finished, deltaTime);
	if (runtime.pendingStagger > 0.0f) {
		return; // 待ちの部品の OnEnd で怯まされた（RequestAttack の分は、次に選ぶときへ残す）
	}
	runtime.requestedAttack = kNoAttack;
	BeginAttack(runtime, component, table, attack, deltaTime);
}

// ===== 攻撃を進める =====
// 部品を全部呼んでから、頼み（FinishStep・FailStep）と段の長さを見て、次の段へ
void UpdateAttacking(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, float deltaTime) {
	const AttackData& attack = table.attacks[runtime.attack];
	const AttackStepData& step = attack.steps[runtime.step];
	runtime.time += deltaTime;
	runtime.attackTime += deltaTime;
	runtime.duration = step.seconds; // 再生中に秒を直しても、すぐ効くように
	// --- 通しの部品 → 段の部品 の順に進める ---
	const AttackPartContext context = MakeContext(runtime, component, table, deltaTime);
	AttackStepRequest request = AttackStepRequest::None;
	const auto update = [&](AttackPart& part) {
		part.OnUpdate(context);
		const AttackStepRequest partRequest = part.TakeStepRequest();
		// 失敗 ＞ 終える ＞ 無し の強い方を残す（1つでも失敗なら、失敗の行き先へ）
		if (partRequest == AttackStepRequest::Fail || (partRequest == AttackStepRequest::Finish && request == AttackStepRequest::None)) {
			request = partRequest;
		}
	};
	AttackPartSet& set = runtime.attacks[runtime.attack];
	ForEachPart(set.parts, update);
	ForEachPart(set.steps[runtime.step], update);
	if (runtime.pendingStagger > 0.0f) {
		return; // 部品に怯まされた（段を進めずに、この後すぐ止める）
	}
	if (request == AttackStepRequest::None && runtime.time < runtime.duration) {
		return; // まだこの段
	}
	// --- 段が終わった：行き先を決めてから、段の部品を終える ---
	const AttackStepLink& link = (request == AttackStepRequest::Fail) ? step.fail : step.next;
	const int next = ResolveLink(runtime, attack, link, runtime.step);
	EndStep(runtime, component, table, AttackPartEnd::Finished, deltaTime);
	if (runtime.pendingStagger > 0.0f) {
		return; // 段の部品の OnEnd で怯まされた（次の段に入らずに、この後すぐ止める）
	}
	GoToStep(runtime, component, table, next, deltaTime);
}

// ===== 怯み・フェーズの移行：時間が来たら選ぶ状態へ =====
void UpdateTimedState(AttackTableRuntime& runtime, const AttackTable& table, float deltaTime) {
	runtime.time += deltaTime;
	if (runtime.time >= runtime.duration) {
		EnterSelecting(runtime, table);
	}
}

// ===== 敵1体（部品を呼ぶ所。呼び終わってから、部品の中で呼ばれた Stagger を効かせる）=====
void UpdateRuntime(AttackTableRuntime& runtime, const AttackTableComponent& component, const AttackTable& table, float deltaTime) {
	SyncWithTable(runtime, component, table);
	// 止まっている間は何も進めない（クールタイムも、攻撃部品の呼び出しも）。時間が 0 なのに部品を呼ぶと、止まった時間の中で攻撃が動いてしまう
	if (!component.enabled || deltaTime <= 0.0f || !EntityManager::IsActiveInHierarchy(runtime.entity)) {
		return;
	}
	for (float& cooldown : runtime.cooldowns) {
		cooldown = (std::max)(cooldown - deltaTime, 0.0f);
	}
	if (UpdateHealth(runtime, component, table, deltaTime)) {
		return;
	}

	// --- 状態ごとに行動 ---
	switch (runtime.state) {
	case AttackTableState::Selecting:
		UpdateSelecting(runtime, component, table, deltaTime);
		break;
	case AttackTableState::Attacking:
		UpdateAttacking(runtime, component, table, deltaTime);
		break;
	case AttackTableState::Staggered:
	case AttackTableState::PhaseTransition:
		UpdateTimedState(runtime, table, deltaTime);
		break;
	case AttackTableState::Defeated:
		break;
	}
}

void UpdateEntity(Handle<Entity> entity, const AttackTableComponent& component, float deltaTime) {
	const AttackTable* table = AttackTableManager::Get(component.table);
	if (table == nullptr) {
		return; // 表が選ばれていない
	}
	AttackTableRuntime& runtime = FindOrAddRuntime(entity, component, *table);
	{
		const PartCallScope scope(runtime);
		UpdateRuntime(runtime, component, *table, deltaTime);
	}
	ApplyPendingStagger(runtime, component, *table);
}

//=============================================================================
// Inspector・保存
//=============================================================================
void DescribeAttackTableComponent(ComponentUI& ui, AttackTableComponent& value) {
	ui.Field("Enabled###enabled", value.enabled, Tip("外すと AI が止まる（タイマーも止まる）"));
	ui.AssetField("Table###table", value.table, AssetType::AttackTable, Tip("攻撃表（.attacktable）。Project ウィンドウの Create → Attack Table で作る"));
	ui.Field("Target###target", value.target, Tip("狙う相手。距離の条件に使う"));
	ui.Field("Health Ratio###healthRatio", value.healthRatio, Range(0.0f, 1.0f).Tip("残りの HP の割合（0〜1）。同じ Entity に Health があれば、再生中は毎フレームそこから書かれる。無ければゲームが書く。再生中につまむと、フェーズの移行と撃破を試せる（Health があるときは Health の値をつまむ）"));
}
} // namespace


//=============================================================================
// 初期化 / 解放
//=============================================================================
void AttackTableSystem::Initialize() {
	// Attack Table の置き場所・保存・Inspector を登録する（見せ方は DescribeAttackTableComponent 1つで、保存と Inspector の両方に使う）
	EntityManager::RegisterComponent<AttackTableComponent>();
	ComponentSerializer::Register<AttackTableComponent>("Attack Table", &DescribeAttackTableComponent);
	ComponentEditorRegistry::Register(std::make_unique<DescribedComponentEditor<AttackTableComponent>>("Attack Table", "Gameplay", &DescribeAttackTableComponent, "攻撃表の AI。攻撃表のファイル（.attacktable）に書いた攻撃から、条件に合う物を選んで順に出す（ボス・敵）"));
	// エンジンの攻撃部品（HitboxWindow・PlayAnimation）。ゲームの部品は ATTACK_PART(...) が main より前に登録している
	BuiltInAttackParts::Register();
	// 敵が消えるときに、攻撃の途中なら OnEnd を呼べるようにする
	EntityManager::AddDestroyListener(&AttackTableSystem::OnEntityDestroyed);
}

void AttackTableSystem::Release() { runtimes.clear(); }

//=============================================================================
// 毎フレーム
//=============================================================================
void AttackTableSystem::Update(bool isGameRunning, float deltaTime) {
	if (!isGameRunning) {
		return; // 停止中は動かさない（実行中の値も作らない）
	}
	// --- Component を外された敵を片付ける ---
	std::erase_if(runtimes, [](const AttackTableRuntime& runtime) { return EntityManager::Get<AttackTableComponent>(runtime.entity) == nullptr; });
	EntityManager::ForEach<AttackTableComponent>([deltaTime](Handle<Entity> entity, AttackTableComponent& component) {
		// 同じ Entity に Health があれば、HP の割合はそこから読む（ゲームが毎フレーム書かなくてよい。書き忘れ・書く順番のずれが出ない）
		if (const HealthComponent* health = EntityManager::Get<HealthComponent>(entity)) {
			component.healthRatio = health->GetRatio();
		}
		UpdateEntity(entity, component, deltaTime);
	});
}

//=============================================================================
// 外から指示する
//=============================================================================
bool AttackTableSystem::Stagger(Handle<Entity> entity, float seconds) {
	AttackTableRuntime* runtime = FindRuntime(entity);
	const AttackTableComponent* component = EntityManager::Get<AttackTableComponent>(entity);
	const AttackTable* table = (component != nullptr) ? AttackTableManager::Get(component->table) : nullptr;
	if (runtime == nullptr || table == nullptr || seconds <= 0.0f || !CanStagger(runtime->state)) {
		return false;
	}
	// --- その敵の部品の中から呼ばれた：呼び出しが全部終わってから怯ませる ---
	if (runtime->partCallDepth > 0) {
		runtime->pendingStagger = (std::max)(runtime->pendingStagger, seconds);
		return true;
	}
	StaggerNow(*runtime, *component, *table, seconds);
	ApplyPendingStagger(*runtime, *component, *table); // 止めるときの OnEnd で呼ばれた分
	return true;
}

void AttackTableSystem::SetEnabled(Handle<Entity> entity, bool isEnabled) {
	if (AttackTableComponent* component = EntityManager::Get<AttackTableComponent>(entity)) {
		component->enabled = isEnabled;
	}
}

bool AttackTableSystem::RequestAttack(Handle<Entity> entity, std::string_view attackName) {
	AttackTableRuntime* runtime = FindRuntime(entity);
	const AttackTableComponent* component = EntityManager::Get<AttackTableComponent>(entity);
	const AttackTable* table = (component != nullptr) ? AttackTableManager::Get(component->table) : nullptr;
	if (runtime == nullptr || table == nullptr) {
		return false;
	}
	const auto found = std::ranges::find(table->attacks, attackName, &AttackData::name);
	if (found == table->attacks.end()) {
		LogManager::Warning(std::format("RequestAttack：攻撃 \"{}\" がありません", attackName));
		return false;
	}
	runtime->requestedAttack = static_cast<int>(found - table->attacks.begin());
	return true;
}

//=============================================================================
// 外から読む
//=============================================================================
AttackTableStatus AttackTableSystem::GetStatus(Handle<Entity> entity) {
	AttackTableStatus status;
	const AttackTableRuntime* runtime = FindRuntime(entity);
	const AttackTableComponent* component = EntityManager::Get<AttackTableComponent>(entity);
	const AttackTable* table = (component != nullptr) ? AttackTableManager::Get(component->table) : nullptr;
	if (runtime == nullptr || table == nullptr) {
		return status;
	}
	const auto attackName = [table](int attack) { return (attack != kNoAttack && static_cast<size_t>(attack) < table->attacks.size()) ? table->attacks[attack].name : std::string(); };
	status.isRunning = true;
	status.isEnabled = component->enabled;
	status.state = runtime->state;
	status.phase = runtime->phase;
	status.phaseName = table->phases[runtime->phase].name;
	status.attackName = attackName(runtime->attack);
	status.lastAttackName = attackName(runtime->lastAttack);
	if (const AttackStepData* step = FindStepData(*table, runtime->attack, runtime->step)) {
		status.step = runtime->step;
		status.stepName = step->name;
		status.stage = step->stage;
	}
	status.time = runtime->time;
	status.duration = runtime->duration;
	return status;
}

void AttackTableSystem::GetAttackChecks(Handle<Entity> entity, std::vector<AttackCheck>& out) {
	out.clear();
	const AttackTableRuntime* runtime = FindRuntime(entity);
	const AttackTableComponent* component = EntityManager::Get<AttackTableComponent>(entity);
	const AttackTable* table = (component != nullptr) ? AttackTableManager::Get(component->table) : nullptr;
	if (runtime != nullptr && table != nullptr && runtime->cooldowns.size() == table->attacks.size()) {
		CheckAttacks(*runtime, *table, CalcDistance(entity, *component), out);
	}
}

float AttackTableSystem::CalcTargetDistance(Handle<Entity> entity) {
	const AttackTableComponent* component = EntityManager::Get<AttackTableComponent>(entity);
	return (component != nullptr) ? CalcDistance(entity, *component) : (std::numeric_limits<float>::infinity)();
}

bool AttackTableSystem::IsAnyRunning() { return !runtimes.empty(); }

//=============================================================================
// Entity が消える直前
//=============================================================================
void AttackTableSystem::OnEntityDestroyed(Handle<Entity> entity) {
	AttackTableRuntime* runtime = FindRuntime(entity);
	if (runtime == nullptr) {
		return;
	}
	const AttackTableComponent* component = EntityManager::Get<AttackTableComponent>(entity);
	const AttackTable* table = AttackTableManager::Get(runtime->table);
	if (component != nullptr && table != nullptr) {
		const PartCallScope scope(*runtime); // 消える敵なので、OnEnd の中で呼ばれた Stagger は捨てる
		InterruptCurrent(*runtime, *component, *table, 0.0f); // Component はまだ読める。部品が出した物を片付けられるように
	}
	std::erase_if(runtimes, [entity](const AttackTableRuntime& other) { return other.entity == entity; });
}
```

## パートD エディタ

### D-1 `Editor/Inspector/AttackTableEditor.cpp`

全体を差し替え。

- 部品の欄に要る物を `PartDrawContext` にまとめ、`DrawPartList`（選択欄・値・Remove の並びと Add Part）を通し・段・待ちの3か所で使う
- `DrawSteps`：段ごとに TreeNode（見出しに種類と秒）、`DescribeStep`・行き先の欄（`DrawLinkCombo`）・段の部品、Up・Down・Remove Step、最後に Add Step
- 段の名前を打ち換えたら、同じ攻撃の行き先も付け替える（`RenameLinks`）。行き先の段が無ければ赤
- `FindClipSource`：開いているシーンで、この表を使う敵の Animator のファイルを探し、`PartDrawContext::clipSource` に入れる（部品の Clip の候補）。見つからなければ、名前を打つ欄になる事を一文で出す（1.6）。`EntityManager.h`・`AnimatorComponent.h` の include を足す

```cpp
#ifdef USE_IMGUI
#include "AttackTableEditor.h"

#include <set>
#include <string>
#include <vector>
#include <format>
#include <memory>
#include <utility>
#include <algorithm>
#include <string_view>

#include <externals/imgui/imgui.h>
#include <externals/magic_enum/magic_enum.hpp>
#include <externals/nlohmann/json.hpp>

#include "HTTEngine/AI/AttackPart.h"
#include "HTTEngine/AI/AttackTableManager.h"
#include "HTTEngine/Components/Animation/AnimatorComponent.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/ECS/ComponentSerializer.h"
#include "HTTEngine/ECS/ComponentUI.h"
#include "HTTEngine/ECS/EntityManager.h"
#include "HTTEngine/Editor/Inspector/AssetInspector.h"
#include "HTTEngine/Systems/Gameplay/AttackTableSystem.h"

namespace {
constexpr std::string_view kTypeName = "Attack Table";                                       // Inspector の見出しに出す名前
constexpr ImU32 kErrorColor = IM_COL32(255, 96, 96, 255);                                    // 知らない名前（部品・行き先の段）の色
constexpr const char* kNoPartDescription = "部品を使わない（この欄は何もしない）";            // 部品が (none) のときの説明
constexpr const char* kAttackPartsTip = "攻撃の始めから終わりまで、どの段の間も動く部品（段をまたぐ演出・片付け。段に入るたびに OnStep が来る）";
constexpr const char* kStepPartsTip = "この段の間だけ動く部品（上から順に呼ぶ）。FinishStep・FailStep で段を早く終えられる";
constexpr const char* kIdlePartsTip = "攻撃を選ぶまで（Selecting の間）動く部品。無ければ何もせずに待つ";

/// <summary>
/// 部品の欄を描くのに要る物（どの欄でも同じ）
/// </summary>
struct PartDrawContext {
	ComponentUI& ui;                       // 部品の値の欄を描く係
	const std::vector<std::string>& names; // 部品の選択肢（ATTACK_PART(...) とエンジンの部品）
	uint32_t clipSource;                   // 部品の Clip の候補を出すアニメーションのファイル（FindClipSource。0 なら名前を打つ欄）
	bool isLocked;                         // 再生中（部品の足し引き・選び直しを止める）
};

//=============================================================================
// Clip の候補
//=============================================================================
// 開いているシーンの中で、この表を使っている敵の Animator のファイル（無ければ 0）
// 表は敵を知らないので、表を使う敵から探す。Animator のファイルが違う敵が何体も居れば、最初に見つけた敵の物
uint32_t FindClipSource(uint32_t table) {
	uint32_t found = 0;
	EntityManager::ForEach<AttackTableComponent>([&](Handle<Entity> entity, const AttackTableComponent& component) {
		if (found != 0 || component.table != table) {
			return;
		}
		if (const AnimatorComponent* animator = EntityManager::Get<AnimatorComponent>(entity)) {
			found = animator->animationHandle;
		}
	});
	return found;
}


//=============================================================================
// 攻撃部品
//=============================================================================
// ===== 部品の選択欄 =====
// 選択肢は登録した部品。選んでいる部品の説明を、欄の下に出す
// 知らない名前（別のゲームで作った部品など）は、消さずに赤で出す
void DrawPartCombo(const char* label, AttackPartSlot& slot, const std::vector<std::string>& names) {
	const bool isUnknown = !slot.name.empty() && std::ranges::find(names, slot.name) == names.end();
	if (isUnknown) {
		ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
	}
	const std::string preview = slot.name.empty() ? "(none)" : slot.name;
	if (ImGui::BeginCombo(label, preview.c_str())) {
		if (ImGui::Selectable("(none)", slot.name.empty())) {
			slot = AttackPartSlot{};
		}
		ImGui::SetItemTooltip("%s", kNoPartDescription);
		for (const std::string& name : names) {
			if (ImGui::Selectable(name.c_str(), name == slot.name) && name != slot.name) {
				slot = AttackPartSlot{name}; // 別の部品の値は使えないので、値は空に戻す
			}
			const std::string& description = AttackPartRegistry::GetDescription(name);
			if (!description.empty()) {
				ImGui::SetItemTooltip("%s", description.c_str());
			}
		}
		ImGui::EndCombo();
	}
	if (isUnknown) {
		ImGui::PopStyleColor();
		ImGui::SetItemTooltip("この名前の攻撃部品がありません（ATTACK_PART(...) を確かめてください）");
	} else {
		ImGui::SetItemTooltip("ATTACK_PART(...) で登録した攻撃部品と、エンジンの部品から選ぶ");
	}
	// --- 選んでいる部品の説明（長い文でも欄の幅で折り返す）---
	const std::string& description = AttackPartRegistry::GetDescription(slot.name);
	const char* text = slot.name.empty() ? kNoPartDescription : description.c_str();
	if (text[0] != '\0') {
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("%s", text);
		ImGui::PopStyleColor();
	}
}

// ===== 部品の値 =====
// 部品を1つ作って、表の値を読み、Fields を描いて、書き戻す（Fields の実体はゲームのクラスの中にあるので、表だけでは描けない）
// label は警告に出す名前
void DrawPartFields(const PartDrawContext& draw, AttackPartSlot& slot, std::string_view label) {
	std::unique_ptr<AttackPart> part = AttackPartRegistry::Create(slot.name);
	if (part == nullptr) {
		return;
	}
	std::set<std::string> warnings;
	const auto describe = [&part](ComponentUI& fields) { part->Fields(fields); };
	ComponentSerializer::ReadFields(label, describe, SceneJson::parse(slot.fields, nullptr, false), warnings);
	// 部品の欄の名前は部品が決めるので、表の欄（Name など）とぶつからないように ID の枠を分ける
	ImGui::PushID("partFields");
	{
		// 部品は表のファイルを知らないので、Clip の候補はここで決める（ClipSourceScope を抜けると元に戻る）
		const ClipSourceScope clipSource(draw.ui, draw.clipSource);
		part->Fields(draw.ui);
	}
	ImGui::PopID();
	SceneJson json;
	ComponentSerializer::WriteFields(label, describe, json, warnings);
	slot.fields = json.dump();
	for (const std::string& warning : warnings) {
		LogManager::Warning(warning);
	}
}

// ===== 部品の並び（通しの部品・段の部品・待ちの部品）=====
// 1つずつ「選択欄・値・Remove」を描き、最後に Add Part。title は見出し、label は警告に出す名前
void DrawPartList(const PartDrawContext& draw, const char* title, const char* tip, std::vector<AttackPartSlot>& parts, std::string_view label) {
	ImGui::PushID(title);
	ImGui::SeparatorText(title);
	ImGui::SetItemTooltip("%s", tip);
	int removePart = -1;
	for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
		ImGui::PushID(i);
		ImGui::BeginDisabled(draw.isLocked);
		DrawPartCombo(std::format("Part {}###part", i + 1).c_str(), parts[i], draw.names);
		ImGui::EndDisabled();
		DrawPartFields(draw, parts[i], label);
		ImGui::BeginDisabled(draw.isLocked);
		if (ImGui::SmallButton("Remove Part")) {
			removePart = i;
		}
		ImGui::EndDisabled();
		ImGui::PopID();
	}
	// 配列を動かすのは、全部描いた後（描いている途中で動かすと、parts[i] の参照が壊れる）
	if (removePart >= 0) {
		parts.erase(parts.begin() + removePart);
	}
	ImGui::BeginDisabled(draw.isLocked);
	if (ImGui::SmallButton("Add Part")) {
		parts.emplace_back();
	}
	ImGui::EndDisabled();
	ImGui::PopID();
}

//=============================================================================
// 段
//=============================================================================
// ===== 行き先の選択欄 =====
// 選択肢は「1つ下の段（Next）」「攻撃を終える（End）」と、この攻撃の段の名前。名前の段が無ければ赤で出す
void DrawLinkCombo(const char* label, AttackStepLink& link, const std::vector<AttackStepData>& steps, const char* tip) {
	const bool isUnknown = (link.jump == AttackStepJump::Step) && std::ranges::find(steps, link.step, &AttackStepData::name) == steps.end();
	std::string preview;
	switch (link.jump) {
	case AttackStepJump::Next:
		preview = "Next (1つ下の段)";
		break;
	case AttackStepJump::End:
		preview = "End (攻撃を終える)";
		break;
	case AttackStepJump::Step:
		preview = std::format("Step: {}", link.step);
		break;
	}
	if (isUnknown) {
		ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
	}
	if (ImGui::BeginCombo(label, preview.c_str())) {
		if (ImGui::Selectable("Next (1つ下の段)", link.jump == AttackStepJump::Next)) {
			link = AttackStepLink{AttackStepJump::Next, ""};
		}
		ImGui::SetItemTooltip("1つ下の段へ（一番下の段なら、攻撃を終える）");
		if (ImGui::Selectable("End (攻撃を終える)", link.jump == AttackStepJump::End)) {
			link = AttackStepLink{AttackStepJump::End, ""};
		}
		ImGui::SetItemTooltip("攻撃を終えて、次の攻撃を選ぶ（クールタイムが始まる）");
		for (size_t i = 0; i < steps.size(); ++i) {
			ImGui::PushID(static_cast<int>(i));
			const bool isSelected = (link.jump == AttackStepJump::Step) && (link.step == steps[i].name);
			if (ImGui::Selectable(std::format("Step: {}", steps[i].name).c_str(), isSelected)) {
				link = AttackStepLink{AttackStepJump::Step, steps[i].name};
			}
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	if (isUnknown) {
		ImGui::PopStyleColor();
		ImGui::SetItemTooltip("この名前の段がありません（段の名前を変えた・消した）。このまま進むと攻撃を終える");
	} else {
		ImGui::SetItemTooltip("%s", tip);
	}
}

// ===== 段の名前を変えたら、同じ攻撃の行き先も付け替える（名前を打ち換えただけで、行き先が外れないように）=====
void RenameLinks(std::vector<AttackStepData>& steps, const std::string& before, const std::string& after) {
	for (AttackStepData& step : steps) {
		for (AttackStepLink* link : {&step.next, &step.fail}) {
			if (link->jump == AttackStepJump::Step && link->step == before) {
				link->step = after;
			}
		}
	}
}

// ===== 段の並び =====
void DrawSteps(const PartDrawContext& draw, AttackData& attack) {
	ImGui::PushID("Steps");
	ImGui::SeparatorText("Steps");
	ImGui::SetItemTooltip("攻撃の段。上から順に進める（Next・On Fail で、ほかの段へ飛ばせる）");
	int removeStep = -1;
	int moveUp = -1; // この段を1つ上の段と入れ替える
	for (int i = 0; i < static_cast<int>(attack.steps.size()); ++i) {
		AttackStepData& step = attack.steps[i];
		ImGui::PushID(i);
		// ### の後ろを固定にする（名前を打ち換えても、開いたままにする）
		const std::string header = std::format("{}. {}  ({}, {:.2f}s)###step", i + 1, step.name, magic_enum::enum_name(step.stage), step.seconds);
		if (ImGui::TreeNodeEx(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
			const std::string nameBefore = step.name;
			AttackTableManager::DescribeStep(draw.ui, step);
			if (step.name != nameBefore) {
				RenameLinks(attack.steps, nameBefore, step.name);
			}
			DrawLinkCombo("Next###next", step.next, attack.steps, "時間が来た・部品が FinishStep を呼んだときの行き先");
			DrawLinkCombo("On Fail###fail", step.fail, attack.steps, "部品が FailStep を呼んだときの行き先（掴めなかった・着けなかった など）");
			DrawPartList(draw, "Step Parts", kStepPartsTip, step.parts, std::format("{} / {}", attack.name, step.name));
			// --- 並べ替え・消す（再生中は、敵が段の番号で覚えているので止める）---
			ImGui::BeginDisabled(draw.isLocked);
			ImGui::BeginDisabled(i == 0);
			if (ImGui::SmallButton("Up")) {
				moveUp = i;
			}
			ImGui::EndDisabled();
			ImGui::SameLine();
			ImGui::BeginDisabled(i + 1 >= static_cast<int>(attack.steps.size()));
			if (ImGui::SmallButton("Down")) {
				moveUp = i + 1;
			}
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ImGui::SmallButton("Remove Step")) {
				removeStep = i;
			}
			ImGui::EndDisabled();
			ImGui::TreePop();
		}
		ImGui::PopID();
	}
	// 配列を動かすのは、全部描いた後
	if (moveUp > 0) {
		std::swap(attack.steps[moveUp - 1], attack.steps[moveUp]);
	}
	if (removeStep >= 0) {
		attack.steps.erase(attack.steps.begin() + removeStep);
	}
	ImGui::BeginDisabled(draw.isLocked);
	if (ImGui::Button("Add Step")) {
		AttackStepData step;
		step.name = std::format("Step {}", attack.steps.size() + 1);
		attack.steps.push_back(std::move(step));
	}
	ImGui::EndDisabled();
	ImGui::PopID();
}

//=============================================================================
// 行を増やす・消す
//=============================================================================
// ===== フェーズ =====
void DrawPhases(const PartDrawContext& draw, AttackTable& table) {
	int removePhase = -1;
	for (int i = 0; i < static_cast<int>(table.phases.size()); ++i) {
		AttackPhaseData& phase = table.phases[i];
		ImGui::PushID(i);
		ImGui::SeparatorText(std::format("{}. {}", i + 1, phase.name).c_str());
		AttackTableManager::DescribePhase(draw.ui, phase, i == 0);
		DrawPartList(draw, "Idle Parts", kIdlePartsTip, phase.idleParts, phase.name);
		if (i != 0) {
			ImGui::BeginDisabled(draw.isLocked);
			if (ImGui::SmallButton("Remove Phase")) {
				removePhase = i;
			}
			ImGui::EndDisabled();
		}
		ImGui::PopID();
	}
	if (removePhase >= 0) {
		table.phases.erase(table.phases.begin() + removePhase);
		// 攻撃の「使えるフェーズ」も1つずつ詰める（後ろのフェーズの設定が、1つ前へずれないように）
		for (AttackData& attack : table.attacks) {
			std::ranges::shift_left(attack.usablePhases.begin() + removePhase, attack.usablePhases.end(), 1);
			attack.usablePhases.back() = true;
		}
	}
	ImGui::BeginDisabled(draw.isLocked || table.phases.size() >= kMaxAttackPhases);
	if (ImGui::Button("Add Phase")) {
		AttackPhaseData phase;
		phase.name = std::format("Phase {}", table.phases.size() + 1);
		table.phases.push_back(std::move(phase));
	}
	ImGui::EndDisabled();
}

// ===== 攻撃 =====
void DrawAttacks(const PartDrawContext& draw, AttackTable& table) {
	int removeAttack = -1;
	int copyAttack = -1;
	for (int i = 0; i < static_cast<int>(table.attacks.size()); ++i) {
		AttackData& attack = table.attacks[i];
		ImGui::PushID(i);
		// ### の後ろを番号にする（名前を打ち換えても、開いたままにする）
		if (ImGui::CollapsingHeader(std::format("{}###attack", attack.name).c_str())) {
			ImGui::Indent();
			AttackTableManager::DescribeAttack(draw.ui, attack, table.phases);
			DrawPartList(draw, "Attack Parts", kAttackPartsTip, attack.parts, attack.name);
			DrawSteps(draw, attack);
			ImGui::Spacing();
			ImGui::BeginDisabled(draw.isLocked);
			if (ImGui::SmallButton("Duplicate")) {
				copyAttack = i;
			}
			ImGui::SameLine();
			if (ImGui::SmallButton("Delete")) {
				removeAttack = i;
			}
			ImGui::EndDisabled();
			ImGui::Unindent();
			ImGui::Spacing();
		}
		ImGui::PopID();
	}
	// 配列を動かすのは、全部描いた後（描いている途中で動かすと、attack の参照が壊れる）
	if (copyAttack >= 0) {
		AttackData copy = table.attacks[copyAttack];
		copy.name += " Copy";
		table.attacks.insert(table.attacks.begin() + copyAttack + 1, std::move(copy));
	}
	if (removeAttack >= 0) {
		table.attacks.erase(table.attacks.begin() + removeAttack);
	}
	ImGui::BeginDisabled(draw.isLocked);
	if (ImGui::Button("Add Attack")) {
		AttackData attack;
		attack.name = std::format("Attack {}", table.attacks.size() + 1);
		table.attacks.push_back(std::move(attack));
	}
	ImGui::EndDisabled();
}

//=============================================================================
// Inspector
//=============================================================================
/// <summary>
/// .attacktable のファイルを Inspector で直す係
/// </summary>
class AttackTableAssetEditor final : public AssetEditor {
public:
	std::string_view GetExtension() const override { return AttackTableManager::kFileExtension; }
	std::string_view GetTypeName() const override { return kTypeName; }
	bool CanLoad(const std::filesystem::path& filePath) override { return AttackTableManager::Load(filePath) != 0; }

	bool Draw(const std::filesystem::path& filePath, ComponentUI& ui) override {
		const uint32_t handle = AttackTableManager::Load(filePath);
		const AttackTable* current = AttackTableManager::Get(handle);
		if (current == nullptr) {
			return false;
		}
		// 写しを直して、変わっていたら書き戻す（値は、再生中でも次のフレームからすぐ効く）
		AttackTable table = *current;
		const std::vector<std::string> partNames = AttackPartRegistry::GetNames();
		// 再生中は行・段・部品を増やす・消す・選び直すのを止める（敵が行・段・部品の番号で覚えているので）
		const PartDrawContext draw{ui, partNames, FindClipSource(handle), AttackTableSystem::IsAnyRunning()};
		AttackTableManager::DescribeTable(ui, table);
		if (draw.clipSource == 0) {
			ui.Label("部品の Clip の欄は名前を打つ（この表を使う敵を Animator ごとシーンに置くと、その Animator のファイルの名前から選べる）");
		}
		ImGui::SeparatorText("Phases");
		// フェーズと攻撃は、どちらも行の番号を ID にするので、区画ごとに枠を分ける（分けないと同じ番号の Name 欄がぶつかる）
		ImGui::PushID("Phases");
		DrawPhases(draw, table);
		ImGui::PopID();
		ImGui::Spacing();
		ImGui::SeparatorText("Attacks");
		ImGui::PushID("Attacks");
		DrawAttacks(draw, table);
		ImGui::PopID();
		ImGui::Spacing();
		ui.Label(draw.isLocked ? "再生中は値だけ直せる（行・段・部品の足し引きと部品の選び直しは Stop してから）"
		                       : "このファイルを選んだ敵みんなに効く（つまむ・打つのが終わると保存。Undo は無い。1つ前は .bak に残る）");
		if (table == *current) {
			return false;
		}
		AttackTableManager::Set(handle, table);
		return true;
	}

	void Save(const std::filesystem::path& filePath) override { AttackTableManager::Save(AttackTableManager::Load(filePath)); }
};
} // namespace

//=============================================================================
// 初期化
//=============================================================================
void AttackTableEditor::Initialize() { AssetInspector::Register(std::make_unique<AttackTableAssetEditor>()); }
#endif
```

### D-2 `Editor/Windows/AttackTableWindow.cpp`

`DrawStatus` の中、`const std::string state(...)` から `if (status.state == AttackTableState::Selecting) {` の行までを差し替える（その下の「残り時間」からは同じ）。

```cpp
	const std::string state(magic_enum::enum_name(status.state));
	ImGui::Text("Phase: %d %s", status.phase + 1, status.phaseName.c_str());
	ImGui::Text("State: %s", state.c_str());
	if (!status.isEnabled) {
		ImGui::SameLine();
		ImGui::TextColored(ImColor(kNgColor), "（AI 停止中）");
	}
	ImGui::Text("Attack: %s", status.attackName.empty() ? "-" : status.attackName.c_str());
	ImGui::SameLine();
	ImGui::TextDisabled("（最後に選んだ：%s）", status.lastAttackName.empty() ? "-" : status.lastAttackName.c_str());
	// --- 今の段（攻撃の間だけ。番号は 1 から）---
	if (status.step >= 0) {
		const std::string stage(magic_enum::enum_name(status.stage));
		ImGui::Text("Step: %d. %s", status.step + 1, status.stepName.c_str());
		ImGui::SameLine();
		ImGui::TextDisabled("（%s）", stage.c_str());
	}
	// --- 待ちの部品（Selecting の間だけ動く。残りの秒は下の棒が Min Idle Seconds の残り）---
	const AttackTable* table = AttackTableManager::Get(component->table);
	std::string idleParts;
	for (const AttackPartSlot& slot : table->phases[status.phase].idleParts) {
		idleParts += idleParts.empty() ? slot.name : ", " + slot.name;
	}
	ImGui::Text("Idle Parts: %s", idleParts.empty() ? "-" : idleParts.c_str());
	if (status.state == AttackTableState::Selecting) {
```

### D-3 Sample Animation と書いてあった説明

コメントと文だけ直す（動きは変わらない）。

`ECS/ComponentUI.h` の `ClipSourceScope` の説明：

```cpp
/// <para>Animator は自分のファイル、攻撃表はその表を使う敵の Animator のファイルを渡す。Script の値などを描く側が決める</para>
```

`ECS/ComponentUI.cpp` の ClipField の中のコメント：

```cpp
	// ファイルが決まっていない（攻撃表を使う敵がシーンに居ないなど）なら、名前を打つ欄にする
```

`Docs/Reference/25-HitDamage.md` の表全体の値の行：

```
  - Max Repeat（同じ攻撃を続けてよい回数）。部品の Clip の欄の候補は、この表を使う敵（Animator を持つ物）を開いているシーンに置くと、その Animator のファイルから出る（居なければ名前を打つ）。
```

`PlayAnimation` の Clip の Tip も直してある（B-4 のファイルに入っている）。

## パートE Sandbox で確かめる

### E-1 `Sandbox/Source/AttackParts/FaceTarget.cpp`（新しい）

通しの部品・待ちの部品に置く例（段をまたいで動く）。

```cpp
#include <HTTEngine/AI/AttackPart.h>
#include <HTTEngine/Math/MathUtility.h>

//=============================================================================
// 相手の方を向く（テスト用の部品。通しの部品・待ちの部品に置く）
//=============================================================================
// 段をまたいで動く例。攻撃の通しの部品に置くと、走る・掴む・跳ぶ のどの段の間も相手を向き続ける


class FaceTarget : public AttackPart {
public:
	// ===== 始まった：今の向きから回し始める =====
	void OnBegin(const AttackPartContext& context) override { yaw_ = GetEulerAngles(context.self.transform).y; }

	// ===== 毎フレーム：相手の方へ、なめらかに回す =====
	void OnUpdate(const AttackPartContext& context) override {
		if (!context.target) {
			return;
		}
		TransformComponent& transform = context.self.transform;
		const Vector3 toTarget = GetWorldPosition(context.target.transform) - GetWorldPosition(transform);
		const float targetYaw = MathUtility::DirectionToYaw(toTarget);
		yaw_ += MathUtility::DeltaAngle(yaw_, targetYaw) * MathUtility::CalcSmoothRate(context.deltaTime, turnSmoothTime_);
		SetEulerAngles(transform, {0.0f, yaw_, 0.0f});
	}

	void Fields(ComponentUI& ui) override { ui.Field("Turn Smooth Time", turnSmoothTime_, AtLeast(0.0f).Tip("向きが追いつくまでの秒（0 ならすぐ向く）")); }

private:
	float turnSmoothTime_ = 0.15f; // 向きが追いつくまでの秒
	float yaw_ = 0.0f;             // 今の向き（度）
};
ATTACK_PART(FaceTarget, "相手の方をなめらかに向く（通しの部品・待ちの部品に置く）");
```

### E-2 `Sandbox/Source/AttackParts/DashToTarget.cpp`（新しい）

秒ではなく「着いたら」で終わる段の例。

```cpp
#include <HTTEngine/AI/AttackPart.h>

//=============================================================================
// 相手へ走る（テスト用の段の部品）
//=============================================================================
// 秒ではなく「着いたら」で終わる段の例。Stop Distance まで近づいたら FinishStep() で次の段へ
// 段の Seconds までに着けなければ、そのまま次の段へ（Seconds が長さの上限になる）


class DashToTarget : public AttackPart {
public:
	// ===== 毎フレーム：地面に平らに、相手の方へ進む =====
	void OnUpdate(const AttackPartContext& context) override {
		if (!context.target) {
			FailStep(); // 相手が居ない（On Fail の行き先へ）
			return;
		}
		TransformComponent& transform = context.self.transform;
		Vector3 toTarget = GetWorldPosition(context.target.transform) - transform.translation;
		toTarget.y = 0.0f;
		const float distance = Length(toTarget);
		if (distance <= stopDistance_) {
			FinishStep(); // 着いた
			return;
		}
		const float move = (std::min)(speed_ * context.deltaTime, distance - stopDistance_); // 行き過ぎない
		transform.translation += toTarget * (move / distance);
	}

	void Fields(ComponentUI& ui) override {
		ui.Field("Speed", speed_, AtLeast(0.0f).Tip("走る速さ（m/秒）"));
		ui.Field("Stop Distance", stopDistance_, AtLeast(0.0f).Tip("相手までこの距離（m）に近づいたら、段を終える"));
	}

private:
	float speed_ = 10.0f;       // 走る速さ
	float stopDistance_ = 1.5f; // 着いたとみなす距離
};
ATTACK_PART(DashToTarget, "相手へ走る。近づいたら段を終える（相手が居なければ失敗）");
```

### E-3 `Sandbox/Source/AttackParts/GrabTarget.cpp`（新しい）

分かれ道の例。OnBegin で届くかを調べ、届かなければ `FailStep()`。

```cpp
#include <HTTEngine/AI/AttackPart.h>

//=============================================================================
// 相手を掴んで持ち上げる（テスト用の段の部品）
//=============================================================================
// 分かれ道の例。段に入ったときに相手が Range より遠ければ FailStep()（段の On Fail の行き先＝空振りの段へ）
// 掴めたら、段の間ずっと相手を頭の上に持ち上げ、段が終わったら放す


class GrabTarget : public AttackPart {
public:
	// ===== 段に入った：届くか調べる =====
	void OnBegin(const AttackPartContext& context) override {
		isHolding_ = false;
		if (!context.target) {
			FailStep();
			return;
		}
		Vector3 toTarget = GetWorldPosition(context.target.transform) - GetWorldPosition(context.self.transform);
		toTarget.y = 0.0f;
		if (Length(toTarget) > range_) {
			FailStep(); // 届かない（効くのは最初の OnUpdate の後）
			return;
		}
		isHolding_ = true;
	}

	// ===== 毎フレーム：掴んでいれば、相手を頭の上へ =====
	void OnUpdate(const AttackPartContext& context) override {
		if (!isHolding_ || !context.target) {
			return;
		}
		context.target.transform.translation = GetWorldPosition(context.self.transform) + Vector3{0.0f, holdHeight_, 0.0f};
	}

	// ===== 段が終わった（止められたときも）：放す =====
	void OnEnd(const AttackPartContext& /*context*/, AttackPartEnd /*reason*/) override { isHolding_ = false; }

	void Fields(ComponentUI& ui) override {
		ui.Field("Range", range_, AtLeast(0.0f).Tip("掴める距離（m）。段に入ったときにこれより遠ければ失敗"));
		ui.Field("Hold Height", holdHeight_, Tip("持ち上げる高さ（自分の足元から m）"));
	}

private:
	float range_ = 2.0f;      // 掴める距離
	float holdHeight_ = 3.0f; // 持ち上げる高さ
	bool isHolding_ = false;  // 掴んでいるか
};
ATTACK_PART(GrabTarget, "近くの相手を掴んで持ち上げる。届かなければ失敗");
```

### E-4 `Sandbox/Source/AttackParts/MoveVertical.cpp`（新しい）

「着地まで」の段の例。

```cpp
#include <HTTEngine/AI/AttackPart.h>

//=============================================================================
// 上下に動く（テスト用の段の部品）
//=============================================================================
// 跳ぶ・浮く・落ちる の段に使う。下へ動いて Ground Height に着いたら FinishStep()（「着地まで」の段）


class MoveVertical : public AttackPart {
public:
	// ===== 毎フレーム：上下に動かす =====
	void OnUpdate(const AttackPartContext& context) override {
		Vector3& position = context.self.transform.translation;
		position.y += speed_ * context.deltaTime;
		// 下へ動いていて、床に着いた
		if (speed_ < 0.0f && position.y <= groundHeight_) {
			position.y = groundHeight_;
			FinishStep();
		}
	}

	void Fields(ComponentUI& ui) override {
		ui.Field("Speed", speed_, Tip("上下の速さ（m/秒。上が +、下が -）"));
		ui.Field("Ground Height", groundHeight_, Tip("下へ動くとき、この高さ（m）に着いたら止まって段を終える"));
	}

private:
	float speed_ = 8.0f;        // 上下の速さ
	float groundHeight_ = 0.0f; // 床の高さ
};
ATTACK_PART(MoveVertical, "上下に動く。下へ動いて床の高さに着いたら段を終える");
```

### E-5 `Sandbox/Sandbox.vcxproj`・`Sandbox.vcxproj.filters`

`Sandbox.vcxproj`：`KeyConfigTest.cpp` の行の下に足す。

```xml
    <ClCompile Include="Source\AttackParts\DashToTarget.cpp" />
    <ClCompile Include="Source\AttackParts\FaceTarget.cpp" />
    <ClCompile Include="Source\AttackParts\GrabTarget.cpp" />
    <ClCompile Include="Source\AttackParts\MoveVertical.cpp" />
```

`Sandbox.vcxproj.filters`：フィルターと4つ。

```xml
    <Filter Include="Source\AttackParts">
      <UniqueIdentifier>{6b1f3c2a-7d4e-4f8a-9c21-3e5d8a7b4c10}</UniqueIdentifier>
    </Filter>
```

```xml
    <ClCompile Include="Source\AttackParts\DashToTarget.cpp">
      <Filter>Source\AttackParts</Filter>
    </ClCompile>
    <ClCompile Include="Source\AttackParts\FaceTarget.cpp">
      <Filter>Source\AttackParts</Filter>
    </ClCompile>
    <ClCompile Include="Source\AttackParts\GrabTarget.cpp">
      <Filter>Source\AttackParts</Filter>
    </ClCompile>
    <ClCompile Include="Source\AttackParts\MoveVertical.cpp">
      <Filter>Source\AttackParts</Filter>
    </ClCompile>
```

### E-6 `Sandbox/Resources/AttackTables/AttackStepTest.attacktable`（新しい）

フォルダ `AttackTables` を作って置く。0.3 の2つの攻撃（Max Repeat 0・Min Idle Seconds 1.5・待ちの部品 FaceTarget）。

```json
{
	"settings": {
		"maxRepeat": 0
	},
	"phases": [
		{
			"name": "Phase 1",
			"minIdleSeconds": 1.5,
			"idleParts": [
				{ "name": "FaceTarget", "fields": { "Turn Smooth Time": 0.15 } }
			]
		}
	],
	"attacks": [
		{
			"name": "Dash Grab",
			"weight": 1.0,
			"minDistance": 0.0,
			"maxDistance": 0.0,
			"cooldown": 0.0,
			"phase0": true,
			"parts": [
				{ "name": "FaceTarget", "fields": { "Turn Smooth Time": 0.05 } }
			],
			"steps": [
				{
					"name": "Crouch",
					"stage": "Windup",
					"seconds": 0.6,
					"parts": [],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "End", "step": "" }
				},
				{
					"name": "Dash",
					"stage": "Active",
					"seconds": 1.2,
					"parts": [
						{ "name": "DashToTarget", "fields": { "Speed": 10.0, "Stop Distance": 1.5 } }
					],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "Step", "step": "Miss" }
				},
				{
					"name": "Grab",
					"stage": "Active",
					"seconds": 1.0,
					"parts": [
						{ "name": "GrabTarget", "fields": { "Range": 2.0, "Hold Height": 3.0 } }
					],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "Step", "step": "Miss" }
				},
				{
					"name": "Release",
					"stage": "Recovery",
					"seconds": 0.6,
					"parts": [],
					"next": { "jump": "End", "step": "" },
					"fail": { "jump": "End", "step": "" }
				},
				{
					"name": "Miss",
					"stage": "Recovery",
					"seconds": 1.5,
					"parts": [],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "End", "step": "" }
				}
			]
		},
		{
			"name": "Jump Slam",
			"weight": 1.0,
			"minDistance": 0.0,
			"maxDistance": 0.0,
			"cooldown": 0.0,
			"phase0": true,
			"parts": [
				{ "name": "FaceTarget", "fields": { "Turn Smooth Time": 0.15 } }
			],
			"steps": [
				{
					"name": "Charge",
					"stage": "Windup",
					"seconds": 0.8,
					"parts": [
						{ "name": "HitboxWindow", "fields": { "Child": "Shockwave", "Window": "Warning" } }
					],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "End", "step": "" }
				},
				{
					"name": "Rise",
					"stage": "Windup",
					"seconds": 0.4,
					"parts": [
						{ "name": "MoveVertical", "fields": { "Speed": 10.0, "Ground Height": 0.0 } }
					],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "End", "step": "" }
				},
				{
					"name": "Hover",
					"stage": "Windup",
					"seconds": 0.6,
					"parts": [],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "End", "step": "" }
				},
				{
					"name": "Fall",
					"stage": "Active",
					"seconds": 3.0,
					"parts": [
						{ "name": "MoveVertical", "fields": { "Speed": -20.0, "Ground Height": 0.0 } }
					],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "End", "step": "" }
				},
				{
					"name": "Impact",
					"stage": "Active",
					"seconds": 0.2,
					"parts": [
						{ "name": "HitboxWindow", "fields": { "Child": "Shockwave", "Window": "Active" } }
					],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "End", "step": "" }
				},
				{
					"name": "Land",
					"stage": "Recovery",
					"seconds": 0.8,
					"parts": [],
					"next": { "jump": "Next", "step": "" },
					"fail": { "jump": "End", "step": "" }
				}
			]
		}
	]
}
```

### E-7 `Sandbox/Resources/scenes/AttackStepTest.scene.json`（新しい）

Player シーンの Cube を、ボスに入れ替えた物。

- Boss（id 30）：Attack Table（表は E-6・Target は Player）。子に Body（赤い箱）・Nose（黄色。前の向き）・Shockwave（Hitbox の円 4 m・Hitbox Telegraph の Show While Active）
- Player はプレハブのまま（W・A・S・D で動く）

```json
{
	"version": 5,
	"entities": [
		{
			"id": 1,
			"name": "GameCamera",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 5.0, -8.0],
					"rotation": [30.0, 0.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Camera": {
					"fovY": 60.0,
					"nearZ": 0.1,
					"farZ": 1000.0,
					"priority": 0,
					"backgroundType": "Skybox",
					"backgroundColor": [0.192, 0.302, 0.475],
					"gradientSkyColor": [0.36, 0.58, 0.86],
					"gradientHorizonColor": [0.86, 0.9, 0.95],
					"gradientGroundColor": [0.42, 0.4, 0.38],
					"gradientHorizonWidth": 0.15,
					"blendStyle": "Cut",
					"blendTime": 1.0,
					"blendEase": "InOutCubic",
					"timeMode": "Game"
				},
				"Camera Follow": {
					"enabled": true,
					"target": 15981731572122588503,
					"plane": "View",
					"mode": "Center",
					"offset": [0.0, 1.5],
					"zoneSpace": "World",
					"deadZone": [0.5, 0.0],
					"softZone": [6.0, 4.0],
					"groundSnapY": true,
					"smoothTime": 0.15,
					"showGizmo": true,
					"useBounds": false,
					"boundsMin": [-10.0, -10.0],
					"boundsMax": [100.0, 30.0]
				},
				"Camera Shake": {
					"enabled": true,
					"noisePosition": [0.0, 0.0, 0.0],
					"noiseRotation": [0.0, 0.0, 0.0],
					"noiseFrequency": 1.0,
					"noiseGain": 1.0,
					"impulseGain": 1.0,
					"impulseFrequency": 8.0,
					"impulseDamping": 0.2,
					"impulseRotation": 2.0
				}
			}
		},
		{
			"id": 2,
			"name": "Directional Light",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 3.0, 0.0],
					"rotation": [50.0, -30.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Directional Light": {
					"color": [1.0, 1.0, 1.0],
					"intensity": 1.0,
					"showIcon": true,
					"showRange": true
				}
			}
		},
		{
			"id": 3,
			"name": "Ground",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, -0.05, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [20.0, 0.1, 20.0]
				},
				"Collider": {
					"enabled": true,
					"isTrigger": false,
					"shape": "Box",
					"center": [0.0, 0.0, 0.0],
					"physicMaterial": "",
					"size": [1.0, 1.0, 1.0]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Box",
					"color": [0.5882353, 0.5882353, 0.5882353, 1.0],
					"intensity": 1.0,
					"surface": "Opaque",
					"texture": "",
					"uvScale": [1.0, 1.0],
					"shadingType": "HalfLambert",
					"specular": [0.0, 0.0, 0.0],
					"shininess": 32.0,
					"metallic": 0.0,
					"roughness": 0.5,
					"emissive": [0.0, 0.0, 0.0],
					"receivesDecals": true
				}
			}
		},
		{
			"id": 30,
			"name": "Boss",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 0.0, 6.0],
					"rotation": [0.0, 180.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Attack Table": {
					"enabled": true,
					"table": "resources/AttackTables/AttackStepTest.attacktable",
					"target": 15981731572122588503,
					"healthRatio": 1.0
				}
			}
		},
		{
			"id": 31,
			"name": "Body",
			"parent": 30,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 1.0, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [1.6, 2.0, 1.6]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Box",
					"color": [0.8627451, 0.23529412, 0.23529412, 1.0],
					"intensity": 1.0,
					"surface": "Opaque",
					"texture": "",
					"uvScale": [1.0, 1.0],
					"shadingType": "HalfLambert",
					"specular": [0.0, 0.0, 0.0],
					"shininess": 32.0,
					"metallic": 0.0,
					"roughness": 0.5,
					"emissive": [0.0, 0.0, 0.0],
					"receivesDecals": true
				}
			}
		},
		{
			"id": 32,
			"name": "Nose",
			"parent": 30,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 1.4, 0.9],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [0.4, 0.4, 0.4]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Box",
					"color": [0.98, 0.86, 0.2, 1.0],
					"intensity": 1.0,
					"surface": "Opaque",
					"texture": "",
					"uvScale": [1.0, 1.0],
					"shadingType": "HalfLambert",
					"specular": [0.0, 0.0, 0.0],
					"shininess": 32.0,
					"metallic": 0.0,
					"roughness": 0.5,
					"emissive": [0.0, 0.0, 0.0],
					"receivesDecals": true
				}
			}
		},
		{
			"id": 33,
			"name": "Shockwave",
			"parent": 30,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 0.0, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Hitbox": {
					"shapeType": "Circle",
					"shapeCenter": [0.0, 0.0, 0.0],
					"shapeRadius": 4.0,
					"shapeInnerRadius": 0.0,
					"shapeHeight": 3.0,
					"targets": -6,
					"instigator": 30,
					"phase": "Off",
					"warningSeconds": 0.0,
					"activateAfterWarning": false,
					"activeSeconds": 0.0,
					"rehitInterval": 0.0,
					"maxTargets": 0,
					"justMargin": 0.5,
					"justLeadTime": 0.3
				},
				"Hitbox Telegraph": {
					"enabled": true,
					"material": "",
					"showWhileActive": true,
					"order": 0
				}
			}
		},
		{
			"id": 15981731572122588503,
			"name": "Player",
			"parent": 0,
			"active": true,
			"prefab": "resources/prefabs/Player.prefab",
			"components": {
				"Transform": {
					"translation": [0.0, 2.0, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				}
			}
		}
	]
}
```

### E-8 確かめること

Development で起動し、Project ウィンドウで `scenes` の `AttackStepTest` を開いて Play。Attack Table ウィンドウ（いつも出ている。ほかのウィンドウとタブで重なっていれば、タブを押す）に、ボスの今の攻撃と段（Step）が出る。表の中身は、Project ウィンドウで `AttackTables` の `AttackStepTest` を選ぶと Inspector に出る。

| 確かめる事 | どうなればよいか |
|---|---|
| Dash Grab（近くに居る） | Step が Crouch → Dash → Grab → Release。Dash は着いた所で終わる（1.2 秒待たない）。Grab の間、プレイヤーがボスの頭の上に持ち上がる |
| Dash Grab（遠くへ逃げる） | Dash が 1.2 秒で終わり、Grab がすぐ失敗して **Miss**（長い硬直）へ。Release には行かない |
| Jump Slam | Charge の間だけ床に赤い円（予告）。Rise で上がり、Hover で止まり、Fall は**着地したフレームで**終わる（3 秒待たない）。Impact で一瞬赤い円（当たり）、Land |
| 通しの部品 | どの段の間も Nose がプレイヤーの方を向く |
| Stagger ボタン | どの段でも止まり、Shockwave の円が消える（HitboxWindow の OnEnd）。持ち上げたプレイヤーは落ちる |
| Inspector（再生中） | 段の Seconds・行き先・部品の値は直せて、すぐ効く。Add Step・Remove Part などは押せない |
| Inspector（停止中） | Add Step・Up・Down・Remove Step・Add Part ができる。段の名前を打ち換えると、その段を指している行き先も変わる |
| Clip の候補 | 停止中に AttackStepTest の表を選ぶと、Clip の欄（PlayAnimation を足したとき）にボスの Animator のファイルの名前が並ぶ。ボスの居ないシーン（SampleScene など）で同じ表を選ぶと、名前を打つ欄になり、その事を書いた一文が出る |

## 2章 AL4_01・TD2_2 の直し方

エンジンのサブモジュールをこのコミットへ進めたら、どちらのゲームも**部品のコードの名前を直し、表のファイルを新しい形に書き換える**と前と同じに動く。エンジンは前の形の表を読まない（1.5）ので、サブモジュールを上げるのと同じコミットで表も書き換える。ゲームの master は、このコミットを入れるまで前のエンジンのままなので影響しない。

1. `OnStage` → `OnStep`（override している所。中身はそのまま）
2. `context.stageTime` → `context.stepTime`、`context.stageDuration` → `context.stepDuration`、`GetStageProgress()` → `GetStepProgress()`

直す所（2026-11-17 に数えた。コンパイルのエラーでも分かる）：

| ゲーム | ファイル | 直す名前 |
|---|---|---|
| AL4_01 | `Source/Scripts/Enemy/AttackParts/Pounce.cpp` | OnStage 2・stageDuration 4・stageTime 2 |
| AL4_01 | `Source/Scripts/Enemy/AttackParts/StationaryAttack.cpp` | OnStage 2・stageDuration 3 |
| TD2_2 | `Source/Scripts/Boss/AttackParts/TackleAttack.cpp` | OnStage 2 |
| TD2_2 | `Source/Scripts/Boss/AttackParts/MissileAttack.cpp` | stageDuration 1・stageTime 1 |

TD2_2 の作業フォルダにある、まだコミットしていない `Source/AI/` の部品（AI_TackleAttack など）も同じに直す。
3. 攻撃表のファイルを、下の中身に丸ごと置き換える（前の表の値をそのまま新しい形にした物。2026-11-18 の各ゲームのファイルから作った。その後に値を直していたら、その分も直す）。チームの TD2_2 は、置き換えをだれか1人が行い、コミットする
4. `AttackTableStatus::stage` はそのまま使える（意味は「今の段の種類」）
5. Clip の候補は、表を開くときに敵を置いたシーンを開いておけば出る（1.6）

TD2_2 の `project/Resources/AttackTable/BossAttack.attacktable`（TD2_2 master 79ce452 の物から）：

```json
{
	"settings": {
		"maxRepeat": 2
	},
	"phases": [
		{
			"name": "Phase 1",
			"minIdleSeconds": 3.0,
			"idleParts": [
				{ "name": "BossStrafeIdle", "fields": { "Speed": 5.0, "Switch Time": 3.0 } }
			]
		}
	],
	"attacks": [
		{
			"name": "突進",
			"weight": 1.0,
			"minDistance": 0.0,
			"maxDistance": 0.0,
			"cooldown": 0.0,
			"phase0": true,
			"parts": [
				{ "name": "TackleAttack", "fields": { "Shake Strength": 0.1, "Speed": 25.0 } }
			],
			"steps": [
				{ "name": "Windup", "stage": "Windup", "seconds": 0.5, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Active", "stage": "Active", "seconds": 1.0, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Recovery", "stage": "Recovery", "seconds": 1.0, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } }
			]
		},
		{
			"name": "ミサイル",
			"weight": 1.0,
			"minDistance": 0.0,
			"maxDistance": 0.0,
			"cooldown": 0.0,
			"phase0": true,
			"parts": [
				{ "name": "MissileAttack", "fields": { "Prefab": "resources/prefabs/Missile.prefab", "Count": 3, "Launch Pitch": 45.0, "Spread Angle": 20.0 } }
			],
			"steps": [
				{ "name": "Windup", "stage": "Windup", "seconds": 0.5, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Active", "stage": "Active", "seconds": 0.5, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Recovery", "stage": "Recovery", "seconds": 1.0, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } }
			]
		}
	]
}
```

AL4_01 の `project/Resources/attackTable/Boss.attacktable`（AL4_01 の作業フォルダの物から）：

```json
{
	"settings": {
		"maxRepeat": 2
	},
	"phases": [
		{
			"name": "Phase 1",
			"minIdleSeconds": 0.8,
			"idleParts": [
				{ "name": "Chase", "fields": { "moveSpeed": 5.0, "stopDistance": 5.0, "resumeMargin": 0.5, "turnSmoothTime": 0.3, "idleClip": "Idle", "walkClip": "Walk", "walkAnimSpeed": 1.0 } }
			]
		}
	],
	"attacks": [
		{
			"name": "Pounce",
			"weight": 1.0,
			"minDistance": 6.0,
			"maxDistance": 0.0,
			"cooldown": 3.0,
			"phase0": true,
			"parts": [
				{ "name": "Pounce", "fields": { "leapSeconds": 0.8, "leapHeight": 3.0, "maxLeapDistance": 14.0, "turnSmoothTime": 0.15, "impactPrefab": "resources/prefabs/PounceImpact.prefab", "crouchClip": "Pounce_Windup", "leapClip": "Pounce_Leap", "activeClip": "Pounce_Active", "recoveryClip": "Pounce_Recovery" } }
			],
			"steps": [
				{ "name": "Windup", "stage": "Windup", "seconds": 1.2, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Active", "stage": "Active", "seconds": 0.1, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Recovery", "stage": "Recovery", "seconds": 1.0, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } }
			]
		},
		{
			"name": "Tail Sweep",
			"weight": 1.0,
			"minDistance": 0.0,
			"maxDistance": 7.0,
			"cooldown": 2.0,
			"phase0": true,
			"parts": [
				{ "name": "StationaryAttack", "fields": { "windupClip": "TailSweep_Windup", "activeClip": "TailSweep_Active", "recoveryClip": "TailSweep_Recovery", "hitbox": "Tail Sweep Hitbox", "faceTargetInWindup": false, "turnSmoothTime": 0.2 } }
			],
			"steps": [
				{ "name": "Windup", "stage": "Windup", "seconds": 0.9, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Active", "stage": "Active", "seconds": 0.3, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Recovery", "stage": "Recovery", "seconds": 0.8, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } }
			]
		},
		{
			"name": "Attack 3",
			"weight": 1.0,
			"minDistance": 0.0,
			"maxDistance": 0.0,
			"cooldown": 0.0,
			"phase0": true,
			"parts": [],
			"steps": [
				{ "name": "Windup", "stage": "Windup", "seconds": 0.5, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Active", "stage": "Active", "seconds": 0.5, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Recovery", "stage": "Recovery", "seconds": 1.0, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } }
			]
		},
		{
			"name": "Attack 4",
			"weight": 1.0,
			"minDistance": 0.0,
			"maxDistance": 0.0,
			"cooldown": 0.0,
			"phase0": true,
			"parts": [],
			"steps": [
				{ "name": "Windup", "stage": "Windup", "seconds": 0.5, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Active", "stage": "Active", "seconds": 0.5, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } },
				{ "name": "Recovery", "stage": "Recovery", "seconds": 1.0, "parts": [], "next": { "jump": "Next", "step": "" }, "fail": { "jump": "End", "step": "" } }
			]
		}
	]
}
```

その後で、段に分けたい攻撃から少しずつ分ける。たとえば TD2_2 の TackleAttack なら：

```
Attack Parts：TackleSetup（OnBegin で SetFrontCatch(true)、OnEnd で false・StopShake）
Steps：
  1. Charge  Windup   1.0  TackleShake（向き合わせ・震え）・HitboxWindow（TackleTelegraph・Warning）・チャージの粒を出す部品
  2. Run     Active   1.5  RunStraight（壁に着いたら FinishStep）・HitboxWindow（TackleHitbox・Active）
  3. Stop    Recovery 1.0
```

`isRunning_` と `switch (context.stage)` が消え、RunStraight は「まっすぐ走って、壁で段を終える」だけになる。

## 3章 次の候補

- **段の間の値渡し**（攻撃1回分のメモ）：今は、掴んだ相手は context.target、分かれ道は FailStep で足りている。「溜めた量で撃つ数を変える」のように、前の段の部品が決めた値を後の段で使いたくなったら、`AttackPartContext` に攻撃1回分の名前 → 値の表を足す
- **段の中の時刻で出す出来事**（0.3 秒で弾を撃つ など）：今は部品が `context.stepTime` を見て書く。よく使うなら、Timeline のイベントのように段に時刻と部品を並べる
- **Attack Table を Remove したときの OnEnd**：今は Update の頭で実行中の値を捨てるだけで、部品に OnEnd が来ない（前から）。Component がもう無いので、context の target を実行中の値に持っておく必要がある
- **待ちの部品の頼み**：今は捨てている。「近づき終えたら Min Idle Seconds を待たずに選ぶ」のような使い道が出たら意味を決める
- **エンジンの部品を増やす**：相手を向く・粒を出す・音を鳴らす・Prefab を出す。どのゲームでも同じ書き方になる物から
