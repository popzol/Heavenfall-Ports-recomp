#include "gpu/texture/async_decode.h"

#include <algorithm>
#include <new>
#include <system_error>
#include <utility>

#include "gpu/texture/decode.h"
#include "mh4n/host_thread_name.h"

namespace mh4n::gpu::texture {

namespace {

// Two workers can each hold a 2048x2048 RGBA8 input and output. Also bound the number of small mip levels.
constexpr std::size_t kMaxBytes = 64u << 20;
constexpr std::size_t kMaxJobs = 512;

std::size_t RgbaBytes(const CacheKey& key) {
    return std::size_t{key.width} * key.height * 4;
}

}  // namespace

AsyncDecoder::AsyncDecoder() {
    // two threads: a load's textures in parallel with the renderer and with each other, a phone's cores to spare
    const unsigned n = std::clamp(std::thread::hardware_concurrency() / 4, 1u, 2u);
    for (unsigned i = 0; i < n; ++i) {
        // Keep any worker already started so the destructor can join it.
        try {
            threads_.emplace_back([this] {
                SetHostThreadName("mh4n-texload");
                Run();
            });
        } catch (const std::system_error&) {
            break;
        } catch (const std::bad_alloc&) {
            break;
        }
    }
}

std::unique_ptr<AsyncDecoder> AsyncDecoder::TryCreate() {
    try {
        auto decoder = std::make_unique<AsyncDecoder>();
        if (!decoder->threads_.empty()) return decoder;
    } catch (const std::bad_alloc&) {
        return nullptr;
    } catch (const std::system_error&) {
        return nullptr;
    }
    return nullptr;
}

AsyncDecoder::~AsyncDecoder() {
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
    }
    work_.notify_all();
    for (std::thread& t : threads_) {
        t.join();
    }
}

bool AsyncDecoder::Start(const CacheKey& key, const u8* bytes, std::size_t size) {
    if (bytes == nullptr || !IsValidSize(key.width, key.height) || !IsValidFormat(static_cast<u32>(key.format)) ||
        size != EncodedBytes(key.format, key.width, key.height)) {
        return false;
    }
    std::lock_guard lock(mutex_);
    const std::size_t reserve = size + RgbaBytes(key); // validated dimensions bound each to 16 MiB
    if (threads_.empty() || jobs_.size() >= kMaxJobs || reserve > kMaxBytes - reserved_bytes_) {
        return false;
    }
    try {
        if (!jobs_.try_emplace(key).second) return false;
        queue_.push_back(Job{key, std::vector<u8>(bytes, bytes + size)});
    } catch (const std::bad_alloc&) {
        jobs_.erase(key);
        return false;
    }
    reserved_bytes_ += reserve;
    work_.notify_one();
    return true;
}

std::optional<AsyncDecoder::Result> AsyncDecoder::Take(const CacheKey& key, bool& pending) {
    std::lock_guard lock(mutex_);
    auto it = jobs_.find(key);
    pending = it != jobs_.end() && !it->second.result;
    if (it == jobs_.end() || !it->second.result) {
        return std::nullopt;
    }
    std::optional<Result> result = std::move(it->second.result);
    reserved_bytes_ -= result->rgba8.size();
    jobs_.erase(it);
    return result;
}

void AsyncDecoder::Sweep(const TextureCache& cache) {
    std::lock_guard lock(mutex_);
    for (auto it = jobs_.begin(); it != jobs_.end();) {
        const auto current = it++;
        auto& [key, request] = *current;
        if (!request.result) continue;
        // A different face or mip may have forced synchronous decoding of this
        // whole image while a worker was still busy. Cache hits bypass Take.
        if (cache.Has(key)) {
            reserved_bytes_ -= request.result->rgba8.size();
            jobs_.erase(current);
            continue;
        }
        if (request.result->rgba8.empty()) continue;
        if (request.unclaimed) {
            // A rare draw can miss every time if its previous request expires between appearances.
            // Keep the key in the bounded map so Take asks for a synchronous decode on its next use.
            reserved_bytes_ -= request.result->rgba8.size();
            *request.result = Result{};
        }
        request.unclaimed = true;
    }
}

void AsyncDecoder::Run() {
    for (;;) {
        Job job;
        {
            std::unique_lock lock(mutex_);
            work_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (stop_) {
                return;
            }
            job = std::move(queue_.front());
            queue_.pop_front();
        }
        Result result;
        bool decoded = false;
        try {
            result.hash = ContentHash(job.bytes.data(), job.bytes.size());
            decoded = DecodeToRgba8(job.bytes.data(), job.bytes.size(), job.key.width, job.key.height,
                                    job.key.format, result.rgba8);
        } catch (const std::bad_alloc&) {
            // Return a finished, empty result. Insert rejects it and Get can retry on the renderer.
        }
        const std::size_t rgba = RgbaBytes(job.key);
        if (!decoded || result.rgba8.size() != rgba) std::vector<u8>().swap(result.rgba8);
        const std::size_t released = job.bytes.size() + rgba - result.rgba8.size();
        std::vector<u8>().swap(job.bytes);
        std::lock_guard lock(mutex_);
        reserved_bytes_ -= released;
        auto it = jobs_.find(job.key);
        if (it != jobs_.end()) {
            it->second.result = std::move(result);
        }
    }
}

}  // namespace mh4n::gpu::texture
