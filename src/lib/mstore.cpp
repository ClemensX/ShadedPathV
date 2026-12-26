#include "mainheader.h"

using namespace std;
using namespace glm;
using namespace tinygltf;

void MStore::init() {
	gltf.init(engine);

	// initialize structures on GPU global mesh storage:

	// set array sizes, these are guarded and user needs to adjust them if too small at runtime
	size_t maxMeshes = engine->getMaxMeshes() * 10; // max meshes is a user setting, roughly we need 10 meshes as each 'user mesh' has 10 LOD
    size_t maxLods = engine->getMaxMeshes(); // almost all meshes have LODs, so we need to reserve space for them
    size_t maxModels = engine->getMaxObjects();
    size_t maxMovingModels = engine->getMaxMovingObjects();
	size_t maxMaterials = engine->getMaxCollections();

	engine->globalRendering.gpuMemory.defineBuffer(BufferType::MeshInfos, sizeof(GPUMeshInfo), maxMeshes);
	engine->globalRendering.gpuMemory.defineBuffer(BufferType::Models, sizeof(GPUModel), maxModels);
	engine->globalRendering.gpuMemory.defineBuffer(BufferType::ModelsMoving, sizeof(GPUModel), maxMovingModels);
	engine->globalRendering.gpuMemory.defineBuffer(BufferType::ModelsParam, sizeof(GPUModelParam), maxMovingModels);
	engine->globalRendering.gpuMemory.defineBuffer(BufferType::Materials, sizeof(GPUMaterial), maxMaterials);
	engine->globalRendering.gpuMemory.defineBuffer(BufferType::FrameParams, sizeof(GPUFrameParam), MAX_DYNAMIC_LIGHTS);
	engine->globalRendering.gpuMemory.defineBuffer(BufferType::Lods, sizeof(GPULodInfo), maxLods);
	engine->globalRendering.gpuMemory.allocateBuffers();

    // we need a 1 to 1 mapping of GPUMeshInfo to MeshInfoMetadata for CPU side operations, so we preallocate the vector to maxMeshes
    meshMetadata.resize(maxMeshes);
    lodMeshMetadata.resize(maxMeshes);
    sceneObjects.reserve(maxModels);
    movingSceneObjects.reserve(maxMovingModels);
    meshFiles.clear();
    lodMeshMetadata.clear();
    meshFileIDs.clear();
}

MeshFile* MStore::checkMeshFile(std::string filename, std::string id)
{
	// search id

	auto it = meshFileIDs.find(id);
	if (it != meshFileIDs.end()) {
		int index = it->second;
		if (index >= 0 && index < meshFiles.size()) {
			return &meshFiles[index];
		}
	}
	// id not found - search filename
    for (MeshFile& mf : meshFiles) {
        if (mf.filename == filename) {
            return &mf;
        }
    }
	return nullptr;
}

MeshFile* MStore::loadMesh(std::string filename, MeshFlagsCollection flags)
{
    MeshFile* existingMeshFile = checkMeshFile(filename, "");
    if (existingMeshFile != nullptr) {
        return existingMeshFile;
    }
    std::string id = "meshfile_" + std::to_string(meshFiles.size());
    return loadMesh(filename, id, flags);
}

MeshFile* MStore::loadMesh(std::string filename, std::string id, MeshFlagsCollection flags)
{
	MeshFile* existingMeshFile = checkMeshFile(filename, id);
	if (existingMeshFile != nullptr && !flags.hasFlag(MeshFlags::FORCE_RELOAD)) {
		if (existingMeshFile->filename == filename) {
			Log("WARNING: Mesh file " + filename + " with id " + id + " already loaded. Using old instance\n");
		}
		if (existingMeshFile->id != id) {
			Log("WARNING: Mesh file " + filename + " with id " + existingMeshFile->id + " already loaded. Using old instance. New ID: " + id + " is unavailable\n");
		}
		if (!existingMeshFile->flags.equals(flags)) {
			//if (existingMeshFile->flags.hasFlag(MeshFlags::MESHLET_GENERATE) && !flags.hasFlag(MeshFlags::MESHLET_GENERATE)) {
				// if the existing mesh file has meshlet generation enabled, we cannot load it again without meshlet generation
            Error("MStore::loadMesh: Mesh file " + filename + " with id " + id + " already loaded with different flags.");
        }
		return existingMeshFile;
	}
	vector<byte> file_buffer;
	auto path = loadFile(filename, file_buffer);
    
	auto meshNumStart = engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos);
	string fileOrPath = (path) ? path.value() : filename;
	gltf.load((const unsigned char*)file_buffer.data(), (int)file_buffer.size(), fileOrPath);
	auto meshNumCount = engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos) - meshNumStart;
    Log("MStore::loadMesh: Loaded " << meshNumCount << " Meshes from file: " << filename << "\n");
 
    MeshFile meshFile{};
    meshFile.id = id;
    meshFile.flags = flags;
	meshFile.filename = filename;

	for (int i = 0; i < meshNumCount; ++i) {
        MeshInfoIndex miIndex = static_cast<MeshInfoIndex>(meshNumStart + i);
		auto meshInfo = getGPUMeshInfoInternal(miIndex);
        auto metadata = getMeshMetadata(miIndex);
		meshInfo->index = miIndex;
		MeshFileEntry entry{};
        entry.name = metadata->name;
        entry.meshIndex = miIndex;
        entry.fileIndex = i;
        meshFile.allMeshes.push_back(entry);
		metadata->meshFileIndex = meshFiles.size();
    }
    meshFiles.push_back(meshFile);
    addMeshFileID(id, meshFiles.size() - 1);

#if defined(DEBUG)
	for (auto& m : meshFile.allMeshes) {
		if (!checkBoundingBoxPlausibility(m.meshIndex)) {
			Error("Bounding box plausibility check failed for mesh " + m.name);
		}
	}
#endif
	aquireMeshletData(&meshFile, flags.hasFlag(MeshFlags::MESHLET_GENERATE));

	// work on flags:
    for (MeshFileEntry & entry : meshFile.allMeshes) {
        GPUMeshInfo* meshInfo = const_cast<GPUMeshInfo*>(getGPUMeshInfo(entry.meshIndex));
        handleFlags(*meshInfo, flags);
		// debug test
		//meshInfo->meshletOffset = 0x42;
		//meshInfo->localIndexOffset = 0x43;
		//meshInfo->globalIndexOffset = 0x44;
		//meshInfo->vertexOffset = 0x45;
		//meshInfo->meshletCount = 1;
		//meshInfo->material = 2;
		//meshInfo->index = 3;
		//meshInfo->next = 4;
	}
	MeshFile* mfile = &meshFiles.back();
    // fill in the mainMeshes vector with only the main meshes (not additional primitives)
    for (int i = 0; i < mfile->allMeshes.size(); ++i) {
        GPUMeshInfo* meshInfo = const_cast<GPUMeshInfo*>(getGPUMeshInfo(mfile->allMeshes[i].meshIndex));
        if (meshInfo->next.isValid()) {
			// everything reached by 'next' cannot be a main mesh
			mfile->byMeshInfoIndex(meshInfo->next).isMainMesh = false;
        }
    }
    // now go through meshes and add all to mainMeshes that are not additional primitives
	for (int i = 0; i < mfile->allMeshes.size(); ++i) {
		GPUMeshInfo* meshInfo = const_cast<GPUMeshInfo*>(getGPUMeshInfo(mfile->allMeshes[i].meshIndex));
		if (mfile->allMeshes[i].isMainMesh) {
			mfile->mainMeshes.push_back(mfile->allMeshes[i]);
		}
	}
	if (flags.hasFlag(MeshFlags::MESH_TYPE_LOD)) {
		collectLodInfos(mfile);
        assert(mfile->lodInfos.size() > 0);
	}
	return mfile;
}

bool namesSimilar(const std::string& name1, const std::string& name2)
{
    // simple heuristic: check if names are equal ignoring case and trailing numbers
	auto stripTrailingNumbers = [](const std::string& name) {
		size_t end = name.size();
		while (end > 0 && isdigit(name[end - 1])) {
			--end;
		}
		return name.substr(0, end);
		};
	auto stripTrailingDots = [](const std::string& name) {
		size_t end = name.size();
		while (end > 0 && name[end - 1] == '.') {
			--end;
		}
		return name.substr(0, end);
		};
	// we consider names similar if one is prefix of another:
    if (name1.starts_with(name2) || name2.starts_with(name1)) {
        return true;
    }
    // no prefixes - try to match by removing number suffixes and dots:
	std::string base1 = stripTrailingNumbers(name1);
	std::string base2 = stripTrailingNumbers(name2);
	base1 = stripTrailingDots(base1);
	base2 = stripTrailingDots(base2);
	std::transform(base1.begin(), base1.end(), base1.begin(), ::tolower);
    std::transform(base2.begin(), base2.end(), base2.begin(), ::tolower);
    return base1 == base2;
}

void MStore::collectLodInfos(MeshFile* mfile)
{
	// 2 meshes is the absolute minimium to be considered LOD meshes
	if (mfile->mainMeshes.size() < 2) {
        Error("MStore::collectLodInfos: Mesh file " + mfile->filename + " has less than 2 main meshes, cannot create LOD info");
		return;
	}
    struct NameIndexPair {
        std::string name;
        int index;
    };
	// unique names mean separate meshes in one gltf file, try to organize all file meshes by their unique name:
	vector<NameIndexPair> uniqueNames;
	for (int i = 0; i < mfile->mainMeshes.size(); ++i) {
		auto& entry = mfile->mainMeshes[i];
		MeshInfoMetadata* metadata = getMeshMetadata(entry.meshIndex);
		GPUMeshInfo* meshInfo = getGPUMeshInfo(entry.meshIndex);
		// find similar name in uniqueNames:
		bool found = false;
		for (auto& pair : uniqueNames) {
			if (namesSimilar(pair.name, metadata->name)) {
				found = true;
				break;
			}
		}
		if (!found) {
			uniqueNames.push_back({ metadata->name, static_cast<int>(uniqueNames.size()) });
		}
	}
	struct gatherInfo {
		int nameIndex;
		int primIndex;
		int lodLevel;
	};
	// now create a gatherInfo entry for all meshes and assign nameIndex and lodPrimIndex
    vector<gatherInfo> lodGather;
    lodGather.resize(mfile->allMeshes.size());
    for (int i = 0; i < mfile->allMeshes.size(); ++i) {
        auto& entry = mfile->allMeshes[i];
        MeshInfoMetadata* metadata = getMeshMetadata(entry.meshIndex);
        GPUMeshInfo* meshInfo = getGPUMeshInfo(entry.meshIndex);
        int nameIndex = -1;
        for (auto& pair : uniqueNames) {
            if (namesSimilar(pair.name, metadata->name)) {
                nameIndex = pair.index;
                break;
            }
        }
        lodGather[i].nameIndex = nameIndex;
        lodGather[i].primIndex = -1;
        lodGather[i].lodLevel = -1; // TODO: determine lod level if needed
    }

	// now set primIndex by starting from main mesh and then follow the next index:
	for (int mmi = 0; mmi < mfile->allMeshes.size(); ++mmi) {
		auto& entry = mfile->allMeshes[mmi];
        if (!entry.isMainMesh) {
            continue;
        }
		auto& gatherEntry = lodGather[mmi];
		MeshInfoMetadata* metadata = getMeshMetadata(entry.meshIndex);
		GPUMeshInfo* meshInfo = getGPUMeshInfo(entry.meshIndex);
		lodGather[mmi].primIndex = 0; // all main meshes have prim level 0
        MeshInfoIndex nextIndex = meshInfo->next;
		int primIndex = 0;
        while (nextIndex.isValid()) {
			auto& fileEntry = mfile->byMeshInfoIndex(nextIndex);
			// found, now set prim:
			primIndex++;
			lodGather[fileEntry.fileIndex].primIndex = primIndex;
			GPUMeshInfo* meshInfo = getGPUMeshInfo(fileEntry.meshIndex);
			nextIndex = meshInfo->next;
		}
	}

	// we need highest prim to know how often we need to iterate through the table
    int highestPrimCount = 0;
	for (int i = 0; i < lodGather.size(); i++) {
		auto& entry = lodGather[i];
        if (entry.primIndex > highestPrimCount) {
            highestPrimCount = entry.primIndex;
        }
	}

	// lastly set lod Level - we simply assume that lod detail gets lower with increasing file index.
	for (int baseNameIndex = 0; baseNameIndex < uniqueNames.size(); ++baseNameIndex) {
        for (int prim = 0; prim <= highestPrimCount; ++prim) {
            int lod = 0;
			for (int i = 0; i < lodGather.size(); i++) {
				auto& entry = lodGather[i];
				if (entry.nameIndex == baseNameIndex && entry.primIndex == prim) {
					entry.lodLevel = lod;
					lod++;
				}
			}
		}
	}

	// create the final lod structures:
	// first we need lod info for each main mesh/primitive:
	for (auto& entry : mfile->allMeshes) {
		MeshInfoMetadata* metadata = getMeshMetadata(entry.meshIndex);
		GPUMeshInfo* meshInfo = getGPUMeshInfo(entry.meshIndex);
		auto& gatherEntry = lodGather[entry.fileIndex];
        mfile->getCreateLodInfo(gatherEntry.nameIndex, gatherEntry.primIndex);
		//Log("Lod info created for " << gatherEntry.nameIndex << " " << gatherEntry.primIndex << endl);
	}
	// now assign the correct mesh info for each lod level and link back from mesh to lod info
	for (auto& entry : mfile->allMeshes) {
		MeshInfoMetadata* metadata = getMeshMetadata(entry.meshIndex);
		GPUMeshInfo* meshInfo = getGPUMeshInfo(entry.meshIndex);
		auto& gatherEntry = lodGather[entry.fileIndex];
		LodMeshInfoMetadata* lod = mfile->getLodInfo(gatherEntry.nameIndex, gatherEntry.primIndex);
		// we assume that meshes appear in decreasing detail in the gltf file, se we can just add them in natural order:
		int nextLodIndex = -1;
		for (int i = 0; i < 10; i++) {
			if (lod->meshIndex[i] == MeshInfoIndex::invalid()) {
				// found unused slot: use it
				nextLodIndex = i;
				break;
			}
		}
		if (nextLodIndex < 0) Error("MStore::collectLodInfos could not find index for LOD info");
        lod->meshIndex[nextLodIndex] = entry.meshIndex;
	}

	// as last step, order the LOD infos by material number
	// (gltf may have meshes with lower prim count, but the material should be the same)
	for (int basevec = 0; basevec < mfile->lodInfos.size(); basevec++) {
		int numPrim = mfile->lodInfos[basevec].size();
        if (numPrim == 1) continue; // only one prim, nothing to do
		vector<MaterialIndex> materialsPerPrim(numPrim);
		for (int prim = 0; prim < numPrim; prim++) {
			LodMeshInfoMetadata* primLod = mfile->getLodInfo(basevec, prim);
			if (primLod->meshIndex[0] == MeshInfoIndex::invalid()) {
				Error("MStore::collectLodInfos: LOD info for basevec " + std::to_string(basevec) + " prim " + std::to_string(prim) + " has invalid mesh index");
			}
			materialsPerPrim[prim] = getGPUMeshInfo(primLod->meshIndex[0])->material;
		}
        // now check if we have a material change in the prims, if so, we need to reorder the prims by material number
		for (int prim = 0; prim < numPrim; prim++) {
			LodMeshInfoMetadata* primLod = mfile->getLodInfo(basevec, prim);
			for (int i = 0; i < 10; i++) {
				if (primLod->meshIndex[i] != MeshInfoIndex::invalid()) {
					MaterialIndex mi = getGPUMeshInfo(primLod->meshIndex[i])->material;
                    if (mi != materialsPerPrim[prim]) {
                        // find the prim with the correct material and swap them
                        bool found = false;
                        int swapPrim = -1;
                        for (int j = 0; j < numPrim; j++) {
                            if (materialsPerPrim[j] == mi) {
                                swapPrim = j;
                                found = true;
                                break;
                            }
                        }
						if (!found) {
							Error("MStore::collectLodInfos: Could not find prim with material " + std::to_string(mi.asSize()) + " for basevec " + std::to_string(basevec) + " prim " + std::to_string(prim));
						}
						LodMeshInfoMetadata* primLodSwapTo = mfile->getLodInfo(basevec, swapPrim);
						//assert(primToSwapTo->meshIndex[i])
                        primLodSwapTo->meshIndex[i] = primLod->meshIndex[i];
                        primLod->meshIndex[i] = MeshInfoIndex::invalid();
                    }
				}
			}
		}
	}


	//debugListMeshes();
	debugListLodsOfFile(mfile);
	validateLods(mfile);

	// assign lod info to materials:
    // we can be sure, that every lod 0..9 points to the same material, so we can just assign the first lod mesh to the material:
	for (int basevec = 0; basevec < mfile->lodInfos.size(); basevec++) {
		for (int prim = 0; prim < mfile->lodInfos[basevec].size(); prim++) {
			LodMeshInfoMetadata* lodInfo = mfile->getLodInfo(basevec, prim);
			//Log("  base index " << basevec << " prim " << prim << " : \n");
            MeshInfoIndex meshIndex = lodInfo->meshIndex[0];
			// lod 0 should always be present:
			assert(meshIndex != MeshInfoIndex::invalid());
			GPUMeshInfo* minfo = getGPUMeshInfo(meshIndex);
            GPUMaterial* material = getGPUMaterial(minfo->material);
            assert(material->lod_category == LOD_CATEGORY_UNUSED);
            for (int i = 0; i < 10; i++) {
                material->lodInfo.lodMeshInfoIndex[i] = lodInfo->meshIndex[i];
            }
		}
	}
}

void MStore::debugListLodsOfFile(MeshFile* mfile)
{
	Log("LOD INFO " << mfile->filename << " : \n");
	for (int basevec = 0; basevec < mfile->lodInfos.size(); basevec++) {
		for (int prim = 0; prim < mfile->lodInfos[basevec].size(); prim++) {
			LodMeshInfoMetadata* lodInfo = mfile->getLodInfo(basevec, prim);
			Log("  base index " << basevec << " prim " << prim << " : \n");
			debugListLodSet(lodInfo);
		}
	}
}

void MStore::debugListLodSet(LodMeshInfoMetadata* lodInfo)
{
	for (int i = 0; i < 10; i++) {
        MeshInfoIndex meshIndex = lodInfo->meshIndex[i];
        string meshInfoText = (meshIndex != MeshInfoIndex::invalid()) ? std::to_string(meshIndex.asSize()) : "invalid";
		if (meshIndex != MeshInfoIndex::invalid()) {
            GPUMeshInfo* mesh = getGPUMeshInfo(meshIndex);
			Log("    LOD [" << i << "] meshIndex " << meshInfoText << " material " << mesh->material.asSize() << endl);
		}
	}
}

void MStore::validateLods(MeshFile* mfile)
{
	for (int baseIndex = 0; baseIndex < mfile->lodInfos.size(); baseIndex++) {
        auto& primVector = mfile->lodInfos[baseIndex];
		for (int primIndex = 0; primIndex < primVector.size(); primIndex++) {
			auto& lodInfo = primVector[primIndex];
			validateLod(lodInfo);
		}
	}
}

void MStore::validateLod(LodMeshInfoMetadata& lodInfo)
{
	// ensure at least 2 levels available:
	if (lodInfo.meshIndex[0] == MeshInfoIndex::invalid() || lodInfo.meshIndex[1] == MeshInfoIndex::invalid()) {
        Error("MStore::validateLod: Lod info has less than 2 valid levels");
	}
	for (int i = 1; i < 10; i++) {
		MeshInfoIndex curIndex = lodInfo.meshIndex[i - 1];
        if (lodInfo.meshIndex[i] == MeshInfoIndex::invalid()) {
            // no more lods, we are done
            break;
        }
		MeshInfoIndex nextIndex = lodInfo.meshIndex[i];
		GPUMeshInfo* highMesh = getGPUMeshInfo(curIndex);
		MeshInfoMetadata* highMeta = getMeshMetadata(curIndex);
		GPUMeshInfo* lowMesh = getGPUMeshInfo(nextIndex);
		MeshInfoMetadata* lowMeta = getMeshMetadata(nextIndex);
        string lowName = lowMeta->name;
        string highName = highMeta->name;
        size_t lowMeshNumber = lowMesh->index.asSize();
        size_t highMeshNumber = highMesh->index.asSize();
        string errorMsg = " low: " + lowName + " (" + std::to_string(lowMeshNumber) + ") vs high " + highName + " (" + std::to_string(highMeshNumber) + ")\n";

		// if material changed, we could have reduced primitive count and should skip tests
        // actually, this should never be a problem, as the material is always accessed from GPUMeshInfo
		if (lowMesh->material != highMesh->material) {
			Error("MStore::validateLod: LOD meshes have different materials");
			//continue;
		}


		// check if lower mesh has increased detail:
		if (lowMeta->vertices.size() > highMeta->vertices.size()) {
			Error("MStore::validateLod: Lower LOD mesh has more vertices than higher LOD mesh" + errorMsg);
		}
		if (lowMeta->indices.size() > highMeta->indices.size()) {
			Error("MStore::validateLod: Lower LOD mesh has more indices than higher LOD mesh" + errorMsg);
		}
		if (lowMesh->meshletCount > highMesh->meshletCount) {
			Error("MStore::validateLod: Lower LOD mesh has more meshlets than higher LOD mesh");
		}

		// warn for same detail meshes:
		if (lowMeta->vertices.size() == highMeta->vertices.size()) {
			Log("WARNING: MStore::validateLod: Lower LOD mesh has same vertex count as higher LOD mesh" + errorMsg);
		}
		if (lowMeta->indices.size() == highMeta->indices.size()) {
			Log("WARNING: MStore::validateLod: Lower LOD mesh has same index count as higher LOD mesh" + errorMsg);
		}
		if (lowMesh->meshletCount == highMesh->meshletCount) {
			// disabled, happens all the time for lower level LODs
			//Log("WARNING: MStore::validateLod: Lower LOD mesh has same meshlet count as higher LOD mesh" + errorMsg);
		}

	}
}

void MStore::uploadMesh(GPUMeshInfo* mi)
{
	auto& gb = engine->globalRendering.gpuMemory;
    auto metadata = getMeshMetadata(mi->index);
	getBoundingBox(mi->boundingBox, *mi);
	assert(metadata->vertices.size() > 0);
	assert(metadata->indices.size() > 0);

	// calc aligned buffer sizes
	size_t vertexBufferSize = GlobalRendering::minAlign(metadata->vertices.size() * sizeof(PBRShader::Vertex));
	size_t globalIndexBufferSize = GlobalRendering::minAlign(metadata->outGlobalIndexBuffer.size() * sizeof(metadata->outGlobalIndexBuffer[0]));
	size_t localIndexBufferSize = GlobalRendering::minAlign(metadata->outLocalIndexPrimitivesBuffer.size() * sizeof(metadata->outLocalIndexPrimitivesBuffer[0]));
	size_t meshletDescBufferSize = GlobalRendering::minAlign(metadata->outMeshletDesc.size() * sizeof(PBRShader::PackedMeshletDesc));

	// copy vertices even if there is no meshlet data
	mi->vertexOffset = gb.copyToGlobalBuffer(vertexBufferSize, metadata->vertices.data());

    // rest of gpu data only makes sense if meshlet data is present
    if (meshletDescBufferSize > 0) {
		mi->globalIndexOffset = gb.copyToGlobalBuffer(globalIndexBufferSize, metadata->outGlobalIndexBuffer.data());
		mi->localIndexOffset = gb.copyToGlobalBuffer(localIndexBufferSize, metadata->outLocalIndexPrimitivesBuffer.data());
		mi->meshletOffset = gb.copyToGlobalBuffer(meshletDescBufferSize, metadata->outMeshletDesc.data());
        mi->meshletCount = static_cast<uint32_t>(metadata->outMeshletDesc.size());
	}
}

void MStore::uploadAllMeshes()
{
	auto meshcount = engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos);
	for (int i = 0; i < meshcount; i++) {
		GPUMeshInfo* meshInfo = getGPUMeshInfo(static_cast<MeshInfoIndex>(i));
		uploadMesh(meshInfo);
	}
}

GPUMeshInfo* MStore::getGPUMeshInfoInternal(MeshInfoIndex index) {
	return engine->globalRendering.gpuMemory.getElementAddress<GPUMeshInfo>(BufferType::MeshInfos, index.asSize());
}

GPUMeshInfo* MStore::getGPUMeshInfo(MeshInfoIndex index) {
	auto mi = getGPUMeshInfoInternal(index);
	if (!(mi != nullptr && mi->index == index)) {
		Error("Invalid GPUMeshInfo index: " + std::to_string(index.asSize()));
	}
	return mi;
}

GPUMaterial* MStore::getGPUMaterial(MaterialIndex index) {
	return engine->globalRendering.gpuMemory.getElementAddress<GPUMaterial>(BufferType::Materials, index.asSize());
}

GPULodInfo* MStore::getGPULodInfo(LodIndex index) {
	return engine->globalRendering.gpuMemory.getElementAddress<GPULodInfo>(BufferType::Lods, index.asSize());
}

std::string MStore::getGPUModelString(SceneObject* obj)
{
	if (obj->flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING))
		return std::string("Moving ") + std::to_string(obj->index.asSize());
	else 
        return std::string("Stationary ") + std::to_string(obj->index.asSize());
}

GPUModel* MStore::getGPUModel(SceneObject* obj) {
	if (obj->flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING))
		return getGPUMovingModel(obj->index);
	else
		return getGPUModel(obj->index);
}

GPUModel* MStore::getGPUModel(SceneObject* obj, ModelIndex index)
{
	if (obj->flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING))
		return getGPUMovingModel(index);
	else
		return getGPUModel(index);
}

ModelIndex MStore::getModelIndexForMesh(SceneObject* obj, MeshInfoIndex meshIndex)
{
    ModelIndex currentIndex = obj->index;
    while (currentIndex.isValid()) {
        GPUModel* model = getGPUModel(obj, currentIndex);
        if (model->meshNumber == meshIndex) {
            return currentIndex;
        }
        currentIndex = model->next;
    }
	Error("MStore::getModelIndexForMesh: Model not found for mesh index: " + std::to_string(meshIndex.asSize()));
	return ModelIndex();
}

// TODO: rework access - users might easily get the wrong model (calling getGPUModel instead of getGPUMovingModel)
GPUModel* MStore::getGPUModel(ModelIndex index) {
	return engine->globalRendering.gpuMemory.getElementAddress<GPUModel>(BufferType::Models, index.asSize());
}

int MStore::getUsedStationaryModelCount() const {
	return engine->globalRendering.gpuMemory.getElementCount(BufferType::Models);
}

int MStore::getUsedMovingModelCount() const {
	return engine->globalRendering.gpuMemory.getElementCount(BufferType::ModelsMoving);
}

GPUModel* MStore::getGPUMovingModel(ModelIndex index) {
	return engine->globalRendering.gpuMemory.getElementAddress<GPUModel>(BufferType::ModelsMoving, index.asSize());
}

GPUModelParam* MStore::getGPUModelParam(ModelIndex index) {
	return engine->globalRendering.gpuMemory.getElementAddress<GPUModelParam>(BufferType::ModelsParam, index.asSize());
}

GPUFrameParam* MStore::getGPUFrameParam(int32_t index) {
	auto count = engine->globalRendering.gpuMemory.getElementCount(BufferType::FrameParams);
	if (index < 0 || index >= count) {
		return nullptr;
	}
	return engine->globalRendering.gpuMemory.getElementAddress<GPUFrameParam>(BufferType::FrameParams, index);
}

SceneObject* MStore::getSceneObject(int32_t index) {
	return &sceneObjects[index];
}

SceneObject* MStore::getMovingSceneObject(int32_t index) {
	return &movingSceneObjects[index];
}

void MStore::clearSceneObjects() {
	sceneObjects.clear();
	movingSceneObjects.clear();
	auto& gpuMemory = engine->globalRendering.gpuMemory;
	gpuMemory.resetElementCount(BufferType::Models);
	gpuMemory.resetElementCount(BufferType::ModelsMoving);
	gpuMemory.resetElementCount(BufferType::ModelsParam);
}

SceneObject* MStore::addSceneObject() {
	size_t index = sceneObjects.size();
    sceneObjects.emplace_back();
    auto so = &sceneObjects[index];
	return so;
}

SceneObject* MStore::addMovingSceneObject() {
    size_t index = movingSceneObjects.size();
    movingSceneObjects.emplace_back();
    auto so = &movingSceneObjects[index];
	return so;
}

MeshInfoMetadata* MStore::getMeshMetadata(MeshInfoIndex tindex) {
	const auto i = tindex.asSize();
	if (tindex.isValid() && i < meshMetadata.size()) {
		return &meshMetadata[i];
	}
	return nullptr;
}

std::optional<std::string> MStore::loadFile(std::string filename, std::vector<std::byte>& fileBuffer)
{
	// find texture file, look in pak file first:
	PakEntry* pakFileEntry = nullptr;
	pakFileEntry = engine->files.findFileInPak(filename.c_str());
	// try file system if not found in pak:
	string binFile;
	if (pakFileEntry == nullptr) {
		binFile = engine->files.findFile(filename.c_str(), FileCategory::MESH);
		engine->files.readFile(binFile, fileBuffer, FileCategory::MESH);
		return binFile;
	}
	else {
		engine->files.readFile(pakFileEntry, fileBuffer, FileCategory::MESH);
		return std::nullopt;
	}
}

void MStore::addToGlobalBuffers(const std::vector<GPUMeshInfo>& gpuMeshInfos, const std::vector<MeshInfoMetadata>& gpuMeshMetadata,
	                            const std::vector<GPUMaterial>& gpuMaterialInfos, const std::vector<MaterialMetadata>& gpuMaterialMetadata)
{
	// Materials:
    auto globalMaterialStart = engine->globalRendering.gpuMemory.getElementCount(BufferType::Materials);

	for (int i = 0; i < gpuMaterialInfos.size(); i++) {
		GPUMaterial material = gpuMaterialInfos[i];
		MaterialMetadata materialMeta = gpuMaterialMetadata[i];
        GPUMaterial globalMaterial = material;

		if (globalMaterial.baseColorTextureSet >= 0) {
			globalMaterial.baseColorTextureSet = engine->mstore.gltf.getGlobalTextureIndex(static_cast<int>(material.baseColorTextureSet));
			TextureInfo* ti = engine->textureStore.getTextureByIndex(globalMaterial.baseColorTextureSet);
            ti->type = TextureType::TEXTURE_TYPE_GLTF;
		}
		if (globalMaterial.emissiveTextureSet >= 0) {
			globalMaterial.emissiveTextureSet = engine->mstore.gltf.getGlobalTextureIndex(static_cast<int>(material.emissiveTextureSet));
			TextureInfo* ti = engine->textureStore.getTextureByIndex(globalMaterial.emissiveTextureSet);
            ti->type = TextureType::TEXTURE_TYPE_GLTF;
		}
        if (globalMaterial.physicalDescriptorTextureSet >= 0) {
			globalMaterial.physicalDescriptorTextureSet = engine->mstore.gltf.getGlobalTextureIndex(static_cast<int>(material.physicalDescriptorTextureSet));
			TextureInfo* ti = engine->textureStore.getTextureByIndex(globalMaterial.physicalDescriptorTextureSet);
            ti->type = TextureType::TEXTURE_TYPE_GLTF;
		}
        if (globalMaterial.normalTextureSet >= 0) {
			globalMaterial.normalTextureSet = engine->mstore.gltf.getGlobalTextureIndex(static_cast<int>(material.normalTextureSet));
			TextureInfo* ti = engine->textureStore.getTextureByIndex(globalMaterial.normalTextureSet);
            ti->type = TextureType::TEXTURE_TYPE_GLTF;
		}
        if (globalMaterial.occlusionTextureSet >= 0) {
			globalMaterial.occlusionTextureSet = engine->mstore.gltf.getGlobalTextureIndex(static_cast<int>(material.occlusionTextureSet));
			TextureInfo* ti = engine->textureStore.getTextureByIndex(globalMaterial.occlusionTextureSet);
            ti->type = TextureType::TEXTURE_TYPE_GLTF;
		}

        // set the samplers for each texture. We must take care that for reused textures the sampler is the same as for the first usage.
		engine->textureStore.setAndCheckSampler(globalMaterial.baseColorTextureSet, materialMeta.samplerBaseColor);
		engine->textureStore.setAndCheckSampler(globalMaterial.emissiveTextureSet, materialMeta.samplerEmissive);
		engine->textureStore.setAndCheckSampler(globalMaterial.physicalDescriptorTextureSet, materialMeta.samplerMetallicRoughness);
		engine->textureStore.setAndCheckSampler(globalMaterial.normalTextureSet, materialMeta.samplerNormal);
		engine->textureStore.setAndCheckSampler(globalMaterial.occlusionTextureSet, materialMeta.samplerOcclusion);

		engine->globalRendering.gpuMemory.appendElement(BufferType::Materials, globalMaterial);
	}

    // Meshes:
    auto globalMeshStart = engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos);

    int i = 0;
    for (const auto& meshInfo : gpuMeshInfos) {
        GPUMeshInfo globalMeshInfo = meshInfo;
		// convert local material index to global material index
		globalMeshInfo.material = MaterialIndex { globalMaterialStart + meshInfo.material.raw() };
        globalMeshInfo.index = MeshInfoIndex { globalMeshStart + i }; // convert local mesh index to global mesh index
		if (meshInfo.next.isValid()) {
            globalMeshInfo.next = MeshInfoIndex{ globalMeshStart + meshInfo.next.raw() }; // convert local next index to global next index
		}
        engine->globalRendering.gpuMemory.appendElement(BufferType::MeshInfos, globalMeshInfo);
		meshMetadata[globalMeshStart + i] = gpuMeshMetadata[i];
        i++;
    }
}

void MStore::handleFlags(GPUMeshInfo& mesh, MeshFlagsCollection flags)
{
    auto metadata = getMeshMetadata(mesh.index);
    //auto model = getGPUModel(mesh.index);
	if (flags.hasFlag(MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER)) {
		// Flip winding order
		for (size_t i = 0; i < metadata->indices.size(); i += 3) {
			std::swap(metadata->indices[i], metadata->indices[i + 2]);
		}
	}

}

void MStore::updateMovingModelParams(SceneObject* so)
{
    if (!so->flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING)) {
        return;
    }
	ModelIndex modelIndex = so->index;
	while (modelIndex.isValid()) {
		GPUModel* model = getGPUMovingModel(modelIndex);
		GPUModelParam* modelParam = getGPUModelParam(modelIndex);
        modelParam->pos = so->pos;
		modelParam->rot = so->rot;
		modelParam->scale = so->scale;
        modelParam->flags = meshFlagsToShaderFlags(so->flags);
		engine->globalRendering.gpuMemory.updateElement(BufferType::ModelsParam, *modelParam, modelIndex.raw());
		modelIndex = model->next;
	}
}

SceneObject* MStore::addObject(MeshInfoIndex mesh_index, glm::vec3 pos, MeshFlagsCollection flags, int lodCategory) {
	auto maxMeshNumber = engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos) - 1;
    auto mNum = mesh_index.asSize();
	if (mNum < 0 || mNum > maxMeshNumber) {
		Error("MStore::addObject: Invalid mesh index");
		return nullptr; // keep compiler happy
	}
	GPUModel* model = nullptr;
	GPUModel* oldModel = nullptr;
	GPUModelParam* modelParam = nullptr;
    SceneObject* obj = nullptr;
	if (flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING)) {
		obj = addMovingSceneObject();
	} else {
		obj = addSceneObject();
	}
	obj->pos = pos;
	obj->flags = flags;
    obj->scale = glm::vec3(1.0f);
    uint32_t firstLodFromMaterial = LOD_CATEGORY_UNUSED; // convenience: if the material has a LOD category for first primitive, we also use it to initialite the other primitives
	// now append models (and model params if moving) to this scene object:
	while (mesh_index.isValid()) {
		GPUMeshInfo* meshInfo = getGPUMeshInfo(mesh_index);
		//assert(meshInfo->index == mesh_index);
		ModelIndex modelIndex;
		if (flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING)) {
			auto mIndex = engine->globalRendering.gpuMemory.getElementCount(BufferType::ModelsMoving);
			uint32_t maxObjects = engine->globalRendering.gpuMemory.getMaxElementCount(BufferType::ModelsMoving);
			if (mIndex >= maxObjects) Error("MStore::addObject: Exceeded maximum number of moving models (" + to_string(maxObjects) + ")");
			modelIndex = ModelIndex{ mIndex };
			model = getGPUMovingModel(modelIndex);
			modelParam = getGPUModelParam(modelIndex);
		} else {
			auto mIndex = engine->globalRendering.gpuMemory.getElementCount(BufferType::Models);
			uint32_t maxObjects = engine->globalRendering.gpuMemory.getMaxElementCount(BufferType::Models);
			if (mIndex >= maxObjects) Error("MStore::addObject: Exceeded maximum number of stationary models (" + to_string(maxObjects) + ")");
			modelIndex = ModelIndex{ mIndex };
			model = getGPUModel(modelIndex);
		}
		// initialize model instance:
		*model = GPUModel{};
		model->meshNumber = mesh_index;
		if (flags.hasFlag(MeshFlags::MESH_TYPE_LOD)) {
            // if LOD category is set by caller we just use it (disregarding any LOD category set in the material)
			if (lodCategory != LOD_CATEGORY_UNUSED) {
				model->material_lod_category = lodCategory;
			} else {
				// we try to get LOD category from the material of the mesh, if it is pre-set there
                GPUMaterial* material = getGPUMaterial(meshInfo->material);
				if (material->lod_category != LOD_CATEGORY_UNUSED) {
					model->material_lod_category = material->lod_category;
					if (firstLodFromMaterial == LOD_CATEGORY_UNUSED) {
						firstLodFromMaterial = material->lod_category;
					}
                }
                else if (firstLodFromMaterial != LOD_CATEGORY_UNUSED) {
                    model->material_lod_category = firstLodFromMaterial;
                }
				else Error("MStore::addObject: LOD category not set in material or by caller: " + to_string(meshInfo->material.asSize()));
			}
		}
        // only set the first model index to the scene object, subsequent models will be linked via meshInfo->next
		if (!obj->index.isValid()) obj->index = modelIndex;
		if (flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING)) {
			engine->globalRendering.gpuMemory.appendElement(BufferType::ModelsMoving, *model);
			modelParam->pos = obj->pos;
			modelParam->rot = obj->rot;
			modelParam->scale = obj->scale;
			engine->globalRendering.gpuMemory.appendElement(BufferType::ModelsParam, *modelParam);
		} else {
			engine->globalRendering.gpuMemory.appendElement(BufferType::Models, *model);
		}
		//Log("add model index " << modelIndex.raw() << " and mesh index " << meshInfo->index.raw() << " to scene object " << obj->index.raw() << endl);
        mesh_index = meshInfo->next; // prepare for next iteration
        if (oldModel != nullptr) {
            oldModel->next = modelIndex; // link previous model to this one
        }
        oldModel = model; // keep track of the last model for linking
	}
    return obj;

#if 0
	if (flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING)) {
		// current index:
		auto objectIndex = engine->globalRendering.gpuMemory.getElementCount(BufferType::ModelsMoving);
		if (objectIndex >= movingSceneObjects.size()) Error("MStore::addObject: Exceeded maximum number of moving objects");

		GPUModel* model = getGPUMovingModel(ModelIndex{ objectIndex });
		// initialize model instance:
		*model = GPUModel{};
		GPUModelParam* modelParam = getGPUModelParam(ModelIndex{ objectIndex });
		modelParam->pos.x = 0.5f;
		modelParam->rot.y = 20.0f;
		modelParam->scale.z = 1.0f;
		SceneObject* obj = getMovingSceneObject(objectIndex);
		obj->index = ModelIndex{ objectIndex };
		obj->pos = pos;
		obj->flags = flags;
		model->meshNumber = mesh_index;
		engine->globalRendering.gpuMemory.appendElement(BufferType::ModelsMoving, *model);
		engine->globalRendering.gpuMemory.appendElement(BufferType::ModelsParam, *modelParam);
		return obj;
	}
	else {
		// current index:
		auto objectIndex = engine->globalRendering.gpuMemory.getElementCount(BufferType::Models);
		if (objectIndex >= sceneObjects.size()) Error("MStore::addObject: Exceeded maximum number of stationary objects");

		GPUModel* model = getGPUModel(ModelIndex{ objectIndex });
		// initialize model instance:
		*model = GPUModel{};
		SceneObject* obj = getSceneObject(objectIndex);
		obj->index = ModelIndex{ objectIndex };
		obj->pos = pos;
		obj->flags = flags;
		model->meshNumber = mesh_index;
		engine->globalRendering.gpuMemory.appendElement(BufferType::Models, *model);
		return obj;
	}

#endif // 0

}

// Util methods

void MStore::validate()
{
	// check moving object parameters:
	for (SceneObject& obj : movingSceneObjects) {
        ModelIndex modelIndex = obj.index;
        while (modelIndex.isValid()) {
            GPUModel* model = getGPUMovingModel(modelIndex);
            GPUModelParam* modelParam = getGPUModelParam(modelIndex);
            GPUMeshInfo* meshInfo = getGPUMeshInfo(model->meshNumber);
			//if (model->flags & RenderFlags::) {
			//	Error("MStore::validate: Invalid ModelParam for moving model " + std::to_string(modelIndex.asSize()) + " in scene object " + std::to_string(obj.index.asSize()));
			//}
			if (modelParam->scale.x == 0.0f || modelParam->scale.y == 0.0f || modelParam->scale.z == 0.0f) {
                Error("MStore::validate: Invalid ModelParam for moving model " + std::to_string(modelIndex.asSize()) + " in scene object " + std::to_string(obj.index.asSize()));
            }
            modelIndex = model->next;
        }
	}
}

void validateMeshMetadata(MeshInfoMetadata* m) {
	assert(m->indices.size() % 3 == 0); // triangles
	for (int i = 0; i < m->indices.size(); i++) {
        assert(m->indices[i] < m->vertices.size());
	}
    for (int i = 0; i < m->vertices.size(); i++) {
		assert(!isnan(m->vertices[i].pos.x));
		assert(!isnan(m->vertices[i].pos.y));
		assert(!isnan(m->vertices[i].pos.z));
    }
}

void MStore::validateMeshFile(std::string id)
{
	MStore& mstore = engine->mstore;
	MeshFile* meshFile = mstore.getMeshFileByID(id);

	for (size_t i = 0; i < meshFile->allMeshes.size(); ++i) {
		MeshInfoIndex meshIndex = meshFile->allMeshes[i].meshIndex;
        assert(meshIndex.isValid());
		MeshInfoMetadata* meshMetadata = mstore.getMeshMetadata(meshIndex);
        assert(meshMetadata != nullptr);
		validateMeshMetadata(meshMetadata);
		GPUMeshInfo* meshInfo = mstore.getGPUMeshInfo(meshIndex);
        assert(meshInfo != nullptr);
		// check material and textures
		GPUMaterial* material = mstore.getGPUMaterial(meshInfo->material);
        assert(material != nullptr);
	}
}

MeshInfoIndex MStore::createMeshFromVertsAndIndices(std::string id, std::vector<PBRShader::Vertex>& verts, std::vector<uint32_t>& indices, MeshFlagsCollection flags, std::string baseColorTextureId)
{
	MeshFile meshFile{};
	meshFile.id = id;
	meshFile.flags = flags;
	meshFile.filename = id;

	// create all instances like in gltf.cpp:
	vector<GPUMeshInfo> gpuMeshInfos(1);
	vector<MeshInfoMetadata> gpuMeshMetadata(1);
	vector<GPUMaterial> gpuMaterialInfos(1);
	vector<MaterialMetadata> gpuMaterialMetadata(1);

    GPUMeshInfo& meshInfo = gpuMeshInfos[0];
    meshInfo = GPUMeshInfo{};
    MeshInfoMetadata& meshMeta = gpuMeshMetadata[0];
    meshMeta = MeshInfoMetadata{};
    GPUMaterial& materialInfo = gpuMaterialInfos[0];
    materialInfo = GPUMaterial{};
    MaterialMetadata& materialMeta = gpuMaterialMetadata[0];
    materialMeta = MaterialMetadata{};

	// MeshInfoMetadata:
	// copy all Vertices from verts paramter to meshMeta.vertices:
    meshMeta.vertices = verts;
	meshMeta.indices = indices;
    string meshName = id + "_mesh";
    meshMeta.name = meshName;

    // GPUMaterial:
	materialInfo.baseColorTextureSet = -1;
    materialInfo.physicalDescriptorTextureSet = -1;
    materialInfo.normalTextureSet = -1;
    materialInfo.occlusionTextureSet = -1;
    materialInfo.emissiveTextureSet = -1;
	materialInfo.isDoubleSided = false;
    materialInfo.emissiveFactor = vec4(0.0f, 0.0f, 0.0f, 1.0f);
	materialInfo.emissiveStrength = 0.0f;
    materialInfo.workflow = 0.0f; // PBR metallic-roughness
    materialInfo.baseColorFactor = vec4(1.0f, 1.0f, 1.0f, 1.0f);
    materialInfo.metallicFactor = 0.0f;
    materialInfo.roughnessFactor = 1.0f;
    materialInfo.alphaMask = 0.0f; // OPAQUE
    materialInfo.alphaMaskCutoff = 0.5f;

	// GPUMeshinfo:
	meshInfo.index = MeshInfoIndex{ static_cast<uint32_t>(0) }; // will be updated later when added to global buffers
	meshInfo.material = MaterialIndex{ static_cast<uint32_t>(0) }; // will be updated later when added to global buffers

	// for generated meshes we have to fix file indexes (usually done in gltf parsing):
	meshMeta.meshFileIndex = static_cast<uint32_t>(meshFiles.size());
	engine->mstore.addToGlobalBuffers(gpuMeshInfos, gpuMeshMetadata, gpuMaterialInfos, gpuMaterialMetadata);

    // we know we added one mesh, so index is the latest mesh index in the global buffer:
    MeshInfoIndex latestMeshIndex = MeshInfoIndex{ static_cast<uint32_t>(engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos) - 1) };
	MeshFileEntry entry{};
	entry.name = meshName;
	entry.meshIndex = latestMeshIndex;
	// for generated meshes we have to fix file indexes (usually done in gltf parsing):
	entry.fileIndex = 0;


	meshFile.allMeshes.push_back(entry);
    meshFile.mainMeshes.push_back(entry);
	//metadata->meshFileIndex = meshFiles.size();

	meshFiles.push_back(meshFile);

	addMeshFileID(id, meshFiles.size() - 1);

	aquireMeshletData(&meshFile, flags.hasFlag(MeshFlags::MESHLET_GENERATE));

	return MeshInfoIndex();
}

bool MStore::writeMeshletStorageFile(MeshFile* mfile)
{
    // check that all meshes have meshlet data:
	for (MeshFileEntry& mfe : mfile->allMeshes) {
		const GPUMeshInfo* meshInfo = getGPUMeshInfo(mfe.meshIndex);
		const MeshInfoMetadata* meshMetadata = getMeshMetadata(mfe.meshIndex);
		if (!meshMetadata->hasMeshlets()) {
			Error("Cannot write meshlet file: MeshFile " + mfile->filename + " Mesh " + meshMetadata->name + " does not have meshlet data.");
		}
	}
	// write meshlet data for each mesh

	// open meshlet file for write:
	// concatenate mesh name with .meshlet extension
	string fileName = mfile->filename + ".meshlet";
	string meshFile = engine->files.findFile(fileName, FileCategory::MESH, false, true);
	// open meshFile for writing:
	std::ofstream mf(meshFile, std::ios::binary);
	// write file type identifier:
	const char fileType[16] = "SPMESHLETFILEv1";
	mf.write(fileType, 16); // write file type string and trailing zero
	// write number of meshes (NOT meshlets):
	uint32_t numMeshes = mfile->allMeshes.size();
	mf.write((char*)&numMeshes, sizeof(uint32_t));

	for (MeshFileEntry& mfe : mfile->allMeshes) {
		const GPUMeshInfo* meshInfo = getGPUMeshInfo(mfe.meshIndex);
		const MeshInfoMetadata* meshMetadata = getMeshMetadata(mfe.meshIndex);
		MeshletStorageData meshletData;
		meshletData.numMeshlets = meshMetadata->outMeshletDesc.size();
		meshletData.numLocalIndices = meshMetadata->outLocalIndexPrimitivesBuffer.size();
		meshletData.numGlobalIndices = meshMetadata->outGlobalIndexBuffer.size();
		if (meshletData.numMeshlets == 0 || meshletData.numGlobalIndices == 0 || meshletData.numLocalIndices == 0) {
			Log("ERROR: Trying to write meshlet file for empty mesh " << mfe.name << endl);
			return false;
		}
		// write buffer lengths:
		mf.write((char*)&meshletData, sizeof(MeshletStorageData));
		// write meshlet descriptors:
		mf.write((char*)meshMetadata->outMeshletDesc.data(), sizeof(PBRShader::PackedMeshletDesc) * meshletData.numMeshlets);
		// write local index buffer:
		mf.write((char*)meshMetadata->outLocalIndexPrimitivesBuffer.data(), sizeof(uint8_t) * meshletData.numLocalIndices);
		// write global index buffer:
		mf.write((char*)meshMetadata->outGlobalIndexBuffer.data(), sizeof(uint32_t) * meshletData.numGlobalIndices);
	}
	// close file:
	mf.close();
	return true;
}

bool MStore::loadMeshletStorageFile(MeshFile* mfile)
{
	// open meshlet file for read:
	// concatenate mesh name with .meshlet extension
	string fileName = mfile->filename + ".meshlet";
	string meshFile = engine->files.findFile(fileName, FileCategory::MESH, false, false);
	if (meshFile.empty()) {
		Log("ERROR: Meshlet file not found for mesh " << mfile->filename << endl);
		return false;
	}
	vector<byte> file_buffer;
	engine->files.readFile(fileName, file_buffer, FileCategory::MESH);
	const char fileType[16] = "SPMESHLETFILEv1";
	// check file_buffer for correct header:
	if (file_buffer.size() < 16) {
		Log("ERROR: Meshlet file too small for mesh " << mfile->filename << endl);
		return false;
	}
	if (memcmp(file_buffer.data(), fileType, 16) != 0) {
		Log("ERROR: Meshlet file has incorrect header for mesh " << mfile->filename << endl);
		return false;
	}
	size_t offset = 16;
	// check number of meshlet data sets
	uint32_t numMeshesInCollection = mfile->allMeshes.size();
	uint32_t numMeshesFromeFile;
	memcpy(&numMeshesFromeFile, file_buffer.data() + offset, sizeof(numMeshesFromeFile));
	offset += sizeof(numMeshesFromeFile);
	assert(numMeshesInCollection == numMeshesFromeFile);

	for (MeshFileEntry& mfe : mfile->allMeshes) {
		const GPUMeshInfo* meshInfo = getGPUMeshInfo(mfe.meshIndex);
		MeshInfoMetadata* meshMetadata = getMeshMetadata(mfe.meshIndex);
		// read meshlet buffer sizes:
		MeshletStorageData meshletData;
		if (file_buffer.size() < offset + sizeof(MeshletStorageData)) {
			Log("ERROR: Meshlet file too small for mesh " << mfe.name << endl);
			return false;
		}
		memcpy(&meshletData, file_buffer.data() + offset, sizeof(MeshletStorageData));
		offset += sizeof(MeshletStorageData);
		if (meshletData.numMeshlets == 0 || meshletData.numGlobalIndices == 0 || meshletData.numLocalIndices == 0) {
			Log("ERROR: Meshlet file has zero sizes for mesh " << mfe.name << endl);
			return false;
		}
		// resize mesh buffers:
		meshMetadata->outMeshletDesc.resize(meshletData.numMeshlets);
		meshMetadata->outLocalIndexPrimitivesBuffer.resize(meshletData.numLocalIndices);
		meshMetadata->outGlobalIndexBuffer.resize(meshletData.numGlobalIndices);
		size_t expectedSize = offset + sizeof(PBRShader::PackedMeshletDesc) * meshletData.numMeshlets
			+ sizeof(uint8_t) * meshletData.numLocalIndices
			+ sizeof(uint32_t) * meshletData.numGlobalIndices;
		if (file_buffer.size() < expectedSize) {
			Log("ERROR: Meshlet file too small for mesh " << mfe.name << endl);
			return false;
		}
		// read meshlet descriptors:
		memcpy(meshMetadata->outMeshletDesc.data(), file_buffer.data() + offset, sizeof(PBRShader::PackedMeshletDesc) * meshletData.numMeshlets);
		offset += sizeof(PBRShader::PackedMeshletDesc) * meshletData.numMeshlets;
		// read local index buffer:
		memcpy(meshMetadata->outLocalIndexPrimitivesBuffer.data(), file_buffer.data() + offset, sizeof(uint8_t) * meshletData.numLocalIndices);
		offset += sizeof(uint8_t) * meshletData.numLocalIndices;
		// read global index buffer:
		memcpy(meshMetadata->outGlobalIndexBuffer.data(), file_buffer.data() + offset, sizeof(uint32_t) * meshletData.numGlobalIndices);
		offset += sizeof(uint32_t) * meshletData.numGlobalIndices;
		meshMetadata->meshletStorageFileFound = true;
	}

	return true;
}

bool MStore::checkMeshletDataAvailable(MeshFile* meshFile)
{
	for (size_t i = 0; i < meshFile->allMeshes.size(); ++i) {
		MeshInfoIndex meshIndex = meshFile->allMeshes[i].meshIndex;
		MeshInfoMetadata* meshMetadata = engine->mstore.getMeshMetadata(meshIndex);
		if (!meshMetadata->hasMeshlets()) {
            Log("WARNING: Meshlet data not available for mesh " << meshMetadata->name << " in mesh file " << meshFile->filename << endl);
            return false;
		}
	}
	return true;
}

void MStore::getBoundingBox(BoundingBox& box, GPUMeshInfo& meshInfo)
{
    auto meta = getMeshMetadata(meshInfo.index);

	if (meta->boundingBoxAlreadySet) {
		box = meshInfo.boundingBox;
		return;
	}
	// iterate through vertices and find min/max:
	for (auto& v : meta->vertices) {
		if (v.pos.x < box.min.x) box.min.x = v.pos.x;
		if (v.pos.y < box.min.y) box.min.y = v.pos.y;
		if (v.pos.z < box.min.z) box.min.z = v.pos.z;
		if (v.pos.x > box.max.x) box.max.x = v.pos.x;
		if (v.pos.y > box.max.y) box.max.y = v.pos.y;
		if (v.pos.z > box.max.z) box.max.z = v.pos.z;
	}
	meshInfo.boundingBox = box;
	meta->boundingBoxAlreadySet = true;
}

void MStore::getBoundingBoxWorld(SceneObject* obj, BoundingBox& box)
{
	GPUModel* model = getGPUModel(obj);
    GPUMeshInfo* meshInfo = getGPUMeshInfo(model->meshNumber);
    if (!MathHelper::isValidMatrix(model->model)) {
        Error("MStore::getBoundingBoxWorld: Invalid model matrix for model " + std::to_string(model->meshNumber.asSize()));
        return;
    }

	// get BB in raw object coords:
	getBoundingBox(box, *meshInfo);
	// get BB in world coords:
	vec4 bbMinWorld = model->model * vec4(box.min, 1.0);
	vec4 bbMaxWorld = model->model * vec4(box.max, 1.0);
	box.min = vec3(bbMinWorld) / bbMinWorld.w;
	box.max = vec3(bbMaxWorld) / bbMaxWorld.w;
}

bool MStore::checkBoundingBoxPlausibility(MeshInfoIndex meshIndex)
{
    GPUMeshInfo* mi = getGPUMeshInfo(meshIndex);
	getBoundingBox(mi->boundingBox, *mi);
	string id = std::to_string(meshIndex.asSize());
	//Log("Bounding box for mesh " << id << ": Min(" << mi->boundingBox.min.x << ", " << mi->boundingBox.min.y << ", " << mi->boundingBox.min.z << "), Max(" << mi->boundingBox.max.x << ", " << mi->boundingBox.max.y << ", " << mi->boundingBox.max.z << ")\n");
	// check positive size:
	vec3 size = mi->boundingBox.max - mi->boundingBox.min;
	bool ret = true;
	if (size.x < 0 || size.y < 0 || size.z < 0) {
		Log("ERROR: Inverted bounding box for mesh " << id << endl);
		ret = false;
	}
    // anything below 1 mm is suspicious, but allow for flat objects (e.g., a plane)
	if (size.x < 0.001f || size.y < 0.001f || size.z < 0.001f) {
        // allow for flat objects, but log a warning
		if (length(size) > 0.001f && (size.x == 0 || size.y == 0 || size.z == 0)) {
			Log("WARNING: Flat bounding box for mesh " << id << ": Size(" << size.x << ", " << size.y << ", " << size.z << ")\n");
		} else {
			Log("ERROR: Very small bounding box for mesh " << id << ": Size(" << size.x << ", " << size.y << ", " << size.z << ")\n");
			ret = false;
		}
	}
	// anything above 10 km is suspicious:
	if (size.x > 20000.0f || size.y > 20000.0f || size.z > 20000.0f) {
		Log("ERROR: Very large bounding box for mesh " << id << ": Size(" << size.x << ", " << size.y << ", " << size.z << ")\n");
		ret = false;
	}
	if (ret == false) {
		Log("    bounding box error may mean vertices are off. This is the first triangle:\n");
		// get vertices for first triangle:
		logTriangleFromGlTF(0, mi);

	}
	return ret;
}

void MStore::logVertex(const PBRShader::Vertex& v)
{
	Log("Vertex: pos: " << v.pos.x << " " << v.pos.y << " " << v.pos.z
		<< ", normal: " << v.normal.x << " " << v.normal.y << " " << v.normal.z
		<< ", color: " << v.color.x << " " << v.color.y << " " << v.color.z
		<< ", uv: " << v.uv0.x << " " << v.uv0.y
		<< endl);
}

void MStore::logTriangleFromGlTF(int num, GPUMeshInfo* mesh)
{
    auto meta = getMeshMetadata(mesh->index);
	Log("Triangle " << num << ":" << endl);
	for (int i = 0; i < 3; ++i) {
		auto& v = meta->vertices[meta->indices[num * 3 + i]];
		Log("  Vertex " << i << " "); logVertex(v);
	}
}

void MStore::checkVertexDuplication(GPUMeshInfo* mesh)
{
    auto meta = getMeshMetadata(mesh->index);
	std::unordered_set<PBRShader::Vertex> uniqueVertices;
	for (auto& v : meta->vertices) {
		if (!uniqueVertices.insert(v).second) {
			// duplicate found, log v:
			//Log("duplicate vertex: "); logVertex(v);
			//logVertexIndex(v, mesh->vertices);
		}
	}
	size_t numDuplicates = meta->vertices.size() - uniqueVertices.size();
	if (numDuplicates > 0) {
		float percentage = (float)numDuplicates / (float)meta->vertices.size() * 100.0f;
		Log("WARNING: Mesh " << meta->name << " has duplicated vertices: " << numDuplicates << " (" << std::round(percentage) << "%) - you should consider cleaning up the mesh before usage." << endl);
	}
}

void MStore::aquireMeshletData(MeshFile* mfile, bool regenerateMeshletData)
{
	bool loadedFromFile = loadMeshletStorageFile(mfile);
	if (loadedFromFile) {
		return;
	}

	// not loaded - we have to regenerate meshlet data
	if (!regenerateMeshletData) {
		Log("ERROR: no meshlet file for mesh and regenerate not set - mesh is unusable: " << mfile->id << endl);
		return;
	}

	uint32_t meshletFlags = (uint32_t)MeshletFlags::MESHLET_ALG_GREEDY_DISTANCE; // | (uint32_t)MeshletFlags::MESHLET_SORT;

    // generate meshlet data for each mesh in the file:
	for (MeshFileEntry& entry : mfile->allMeshes) {
        auto meshInfo = getGPUMeshInfo(entry.meshIndex);
		calculateMeshlets(meshInfo, meshletFlags, GLEXT_MESHLET_VERTEX_COUNT, GLEXT_MESHLET_PRIMITIVE_COUNT - 1);
	}
}

void MStore::calculateMeshlets(GPUMeshInfo* mesh, uint32_t meshlet_flags, uint32_t vertexLimit, uint32_t primitiveLimit)
{
#   if defined(DEBUG)
	checkVertexDuplication(mesh);
#   endif
	assert(primitiveLimit < GLEXT_MESHLET_PRIMITIVE_COUNT); // we need one more primitive for adding the 'rest'
	assert(vertexLimit <= GLEXT_MESHLET_VERTEX_COUNT);

	//mesh->
	// min	[-0.040992 -0.046309 -0.053326]	glm::vec<3,float,0>
	// max	[0.040992 0.067943 0.132763]	glm::vec<3,float,0>
	BoundingBox box;
	getBoundingBox(box, *mesh);
	Log("bounding box min: " << box.min.x << " " << box.min.y << " " << box.min.z << endl);
	Log("bounding box max: " << box.max.x << " " << box.max.y << " " << box.max.z << endl);

	if (meshlet_flags & static_cast<uint32_t>(MeshletFlags::MESHLET_SORT)) {
		Log("WARNING: MESHLET_SORT was specified, but pre-sorting vertices is no longer available" << endl);
	}

	auto meta = getMeshMetadata(mesh->index);
	MeshletIn in{ meta->vertices, meta->indices, primitiveLimit, vertexLimit, box };
	MeshletOut out{ meta->meshletsForMesh.meshlets, meta->outMeshletDesc, meta->outLocalIndexPrimitivesBuffer, meta->outGlobalIndexBuffer };
    if (meta->meshletsForMesh.meshlets.size() > 0 || meta->outMeshletDesc.size() > 0 || meta->outLocalIndexPrimitivesBuffer.size() > 0 || meta->outGlobalIndexBuffer.size() > 0) {
		Error("Trying to regenerate meshlets that are already existing: Mesh " + string(meta->name) + string(" already has meshlet data\n"));
	}
	meta->meshletsForMesh.calculateTrianglesAndNeighbours(in);


	if (meshlet_flags & static_cast<uint32_t>(MeshletFlags::MESHLET_ALG_SIMPLE)) {
		meta->meshletsForMesh.applyMeshletAlgorithmSimple(in, out);
	}
	else if (meshlet_flags & static_cast<uint32_t>(MeshletFlags::MESHLET_ALG_GREEDY_VERT)) {
		meta->meshletsForMesh.applyMeshletAlgorithmGreedy(in, out, true);
	}
	else if (meshlet_flags & static_cast<uint32_t>(MeshletFlags::MESHLET_ALG_GREEDY_DISTANCE)) {
		meta->meshletsForMesh.applyMeshletAlgorithmGreedyDistance(in, out);
	}
	else {
		Log("WARNING: No meshlet algorithm specified, using greedy algorithm by default." << endl);
		meta->meshletsForMesh.applyMeshletAlgorithmGreedy(in, out, true);
	}
	// testing generated meshlets:
	meta->meshletsForMesh.verifyMeshletCoverage(true);
	meta->meshletsForMesh.verifyMeshletAdjacency(true);
	if (meta->meshFileIndex == UINT32_MAX) {
        Error("Mesh metadata has invalid meshFileIndex: " + string(meta->name));
	}
    auto flags = meshFiles[meta->meshFileIndex].flags;
	if (flags.hasFlag(MeshFlags::MESHLET_DEBUG_COLORS)) {
		applyDebugMeshletColorsToVertices(mesh);
		applyDebugMeshletColorsToMeshlets(mesh);
	}
	meta->meshletsForMesh.fillMeshletOutputBuffers(in, out);
	logMeshletStats(mesh);
}

void MStore::applyDebugMeshletColorsToVertices(GPUMeshInfo* mesh)
{
	auto meta = getMeshMetadata(mesh->index);
	// color the meshlets:
	int meshletCount = 0;
	static auto col = engine->util.generateColorPalette256();
	for (auto& m : meta->meshletsForMesh.meshlets) {
		auto color = col[meshletCount % 256]; // assign color from palette
		meshletCount++;
		for (auto& v : m.vertices) {
			meta->vertices[v->globalIndex].color = color; // assign color to vertices in meshlet
		}
	}
}

void MStore::applyDebugMeshletColorsToMeshlets(GPUMeshInfo* mesh)
{
	auto meta = getMeshMetadata(mesh->index);
	for (auto& m : meta->meshletsForMesh.meshlets) {
		m.debugColors = true; // mark meshlet as having debug colors
	}
}

void MStore::logMeshletStats(GPUMeshInfo* mesh)
{
	auto meta = getMeshMetadata(mesh->index);
	assert(meta->meshletsForMesh.meshlets.size() > 0);
	Log("Meshlet stats for mesh " << meta->name << endl);
	Log("  Meshlets: " << meta->meshletsForMesh.meshlets.size() << endl);
	//Log("  MeshletOld descriptors: " << meta->outMeshletDesc.size() << endl);
	//Log("  MeshletOld triangles: " << mesh->meshlets.size() * 12 << endl); // each meshlet has 12 triangles
	int localIndexCount = 0; // count indices used for all meshlets
	int avgVertsPerMeshlet = 0;
	int avgPrimsPerMeshlet = 0;

	for (auto& m : meta->meshletsForMesh.meshlets) {
		localIndexCount += m.verticesIndices.size();
		avgPrimsPerMeshlet += m.triangles.size();
		avgVertsPerMeshlet += m.vertices.size();
		assert(m.vertices.size() <= 256); // we limit the number of vertices per meshlet to 256
	}
	avgPrimsPerMeshlet /= meta->meshletsForMesh.meshlets.size();
	avgVertsPerMeshlet /= meta->meshletsForMesh.meshlets.size();
	Log("  Average Meshlet verts / triangles: " << avgVertsPerMeshlet << " / " << avgPrimsPerMeshlet << endl);
	Log("  local Vertex indices (b4 greedy alg): " << meta->meshletsForMesh.indexVertexMap.size() << endl);
	Log("  local Vertex indices needed         : " << localIndexCount << endl);
	Log("  vertices: " << meta->meshletsForMesh.globalVertices.size() << endl);
}

void MStore::prepareGPUModels(SceneObject* obj, glm::mat4& baseTransform)
{
	glm::mat4 rotationX = glm::rotate(glm::mat4(1.0f), obj->rot.x, glm::vec3(1.0f, 0.0f, 0.0f));
	glm::mat4 rotationY = glm::rotate(glm::mat4(1.0f), obj->rot.y, glm::vec3(0.0f, 1.0f, 0.0f));
	glm::mat4 rotationZ = glm::rotate(glm::mat4(1.0f), obj->rot.z, glm::vec3(0.0f, 0.0f, 1.0f));

	glm::mat4 rotationMatrix = rotationZ * rotationY * rotationX;
	glm::mat4 trans = glm::translate(glm::mat4(1.0f), glm::vec3(obj->pos.x, obj->pos.y, obj->pos.z));
	glm::mat4 scaled = glm::scale(glm::mat4(1.0f), obj->scale);

    mat4 modelMatrix = trans * rotationMatrix * scaled * baseTransform;

	ModelIndex mi = obj->index;
	while (mi.isValid()) {
		GPUModel* gpuModel = getGPUModel(obj, mi);
        gpuModel->model = modelMatrix;
		gpuModel->flags = meshFlagsToShaderFlags(obj->flags);
		mi = gpuModel->next;
	}
}

void MStore::getFileInfosForMesh(MeshInfoIndex meshIndex, MeshFile& meshFile, MeshFileEntry& meshFileEntry)
{
    // we have no backlink from meshIndex to meshFile, so we have to iterate through all meshFiles and their entries
    for (auto& mf : meshFiles) {
        for (auto& entry : mf.allMeshes) {
            if (entry.meshIndex == meshIndex) {
                meshFile = mf;
                meshFileEntry = entry;
                return;
            }
        }
    }
    Error("MStore::getFileInfosForMesh: Mesh index not found: " + std::to_string(meshIndex.asSize()));
}

void MStore::debugGraphics(FrameResources& fr, bool drawBoundingBox, bool drawVertices, bool drawNormals, bool drawMeshletBoundingBoxes, glm::vec4 colorVertices, glm::vec4 colorNormal, glm::vec4 colorBoxes, float normalLineLength)
{
    // iterate through all moving objects:
	for (int i = 0; i < getMovingSceneObjectCount(); i++) {
		SceneObject* so = getMovingSceneObject(i);
		if (so->flags.hasFlag(MeshFlags::RENDER_DISABLE)) continue; // skip disabled objects
		debugGraphicsObject(so, fr, drawBoundingBox, drawVertices, drawNormals, drawMeshletBoundingBoxes, colorVertices, colorNormal, colorBoxes, normalLineLength);
	}
	for (int i = 0; i < getSceneObjectCount(); i++) {
		SceneObject* so = getSceneObject(i);
		if (so->flags.hasFlag(MeshFlags::RENDER_DISABLE)) continue; // skip disabled objects
		debugGraphicsObject(so, fr, drawBoundingBox, drawVertices, drawNormals, drawMeshletBoundingBoxes, colorVertices, colorNormal, colorBoxes, normalLineLength);
	}
}

void MStore::debugGraphicsPrimitive(GPUModel* gpuModel, MeshInfoMetadata* meta, FrameResources& fr, bool drawBoundingBox, bool drawVertices, bool drawNormals, bool drawMeshletBoundingBoxes, glm::vec4 colorVertices, glm::vec4 colorNormal, glm::vec4 colorBoxes, float normalLineLength)
{
	// get access to line shader
	auto& lineShader = engine->shaders.lineShader;
	if (!lineShader.enabled) return;

	LineDef l;
	vector<LineDef> addLines;
	GPUMeshInfo* meshInfo = getGPUMeshInfo(gpuModel->meshNumber);
	if (drawVertices) {
		for (long i = 0; i < meta->indices.size(); i += 3) {
			l.color = colorVertices;
			auto& v0 = meta->vertices[meta->indices[i + 0]];
			auto& v1 = meta->vertices[meta->indices[i + 1]];
			auto& v2 = meta->vertices[meta->indices[i + 2]];
			vec3 p0 = vec3(gpuModel->model * vec4(v0.pos, 1.0f));
			vec3 p1 = vec3(gpuModel->model * vec4(v1.pos, 1.0f));
			vec3 p2 = vec3(gpuModel->model * vec4(v2.pos, 1.0f));
			l.start = p0;
			l.end = p1;
			addLines.push_back(l);
			l.start = p1;
			l.end = p2;
			addLines.push_back(l);
			l.start = p2;
			l.end = p0;
			addLines.push_back(l);
		}
	}
	if (drawBoundingBox) {
		BoundingBox box;
		// get BB in raw object coords:
		getBoundingBox(box, *meshInfo);
		BoundingBoxCorners boundingBoxCorners;
		Util::drawBoundingBox(addLines, box, boundingBoxCorners, gpuModel->model, colorBoxes);
	}
	if (drawMeshletBoundingBoxes) {
		for (auto& packed : meta->outMeshletDesc) {
			BoundingBoxCorners bbcorners;
			uint64_t bb = packed.getBoundingBox();
			BoundingBox meshletBB;
			BoundingBox objectBB;
			getBoundingBox(objectBB, *meshInfo);
			Util::unpackBoundingBox48(bb, meshletBB, objectBB);
			Util::drawBoundingBox(addLines, meshletBB, bbcorners, gpuModel->model, colorBoxes);
		}
	}
	if (drawNormals) {
		for (auto& v : meta->vertices) {
			l.color = colorNormal;
			vec3 p0 = vec3(gpuModel->model * vec4(v.pos, 1.0f));
			vec3 p1 = vec3(gpuModel->model * vec4(v.pos + v.normal * normalLineLength, 1.0f));
			l.start = p0;
			l.end = p1;
			addLines.push_back(l);
		}
	}
	lineShader.addOneTime(addLines, fr);
}

void MStore::debugGraphicsObject(SceneObject* so, FrameResources& fr, bool drawBoundingBox, bool drawVertices, bool drawNormals, bool drawMeshletBoundingBoxes, glm::vec4 colorVertices, glm::vec4 colorNormal, glm::vec4 colorBoxes, float normalLineLength)
{

	glm::mat4 base(1.0f);
	prepareGPUModels(so, base);
	ModelIndex mi = so->index;
	while (mi.isValid()) {
		GPUModel* gpuModel = getGPUModel(so, mi);//getGPUMovingModel(mi);
		if (!(gpuModel->flags & PBRShader::MODEL_RENDER_FLAG_DISABLE)) {
			GPUMeshInfo* meshInfo = getGPUMeshInfo(gpuModel->meshNumber);
			MeshInfoMetadata* meta = getMeshMetadata(meshInfo->index);
			GPUModel transformed = *gpuModel;
			transformed.model *= meshInfo->baseTransform;
			debugGraphicsPrimitive(&transformed, meta, fr, drawBoundingBox, drawVertices, drawNormals, drawMeshletBoundingBoxes, colorVertices, colorNormal, colorBoxes, normalLineLength);
		}
		mi = gpuModel->next;
	}
}

void MStore::loadMeshCylinder(std::string id, MeshFlagsCollection flags, std::string baseColorTextureId, bool produceCrack, int segments, int heightDivs, float radius, float height)
{
	MeshInfoMetadata meshInfo;
	meshInfo.name = id;
    flags.setFlag(MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER); // always flip winding order for cylinder mesh

	Util::GenerateCylinderMesh(segments, heightDivs, radius, height, meshInfo.vertices, meshInfo.indices, produceCrack);

	if (flags.hasFlag(MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER)) {
		// Flip winding order
		for (size_t i = 0; i < meshInfo.indices.size(); i += 3) {
			std::swap(meshInfo.indices[i], meshInfo.indices[i + 2]);
		}
	}
    createMeshFromVertsAndIndices(id, meshInfo.vertices, meshInfo.indices, flags, baseColorTextureId);
    validateMeshFile(id);
	//// Set all default material values
	//setDefaultMaterial(meshInfo.material);

	//// Assign base color texture if provided
	//if (!baseColorTextureId.empty()) {
	//	meshInfo.baseColorTexture = engine->textureStore.getTexture(baseColorTextureId);
	//	if (!meshInfo.baseColorTexture) {
	//		Log("WARNING: Could not find base color texture with id: " << baseColorTextureId << endl);
	//	}
	//}

	//meshInfo.available = true;
	//meshInfo.collectionStoreIndex = initMeshCollection(id, flags)->index;
	//meshes[id] = std::move(meshInfo);
	//if (flags.hasFlag(MeshFlags::MESHLET_GENERATE)) {
	//	aquireMeshletData(id, id, true);
	//}
	//else {
	//	aquireMeshletData(id, id);
	//}
}

void MStore::debugListMeshes()
{
	uint32_t meshcount = engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos);
	for (int i = 0; i < meshcount; i++) {
		GPUMeshInfo* meshInfo = getGPUMeshInfo(static_cast<MeshInfoIndex>(i));
        MeshInfoMetadata* meta = getMeshMetadata(static_cast<MeshInfoIndex>(i));
        Log("Mesh " << i << ": " << meta->name << ", vertices: " << meta->vertices.size() << ", indices: " << meta->indices.size() << ", meshlets: " << meta->meshletsForMesh.meshlets.size()
			<< ", material: " << meshInfo->material.asSize() << endl);
	}
}

void MStore::debugStationaryModels() {
	int usedModelCount = getUsedStationaryModelCount();
	for (int i = 0; i < usedModelCount; ++i) {
		GPUModel* model = getGPUModel(ModelIndex{ static_cast<uint32_t>(i) });
		Log("GPUModel[" << i << "]: meshIndex=" << model->meshNumber.asSize() << ", flags=" << model->flags << std::endl);
	}
}

