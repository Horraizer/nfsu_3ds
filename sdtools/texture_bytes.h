#pragma once

#include "nfsu/draw_execution.h"
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

// These exporters consume the base mip. The host may keep palette indices
// until upload, in which case the resource has no addressable RGBA pointer.
template <typename Resource>
static void texture_bytes(const Resource& source, std::vector<unsigned char>& bytes) {
    if (!source.texture.width || !source.texture.height || !source.bytes)
        throw std::runtime_error("Invalid exported texture dimensions");
    if constexpr (requires { source.indexed_source; }) {
        if (source.indexed_source) {
            nfsu::TextureCopyPlan plan;
            std::string error;
            if (!plan_texture_copy(source, plan, error) || plan.rows != source.texture.height ||
                plan.source_row_bytes != 4ull * source.texture.width)
                throw std::runtime_error("Invalid indexed texture plan " + error);
            std::vector<unsigned char> staging(plan.staging_bytes);
            if (!copy_texture_packet(source, 0, staging.data(), staging.size(), plan, error))
                throw std::runtime_error("Invalid indexed texture " + error);
            bytes.resize(plan.source_row_bytes * plan.rows);
            for (std::size_t y = 0; y < plan.rows; ++y)
                std::memcpy(bytes.data() + y * plan.source_row_bytes,
                            staging.data() + y * plan.row_pitch_bytes, plan.source_row_bytes);
            return;
        }
    }
    if (!source.data)
        throw std::runtime_error("Missing texture data");
    bytes.assign(source.data, source.data + source.bytes);
}
