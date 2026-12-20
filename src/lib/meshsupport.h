// support structures for mesh handling
// has to be similar to GPU side sructures in pbr_mesh_common2.glsl
#pragma once

struct KHRTextureTransform {
	bool present = false;
	glm::vec2 offset{ 0.0f, 0.0f };
	glm::vec2 scale{ 1.0f, 1.0f };
	float rotation = 0.0f; // radians
	int texCoordOverride = -1; // -1 means use TextureInfo.texCoord
};

// mesh and object flags, some are only useful for gltf file loading, some for object instances
enum class MeshFlags : int {
	MESH_TYPE_INVALID = 0,
	MESH_TYPE_PBR = 1,
	MESH_TYPE_SKINNED = 2,
	MESH_TYPE_NO_TEXTURES = 3,
	MESH_TYPE_FLIP_WINDING_ORDER = 4, // flip clockwise <-> counter-clockwise winding order
	MESH_TYPE_LOD = 5, // mesh contains LOD levels
	MESHLET_DEBUG_COLORS = 6, // apply vertex color to all triangles of one meshlet
	MESHLET_GENERATE = 7, // re-generate meshlet data if meshlet data file not found
    RENDER_TYPE_MOVING = 8, // object may change position and rotation
	RENDER_DISABLE = 9,
    FORCE_RELOAD = 10, // force reload of mesh from file, even if already loaded (mainly used in testing, e.g. for reloading with changed flags)
	MESH_TYPE_COUNT = -1 // always last
};

class MeshFlagsCollection {
private:
	std::bitset<32> flags;

public:
	MeshFlagsCollection() : flags(0) {}
	MeshFlagsCollection(MeshFlags flag) : flags(0) {
		setFlag(flag);
	}

	void setFlag(MeshFlags flag) {
		flags.set(static_cast<size_t>(flag));
	}

	void clearFlag(MeshFlags flag) {
		flags.reset(static_cast<size_t>(flag));
	}

	bool hasFlag(MeshFlags flag) const {
		return flags.test(static_cast<size_t>(flag));
	}

	bool equals(const MeshFlagsCollection& other) const {
		return flags == other.flags;
	}
};

struct GPUCollectionIndex {
	uint32_t gpuCollectionInfoIndex; // index into CollectionInfos (== index of first major mesh of this collection)
	uint32_t mainMeshCount; // number of main meshes in this collection
};

struct GPUCollectionInfo {
	uint32_t collectionIndex; // 
	uint32_t meshNumberInCollection; // # mesh num inside collection
	uint32_t flags; // mesh flags, e.g. LOD
	uint32_t meshIndex; // index into gpuMeshInfos
	uint32_t next; // if > 0, index of next major mesh in collection, otherwise this is the last mesh of the collection
	uint32_t pad0;
};


// structure overview:
// We have GPUMeshInfo for each mesh - each primitive in agltf file has its own.
// Each primitive has its own element in buffers: 
//   for moving objects: ModelsMoving --> GPUModel, ModelParamsMoving --> GPUModelParam
//   for stationary objects: Models --> GPUModel
// ON CPU side we have MeshInfoMetadata for each mesh, and SceneObject for each object instance (moving or stationary).
// One SceneObject is used for the whole object and may contain mutliple mesh primitives
//   moving objects: SceneObject in movingSceneObjects
//   stationary objects: SceneObject in sceneObjects
// Primitives are linked 

// MeshInfoMetadata and GPUMeshInfo describe loaded meshes. Exactly one each for every mesh in the global mesh buffer.
// we no longer use offsets, all 64 bit addresses are absolute device addresses, TODO: rename ...offset to ...Address
struct GPUMeshInfo {
	uint64_t meshletOffset = 0; // offset into global mesh storage buffer
	uint64_t localIndexOffset = 0; // offset into global mesh storage buffer
	uint64_t globalIndexOffset = 0; // offset into global mesh storage buffer
	uint64_t vertexOffset = 0; // offset into global mesh storage buffer
	uint32_t meshletCount; // number of meshlets for this LOD
    MaterialIndex material; // during parsing: local material index, during GPU upload: global material index
	MeshInfoIndex index; // global mesh index
	MeshInfoIndex next = MeshInfoIndex::invalid(); // next primitive (0 == no next primitive)
	BoundingBox boundingBox;
	glm::mat4 baseTransform = glm::mat4(1.0f);
    LodIndex lodIndex = LodIndex::invalid(); // index into global LOD table, if this mesh is part of a LOD streak 
	uint32_t pad0;
	uint32_t pad1;
};

// LOD info: Every mesh needs to link back to it's LOD table
struct GPULodInfo {
	// table containing mesh index of all LOD from 0 to 9. Invaild LODs are ::invalid();
    MeshInfoIndex lodMeshInfoIndex[10] = {MeshInfoIndex::invalid()};
};

// models and scene objects:
// we have a 1-1 relation between SceneObject and GPUModel, meaning if their index is the same, they represent the same object.
// there are 2 sets: stationary models and moving models. Moving models are updated every frame, stationary models are not updated at all.

// GPUModel and SceneObject describe loaded objects. The GPU only sees GPUModel.
// we have 2 sets of models: stationary and moving. Moving models are updated every frame, stationary models are not updated at all.
// for moving models we also have a GPUModelParam structure located at  the same index as the GPUModel in the ModelsMoving buffer.
struct GPUModel {
    glm::mat4 model; // model to world transform, includes position, rotation and scale
    uint32_t flags; // MODEL_RENDER_FLAG_* , see pbrShader.h
	MeshInfoIndex meshNumber; // link to MeshInfo
	int material_lod_category = LOD_CATEGORY_UNUSED;
    MaterialIndex materialIndex; // index into global material array TODO: seems unused, remove this field
    ModelIndex next = ModelIndex::invalid(); // next primitive (== -1 on GPU side)
	float pad0;
	float pad1;
	float pad2;
	//BoundingBox boundingBox; // probably not needed
};

// for moving models we need to handle position, rotation and scale separately from C++ side, so we can update the model matrix on the GPU every frame.
struct GPUModelParam {
    glm::vec3 pos;
	float pad0;
    glm::vec3 rot;
	float pad1;
    glm::vec3 scale;
	float pad2;
};

// structure for CPU-side representation of objects, not transferred to GPU
struct SoundDef;

struct SceneObject {
	glm::vec3 pos;
	glm::vec3 rot;
	glm::vec3 scale;
    ModelIndex index; // index into global model array
    MeshFlagsCollection flags; // set these flags in app code, they will be translated into GPUModel.flags
	// 3d sound 
	bool stopped; // a running cue may temporarily stopped
	bool playing; // true == current cue is actually running
	SoundDef* soundDef = nullptr;
	int maxListeningDistance; // disable sound if farther away than this
    bool enabled() const {
        return !flags.hasFlag(MeshFlags::RENDER_DISABLE);
    }
};

struct GPUMaterial {
	glm::vec4 baseColorFactor;
	glm::vec4 emissiveFactor;
    glm::vec4 diffuseFactorX; // currently unused
    glm::vec4 specularFactorX; // currently unused

	float workflow;

	// indices into global texture array, -1 if not used
	int baseColorTextureSet;
	int physicalDescriptorTextureSet;
	int normalTextureSet;
	int occlusionTextureSet;
	int emissiveTextureSet;
	int brdflutXXX;
	int irradianceXXX;
	int envcubeXXX;

	float metallicFactor;
	float roughnessFactor;
	float alphaMask;
	float alphaMaskCutoff;
	float emissiveStrength;

	uint32_t lod_category = LOD_CATEGORY_UNUSED; // preset lod category to unused, so we can detect that it has not been set by application
	uint32_t pad0;

	// texture coordinate sets, 0 or 1
	uint32_t coord_set_baseColor = 0;
	uint32_t coord_set_metallicRoughness = 0;
	uint32_t coord_set_specularGlossiness = 0;
	uint32_t coord_set_normal = 0;
	uint32_t coord_set_occlusion = 0;
	uint32_t coord_set_emissive = 0;
	bool isDoubleSided;
	uint32_t pad1; // 4 bytes of padding to align the next member to 16 bytes. Do not use array on glsl side!!!
	GPULodInfo lodInfo;
	uint32_t pad2;
    uint32_t pad3;
};

// additional fields we need on C++ side for gltf parsing
struct MaterialMetadata {
    // after this are fields only necessary for CPU-side representation of materials, not transferred to GPU
	std::optional<KHRTextureTransform> perSet[2];
	// named accessors for textures in above vector:
	::TextureInfo* baseColorTexture = nullptr;
	::TextureInfo* metallicRoughnessTexture = nullptr;
	::TextureInfo* normalTexture = nullptr;
	::TextureInfo* occlusionTexture = nullptr;
	::TextureInfo* emissiveTexture = nullptr;
	VkSampler samplerBaseColor = nullptr;
	VkSampler samplerMetallicRoughness = nullptr;
	VkSampler samplerNormal = nullptr;
	VkSampler samplerOcclusion = nullptr;
	VkSampler samplerEmissive = nullptr;
};

// we prepare for MAX_DYNAMIC_LIGHTS entries for lights, but current implementation only supports one light source, so we only use the first entry

// make sure structure matches UBOParams in pbr_mesh_common.glsl
// holds light parameters and other global scene parameters for the PBR shader, to be uploaded to GPU.
// these values usually remain constant for the whole frame
struct GPUFrameParam {
	glm::vec4 lightDir;
	glm::vec4 lightColor;
	float exposure = 4.5f;
	float gamma = 2.2f;
	float prefilteredCubeMipLevels;
	float scaleIBLAmbient = 1.0f;
	float debugViewInputs = 0;
	float debugViewEquation = 0;
	float intensity = 1.0f;
	int type = 0; // 0=directional, 1=point, 2=spot
	int brdflut;
	int irradiance;
	int envcube;
};


// all info we need for lod handling, each MeshInfoMetadata links to this
struct LodMeshInfoMetadata {
	std::string basename;
	MeshInfoIndex meshIndex[10] = {MeshInfoIndex::invalid(), MeshInfoIndex::invalid(), MeshInfoIndex::invalid(), MeshInfoIndex::invalid(), MeshInfoIndex::invalid(), MeshInfoIndex::invalid(), MeshInfoIndex::invalid(), MeshInfoIndex::invalid(), MeshInfoIndex::invalid(), MeshInfoIndex::invalid()};
};

struct MeshFileEntry {
	std::string name;
    MeshInfoIndex meshIndex;
    bool isMainMesh = true;
    int fileIndex = -1; // index into meshFiles vector
};

struct MeshFile {
    std::string id;
    std::string filename;
    MeshFlagsCollection flags;
	// only main meshes. If there are mutliple primitives they should be auto handled, only add the main mesh to a scene
	std::vector<MeshFileEntry> mainMeshes;
	// all meshes separateyly, including all primitives belonging together
	std::vector<MeshFileEntry> allMeshes;
	MeshFileEntry& byName(const std::string& name) {
		for (auto& entry : allMeshes) {
			if (entry.name == name) {
				return entry;
			}
		}
		Error("MeshFile::getMeshEntryByName: Mesh name not found: " + name);
		auto& entry = allMeshes[0];
		return entry; // keep compiler happy
	}
	MeshFileEntry& byMeshInfoIndex(MeshInfoIndex index) {
		for (auto& entry : allMeshes) {
			if (entry.meshIndex == index) {
				return entry;
			}
		}
		Error("MeshFile::getMeshEntryByMeshInfoIndex: MeshInfoIndex not found: " + std::to_string(index.asSize()));
		auto& entry = allMeshes[0];
		return entry; // keep compiler happy
	}
	// lod info for this file:
    std::vector<std::vector<LodMeshInfoMetadata>> lodInfos; // vector of main meshes that contain a vector of LODs for each primitive: 1st vector is via index og main mesh in file, then 2nd vector is via index of primitive
    LodMeshInfoMetadata* getLodInfo(int mainMeshIndex, int primLevel) {
        if (mainMeshIndex < 0 || mainMeshIndex >= lodInfos.size()) {
            Error("MeshFile::getLodInfo: mainMeshIndex out of range: " + std::to_string(mainMeshIndex));
        }
        auto& lodVector = lodInfos[mainMeshIndex];
        if (primLevel < 0 || primLevel >= lodVector.size()) {
            Error("MeshFile::getLodInfo: primLevel out of range: " + std::to_string(primLevel));
        }
        return &lodVector[primLevel];
    }
	LodMeshInfoMetadata* getCreateLodInfo(int mainMeshIndex, int primLevel) {
		while (mainMeshIndex >= lodInfos.size()) {
			lodInfos.push_back({});
		}
		auto& lodVector = lodInfos[mainMeshIndex];
		while (primLevel >= lodVector.size()) {
			lodVector.push_back({});
			Log("Lod info created for " << mainMeshIndex << " " << primLevel << std::endl);
		}
		return &lodVector[primLevel];
	}
    LodMeshInfoMetadata* getLodInfoByMeshIndex(MeshInfoIndex meshIndex) {
        for (int mainMeshIndex = 0; mainMeshIndex < lodInfos.size(); mainMeshIndex++) {
            auto& lodVector = lodInfos[mainMeshIndex];
            for (int primLevel = 0; primLevel < lodVector.size(); primLevel++) {
                auto& lodInfo = lodVector[primLevel];
                for (int i = 0; i < 10; i++) {
                    if (lodInfo.meshIndex[i] == meshIndex) {
                        return &lodInfo;
                    }
                }
            }
        }
        Error("MeshFile::getLodInfoByMeshIndex: MeshInfoIndex not found: " + std::to_string(meshIndex.asSize()));
        return nullptr;
    }
	bool isLod() {
        return lodInfos.size() > 0;
	}
	//LodMeshInfoMetadata lod;
	//std::vector<LodMeshInfoMetadata> lodInfos;
};