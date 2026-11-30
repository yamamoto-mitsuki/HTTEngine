#include "HTTEngine/Graphics/Model/OutlineNormal.h"

#include <array>
#include <cmath>
#include <algorithm>
#include <functional>
#include <unordered_map>

namespace {
// ===== 位置の鍵 =====
// 位置を細かい格子のマス目の番号にした物。同じ位置の頂点は同じ鍵になる
struct PositionKey {
	int64_t x = 0;
	int64_t y = 0;
	int64_t z = 0;
	bool operator==(const PositionKey&) const = default;
};

// ===== 位置の鍵の hash =====
// unordered_map の鍵に使うため。3つの番号の hash を順に混ぜる（boost::hash_combine と同じ混ぜ方）
struct PositionKeyHash {
	size_t operator()(const PositionKey& key) const noexcept {
		size_t seed = 0;
		for (const int64_t value : {key.x, key.y, key.z}) {
			seed ^= std::hash<int64_t>{}(value) + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2);
		}
		return seed;
	}
};

// ===== 位置ごとに足した面の向き =====
struct DirectionSum {
	Vector3 direction{}; // 面の向き × 角の角度 の合計
	float weight = 0.0f; // 角の角度の合計
};

constexpr float kCellRatio = 1.0e-5f;   // 格子の細かさ（モデルの一番長い辺に対する割合）。書き出しの丸めの差くらいは同じ位置とみなす
constexpr float kMinCellSize = 1.0e-7f; // 格子の細かさの下限（点が1つしか無いなど、大きさが 0 のとき）
constexpr float kCancelRatio = 1.0e-3f; // 足した向きの長さが「角度の合計 × これ」より短ければ、表と裏が打ち消し合ったとみなす

// ===== 頂点の位置（w を外す）=====
Vector3 PositionOf(const Vertex3dData& vertex) { return {vertex.position.x, vertex.position.y, vertex.position.z}; }

// ===== 格子の細かさ（モデルの一番長い辺 × kCellRatio）=====
float CellSizeOf(const std::vector<Vertex3dData>& vertices) {
	Vector3 min = PositionOf(vertices.front());
	Vector3 max = min;
	for (const Vertex3dData& vertex : vertices) {
		const Vector3 position = PositionOf(vertex);
		// (std::min) と括弧で囲むのは、Windows.h の min・max マクロに置き換えられないようにするため
		min = {(std::min)(min.x, position.x), (std::min)(min.y, position.y), (std::min)(min.z, position.z)};
		max = {(std::max)(max.x, position.x), (std::max)(max.y, position.y), (std::max)(max.z, position.z)};
	}
	const float extent = (std::max)({max.x - min.x, max.y - min.y, max.z - min.z});
	return (std::max)(extent * kCellRatio, kMinCellSize);
}

// ===== 位置 → 鍵 =====
PositionKey KeyOf(const Vector3& position, float cellSize) {
	return {std::llround(position.x / cellSize), std::llround(position.y / cellSize), std::llround(position.z / cellSize)};
}

// ===== 三角形の1つの角の角度（ラジアン）=====
// 細い三角形がたくさん集まった側に向きが引っぱられないよう、面の向きはこの角度で重み付けして足す
float CornerAngle(const Vector3& corner, const Vector3& a, const Vector3& b) {
	const Vector3 toA = a - corner;
	const Vector3 toB = b - corner;
	const float lengths = Length(toA) * Length(toB);
	if (lengths <= 0.0f) {
		return 0.0f;
	}
	return std::acos(std::clamp(Dot(toA, toB) / lengths, -1.0f, 1.0f));
}
} // namespace


//=============================================================================
// 輪郭線の向きを作る
//=============================================================================
void OutlineNormal::Build(std::vector<Vertex3dData>& vertices, const std::vector<uint32_t>& indices) {
	// 早期リターン（頂点が無い）
	if (vertices.empty()) {
		return;
	}
	// --- 頂点ごとの位置の鍵 ---
	const float cellSize = CellSizeOf(vertices);
	std::vector<PositionKey> keys;
	keys.reserve(vertices.size());
	for (const Vertex3dData& vertex : vertices) {
		keys.push_back(KeyOf(PositionOf(vertex), cellSize));
	}

	// --- 位置ごとに、触れる三角形の面の向き × 角の角度 を足す ---
	std::unordered_map<PositionKey, DirectionSum, PositionKeyHash> sums;
	for (size_t first = 0; first + 2 < indices.size(); first += 3) {
		const std::array<uint32_t, 3> triangle = {indices[first], indices[first + 1], indices[first + 2]};
		const std::array<Vector3, 3> positions = {PositionOf(vertices[triangle[0]]), PositionOf(vertices[triangle[1]]), PositionOf(vertices[triangle[2]])};
		Vector3 faceNormal = Cross(positions[1] - positions[0], positions[2] - positions[0]);
		if (LengthSq(faceNormal) <= 0.0f) {
			continue; // 潰れた三角形（面積 0）は向きが無い
		}
		faceNormal = Normalize(faceNormal);
		// 巻き順（右手系・左手系）に頼らず、頂点の法線がある側を面の表にする
		const Vector3 vertexNormals = vertices[triangle[0]].normal + vertices[triangle[1]].normal + vertices[triangle[2]].normal;
		if (Dot(faceNormal, vertexNormals) < 0.0f) {
			faceNormal = -faceNormal;
		}
		for (size_t corner = 0; corner < 3; ++corner) {
			const float angle = CornerAngle(positions[corner], positions[(corner + 1) % 3], positions[(corner + 2) % 3]);
			DirectionSum& sum = sums[keys[triangle[corner]]];
			sum.direction += faceNormal * angle;
			sum.weight += angle;
		}
	}

	// --- 頂点に入れる ---
	for (size_t index = 0; index < vertices.size(); ++index) {
		Vertex3dData& vertex = vertices[index];
		const auto found = sums.find(keys[index]);
		// 三角形に使われていない頂点・表と裏が打ち消し合った所は、その頂点の法線のまま
		if (found == sums.end() || Length(found->second.direction) <= found->second.weight * kCancelRatio) {
			vertex.outlineNormal = vertex.normal;
			continue;
		}
		vertex.outlineNormal = Normalize(found->second.direction);
	}
}
