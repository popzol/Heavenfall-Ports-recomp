// Textures decoded on a thread of their own (the renderer's texture budget, native_gpu.cpp): an area's load brings dozens
// of new textures in one frame, and decoding them all on the renderer thread held that frame up for 40-160 ms. Past the
// frame's budget a new texture's bytes are copied and decoded here; the draws that need it are left out meanwhile (the
// last whole picture stands in, as for a pipeline not built yet), and the cache takes the result when its memory still
// holds the same bytes (TextureCache::Insert).
#pragma once

#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "gpu/texture/cache.h"

namespace mh4n::gpu::texture {

class AsyncDecoder {
public:
    struct Result {
        u64 hash = 0;            // ContentHash of the bytes it was decoded from
        std::vector<u8> rgba8;   // empty: the bytes did not decode
    };

    AsyncDecoder();
    ~AsyncDecoder();
    AsyncDecoder(const AsyncDecoder&) = delete;
    AsyncDecoder& operator=(const AsyncDecoder&) = delete;
    // Null when host resources are unavailable. The renderer can still decode synchronously.
    static std::unique_ptr<AsyncDecoder> TryCreate();

    // Decodes a copy of exactly EncodedBytes for `key`. False for invalid input, a duplicate request
    // or insufficient resources. A rejected request creates no pending work.
    bool Start(const CacheKey& key, const u8* bytes, std::size_t size);
    // Consume a finished result or report whether the request is still in flight, under one lock.
    std::optional<Result> Take(const CacheKey& key, bool& pending);
    // Drop finished requests that the renderer already resolved. For the rest, keep
    // the key but release unclaimed pixels after two sweeps so rare draws can finish.
    void Sweep(const TextureCache& cache);

private:
    struct Job {
        CacheKey key;
        std::vector<u8> bytes;
    };
    struct Request {
        std::optional<Result> result;
        bool unclaimed = false; // finished at the previous sweep and not requested since
    };
    void Run();

    std::mutex mutex_;
    std::condition_variable work_;
    std::deque<Job> queue_;
    std::map<CacheKey, Request> jobs_;
    std::size_t reserved_bytes_ = 0; // encoded copies plus RGBA space, including results awaiting Take
    bool stop_ = false;
    std::vector<std::thread> threads_;
};

}  // namespace mh4n::gpu::texture
