#include <reflet_tests/benchmark/bench_registry.h>

#include <reflet_images.h>
#include <reflet_kits/media/gif.h>

#include <cstddef>
#include <cstdio>
#include <string_view>
#include <utility>
#include <vector>

namespace reflet::bench {

  void runMediaPipelineBenchmarks(PipelineContext& ctx, std::vector<BenchmarkResult>& results) {
    constexpr std::string_view kGifName = "animated/spinner.gif";
    const auto gif_entry = images::ImageRegistry::find(kGifName);
    if (!gif_entry.valid()) {
      std::fprintf(stderr, "[warn] Skipping GIF benchmark: asset '%.*s' not found.\n",
                   static_cast<int>(kGifName.size()), kGifName.data());
      return;
    }

    const auto gif_region = static_cast<ImageRegion>(gif_entry);
    if (!gif_region.file || !gif_region.file->valid()) {
      std::fprintf(stderr, "[warn] Skipping GIF benchmark: asset '%.*s' has invalid file backing.\n",
                   static_cast<int>(kGifName.size()), kGifName.data());
      return;
    }

    GifAnimation64 gif;
    const auto gif_bytes = gif_region.file->bytes();
    if (!gif.loadFromMemory(gif_bytes) || gif.empty()) {
      std::fprintf(stderr, "[warn] Skipping GIF benchmark: failed to decode '%.*s'.\n",
                   static_cast<int>(kGifName.size()), kGifName.data());
      return;
    }

    const std::size_t gif_rgba_bytes = gif.frameCount() * gif.currentFrame().rgba.size();
    std::printf("GIF input is %zu bytes and decodes to %zu retained RGBA bytes across %zu frames.\n", gif_bytes.size(),
                gif_rgba_bytes, gif.frameCount());

    const int num_iterations = ctx.num_iterations;
    const int num_warmup = ctx.num_warmup;

    BenchmarkResult res{
        .id = "A6",
        .name = "GIF decode + frame storage (memory)",
        .memory_footprint_bytes = sizeof(gif) + gif_rgba_bytes,
        .items_per_iteration = 1.0,
        .is_fps = false,
    };
    res.timings_us.reserve(static_cast<std::size_t>(num_iterations));
    resetHeapCounters();

    bool loaded = false;
    for (int run = -num_warmup; run < num_iterations; ++run) {
      gif.clear();
      if (run >= 0) {
        startHeapTracking();
      }

      const auto t0 = Clock::now();
      loaded = gif.loadFromMemory(gif_bytes);
      const auto t1 = Clock::now();

      if (run >= 0) {
        stopHeapTracking();
        res.timings_us.push_back(toUs(t1 - t0));
      }

      if (!loaded || gif.empty()) {
        std::fprintf(stderr, "[warn] GIF benchmark aborted: decode failed during iteration for '%.*s'.\n",
                     static_cast<int>(kGifName.size()), kGifName.data());
        return;
      }
    }

    res.total_heap_allocations = heapAllocCount();
    res.total_heap_bytes = heapAllocBytes();
    results.push_back(std::move(res));
  }

}  // namespace reflet::bench

REFLET_REGISTER_PIPELINE_BENCH(kRegMediaGifBench,
                               "kit.media.gif",
                               "media",
                               220,
                               reflet::bench::runMediaPipelineBenchmarks);
