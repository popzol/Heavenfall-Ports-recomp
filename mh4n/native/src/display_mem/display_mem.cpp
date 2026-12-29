// Derived from Azahar src/video_core/pica/regs_external.h and regs_lcd.h at 5f3306d13cab40bbd5cf38f2cf3ae8b6e6eedca6
// (GPL-2.0-or-later): the word positions of the framebuffer and colour fill registers, as our gpu_capture/image
// has them; see native/THIRD_PARTY.md. The rest is ours.
// Copyright 2023-2026 Citra Emulator Project / Azahar Emulator Project (regs_external.h)
// Copyright 2023-2024 Citra Emulator Project / Azahar Emulator Project (regs_lcd.h)
#include "display_mem/display_mem.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "gpu/native/scaled_screens.h"
#define XXH_INLINE_ALL
#include <xxhash.h>
#include "gpu/queue/queue_gpu.h"
#include "mh4n/options.h"
#include "mh4n/pacing_trace.h"
#include "mh4n/village_entry.h"
#include "mh4n/gpu_debug.h"
#include "mh4n/log.h"

#include <cstdlib>
#include <cstring>
#include "mh4n/registry.h"

#if MH4N_DISPLAY_MEM_PLATFORM
#include "platform/platform_native.h"
#endif

namespace mh4n::display_mem {

namespace {

constexpr const char* kLog = "GPU.DisplayMem";

#if MH4N_DISPLAY_MEM_PLATFORM
// The top screen's framebuffer size register (word 0x17 of the first framebuffer block, which starts
// at word 0x100 of the GPU registers): the high half is the number of columns stored, the width the
// top screen shows (400, or what the hooks make of it).
constexpr u32 kTopSizeRegister = gpu_capture::DisplayShadow::kGpuBase + 4 * (0x100 + 0x17);
#endif

// Word indices of a screen's framebuffer registers (framebuffer_config[screen] of the GPU register
// array, as image.cpp reads them) and of the colour fill registers in the LCD array.
constexpr u32 kFbConfigBase = 0x100;
constexpr u32 kFbConfigWords = 0x40;
constexpr u32 kFbSize = 0x17;
constexpr u32 kFbAddressLeft1 = 0x1A;
constexpr u32 kFbAddressLeft2 = 0x1B;
constexpr u32 kFbFormat = 0x1C;
constexpr u32 kFbActive = 0x1E;
constexpr u32 kFbStride = 0x24;
constexpr u32 kLcdColorFillTop = 0x81;
constexpr u32 kLcdColorFillBottom = 0x281;

// The upright RGBA8 `pixels` of a screen (width x height: across, down) at `scale`: Across().Host(width) x
// Down().Host(height) pixels, each host pixel the 1x pixel the renderer's picture shows there (scaled_screens.h
// ScreenColumnOf, ScreenRowOf): the size and the places ReadScaledScreen's pictures have.
std::shared_ptr<std::vector<u8>> Enlarge(const std::vector<u8>& pixels, u32 width, u32 height, RenderScale scale,
                                         std::shared_ptr<std::vector<u8>> previous = {}) {
    const AxisScale across = scale.Across(), down = scale.Down();
    const u32 out_width = across.Host(width), out_height = down.Host(height);
    const std::size_t bytes = static_cast<std::size_t>(out_width) * out_height * 4;
    auto out = std::make_shared<std::vector<u8>>();
    // The app recognises a new picture by its vector. Reuse only the bytes, all overwritten below,
    // and only once the previous picture has no readers.
    if (previous && previous.use_count() == 1 && previous->size() == bytes) {
        out->swap(*previous);
    } else {
        previous.reset();
        out->resize(bytes);
    }
    std::vector<u32> column(out_width);  // the 1x column of each host column (below `width`: x < Host(width))
    for (u32 x = 0; x < out_width; ++x) {
        column[x] = gpu::ScreenColumnOf(across, width, x);
    }
    const std::size_t row_bytes = static_cast<std::size_t>(out_width) * 4;
    for (u32 y = 0; y < out_height; ++y) {
        u8* row = out->data() + y * row_bytes;
        const u32 in_y = gpu::ScreenRowOf(down, height, y);
        if (y > 0 && gpu::ScreenRowOf(down, height, y - 1) == in_y) {
            std::memcpy(row, row - row_bytes, row_bytes);  // (the same 1x row as the host row above)
            continue;
        }
        const u8* in = pixels.data() + static_cast<std::size_t>(in_y) * width * 4;
        for (u32 x = 0; x < out_width; ++x) {
            std::memcpy(row + static_cast<std::size_t>(x) * 4, in + static_cast<std::size_t>(column[x]) * 4, 4);
        }
    }
    return out;
}

}  // namespace

DisplayMemGpu::DisplayMemGpu(gpu::Host& host, std::unique_ptr<gpu::Gpu> inner)
    : host_(host), inner_(std::move(inner)) {
    if (const char* v = std::getenv("MH4N_PUBLISH_ON_CHANGE"); v != nullptr && *v == '1') {
        publish_on_change_ = true;
        MH4N_LOG(Info, kLog, "the screens published at a VBlank after a change, and 60 times a second at least");
    }
    // Load takes the registers as little-endian bytes: read them from the inner GPU's register file.
    std::vector<u8> gpu_regs(4 * gpu_capture::DisplayShadow::kGpuRegWords);
    std::vector<u8> lcd_regs(4 * gpu_capture::DisplayShadow::kLcdRegWords);
    const auto put = [](std::vector<u8>& bytes, u32 index, u32 value) {
        for (u32 i = 0; i < 4; ++i) {
            bytes[4 * index + i] = static_cast<u8>(value >> (8 * i));
        }
    };
    for (u32 i = 0; i < gpu_capture::DisplayShadow::kGpuRegWords; ++i) {
        put(gpu_regs, i, inner_->ReadReg(gpu_capture::DisplayShadow::kGpuBase + 4 * i));
    }
    for (u32 i = 0; i < gpu_capture::DisplayShadow::kLcdRegWords; ++i) {
        put(lcd_regs, i, inner_->ReadReg(gpu_capture::DisplayShadow::kLcdBase + 4 * i));
    }
    shadow_.Load(gpu_regs.data(), lcd_regs.data());
    scaled_ = dynamic_cast<gpu::ScaledScreens*>(inner_.get());
    scale_ = scaled_ != nullptr ? scaled_->ScreenScale().Clamped() : RenderScale{};
    if (scaled_ != nullptr && !scaled_->HasScreens()) {
        scaled_ = nullptr;  // (a scale of 1 without asynchronous screens: the screens come from guest memory)
    }
}

void DisplayMemGpu::Execute(const gpu::GxCommand& command) {
    inner_->Execute(command);
}

void DisplayMemGpu::WriteReg(u32 addr, u32 value) {
    inner_->WriteReg(addr, value);
    shadow_.WriteReg(addr, value);
    screens_changed_ = true;
}

u32 DisplayMemGpu::ReadReg(u32 addr) {
    return inner_->ReadReg(addr);
}

void DisplayMemGpu::SetBufferSwap(u32 screen, const gpu::FrameBufferInfo& info) {
    inner_->SetBufferSwap(screen, info);
    screens_changed_ = true;
    if (screen == 0) {
        ++top_swaps_;
    }
    // GPU::VirtualToPhysicalAddress: 0 stays 0, an address in no window is kept.
    const auto physical = [this](u32 vaddr) {
        if (vaddr == 0) {
            return 0u;
        }
        const auto converted = host_.VirtualToPhysical(vaddr);
        return converted ? *converted : vaddr;
    };
    shadow_.ApplySwap(screen, info, physical(info.address_left), physical(info.address_right));
}

void DisplayMemGpu::SetColorFill(u32 fill) {
    inner_->SetColorFill(fill);
    shadow_.ApplyFill(fill);
    screens_changed_ = true;
}

void DisplayMemGpu::FlushRegion(u32 vaddr, u32 size) {
    inner_->FlushRegion(vaddr, size);
}

void DisplayMemGpu::InvalidateRegion(u32 vaddr, u32 size) {
    inner_->InvalidateRegion(vaddr, size);
}

namespace {
// The pacing trace (MH4N_PACING_TRACE): a renderer frame counter worth a mark (the times need MH4N_GPU_COUNTERS too:
// the renderer reads its clock only then).
void MarkCounter(const gpu::Counter& c) {
    const std::string& n = c.name;
    const pacing::Kind kind = n == "pipeline_sync_us" ? pacing::kRenderSync
                              : n == "tex_us"         ? pacing::kRenderTex
                              : n == "pace_us"        ? pacing::kRenderPace
                              : n == "draw_us"        ? pacing::kRenderDraw
                              : n == "writeback_us"   ? pacing::kRenderWriteback
                              : n == "ring_wait_us"   ? pacing::kRenderRing
                              : n == "pipeline_skipped" ? pacing::kRenderSkipped
                              : n == "cpu_us"         ? pacing::kRenderCpu
                              : n == "materialize_us" ? pacing::kRenderMaterialize
                              : n == "compose_us"     ? pacing::kRenderCompose
                              : n == "vtx_us"         ? pacing::kRenderVertex
                              : n == "prep_us"        ? pacing::kRenderPrep
                              : n == "tgt_us"         ? pacing::kRenderTarget
                              : n == "fallback_draws" ? pacing::kRenderFallback
                              : n == "pipeline_async_builds" ? pacing::kRenderAsyncBuilds
                              : n == "texture_uploads" ? pacing::kRenderUploads
                              : n == "gpu_us"         ? pacing::kRenderGpu
                              : n == "decode_us"      ? pacing::kRenderDecode
                              : n == "upload_us"      ? pacing::kRenderUpload
                              : n == "load_us"        ? pacing::kRenderLoad
                              : n == "create_us"      ? pacing::kRenderCreate
                              : n == "writebacks_cpu" ? pacing::kRenderWbCpu
                              : n == "writebacks_texture" ? pacing::kRenderWbTexture
                              : n == "writebacks_gx"  ? pacing::kRenderWbGx
                              : n == "writebacks_overlap" ? pacing::kRenderWbOverlap
                              : n == "writebacks_other" ? pacing::kRenderWbOther
                              : n == "ab_phase"       ? pacing::kRenderAbPhase
                                                      : pacing::Kind{0};
    if (kind != 0 && c.value != 0) {
        pacing::Mark(kind, static_cast<u32>(std::min<u64>(c.value, 0xFFFFFFFFu)));
    }
}
}  // namespace

void DisplayMemGpu::VBlank(u32 screen) {
    inner_->VBlank(screen);
    // MH4N_GPU_COUNTERS=N: every N top-screen VBlanks, the inner GPU's non-zero frame counters (a debugging aid)
    static const int counters_every = [] { const char* v = std::getenv("MH4N_GPU_COUNTERS"); return v ? std::atoi(v) : 0; }();
    if (screen == 0 && counters_every > 0) {
        if (auto* debug = dynamic_cast<gpu::GpuDebug*>(inner_.get())) {
            std::string line;
            for (const gpu::Counter& c : debug->TakeFrameCounters()) {
                MarkCounter(c);
                if (c.value != 0) {
                    line += fmt::format(" {}={}", c.name, c.value);
                }
            }
            // MH4N_GPU_TIME=1: the GPU's time for the frame's work (timestamps; it waits for the GPU at every VBlank)
            static const bool gpu_time = [] { const char* v = std::getenv("MH4N_GPU_TIME"); return v != nullptr && *v == '1'; }();
            if (gpu_time) {
                if (const std::optional<u64> ns = debug->TakeFrameGpuTimeNs()) {
                    line += fmt::format(" gpu_us={}", *ns / 1000);
                }
            }
            if (++counter_vblanks_ % counters_every == 0) {
                MH4N_LOG(Info, kLog, "vblank {}:{}", counter_vblanks_, line);
            }
        }
    }
    // the pacing trace (MH4N_PACING_TRACE, without MH4N_GPU_COUNTERS: it takes them): where the renderer's frame went
    if (screen == 0 && counters_every <= 0 && pacing::Trace::Get().On()) {
        if (auto* debug = dynamic_cast<gpu::GpuDebug*>(inner_.get())) {
            for (const gpu::Counter& c : debug->TakeFrameCounters()) {
                MarkCounter(c);
            }
        }
    }
    if (screen != 0 || sinks_.empty()) {
        return;
    }
    if (publish_on_change_) {
        const u64 now = static_cast<u64>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
        constexpr u64 kAtLeastEveryNs = 16'000'000;  // (60 times a second and a little more)
        if (!screens_changed_ && now - last_publish_ns_ < kAtLeastEveryNs) {
            return;
        }
        screens_changed_ = false;
        last_publish_ns_ = now;
    }
    if (scaled_ != nullptr) {
        const bool hidden = std::any_of(sinks_.begin(), sinks_.end(), [](const present::ScreenSink* s) {
            return s->ScreenHidden(1);
        });
        if (hidden != touch_hidden_) {
            touch_hidden_ = hidden;
            scaled_->SetTouchScreenShown(!hidden);
        }
    }
    present::DisplayFrame frame;
    frame.sequence = next_sequence_++;
    if (link_ != nullptr) {
        frame.game_frame = link_->game_frame.load();
        if (link_->runtime != nullptr) {
            frame.tick = link_->runtime->Clock().Now();
        }
    }
    transfer_[0] = transfer_[1] = 0;
    frame.top = BuildScreen(0);
    // the touch screen while it is hidden: not built (the renderer draws neither it nor its picture then, and
    // building it from its framebuffer's memory would wait for the GPU)
    const bool bottom_hidden = scaled_ != nullptr && touch_hidden_;
    if (!bottom_hidden) {
        frame.bottom = BuildScreen(1);
    }
    const u32 entry = village::Current();
    if (scaled_ && (entry || village_.id)) ShowVillageWhenReady(frame, entry, pacing::NowNs());
    pacing::Mark(pacing::kPublish, frame.game_frame);
    pacing::Mark(pacing::kPublishSwap, top_swaps_);
    for (present::ScreenSink* sink : sinks_) {
        sink->Publish(frame);
    }
}

void DisplayMemGpu::ShowVillageWhenReady(present::DisplayFrame& frame, u32 entry, u64 now) {
    // Only the pictures change. The game, decoder, pipeline workers and both sinks
    // continue at their usual rate. Never wait for the rest of the texture pack.
    auto& v = village_;
    if (entry != v.id) {
        if (v.id) MH4N_LOG(Info, kLog, "village entry {} cancelled at frame {}", v.id, frame.game_frame);
        v = {};
        if (!entry) return;
        v.id = entry;
        v.armed_ns = now;
    }
    const auto top = scaled_->WorkFor(transfer_[0], frame.top ? frame.top->shared.get() : nullptr);
    const auto bottom = scaled_->WorkFor(transfer_[1], frame.bottom ? frame.bottom->shared.get() : nullptr);
    const bool substituted = top.substituted || (frame.bottom && bottom.substituted);
    const u32 pending = top.hd_pending + (bottom.entry == entry ? bottom.hd_pending : 0);
    const u64 skipped = top.skipped + (bottom.entry == entry ? bottom.skipped : 0);
    static const bool trace = [] {
        const char* value = std::getenv("MH4N_TRACE_VILLAGE");
        return value && *value == '1';
    }();
    if (trace) {
        MH4N_LOG(Info, kLog, "village transfer frame={} entry={} top={} bottom={} shared={} world={} loading={} "
                 "hd_pending={} skipped={}", frame.game_frame, entry, top.entry, bottom.entry,
                 frame.top && frame.top->IsShared(), top.world, v.loading.top.has_value(), pending, skipped);
    }
    const auto finish = [&](const char* reason) {
        MH4N_LOG(Info, kLog, "village entry {} {} at frame {}, held {} ms, hd_pending={} skipped={}", entry, reason,
                 frame.game_frame, v.held_ns ? (now - v.held_ns) / 1000000 : 0, pending, skipped);
        village::Finish(entry);
        v = {};
    };
    // Fail open if the world never arrives or a worker stalls. The deadlines
    // bound separate phases and never extend when more assets are discovered.
    if ((!v.held_ns && now - v.armed_ns >= 10'000'000'000ull) ||
        (v.held_ns && now - v.held_ns >= 1'500'000'000ull)) {
        return finish("timeout");
    }
    if (!v.held_ns) {
        if (top.entry != entry || !frame.top) return;
        if (!top.world) {
            // HoldIncomplete may still be showing the hunter preview over the first loading transfer.
            if (substituted) return;
            if (v.preview) village::Loading(entry);
            v.preview = 0;
            v.loading = frame;
            return;
        }
        // One queued hunter preview can precede the loading art. Input on that
        // picture or another 3D transfer means we may already be playing: never
        // mistake a later menu for the loading screen. Repeated VBlanks don't count.
        if (!village::World(entry)) return finish("cancelled");
        if (!v.loading.top) {
            if (v.preview && v.preview != transfer_[0]) return finish("missed loading");
            v.preview = transfer_[0];
            return;
        }
    }
    // A scaled bottom transfer must also belong to this entry. Plain framebuffer
    // pixels have no transfer tag. A hidden bottom never delays the top.
    const bool same_bottom = frame.bottom && v.loading.bottom &&
                             (frame.bottom->shared ? frame.bottom->shared == v.loading.bottom->shared
                                                   : frame.bottom->cpu_transfer == v.loading.bottom->cpu_transfer);
    const bool complete = frame.top && top.entry == entry && top.world && !substituted && !pending && !skipped &&
                          (!transfer_[1] || (bottom.entry == entry && !same_bottom));
    const auto ready = [](const auto& screen) { return !screen->shared || screen->shared->Ready(); };
    if (complete && (!frame.bottom || (ready(frame.top) && ready(frame.bottom)))) return finish("ready");
    const auto compatible = [](const auto& a, const auto& b) {
        return a && b && a->width == b->width && a->height == b->height &&
               static_cast<bool>(a->shared) == static_cast<bool>(b->shared);
    };
    if (!compatible(frame.top, v.loading.top) || !transfer_[0] ||
        (frame.bottom && !compatible(frame.bottom, v.loading.bottom)) || village::Current() != entry) {
        return finish("display changed");
    }
    // Both apps select finished pictures independently. Hand off a finished pair
    // together, even if a newer draw is already in flight at every VBlank.
    if (v.pending.top && frame.bottom && ready(v.pending.top) && ready(v.pending.bottom)) {
        frame.top = std::move(v.pending.top);
        frame.bottom = std::move(v.pending.bottom);
        return finish("ready");
    }
    if (complete && !v.pending.top) {
        v.pending.top = frame.top;
        v.pending.bottom = frame.bottom;
    }
    if (!v.held_ns) {
        v.held_ns = now;
        MH4N_LOG(Info, kLog, "village entry {} at frame {}, hd_pending={} skipped={}", entry, frame.game_frame,
                 pending, skipped);
    }
    frame.top = v.loading.top;
    if (frame.bottom) frame.bottom = v.loading.bottom;
}

// MH4N_SCALE_LOG=<n> (gpu/native's measurement aid, its display side): a screen built from guest memory at 1x while the
// renderer draws at a higher scale (no shared picture and no scaled one for its framebuffer), when it starts after 60
// frames without, with the framebuffer's registers; n lines at most.
void DisplayMemGpu::LogMemoryScreen(u32 screen) {
    static const u32 limit = [] {
        const char* v = std::getenv("MH4N_SCALE_LOG");
        return v != nullptr ? static_cast<u32>(std::max(0, std::atoi(v))) : 0u;
    }();
    if (memory_screen_logs_ >= limit) {
        return;
    }
    const u32 frame = link_ != nullptr ? link_->game_frame.load() : static_cast<u32>(next_sequence_);
    const bool again = !memory_screen_seen_[screen] || frame - memory_screen_frame_[screen] > 60;
    memory_screen_seen_[screen] = true;
    memory_screen_frame_[screen] = frame;
    if (!again) {
        return;
    }
    ++memory_screen_logs_;
    const u32 fb = kFbConfigBase + kFbConfigWords * screen;
    const bool first_buffer = shadow_.GpuReg(fb + kFbActive) == 0;
    MH4N_LOG(Info, kLog, "scale f{}: display: the {} screen built from guest memory at 1x (framebuffer {:08x}, format {}, stride {}, "
             "rows {}, colour fill {:08x})",
             frame, screen == 0 ? "top" : "touch", shadow_.GpuReg(fb + (first_buffer ? kFbAddressLeft1 : kFbAddressLeft2)),
             shadow_.GpuReg(fb + kFbFormat) & 7, shadow_.GpuReg(fb + kFbStride), shadow_.GpuReg(fb + kFbSize) >> 16,
             shadow_.LcdReg(screen == 0 ? kLcdColorFillTop : kLcdColorFillBottom));
}

std::optional<present::ScreenImage> DisplayMemGpu::BuildScreen(u32 screen) {
#if MH4N_DISPLAY_MEM_PLATFORM
    if (screen == 0 && link_ != nullptr && link_->runtime != nullptr) {
        // The reference's hooks write the top framebuffer's size register; here the platform keeps
        // what they asked for.
        if (const auto platform = platform::NativePlatform::Find(*link_->runtime)) {
            const u32 rows = std::min<u32>(platform->TopScreenRows(), 0xFFFF);
            if (rows != 0) {
                const u32 old = shadow_.GpuReg((kTopSizeRegister - gpu_capture::DisplayShadow::kGpuBase) / 4);
                shadow_.WriteReg(kTopSizeRegister, (old & 0xFFFF) | (rows << 16));
            }
        }
    }
#endif
    if (scaled_ != nullptr) {
        // (the app's side may have refused them since: present::SharedPicturesRefused, then pixels from now on)
        const bool wanted = shared_wanted_ && !present::SharedPicturesRefused();
        if (shared_asked_ != wanted) {  // (asked here, on the renderer's own thread)
            MH4N_LOG(Info, kLog, "shared screens asked of the renderer: {}{}", wanted ? "on" : "off",
                     shared_wanted_ && !wanted ? " (the app's side can't show them: the screens as pixels)" : "");
            scaled_->SetSharedScreens(wanted);
            shared_asked_ = wanted;
        }
        if (wanted) {
            if (std::optional<present::ScreenImage> shared = BuildSharedScreen(screen)) {
                last_error_[screen].clear();
                last_scaled_[screen] = LastScaled{};
                return shared;
            }
        }
        if (std::optional<present::ScreenImage> scaled = BuildScaledScreen(screen)) {
            transfer_[screen] = scaled->cpu_transfer;
            last_error_[screen].clear();
            return scaled;
        }
        // (1.0.2) the touch screen's framebuffer of a turn whose draws the renderer left out (it was hidden then) holds
        // the top screen's picture: no touch screen this frame, rather than the top screen in small (the sink keeps its
        // last one). It is not read from memory either, which would wait for the GPU.
        if (screen == 1 && ShownFramebufferLeftOut(screen)) {
            return std::nullopt;
        }
        last_scaled_[screen] = LastScaled{};
        PrepareScreenMemory(screen);  // a framebuffer the renderer still owes (asynchronous screens) is written first
        if (!scale_.IsOne()) {
            LogMemoryScreen(screen);
        }
    }
    static const bool check = [] {
        const char* v = std::getenv("MH4N_DISPLAY_CHECK");
        return v != nullptr && *v == '1';
    }();
    std::optional<present::ScreenImage> fast = BuildMemoryScreen(screen);
    if (fast && !check) {
        last_error_[screen].clear();
        return fast;
    }
    gpu_capture::Image image;
    std::string error;
    const gpu_capture::PhysicalPointerFn memory = [this](u32 paddr, u32 size) -> const u8* {
        return host_.PhysicalPointer(paddr, size);
    };
    if (!shadow_.BuildScreen(screen, memory, image, &error)) {
        if (error != last_error_[screen]) {
            MH4N_LOG(Warning, kLog, "screen {} is not shown: {}", screen, error);
            last_error_[screen] = error;
        }
        return std::nullopt;
    }
    last_error_[screen].clear();
    present::ScreenImage result;
    result.width = image.width;
    result.height = image.height;
    auto pixels = std::make_shared<std::vector<u8>>(static_cast<std::size_t>(image.width) * image.height * 4);
    for (std::size_t i = 0; i < static_cast<std::size_t>(image.width) * image.height; ++i) {
        (*pixels)[4 * i + 0] = image.rgb[3 * i + 0];
        (*pixels)[4 * i + 1] = image.rgb[3 * i + 1];
        (*pixels)[4 * i + 2] = image.rgb[3 * i + 2];
        (*pixels)[4 * i + 3] = 0xFF;
    }
    if (!scale_.IsOne()) {
        // The renderer has no picture of this framebuffer at its scale: the 1x one, as large.
        pixels = Enlarge(*pixels, result.width, result.height, scale_);
        result.width = scale_.Across().Host(result.width);
        result.height = scale_.Down().Host(result.height);
    }
    result.pixels = std::move(pixels);
    result.region = {0, 0, result.width, result.height};
    if (fast) {  // MH4N_DISPLAY_CHECK=1: the fast path against this one
        const bool same = fast->width == result.width && fast->height == result.height &&
                          *fast->pixels == *result.pixels;
        static int reported = 0;
        if (!same && reported++ < 5) {
            MH4N_LOG(Error, kLog, "screen {}: the fast picture differs from the reference one", screen);
        }
    }
    return result;
}

namespace {

// One framebuffer pixel as RGBA (gpu_capture::DecodeDisplayPixel, alpha 0xFF).
template <u32 Format>
inline void PutPixel(const u8* p, u8* out) {
    const auto c5 = [](u32 v) { return static_cast<u8>((v << 3) | (v >> 2)); };
    const auto c6 = [](u32 v) { return static_cast<u8>((v << 2) | (v >> 4)); };
    const auto c4 = [](u32 v) { return static_cast<u8>(v * 17); };
    if constexpr (Format == 0) {  // RGBA8
        out[0] = p[3], out[1] = p[2], out[2] = p[1];
    } else if constexpr (Format == 1) {  // RGB8
        out[0] = p[2], out[1] = p[1], out[2] = p[0];
    } else {
        const u32 v = static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8);
        if constexpr (Format == 2) {  // RGB565
            out[0] = c5((v >> 11) & 0x1F), out[1] = c6((v >> 5) & 0x3F), out[2] = c5(v & 0x1F);
        } else if constexpr (Format == 3) {  // RGB5A1
            out[0] = c5((v >> 11) & 0x1F), out[1] = c5((v >> 6) & 0x1F), out[2] = c5((v >> 1) & 0x1F);
        } else {  // RGBA4
            out[0] = c4((v >> 12) & 0xF), out[1] = c4((v >> 8) & 0xF), out[2] = c4((v >> 4) & 0xF);
        }
    }
    out[3] = 0xFF;
}

// DisplayShadow::BuildScreen's picture (RendererSoftware's reading order, Azahar's index y * stride + stride - x:
// for x = 0 the first pixel of the next column, past the buffer for the last one), as RGBA.
template <u32 Format, u32 Bpp>
void DecodeFramebuffer(const u8* data, const u8* extra, u32 stride, u32 columns, u8* out) {
    static const u8 kZero[4] = {0, 0, 0, 0};
    const u64 stored = static_cast<u64>(columns) * stride;
    for (u32 y = 0; y < columns; ++y) {
        const u64 first = static_cast<u64>(y) * stride + stride;  // x = 0
        const u8* p0 = first < stored ? data + first * Bpp : (extra ? extra : kZero);
        PutPixel<Format>(p0, out + static_cast<size_t>(y) * 4);
        const u8* column = data + static_cast<u64>(y) * stride * Bpp;
        for (u32 x = 1; x < stride; ++x) {
            PutPixel<Format>(column + static_cast<size_t>(stride - x) * Bpp,
                             out + (static_cast<size_t>(x) * columns + y) * 4);
        }
    }
}

}  // namespace

std::optional<present::ScreenImage> DisplayMemGpu::BuildMemoryScreen(u32 screen) {
    const u32 fb = kFbConfigBase + kFbConfigWords * screen;
    const u32 fill = shadow_.LcdReg(screen == 0 ? kLcdColorFillTop : kLcdColorFillBottom);
    if (((fill >> 24) & 1) != 0) {
        return std::nullopt;  // a colour fill: the slow path makes it (rare)
    }
    const u32 address = shadow_.GpuReg(fb + kFbActive) == 0 ? shadow_.GpuReg(fb + kFbAddressLeft1)
                                                             : shadow_.GpuReg(fb + kFbAddressLeft2);
    const u32 format = shadow_.GpuReg(fb + kFbFormat) & 7;
    const u32 bpp = gpu_capture::BytesPerPixel(format);
    if (bpp == 0 || format > 4) {
        return std::nullopt;
    }
    const u32 stride = shadow_.GpuReg(fb + kFbStride) / bpp;
    const u32 columns = shadow_.GpuReg(fb + kFbSize) >> 16;
    const u64 stored = static_cast<u64>(columns) * stride * bpp;
    if (stride == 0 || columns == 0 || stored > 0xFFFFFFFFull) {
        return std::nullopt;
    }
    const u8* data = host_.PhysicalPointer(address, static_cast<u32>(stored));
    if (data == nullptr) {
        return std::nullopt;
    }
    const u8* extra = host_.PhysicalPointer(address + static_cast<u32>(stored), bpp);
    // what the picture is made of: the registers and the bytes (the extra pixel too)
    u64 key = XXH3_64bits(data, static_cast<size_t>(stored));
    const u32 params[7] = {address, format, stride, columns, scale_.x.n, scale_.y.n, extra != nullptr ? 1u : 0u};
    key = XXH3_64bits_withSeed(params, sizeof(params), key);
    if (extra != nullptr) {
        key = XXH3_64bits_withSeed(extra, bpp, key);
    }
    LastScreen& last = last_screen_[screen];
    if (last.valid && last.key == key) {
        return last.image;  // unchanged: the same pixels, nothing decoded
    }
    present::ScreenImage result;
    result.width = columns;
    result.height = stride;
    const size_t bytes = static_cast<size_t>(columns) * stride * 4;
    std::shared_ptr<std::vector<u8>> pixels;
    last.image.pixels.reset();
    if (last.storage != nullptr && last.storage.use_count() == 1 && scale_.IsOne() && last.storage->size() == bytes) {
        pixels = std::move(last.storage);  // nobody holds the old picture any more: its storage again
    } else {
        pixels = std::make_shared<std::vector<u8>>(bytes);
    }
    switch (format) {
    case 0: DecodeFramebuffer<0, 4>(data, extra, stride, columns, pixels->data()); break;
    case 1: DecodeFramebuffer<1, 3>(data, extra, stride, columns, pixels->data()); break;
    case 2: DecodeFramebuffer<2, 2>(data, extra, stride, columns, pixels->data()); break;
    case 3: DecodeFramebuffer<3, 2>(data, extra, stride, columns, pixels->data()); break;
    default: DecodeFramebuffer<4, 2>(data, extra, stride, columns, pixels->data()); break;
    }
    if (!scale_.IsOne()) {
        pixels = Enlarge(*pixels, result.width, result.height, scale_, std::move(last.storage));
        result.width = scale_.Across().Host(result.width);
        result.height = scale_.Down().Host(result.height);
    }
    last.storage = pixels;
    result.pixels = std::move(pixels);
    result.region = {0, 0, result.width, result.height};
    last.key = key;
    last.valid = true;
    last.image = result;
    return result;
}

std::optional<present::ScreenImage> DisplayMemGpu::BuildScaledScreen(u32 screen) {
    // The framebuffer the shadow shows (RendererSoftware::LoadFBToScreenInfo, as DisplayShadow::BuildScreen reads it).
    const u32 fb = kFbConfigBase + kFbConfigWords * screen;
    const u32 fill = shadow_.LcdReg(screen == 0 ? kLcdColorFillTop : kLcdColorFillBottom);
    if (((fill >> 24) & 1) != 0) {
        return std::nullopt;  // a colour fill: the 1x path makes it
    }
    const bool first_buffer = shadow_.GpuReg(fb + kFbActive) == 0;
    const u32 address = shadow_.GpuReg(fb + (first_buffer ? kFbAddressLeft1 : kFbAddressLeft2));
    const u32 other = shadow_.GpuReg(fb + (first_buffer ? kFbAddressLeft2 : kFbAddressLeft1));
    const u32 format = shadow_.GpuReg(fb + kFbFormat) & 7;
    const u32 bpp = gpu_capture::BytesPerPixel(format);
    const u32 stride = shadow_.GpuReg(fb + kFbStride);
    const u32 rows = shadow_.GpuReg(fb + kFbSize) >> 16;
    if (bpp == 0 || stride / bpp == 0 || rows == 0) {
        return std::nullopt;
    }
    present::ScreenImage result;
    result.width = scale_.Across().Host(rows);  // (ReadScaledScreen's size)
    result.height = scale_.Down().Host(stride / bpp);
    LastScaled& last = last_scaled_[screen];
    const bool last_fits = last.image && last.image->width == result.width && last.image->height == result.height;
    // B521: each read is the whole picture through the CPU (10 MB at 5x), and the window shows a picture a vsync of the
    // display at most: a picture already published is not read again, and while the display's vsync is known a new one
    // waits for the next vsync's time (the VBlank runs at up to 1000 Hz: a read at every VBlank held the renderer's
    // thread, and the game behind it, to a few frames a second)
    if (last_fits) {
        const u64 known = scaled_->ScaledScreenSequence(address, format, stride, rows);
        if (known != 0 && known == last.image->cpu_transfer) {
            return last.image;
        }
    }
    // Space successful reads by their start times. Counting from completion adds the GPU wait and RGBA
    // copy to the throttle. At 60 Hz a 2.2 ms read would suppress the next on-time frame (B1049).
    const u64 read_start_ns = pacing::NowNs();
    if (last_fits) {
        const u64 period = pacing::g_display_period_ns.load(std::memory_order_relaxed);
        if (period != 0 && read_start_ns - last.read_ns < period - period / 8) {
            return last.image;
        }
    }
    std::shared_ptr<std::vector<u8>> pixels = SparePixels(last);
    u64 sequence = 0;
    using Read = gpu::ScaledScreens::ScreenRead;
    Read read = scaled_->ReadScaledScreen(address, format, stride, rows, *pixels, /*wait=*/false, &sequence);
    if (read == Read::Pending) {
        // The GPU has not finished this picture (it may be frames behind the game): the screen's other framebuffer, the
        // frame before, when its picture is done and not older than the last one shown; else the last one again, for
        // kMaxRepeats VBlanks at most, so that a GPU that stays behind is waited for rather than the screen frozen.
        // (8: a phone's GPU often finishes a frame 3 to 5 VBlanks after the game made it; a wait there stops the
        // renderer, and the game behind it, every few frames: a Moto g06 showed one frame in five at 110-170 ms.)
        constexpr u64 kMaxRepeats = 8;
        const bool has_other = other != 0 && other != address;
        // Skip a whole readback we would discard. A known sequence does not imply readiness, and an equal
        // picture can still pick up the display's extra pixel from guest memory.
        const u64 known = has_other && last_fits ? scaled_->ScaledScreenSequence(other, format, stride, rows) : 0;
        if (has_other && (!last_fits || known == 0 || known >= last.image->cpu_transfer) &&
            scaled_->ReadScaledScreen(other, format, stride, rows, *pixels, /*wait=*/false, &sequence) == Read::Ready &&
            (!last_fits || sequence >= last.image->cpu_transfer)) {
            read = Read::Ready;
        } else if (last_fits && next_sequence_ - last.made < kMaxRepeats) {
            return last.image;
        } else {
            read = scaled_->ReadScaledScreen(address, format, stride, rows, *pixels, /*wait=*/true, &sequence);
        }
    }
    if (read != Read::Ready || pixels->size() != static_cast<std::size_t>(result.width) * result.height * 4) {
        return std::nullopt;
    }
    result.pixels = std::move(pixels);
    result.region = {0, 0, result.width, result.height};
    result.cpu_transfer = sequence;
    last.image = result;
    last.made = next_sequence_;
    last.read_ns = read_start_ns;
    return result;
}

std::shared_ptr<std::vector<u8>> DisplayMemGpu::SparePixels(LastScaled& last) {
    // (a buffer of the screen's own that nobody else holds any more: the last picture's, the window's, the one in flight
    // keep theirs; a read into it changes no size, so nothing is allocated or cleared)
    for (std::shared_ptr<std::vector<u8>>& spare : last.spares) {
        if (spare != nullptr && spare.use_count() == 1) {
            return spare;
        }
    }
    auto made = std::make_shared<std::vector<u8>>();
    if (last.spares.size() < kSparePixels) {
        last.spares.push_back(made);
    }
    return made;
}

std::optional<present::ScreenImage> DisplayMemGpu::BuildSharedScreen(u32 screen) {
    // (the registers as BuildScaledScreen reads them)
    const u32 fb = kFbConfigBase + kFbConfigWords * screen;
    const u32 fill = shadow_.LcdReg(screen == 0 ? kLcdColorFillTop : kLcdColorFillBottom);
    if (((fill >> 24) & 1) != 0) {
        return std::nullopt;
    }
    const u32 address = shadow_.GpuReg(fb + (shadow_.GpuReg(fb + kFbActive) == 0 ? kFbAddressLeft1 : kFbAddressLeft2));
    const u32 format = shadow_.GpuReg(fb + kFbFormat) & 7;
    const u32 bpp = gpu_capture::BytesPerPixel(format);
    const u32 stride = shadow_.GpuReg(fb + kFbStride);
    const u32 rows = shadow_.GpuReg(fb + kFbSize) >> 16;
    if (bpp == 0 || stride / bpp == 0 || rows == 0) {
        return std::nullopt;
    }
    gpu::ScaledScreens::SharedScreen got;
    if (scaled_->ReadSharedScreen(address, format, stride, rows, got) != gpu::ScaledScreens::ScreenRead::Ready ||
        got.picture == nullptr) {
        return std::nullopt;
    }
    present::ScreenImage result;
    result.shared = std::move(got.picture);
    transfer_[screen] = got.sequence;
    result.region = got.region;
    result.width = got.region.width;  // (the size at the renderer's scale, as the CPU form of these screens has it)
    result.height = got.region.height;
    if (!result.Valid()) {
        return std::nullopt;
    }
    return result;
}

bool DisplayMemGpu::ShownFramebufferLeftOut(u32 screen) {
    // (the registers as BuildScaledScreen reads them; a colour fill shows no framebuffer)
    const u32 fb = kFbConfigBase + kFbConfigWords * screen;
    const u32 fill = shadow_.LcdReg(screen == 0 ? kLcdColorFillTop : kLcdColorFillBottom);
    if (((fill >> 24) & 1) != 0) {
        return false;
    }
    const u32 address = shadow_.GpuReg(fb + kFbActive) == 0 ? shadow_.GpuReg(fb + kFbAddressLeft1)
                                                             : shadow_.GpuReg(fb + kFbAddressLeft2);
    return scaled_->ScreenLeftOut(address);
}

void DisplayMemGpu::PrepareScreenMemory(u32 screen) {
    const u32 fb = kFbConfigBase + kFbConfigWords * screen;
    const u32 address = shadow_.GpuReg(fb + kFbActive) == 0 ? shadow_.GpuReg(fb + kFbAddressLeft1)
                                                             : shadow_.GpuReg(fb + kFbAddressLeft2);
    const u32 bpp = std::max<u32>(gpu_capture::BytesPerPixel(shadow_.GpuReg(fb + kFbFormat) & 7), 1);
    const u64 bytes = u64{shadow_.GpuReg(fb + kFbStride)} * (shadow_.GpuReg(fb + kFbSize) >> 16) + bpp;  // (the extra pixel too)
    scaled_->PrepareMemory(address, static_cast<u32>(std::min<u64>(bytes, 0xFFFFFFFFull - address)));
}

void DisplayMemGpu::AddScreenSink(present::ScreenSink* sink) {
    sinks_.push_back(sink);
    shared_wanted_ = std::all_of(sinks_.begin(), sinks_.end(), [](const present::ScreenSink* s) {
        return s->WantsSharedPictures();
    });
    MH4N_LOG(Info, kLog, "a screen sink: {} sink(s), shared pictures {}", sinks_.size(), shared_wanted_ ? "wanted" : "not wanted");
}

void DisplayMemGpu::RemoveScreenSink(present::ScreenSink* sink) {
    std::erase(sinks_, sink);
}

void DisplayMemGpu::ReadScreen(const present::ScreenImage& screen, std::function<void(present::RgbImage)> done) {
    present::RgbImage out;
    if (screen.Valid() && screen.IsCpu()) {
        out.width = screen.width;
        out.height = screen.height;
        const std::size_t count = static_cast<std::size_t>(screen.width) * screen.height;
        out.rgb.resize(count * 3);
        for (std::size_t i = 0; i < count; ++i) {
            std::copy_n(screen.pixels->data() + 4 * i, 3, out.rgb.data() + 3 * i);
        }
    }
    done(std::move(out));
}

void DisplayMemGpu::Attach(std::shared_ptr<RuntimeLink> link) {
    link_ = std::move(link);
}

namespace {

std::unique_ptr<gpu::Gpu> MakeDisplayMem(gpu::Host& host, const Options& options) {
    const gpu::GpuFactory* null_factory = Registry<gpu::GpuFactory>::Instance().Find("null");
    if (null_factory == nullptr) {
        MH4N_LOG(Error, kLog, "the null GPU is not registered");
        return nullptr;
    }
    return std::make_unique<DisplayMemGpu>(host, (*null_factory)(host, options));
}

// The native renderer (gpu/native) with its screens shown from guest memory: it writes every target
// back before a display transfer, so at VBlank the framebuffers hold what it drew. Its GX engine
// starts with zeroed registers, so they are seeded with the values the null GPU starts with
// (PicaCore::InitializeRegs: the framebuffer defaults of nn::gx, the IRQ mask, ...).
std::unique_ptr<gpu::Gpu> MakeNativeDisplayOn(gpu::Host& host, const Options& options) {
    const auto& registry = Registry<gpu::GpuFactory>::Instance();
    const gpu::GpuFactory* native_factory = registry.Find("native");
    const gpu::GpuFactory* null_factory = registry.Find("null");
    if (native_factory == nullptr || null_factory == nullptr) {
        MH4N_LOG(Error, kLog, "the native or the null GPU is not registered");
        return nullptr;
    }
    std::unique_ptr<gpu::Gpu> inner = (*native_factory)(host, options);
    std::unique_ptr<gpu::Gpu> seed = (*null_factory)(host, options);
    if (inner == nullptr || seed == nullptr) {
        return nullptr;
    }
    using Shadow = gpu_capture::DisplayShadow;
    for (u32 i = 0; i < Shadow::kGpuRegWords; ++i) {
        const u32 addr = Shadow::kGpuBase + 4 * i;
        if (const u32 value = seed->ReadReg(addr); value != 0 && inner->ReadReg(addr) == 0) {
            inner->WriteReg(addr, value);
        }
    }
    for (u32 i = 0; i < Shadow::kLcdRegWords; ++i) {
        const u32 addr = Shadow::kLcdBase + 4 * i;
        if (const u32 value = seed->ReadReg(addr); value != 0 && inner->ReadReg(addr) == 0) {
            inner->WriteReg(addr, value);
        }
    }
    return std::make_unique<DisplayMemGpu>(host, std::move(inner));
}

// `--render-thread on` (or MH4N_RENDER_THREAD=1): the renderer and the screens' publication run on a thread of their
// own (gpu/queue, N2-22), so the game's thread only queues the GPU's work. Everything the renderer does, it does
// in the order the game asked, and InvalidateRegion waits for it: the guest sees the same memory, one frame later
// at most. Default off until each device has been measured.
bool RenderThreadWanted(const Options& options) {
    if (const char* env = std::getenv("MH4N_RENDER_THREAD")) {
        return *env == '1';
    }
    const std::string value = options.GetString("--render-thread", "off");
    return value == "on" || value == "1";
}

std::unique_ptr<gpu::Gpu> MakeNativeDisplay(gpu::Host& host, const Options& options) {
    if (!RenderThreadWanted(options)) {
        return MakeNativeDisplayOn(host, options);
    }
    // How many frames the game may run ahead of the renderer before its VBlank waits (`--render-queue N`, 2 to 4,
    // default 2): the queue's own default (4) let a GPU-bound phone run in bursts, a frame shown quickly and the next
    // late, with the input as many frames behind the picture.
    gpu::queue::QueueConfig config;
    u64 queued = 2;
    try {
        queued = options.GetUInt("--render-queue", 2);
    } catch (const OptionError& e) {
        MH4N_LOG(Error, kLog, "--render-queue: {}", e.what());
    }
    config.max_frames_queued = static_cast<u32>(std::clamp<u64>(queued, 2, 4));
    // MH4N_RENDER_QUEUE_SWAPS=1 (the PC app): the frames counted are the VBlanks that latched a new picture
    // (QueueConfig::frames_are_swaps), not every VBlank
    if (const char* swaps = std::getenv("MH4N_RENDER_QUEUE_SWAPS"); swaps != nullptr && *swaps == '1') {
        config.frames_are_swaps = true;
    }
    MH4N_LOG(Info, kLog, "the renderer runs on its own thread ({} frames queued at most{})", config.max_frames_queued,
             config.frames_are_swaps ? ", a frame a new picture" : "");
    // The wrapped GPU is made on the renderer thread (it owns every image it makes); `options` outlives the call.
    return std::make_unique<gpu::queue::QueueGpu>(
        host, [&options](gpu::Host& queue_host) { return MakeNativeDisplayOn(queue_host, options); }, config);
}

// The GPU factory gets no runtime: once the `devices` step has made the GPU, this step tells it
// which runtime it belongs to and follows the frame counter.
void AttachStep(Runtime& rt) {
    auto* gpu = gpu::FindGpu<DisplayMemGpu>(rt.Interfaces().gpu);
    if (gpu == nullptr) {
        return;
    }
    auto link = std::make_shared<RuntimeLink>();
    link->runtime = &rt;
    rt.OnFrame([link](u32 frame, u64) { link->game_frame.store(frame); });
    gpu->Attach(std::move(link));
}

}  // namespace

MH4N_REGISTER(gpu::GpuFactory, "null-display", MakeDisplayMem);
MH4N_REGISTER(present::DisplayGpu, "null-display", {});
MH4N_REGISTER(gpu::GpuFactory, "native-display", MakeNativeDisplay);
MH4N_OPTION("runner", "--render-queue", "N",
            "--render-thread on: the frames the game may run ahead of the renderer, 2 to 4 (default 2)");
MH4N_OPTION("runner", "--render-thread", "on|off",
            "--gpu native-display: run the renderer on a thread of its own (default off; MH4N_RENDER_THREAD=1 too)");
MH4N_REGISTER(present::DisplayGpu, "native-display", {});
MH4N_REGISTER(BootStep, "display_mem.attach", BootStep{Phase::Services, AttachStep});

}  // namespace mh4n::display_mem
