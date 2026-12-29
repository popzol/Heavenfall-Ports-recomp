// gpu_backend_shared_test.cpp - the shared images the PC app's OpenGL imports (gpu/backend/shared, Windows).
//
// B521: NVIDIA's OpenGL refused the top screen's buffer in linear tiling (GL_INVALID_VALUE), and every screen went to
// the window read back through the CPU. The app now asks the renderer for optimal tiling (present::
// SetSharedOptimalTiling), and the renderer makes its pool again with SharedImages::Create's `optimal`: what each
// buffer then tells the app (Win32SharedMemory) is checked here. Runs on the machine's Vulkan device; skipped without
// one, and off Windows.
#include <doctest/doctest.h>

#include <memory>
#include <string>

#include "gpu/backend/shared/shared_images.h"
#include "mh4n/present.h"
#include "support/vulkan_device.h"

using namespace mh4n;
namespace rhi = mh4n::gpu::rhi;

namespace {

// A top screen's buffer at 5x in a 16:9 window (424 columns), as the pool makes it; what it tells the app.
void CheckScreenBuffer(rhi::SharedImages& shared, bool linear) {
    rhi::Result<std::shared_ptr<rhi::SharedImage>> made = shared.Make(2120, 1200);
    REQUIRE_MESSAGE(made.ok(), made.error());
    const auto* memory = static_cast<const present::Win32SharedMemory*>((*made)->BufferRef().get());
    REQUIRE(memory != nullptr);
    CHECK(memory->handle != nullptr);
    CHECK(memory->width == 2120);
    CHECK(memory->height == 1200);
    CHECK(memory->size >= u64{2120} * 1200 * 4);
    CHECK(memory->dedicated);
    CHECK(memory->linear == linear);  // (what the app's import sets as GL_TEXTURE_TILING_EXT)
}

}  // namespace

TEST_CASE("shared_images/the_second_chance_makes_buffers_in_optimal_tiling_and_says_so") {
#if !defined(_WIN32)
    test::SkipCase("Windows' shared images only");
#else
    auto backend = test::RequireBackend();
    if (!backend) return;
    std::string why;
    std::unique_ptr<rhi::SharedImages> first = rhi::SharedImages::Create(backend, &why);
    if (first == nullptr) {
        test::SkipCase("no shared images on this device: " + why);
        return;
    }
    CheckScreenBuffer(*first, first->Linear());
    // GL can report optimal as the only supported tiling before the first allocation.
    present::SetSharedOptimalTiling(true);
    auto initial = rhi::SharedImages::Create(backend, &why);
    present::SetSharedOptimalTiling(false);
    REQUIRE_MESSAGE(initial != nullptr, why);
    CheckScreenBuffer(*initial, false);
    std::unique_ptr<rhi::SharedImages> optimal = rhi::SharedImages::Create(backend, &why, /*optimal=*/true);
    REQUIRE_MESSAGE(optimal != nullptr, why);
    CHECK_FALSE(optimal->Linear());
    CheckScreenBuffer(*optimal, false);
#endif
}
