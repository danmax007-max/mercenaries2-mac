/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2020 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 */

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

#include <rex/assert.h>
#include <rex/dbg.h>
#include <rex/graphics/flags.h>
#include <rex/graphics/vulkan/command_processor.h>
#include <rex/graphics/vulkan/deferred_command_buffer.h>
#include <rex/math.h>

namespace rex::graphics::vulkan {

namespace {

bool IntervalsOverlap(VkDeviceSize a_start, VkDeviceSize a_end, VkDeviceSize b_start,
                      VkDeviceSize b_end) {
  return a_start < b_end && b_start < a_end;
}

bool OverlapsAnyInterval(const std::vector<std::pair<VkDeviceSize, VkDeviceSize>>& sorted_intervals,
                         VkDeviceSize start, VkDeviceSize end) {
  auto it = std::lower_bound(
      sorted_intervals.begin(), sorted_intervals.end(), start,
      [](const std::pair<VkDeviceSize, VkDeviceSize>& interval, VkDeviceSize val) {
        return interval.second <= val;
      });
  return it != sorted_intervals.end() && IntervalsOverlap(it->first, it->second, start, end);
}

void InsertMergedInterval(std::vector<std::pair<VkDeviceSize, VkDeviceSize>>& sorted_intervals,
                          VkDeviceSize start, VkDeviceSize end) {
  if (end <= start) {
    return;
  }
  auto it = std::lower_bound(
      sorted_intervals.begin(), sorted_intervals.end(), start,
      [](const std::pair<VkDeviceSize, VkDeviceSize>& interval, VkDeviceSize val) {
        return interval.second < val;
      });
  while (it != sorted_intervals.end() && it->first <= end) {
    start = std::min(start, it->first);
    end = std::max(end, it->second);
    it = sorted_intervals.erase(it);
  }
  sorted_intervals.emplace(it, start, end);
}

bool AttachmentInfosMergeCompatible(const VkRenderingAttachmentInfo& a,
                                    const VkRenderingAttachmentInfo& b) {
  return a.pNext == b.pNext && a.imageView == b.imageView && a.imageLayout == b.imageLayout &&
         a.resolveMode == b.resolveMode && a.resolveImageView == b.resolveImageView &&
         a.resolveImageLayout == b.resolveImageLayout && a.loadOp == b.loadOp &&
         a.storeOp == b.storeOp;
}

bool IsRenderingAttachmentActive(const VkRenderingAttachmentInfo& att) {
  return att.sType == VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO && att.imageView != VK_NULL_HANDLE;
}

constexpr uint32_t kMaxMergedColorAttachments = 8;

struct MergedRenderingState {
  VkRenderingFlags flags = 0;
  VkRect2D render_area = {};
  uint32_t layer_count = 0;
  uint32_t view_mask = 0;
  uint32_t color_attachment_count = 0;
  VkRenderingAttachmentInfo color_attachments[kMaxMergedColorAttachments] = {};
  bool has_depth_attachment = false;
  VkRenderingAttachmentInfo depth_attachment = {};
  bool has_stencil_attachment = false;
  VkRenderingAttachmentInfo stencil_attachment = {};
  bool chain_is_clear_only = false;
};

}  // namespace

DeferredCommandBuffer::DeferredCommandBuffer(const VulkanCommandProcessor& command_processor,
                                             size_t initial_size)
    : command_processor_(command_processor) {
  command_stream_.reserve(initial_size / sizeof(uintmax_t));
}

void DeferredCommandBuffer::Reset() {
  command_stream_.clear();
}

void DeferredCommandBuffer::Execute(VkCommandBuffer command_buffer) {
#if XE_GPU_FINE_GRAINED_DRAW_SCOPES
  SCOPE_profile_cpu_f("gpu");
#endif  // XE_GPU_FINE_GRAINED_DRAW_SCOPES

  // Tighten TBDR renderArea to the actual draw scissor / attachment-clear
  // bounds in this command stream when the pass does not use LOAD_OP_CLEAR
  // (so Metal/TBDR doesn't load/store the entire up-to-2560x4096 EDRAM surface).
  {
    uintmax_t* scan_stream = command_stream_.data();
    size_t scan_remaining = command_stream_.size();
    bool has_scissor = false;
    VkRect2D current_scissor = {};
    ArgsVkBeginRenderPass* active_rp = nullptr;
    ArgsVkBeginRendering* active_rendering = nullptr;
    VkRect2D orig_render_area = {};
    bool can_tighten = false;
    bool has_bounded_op = false;
    int32_t max_x = 0;
    int32_t max_y = 0;

    auto finish_rp = [&]() {
      if (can_tighten && (active_rp || active_rendering)) {
        uint32_t tightened_w =
            has_bounded_op ? std::min(orig_render_area.extent.width, uint32_t(std::max(1, max_x)))
                           : std::min(orig_render_area.extent.width, 1u);
        uint32_t tightened_h =
            has_bounded_op ? std::min(orig_render_area.extent.height, uint32_t(std::max(1, max_y)))
                           : std::min(orig_render_area.extent.height, 1u);
        if (active_rp) {
          active_rp->render_area.extent.width = tightened_w;
          active_rp->render_area.extent.height = tightened_h;
        } else if (active_rendering) {
          active_rendering->render_area.extent.width = tightened_w;
          active_rendering->render_area.extent.height = tightened_h;
        }
      }
      active_rp = nullptr;
      active_rendering = nullptr;
      can_tighten = false;
      has_bounded_op = false;
      max_x = 0;
      max_y = 0;
    };

    auto accumulate_rect = [&](const VkRect2D& rect) {
      int64_t rx = int64_t(rect.offset.x) + int64_t(rect.extent.width);
      int64_t ry = int64_t(rect.offset.y) + int64_t(rect.extent.height);
      max_x = int32_t(std::min<int64_t>(orig_render_area.extent.width, std::max<int64_t>(max_x, rx)));
      max_y =
          int32_t(std::min<int64_t>(orig_render_area.extent.height, std::max<int64_t>(max_y, ry)));
      has_bounded_op = true;
    };

    while (scan_remaining) {
      const CommandHeader& header = *reinterpret_cast<const CommandHeader*>(scan_stream);
      scan_stream += kCommandHeaderSizeElements;
      scan_remaining -= kCommandHeaderSizeElements;

      switch (header.command) {
        case Command::kVkBeginRenderPass: {
          finish_rp();
          auto* args = reinterpret_cast<ArgsVkBeginRenderPass*>(scan_stream);
          active_rp = args;
          orig_render_area = args->render_area;
          can_tighten = (args->clear_value_count == 0 && args->render_area.offset.x == 0 &&
                         args->render_area.offset.y == 0);
        } break;

        case Command::kVkBeginRendering: {
          finish_rp();
          auto* args = reinterpret_cast<ArgsVkBeginRendering*>(scan_stream);
          active_rendering = args;
          orig_render_area = args->render_area;
          can_tighten = (args->render_area.offset.x == 0 && args->render_area.offset.y == 0);
          if (can_tighten) {
            size_t offset_bytes =
                rex::align(sizeof(ArgsVkBeginRendering), alignof(VkRenderingAttachmentInfo));
            const uint8_t* base = reinterpret_cast<const uint8_t*>(scan_stream);
            const auto* colors = reinterpret_cast<const VkRenderingAttachmentInfo*>(base + offset_bytes);
            for (uint32_t i = 0; i < args->color_attachment_count; ++i) {
              if (colors[i].imageView != VK_NULL_HANDLE &&
                  colors[i].loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR) {
                can_tighten = false;
                break;
              }
            }
            offset_bytes += sizeof(VkRenderingAttachmentInfo) * args->color_attachment_count;
            if (can_tighten && args->has_depth_attachment) {
              const auto* depth =
                  reinterpret_cast<const VkRenderingAttachmentInfo*>(base + offset_bytes);
              if (depth->imageView != VK_NULL_HANDLE &&
                  depth->loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR) {
                can_tighten = false;
              }
              offset_bytes += sizeof(VkRenderingAttachmentInfo);
            }
            if (can_tighten && args->has_stencil_attachment) {
              const auto* stencil =
                  reinterpret_cast<const VkRenderingAttachmentInfo*>(base + offset_bytes);
              if (stencil->imageView != VK_NULL_HANDLE &&
                  stencil->loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR) {
                can_tighten = false;
              }
            }
          }
        } break;

        case Command::kVkEndRenderPass:
        case Command::kVkEndRendering:
          finish_rp();
          break;

        case Command::kVkSetScissor: {
          const auto& args = *reinterpret_cast<const ArgsVkSetScissor*>(scan_stream);
          if (args.first_scissor == 0 && args.scissor_count == 1) {
            const VkRect2D* scissors = reinterpret_cast<const VkRect2D*>(
                reinterpret_cast<const uint8_t*>(scan_stream) +
                rex::align(sizeof(ArgsVkSetScissor), alignof(VkRect2D)));
            current_scissor = scissors[0];
            has_scissor = true;
          } else {
            has_scissor = false;
          }
        } break;

        case Command::kVkDraw:
        case Command::kVkDrawIndexed:
          if (can_tighten) {
            if (!has_scissor) {
              can_tighten = false;
            } else {
              accumulate_rect(current_scissor);
            }
          }
          break;

        case Command::kVkClearAttachments:
          if (can_tighten) {
            const auto& args = *reinterpret_cast<const ArgsVkClearAttachments*>(scan_stream);
            size_t offset_bytes =
                rex::align(sizeof(ArgsVkClearAttachments), alignof(VkClearAttachment));
            offset_bytes =
                rex::align(offset_bytes + sizeof(VkClearAttachment) * args.attachment_count,
                           alignof(VkClearRect));
            const VkClearRect* rects = reinterpret_cast<const VkClearRect*>(
                reinterpret_cast<const uint8_t*>(scan_stream) + offset_bytes);
            for (uint32_t i = 0; i < args.rect_count; ++i) {
              accumulate_rect(rects[i].rect);
            }
          }
          break;

        default:
          break;
      }

      scan_stream += header.arguments_size_elements;
      scan_remaining -= header.arguments_size_elements;
    }
    finish_rp();
  }

  const ui::vulkan::VulkanDevice::Functions& dfn =
      command_processor_.GetVulkanDevice()->functions();
  const VkBuffer shared_memory_buffer = command_processor_.shared_memory()
                                            ? command_processor_.shared_memory()->buffer()
                                            : VK_NULL_HANDLE;
  const bool gpu_profile_enabled = command_processor_.gpu_profile_enabled();

  auto decode_rendering_attachments = [](const ArgsVkBeginRendering& args, const uintmax_t* base,
                                         const VkRenderingAttachmentInfo*& colors_out,
                                         const VkRenderingAttachmentInfo*& depth_out,
                                         const VkRenderingAttachmentInfo*& stencil_out) {
    size_t offset_bytes =
        rex::align(sizeof(ArgsVkBeginRendering), alignof(VkRenderingAttachmentInfo));
    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(base);
    colors_out = args.color_attachment_count
                     ? reinterpret_cast<const VkRenderingAttachmentInfo*>(ptr + offset_bytes)
                     : nullptr;
    offset_bytes += sizeof(VkRenderingAttachmentInfo) * args.color_attachment_count;
    depth_out = args.has_depth_attachment
                    ? reinterpret_cast<const VkRenderingAttachmentInfo*>(ptr + offset_bytes)
                    : nullptr;
    if (args.has_depth_attachment) {
      offset_bytes += sizeof(VkRenderingAttachmentInfo);
    }
    stencil_out = args.has_stencil_attachment
                      ? reinterpret_cast<const VkRenderingAttachmentInfo*>(ptr + offset_bytes)
                      : nullptr;
  };

  auto is_begin_rp_mergeable = [](const ArgsVkBeginRenderPass& args) {
    return args.clear_value_count == 0 && args.render_area.offset.x == 0 &&
           args.render_area.offset.y == 0;
  };

  auto is_begin_rendering_mergeable = [&](const ArgsVkBeginRendering& args, const uintmax_t* base) {
    if (args.render_area.offset.x != 0 || args.render_area.offset.y != 0 ||
        args.color_attachment_count > kMaxMergedColorAttachments) {
      return false;
    }
    const VkRenderingAttachmentInfo* colors = nullptr;
    const VkRenderingAttachmentInfo* depth = nullptr;
    const VkRenderingAttachmentInfo* stencil = nullptr;
    decode_rendering_attachments(args, base, colors, depth, stencil);
    for (uint32_t i = 0; i < args.color_attachment_count; ++i) {
      if (colors[i].imageView != VK_NULL_HANDLE &&
          (colors[i].loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR ||
           colors[i].resolveMode != VK_RESOLVE_MODE_NONE)) {
        return false;
      }
    }
    if (depth && depth->imageView != VK_NULL_HANDLE &&
        (depth->loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR ||
         depth->resolveMode != VK_RESOLVE_MODE_NONE)) {
      return false;
    }
    if (stencil && stencil->imageView != VK_NULL_HANDLE &&
        (stencil->loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR ||
         stencil->resolveMode != VK_RESOLVE_MODE_NONE)) {
      return false;
    }
    return true;
  };

  auto are_begin_rp_compatible = [](const ArgsVkBeginRenderPass& a,
                                    const ArgsVkBeginRenderPass& b) {
    return a.render_pass == b.render_pass && a.framebuffer == b.framebuffer &&
           a.contents == b.contents && b.clear_value_count == 0 &&
           b.render_area.offset.x == 0 && b.render_area.offset.y == 0;
  };

  auto init_rendering_state = [&](const ArgsVkBeginRendering& args, const uintmax_t* base,
                                  bool is_clear_only, MergedRenderingState& out) {
    out = {};
    out.flags = args.flags;
    out.render_area = args.render_area;
    out.layer_count = args.layer_count;
    out.view_mask = args.view_mask;
    out.color_attachment_count = args.color_attachment_count;
    out.chain_is_clear_only = is_clear_only;
    const VkRenderingAttachmentInfo* colors = nullptr;
    const VkRenderingAttachmentInfo* depth = nullptr;
    const VkRenderingAttachmentInfo* stencil = nullptr;
    decode_rendering_attachments(args, base, colors, depth, stencil);
    for (uint32_t i = 0; i < args.color_attachment_count; ++i) {
      out.color_attachments[i] = colors[i];
    }
    if (depth) {
      out.has_depth_attachment = true;
      out.depth_attachment = *depth;
    }
    if (stencil) {
      out.has_stencil_attachment = true;
      out.stencil_attachment = *stencil;
    }
  };

  auto try_merge_rendering_state = [&](MergedRenderingState& state,
                                       const ArgsVkBeginRendering& next,
                                       const uintmax_t* next_base, bool next_is_clear_only) {
    if (state.flags != next.flags || state.layer_count != next.layer_count ||
        state.view_mask != next.view_mask || next.render_area.offset.x != 0 ||
        next.render_area.offset.y != 0 ||
        next.color_attachment_count > kMaxMergedColorAttachments) {
      return false;
    }
    const VkRenderingAttachmentInfo* next_colors = nullptr;
    const VkRenderingAttachmentInfo* next_depth = nullptr;
    const VkRenderingAttachmentInfo* next_stencil = nullptr;
    decode_rendering_attachments(next, next_base, next_colors, next_depth, next_stencil);

    MergedRenderingState cand = state;
    auto merge_slot = [&](bool& cand_has, VkRenderingAttachmentInfo& cand_att, bool next_has,
                          const VkRenderingAttachmentInfo* next_att) -> bool {
      const bool cand_active = cand_has && IsRenderingAttachmentActive(cand_att);
      const bool next_active = next_has && next_att && IsRenderingAttachmentActive(*next_att);
      if (cand_active && next_active) {
        return AttachmentInfosMergeCompatible(cand_att, *next_att);
      }
      if (!cand_active && next_active) {
        if (!state.chain_is_clear_only) {
          return false;
        }
        cand_has = true;
        cand_att = *next_att;
        return true;
      }
      if (cand_active && !next_active) {
        return next_is_clear_only;
      }
      return true;
    };

    if (!state.chain_is_clear_only && !next_is_clear_only) {
      if (cand.color_attachment_count != next.color_attachment_count) {
        return false;
      }
      for (uint32_t i = 0; i < cand.color_attachment_count; ++i) {
        if (!AttachmentInfosMergeCompatible(cand.color_attachments[i], next_colors[i])) {
          return false;
        }
      }
    } else {
      const uint32_t max_colors =
          std::max(cand.color_attachment_count, next.color_attachment_count);
      uint32_t highest_active_count = 0;
      for (uint32_t i = 0; i < max_colors; ++i) {
        bool cand_has = (i < cand.color_attachment_count);
        bool next_has = (i < next.color_attachment_count);
        const VkRenderingAttachmentInfo* next_ptr = next_has ? &next_colors[i] : nullptr;
        if (!merge_slot(cand_has, cand.color_attachments[i], next_has, next_ptr)) {
          return false;
        }
        if (cand_has && IsRenderingAttachmentActive(cand.color_attachments[i])) {
          highest_active_count = i + 1;
        } else if (i < cand.color_attachment_count &&
                   cand.color_attachments[i].sType != VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO) {
          cand.color_attachments[i] = {};
          cand.color_attachments[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        }
      }
      if (!next_is_clear_only) {
        if (highest_active_count > next.color_attachment_count) {
          return false;
        }
        for (uint32_t i = 0; i < next.color_attachment_count; ++i) {
          if (i >= cand.color_attachment_count ||
              !IsRenderingAttachmentActive(cand.color_attachments[i])) {
            cand.color_attachments[i] = next_colors[i];
          }
        }
        cand.color_attachment_count = next.color_attachment_count;
      } else {
        for (uint32_t i = cand.color_attachment_count; i < highest_active_count; ++i) {
          if (cand.color_attachments[i].sType != VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO) {
            cand.color_attachments[i] = {};
            cand.color_attachments[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
          }
        }
        cand.color_attachment_count = highest_active_count;
      }
    }

    if (!merge_slot(cand.has_depth_attachment, cand.depth_attachment,
                    next_depth != nullptr, next_depth)) {
      return false;
    }
    if (!merge_slot(cand.has_stencil_attachment, cand.stencil_attachment,
                    next_stencil != nullptr, next_stencil)) {
      return false;
    }

    cand.render_area.extent.width =
        std::max(cand.render_area.extent.width, next.render_area.extent.width);
    cand.render_area.extent.height =
        std::max(cand.render_area.extent.height, next.render_area.extent.height);
    cand.chain_is_clear_only = state.chain_is_clear_only && next_is_clear_only;
    state = cand;
    return true;
  };

  auto find_pass_end = [](Command end_cmd, const uintmax_t* cursor, size_t remaining,
                          const uintmax_t*& end_cmd_header_out, const uintmax_t*& after_end_out,
                          size_t& rem_after_end_out) -> bool {
    while (remaining) {
      const uintmax_t* cmd_header_ptr = cursor;
      const CommandHeader& h = *reinterpret_cast<const CommandHeader*>(cursor);
      cursor += kCommandHeaderSizeElements;
      remaining -= kCommandHeaderSizeElements;
      if (h.command == end_cmd) {
        end_cmd_header_out = cmd_header_ptr;
        after_end_out = cursor + h.arguments_size_elements;
        rem_after_end_out = remaining - h.arguments_size_elements;
        return true;
      }
      if (h.command == Command::kVkBeginRenderPass || h.command == Command::kVkBeginRendering ||
          h.command == Command::kVkEndRenderPass || h.command == Command::kVkEndRendering) {
        return false;
      }
      cursor += h.arguments_size_elements;
      remaining -= h.arguments_size_elements;
    }
    return false;
  };

  auto is_clear_only_pass = [](const uintmax_t* body_start, const uintmax_t* body_end) -> bool {
    uint32_t clear_count = 0;
    const uintmax_t* p = body_start;
    while (p < body_end) {
      const CommandHeader& h = *reinterpret_cast<const CommandHeader*>(p);
      const uintmax_t* args = p + kCommandHeaderSizeElements;
      switch (h.command) {
        case Command::kVkClearAttachments:
          ++clear_count;
          break;
        case Command::kVkBindPipeline:
          if (reinterpret_cast<const ArgsVkBindPipeline*>(args)->pipeline_bind_point !=
              VK_PIPELINE_BIND_POINT_GRAPHICS) {
            return false;
          }
          break;
        case Command::kVkBindDescriptorSets:
          if (reinterpret_cast<const ArgsVkBindDescriptorSets*>(args)->pipeline_bind_point !=
              VK_PIPELINE_BIND_POINT_GRAPHICS) {
            return false;
          }
          break;
        case Command::kVkPushConstants:
          if ((reinterpret_cast<const ArgsVkPushConstants*>(args)->stage_flags &
               VK_SHADER_STAGE_COMPUTE_BIT) != 0) {
            return false;
          }
          break;
        case Command::kVkSetViewport:
        case Command::kVkSetScissor:
        case Command::kVkSetDepthBias:
        case Command::kVkSetBlendConstants:
        case Command::kVkSetStencilCompareMask:
        case Command::kVkSetStencilReference:
        case Command::kVkSetStencilWriteMask:
        case Command::kVkBindIndexBuffer:
        case Command::kVkBindVertexBuffers:
          break;
        default:
          return false;
      }
      p = args + h.arguments_size_elements;
    }
    return p == body_end && clear_count > 0;
  };

  auto try_fold_clear = [](const uintmax_t* clear_args_ptr, MergedRenderingState& state) -> bool {
    if (state.render_area.extent.width == 0 || state.render_area.extent.height == 0) {
      return false;
    }
    const auto& args = *reinterpret_cast<const ArgsVkClearAttachments*>(clear_args_ptr);
    if (args.attachment_count == 0 || args.rect_count != 1) {
      return false;
    }
    size_t offset_bytes = rex::align(sizeof(ArgsVkClearAttachments), alignof(VkClearAttachment));
    const auto* attachments = reinterpret_cast<const VkClearAttachment*>(
        reinterpret_cast<const uint8_t*>(clear_args_ptr) + offset_bytes);
    offset_bytes = rex::align(offset_bytes + sizeof(VkClearAttachment) * args.attachment_count,
                              alignof(VkClearRect));
    const auto* rects = reinterpret_cast<const VkClearRect*>(
        reinterpret_cast<const uint8_t*>(clear_args_ptr) + offset_bytes);
    const VkClearRect& cr = rects[0];
    if (cr.baseArrayLayer != 0 || cr.layerCount < state.layer_count ||
        cr.rect.offset.x > state.render_area.offset.x ||
        cr.rect.offset.y > state.render_area.offset.y ||
        int64_t(cr.rect.offset.x) + int64_t(cr.rect.extent.width) <
            int64_t(state.render_area.offset.x) + int64_t(state.render_area.extent.width) ||
        int64_t(cr.rect.offset.y) + int64_t(cr.rect.extent.height) <
            int64_t(state.render_area.offset.y) + int64_t(state.render_area.extent.height)) {
      return false;
    }
    MergedRenderingState updated = state;
    for (uint32_t i = 0; i < args.attachment_count; ++i) {
      const VkClearAttachment& ca = attachments[i];
      if (ca.aspectMask == VK_IMAGE_ASPECT_COLOR_BIT) {
        if (ca.colorAttachment >= updated.color_attachment_count ||
            !IsRenderingAttachmentActive(updated.color_attachments[ca.colorAttachment])) {
          return false;
        }
        updated.color_attachments[ca.colorAttachment].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        updated.color_attachments[ca.colorAttachment].clearValue = ca.clearValue;
      } else if ((ca.aspectMask & ~(VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) ==
                     0 &&
                 ca.aspectMask != 0) {
        if (ca.aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) {
          if (!updated.has_depth_attachment ||
              !IsRenderingAttachmentActive(updated.depth_attachment)) {
            return false;
          }
          updated.depth_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
          updated.depth_attachment.clearValue.depthStencil.depth = ca.clearValue.depthStencil.depth;
        }
        if (ca.aspectMask & VK_IMAGE_ASPECT_STENCIL_BIT) {
          if (!updated.has_stencil_attachment ||
              !IsRenderingAttachmentActive(updated.stencil_attachment)) {
            return false;
          }
          updated.stencil_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
          updated.stencil_attachment.clearValue.depthStencil.stencil =
              ca.clearValue.depthStencil.stencil;
        }
      } else {
        return false;
      }
    }
    state = updated;
    return true;
  };

  auto find_next_profile_scope = [](const uintmax_t* cursor, size_t remaining) -> uint32_t {
    constexpr uint32_t kScopeCount = uint32_t(VulkanCommandProcessor::GpuProfileScope::kCount);
    while (remaining) {
      const CommandHeader& h = *reinterpret_cast<const CommandHeader*>(cursor);
      cursor += kCommandHeaderSizeElements;
      remaining -= kCommandHeaderSizeElements;
      if (h.command == Command::kVkBeginRenderPass) {
        const uint32_t s = reinterpret_cast<const ArgsVkBeginRenderPass*>(cursor)->profile_scope;
        return s < kScopeCount ? s : UINT32_MAX;
      }
      if (h.command == Command::kVkBeginRendering) {
        const uint32_t s = reinterpret_cast<const ArgsVkBeginRendering*>(cursor)->profile_scope;
        return s < kScopeCount ? s : UINT32_MAX;
      }
      if (h.command == Command::kVkDispatch) {
        const uint32_t s = reinterpret_cast<const ArgsVkDispatch*>(cursor)->profile_scope;
        return s < kScopeCount ? s : UINT32_MAX;
      }
      if (h.command == Command::kVkCopyImage) {
        return uint32_t(VulkanCommandProcessor::GpuProfileScope::kEdramCopyImg);
      }
      cursor += h.arguments_size_elements;
      remaining -= h.arguments_size_elements;
    }
    return UINT32_MAX;
  };

  auto parse_scissor_cmd = [](const uintmax_t* args_ptr, bool& has_scissor_out,
                              VkRect2D& scissor_out) {
    const auto& args = *reinterpret_cast<const ArgsVkSetScissor*>(args_ptr);
    if (args.first_scissor == 0 && args.scissor_count == 1) {
      scissor_out = *reinterpret_cast<const VkRect2D*>(
          reinterpret_cast<const uint8_t*>(args_ptr) +
          rex::align(sizeof(ArgsVkSetScissor), alignof(VkRect2D)));
      has_scissor_out = true;
    } else {
      has_scissor_out = false;
    }
  };

  auto scissor_covers_render_area = [](const VkRect2D& scissor, const VkRect2D& render_area) {
    return render_area.extent.width > 0 && render_area.extent.height > 0 &&
           scissor.offset.x <= render_area.offset.x && scissor.offset.y <= render_area.offset.y &&
           int64_t(scissor.offset.x) + int64_t(scissor.extent.width) >=
               int64_t(render_area.offset.x) + int64_t(render_area.extent.width) &&
           int64_t(scissor.offset.y) + int64_t(scissor.extent.height) >=
               int64_t(render_area.offset.y) + int64_t(render_area.extent.height);
  };

  struct HoistedCopyBatch {
    VkBuffer src_buffer;
    uint32_t region_count;
    const VkBufferCopy* regions;
  };

  std::vector<std::pair<VkDeviceSize, VkDeviceSize>> shared_memory_written_intervals;
  std::vector<std::pair<VkDeviceSize, VkDeviceSize>> chain_hoisted_intervals;
  std::vector<std::pair<VkDeviceSize, VkDeviceSize>> gap_intervals;
  std::vector<HoistedCopyBatch> chain_hoisted_copies;
  std::vector<HoistedCopyBatch> gap_copies;
  std::vector<const uintmax_t*> skipped_clear_cmds;
  VulkanCommandProcessor::GpuProfileSpanToken active_rp_span;
  uint32_t active_rp_span_scope = uint32_t(VulkanCommandProcessor::GpuProfileScope::kCount);
  bool has_scissor = false;
  VkRect2D running_scissor = {};

  auto close_profile_span = [&]() {
    if (active_rp_span.valid()) {
      command_processor_.EndGpuProfileSpanImmediate(command_buffer, active_rp_span);
      active_rp_span = {};
      active_rp_span_scope = uint32_t(VulkanCommandProcessor::GpuProfileScope::kCount);
    }
  };

  auto ensure_profile_scope = [&](uint32_t target_scope) {
    if (!gpu_profile_enabled) {
      return;
    }
    constexpr uint32_t kScopeCount = uint32_t(VulkanCommandProcessor::GpuProfileScope::kCount);
    if (target_scope >= kScopeCount) {
      close_profile_span();
      return;
    }
    if (active_rp_span.valid()) {
      if (active_rp_span_scope == target_scope) {
        return;
      }
      close_profile_span();
    }
    active_rp_span = command_processor_.BeginGpuProfileSpanImmediate(
        command_buffer, VulkanCommandProcessor::GpuProfileScope(target_scope));
    if (active_rp_span.valid()) {
      active_rp_span_scope = target_scope;
    }
  };

  const uintmax_t* stream = command_stream_.data();
  size_t stream_remaining = command_stream_.size();
  while (stream_remaining) {
    const CommandHeader& header = *reinterpret_cast<const CommandHeader*>(stream);
    stream += kCommandHeaderSizeElements;
    stream_remaining -= kCommandHeaderSizeElements;

    if (header.command == Command::kVkBeginRenderPass ||
        header.command == Command::kVkBeginRendering) {
      const bool is_dynamic = (header.command == Command::kVkBeginRendering);
      const Command begin_cmd = header.command;
      const Command end_cmd = is_dynamic ? Command::kVkEndRendering : Command::kVkEndRenderPass;
      const uintmax_t* const first_args = stream;
      const uint32_t first_profile_scope =
          is_dynamic ? reinterpret_cast<const ArgsVkBeginRendering*>(first_args)->profile_scope
                     : reinterpret_cast<const ArgsVkBeginRenderPass*>(first_args)->profile_scope;
      const bool first_mergeable =
          is_dynamic
              ? is_begin_rendering_mergeable(*reinterpret_cast<const ArgsVkBeginRendering*>(first_args),
                                             first_args)
              : (shared_memory_buffer != VK_NULL_HANDLE &&
                 is_begin_rp_mergeable(*reinterpret_cast<const ArgsVkBeginRenderPass*>(first_args)));

      if (first_mergeable) {
        const uintmax_t* const first_body = stream + header.arguments_size_elements;
        const size_t rem_after_first_begin = stream_remaining - header.arguments_size_elements;
        const uintmax_t* first_end_cmd_header = nullptr;
        const uintmax_t* chain_end_cursor = nullptr;
        size_t chain_rem_after_end = 0;

        if (find_pass_end(end_cmd, first_body, rem_after_first_begin, first_end_cmd_header,
                          chain_end_cursor, chain_rem_after_end)) {
          VkExtent2D merged_extent =
              is_dynamic ? reinterpret_cast<const ArgsVkBeginRendering*>(first_args)->render_area.extent
                         : reinterpret_cast<const ArgsVkBeginRenderPass*>(first_args)->render_area.extent;
          const VkExtent2D first_full_overwrite_extent =
              is_dynamic
                  ? reinterpret_cast<const ArgsVkBeginRendering*>(first_args)->full_overwrite_extent
                  : VkExtent2D{0, 0};
          MergedRenderingState merged_rendering_state;
          if (is_dynamic) {
            init_rendering_state(*reinterpret_cast<const ArgsVkBeginRendering*>(first_args),
                                 first_args, is_clear_only_pass(first_body, first_end_cmd_header),
                                 merged_rendering_state);
          }
          uint32_t merged_profile_scope = first_profile_scope;
          uint32_t merged_pass_count = 1;
          chain_hoisted_copies.clear();
          chain_hoisted_intervals.clear();
          VkPipelineStageFlags pre_copy_src_stages = 0;
          VkAccessFlags pre_copy_src_access = 0;
          VkPipelineStageFlags post_copy_dst_stages = 0;
          VkAccessFlags post_copy_dst_access = 0;
          VkDeviceSize min_dst_offset = std::numeric_limits<VkDeviceSize>::max();
          VkDeviceSize max_dst_end = 0;

          const uintmax_t* scan_cursor = chain_end_cursor;
          size_t scan_rem = chain_rem_after_end;
          while (scan_rem) {
            bool gap_ok = true;
            bool found_next_begin = false;
            const uintmax_t* next_args = nullptr;
            uint32_t next_arg_elements = 0;
            size_t rem_at_next_args = 0;

            gap_copies.clear();
            gap_intervals.clear();
            VkPipelineStageFlags gap_pre_stages = 0;
            VkAccessFlags gap_pre_access = 0;
            VkPipelineStageFlags gap_post_stages = 0;
            VkAccessFlags gap_post_access = 0;
            bool gap_had_barrier = false;

            while (scan_rem) {
              const CommandHeader& gh = *reinterpret_cast<const CommandHeader*>(scan_cursor);
              scan_cursor += kCommandHeaderSizeElements;
              scan_rem -= kCommandHeaderSizeElements;

              if (gh.command == begin_cmd) {
                next_args = scan_cursor;
                next_arg_elements = gh.arguments_size_elements;
                rem_at_next_args = scan_rem;
                found_next_begin = true;
                break;
              }

              switch (gh.command) {
                case Command::kVkCopyBuffer: {
                  if (shared_memory_buffer == VK_NULL_HANDLE) {
                    gap_ok = false;
                    break;
                  }
                  const auto& ca = *reinterpret_cast<const ArgsVkCopyBuffer*>(scan_cursor);
                  if (ca.dst_buffer != shared_memory_buffer ||
                      ca.src_buffer == shared_memory_buffer || ca.region_count == 0) {
                    gap_ok = false;
                    break;
                  }
                  const VkBufferCopy* regions = reinterpret_cast<const VkBufferCopy*>(
                      reinterpret_cast<const uint8_t*>(scan_cursor) +
                      rex::align(sizeof(ArgsVkCopyBuffer), alignof(VkBufferCopy)));
                  for (uint32_t ri = 0; ri < ca.region_count; ++ri) {
                    const VkBufferCopy& r = regions[ri];
                    if (r.size == 0) {
                      continue;
                    }
                    if (r.size > std::numeric_limits<VkDeviceSize>::max() - r.dstOffset) {
                      gap_ok = false;
                      break;
                    }
                    const VkDeviceSize r_end = r.dstOffset + r.size;
                    if (OverlapsAnyInterval(shared_memory_written_intervals, r.dstOffset, r_end) ||
                        OverlapsAnyInterval(chain_hoisted_intervals, r.dstOffset, r_end) ||
                        OverlapsAnyInterval(gap_intervals, r.dstOffset, r_end)) {
                      gap_ok = false;
                      break;
                    }
                    InsertMergedInterval(gap_intervals, r.dstOffset, r_end);
                  }
                  if (gap_ok) {
                    gap_copies.push_back({ca.src_buffer, ca.region_count, regions});
                  }
                } break;

                case Command::kVkPipelineBarrier: {
                  if (shared_memory_buffer == VK_NULL_HANDLE) {
                    gap_ok = false;
                    break;
                  }
                  const auto& ba = *reinterpret_cast<const ArgsVkPipelineBarrier*>(scan_cursor);
                  if (ba.memory_barrier_count != 0 || ba.image_memory_barrier_count != 0 ||
                      ba.buffer_memory_barrier_count == 0) {
                    gap_ok = false;
                    break;
                  }
                  size_t boff = rex::align(sizeof(ArgsVkPipelineBarrier),
                                           alignof(VkBufferMemoryBarrier));
                  const auto* bms = reinterpret_cast<const VkBufferMemoryBarrier*>(
                      reinterpret_cast<const uint8_t*>(scan_cursor) + boff);
                  for (uint32_t bi = 0; bi < ba.buffer_memory_barrier_count; ++bi) {
                    if (bms[bi].buffer != shared_memory_buffer ||
                        ((bms[bi].srcAccessMask | bms[bi].dstAccessMask) &
                         VK_ACCESS_SHADER_WRITE_BIT) != 0) {
                      gap_ok = false;
                      break;
                    }
                    if (bms[bi].dstAccessMask & VK_ACCESS_TRANSFER_WRITE_BIT) {
                      gap_pre_stages |=
                          (ba.src_stage_mask &
                           ~(VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT |
                             VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT));
                      gap_pre_access |= bms[bi].srcAccessMask;
                    } else {
                      gap_post_stages |=
                          (ba.dst_stage_mask &
                           ~(VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT |
                             VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT));
                      gap_post_access |= (bms[bi].dstAccessMask & ~VK_ACCESS_TRANSFER_WRITE_BIT);
                    }
                  }
                  gap_had_barrier = true;
                } break;

                case Command::kVkBindPipeline: {
                  const auto& pa = *reinterpret_cast<const ArgsVkBindPipeline*>(scan_cursor);
                  if (pa.pipeline_bind_point != VK_PIPELINE_BIND_POINT_GRAPHICS) {
                    gap_ok = false;
                  }
                } break;

                case Command::kVkBindDescriptorSets: {
                  const auto& da = *reinterpret_cast<const ArgsVkBindDescriptorSets*>(scan_cursor);
                  if (da.pipeline_bind_point != VK_PIPELINE_BIND_POINT_GRAPHICS) {
                    gap_ok = false;
                  }
                } break;

                case Command::kVkPushConstants: {
                  const auto& pca = *reinterpret_cast<const ArgsVkPushConstants*>(scan_cursor);
                  if ((pca.stage_flags & VK_SHADER_STAGE_COMPUTE_BIT) != 0) {
                    gap_ok = false;
                  }
                } break;

                case Command::kVkSetViewport:
                case Command::kVkSetScissor:
                case Command::kVkSetDepthBias:
                case Command::kVkSetBlendConstants:
                case Command::kVkSetStencilCompareMask:
                case Command::kVkSetStencilReference:
                case Command::kVkSetStencilWriteMask:
                case Command::kVkBindIndexBuffer:
                case Command::kVkBindVertexBuffers:
                  break;

                default:
                  gap_ok = false;
                  break;
              }

              if (!gap_ok) {
                break;
              }
              scan_cursor += gh.arguments_size_elements;
              scan_rem -= gh.arguments_size_elements;
            }

            if (!gap_ok || !found_next_begin || (gap_had_barrier && gap_copies.empty())) {
              break;
            }

            const uintmax_t* const next_body = next_args + next_arg_elements;
            const uintmax_t* next_end_cmd_header = nullptr;
            const uintmax_t* next_end_cursor = nullptr;
            size_t next_rem_after_end = 0;
            if (!find_pass_end(end_cmd, next_body, rem_at_next_args - next_arg_elements,
                               next_end_cmd_header, next_end_cursor, next_rem_after_end)) {
              break;
            }

            bool compat = false;
            if (is_dynamic) {
              const auto& next_rendering = *reinterpret_cast<const ArgsVkBeginRendering*>(next_args);
              if (is_begin_rendering_mergeable(next_rendering, next_args)) {
                compat = try_merge_rendering_state(
                    merged_rendering_state, next_rendering, next_args,
                    is_clear_only_pass(next_body, next_end_cmd_header));
              }
            } else {
              compat = are_begin_rp_compatible(
                  *reinterpret_cast<const ArgsVkBeginRenderPass*>(first_args),
                  *reinterpret_cast<const ArgsVkBeginRenderPass*>(next_args));
            }
            if (!compat) {
              break;
            }

            const VkExtent2D next_extent =
                is_dynamic ? reinterpret_cast<const ArgsVkBeginRendering*>(next_args)
                                 ->render_area.extent
                           : reinterpret_cast<const ArgsVkBeginRenderPass*>(next_args)
                                 ->render_area.extent;
            merged_extent.width = std::max(merged_extent.width, next_extent.width);
            merged_extent.height = std::max(merged_extent.height, next_extent.height);

            const uint32_t next_profile_scope =
                is_dynamic
                    ? reinterpret_cast<const ArgsVkBeginRendering*>(next_args)->profile_scope
                    : reinterpret_cast<const ArgsVkBeginRenderPass*>(next_args)->profile_scope;
            constexpr uint32_t kDrawsScope =
                uint32_t(VulkanCommandProcessor::GpuProfileScope::kDraws);
            constexpr uint32_t kScopeCount =
                uint32_t(VulkanCommandProcessor::GpuProfileScope::kCount);
            if (next_profile_scope == kDrawsScope) {
              merged_profile_scope = kDrawsScope;
            } else if (merged_profile_scope >= kScopeCount && next_profile_scope < kScopeCount) {
              merged_profile_scope = next_profile_scope;
            }

            for (const HoistedCopyBatch& batch : gap_copies) {
              chain_hoisted_copies.push_back(batch);
            }
            for (const auto& interval : gap_intervals) {
              InsertMergedInterval(chain_hoisted_intervals, interval.first, interval.second);
              min_dst_offset = std::min(min_dst_offset, interval.first);
              max_dst_end = std::max(max_dst_end, interval.second);
            }
            pre_copy_src_stages |= gap_pre_stages;
            pre_copy_src_access |= gap_pre_access;
            post_copy_dst_stages |= gap_post_stages;
            post_copy_dst_access |= gap_post_access;

            chain_end_cursor = next_end_cursor;
            chain_rem_after_end = next_rem_after_end;
            scan_cursor = chain_end_cursor;
            scan_rem = chain_rem_after_end;
            ++merged_pass_count;
          }

          if (is_dynamic || merged_pass_count >= 2) {
            if (!chain_hoisted_copies.empty() && max_dst_end > min_dst_offset) {
              const VkDeviceSize barrier_size = max_dst_end - min_dst_offset;
              for (const auto& interval : chain_hoisted_intervals) {
                InsertMergedInterval(shared_memory_written_intervals, interval.first,
                                     interval.second);
              }
              VkBufferMemoryBarrier pre_barrier = {};
              pre_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
              pre_barrier.srcAccessMask = pre_copy_src_access | VK_ACCESS_TRANSFER_WRITE_BIT;
              pre_barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
              pre_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
              pre_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
              pre_barrier.buffer = shared_memory_buffer;
              pre_barrier.offset = min_dst_offset;
              pre_barrier.size = barrier_size;
              dfn.vkCmdPipelineBarrier(
                  command_buffer,
                  pre_copy_src_stages | VK_PIPELINE_STAGE_TRANSFER_BIT |
                      VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1, &pre_barrier, 0, nullptr);

              for (const HoistedCopyBatch& batch : chain_hoisted_copies) {
                dfn.vkCmdCopyBuffer(command_buffer, batch.src_buffer, shared_memory_buffer,
                                    batch.region_count, batch.regions);
              }

              VkBufferMemoryBarrier post_barrier = {};
              post_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
              post_barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
              post_barrier.dstAccessMask = post_copy_dst_access | VK_ACCESS_INDEX_READ_BIT |
                                           VK_ACCESS_SHADER_READ_BIT;
              post_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
              post_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
              post_barrier.buffer = shared_memory_buffer;
              post_barrier.offset = min_dst_offset;
              post_barrier.size = barrier_size;
              dfn.vkCmdPipelineBarrier(
                  command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                  post_copy_dst_stages | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT |
                      VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  0, 0, nullptr, 1, &post_barrier, 0, nullptr);
            }

            skipped_clear_cmds.clear();
            if (is_dynamic) {
              merged_rendering_state.render_area.extent = merged_extent;

              bool preview_has_scissor = has_scissor;
              VkRect2D preview_scissor = running_scissor;
              bool has_drawn_yet = false;
              bool saw_preceding_stencil_write_mask = false;
              uint32_t unskipped_clears = 0;
              uint32_t draw_count = 0;
              bool single_quad_full_scissor = false;

              const uintmax_t* p = first_body;
              while (p < chain_end_cursor) {
                const CommandHeader& ih = *reinterpret_cast<const CommandHeader*>(p);
                const uintmax_t* args_ptr = p + kCommandHeaderSizeElements;
                if (ih.command != Command::kVkBeginRenderPass &&
                    ih.command != Command::kVkEndRenderPass &&
                    ih.command != Command::kVkBeginRendering &&
                    ih.command != Command::kVkEndRendering &&
                    ih.command != Command::kVkCopyBuffer &&
                    ih.command != Command::kVkPipelineBarrier) {
                  switch (ih.command) {
                    case Command::kVkSetScissor:
                      parse_scissor_cmd(args_ptr, preview_has_scissor, preview_scissor);
                      break;
                    case Command::kVkSetStencilWriteMask:
                      if (!has_drawn_yet) {
                        saw_preceding_stencil_write_mask = true;
                      }
                      break;
                    case Command::kVkClearAttachments:
                      if (!has_drawn_yet && try_fold_clear(args_ptr, merged_rendering_state)) {
                        skipped_clear_cmds.push_back(args_ptr);
                      } else {
                        ++unskipped_clears;
                      }
                      break;
                    case Command::kVkDraw: {
                      ++draw_count;
                      if (draw_count == 1) {
                        const auto& da = *reinterpret_cast<const ArgsVkDraw*>(args_ptr);
                        single_quad_full_scissor =
                            (da.vertex_count == 6 && da.instance_count == 1 &&
                             !saw_preceding_stencil_write_mask && unskipped_clears == 0 &&
                             preview_has_scissor &&
                             scissor_covers_render_area(preview_scissor,
                                                        merged_rendering_state.render_area));
                      }
                      has_drawn_yet = true;
                    } break;
                    case Command::kVkDrawIndexed:
                      ++draw_count;
                      has_drawn_yet = true;
                      break;
                    default:
                      break;
                  }
                }
                p = args_ptr + ih.arguments_size_elements;
              }

              (void)single_quad_full_scissor;
              if (first_profile_scope ==
                      uint32_t(VulkanCommandProcessor::GpuProfileScope::kEdramCopy) &&
                  merged_rendering_state.layer_count == 1 && unskipped_clears == 0 &&
                  draw_count >= 1 && first_full_overwrite_extent.width > 0 &&
                  first_full_overwrite_extent.height > 0 &&
                  first_full_overwrite_extent.width >=
                      merged_rendering_state.render_area.extent.width &&
                  first_full_overwrite_extent.height >=
                      merged_rendering_state.render_area.extent.height) {
                for (uint32_t i = 0; i < merged_rendering_state.color_attachment_count; ++i) {
                  if (IsRenderingAttachmentActive(merged_rendering_state.color_attachments[i]) &&
                      merged_rendering_state.color_attachments[i].loadOp ==
                          VK_ATTACHMENT_LOAD_OP_LOAD) {
                    merged_rendering_state.color_attachments[i].loadOp =
                        VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                  }
                }
                if (!REXCVAR_GET(depth_transfer_not_equal_test) &&
                    merged_rendering_state.has_depth_attachment &&
                    IsRenderingAttachmentActive(merged_rendering_state.depth_attachment) &&
                    merged_rendering_state.depth_attachment.loadOp == VK_ATTACHMENT_LOAD_OP_LOAD) {
                  merged_rendering_state.depth_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                }
                if (merged_rendering_state.has_stencil_attachment &&
                    IsRenderingAttachmentActive(merged_rendering_state.stencil_attachment) &&
                    merged_rendering_state.stencil_attachment.loadOp ==
                        VK_ATTACHMENT_LOAD_OP_LOAD) {
                  merged_rendering_state.stencil_attachment.loadOp =
                      VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                }
              }

              if (gpu_profile_enabled) {
                constexpr uint32_t kScopeCount =
                    uint32_t(VulkanCommandProcessor::GpuProfileScope::kCount);
                if (merged_profile_scope < kScopeCount) {
                  command_processor_.RecordExecutedRenderPass();
                  ensure_profile_scope(merged_profile_scope);
                } else {
                  close_profile_span();
                }
              }

              VkRenderingInfo rendering_info = {};
              rendering_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
              rendering_info.flags = merged_rendering_state.flags;
              rendering_info.renderArea = merged_rendering_state.render_area;
              rendering_info.layerCount = merged_rendering_state.layer_count;
              rendering_info.viewMask = merged_rendering_state.view_mask;
              rendering_info.colorAttachmentCount = merged_rendering_state.color_attachment_count;
              rendering_info.pColorAttachments = merged_rendering_state.color_attachment_count
                                                     ? merged_rendering_state.color_attachments
                                                     : nullptr;
              rendering_info.pDepthAttachment = merged_rendering_state.has_depth_attachment
                                                    ? &merged_rendering_state.depth_attachment
                                                    : nullptr;
              rendering_info.pStencilAttachment = merged_rendering_state.has_stencil_attachment
                                                      ? &merged_rendering_state.stencil_attachment
                                                      : nullptr;
              dfn.vkCmdBeginRendering(command_buffer, &rendering_info);
            } else {
              auto* mutable_args = reinterpret_cast<ArgsVkBeginRenderPass*>(
                  const_cast<uintmax_t*>(first_args));
              mutable_args->render_area.extent = merged_extent;

              if (gpu_profile_enabled) {
                constexpr uint32_t kScopeCount =
                    uint32_t(VulkanCommandProcessor::GpuProfileScope::kCount);
                if (merged_profile_scope < kScopeCount) {
                  command_processor_.RecordExecutedRenderPass();
                  ensure_profile_scope(merged_profile_scope);
                } else {
                  close_profile_span();
                }
              }
              ExecuteSingleCommand(command_buffer, dfn, begin_cmd, first_args);
            }

            const uintmax_t* inner = first_body;
            while (inner < chain_end_cursor) {
              const CommandHeader& ih = *reinterpret_cast<const CommandHeader*>(inner);
              inner += kCommandHeaderSizeElements;
              if (ih.command != Command::kVkBeginRenderPass &&
                  ih.command != Command::kVkEndRenderPass &&
                  ih.command != Command::kVkBeginRendering &&
                  ih.command != Command::kVkEndRendering &&
                  ih.command != Command::kVkCopyBuffer &&
                  ih.command != Command::kVkPipelineBarrier) {
                bool skip_cmd = false;
                if (ih.command == Command::kVkClearAttachments) {
                  for (const uintmax_t* skipped_ptr : skipped_clear_cmds) {
                    if (skipped_ptr == inner) {
                      skip_cmd = true;
                      break;
                    }
                  }
                }
                if (!skip_cmd) {
                  if (ih.command == Command::kVkSetScissor) {
                    parse_scissor_cmd(inner, has_scissor, running_scissor);
                  }
                  ExecuteSingleCommand(command_buffer, dfn, ih.command, inner);
                }
              }
              inner += ih.arguments_size_elements;
            }

            if (gpu_profile_enabled && active_rp_span.valid()) {
              const uint32_t next_scope =
                  find_next_profile_scope(chain_end_cursor, chain_rem_after_end);
              if (next_scope != active_rp_span_scope) {
                close_profile_span();
              }
            }
            ExecuteSingleCommand(command_buffer, dfn, end_cmd, nullptr);
            shared_memory_written_intervals.clear();

            stream = chain_end_cursor;
            stream_remaining = chain_rem_after_end;
            continue;
          }
        }
      }
    }

    if (header.command == Command::kVkBeginRenderPass ||
        header.command == Command::kVkBeginRendering) {
      if (gpu_profile_enabled) {
        const uint32_t profile_scope =
            (header.command == Command::kVkBeginRendering)
                ? reinterpret_cast<const ArgsVkBeginRendering*>(stream)->profile_scope
                : reinterpret_cast<const ArgsVkBeginRenderPass*>(stream)->profile_scope;
        if (profile_scope < uint32_t(VulkanCommandProcessor::GpuProfileScope::kCount)) {
          command_processor_.RecordExecutedRenderPass();
          ensure_profile_scope(profile_scope);
        } else {
          close_profile_span();
        }
      }
    } else if (header.command == Command::kVkDispatch) {
      if (gpu_profile_enabled) {
        const uint32_t dispatch_scope =
            reinterpret_cast<const ArgsVkDispatch*>(stream)->profile_scope;
        ensure_profile_scope(dispatch_scope);
      }
      ExecuteSingleCommand(command_buffer, dfn, header.command, stream);
      stream += header.arguments_size_elements;
      stream_remaining -= header.arguments_size_elements;
      if (gpu_profile_enabled && active_rp_span.valid()) {
        const uint32_t next_scope = find_next_profile_scope(stream, stream_remaining);
        if (next_scope != active_rp_span_scope) {
          close_profile_span();
        }
      }
      continue;
    } else if (header.command == Command::kVkCopyImage) {
      if (gpu_profile_enabled) {
        ensure_profile_scope(uint32_t(VulkanCommandProcessor::GpuProfileScope::kEdramCopyImg));
      }
      ExecuteSingleCommand(command_buffer, dfn, header.command, stream);
      stream += header.arguments_size_elements;
      stream_remaining -= header.arguments_size_elements;
      if (gpu_profile_enabled && active_rp_span.valid()) {
        const uint32_t next_scope = find_next_profile_scope(stream, stream_remaining);
        if (next_scope != active_rp_span_scope) {
          close_profile_span();
        }
      }
      continue;
    } else if (header.command == Command::kVkSetScissor) {
      parse_scissor_cmd(stream, has_scissor, running_scissor);
    } else if (header.command == Command::kVkCopyBuffer && shared_memory_buffer != VK_NULL_HANDLE) {
      const auto& ca = *reinterpret_cast<const ArgsVkCopyBuffer*>(stream);
      if (ca.dst_buffer == shared_memory_buffer && ca.region_count > 0) {
        const VkBufferCopy* regions = reinterpret_cast<const VkBufferCopy*>(
            reinterpret_cast<const uint8_t*>(stream) +
            rex::align(sizeof(ArgsVkCopyBuffer), alignof(VkBufferCopy)));
        for (uint32_t ri = 0; ri < ca.region_count; ++ri) {
          const VkBufferCopy& r = regions[ri];
          if (r.size > 0 && r.size <= std::numeric_limits<VkDeviceSize>::max() - r.dstOffset) {
            InsertMergedInterval(shared_memory_written_intervals, r.dstOffset,
                                 r.dstOffset + r.size);
          }
        }
      }
    }

    if (header.command == Command::kVkEndRenderPass ||
        header.command == Command::kVkEndRendering) {
      if (gpu_profile_enabled && active_rp_span.valid()) {
        const uint32_t next_scope = find_next_profile_scope(
            stream + header.arguments_size_elements,
            stream_remaining - header.arguments_size_elements);
        if (next_scope != active_rp_span_scope) {
          close_profile_span();
        }
      }
      ExecuteSingleCommand(command_buffer, dfn, header.command, stream);
      shared_memory_written_intervals.clear();
    } else {
      ExecuteSingleCommand(command_buffer, dfn, header.command, stream);
    }

    stream += header.arguments_size_elements;
    stream_remaining -= header.arguments_size_elements;
  }
  close_profile_span();
}

void DeferredCommandBuffer::ExecuteSingleCommand(VkCommandBuffer command_buffer,
                                                 const ui::vulkan::VulkanDevice::Functions& dfn,
                                                 Command command, const uintmax_t* stream) const {
    switch (command) {
      case Command::kVkBeginRenderPass: {
        auto& args = *reinterpret_cast<const ArgsVkBeginRenderPass*>(stream);
        size_t offset_bytes = sizeof(ArgsVkBeginRenderPass);
        VkRenderPassBeginInfo render_pass_begin_info;
        render_pass_begin_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        render_pass_begin_info.pNext = nullptr;
        render_pass_begin_info.renderPass = args.render_pass;
        render_pass_begin_info.framebuffer = args.framebuffer;
        render_pass_begin_info.renderArea = args.render_area;
        render_pass_begin_info.clearValueCount = args.clear_value_count;
        if (render_pass_begin_info.clearValueCount) {
          offset_bytes = rex::align(offset_bytes, alignof(VkClearValue));
          render_pass_begin_info.pClearValues = reinterpret_cast<const VkClearValue*>(
              reinterpret_cast<const uint8_t*>(stream) + offset_bytes);
          offset_bytes += sizeof(VkClearValue) * render_pass_begin_info.clearValueCount;
        } else {
          render_pass_begin_info.pClearValues = nullptr;
        }
        dfn.vkCmdBeginRenderPass(command_buffer, &render_pass_begin_info, args.contents);
      } break;

      case Command::kVkBeginQuery: {
        auto& args = *reinterpret_cast<const ArgsVkBeginQuery*>(stream);
        dfn.vkCmdBeginQuery(command_buffer, args.query_pool, args.query, args.flags);
      } break;

      case Command::kVkBindDescriptorSets: {
        auto& args = *reinterpret_cast<const ArgsVkBindDescriptorSets*>(stream);
        size_t offset_bytes =
            rex::align(sizeof(ArgsVkBindDescriptorSets), alignof(VkDescriptorSet));
        const VkDescriptorSet* descriptor_sets = reinterpret_cast<const VkDescriptorSet*>(
            reinterpret_cast<const uint8_t*>(stream) + offset_bytes);
        offset_bytes += sizeof(VkDescriptorSet) * args.descriptor_set_count;
        const uint32_t* dynamic_offsets = nullptr;
        if (args.dynamic_offset_count) {
          offset_bytes = rex::align(offset_bytes, alignof(uint32_t));
          dynamic_offsets = reinterpret_cast<const uint32_t*>(
              reinterpret_cast<const uint8_t*>(stream) + offset_bytes);
          offset_bytes += sizeof(uint32_t) * args.dynamic_offset_count;
        }
        dfn.vkCmdBindDescriptorSets(command_buffer, args.pipeline_bind_point, args.layout,
                                    args.first_set, args.descriptor_set_count, descriptor_sets,
                                    args.dynamic_offset_count, dynamic_offsets);
      } break;

      case Command::kVkBindIndexBuffer: {
        auto& args = *reinterpret_cast<const ArgsVkBindIndexBuffer*>(stream);
        dfn.vkCmdBindIndexBuffer(command_buffer, args.buffer, args.offset, args.index_type);
      } break;

      case Command::kVkBindPipeline: {
        auto& args = *reinterpret_cast<const ArgsVkBindPipeline*>(stream);
        dfn.vkCmdBindPipeline(command_buffer, args.pipeline_bind_point, args.pipeline);
      } break;

      case Command::kVkBindVertexBuffers: {
        auto& args = *reinterpret_cast<const ArgsVkBindVertexBuffers*>(stream);
        size_t offset_bytes = rex::align(sizeof(ArgsVkBindVertexBuffers), alignof(VkBuffer));
        const VkBuffer* buffers = reinterpret_cast<const VkBuffer*>(
            reinterpret_cast<const uint8_t*>(stream) + offset_bytes);
        offset_bytes =
            rex::align(offset_bytes + sizeof(VkBuffer) * args.binding_count, alignof(VkDeviceSize));
        const VkDeviceSize* offsets = reinterpret_cast<const VkDeviceSize*>(
            reinterpret_cast<const uint8_t*>(stream) + offset_bytes);
        dfn.vkCmdBindVertexBuffers(command_buffer, args.first_binding, args.binding_count, buffers,
                                   offsets);
      } break;

      case Command::kVkClearAttachments: {
        auto& args = *reinterpret_cast<const ArgsVkClearAttachments*>(stream);
        size_t offset_bytes =
            rex::align(sizeof(ArgsVkClearAttachments), alignof(VkClearAttachment));
        const VkClearAttachment* attachments = reinterpret_cast<const VkClearAttachment*>(
            reinterpret_cast<const uint8_t*>(stream) + offset_bytes);
        offset_bytes = rex::align(offset_bytes + sizeof(VkClearAttachment) * args.attachment_count,
                                  alignof(VkClearRect));
        const VkClearRect* rects = reinterpret_cast<const VkClearRect*>(
            reinterpret_cast<const uint8_t*>(stream) + offset_bytes);
        dfn.vkCmdClearAttachments(command_buffer, args.attachment_count, attachments,
                                  args.rect_count, rects);
      } break;

      case Command::kVkClearColorImage: {
        auto& args = *reinterpret_cast<const ArgsVkClearColorImage*>(stream);
        dfn.vkCmdClearColorImage(
            command_buffer, args.image, args.image_layout, &args.color, args.range_count,
            reinterpret_cast<const VkImageSubresourceRange*>(
                reinterpret_cast<const uint8_t*>(stream) +
                rex::align(sizeof(ArgsVkClearColorImage), alignof(VkImageSubresourceRange))));
      } break;

      case Command::kVkCopyBuffer: {
        auto& args = *reinterpret_cast<const ArgsVkCopyBuffer*>(stream);
        dfn.vkCmdCopyBuffer(command_buffer, args.src_buffer, args.dst_buffer, args.region_count,
                            reinterpret_cast<const VkBufferCopy*>(
                                reinterpret_cast<const uint8_t*>(stream) +
                                rex::align(sizeof(ArgsVkCopyBuffer), alignof(VkBufferCopy))));
      } break;

      case Command::kVkCopyBufferToImage: {
        auto& args = *reinterpret_cast<const ArgsVkCopyBufferToImage*>(stream);
        dfn.vkCmdCopyBufferToImage(
            command_buffer, args.src_buffer, args.dst_image, args.dst_image_layout,
            args.region_count,
            reinterpret_cast<const VkBufferImageCopy*>(
                reinterpret_cast<const uint8_t*>(stream) +
                rex::align(sizeof(ArgsVkCopyBufferToImage), alignof(VkBufferImageCopy))));
      } break;

      case Command::kVkCopyImage: {
        auto& args = *reinterpret_cast<const ArgsVkCopyImage*>(stream);
        dfn.vkCmdCopyImage(
            command_buffer, args.src_image, args.src_image_layout, args.dst_image,
            args.dst_image_layout, args.region_count,
            reinterpret_cast<const VkImageCopy*>(
                reinterpret_cast<const uint8_t*>(stream) +
                rex::align(sizeof(ArgsVkCopyImage), alignof(VkImageCopy))));
      } break;

      case Command::kVkCopyQueryPoolResults: {
        auto& args = *reinterpret_cast<const ArgsVkCopyQueryPoolResults*>(stream);
        dfn.vkCmdCopyQueryPoolResults(command_buffer, args.query_pool, args.first_query,
                                      args.query_count, args.dst_buffer, args.dst_offset,
                                      args.stride, args.flags);
      } break;

      case Command::kVkDispatch: {
        auto& args = *reinterpret_cast<const ArgsVkDispatch*>(stream);
        dfn.vkCmdDispatch(command_buffer, args.group_count_x, args.group_count_y,
                          args.group_count_z);
      } break;

      case Command::kVkDraw: {
        auto& args = *reinterpret_cast<const ArgsVkDraw*>(stream);
        dfn.vkCmdDraw(command_buffer, args.vertex_count, args.instance_count, args.first_vertex,
                      args.first_instance);
      } break;

      case Command::kVkDrawIndexed: {
        auto& args = *reinterpret_cast<const ArgsVkDrawIndexed*>(stream);
        dfn.vkCmdDrawIndexed(command_buffer, args.index_count, args.instance_count,
                             args.first_index, args.vertex_offset, args.first_instance);
      } break;

      case Command::kVkEndQuery: {
        auto& args = *reinterpret_cast<const ArgsVkEndQuery*>(stream);
        dfn.vkCmdEndQuery(command_buffer, args.query_pool, args.query);
      } break;

      case Command::kVkEndRenderPass:
        dfn.vkCmdEndRenderPass(command_buffer);
        break;

      case Command::kVkBeginRendering: {
        auto& args = *reinterpret_cast<const ArgsVkBeginRendering*>(stream);
        size_t offset_bytes =
            rex::align(sizeof(ArgsVkBeginRendering), alignof(VkRenderingAttachmentInfo));
        const VkRenderingAttachmentInfo* color_attachments =
            args.color_attachment_count
                ? reinterpret_cast<const VkRenderingAttachmentInfo*>(
                      reinterpret_cast<const uint8_t*>(stream) + offset_bytes)
                : nullptr;
        offset_bytes += sizeof(VkRenderingAttachmentInfo) * args.color_attachment_count;
        const VkRenderingAttachmentInfo* depth_attachment =
            args.has_depth_attachment ? reinterpret_cast<const VkRenderingAttachmentInfo*>(
                                            reinterpret_cast<const uint8_t*>(stream) + offset_bytes)
                                      : nullptr;
        if (args.has_depth_attachment) {
          offset_bytes += sizeof(VkRenderingAttachmentInfo);
        }
        const VkRenderingAttachmentInfo* stencil_attachment =
            args.has_stencil_attachment
                ? reinterpret_cast<const VkRenderingAttachmentInfo*>(
                      reinterpret_cast<const uint8_t*>(stream) + offset_bytes)
                : nullptr;
        VkRenderingInfo rendering_info = {};
        rendering_info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        rendering_info.flags = args.flags;
        rendering_info.renderArea = args.render_area;
        rendering_info.layerCount = args.layer_count;
        rendering_info.viewMask = args.view_mask;
        rendering_info.colorAttachmentCount = args.color_attachment_count;
        rendering_info.pColorAttachments = color_attachments;
        rendering_info.pDepthAttachment = depth_attachment;
        rendering_info.pStencilAttachment = stencil_attachment;
        dfn.vkCmdBeginRendering(command_buffer, &rendering_info);
      } break;

      case Command::kVkEndRendering:
        dfn.vkCmdEndRendering(command_buffer);
        break;

      case Command::kVkPipelineBarrier: {
        auto& args = *reinterpret_cast<const ArgsVkPipelineBarrier*>(stream);
        size_t barrier_offset_bytes = sizeof(ArgsVkPipelineBarrier);
        const VkMemoryBarrier* memory_barriers = nullptr;
        if (args.memory_barrier_count) {
          barrier_offset_bytes = rex::align(barrier_offset_bytes, alignof(VkMemoryBarrier));
          memory_barriers = reinterpret_cast<const VkMemoryBarrier*>(
              reinterpret_cast<const uint8_t*>(stream) + barrier_offset_bytes);
          barrier_offset_bytes += sizeof(VkMemoryBarrier) * args.memory_barrier_count;
        }
        const VkBufferMemoryBarrier* buffer_memory_barriers = nullptr;
        if (args.buffer_memory_barrier_count) {
          barrier_offset_bytes = rex::align(barrier_offset_bytes, alignof(VkBufferMemoryBarrier));
          buffer_memory_barriers = reinterpret_cast<const VkBufferMemoryBarrier*>(
              reinterpret_cast<const uint8_t*>(stream) + barrier_offset_bytes);
          barrier_offset_bytes += sizeof(VkBufferMemoryBarrier) * args.buffer_memory_barrier_count;
        }
        const VkImageMemoryBarrier* image_memory_barriers = nullptr;
        if (args.image_memory_barrier_count) {
          barrier_offset_bytes = rex::align(barrier_offset_bytes, alignof(VkImageMemoryBarrier));
          image_memory_barriers = reinterpret_cast<const VkImageMemoryBarrier*>(
              reinterpret_cast<const uint8_t*>(stream) + barrier_offset_bytes);
          barrier_offset_bytes += sizeof(VkImageMemoryBarrier) * args.image_memory_barrier_count;
        }
        dfn.vkCmdPipelineBarrier(command_buffer, args.src_stage_mask, args.dst_stage_mask,
                                 args.dependency_flags, args.memory_barrier_count, memory_barriers,
                                 args.buffer_memory_barrier_count, buffer_memory_barriers,
                                 args.image_memory_barrier_count, image_memory_barriers);
      } break;

      case Command::kVkPushConstants: {
        auto& args = *reinterpret_cast<const ArgsVkPushConstants*>(stream);
        dfn.vkCmdPushConstants(
            command_buffer, args.layout, args.stage_flags, args.offset, args.size,
            reinterpret_cast<const uint8_t*>(stream) + sizeof(ArgsVkPushConstants));
      } break;

      case Command::kVkResetQueryPool: {
        auto& args = *reinterpret_cast<const ArgsVkResetQueryPool*>(stream);
        dfn.vkCmdResetQueryPool(command_buffer, args.query_pool, args.first_query,
                                args.query_count);
      } break;

      case Command::kVkSetBlendConstants: {
        auto& args = *reinterpret_cast<const ArgsVkSetBlendConstants*>(stream);
        dfn.vkCmdSetBlendConstants(command_buffer, args.blend_constants);
      } break;

      case Command::kVkSetDepthBias: {
        auto& args = *reinterpret_cast<const ArgsVkSetDepthBias*>(stream);
        dfn.vkCmdSetDepthBias(command_buffer, args.depth_bias_constant_factor,
                              args.depth_bias_clamp, args.depth_bias_slope_factor);
      } break;

      case Command::kVkSetScissor: {
        auto& args = *reinterpret_cast<const ArgsVkSetScissor*>(stream);
        dfn.vkCmdSetScissor(command_buffer, args.first_scissor, args.scissor_count,
                            reinterpret_cast<const VkRect2D*>(
                                reinterpret_cast<const uint8_t*>(stream) +
                                rex::align(sizeof(ArgsVkSetScissor), alignof(VkRect2D))));
      } break;

      case Command::kVkSetStencilCompareMask: {
        auto& args = *reinterpret_cast<const ArgsSetStencilMaskReference*>(stream);
        dfn.vkCmdSetStencilCompareMask(command_buffer, args.face_mask, args.mask_reference);
      } break;

      case Command::kVkSetStencilReference: {
        auto& args = *reinterpret_cast<const ArgsSetStencilMaskReference*>(stream);
        dfn.vkCmdSetStencilReference(command_buffer, args.face_mask, args.mask_reference);
      } break;

      case Command::kVkSetStencilWriteMask: {
        auto& args = *reinterpret_cast<const ArgsSetStencilMaskReference*>(stream);
        dfn.vkCmdSetStencilWriteMask(command_buffer, args.face_mask, args.mask_reference);
      } break;

      case Command::kVkSetViewport: {
        auto& args = *reinterpret_cast<const ArgsVkSetViewport*>(stream);
        dfn.vkCmdSetViewport(command_buffer, args.first_viewport, args.viewport_count,
                             reinterpret_cast<const VkViewport*>(
                                 reinterpret_cast<const uint8_t*>(stream) +
                                 rex::align(sizeof(ArgsVkSetViewport), alignof(VkViewport))));
      } break;

      case Command::kVkWriteTimestamp: {
        auto& args = *reinterpret_cast<const ArgsVkWriteTimestamp*>(stream);
        dfn.vkCmdWriteTimestamp(command_buffer, args.pipeline_stage, args.query_pool, args.query);
      } break;

      default:
        assert_unhandled_case(command);
        break;
    }
}

void DeferredCommandBuffer::CmdVkDispatch(uint32_t group_count_x, uint32_t group_count_y,
                                          uint32_t group_count_z) {
  auto& args = *reinterpret_cast<ArgsVkDispatch*>(
      WriteCommand(Command::kVkDispatch, sizeof(ArgsVkDispatch)));
  args.group_count_x = group_count_x;
  args.group_count_y = group_count_y;
  args.group_count_z = group_count_z;
  args.profile_scope = command_processor_.GetActiveDeferredProfileScope();
}

void DeferredCommandBuffer::CmdVkPipelineBarrier(
    VkPipelineStageFlags src_stage_mask, VkPipelineStageFlags dst_stage_mask,
    VkDependencyFlags dependency_flags, uint32_t memory_barrier_count,
    const VkMemoryBarrier* memory_barriers, uint32_t buffer_memory_barrier_count,
    const VkBufferMemoryBarrier* buffer_memory_barriers, uint32_t image_memory_barrier_count,
    const VkImageMemoryBarrier* image_memory_barriers) {
  size_t arguments_size = sizeof(ArgsVkPipelineBarrier);
  size_t memory_barriers_offset = 0;
  if (memory_barrier_count) {
    arguments_size = rex::align(arguments_size, alignof(VkMemoryBarrier));
    memory_barriers_offset = arguments_size;
    arguments_size += sizeof(VkMemoryBarrier) * memory_barrier_count;
  }
  size_t buffer_memory_barriers_offset = 0;
  if (buffer_memory_barrier_count) {
    arguments_size = rex::align(arguments_size, alignof(VkBufferMemoryBarrier));
    buffer_memory_barriers_offset = arguments_size;
    arguments_size += sizeof(VkBufferMemoryBarrier) * buffer_memory_barrier_count;
  }
  size_t image_memory_barriers_offset = 0;
  if (image_memory_barrier_count) {
    arguments_size = rex::align(arguments_size, alignof(VkImageMemoryBarrier));
    image_memory_barriers_offset = arguments_size;
    arguments_size += sizeof(VkImageMemoryBarrier) * image_memory_barrier_count;
  }
  uint8_t* args_ptr =
      reinterpret_cast<uint8_t*>(WriteCommand(Command::kVkPipelineBarrier, arguments_size));
  auto& args = *reinterpret_cast<ArgsVkPipelineBarrier*>(args_ptr);
  args.src_stage_mask = src_stage_mask;
  args.dst_stage_mask = dst_stage_mask;
  args.dependency_flags = dependency_flags;
  args.memory_barrier_count = memory_barrier_count;
  args.buffer_memory_barrier_count = buffer_memory_barrier_count;
  args.image_memory_barrier_count = image_memory_barrier_count;
  if (memory_barrier_count) {
    std::memcpy(args_ptr + memory_barriers_offset, memory_barriers,
                sizeof(VkMemoryBarrier) * memory_barrier_count);
  }
  if (buffer_memory_barrier_count) {
    std::memcpy(args_ptr + buffer_memory_barriers_offset, buffer_memory_barriers,
                sizeof(VkBufferMemoryBarrier) * buffer_memory_barrier_count);
  }
  if (image_memory_barrier_count) {
    std::memcpy(args_ptr + image_memory_barriers_offset, image_memory_barriers,
                sizeof(VkImageMemoryBarrier) * image_memory_barrier_count);
  }
}

VkImageCopy* DeferredCommandBuffer::CmdCopyImageEmplace(VkImage src_image,
                                                        VkImageLayout src_image_layout,
                                                        VkImage dst_image,
                                                        VkImageLayout dst_image_layout,
                                                        uint32_t region_count) {
  const size_t header_size = rex::align(sizeof(ArgsVkCopyImage), alignof(VkImageCopy));
  uint8_t* args_ptr = reinterpret_cast<uint8_t*>(
      WriteCommand(Command::kVkCopyImage, header_size + sizeof(VkImageCopy) * region_count));
  auto& args = *reinterpret_cast<ArgsVkCopyImage*>(args_ptr);
  args.src_image = src_image;
  args.src_image_layout = src_image_layout;
  args.dst_image = dst_image;
  args.dst_image_layout = dst_image_layout;
  args.region_count = region_count;
  return reinterpret_cast<VkImageCopy*>(args_ptr + header_size);
}

void DeferredCommandBuffer::CmdVkBeginRendering(const VkRenderingInfo* rendering_info,
                                                uint32_t profile_scope,
                                                VkExtent2D full_overwrite_extent) {
  assert_null(rendering_info->pNext);

  size_t arguments_size =
      rex::align(sizeof(ArgsVkBeginRendering), alignof(VkRenderingAttachmentInfo));
  size_t color_attachments_offset = arguments_size;
  arguments_size += sizeof(VkRenderingAttachmentInfo) * rendering_info->colorAttachmentCount;
  size_t depth_attachment_offset = arguments_size;
  if (rendering_info->pDepthAttachment) {
    arguments_size += sizeof(VkRenderingAttachmentInfo);
  }
  size_t stencil_attachment_offset = arguments_size;
  if (rendering_info->pStencilAttachment) {
    arguments_size += sizeof(VkRenderingAttachmentInfo);
  }

  uint8_t* args_ptr =
      reinterpret_cast<uint8_t*>(WriteCommand(Command::kVkBeginRendering, arguments_size));
  auto& args = *reinterpret_cast<ArgsVkBeginRendering*>(args_ptr);
  args.flags = rendering_info->flags;
  args.render_area = rendering_info->renderArea;
  args.layer_count = rendering_info->layerCount;
  args.view_mask = rendering_info->viewMask;
  args.color_attachment_count = rendering_info->colorAttachmentCount;
  args.has_depth_attachment = rendering_info->pDepthAttachment != nullptr;
  args.has_stencil_attachment = rendering_info->pStencilAttachment != nullptr;
  args.profile_scope = profile_scope;
  args.full_overwrite_extent = full_overwrite_extent;

  if (rendering_info->colorAttachmentCount) {
    std::memcpy(args_ptr + color_attachments_offset, rendering_info->pColorAttachments,
                sizeof(VkRenderingAttachmentInfo) * rendering_info->colorAttachmentCount);
  }
  if (rendering_info->pDepthAttachment) {
    std::memcpy(args_ptr + depth_attachment_offset, rendering_info->pDepthAttachment,
                sizeof(VkRenderingAttachmentInfo));
  }
  if (rendering_info->pStencilAttachment) {
    std::memcpy(args_ptr + stencil_attachment_offset, rendering_info->pStencilAttachment,
                sizeof(VkRenderingAttachmentInfo));
  }
}

void* DeferredCommandBuffer::WriteCommand(Command command, size_t arguments_size_bytes) {
  size_t arguments_size_elements =
      (arguments_size_bytes + sizeof(uintmax_t) - 1) / sizeof(uintmax_t);
  size_t offset = command_stream_.size();
  command_stream_.resize(offset + kCommandHeaderSizeElements + arguments_size_elements);
  CommandHeader& header = *reinterpret_cast<CommandHeader*>(command_stream_.data() + offset);
  header.command = command;
  header.arguments_size_elements = uint32_t(arguments_size_elements);
  return command_stream_.data() + (offset + kCommandHeaderSizeElements);
}

}  // namespace rex::graphics::vulkan
