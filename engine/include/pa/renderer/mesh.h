#pragma once
#include <pa/rhi/d3d12_context.h>
#include <pa/core/types.h>
#include <string>
#include <vector>

namespace pa {

struct SubMesh {
    uint32_t indexOffset = 0;
    uint32_t indexCount = 0;
    uint32_t bodyMaskBit = 0; // Optional submesh mask for paper-doll hidden body parts
};

struct Mesh3D {
    GpuBuffer vb;
    GpuBuffer ib;
    uint32_t vertexCount = 0;
    uint32_t indexCount = 0;
    D3D12_VERTEX_BUFFER_VIEW vbView{};
    D3D12_INDEX_BUFFER_VIEW ibView{};
    std::vector<SubMesh> submeshes;
    std::string sourcePath;

    bool valid() const { return vb.resource != nullptr && indexCount > 0; }
    void release() { vb.release(); ib.release(); vertexCount = indexCount = 0; submeshes.clear(); }
};

class MeshLoader {
public:
    static Mesh3D createFromData(D3D12Context& ctx, const std::vector<Vertex3D>& verts, const std::vector<uint32_t>& indices);
    static Mesh3D loadGLB(D3D12Context& ctx, const std::string& glbPath);
    static Mesh3D createUnitQuadXZ(D3D12Context& ctx);
};

} // namespace pa
