#pragma once

/// @file qoi.h
/// @brief Zero-allocation Quite OK Image (QOI) lossless encoder and decoder.
/// @ingroup reflet_graphics_image

#include <reflet_base/base/error.h>

#include <reflet_base/base/expected_compat.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace reflet::qoi {

  /// @ingroup reflet_graphics_image
  /// @brief QOI header size in bytes (magic[4] + width[4] + height[4] + channels[1] + colorspace[1]).
  inline constexpr std::size_t kHeaderSize = 14u;
  /// @ingroup reflet_graphics_image
  /// @brief QOI end-of-stream marker size in bytes.
  inline constexpr std::size_t kEndMarkerSize = 8u;
  /// @ingroup reflet_graphics_image
  /// @brief QOI 4-byte magic signature ("qoif").
  inline constexpr std::array<uint8_t, 4> kMagic = {'q', 'o', 'i', 'f'};
  /// @ingroup reflet_graphics_image
  /// @brief QOI 8-byte end-of-stream marker.
  inline constexpr std::array<uint8_t, kEndMarkerSize> kEndMarker = {0x00u, 0x00u, 0x00u, 0x00u,
                                                                     0x00u, 0x00u, 0x00u, 0x01u};

  /// @name QOI Channel & Colorspace Constants
  /// @ingroup reflet_graphics_image
  /// @{
  inline constexpr uint8_t kChannelsRgb = 3u;       ///< 3-channel RGB pixel layout
  inline constexpr uint8_t kChannelsRgba = 4u;      ///< 4-channel RGBA pixel layout
  inline constexpr uint8_t kColorspaceSrgb = 0u;    ///< sRGB color channels with linear alpha
  inline constexpr uint8_t kColorspaceLinear = 1u;  ///< All channels linear
  /// @}

  /// @name QOI Chunk Op Tags & Masks
  /// @ingroup reflet_graphics_image
  /// @{
  inline constexpr uint8_t kOpRgb = 0xFEu;    ///< Full 24-bit RGB literal chunk tag
  inline constexpr uint8_t kOpRgba = 0xFFu;   ///< Full 32-bit RGBA literal chunk tag
  inline constexpr uint8_t kMask2 = 0xC0u;    ///< 2-bit chunk opcode mask
  inline constexpr uint8_t kOpIndex = 0x00u;  ///< 6-bit running index lookup chunk tag
  inline constexpr uint8_t kOpDiff = 0x40u;   ///< 2-bit per-channel delta chunk tag
  inline constexpr uint8_t kOpLuma = 0x80u;   ///< Luma delta chunk tag
  inline constexpr uint8_t kOpRun = 0xC0u;    ///< Run-length repeat chunk tag
  /// @}

  /// @name QOI Running-Array & Hash Constants
  /// @ingroup reflet_graphics_image
  /// @{
  inline constexpr std::size_t kIndexArraySize = 64u;  ///< Running pixel hash table slot count
  inline constexpr uint8_t kHashMask = 0x3Fu;          ///< 6-bit hash table index mask
  inline constexpr uint32_t kHashRWeight = 3u;         ///< Red multiplier in QOI pixel hash
  inline constexpr uint32_t kHashGWeight = 5u;         ///< Green multiplier in QOI pixel hash
  inline constexpr uint32_t kHashBWeight = 7u;         ///< Blue multiplier in QOI pixel hash
  inline constexpr uint32_t kHashAWeight = 11u;        ///< Alpha multiplier in QOI pixel hash
  /// @}

  /// @name QOI Run-Length & Delta Encoding Constants
  /// @ingroup reflet_graphics_image
  /// @{
  inline constexpr uint8_t kRunMask = 0x3Fu;     ///< 6-bit run length mask
  inline constexpr uint8_t kRunBias = 1u;        ///< Run length bias (+1)
  inline constexpr uint8_t kMaxRunLength = 62u;  ///< Maximum run length before 0xFE/0xFF tags
  inline constexpr int kDiffMin = -2;            ///< Minimum DIFF channel delta
  inline constexpr int kDiffMax = 1;             ///< Maximum DIFF channel delta
  inline constexpr int kDiffBias = 2;            ///< DIFF channel encoding bias
  inline constexpr uint8_t kDiffMask = 0x03u;    ///< 2-bit DIFF channel mask
  inline constexpr uint8_t kDiffRShift = 4u;     ///< DIFF red bit shift
  inline constexpr uint8_t kDiffGShift = 2u;     ///< DIFF green bit shift
  inline constexpr int kLumaGMin = -32;          ///< Minimum LUMA green delta
  inline constexpr int kLumaGMax = 31;           ///< Maximum LUMA green delta
  inline constexpr int kLumaGBias = 32;          ///< LUMA green delta bias
  inline constexpr uint8_t kLumaGMask = 0x3Fu;   ///< 6-bit LUMA green delta mask
  inline constexpr int kLumaRBMin = -8;          ///< Minimum LUMA (R-G)/(B-G) delta
  inline constexpr int kLumaRBMax = 7;           ///< Maximum LUMA (R-G)/(B-G) delta
  inline constexpr int kLumaRBBias = 8;          ///< LUMA (R-G)/(B-G) delta bias
  inline constexpr uint8_t kLumaRBMask = 0x0Fu;  ///< 4-bit LUMA (R-G)/(B-G) mask
  inline constexpr uint8_t kLumaRShift = 4u;     ///< LUMA (R-G) bit shift
  /// @}

  /// @name QOI Initial Pixel & Header Byte-Order Constants
  /// @ingroup reflet_graphics_image
  /// @{
  inline constexpr uint8_t kInitialRed = 0u;      ///< Initial decoder state R channel
  inline constexpr uint8_t kInitialGreen = 0u;    ///< Initial decoder state G channel
  inline constexpr uint8_t kInitialBlue = 0u;     ///< Initial decoder state B channel
  inline constexpr uint8_t kInitialAlpha = 255u;  ///< Initial decoder state A channel
  inline constexpr uint32_t kByteShift24 = 24u;   ///< Big-endian byte 0 bit shift
  inline constexpr uint32_t kByteShift16 = 16u;   ///< Big-endian byte 1 bit shift
  inline constexpr uint32_t kByteShift8 = 8u;     ///< Big-endian byte 2 bit shift
  inline constexpr uint32_t kByteMask = 0xFFu;    ///< Single-byte bitmask
  /// @}

  /// @ingroup reflet_graphics_image
  /// @brief Maximum pixel count guard against 32/64-bit multiplication overflow.
  inline constexpr uint64_t kMaxPixelCount = 1ull << 30u;

  /// @ingroup reflet_graphics_image
  /// @brief Decoded QOI image metadata.
  struct QoiHeader {
    uint32_t width{0};                    ///< Image width in pixels
    uint32_t height{0};                   ///< Image height in pixels
    uint8_t channels{kChannelsRgba};      ///< Channel count (3 = RGB, 4 = RGBA)
    uint8_t colorspace{kColorspaceSrgb};  ///< Colorspace (0 = sRGB, 1 = linear)
  };

  namespace detail {

    struct RgbaPixel {
      uint8_t r{kInitialRed};
      uint8_t g{kInitialGreen};
      uint8_t b{kInitialBlue};
      uint8_t a{kInitialAlpha};

      [[nodiscard]] constexpr bool operator==(const RgbaPixel&) const noexcept = default;
    };

    [[nodiscard]] constexpr uint8_t hashPixel(RgbaPixel px) noexcept {
      return static_cast<uint8_t>(
          (static_cast<uint32_t>(px.r) * kHashRWeight + static_cast<uint32_t>(px.g) * kHashGWeight +
           static_cast<uint32_t>(px.b) * kHashBWeight + static_cast<uint32_t>(px.a) * kHashAWeight) &
          kHashMask);
    }

    [[nodiscard]] constexpr bool isValidChannels(uint8_t channels) noexcept {
      return channels == kChannelsRgb || channels == kChannelsRgba;
    }

    [[nodiscard]] constexpr bool isValidColorspace(uint8_t colorspace) noexcept {
      return colorspace == kColorspaceSrgb || colorspace == kColorspaceLinear;
    }

    [[nodiscard]] constexpr uint32_t readU32Be(std::span<const uint8_t> bytes, std::size_t offset) noexcept {
      return (static_cast<uint32_t>(bytes[offset + 0u]) << kByteShift24) |
             (static_cast<uint32_t>(bytes[offset + 1u]) << kByteShift16) |
             (static_cast<uint32_t>(bytes[offset + 2u]) << kByteShift8) | static_cast<uint32_t>(bytes[offset + 3u]);
    }

    constexpr void writeU32Be(std::span<uint8_t> bytes, std::size_t offset, uint32_t value) noexcept {
      bytes[offset + 0u] = static_cast<uint8_t>((value >> kByteShift24) & kByteMask);
      bytes[offset + 1u] = static_cast<uint8_t>((value >> kByteShift16) & kByteMask);
      bytes[offset + 2u] = static_cast<uint8_t>((value >> kByteShift8) & kByteMask);
      bytes[offset + 3u] = static_cast<uint8_t>(value & kByteMask);
    }

    [[nodiscard]] constexpr RgbaPixel readPixel(std::span<const uint8_t> pixels,
                                                std::size_t offset,
                                                uint8_t channels) noexcept {
      RgbaPixel px{};
      px.r = pixels[offset + 0u];
      px.g = pixels[offset + 1u];
      px.b = pixels[offset + 2u];
      px.a = (channels == kChannelsRgba) ? pixels[offset + 3u] : kInitialAlpha;
      return px;
    }

    constexpr void writePixel(std::span<uint8_t> pixels, std::size_t offset, RgbaPixel px, uint8_t channels) noexcept {
      pixels[offset + 0u] = px.r;
      pixels[offset + 1u] = px.g;
      pixels[offset + 2u] = px.b;
      if (channels == kChannelsRgba) {
        pixels[offset + 3u] = px.a;
      }
    }

    [[nodiscard]] constexpr bool inRange(int value, int min_val, int max_val) noexcept {
      return value >= min_val && value <= max_val;
    }

    [[nodiscard]] constexpr reflet::Expected<std::size_t, RefletError> computePixelCount(uint32_t width,
                                                                                         uint32_t height) noexcept {
      if (width == 0u || height == 0u) [[unlikely]] {
        return reflet::Unexpected(RefletError::InvalidArgument);
      }
      const uint64_t total = static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
      if (total > kMaxPixelCount || total > std::numeric_limits<std::size_t>::max()) [[unlikely]] {
        return reflet::Unexpected(RefletError::OutOfBudget);
      }
      return static_cast<std::size_t>(total);
    }

  }  // namespace detail

  /// @ingroup reflet_graphics_image
  /// @brief Returns the required decoded buffer byte count for @p header.
  [[nodiscard]] constexpr reflet::Expected<std::size_t, RefletError> decodedByteSize(
      const QoiHeader& header,
      uint8_t desired_channels = 0u) noexcept {
    const uint8_t out_channels = (desired_channels == 0u) ? header.channels : desired_channels;
    if (!detail::isValidChannels(header.channels) || !detail::isValidChannels(out_channels)) [[unlikely]] {
      return reflet::Unexpected(RefletError::Unsupported);
    }
    auto pixel_count = detail::computePixelCount(header.width, header.height);
    if (!pixel_count) [[unlikely]] {
      return reflet::Unexpected(pixel_count.error());
    }
    const uint64_t bytes = static_cast<uint64_t>(*pixel_count) * static_cast<uint64_t>(out_channels);
    if (bytes > std::numeric_limits<std::size_t>::max()) [[unlikely]] {
      return reflet::Unexpected(RefletError::OutOfBudget);
    }
    return static_cast<std::size_t>(bytes);
  }

  /// @ingroup reflet_graphics_image
  /// @brief Returns the worst-case encoded QOI buffer size in bytes for the given dimensions.
  [[nodiscard]] constexpr reflet::Expected<std::size_t, RefletError> maxEncodedSize(uint32_t width,
                                                                                    uint32_t height,
                                                                                    uint8_t channels) noexcept {
    if (!detail::isValidChannels(channels)) [[unlikely]] {
      return reflet::Unexpected(RefletError::Unsupported);
    }
    auto pixel_count = detail::computePixelCount(width, height);
    if (!pixel_count) [[unlikely]] {
      return reflet::Unexpected(pixel_count.error());
    }
    const uint64_t worst_case = static_cast<uint64_t>(kHeaderSize) +
                                static_cast<uint64_t>(*pixel_count) * static_cast<uint64_t>(channels + 1u) +
                                static_cast<uint64_t>(kEndMarkerSize);
    if (worst_case > std::numeric_limits<std::size_t>::max()) [[unlikely]] {
      return reflet::Unexpected(RefletError::OutOfBudget);
    }
    return static_cast<std::size_t>(worst_case);
  }

  /// @ingroup reflet_graphics_image
  /// @brief Parses and validates the 14-byte QOI header without allocating memory.
  [[nodiscard]] inline reflet::Expected<QoiHeader, RefletError> decodeHeader(
      std::span<const uint8_t> encoded) noexcept {
    if (encoded.size() < kHeaderSize) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }
    for (std::size_t i = 0; i < kMagic.size(); ++i) {
      if (encoded[i] != kMagic[i]) [[unlikely]] {
        return reflet::Unexpected(RefletError::InvalidArgument);
      }
    }

    const QoiHeader header{
        .width = detail::readU32Be(encoded, 4u),
        .height = detail::readU32Be(encoded, 8u),
        .channels = encoded[12u],
        .colorspace = encoded[13u],
    };

    if (!detail::isValidChannels(header.channels) || !detail::isValidColorspace(header.colorspace)) [[unlikely]] {
      return reflet::Unexpected(RefletError::Unsupported);
    }
    if (header.width == 0u || header.height == 0u) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }
    const uint64_t total_pixels = static_cast<uint64_t>(header.width) * static_cast<uint64_t>(header.height);
    if (total_pixels > kMaxPixelCount || total_pixels > std::numeric_limits<std::size_t>::max()) [[unlikely]] {
      return reflet::Unexpected(RefletError::OutOfBudget);
    }
    return header;
  }

  /// @ingroup reflet_graphics_image
  /// @brief Losslessly encodes RGB/RGBA pixels into caller-provided QOI output buffer.
  /// @return Number of bytes written to @p out_encoded.
  [[nodiscard]] inline reflet::Expected<std::size_t, RefletError> encode(std::span<const uint8_t> pixels,
                                                                         uint32_t width,
                                                                         uint32_t height,
                                                                         uint8_t channels,
                                                                         uint8_t colorspace,
                                                                         std::span<uint8_t> out_encoded) noexcept {
    if (!detail::isValidChannels(channels) || !detail::isValidColorspace(colorspace)) [[unlikely]] {
      return reflet::Unexpected(RefletError::Unsupported);
    }
    auto pixel_count_exp = detail::computePixelCount(width, height);
    if (!pixel_count_exp) [[unlikely]] {
      return reflet::Unexpected(pixel_count_exp.error());
    }
    const std::size_t pixel_count = *pixel_count_exp;
    const std::size_t required_input = pixel_count * static_cast<std::size_t>(channels);
    if (pixels.size() < required_input) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }
    if (out_encoded.size() < kHeaderSize + kEndMarkerSize) [[unlikely]] {
      return reflet::Unexpected(RefletError::OutOfBudget);
    }

    for (std::size_t i = 0; i < kMagic.size(); ++i) {
      out_encoded[i] = kMagic[i];
    }
    detail::writeU32Be(out_encoded, 4u, width);
    detail::writeU32Be(out_encoded, 8u, height);
    out_encoded[12u] = channels;
    out_encoded[13u] = colorspace;

    std::size_t write_pos = kHeaderSize;
    const auto emitByte = [&](uint8_t byte) noexcept -> bool {
      if (write_pos >= out_encoded.size()) [[unlikely]] {
        return false;
      }
      out_encoded[write_pos++] = byte;
      return true;
    };

    std::array<detail::RgbaPixel, kIndexArraySize> index{};
    detail::RgbaPixel prev{};
    uint8_t run = 0u;

    for (std::size_t px_idx = 0; px_idx < pixel_count; ++px_idx) {
      const detail::RgbaPixel px = detail::readPixel(pixels, px_idx * channels, channels);

      if (px == prev) {
        ++run;
        if (run == kMaxRunLength || px_idx + 1u == pixel_count) {
          if (!emitByte(static_cast<uint8_t>(kOpRun | (run - kRunBias)))) [[unlikely]] {
            return reflet::Unexpected(RefletError::OutOfBudget);
          }
          run = 0u;
        }
        continue;
      }

      if (run > 0u) {
        if (!emitByte(static_cast<uint8_t>(kOpRun | (run - kRunBias)))) [[unlikely]] {
          return reflet::Unexpected(RefletError::OutOfBudget);
        }
        run = 0u;
      }

      const uint8_t hash = detail::hashPixel(px);
      if (index[hash] == px) {
        if (!emitByte(static_cast<uint8_t>(kOpIndex | hash))) [[unlikely]] {
          return reflet::Unexpected(RefletError::OutOfBudget);
        }
      } else {
        index[hash] = px;

        if (px.a == prev.a) {
          const int vr = static_cast<int>(static_cast<int8_t>(px.r - prev.r));
          const int vg = static_cast<int>(static_cast<int8_t>(px.g - prev.g));
          const int vb = static_cast<int>(static_cast<int8_t>(px.b - prev.b));
          const int vg_r = vr - vg;
          const int vg_b = vb - vg;

          if (detail::inRange(vr, kDiffMin, kDiffMax) && detail::inRange(vg, kDiffMin, kDiffMax) &&
              detail::inRange(vb, kDiffMin, kDiffMax)) {
            const uint8_t tag = static_cast<uint8_t>(kOpDiff | (static_cast<uint8_t>(vr + kDiffBias) << kDiffRShift) |
                                                     (static_cast<uint8_t>(vg + kDiffBias) << kDiffGShift) |
                                                     static_cast<uint8_t>(vb + kDiffBias));
            if (!emitByte(tag)) [[unlikely]] {
              return reflet::Unexpected(RefletError::OutOfBudget);
            }
          } else if (detail::inRange(vg, kLumaGMin, kLumaGMax) && detail::inRange(vg_r, kLumaRBMin, kLumaRBMax) &&
                     detail::inRange(vg_b, kLumaRBMin, kLumaRBMax)) {
            const uint8_t b0 = static_cast<uint8_t>(kOpLuma | static_cast<uint8_t>(vg + kLumaGBias));
            const uint8_t b1 = static_cast<uint8_t>((static_cast<uint8_t>(vg_r + kLumaRBBias) << kLumaRShift) |
                                                    static_cast<uint8_t>(vg_b + kLumaRBBias));
            if (!emitByte(b0) || !emitByte(b1)) [[unlikely]] {
              return reflet::Unexpected(RefletError::OutOfBudget);
            }
          } else {
            if (!emitByte(kOpRgb) || !emitByte(px.r) || !emitByte(px.g) || !emitByte(px.b)) [[unlikely]] {
              return reflet::Unexpected(RefletError::OutOfBudget);
            }
          }
        } else {
          if (!emitByte(kOpRgba) || !emitByte(px.r) || !emitByte(px.g) || !emitByte(px.b) || !emitByte(px.a))
              [[unlikely]] {
            return reflet::Unexpected(RefletError::OutOfBudget);
          }
        }
      }

      prev = px;
    }

    if (write_pos + kEndMarkerSize > out_encoded.size()) [[unlikely]] {
      return reflet::Unexpected(RefletError::OutOfBudget);
    }
    for (std::size_t i = 0; i < kEndMarkerSize; ++i) {
      out_encoded[write_pos++] = kEndMarker[i];
    }
    return write_pos;
  }

  /// @ingroup reflet_graphics_image
  /// @brief Decodes a QOI byte stream into caller-provided pixel storage without heap allocation.
  [[nodiscard]] inline reflet::Expected<QoiHeader, RefletError> decode(std::span<const uint8_t> encoded,
                                                                       std::span<uint8_t> out_pixels,
                                                                       uint8_t desired_channels = 0u) noexcept {
    auto header_exp = decodeHeader(encoded);
    if (!header_exp) [[unlikely]] {
      return reflet::Unexpected(header_exp.error());
    }
    const QoiHeader header = *header_exp;

    const uint8_t out_channels = (desired_channels == 0u) ? header.channels : desired_channels;
    auto required_bytes_exp = decodedByteSize(header, out_channels);
    if (!required_bytes_exp) [[unlikely]] {
      return reflet::Unexpected(required_bytes_exp.error());
    }
    if (out_pixels.size() < *required_bytes_exp) [[unlikely]] {
      return reflet::Unexpected(RefletError::OutOfBudget);
    }

    if (encoded.size() < kHeaderSize + kEndMarkerSize) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }

    const std::size_t stream_end = encoded.size() - kEndMarkerSize;
    std::size_t read_pos = kHeaderSize;
    const std::size_t pixel_count = static_cast<std::size_t>(header.width) * static_cast<std::size_t>(header.height);

    std::array<detail::RgbaPixel, kIndexArraySize> index{};
    detail::RgbaPixel px{};
    uint32_t run = 0u;

    for (std::size_t px_idx = 0; px_idx < pixel_count; ++px_idx) {
      if (run > 0u) {
        --run;
      } else {
        if (read_pos >= stream_end) [[unlikely]] {
          return reflet::Unexpected(RefletError::InvalidArgument);
        }
        const uint8_t b1 = encoded[read_pos++];
        if (b1 == kOpRgb) {
          if (read_pos + 3u > stream_end) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          px.r = encoded[read_pos++];
          px.g = encoded[read_pos++];
          px.b = encoded[read_pos++];
        } else if (b1 == kOpRgba) {
          if (read_pos + 4u > stream_end) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          px.r = encoded[read_pos++];
          px.g = encoded[read_pos++];
          px.b = encoded[read_pos++];
          px.a = encoded[read_pos++];
        } else {
          const uint8_t tag = static_cast<uint8_t>(b1 & kMask2);
          if (tag == kOpIndex) {
            px = index[b1 & kHashMask];
          } else if (tag == kOpDiff) {
            const int dr = static_cast<int>((b1 >> kDiffRShift) & kDiffMask) - kDiffBias;
            const int dg = static_cast<int>((b1 >> kDiffGShift) & kDiffMask) - kDiffBias;
            const int db = static_cast<int>(b1 & kDiffMask) - kDiffBias;
            px.r = static_cast<uint8_t>(static_cast<int>(px.r) + dr);
            px.g = static_cast<uint8_t>(static_cast<int>(px.g) + dg);
            px.b = static_cast<uint8_t>(static_cast<int>(px.b) + db);
          } else if (tag == kOpLuma) {
            if (read_pos >= stream_end) [[unlikely]] {
              return reflet::Unexpected(RefletError::InvalidArgument);
            }
            const uint8_t b2 = encoded[read_pos++];
            const int vg = static_cast<int>(b1 & kLumaGMask) - kLumaGBias;
            const int vg_r = static_cast<int>((b2 >> kLumaRShift) & kLumaRBMask) - kLumaRBBias;
            const int vg_b = static_cast<int>(b2 & kLumaRBMask) - kLumaRBBias;
            px.r = static_cast<uint8_t>(static_cast<int>(px.r) + vg + vg_r);
            px.g = static_cast<uint8_t>(static_cast<int>(px.g) + vg);
            px.b = static_cast<uint8_t>(static_cast<int>(px.b) + vg + vg_b);
          } else {
            run = static_cast<uint32_t>(b1 & kRunMask);
          }
        }
        index[detail::hashPixel(px)] = px;
      }

      detail::writePixel(out_pixels, px_idx * out_channels, px, out_channels);
    }

    return header;
  }

}  // namespace reflet::qoi
