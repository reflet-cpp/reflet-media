#pragma once

/// @file gif.h
/// @brief Zero-allocation runtime GIF animation decoder and player with owned GPU frame texture.
/// @ingroup reflet_graphics_image

#include <reflet_base/base/compiler_features.h>
#include <reflet_base/io/file_io.h>
#include <reflet_graphics/canvas/canvas.h>
#include <reflet_graphics/color/color.h>
#include <reflet_graphics/image/animated_image.h>
#include <reflet_graphics/rendering/base/device_resource.h>
#include <reflet_graphics/vector/shapes.h>
#include <reflet_images.h>

#include <bgfx/bgfx.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#if __has_include(<mdspan>)
#include <mdspan>
#endif
#include <memory>
#include <new>
#include <span>
#include <string_view>

namespace reflet {

  namespace detail {
    inline constexpr std::size_t kGifRgbaChannels = 4u;
    inline constexpr int kDefaultGifDelayMs = 100;

#if defined(__cpp_lib_mdspan) && __cpp_lib_mdspan >= 202207L
    template <typename T>
    using GifView2D = std::mdspan<T, std::dextents<std::size_t, 2>>;

    template <typename T>
    [[nodiscard]] constexpr T& gifAt2D(GifView2D<T> view, std::size_t r, std::size_t c) noexcept {
      return view[r, c];
    }
#else
    template <typename T>
    struct GifView2D {
      T* data{nullptr};
      std::size_t rows{0};
      std::size_t cols{0};

      constexpr GifView2D(T* ptr, std::size_t r, std::size_t c) noexcept : data(ptr), rows(r), cols(c) {
      }
      [[nodiscard]] constexpr T& at(std::size_t r, std::size_t c) const noexcept {
        return data[r * cols + c];
      }
    };

    template <typename T>
    [[nodiscard]] constexpr T& gifAt2D(GifView2D<T> view, std::size_t r, std::size_t c) noexcept {
      return view.at(r, c);
    }
#endif
  }  // namespace detail

  /// @ingroup reflet_graphics_image
  /// @brief One decoded frame in a GIF animation.
  struct GifFrame {
    int delay_ms{detail::kDefaultGifDelayMs};  ///< Frame display delay in milliseconds
    int duration{detail::kDefaultGifDelayMs};  ///< Frame duration in milliseconds
    uint32_t width{0};                         ///< Frame width in pixels
    uint32_t height{0};                        ///< Frame height in pixels
    ImageRegion region{};                      ///< Associated texture/atlas region metadata
    std::span<const uint8_t> rgba{};           ///< Non-owning view into decoded RGBA8 pixels

    /// @brief 2D view (height x (width * 4)) for row/column RGBA byte indexing.
    [[nodiscard]] constexpr detail::GifView2D<const uint8_t> rgbaView() const noexcept {
      return detail::GifView2D<const uint8_t>(rgba.data(), static_cast<std::size_t>(height),
                                              static_cast<std::size_t>(width) * detail::kGifRgbaChannels);
    }
  };

  namespace detail {
    struct DecodedGifData {
      uint8_t* pixels{nullptr};
      int* delays{nullptr};
      int width{0};
      int height{0};
      int frame_count{0};
      int loop_count{0};
    };

    DecodedGifData decodeGif(std::span<const uint8_t> data, std::size_t max_decoded_bytes) noexcept;
    void freeDecodedGif(DecodedGifData& data) noexcept;
  }  // namespace detail

  /// @ingroup reflet_graphics_image
  /// @brief Runtime playback support for GIF animations with an owned GPU RGBA8 frame texture.
  /// Decoding happens at initialization/load time within a configurable memory budget cap,
  /// without heap thrashing during playback updates.
  template <std::size_t MaxFrames = 64>
  class GifAnimation {
   public:
    /// @brief Maximum number of decoded frames retained in this GifAnimation.
    static constexpr std::size_t kMaxCapacity = MaxFrames;
    /// @brief Default decoded RGBA8 buffer budget cap (16 MiB) preventing unbounded upfront allocations.
    static constexpr std::size_t kDefaultMaxDecodedBytes = 16u * 1024u * 1024u;
    /// @brief Sentinel atlas ID marking frames backed by this object's owned GPU texture rather than SpriteAtlas slot
    /// 0.
    static constexpr uint32_t kStandaloneTextureAtlasId = std::numeric_limits<uint32_t>::max();
    /// @brief Sentinel value indicating no frame has been uploaded to the owned GPU texture yet.
    static constexpr std::size_t kInvalidFrameIndex = std::numeric_limits<std::size_t>::max();

    /// @brief Constructs an empty GIF animation.
    constexpr GifAnimation() noexcept = default;

    /// @brief Constructs and decodes a GIF animation from raw memory bytes.
    explicit GifAnimation(std::span<const uint8_t> data,
                          std::size_t max_decoded_bytes = kDefaultMaxDecodedBytes) noexcept
        : max_decoded_bytes_(max_decoded_bytes) {
      loadFromMemory(data, max_decoded_bytes_);
    }

    /// @brief Constructs and decodes a GIF animation from an embedded file asset.
    explicit GifAnimation(const EmbeddedFile& file, std::size_t max_decoded_bytes = kDefaultMaxDecodedBytes) noexcept
        : max_decoded_bytes_(max_decoded_bytes) {
      loadFromEmbedded(file, max_decoded_bytes_);
    }

    /// @brief Constructs and decodes a GIF animation from a registered ImageEntry.
    explicit GifAnimation(const images::ImageEntry* entry) noexcept {
      loadFromRegistry(entry);
    }

    /// @brief Constructs and decodes a GIF animation from an image registry lookup result.
    explicit GifAnimation(const images::ImageLookupResult& res) noexcept {
      loadFromRegistry(res);
    }

    /// @brief Destroys the GIF animation, releasing decoded pixel storage and any owned GPU texture.
    ~GifAnimation() noexcept {
      destroyGpuTexture();
    }

    /// @brief Copy-constructs the GIF animation and duplicates its decoded pixel buffer (GPU texture stays lazy).
    GifAnimation(const GifAnimation& other) noexcept {
      copyFrom(other);
    }

    /// @brief Copy-assigns the GIF animation and duplicates its decoded pixel buffer (GPU texture stays lazy).
    GifAnimation& operator=(const GifAnimation& other) noexcept {
      if (this != &other) {
        copyFrom(other);
      }
      return *this;
    }

    /// @brief Move-constructs a GIF animation, transferring decoded storage and owned GPU texture handle.
    GifAnimation(GifAnimation&& other) noexcept
        : frames_(std::move(other.frames_)),
          anim_(std::move(other.anim_)),
          pixel_buffer_(std::move(other.pixel_buffer_)),
          pixel_buffer_size_(other.pixel_buffer_size_),
          max_decoded_bytes_(other.max_decoded_bytes_),
          width_(other.width_),
          height_(other.height_),
          loop_count_(other.loop_count_),
          gpu_texture_(other.gpu_texture_),
          texture_generation_(other.texture_generation_),
          uploaded_frame_index_(other.uploaded_frame_index_) {
      other.device_guard_.detach();
      other.pixel_buffer_size_ = 0;
      other.width_ = 0;
      other.height_ = 0;
      other.loop_count_ = 0;
      other.gpu_texture_ = BGFX_INVALID_HANDLE;
      other.texture_generation_ = 0u;
      other.uploaded_frame_index_ = kInvalidFrameIndex;
      if (bgfx::isValid(gpu_texture_)) {
        device_guard_.attach<&GifAnimation::destroyGpuTexture>(this);
      }
    }

    /// @brief Move-assigns a GIF animation, transferring decoded storage and owned GPU texture handle.
    GifAnimation& operator=(GifAnimation&& other) noexcept {
      if (this != &other) {
        destroyGpuTexture();
        other.device_guard_.detach();
        frames_ = std::move(other.frames_);
        anim_ = std::move(other.anim_);
        pixel_buffer_ = std::move(other.pixel_buffer_);
        pixel_buffer_size_ = other.pixel_buffer_size_;
        max_decoded_bytes_ = other.max_decoded_bytes_;
        width_ = other.width_;
        height_ = other.height_;
        loop_count_ = other.loop_count_;
        gpu_texture_ = other.gpu_texture_;
        texture_generation_ = other.texture_generation_;
        uploaded_frame_index_ = other.uploaded_frame_index_;

        other.pixel_buffer_size_ = 0;
        other.width_ = 0;
        other.height_ = 0;
        other.loop_count_ = 0;
        other.gpu_texture_ = BGFX_INVALID_HANDLE;
        other.texture_generation_ = 0u;
        other.uploaded_frame_index_ = kInvalidFrameIndex;
        if (bgfx::isValid(gpu_texture_)) {
          device_guard_.attach<&GifAnimation::destroyGpuTexture>(this);
        }
      }
      return *this;
    }

    /// @brief Sets the maximum decoded RGBA8 memory budget (bytes) enforced by subsequent loads.
    void setMaxDecodedBytes(std::size_t max_bytes) noexcept {
      max_decoded_bytes_ = max_bytes;
    }

    /// @brief Returns the configured decoded RGBA8 memory budget in bytes.
    [[nodiscard]] constexpr std::size_t maxDecodedBytes() const noexcept {
      return max_decoded_bytes_;
    }

    /// @brief Decode GIF from raw memory bytes within the configured memory budget.
    bool loadFromMemory(std::span<const uint8_t> data) noexcept {
      return loadFromMemory(data, max_decoded_bytes_);
    }

    /// @brief Decode GIF from raw memory bytes within `max_decoded_bytes` (0 uses `maxDecodedBytes()`).
    bool loadFromMemory(std::span<const uint8_t> data, std::size_t max_decoded_bytes) noexcept {
      clear();
      if (data.empty()) [[unlikely]] {
        return false;
      }

      const std::size_t effective_budget = (max_decoded_bytes > 0u) ? max_decoded_bytes : max_decoded_bytes_;
      if (effective_budget == 0u) [[unlikely]] {
        return false;
      }

      auto decoded = detail::decodeGif(data, effective_budget);
      if (!decoded.pixels || decoded.frame_count <= 0 || decoded.width <= 0 || decoded.height <= 0) [[unlikely]] {
        detail::freeDecodedGif(decoded);
        return false;
      }

      const uint32_t w = static_cast<uint32_t>(decoded.width);
      const uint32_t h = static_cast<uint32_t>(decoded.height);
      const std::size_t count = std::min(static_cast<std::size_t>(decoded.frame_count), MaxFrames);

      std::size_t pixel_count = 0u;
      std::size_t frame_bytes = 0u;
      std::size_t total_bytes = 0u;
      if (REFLET_CKD_MUL(&pixel_count, static_cast<std::size_t>(w), static_cast<std::size_t>(h)) ||
          REFLET_CKD_MUL(&frame_bytes, pixel_count, detail::kGifRgbaChannels) ||
          REFLET_CKD_MUL(&total_bytes, frame_bytes, count) || total_bytes > effective_budget) [[unlikely]] {
        detail::freeDecodedGif(decoded);
        return false;
      }

      width_ = w;
      height_ = h;
      loop_count_ = decoded.loop_count;
      pixel_buffer_size_ = total_bytes;
      pixel_buffer_.reset(new (std::nothrow) uint8_t[pixel_buffer_size_]);
      if (!pixel_buffer_) [[unlikely]] {
        clear();
        detail::freeDecodedGif(decoded);
        return false;
      }
      uint8_t* __restrict dst_pixels = pixel_buffer_.get();
      const uint8_t* __restrict src_pixels = decoded.pixels;
      std::memcpy(dst_pixels, src_pixels, pixel_buffer_size_);

      const detail::GifView2D<const uint8_t> frame_table(dst_pixels, count, frame_bytes);
      for (std::size_t i = 0; i < count; ++i) {
        const int d = (decoded.delays && decoded.delays[i] > 0) ? decoded.delays[i] : detail::kDefaultGifDelayMs;
        frames_[i].delay_ms = d;
        frames_[i].duration = d;
        frames_[i].width = width_;
        frames_[i].height = height_;
        frames_[i].rgba = std::span<const uint8_t>(&detail::gifAt2D(frame_table, i, 0), frame_bytes);

        // Full texture UVs for this GifAnimation's owned GPU texture (not SpriteAtlas slot 0).
        ImageRegion reg{};
        reg.width = static_cast<float>(width_);
        reg.height = static_cast<float>(height_);
        reg.atlas_x = 0.0f;
        reg.atlas_y = 0.0f;
        reg.atlas_id = kStandaloneTextureAtlasId;
        reg.u0 = 0.0f;
        reg.v0 = 0.0f;
        reg.u1 = 1.0f;
        reg.v1 = 1.0f;
        frames_[i].region = reg;

        anim_.addFrame(AnimatedFrame(reg, d));
      }

      if (loop_count_ == 0) {
        anim_.loop(true);
      } else if (loop_count_ == 1) {
        anim_.loop(false);
      } else {
        anim_.loop(true);
      }

      detail::freeDecodedGif(decoded);

      // Eagerly upload frame 0 when a Renderer device is already active.
      if (Renderer::isDeviceActive()) {
        static_cast<void>(uploadCurrentFrame());
      }
      return true;
    }

    /// @brief Load and decode a GIF from a file (UTF-8 path, all platforms).
    bool loadFromFile(std::string_view utf8_path, std::size_t max_decoded_bytes = 0u) noexcept {
      const FileBlob blob = readFile(utf8_path);
      return blob.valid() && loadFromMemory(blob.bytes(), max_decoded_bytes);
    }

    /// @brief Load GIF from baked EmbeddedFile asset (transparently decompresses LZ4 when enabled).
    bool loadFromEmbedded(const EmbeddedFile& file, std::size_t max_decoded_bytes = 0u) noexcept {
      if (!file.valid()) {
        return false;
      }
      bool ok = false;
      if (!file.isCompressed()) {
        ok = loadFromMemory(file.bytes(), max_decoded_bytes);
      } else {
        std::vector<uint8_t> decoded(file.decodedSize());
        ok = file.decodeInto(decoded) && loadFromMemory(decoded, max_decoded_bytes);
      }
      if (ok) {
        for (std::size_t i = 0; i < anim_.frameCount(); ++i) {
          frames_[i].region.file = &file;
        }
      }
      return ok;
    }

    /// @brief Load GIF from compile-time ImageEntry asset.
    /// Keeps `atlas_id = kStandaloneTextureAtlasId` and full `[0,1]` UVs because `GifAnimation` owns its texture.
    bool loadFromRegistry(const images::ImageEntry* entry) noexcept {
      if (!entry || !entry->file || !entry->file->valid()) {
        return false;
      }
      const bool ok = loadFromEmbedded(*entry->file);
      if (ok) {
        for (std::size_t i = 0; i < anim_.frameCount(); ++i) {
          frames_[i].region.atlas_x = 0.0f;
          frames_[i].region.atlas_y = 0.0f;
          frames_[i].region.atlas_id = kStandaloneTextureAtlasId;
          frames_[i].region.u0 = 0.0f;
          frames_[i].region.v0 = 0.0f;
          frames_[i].region.u1 = 1.0f;
          frames_[i].region.v1 = 1.0f;
        }
      }
      return ok;
    }

    /// @brief Load GIF from a registry lookup result.
    bool loadFromRegistry(const images::ImageLookupResult& res) noexcept {
      return loadFromRegistry(res.entry);
    }

    /// @brief Load GIF from an ImageRegion backed by an embedded file.
    /// Keeps `atlas_id = kStandaloneTextureAtlasId` and full `[0,1]` UVs because `GifAnimation` owns its texture.
    bool loadFromRegistry(const ImageRegion& region) noexcept {
      if (!region.file || !region.file->valid()) {
        return false;
      }
      const bool ok = loadFromEmbedded(*region.file);
      if (ok) {
        for (std::size_t i = 0; i < anim_.frameCount(); ++i) {
          frames_[i].region.atlas_x = 0.0f;
          frames_[i].region.atlas_y = 0.0f;
          frames_[i].region.atlas_id = kStandaloneTextureAtlasId;
          frames_[i].region.u0 = 0.0f;
          frames_[i].region.v0 = 0.0f;
          frames_[i].region.u1 = 1.0f;
          frames_[i].region.v1 = 1.0f;
        }
      }
      return ok;
    }

    /// @brief Releases decoded pixel storage, destroys any owned GPU texture, and resets playback state.
    GifAnimation& clear() noexcept {
      destroyGpuTexture();
      anim_.clear();
      for (std::size_t i = 0; i < MaxFrames; ++i) {
        frames_[i] = GifFrame{};
      }
      pixel_buffer_.reset();
      pixel_buffer_size_ = 0;
      width_ = 0;
      height_ = 0;
      loop_count_ = 0;
      return *this;
    }

    // --- Owned GPU texture management ---

    /// @brief Uploads the active decoded frame into the owned GPU `bgfx::TextureHandle` (creating it on first use).
    /// No-op returning true when the active frame is already uploaded for the current device generation.
    /// Call on the bgfx API thread before drawing `texture()`.
    bool uploadCurrentFrame() noexcept {
      if (anim_.frameCount() == 0u || width_ == 0u || height_ == 0u) {
        return false;
      }
      if (!DeviceResource::canAllocate()) {
        return false;
      }
      if (bgfx::isValid(gpu_texture_) && !DeviceResource::isCurrent(texture_generation_)) {
        gpu_texture_ = BGFX_INVALID_HANDLE;
        texture_generation_ = 0u;
        uploaded_frame_index_ = kInvalidFrameIndex;
      }

      const std::size_t active_idx = anim_.currentFrameIndex();
      if (bgfx::isValid(gpu_texture_) && uploaded_frame_index_ == active_idx) {
        return true;
      }

      const bgfx::Caps* caps = bgfx::getCaps();
      if (caps == nullptr || caps->limits.maxTextureSize == 0u || width_ > caps->limits.maxTextureSize ||
          height_ > caps->limits.maxTextureSize) {
        return false;
      }

      const auto& active = frames_[active_idx];
      if (active.rgba.empty() || active.rgba.size() > static_cast<std::size_t>(std::numeric_limits<uint32_t>::max())) {
        return false;
      }

      const bgfx::Memory* mem = bgfx::copy(active.rgba.data(), static_cast<uint32_t>(active.rgba.size()));
      if (mem == nullptr) {
        return false;
      }

      if (!bgfx::isValid(gpu_texture_)) {
        // Pass nullptr so bgfx allocates a mutable texture that subsequent updateTexture2D() calls can refresh.
        const bgfx::TextureHandle tex =
            bgfx::createTexture2D(static_cast<uint16_t>(width_), static_cast<uint16_t>(height_), false, 1,
                                  bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, nullptr);
        if (!bgfx::isValid(tex)) {
          return false;
        }
        gpu_texture_ = tex;
        texture_generation_ = DeviceResource::currentGeneration();
        device_guard_.attach<&GifAnimation::destroyGpuTexture>(this);
      }
      bgfx::updateTexture2D(gpu_texture_, 0, 0, 0, 0, static_cast<uint16_t>(width_), static_cast<uint16_t>(height_),
                            mem);
      uploaded_frame_index_ = active_idx;
      ++texture_version_;
      return true;
    }

    /// @brief Convenience alias for `uploadCurrentFrame()`.
    bool syncGpuTexture() noexcept {
      return uploadCurrentFrame();
    }

    /// @brief Destroys the owned GPU texture handle if still valid on the current device generation.
    void destroyGpuTexture() noexcept {
      device_guard_.detach();
      if (bgfx::isValid(gpu_texture_)) {
        if (DeviceResource::isCurrent(texture_generation_)) {
          bgfx::destroy(gpu_texture_);
        }
        gpu_texture_ = BGFX_INVALID_HANDLE;
        ++texture_version_;
      }
      texture_generation_ = 0u;
      uploaded_frame_index_ = kInvalidFrameIndex;
    }

    /// @brief Returns the monotonic texture content version bumped on every frame upload or texture destroy.
    [[nodiscard]] uint64_t textureVersion() const noexcept {
      return texture_version_;
    }

    /// @brief Returns the owned GPU texture handle (or `BGFX_INVALID_HANDLE` if not uploaded / stale).
    [[nodiscard]] bgfx::TextureHandle texture() const noexcept {
      if (bgfx::isValid(gpu_texture_) && DeviceResource::isCurrent(texture_generation_)) {
        return gpu_texture_;
      }
      return BGFX_INVALID_HANDLE;
    }

    /// @brief Returns true if a valid owned GPU texture exists for the active device generation.
    [[nodiscard]] bool hasGpuTexture() const noexcept {
      return bgfx::isValid(texture());
    }

    /// @brief Returns the frame index currently uploaded to the owned GPU texture (or `kInvalidFrameIndex`).
    [[nodiscard]] std::size_t uploadedFrameIndex() const noexcept {
      return hasGpuTexture() ? uploaded_frame_index_ : kInvalidFrameIndex;
    }

    // --- Zero-allocation playback controls ---
    /// @brief Starts or resumes GIF playback.
    GifAnimation& play() noexcept {
      anim_.play();
      return *this;
    }
    /// @brief Pauses GIF playback at the current frame.
    GifAnimation& pause() noexcept {
      anim_.pause();
      return *this;
    }
    /// @brief Stops GIF playback and rewinds to frame 0.
    GifAnimation& stop() noexcept {
      anim_.stop();
      return *this;
    }
    /// @brief Seeks to `frame_index` (clamped to `[0, frameCount() - 1]`) without heap allocation.
    /// Preserves the current playing/paused state; call `syncGpuTexture()` before sampling `texture()`.
    GifAnimation& seek(std::size_t frame_index) noexcept {
      const std::size_t n = anim_.frameCount();
      if (n == 0u) {
        return *this;
      }
      const std::size_t target = std::min(frame_index, n - 1u);
      const bool was_playing = anim_.isPlaying();
      const bool was_looping = anim_.isLooping();
      anim_.stop();
      anim_.loop(false);
      anim_.play();
      for (std::size_t i = 0u; i < target; ++i) {
        const int d = frames_[i].delay_ms > 0 ? frames_[i].delay_ms : detail::kDefaultGifDelayMs;
        anim_.update(d);
      }
      anim_.loop(was_looping);
      if (!was_playing) {
        anim_.pause();
      }
      return *this;
    }
    /// @brief Enables or disables playback looping.
    GifAnimation& loop(bool enable = true) noexcept {
      anim_.loop(enable);
      return *this;
    }

    /// @brief Returns true if playback is currently active.
    [[nodiscard]] constexpr bool isPlaying() const noexcept {
      return anim_.isPlaying();
    }
    /// @brief Returns true if playback loops.
    [[nodiscard]] constexpr bool isLooping() const noexcept {
      return anim_.isLooping();
    }

    /// @brief Advances playback by `delta_ms` milliseconds without heap allocations.
    /// Call `syncGpuTexture()` on the bgfx API thread before sampling `texture()` after frame changes.
    GifAnimation& update(int delta_ms) noexcept {
      anim_.update(delta_ms);
      return *this;
    }

    /// @brief Returns the currently active decoded GIF frame.
    [[nodiscard]] const GifFrame& currentFrame() const noexcept {
      static const GifFrame kEmptyFrame{};
      return anim_.frameCount() > 0 ? frames_[anim_.currentFrameIndex()] : kEmptyFrame;
    }

    /// @brief Returns the decoded GIF frame at `index` (or an empty frame if out of bounds).
    [[nodiscard]] const GifFrame& frame(std::size_t index) const noexcept {
      static const GifFrame kEmptyFrame{};
      return index < anim_.frameCount() ? frames_[index] : kEmptyFrame;
    }

    /// @brief Returns the ImageRegion of the current frame.
    [[nodiscard]] const ImageRegion& currentFrameRegion() const noexcept {
      return currentFrame().region;
    }

    /// @brief Returns the zero-based index of the current frame.
    [[nodiscard]] constexpr std::size_t currentFrameIndex() const noexcept {
      return anim_.currentFrameIndex();
    }

    /// @brief Returns the number of decoded frames.
    [[nodiscard]] constexpr std::size_t frameCount() const noexcept {
      return anim_.frameCount();
    }

    /// @brief Alias for frameCount().
    [[nodiscard]] constexpr std::size_t size() const noexcept {
      return anim_.size();
    }

    /// @brief Returns true if no frames are loaded.
    [[nodiscard]] constexpr bool empty() const noexcept {
      return anim_.empty();
    }

    /// @brief Returns total animation cycle duration in milliseconds.
    [[nodiscard]] constexpr int totalDurationMs() const noexcept {
      return anim_.totalDurationMs();
    }

    /// @brief Returns normalized overall playback progress in [0, 1].
    [[nodiscard]] float progress() const noexcept {
      return anim_.progress();
    }

    /// @brief Returns normalized progress [0, 1] within the current frame.
    [[nodiscard]] float frameProgress() const noexcept {
      return anim_.frameProgress();
    }

    /// @brief Returns frame width in pixels.
    [[nodiscard]] constexpr uint32_t width() const noexcept {
      return width_;
    }
    /// @brief Returns frame height in pixels.
    [[nodiscard]] constexpr uint32_t height() const noexcept {
      return height_;
    }
    /// @brief Returns the GIF loop count metadata (0 = infinite).
    [[nodiscard]] constexpr int loopCount() const noexcept {
      return loop_count_;
    }
    /// @brief Returns the total decoded RGBA8 CPU pixel buffer size in bytes.
    [[nodiscard]] constexpr std::size_t decodedByteSize() const noexcept {
      return pixel_buffer_size_;
    }

    /// @brief Returns read-only access to the underlying AnimatedImage controller.
    [[nodiscard]] const AnimatedImage<MaxFrames>& animatedImage() const noexcept {
      return anim_;
    }
    /// @brief Returns mutable access to the underlying AnimatedImage controller.
    [[nodiscard]] AnimatedImage<MaxFrames>& animatedImage() noexcept {
      return anim_;
    }
    /// @brief Implicit conversion to the underlying AnimatedImage controller.
    [[nodiscard]] constexpr operator const AnimatedImage<MaxFrames>&() const noexcept {
      return anim_;
    }

   private:
    void copyFrom(const GifAnimation& other) noexcept {
      clear();
      max_decoded_bytes_ = other.max_decoded_bytes_;
      width_ = other.width_;
      height_ = other.height_;
      loop_count_ = other.loop_count_;
      pixel_buffer_size_ = other.pixel_buffer_size_;
      if (pixel_buffer_size_ > 0 && other.pixel_buffer_) [[likely]] {
        pixel_buffer_.reset(new (std::nothrow) uint8_t[pixel_buffer_size_]);
        if (!pixel_buffer_) [[unlikely]] {
          pixel_buffer_size_ = 0;
          width_ = 0;
          height_ = 0;
          loop_count_ = 0;
          return;
        }
        uint8_t* __restrict dst_pixels = pixel_buffer_.get();
        const uint8_t* __restrict src_pixels = other.pixel_buffer_.get();
        std::memcpy(dst_pixels, src_pixels, pixel_buffer_size_);
      }
      anim_ = other.anim_;
      frames_ = other.frames_;
      const std::size_t frame_bytes = static_cast<std::size_t>(width_) * height_ * detail::kGifRgbaChannels;
      const detail::GifView2D<const uint8_t> frame_table(pixel_buffer_.get(), anim_.frameCount(), frame_bytes);
      for (std::size_t i = 0; i < anim_.frameCount(); ++i) {
        if (pixel_buffer_) {
          frames_[i].rgba = std::span<const uint8_t>(&detail::gifAt2D(frame_table, i, 0), frame_bytes);
        }
      }
    }

    std::array<GifFrame, MaxFrames> frames_{};
    AnimatedImage<MaxFrames> anim_{};
    std::unique_ptr<uint8_t[]> pixel_buffer_{};
    std::size_t pixel_buffer_size_{0};
    std::size_t max_decoded_bytes_{kDefaultMaxDecodedBytes};
    uint32_t width_{0};
    uint32_t height_{0};
    int loop_count_{0};
    bgfx::TextureHandle gpu_texture_ = BGFX_INVALID_HANDLE;
    uint64_t texture_generation_{0u};
    uint64_t texture_version_{0u};
    std::size_t uploaded_frame_index_{kInvalidFrameIndex};
    DeviceResourceGuard device_guard_{};
  };

  /// @ingroup reflet_graphics_image
  /// @brief Default 64-frame GifAnimation specialization.
  using GifAnimation64 = GifAnimation<64>;

}  // namespace reflet
