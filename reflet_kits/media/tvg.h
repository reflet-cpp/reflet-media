#pragma once

/// @file tvg.h
/// @brief Zero-allocation TinyVG (TVG) binary vector format header and streaming command parser.
/// @ingroup reflet_graphics_image

#include <reflet_base/base/error.h>

#include <reflet_base/base/expected_compat.h>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace reflet::tvg {

  /// @ingroup reflet_graphics_image
  /// @brief TinyVG 2-byte magic signature ("rV").
  inline constexpr std::array<uint8_t, 2> kMagic = {0x72u, 0x56u};
  /// @ingroup reflet_graphics_image
  /// @brief Supported TinyVG format version.
  inline constexpr uint8_t kSupportedVersion = 1u;
  /// @ingroup reflet_graphics_image
  /// @brief Minimum TinyVG header size in bytes (magic[2] + version[1] + flags[1]).
  inline constexpr std::size_t kMinHeaderBytes = 4u;

  /// @name TinyVG Header & Decoding Constants
  /// @ingroup reflet_graphics_image
  /// @{
  inline constexpr uint8_t kScaleMask = 0x0Fu;               ///< Fraction scale bits mask in flags byte
  inline constexpr uint8_t kColorEncodingShift = 4u;         ///< Color encoding bit shift in flags byte
  inline constexpr uint8_t kColorEncodingMask = 0x03u;       ///< Color encoding 2-bit mask
  inline constexpr uint8_t kCoordRangeShift = 6u;            ///< Coordinate range bit shift in flags byte
  inline constexpr uint8_t kCoordRangeMask = 0x03u;          ///< Coordinate range 2-bit mask
  inline constexpr uint8_t kVarUIntPayloadMask = 0x7Fu;      ///< LEB128 7-bit payload mask
  inline constexpr uint8_t kVarUIntContinuationBit = 0x80u;  ///< LEB128 continuation flag bit
  inline constexpr uint32_t kVarUIntShiftStep = 7u;          ///< LEB128 bit shift step per byte
  inline constexpr std::size_t kVarUIntMaxBytes = 5u;        ///< Maximum LEB128 bytes for 32-bit VarUInt
  inline constexpr uint32_t kBitsPerUInt32 = 32u;            ///< Bit width of decoded VarUInt
  inline constexpr uint8_t kCommandTypeMask = 0x3Fu;         ///< Command opcode mask
  inline constexpr uint8_t kPrimaryStyleShift = 6u;          ///< Primary style kind shift in command tag
  inline constexpr uint8_t kStyleKindMask = 0x03u;           ///< Style kind 2-bit mask
  inline constexpr uint8_t kOutlineCountMask = 0x3Fu;        ///< Outline-fill element count mask
  inline constexpr uint8_t kOutlineStyleShift = 6u;          ///< Secondary style kind shift in outline byte
  inline constexpr uint8_t kPathInstrKindMask = 0x07u;       ///< Path instruction opcode mask
  inline constexpr uint8_t kPathInstrLineWidthFlag = 0x10u;  ///< Path instruction custom line-width flag
  inline constexpr uint8_t kArcLargeFlag = 0x01u;            ///< Path arc large-arc flag
  inline constexpr uint8_t kArcSweepFlag = 0x02u;            ///< Path arc sweep-direction flag
  inline constexpr float kInv255 = 1.0f / 255.0f;            ///< Inverse of 255 for RGBA8888 normalization
  inline constexpr uint16_t kRgb565RedMask = 0x001Fu;        ///< RGB565 5-bit red mask
  inline constexpr uint16_t kRgb565GreenMask = 0x003Fu;      ///< RGB565 6-bit green mask
  inline constexpr uint16_t kRgb565BlueMask = 0x001Fu;       ///< RGB565 5-bit blue mask
  inline constexpr uint32_t kRgb565GreenShift = 5u;          ///< RGB565 green bit shift
  inline constexpr uint32_t kRgb565BlueShift = 11u;          ///< RGB565 blue bit shift
  inline constexpr float kInv31 = 1.0f / 31.0f;              ///< Inverse of 31 for 5-bit RGB565 channels
  inline constexpr float kInv63 = 1.0f / 63.0f;              ///< Inverse of 63 for 6-bit RGB565 channel
  inline constexpr std::size_t kColorBytesRgba8888 = 4u;     ///< Byte stride for RGBA8888 color table
  inline constexpr std::size_t kColorBytesRgb565 = 2u;       ///< Byte stride for RGB565 color table
  inline constexpr std::size_t kColorBytesRgbaF32 = 16u;     ///< Byte stride for RGBAF32 color table
  inline constexpr uint32_t kShift8 = 8u;                    ///< Little-endian byte 1 shift
  inline constexpr uint32_t kShift16 = 16u;                  ///< Little-endian byte 2 shift
  inline constexpr uint32_t kShift24 = 24u;                  ///< Little-endian byte 3 shift
  /// @}

  /// @ingroup reflet_graphics_image
  /// @brief TinyVG color table encoding.
  enum class TvgColorEncoding : uint8_t { Rgba8888 = 0, Rgb565 = 1, RgbaF32 = 2, Custom = 3 };

  /// @ingroup reflet_graphics_image
  /// @brief TinyVG coordinate integer bit-width range.
  enum class TvgCoordRange : uint8_t { Default16 = 0, Reduced8 = 1, Enhanced32 = 2, Reserved = 3 };

  /// @ingroup reflet_graphics_image
  /// @brief TinyVG fill/stroke style kind.
  enum class TvgStyleKind : uint8_t { FlatColored = 0, LinearGradient = 1, RadialGradient = 2, Invalid = 3 };

  /// @ingroup reflet_graphics_image
  /// @brief TinyVG command opcodes.
  enum class TvgCommandType : uint8_t {
    EndOfDocument = 0,
    FillPolygon = 1,
    FillRectangles = 2,
    FillPath = 3,
    DrawLines = 4,
    DrawLineLoop = 5,
    DrawLineStrip = 6,
    DrawLinePath = 7,
    OutlineFillPolygon = 8,
    OutlineFillRectangles = 9,
    OutlineFillPath = 10
  };

  /// @ingroup reflet_graphics_image
  /// @brief TinyVG path segment instruction opcodes.
  enum class TvgPathInstrKind : uint8_t {
    Line = 0,
    HorizontalLine = 1,
    VerticalLine = 2,
    CubicBezier = 3,
    ArcCircle = 4,
    ArcEllipse = 5,
    ClosePath = 6,
    QuadraticBezier = 7
  };

  /// @ingroup reflet_graphics_image
  /// @brief Normalized RGBA color in [0, 1] range.
  struct TvgColor {
    float r{0.0f};
    float g{0.0f};
    float b{0.0f};
    float a{1.0f};
  };

  /// @ingroup reflet_graphics_image
  /// @brief 2D point in TinyVG coordinate space.
  struct TvgPoint {
    float x{0.0f};
    float y{0.0f};
  };

  /// @ingroup reflet_graphics_image
  /// @brief Axis-aligned rectangle in TinyVG coordinate space.
  struct TvgRect {
    float x{0.0f};
    float y{0.0f};
    float width{0.0f};
    float height{0.0f};
  };

  /// @ingroup reflet_graphics_image
  /// @brief Line segment in TinyVG coordinate space.
  struct TvgLine {
    TvgPoint start{};
    TvgPoint end{};
  };

  /// @ingroup reflet_graphics_image
  /// @brief Decoded style reference (indexes into the document color table).
  struct TvgStyle {
    TvgStyleKind kind{TvgStyleKind::FlatColored};
    uint32_t color_index_0{0u};
    uint32_t color_index_1{0u};
    TvgPoint point_0{};
    TvgPoint point_1{};
  };

  /// @ingroup reflet_graphics_image
  /// @brief Decoded TinyVG header and table offsets into the source span.
  struct TvgHeader {
    uint8_t version{kSupportedVersion};
    uint8_t scale{0u};
    TvgColorEncoding color_encoding{TvgColorEncoding::Rgba8888};
    TvgCoordRange coord_range{TvgCoordRange::Default16};
    uint32_t width{0u};
    uint32_t height{0u};
    uint32_t color_table_count{0u};
    std::size_t color_table_offset{0u};
    std::size_t commands_offset{0u};
  };

  /// @ingroup reflet_graphics_image
  /// @brief Metadata emitted at the start/end of each TinyVG drawing command.
  struct TvgCommandInfo {
    TvgCommandType type{TvgCommandType::EndOfDocument};
    TvgStyle primary_style{};
    TvgStyle secondary_style{};
    bool has_secondary_style{false};
    float line_width{0.0f};
    uint32_t element_count{0u};
  };

  /// @ingroup reflet_graphics_image
  /// @brief Decoded TinyVG path instruction payload.
  struct TvgPathInstruction {
    TvgPathInstrKind kind{TvgPathInstrKind::ClosePath};
    bool has_line_width{false};
    float line_width{0.0f};
    bool large_arc{false};
    bool sweep{false};
    float radius_x{0.0f};
    float radius_y{0.0f};
    float rotation{0.0f};
    TvgPoint p0{};
    TvgPoint p1{};
    TvgPoint p2{};
  };

  /// @ingroup reflet_graphics_image
  /// @brief Event tags emitted by `parseCommands` to the caller's zero-alloc visitor.
  enum class TvgEventType : uint8_t {
    CommandBegin = 0,
    Point = 1,
    Line = 2,
    Rect = 3,
    PathSegmentBegin = 4,
    PathInstruction = 5,
    PathSegmentEnd = 6,
    CommandEnd = 7
  };

  /// @ingroup reflet_graphics_image
  /// @brief Zero-alloc streaming event passed to `parseCommands` visitors.
  struct TvgEvent {
    TvgEventType type{TvgEventType::CommandBegin};
    TvgCommandInfo command{};
    TvgPoint point{};
    TvgLine line{};
    TvgRect rect{};
    uint32_t path_instruction_count{0u};
    TvgPathInstruction path_instruction{};
  };

  namespace detail {

    [[nodiscard]] constexpr std::size_t colorByteSize(TvgColorEncoding enc) noexcept {
      switch (enc) {
        case TvgColorEncoding::Rgba8888:
          return kColorBytesRgba8888;
        case TvgColorEncoding::Rgb565:
          return kColorBytesRgb565;
        case TvgColorEncoding::RgbaF32:
          return kColorBytesRgbaF32;
        case TvgColorEncoding::Custom:
        default:
          return 0u;
      }
    }

    [[nodiscard]] constexpr float coordScaleFactor(uint8_t scale) noexcept {
      return 1.0f / static_cast<float>(1u << scale);
    }

    class ByteReader {
     public:
      constexpr explicit ByteReader(std::span<const uint8_t> data, std::size_t offset = 0u) noexcept
          : data_(data), pos_(offset) {
      }

      [[nodiscard]] constexpr std::size_t position() const noexcept {
        return pos_;
      }

      [[nodiscard]] constexpr bool hasBytes(std::size_t count) const noexcept {
        return count <= data_.size() && pos_ <= data_.size() - count;
      }

      [[nodiscard]] constexpr reflet::Expected<uint8_t, RefletError> readU8() noexcept {
        if (!hasBytes(1u)) [[unlikely]] {
          return reflet::Unexpected(RefletError::InvalidArgument);
        }
        return data_[pos_++];
      }

      [[nodiscard]] constexpr reflet::Expected<uint16_t, RefletError> readU16Le() noexcept {
        if (!hasBytes(2u)) [[unlikely]] {
          return reflet::Unexpected(RefletError::InvalidArgument);
        }
        const uint16_t v = static_cast<uint16_t>(static_cast<uint16_t>(data_[pos_]) |
                                                 (static_cast<uint16_t>(data_[pos_ + 1u]) << kShift8));
        pos_ += 2u;
        return v;
      }

      [[nodiscard]] constexpr reflet::Expected<uint32_t, RefletError> readU32Le() noexcept {
        if (!hasBytes(4u)) [[unlikely]] {
          return reflet::Unexpected(RefletError::InvalidArgument);
        }
        const uint32_t v = static_cast<uint32_t>(data_[pos_]) | (static_cast<uint32_t>(data_[pos_ + 1u]) << kShift8) |
                           (static_cast<uint32_t>(data_[pos_ + 2u]) << kShift16) |
                           (static_cast<uint32_t>(data_[pos_ + 3u]) << kShift24);
        pos_ += 4u;
        return v;
      }

      [[nodiscard]] inline reflet::Expected<float, RefletError> readF32Le() noexcept {
        auto bits = readU32Le();
        if (!bits) [[unlikely]] {
          return reflet::Unexpected(bits.error());
        }
        return std::bit_cast<float>(*bits);
      }

      [[nodiscard]] constexpr reflet::Expected<uint32_t, RefletError> readVarUInt() noexcept {
        uint32_t result = 0u;
        uint32_t shift = 0u;
        for (std::size_t i = 0; i < kVarUIntMaxBytes; ++i) {
          auto b_exp = readU8();
          if (!b_exp) [[unlikely]] {
            return reflet::Unexpected(b_exp.error());
          }
          const uint8_t b = *b_exp;
          if (shift >= kBitsPerUInt32) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          result |= static_cast<uint32_t>(b & kVarUIntPayloadMask) << shift;
          if ((b & kVarUIntContinuationBit) == 0u) {
            return result;
          }
          shift += kVarUIntShiftStep;
        }
        return reflet::Unexpected(RefletError::InvalidArgument);
      }

      [[nodiscard]] constexpr reflet::Expected<uint32_t, RefletError> readHeaderUint(TvgCoordRange range) noexcept {
        switch (range) {
          case TvgCoordRange::Default16: {
            auto v = readU16Le();
            if (!v) [[unlikely]] {
              return reflet::Unexpected(v.error());
            }
            return static_cast<uint32_t>(*v);
          }
          case TvgCoordRange::Reduced8: {
            auto v = readU8();
            if (!v) [[unlikely]] {
              return reflet::Unexpected(v.error());
            }
            return static_cast<uint32_t>(*v);
          }
          case TvgCoordRange::Enhanced32:
            return readU32Le();
          case TvgCoordRange::Reserved:
          default:
            return reflet::Unexpected(RefletError::Unsupported);
        }
      }

      [[nodiscard]] constexpr reflet::Expected<float, RefletError> readUnit(TvgCoordRange range,
                                                                            float inv_scale) noexcept {
        switch (range) {
          case TvgCoordRange::Default16: {
            auto v = readU16Le();
            if (!v) [[unlikely]] {
              return reflet::Unexpected(v.error());
            }
            return static_cast<float>(static_cast<int16_t>(*v)) * inv_scale;
          }
          case TvgCoordRange::Reduced8: {
            auto v = readU8();
            if (!v) [[unlikely]] {
              return reflet::Unexpected(v.error());
            }
            return static_cast<float>(static_cast<int8_t>(*v)) * inv_scale;
          }
          case TvgCoordRange::Enhanced32: {
            auto v = readU32Le();
            if (!v) [[unlikely]] {
              return reflet::Unexpected(v.error());
            }
            return static_cast<float>(static_cast<int32_t>(*v)) * inv_scale;
          }
          case TvgCoordRange::Reserved:
          default:
            return reflet::Unexpected(RefletError::Unsupported);
        }
      }

      [[nodiscard]] constexpr reflet::Expected<TvgPoint, RefletError> readPoint(TvgCoordRange range,
                                                                                float inv_scale) noexcept {
        auto x = readUnit(range, inv_scale);
        if (!x) [[unlikely]] {
          return reflet::Unexpected(x.error());
        }
        auto y = readUnit(range, inv_scale);
        if (!y) [[unlikely]] {
          return reflet::Unexpected(y.error());
        }
        return TvgPoint{*x, *y};
      }

      [[nodiscard]] inline reflet::Expected<TvgColor, RefletError> readColor(TvgColorEncoding enc) noexcept {
        switch (enc) {
          case TvgColorEncoding::Rgba8888: {
            if (!hasBytes(kColorBytesRgba8888)) [[unlikely]] {
              return reflet::Unexpected(RefletError::InvalidArgument);
            }
            const TvgColor c{
                .r = static_cast<float>(data_[pos_ + 0u]) * kInv255,
                .g = static_cast<float>(data_[pos_ + 1u]) * kInv255,
                .b = static_cast<float>(data_[pos_ + 2u]) * kInv255,
                .a = static_cast<float>(data_[pos_ + 3u]) * kInv255,
            };
            pos_ += kColorBytesRgba8888;
            return c;
          }
          case TvgColorEncoding::Rgb565: {
            auto raw_exp = readU16Le();
            if (!raw_exp) [[unlikely]] {
              return reflet::Unexpected(raw_exp.error());
            }
            const uint16_t raw = *raw_exp;
            const uint16_t r = static_cast<uint16_t>(raw & kRgb565RedMask);
            const uint16_t g = static_cast<uint16_t>((raw >> kRgb565GreenShift) & kRgb565GreenMask);
            const uint16_t b = static_cast<uint16_t>((raw >> kRgb565BlueShift) & kRgb565BlueMask);
            return TvgColor{
                .r = static_cast<float>(r) * kInv31,
                .g = static_cast<float>(g) * kInv63,
                .b = static_cast<float>(b) * kInv31,
                .a = 1.0f,
            };
          }
          case TvgColorEncoding::RgbaF32: {
            auto r = readF32Le();
            auto g = readF32Le();
            auto b = readF32Le();
            auto a = readF32Le();
            if (!r || !g || !b || !a) [[unlikely]] {
              return reflet::Unexpected(RefletError::InvalidArgument);
            }
            return TvgColor{*r, *g, *b, *a};
          }
          case TvgColorEncoding::Custom:
          default:
            return reflet::Unexpected(RefletError::Unsupported);
        }
      }

     private:
      std::span<const uint8_t> data_;
      std::size_t pos_{0u};
    };

    [[nodiscard]] constexpr reflet::Expected<TvgStyle, RefletError> readStyle(ByteReader& reader,
                                                                              TvgStyleKind kind,
                                                                              const TvgHeader& header,
                                                                              float inv_scale) noexcept {
      TvgStyle style{};
      style.kind = kind;

      switch (kind) {
        case TvgStyleKind::FlatColored: {
          auto idx = reader.readVarUInt();
          if (!idx || *idx >= header.color_table_count) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          style.color_index_0 = *idx;
          return style;
        }
        case TvgStyleKind::LinearGradient:
        case TvgStyleKind::RadialGradient: {
          auto p0 = reader.readPoint(header.coord_range, inv_scale);
          auto p1 = reader.readPoint(header.coord_range, inv_scale);
          auto c0 = reader.readVarUInt();
          auto c1 = reader.readVarUInt();
          if (!p0 || !p1 || !c0 || !c1) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          if (*c0 >= header.color_table_count || *c1 >= header.color_table_count) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          style.point_0 = *p0;
          style.point_1 = *p1;
          style.color_index_0 = *c0;
          style.color_index_1 = *c1;
          return style;
        }
        case TvgStyleKind::Invalid:
        default:
          return reflet::Unexpected(RefletError::Unsupported);
      }
    }

    template <typename Visitor>
    [[nodiscard]] constexpr bool emitEvent(Visitor& visitor, const TvgEvent& ev) noexcept {
      if constexpr (std::is_invocable_r_v<bool, Visitor&, const TvgEvent&>) {
        return visitor(ev);
      } else {
        visitor(ev);
        return true;
      }
    }

    template <typename Visitor>
    [[nodiscard]] constexpr reflet::Expected<bool, RefletError> parsePoints(ByteReader& reader,
                                                                            const TvgHeader& header,
                                                                            float inv_scale,
                                                                            uint32_t count,
                                                                            Visitor& visitor) noexcept {
      for (uint32_t i = 0u; i < count; ++i) {
        auto pt = reader.readPoint(header.coord_range, inv_scale);
        if (!pt) [[unlikely]] {
          return reflet::Unexpected(pt.error());
        }
        TvgEvent ev{};
        ev.type = TvgEventType::Point;
        ev.point = *pt;
        if (!emitEvent(visitor, ev)) {
          return false;
        }
      }
      return true;
    }

    template <typename Visitor>
    [[nodiscard]] constexpr reflet::Expected<bool, RefletError> parseRects(ByteReader& reader,
                                                                           const TvgHeader& header,
                                                                           float inv_scale,
                                                                           uint32_t count,
                                                                           Visitor& visitor) noexcept {
      for (uint32_t i = 0u; i < count; ++i) {
        auto x = reader.readUnit(header.coord_range, inv_scale);
        auto y = reader.readUnit(header.coord_range, inv_scale);
        auto w = reader.readUnit(header.coord_range, inv_scale);
        auto h = reader.readUnit(header.coord_range, inv_scale);
        if (!x || !y || !w || !h) [[unlikely]] {
          return reflet::Unexpected(RefletError::InvalidArgument);
        }
        TvgEvent ev{};
        ev.type = TvgEventType::Rect;
        ev.rect = TvgRect{*x, *y, *w, *h};
        if (!emitEvent(visitor, ev)) {
          return false;
        }
      }
      return true;
    }

    template <typename Visitor>
    [[nodiscard]] constexpr reflet::Expected<bool, RefletError> parseLines(ByteReader& reader,
                                                                           const TvgHeader& header,
                                                                           float inv_scale,
                                                                           uint32_t count,
                                                                           Visitor& visitor) noexcept {
      for (uint32_t i = 0u; i < count; ++i) {
        auto start = reader.readPoint(header.coord_range, inv_scale);
        auto end = reader.readPoint(header.coord_range, inv_scale);
        if (!start || !end) [[unlikely]] {
          return reflet::Unexpected(RefletError::InvalidArgument);
        }
        TvgEvent ev{};
        ev.type = TvgEventType::Line;
        ev.line = TvgLine{*start, *end};
        if (!emitEvent(visitor, ev)) {
          return false;
        }
      }
      return true;
    }

    [[nodiscard]] constexpr reflet::Expected<TvgPathInstruction, RefletError>
    readPathInstruction(ByteReader& reader, const TvgHeader& header, float inv_scale) noexcept {
      auto tag_exp = reader.readU8();
      if (!tag_exp) [[unlikely]] {
        return reflet::Unexpected(tag_exp.error());
      }
      const uint8_t tag = *tag_exp;
      TvgPathInstruction instr{};
      instr.kind = static_cast<TvgPathInstrKind>(tag & kPathInstrKindMask);
      instr.has_line_width = (tag & kPathInstrLineWidthFlag) != 0u;

      if (instr.has_line_width) {
        auto lw = reader.readUnit(header.coord_range, inv_scale);
        if (!lw) [[unlikely]] {
          return reflet::Unexpected(lw.error());
        }
        instr.line_width = *lw;
      }

      switch (instr.kind) {
        case TvgPathInstrKind::Line: {
          auto pt = reader.readPoint(header.coord_range, inv_scale);
          if (!pt) [[unlikely]] {
            return reflet::Unexpected(pt.error());
          }
          instr.p0 = *pt;
          return instr;
        }
        case TvgPathInstrKind::HorizontalLine: {
          auto x = reader.readUnit(header.coord_range, inv_scale);
          if (!x) [[unlikely]] {
            return reflet::Unexpected(x.error());
          }
          instr.p0.x = *x;
          return instr;
        }
        case TvgPathInstrKind::VerticalLine: {
          auto y = reader.readUnit(header.coord_range, inv_scale);
          if (!y) [[unlikely]] {
            return reflet::Unexpected(y.error());
          }
          instr.p0.y = *y;
          return instr;
        }
        case TvgPathInstrKind::QuadraticBezier: {
          auto c = reader.readPoint(header.coord_range, inv_scale);
          auto end = reader.readPoint(header.coord_range, inv_scale);
          if (!c || !end) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          instr.p0 = *c;
          instr.p1 = *end;
          return instr;
        }
        case TvgPathInstrKind::CubicBezier: {
          auto c1 = reader.readPoint(header.coord_range, inv_scale);
          auto c2 = reader.readPoint(header.coord_range, inv_scale);
          auto end = reader.readPoint(header.coord_range, inv_scale);
          if (!c1 || !c2 || !end) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          instr.p0 = *c1;
          instr.p1 = *c2;
          instr.p2 = *end;
          return instr;
        }
        case TvgPathInstrKind::ArcCircle: {
          auto flags = reader.readU8();
          auto radius = reader.readUnit(header.coord_range, inv_scale);
          auto target = reader.readPoint(header.coord_range, inv_scale);
          if (!flags || !radius || !target) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          instr.large_arc = (*flags & kArcLargeFlag) != 0u;
          instr.sweep = (*flags & kArcSweepFlag) != 0u;
          instr.radius_x = *radius;
          instr.radius_y = *radius;
          instr.p0 = *target;
          return instr;
        }
        case TvgPathInstrKind::ArcEllipse: {
          auto flags = reader.readU8();
          auto rx = reader.readUnit(header.coord_range, inv_scale);
          auto ry = reader.readUnit(header.coord_range, inv_scale);
          auto rot = reader.readUnit(header.coord_range, inv_scale);
          auto target = reader.readPoint(header.coord_range, inv_scale);
          if (!flags || !rx || !ry || !rot || !target) [[unlikely]] {
            return reflet::Unexpected(RefletError::InvalidArgument);
          }
          instr.large_arc = (*flags & kArcLargeFlag) != 0u;
          instr.sweep = (*flags & kArcSweepFlag) != 0u;
          instr.radius_x = *rx;
          instr.radius_y = *ry;
          instr.rotation = *rot;
          instr.p0 = *target;
          return instr;
        }
        case TvgPathInstrKind::ClosePath:
          return instr;
        default:
          return reflet::Unexpected(RefletError::Unsupported);
      }
    }

    template <typename Visitor>
    [[nodiscard]] constexpr reflet::Expected<bool, RefletError> parsePathSegments(ByteReader& reader,
                                                                                  const TvgHeader& header,
                                                                                  float inv_scale,
                                                                                  uint32_t segment_count,
                                                                                  Visitor& visitor) noexcept {
      for (uint32_t seg = 0u; seg < segment_count; ++seg) {
        auto cmd_count_minus_1 = reader.readVarUInt();
        auto start_pt = reader.readPoint(header.coord_range, inv_scale);
        if (!cmd_count_minus_1 || !start_pt) [[unlikely]] {
          return reflet::Unexpected(RefletError::InvalidArgument);
        }
        const uint32_t instr_count = *cmd_count_minus_1 + 1u;

        TvgEvent begin_ev{};
        begin_ev.type = TvgEventType::PathSegmentBegin;
        begin_ev.point = *start_pt;
        begin_ev.path_instruction_count = instr_count;
        if (!emitEvent(visitor, begin_ev)) {
          return false;
        }

        for (uint32_t i = 0u; i < instr_count; ++i) {
          auto instr = readPathInstruction(reader, header, inv_scale);
          if (!instr) [[unlikely]] {
            return reflet::Unexpected(instr.error());
          }
          TvgEvent instr_ev{};
          instr_ev.type = TvgEventType::PathInstruction;
          instr_ev.path_instruction = *instr;
          if (!emitEvent(visitor, instr_ev)) {
            return false;
          }
        }

        TvgEvent end_ev{};
        end_ev.type = TvgEventType::PathSegmentEnd;
        if (!emitEvent(visitor, end_ev)) {
          return false;
        }
      }
      return true;
    }

  }  // namespace detail

  /// @ingroup reflet_graphics_image
  /// @brief Parses and validates the TinyVG binary header and color table bounds without allocating.
  [[nodiscard]] inline reflet::Expected<TvgHeader, RefletError> parseHeader(std::span<const uint8_t> data) noexcept {
    if (data.size() < kMinHeaderBytes) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }
    if (data[0u] != kMagic[0u] || data[1u] != kMagic[1u]) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }

    const uint8_t version = data[2u];
    if (version != kSupportedVersion) [[unlikely]] {
      return reflet::Unexpected(RefletError::Unsupported);
    }

    const uint8_t flags = data[3u];
    const uint8_t scale = static_cast<uint8_t>(flags & kScaleMask);
    const auto color_encoding = static_cast<TvgColorEncoding>((flags >> kColorEncodingShift) & kColorEncodingMask);
    const auto coord_range = static_cast<TvgCoordRange>((flags >> kCoordRangeShift) & kCoordRangeMask);

    const std::size_t color_bytes = detail::colorByteSize(color_encoding);
    if (color_bytes == 0u || coord_range == TvgCoordRange::Reserved) [[unlikely]] {
      return reflet::Unexpected(RefletError::Unsupported);
    }

    detail::ByteReader reader(data, kMinHeaderBytes);
    auto width = reader.readHeaderUint(coord_range);
    auto height = reader.readHeaderUint(coord_range);
    auto color_count = reader.readVarUInt();
    if (!width || !height || !color_count) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }

    const std::size_t table_offset = reader.position();
    const uint64_t table_bytes_u64 = static_cast<uint64_t>(*color_count) * static_cast<uint64_t>(color_bytes);
    if (table_bytes_u64 > data.size() - table_offset) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }

    return TvgHeader{
        .version = version,
        .scale = scale,
        .color_encoding = color_encoding,
        .coord_range = coord_range,
        .width = *width,
        .height = *height,
        .color_table_count = *color_count,
        .color_table_offset = table_offset,
        .commands_offset = table_offset + static_cast<std::size_t>(table_bytes_u64),
    };
  }

  /// @ingroup reflet_graphics_image
  /// @brief Reads a single color from the TinyVG color table at @p index without heap allocation.
  [[nodiscard]] inline reflet::Expected<TvgColor, RefletError> readColor(std::span<const uint8_t> data,
                                                                         const TvgHeader& header,
                                                                         uint32_t index) noexcept {
    if (index >= header.color_table_count) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }
    const std::size_t stride = detail::colorByteSize(header.color_encoding);
    if (stride == 0u) [[unlikely]] {
      return reflet::Unexpected(RefletError::Unsupported);
    }
    const std::size_t offset = header.color_table_offset + static_cast<std::size_t>(index) * stride;
    detail::ByteReader reader(data, offset);
    return reader.readColor(header.color_encoding);
  }

  /// @ingroup reflet_graphics_image
  /// @brief Streams all TinyVG commands from @p data to @p visitor with zero heap allocations.
  template <typename Visitor>
  [[nodiscard]] inline reflet::Expected<void, RefletError> parseCommands(std::span<const uint8_t> data,
                                                                         const TvgHeader& header,
                                                                         Visitor&& visitor) noexcept {
    if (header.commands_offset > data.size()) [[unlikely]] {
      return reflet::Unexpected(RefletError::InvalidArgument);
    }

    const float inv_scale = detail::coordScaleFactor(header.scale);
    detail::ByteReader reader(data, header.commands_offset);

    while (true) {
      auto tag_exp = reader.readU8();
      if (!tag_exp) [[unlikely]] {
        return reflet::Unexpected(tag_exp.error());
      }
      const uint8_t tag = *tag_exp;
      const auto cmd_type = static_cast<TvgCommandType>(tag & kCommandTypeMask);
      if (cmd_type == TvgCommandType::EndOfDocument) {
        return {};
      }

      const auto primary_kind = static_cast<TvgStyleKind>((tag >> kPrimaryStyleShift) & kStyleKindMask);

      TvgCommandInfo info{};
      info.type = cmd_type;

      const bool is_outline_fill = cmd_type == TvgCommandType::OutlineFillPolygon ||
                                   cmd_type == TvgCommandType::OutlineFillRectangles ||
                                   cmd_type == TvgCommandType::OutlineFillPath;

      const bool has_line_width = is_outline_fill || cmd_type == TvgCommandType::DrawLines ||
                                  cmd_type == TvgCommandType::DrawLineLoop ||
                                  cmd_type == TvgCommandType::DrawLineStrip || cmd_type == TvgCommandType::DrawLinePath;

      if (is_outline_fill) {
        auto sec_byte = reader.readU8();
        if (!sec_byte) [[unlikely]] {
          return reflet::Unexpected(sec_byte.error());
        }
        info.element_count = static_cast<uint32_t>(*sec_byte & kOutlineCountMask) + 1u;
        info.has_secondary_style = true;
        const auto secondary_kind = static_cast<TvgStyleKind>((*sec_byte >> kOutlineStyleShift) & kStyleKindMask);

        auto p_style = detail::readStyle(reader, primary_kind, header, inv_scale);
        if (!p_style) [[unlikely]] {
          return reflet::Unexpected(p_style.error());
        }
        auto s_style = detail::readStyle(reader, secondary_kind, header, inv_scale);
        if (!s_style) [[unlikely]] {
          return reflet::Unexpected(s_style.error());
        }
        info.primary_style = *p_style;
        info.secondary_style = *s_style;
      } else {
        auto count_minus_1 = reader.readVarUInt();
        if (!count_minus_1) [[unlikely]] {
          return reflet::Unexpected(count_minus_1.error());
        }
        info.element_count = *count_minus_1 + 1u;

        auto p_style = detail::readStyle(reader, primary_kind, header, inv_scale);
        if (!p_style) [[unlikely]] {
          return reflet::Unexpected(p_style.error());
        }
        info.primary_style = *p_style;
      }

      if (has_line_width) {
        auto lw = reader.readUnit(header.coord_range, inv_scale);
        if (!lw) [[unlikely]] {
          return reflet::Unexpected(lw.error());
        }
        info.line_width = *lw;
      }

      TvgEvent begin_ev{};
      begin_ev.type = TvgEventType::CommandBegin;
      begin_ev.command = info;
      if (!detail::emitEvent(visitor, begin_ev)) {
        return {};
      }

      reflet::Expected<bool, RefletError> body_res{true};
      switch (cmd_type) {
        case TvgCommandType::FillPolygon:
        case TvgCommandType::DrawLineLoop:
        case TvgCommandType::DrawLineStrip:
        case TvgCommandType::OutlineFillPolygon:
          body_res = detail::parsePoints(reader, header, inv_scale, info.element_count, visitor);
          break;
        case TvgCommandType::FillRectangles:
        case TvgCommandType::OutlineFillRectangles:
          body_res = detail::parseRects(reader, header, inv_scale, info.element_count, visitor);
          break;
        case TvgCommandType::DrawLines:
          body_res = detail::parseLines(reader, header, inv_scale, info.element_count, visitor);
          break;
        case TvgCommandType::FillPath:
        case TvgCommandType::DrawLinePath:
        case TvgCommandType::OutlineFillPath:
          body_res = detail::parsePathSegments(reader, header, inv_scale, info.element_count, visitor);
          break;
        case TvgCommandType::EndOfDocument:
        default:
          return reflet::Unexpected(RefletError::Unsupported);
      }

      if (!body_res) [[unlikely]] {
        return reflet::Unexpected(body_res.error());
      }
      if (!*body_res) {
        return {};
      }

      TvgEvent end_ev{};
      end_ev.type = TvgEventType::CommandEnd;
      end_ev.command = info;
      if (!detail::emitEvent(visitor, end_ev)) {
        return {};
      }
    }
  }

  /// @ingroup reflet_graphics_image
  /// @brief Convenience overload that parses the TinyVG header and streams all commands.
  template <typename Visitor>
  [[nodiscard]] inline reflet::Expected<TvgHeader, RefletError> parseCommands(std::span<const uint8_t> data,
                                                                              Visitor&& visitor) noexcept {
    auto header = parseHeader(data);
    if (!header) [[unlikely]] {
      return reflet::Unexpected(header.error());
    }
    auto res = parseCommands(data, *header, visitor);
    if (!res) [[unlikely]] {
      return reflet::Unexpected(res.error());
    }
    return *header;
  }

}  // namespace reflet::tvg
