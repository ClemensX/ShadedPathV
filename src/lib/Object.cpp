#include "mainheader.h"

using namespace std;
using namespace glm;


// simple id, only letters, numbers and underscore
static bool ok_meshid_short_format(const std::string& nom) {
	static const std::regex re{ "^[a-zA-Z][a-zA-Z0-9_]+$" };
	return std::regex_match(nom, re);
}

// long id in format name.number
static bool ok_meshid_long_format(const std::string& nom) {
	static const std::regex re{ "^[a-zA-Z][a-zA-Z0-9_]+([.][0-9]+)?$" };
	return std::regex_match(nom, re);
}

void MeshInfo::getBoundingBox(BoundingBox& box)
{
	if (boundingBoxAlreadySet) {
		box = boundingBox;
		return;
	}
	// iterate through vertices and find min/max:
	for (auto& v : this->vertices) {
		if (v.pos.x < box.min.x) box.min.x = v.pos.x;
		if (v.pos.y < box.min.y) box.min.y = v.pos.y;
		if (v.pos.z < box.min.z) box.min.z = v.pos.z;
		if (v.pos.x > box.max.x) box.max.x = v.pos.x;
		if (v.pos.y > box.max.y) box.max.y = v.pos.y;
		if (v.pos.z > box.max.z) box.max.z = v.pos.z;
	}
	boundingBox = box;
	boundingBoxAlreadySet = true;
}

void MeshletsForMesh::verifyGlobalAdjacencyLog(bool runO2BigTest) const
{
    verifyGlobalAdjacency(runO2BigTest, true);
}

bool MeshletsForMesh::verifyGlobalAdjacency(bool runO2BigTest, bool doLog) const
{
    bool ret = true;
	for (int i = 0; i < globalVertices.size(); i++) {
		auto& v = globalVertices[i];
		if (v.usedInTriangle) {
			for (int j = 0; j < v.neighbourTriangles.size(); j++) {
                int neighbourTriangleIndex = v.neighbourTriangles[j];
                // check symmetry: each neighbour triangle should have this vertex in its vertex list
                const GlobalMeshletTriangle& neighbourTriangle = globalTriangles[neighbourTriangleIndex];
                if (!neighbourTriangle.hasVertex(i)) {
                    if (doLog) Log("ERROR: verifyAdjacency: Vertex " << i << " is not reciprocated by neighbour triangle " << neighbourTriangleIndex << std::endl);
                    ret = false;
                }
            }
		}
	}
    // O^2 algorithm to verify adjacency: go through all vertices and check every triangle's vertices for a match
	if (runO2BigTest) {
		for (int i = 0; i < globalVertices.size(); i++) {
			const auto& v = globalVertices[i];
			for (int j = 0; j < globalTriangles.size(); j++) {
				const auto& t = globalTriangles[j];
				if (t.hasVertex(i)) { // v is part of the triangle
					// check if the found triangle is in v's neighbourTriangles
					if (!v.hasNeighbourTriangle(j)) {
						if (doLog) Log("ERROR: verifyAdjacency: Vertex " << i << " is in triangle " << j << " but that triangle is not in its neighbourTriangles." << std::endl);
                        ret = false;
					}
				}
			}
		}
	}
    // check that all vertices are covered by neighbours:
	for (int i = 0; i < globalVertices.size(); i++) {
		const auto& v = globalVertices[i];
		if (v.neighbourTriangles.size() == 0) {
			if (doLog) Log("ERROR: verifyAdjacency: Vertex " << i << " has no neighbour triangles." << std::endl);
            ret = false;
		}
	}
	return ret;
}

void MeshletsForMesh::calculateTrianglesAndNeighbours(MeshletIn& in)
{
	// Neighbour relation:
    // vertices: all triangles that use this vertex are stored in neighbourTriangles
    // triangles: all triangles that have at least one vertex in common with this triangle are stored in neighbourTriangles
	globalTriangles.resize(in.indices.size() / 3);
	globalVertices.resize(in.vertices.size());
	// create triangle list and
	// add all triangles a vertex belongs to to the vertex neighbours
	for (uint32_t i = 0; i < globalTriangles.size(); i++) {
        GlobalMeshletTriangle* t = &globalTriangles[i];
		for (uint32_t j = 0; j < 3; j++) {
			// fill triangle with vertex indices
            uint32_t vertexIndex = in.indices[i * 3 + j];
			t->indices[j] = vertexIndex;
            // if we find another triangle with the same vertex, we add it's other vertices to the neighbours
            auto& lookup = globalVertices[vertexIndex];
			if (lookup.usedInTriangle == false) {
                // first access to this vertex
                lookup.usedInTriangle = true;
                lookup.globalIndex = vertexIndex;
                lookup.neighbourTriangles.push_back(i);
			} else {
				// vertex already used, add triangle to neighbours
                lookup.neighbourTriangles.push_back(i);
            }
        }
    }
	Log("triangles created: " << globalTriangles.size() << endl);
    // now for the triangles: go through all vertices of each triangle and add all their neighbours to triangle neighbour list
	for (uint32_t tri_index = 0; tri_index < globalTriangles.size(); tri_index++) {
		auto& tri = globalTriangles[tri_index];
		for (uint32_t j = 0; j < 3; j++) {
            auto& v = globalVertices[tri.indices[j]];
			for (auto& neighbourTriangleIndex : v.neighbourTriangles) {
                if (neighbourTriangleIndex == tri_index) continue; // do not add self as neighbour
				if (!tri.hasNeighbourTriangle(neighbourTriangleIndex)) {
					// add triangle to neighbourTriangles of this triangle
					tri.neighbours.push_back(neighbourTriangleIndex);
                }
			}
        }
	}

    verifyGlobalAdjacency();
}

void MeshletsForMesh::applyMeshletAlgorithmSimple(MeshletIn& in, MeshletOut& out, int numTrianglesPerMeshlet)
{
	Log("Meshlet algorithm simple started for " << in.vertices.size() << " vertices and " << in.indices.size() << " indices" << std::endl);
	// assert that we have an indices consistent with triangle layout (must be multiple of 3)
	assert(in.indices.size() % 3 == 0);

	if (numTrianglesPerMeshlet == 0) {
        // fill as many triangles as possible into each meshlet
		uint32_t triPos = 0; // current position in global triangle vector
		while (triPos < globalTriangles.size()) {
			Meshlet m(this, in.primitiveLimit, in.vertexLimit);
			while (triPos < globalTriangles.size() && m.canInsertTriangle(globalTriangles[triPos])) {
				m.insertTriangle(globalTriangles[triPos]);
				triPos++;
			}
			out.meshlets.push_back(m);
		}
	} else {
		uint32_t triPos = 0; // current position in global triangle vector
		while (triPos < globalTriangles.size()) {
			Meshlet m(this, in.primitiveLimit, in.vertexLimit);
			for (int i = 0; i < numTrianglesPerMeshlet; i++) {
				if (triPos >= globalTriangles.size()) continue;
				m.insertTriangle(globalTriangles[triPos]);
				triPos++;
			}
			out.meshlets.push_back(m);
		}
	}
}

void MeshletsForMesh::applyMeshletAlgorithmGreedy(MeshletIn& in, MeshletOut& out, bool squeeze, bool useNearestNeighbour)
{
	Log("Meshlet algorithm greedy started for " << in.vertices.size() << " vertices and " << in.indices.size() << " indices" << std::endl);
	std::queue<GlobalMeshletVertex*> queue;
	std::unordered_map<uint32_t, unsigned char> used;
	Meshlet m(this, in.primitiveLimit, in.vertexLimit);
	for (auto& vertex : this->globalVertices) {
		if (vertex.usedInMeshlet) continue;
		queue.push(&vertex);
		while (!queue.empty()) {
			auto* curVertex = queue.front();
            queue.pop();
			auto& neighbours = curVertex->neighbourTriangles;
			if (useNearestNeighbour) {
				// sort neighbours by distance to current vertex
				sortNeighboursByDistance(in, curVertex, neighbours);
            }
			for (auto triangleIndex : neighbours) {
				Log("Processing triangle " << triangleIndex << " for vertex " << curVertex->globalIndex << std::endl);
				auto& triangle = this->globalTriangles[triangleIndex];
				if (triangle.usedInMeshlet) continue;
				for (auto idx : triangle.indices) {
                    //Log("  process vertex " << idx << " of triangle index " << triangleIndex << std::endl);
                    auto& vert = this->globalVertices[idx];
					if (!vert.usedInMeshlet) {
                        queue.push(&vert);
					}
				}
				if (!m.canInsertTriangle(triangle)) {
					if (squeeze && m.triangles.size() < in.primitiveLimit) {
                        // try to find triangles that only use already included vertices
                        vector<uint32_t> borderTriangleIndices; // indices into this->globalTriangles
						calcMeshletBorder(borderTriangleIndices, m);
						for (auto borderTriangleIndex : borderTriangleIndices) {
							auto& borderTriangle = this->globalTriangles[borderTriangleIndex];
							if (m.canInsertTriangle(borderTriangle)) {
								//Log("Squeeze triangle " << borderTriangleIndex << " into meshlet." << endl);
								borderTriangle.usedInMeshlet = true;
								m.insertTriangle(borderTriangle);
								// mark triangle as used in meshlet
							}
                        }
					}
					// meshlet full
                    queue.push(curVertex); // reinsert current vertex to continue with it in the next meshlet
					out.meshlets.push_back(m);
					m.reset();
				}
                // before inserting, mark the triangles and its vertices as being used in a meshlet
                triangle.usedInMeshlet = true;
                m.insertTriangle(triangle);
				//Log("Insert triangle " << triangleIndex << endl);
			}
            // after processing all triangles for this vertex, mark it as used in a meshlet
            curVertex->usedInMeshlet = true;
		}
	}
    // we have to push the (non full) last meshlet if it has triangles in it
	if (m.triangles.size() > 0) {
		out.meshlets.push_back(m);
	}
}

void insertTriangle(MeshletsForMesh& m4m, Meshlet& m, uint32_t triIndex) {
	GlobalMeshletTriangle& tri = m4m.globalTriangles[triIndex];
	tri.usedInMeshlet = true;
	m.insertTriangle(tri);
	// recalc center
	m.center = vec3(0.0f);
	for (auto& t : m.triangles) {
		m.center += t.globalTriangle->centroid;
	}
	m.center /= static_cast<float>(m.triangles.size());
}

void addTriangle(MeshletsForMesh& m4m, MeshletOut& out, Meshlet& m, uint32_t triIndex) {
	GlobalMeshletTriangle& tri = m4m.globalTriangles[triIndex];
	if (m.canInsertTriangle(tri)) {
		insertTriangle(m4m, m, triIndex);
	} else {
		//finished = true; // no more triangles to insert
		out.meshlets.push_back(m);
		m.reset();
		insertTriangle(m4m, m, triIndex);
	}
}

uint32_t findNextTriangle(MeshletsForMesh& m4m, Meshlet& m, bool& finished) {
	vector<uint32_t> borderTriangleIndices; // indices into this->globalTriangles
	m4m.calcMeshletBorder(borderTriangleIndices, m);
    float bestDistance = std::numeric_limits<float>::max();
    finished = true; // assume we are done
	uint32_t nextTriangleIndex = 0;
	for (auto borderTriangleIndex : borderTriangleIndices) {
		auto& borderTriangle = m4m.globalTriangles[borderTriangleIndex];
		if (borderTriangle.usedInMeshlet) continue; // already in meshlet
		// calculate distance from current meshlet center to triangle centroid
		float distance = glm::length(m.center - borderTriangle.centroid);
		if (distance < bestDistance) {
			bestDistance = distance;
			nextTriangleIndex = borderTriangleIndex; // found a better triangle
            finished = false; // we found a triangle to insert
		}
    }
    return nextTriangleIndex;
}

// find nearest unfinished vertex to meshlet center
GlobalMeshletVertex* findNextVertexNearestToMeshletCenter(std::unordered_map<uint32_t, GlobalMeshletVertex*>& verticesMap, MeshletsForMesh& m4m, Meshlet& m, const MeshletIn& in) {
	// return first vertex on first call:
	if (verticesMap.size() == m4m.globalVertices.size()) {
		return &m4m.globalVertices[0];
	}
	std::vector<uint32_t> borderVerticesIndices; // indices into this->globalVertices
	m4m.calcMeshletBorder(verticesMap, borderVerticesIndices, m);
	// find nearest vertex to current meshlet center:
	float bestDistance = std::numeric_limits<float>::max();
	GlobalMeshletVertex* nextVertex = nullptr;
	for (auto borderVertexIndex : borderVerticesIndices) {
		GlobalMeshletVertex* borderVertex = &m4m.globalVertices[borderVertexIndex];
		// calculate distance from current meshlet center to vertex position
		float distance = glm::length(m.center - in.vertices[borderVertexIndex].pos);
		if (distance < bestDistance) {
			bestDistance = distance;
			nextVertex = borderVertex; // found a better vertex
		}
	}
	return nextVertex;
}

// find nearest unfinished vertex relative to first meshlet vertex
GlobalMeshletVertex* findNextVertexNearestToMeshletStart(std::unordered_map<uint32_t, GlobalMeshletVertex*>& verticesMap, MeshletsForMesh& m4m, Meshlet& m, const MeshletIn& in) {
	// return first vertex on first call:
	if (verticesMap.size() == m4m.globalVertices.size()) {
		return &m4m.globalVertices[0];
	}
	if (m.vertices.size() == 0) {
		Log("ERROR: findNextVertexNearestToMeshletStart called with empty meshlet!" << std::endl);
	}
	vec3 startPos = in.vertices[m.vertices[0]->globalIndex].pos;
	std::vector<uint32_t> borderVerticesIndices; // indices into this->globalVertices
	m4m.calcMeshletBorder(verticesMap, borderVerticesIndices, m);
	// find nearest vertex to current meshlet center:
	float bestDistance = std::numeric_limits<float>::max();
	GlobalMeshletVertex* nextVertex = nullptr;
	for (auto borderVertexIndex : borderVerticesIndices) {
		GlobalMeshletVertex* borderVertex = &m4m.globalVertices[borderVertexIndex];
		// calculate distance from current meshlet center to vertex position
		float distance = glm::length(startPos - in.vertices[borderVertexIndex].pos);
		if (distance < bestDistance) {
			bestDistance = distance;
			nextVertex = borderVertex; // found a better vertex
		}
	}
	return nextVertex;
}

// find nearest unfinished vertex relative to first meshlet vertex, not using border
GlobalMeshletVertex* findNextVertexNearestToMeshletStartNoBorder(std::unordered_map<uint32_t, GlobalMeshletVertex*>& verticesMap, MeshletsForMesh& m4m, Meshlet& m, const MeshletIn& in) {
	// return first vertex on first call:
	if (verticesMap.size() == m4m.globalVertices.size()) {
		return &m4m.globalVertices[0];
	}
	if (m.vertices.size() == 0) {
		Log("ERROR: findNextVertexNearestToMeshletStart called with empty meshlet!" << std::endl);
	}
	vec3 startPos = in.vertices[m.vertices[0]->globalIndex].pos;
	// find nearest vertex to current meshlet center:
	float bestDistance = std::numeric_limits<float>::max();
	GlobalMeshletVertex* nextVertex = nullptr;
	for (auto vertexMapEntry: verticesMap) {
        uint32_t unfinishedVertexIndex = vertexMapEntry.first;
		GlobalMeshletVertex* borderVertex = &m4m.globalVertices[unfinishedVertexIndex];
		// calculate distance from current meshlet center to vertex position
		float distance = glm::length(startPos - in.vertices[unfinishedVertexIndex].pos);
		if (distance < bestDistance) {
			bestDistance = distance;
			nextVertex = borderVertex; // found a better vertex
		}
	}
	return nextVertex;
}

void MeshletsForMesh::applyMeshletAlgorithmGreedyDistance(MeshletIn& in, MeshletOut& out)
{
	Log("Meshlet algorithm GREEDY DISTANCE started for " << in.vertices.size() << " vertices and " << in.indices.size() << " indices" << std::endl);
	/*
    * sketch of algorithm:
	* 
    * if not all vertices used: choose nearest unused vertex v
    *     put v to queue
    *     while queue not empty
    *         if v finished: continue
	*             trilist = sorted nearest triangles using v
    *         while trilist not empty
    *             choose nearest unfinished triangle t of v and add to meshlet
	*             add unfishied vertices of t to queue
    *             mark finished vertices
    *         
	*/
	std::unordered_map<uint32_t, GlobalMeshletVertex*> verticesMap;
	// fill vertices map with pointers to all vertices
	for (auto& v : globalVertices) {
		verticesMap[v.globalIndex] = &v;
	}
	std::vector<glm::vec3> positions;
	for (const auto& v : in.vertices) positions.push_back(v.pos);
	KDTree3D tree(positions);
	Meshlet m(this, in.primitiveLimit, in.vertexLimit);
	GlobalMeshletVertex* curVertex = nullptr;
	// start with first vertex:
	curVertex = &this->globalVertices[0];
	while (curVertex != nullptr) {
		if (verticesMap.size() % 10000 == 0) {
			Log("  applyMeshletAlgorithmGreedyDistance: still " << verticesMap.size() << " unfinished vertices." << std::endl);
		}
		//vec3 queryPos = in.vertices[curVertex->globalIndex].pos;
		for (auto triIndex : curVertex->neighbourTriangles) {
			if (globalTriangles[triIndex].usedInMeshlet) continue; // already in meshlet
			addTriangle(*this, out, m, triIndex);
		}
		// mark vertex as finished
		curVertex->usedInMeshlet = true;
		verticesMap.erase(curVertex->globalIndex);
		tree.markUsed(curVertex->globalIndex);

		// find next vertex at borders
		curVertex = findNextVertexNearestToMeshletStart(verticesMap, *this, m, in);
		if (curVertex != nullptr) continue; // found a border vertex

		// find next nearest unused vertex
		vec3 startPos = in.vertices[m.vertices[0]->globalIndex].pos;
		uint32_t idx = tree.nearestUnused(startPos);
		if (idx != std::numeric_limits<uint32_t>::max()) {
			// Use idx as the next vertex
			curVertex = &this->globalVertices[idx];
		}
		else {
			curVertex = nullptr; // we are done
		}
	}
	if (m.triangles.size() > 0) {
		out.meshlets.push_back(m);
	}
}

void MeshletsForMesh::sortNeighboursByDistance(MeshletIn& in, GlobalMeshletVertex* vertex, std::vector<uint32_t>& neighbours)
{
	std::sort(neighbours.begin(), neighbours.end(),
		[in,vertex,this](uint32_t a, uint32_t b) {
            //Log("Sorting neighbours by distance from vertex: " << vertex->globalIndex << a << " vs " << b << std::endl);
            auto vIndex = vertex->globalIndex;
            auto& v = in.vertices[vIndex];
			//MeshStore::logVertex(v);
            auto& a0pos = in.vertices[this->globalTriangles[a].indices[0]].pos;
            auto& a1pos = in.vertices[this->globalTriangles[a].indices[1]].pos;
            auto& a2pos = in.vertices[this->globalTriangles[a].indices[2]].pos;
			glm::vec3 centroidA = (a0pos + a1pos + a2pos) / 3.0f;
			auto& b0pos = in.vertices[this->globalTriangles[b].indices[0]].pos;
			auto& b1pos = in.vertices[this->globalTriangles[b].indices[1]].pos;
            auto& b2pos = in.vertices[this->globalTriangles[b].indices[2]].pos;
            glm::vec3 centroidB = (b0pos + b1pos + b2pos) / 3.0f;
            // calculate distance from vertex to triangle centroids
			float distanceA = glm::length(v.pos - centroidA);
            float distanceB = glm::length(v.pos - centroidB);

			return distanceA < distanceB;
		});
	Log("Sorted neighbours for vertex " << vertex->globalIndex << ": " << endl);
	for (auto n : neighbours) {
		uint32_t i0 = this->globalTriangles[n].indices[0];
		uint32_t i1 = this->globalTriangles[n].indices[1];
		uint32_t i2 = this->globalTriangles[n].indices[2];
		auto& a0pos = in.vertices[i0].pos;
		auto& a1pos = in.vertices[i1].pos;
		auto& a2pos = in.vertices[i2].pos;
		glm::vec3 centroidA = (a0pos + a1pos + a2pos) / 3.0f;
		float distanceA = glm::length(in.vertices[vertex->globalIndex].pos - centroidA);
		Log("tri " << i0 << " " << i1 << " " << i2 << " distance: " << distanceA << endl);
	}
}

void MeshletsForMesh::calcMeshletBorder(vector<uint32_t>& borderTriangleIndices, Meshlet& m)
{
    borderTriangleIndices.clear();
	// iterate through all vertices inside the meshlet and add neighbour triangles not already in
	for (auto& v : m.vertices) {
		//Log("Vertex " << v->globalIndex << " has " << v->neighbourTriangles.size() << " neighbour triangles." << endl);
		for (auto triangleIndex : v->neighbourTriangles) {
			auto& triangle = globalTriangles[triangleIndex];
			if (triangle.usedInMeshlet) continue; // already in meshlet
			// check if triangle is already in borderTriangleIndices
			if (std::find(borderTriangleIndices.begin(), borderTriangleIndices.end(), triangleIndex) == borderTriangleIndices.end()) {
				borderTriangleIndices.push_back(triangleIndex);
			}
		}
    }
}

void MeshletsForMesh::calcMeshletBorder(std::unordered_map<uint32_t, GlobalMeshletVertex*>& verticesMap, std::vector<uint32_t>& borderVerticesIndices, Meshlet& m)
{
	borderVerticesIndices.clear();
	// iterate through all vertices inside the meshlet and add all unfinished vertices
	for (auto& v : m.vertices) {
		//Log("Vertex " << v->globalIndex << " has " << v->neighbourTriangles.size() << " neighbour triangles." << endl);
        if (verticesMap.find(v->globalIndex) != verticesMap.end()) { // TODO maybe using flag 'used_in_meshlet' is enough?
			// vertex is not yet finished
            borderVerticesIndices.push_back(v->globalIndex);
        }
	}
}

void MeshletsForMesh::generatePackedBoundingBoxData(MeshletIn& in, MeshletOut& out)
{
	// make sure we have calculated the objects AABB
    assert(in.boundingBox.min.x < std::numeric_limits<float>::max());
    if (out.meshlets.size() == 0) return;
    // simple test to find out if we need to calculate bounding boxes:
	if (out.meshlets[0].boundingBox.min.x == std::numeric_limits<float>::max()) {
		// bounding boxes already calculated
		Log("regenerating bounding box info for meshlet");
		for (size_t i = 0; i < out.meshlets.size(); ++i) {
			auto& m = out.meshlets[i];
			for (size_t j = 0; j < m.vertices.size(); ++j) {
				auto& v = in.vertices[m.vertices[j]->globalIndex];
				if (v.pos.x < m.boundingBox.min.x) m.boundingBox.min.x = v.pos.x;
				if (v.pos.y < m.boundingBox.min.y) m.boundingBox.min.y = v.pos.y;
				if (v.pos.z < m.boundingBox.min.z) m.boundingBox.min.z = v.pos.z;
				if (v.pos.x > m.boundingBox.max.x) m.boundingBox.max.x = v.pos.x;
				if (v.pos.y > m.boundingBox.max.y) m.boundingBox.max.y = v.pos.y;
                if (v.pos.z > m.boundingBox.max.z) m.boundingBox.max.z = v.pos.z;
			}
            m.packedBoundingBox = Util::packBoundingBox48(m.boundingBox, in.boundingBox);
		}
    }
}

void MeshletsForMesh::fillMeshletOutputBuffers(MeshletIn& in, MeshletOut& out)
{
    generatePackedBoundingBoxData(in, out);
	// first, we count how many indices we need for the meshlets:
	uint32_t totalIndices = 0;
	for (auto& m : out.meshlets) {
		assert(m.vertices.size() <= in.vertexLimit); // we limit the number of vertices per meshlet to 256
		//Log("MeshletOld " << " has " << m.verticesIndices.size() << " vertices and " << m.primitives.size() << " primitives." << endl);
		// we need to align global and local index buffers, so we just use the bigger size of them.
		// local index buffer size has to be multiplied by 3 to make room for 3 indices per triangle
		uint32_t additionalIndices = m.vertices.size() < m.triangles.size() ? m.triangles.size() : m.vertices.size();
		totalIndices += additionalIndices;
	}
	//Log("Total indices needed for meshlets: " << totalIndices << endl);
	// create meshlet descriptor buffer and global index buffer and local index buffer

	// DEBUG remove all but first element of mesh->meshlets
	// Remove all but the n-th element of mesh->meshlets
	//int n = 500;
	//if (mesh->meshlets.size() > 1 && n < mesh->meshlets.size()) {
	//	auto keep = mesh->meshlets[n];
	//	mesh->meshlets.clear();
	//	mesh->meshlets.push_back(keep);
	//}
	out.outMeshletDesc.resize(out.meshlets.size());
	out.outGlobalIndexBuffer.resize(totalIndices);
	out.outLocalIndexPrimitivesBuffer.resize(GlobalRendering::minAlign(totalIndices * 3));
	uint32_t indexBufferOffset = 0;
	for (size_t i = 0; i < out.meshlets.size(); ++i) {
		auto& m = out.meshlets[i];
		uint8_t vp = 0; // default rendering mode
		if (m.debugColors) {
			vp = 0x01; // use debug colors
		}
		PBRShader::PackedMeshletDesc packed = PBRShader::PackedMeshletDesc::pack(m.packedBoundingBox, m.vertices.size(), m.triangles.size(), vp, indexBufferOffset, 0xABCDEF);
		out.outMeshletDesc[i] = packed;
		// fill global index buffers:
		for (size_t j = 0; j < m.vertices.size(); ++j) {
			assert(j < 256);
			out.outGlobalIndexBuffer[indexBufferOffset + j] = m.vertices[j]->globalIndex;
			//mesh->outLocalIndexPrimitivesBuffer[indexBufferOffset + j] = j; // local index is just the index in the meshlet
		}
		// fill local primitives index buffers:
		for (size_t j = 0; j < m.triangles.size(); ++j) {
			assert(j < 256);
			auto& triangle = m.triangles[j];
			out.outLocalIndexPrimitivesBuffer[(indexBufferOffset + j) * 3] = triangle.indices[0];
			out.outLocalIndexPrimitivesBuffer[(indexBufferOffset + j) * 3 + 1] = triangle.indices[1];
			out.outLocalIndexPrimitivesBuffer[(indexBufferOffset + j) * 3 + 2] = triangle.indices[2];
		}
		uint32_t additionalIndices = m.vertices.size() < m.triangles.size() ? m.triangles.size() : m.vertices.size();
		indexBufferOffset += additionalIndices;
	}
}


bool Meshlet::canInsertTriangle(const GlobalMeshletTriangle& triangle) const {

	// check if any of the incoming three vertices are already in meshlet:
	uint32_t found = 0;
	for (auto vert : vertices) {
		for (auto vert_index_incoming : triangle.indices) {
			if (vert->globalIndex == vert_index_incoming) {
				found++;
			}
		}
	}
	bool ret = (vertices.size() + 3 - found) <= maxVertexSize && (triangles.size() + 1) <= maxPrimitiveSize;
	if (ret) {
		assert(vertices.size() <= maxVertexSize);
		assert(triangles.size() <= maxPrimitiveSize);
	}
	return ret;
}

// insert triangle into meshlet, fitting checks must be done before calling this
void Meshlet::insertTriangle(GlobalMeshletTriangle& triangle) {
	//check degenerate
	if (triangle.indices[0] == triangle.indices[1] || triangle.indices[1] == triangle.indices[2] || triangle.indices[0] == triangle.indices[2]) {
		assert(false && "Degenerate triangle found, skipping");
		//return; // degenerate triangle, skip
	}

    LocalMeshletTriangle localTriangle; // holds indices < 256 into local vertex list
    localTriangle.globalTriangle = &triangle; // store pointer to global triangle for later reference
	uint32_t vertOfTriangle = 0;
	for (auto vert_index_incoming : triangle.indices) {
		// check if vertex is already in meshlet:
		bool found = false;
		uint32_t useIndex = -1;
		for (uint32_t vertIdx = 0; vertIdx < vertices.size(); vertIdx++) {
            GlobalMeshletVertex* vert = vertices[vertIdx];
			if (vert->globalIndex == vert_index_incoming) {
				found = true;
                useIndex = vertIdx;
				break;
			}
		}
		// if vertex is not in cache add it
		if (!found) {
			// add vertex to meshlet
			GlobalMeshletVertex* vertex = &parent->globalVertices[vert_index_incoming];
			vertices.push_back(vertex);
            useIndex = vertices.size() - 1; // use index of the newly added vertex
		}
        assert(useIndex >= 0);
        localTriangle.indices[vertOfTriangle++] = useIndex; // store local index of the vertex in triangle
	}
	// now all vertices are added to meshlet, add triangle
	triangles.push_back(localTriangle); // store pointer to triangle meshlet triangle list
}

bool Meshlet::isTrianglesConnected() const {
	size_t triCount = triangles.size();
	if (triCount <= 1) return true;

	// Build adjacency list: for each triangle, store indices of adjacent triangles
	std::vector<std::vector<size_t>> adjacency(triCount);

	for (size_t i = 0; i < triCount; ++i) {
		const auto& triA = triangles[i];
		for (size_t j = i + 1; j < triCount; ++j) {
			const auto& triB = triangles[j];
			// Count shared local vertex indices
			int shared = 0;
			for (int ai = 0; ai < 3; ++ai) {
				for (int bi = 0; bi < 3; ++bi) {
					if (triA.indices[ai] == triB.indices[bi]) {
						++shared;
					}
				}
			}
			if (shared == 1) {
				//Log("shared 1\n");
			}
			if (shared >= 1) {
				adjacency[i].push_back(j);
				adjacency[j].push_back(i);
			}
		}
	}

	// BFS to check connectivity
	std::vector<bool> visited(triCount, false);
	std::queue<size_t> q;
	q.push(0);
	visited[0] = true;
	size_t visitedCount = 1;

	while (!q.empty()) {
		size_t curr = q.front();
		q.pop();
		for (size_t neighbor : adjacency[curr]) {
			if (!visited[neighbor]) {
				visited[neighbor] = true;
				q.push(neighbor);
				++visitedCount;
			}
		}
	}

	return visitedCount == triCount;
}

bool Meshlet::isVerticesConnected() const {
	size_t vertCount = vertices.size();
	if (vertCount <= 1) return true;

	// Build adjacency list for local vertices
	std::vector<std::vector<size_t>> adjacency(vertCount);

	// For each triangle, connect its three vertices
	for (const auto& tri : triangles) {
		for (int i = 0; i < 3; ++i) {
			size_t a = tri.indices[i];
			size_t b = tri.indices[(i + 1) % 3];
			size_t c = tri.indices[(i + 2) % 3];
			// Add undirected edges
			if (a != b) adjacency[a].push_back(b);
			if (b != a) adjacency[b].push_back(a);
			if (a != c) adjacency[a].push_back(c);
			if (c != a) adjacency[c].push_back(a);
			if (b != c) adjacency[b].push_back(c);
			if (c != b) adjacency[c].push_back(b);
		}
	}

	// BFS to check connectivity
	std::vector<bool> visited(vertCount, false);
	std::queue<size_t> q;
	q.push(0);
	visited[0] = true;
	size_t visitedCount = 1;

	while (!q.empty()) {
		size_t curr = q.front();
		q.pop();
		for (size_t neighbor : adjacency[curr]) {
			if (!visited[neighbor]) {
				visited[neighbor] = true;
				q.push(neighbor);
				++visitedCount;
			}
		}
	}

	return visitedCount == vertCount;
}

bool MeshletsForMesh::verifyMeshletAdjacency(bool doLog) const {
	if (doLog) Log("MeshletsForMesh::verifyMeshletAdjacency() called, meshlets count: " << meshlets.size() << endl);
	if (meshlets.empty()) return true; // no meshlets to verify
	// Check if all meshlets are connected
	for (const auto& meshlet : meshlets) {
		if (!meshlet.isTrianglesConnected()) {
			if (doLog) Log("ERROR: Meshlet triangles are not connected!" << endl);
			return false;
		}
		if (!meshlet.isVerticesConnected()) {
			if (doLog) Log("ERROR: Meshlet vertices are not connected!" << endl);
			return false;
		}
	}
	if (doLog) Log("All meshlets verified successfully." << endl);
    return true;
}

struct IndicesHash {
	size_t operator()(const std::array<uint32_t, 3>& arr) const noexcept {
		size_t h1 = std::hash<uint32_t>{}(arr[0]);
		size_t h2 = std::hash<uint32_t>{}(arr[1]);
		size_t h3 = std::hash<uint32_t>{}(arr[2]);
		size_t seed = h1;
		seed ^= h2 + 0x9e3779b9 + (seed << 6) + (seed >> 2);
		seed ^= h3 + 0x9e3779b9 + (seed << 6) + (seed >> 2);
		return seed;
	}
};

using IndicesKey = std::array<uint32_t, 3>;

bool MeshletsForMesh::verifyMeshletCoverage(bool doLog) const
{
	std::unordered_map<IndicesKey, GlobalMeshletTriangle, IndicesHash> triangleMap;
	// Check if all triangles are used in meshlets

    vector<bool> verticesUsed(globalVertices.size(), false);
	bool allVerticesUsed = true;
	bool allTrianglesUsed = true;
	for (const auto& meshlet : meshlets) {
		for (const auto& tri : meshlet.triangles) {
            // get global indices of triangle:
			auto& v0 = meshlet.vertices[tri.indices[0]]->globalIndex;
			auto& v1 = meshlet.vertices[tri.indices[1]]->globalIndex;
			auto& v2 = meshlet.vertices[tri.indices[2]]->globalIndex;
            IndicesKey key = { v0, v1, v2 };
            for (auto vi : key) {
				verticesUsed[vi] = true; // mark vertex as used
            }
            auto it = triangleMap.find(key);
			if (it == triangleMap.end()) {
				triangleMap[key] = *tri.globalTriangle; // store triangle in map
			} else {
                // duplicate triangle found (may be problem of original mesh, so only a warning)
				if (doLog) Log("WARNING: Duplicate triangle found in meshlets: " << v0 << " " << v1 << " " << v2 << endl);
            }
		}
    }
    // Now check if all global triangles are in the map
	for (size_t i = 0; i < globalTriangles.size(); i++) {
		auto& tri = globalTriangles[i];
		IndicesKey key = { tri.indices[0], tri.indices[1], tri.indices[2] };
		if (triangleMap.find(key) == triangleMap.end()) {
			if (doLog) Log("ERROR: Triangle not covered by any meshlet: globalTriangles[" << i << "] " << tri.indices[0] << " " << tri.indices[1] << " " << tri.indices[2] << endl);
			allTrianglesUsed = false;
		}
    }
	for (size_t i = 0; i < verticesUsed.size(); i++) {
		if (!verticesUsed[i]) {
			if (doLog) Log("ERROR: Vertex not used in any meshlet: vertex index " << i << endl);
			allVerticesUsed = false;
		}
    }
	return false;
}

std::vector<MeshInfo*> MeshCollection::getMajorMeshes() const {
	std::vector<MeshInfo*> out;
	out.reserve(meshInfos_.size());
	for (auto* m : meshInfos_) {
		if (m && !m->isAdditionalPrimitive()) out.push_back(m);
	}
	return out;
}

// optional: C++20 lazy view (caller must #include <ranges> and use auto view = coll.majorMeshView(); for(auto *m : view) ...)
#ifdef __cpp_lib_ranges
auto MeshCollection::majorMeshView() const {
	using namespace std::views;
	return meshInfos_ | filter([](MeshInfo* m) { return m && !m->isAdditionalPrimitive(); });
}
#endif

void MeshCollection::fillPrimitiveMap()
{
	int lodIndex = 0; // each major mesh is a new lod level
	for (auto* major : majorMeshView()) {
		auto* mi = major;
		while (mi != nullptr) {
			primMap.set(lodIndex, mi->gltfPrimitiveIndex, mi->gltfCollectionIndex);
			auto nextIndex = mi->gltfNextPrimitiveIndex;
			if (nextIndex >= 0) {
				mi = getMeshInfoAt(nextIndex);
			}
			else {
				mi = nullptr;
			}
		}
		lodIndex++;
	}
}

void MeshCollection::logLodMeshes() const
{
	Log("LODs and primitives in " << this->filename << endl);
    Log(" Major mesh count (LODs): " << primMap.getMajorMeshCount() << " Max primitive count over all LODs: " << primMap.getMaxPrimCount() << endl);
	for (int lodLevel = 0; lodLevel < primMap.getMajorMeshCount(); ++lodLevel) {
        const MeshInfo* mi = getMeshInfoAt(lodLevel);
		Log("Mesh collection major testMeshIndex (LOD) " << lodLevel << endl);
		for (int primCount = 0; primCount < primMap.getWidth(); ++primCount) {
			int collIndex = primMap.get(lodLevel, primCount);
			if (collIndex >= 0) {
				auto primMesh = getMeshInfoAt(collIndex);
				Log(" collection index " << collIndex << " id " << primMesh->id << endl);
			}
		}
	}
}

MeshInfo* MeshCollection::getMeshInfo(int lod, int primitive)
{
    auto collIndex = primMap.get(lod, primitive);
	if (collIndex >= 0) {
		auto primMesh = getMeshInfoAt(collIndex);
        return primMesh;
	}
	return nullptr;
}
