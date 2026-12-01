参照：[RenderStates.h](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)・[RenderStates.cpp](../../project/HTTEngine/Graphics/Pipeline/RenderStates.cpp)・[ShaderConstants.h](../../project/HTTEngine/Graphics/Pipeline/ShaderConstants.h)・[PSOManager.cpp](../../project/HTTEngine/Graphics/Pipeline/PSOManager.cpp)・[RootSignatureManager.cpp](../../project/HTTEngine/Graphics/Pipeline/RootSignatureManager.cpp)・[RenderQueue.cpp](../../project/HTTEngine/Graphics/Renderer/RenderQueue.cpp)・[SceneRenderer.cpp（描く順番）](../../project/HTTEngine/Graphics/Renderer/SceneRenderer.cpp)・[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)・[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)・[Object3d.VS.shader](../../project/HTTEngine/Shader/Data/Model/Object3d.VS.shader)・[ModelDepth.PS.shader（パスごとの PS の前例）](../../project/HTTEngine/Shader/Data/Model/ModelDepth.PS.shader)・[ModelSurface.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/ModelSurface.hlsli.shader)・[EngineComponents.cpp](../../project/HTTEngine/Components/EngineComponents.cpp)・[ModelRendererEditor.cpp](../../project/HTTEngine/Editor/Inspector/ModelRendererEditor.cpp)・[PrimitiveRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)・[8章 描画](../Reference/08-Rendering.md)・見た目の参考 [BAKUDO（Steam のスクリーンショット）](https://store.steampowered.com/app/2275860/BAKUDO/)・考え方の参考 [VRM MToon（outlineWidthMode・outlineLightingMixFactor）](https://github.com/vrm-c/vrm-specification/blob/master/specification/VRMC_materials_mtoon-1.0/README.md)・前の作業 [ToonShading.md](ToonShading.md)・[RimLight.md](RimLight.md)・[ShadowMap.md](ShadowMap.md)

# 輪郭線（背面法）

ブランチ：`feature/ToonShading` の続き（4d163e3 の上）。答え合わせの写しは scratchpad の worktree（ブランチ `answer-outline`）。
写しでは、この md のコードのまま Debug のビルドが通り（エラー・エンジンの警告なし）、Sandbox の ToonShadingTest で見た目まで確かめた（Toon の赤い球・歩く人に暗い線が出る。Base Color Mix 1 の青い球は濃い青の線になる。起動のログにエラーなし）。
11-30：頼まれて、写経せずに本体（`feature/ToonShading`）へ直接入れた。Debug のビルドは通った（本体での起動・見た目は未確認）。Reference の 8章に「輪郭線」を足した。コミットはまだ。

## 1. 頼まれたこと
- アニメ調の次の段。キャラの形の外側に線を出す。

## 2. 今の形と、足りない物
- 輪郭線のやり方は大きく2つある。

| やり方 | 中身 | 向き・不向き |
|---|---|---|
| **背面法**（今回） | 同じメッシュを法線の向きに少し膨らませ、**裏の面だけ**を線の色で描く。元の物より外にはみ出た所が線に見える | 物ごとに太さ・色を変えられる。キャラ向き。メッシュを2回描く |
| 画面のエッジ検出 | 描き終わった絵の深度・法線の差が大きい所に線を引く（ポストエフェクト） | 全部の物に一度に付く。背景向き。物ごとに色を変えにくい。法線の絵が要る（今のエンジンは前方レンダリングで、法線の絵が無い） |

- **同じメッシュを、パスごとに違う PSO で描く仕組みがもうある**（`MeshPass`）。色を塗る（Color）・深度プリパス（DepthPrepass）・影の深度（ShadowCaster）の3つ。深度だけのパスは、PS を `ModelDepthPS` に差し替えて同じ RootSignature で描いている。
  → 輪郭線は、ここに **4つ目のパス `Outline`** として足すのが一番そろう。VS も PS も輪郭線の物に差し替える。
- 描く順番は `RenderQueue::FlushOpaqueMesh`（不透明な物を色で塗る）。この後に Outline のパスを通せば、深度は物の色を塗った物と比べられる。
- 裏の面だけ描く設定（表の面のカリング）は `RasterizerType::SolidFront` がある。ただし影の深度用のずらし（DepthBias 10000）が入っていて、線が奥へずれる。なので、パス専用の設定を作る。

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| どこに足すか | `MeshPass::Outline` を足す。`FlushOpaqueMesh` で、色を塗った直後に同じ不透明の一覧を Outline のパスで描く | 深度だけのパスと同じ仕組みに乗る。並べ替え（SortKey）・ビューの分け方・RootSignature の結び方をそのまま使える |
| 描く物 | 深度を書く物（`TestWrite`）で、`outlineWidth > 0` の物だけ | 半透明は線を出さない（裏の面が透けて見えてしまう）。0 なら PSO も作らない |
| シェーダー | どの Model の Shader でも、Outline のパスは `ModelOutlineVS`・`ModelOutlinePS` を使う（`PSOManager` がパスで差し替える） | 深度だけのパスの `ModelDepthPS` と同じ形。Shading（Toon・PBR など）に関係なく線を付けられる |
| RootSignature | Model の Shader の RootSignature に、輪郭線の VS・PS のリソースも足す。`RootSignatureManager::AddVertexStage` を作る | 深度だけの PS を `AddPixelStage` で足しているのと同じ。輪郭線の VS は `gMaterial`（太さ）を読むので、PS だけだった `gMaterial` が VS からも見えるようになる |
| 膨らませ方 | VS でワールドの位置を `法線 × Width` だけ外へ出す。**Keep Screen Width**（既定 ON）なら、Width にカメラからの距離を掛ける | 距離を掛けると、遠くても画面の上で同じ太さになる（Width は「カメラから 1m の所での太さ」）。画面の大きさ（ピクセル）を VS に送らなくてよい。外すとワールドの太さ（遠いほど細い） |
| VS の同じ処理 | ワールドの位置・法線を作る所（ビルボードを含む）を `Object3dWorld.hlsli` の `ToWorld` に出し、`Object3d.VS` と `ModelOutline.VS` の両方から呼ぶ | 同じ 30 行をコピーしない。ビルボードの物も、同じ向きのまま膨らむ |
| 裏の面だけ | `RenderStates::MakeOutlineRasterizerDesc`（表の面のカリング・深度のずらし無し）。パスで決めるので、物の RasterizerType は見ない | SolidFront は影用のずらしが入っている。両面（SolidNone）の物でも、線は裏の面だけで描く |
| 線の色 | `Color`（sRGB）。`Base Color Mix`（0〜1）で物の色を掛けられる。光は当てない | アニメの線は「黒」か「物の色の濃い色」が多い（髪は茶色の線など）。物の色は `GetModelSurface` から取る |
| 切り抜き・ディゾルブ | PS で `GetModelSurface` を通す（消えた所は線も消える） | ディゾルブで消えていく物の線が残らない |
| 深度・ステンシル | 深度を書く（TestWrite）。ステンシルに「デカールを受けない印」（`MarkNoDecal`）を書く | 線の後ろの物に線が隠れない。デカール（床の予告など）が線に塗られない |
| 霧 | PS で `ApplyFog` を掛ける | 遠くの物と線の色がずれない |
| 影 | 線は影を落とさない（ShadowCaster のパスで描かない） | 膨らんだ分だけ影が太るのを防ぐ |
| 値の置き場所 | `OutlineParams`（width・color・baseColorMix・keepScreenWidth）を `MaterialParams::outline` に持つ | Toon と同じ所。Primitive・Model の両方に届く。Model では Override に関係なくいつも効く |
| GPU に送る形 | `Material3dData` の終わりに 16 バイト×2（色・太さ／Base Color Mix・Keep Screen Width・余り2つ）。240 → 272 バイト | 輪郭線の VS・PS が `gMaterial` から読む |
| 既定の値 | Width 0（線なし）・色 (0.1, 0.08, 0.12)・Base Color Mix 0・Keep Screen Width ON | 前の物の見た目が変わらない。真っ黒より少し紫に寄せた線 |

**分かっている弱い所**
- **角のある形**（Primitive の箱・ローポリの硬い角）は、角で法線が面ごとに分かれているので、膨らませると角で線が切れる。丸い形（球・キャラ）向け。直すには、モデル側で「なめらかにした法線」を別に持たせる（頂点カラー・タンジェントに入れる）必要がある。
- 線の太さは法線の向きに出すので、**へこんだ所**（脇の下・指の間）では線が内側に食い込むことがある。
- メッシュを2回描くので、線を付けた物は描く重さが増える（線の付いた物だけ）。

## 4. 写経
**パート A〜E が全部そろうまでは、正しく描かれない**（`Material3dData` と `ModelMaterial` の並びを同時に変えるため。輪郭線の VS・PS が無いと、Model の RootSignature も作れない）。

### パート A：値（RenderStates.h・ShaderConstants.h・ModelSurface.hlsli）

**[RenderStates.h](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)**。`ToonParams` の `};` の下（`MaterialParams` の上）に足す。
```cpp

// ===== 輪郭線（背面法。色はInspectorで選ぶsRGB。Rendererがリニアに直す）=====
// 色を塗った後に、同じメッシュを法線の向きに width だけ膨らませ、裏の面だけを線の色で描く。表の面より外にはみ出た所が線に見える
// どの Shading でも使える（不透明な物だけ）
struct OutlineParams {
	float width = 0.0f;                         // 線の太さ（0 なら線は無い。keepScreenWidth のときはカメラから 1m の所での太さ（m）、外すとワールドの太さ（m））
	Vector3 color = {0.1f, 0.08f, 0.12f};       // 線の色（sRGB）
	float baseColorMix = 0.0f;                  // 線の色に物の色をどれだけ掛けるか（0：線の色そのまま 1：線の色 × 物の色＝物の色の濃い線）
	bool keepScreenWidth = true;                // true：カメラからの距離を掛け、遠くても画面の上で同じ太さにする false：ワールドの太さ（遠いほど細い）
};
```
同じファイルの `MaterialParams`。`toon` の下に1行足す。
```cpp
	ToonParams toon;                              // トゥーンの陰（Toon のときだけ使う。読み込んだマテリアルに無いので、Model Renderer では Override に関係なくいつも効く）
	OutlineParams outline;                        // 輪郭線（どの Shading でも使える。読み込んだマテリアルに無いので、Model Renderer では Override に関係なくいつも効く）
};
```
同じファイルの `MeshPass`。上のコメントに1行と、`Outline` を足す。
```cpp
// 色を塗る前に深度だけのパスを2つ通す（影の深度・深度プリパス） 。どちらもRTVを結ばず、PSは切り抜きだけにする
// 色を塗った後に、輪郭線のパスを通す（輪郭線のある不透明な物だけ）
enum class MeshPass {
	Color,        // 色を塗る（物のShader・Blend・深度・ステンシルのまま）
	DepthPrepass, // 深度プリパス: カメラから見た深度だけを書く（色を塗る前に一番手前の深度をそろえておく）
	ShadowCaster, // 影の深度: ライトから見た深度だけを書く（面の傾きに合わせて深度をずらす）
	Outline,      // 輪郭線: 膨らませた裏の面を、線の色で描く（VS・PS は輪郭線の物。表の面を描かない）
};
```
同じファイルの `RenderStates` クラス。`MakeShadowCasterRasterizerDesc` の宣言の下に足す。
```cpp

	/// <summary>
	/// 輪郭線のパスの RasterizerType の設定（表の面を描かない。深度はずらさない）
	/// <para>膨らませたメッシュの裏の面だけを描くと、元の面より外にはみ出た所だけが残って線に見える</para>
	/// </summary>
	static D3D12_RASTERIZER_DESC MakeOutlineRasterizerDesc();
```

**[RenderStates.cpp](../../project/HTTEngine/Graphics/Pipeline/RenderStates.cpp)**。`MakeShadowCasterRasterizerDesc` の関数の下に足す。
```cpp


//=============================================================================
// 輪郭線を描くときの D3D12_RASTERIZER_DESC
//=============================================================================
D3D12_RASTERIZER_DESC RenderStates::MakeOutlineRasterizerDesc() {
	// 物の RasterizerType に関係なく、表の面を描かない（裏の面だけ）。深度はずらさない（SolidFront は影用のずらしが入っているので使わない）
	D3D12_RASTERIZER_DESC desc = MakeRasterizerDesc(RasterizerType::SolidBack);
	desc.CullMode = D3D12_CULL_MODE_FRONT;
	return desc;
}
```

**[ShaderConstants.h](../../project/HTTEngine/Graphics/Pipeline/ShaderConstants.h)** の `Material3dData`。`rimPad` の下に足し、`static_assert` の 240 を 272 にする。
```cpp
	float rimPad = 0.0f;                            // 16 バイトにそろえる余り
	// --- 輪郭線（OutlineParams を詰めた物。輪郭線のパスの VS・PS だけが読む）---
	Vector3 outlineColor = {0.0f, 0.0f, 0.0f};      // 線の色（リニア）
	float outlineWidth = 0.0f;                      // 線の太さ（0 なら輪郭線のパスで描かない）
	float outlineBaseColorMix = 0.0f;               // 線の色に物の色を掛ける割合
	uint32_t outlineKeepScreenWidth = 1;            // 1：カメラからの距離を太さに掛ける（画面の上で同じ太さ） 0：ワールドの太さ
	float outlinePad[2] = {};                       // 16 バイトにそろえる余り
};
// HLSL の定数バッファは 16 バイトずつに詰めるので、並びを変えたら .hlsli も同じに直す（大きさがずれたら、ここで止まる）
static_assert(sizeof(Material3dData) == 272,"Material3dData の大きさが ModelSurface.hlsli の ModelMaterial と違います");
```
- `bool` は HLSL では 4 バイトなので、C++ でも `uint32_t` で送る（`bool` のままだと 1 バイトで並びがずれる）。

**[ModelSurface.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/ModelSurface.hlsli.shader)** の `ModelMaterial`。`rimPad` の下に足す。上のコメントの「240 バイト」も「272 バイト」にする。
```hlsl
    float rimPad;                 // 16 バイトにそろえる余り
    // --- 輪郭線（C++ の Material3dData と同じ並び。輪郭線のパスの VS・PS だけが読む）---
    float32_t3 outlineColor;      // 線の色（リニア）
    float outlineWidth;           // 線の太さ（0 なら輪郭線のパスで描かない）
    float outlineBaseColorMix;    // 線の色に物の色を掛ける割合
    uint outlineKeepScreenWidth;  // 1：カメラからの距離を太さに掛ける（画面の上で同じ太さ） 0：ワールドの太さ
    float2 outlinePad;            // 16 バイトにそろえる余り
};
```

### パート B：シェーダー（3つ足して、1つ直す）

**新しいファイル** `project/HTTEngine/Shader/Data/Model/Object3dWorld.hlsli.shader`。今の `Object3d.VS` の中身（ワールドの位置・法線を作る所）を、そのまま関数にした物。
```hlsl
#META
stage: Include
#META_END

#HLSL
// モデルの頂点を、ワールドの位置と法線にする所（色を塗る VS（Object3d.VS）と輪郭線の VS（ModelOutline.VS）で同じ物を使う）
// 先に "Buffers/Camera.hlsli" と "Buffers/ObjectTransform.hlsli" を include しておく

// ===== VS に入る頂点 =====
struct VertexShaderInput {
    float32_t4 position : POSITION0;
    float32_t2 texcoord : TEXCOORD0;
    float32_t3 normal   : NORMAL0;
};

// ===== ローカルの位置・法線 → ワールドの位置・法線 =====
// ビルボード（billboardMode 1：カメラの方を向く 2：Y軸だけ回す）なら、回転をカメラの軸で置き換える
void ToWorld(float32_t4 position, float32_t3 normal, out float4 worldPos, out float3 worldNormal)
{
    if (gObjectTransform.billboardMode != 0)
    {
        // --- カメラの方を向く3本の軸を作る ---
        float3 axisX = gCamera.right;
        float3 axisY = gCamera.up;
        if (gObjectTransform.billboardMode == 2)
        {
            // Y軸だけ回す：上はワールドの上のまま、右はカメラの右を水平にしたもの
            float3 flatRight = float3(gCamera.right.x, 0.0f, gCamera.right.z);
            float flatLength = length(flatRight);
            axisX = (flatLength > 1.0e-4f) ? flatRight / flatLength : gCamera.right;
            axisY = float3(0.0f, 1.0f, 0.0f);
        }
        float3 axisZ = cross(axisX, axisY); // 左手系なので「右 × 上 = 奥」

        // --- world から位置と大きさだけ取り出す（回転はカメラの軸で置き換える）---
        float3 center = float3(gObjectTransform.world._41, gObjectTransform.world._42, gObjectTransform.world._43);
        float3 scale = float3(
            length(float3(gObjectTransform.world._11, gObjectTransform.world._12, gObjectTransform.world._13)),
            length(float3(gObjectTransform.world._21, gObjectTransform.world._22, gObjectTransform.world._23)),
            length(float3(gObjectTransform.world._31, gObjectTransform.world._32, gObjectTransform.world._33)));

        // --- 頂点をカメラの軸で組み立てる（zも使うので、立体のモデルも潰れない）---
        float3 local = position.xyz * scale;
        worldPos = float4(center + axisX * local.x + axisY * local.y + axisZ * local.z, 1.0f);
        // 法線は大きさで割ってから同じ軸で回す（非均一スケールでも面に垂直になる。Light.md Step 5.7と同じ理由）
        worldNormal = normalize(axisX * (normal.x / scale.x) + axisY * (normal.y / scale.y) + axisZ * (normal.z / scale.z));
    }
    else
    {
        worldPos = mul(position, gObjectTransform.world);
        worldNormal = normalize(mul(normal, (float32_t3x3) gObjectTransform.normalMatrix));
    }
}
#HLSL_END
```

**[Object3d.VS.shader](../../project/HTTEngine/Shader/Data/Model/Object3d.VS.shader)**。丸ごと入れ替える（`VertexShaderInput` と、ビルボードの if は上のファイルへ移った）。
```hlsl
#META
stage:   VS
profile: vs_6_0
#META_END

#HLSL
#include "Object3d.hlsli"
#include "Buffers/Camera.hlsli"
#include "Buffers/ObjectTransform.hlsli"
#include "Object3dWorld.hlsli"


VertexShaderOutput main(VertexShaderInput input) {
    VertexShaderOutput output;

    // ワールドの位置と法線（ビルボードもここで。Object3dWorld.hlsli）
    float4 worldPos;
    float3 worldNormal;
    ToWorld(input.position, input.normal, worldPos, worldNormal);

    output.position = mul(worldPos, gCamera.viewProj);
    output.texcoord = input.texcoord;
    output.normal = worldNormal;
    output.worldPosition = worldPos.xyz;
    return output;
}
#HLSL_END
```

**新しいファイル** `project/HTTEngine/Shader/Data/Model/ModelOutline.VS.shader`。
```hlsl
#META
stage:   VS
profile: vs_6_0
#META_END

#HLSL
// 輪郭線のパスの VS（背面法）
// 頂点を法線の向きに Outline Width だけ外へ出す。PSO は表の面を描かないので、膨らんだ形の裏の面だけが残り、元の面より外にはみ出た所が線に見える
// 物の Shader に関係なく、Model の輪郭線はみんなこの VS を使う（RootSignature は物の Shader と同じ物。PSOManager が足している）
#include "Object3d.hlsli"
#include "Buffers/Camera.hlsli"
#include "Buffers/ObjectTransform.hlsli"
#include "Object3dWorld.hlsli"
#include "ModelSurface.hlsli"


VertexShaderOutput main(VertexShaderInput input) {
    VertexShaderOutput output;

    // ワールドの位置と法線（色を塗る VS と同じ。Object3dWorld.hlsli）
    float4 worldPos;
    float3 worldNormal;
    ToWorld(input.position, input.normal, worldPos, worldNormal);

    // --- 法線の向きに膨らませる ---
    // Keep Screen Width：カメラからの距離を掛ける。遠いほど太く出すと、画面の上では同じ太さに見える（Width はカメラから 1m の所での太さ）
    float width = gMaterial.outlineWidth;
    if (gMaterial.outlineKeepScreenWidth != 0)
    {
        width *= length(gCamera.worldPosition - worldPos.xyz);
    }
    worldPos.xyz += worldNormal * width;

    output.position = mul(worldPos, gCamera.viewProj);
    output.texcoord = input.texcoord;
    output.normal = worldNormal;
    output.worldPosition = worldPos.xyz;
    return output;
}
#HLSL_END
```
- ファイル名を `Outline` ではなく `ModelOutline` にしたのは、シェーダーの名前（`ModelOutlineVS`）がほかのフォルダの物とぶつからないように（`ModelDepthPS` と同じ付け方）。
- `ModelSurface.hlsli` は `gMaterial` を読むためだけに include する。テクスチャを読む関数は VS では呼ばないので、VS の中には入らない。

**新しいファイル** `project/HTTEngine/Shader/Data/Model/ModelOutline.PS.shader`。
```hlsl
#META
stage:   PS
profile: ps_6_0
#META_END

#HLSL
// 輪郭線のパスの PS。線の色で塗る（光は当てない）
// 面の色（GetModelSurface）を通すので、切り抜き・ディゾルブで消えた所は線も消える
#include "Object3d.hlsli"
#include "ModelSurface.hlsli"
#include "Buffers/Camera.hlsli"
#include "Fog/Fog.hlsli"

PixelShaderOutput main(VertexShaderOutput input) {
    ModelSurface surface = GetModelSurface(input.texcoord);
    if (surface.alpha == 0.0f) {
        discard;
    }

    PixelShaderOutput output;
    // 線の色 × 物の色（Base Color Mix の割合だけ。1 なら物の色の濃い線になる）
    float32_t3 color = gMaterial.outlineColor * lerp(float32_t3(1.0f, 1.0f, 1.0f), surface.baseColor, gMaterial.outlineBaseColorMix);
    output.color.rgb = ApplyFog(color, input.worldPosition); // 霧（物と同じく、遠いほど霧の色に寄る）
    output.color.a = 1.0f;
    return output;
}
#HLSL_END
```

**ファイルを3つ足したので、プロジェクトにも足す**（AGENTS.md の決まり）。Visual Studio で `HTTEngine/Shader/Data/Model` のフィルターを右クリック →「追加」→「既存の項目」で、`Object3dWorld.hlsli.shader`・`ModelOutline.VS.shader`・`ModelOutline.PS.shader` を選ぶ。
手で書くなら、`Object3d.VS.shader` の行の下にそれぞれ足す。
```xml
    <None Include="HTTEngine\Shader\Data\Model\Object3dWorld.hlsli.shader" />
    <None Include="HTTEngine\Shader\Data\Model\ModelOutline.VS.shader" />
    <None Include="HTTEngine\Shader\Data\Model\ModelOutline.PS.shader" />
```
```xml
    <None Include="HTTEngine\Shader\Data\Model\Object3dWorld.hlsli.shader">
      <Filter>HTTEngine\Shader\Data\Model</Filter>
    </None>
    <None Include="HTTEngine\Shader\Data\Model\ModelOutline.VS.shader">
      <Filter>HTTEngine\Shader\Data\Model</Filter>
    </None>
    <None Include="HTTEngine\Shader\Data\Model\ModelOutline.PS.shader">
      <Filter>HTTEngine\Shader\Data\Model</Filter>
    </None>
```

### パート C：PSO と RootSignature（PSOManager・RootSignatureManager）

**[RootSignatureManager.h](../../project/HTTEngine/Graphics/Pipeline/RootSignatureManager.h)**。`AddPixelStage` の宣言の下に足す。
```cpp

	/// <summary>
	/// VS1本分のリソースを足す（同じRootSignatureで、別のVSのPSOも作るとき）
	/// <para>もうある物は足さない（PSだけが使っていた物は、別のVSからも見えるようにする）</para>
	/// </summary>
	static void AddVertexStage(std::vector<MergedBind>& binds, const std::vector<ShaderResourceBinding>& vs);
```

**[RootSignatureManager.cpp](../../project/HTTEngine/Graphics/Pipeline/RootSignatureManager.cpp)**。`AddPixelStage` の関数の下に足す。
```cpp

// ===== VS1本分を足す =====
void RootSignatureManager::AddVertexStage(std::vector<MergedBind>& binds, const std::vector<ShaderResourceBinding>& vs) {
	// AddPixelStage の逆。同じリソースがあれば、PSだけの物はALLに昇格（VSだけの物はそのまま）。無ければVS専用として追加
	for (const auto& v : vs) {
		auto it = std::find_if(binds.begin(), binds.end(), [&](const MergedBind& m) {
			return m.bind.name == v.name && m.bind.type == v.type && m.bind.registerNumber == v.registerNumber && m.bind.space == v.space;
		});
		if (it == binds.end()) {
			binds.push_back({v, D3D12_SHADER_VISIBILITY_VERTEX}); // VS専用
		} else if (it->visibility == D3D12_SHADER_VISIBILITY_PIXEL) {
			it->visibility = D3D12_SHADER_VISIBILITY_ALL; // VSにもPSにもある
		}
	}
}
```

**[PSOManager.cpp](../../project/HTTEngine/Graphics/Pipeline/PSOManager.cpp)**。上の無名 namespace の中、`kDepthOnlyPSName` から `GetPixelShaderName` までを、下と入れ替える。
```cpp
// 深度だけのパスのPS。Modelの切り抜き（ModelSurface.hlsli）だけして色は出さない
const std::string kDepthOnlyPSName = "ModelDepthPS";
// 輪郭線のパスのVS・PS。どの Model の Shader でも同じ物を使う（VS で膨らませ、PS で線の色を塗る）
const std::string kOutlineVSName = "ModelOutlineVS";
const std::string kOutlinePSName = "ModelOutlinePS";

// ===== 深度だけのパスか（RTV を結ばない）=====
bool IsDepthOnlyPass(MeshPass pass) { return pass == MeshPass::DepthPrepass || pass == MeshPass::ShadowCaster; }

// ===== そのPSOのVSの名前 =====
const std::string& GetVertexShaderName(const ProgramEntry& program, MeshPass pass) { return (pass == MeshPass::Outline) ? kOutlineVSName : program.vsName; }

// ===== そのPSOのPSの名前　=====
const std::string& GetPixelShaderName(const ProgramEntry& program, MeshPass pass) {
	switch (pass) {
	case MeshPass::Color:
		return program.psName;
	case MeshPass::Outline:
		return kOutlinePSName;
	case MeshPass::DepthPrepass:
	case MeshPass::ShadowCaster:
		return kDepthOnlyPSName;
	}
	return program.psName;
}

// ===== そのパスの RasterizerType の設定 =====
D3D12_RASTERIZER_DESC MakePassRasterizerDesc(MeshPass pass, RasterizerType type) {
	switch (pass) {
	case MeshPass::ShadowCaster:
		return RenderStates::MakeShadowCasterRasterizerDesc(type); // 面の傾きに合わせて深度をずらす
	case MeshPass::Outline:
		return RenderStates::MakeOutlineRasterizerDesc(); // 表の面を描かない（物の設定に関係なく）
	case MeshPass::Color:
	case MeshPass::DepthPrepass:
		return RenderStates::MakeRasterizerDesc(type);
	}
	return RenderStates::MakeRasterizerDesc(type);
}
```
`GetRootSignatureInfo` の中。Model のときに足す所を直す。
```cpp
		// Modelは、深度だけのパス・輪郭線のパスのPSOも同じRootSignatureで作る
		// （輪郭線の VS は gMaterial（線の太さ）を読むので、PS だけだった gMaterial が VS からも見えるようになる）
		if (p.category == DrawCategory::Model) {
			RootSignatureManager::AddPixelStage(merged, ShaderPackageLoader::GetShaderReflection(kDepthOnlyPSName).resources);
			RootSignatureManager::AddVertexStage(merged, ShaderPackageLoader::GetShaderReflection(kOutlineVSName).resources);
			RootSignatureManager::AddPixelStage(merged, ShaderPackageLoader::GetShaderReflection(kOutlinePSName).resources);
		}
```
`MakePSO` の頭の3行を直す。
```cpp
	const bool isDepthOnly = IsDepthOnlyPass(key.pass); // 深度だけのパス
	HTT_ASSERT_MSG(key.pass == MeshPass::Color || p.category == DrawCategory::Model, "色を塗るパスの他（深度だけ・輪郭線）で描けるのはModelだけです。");
	const ShaderReflection& vs = ShaderPackageLoader::GetShaderReflection(GetVertexShaderName(p, key.pass));
```
同じ関数の `desc.RasterizerState` の行を直す。
```cpp
	desc.RasterizerState = MakePassRasterizerDesc(key.pass, key.rasterizerType);
```
- 前は「Color でなければ深度だけ」だったが、Outline は色を塗るので RTV を結ぶ。`IsDepthOnlyPass` で分ける。
- `SortKey` は `pass` を上の 4 ビットに入れているので、4つ目のパスもそのまま入る。

### パート D：描く（RenderQueue・Renderer）

**[RenderQueue.cpp](../../project/HTTEngine/Graphics/Renderer/RenderQueue.cpp)** の `IsDrawnInPass`。`ShadowCaster` の case の下に足す。
```cpp
	case MeshPass::Outline:
	    // 深度を書く物のうち、輪郭線の太さがある物だけ（Model・Primitive の Outline の Width）
		return req.depthMode == DepthMode::TestWrite && req.materialData.outlineWidth > 0.0f;
```
`MakeMeshPSOKey` を丸ごと入れ替える（パスが3つ以上になったので switch にする）。
```cpp
// ===== そのパスのPSOKey =====
PSOKey RenderQueue::MakeMeshPSOKey(const MeshRequest& req, MeshPass pass) {
	switch (pass) {
	case MeshPass::Color:
		return PSOManager::GetPSOKey(req.category, req.shadingType, req.blendMode, req.rasterizerType, req.depthMode, req.stencilMode);
	case MeshPass::Outline:
		// 線は不透明で、深度を書く。表の面を描かないのは PSOManager がパスで決める（物の RasterizerType は使わないので、どれでも同じ PSO にする）
		// デカールが線に塗られないように、受けない印（ステンシル）を書く
		return PSOManager::GetPSOKey(req.category, req.shadingType, BlendMode::Normal, RasterizerType::SolidBack, DepthMode::TestWrite, StencilMode::MarkNoDecal, pass);
	case MeshPass::DepthPrepass:
	case MeshPass::ShadowCaster:
		break;
	}
	// 深度だけのパスは色を出さないので、ブレンドは何でもよい。ステンシルは、色を塗るパスで書く
	return PSOManager::GetPSOKey(req.category, req.shadingType, BlendMode::Normal, req.rasterizerType, DepthMode::TestWrite, StencilMode::None, pass);
}
```
`FlushOpaqueMesh` の最後に足す。
```cpp
	FlushMeshList(instance_->opaqueMeshRequests_, windowTitle, cameraCB, shadowCB, MeshPass::Color, "Opaque");
	// 輪郭線：色を塗った後に、膨らませた裏の面を描く（物の色の深度と比べるので、物の外にはみ出た所だけが残る）
	FlushMeshList(instance_->opaqueMeshRequests_, windowTitle, cameraCB, 0, MeshPass::Outline, "Outline");
}
```
- `FlushMeshList` は Shader（RootSignature）が同じ間は結び直さないので、線を付けた物が何個あっても、Shader の種類の数だけ結ぶ。
- GPU のプロファイラには「Outline/〜」で出る。

**[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)** の `MaterialValues`。`rimLightMix` の下に足す。
```cpp
		float rimLightMix = 1.0f;                     // 平行光源に合わせる割合
		// --- 輪郭線（MaterialParams::outline から。Config が material を持たないときは線なし）---
		Vector3 outlineColor = {0.0f, 0.0f, 0.0f};    // 線の色（リニア）
		float outlineWidth = 0.0f;                    // 線の太さ（0 なら線なし）
		float outlineBaseColorMix = 0.0f;             // 線の色に物の色を掛ける割合
		bool outlineKeepScreenWidth = true;           // カメラからの距離を太さに掛けるか
	};
```
同じファイル。`ApplyToon` の宣言の下に足す。
```cpp
	// 輪郭線を MaterialValues に詰める（線の色は sRGB → リニア。読み込んだマテリアルには無いので、モデルでもいつも Inspector の値から）
	static void ApplyOutline(MaterialValues& values, const OutlineParams& outline);
```

**[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)**。`ToMaterialValues` の最後に1行足し、その下に `ApplyOutline` を足す。
```cpp
	ApplyToon(values, params.toon);
	ApplyOutline(values, params.outline);
	return values;
}

// ===== 輪郭線を詰める（線の色は sRGB → リニア）=====
void Renderer::ApplyOutline(MaterialValues& values, const OutlineParams& outline) {
	values.outlineColor = SrgbToLinear(outline.color);
	values.outlineWidth = (std::max)(outline.width, 0.0f);
	values.outlineBaseColorMix = std::clamp(outline.baseColorMix, 0.0f, 1.0f);
	values.outlineKeepScreenWidth = outline.keepScreenWidth;
}
```
`ResolveModelMaterial` の else の終わり。
```cpp
		// トゥーンの陰・輪郭線は読み込んだマテリアルに無いので、Override に関係なくいつも Inspector の値（切り抜きと同じ）
		ApplyToon(values, config.material.toon);
		ApplyOutline(values, config.material.outline);
	}
```
`MakeMaterial3dData` の最後に足す。
```cpp
	material.rimLightMix = values.rimLightMix;
	material.outlineColor = values.outlineColor;
	material.outlineWidth = values.outlineWidth;
	material.outlineBaseColorMix = values.outlineBaseColorMix;
	material.outlineKeepScreenWidth = values.outlineKeepScreenWidth ? 1u : 0u;
	return material;
```

### パート E：Inspector と保存

**[EngineComponents.cpp](../../project/HTTEngine/Components/EngineComponents.cpp)** の `DescribeModelRenderer`。`rimLightMix` の下に足す。
```cpp
	ui.Field("rimLightMix", value.material.toon.rimLightMix);
	// --- 輪郭線（前のシーンには無いキーなので、読むときは既定のまま＝線なし）---
	ui.Field("outlineWidth", value.material.outline.width); // Timeline の値のトラックからは、この名前で動かす
	ui.ColorField("outlineColor", value.material.outline.color);
	ui.Field("outlineBaseColorMix", value.material.outline.baseColorMix);
	ui.Field("outlineKeepScreenWidth", value.material.outline.keepScreenWidth);
```

**[ModelRendererEditor.cpp](../../project/HTTEngine/Editor/Inspector/ModelRendererEditor.cpp)** の `DrawComponent`。`Toon` の `TreeNode` が閉じた後、`// --- ディゾルブ` の上に足す。
```cpp
	// --- 輪郭線（どの Shading でも使える。読み込んだマテリアルに無いので、Override に関係なくいつも効く）---
	if (ImGui::TreeNode("Outline")) {
		OutlineParams& outline = render.material.outline;
		ui.Field("Width", outline.width, AtLeast(0.0f).Drag(0.0005f).Tip("線の太さ（0 なら線は無い）。Keep Screen Width のときは、カメラから 1m の所での太さ（m。0.003〜0.006 くらい）。外すとワールドの太さ（m）"));
		ui.ColorField("Color", outline.color, Tip("線の色"));
		ui.Field("Base Color Mix", outline.baseColorMix, Range(0.0f, 1.0f).Tip("線の色に物の色をどれだけ掛けるか。0：線の色そのまま 1：線の色 × 物の色（物の色の濃い線）"));
		ui.Field("Keep Screen Width", outline.keepScreenWidth, Tip("入れると、遠くても画面の上で同じ太さに見える（カメラからの距離を太さに掛ける）。外すとワールドの太さで、遠いほど細い"));
		ImGui::TreePop();
	}

```
- Width は小さい値（0.004 など）なので、`Drag(0.0005f)` でつまんだときの速さを遅くする。

**[PrimitiveRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)** の `DescribeMaterial`。`Rim Light Mix` の下、`// ===== デカール =====` の上に足す。
```cpp
	// ===== 輪郭線（どの Shading でも使える。Opaque のときだけ）=====
	OutlineParams& outline = material.params.outline;
	ui.Field(label("Outline Width", "outlineWidth").c_str(), outline.width, AtLeast(0.0f).Drag(0.0005f).Tip("輪郭線の太さ（0 なら線は無い）。Keep Screen Width のときは、カメラから 1m の所での太さ（m。0.003〜0.006 くらい）。外すとワールドの太さ（m）。Opaque のときだけ。箱は角で法線が分かれているので、角で線が切れる"));
	ui.ColorField(label("Outline Color", "outlineColor").c_str(), outline.color, Tip("輪郭線の色"));
	ui.Field(label("Outline Base Color Mix", "outlineBaseColorMix").c_str(), outline.baseColorMix, Range(0.0f, 1.0f).Tip("輪郭線の色に物の色をどれだけ掛けるか。0：線の色そのまま 1：線の色 × 物の色（物の色の濃い線）"));
	ui.Field(label("Outline Keep Screen Width", "outlineKeepScreenWidth").c_str(), outline.keepScreenWidth, Tip("入れると、遠くても画面の上で同じ太さに見える。外すとワールドの太さで、遠いほど細い"));
```

## 5. 確かめ方
1. Debug でビルドし、Sandbox で `ToonShadingTest` を開く（シーンはもう直してある）。
2. 見る所
   - 真ん中の赤い球（Sphere (Toon)）：暗い紫の輪郭線が出る（Width 0.004）。
   - 歩く人：体のまわりに線が出て、歩いても線が付いてくる（スキンのあるモデルも、曲げた後の頂点を膨らませる）。
   - 左手前の青い球（Rim Light Mix 1）：線の色 × 物の色で、濃い青の線になる（Base Color Mix 1）。
   - Width 0 の物（左の HalfLambert の球など）：線が出ない。
   - カメラを遠ざけても線の太さが変わらない（Keep Screen Width）。外すと、遠いほど細くなる。
   - Primitive の Shape を Box にして Width を入れると、角で線が切れる（弱い所の確認）。
   - 前のシーン（ShadowTest など）の見た目が変わっていない（Object3d.VS を分けたので、ビルボードの物も前と同じか）。
3. 終わったら Reference の 8章に「輪郭線」を足す（こちらでやる）。

## 6. この後（今回はやらない）
| 何 | メモ |
|---|---|
| 角のある形の線 | モデルに「なめらかにした法線」を別に持たせて、VS はそちらで膨らませる。Blender で頂点カラーに焼く・読み込みで作る、のどちらか |
| 線の太さを絵で変える | 頂点カラー・テクスチャで太さを変える（指先は細く、など。MToon の outlineWidthMultiplyTexture） |
| 線に光を当てる | 線の色にライトの色を掛ける（MToon の outlineLightingMixFactor） |
| 背景の線 | 深度の差を使う画面全体のエッジ検出（ポストエフェクト）。背景にも線が欲しくなったら |
| アンチエイリアス | 線はギザギザが目立つので、次は AA（グラフィックの導入順の次） |
