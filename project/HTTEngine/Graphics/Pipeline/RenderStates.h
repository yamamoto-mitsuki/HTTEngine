#pragma once
#include <array>
#include <string>
#include <compare>
#include <cstdint>
#include <algorithm>
#include <string_view>

#include <d3d12.h>

#include "HTTEngine/Core/EnumTips.h"
#include "HTTEngine/Core/FixedList.h"
#include "HTTEngine/Math/MathIncludes.h"
#include "HTTEngine/String/FixedString.h"


// ===== トゥーンの陰（ShadingType::Toon で使う。色はInspectorで選ぶsRGB。Rendererがリニアに直す）=====
// 光の当たり具合を「光の側」と「陰の側」の2段に分ける。陰の側は、物の色に shadeColor を掛けた色になる
struct ToonParams {
	Vector3 shadeColor = {0.7f, 0.65f, 0.85f}; // 陰の側で物の色に掛ける色（sRGB。白なら陰が無い。少し青紫に寄せると、黒く濁らないアニメらしい陰になる）
	float threshold = 0.5f;                    // 光と陰の境目（0〜1。光の当たり具合がこれより小さい所が陰。0.5 で光に真横の所。大きいほど陰が広い）
	float softness = 0.05f;                    // 境目のぼかしの幅（0 でくっきり。大きいほどなめらか）
	// --- リムライト（縁の明るい線。物の縁＝カメラから見て面が横を向いている所に、色を足す）---
	Vector3 rimColor = {1.0f, 1.0f, 1.0f};     // 縁に足す色（sRGB）
	float rimIntensity = 0.0f;                 // 縁の明るさ（色に掛ける。0 なら縁は無い。1 より大きいと HDR の明るさになり、ブルームで光る）
	float rimWidth = 0.3f;                     // 縁の幅（0〜1。大きいほど内側まで広がる）
	float rimSoftness = 0.05f;                 // 縁の内側の境目のぼかしの幅（0 でくっきり）
	float rimLightMix = 1.0f;                  // 平行光源にどれだけ合わせるか（0：どの向きの縁にも出る 1：光の当たる側の縁だけに出て、光の色が掛かる）
};

// ===== 輪郭線（背面法。色はInspectorで選ぶsRGB。Rendererがリニアに直す）=====
// 色を塗った後に、同じメッシュを法線の向きに width だけ膨らませ、裏の面だけを線の色で描く。表の面より外にはみ出た所が線に見える
// どの Shading でも使える（不透明な物だけ）
struct OutlineParams {
	float width = 0.0f;                         // 線の太さ（0 なら線は無い。keepScreenWidth のときはカメラから 1m の所での太さ（m）、外すとワールドの太さ（m））
	Vector3 color = {0.1f, 0.08f, 0.12f};       // 線の色（sRGB）
	float baseColorMix = 0.0f;                  // 線の色に物の色をどれだけ掛けるか（0：線の色そのまま 1：線の色 × 物の色＝物の色の濃い線）
	bool keepScreenWidth = true;                // true：カメラからの距離を掛け、遠くても画面の上で同じ太さにする false：ワールドの太さ（遠いほど細い）
};

// ===== モデルマテリアルの調整用パラメータ（色はInspectorで選ぶsRGB。Rendererがリニアに直す）=====
struct MaterialParams {
	Vector3 ambient = {0.2f, 0.2f, 0.2f};         // Ka: 環境光色
	Vector4 baseColor = {1.0f, 1.0f, 1.0f, 1.0f}; // 物の色。ModelRendererのOverrideのときだけ、読み込んだ色の代わりに使う（Primitive は Color の方を使う）
	Vector3 specular = {0.0f, 0.0f, 0.0f};        // Ks: 鏡面反射色
	Vector3 emissive = {0.0f, 0.0f, 0.0f};        // Ke: 自己発光色
	float emissiveIntensity = 1.0f;               // 自己発光の強さ（emissive に掛ける。1 より大きいと HDR の明るさになり、ブルームで光る）
	float shininess = 32.0f;                      // Ns: 鏡面反射指数
	float metallic = 0.0f;                        // 0=非金属 1=金属
	float roughness = 0.5f;                       // 0=鏡面 1=完全拡散
	float alphaCutoff = 0.0f;                     // これ以下のアルファのピクセルを捨てる
	ToonParams toon;                              // トゥーンの陰（Toon のときだけ使う。読み込んだマテリアルに無いので、Model Renderer では Override に関係なくいつも効く）
	OutlineParams outline;                        // 輪郭線（どの Shading でも使える。読み込んだマテリアルに無いので、Model Renderer では Override に関係なくいつも効く）
};

// ===== マテリアルの名前ごとの上書き（Model Renderer。読み込んだマテリアルのうち、名前が合う物だけ色と自己発光を差し替える）=====
// 色は Inspector で選ぶ sRGB。Renderer がリニアに直す。overrideMaterial（全部のメッシュに同じ値）より後に掛ける
struct MaterialSlotOverride {
	FixedString<64> name;                         // 上書きするマテリアルの名前（Inspector の Model Materials に出る名前＝Blender のマテリアル名）。同じ名前の物が2つあれば両方変わる
	bool overrideBaseColor = false;               // true：baseColor を、読み込んだ物の色の代わりに使う
	Vector4 baseColor = {1.0f, 1.0f, 1.0f, 1.0f}; // 物の色（sRGB。A は不透明度。Model Renderer の Color とテクスチャに掛ける）
	bool overrideEmissive = false;                // true：emissive・emissiveIntensity を、読み込んだ自己発光の代わりに使う
	Vector3 emissive = {0.0f, 0.0f, 0.0f};        // 自己発光の色（sRGB）
	float emissiveIntensity = 1.0f;               // 自己発光の強さ（emissive に掛ける。1 より大きいと HDR の明るさになり、ブルームで光る）
};

// 1つのモデルで上書きできるマテリアルの数
inline constexpr size_t kMaxMaterialSlotOverrides = 8;
using MaterialSlotOverrides = FixedList<MaterialSlotOverride, kMaxMaterialSlotOverrides>;

// ===== 名前で上書きを探す（無ければ nullptr）=====
// std::ranges::find_if：条件に合う最初の要素を探す（無ければ end を返す）。FixedList の begin・end は要素のポインタなので、見つけた物はそのままポインタになる
inline MaterialSlotOverride* FindMaterialSlotOverride(MaterialSlotOverrides& overrides, std::string_view name) {
	MaterialSlotOverride* found = std::ranges::find_if(overrides, [name](const MaterialSlotOverride& slot) { return slot.name == name; });
	return found != overrides.end() ? found : nullptr;
}
inline const MaterialSlotOverride* FindMaterialSlotOverride(const MaterialSlotOverrides& overrides, std::string_view name) {
	const MaterialSlotOverride* found = std::ranges::find_if(overrides, [name](const MaterialSlotOverride& slot) { return slot.name == name; });
	return found != overrides.end() ? found : nullptr;
}

// ===== ディゾルブ（モデル・形を、ノイズの画像で一部だけ消す。物ごとの値（Model Renderer と、Primitive Renderer などの PrimitiveMaterial が持つ）。色はInspectorで選ぶsRGB。Rendererがリニアに直す）=====
// UV の上で画像を読み、その値が「しきい値」より小さいピクセルを捨て、残った所の境目を光らせる。CPU 側の読み方は DissolveNoise.h（GPU と同じ読み方）
struct DissolveParams {
	float amount = 0.0f;                    // 消えた割合（0：全部見える 1：全部消える）
	float edgeWidth = 0.05f;                // 光る境目の幅（画像の値の幅。0 で光らない）
	Vector3 edgeColor = {1.0f, 0.6f, 0.2f}; // 境目の色（sRGB）
	float edgeIntensity = 4.0f;             // 境目の明るさ（色に掛ける。1 より大きいと HDR の明るさになり、ブルームで光る）
	int scale = 1;                          // 画像を UV の 0〜1 に何回並べるか（整数にして、UV の端で模様がつながるようにする）
	uint32_t noiseTextureHandle = 0;        // 模様の画像（灰色。暗い所から消える。TextureManager の番号）。0 なら kDefaultDissolveNoisePath
};

// ディゾルブの既定の画像（エンジンの Resources。明るさを平坦化してあるので、Amount がほぼ一定の速さで効く）
inline constexpr const char* kDefaultDissolveNoisePath = "HTTEngine/Resources/Textures/Noise/DissolveNoise.png";

// ===== 描画したい形 =====
enum class DrawCategory {
	Sprite,
	Model,
	Particle,
	Line,
	Text,
	VectorShape, // 画像を使わないUIの図形
	Polyline,    // UIの折れ線（メッシュで形を作り、縁はシェーダーでなめらかにする）
	Decal,       // 箱の中にある物（深度に描かれた不透明な物）に塗る。不透明な物の後に描く
	GizmoLine,   // ギズモの線。ポストエフェクトの後の絵（SDR）に描く。物の後ろかは、3D の絵の深度をシェーダーで読んで比べる
	PostEffect,  // 全画面のポストエフェクト（Post Effect Renderer）。ブルームの後・レンズの前に、HDR の絵を読んで HDR の絵へ三角形1枚で描く
};

// ===== サンプリング設定 =====
enum class SamplingType { 
	LinearWrap,
	LinearClamp,
	PointClamp,
	ShadowMap,
};

// ===== シェーディング設定 =====
enum class ShadingType {
	Unlit,       // Lightingなし
	Lambert,     // Lambert
	HalfLambert, // Half Lambert
	Phong,       // PhongReflection
	BlinnPhong,  // BlinnPhongReflection
	PBR,         // Cook-Torrance（GGX）物理ベース
	Toon,        // 光と陰の2段（アニメ調）
};
// 選択肢ごとの説明
constexpr auto EnumTips(ShadingType) {
	using enum ShadingType;
	return MakeEnumTips<ShadingType>({
	    {Unlit, "光を使わず、色そのまま"},
	    {Lambert, "陰だけ（光の向きで暗くなる）"},
	    {HalfLambert, "陰だけ（Lambert より、暗い側がやわらかい）"},
	    {Phong, "陰とハイライト（Specular・Shininess）"},
	    {BlinnPhong, "陰とハイライト（Phong より、ハイライトの広がりが自然）"},
	    {PBR, "物理ベース（Metallic・Roughness で、金属らしさ・ざらざら具合を決める）"},
	    {Toon, "アニメ調。光と陰の2段に分ける（Toon の Shade Color・Threshold・Softness）"},
	});
}

// ===== ブレンド設定 =====
enum class BlendMode {
	None,     // ブレンド無し
	Normal,   // 通常aブレンド（デフォルト）: Src * SrcA + Dest * (1 - SrcA)
	Add,      // 加算: Src * SrcA + Dest * 1
	Subtract, // 減算: Dest * 1 - Src * SrcA
	Multiply, // 乗算: Src * 0 + Dest * Src
	Screen,   // スクリーン: Src * (1 - Dest) + Dest * 1
};
// 選択肢ごとの説明
constexpr auto EnumTips(BlendMode) {
	using enum BlendMode;
	return MakeEnumTips<BlendMode>({
	    {None, "重ねない（そのまま上書きする。UI の図形は縁のなめらかさが無くなる）"},
	    {Normal, "普通（透明な所が透ける）"},
	    {Add, "足して光る（重なるほど明るい）"},
	    {Subtract, "引いて暗くする"},
	    {Multiply, "掛けて暗くする（影・色の付いたガラス）"},
	    {Screen, "明るくする（Add より白く飛びにくい）"},
	});
}

// ===== ラスタライザ設定 =====
enum RasterizerType {
	SolidBack,  // 通常描画: 背面カリング + 塗りつぶし
	SolidNone,  // 両面描画: カリングなし
	SolidFront, // シャドウマップ用
	Wireframe,  // デバック用: ワイヤー（塗りつぶさない）
};
// 選択肢ごとの説明
constexpr auto EnumTips(RasterizerType) {
	using enum RasterizerType;
	return MakeEnumTips<RasterizerType>({
	    {SolidBack, "普通（裏の面は描かない）"},
	    {SolidNone, "両面を描く"},
	    {SolidFront, "表の面を描かない（影の絵を作る用）"},
	    {Wireframe, "線だけ（形を確かめる用）"},
	});
}

// ===== 深度設定 =====
enum DepthMode {
	TestWrite,   // 深度テストあり・書き込み有: 不透明3D
	TestNoWrite, // 深度テストあり・書き込み無: 半透明3D
	Disable,     // 深度テストなし・書き込み無: 2D, UI, フルスクリーン
};
// 選択肢ごとの説明
constexpr auto EnumTips(DepthMode) {
	using enum DepthMode;
	return MakeEnumTips<DepthMode>({
	    {TestWrite, "奥行きを比べて、書く（不透明な 3D）"},
	    {TestNoWrite, "奥行きを比べるが、書かない（半透明な 3D）"},
	    {Disable, "奥行きを使わない（2D・UI・画面全体）"},
	});
}

// ===== ステンシルのビットの分け方 =====
inline constexpr uint8_t kStencilUIMaskBits = 0x7F;  // 下の7ビット：UI のマスク（外にあるマスクの数。入れ子は 8 段までなので足りる）
inline constexpr uint8_t kStencilNoDecalBit = 0x80;  // 一番上のビット：デカールを受けない物（Receive Decals を外した物）を描いた所

// ステンシルの使い方
// UI のマスク：値は「外にあるマスクの数」で、参照値と同じところだけ通す（kStencilUIMaskBits だけ使う）
enum class StencilMode {
	None,        // 使わない（マスクの外の UI・3D）
	Test,        // 値が参照値と同じ所だけ描く（マスクの中の UI）
	Increment,   // 値が参照値と同じ所を 1 増やす（マスクの形を書く。入れ子なら、外のマスクの中だけが増える）
	Decrement,   // 値が参照値と同じ所を 1 減らす（子を描き終わったマスクの形を消す）
	MarkNoDecal, // 描いた所に kStencilNoDecalBit を立てる（デカールを受けない不透明な物）
	DecalTest,   // kStencilNoDecalBit の無い所だけ描く（デカール）
};

// ===== 3Dのメッシュをどのパスで描くか（同じメッシュを、パスごとに違うPSOで何回か描く）=====
// 色を塗る前に深度だけのパスを2つ通す（影の深度・深度プリパス） 。どちらもRTVを結ばず、PSは切り抜きだけにする
// 色を塗った後に、輪郭線のパスを通す（輪郭線のある不透明な物だけ）
enum class MeshPass {
	Color,        // 色を塗る（物のShader・Blend・深度・ステンシルのまま）
	DepthPrepass, // 深度プリパス: カメラから見た深度だけを書く（色を塗る前に一番手前の深度をそろえておく）
	ShadowCaster, // 影の深度: ライトから見た深度だけを書く（面の傾きに合わせて深度をずらす）
	Outline,      // 輪郭線: 膨らませた裏の面を、線の色で描く（VS・PS は輪郭線の物。表の面を描かない）
};

// ===== ビルボード（設定 =====
enum class BillboardMode {
	None,  // 向かせない（Transformの回転どおり）
	Full,  // カメラの向きに完全に合わせる（アイコン、エフェクト、名札）
	AxisY, // Y軸まわりだけ回す（木、キャラの立ち絵。カメラが上から見ても傾かない）
};
// 選択肢ごとの説明
constexpr auto EnumTips(BillboardMode) {
	using enum BillboardMode;
	return MakeEnumTips<BillboardMode>({
	    {None, "向かせない（Transform の回転のまま）"},
	    {Full, "いつもカメラの正面を向く（アイコン・エフェクト・名札）"},
	    {AxisY, "縦に立てたまま、Y 軸のまわりだけ回す（木・キャラの立ち絵。カメラが上から見ても傾かない）"},
	});
}

// ===== 描く物の層（ビューごとに、描く・描かないを選ぶ）=====
enum class DrawLayer {
	Default,       // ふつうの物
	EditorGrid,    // エディタのグリッド
	EditorGizmo,   // エディタのギズモ
	GameViewGuide, // エディタの線のうち、Game ビューだけに描く物
};


// ===== 描く物をどのウィンドウ・どのビューに描くか =====
struct DrawTarget {
	std::wstring windowTitle = L"";       // 描画したいウィンドウ名（空なら、どのウィンドウにも描く）
	DrawLayer layer = DrawLayer::Default; // 層
	bool isSceneHidden = false;           // Hierarchy の目で隠した物（Scene ビューだけ描かない。Game ビューにはいつも描く）
};

// ===== 2D を重ねる順の1段 =====
struct UIDrawKeyPart {
	int order = 0;     // ComponentのOrder
	uint32_t kind = 0; // 同じOrder のときの順
	uint64_t id = 0;   // 同じOrder・種類ならEntity の番号の小さい方（先に作った物）が奥
	auto operator<=>(const UIDrawKeyPart&) const = default;
};

// ===== 2D の描く順。マスクの入れ子の数だけ段を持つ =====
struct UIDrawKey {
	static constexpr size_t kMaxDepth = 9;        // 段の数の上限（マスクの入れ子 8 段＋自分）
	std::array<UIDrawKeyPart, kMaxDepth> parts{}; // 段（使うのは先頭から depth 個）
	uint32_t depth = 1;                           // 使っている段の数
	int32_t phase = 0;                            // マスクの図形の段：-1 始まり / 0 ふつう / +1 終わり
	uint32_t step = 0;                            // 同じキーの中の順（マスクの始まりは 塗り → 形を書く、終わりは 形を消す → 縁取り）

	// Order だけの順（マスクを使わない物。シーンを切り替える幕など）
	static UIDrawKey FromOrder(int order) {
		UIDrawKey key;
		key.parts[0].order = order;
		return key;
	}
	// このキーの物が、other より先に描かれるか
	bool operator<(const UIDrawKey& other) const;
};

// ===== 2Dの図形・折れ線のどこを描くか（VectorShape.PS・Polyline.PS の drawPart と同じ番号）=====
enum class UIDrawPart : uint32_t {
	All,        // 塗りと線の全部（ふつう）
	Fill,       // 塗りだけ（マスクの図形を、子より奥に描く）
	Stroke,     // 線だけ（マスクの図形の縁取りを、子より手前に描く）
	MaskRegion, // 色は出さず、形の内側だけを残す（マスクの形をステンシルに書く・消す）
};

/// ===== 2Dの描き分け（DrawTargetに、重ねる順とマスクのステンシルを足した物）=====
struct Draw2dTarget : DrawTarget {
	UIDrawKey drawKey;                       // 重ねる順
	StencilMode stencil = StencilMode::None; // ステンシルの使い方
	uint32_t stencilRef = 0;                 // ステンシルの参照値（外にあるマスクの数）
};


/// <summary>
/// 描画の際に調整したい設定の登録クラス
/// </summary>
class RenderStates {
public:
	/// <summary>
	/// 引数に入れた BlendMode の設定を返す
	/// </summary>
	static D3D12_BLEND_DESC MakeBlendDesc(BlendMode mode);

	/// <summary>
	/// 引数に入れた RasterizerTypeの設定を返す
	/// </summary>
	static D3D12_RASTERIZER_DESC MakeRasterizerDesc(RasterizerType type);

	/// <summary>
	/// 影の深度を書くときのRasterizerTypeの設定（MakeRasterizerDescに、面の傾きに合わせて深度をずらす量を足した物）
	/// <para>斜めの面は、影の深度の絵の1ピクセルの中の深度が大きく変わる。比べるときに自分の影が縞になる（シャドウアクネ）ので傾くほど奥へずらす</para>
	/// </summary>
	static D3D12_RASTERIZER_DESC MakeShadowCasterRasterizerDesc(RasterizerType type);

	/// <summary>
	/// 輪郭線のパスの RasterizerType の設定（表の面を描かない。深度はずらさない）
	/// <para>膨らませたメッシュの裏の面だけを描くと、元の面より外にはみ出た所だけが残って線に見える</para>
	/// </summary>
	static D3D12_RASTERIZER_DESC MakeOutlineRasterizerDesc();

	/// <summary>
	/// 引数にいれた DepthMode・StencilMode の設定を返す
	/// </summary>
	static D3D12_DEPTH_STENCIL_DESC MakeDepthStencilDesc(DepthMode mode, StencilMode stencil = StencilMode::None);
};
