参照：[DirectXCommon.h](../../project/HTTEngine/Graphics/GPU/DirectXCommon.h)・[DirectXCommon.cpp](../../project/HTTEngine/Graphics/GPU/DirectXCommon.cpp)・[DescriptorAllocator.cpp](../../project/HTTEngine/Graphics/GPU/DescriptorAllocator.cpp)・[FrameUploadBuffer.h](../../project/HTTEngine/Graphics/GPU/FrameUploadBuffer.h)・[WindowManager.cpp（PostRenderAll）](../../project/HTTEngine/Window/WindowManager.cpp)・[RenderWindow.cpp（Resize）](../../project/HTTEngine/Graphics/RenderTarget/RenderWindow.cpp)・[RenderContext.cpp](../../project/HTTEngine/Graphics/Renderer/RenderContext.cpp)・[SceneRenderer.cpp（UploadCameraCB）](../../project/HTTEngine/Graphics/Renderer/SceneRenderer.cpp)・[Skybox.cpp](../../project/HTTEngine/Scene/Skybox.cpp)・[BloomPass.cpp](../../project/HTTEngine/Graphics/PostEffect/BloomPass.cpp)・[DepthOfFieldPass.cpp](../../project/HTTEngine/Graphics/PostEffect/DepthOfFieldPass.cpp)・[LensPass.cpp](../../project/HTTEngine/Graphics/PostEffect/LensPass.cpp)・[SkinCache.cpp](../../project/HTTEngine/Graphics/Renderer/SkinCache.cpp)・[GPUProfiler.cpp](../../project/HTTEngine/Graphics/Profiling/GPUProfiler.cpp)・[ImGuiManager.cpp](../../project/HTTEngine/Editor/ImGuiManager.cpp)・[imgui_impl_dx12.cpp（numFramesInFlight の使い方）](../../project/externals/imgui/imgui_impl_dx12.cpp)・[Engine.cpp（EndFrame・Finalize）](../../project/HTTEngine/Engine.cpp)・[FrameLoop.md（Step 4 の検討）](FrameLoop.md)・[1章 全体（フレームの順番）](../Reference/01-Overview.md)・[18章 だめな例](../Reference/18-Pitfalls.md)
外の資料：[D3D12HelloFrameBuffering（Microsoft のサンプル）](https://github.com/microsoft/DirectX-Graphics-Samples/tree/master/Samples/Desktop/D3D12HelloWorld/src/HelloFrameBuffering)・[Fence-Based Resource Management](https://learn.microsoft.com/windows/win32/direct3d12/fence-based-resource-management)・[Using Resource Barriers（ExecuteCommandLists の境目で状態が戻る話）](https://learn.microsoft.com/windows/win32/direct3d12/using-resource-barriers-to-synchronize-resource-states-in-direct3d-12)・[Non-Shader Visible Descriptor Heaps（RTV・DSV は積むときに写される）](https://learn.microsoft.com/windows/win32/direct3d12/non-shader-visible-descriptor-heaps)

# CPU と GPU を重ねて動かす（frames in flight）

ブランチ：`feature/FramesInFlight`（`develop` の 3a7c428 から）。
2026-12-03 にパート A〜G と 6章を本体へ直接入れた（A〜F を kFramesInFlight = 1 で挟まず、最初から 2 で入れた）。Debug・Release のビルドは通った。Debug の Sandbox を起動して 100 秒、落ちずに動くところまで見た（Play・FPS など 5章の手での確かめはまだ）。

## 1. 何のためか

- Sandbox の `PrimitiveInstancingTest`（Primitive 4000 個）を Debug で動かすと **30FPS**。Profiler では GPU が約 20ms、CPU（Update＋Render）が約 13ms。
- 今は、フレームの終わり（`WindowManager::PostRenderAll`）で `DirectXCommon::WaitForGPU()` を呼び、GPU が全部描き終わるまで CPU が止まっている。だから **1フレームの時間 ＝ CPU ＋ GPU**（13 ＋ 20 ≒ 33ms）になる。
- これを「GPU に出したら、終わりを待たずに次のフレームへ進む。待つのは、2フレーム前に同じ置き場を使ったフレームが終わるのだけ」にする。CPU がフレーム N＋1 を作っている間に GPU がフレーム N を描くので、**1フレームの時間 ≒ CPU と GPU の大きい方**（20ms）になる。見込みは **50FPS くらい**。
- `Present(1, 0)`（垂直同期）なので、どれだけ速くなっても 60 で頭打ち。
- アップロード用のメモリ（`FrameUploadBuffer` の 64MB）は置き場を2つ持つので、**64MB 増える**（全部で 128MB）。

```
今：   CPU [N作る]---------待つ---------[N+1作る]---------待つ---------
       GPU           [N描く]                      [N+1描く]
後：   CPU [N作る][N+1作る][N+2作る]          （N+2 を作る前に、N が終わるのだけ待つ）
       GPU           [N描く  ][N+1描く ][N+2描く ]
```

## 2. 今の形と、重ねると壊れる所

「GPU が終わるまで待つ」に頼っている所が、次の6つある。重ねると、どれも「GPU がまだ使っている物を CPU が書き換える・消す」になる。

| 頼っている所 | 今 | 重ねると |
|---|---|---|
| コマンドアロケータ（`DirectXCommon::commandAllocator_`） | 1つを毎フレーム `Reset` | GPU が読んでいる途中のコマンドを消す（デバッグレイヤーが「使用中のアロケータを Reset した」で止まる） |
| CPU が毎フレーム書く Upload ヒープ | `RenderContext` の `FrameUploadBuffer`・ライト3つ、`SceneRenderer` の `cameraCB_`、`Skybox`・`BloomPass`・`DepthOfFieldPass`・`LensPass` の `cb_` | GPU がフレーム N の値を読む前に、CPU がフレーム N＋1 の値で上書きする（ちらつく・別のビューのカメラで描かれる） |
| 実行中に放す GPU の物 | `SkinCache` の使われなくなった出力、シーンを変えたときの `IBLEnvironment`（RenderTextureCube・RenderTexture・定数）、`ShadowMap` の作り直し、Project ウィンドウのサムネイル | GPU がまだ読んでいる物が消える（デバッグレイヤーの OBJECT_DELETED_WHILE_STILL_IN_USE・落ちる） |
| SRV スロットの配り直し | `FreeSRVSlot` → フレームの終わりの `WaitForGPU` の後に `RecycleFreedSRVSlots` | 前のフレームのコマンドがまだ読んでいるスロットに、別の絵の SRV が書かれる |
| GPU の時間（`GPUProfiler`） | 読み戻しのバッファ1つを、`WaitForGPU` の後に読む | GPU がまだ書いていない（前の前のフレームの）tick を読む |
| ImGui | `NumFramesInFlight = kSwapChainBufferCount`（たまたま 2） | 値は同じだが、意味が違う定数を使っている |

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| 枠の数の定数 | `DirectXCommon::kFramesInFlight = 2`。`kSwapChainBufferCount` とは別 | スワップチェーンの枚数は「画面に出す絵の枚数」、枠の数は「GPU に出したまま待っていないフレームの数」で、別の話（[FrameLoop.md](FrameLoop.md) の決めたこと）。ウィンドウが複数あるとスワップチェーンも複数あるので、枠の番号はスワップチェーンの番号（`GetCurrentBackBufferIndex`）ではなく、自分で数える |
| 枠の番号を持つ所 | `DirectXCommon`（`GetFrameIndex`）。枠ごとに持つ物（RenderContext の置き場・GPUProfiler の読み戻し）は、それぞれが自分の `std::array<…, kFramesInFlight>` を持ち、この番号で選ぶ | 「いつ GPU が終わったか」を知っているのはフェンスを持つ DirectXCommon だけ。枠ごとの中身は持ち主のクラスに置く（DirectXCommon が描画の中身を知らないように） |
| フレームの終わりの関数 | `DirectXCommon::MoveToNextFrame()`：Signal → 枠を進める → その枠の値まで待つ → その枠のアロケータ・コマンドリストを `Reset` → その枠で遅らせていた解放・SRV スロットを片付ける | D3D12HelloFrameBuffering と同じ形。片付けを同じ関数に入れると、「待った後でないと片付けてはいけない」を呼ぶ側が気にしなくてよい |
| `WaitForGPU`・`ExecuteAndWait` | 残す。全部止めたいとき（終了・ウィンドウの大きさ変更・テクスチャや IBL の読み込み）だけ使う。`ExecuteAndWait` は今の枠のアロケータを `Reset` する | 全部待った後なので、今の枠のアロケータを空にしてよい |
| CPU が毎フレーム書く物 | 全部 `RenderContext` の `FrameUploadBuffer` に寄せる。置き場を枠ごとに持ち、`ResetFrame` で今の枠の物に切り替える。専用のリング（`cameraCB_`・各パスの `cb_`・`slot_`・`ResetSlot`・`ResetViewIndex`）は全部消す | 書き込み位置を決める仕組みを1つにする（[FrameLoop.md](FrameLoop.md) の Step 1 の理由と同じ）。それぞれのクラスが自分のリングを枠ごとに持つと、同じコードが5か所に増える。上限（`kMaxPassPerFrame` など）も要らなくなる |
| ライト | `SetFrameLights` は値を覚えるだけ。最初に描くとき（`DrawMesh`）に今の枠の置き場へ1回だけ書き、その場所をフレームの間、全描画で使う | 前は「場所が固定なので `FrameUploadBuffer` に入れない」と決めていた（FrameLoop.md）。重ねると固定の場所は上書きされるので、この理由が無くなった。`SetFrameLights` が呼ばれないフレーム（ライトの System が回らないとき）も、覚えた値をその枠に書くので、古い枠の場所を指さない |
| 実行中に放す GPU の物 | `DirectXCommon::DeferRelease(ComPtr)` を足す。今の枠の列に入れ、その枠のフェンスが過ぎたら（ここから `kFramesInFlight` 回目の `MoveToNextFrame`）放す。呼ぶのは、その物の持ち主（デストラクタ・作り直す所） | すでに持ち主のデストラクタで `FreeSRVSlot` を呼んでいる（同じ考え）。持ち主が消すときに1行足すだけで、呼ぶ側（シーンの切り替えなど）は何も気にしなくてよい |
| `DeferRelease` の引数の型 | `Microsoft::WRL::ComPtr<IUnknown>` | リソース・ヒープ・PSO・ルートシグネチャ、全部 `IUnknown` から来ているので1つの列に入る。`ComPtr<ID3D12Resource>` は `std::move` で渡せば、そのまま `ComPtr<IUnknown>` になる |
| SRV スロットの配り直し | 待つのは `DirectXCommon`（枠ごとの `freedSrvSlots`）。`DescriptorAllocator` は番号を配るだけにして、`Free` はすぐ配れる列に戻す（`pendingFree_`・`RecycleFreed` は消す） | 「GPU が使い終わったか」で待つのは、`DeferRelease` と同じ仕事。同じ所（枠）に置くと、待ち方が1つになる。DescriptorAllocator は番号の係だけになる |
| 2回返したかの確かめ | `DirectXCommon::FreeSRVSlot` で、全部の枠の `freedSrvSlots` を見る。`DescriptorAllocator::Free` は配れる列を見る | 前と同じく、同じ番号を2回返したらその場で止まる |
| RTV・DSV のヒープ | 遅らせない（すぐ放してよい） | シェーダーから見えないヒープの中身は、`OMSetRenderTargets`・`Clear〜View` を積むときにコマンドへ写される（参照のページ）。GPU が読むのはリソースだけ |
| 終了 | `Engine::Finalize` の最初で `WaitForGPU`。`DirectXCommon::Release` でも待つ | 最後のフレームは、まだ GPU で動いているかもしれない。今は `GPUProfiler`・`PSOManager`・`SceneRenderer` が、`WindowManager::Finalize`（の `WaitForGPU`）より先に消えている |
| ウィンドウの大きさ変更 | `RenderWindow::Resize` はいつも `WaitForGPU` する（`needWait` の引数を消す） | スワップチェーンを作り直すには、どの枠のコマンドも前の絵を使っていてはいけない。今まで `false` で呼んでいた `PostRenderAll` は、直前の `WaitForGPU` に頼っていた |
| GPU の時間 | `GPUProfiler` のクエリヒープと読み戻しのバッファを枠ごとに持つ。`Readback` は、`MoveToNextFrame` で待った枠（＝GPU が終わった枠）を読む | 表示は **1フレーム遅れ**になる（1つ前のフレームの時間）。Profiler の目安としては困らない |
| `GPUProfiler::BeginFrame` | Release でも呼ぶ（今は `USE_IMGUI` の中） | 今の枠を選ぶのに要る。今は Release で区間の数が 0 に戻らず、増え続けていた |
| ImGui | `initInfo.NumFramesInFlight = DirectXCommon::kFramesInFlight` | ImGui の DX12 の裏側は、この数だけ頂点バッファを持ち回り、消すテクスチャはこの数のフレーム使われなかった後に消す（`imgui_impl_dx12.cpp` の `UnusedFrames >= numFramesInFlight`）。値は今と同じ 2 |
| 写す順番 | 最初に `kFramesInFlight = 1` で土台だけ入れる（今と同じ動き）。分ける物を全部入れてから、最後に 2 にする | 1 なら `MoveToNextFrame` が毎フレーム全部待つので、途中のどこでビルドしても今と同じに動く。おかしいときに 1 に戻して比べられる |

**分けなくてよい物（調べた結果）**
- **GPU が書いて GPU が読む物**（`SkinCache` の曲げた頂点・影の深度・影の量の画面・ポストエフェクトの絵・`RenderTexture`）：全部同じダイレクトキューに積んでいる。同じキューの `ExecuteCommandLists` は、前の分が終わってから次の分が始まる（参照の Using Resource Barriers の「ExecuteCommandLists が終わると状態が COMMON に戻る」はこれが前提）。だから、フレーム N＋1 の CS が曲げた頂点を書くのは、フレーム N がそれを描き終わった後。
- **`UploadContext`**（フォントのアトラス・Primitive の形・サムネイル・モデル）：同じキューに積み、自分のフェンスで待つ。アトラスを書き直すコピーも、前のフレームの描画の後に動く。
- **`RenderWindow` の `windowSizeBuffer_`**：書くのは作ったときと `Resize` の中だけで、`Resize` は先に `WaitForGPU` する。
- **`IBLEnvironment` の `paramsCB_`・`CubeBakePass`・`PrefilterPass` の定数**：書くのは作るときだけ（`ExecuteAndWait` で待つ）。`paramsCB_` は消すときだけ気にすればよい（パート D で `DeferRelease`）。
- **PSO・ルートシグネチャ**：`PSOManager`・`RootSignatureManager`・`ComputePipeline` は作ったら覚えておくだけで、実行中に消す所は無い。シェーダーは起動のときに読むだけで、実行中に作り直す所も無い（grep で確かめた）。
- **`TextureManager`・`ModelManager`・Primitive の形（`PrimitiveMeshCache`）**：実行中に消す所は無い（消すのは終了のときだけ）。
- **パーティクルの板（`particleQuadVB_`）**：作ったら書き換えない。

**分かっている弱い所**
- 入力してから画面に出るまでが **1フレーム長くなる**（CPU が GPU より1フレーム先を進むため）。
- **スワップチェーン 2 枚・垂直同期**なので、GPU が 16.7ms を超えると、表示の切り替えを待つ間 GPU が次の絵を描けず、30〜50FPS の間に引っかかることがある。見込みの 50 に届かなかったら、次はスワップチェーンを 3 枚にする（別の作業。7章）。
- 実行中に GPU の物を消す新しいクラスを足したら、持ち主で `DeferRelease` を呼ばないと、2章の表と同じ事が起きる（18章に書く）。
- `RenderContext::PushFrameConstant` / `PushFrameArray` の場所は、そのフレームの間だけ有効。覚えて次のフレームに使うと、2フレーム後に別のデータで上書きされる（18章に書く）。
- Profiler の **SRV Slots** は、返して GPU を待っている番号も「使っている」に数える（前は数えなかった）。Play / Stop を繰り返しても増え続けなければよいのは同じ。
- Profiler の **Render**（CPU）の時間には、`MoveToNextFrame` で待った時間も入る。GPU の方が遅いとき、ここが大きく見える。

## 4. 写経

順番：**A → B → C → D → E → F → G**。どのパートの後でもビルドが通り、A〜F の間は `kFramesInFlight = 1` なので今と同じに動く。G で 2 にしたときに、初めて重なる。
**ファイルは足さない**（vcxproj・filters はそのまま）。

### パート A：枠の土台（kFramesInFlight = 1 で入れる）

#### A-1 `Graphics/GPU/DescriptorAllocator.h`

番号を配るだけの係にする。`RecycleFreed`・`pendingFree_` を消し、`IsReserved` を足す。ファイル全体をこれにする。

```cpp
#pragma once
#include <string>
#include <vector>
#include <cstdint>

#include <d3d12.h>
#include <wrl.h>


/// <summary>
/// シェーダーから見えるディスクリプタヒープ（CBV・SRV・UAV 用）を1つ持ち、その番号（スロット）を配る・返してもらう
/// <para>テクスチャ・RenderTexture など、SRVを置きたい物は、ここから番号をもらう</para>
/// <para>番号を配るだけの係。GPU がまだ読んでいる番号を返さないように待つのは、DirectXCommon::FreeSRVSlot の仕事</para>
/// </summary>
class DescriptorAllocator {
public:
	/// <summary>
	/// ヒープを作る
	/// </summary>
	/// <param name="capacity">ヒープの大きさ（番号の数）</param>
	/// <param name="reservedCount">先頭の何個を配らずに取っておくか（0番は ImGui 用なので 1）</param>
	/// <param name="name">PIX・エラーのときに出る名前</param>
	DescriptorAllocator(uint32_t capacity, uint32_t reservedCount, const std::wstring& name);

	// コピー禁止
	DescriptorAllocator(const DescriptorAllocator&) = delete;
	DescriptorAllocator& operator=(const DescriptorAllocator&) = delete;

	/// <summary>
	/// 番号を1つ配る。返してもらった番号があれば、そちらを先に使う
	/// </summary>
	uint32_t Allocate();

	/// <summary>
	/// 番号を返す。次の Allocate から、また配る
	/// <para>GPU がもう読まないと確かなときだけ呼ぶ（DirectXCommon が、枠のフェンスが過ぎてから呼ぶ）</para>
	/// <para>取っておいた番号（0番など、「まだもらっていない」の意味で使われる）を渡したときは何もしない</para>
	/// </summary>
	void Free(uint32_t slot);

	// 取っておいた番号（配らない番号）か
	bool IsReserved(uint32_t slot) const { return slot < reservedCount_; }
	// 今配っている番号の数（取っておいた番号は数えない。返して GPU を待っている番号は、まだ使っている数に入る。Profilerの表示用）
	uint32_t GetUsedCount() const;
	// 配れる番号の最大数（取っておいた番号は数えない）
	uint32_t GetCapacity() const { return capacity_ - reservedCount_; }
	// ヒープ（SetDescriptorHeaps・ハンドルの計算に使う）
	ID3D12DescriptorHeap* GetHeap() const { return heap_.Get(); }

private:
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap_; // シェーダーから見えるヒープ
	uint32_t capacity_ = 0;                             // ヒープの大きさ
	uint32_t reservedCount_ = 0;                        // 先頭の配らない番号の数
	uint32_t next_ = 0;                                 // まだ1回も配っていない番号の先頭
	std::vector<uint32_t> free_;                        // 返してもらって、また配れる番号（Allocate はここから先に配る）
};
```

#### A-2 `Graphics/GPU/DescriptorAllocator.cpp`

`Free`・`RecycleFreed`・`GetUsedCount` を置き換える（`RecycleFreed` は消す）。

```cpp
// ===== 返す =====
// GPU がもう読まない番号だけが来る（待つのは DirectXCommon::FreeSRVSlot）ので、すぐに配れる列へ戻す
void DescriptorAllocator::Free(uint32_t slot) {
	// 取っておいた番号は、ここからは配っていない
	if (IsReserved(slot)) {
		return;
	}
	HTT_ASSERT_MSG(slot < next_, "配っていないスロットが返されました");
	// 同じ番号を2回返すと、別々の2つに同じ番号が配られてしまう
	HTT_ASSERT_MSG(std::find(free_.begin(), free_.end(), slot) == free_.end(), "同じスロットが2回返されました");
	free_.push_back(slot);
}

//=============================================================================
// 今配っている番号の数
//=============================================================================
uint32_t DescriptorAllocator::GetUsedCount() const {
	// 配った数（reservedCount_番〜next_-1番）から、返してもらった数を引く
	const uint32_t issued = next_ - reservedCount_;
	return issued - static_cast<uint32_t>(free_.size());
}
```

#### A-3 `Graphics/GPU/DirectXCommon.h`

ファイル全体をこれにする。変わった所：`kFramesInFlight`・`MoveToNextFrame`・`GetFrameIndex`・`DeferRelease`・`FrameContext`・`WaitForFenceValue` を足し、`RecycleFreedSRVSlots`・`GetCommandAllocator`・`commandAllocator_` を消す。

```cpp
#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>

#include <wrl.h>
#include <d3d12.h>
#include <dxcapi.h>
#include <dxgi1_6.h>

#include "HTTEngine/Graphics/GPU/DescriptorAllocator.h"


/// <summary>
/// DirectX12の基盤クラス
/// <para>PSO・RootSignatureの管理はPSOManagerが担当する</para>
/// <para>フレームは kFramesInFlight 個の「枠」を順番に使う。CPU は GPU の終わりを待たずに次のフレームへ進み、
/// 次に使う枠を前に使ったフレームが GPU で終わるのだけを待つ（MoveToNextFrame）</para>
/// </summary>
class DirectXCommon {
public:
	// ===== Passkey Idiom =====
	class ConstructorKey {
	private:
		ConstructorKey() = default;
		friend class DirectXCommon;
	};
	explicit DirectXCommon(ConstructorKey) {} // 鍵を受け取るコンストラクタ

	static constexpr UINT kSwapChainBufferCount = 2; // スワップチェーンのバッファ数（画面に出す絵の枚数。枠の数とは別の話）
	static constexpr uint32_t kFramesInFlight = 1;   // 枠の数＝GPU に出したまま終わりを待っていないフレームの最大数（1 なら毎フレーム GPU の終わりを待つ。パート G で 2 にする）
	static constexpr UINT kSRVDescriptorHeap = 256;  // SRVDescriptorHeapのスロット数

	/// <summary>
	/// DX12基盤の初期化。Engine::Initialize()内で1度だけ呼ぶ。
	/// </summary>
	static void Initialize();

	/// <summary>
	/// DX12基盤の解放。Engine::Finalize()内で最後に呼ぶ。
	/// <para>TextureManager・RenderContext等の自身を使っているものの解放が全て終わった後に呼ぶこと。</para>
	/// <para>GPU を全部待ってから消す（遅らせていた解放も、ここで全部放す）</para>
	/// </summary>
	static void Release();

	/// <summary>
	/// デバイスが削除されたかどうかをチェックする
	/// <para> 削除されていたら、GraphicsDebug::ReportDeviceRemoved で DRED の記録をログに出す</ para>
	/// </summary>
	static bool CheckDeviceRemoved();

	/// <summary>
	/// GPUの処理完了を待つ（今までに積んだ、全部の枠のコマンドが終わるまでCPUを止める）
	/// <para>全部止めたいときだけ使う（終了・スワップチェーンの作り直し・ExecuteAndWait）。毎フレームの終わりは MoveToNextFrame</para>
	/// </summary>
	static void WaitForGPU();

	/// <summary>
	/// 描画中のコマンドリストを閉じて実行し、終わるまで待ってから、また詰める状態に戻す
	/// <para>初期化中など、フレームの外で「GPUにやらせて結果を待つ」ときに使う（IBLの焼きこみ・テクスチャの読み込みなど）</para>
	/// <para>全部待つので、今の枠のコマンドアロケータを空にして使い直す</para>
	/// </summary>
	static void ExecuteAndWait();

	/// <summary>
	/// フレームの終わりに1回呼ぶ（Present の後）。このフレームの終わりの印を GPU に置いて、次の枠へ進む
	/// <para>GPU の終わりは待たない。待つのは、次の枠を前に使ったフレーム（kFramesInFlight フレーム前）が GPU で終わるまでだけ</para>
	/// <para>待った後、その枠のコマンドアロケータ・コマンドリストを Reset し、その枠で遅らせていた解放（DeferRelease・FreeSRVSlot）を済ませる</para>
	/// </summary>
	static void MoveToNextFrame();

	// 今の枠の番号（0〜kFramesInFlight-1）。枠ごとに持つ物（RenderContext の置き場・GPUProfiler の読み戻し）は、これで選ぶ
	static uint32_t GetFrameIndex();

	/// <summary>
	/// GPU の物（リソース・ヒープ・PSO など）を、GPU が使い終わってから放す
	/// <para>実行中に消す・作り直す物は、持ち主がデストラクタ・作り直す所で ComPtr を std::move で渡す。
	/// 前のフレームのコマンドがまだ GPU でその物を読んでいるかもしれないので、すぐに放すと消えた物を読む</para>
	/// <para>今の枠のフェンスが過ぎたとき（ここから kFramesInFlight 回目の MoveToNextFrame）に放す。
	/// 空の ComPtr を渡したとき・DirectXCommon が無いとき（終了の後。GPU はもう止まっている）は、すぐ放す</para>
	/// </summary>
	static void DeferRelease(Microsoft::WRL::ComPtr<IUnknown> object);

	/// <summary>
	/// SRVスロット番号を1つ発行する。
	/// <para>TextureManager・RenderTextureなどSRVを必要とする全クラスがこれを使う。</para>
	/// <para>スロット0はImGui予約済みのため1から開始する。</para>
	/// <para>中身は DescriptorAllocator（番号の配り係）に任せている。</para>
	/// </summary>
	/// <returns>確保したスロット番号</returns>
	static uint32_t AllocateSRVSlot();

	/// <summary>
	/// SRVスロット番号を返す。RenderTextureなど、スロットをもらった物を消すときに呼ぶ
	/// <para>前のフレームのコマンドがまだ GPU でそのスロットを読んでいるかもしれないので、すぐには配り直さない。
	/// 今の枠の GPU の処理が終わった後（ここから kFramesInFlight 回目の MoveToNextFrame）から、また配られる。</para>
	/// <para>0（まだもらっていない）を渡したときと、DirectXCommonが無いときは何もしない。</para>
	/// </summary>
	static void FreeSRVSlot(uint32_t slot);

	// 今使っているSRVスロットの数（Profilerの表示用。スロット0のImGui用は数えない。返して GPU を待っているスロットは数える）
	static uint32_t GetUsedSRVSlotCount();

	/// <summary>
	/// リソースのトランジションバリアを1つ発行する（描画のコマンドリストへ積む）
	/// </summary>
	/// <param name="resource">状態を変えるリソース</param>
	/// <param name="before">変更前の状態</param>
	/// <param name="after">変更後の状態</param>
	static void TransitionBarrier(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);

	/// <summary>
	/// リソースのトランジションバリアを1つ、渡したコマンドリストへ発行する
	/// <para>描画とは別のコマンドリストを持っている所（UploadContext など）から使う。バリアは、コピーと同じリストに積まないと順番が守られない</para>
	/// </summary>
	/// <param name="commandList">バリアを積むコマンドリスト</param>
	/// <param name="resource">状態を変えるリソース</param>
	/// <param name="before">変更前の状態</param>
	/// <param name="after">変更後の状態</param>
	static void TransitionBarrier(ID3D12GraphicsCommandList* commandList, ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);

	/// <summary>
	/// リソースの状態遷移バリアを複数まとめて発行する
	/// </summary>
	/// <param name="resources">
	/// {resource, before, after} のリスト。
	/// 例: { {gameRT, RT, SRV}, {bloomRT, SRV, RT} }
	/// </param>
	static void TransitionBarriers(std::initializer_list<std::tuple<ID3D12Resource*, D3D12_RESOURCE_STATES, D3D12_RESOURCE_STATES>> resources);

	/// <summary>
	/// 指定インデックスのCPUDescriptorHandleを取得する
	/// </summary>
	static D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(ID3D12DescriptorHeap* descriptorHeap, D3D12_DESCRIPTOR_HEAP_TYPE heapType, uint32_t index);

	/// <summary>
	/// 指定インデックスのGPUDescriptorHandleを取得する
	/// </summary>
	static D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(ID3D12DescriptorHeap* descriptorHeap, D3D12_DESCRIPTOR_HEAP_TYPE heapType, uint32_t index);

	/// <summary>
	/// SRVのヒープをコマンドリストに見せる（SetDescriptorHeaps）
	/// </summary>
	/// <returns>ヒープの先頭のGPUハンドル。SetGraphicsRootDescriptorTable（Bindless のテクスチャ）にそのまま渡せる</returns>
	static D3D12_GPU_DESCRIPTOR_HANDLE BindSRVHeap(ID3D12GraphicsCommandList* cmdList);

	// DrawCallをリセット、増加
	static void ResetDrawCallCount() { instance_->drawCallCount_ = 0; }
	static void IncrementDrawCallCount() { instance_->drawCallCount_++; }


	//==========================================
	// ゲッター
	//==========================================
	static IDXGIFactory7* GetFactory();
	static IDXGIAdapter4* GetAdapter4();
	static ID3D12Device* GetDevice();
	static ID3D12CommandQueue* GetCommandQueue();
	static ID3D12GraphicsCommandList* GetCommandList();
	static ID3D12DescriptorHeap* GetSRVDescriptorHeap();
	static IDxcUtils* GetDxcUtils();
	static IDxcCompiler3* GetDxcCompiler();
	static IDxcIncludeHandler* GetIncludeHandler();
	static uint32_t GetDescriptorSizeSRV();
	static uint32_t GetDescriptorSizeRTV();
	static uint32_t GetDescriptorSizeDSV();
	static uint32_t GetDrawCallCount();

private:
	// Initialize()で作り、Release()で消す（unique_ptr）。
	// 解放順序をEngine::Finalize()で明示的に制御するためMeyersシングルトンを使わない。
	// シングルトン
	friend struct std::default_delete<DirectXCommon>;
	~DirectXCommon() = default;
	DirectXCommon(const DirectXCommon&) = delete;
	DirectXCommon& operator=(const DirectXCommon&) = delete;
	static std::unique_ptr<DirectXCommon> instance_;

	// ===== 1つの枠（kFramesInFlight 個を順番に使う）=====
	struct FrameContext {
		Microsoft::WRL::ComPtr<ID3D12CommandAllocator> commandAllocator; // この枠のコマンドを置く所（GPU が読み終わるまで Reset できない）
		uint64_t fenceValue = 0;                                         // この枠の最後に Signal した値（フェンスがここまで進んだら、この枠のコマンドは全部終わった）
		std::vector<Microsoft::WRL::ComPtr<IUnknown>> deferredReleases;  // この枠の間に DeferRelease された物（フェンスが過ぎたら放す）
		std::vector<uint32_t> freedSrvSlots;                             // この枠の間に返してもらった SRV スロット（フェンスが過ぎたら配り直す）
	};

	// ===== 内部ヘルパー =====
	// 初期化の段階（Initialize が順に呼ぶ）
	void CreateFactory(UINT dxgiFactoryFlags);
	void SelectAdapter();
	void CreateDevice();
	void CreateCommandObjects(); // コマンドキュー・アロケータ（枠ごと）・リスト
	void CreateFence();          // フェンスと、待つためのイベント
	void CreateDxc();            // シェーダーのコンパイラ
	void CreateDescriptorObjects(); // ディスクリプタの大きさと SRV のヒープ
	// ディスクリプタ1個分の大きさ（ヒープの種類ごと）
	static uint32_t DescriptorSizeOf(D3D12_DESCRIPTOR_HEAP_TYPE heapType);
	// GPU がフェンスの value まで進むのを待つ（もう過ぎていれば、すぐ戻る）
	void WaitForFenceValue(uint64_t value);
	
	Microsoft::WRL::ComPtr<IDXGIFactory7> dxgiFactory_ = nullptr;
	Microsoft::WRL::ComPtr<IDXGIAdapter4> adapter_;
	Microsoft::WRL::ComPtr<ID3D12Device> device_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12CommandQueue> commandQueue_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList_ = nullptr; // 1つだけ。積むたびに、今の枠のアロケータを渡して Reset する
	Microsoft::WRL::ComPtr<IDxcUtils> dxcUtils_ = nullptr;
	Microsoft::WRL::ComPtr<IDxcCompiler3> dxcCompiler_ = nullptr;
	Microsoft::WRL::ComPtr<IDxcIncludeHandler> includeHandler_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
	uint64_t fenceValue_ = 0; // 最後に Signal した値（MoveToNextFrame と WaitForGPU で同じ数を進める）
	HANDLE fenceEvent_ = nullptr;

	// 枠（デバイスより後ろに書く。メンバは後ろから消えるので、遅らせていた物はデバイスより先に放される）
	std::array<FrameContext, kFramesInFlight> frames_;
	uint32_t frameIndex_ = 0; // 今の枠

	// DrawCallカウンター
	uint32_t drawCallCount_ = 0;
	// シェーダーから見えるヒープと、その番号の配り係（0番はImGui用に取っておく）
	std::unique_ptr<DescriptorAllocator> srvAllocator_;
	// DescriptorSizeのキャッシュ
	uint32_t descriptorSizeSRV_ = 0;
	uint32_t descriptorSizeRTV_ = 0;
	uint32_t descriptorSizeDSV_ = 0;
};
```

#### A-4 `Graphics/GPU/DirectXCommon.cpp`

① include に2行足す（`<array>` の上と下）。
```cpp
#include <algorithm>
#include <array>
#include <cassert>
#include <format>
#include <string>
#include <string_view>
#include <utility>
```

② `Release` を置き換える。
```cpp
// ===== 解放 =====
// Engine::Finalize()内でTextureManager等の解放が全て終わった後に呼ぶこと
void DirectXCommon::Release() {
	HTT_ASSERT_MSG(instance_ != nullptr, "DirectXCommon::Release()がInitialize()より先に呼ばれています");
	// GPU を全部待つ（遅らせていた解放は、この後 instance_ と一緒に放す）
	WaitForGPU();
	// フェンス
	CloseHandle(instance_->fenceEvent_);
	instance_->fenceEvent_ = nullptr;
	// インスタンス
	instance_.reset();
}
```

③ `CreateCommandObjects` の「コマンドアロケータ」「コマンドリスト」を置き換える（コマンドキューの所はそのまま）。
```cpp
	// --- コマンドアロケータ（枠ごとに1つ。GPU が読み終わるまで Reset できないので、読んでいる間は別の枠の物に積む）---
	for (uint32_t i = 0; i < kFramesInFlight; ++i) {
		hr = device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frames_[i].commandAllocator));
		CheckCreated(hr, "コマンドアロケータを生成できませんでした");
		frames_[i].commandAllocator->SetName(std::format(L"MainCommandAllocator{}", i).c_str());
	}

	// --- コマンドリスト（1つ。最初は 0 番の枠のアロケータに積む）---
	hr = device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frames_[frameIndex_].commandAllocator.Get(), nullptr, IID_PPV_ARGS(&commandList_));
	CheckCreated(hr, "コマンドリストを生成できませんでした");
	commandList_->SetName(L"MainCommandList");
}
```
- `std::format(L"…{}", i)`：`L""` で書くと、`std::wstring` が返る（`SetName` は `wchar_t` の文字列を受け取る）。

④ 「GPUの処理完了待ち」と「描画のコマンドリストを実行して待ち…」の2つを置き換え、その下に「フレームの枠」の大見出しを足す。
```cpp
//=============================================================================
// GPUの処理完了待ち
//=============================================================================
// ===== 全部待つ =====
void DirectXCommon::WaitForGPU() {
	HTT_ASSERT_MSG(instance_, "DirectXCommon::Initialize()を先に呼んでください");
	DirectXCommon& self = *instance_;
	// 目標値を一つ決めて、今までに積んだ全部のコマンドの後ろに置く
	++self.fenceValue_;
	self.commandQueue_->Signal(self.fence_.Get(), self.fenceValue_);
	self.WaitForFenceValue(self.fenceValue_);
}

// ===== フェンスが value まで進むのを待つ =====
void DirectXCommon::WaitForFenceValue(uint64_t value) {
	// もう過ぎていれば待たない（GetCompletedValue：GPU が最後に通った Signal の値）
	if (fence_->GetCompletedValue() >= value) {
		return;
	}
	// value まで進んだらイベントが立つようにして、それを待つ
	fence_->SetEventOnCompletion(value, fenceEvent_);
	WaitForSingleObject(fenceEvent_, INFINITE);
}

//=============================================================================
// 描画のコマンドリストを実行して待ち、また積める状態に戻す
//=============================================================================
void DirectXCommon::ExecuteAndWait() {
	HTT_ASSERT_MSG(instance_, "DirectXCommon::Initialize()を先に呼んでください");
	ID3D12GraphicsCommandList* commandList = instance_->commandList_.Get();
	// 積んだコマンドを確定して、GPUに渡す
	HRESULT hr = commandList->Close();
	HTT_ASSERT_MSG(SUCCEEDED(hr), "コマンドリストのクローズに失敗しました");
	std::array<ID3D12CommandList*, 1> commandLists = {commandList};
	instance_->commandQueue_->ExecuteCommandLists(static_cast<UINT>(commandLists.size()), commandLists.data());
	// 終わるまで待つ（待たずにResetすると、GPUが読んでいる途中のコマンドを消してしまう）
	WaitForGPU();
	// また積めるようにする（全部終わったので、今の枠のアロケータを空にしてよい）
	ID3D12CommandAllocator* allocator = instance_->frames_[instance_->frameIndex_].commandAllocator.Get();
	allocator->Reset();
	commandList->Reset(allocator, nullptr);
}


//=============================================================================
// フレームの枠
//=============================================================================
// ===== 次の枠へ進む =====
void DirectXCommon::MoveToNextFrame() {
	HTT_ASSERT_MSG(instance_, "DirectXCommon::Initialize()を先に呼んでください");
	DirectXCommon& self = *instance_;

	// --- このフレームの終わりの印（ここまでに積んだコマンドを GPU が終えたら、フェンスがこの値になる）---
	++self.fenceValue_;
	self.commandQueue_->Signal(self.fence_.Get(), self.fenceValue_);
	self.frames_[self.frameIndex_].fenceValue = self.fenceValue_;

	// --- 次の枠へ。その枠を前に使ったフレームが GPU で終わるまでだけ待つ（枠が1つなら、今のフレームを全部待つ）---
	self.frameIndex_ = (self.frameIndex_ + 1) % kFramesInFlight;
	FrameContext& frame = self.frames_[self.frameIndex_];
	self.WaitForFenceValue(frame.fenceValue);

	// --- その枠の後片付け（GPU はもう、その枠のコマンドも、その枠の間に放すと言われた物も使っていない）---
	frame.deferredReleases.clear(); // 遅らせていた GPU の物を放す
	for (uint32_t slot : frame.freedSrvSlots) {
		self.srvAllocator_->Free(slot); // 返してもらった SRV スロットを、また配れるようにする
	}
	frame.freedSrvSlots.clear();
	// コマンドを置く所を空にして、このアロケータに次のフレームのコマンドを積む
	frame.commandAllocator->Reset();
	self.commandList_->Reset(frame.commandAllocator.Get(), nullptr);
}

// ===== GPU が使い終わってから放す =====
void DirectXCommon::DeferRelease(Microsoft::WRL::ComPtr<IUnknown> object) {
	// 空なら何もしない。DirectXCommon が無い（終了の後で、GPU はもう止まっている）なら、object がここで消えて放される
	if (instance_ == nullptr || object == nullptr) {
		return;
	}
	instance_->frames_[instance_->frameIndex_].deferredReleases.push_back(std::move(object));
}
```

⑤ 「SRVスロット」の「返却」を置き換え、「返してもらったスロットを、また配れるようにする」（`RecycleFreedSRVSlots`）を消す。
```cpp
// ===== 返却 =====
// 今の枠の列に入れておき、その枠のフェンスが過ぎたら（MoveToNextFrame）配り直す
void DirectXCommon::FreeSRVSlot(uint32_t slot) {
	// 終了のとき、DirectXCommonより後にRenderTextureが消えることがある（ヒープごと無いので、返す先も無い）
	if (instance_ == nullptr) {
		return;
	}
	// 取っておいた番号（0番＝まだもらっていない・ImGui 用）は、配っていないので返す物も無い
	if (instance_->srvAllocator_->IsReserved(slot)) {
		return;
	}
	// 同じ番号を2回返すと、別々の2つに同じ番号が配られてしまう（GPU を待っている間の番号も見る）
	// std::ranges::find：入れ物ごと渡して、同じ値を探す（無ければ end）
	for (const FrameContext& frame : instance_->frames_) {
		HTT_ASSERT_MSG(std::ranges::find(frame.freedSrvSlots, slot) == frame.freedSrvSlots.end(), "同じスロットが2回返されました");
	}
	instance_->frames_[instance_->frameIndex_].freedSrvSlots.push_back(slot);
}
```

⑥ ゲッターの `GetCommandAllocator` を消し、`GetFrameIndex` を足す（`GetCommandQueue` の下）。
```cpp
uint32_t DirectXCommon::GetFrameIndex() {
	assert(instance_);
	return instance_->frameIndex_;
}
```

#### A-5 `Window/WindowManager.cpp`

`PostRenderAll` を置き換える。変わった所は後ろ半分（`RenderQueue::Clear` から下）。`ResetFrame`・`ResetViewIndex` を `MoveToNextFrame` の後ろへ動かす（新しい枠に切り替えてから先頭に戻す）。`SceneRenderer::ResetViewIndex` の行はパート C で消す。
```cpp
//=============================================================================
// 全ウィンドウ描画終了
//=============================================================================
void WindowManager::PostRenderAll() {
#ifdef USE_IMGUI
	// isImGuiがtrueのウィンドウだけImGuiを描画
	for (WindowSet& w : windows_) {
		if (w.window->GetWindowConfig().isImGui) {
			GPU_SCOPE(DirectXCommon::GetCommandList(), "ImGui");
			ImGuiManager::Render();
			RenderImGui();
			break;
		}
	}
#endif

	// バリアの入れ替え
	for (WindowSet& w : windows_) {
		w.renderer->PostDraw();
	}
	
	// コマンドリストの実行
	ExecuteOnly();
	// デバイスが削除されていないかチェック
	DirectXCommon::CheckDeviceRemoved();
	// 全ウィンドウのバッファを入れ替える
	for (WindowSet& w : windows_) {
		w.renderer->GetSwapChain()->Present(1, 0);
	}
	// デバイスが削除されていないかチェック
	DirectXCommon::CheckDeviceRemoved();

#ifdef USE_IMGUI
	for (WindowSet& w : windows_) {
		if (w.window->GetWindowConfig().isImGui) {
			// ImGuiリクエストをクリア
			ImGuiManager::ClearRequests();
			break;
		}
	}
#endif

	RenderQueue::Clear(); // PrimitiveRendererリクエストをクリア

	// プロジェクト側で追加した後処理を実行
	for (const auto& cb : framEndCallbacks_) {
		cb.func();
	}

	// ===== 次の枠へ進む（GPU の終わりは待たない）=====
	// 待つのは、次の枠を前に使ったフレームが GPU で終わるまでだけ。終わったら、その枠のアロケータ・コマンドリストを Reset し、
	// その枠の間に返してもらった SRV スロット・遅らせていた GPU の物を片付ける
	DirectXCommon::MoveToNextFrame();
	// デバイスが削除されていないかチェック
	DirectXCommon::CheckDeviceRemoved();
	// GPU用データの書き込み先を、新しい枠の置き場に切り替えて先頭に戻す（その枠を GPU が読み終わった後でないと書けない）
	RenderContext::ResetFrame();
	SceneRenderer::ResetViewIndex(); // カメラのリングバッファ参照位置リセット（パート C で消す）

	// ウィンドウのサイズ処理（スワップチェーンを作り直すので、Resize の中で GPU を全部待つ）
	for (WindowSet& w : windows_) {
		if (w.window->GetPendingResize()) {
			int width = w.window->GetPendingWidth();
			int height = w.window->GetPendingHeight();
			w.window->ClearPendingResize();
			w.renderer->Resize(width, height);
		}
	}
}
```

#### A-6 `Graphics/RenderTarget/RenderWindow.h`・`RenderWindow.cpp`

いつも GPU を全部待つので、`needWait` の引数を消す。

**RenderWindow.h**
```cpp
	/// <summary>
	/// ウィンドウサイズ変更時の描画位置調整
	/// <para>スワップチェーンの絵を作り直すので、中で GPU を全部待つ（どの枠のコマンドも、まだ前の絵を使っているかもしれない）</para>
	/// </summary>
	void Resize(int width, int height);
```

**RenderWindow.cpp**（`Resize` の頭）
```cpp
void RenderWindow::Resize(int width, int height) {
	if (width == 0 || height == 0) {
		return;
	}

	// 描画中の可能性があるためGPU完了を待つ（GPU に出したまま待っていないフレームが、前の絵を使っている）
	DirectXCommon::WaitForGPU();

	// スワップチェーンリソース解放
```
- `WindowManager::AddWindow` の `renderPtr->Resize(w, h)`（最大化・元に戻すとき）は、そのままでよい。

#### A-7 `Engine.cpp`

① include に1行足す（`UploadContext.h` の上）。
```cpp
#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/GPU/UploadContext.h"
```
② `Finalize` の最初に足す。
```cpp
void Engine::Finalize() {
	// 最後のフレームは、まだ GPU で動いているかもしれない。GPU の物を使う物（Profiler・PSO・SceneRenderer など）を消す前に、全部待つ
	DirectXCommon::WaitForGPU();
	EngineSystems::ReleaseScripts(); // 動いている Script を、ほかの物を片付ける前に片付ける
```

**ここでビルド・起動**。`kFramesInFlight = 1` なので、今と同じに動く（5章の①）。

### パート B：CPU が毎フレーム書く物を、枠ごとに分ける（RenderContext・FrameUploadBuffer）

#### B-1 `Graphics/GPU/FrameUploadBuffer.h`・`FrameUploadBuffer.cpp`

前のフレームの量は RenderContext が覚えるので、`lastFrameUsedBytes_` を消す。

**FrameUploadBuffer.h**
クラスの説明の3行目を置き換える。
```cpp
/// <summary>
/// 1フレームだけ使うGPU用のデータ（定数・頂点・インデックスなど）を、1つのUploadバッファに先頭から詰めて書く
/// <para>書き込み位置は offset_ の1つだけ。型ごとにカウンタを持たないので、場所がぶつからない</para>
/// <para>GPU が読み終わるまで同じ場所に書けないので、RenderContext が枠（DirectXCommon::kFramesInFlight）の数だけ持ち、順番に使う</para>
/// </summary>
```
`Reset` の説明を置き換え、`GetLastFrameUsedBytes` と `lastFrameUsedBytes_` の行を消す。
```cpp
	/// <summary>
	/// 書き込み位置を先頭に戻す。この置き場を前に使ったフレームの GPU の処理が終わってから呼ぶ（RenderContext::ResetFrame）
	/// </summary>
	void Reset();

	// 今のフレームで使っているバイト数
	size_t GetUsedBytes() const { return offset_; }
	// 容量
	size_t GetCapacity() const { return capacity_; }
```

**FrameUploadBuffer.cpp**
```cpp
//=============================================================================
// 先頭に戻す
//=============================================================================
void FrameUploadBuffer::Reset() { offset_ = 0; }
```

#### B-2 `Graphics/Renderer/RenderContext.h`

ファイル全体をこれにする。変わった所：置き場を `std::array` にして `CurrentUpload()` で選ぶ。ライトは値を覚え、`GetFrameLightAddresses` で今の枠に書く。

```cpp
#pragma once
#include <span>
#include <array>
#include <memory>
#include <cstdint>
#include <optional>

#include <d3d12.h>
#include <wrl.h>

#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/GPU/FrameUploadBuffer.h"
#include "HTTEngine/Graphics/Renderer/DrawRequest.h"

// 前方宣言
class RenderWindow;


/// <summary>
/// 描画1回分のデータをGPU用のバッファに書き、DrawCallを発行するだけの実行層
/// <para>状態切替（RootSignature/PSO）はRenderQueueの仕事</para>
/// <para>CPU が毎フレーム書く GPU 用のデータは、全部ここ（今の枠の FrameUploadBuffer）に書く。置き場は枠の数だけあり、GPU が読んでいる枠には書かない</para>
/// </summary>
class RenderContext {
public:
	// ===== Passkey Idiom =====
	class ConstructorKey {
	private:
		ConstructorKey() = default;
		friend class RenderContext;
	};
	explicit RenderContext(ConstructorKey) {} // 鍵を受け取るコンストラクタ

	// 1フレームに書けるGPU用データの合計（頂点・インデックス・定数・パーティクルの合計）。置き場は枠の数だけあるので、確保する量はこの kFramesInFlight 倍
	static constexpr size_t kFrameUploadBytes = 64 * 1024 * 1024;

	RenderContext(const RenderContext&) = delete;
	RenderContext& operator=(const RenderContext&) = delete;
	// 初期化・解放
	static void Initialize();
	static void Release();

	/// <summary>
	/// 3Dメッシュを描画する（動的=頂点を毎フレーム渡す形 / 静的=GPU に置いた形（Model・Primitive）の両対応）
	/// <para>形・マテリアル・描き方は req の物を使い、transforms の数だけ1回の描画で描く（インスタンシング。VS が SV_InstanceID 番目の行列を読む）</para>
	/// </summary>
	/// <param name="transforms">物ごとの行列（1つ以上。1つだけなら、ふつうの1回の描画と同じ）</param>
	static void DrawMesh(const MeshRequest& req, std::span<const ObjectTransformData> transforms);

	/// <summary>
	/// デカールを1つ描画する（1辺 1 の箱を描き、PS が深度から塗る所を決める）
	/// </summary>
	/// <param name="depthIndex">不透明な物の深度の SRV の番号（gDecal に入れる）</param>
	static void DrawDecal(const DecalRequest& req, uint32_t depthIndex);

	/// <summary>
	/// 2Dスプライトを1つ描画する
	/// </summary>
	static void DrawSprite(const SpriteRequest& req);

	/// <summary>
	/// 2Dの文字を描画する（1回の描画で、全部の文字を出す）
	/// <para>名前を DrawText にしないのは、windows.h に同じ名前のマクロ（DrawTextW に置き換わる）があるため</para>
	/// </summary>
	static void DrawText2d(const TextRequest& req);

	/// <summary>
	/// 2Dの図形を描く（四角形の板一枚。形はシェーダーが計算する）
	/// </summary>
	static void DrawVectorShape(const VectorShapeRequest& req);

	/// <summary>
	/// 2Dの折れ線を描く（PolylineSystem が作ったメッシュの、indexStart から indexCount 個の番号）
	/// </summary>
	static void DrawPolyline(const PolylineRequest& req);

	/// <summary>
	/// パーティクルを描画する
	/// </summary>
	static void DrawParticles(const ParticleRequest& req);

	/// <summary>
	/// 3Dライン群を描画する（LINELIST。奇数個の頂点は最後を切り捨て）
	/// <para>programId：線のシェーダー（Line か GizmoLine）。material：送るマテリアル（ギズモの線は深度の番号を入れた写し）</para>
	/// </summary>
	static void DrawLines(const LineRequest& req, uint32_t programId, const MaterialLineData& material);

	/// <summary>
	/// GPUページフォルトのアドレスがどのバッファ内かログに出力する
	/// </summary>
	static void LogFaultResource(D3D12_GPU_VIRTUAL_ADDRESS faultVA);

	/// <summary>
	/// GPU用データの書き込み先を、今の枠（DirectXCommon::GetFrameIndex）の置き場に切り替えて、先頭に戻す
	/// <para>フレームの終わりに1回、DirectXCommon::MoveToNextFrame の後に呼ぶ（その枠を GPU が読み終わってからでないと書けない）</para>
	/// </summary>
	static void ResetFrame();

	/// <summary>
	/// このフレームのライトを覚える。GPU用の置き場には最初に描くときに1回だけ書き、全描画で同じ場所を結ぶ
	/// <para>呼ばれなかったフレームは、最後に渡された値を使う</para>
	/// </summary>
	static void SetFrameLights(const DirectionalLightData& directionalLight, const PointLightListData& pointLights, const SpotLightListData& spotLights);

	/// <summary>
	/// このフレームだけ使う配列（スキンの行列パレットなど）を、GPU用のバッファに書いて場所を返す
	/// <para>このフレームのコマンドの中でだけ使う。次のフレームに持ち越さない（同じ枠が回ってきたときに上書きされる）</para>
	/// </summary>
	template<class T> 
	static D3D12_GPU_VIRTUAL_ADDRESS PushFrameArray(const T* data, size_t count) { 
		return CurrentUpload().PushArray(data, count).gpuAddress;
	}

	/// <summary>
	/// このフレームだけ使う定数を、GPU用のバッファに書いて場所を返す（256バイトの倍数にそろう）
	/// <para>カメラ・ポストエフェクトのパスなど、CPU が毎フレーム書く定数は全部これを使う（自分で Upload ヒープのバッファを持たない）</para>
	/// </summary>
	template<class T> 
	static D3D12_GPU_VIRTUAL_ADDRESS PushFrameConstant(const T& data) { return CurrentUpload().PushConstant(data); }


	// 前のフレームでGPU用に書いたデータの量（バイト）。Profiler用
	static size_t GetLastFrameUploadBytes() { return instance_->lastFrameUploadBytes_; }
	// 1フレームに書ける量（バイト。置き場1つ分）
	static size_t GetFrameUploadCapacity() { return CurrentUpload().GetCapacity(); }


private:
	~RenderContext() = default;

	// このフレームのライトを書いた場所
	struct FrameLightAddresses {
		D3D12_GPU_VIRTUAL_ADDRESS directional = 0;
		D3D12_GPU_VIRTUAL_ADDRESS pointLights = 0;
		D3D12_GPU_VIRTUAL_ADDRESS spotLights = 0;
	};

	// シングルトン
	friend struct std::default_delete<RenderContext>;
	static std::unique_ptr<RenderContext> instance_;

	void InitInternal();

	// 今の枠の置き場
	static FrameUploadBuffer& CurrentUpload() { return instance_->frameUploadBuffers_[instance_->frameIndex_]; }
	// このフレームのライトの場所（まだ書いていなければ、今の枠の置き場に書く）
	static const FrameLightAddresses& GetFrameLightAddresses();

	// --- パーティクル用の共通Quad（最初に1回だけ書く） ---
	Microsoft::WRL::ComPtr<ID3D12Resource> particleQuadVB_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> particleQuadIB_ = nullptr;
	D3D12_VERTEX_BUFFER_VIEW particleQuadVBV_{};
	D3D12_INDEX_BUFFER_VIEW particleQuadIBV_{};

	// --- 描画ごとに増えるデータ（定数・頂点・インデックス・パーティクル）。枠ごとに1つ持ち、今の枠の物に先頭から詰めて書く ---
	std::array<FrameUploadBuffer, DirectXCommon::kFramesInFlight> frameUploadBuffers_;
	uint32_t frameIndex_ = 0;         // 今書いている枠（ResetFrame で DirectXCommon の枠に合わせる）
	size_t lastFrameUploadBytes_ = 0; // 前のフレームで書いた量（Profiler 用）

	// --- ライト（1フレームに1回、今の枠の置き場に書く。全描画で同じ場所を結ぶ） ---
	DirectionalLightData directionalLight_{}; // 最後に SetFrameLights で渡された値（最初は白・真下・強さ1）
	PointLightListData pointLights_{};        // 同じ（最初はポイントライト0個）
	SpotLightListData spotLights_{};          // 同じ（最初はスポットライト0個）
	std::optional<FrameLightAddresses> frameLightAddresses_; // このフレームで書いた場所（まだ書いていなければ空）
};
```

#### B-3 `Graphics/Renderer/RenderContext.cpp`

① `instance_->frameUploadBuffer_` を **全部 `CurrentUpload()` に置き換える**（`DrawMesh`・`DrawDecal`・`DrawParticles`・`DrawSprite`・`DrawText2d`・`DrawVectorShape`・`DrawPolyline`・`DrawLines` の8か所。Visual Studio の「置換」でよい。残りの `ResetFrame`・`LogFaultResource` の中の物は、②・⑤で関数ごと置き換える）。
```cpp
	FrameUploadBuffer& upload = CurrentUpload();
```

② 「このフレームのライト」と「フレームの終わり」を置き換える。
```cpp
//=============================================================================
// このフレームのライト
//=============================================================================
// ===== 覚える =====
void RenderContext::SetFrameLights(const DirectionalLightData& directionalLight, const PointLightListData& pointLights, const SpotLightListData& spotLights) {
	RenderContext& self = *instance_;
	self.directionalLight_ = directionalLight;
	self.pointLights_ = pointLights;
	self.spotLights_ = spotLights;
	// GPU 用の置き場には、次に使うとき（GetFrameLightAddresses）に書く。同じフレームにもう一度呼ばれたら、新しい値で書き直す
	self.frameLightAddresses_.reset();
}

// ===== 今の枠に書いた場所 =====
// 固定の場所に毎フレーム上書きすると、GPU がまだ前のフレームの値を読んでいるうちに書き換えてしまう。だから枠の置き場に書く
const RenderContext::FrameLightAddresses& RenderContext::GetFrameLightAddresses() {
	RenderContext& self = *instance_;
	if (!self.frameLightAddresses_) {
		FrameUploadBuffer& upload = CurrentUpload();
		FrameLightAddresses addresses;
		addresses.directional = upload.PushConstant(self.directionalLight_);
		addresses.pointLights = upload.PushConstant(self.pointLights_);
		addresses.spotLights = upload.PushConstant(self.spotLights_);
		self.frameLightAddresses_ = addresses;
	}
	return *self.frameLightAddresses_;
}


//=============================================================================
// フレームの終わり
//=============================================================================
void RenderContext::ResetFrame() {
	RenderContext& self = *instance_;
	// --- 書き終わった枠の量を残す（Profiler 用）---
	self.lastFrameUploadBytes_ = CurrentUpload().GetUsedBytes();
	// --- 新しい枠へ切り替えて、先頭から書く（その枠を前に使ったフレームの GPU の処理は、MoveToNextFrame で終わっている）---
	self.frameIndex_ = DirectXCommon::GetFrameIndex();
	CurrentUpload().Reset();
	// --- ライトは、新しい枠の置き場に書き直す（次に描くとき）---
	self.frameLightAddresses_.reset();
}
```

③ `DrawMesh` の「ライト」の3行を置き換える。
```cpp
	// --- ライト（そのシェーダーが使っている種類だけ結ぶ） ---
	const FrameLightAddresses& lights = GetFrameLightAddresses();
	BindConstantIfUsed(cmdList, rs, RootBind::DirectionalLight, lights.directional);
	BindConstantIfUsed(cmdList, rs, RootBind::PointLights, lights.pointLights);
	BindConstantIfUsed(cmdList, rs, RootBind::SpotLights, lights.spotLights);
```

④ `InitInternal` の頭（「描画ごとに増えるデータの置き場」と「ライト」）を置き換える。パーティクル用の Quad から下はそのまま。
```cpp
void RenderContext::InitInternal() {
	// ===== 描画ごとに増えるデータの置き場（枠ごとに1つ） =====
	// 名前に枠の番号を入れる（PIX・DRED のログで、どちらの枠か分かるように）
	for (size_t i = 0; i < frameUploadBuffers_.size(); ++i) {
		frameUploadBuffers_[i].Initialize(kFrameUploadBytes, std::format("frameUploadBuffers_[{}]", i));
	}
	// ライトは専用のバッファを持たない（最初に描くときに、今の枠の置き場へ書く）

	// ===== パーティクル用の共通Quad =====
```

⑤ `LogFaultResource` を置き換える。
```cpp
void RenderContext::LogFaultResource(D3D12_GPU_VIRTUAL_ADDRESS faultVA) {
	// 解放後に呼ばれたときは調べない
	if (!instance_) {
		return;
	}
	// --- faultVA がそのバッファの中なら、ログに出して true ---
	const auto logIfInside = [faultVA](const std::string& name, ID3D12Resource* resource) {
		if (!resource) {
			return false;
		}
		const D3D12_GPU_VIRTUAL_ADDRESS base = resource->GetGPUVirtualAddress(); // GPUアドレス
		const UINT64 size = resource->GetDesc().Width;                           // バッファのバイトサイズ
		if (faultVA < base || faultVA >= base + size) {
			return false;
		}
		LogManager::Error(std::format("[DRED] fault VA is inside '{}'  offset = {} / {} bytes", name, faultVA - base, size));
		return true;
	};

	// --- 枠ごとの置き場（使っていた範囲より後ろなら、確保していない場所を読んでいる）---
	for (size_t i = 0; i < instance_->frameUploadBuffers_.size(); ++i) {
		const FrameUploadBuffer& upload = instance_->frameUploadBuffers_[i];
		if (logIfInside(std::format("frameUploadBuffers_[{}]", i), upload.GetResource())) {
			LogManager::Error(std::format("[DRED] frameUploadBuffers_[{}] used = {} bytes（今書いている枠は {}）", i, upload.GetUsedBytes(), instance_->frameIndex_));
			return;
		}
	}
	// --- パーティクル用の共通Quad ---
	if (logIfInside("particleQuadVB_", instance_->particleQuadVB_.Get()) || logIfInside("particleQuadIB_", instance_->particleQuadIB_.Get())) {
		return;
	}
	LogManager::Error("[DRED] fault VA does not match any RenderContext buffer");
}
```
- include に `<string>` を足す（`<format>` の下）。

#### B-4 `Editor/FrameStats.cpp`

コメントだけ直す（呼んでいる関数は同じ）。
```cpp
	// 1フレームにGPU用に書いたデータの量（RenderContextのFrameUploadBuffer。置き場は枠の数だけあり、右の数は1つ分の容量）
```

**ここでビルド・起動**。ライト・影・パーティクル・文字の見た目が今と同じなら良い。

### パート C：専用のリングを PushFrameConstant に寄せる（カメラ・天球・ブルーム・被写界深度・レンズ）

5つのクラスが「Upload ヒープのバッファを自分で持ち、`slot_` をずらして書き、フレームの終わりに `ResetSlot` で戻す」を別々に持っている。全部 `RenderContext::PushFrameConstant` にして、リング・上限・`ResetSlot` を消す。
**C-1〜C-7 を全部写してからビルド**（`ResetViewIndex` が `ResetSlot` を呼んでいるため）。

#### C-1 `Scene/Skybox.h`・`Skybox.cpp`

**Skybox.h**：`void ResetSlot() { slot_ = 0; }` の行を消す。private の次の行も消す。
```cpp
	static constexpr uint32_t kMaxViewsPerFrame = 4;
	static constexpr uint32_t kSlotSize = 256;
	uint32_t slot_ = 0;
```
```cpp
	Microsoft::WRL::ComPtr<ID3D12Resource> cb_;
	uint8_t* cbMapped_ = nullptr;
```

**Skybox.cpp**
① include の `GpuResources.h` を置き換える。
```cpp
#include "HTTEngine/Graphics/Renderer/RenderContext.h"
```
② `Initialize` の `cb_ = …` と `cb_->SetName(…)` の2行を消す。
③ `Draw` の頭から `++slot_;` までを置き換える（`auto* cmdList = …` から下は、`SetGraphicsRootConstantBufferView` の1行だけ変える）。
```cpp
void Skybox::Draw(const Camera* camera, D3D12_GPU_VIRTUAL_ADDRESS cameraCB, const SceneBackground& background) {
	// 早期リターン
	HTT_ASSERT_MSG(cube_, "テクスチャが設定されていません。SetEquirectで設定してください。");
	HTT_ASSERT_MSG(camera, "カメラが設定されていません。");

	//	カメラの回転のみ
	Matrix4x4 view = camera->GetViewMatrix();
	view.m[3][0] = view.m[3][1] = view.m[3][2] = 0.0f;
	// --- このビューの定数（今の枠の置き場に書くので、ビューごとに別の場所になる）---
	SkyboxData data{};
	data.world = MakeRotateYMatrix(rotationY_);
	data.viewProj = view * camera->GetProjectionMatrix();
	data.intensity = intensity_;
	data.cubeIndex = cube_->GetSRVSlot();
	// 背景の塗り方（1色・グラデーションも、天球と同じ所をここで塗る。postRT_ のクリアの色は作ったときの色から変えない）
	data.backgroundType = static_cast<uint32_t>(background.type); // シェーダーの kBackground〜 と同じ番号
	data.solidColor = background.color;
	data.skyColor = background.skyColor;
	data.horizonColor = background.horizonColor;
	data.groundColor = background.groundColor;
	data.horizonWidth = background.horizonWidth;
	const D3D12_GPU_VIRTUAL_ADDRESS skyboxCB = RenderContext::PushFrameConstant(data);
```
```cpp
	cmdList->SetGraphicsRootConstantBufferView(rsInfo_.slotOf.at(RootBind::Skybox), skyboxCB); // b20
```

#### C-2 `Graphics/PostEffect/BloomPass.h`・`BloomPass.cpp`

**BloomPass.h**：次の行を消す。
- `static constexpr uint32_t kMaxPassPerFrame = 64; …`
- `ResetSlot` の説明と `void ResetSlot() { slot_ = 0; }`
- `static constexpr uint32_t kSlotSize = 256;`
- 最後の3行（`cb_`・`cbMapped_`・`slot_`）

**BloomPass.cpp**
① include の `GpuResources.h` を置き換える。
```cpp
#include "HTTEngine/Graphics/Renderer/RenderContext.h"
```
② `Initialize` の「パスごとに別スロットへ書く…」のコメントと `cb_` の2行を消す。
③ `BindAndDraw` を置き換える。
```cpp
void BloomPass::BindAndDraw(ID3D12PipelineState* pso, const Param& param) {
	auto* cmdList = DirectXCommon::GetCommandList();
	// パスごとに、今の枠の置き場へ書く（コマンドの実行はフレームの後なので、同じ場所を使い回すと後のパスの値で上書きされる）
	const D3D12_GPU_VIRTUAL_ADDRESS paramCB = RenderContext::PushFrameConstant(param);

	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);
	cmdList->SetGraphicsRootSignature(rsInfo_.rootSignature.Get());
	cmdList->SetPipelineState(pso);
	cmdList->SetGraphicsRootConstantBufferView(rsInfo_.slotOf.at(RootBind::Bloom), paramCB);
	cmdList->SetGraphicsRootDescriptorTable(rsInfo_.slotOf.at(RootBind::BindlessTexture), heapStart);
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cmdList->DrawInstanced(3, 1, 0, 0); // フルスクリーン三角形
}
```

#### C-3 `Graphics/PostEffect/DepthOfFieldPass.h`・`DepthOfFieldPass.cpp`

**DepthOfFieldPass.h**：次の行を消す。
- `static constexpr uint32_t kMaxPassPerFrame = 8; …`（`kMaxBlurLimit` の行は残す）
- `ResetSlot` の説明と `void ResetSlot() { slot_ = 0; }`
- `static constexpr uint32_t kSlotSize = 256;`
- `cb_`・`cbMapped_`・`slot_` の3行（`currentCB_` は残す）

**DepthOfFieldPass.cpp**
① include の `<cstring>` を消し、`GpuResources.h` を置き換える。
```cpp
#include "HTTEngine/Graphics/Renderer/RenderContext.h"
```
② `Initialize` の「ビューごとに別スロットへ書く…」のコメントと `cb_` の2行を消す。
③ `Record` の頭を置き換える（`// --- 元の絵の色と深度を…` から下はそのまま）。
```cpp
void DepthOfFieldPass::Record(RenderTexture& scene, const Camera& camera, const DepthOfFieldSettings& settings) {
	auto* cmdList = DirectXCommon::GetCommandList();

	// --- 定数（CS 2本と合成の PS で、同じ物を見る）。ビューごとに、今の枠の置き場へ書く ---
	currentCB_ = RenderContext::PushFrameConstant(MakeParam(scene, camera, settings));
```

#### C-4 `Graphics/PostEffect/LensPass.h`・`LensPass.cpp`

**LensPass.h**：次の行を消す。
- `// 1フレームに描くビュー数の上限…` と `static constexpr uint32_t kMaxPassPerFrame = 8;`
- `ResetSlot` の説明と `void ResetSlot() { slot_ = 0; }`
- `static constexpr uint32_t kSlotSize = 256;`
- 最後の3行（`cb_`・`cbMapped_`・`slot_`）

**LensPass.cpp**
① include の `<cstring>` を消し、`GpuResources.h` を置き換える。
```cpp
#include "HTTEngine/Graphics/Renderer/RenderContext.h"
```
② `Initialize` の「ビューごとに別スロットへ書く…」のコメント2行と `cb_` の2行を消す。
③ `Render` の頭の `HTT_ASSERT_MSG(slot_ < kMaxPassPerFrame, …);` を消す。
④ `Render` の `size_t offset = …` から `++slot_;` までの3行を置き換える。
```cpp
	// ビューごとに、今の枠の置き場へ書く
	const D3D12_GPU_VIRTUAL_ADDRESS paramCB = RenderContext::PushFrameConstant(param);
```
⑤ 「バインド」の `SetGraphicsRootConstantBufferView` の行を置き換える。
```cpp
	cmdList->SetGraphicsRootConstantBufferView(rsInfo_.slotOf.at(RootBind::Lens), paramCB);
```

#### C-5 `Graphics/PostEffect/PostProcess.h`・`PostProcess.cpp`

**PostProcess.h**：`void ResetSlot();` の行を消す。
**PostProcess.cpp**：「フレーム末のリセット」の大見出しと `PostProcess::ResetSlot` を消す。

#### C-6 `Graphics/Renderer/SceneRenderer.h`・`SceneRenderer.cpp`

**SceneRenderer.h**：`ResetViewIndex` の関数（コメント「カメラのリングバッファ参照位置リセット」から閉じ括弧まで）を消す。メンバの次の3行も消す。
```cpp
	Microsoft::WRL::ComPtr<ID3D12Resource> cameraCB_;
	uint8_t* cameraCBMapped_ = nullptr;
	uint32_t cameraSlot_ = 0;
```

**SceneRenderer.cpp**
① include の `GpuResources.h` を置き換える。
```cpp
#include "HTTEngine/Graphics/Renderer/RenderContext.h"
```
② `namespace { … }`（`kMaxViewsPerFrame`・`kCameraSlots`・`kCameraSlotSize`）を丸ごと消す。
③ `Initialize` の「GPUに送るカメラ構造体をMapして作成」のコメントと `cameraCB_` の行を消す。
④ `UploadCameraCB` を置き換える。
```cpp
//=============================================================================
// GPU転送用のカメラを書く
//=============================================================================
// ビューごとに、今の枠の置き場へ書く（Scene ビュー・Game ビュー・影で別の場所になる）
D3D12_GPU_VIRTUAL_ADDRESS SceneRenderer::UploadCameraCB(const Camera* camera) {
	CameraData data{};
	// --- 転送情報 ---
	const Matrix4x4& v = camera->GetViewMatrix();
	data.viewProj = v * camera->GetProjectionMatrix();
	data.inverseViewProj = Inverse(data.viewProj); // デカールが、深度からワールドの位置へ戻すのに使う
	data.worldPosition = camera->GetTranslation();
	data.right = {v.m[0][0], v.m[1][0], v.m[2][0]};
	data.up = {v.m[0][1], v.m[1][1], v.m[2][1]};
	// 霧：切ってあるビュー（エディタの Scene ビュー）には「霧なし」（濃さの上限が 0）を送る
	data.fog = instance_->viewOptions_.fog ? instance_->fog_ : FogData{};
	// 環境光：どのビューにも同じ値（Scene ビューでも、ゲームと同じ明るさで見る）
	data.environment = instance_->environment_;
	return RenderContext::PushFrameConstant(data);
}
```

#### C-7 `Window/WindowManager.cpp`

`PostRenderAll` の次の行を消す。
```cpp
	SceneRenderer::ResetViewIndex(); // カメラのリングバッファ参照位置リセット（パート C で消す）
```

**ここでビルド・起動**。Scene ビューと Game ビューで、空・ブルーム・被写界深度・レンズ（トーンマップ）が今と同じに見えれば良い。`grep -rn "ResetSlot\|kMaxPassPerFrame\|cbMapped_" project/HTTEngine` で何も出ないこと。

### パート D：GPU が使い終わるまで放さない（DeferRelease を呼ぶ）

持ち主が消す所・作り直す所で、ComPtr を `DirectXCommon::DeferRelease(std::move(…))` に渡す。

#### D-1 `Graphics/RenderTarget/RenderTexture.cpp`
```cpp
// ===== デストラクタ =====
// SRVスロットを返す（返さないと、作り直すたびに空きが減り続け、256個を使い切ったところで止まる）
// 絵（色・深度）は、前のフレームのコマンドがまだ GPU で読み書きしているかもしれないので、遅らせて放す
// （RTV・DSV のヒープは、コマンドを積むときに中身が写されるので GPU は読まない。すぐ放してよい）
RenderTexture::~RenderTexture() {
	DirectXCommon::FreeSRVSlot(srvSlot_);
	if (isDepthReadable_) {
		DirectXCommon::FreeSRVSlot(depthSrvSlot_);
	}
	DirectXCommon::DeferRelease(std::move(resource_));
	DirectXCommon::DeferRelease(std::move(depthResource_));
}
```

#### D-2 `Graphics/RenderTarget/RenderTextureCube.cpp`
```cpp
// ===== デストラクタ =====
// SRVスロットを返す。ImGuiで面を見せるために作ったスロット（6つ）も返す
// 絵は、前のフレームのコマンドがまだ GPU で読んでいるかもしれないので、遅らせて放す
RenderTextureCube::~RenderTextureCube() {
	DirectXCommon::FreeSRVSlot(srvSlot_);
	for (uint32_t slot : faceSrvSlots_) {
		DirectXCommon::FreeSRVSlot(slot);
	}
	DirectXCommon::DeferRelease(std::move(resource_));
}
```

#### D-3 `Graphics/Compute/ComputeTexture.cpp`
```cpp
// ===== 破棄 =====
// スロットを返す（返さないと、作り直すたびにヒープの空きが減っていく）
// 中身は、前のフレームのコマンドがまだ GPU で読み書きしているかもしれないので、遅らせて放す
ComputeTexture::~ComputeTexture() {
	DirectXCommon::FreeSRVSlot(srvSlot_);
	DirectXCommon::FreeSRVSlot(uavSlot_);
	DirectXCommon::DeferRelease(std::move(resource_));
}
```

#### D-4 `Graphics/Shadow/ShadowMap.cpp`

Map Size を変えると、`ShadowRenderer::RenderShadowMap` が描いている途中で作り直す（前の物はここで消える）。
```cpp
// ===== 破棄 =====
// 深度の絵は、前のフレームのコマンドがまだ GPU で読み書きしているかもしれないので、遅らせて放す
ShadowMap::~ShadowMap() {
	DirectXCommon::FreeSRVSlot(srvSlot_);
	DirectXCommon::DeferRelease(std::move(resource_));
}
```

#### D-5 `Graphics/IBL/IBLEnvironment.h`・`IBLEnvironment.cpp`

シーンを変えると、前のシーンの環境ごと消える（`DefaultScene` が持っている）。キューブ・BRDF の絵は D-1・D-2 で遅れて消えるので、定数だけ足す。

**IBLEnvironment.h**（public の `MakeFromHDR` の上）
```cpp
	// 定数バッファ（paramsCB_）を、GPU が使い終わってから放す（キューブ・BRDF の絵は、それぞれのデストラクタで同じことをする）
	~IBLEnvironment();
```
**IBLEnvironment.cpp**（`MakeFromHDR` の下）
```cpp
//=============================================================================
// 破棄
//=============================================================================
// シーンを変えたとき、前のシーンの環境ごと消える。前のフレームのコマンドがまだ GPU でこの定数を読んでいるかもしれない
IBLEnvironment::~IBLEnvironment() { DirectXCommon::DeferRelease(std::move(paramsCB_)); }
```
- デストラクタを書くと、ムーブ（`std::move` で中身を移す）が自動では作られなくなる。`IBLEnvironment` は `DefaultScene` のメンバとしてだけ使っていて、ムーブもコピーもしていないので困らない。

#### D-6 `Graphics/Renderer/SkinCache.cpp`

① include に1行足す（`<format>` の下）。
```cpp
#include <utility>
```
② `CreateOutput` の頭に足す。
```cpp
void SkinCache::CreateOutput(Output& output, uint32_t vertexCount) { 
	// 作り直すとき、前のバッファは前のフレームの GPU がまだ読んでいるかもしれないので、遅らせて放す（初めてなら空なので何もしない）
	DirectXCommon::DeferRelease(std::move(output.buffer));
	const size_t size = sizeof(Vertex3dData) * vertexCount;
```
③ `Dispatch` の「1. このフレームにRequestされなかった出力を捨てる」を置き換える。
```cpp
	// ===== 1. このフレームにRequestされなかった出力を捨てる =====
	// 消えた・無効にしたEntity、シーンの切り替え、Stopなど描かれなくなった物
	// 前のフレームのコマンドが、まだ GPU でこのバッファを読んでいるかもしれないので、すぐには放さず DeferRelease に渡す
	for (auto it = self.outputs_.begin(); it != self.outputs_.end();) {
		if (it->second.lastRequestedFrame == self.frame_) {
			++it;
			continue;
		}
		DirectXCommon::DeferRelease(std::move(it->second.buffer));
		it = self.outputs_.erase(it); // erase は消した次の要素を返す
	}
```

#### D-7 `Editor/Assets/AssetThumbnails.cpp`

`Free` を置き換える（「このフレームの GPU を待った後」の説明が、もう正しくないため）。
```cpp
// SRV のスロットを返して、GPU の絵を捨てる
// 前のフレームの ImGui の描画がまだ GPU で動いているかもしれないので、スロットも絵も、GPU が使い終わってから片付く
void Free(Thumbnail& thumbnail) {
	if (thumbnail.srvSlot != 0) {
		DirectXCommon::FreeSRVSlot(thumbnail.srvSlot); // スロットは、GPU が使い終わった後（MoveToNextFrame）から配り直される
		thumbnail.srvSlot = 0;
	}
	DirectXCommon::DeferRelease(std::move(thumbnail.resource));
}
```

**ここでビルド**（`kFramesInFlight = 1` なので、遅らせても次のフレームの頭で放されるだけ。見た目は変わらない）。

### パート E：GPU の時間を枠ごとに読む（GPUProfiler）

#### E-1 `Graphics/Profiling/GPUProfiler.h`

ファイル全体をこれにする。
```cpp
#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>

#include <wrl.h>
#include <d3d12.h>

#include "HTTEngine/Graphics/GPU/DirectXCommon.h"

/// <summary>
/// GPUが各処理にかけた時間を測るプロファイラ
/// <para>tick は枠（DirectXCommon::kFramesInFlight）ごとのクエリヒープ・読み戻しのバッファに入れ、GPU が終わった枠の物だけを読む。
/// そのため、表示は1フレーム遅れる（1つ前のフレームの時間）</para>
/// </summary>
class GPUProfiler {
public:
	// ===== Passkey Idiom =====
	class ConstructorKey {
	private:
		ConstructorKey() = default;
		friend class GPUProfiler;
	};
	explicit GPUProfiler(ConstructorKey) {} // 鍵を受け取るコンストラクタ

	// 1区間の計測結果
	struct Result {
		std::string name;
		double ms;
	};

	/// <summary>
	/// 初期化
	/// </summary>
	/// <param name = "maxScopes">1フレームで測れる区間の最大数</param>
	static void Initialize(UINT maxScopes = 128);
	// 解放（GPU を待った後に呼ぶ）
	static void Release();

	// フレームの最初に呼ぶ（Release でも）。今の枠を選び、使った区間数のカウンタを0に戻す
	static void BeginFrame();

	/// <summary>
	/// 区間の開始
	/// </summary>
	static uint32_t Begin(ID3D12GraphicsCommandList* cmd, const char* name);
	
	// 区間の終了
	static void End(ID3D12GraphicsCommandList* cmd, uint32_t scopeIndex);
	
	// 記録したtickを、今の枠の ReadbackBuffer へコピーする
	// コマンドリストをCloseする前に呼ぶこと
	static void Resolve(ID3D12GraphicsCommandList* cmd);
	
	// GPU が終わった枠（DirectXCommon::MoveToNextFrame で待った枠）の tick を ms に変換して results_ にいれる
	// MoveToNextFrame の後、次の BeginFrame の前に呼ぶ
	static void Readback();

	static const std::vector<Result>& GetResults() { return instance_->results_; };

private:
	// ===== 1つの枠の計測 =====
	struct FrameQueries {
		Microsoft::WRL::ComPtr<ID3D12QueryHeap> queryHeap;     // GPUのtickを記録する
		Microsoft::WRL::ComPtr<ID3D12Resource> readbackBuffer; // クエリ結果（tick群）を読むバッファ
		UINT64* mappedTicks = nullptr;                         // ReadbackBufferを永続マップしたポインタ
		std::vector<std::string> names;                        // 各区間の名前
		UINT scopeCount = 0;                                   // この枠のフレームで使った区間数
	};

	// シングルトン
	friend struct std::default_delete<GPUProfiler>;
	~GPUProfiler() = default;
	GPUProfiler(const GPUProfiler&) = delete;
	GPUProfiler& operator=(const GPUProfiler&) = delete;
	static std::unique_ptr<GPUProfiler> instance_;

	// 今記録している枠
	static FrameQueries& Current() { return instance_->frames_[instance_->frameIndex_]; }

	std::array<FrameQueries, DirectXCommon::kFramesInFlight> frames_; // 枠ごとの計測
	uint32_t frameIndex_ = 0;      // 今記録している枠（BeginFrame で DirectXCommon の枠に合わせる）
	UINT64 frequency_ = 0;         // GPUのtickが1秒に何回進むか
	UINT maxScopes_ = 0;           // 測れる区間の最大数
	std::vector<Result> results_;  // 換算後の結果一覧
};
```

#### E-2 `Graphics/Profiling/GPUProfiler.cpp`

ファイル全体をこれにする。
```cpp
#include "HTTEngine/Graphics/Profiling/GPUProfiler.h"
#include <algorithm>
#include <format>
#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/GPU/GpuResources.h"

// 静的メンバ変数
std::unique_ptr<GPUProfiler> GPUProfiler::instance_ = nullptr;


//=============================================================================
// 初期化
//=============================================================================
void GPUProfiler::Initialize(UINT maxScopes) { 
	HTT_ASSERT_MSG(instance_ == nullptr, "Initialize()が2回以上呼ばれています");
	instance_ = std::make_unique<GPUProfiler>(ConstructorKey());

	auto* device = DirectXCommon::GetDevice();
	instance_->maxScopes_ = maxScopes; 
	// --- 枠ごとに、クエリヒープと読み戻しのバッファを作る（GPU がまだ書いている枠の tick を、CPU が読まないように）---
	for (size_t i = 0; i < instance_->frames_.size(); ++i) {
		FrameQueries& frame = instance_->frames_[i];
		frame.names.resize(maxScopes);
		// クエリヒープ
		D3D12_QUERY_HEAP_DESC queryDesc{};
		queryDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
		queryDesc.Count = maxScopes * 2;
		device->CreateQueryHeap(&queryDesc, IID_PPV_ARGS(&frame.queryHeap));
		frame.queryHeap->SetName(std::format(L"GPUProfiler_TimestampQueryHeap{}", i).c_str());
		// ReadbackBuffer
		frame.readbackBuffer = GpuResources::CreateReadbackBuffer(maxScopes * 2 * sizeof(UINT64));
		frame.readbackBuffer->SetName(std::format(L"GPUProfiler_ReadbackBuffer{}", i).c_str());
		frame.readbackBuffer->Map(0, nullptr, reinterpret_cast<void**>(&frame.mappedTicks));
	}
	// 換算係数（1秒あたりのtick数）
	DirectXCommon::GetCommandQueue()->GetTimestampFrequency(&instance_->frequency_);
	LogManager::Log("Initialized");
}

//=============================================================================
// 解放
//=============================================================================
// GPU がまだ書いているかもしれないので、Engine::Finalize の最初の WaitForGPU の後に呼ぶ
void GPUProfiler::Release() { instance_.reset(); }

//=============================================================================
// フレームの最初に呼ぶ
//=============================================================================
void GPUProfiler::BeginFrame() {
	// 今の枠（その枠を前に使ったフレームの tick は、MoveToNextFrame の後の Readback で読み終わっている）
	instance_->frameIndex_ = DirectXCommon::GetFrameIndex();
	Current().scopeCount = 0;
}

//=============================================================================
// 区間開始
//=============================================================================
uint32_t GPUProfiler::Begin(ID3D12GraphicsCommandList* cmd, const char* name) { 
	FrameQueries& frame = Current();
	uint32_t index = frame.scopeCount++; 
	if (index >= instance_->maxScopes_) {
		return index;
	}
	frame.names[index] = name;
	// 開始tick
	cmd->EndQuery(frame.queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, index * 2);
	return index;
}

//=============================================================================
// 区間終了
//=============================================================================
void GPUProfiler::End(ID3D12GraphicsCommandList* cmd, uint32_t scopeIndex) { 
	if (scopeIndex >= instance_->maxScopes_) {
		return;
	}
	// 終了tick
	cmd->EndQuery(Current().queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, scopeIndex * 2 + 1);
}

//=============================================================================
// 記録したtickを ReadbackBufferへコピー
//=============================================================================
void GPUProfiler::Resolve(ID3D12GraphicsCommandList* cmd) {
	const FrameQueries& frame = Current();
	// 早期リターン
	if (frame.scopeCount == 0) {
		return;
	}
	UINT count = std::min(frame.scopeCount, instance_->maxScopes_) * 2;
	// Queryヒープの内容を、この枠のReadbackバッファへコピー
	cmd->ResolveQueryData(frame.queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, count, frame.readbackBuffer.Get(), 0);
}

//=============================================================================
// msに変換してresults_にいれる
//=============================================================================
void GPUProfiler::Readback() {
	instance_->results_.clear(); 
	// MoveToNextFrame の後の今の枠は、GPU が終わった（待った）枠。中身は1つ前のフレームの tick
	const FrameQueries& frame = instance_->frames_[DirectXCommon::GetFrameIndex()];
	UINT count = std::min(frame.scopeCount, instance_->maxScopes_);
	// 早期リターン
	if (count == 0 || instance_->frequency_ == 0) {
		return;
	}
	// 永続ポインタから読む
	for (UINT i = 0; i < count; ++i) {
		UINT64 begin = frame.mappedTicks[i * 2];
		UINT64 end = frame.mappedTicks[i * 2 + 1];
		double ms = (end > begin) ? double(end - begin) * 1000.0 / double(instance_->frequency_) : 0.0;
		instance_->results_.push_back({frame.names[i], ms});
	}
}
```

#### E-3 `Engine.cpp`（`EndFrame`）

`GPUProfiler::BeginFrame()` を `#ifdef USE_IMGUI` の外へ出す（Release でも今の枠を選ぶため）。
```cpp
void Engine::EndFrame() {
#ifdef USE_IMGUI
	// Updateの処理時間を確定
	auto updateEnd = std::chrono::high_resolution_clock::now();
	float updateMs = std::chrono::duration<float, std::milli>(updateEnd - instance_->updateStart_).count();
	Profiler::Category(ProfCategory::CPU).Group("Times").Value("Update", updateMs, "ms");

	// Renderの処理時間を計測（CPU時間）
	auto renderStart = std::chrono::high_resolution_clock::now();
#endif
	// GPU時間での測定を開始（今の枠を選ぶので、Release でも呼ぶ）
	GPUProfiler::BeginFrame();

	// Render
	instance_->windowManager_.PreRenderAll();
	instance_->windowManager_.PostRenderAll();
```
- `FrameStats::Report`（`Readback` を呼ぶ）は `PostRenderAll`（＝`MoveToNextFrame`）の後なので、そのままでよい。

### パート F：ImGui の枠の数（ImGuiManager.cpp）

`Initialize` の1行を置き換える。
```cpp
	initInfo.NumFramesInFlight = DirectXCommon::kFramesInFlight; // 頂点バッファを持ち回る数・消すテクスチャを待つフレーム数（枠の数と同じにする）
```

### パート G：枠を2つにする（DirectXCommon.h）

```cpp
	static constexpr uint32_t kFramesInFlight = 2;   // 枠の数＝GPU に出したまま終わりを待っていないフレームの最大数（1 なら毎フレーム GPU の終わりを待つ）
```
**ここでビルド・起動**。ここから CPU と GPU が重なる（5章の②〜④）。

## 5. 確かめ方

Debug で確かめる（デバッグレイヤーが付き、エラー・警告で止まる。`GraphicsDebug::SetupInfoQueue`）。

**① パート A の後（枠 1）**
- 起動して、今と同じに動く（FPS も同じ）。Play / Stop、シーンの切り替え、ウィンドウの最大化・元に戻す・ドラッグで大きさを変える、×で閉じる。

**② 速さ（パート G の後）**
1. Sandbox を起動し、`project/Sandbox/Resources/scenes/PrimitiveInstancingTest.scene.json` を開いて Play。
2. Profiler の **Frame → FPS・Frame Time** と、**GPU → Times**・**CPU → Times（Update・Render）** を見る。
3. 見込み：FPS が 30 → **50 くらい**。Frame Time が「CPU（Update＋Render）＋ GPU」ではなく、大きい方（GPU の 20ms）に近くなる。
4. 比べるとき：`kFramesInFlight` を 1 に戻してビルドすると、前と同じ（毎フレーム待つ）になる。
5. 30 台のままなら、2 枚のスワップチェーンと垂直同期で引っかかっている（3章の弱い所）。そのときは数字を残して 7章へ。

**③ 落ちない・デバッグレイヤーが何も言わない（パート G の後）**

Output ウィンドウに `D3D12 ERROR` / `D3D12 WARNING` が出ないこと。特に次の3つは、この作業で起きうる物。
- `OBJECT_DELETED_WHILE_STILL_IN_USE`：GPU が使っている物を放した（`DeferRelease` を通していない所がある）
- `COMMAND_ALLOCATOR_SYNC`（使用中のアロケータを Reset した）：枠の待ち方の間違い
- Upload ヒープの書き換えの間違いは、デバッグレイヤーには出ず見た目に出る：ちらつく・空や影が別のビューの物になる（`PushFrameConstant` に寄せていない定数がある）

| やること | 通る所 |
|---|---|
| Play / Stop を 10 回。Restart も | シーンの作り直し（`IBLEnvironment`・`SkinCache` の出力が消える）。Profiler の **SRV Slots**・**Skin Buffers** が増え続けないこと |
| シーンを切り替える（`ShadowTest`・`BoneAttachTest`・`SampleScene` を順に開く） | 前のシーンの環境（キューブ・BRDF・定数）が `DeferRelease` で消える |
| `ShadowTest` で、ライトの Inspector の **Map Size** を変える（Play 中・停止中の両方） | 描いている途中の `ShadowMap` の作り直し |
| `BoneAttachTest` で Play し、スキンのあるモデルを Hierarchy で無効にする・消す・Undo する | `SkinCache` の出力を捨てる・作り直す |
| ウィンドウの端をドラッグして大きさを変える・最大化・元に戻す | `RenderWindow::Resize`（中で全部待つ） |
| Project ウィンドウで、絵の入ったフォルダを開いてスクロールする（サムネイルを 48 枚より多く出す） | `AssetThumbnails` の捨てる・作り直す |
| マテリアルの Inspector で Shader を切り替える | 新しい PSO・ルートシグネチャを作る（実行中に消す所は無いので、作れれば良い） |
| ×で閉じる | `Engine::Finalize` の最初の `WaitForGPU`。閉じるときに D3D12 のエラーが出ず、止まらずに終わること |

**④ Release**
- Release でもビルドし、起動して最初のシーンが描けること（Release は `GPUProfiler::BeginFrame` を今回から呼ぶ）。

## 6. ドキュメントに書き足す

### 6.1 `Docs/Reference/01-Overview.md`（フレームの順番の表の 12）
```markdown
| 12 | `Engine::EndFrame`：`PreRenderAll`（文字のアトラスを送る・スキンのあるメッシュを CS で曲げる・積んだ要求を描く・ポストエフェクト）→ `PostRenderAll`（ImGui・Present → `DirectXCommon::MoveToNextFrame`：GPU の終わりは待たずに次の枠へ。2フレーム前に同じ枠を使ったフレームが終わるのだけ待ち、その枠で返してもらったSRVスロット・`DeferRelease` した物を片付ける → `RenderContext::ResetFrame`） | エンジン |
```
「覚えておくこと」の最後に1行足す。
```markdown
- **GPU は CPU より1フレーム遅れて、同時に動いている**（CPU がフレーム N＋1 を進めている間に、GPU がフレーム N を描く）。ゲーム側の書き方は変わらない（`Draw` で積むだけ）。エンジンの中で GPU の物を作る・消すときは [18章](18-Pitfalls.md) の下の3つ
```

### 6.2 `Docs/Reference/18-Pitfalls.md`（表の最後に足す）
```markdown
| 実行中に消す・作り直すクラスで、GPU の物（`ComPtr<ID3D12Resource>` など）をそのまま放す（デストラクタ任せ・`Reset`・上書き） | 前のフレームのコマンドがまだ GPU で読んでいて、デバッグレイヤーの `OBJECT_DELETED_WHILE_STILL_IN_USE`・落ちる | 持ち主のデストラクタ・作り直す所で `DirectXCommon::DeferRelease(std::move(resource_))`（SRV スロットの `FreeSRVSlot` と同じ所） |
| CPU が毎フレーム書く定数を、自分で作った Upload ヒープのバッファ（`CreateMappedUploadBuffer`）の同じ場所に書く | GPU が前のフレームの値を読む前に上書きされる（ちらつく・別のビューの値で描かれる） | `RenderContext::PushFrameConstant` / `PushFrameArray`（枠ごとの置き場に書く） |
| `PushFrameConstant` / `PushFrameArray` が返した場所を覚えて、次のフレームにも使う | 同じ枠が回ってきたときに、別のデータで上書きされている | 毎フレーム書き直す（書いたフレームのコマンドの中でだけ使う） |
```

### 6.3 `Docs/Reference/17-Editor.md`（Profiler → GPU → Stats の行）
```markdown
| **Profiler → GPU → Stats** | Draw Calls・Skin Buffers（CS で曲げるスキンのあるモデルのバッファの数）・Frame Upload（1フレームに GPU 用に書いた量。右の数は置き場1つ分の容量で、置き場は枠の数〈2〉だけある）・**SRV Slots**（テクスチャの棚の使っている数。256個〈0番は ImGui〉しかないので、Play / Stop を繰り返しても増え続けないことをここで見る。返して GPU を待っている分も数える）。**GPU → Times** は1フレーム遅れ（GPU が描き終わった1つ前のフレームの時間） |
```

### 6.4 `Docs/Tasks/FrameLoop.md`

「予定」の表の Step 2 と Step 4 の「状態」を置き換える。
```markdown
| 2 | SceneRendererのカメラ、Skybox、Bloom、Lensの定数も `FrameUploadBuffer` から取る | FramesInFlight.md のパート C で一緒にやる（DepthOfField も） |
| 4 | GPUを待たない作り（frames in flight） | FramesInFlight.md（2026-12-03 写経 md。`kFramesInFlight = 2`） |
```
「決めたこと」の「ライトのバッファは `FrameUploadBuffer` に入れない（Step 1）」の行を置き換え、その下に足す。
```markdown
| ライトも `FrameUploadBuffer` に入れる（Step 4 で変えた。Step 1 の「入れない」をやめた） | 枠ごとに置き場を持つと、固定の場所は GPU が読んでいる間に上書きされる。`SetFrameLights` は値を覚え、最初に描くときに今の枠へ1回だけ書く |
| GPU の物を実行中に放すときは `DirectXCommon::DeferRelease`。SRV スロットの配り直しも、同じ枠の列で待つ（Step 4） | 「GPU が使い終わったか」を知っているのはフェンスを持つ DirectXCommon だけ。待ち方を1つにする |
| 容量は置き場1つで 64MB のまま、枠の数（2）だけ持つ（Step 4） | 群衆 4000 個のシーンで足りるかは、Profiler の Frame Upload で見て決める |
```

## 7. この後

- **スワップチェーンを 3 枚にする**：②で 50 に届かなかったら。`kSwapChainBufferCount` を 3 にし、`RenderWindow` の `swapChainResources_[0]`・`[1]` と書いている所（`Resize` の中）を for にする。枠の数とは別に決められる。
- **待ち時間を Profiler に出す**：`MoveToNextFrame` で待った時間を CPU → Times に出すと、「GPU が律速か」が一目で分かる。
- **マルチスレッド**（FrameLoop.md の Step 5）：コマンドを複数のスレッドで積むときも、枠ごとにアロケータを分ける今回の形がそのまま土台になる。
