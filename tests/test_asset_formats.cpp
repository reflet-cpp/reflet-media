#include <gtest/gtest.h>

#include <reflet_base/io/file_io.h>
#include <reflet_graphics/image/raster_image.h>
#include <reflet_kits/media/qoi.h>
#include <reflet_kits/media/tvg.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <span>
#include <string>
#include <string_view>

using namespace reflet;

namespace {

  constexpr uint32_t kTestWidth = 4u;
  constexpr uint32_t kTestHeight = 4u;
  constexpr uint32_t kTestPixelCount = kTestWidth * kTestHeight;

  constexpr std::size_t kRasterBudget = 1024;
  constexpr uint16_t kPngWidth = 3;
  constexpr uint16_t kPngHeight = 2;
  constexpr std::array<uint8_t, kPngWidth * kPngHeight * 4> kPngPixels{
      224, 32, 16, 255, 40, 180, 90, 127, 12, 42, 212, 0, 255, 255, 255, 255, 0, 0, 0, 255, 80, 120, 160, 64,
  };

  std::string rasterFixturePath(std::u8string_view filename) {
    const auto path = std::filesystem::path(__FILE__).parent_path() / "fixtures" / filename;
    const auto utf8 = path.u8string();
    return {reinterpret_cast<const char*>(utf8.data()), utf8.size()};
  }

  constexpr uint32_t kTvgScale = 2u;
  constexpr float kTvgScaleDivisor = 4.0f;
  constexpr uint16_t kTvgWidth = 100u;
  constexpr uint16_t kTvgHeight = 80u;

  constexpr void appendU16Le(std::array<uint8_t, 256>& buf, std::size_t& pos, uint16_t v) noexcept {
    buf[pos++] = static_cast<uint8_t>(v & 0xFFu);
    buf[pos++] = static_cast<uint8_t>((v >> 8u) & 0xFFu);
  }

  constexpr void appendI16Le(std::array<uint8_t, 256>& buf, std::size_t& pos, int16_t v) noexcept {
    appendU16Le(buf, pos, static_cast<uint16_t>(v));
  }

}  // namespace

TEST(AssetFormatsTest, PngFileMemoryAndEmbeddedInputPreserveRgba) {
  const auto path = rasterFixturePath(u8"\u0446\u0432\u0435\u0442\u0430.png.bin");
  auto file = RasterImage::loadFromFile(path, kRasterBudget);
  ASSERT_TRUE(file.has_value());

  auto memory_input = readFile(path);
  auto memory = RasterImage::decode(memory_input.bytes(), kRasterBudget);
  ASSERT_TRUE(memory.has_value());
  memory_input = {};

  const auto encoded = readFile(path);
  ASSERT_TRUE(encoded.valid());
  ASSERT_LE(encoded.size(), static_cast<std::size_t>(std::numeric_limits<int>::max()));
  const EmbeddedFile resource{"colors.png", encoded.data(), static_cast<int>(encoded.size())};
  auto embedded = RasterImage::decode(resource, kRasterBudget);
  ASSERT_TRUE(embedded.has_value());

  for (const auto* image : {&*file, &*memory, &*embedded}) {
    EXPECT_EQ(image->width(), kPngWidth);
    EXPECT_EQ(image->height(), kPngHeight);
    EXPECT_TRUE(std::ranges::equal(image->pixels(), kPngPixels));
  }
}

TEST(AssetFormatsTest, JpegFileAndMemoryDecodeOpaqueColorBlocks) {
  const auto path = rasterFixturePath(u8"color-blocks.jpg");
  const auto file = RasterImage::loadFromFile(path, kRasterBudget);
  ASSERT_TRUE(file.has_value());
  const auto encoded = readFile(path);
  const auto memory = RasterImage::decode(encoded.bytes(), kRasterBudget);
  ASSERT_TRUE(memory.has_value());
  EXPECT_EQ(file->width(), 16);
  EXPECT_EQ(file->height(), 8);
  const auto pixels = file->pixels();
  ASSERT_EQ(pixels.size(), 16 * 8 * 4);
  EXPECT_TRUE(std::ranges::equal(pixels, memory->pixels()));

  constexpr std::array<std::array<std::uint8_t, 4>, 2> kExpected{{
      {230, 40, 20, 255},
      {12, 78, 196, 255},
  }};
  for (std::size_t index = 0; index < kExpected.size(); ++index) {
    const std::size_t x = 4 + 8 * index;
    const auto color = pixels.subspan((4 * 16 + x) * 4, 4);
    for (std::size_t channel = 0; channel < 3; ++channel) {
      EXPECT_NEAR(color[channel], kExpected[index][channel], 3);
    }
    EXPECT_EQ(color[3], 255);
  }
}

TEST(AssetFormatsTest, RasterDecodeRejectsTruncationAndEnforcesByteBudget) {
  const auto path = rasterFixturePath(u8"\u0446\u0432\u0435\u0442\u0430.png.bin");
  const auto encoded = readFile(path);
  ASSERT_GT(encoded.size(), 8u);
  const auto corrupt = RasterImage::decode(encoded.bytes().first(8), kRasterBudget);
  EXPECT_FALSE(corrupt.has_value());

  const auto too_small = RasterImage::loadFromFile(path, kPngPixels.size() - 1);
  ASSERT_FALSE(too_small.has_value());
  EXPECT_EQ(too_small.error(), RefletError::OutOfBudget);
  const auto exact = RasterImage::loadFromFile(path, kPngPixels.size());
  ASSERT_TRUE(exact.has_value());
  EXPECT_TRUE(std::ranges::equal(exact->pixels(), kPngPixels));

  const auto missing = RasterImage::loadFromFile(rasterFixturePath(u8"missing.png"), kRasterBudget);
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error(), RefletError::IoReadFailed);
}

#if REFLET_EMBED_VULKAN
class RasterUploadTest : public ::testing::Test {
 protected:
  void SetUp() override {
    bgfx::Init init;
    init.type = bgfx::RendererType::Vulkan;
    init.resolution.width = 0;
    init.resolution.height = 0;
    initialized_ = bgfx::init(init);
  }

  void TearDown() override {
    if (initialized_) {
      bgfx::shutdown();
    }
  }

  bool initialized_{false};
  std::array<uint8_t, kPngPixels.size()> readback_{};
};

TEST_F(RasterUploadTest, VulkanReadbackPreservesUploadedPngPixels) {
  if (!initialized_ || bgfx::getRendererType() != bgfx::RendererType::Vulkan) {
    GTEST_SKIP() << "Headless Vulkan renderer unavailable";
  }
  constexpr auto kReadbackCaps = BGFX_CAPS_TEXTURE_BLIT | BGFX_CAPS_TEXTURE_READ_BACK;
  if ((bgfx::getCaps()->supported & kReadbackCaps) != kReadbackCaps) {
    GTEST_SKIP() << "Vulkan texture blits or readback unavailable";
  }

  auto uploaded = []() -> reflet::Expected<Texture, RefletError> {
    const auto decoded =
        RasterImage::loadFromFile(rasterFixturePath(u8"\u0446\u0432\u0435\u0442\u0430.png.bin"), kRasterBudget);
    if (!decoded) {
      return reflet::Unexpected(decoded.error());
    }
    return decoded->upload();
  }();
  ASSERT_TRUE(uploaded.has_value());

  Texture staging;
  ASSERT_TRUE(staging.create2D(kPngWidth, kPngHeight, false, 1, bgfx::TextureFormat::RGBA8,
                               BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK));

  bgfx::blit(0, staging.handle(), 0, 0, uploaded->handle());
  bgfx::frame();
  const uint32_t ready = bgfx::readTexture(staging.handle(), readback_.data());
  uint32_t frame = bgfx::frame();
  for (int i = 0; frame < ready && i < 8; ++i) {
    frame = bgfx::frame();
  }
  ASSERT_GE(frame, ready);

  EXPECT_EQ(readback_, kPngPixels);
}
#endif

// ---------------------------------------------------------------------------
// QOI Tests
// ---------------------------------------------------------------------------

TEST(AssetFormatsTest, QoiRoundTripRgbaAllOpcodes) {
  // 4x4 RGBA image exercising RUN, DIFF, LUMA, INDEX, RGB, and RGBA ops.
  constexpr std::array<uint8_t, kTestPixelCount * qoi::kChannelsRgba> src_pixels = {
      // Row 0: RUN of 3 identical pixels + DIFF (+1, -1, 0, 0)
      10u,
      20u,
      30u,
      255u,
      10u,
      20u,
      30u,
      255u,
      10u,
      20u,
      30u,
      255u,
      11u,
      19u,
      30u,
      255u,
      // Row 1: LUMA (+10 green, +12 red, +8 blue) + INDEX back to (10,20,30,255) + RGB + RGBA
      23u,
      29u,
      38u,
      255u,
      10u,
      20u,
      30u,
      255u,
      200u,
      100u,
      50u,
      255u,
      200u,
      100u,
      50u,
      128u,
      // Row 2: RUN of 4
      200u,
      100u,
      50u,
      128u,
      200u,
      100u,
      50u,
      128u,
      200u,
      100u,
      50u,
      128u,
      200u,
      100u,
      50u,
      128u,
      // Row 3: DIFF + INDEX + RGBA + RUN
      201u,
      99u,
      51u,
      128u,
      10u,
      20u,
      30u,
      255u,
      0u,
      0u,
      0u,
      0u,
      0u,
      0u,
      0u,
      0u,
  };

  constexpr auto max_bytes = qoi::maxEncodedSize(kTestWidth, kTestHeight, qoi::kChannelsRgba);
  ASSERT_TRUE(max_bytes.has_value());

  std::array<uint8_t, 512> encoded{};
  ASSERT_GE(encoded.size(), *max_bytes);

  const auto encoded_len =
      qoi::encode(src_pixels, kTestWidth, kTestHeight, qoi::kChannelsRgba, qoi::kColorspaceSrgb, encoded);
  ASSERT_TRUE(encoded_len.has_value());
  EXPECT_GT(*encoded_len, qoi::kHeaderSize + qoi::kEndMarkerSize);

  const std::span<const uint8_t> encoded_span(encoded.data(), *encoded_len);
  const auto header = qoi::decodeHeader(encoded_span);
  ASSERT_TRUE(header.has_value());
  EXPECT_EQ(header->width, kTestWidth);
  EXPECT_EQ(header->height, kTestHeight);
  EXPECT_EQ(header->channels, qoi::kChannelsRgba);
  EXPECT_EQ(header->colorspace, qoi::kColorspaceSrgb);

  std::array<uint8_t, kTestPixelCount * qoi::kChannelsRgba> decoded{};
  const auto dec_res = qoi::decode(encoded_span, decoded);
  ASSERT_TRUE(dec_res.has_value());
  EXPECT_EQ(decoded, src_pixels);
}

TEST(AssetFormatsTest, QoiRoundTripRgbAndExpandToRgba) {
  constexpr uint32_t width = 2u;
  constexpr uint32_t height = 2u;
  constexpr std::array<uint8_t, width * height * qoi::kChannelsRgb> rgb_pixels = {
      255u, 0u, 0u, 0u, 255u, 0u, 0u, 0u, 255u, 255u, 255u, 255u,
  };

  std::array<uint8_t, 128> encoded{};
  const auto encoded_len = qoi::encode(rgb_pixels, width, height, qoi::kChannelsRgb, qoi::kColorspaceLinear, encoded);
  ASSERT_TRUE(encoded_len.has_value());

  const std::span<const uint8_t> encoded_span(encoded.data(), *encoded_len);
  std::array<uint8_t, width * height * qoi::kChannelsRgba> rgba_out{};
  const auto dec_res = qoi::decode(encoded_span, rgba_out, qoi::kChannelsRgba);
  ASSERT_TRUE(dec_res.has_value());
  EXPECT_EQ(dec_res->colorspace, qoi::kColorspaceLinear);

  // Alpha should default to 255 when expanding RGB -> RGBA.
  for (std::size_t i = 0; i < width * height; ++i) {
    EXPECT_EQ(rgba_out[i * qoi::kChannelsRgba + 0u], rgb_pixels[i * qoi::kChannelsRgb + 0u]);
    EXPECT_EQ(rgba_out[i * qoi::kChannelsRgba + 1u], rgb_pixels[i * qoi::kChannelsRgb + 1u]);
    EXPECT_EQ(rgba_out[i * qoi::kChannelsRgba + 2u], rgb_pixels[i * qoi::kChannelsRgb + 2u]);
    EXPECT_EQ(rgba_out[i * qoi::kChannelsRgba + 3u], qoi::kInitialAlpha);
  }
}

TEST(AssetFormatsTest, QoiErrorHandling) {
  constexpr std::array<uint8_t, 4> bad_magic = {'b', 'a', 'd', '!'};
  EXPECT_EQ(qoi::decodeHeader(bad_magic).error(), RefletError::InvalidArgument);

  constexpr std::array<uint8_t, 12> tiny_pixels = {};
  std::array<uint8_t, 8> tiny_out{};
  EXPECT_EQ(qoi::encode(tiny_pixels, 2u, 2u, qoi::kChannelsRgb, qoi::kColorspaceSrgb, tiny_out).error(),
            RefletError::OutOfBudget);

  EXPECT_EQ(qoi::encode(tiny_pixels, 0u, 2u, qoi::kChannelsRgb, qoi::kColorspaceSrgb, tiny_out).error(),
            RefletError::InvalidArgument);
}

// ---------------------------------------------------------------------------
// TinyVG Tests
// ---------------------------------------------------------------------------

TEST(AssetFormatsTest, TvgHeaderColorTableAndCommandStream) {
  std::array<uint8_t, 256> tvg_data{};
  std::size_t pos = 0u;

  // Magic + version + flags (scale=2, Rgba8888=0, Default16=0)
  tvg_data[pos++] = tvg::kMagic[0u];
  tvg_data[pos++] = tvg::kMagic[1u];
  tvg_data[pos++] = tvg::kSupportedVersion;
  tvg_data[pos++] = static_cast<uint8_t>(kTvgScale & tvg::kScaleMask);

  // Width, Height (Default16 = uint16_t LE)
  appendU16Le(tvg_data, pos, kTvgWidth);
  appendU16Le(tvg_data, pos, kTvgHeight);

  // Color table: 2 RGBA8888 colors
  tvg_data[pos++] = 2u;
  // Color 0: opaque red
  tvg_data[pos++] = 255u;
  tvg_data[pos++] = 0u;
  tvg_data[pos++] = 0u;
  tvg_data[pos++] = 255u;
  // Color 1: semi-transparent blue
  tvg_data[pos++] = 0u;
  tvg_data[pos++] = 0u;
  tvg_data[pos++] = 255u;
  tvg_data[pos++] = 128u;

  // Command 1: FillRectangles (type=2, primary_style=FlatColored(0))
  tvg_data[pos++] = static_cast<uint8_t>(tvg::TvgCommandType::FillRectangles);
  tvg_data[pos++] = 0u;                                  // count - 1 = 0 => 1 rect
  tvg_data[pos++] = 0u;                                  // color index 0
  appendI16Le(tvg_data, pos, static_cast<int16_t>(40));  // x = 10.0f
  appendI16Le(tvg_data, pos, static_cast<int16_t>(20));  // y = 5.0f
  appendI16Le(tvg_data, pos, static_cast<int16_t>(80));  // w = 20.0f
  appendI16Le(tvg_data, pos, static_cast<int16_t>(60));  // h = 15.0f

  // Command 2: OutlineFillPolygon (type=8, primary=FlatColored(0))
  tvg_data[pos++] = static_cast<uint8_t>(tvg::TvgCommandType::OutlineFillPolygon);
  tvg_data[pos++] = 2u;                                 // count - 1 = 2 => 3 points, secondary=FlatColored(0)
  tvg_data[pos++] = 0u;                                 // fill color index 0
  tvg_data[pos++] = 1u;                                 // outline color index 1
  appendI16Le(tvg_data, pos, static_cast<int16_t>(8));  // line_width = 2.0f
  appendI16Le(tvg_data, pos, static_cast<int16_t>(0));
  appendI16Le(tvg_data, pos, static_cast<int16_t>(0));
  appendI16Le(tvg_data, pos, static_cast<int16_t>(40));
  appendI16Le(tvg_data, pos, static_cast<int16_t>(0));
  appendI16Le(tvg_data, pos, static_cast<int16_t>(20));
  appendI16Le(tvg_data, pos, static_cast<int16_t>(40));

  // Command 3: FillPath (type=3, primary=FlatColored(0))
  tvg_data[pos++] = static_cast<uint8_t>(tvg::TvgCommandType::FillPath);
  tvg_data[pos++] = 0u;                                 // 1 segment
  tvg_data[pos++] = 1u;                                 // color index 1
  tvg_data[pos++] = 1u;                                 // segment_length - 1 = 1 => 2 instructions
  appendI16Le(tvg_data, pos, static_cast<int16_t>(4));  // start x = 1.0f
  appendI16Le(tvg_data, pos, static_cast<int16_t>(8));  // start y = 2.0f
  // Instruction 0: Line
  tvg_data[pos++] = static_cast<uint8_t>(tvg::TvgPathInstrKind::Line);
  appendI16Le(tvg_data, pos, static_cast<int16_t>(16));  // x = 4.0f
  appendI16Le(tvg_data, pos, static_cast<int16_t>(24));  // y = 6.0f
  // Instruction 1: ClosePath
  tvg_data[pos++] = static_cast<uint8_t>(tvg::TvgPathInstrKind::ClosePath);

  // EndOfDocument
  tvg_data[pos++] = static_cast<uint8_t>(tvg::TvgCommandType::EndOfDocument);

  const std::span<const uint8_t> stream(tvg_data.data(), pos);
  const auto header_exp = tvg::parseHeader(stream);
  ASSERT_TRUE(header_exp.has_value());
  EXPECT_EQ(header_exp->version, tvg::kSupportedVersion);
  EXPECT_EQ(header_exp->scale, kTvgScale);
  EXPECT_EQ(header_exp->width, kTvgWidth);
  EXPECT_EQ(header_exp->height, kTvgHeight);
  EXPECT_EQ(header_exp->color_table_count, 2u);

  const auto c0 = tvg::readColor(stream, *header_exp, 0u);
  const auto c1 = tvg::readColor(stream, *header_exp, 1u);
  ASSERT_TRUE(c0.has_value());
  ASSERT_TRUE(c1.has_value());
  EXPECT_FLOAT_EQ(c0->r, 1.0f);
  EXPECT_FLOAT_EQ(c0->a, 1.0f);
  EXPECT_FLOAT_EQ(c1->b, 1.0f);
  EXPECT_NEAR(c1->a, 128.0f / 255.0f, 1e-4f);

  uint32_t cmd_count = 0u;
  uint32_t rect_count = 0u;
  uint32_t point_count = 0u;
  uint32_t path_instr_count = 0u;
  tvg::TvgRect parsed_rect{};
  float outline_line_width = 0.0f;

  const auto parse_res = tvg::parseCommands(stream, *header_exp, [&](const tvg::TvgEvent& ev) {
    switch (ev.type) {
      case tvg::TvgEventType::CommandBegin:
        ++cmd_count;
        if (ev.command.type == tvg::TvgCommandType::OutlineFillPolygon) {
          outline_line_width = ev.command.line_width;
        }
        break;
      case tvg::TvgEventType::Rect:
        ++rect_count;
        parsed_rect = ev.rect;
        break;
      case tvg::TvgEventType::Point:
        ++point_count;
        break;
      case tvg::TvgEventType::PathInstruction:
        ++path_instr_count;
        break;
      default:
        break;
    }
  });

  ASSERT_TRUE(parse_res.has_value());
  EXPECT_EQ(cmd_count, 3u);
  EXPECT_EQ(rect_count, 1u);
  EXPECT_EQ(point_count, 3u);
  EXPECT_EQ(path_instr_count, 2u);
  EXPECT_FLOAT_EQ(parsed_rect.x, 40.0f / kTvgScaleDivisor);
  EXPECT_FLOAT_EQ(parsed_rect.y, 20.0f / kTvgScaleDivisor);
  EXPECT_FLOAT_EQ(parsed_rect.width, 80.0f / kTvgScaleDivisor);
  EXPECT_FLOAT_EQ(parsed_rect.height, 60.0f / kTvgScaleDivisor);
  EXPECT_FLOAT_EQ(outline_line_width, 8.0f / kTvgScaleDivisor);
}

TEST(AssetFormatsTest, TvgErrorHandling) {
  constexpr std::array<uint8_t, 4> bad_magic = {0x00u, 0x00u, 1u, 0u};
  EXPECT_EQ(tvg::parseHeader(bad_magic).error(), RefletError::InvalidArgument);

  constexpr std::array<uint8_t, 4> bad_version = {tvg::kMagic[0u], tvg::kMagic[1u], 99u, 0u};
  EXPECT_EQ(tvg::parseHeader(bad_version).error(), RefletError::Unsupported);
}
