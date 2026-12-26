#include <reflet_graphics/image/internal/stb_image_alloc.h>
#include <reflet_kits/media/gif.h>

#include <cstring>
#include <limits>

namespace reflet {

  namespace detail {

    namespace {

      // Skips a GIF sub-block chain terminated by a zero-length block.
      bool skipGifSubBlocks(const uint8_t* bytes, std::size_t sz, std::size_t& pos) noexcept {
        while (pos < sz) {
          const uint8_t block_len = bytes[pos++];
          if (block_len == 0u) {
            return true;
          }
          if (sz - pos < block_len) {
            return false;
          }
          pos += block_len;
        }
        return false;
      }

      struct GifHeaderScan {
        uint32_t logical_width{0};
        uint32_t logical_height{0};
        std::size_t frame_count{0};
        int loop_count{0};
      };

      bool scanGifHeader(std::span<const uint8_t> data, GifHeaderScan& out) noexcept {
        const uint8_t* bytes = data.data();
        const std::size_t sz = data.size();
        if (sz < 14u) {
          return false;
        }
        if (std::memcmp(bytes, "GIF87a", 6) != 0 && std::memcmp(bytes, "GIF89a", 6) != 0) {
          return false;
        }

        out.logical_width = static_cast<uint32_t>(bytes[6]) | (static_cast<uint32_t>(bytes[7]) << 8u);
        out.logical_height = static_cast<uint32_t>(bytes[8]) | (static_cast<uint32_t>(bytes[9]) << 8u);
        if (out.logical_width == 0u || out.logical_height == 0u) {
          return false;
        }

        const uint8_t packed = bytes[10];
        std::size_t pos = 13u;
        if ((packed & 0x80u) != 0u) {
          const std::size_t gct_entries = std::size_t{1u} << ((packed & 0x07u) + 1u);
          const std::size_t gct_bytes = gct_entries * 3u;
          if (sz - pos < gct_bytes) {
            return false;
          }
          pos += gct_bytes;
        }

        bool saw_loop = false;
        while (pos < sz) {
          const uint8_t introducer = bytes[pos++];
          if (introducer == 0x3Bu) {  // Trailer
            break;
          }
          if (introducer == 0x2Cu) {  // Image descriptor
            if (sz - pos < 9u) {
              return false;
            }
            const uint8_t img_packed = bytes[pos + 8u];
            pos += 9u;
            if ((img_packed & 0x80u) != 0u) {
              const std::size_t lct_entries = std::size_t{1u} << ((img_packed & 0x07u) + 1u);
              const std::size_t lct_bytes = lct_entries * 3u;
              if (sz - pos < lct_bytes) {
                return false;
              }
              pos += lct_bytes;
            }
            if (pos >= sz) {
              return false;
            }
            ++pos;  // LZW minimum code size
            if (!skipGifSubBlocks(bytes, sz, pos)) {
              return false;
            }
            ++out.frame_count;
          } else if (introducer == 0x21u) {  // Extension block
            if (pos >= sz) {
              return false;
            }
            const uint8_t label = bytes[pos++];
            if (label == 0xFFu && !saw_loop && pos < sz && bytes[pos] == 0x0Bu && (sz - pos) >= 12u) {
              const uint8_t* app_id = bytes + pos + 1u;
              const bool is_netscape = (std::memcmp(app_id, "NETSCAPE2.0", 11) == 0);
              const bool is_animexts = (std::memcmp(app_id, "ANIMEXTS1.0", 11) == 0);
              pos += 12u;
              if ((is_netscape || is_animexts) && (sz - pos) >= 4u && bytes[pos] == 0x03u && bytes[pos + 1u] == 0x01u) {
                out.loop_count = static_cast<int>(bytes[pos + 2u]) | (static_cast<int>(bytes[pos + 3u]) << 8);
                saw_loop = true;
              }
              if (!skipGifSubBlocks(bytes, sz, pos)) {
                return false;
              }
            } else {
              if (!skipGifSubBlocks(bytes, sz, pos)) {
                return false;
              }
            }
          } else {
            break;
          }
        }
        return out.frame_count > 0u;
      }

    }  // namespace

    DecodedGifData decodeGif(std::span<const uint8_t> data, std::size_t max_decoded_bytes) noexcept {
      DecodedGifData result{};
      if (data.size() < 14u || data.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return result;
      }

      GifHeaderScan scan{};
      if (!scanGifHeader(data, scan)) {
        return result;
      }

      // Enforce decoded RGBA8 budget BEFORE stbi_load_gif_from_memory allocates upfront frame storage.
      if (max_decoded_bytes > 0u) {
        std::size_t pixels_per_frame = 0u;
        std::size_t bytes_per_frame = 0u;
        std::size_t estimated_total = 0u;
        if (REFLET_CKD_MUL(&pixels_per_frame, static_cast<std::size_t>(scan.logical_width),
                           static_cast<std::size_t>(scan.logical_height)) ||
            REFLET_CKD_MUL(&bytes_per_frame, pixels_per_frame, kGifRgbaChannels) ||
            REFLET_CKD_MUL(&estimated_total, bytes_per_frame, scan.frame_count) ||
            estimated_total > max_decoded_bytes) {
          return result;
        }
      }

      int* delays = nullptr;
      int x = 0;
      int y = 0;
      int z = 0;
      int comp = 0;
      unsigned char* pixels =
          stbiLoadGifFromMemory(data.data(), static_cast<int>(data.size()), &delays, &x, &y, &z, &comp, 4);

      if (!pixels || z <= 0 || x <= 0 || y <= 0) {
        if (pixels) {
          stbiImageFree(pixels);
        }
        if (delays) {
          stbiImageFree(delays);
        }
        return result;
      }

      result.pixels = pixels;
      result.delays = delays;
      result.width = x;
      result.height = y;
      result.frame_count = z;
      result.loop_count = scan.loop_count;
      return result;
    }

    void freeDecodedGif(DecodedGifData& data) noexcept {
      if (data.pixels) {
        stbiImageFree(data.pixels);
        data.pixels = nullptr;
      }
      if (data.delays) {
        stbiImageFree(data.delays);
        data.delays = nullptr;
      }
      data.width = 0;
      data.height = 0;
      data.frame_count = 0;
      data.loop_count = 0;
    }

  }  // namespace detail

  // Explicit template instantiations for common fixed capacities
  template class GifAnimation<8>;
  template class GifAnimation<16>;
  template class GifAnimation<32>;
  template class GifAnimation<64>;
  template class GifAnimation<128>;

}  // namespace reflet
