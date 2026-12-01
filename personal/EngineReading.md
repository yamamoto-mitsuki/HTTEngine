参照：
- [Docs/ARCHITECTURE.md](../Docs/ARCHITECTURE.md)（なぜその形か・フレームの順番・生成と破棄の決まり）
- [project/HTTEngine/Engine.cpp](../project/HTTEngine/Engine.cpp)（起動・フレームの頭と終わり・終了）
- [project/HTTEngine/Window/WindowManager.cpp](../project/HTTEngine/Window/WindowManager.cpp)（1フレームの更新と描画の本体）
- [project/HTTEngine/Systems/EngineSystems.cpp](../project/HTTEngine/Systems/EngineSystems.cpp)（全 System の登録と呼ぶ順番＝System の目次）
- [Docs/Tasks/FrameLoop.md](../Docs/Tasks/FrameLoop.md)（1フレームの進め方の記録）

# エンジンを全部読む順番

目標：「この処理はどこでしているか」「何ができないか（なぜか）」を、コードを開かずに答えられるようにする。

エンジンは約 7.5 万行ある（2026-11-18）。頭から順に読むと迷子になるので、**外側から内側へ、層ごとに**読む。
内側の層は、読み終えるまで「箱」として扱う（例：段階4 では `RenderQueue` は「描く物を積む所」とだけ覚え、中は段階5 で開く）。

## 1つの分野の読み方（毎回同じ）

1. **.h を先に読む**。public な関数が「できること」で、無い関数が「できないこと」。
2. **呼ばれている所を探す**（VS の「すべての参照を検索」＝ Shift+F12）。フレームのどこで呼ばれるかを [1フレームの図](#段階1-骨組み1フレームの流れ) に書き込む。
3. **分からない行はブレークポイントを置いて止める**。コールスタックで「どこから来たか」、F11 で「どこへ行くか」を見る。
4. **何も見ずに書く**：その分野を3行で説明し、下の「答えられるか」の質問に答え、「できないこと」を書き出す。答えられなかった所だけ読み直す。

ノートは自分の言葉で書く（コメントを写すのではなく）。

---

## 段階0 土台（約 4,000 行。ざっと読む）

全部のコードが使う道具。細かく覚えず、「何があるか」だけ分かればよい。中身は使う所に来たら戻って読む。

- [ ] `Diagnostics/HTTAssert.h`・`Diagnostics/LogManager.h`（止める・ログを出す）
- [ ] `Core/Handle.h`・`Core/SlotMap.h`（番号で物を指す仕組み。段階2 の土台なので、ここはしっかり読む）
- [ ] `String/FixedString.h`（Component に std::string を持たせない代わり）
- [ ] `Core/FixedList.h`・`Core/NameList.h`
- [ ] `Time/EngineTime.h`（deltaTime・止める・スロー）
- [ ] `Math/` は .h だけ（Vector3・Matrix4x4・Quaternion・MathUtility・Easing・Color）

答えられるか：
- [ ] Handle が指していた物が消えた後に、その Handle で取ろうとすると何が起きる？
- [ ] ゲームのスローと一時停止は、それぞれ deltaTime のどこに掛かる？

## 段階1 骨組み：1フレームの流れ（約 1,200 行）

ここで「1フレームの図」を手で描く。この先の分野は全部、この図のどこかに入る。

- [ ] `project/Sandbox/main.cpp`（ループ：ProcessMessage → BeginFrame → UpdateAll → DrawAll → EndFrame）
- [ ] `Engine.cpp`
  - `Initialize`：作る順番（DirectXCommon → 各 Manager → EngineSystems → ウィンドウ）。なぜその順か
  - `BeginFrame`・`EndFrame`・`Finalize`：消す順番がなぜ作る順の逆でない所があるか
- [ ] `Window/WindowManager.cpp`
  - `UpdateAll`：FlushPending → 入力 → SceneManager::Update → EngineSystems::Update
  - `DrawAll`：描く物を積む（GPU にはまだ何も行かない）
  - `PreRenderAll`：本当に描く（Debug は EditorViewport、Release は SceneRenderer::RenderToWindow）
  - `PostRenderAll`：実行・Present・GPU を待つ・積んだ物を空にする
- [ ] `Window/Win32Window.cpp`（OS のウィンドウ・メッセージ）

答えられるか：
- [ ] キー入力はフレームのどこで読む？ フレームの途中で押されたキーはいつ分かる？
- [ ] CPU が GPU を待つのはどこ？ 待っている間 CPU は何もできないのはなぜ？
- [ ] ウィンドウの大きさを変えたら、いつ反映される？
- [ ] Debug と Release で描画の道が分かれるのはどこ？

## 段階2 ECS：Entity と Component の仕組み（約 4,000 行。一番大事）

- [ ] [ARCHITECTURE.md](../Docs/ARCHITECTURE.md) をもう一度（ここからが本番なので）
- [ ] `ECS/Entity.h`
- [ ] `ECS/ComponentStorage.h`（型ごとの配列）
- [ ] `ECS/EntityManager.h` → `.cpp`（Create・Destroy・Add・Get・ForEach・FlushComponentChanges・FlushDestroy・UpdateTransforms）
- [ ] `Components/Core/TransformComponent.h`（親子・ワールド行列）
- [ ] `ECS/ComponentUI.h` → `.cpp`（`ui.Field` が Inspector・書く・読むの3通りに化ける仕組み）
- [ ] `ECS/ComponentSerializer.h` → `.cpp`・`Components/EngineComponents.cpp`
- [ ] `Editor/Inspector/ComponentEditor.h`（Add Component の一覧に出る仕組み。エディタだがここで読む）
- [ ] `ECS/GameComponent.h`（COMPONENT・SYSTEM マクロ＝上の全部を1行にまとめた物）
- [ ] `ECS/Script.h`・`ECS/GameObject.h`（振る舞いを持ってよい例外）
- [ ] `ECS/Layers.h`

答えられるか：
- [ ] Update の途中で AddComponent したら、いつから ForEach に出てくる？
- [ ] ForEach の中で Destroy したら、その Entity はいつ消える？ その場で消さないのはなぜ？
- [ ] Component に std::string・ポインタ・virtual を持たせられないのはなぜ？ 代わりに何を使う？
- [ ] Inspector と保存が1つの関数で済むのはなぜ？
- [ ] ForEach を途中で抜けられないのはなぜ？（FogSystem::Update のコメント）

## 段階3 シーン（約 3,100 行）

- [ ] `Scene/IScene.h`・`Scene/DefaultScene.cpp`
- [ ] `Scene/SceneManager.cpp`（Update の頭：シーンの入れ替え・Play / Stop / Restart・保存・最後の UpdateTransforms → シーンの Update → Script → SYSTEM → LateUpdate）
- [ ] `Scene/SceneSerializer.cpp`（.scene.json の読み書き）
- [ ] `Scene/SceneTransition.cpp`（切り替えの幕）
- [ ] `Scene/Prefab/`：PrefabManager → PrefabRecords → PrefabOverrides → PrefabDiff

答えられるか：
- [ ] Play を押した瞬間に何が退避され、Stop で何が戻る？ 戻らない物は？
- [ ] LoadScene を呼んだら、いつ切り替わる？
- [ ] Prefab から置いた物の「上書き」は、ファイルにどう書かれる？

## 段階4 ゲームが動く仕組み：入力と System（約 3 万行。分野ごとに）

[EngineSystems.cpp](../project/HTTEngine/Systems/EngineSystems.cpp) が目次。1分野ごとに「Component の .h → System の .h → System の .cpp → 使っている Manager」の順で読む。
描画（RenderQueue・SceneRenderer）は、ここではまだ箱。

- [ ] 入力：`Input/InputManager` → Keyboard・Mouse・XInputGamepad → `Input/Action/`（GameInput・InputActionMap・InputBinding・InputRebinder・InputActionFile）
- [ ] Script：`Systems/Gameplay/ScriptSystem`（Awake・Start・Update・LateUpdate・OnDestroy をいつ呼ぶか）
- [ ] 練習台：`Systems/Rendering3D/FogSystem`（一番小さい Component＋System。79 行）
- [ ] 3D の描画の入口：ModelRenderSystem → PrimitiveRenderSystem → PolygonShape・ArrowStrip・DecalRender
- [ ] ライト：`Systems/Lighting/LightSystem`
- [ ] カメラ：`Camera/Camera` → `Systems/Camera/CameraSystem` → Follow・Orbit・LookAt・Path・Shake・Volume
- [ ] 当たりと物理：`Collision/Collision`（形どうしの判定。Component を知らない）→ CollisionSystem → `Physics/MotionQuery` → PhysicsSystem → CharacterControllerSystem → WindZone・ElasticSurface・PhysicMaterialManager
- [ ] 音：`Sound/SoundManager`・SoundDecoder → `Systems/Audio/AudioSystem`
- [ ] アニメ：`Graphics/Animation/`（AnimationManager・AnimationPlayer）→ AnimationSystem
- [ ] エフェクト：`Particle/` → ParticleSystem・ParticleSpawn → TrailSystem
- [ ] カーブと Timeline：`Curve/` → `Timeline/`（Track・Playhead・Manager）→ TimelineSystem・TimelineTriggerSystem
- [ ] UI：`UI/UIScreen`・`UI/GlobalVariables` → SpriteRenderSystem → Text・VectorShape・Polyline・UIMask・UIState・UIWorldFollow
- [ ] 攻撃：`Combat/` → HitSystem → DamageSystem → HitboxTelegraph → `AI/`（AttackTableManager・AttackPart）→ AttackTableSystem
- [ ] TriggerActivatorSystem

答えられるか：
- [ ] Script の Update は、物理・アニメ・Timeline より前か後か？ それで何が困らずに済んでいる？
- [ ] 当たりの結果を Script が読めるのはどのフレーム？
- [ ] Character Controller と Rigidbody はどちらが先に動く？ なぜ？
- [ ] 停止中（Editing）でも動く System はどれ？
- [ ] UpdateTransforms が1フレームに何回も呼ばれるのはなぜ？
- [ ] 分野ごとに「できないこと」を3つずつ（例：Fog は有効な物を1つしか使わない）

## 段階5 描画（約 1.5 万行＋シェーダー）

段階4 で「積む」まで見たので、ここは「積んだ物が画面になるまで」。

- [ ] `Graphics/Renderer/DrawRequest.h`（何を積むか）
- [ ] `Graphics/Renderer/RenderQueue`（積む・並べる・Flush）
- [ ] `Graphics/Renderer/SceneRenderer`（1つのカメラで描く順番：シャドウマップ → 深度プリパス → 影の量 → 不透明 → デカール → 被写界深度の前の粒 → 被写界深度 → 半透明 → ポスト → UI。`RenderWorldForPost` から追う）
- [ ] `Editor/Viewport/EditorViewport.cpp` の `Render`（Scene ビューと Game ビューで2回描く）
- [ ] `Graphics/Renderer/Renderer`・`RenderContext`・`SkinCache`・`GameScreen`
- [ ] パイプライン：`Graphics/Pipeline/`（ShaderConstants・ShaderPackageLoader・ShaderCompiler・RootSignatureManager・PSOManager・RenderStates・VertexFormat）と `Shader/` の .hlsl
- [ ] GPU の土台：`Graphics/GPU/`（DirectXCommon・DescriptorAllocator・UploadContext・FrameUploadBuffer・GpuResources）
- [ ] 描く先：`Graphics/RenderTarget/`
- [ ] 読み込み：`Graphics/Texture/`・`Graphics/Model/`・`Graphics/Material/`・`Graphics/Text/`
- [ ] 影：`Graphics/Shadow/`
- [ ] ポスト：`Graphics/PostEffect/`（Bloom・DepthOfField・Lens）
- [ ] IBL：`Graphics/IBL/`
- [ ] Compute：`Graphics/Compute/`
- [ ] 計測：`Graphics/Profiling/`・`Graphics/Diagnostics/`

答えられるか：
- [ ] ModelRenderer を付けた物が、GPU の命令になるまでにどこを通る？
- [ ] 半透明の並び順はどこで決める？
- [ ] シェーダーを書き換えたら、Debug と Release でどこから読まれる？
- [ ] GPU の物（テクスチャなど）を消してよいのはいつ？

## 段階6 エディタ（約 1.6 万行。Debug・Development だけ）

- [ ] `Editor/ImGuiManager`（ImGui の開始と終わり・ドッキング）
- [ ] `Editor/Windows/`：ControlWindow → HierarchyWindow → InspectorWindow → ProjectWindow → SettingsWindow → SceneDialogs → 残り
- [ ] `Editor/Inspector/`（手書きの Editor：Transform・ModelRenderer・Light・Script・アセットの Inspector）
- [ ] `Editor/History/EditorHistory`（Undo）
- [ ] `Editor/Viewport/`（ScenePicking・ViewSettings・SceneVisibility・EditorOverlay）
- [ ] `Editor/Gizmos/`
- [ ] `Editor/Assets/`・`Editor/Keymap/`・`Editor/Widgets/`・`Editor/Timeline/`

答えられるか：
- [ ] Undo は何を取っておいて、どうやって戻す？ Undo で戻せない操作は？
- [ ] Scene ビューでクリックした物は、どうやって選ばれる？
- [ ] Hierarchy で Entity を消したら、いつ本当に消える？

---

## 読まなくてよい所

- `project/externals/`（外部ライブラリ）
- `Math/` の .cpp（式は、使う所で必要になったら）
- 同じ形のくり返し（例：Systems/UI の各 System は、1つ読めば残りは違う所だけ見ればよい）

## 進み具合のメモ

（読み終えた日・つまずいた所・自分で書いた説明へのリンク）
