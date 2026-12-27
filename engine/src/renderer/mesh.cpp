#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <pa/renderer/mesh.h>
#include <pa/core/log.h>
#include <cstring>

namespace pa {

Mesh3D MeshLoader::createFromData(D3D12Context& ctx, const std::vector<Vertex3D>& verts, const std::vector<uint32_t>& indices) {
    Mesh3D mesh{};
    if (verts.empty() || indices.empty()) return mesh;
    mesh.vertexCount = static_cast<uint32_t>(verts.size());
    mesh.indexCount = static_cast<uint32_t>(indices.size());
    mesh.vb = ctx.createStaticBuffer(verts.data(), verts.size() * sizeof(Vertex3D), D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
    mesh.ib = ctx.createStaticBuffer(indices.data(), indices.size() * sizeof(uint32_t), D3D12_RESOURCE_STATE_INDEX_BUFFER);

    mesh.vbView.BufferLocation = mesh.vb.gpuAddr;
    mesh.vbView.SizeInBytes = static_cast<UINT>(mesh.vb.size);
    mesh.vbView.StrideInBytes = sizeof(Vertex3D);

    mesh.ibView.BufferLocation = mesh.ib.gpuAddr;
    mesh.ibView.SizeInBytes = static_cast<UINT>(mesh.ib.size);
    mesh.ibView.Format = DXGI_FORMAT_R32_UINT;
    mesh.submeshes.push_back({0, mesh.indexCount, 0});
    return mesh;
}

Mesh3D MeshLoader::loadGLB(D3D12Context& ctx, const std::string& glbPath) {
    cgltf_options opts{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&opts, glbPath.c_str(), &data) != cgltf_result_success) {
        logError("cgltf failed to parse: " + glbPath);
        return {};
    }
    if (cgltf_load_buffers(&opts, data, glbPath.c_str()) != cgltf_result_success) {
        cgltf_free(data);
        logError("cgltf failed to load buffers: " + glbPath);
        return {};
    }

    std::vector<Vertex3D> verts;
    std::vector<uint32_t> indices;
    std::vector<SubMesh> submeshes;

    for (cgltf_size mi = 0; mi < data->meshes_count; ++mi) {
        const cgltf_mesh& m = data->meshes[mi];
        for (cgltf_size pi = 0; pi < m.primitives_count; ++pi) {
            const cgltf_primitive& prim = m.primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles) continue;

            const cgltf_accessor* accPos = nullptr;
            const cgltf_accessor* accNorm = nullptr;
            const cgltf_accessor* accUv = nullptr;
            const cgltf_accessor* accCol = nullptr;
            const cgltf_accessor* accJoint = nullptr;
            const cgltf_accessor* accWeight = nullptr;

            for (cgltf_size ai = 0; ai < prim.attributes_count; ++ai) {
                const auto& a = prim.attributes[ai];
                switch (a.type) {
                    case cgltf_attribute_type_position: accPos = a.data; break;
                    case cgltf_attribute_type_normal:   accNorm = a.data; break;
                    case cgltf_attribute_type_texcoord: if (a.index == 0) accUv = a.data; break;
                    case cgltf_attribute_type_color:    if (a.index == 0) accCol = a.data; break;
                    case cgltf_attribute_type_joints:   if (a.index == 0) accJoint = a.data; break;
                    case cgltf_attribute_type_weights:  if (a.index == 0) accWeight = a.data; break;
                    default: break;
                }
            }
            if (!accPos) continue;

            uint32_t baseVertex = static_cast<uint32_t>(verts.size());
            uint32_t baseIndex = static_cast<uint32_t>(indices.size());
            verts.resize(baseVertex + accPos->count);

            for (cgltf_size vi = 0; vi < accPos->count; ++vi) {
                Vertex3D& v = verts[baseVertex + vi];
                v.normal[0] = 0; v.normal[1] = 1; v.normal[2] = 0;
                v.uv[0] = 0; v.uv[1] = 0;
                v.color[0] = v.color[1] = v.color[2] = v.color[3] = 1.0f;
                v.joints[0] = v.joints[1] = v.joints[2] = v.joints[3] = 0;
                v.weights[0] = 1.0f; v.weights[1] = v.weights[2] = v.weights[3] = 0.0f;

                cgltf_accessor_read_float(accPos, vi, v.pos, 3);
                if (accNorm) cgltf_accessor_read_float(accNorm, vi, v.normal, 3);
                if (accUv)   cgltf_accessor_read_float(accUv, vi, v.uv, 2);
                if (accCol) {
                    float c4[4] = {1, 1, 1, 1};
                    cgltf_size n = (accCol->type == cgltf_type_vec3) ? 3 : 4;
                    cgltf_accessor_read_float(accCol, vi, c4, n);
                    std::memcpy(v.color, c4, sizeof(c4));
                }
                if (accJoint) {
                    cgltf_uint j4[4] = {0, 0, 0, 0};
                    cgltf_accessor_read_uint(accJoint, vi, j4, 4);
                    for (int k = 0; k < 4; ++k) v.joints[k] = static_cast<uint16_t>(j4[k]);
                }
                if (accWeight) {
                    cgltf_accessor_read_float(accWeight, vi, v.weights, 4);
                }
            }

            if (prim.indices) {
                indices.reserve(indices.size() + prim.indices->count);
                for (cgltf_size ii = 0; ii < prim.indices->count; ++ii) {
                    indices.push_back(baseVertex + static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, ii)));
                }
            } else {
                for (cgltf_size vi = 0; vi < accPos->count; ++vi) {
                    indices.push_back(baseVertex + static_cast<uint32_t>(vi));
                }
            }

            SubMesh sm{};
            sm.indexOffset = baseIndex;
            sm.indexCount = static_cast<uint32_t>(indices.size()) - baseIndex;
            sm.bodyMaskBit = static_cast<uint32_t>(pi);
            submeshes.push_back(sm);
        }
    }

    cgltf_free(data);
    Mesh3D out = createFromData(ctx, verts, indices);
    out.submeshes = std::move(submeshes);
    out.sourcePath = glbPath;
    return out;
}

Mesh3D MeshLoader::createUnitQuadXZ(D3D12Context& ctx) {
    std::vector<Vertex3D> v(4);
    auto set = [&](int i, float x, float z, float u, float tv) {
        v[i].pos[0] = x; v[i].pos[1] = 0.0f; v[i].pos[2] = z;
        v[i].normal[0] = 0; v[i].normal[1] = 1; v[i].normal[2] = 0;
        v[i].uv[0] = u; v[i].uv[1] = tv;
        v[i].color[0] = v[i].color[1] = v[i].color[2] = v[i].color[3] = 1.0f;
        v[i].weights[0] = 1.0f;
    };
    set(0, -0.5f, -0.5f, 0, 1);
    set(1,  0.5f, -0.5f, 1, 1);
    set(2,  0.5f,  0.5f, 1, 0);
    set(3, -0.5f,  0.5f, 0, 0);
    // Left-handed CW winding from +Y top -> (0, 2, 1) and (0, 3, 2)
    std::vector<uint32_t> idx = {0, 2, 1, 0, 3, 2};
    return createFromData(ctx, v, idx);
}

} // namespace pa
