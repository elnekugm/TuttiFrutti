// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <array>
#include <cstddef>

#include "common/common_types.h"
#include "core/core.h"
#include "video_core/control/channel_state.h"
#include "video_core/engines/maxwell_3d.h"
#include "video_core/renderer_opengl/gl_state_tracker.h"

#define OFF(field_name) MAXWELL3D_REG_INDEX(field_name)
#define NUM(field_name) (sizeof(Maxwell3D::Regs::field_name) / (sizeof(u32)))

namespace OpenGL {

namespace {

using namespace Dirty;
using namespace VideoCommon::Dirty;
using Tegra::Engines::Maxwell3D;
using Regs = Maxwell3D::Regs;
using Tables = Maxwell3D::DirtyState::Tables;

void SetupDirtyColorMasks(Tables& tables) {
    tables[OFF(color_mask_common)][0] = ColorMaskCommon;
    for (std::size_t rt = 0; rt < Regs::NumRenderTargets; ++rt) {
        const std::size_t offset = OFF(color_mask) + rt * NUM(color_mask[0]);
        FillHalf(tables, offset, NUM(color_mask[0]), ColorMask0 + rt, 0);
    }

    FillHalf(tables, OFF(color_mask), NUM(color_mask), ColorMasks, 1);
}

void SetupDirtyVertexInstances(Tables& tables) {
    static constexpr std::size_t instance_base_offset = 3;
    for (std::size_t i = 0; i < Regs::NumVertexArrays; ++i) {
        const std::size_t array_offset = OFF(vertex_streams) + i * NUM(vertex_streams[0]);
        const std::size_t instance_array_offset = array_offset + instance_base_offset;
        tables[instance_array_offset][0] = static_cast<u8>(VertexInstance0 + i);
        tables[instance_array_offset][1] = VertexInstances;

        const std::size_t instance_offset = OFF(vertex_stream_instances) + i;
        tables[instance_offset][0] = static_cast<u8>(VertexInstance0 + i);
        tables[instance_offset][1] = VertexInstances;
    }
}

void SetupDirtyVertexFormat(Tables& tables) {
    for (std::size_t i = 0; i < Regs::NumVertexAttributes; ++i) {
        const std::size_t offset = OFF(vertex_attrib_format) + i * NUM(vertex_attrib_format[0]);
        FillHalf(tables, offset, NUM(vertex_attrib_format[0]), VertexFormat0 + i, 0);
    }

    FillHalf(tables, OFF(vertex_attrib_format), Regs::NumVertexAttributes, VertexFormats, 1);
}

void SetupDirtyViewports(Tables& tables) {
    for (std::size_t i = 0; i < Regs::NumViewports; ++i) {
        const std::size_t transf_offset = OFF(viewport_transform) + i * NUM(viewport_transform[0]);
        const std::size_t viewport_offset = OFF(viewports) + i * NUM(viewports[0]);

        FillHalf(tables, transf_offset, NUM(viewport_transform[0]), Viewport0 + i, 0);
        FillHalf(tables, viewport_offset, NUM(viewports[0]), Viewport0 + i, 0);
    }

    FillHalf(tables, OFF(viewport_transform), NUM(viewport_transform), Viewports, 1);
    FillHalf(tables, OFF(viewports), NUM(viewports), Viewports, 1);

    tables[OFF(viewport_scale_offset_enabled)][0] = ViewportTransform;
    tables[OFF(viewport_scale_offset_enabled)][1] = Viewports;
}

void SetupDirtyScissors(Tables& tables) {
    for (std::size_t i = 0; i < Regs::NumViewports; ++i) {
        const std::size_t offset = OFF(scissor_test) + i * NUM(scissor_test[0]);
        FillHalf(tables, offset, NUM(scissor_test[0]), Scissor0 + i, 0);
    }
    FillHalf(tables, OFF(scissor_test), NUM(scissor_test), Scissors, 1);
}

void SetupDirtyPolygonModes(Tables& tables) {
    tables[OFF(polygon_mode_front)][0] = PolygonModeFront;
    tables[OFF(polygon_mode_back)][0] = PolygonModeBack;

    tables[OFF(polygon_mode_front)][1] = PolygonModes;
    tables[OFF(polygon_mode_back)][1] = PolygonModes;
    tables[OFF(fill_via_triangle_mode)][0] = PolygonModes;
}

void SetupDirtyDepthTest(Tables& tables) {
    tables[OFF(depth_test_enable)][0] = DepthTest;
    tables[OFF(depth_write_enabled)][0] = DepthMask;
    tables[OFF(depth_test_func)][0] = DepthTest;
}

void SetupDirtyStencilTest(Tables& tables) {
    static constexpr std::array offsets = {
        OFF(stencil_enable),          OFF(stencil_front_op.func), OFF(stencil_front_ref),
        OFF(stencil_front_func_mask), OFF(stencil_front_op.fail), OFF(stencil_front_op.zfail),
        OFF(stencil_front_op.zpass),  OFF(stencil_front_mask),    OFF(stencil_two_side_enable),
        OFF(stencil_back_op.func),    OFF(stencil_back_ref),      OFF(stencil_back_func_mask),
        OFF(stencil_back_op.fail),    OFF(stencil_back_op.zfail), OFF(stencil_back_op.zpass),
        OFF(stencil_back_mask)};
    for (const auto offset : offsets) {
        tables[offset][0] = StencilTest;
    }
}

void SetupDirtyAlphaTest(Tables& tables) {
    tables[OFF(alpha_test_ref)][0] = AlphaTest;
    tables[OFF(alpha_test_func)][0] = AlphaTest;
    tables[OFF(alpha_test_enabled)][0] = AlphaTest;
}

void SetupDirtyBlend(Tables& tables) {
    FillHalf(tables, OFF(blend_color), NUM(blend_color), BlendColor, 0);

    tables[OFF(blend_per_target_enabled)][0] = BlendIndependentEnabled;

    for (std::size_t i = 0; i < Regs::NumRenderTargets; ++i) {
        const std::size_t offset = OFF(blend_per_target) + i * NUM(blend_per_target[0]);
        FillHalf(tables, offset, NUM(blend_per_target[0]), BlendState0 + i, 0);

        tables[OFF(blend.enable) + i][0] = static_cast<u8>(BlendState0 + i);
    }
    FillHalf(tables, OFF(blend_per_target), NUM(blend_per_target), BlendStates, 1);
    FillHalf(tables, OFF(blend), NUM(blend), BlendStates, 1);
}

void SetupDirtyPrimitiveRestart(Tables& tables) {
    FillHalf(tables, OFF(primitive_restart), NUM(primitive_restart), PrimitiveRestart, 0);
}

void SetupDirtyPolygonOffset(Tables& tables) {
    tables[OFF(polygon_offset_fill_enable)][0] = PolygonOffset;
    tables[OFF(polygon_offset_line_enable)][0] = PolygonOffset;
    tables[OFF(polygon_offset_point_enable)][0] = PolygonOffset;
    tables[OFF(slope_scale_depth_bias)][0] = PolygonOffset;
    tables[OFF(depth_bias)][0] = PolygonOffset;
    tables[OFF(depth_bias_clamp)][0] = PolygonOffset;
}

void SetupDirtyMultisampleControl(Tables& tables) {
    FillHalf(tables, OFF(anti_alias_alpha_control), NUM(anti_alias_alpha_control),
              MultisampleControl, 0);
}

void SetupDirtyRasterizeEnable(Tables& tables) {
    tables[OFF(rasterize_enable)][0] = RasterizeEnable;
}

void SetupDirtyFramebufferSRGB(Tables& tables) {
    tables[OFF(framebuffer_srgb)][0] = FramebufferSRGB;
}

void SetupDirtyLogicOp(Tables& tables) {
    FillHalf(tables, OFF(logic_op), NUM(logic_op), LogicOp, 0);
}

void SetupDirtyFragmentClampColor(Tables& tables) {
    tables[OFF(frag_color_clamp)][0] = FragmentClampColor;
}

void SetupDirtyPointSize(Tables& tables) {
    tables[OFF(point_size_attribute)][0] = PointSize;
    tables[OFF(point_size)][0] = PointSize;
    tables[OFF(point_sprite_enable)][0] = PointSize;
}

void SetupDirtyLineWidth(Tables& tables) {
    tables[OFF(line_width_smooth)][0] = LineWidth;
    tables[OFF(line_width_aliased)][0] = LineWidth;
    tables[OFF(line_anti_alias_enable)][0] = LineWidth;
}

void SetupDirtyClipControl(Tables& tables) {
    tables[OFF(window_origin)][0] = ClipControl;
    tables[OFF(depth_mode)][0] = ClipControl;
}

void SetupDirtyDepthClampEnabled(Tables& tables) {
    tables[OFF(viewport_clip_control)][0] = DepthClampEnabled;
}

void SetupDirtyMisc(Tables& tables) {

    tables[OFF(user_clip_enable)][0] = ClipDistances;

    tables[OFF(gl_front_face)][0] = FrontFace;

    tables[OFF(gl_cull_test_enabled)][0] = CullTest;
    tables[OFF(gl_cull_face)][0] = CullTest;
}

} // Anonymous namespace

void StateTracker::SetupTables(Tegra::Control::ChannelState& channel_state) {
    auto& tables{channel_state.payload->maxwell_3d.dirty.tables};
    SetupDirtyFlags(tables);
    SetupDirtyColorMasks(tables);
    SetupDirtyViewports(tables);
    SetupDirtyScissors(tables);
    SetupDirtyVertexInstances(tables);
    SetupDirtyVertexFormat(tables);
    SetupDirtyPolygonModes(tables);
    SetupDirtyDepthTest(tables);
    SetupDirtyStencilTest(tables);
    SetupDirtyAlphaTest(tables);
    SetupDirtyBlend(tables);
    SetupDirtyPrimitiveRestart(tables);
    SetupDirtyPolygonOffset(tables);
    SetupDirtyMultisampleControl(tables);
    SetupDirtyRasterizeEnable(tables);
    SetupDirtyFramebufferSRGB(tables);
    SetupDirtyLogicOp(tables);
    SetupDirtyFragmentClampColor(tables);
    SetupDirtyPointSize(tables);
    SetupDirtyLineWidth(tables);
    SetupDirtyClipControl(tables);
    SetupDirtyDepthClampEnabled(tables);
    SetupDirtyMisc(tables);
}

void StateTracker::ChangeChannel(Tegra::Control::ChannelState& channel_state) {
    flags = &channel_state.payload->maxwell_3d.dirty.flags;
}

void StateTracker::InvalidateState() {
    flags->set();
}

StateTracker::StateTracker() : flags{&default_flags} {}

} // namespace OpenGL
