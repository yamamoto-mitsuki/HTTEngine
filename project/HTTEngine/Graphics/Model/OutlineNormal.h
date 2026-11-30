#pragma once
#include <vector>
#include <cstdint>

#include "HTTEngine/Graphics/Pipeline/VertexFormat.h"

/// <summary>
/// 輪郭線（背面法）で頂点を押し出す向き（Vertex3dData::outlineNormal）を作る
/// <para>角がはっきりしたモデルは、角の所で頂点が面ごとに分かれている（同じ位置に、法線の違う頂点が2〜3個ある）。
/// 法線のまま押し出すと、分かれた頂点が別の向きへ動いて面のつなぎ目が割れる。
/// 同じ位置の頂点にみんな同じ向きを持たせ、つながったまま膨らむようにする</para>
/// <para>陰の計算は今までどおり normal を使う（角がはっきりした見た目は変わらない）</para>
/// </summary>
namespace OutlineNormal {

/// <summary>
/// 頂点ごとに、同じ位置に触れる三角形の面の向きを、その角の角度で重み付けして平均した向きを outlineNormal に入れる
/// <para>表と裏の面が同じ位置で重なっていて（筒の外と内の壁など）向きが打ち消し合う所は、その頂点の normal を使う</para>
/// </summary>
/// <param name="vertices">頂点（outlineNormal だけを書き換える）</param>
/// <param name="indices">三角形の頂点の番号（3つで1枚）</param>
void Build(std::vector<Vertex3dData>& vertices, const std::vector<uint32_t>& indices);

} // namespace OutlineNormal
