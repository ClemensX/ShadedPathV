#pragma once

// forward declarations
class Util;
struct SoundDef;

// store vertex relashionships for the whole mesh
struct GlobalMeshletVertex {
    uint32_t globalIndex; // index into global vertex buffer
	//std::vector<uint32_t> neighbourVertices; // global indices of neighbouring vertices
	std::vector<uint32_t> neighbourTriangles; // neighbour triangles, using indices of intermediate triangle vector
	bool usedInTriangle = false; // true if this vertex is used in any triangle
    bool usedInMeshlet = false; // true if this vertex is used in any meshlet
	bool hasNeighbourTriangle(uint32_t index) const {
		return std::find(neighbourTriangles.begin(), neighbourTriangles.end(), index) != neighbourTriangles.end();
	}
};

// store triangle relashionships for the whole mesh
struct GlobalMeshletTriangle {
	uint32_t indices[3]; // indices into global vertex buffer
	std::vector<uint32_t> neighbours; // global indices of neighbouring triangles
	bool usedInMeshlet = false; // true if this triangle is used in any meshlet
	bool hasNeighbourTriangle(uint32_t index) const {
		return std::find(neighbours.begin(), neighbours.end(), index) != neighbours.end();
	}
	bool hasVertex(uint32_t index) const {
		return std::find(std::begin(indices), std::end(indices), index) != std::end(indices);
	}
    glm::vec3 centroid; // centroid of the triangle, calculated from vertex positions, only used by some algorithms
};

struct LocalMeshletTriangle {
	uint32_t indices[3]; // indices into local vertex index buffer
    GlobalMeshletTriangle* globalTriangle = nullptr; // pointer to the global triangle, used only by some algorithms
};

// forward declaration
// MeshletsForMesh is a collection of meshlets for a single mesh
class MeshletsForMesh;

// single meshlet, contains vertices and triangles
class Meshlet {
public:
	Meshlet(MeshletsForMesh* parentPtr, uint32_t maxPrimitiveSize, uint32_t maxVertexSize)
        : parent(parentPtr), maxPrimitiveSize(maxPrimitiveSize), maxVertexSize(maxVertexSize) {
    }

    MeshletsForMesh* parent; // pointer to parent mesh, used to access global data
    uint32_t maxPrimitiveSize; // maximum number of primitives (triangles) in this meshlet
	uint32_t maxVertexSize; // maximum number of vertices in this meshlet

	//std::vector<GlobalMeshletTriangle*> triangles; // global triangles, used to store triangle indices and neighbours
	std::vector<LocalMeshletTriangle> triangles; // local triangles, used to store triangle indices
	std::vector<uint32_t> verticesIndices; // local vertex indices, indices into global vertex buffer
	std::vector<GlobalMeshletVertex*> vertices; // global vertices, used to store vertex indices and neighbours

    // check if meshlet can hold one more triangle
	bool canInsertTriangle(const GlobalMeshletTriangle& triangle) const;

	// insert triangle into meshlet, fitting checks must be done before calling this
	void insertTriangle(GlobalMeshletTriangle& triangle);
	// debug info:
	bool debugColors = false; // if true, color all triangles of this meshlet with the same color

	bool isTrianglesConnected() const;
	bool isVerticesConnected() const;
	void reset() {
		triangles.clear();
		verticesIndices.clear();
		vertices.clear();
		debugColors = false;
	}
    glm::vec3 center; // used by some algorithms to calculate the center of the meshlet
    BoundingBox boundingBox; // AABB in local meshlet space
    uint64_t packedBoundingBox = 0; // packed AABB, 16 bits per axis, calculated from boundingBox
};
	
// input for meshlet calculations, basically the raw data from glTF:
struct MeshletIn {
	const std::vector<PBRShader::Vertex>& vertices;
	const std::vector<uint32_t>& indices;
	const uint32_t primitiveLimit; // usually 126
	const uint32_t vertexLimit; // usually 64
    BoundingBox boundingBox; // AABB of whole object in local object space
};

struct MeshletOut {
	std::vector<Meshlet>& meshlets;
	// output: needed on GPU side
	std::vector<PBRShader::PackedMeshletDesc>& outMeshletDesc;
	std::vector<uint8_t>& outLocalIndexPrimitivesBuffer;   // local indices for primitives (3 indices per triangle)
	std::vector<uint32_t>& outGlobalIndexBuffer; // vertex indices into vertex buffer
	//std::vector<MeshletOld::MeshletVertInfo> indexVertexMap; // 117008
	//std::vector<MeshletOld::MeshletVertInfo*> vertsVector; // 117008
	//std::vector<MeshletOld::MeshletTriangle*> triangles; // 231256
};

// store meshlets for a single mesh
class MeshletsForMesh {
public:
	// intermediate data for meshlet calculations:
    std::vector<GlobalMeshletTriangle> globalTriangles; // global triangles, used to store triangle indices and neighbours
    std::vector<GlobalMeshletVertex> globalVertices; // global vertices, used to store vertex indices and neighbours
    std::unordered_map<uint32_t, GlobalMeshletTriangle*> indexVertexMap; // map of global vertex indices to triangle  info

	// output data:
	std::vector<Meshlet> meshlets;
	// output: needed on GPU side
	//std::vector<PBRShader::PackedMeshletDesc> outMeshletDesc;
	//std::vector<uint8_t> outLocalIndexPrimitivesBuffer;   // local indices for primitives (3 indices per triangle)
	//std::vector<uint32_t> outGlobalIndexBuffer; // vertex indices into vertex buffer

	void calculateTrianglesAndNeighbours(MeshletIn& in);
    // log errors in adjacency relations (for whole mesh)
	void verifyGlobalAdjacencyLog(bool runO2BigTest = false) const;
    // check that all triangles have neighbours and vertices have neighbours (for whole mesh)
	bool verifyGlobalAdjacency(bool runO2BigTest = false, bool doLog = false) const;
	// for each meshlet, check that all triangles and vertices were added to meshlets
	bool verifyMeshletCoverage(bool doLog = false) const;
	// for each meshlet, check that all triangles and vertices are connected
	bool verifyMeshletAdjacency(bool doLog = false) const;
	// iterate through index buffer and place numTrianglesPerMeshlet triangles into meshlets
    // if numTrianglesPerMeshlet is 0, fill meshlet with all triangles until it is full
	void applyMeshletAlgorithmSimple(MeshletIn& in, MeshletOut& out, int numTrianglesPerMeshlet = 0);
    // start with a triangle and add neighbours until meshlet is full
	// if squeeze is set, we try to find triangles that only use vertices already in the meshlet and add them also
	// https://jcgt.org/published/0012/02/01/
	void applyMeshletAlgorithmGreedy(MeshletIn& in, MeshletOut& out, bool squeeze = false, bool useNearestNeighbour = false);
    // nearest Triangles are added until meshlet is full. Nearest is defined as distance to the current meshlet center.
	// if meshlet is full choose any neighbour vertex to start next meshlet.
	void applyMeshletAlgorithmGreedyDistance(MeshletIn& in, MeshletOut& out);
	void fillMeshletOutputBuffers(MeshletIn& in, MeshletOut& out);
	// calculate the meshlet border: triangles connected (sharing vertices), but not yet included with meshlet
	void calcMeshletBorder(std::vector<uint32_t>& borderTriangleIndices, Meshlet& m);
	// calculate the meshlet border: vertices included, but not finished
	void calcMeshletBorder(std::unordered_map<uint32_t, GlobalMeshletVertex*>& verticesMap, std::vector<uint32_t>& borderVerticesIndices, Meshlet& m);
	// sort neighbours by distance to current vertex
	void sortNeighboursByDistance(MeshletIn& in, GlobalMeshletVertex* vertex, std::vector<uint32_t>& neighbours);
	void generatePackedBoundingBoxData(MeshletIn& in, MeshletOut& out);
	void reset() {
		globalTriangles.clear();
		globalVertices.clear();
		indexVertexMap.clear();
		meshlets.clear();
		//outMeshletDesc.clear();
		//outLocalIndexPrimitivesBuffer.clear();
		//outGlobalIndexBuffer.clear();
    }
};

// Lexicographical comparison for glm::vec3
inline bool lessVec3(const glm::vec3& a, const glm::vec3& b) {
	if (a.x != b.x) return a.x < b.x;
	if (a.y != b.y) return a.y < b.y;
	return a.z < b.z;
}

// Sort vertices by the position (first x, then y, then z). afterwards all equal positions are grouped together
template<typename T>
void sortByPos(std::vector<T>& vertices) {
	std::sort(vertices.begin(), vertices.end(),
		[](const T& lhs, const T& rhs) {
			return lessVec3(lhs.pos, rhs.pos);
		}
	);
}

// all the data we need to save/load meshlet info
struct MeshletStorageData {
	uint32_t numMeshlets = 0;
	uint32_t numLocalIndices = 0;
	uint32_t numGlobalIndices = 0;
};

// Bitfield for controlling meshlet behaviour
enum class MeshletFlags : uint32_t {
	MESHLET_SORT = 1,
	MESHLET_ALG_SIMPLE = 2,
	MESHLET_ALG_GREEDY_VERT = 4,
	MESHLET_ALG_GREEDY_DISTANCE = 8,
	MESHLET_SIMPLIFY_MESH = 16, // remove duplicate vertices and triangles
};

