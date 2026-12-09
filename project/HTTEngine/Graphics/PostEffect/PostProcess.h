#pragma once
#include <memory>
#include <string>
#include <vector>

#include <d3d12.h>

#include "HTTEngine/Graphics/PostEffect/BloomPass.h"
#include "HTTEngine/Graphics/PostEffect/DepthOfFieldPass.h"
#include "HTTEngine/Graphics/PostEffect/FXAAPass.h"
#include "HTTEngine/Graphics/PostEffect/LensPass.h"
#include "HTTEngine/Graphics/PostEffect/PostOverride.h"
#include "HTTEngine/Graphics/RenderTarget/RenderTexture.h"

// 前方宣言
class Camera;
struct PostEffectRequest;

// ポストエフェクトをどこまで掛けるか（SceneRenderer::RenderToTexture に渡す）
enum class PostEffectMode {
	None,   // 掛けない（被写界深度・ブルーム・レンズ・色の調整を外す。露出・トーンマップだけは掛ける）
	All,    // 全部（Game ビュー・製品版）
	NoLens, // レンズ（歪み・色収差・周辺を暗く）だけ外す。Scene ビュー用（絵を歪ませると、ギズモやクリックで選ぶ位置が物とずれる）
};

// アンチエイリアスの方法（GlobalVariables の PostEffect → AntiAliasing → Mode）
enum class AntiAliasingMode {
	None, // 掛けない
	FXAA, // 1 枚の絵の明るさの差から縁を探し、隣と混ぜる（軽い。少しやわらかくなる）
};


/// <summary>
/// ポストエフェクトをまとめて順に掛ける（被写界深度 → ブルーム → 自分のポストエフェクト → アンチエイリアス → レンズ・露出・彩度・トーンマップ）。ブルーム・レンズ・色の調整・トーンマップ・アンチエイリアスの有無と数値は GlobalVariables で持つ
/// <para>被写界深度の値はシーンの Depth Of Field Component から（ApplyDepthOfField に渡す）</para>
/// <para>自分のポストエフェクトは、シーンの Post Effect Renderer Component が積んだ物（RenderQueue::GatherPostEffects）を Order の順に掛ける</para>
/// <para>アンチエイリアスは HDR の最後（レンズの前）に、ゲームの解像度のまま掛ける（レンズは画面の大きさへ引き伸ばすので、その後では隣のピクセルが合わない）</para>
/// <para>途中の絵は全部 HDR。画面（SDR）の 0〜1 に収めるのは、最後のレンズのパス（LensPass）</para>
/// </summary>
class PostProcess {
public:
	void Initialize(uint32_t width, uint32_t height);

	/// <summary>
	/// 被写界深度を掛ける（3D の途中。不透明な物と空を描いた後、半透明を描く前に呼ぶ）
	/// </summary>
	/// <param name="scene">不透明な物と空を描いた絵（深度を読める RenderTexture。PostDraw 済み）</param>
	/// <returns>ぼかした絵。描画先として張ったまま（深度は scene の物）なので、この後に半透明を描いて PostDraw する</returns>
	RenderTexture* ApplyDepthOfField(RenderTexture& scene, const Camera& camera, const DepthOfFieldSettings& settings);

	/// <summary>
	/// レンズの前までを掛ける（ブルーム → 自分のポストエフェクト → アンチエイリアス）。描画先を張り替えるので、この後に描画先を張る
	/// </summary>
	/// <param name="scene">3D を描いた絵（被写界深度を掛けたなら、ぼかした絵）</param>
	/// <param name="depthSource">3D の深度を持つ絵（被写界深度を掛けても、ぼかす前の絵。自分のポストエフェクトが深度を読む）</param>
	/// <param name="windowTitle">今描いているウィンドウ（そのウィンドウで掛ける物だけ掛ける）</param>
	/// <param name="cameraCB">このビューのカメラの定数（自分のポストエフェクトの Shader が gCamera を読むなら結ぶ。0 なら結ばない）</param>
	/// <param name="cameraOverrides">カメラごとの上書き</param>
	/// <param name="mode">None ならブルーム・アンチエイリアスを掛けない。All のときだけ自分のポストエフェクトを掛ける（Scene ビューには掛けない）</param>
	void Prepare(RenderTexture& scene, RenderTexture& depthSource, const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB, const PostOverrides& cameraOverrides,
	    PostEffectMode mode = PostEffectMode::All);
	// mode が All のときだけレンズ、None 以外のとき色の調整を掛ける。どれでも露出・トーンマップは掛けて通す（Prepare と同じ mode を渡す）
	void Composite(const ViewRect& rect, PostEffectMode mode = PostEffectMode::All);
	// 1フレームのビューを全部描いた後に1回だけ呼ぶ（ブルーム・レンズの上乗せを消す。ビューごとに消すと、後に描くビューに届かない）
	void EndFrame();
	BloomPass& GetBloomPass() { return bloom_; }
	LensPass& GetLensPass() { return lens_; }

private:
	// --- 調整項目 ---
	int kBloomEnabled = 1; // GlobalVariables は bool を持たないので 0/1 で扱う
	int kLensEnabled = 1;
	int kDitherEnabled = 1; // 画面へ書く前に粒を足して、明るさの帯を消すか（LensPass::dither へ渡す）
	AntiAliasingMode antiAliasing_ = AntiAliasingMode::FXAA; // アンチエイリアスの方法

	void RegisterGV();
	void ApplyGV();
	void ApplyCameraOverrides(const PostOverrides& camera); // ApplyGV が読んだ全体の設定へ、カメラの上書きを混ぜる
	// 自分のポストエフェクトを Order の順に掛ける（source_ を読み、work_ と customWork_ を交互に描く先にする。1つも無ければ何もしない）
	void ApplyCustomEffects(RenderTexture& depthSource, const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB);
	// アンチエイリアスを掛ける（source_ を読み、作業用の絵へ描いて source_ をそれにする。None なら何もしない）
	void ApplyAntiAliasing();
	// 作業用の絵のうち、current でない方（current が work_ なら customWork_、それ以外は work_）
	RenderTexture* OtherWork(const RenderTexture* current) const;

	bool isBloomActive_ = true;       // ブルームを掛けるか（全体の設定か、カメラの上書き）
	bool isLensActive_ = true;        // レンズを掛けるか（全体の設定か、カメラの上書き）
	RenderTexture* source_ = nullptr; // Prepare が決めた、レンズへの入力
	DepthOfFieldPass depthOfField_;
	BloomPass bloom_;
	LensPass lens_;
	FXAAPass fxaa_;
	std::unique_ptr<RenderTexture> depthOfFieldRT_; // 被写界深度の合成の置き場（HDR）
	std::unique_ptr<RenderTexture> work_;           // ブルーム合成の置き場（HDR）。自分のポストエフェクト・アンチエイリアスでも、customWork_ と交互に使う
	std::unique_ptr<RenderTexture> customWork_;     // 自分のポストエフェクト・アンチエイリアスの置き場（HDR）。work_ と交互に描く先にする
	std::vector<const PostEffectRequest*> customEffects_; // このビューで掛ける自分のポストエフェクト（毎回中身を入れ替えて使い回す）
};