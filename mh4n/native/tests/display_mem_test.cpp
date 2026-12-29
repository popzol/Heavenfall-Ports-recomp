// display_mem_test.cpp - N2b-07.
//
// The `null-display` GPU through the runtime's own gpu::Host: synthetic pictures written into VRAM
// (the top screen's default framebuffer, a bottom one set by SetBufferSwap), published as CPU pixels
// at VBlank(0). Synthetic data only; no game files.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "display_mem/display_mem.h"
#include "gpu/native/scaled_screens.h"
#include "gpu_null/null_gpu.h"
#include "mh4n/clock.h"
#include "mh4n/gpu.h"
#include "mh4n/pacing_trace.h"
#include "mh4n/log.h"
#include "mh4n/memory.h"
#include "mh4n/options.h"
#include "mh4n/present.h"
#include "mh4n/render_scale.h"
#include "mh4n/runtime.h"
#include "mh4n/village_entry.h"
#if MH4N_DISPLAY_MEM_PLATFORM
#include "platform/platform_native.h"
#include "hooks.h"
#endif

using namespace mh4n;

namespace {

constexpr u32 kTopDefault = 0x181E6000;     // the null GPU's default top framebuffer (physical)
constexpr u32 kFramePage = 0x01057000;

struct Pixel {
    u8 r, g, b;
    bool operator==(const Pixel&) const = default;
};

// Collects the frames.
struct Collector final : present::ScreenSink {
    std::vector<present::DisplayFrame> frames;
    bool hide_bottom = false;
    bool shared = false;
    bool WantsSharedPictures() const override { return shared; }
    bool ScreenHidden(u32 screen) const override { return screen == 1 && hide_bottom; }
    void Publish(const present::DisplayFrame& frame) override { frames.push_back(frame); }
};

struct Fixture {
    ManualTimeSource* time = nullptr;
    std::unique_ptr<Runtime> runtime;
    Fixture() {
        auto source = std::make_unique<ManualTimeSource>();
        time = source.get();
        RuntimeConfig config;
        config.time = std::move(source);
        runtime = std::make_unique<Runtime>(std::move(config));
        SetLogFilter(LogFilter(LogLevel::Error));
        const Options options = ParseOptions("runner", {"--gpu", "null-display"});
        REQUIRE_MESSAGE(options.ok(), options.error());
        REQUIRE(runtime->Prepare(options, {Phase::Devices, Phase::Services}));
        display = present::FindDisplay(runtime->Interfaces().gpu);
        REQUIRE(display != nullptr);
    }
    ~Fixture() {
        runtime.reset();
        SetLogFilter(LogFilter(LogLevel::Info));
    }
    gpu::Gpu& Gpu() { return *runtime->Interfaces().gpu; }
    u8* Vram(u32 paddr) { return runtime->Memory().Base() + kVramVaddr + (paddr - kVramPaddr); }

    // Stores one RGB8 pixel (bytes B, G, R) of a framebuffer at `paddr`, `index` pixels in.
    void PutRgb8(u32 paddr, u32 index, Pixel p) {
        u8* at = Vram(paddr) + 3 * index;
        at[0] = p.b;
        at[1] = p.g;
        at[2] = p.r;
    }
    // The pixel at displayed (column, row) of a 240-row screen is stored at c * 240 + 240 - r.
    static u32 IndexOf(u32 column, u32 row) { return column * 240 + 240 - row; }

    // One VBlank(0) with a sink attached; the frame it published.
    present::DisplayFrame Frame() {
        Collector sink;
        display->AddScreenSink(&sink);
        Gpu().VBlank(0);
        display->RemoveScreenSink(&sink);
        REQUIRE(sink.frames.size() == 1);
        return sink.frames[0];
    }
    static Pixel At(const present::ScreenImage& s, u32 x, u32 y) {
        const u8* p = s.pixels->data() + 4 * (static_cast<std::size_t>(y) * s.width + x);
        CHECK(p[3] == 0xFF);
        return {p[0], p[1], p[2]};
    }

    present::Display* display = nullptr;
};

}  // namespace

TEST_CASE("display_mem: null-display is a registered GPU, a display GPU, and null is not") {
    CHECK(present::IsDisplayGpu("null-display"));
    CHECK_FALSE(present::IsDisplayGpu("null"));
    CHECK(Registry<gpu::GpuFactory>::Instance().Find("null-display") != nullptr);
}

TEST_CASE("display_mem: the top screen at the initial registers shows its VRAM framebuffer, upright") {
    Fixture f;
    f.PutRgb8(kTopDefault, Fixture::IndexOf(0, 1), {10, 20, 30});      // column 0, row 1
    f.PutRgb8(kTopDefault, Fixture::IndexOf(399, 239), {1, 2, 3});     // right edge, last row
    f.PutRgb8(kTopDefault, Fixture::IndexOf(5, 100), {200, 100, 50});  // column 5, row 100
    const present::DisplayFrame frame = f.Frame();
    REQUIRE(frame.top.has_value());
    const present::ScreenImage& top = *frame.top;
    CHECK(top.Valid());
    CHECK(top.IsCpu());
    CHECK(top.width == 400);
    CHECK(top.height == 240);
    CHECK(Fixture::At(top, 0, 1) == Pixel{10, 20, 30});
    CHECK(Fixture::At(top, 399, 239) == Pixel{1, 2, 3});
    CHECK(Fixture::At(top, 5, 100) == Pixel{200, 100, 50});
    CHECK(Fixture::At(top, 6, 100) == Pixel{0, 0, 0});
    // The bottom screen's defaults are in VRAM too, and blank.
    REQUIRE(frame.bottom.has_value());
    CHECK(frame.bottom->width == 320);
    CHECK(frame.bottom->height == 240);
    CHECK(frame.sequence == 0);
}

TEST_CASE("display_mem: a SetBufferSwap moves the bottom screen to an RGB8 buffer elsewhere") {
    Fixture f;
    constexpr u32 kNewPaddr = kVramPaddr + 0x300000;
    f.PutRgb8(kNewPaddr, Fixture::IndexOf(7, 50), {9, 8, 7});
    gpu::FrameBufferInfo info{};
    info.active_fb = 1;
    info.address_left = kVramVaddr + 0x300000;
    info.address_right = kVramVaddr + 0x300000;
    info.stride = 3 * 240;
    info.format = 1;  // RGB8
    info.shown_fb = 1;
    f.Gpu().SetBufferSwap(1, info);
    const present::DisplayFrame frame = f.Frame();
    REQUIRE(frame.bottom.has_value());
    CHECK(frame.bottom->width == 320);
    CHECK(Fixture::At(*frame.bottom, 7, 50) == Pixel{9, 8, 7});
    // The top screen was not touched.
    REQUIRE(frame.top.has_value());
    CHECK(Fixture::At(*frame.top, 7, 50) == Pixel{0, 0, 0});
}

TEST_CASE("display_mem: another pixel format and a register write change what is shown") {
    Fixture f;
    // RGB565 on the top screen: swap in the same address with stride 2 * 240.
    u8* at = f.Vram(kTopDefault) + 2 * Fixture::IndexOf(3, 10);
    const u16 pixel = static_cast<u16>((31u << 11) | (0u << 5) | 31u);  // R 31, G 0, B 31
    at[0] = static_cast<u8>(pixel);
    at[1] = static_cast<u8>(pixel >> 8);
    gpu::FrameBufferInfo info{};
    info.active_fb = 0;
    info.address_left = kVramVaddr + (kTopDefault - kVramPaddr);
    info.address_right = info.address_left;
    info.stride = 2 * 240;
    info.format = 2;  // RGB565
    info.shown_fb = 0;
    f.Gpu().SetBufferSwap(0, info);
    CHECK(Fixture::At(*f.Frame().top, 3, 10) == Pixel{255, 0, 255});

    // WriteReg on the first buffer's address register: a picture at the bottom screen's default
    // address now shows on the top screen. (Word 0x1A of the top framebuffer block, physical address.)
    constexpr u32 kBottomDefault = 0x1848F000;
    f.PutRgb8(kBottomDefault, Fixture::IndexOf(2, 2), {77, 66, 55});
    info.stride = 3 * 240;
    info.format = 1;
    f.Gpu().SetBufferSwap(0, info);
    f.Gpu().WriteReg(0x1EF00400 + 4 * 0x1A, kBottomDefault);
    CHECK(f.Gpu().ReadReg(0x1EF00400 + 4 * 0x1A) == kBottomDefault);  // the inner GPU saw it
    CHECK(Fixture::At(*f.Frame().top, 2, 2) == Pixel{77, 66, 55});
}

TEST_CASE("display_mem: a colour fill shows the fill, and ends when the fill is switched off") {
    Fixture f;
    f.PutRgb8(kTopDefault, Fixture::IndexOf(1, 1), {5, 5, 5});
    f.Gpu().SetColorFill((1u << 24) | (0x33u << 16) | (0x22u << 8) | 0x11u);  // enable, B 33, G 22, R 11
    present::DisplayFrame frame = f.Frame();
    REQUIRE(frame.top.has_value());
    REQUIRE(frame.bottom.has_value());
    for (const present::ScreenImage* screen : {&*frame.top, &*frame.bottom}) {
        CHECK(Fixture::At(*screen, 0, 0) == Pixel{0x11, 0x22, 0x33});
        CHECK(Fixture::At(*screen, screen->width - 1, screen->height - 1) == Pixel{0x11, 0x22, 0x33});
        CHECK(Fixture::At(*screen, 1, 1) == Pixel{0x11, 0x22, 0x33});
    }
    f.Gpu().SetColorFill(0x00332211);
    CHECK(Fixture::At(*f.Frame().top, 1, 1) == Pixel{5, 5, 5});
}

TEST_CASE("display_mem: a sink gets the frames between its Add and Remove, numbered from 0") {
    Fixture f;
    Collector sink;
    Collector other;
    f.Gpu().VBlank(0);  // before any sink
    f.display->AddScreenSink(&sink);
    f.display->AddScreenSink(&other);
    f.Gpu().VBlank(0);
    f.Gpu().VBlank(1);  // the bottom screen's refresh publishes nothing
    f.Gpu().VBlank(0);
    f.display->RemoveScreenSink(&other);
    f.Gpu().VBlank(0);
    f.display->RemoveScreenSink(&sink);
    f.Gpu().VBlank(0);  // after
    REQUIRE(sink.frames.size() == 3);
    CHECK(other.frames.size() == 2);
    CHECK(sink.frames[0].sequence == 0);
    CHECK(sink.frames[1].sequence == 1);
    CHECK(sink.frames[2].sequence == 2);
}

TEST_CASE("display_mem: game_frame follows the frame counter, 0 when the program has none, tick is the clock") {
    Fixture f;
    // The null-display GPU is wrapped around the null GPU: its VBlanks still count there.
    auto* display_gpu = dynamic_cast<display_mem::DisplayMemGpu*>(&f.Gpu());
    REQUIRE(display_gpu != nullptr);
    CHECK(f.Frame().game_frame == 0);

    REQUIRE(IsSuccess(f.runtime->Memory().Map(kFramePage, kPageSize, MemPerm::ReadWrite, MemState::Private)));
    REQUIRE(f.runtime->Memory().Write<u32>(kFrameCounterAddress, 41));
    f.runtime->PollFrame();
    f.time->Advance(5'000'000);
    const present::DisplayFrame frame = f.Frame();
    CHECK(frame.game_frame == 41);
    CHECK(frame.tick == f.runtime->Clock().Now());
    CHECK_FALSE(frame.gas);
}

TEST_CASE("display_mem: ReadScreen gives the CPU pixels as RGB at once, and nothing for a screen it cannot read") {
    Fixture f;
    f.PutRgb8(kTopDefault, Fixture::IndexOf(4, 4), {11, 22, 33});
    const present::DisplayFrame frame = f.Frame();
    int calls = 0;
    present::RgbImage image;
    f.display->ReadScreen(*frame.top, [&](present::RgbImage result) {
        ++calls;
        image = std::move(result);
    });
    REQUIRE(calls == 1);  // before ReadScreen returned
    CHECK(image.width == 400);
    CHECK(image.height == 240);
    REQUIRE(image.rgb.size() == 400u * 240u * 3u);
    const std::size_t at = 3 * (4u * 400u + 4u);
    CHECK(image.rgb[at] == 11);
    CHECK(image.rgb[at + 1] == 22);
    CHECK(image.rgb[at + 2] == 33);

    present::ScreenImage bad;  // not Valid()
    present::RgbImage got;
    got.width = 99;
    f.display->ReadScreen(bad, [&](present::RgbImage result) { got = std::move(result); });
    CHECK(got.empty());
}

TEST_CASE("display_mem: a screen whose framebuffer is not in memory is not shown, the other still is") {
    Fixture f;
    gpu::FrameBufferInfo info{};
    info.active_fb = 0;
    info.address_left = 0x00100000;  // application memory, not an area the GPU can read
    info.address_right = 0x00100000;
    info.stride = 3 * 240;
    info.format = 1;
    info.shown_fb = 0;
    f.Gpu().SetBufferSwap(0, info);
    const present::DisplayFrame frame = f.Frame();
    CHECK_FALSE(frame.top.has_value());
    CHECK(frame.bottom.has_value());
}

#if MH4N_DISPLAY_MEM_PLATFORM
TEST_CASE("display_mem: the top screen is as wide as the hooks' rows say") {
    Fixture f;
    CHECK(Fixture::At(*f.Frame().top, 0, 0) == Pixel{0, 0, 0});
    CHECK(f.Frame().top->width == 400);
    const auto platform = platform::InstallPlatform(*f.runtime);
    REQUIRE(platform != nullptr);
    f.PutRgb8(kTopDefault, Fixture::IndexOf(500, 9), {4, 5, 6});
    platform->SetTopScreenRows(0);  // non-zero only
    CHECK(f.Frame().top->width == 400);
    platform->SetTopScreenRows(800);
    const present::DisplayFrame frame = f.Frame();
    REQUIRE(frame.top.has_value());
    CHECK(frame.top->width == 800);
    CHECK(frame.top->height == 240);
    CHECK(frame.top->Valid());
    CHECK(Fixture::At(*frame.top, 500, 9) == Pixel{4, 5, 6});
    // The bottom screen is always 320 wide.
    CHECK(frame.bottom->width == 320);
}
#endif

// ---- B521: the screens read back through the CPU (a renderer above 1x whose pictures the app cannot share) ----

namespace {

// A host with VRAM only (the null GPU's framebuffers are there).
struct VramHost final : gpu::Host {
    std::vector<u8> vram = std::vector<u8>(kVramSize);
    u8* PhysicalPointer(u32 paddr, u32 size) override {
        return paddr >= kVramPaddr && paddr - kVramPaddr + u64{size} <= kVramSize ? vram.data() + (paddr - kVramPaddr)
                                                                                 : nullptr;
    }
    std::optional<u32> VirtualToPhysical(u32 vaddr) override { return vaddr; }
    void SignalInterrupt(gpu::Interrupt, u64) override {}
    void Post(std::function<void()> work) override { work(); }
};

struct TestPicture final : present::SharedPicture {
    bool ready = true;
    void* HardwareBuffer() const override { return nullptr; }
    u64 BufferId() const override { return 1; }
    u32 BufferWidth() const override { return 800; }
    u32 BufferHeight() const override { return 480; }
    bool Ready() const override { return ready; }
    int TakeSyncFd() const override { return -1; }
    bool WaitReady(u64) const override { FAIL("display must not block"); return false; }
};

// The null GPU with a renderer's pictures at `scale` (2x unless the fixture says otherwise) of the top screen's
// framebuffer: each picture a number (`sequence`), each read counted (the whole picture copied, as the native renderer's
// ReadScaledScreen does). `address` 0: it has no picture, and the display builds the screen from guest memory.
struct ScaledNullGpu final : gpu::Gpu, gpu::ScaledScreens {
    ScaledNullGpu(gpu::Host& host, RenderScale scale) : inner(host), scale(scale) {}
    gpu::null::NullGpu inner;
    RenderScale scale;
    u32 address = kTopDefault;
    u64 sequence = 1;
    u64 other_sequence = 0;
    u64 completed = ~u64{0};
    u64 copy_started = 0;
    int reads = 0;
    int waits = 0;
    std::shared_ptr<TestPicture> top, bottom;
    ScreenRead ReadSharedScreen(u32 paddr, u32, u32, u32 rows, SharedScreen& out) override {
        const auto& picture = paddr == address ? top : bottom;
        if (!picture) return ScreenRead::None;
        out = {picture, {0, 0, rows, 240}, sequence};
        return ScreenRead::Ready;
    }
    ScreenWork work;
    bool stale_bottom = false;
    ScreenWork WorkFor(u64 transfer, const present::SharedPicture* picture) const override {
        if (stale_bottom && picture == bottom.get()) return {};
        return transfer == sequence ? work : ScreenWork{};
    }

    void Execute(const gpu::GxCommand& command) override { inner.Execute(command); }
    void WriteReg(u32 addr, u32 value) override { inner.WriteReg(addr, value); }
    u32 ReadReg(u32 addr) override { return inner.ReadReg(addr); }
    void SetBufferSwap(u32 screen, const gpu::FrameBufferInfo& info) override { inner.SetBufferSwap(screen, info); }
    void SetColorFill(u32 fill) override { inner.SetColorFill(fill); }
    void FlushRegion(u32 vaddr, u32 size) override { inner.FlushRegion(vaddr, size); }
    void InvalidateRegion(u32 vaddr, u32 size) override { inner.InvalidateRegion(vaddr, size); }
    void VBlank(u32 screen) override { inner.VBlank(screen); }

    RenderScale ScreenScale() const override { return scale; }
    bool HasScreens() const override { return true; }
    ScreenRead ReadScaledScreen(u32 paddr, u32 format, u32 stride, u32 rows, std::vector<u8>& rgba, bool wait,
                                u64* seq) override {
        const u64 picture = ScaledScreenSequence(paddr, format, stride, rows);
        if (picture == 0) return ScreenRead::None;
        if (picture > completed) {
            if (!wait) return ScreenRead::Pending;
            ++waits;
            completed = picture;
        }
        copy_started = pacing::NowNs();
        ++reads;
        const u32 bpp = format == 0 ? 4 : format == 1 ? 3 : 2;
        // (the size scaled_screens.h gives: rows across at y, a row's pixels down at x)
        rgba.resize(static_cast<std::size_t>(scale.y.Host(rows)) * scale.x.Host(stride / bpp) * 4);
        std::fill(rgba.begin(), rgba.end(), static_cast<u8>(picture));
        if (seq != nullptr) *seq = picture;
        return ScreenRead::Ready;
    }
    u64 ScaledScreenSequence(u32 paddr, u32, u32, u32) override {
        if (paddr == 0x1822C800) return other_sequence;  // the null GPU's second top framebuffer
        return paddr == address ? sequence : 0;
    }
    void PrepareMemory(u32, u32) override {}
};

struct ScaledFixture {
    VramHost host;
    ScaledNullGpu* gpu = nullptr;
    std::unique_ptr<display_mem::DisplayMemGpu> display;
    Collector sink;
    explicit ScaledFixture(RenderScale scale = RenderScale::Whole(2)) {
        SetLogFilter(LogFilter(LogLevel::Error));
        auto inner = std::make_unique<ScaledNullGpu>(host, scale);
        gpu = inner.get();
        display = std::make_unique<display_mem::DisplayMemGpu>(host, std::move(inner));
        display->AddScreenSink(&sink);
    }
    ~ScaledFixture() {
        village::Cancel();
        display->RemoveScreenSink(&sink);
        pacing::g_display_period_ns.store(0);
        SetLogFilter(LogFilter(LogLevel::Info));
    }
    const present::ScreenImage& Top() {
        display->VBlank(0);
        REQUIRE(!sink.frames.empty());
        REQUIRE(sink.frames.back().top.has_value());
        return *sink.frames.back().top;
    }
};

}  // namespace

TEST_CASE("display_mem: after Continue publish the first complete town picture, then stream normally") {
    ScaledFixture f;
    village::Begin();
    f.gpu->work = {village::Current(), true, 0, 0};
    CHECK((*f.Top().pixels)[0] == 1);  // the last hunter preview, queued before the village
    ++f.gpu->sequence;
    f.gpu->work.world = false;
    const auto loading = f.Top().pixels;
    village::OnInput();  // A while the loading art is on screen still belongs to the transition
    ++f.gpu->sequence;
    f.gpu->work = {village::Current(), true, 3, 0};
    CHECK(f.Top().pixels == loading);
    CHECK(f.sink.frames.back().sequence == 2);  // the clock still advances
    ++f.gpu->sequence;
    f.gpu->work.hd_pending = 0;
    f.gpu->work.skipped = 1;  // including a small missing draw
    CHECK(f.Top().pixels == loading);
    ++f.gpu->sequence;
    f.gpu->work.skipped = 0;
    CHECK((*f.Top().pixels)[0] == 5);
    ++f.gpu->sequence;
    f.gpu->work.hd_pending = 1;
    CHECK((*f.Top().pixels)[0] == 6);
    CHECK(f.gpu->waits == 0);
}

#if MH4N_DISPLAY_MEM_PLATFORM
TEST_CASE("display_mem: a camera turn releases a held world but not the loading art") {
    ScaledFixture f;
    village::Begin();
    const auto entry = village::Current();
    f.gpu->work = {entry, false, 0, 0};
    const auto loading = f.Top().pixels;
    Port::Hooks::AddCameraTurn(1, 0);
    CHECK(village::Current() == entry);
    ++f.gpu->sequence;
    f.gpu->work = {entry, true, 1, 0};
    CHECK(f.Top().pixels == loading);
    Port::Hooks::AddCameraTurn(0, 0);
    CHECK(village::Current() == entry);
    Port::Hooks::AddCameraTurn(0, -1);
    CHECK(f.Top().pixels != loading);
}
#endif

TEST_CASE("display_mem: both village screens leave loading together without blocking on the GPU") {
    for (bool top_late : {true, false}) {
        ScaledFixture f;
        f.display->RemoveScreenSink(&f.sink);
        f.sink.shared = true;
        f.display->AddScreenSink(&f.sink);
        village::Begin();
        f.gpu->work = {village::Current(), false, 0, 0};
        const auto art = f.gpu->top = std::make_shared<TestPicture>();
        const auto lower = f.gpu->bottom = std::make_shared<TestPicture>();
        REQUIRE(f.Top().shared == art);
        ++f.gpu->sequence;
        f.gpu->work.world = true;
        const auto world = f.gpu->top = std::make_shared<TestPicture>();
        // The first top transfer may precede the new bottom even within the same entry.
        CHECK(f.Top().shared == art);
        const auto map = f.gpu->bottom = std::make_shared<TestPicture>();
        f.gpu->stale_bottom = true;
        CHECK(f.Top().shared == art);
        f.gpu->stale_bottom = false;
        (top_late ? world : map)->ready = false;
        CHECK(f.Top().shared == art);
        CHECK(f.sink.frames.back().bottom->shared == lower);
        world->ready = map->ready = true;
        ++f.gpu->sequence;
        f.gpu->top = std::make_shared<TestPicture>();
        f.gpu->top->ready = false;  // newer unfinished work must not starve the pair
        CHECK(f.Top().shared == world);
        CHECK(f.sink.frames.back().bottom->shared == map);
        CHECK(village::Current() == 0);
    }
}

TEST_CASE("display_mem: a picture substituted by the renderer cannot replace loading art or signal readiness") {
    ScaledFixture f;
    village::Begin();
    f.gpu->work = {village::Current(), false, 0, 0};
    const auto loading = f.Top().pixels;
    ++f.gpu->sequence;
    f.gpu->work.substituted = true;
    CHECK(f.Top().pixels != loading);
    ++f.gpu->sequence;
    f.gpu->work.world = true;
    CHECK(f.Top().pixels == loading);
    CHECK(village::Current() != 0);
    ++f.gpu->sequence;
    f.gpu->work.substituted = false;
    CHECK(f.Top().pixels != loading);
    CHECK(village::Current() == 0);
}

TEST_CASE("display_mem: missing the loading screen cannot freeze a later menu over the town") {
    for (bool input : {false, true}) {
        ScaledFixture f;
        village::Begin();
        f.gpu->work = {village::Current(), true, 0, 0};
        f.Top();
        if (input) {
            village::OnInput();
        } else {
            ++f.gpu->sequence;
            f.Top();  // second distinct world picture, not a queued preview
        }
        CHECK(village::Current() == 0);
        ++f.gpu->sequence;
        f.gpu->work.world = false;
        const auto menu = f.Top().pixels;
        ++f.gpu->sequence;
        f.gpu->work.world = true;
        f.gpu->work.hd_pending = 1;
        CHECK(f.Top().pixels != menu);
    }
}

TEST_CASE("display_mem: showing the touch screen releases an incompatible loading picture") {
    ScaledFixture f;
    village::Begin();
    f.sink.hide_bottom = true;
    f.gpu->work.entry = village::Current();
    const auto loading = f.Top().pixels;
    ++f.gpu->sequence;
    f.gpu->work.world = true;
    f.gpu->work.hd_pending = 1;
    CHECK(f.Top().pixels == loading);
    REQUIRE_FALSE(f.sink.frames.back().bottom.has_value());
    f.sink.hide_bottom = false;
    CHECK((*f.Top().pixels)[0] == 2);
    CHECK(f.sink.frames.back().bottom.has_value());
    CHECK(village::Current() == 0);
}

TEST_CASE("display_mem: a cancelled entry cannot retain the previous town or cancel a newer load") {
    ScaledFixture f;
    village::Begin();
    const u32 first = village::Current();
    f.gpu->work.entry = first;
    const auto loading = f.Top().pixels;
    ++f.gpu->sequence;
    f.gpu->work = {first, true, 1, 0};
    CHECK(f.Top().pixels == loading);
    village::OnInput();
    CHECK((*f.Top().pixels)[0] == 2);
    village::Begin();
    village::Finish(first);
    CHECK(village::Current() != 0);
    ++f.gpu->sequence;
    f.gpu->work = {village::Current(), false, 0, 0};
    const auto next = f.Top().pixels;
    ++f.gpu->sequence;
    f.gpu->work = {village::Current(), true, 2, 0};
    CHECK(f.Top().pixels == next);
    village::Cancel();
    CHECK((*f.Top().pixels)[0] == 4);
}

TEST_CASE("display_mem: repeated village entries release the loading pixels on completion or input") {
    ScaledFixture f;
    for (int i = 0; i < 16; ++i) {
        village::Begin();
        const auto entry = village::Current();
        f.gpu->work = {entry, false, 0, 0};
        const std::weak_ptr loading(f.Top().pixels);
        ++f.gpu->sequence;
        f.gpu->work = {entry, true, 1, 0};
        REQUIRE(f.Top().pixels == loading.lock());
        f.sink.frames.clear();
        REQUIRE(loading.use_count() == 2);  // the reusable pixel pool and the held picture
        if (i % 2) village::OnInput();
        ++f.gpu->sequence;
        f.gpu->work.hd_pending = 0;
        f.Top();
        CHECK(village::Current() == 0);
        CHECK(loading.use_count() == 1);  // free for reuse by SparePixels
        f.sink.frames.clear();
        ++f.gpu->sequence;
    }
}

TEST_CASE("display_mem: a picture read back is read once, the VBlanks that show it again publish it unread") {
    // (B521: "No limit"'s VBlank runs at 1000 Hz, and a 10 MB read at every one held the renderer's thread, and the game
    // behind it, to a few frames a second)
    ScaledFixture f;
    const present::ScreenImage first = f.Top();
    CHECK(first.width == 800);
    CHECK(first.height == 480);
    CHECK(f.gpu->reads == 1);
    for (int i = 0; i < 59; ++i) {
        CHECK(f.Top().pixels == first.pixels);
    }
    CHECK(f.gpu->reads == 1);
    f.gpu->sequence = 2;  // the next picture
    const present::ScreenImage second = f.Top();
    CHECK(f.gpu->reads == 2);
    CHECK((*second.pixels)[0] == 2);
}

TEST_CASE("display_mem: a pending screen skips older pictures and waits on the eighth VBlank") {
    for (u64 other : {1u, 3u}) {  // already obsolete, or newer but still pending
        ScaledFixture f;
        f.gpu->sequence = f.gpu->completed = 2;
        const auto first = f.Top().pixels;
        f.gpu->other_sequence = other;
        f.gpu->sequence = 4;
        for (int i = 1; i < 8; ++i) {
            CHECK(f.Top().pixels == first);
        }
        CHECK(f.gpu->reads == 1);
        CHECK(f.gpu->waits == 0);
        CHECK((*f.Top().pixels)[0] == 4);
        CHECK(f.gpu->waits == 1);
        CHECK(f.gpu->reads == 2);
        f.gpu->other_sequence = f.gpu->completed = 5;
        f.gpu->sequence = 6;
        const auto selected = f.Top();
        CHECK((*selected.pixels)[0] == 5);
        CHECK(selected.cpu_transfer == 5);
        // The extra guest pixel may change even when both sequences are equal.
        const auto refreshed = f.Top();
        CHECK((*refreshed.pixels)[0] == 5);
        CHECK(refreshed.pixels != selected.pixels);
        CHECK(refreshed.cpu_transfer == 5);
        CHECK(f.gpu->reads == 4);
    }
}

TEST_CASE("display_mem: a read that spans a display period does not suppress the next picture") {
    ScaledFixture f;
    f.Top();
    // Choose a period already covered since the mock started copying. No sleep
    // or scheduling deadline is needed for the second VBlank to be eligible.
    const u64 period = pacing::NowNs() - f.gpu->copy_started;
    REQUIRE(period > 0);
    pacing::g_display_period_ns.store(period);
    f.gpu->sequence = 2;
    CHECK((*f.Top().pixels)[0] == 2);
    CHECK(f.gpu->reads == 2);
}

TEST_CASE("display_mem: a new picture read back waits for the display's next vsync, and reuses a buffer nobody holds") {
    ScaledFixture f;
    f.Top();
    REQUIRE(f.gpu->reads == 1);
    pacing::g_display_period_ns.store(1'000'000'000);  // (a vsync a second: the next one is far)
    f.gpu->sequence = 2;
    CHECK((*f.Top().pixels)[0] == 1);  // the last picture again, unread
    CHECK(f.gpu->reads == 1);
    pacing::g_display_period_ns.store(0);  // (no vsync known: every new picture is read)
    CHECK((*f.Top().pixels)[0] == 2);
    CHECK(f.gpu->reads == 2);
    // Once neither the sink nor the display holds a picture's buffer, a read goes into it: no allocation a read.
    std::vector<const u8*> seen;
    for (u64 n = 3; n < 9; ++n) {
        f.gpu->sequence = n;
        seen.push_back(f.Top().pixels->data());
        f.sink.frames.clear();
    }
    CHECK(f.gpu->reads == 8);
    std::sort(seen.begin(), seen.end());
    CHECK(std::unique(seen.begin(), seen.end()) - seen.begin() <= 3);
}

TEST_CASE("display_mem: enlarged pictures reuse released storage without changing a held picture") {
    ScaledFixture f;
    f.gpu->address = 0;  // the top screen comes from guest memory
    f.sink.hide_bottom = true;
    const auto solid = [&](u8 colour) {
        // RGB8, including the extra pixel at the framebuffer's end.
        std::fill_n(f.host.vram.data() + (kTopDefault - kVramPaddr), (400 * 240 + 1) * 3, colour);
        return f.Top().pixels;
    };
    const auto matches = [](const std::vector<u8>& rgba, u8 colour) {
        if (rgba.size() != 800 * 480 * 4) return false;
        for (std::size_t i = 0; i < rgba.size(); i += 4) {
            if (rgba[i] != colour || rgba[i + 1] != colour || rgba[i + 2] != colour || rgba[i + 3] != 0xFF) return false;
        }
        return true;
    };
    const auto held = solid(0x11);
    REQUIRE(held != nullptr);
    f.sink.frames.clear();  // the caller still owns the picture
    auto next = solid(0x77);
    REQUIRE(next != nullptr);
    CHECK(next != held);
    CHECK(matches(*next, 0x77));
    const auto allocation = reinterpret_cast<std::uintptr_t>(next->data());
    std::weak_ptr<const std::vector<u8>> previous = next;
    next.reset();
    f.sink.frames.clear();

    const auto changed = solid(0x33);
    REQUIRE(changed != nullptr);
    CHECK(previous.expired());
    CHECK(matches(*changed, 0x33));
    CHECK(matches(*held, 0x11));
    // Verification publishes its independent reference image instead of the fast path's pixels.
    const char* check = std::getenv("MH4N_DISPLAY_CHECK");
    if (check == nullptr || *check != '1') {
        CHECK(reinterpret_cast<std::uintptr_t>(changed->data()) == allocation);
        CHECK(solid(0x33) == changed);
    }
}

// ---- fractional scales (mh4n/render_scale.h): 4.5x (1080 rows), a 20:9 phone's 6 across x 4.5 down ----

namespace {

// The 1x position of each host pixel of an axis of `n` eighths, from the runs [g n / 8, (g + 1) n / 8) (rounded down)
// laid end to end: written out here, not with render_scale.h.
// The 1x pixels the renderer's upright picture shows on each host column and row (kScreenFragmentGlsl, a transfer of a
// whole target from its top), worked out run by run from the target's image: host column x is the framebuffer's host
// row x, the image's host row Host(width) - 1 - x (stored bottom up), in the run of its 1x row g: 1x column width - 1 - g.
std::vector<u32> AcrossOfPicture(u32 width, u32 n) {
    std::vector<u32> image_row_of;
    for (u32 g = 0; g < width; ++g) {
        for (u32 p = g * n / 8; p < (g + 1) * n / 8; ++p) image_row_of.push_back(g);
    }
    const std::size_t total = image_row_of.size();
    std::vector<u32> of(total);
    for (std::size_t x = 0; x < total; ++x) of[x] = width - 1 - image_row_of[total - 1 - x];
    return of;
}
// Host row q shows the framebuffer's host column (total + S - 1 - q) mod total (S: the run of its column 0, which the
// display's one-pixel shift puts on top), in the run of its 1x column c: displayed row (height - c) mod height.
std::vector<u32> DownOfPicture(u32 height, u32 n) {
    std::vector<u32> column_of;
    for (u32 g = 0; g < height; ++g) {
        for (u32 p = g * n / 8; p < (g + 1) * n / 8; ++p) column_of.push_back(g);
    }
    const std::size_t total = column_of.size();
    const std::size_t shift = static_cast<std::size_t>(std::count(column_of.begin(), column_of.end(), 0u));
    std::vector<u32> of(total);
    for (std::size_t q = 0; q < total; ++q) of[q] = (height - column_of[(total + shift - 1 - q) % total]) % height;
    return of;
}

}  // namespace

// Catches a size worked out as rows * N (a fraction cut to an integer, or the same scale on both axes): the display
// would take every picture the renderer reads back for the wrong size and drop it, frame after frame.
TEST_CASE("display_mem: at 4.5x and at 6 x 4.5 a picture read back has the renderer's size on each axis") {
    {
        ScaledFixture f(RenderScale::Eighths(36));
        const present::ScreenImage top = f.Top();
        CHECK(top.width == 1800);
        CHECK(top.height == 1080);
        CHECK(f.gpu->reads == 1);
        CHECK(f.Top().pixels == top.pixels);  // (the same picture again: not read again, so the size fit)
        CHECK(f.gpu->reads == 1);
    }
    {
        ScaledFixture f(RenderScale::FromScreen(AxisScale{48}, AxisScale{36}));
        const present::ScreenImage top = f.Top();
        CHECK(top.width == 2400);
        CHECK(top.height == 1080);
        CHECK(f.Top().pixels == top.pixels);
        CHECK(f.gpu->reads == 1);
    }
}

// Catches an enlargement of the 1x picture (a framebuffer the renderer has no picture of) that replicates each pixel
// N times with N rounded, or the same on both axes, or on the wrong axis: its size would differ from the renderer's
// pictures. Each host pixel must show the 1x pixel the renderer's own picture shows there (its runs mirrored across, the
// display's shift down), or a screen that goes from one to the other moves a host pixel on alternate columns.
TEST_CASE("display_mem: a screen from guest memory at 4.5x, 6 x 4.5 and 3.375x is enlarged to the renderer picture's size and places") {
    struct Case {
        RenderScale scale;
        u32 width, height;
    };
    for (const Case c : {Case{RenderScale::Eighths(36), 1800, 1080},
                         Case{RenderScale::FromScreen(AxisScale{48}, AxisScale{36}), 2400, 1080},
                         Case{RenderScale::Eighths(27), 1350, 810},  // (75 % at 1080 lines: the rows' runs differ too)
                         Case{RenderScale::Whole(3), 1200, 720}}) {
        INFO("scale " << RenderScaleText(c.scale));
        ScaledFixture f(c.scale);
        f.gpu->address = 0;  // (no picture of it: the 1x one from memory)
        // the top screen's 1x picture: displayed column x, row y is (R = x & 0xFF, G = y, B = x >> 8), stored RGB8 (B, G,
        // R) at x * 240 + 240 - y of the default framebuffer
        for (u32 x = 0; x < 400; ++x) {
            for (u32 y = 0; y < 240; ++y) {
                u8* at = f.host.vram.data() + (kTopDefault - kVramPaddr) + 3 * (x * 240 + 240 - y);
                at[0] = static_cast<u8>(x >> 8), at[1] = static_cast<u8>(y), at[2] = static_cast<u8>(x & 0xFF);
            }
        }
        const present::ScreenImage top = f.Top();
        CHECK(top.IsCpu());
        CHECK(top.width == c.width);
        CHECK(top.height == c.height);
        REQUIRE(top.pixels->size() == std::size_t{c.width} * c.height * 4);
        const std::vector<u32> across = AcrossOfPicture(400, c.scale.y.n), down = DownOfPicture(240, c.scale.x.n);
        REQUIRE(across.size() == c.width);
        REQUIRE(down.size() == c.height);
        u64 wrong = 0;
        for (u32 py = 0; py < c.height; ++py) {
            for (u32 px = 0; px < c.width; ++px) {
                const u8* p = top.pixels->data() + (std::size_t{py} * c.width + px) * 4;
                const u32 x = across[px], y = down[py];
                wrong += p[0] != (x & 0xFF) || p[1] != y || p[2] != (x >> 8) || p[3] != 0xFF;
            }
        }
        CHECK_MESSAGE(wrong == 0, wrong << " host pixels are not their 1x pixel");
    }
}
