#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

inline std::optional<float> incomingSegmentBoxEntry(const glm::vec3& start, const glm::vec3& end, const BoundingBox& box)
{
    const glm::vec3 direction = end - start;
    float entry = 0.0f;
    float exit = 1.0f;
    for (int axis = 0; axis < 3; ++axis) {
        if (direction[axis] == 0.0f) {
            if (start[axis] < box.min[axis] || start[axis] > box.max[axis]) return std::nullopt;
            continue;
        }
        float first = (box.min[axis] - start[axis]) / direction[axis];
        float last = (box.max[axis] - start[axis]) / direction[axis];
        if (first > last) std::swap(first, last);
        entry = std::max(entry, first);
        exit = std::min(exit, last);
        if (entry > exit) return std::nullopt;
    }
    return entry;
}

inline std::optional<float> incomingObjectHit(MStore& store, SceneObject& object, const glm::vec3& start, const glm::vec3& end)
{
    glm::mat4 objectTransform(1.0f);
    if (object.flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING)) {
        const glm::mat4 rx = glm::rotate(glm::mat4(1.0f), object.rot.x, glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::mat4 ry = glm::rotate(glm::mat4(1.0f), object.rot.y, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::mat4 rz = glm::rotate(glm::mat4(1.0f), object.rot.z, glm::vec3(0.0f, 0.0f, 1.0f));
        objectTransform = glm::translate(glm::mat4(1.0f), object.pos) * rz * ry * rx * glm::scale(glm::mat4(1.0f), object.scale);
    }

    std::optional<float> nearest;
    for (ModelIndex index = object.index; index.isValid();) {
        GPUModel* model = store.getGPUModel(&object, index);
        GPUMeshInfo* mesh = store.getGPUMeshInfo(model->meshNumber);
        const glm::mat4 transform = (object.flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING) ? objectTransform : model->model) * mesh->baseTransform;
        const float determinant = glm::determinant(transform);
        if (!std::isfinite(determinant) || determinant == 0.0f || !MathHelper::isValidMatrix(transform)) {
            Error("Incoming: invalid or singular rock transform");
            return std::nullopt;
        }
        const glm::mat4 inverse = glm::inverse(transform);
        const glm::vec3 localStart = glm::vec3(inverse * glm::vec4(start, 1.0f));
        const glm::vec3 localEnd = glm::vec3(inverse * glm::vec4(end, 1.0f));
        BoundingBox box;
        store.getBoundingBox(box, *mesh);
        const auto hit = incomingSegmentBoxEntry(localStart, localEnd, box);
        if (hit && (!nearest || *hit < *nearest)) nearest = hit;
        index = model->next;
    }
    return nearest;
}

inline SceneObject* incomingNearestHit(MStore& store, const std::vector<SceneObject*>& objects, const glm::vec3& start, const glm::vec3& end)
{
    SceneObject* nearest = nullptr;
    float nearestEntry = std::numeric_limits<float>::infinity();
    for (SceneObject* object : objects) {
        if (!object->enabled()) continue;
        const auto entry = incomingObjectHit(store, *object, start, end);
        if (entry && *entry < nearestEntry) {
            nearestEntry = *entry;
            nearest = object;
        }
    }
    return nearest;
}
