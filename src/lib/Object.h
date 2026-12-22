#pragma once

// forward declarations
class Util;
struct SoundDef;
struct MeshInfo;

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

// all meshes loaded from one gltf file. Textures are maintained here, meshes are contained
struct MeshCollection {
	std::string id;
	std::string filename;
	bool available = false; // true if this object is ready for use in shader code
	//std::vector<ktxTexture*> textureParseInfo;
	std::vector<::TextureInfo*> textureInfos;
	size_t index;
    LodPrimitiveMap primMap; // map of collection mesh indices per LOD / primitive
    void fillPrimitiveMap();
    void logLodMeshes() const;
    // get meshInfo by LOD and primitive index, nullptr if not found.
    // requires fillPrimitiveMap() to be called first.
    MeshInfo* getMeshInfo(int lod, int primitive);
private:
	// keep representation private so we can change it later
	std::vector<MeshInfo*> meshInfos_;

public:
	MeshFlagsCollection flags;

	// --- basic accessors ---
	using iterator = std::vector<MeshInfo*>::iterator;
	using const_iterator = std::vector<MeshInfo*>::const_iterator;

	iterator begin() noexcept { return meshInfos_.begin(); }
	iterator end() noexcept { return meshInfos_.end(); }
	const_iterator begin() const noexcept { return meshInfos_.begin(); }
	const_iterator end() const noexcept { return meshInfos_.end(); }
	const_iterator cbegin() const noexcept { return meshInfos_.cbegin(); }
	const_iterator cend() const noexcept { return meshInfos_.cend(); }

	size_t meshCount() const noexcept { return meshInfos_.size(); }

	// add/remove helper used by MeshStore::initMeshInfo
	void pushMeshInfo(MeshInfo* mi) { meshInfos_.push_back(mi); }
	void clearMeshInfos() { meshInfos_.clear(); }
	void overwriteMeshInfoAt(size_t i, MeshInfo* mi) {
		if (i < meshInfos_.size()) {
			meshInfos_[i] = mi;
		}
    }

	// safe indexed access (returns nullptr if out of range)
	MeshInfo* getMeshInfoAt(size_t i) noexcept {
		return (i < meshInfos_.size()) ? meshInfos_[i] : nullptr;
	}
	const MeshInfo* getMeshInfoAt(size_t i) const noexcept {
		return (i < meshInfos_.size()) ? meshInfos_[i] : nullptr;
	}

	// --- filtered helpers for major (non-additional) meshes ---
	// returns a vector copy; cheap for low counts, simple to use
	std::vector<MeshInfo*> getMajorMeshes() const;

	// templated visitor for all meshes
	template<typename Fn>
	void forEachMesh(Fn&& fn) {
		for (auto* m : meshInfos_) {
			if (m) fn(m);
		}
	}

	// templated visitor for primary (non-additional) meshes
	// defined out-of-line below, after MeshInfo is a complete type (m->isAdditionalPrimitive() is non-dependent,
	// so strict two-phase lookup (clang/gcc) requires the complete type at definition point, unlike MSVC)
	template<typename Fn>
	void forEachMajorMesh(Fn&& fn);

	// optional: C++20 lazy view (caller must #include <ranges> and use auto view = coll.majorMeshView(); for(auto *m : view) ...)
#ifdef __cpp_lib_ranges
	auto majorMeshView() const;
#endif
};

enum class Axis { X, Y, Z };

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

// Describe a single loaded mesh. mesh IDs are unique, several Objects may be instantiated backed by the same mesh
struct MeshInfo
{
    std::string id; // id in ShadedPath mesh store
    std::string name; // gltf mesh name
	int meshNum; // count all meshes 0..n
	bool available = false; // true if this object is ready for use in shader code
	MeshFlagsCollection flags;

	// gltf data: valid after object load, should be cleared after upload
	std::vector<PBRShader::Vertex> vertices;
	std::vector<uint32_t> indices;

    MeshletsForMesh meshletsForMesh; // meshlets for this mesh, for use in MeshShader

    std::vector<uint32_t> meshletVertexIndices; // indices into vertices, used for meshlets
	// output: needed on GPU side
	std::vector<PBRShader::PackedMeshletDesc> outMeshletDesc;
	std::vector<uint8_t> outLocalIndexPrimitivesBuffer;   // local indices for primitives (3 indices per triangle)
	std::vector<uint32_t> outGlobalIndexBuffer; // vertex indices into vertex buffer

	// named accessors for textures in above vector:
	::TextureInfo* baseColorTexture = nullptr;
	::TextureInfo* metallicRoughnessTexture = nullptr;
	::TextureInfo* normalTexture = nullptr;
	::TextureInfo* occlusionTexture = nullptr;
	::TextureInfo* emissiveTexture = nullptr;

	// gltf mesh index, only valid during gltf parsing. -1 if not yet set
	int gltfMeshIndex = -1;
    // gltf collection index: position in collection vector of this mesh's collection
	int gltfCollectionIndex = -1;
	// gltf primitive index within mesh. used when a gltf mesh contains multiple primitives
    int gltfPrimitiveIndex = 0;
	// next primitive index to use when creating additional primitives from same gltf mesh
	// is index into collection vector, NOT mesh or primitive index)
    int gltfNextPrimitiveIndex = -1;
	// base transform from gltf file (default to identity)
	glm::mat4 baseTransform = glm::mat4(1.0f);

	// link back to collection store
    size_t collectionStoreIndex = SIZE_MAX;
	PBRShader::ShaderMaterial material;
    // gltf loaded models are (currently) always PBR metallic roughness
	bool isMetallicRoughness() {
		return metallicRoughness;
	}
	// during gltf model load, this flag is enabled. do not call from somwehere else
	bool metallicRoughness = false;
	// copy gltf material info here, may also be overwritten in app code
	bool isDoubleSided = false;

	// get bounding box directly from mesh data, will only be called once
    // returns BB based on actual vertex positions, no transformations applied
	void getBoundingBox(BoundingBox& box);
	
	void logInfo() const {
		Log("Mesh ID: " << id << "\n");
		if (baseColorTexture) {
			Log("Base Color Texture ID: " << baseColorTexture->id << ", Index: " << baseColorTexture->index << "\n");
		}
		if (metallicRoughnessTexture) {
			Log("Metallic Roughness Texture ID: " << metallicRoughnessTexture->id << ", Index: " << metallicRoughnessTexture->index << "\n");
		}
		if (normalTexture) {
			Log("Normal Texture ID: " << normalTexture->id << ", Index: " << normalTexture->index << "\n");
		}
		if (occlusionTexture) {
			Log("Occlusion Texture ID: " << occlusionTexture->id << ", Index: " << occlusionTexture->index << "\n");
		}
		if (emissiveTexture) {
			Log("Emissive Texture ID: " << emissiveTexture->id << ", Index: " << emissiveTexture->index << "\n");
		}
		Log("Number of Vertices: " << vertices.size() << "\n");
		Log("Number of Indices: " << indices.size() << "\n");
	}
	void logInfoLine() const {
		Log("Mesh num: " << meshNum << " id " << id);
		if (baseColorTexture) {
			Log(" BC: " << baseColorTexture->id << ", ind: " << baseColorTexture->index);
		}
		if (metallicRoughnessTexture) {
			Log(" MR: " << metallicRoughnessTexture->id << ", ind: " << metallicRoughnessTexture->index);
		}
		if (normalTexture) {
			Log(" N: " << normalTexture->id << ", ind: " << normalTexture->index);
		}
		if (occlusionTexture) {
			Log(" Occlusion Texture ID: " << occlusionTexture->id << ", ind: " << occlusionTexture->index);
		}
		if (emissiveTexture) {
			Log(" Emissive Texture ID: " << emissiveTexture->id << ", ind: " << emissiveTexture->index);
		}
		Log(" v: " << vertices.size());
		Log(" i: " << indices.size() << "\n");
	}
	bool boundingBoxAlreadySet = false;
	BoundingBox boundingBox;
    uint64_t GPUMeshStorageBaseAddress = 0; // base address of global mesh storage buffer on GPU
	uint64_t meshletOffset = 0; // offset into global mesh storage buffer
	uint64_t localIndexOffset = 0; // offset into global mesh storage buffer
	uint64_t globalIndexOffset = 0; // offset into global mesh storage buffer
	uint64_t vertexOffset = 0; // offset into global mesh storage buffer
    bool meshletStorageFileFound = false; // true if meshlet storage file was found and loaded
	bool isAdditionalPrimitive() {
		if (gltfPrimitiveIndex > 0) {
			return true;
        }
		return false;
	};
    bool isLodMesh() {
        return flags.hasFlag(MeshFlags::MESH_TYPE_LOD);
    }
};
typedef MeshInfo* ObjectID;

template<typename Fn>
void MeshCollection::forEachMajorMesh(Fn&& fn) {
	for (auto* m : meshInfos_) {
		if (m && !m->isAdditionalPrimitive()) fn(m);
	}
}

// Bitfield for controlling meshlet behaviour
enum class MeshletFlags : uint32_t {
	MESHLET_SORT = 1,
	MESHLET_ALG_SIMPLE = 2,
	MESHLET_ALG_GREEDY_VERT = 4,
	MESHLET_ALG_GREEDY_DISTANCE = 8,
	MESHLET_SIMPLIFY_MESH = 16, // remove duplicate vertices and triangles
};

