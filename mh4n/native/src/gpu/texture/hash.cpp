// Derived from Azahar src/video_core/rasterizer_cache/rasterizer_cache.h (ComputeHash),
// src/video_core/rasterizer_cache/utils.cpp (DecodeTexture), src/video_core/custom_textures/
// custom_tex_manager.cpp (DumpTexture, ParseFilename, ReadConfig) and src/common/hash.h
// (ComputeHash64) at 5f3306d13cab40bbd5cf38f2cf3ae8b6e6eedca6 (GPL-2.0-or-later; every one of
// those files says "Licensed under GPLv2 or any later version").
// Copyright 2015-2026 Citra Emulator Project / Azahar Emulator Project (rasterizer_cache.h)
// Copyright 2023-2026 Citra Emulator Project / Azahar Emulator Project (custom_tex_manager.cpp)
// Copyright 2023 Citra Emulator Project (utils.cpp)
// Copyright 2014-2026 Citra Emulator Project / Azahar Emulator Project (hash.h)
#include "gpu/texture/hash.h"

#include <fmt/format.h>

#include "gpu/texture/cityhash.h"

namespace mh4n::gpu::texture {

std::optional<u64> ComputeCustomHash(const u8* data, std::size_t size, u32 width, u32 height,
                                     Format format, bool use_new_hash) {
    if (use_new_hash) {
        if (!IsValidSize(width, height)) return std::nullopt;
        const std::size_t encoded = EncodedBytes(format, width, height);
        if (size < encoded) return std::nullopt;
        return CityHash64(data, encoded);
    }
    std::vector<u8> decoded;
    if (!DecodeForHash(data, size, width, height, format, decoded)) return std::nullopt;
    return CityHash64(decoded.data(), decoded.size());
}

std::optional<CustomHashes> ComputeCustomHashes(const u8* data, std::size_t size, u32 width,
                                                u32 height, Format format) {
    const auto old_hash = ComputeCustomHash(data, size, width, height, format, false);
    if (!old_hash) return std::nullopt;
    // DecodeForHash already checked the dimensions and input length.
    return CustomHashes{CityHash64(data, EncodedBytes(format, width, height)), *old_hash};
}

std::string CustomTextureStem(u32 width, u32 height, u64 hash, Format format) {
    return fmt::format("tex1_{}x{}_{:016X}_{}", width, height, hash, static_cast<u32>(format));
}

} // namespace mh4n::gpu::texture
