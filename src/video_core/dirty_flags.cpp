// SPDX-License-Identifier: GPL-2.0-or-later

#include <array>
#include <cstddef>

#include "common/common_types.h"
#include "video_core/dirty_flags.h"

#define OFF(field_name) MAXWELL3D_REG_INDEX(field_name)
#define NUM(field_name) (sizeof(::Tegra::Engines::Maxwell3D::Regs::field_name) / (sizeof(u32)))

namespace VideoCommon::Dirty {
namespace {
using Tegra::Engines::Maxwell3D;

void SetupDirtyVertexBuffers(Maxwell3D::DirtyState::Tables& tables) {
    static constexpr std::size_t num_array = 3;
    for (std::size_t i = 0; i < Maxwell3D::Regs::NumVertexArrays; ++i) {
        const std::size_t array_offset = OFF(vertex_streams) + i * NUM(vertex_streams[0]);
        const std::size_t limit_offset =
            OFF(vertex_stream_limits) + i * NUM(vertex_stream_limits[0]);

        FillBlock(tables, array_offset, num_array, VertexBuffer0 + i, VertexBuffers);
        FillBlock(tables, 0x600 / sizeof(u32) + i * 2, 2, VertexBuffer0 + i, VertexBuffers);
        FillBlock(tables, limit_offset, NUM(vertex_stream_limits), VertexBuffer0 + i,
                  VertexBuffers);
    }
}

void SetupIndexBuffer(Maxwell3D::DirtyState::Tables& tables) {
    FillHalf(tables, OFF(index_buffer), NUM(index_buffer), IndexBuffer, 0);
}

void SetupDirtyDescriptors(Maxwell3D::DirtyState::Tables& tables) {
    FillHalf(tables, OFF(tex_header), NUM(tex_header), Descriptors, 0);
    FillHalf(tables, OFF(tex_sampler), NUM(tex_sampler), Descriptors, 0);
}

void SetupDirtyRenderTargets(Maxwell3D::DirtyState::Tables& tables) {
    static constexpr std::size_t num_per_rt = NUM(rt[0]);
    static constexpr std::size_t begin = OFF(rt);
    static constexpr std::size_t num = num_per_rt * Maxwell3D::Regs::NumRenderTargets;
    for (std::size_t rt = 0; rt < Maxwell3D::Regs::NumRenderTargets; ++rt) {
        FillHalf(tables, begin + rt * num_per_rt, num_per_rt, ColorBuffer0 + rt, 0);
    }
    FillHalf(tables, begin, num, RenderTargets, 1);
    FillHalf(tables, OFF(surface_clip), NUM(surface_clip), RenderTargets, 0);

    tables[OFF(rt_control)][0] = RenderTargets;
    tables[OFF(rt_control)][1] = RenderTargetControl;

    static constexpr std::array zeta_flags{ZetaBuffer, RenderTargets};
    for (std::size_t i = 0; i < std::size(zeta_flags); ++i) {
        const u8 flag = zeta_flags[i];
        tables[OFF(zeta_enable)][i] = flag;
        tables[OFF(zeta_size.width)][i] = flag;
        tables[OFF(zeta_size.height)][i] = flag;
        FillHalf(tables, OFF(zeta), NUM(zeta), flag, i);
    }
}

void SetupDirtyShaders(Maxwell3D::DirtyState::Tables& tables) {
    FillHalf(tables, OFF(pipelines), NUM(pipelines[0]) * Maxwell3D::Regs::MaxShaderProgram,
              Shaders, 0);
    // Task and mesh programs are translated with the mesh registers.
    FillHalf(tables, Maxwell3D::Regs::MeshControl, 4, Shaders, 1);
}
} // Anonymous namespace

void SetupDirtyFlags(Maxwell3D::DirtyState::Tables& tables) {
    SetupDirtyVertexBuffers(tables);
    SetupIndexBuffer(tables);
    SetupDirtyDescriptors(tables);
    SetupDirtyRenderTargets(tables);
    SetupDirtyShaders(tables);
}

} // namespace VideoCommon::Dirty
