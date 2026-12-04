// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <array>
#include <cstddef>

#include "common/common_types.h"
#include "core/core.h"
#include "video_core/control/channel_state.h"
#include "video_core/dirty_flags.h"
#include "video_core/engines/maxwell_3d.h"
#include "video_core/renderer_vulkan/vk_state_tracker.h"

#define OFF(field_name) MAXWELL3D_REG_INDEX(field_name)
#define NUM(field_name) (sizeof(Maxwell3D::Regs::field_name) / (sizeof(u32)))

namespace Vulkan {
namespace {
using namespace Dirty;
using namespace VideoCommon::Dirty;
using Tegra::Engines::Maxwell3D;
using Regs = Maxwell3D::Regs;

Maxwell3D::DirtyState::Flags MakeInvalidationFlags() {
    static constexpr int INVALIDATION_FLAGS[]{
        Viewports,
        Scissors,
        DepthBias,
        BlendConstants,
        DepthBounds,
        StencilProperties,
        StencilReference,
        StencilWriteMask,
        StencilCompare,
        LineWidth,
        CullMode,
        DepthBoundsEnable,
        DepthTestEnable,
        DepthWriteEnable,
        DepthCompareOp,
        FrontFace,
        StencilOp,
        StencilTestEnable,
        RasterizerDiscardEnable,
        VertexBuffers,
        VertexInput,
        StateEnable,
        PrimitiveRestartEnable,
        DepthBiasEnable,
        LogicOpEnable,
        DepthClampEnable,
        AlphaToCoverageEnable,
        AlphaToOneEnable,
        LineRasterizationMode,
        LogicOp,
        Blending,
        ColorMask,
        BlendEquations,
        BlendEnable,
        ConservativeRasterizationMode,
        LineStippleEnable,
        LineStippleParams,
    };
    Maxwell3D::DirtyState::Flags flags{};
    for (const int flag : INVALIDATION_FLAGS) {
        flags[flag] = true;
    }
    for (int index = VertexBuffer0; index <= VertexBuffer31; ++index) {
        flags[index] = true;
    }
    for (int index = VertexAttribute0; index <= VertexAttribute31; ++index) {
        flags[index] = true;
    }
    for (int index = VertexBinding0; index <= VertexBinding31; ++index) {
        flags[index] = true;
    }
    return flags;
}

void SetupDirtyViewports(Maxwell3D::DirtyState::Tables& tables) {
    FillHalf(tables, OFF(viewport_transform), NUM(viewport_transform), Viewports, 0);
    FillHalf(tables, OFF(viewports), NUM(viewports), Viewports, 0);
    FillHalf(tables, OFF(surface_clip), NUM(surface_clip), Viewports, 1);
    tables[OFF(viewport_scale_offset_enabled)][0] = Viewports;
    tables[OFF(window_origin)][1] = Viewports;
}

void SetupDirtyScissors(Maxwell3D::DirtyState::Tables& tables) {
    FillHalf(tables, OFF(scissor_test), NUM(scissor_test), Scissors, 0);
}

void SetupDirtyDepthBias(Maxwell3D::DirtyState::Tables& tables) {
    tables[OFF(depth_bias)][0] = DepthBias;
    tables[OFF(depth_bias_clamp)][0] = DepthBias;
    tables[OFF(slope_scale_depth_bias)][0] = DepthBias;
}

void SetupDirtyBlendConstants(Maxwell3D::DirtyState::Tables& tables) {
    FillHalf(tables, OFF(blend_color), NUM(blend_color), BlendConstants, 0);
}

void SetupDirtyDepthBounds(Maxwell3D::DirtyState::Tables& tables) {
    FillHalf(tables, OFF(depth_bounds), NUM(depth_bounds), DepthBounds, 0);
}

void SetupDirtyStencilProperties(Maxwell3D::DirtyState::Tables& tables) {
    const auto setup = [&](size_t position, u8 flag) {
        tables[position][0] = flag;
        tables[position][1] = StencilProperties;
    };
    tables[OFF(stencil_two_side_enable)][0] = StencilProperties;
    setup(OFF(stencil_front_ref), StencilReference);
    setup(OFF(stencil_front_mask), StencilWriteMask);
    setup(OFF(stencil_front_func_mask), StencilCompare);
    setup(OFF(stencil_back_ref), StencilReference);
    setup(OFF(stencil_back_mask), StencilWriteMask);
    setup(OFF(stencil_back_func_mask), StencilCompare);
}

void SetupDirtyLineWidth(Maxwell3D::DirtyState::Tables& tables) {
    tables[OFF(line_width_smooth)][0] = LineWidth;
    tables[OFF(line_width_aliased)][0] = LineWidth;
}

void SetupDirtyCullMode(Maxwell3D::DirtyState::Tables& tables) {
    tables[OFF(gl_cull_face)][0] = CullMode;
    tables[OFF(gl_cull_test_enabled)][0] = CullMode;
}

void SetupDirtyStateEnable(Maxwell3D::DirtyState::Tables& tables) {
    const auto setup = [&](size_t position, u8 flag) {
        tables[position][0] = flag;
        tables[position][1] = StateEnable;
    };
    setup(OFF(depth_bounds_enable), DepthBoundsEnable);
    setup(OFF(depth_test_enable), DepthTestEnable);
    setup(OFF(depth_write_enabled), DepthWriteEnable);
    setup(OFF(stencil_enable), StencilTestEnable);
    setup(OFF(primitive_restart.enabled), PrimitiveRestartEnable);
    setup(OFF(rasterize_enable), RasterizerDiscardEnable);
    setup(OFF(polygon_offset_point_enable), DepthBiasEnable);
    setup(OFF(polygon_offset_line_enable), DepthBiasEnable);
    setup(OFF(polygon_offset_fill_enable), DepthBiasEnable);
    setup(OFF(logic_op.enable), LogicOpEnable);
    setup(OFF(viewport_clip_control.geometry_clip), DepthClampEnable);
    setup(OFF(line_stipple_enable), LineStippleEnable);
    setup(OFF(anti_alias_alpha_control.alpha_to_coverage), AlphaToCoverageEnable);
    setup(OFF(anti_alias_alpha_control.alpha_to_one), AlphaToOneEnable);
}

void SetupDirtyDepthCompareOp(Maxwell3D::DirtyState::Tables& tables) {
    tables[OFF(depth_test_func)][0] = DepthCompareOp;
}

void SetupDirtyFrontFace(Maxwell3D::DirtyState::Tables& tables) {
    tables[OFF(gl_front_face)][0] = FrontFace;
    tables[OFF(window_origin)][0] = FrontFace;
}

void SetupDirtyStencilOp(Maxwell3D::DirtyState::Tables& tables) {
    tables[OFF(stencil_front_op.fail)][0] = StencilOp;
    tables[OFF(stencil_front_op.zfail)][0] = StencilOp;
    tables[OFF(stencil_front_op.zpass)][0] = StencilOp;
    tables[OFF(stencil_front_op.func)][0] = StencilOp;
    tables[OFF(stencil_back_op.fail)][0] = StencilOp;
    tables[OFF(stencil_back_op.zfail)][0] = StencilOp;
    tables[OFF(stencil_back_op.zpass)][0] = StencilOp;
    tables[OFF(stencil_back_op.func)][0] = StencilOp;

    // Table 0 is used by StencilProperties
    tables[OFF(stencil_two_side_enable)][1] = StencilOp;
}

void SetupDirtyBlending(Maxwell3D::DirtyState::Tables& tables) {
    tables[OFF(color_mask_common)][0] = Blending;
    tables[OFF(color_mask_common)][1] = ColorMask;
    tables[OFF(blend_per_target_enabled)][0] = Blending;
    tables[OFF(blend_per_target_enabled)][1] = BlendEquations;
    FillHalf(tables, OFF(color_mask), NUM(color_mask), Blending, 0);
    FillHalf(tables, OFF(color_mask), NUM(color_mask), ColorMask, 1);
    FillHalf(tables, OFF(blend), NUM(blend), Blending, 0);
    FillHalf(tables, OFF(blend), NUM(blend), BlendEquations, 1);
    FillHalf(tables, OFF(blend.enable), NUM(blend.enable), BlendEnable, 1);
    FillHalf(tables, OFF(blend_per_target), NUM(blend_per_target), Blending, 0);
    FillHalf(tables, OFF(blend_per_target), NUM(blend_per_target), BlendEquations, 1);
}

void SetupDirtySpecialOps(Maxwell3D::DirtyState::Tables& tables) {
    tables[OFF(logic_op.op)][0] = LogicOp;
}

void SetupDirtyViewportSwizzles(Maxwell3D::DirtyState::Tables& tables) {
    static constexpr size_t swizzle_offset = 6;
    for (size_t index = 0; index < Regs::NumViewports; ++index) {
        tables[OFF(viewport_transform) + index * NUM(viewport_transform[0]) + swizzle_offset][1] =
            ViewportSwizzles;
    }
}

void SetupDirtyVertexAttributes(Maxwell3D::DirtyState::Tables& tables) {
    for (size_t i = 0; i < Regs::NumVertexAttributes; ++i) {
        const size_t offset = OFF(vertex_attrib_format) + i * NUM(vertex_attrib_format[0]);
        FillHalf(tables, offset, NUM(vertex_attrib_format[0]), VertexAttribute0 + i, 0);
    }
    FillHalf(tables, OFF(vertex_attrib_format), Regs::NumVertexAttributes, VertexInput, 1);
}

void SetupDirtyVertexBindings(Maxwell3D::DirtyState::Tables& tables) {
    // Do NOT include stride here, it's implicit in VertexBuffer
    static constexpr size_t divisor_offset = 3;
    for (size_t i = 0; i < Regs::NumVertexArrays; ++i) {
        const u8 flag = static_cast<u8>(VertexBinding0 + i);
        tables[OFF(vertex_stream_instances) + i][0] = VertexInput;
        tables[OFF(vertex_stream_instances) + i][1] = flag;
        tables[OFF(vertex_streams) + i * NUM(vertex_streams[0]) + divisor_offset][0] = VertexInput;
        tables[OFF(vertex_streams) + i * NUM(vertex_streams[0]) + divisor_offset][1] = flag;
    }
}

void SetupRasterModes(Maxwell3D::DirtyState::Tables &tables) {

    tables[OFF(line_stipple_params)][0] = LineStippleParams;
    tables[OFF(conservative_raster_enable)][0] = ConservativeRasterizationMode;
    tables[OFF(line_anti_alias_enable)][0] = LineRasterizationMode;
}
} // Anonymous namespace

void StateTracker::SetupTables(Tegra::Control::ChannelState& channel_state) {
    auto& tables{channel_state.payload->maxwell_3d.dirty.tables};
    SetupDirtyFlags(tables);
    SetupDirtyViewports(tables);
    SetupDirtyScissors(tables);
    SetupDirtyDepthBias(tables);
    SetupDirtyBlendConstants(tables);
    SetupDirtyDepthBounds(tables);
    SetupDirtyStencilProperties(tables);
    SetupDirtyLineWidth(tables);
    SetupDirtyCullMode(tables);
    SetupDirtyStateEnable(tables);
    SetupDirtyDepthCompareOp(tables);
    SetupDirtyFrontFace(tables);
    SetupDirtyStencilOp(tables);
    SetupDirtyBlending(tables);
    SetupDirtyViewportSwizzles(tables);
    SetupDirtyVertexAttributes(tables);
    SetupDirtyVertexBindings(tables);
    SetupDirtySpecialOps(tables);
    SetupRasterModes(tables);
}

void StateTracker::ChangeChannel(Tegra::Control::ChannelState& channel_state) {
    flags = &channel_state.payload->maxwell_3d.dirty.flags;
}

void StateTracker::InvalidateState() {
    flags->set();
    current_topology = INVALID_TOPOLOGY;
    stencil_reset = true;
}

StateTracker::StateTracker()
    : flags{&default_flags}, default_flags{}, invalidation_flags{MakeInvalidationFlags()} {}

} // namespace Vulkan
