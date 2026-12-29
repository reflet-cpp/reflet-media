#include <reflet_tests/internal/test_framework.h>

#include <gtest/gtest.h>

#include <reflet_graphics/image/animated_image.h>
#include <reflet_graphics/canvas/canvas.h>
#include <reflet_kits/media/gif.h>
#include <reflet_images.h>
#include <test_multi_atlas_images.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>

using namespace reflet;
using namespace reflet::images;

namespace {

  std::string sourceImagePath(std::string_view relative) {
#if defined(REFLET_TEST_IMAGES_DIR)
    const auto utf8 = (std::filesystem::path(REFLET_TEST_IMAGES_DIR) / relative).lexically_normal().u8string();
#else
    const auto test_file = std::filesystem::path(__FILE__);
    const auto source_root = test_file.parent_path() / "../../..";
    const auto utf8 = (source_root / "reflet_tests" / "resources" / "images" / relative).lexically_normal().u8string();
#endif
    return {reinterpret_cast<const char*>(utf8.data()), utf8.size()};
  }

}  // namespace

// ---------------------------------------------------------------------------
// Compile-Time Invariants
// ---------------------------------------------------------------------------

static_assert(ImageRegistry::count() >= 10, "Expected at least 10 embedded image assets");
static_assert(ImageRegistry::find("icons/gear") != nullptr,
              "Should find 'icons/gear' at compile time");
static_assert(ImageRegistry::find("icons/gear")->atlas_id == 0, "Atlas ID should be 0");
static_assert(ImageRegistry::find("badges/star") != nullptr,
              "Should find 'badges/star' at compile time");
static_assert(ImageRegistry::find("animated/frame0") != nullptr,
              "Should find 'animated/frame0' at compile time");
static_assert(ImageRegistry::find("nonexistent") == nullptr,
              "Non-existent item must return nullptr");

// ---------------------------------------------------------------------------
// 1. Recursive Folder Grouping Tests
// ---------------------------------------------------------------------------

TEST(ImageRegistryTest, RecursiveFolderGrouping) {
  SCOPED_ZERO_ALLOC_GUARD();

  // Lookups via subfolder/name paths
  const auto gear = ImageRegistry::find("icons/gear");
  ASSERT_NE(gear, nullptr);
  EXPECT_EQ(gear->folder, "icons");
  EXPECT_EQ(gear->name, "gear");
  EXPECT_EQ(gear->filename, "gear.svg");
  EXPECT_FLOAT_EQ(gear->width, 24.0f);
  EXPECT_FLOAT_EQ(gear->height, 24.0f);
  EXPECT_TRUE(gear->file != nullptr && gear->file->valid());

  const auto star = ImageRegistry::find("badges/star");
  ASSERT_NE(star, nullptr);
  EXPECT_EQ(star->folder, "badges");
  EXPECT_EQ(star->name, "star");
  EXPECT_EQ(star->filename, "star.svg");
  EXPECT_FLOAT_EQ(star->width, 24.0f);
  EXPECT_FLOAT_EQ(star->height, 24.0f);
  EXPECT_TRUE(star->file != nullptr && star->file->valid());

  const auto play = ImageRegistry::find("icons/play");
  ASSERT_NE(play, nullptr);
  EXPECT_EQ(play->folder, "icons");
  EXPECT_EQ(play->name, "play");

  const auto pause = ImageRegistry::find("icons/pause");
  ASSERT_NE(pause, nullptr);
  EXPECT_EQ(pause->folder, "icons");
  EXPECT_EQ(pause->name, "pause");

  const auto folder = ImageRegistry::find("icons/folder");
  ASSERT_NE(folder, nullptr);
  EXPECT_EQ(folder->folder, "icons");
  EXPECT_EQ(folder->name, "folder");

  const auto frame0 = ImageRegistry::find("animated/frame0");
  ASSERT_NE(frame0, nullptr);
  EXPECT_EQ(frame0->folder, "animated");
  EXPECT_EQ(frame0->name, "frame0");

  // Query variations: with extension or bare name
  EXPECT_EQ(ImageRegistry::find("icons/gear.svg"), gear);
  EXPECT_EQ(ImageRegistry::find("badges/star.svg"), star);
  EXPECT_EQ(ImageRegistry::find("gear"), gear);
  EXPECT_EQ(ImageRegistry::find("star"), star);

  // Missing asset returns nullptr
  EXPECT_EQ(ImageRegistry::find("nonexistent/foo"), nullptr);
  EXPECT_EQ(ImageRegistry::find(""), nullptr);
}

TEST(ImageRegistryTest, ProductionSvgLoadsFromFileAndEmbeddedResource) {
  const auto gear = ImageRegistry::find("icons/gear");
  ASSERT_NE(gear, nullptr);
  ASSERT_NE(gear->file, nullptr);
  Svg from_file;
  Svg embedded;
  ASSERT_TRUE(from_file.loadFromFile(sourceImagePath("icons/gear.svg")));
  ASSERT_TRUE(embedded.load(gear->file->stringView()));
  EXPECT_EQ(from_file.size(), 3u);
  EXPECT_EQ(embedded.size(), from_file.size());
  EXPECT_EQ(from_file.viewBox(), Bounds(0, 0, 24, 24));
  EXPECT_EQ(embedded.viewBox(), from_file.viewBox());
}

// ---------------------------------------------------------------------------
// 2. Atlas Coordinate Mapping and Sub-Rectangle Bounds
// ---------------------------------------------------------------------------

TEST(ImageRegistryTest, AtlasCoordinateMappingAndSubRectangleBounds) {
  const auto all = ImageRegistry::all();
  ASSERT_GE(all.size(), 10u);

  for (const auto& entry : all) {
    EXPECT_GT(entry.width, 0.0f);
    EXPECT_GT(entry.height, 0.0f);
    EXPECT_GE(entry.atlas_x, 0.0f);
    EXPECT_GE(entry.atlas_y, 0.0f);

    // Bounded within POT atlas size
    EXPECT_LE(entry.atlas_x + entry.width, kAtlasWidth);
    EXPECT_LE(entry.atlas_y + entry.height, kAtlasHeight);

    // UVs properly normalized
    EXPECT_GE(entry.u0, 0.0f);
    EXPECT_GE(entry.v0, 0.0f);
    EXPECT_LE(entry.u1, 1.0f);
    EXPECT_LE(entry.v1, 1.0f);
    EXPECT_GT(entry.u1, entry.u0);
    EXPECT_GT(entry.v1, entry.v0);
  }

  // Ensure no sub-rectangles on the same atlas overlap
  for (std::size_t i = 0; i < all.size(); ++i) {
    for (std::size_t j = i + 1; j < all.size(); ++j) {
      if (all[i].atlas_id != all[j].atlas_id) {
        continue;
      }
      const Bounds rect_a(all[i].atlas_x, all[i].atlas_y, all[i].width, all[i].height);
      const Bounds rect_b(all[j].atlas_x, all[j].atlas_y, all[j].width, all[j].height);

      // Verify rectangles are disjoint (touching edges allowed with padding)
      const bool x_separated = (rect_a.right() <= rect_b.x) || (rect_b.right() <= rect_a.x);
      const bool y_separated = (rect_a.bottom() <= rect_b.y) || (rect_b.bottom() <= rect_a.y);
      EXPECT_TRUE(x_separated || y_separated)
          << "Atlas sprites '" << all[i].path << "' and '" << all[j].path << "' overlap!";
    }
  }
}

// ---------------------------------------------------------------------------
// 3. AnimatedImage Frame Switching, Looping, and Playback Control
// ---------------------------------------------------------------------------

TEST(AnimatedImageTest, FrameSwitchingLoopingAndPlayback) {
  AnimatedImage<4> anim;
  EXPECT_TRUE(anim.empty());
  EXPECT_EQ(anim.frameCount(), 0u);

  const auto f0 = ImageRegistry::find("animated/frame0");
  const auto f1 = ImageRegistry::find("animated/frame1");
  const auto f2 = ImageRegistry::find("animated/frame2");
  const auto f3 = ImageRegistry::find("animated/frame3");
  ASSERT_TRUE(f0 && f1 && f2 && f3);

  EXPECT_TRUE(anim.addFrame(*f0, 100));
  EXPECT_TRUE(anim.addFrame(*f1, 100));
  EXPECT_TRUE(anim.addFrame(*f2, 100));
  EXPECT_TRUE(anim.addFrame(*f3, 100));
  EXPECT_EQ(anim.frameCount(), 4u);
  EXPECT_EQ(anim.totalDurationMs(), 400);

  // Initial state
  EXPECT_EQ(anim.currentFrameIndex(), 0u);
  EXPECT_TRUE(anim.isPlaying());
  EXPECT_TRUE(anim.isLooping());
  EXPECT_FLOAT_EQ(anim.progress(), 0.0f);
  EXPECT_FLOAT_EQ(anim.frameProgress(), 0.0f);

  // Partial frame progress
  anim.update(50);
  EXPECT_EQ(anim.currentFrameIndex(), 0u);
  EXPECT_FLOAT_EQ(anim.frameProgress(), 0.5f);
  EXPECT_FLOAT_EQ(anim.progress(), 50.0f / 400.0f);

  // Step into frame 1
  anim.update(50);
  EXPECT_EQ(anim.currentFrameIndex(), 1u);
  EXPECT_FLOAT_EQ(anim.frameProgress(), 0.0f);

  // Advance through frames 2 and 3
  anim.update(100);
  EXPECT_EQ(anim.currentFrameIndex(), 2u);

  anim.update(100);
  EXPECT_EQ(anim.currentFrameIndex(), 3u);

  // Loop back around to frame 0
  anim.update(100);
  EXPECT_EQ(anim.currentFrameIndex(), 0u);

  // Disable looping and reach the end
  anim.loop(false);
  EXPECT_FALSE(anim.isLooping());
  anim.update(400);
  EXPECT_EQ(anim.currentFrameIndex(), 3u);
  EXPECT_FALSE(anim.isPlaying());

  // Playback controls
  anim.play();
  EXPECT_TRUE(anim.isPlaying());
  anim.pause();
  EXPECT_FALSE(anim.isPlaying());
  anim.update(100);
  EXPECT_EQ(anim.currentFrameIndex(), 3u); // Does not advance while paused

  anim.stop();
  EXPECT_EQ(anim.currentFrameIndex(), 0u);
  EXPECT_FALSE(anim.isPlaying());
  EXPECT_FLOAT_EQ(anim.progress(), 0.0f);
}

TEST(AnimatedImageTest, VectorInterpolationAndMorphing) {
  AnimatedImage<4> anim;

  DefaultPath p0;
  p0.moveTo(0.0f, 0.0f);
  p0.lineTo(10.0f, 10.0f);

  DefaultPath p1;
  p1.moveTo(0.0f, 0.0f);
  p1.lineTo(20.0f, 30.0f);

  EXPECT_TRUE(anim.addVectorKeyframe(1.0f, 0.0f, 0.0f, 100, Color(255, 0, 0, 255), p0));
  EXPECT_TRUE(anim.addVectorKeyframe(2.0f, 3.14159f, 10.0f, 100, Color(0, 255, 0, 255), p1));
  EXPECT_TRUE(anim.isVectorAnimation());

  // t = 0
  EXPECT_FLOAT_EQ(anim.interpolatedScale(), 1.0f);
  EXPECT_FLOAT_EQ(anim.interpolatedRotation(), 0.0f);
  EXPECT_FLOAT_EQ(anim.interpolatedDashOffset(), 0.0f);
  EXPECT_EQ(anim.interpolatedTint().r(), 255);
  EXPECT_EQ(anim.interpolatedTint().g(), 0);

  // t = 50ms (halfway)
  anim.update(50);
  EXPECT_NEAR(anim.interpolatedScale(), 1.5f, 1e-4f);
  EXPECT_NEAR(anim.interpolatedRotation(), 3.14159f * 0.5f, 1e-4f);
  EXPECT_NEAR(anim.interpolatedDashOffset(), 5.0f, 1e-4f);

  // Interpolated path command point
  const auto morphed = anim.interpolatedPath();
  ASSERT_EQ(morphed.size(), 2u);
  EXPECT_NEAR(morphed.command(1).p0.x, 15.0f, 1e-4f);
  EXPECT_NEAR(morphed.command(1).p0.y, 20.0f, 1e-4f);
}

// ---------------------------------------------------------------------------
// 4. Zero Heap Allocations in Render Loop
// ---------------------------------------------------------------------------

TEST(ImageAndAnimationZeroAllocTest, ZeroAllocInUpdateAndDraw) {
  AnimatedImage<4> anim;
  const auto gear = ImageRegistry::find("icons/gear");
  const auto play = ImageRegistry::find("icons/play");
  ASSERT_TRUE(gear && play);

  anim.addFrame(*gear, 50);
  anim.addFrame(*play, 50);

  Canvas canvas;
  // Warm up lazy CanvasSpriteStorage outside the zero-alloc steady-state guard.
  canvas.image(gear, Bounds(0.0f, 0.0f, 1.0f, 1.0f));

  {
    SCOPED_ZERO_ALLOC_GUARD();

    // Constant-time compile-indexed lookups
    const auto item1 = ImageRegistry::find("icons/gear");
    const auto item2 = ImageRegistry::find("badges/star");
    EXPECT_NE(item1, nullptr);
    EXPECT_NE(item2, nullptr);

    // Animation update and property queries
    anim.update(16);
    const auto& frame = anim.currentFrame();
    (void)frame;
    const float prog = anim.progress();
    (void)prog;
    const float scale = anim.interpolatedScale();
    (void)scale;

    // Fluent Canvas drawing operations
    canvas.image(item1, Bounds(10.0f, 10.0f, 32.0f, 32.0f));
    canvas.image(item2, Bounds(50.0f, 10.0f, 32.0f, 32.0f));
    canvas.animatedImage(anim, Bounds(100.0f, 10.0f, 32.0f, 32.0f));

    // Rounded images and circular avatars with CornerRadii
    canvas.roundedImage(item1, Bounds(150.0f, 10.0f, 40.0f, 40.0f), 8.0f);
    canvas.roundedImage(item2, Bounds(200.0f, 10.0f, 40.0f, 40.0f),
                        CornerRadii(12.0f, 12.0f, 0.0f, 0.0f));
    canvas.circleImage(item1, Point(270.0f, 30.0f), 20.0f);
  }

  EXPECT_GT(canvas.instanceCount(), 0u);
}

// ---------------------------------------------------------------------------
// 5. Multi-Atlas Auto-Sizing and Overflow Spilling Tests
// ---------------------------------------------------------------------------

TEST(MultiAtlasTest, AutoSizingMetadata) {
  // Main ImageRegistry automatically sized to optimal POT dimension (128x128 for 11 items)
  EXPECT_EQ(ImageRegistry::atlasCount(), 1u);
  EXPECT_EQ(ImageRegistry::maxAtlasSize(), 2048u);
  EXPECT_FLOAT_EQ(ImageRegistry::atlasWidth(), 128.0f);
  EXPECT_FLOAT_EQ(ImageRegistry::atlasHeight(), 128.0f);
  EXPECT_FLOAT_EQ(ImageRegistry::atlasWidth(0), 128.0f);
  EXPECT_FLOAT_EQ(ImageRegistry::atlasHeight(0), 128.0f);
}

TEST(MultiAtlasTest, OverflowSpillingAcrossAtlases) {
  using TestRegistry = reflet::test_atlas::ImageRegistry;

  // The test atlas was configured with MAX_ATLAS_SIZE = 64
  // With 11 items of 24x24 (+2 padding = 26x26), each 64x64 atlas fits at most 2x2 = 4 items.
  // Hence 11 items must cleanly spill across 3 distinct atlases (atlas_id 0, 1, 2).
  EXPECT_EQ(TestRegistry::maxAtlasSize(), 64u);
  EXPECT_EQ(TestRegistry::atlasCount(), 3u);
  EXPECT_FLOAT_EQ(TestRegistry::atlasWidth(0), 64.0f);
  EXPECT_FLOAT_EQ(TestRegistry::atlasHeight(0), 64.0f);

  const auto all = TestRegistry::all();
  ASSERT_EQ(all.size(), 11u);

  bool has_atlas_0 = false;
  bool has_atlas_1 = false;
  bool has_atlas_2 = false;

  for (const auto& entry : all) {
    EXPECT_LT(entry.atlas_id, TestRegistry::atlasCount());
    if (entry.atlas_id == 0)
      has_atlas_0 = true;
    if (entry.atlas_id == 1)
      has_atlas_1 = true;
    if (entry.atlas_id == 2)
      has_atlas_2 = true;

    // Dimensions bounded within 64x64
    EXPECT_LE(entry.atlas_x + entry.width, 64.0f);
    EXPECT_LE(entry.atlas_y + entry.height, 64.0f);

    // UVs normalized in [0, 1]
    EXPECT_GE(entry.u0, 0.0f);
    EXPECT_GE(entry.v0, 0.0f);
    EXPECT_LE(entry.u1, 1.0f);
    EXPECT_LE(entry.v1, 1.0f);
    EXPECT_GT(entry.u1, entry.u0);
    EXPECT_GT(entry.v1, entry.v0);
  }

  EXPECT_TRUE(has_atlas_0);
  EXPECT_TRUE(has_atlas_1);
  EXPECT_TRUE(has_atlas_2);

  // Ensure sprites on each individual atlas do not overlap
  for (std::size_t i = 0; i < all.size(); ++i) {
    for (std::size_t j = i + 1; j < all.size(); ++j) {
      if (all[i].atlas_id != all[j].atlas_id) {
        continue;
      }
      const Bounds rect_a(all[i].atlas_x, all[i].atlas_y, all[i].width, all[i].height);
      const Bounds rect_b(all[j].atlas_x, all[j].atlas_y, all[j].width, all[j].height);
      const bool x_separated = (rect_a.right() <= rect_b.x) || (rect_b.right() <= rect_a.x);
      const bool y_separated = (rect_a.bottom() <= rect_b.y) || (rect_b.bottom() <= rect_a.y);
      EXPECT_TRUE(x_separated || y_separated)
          << "Atlas sprites '" << all[i].path << "' and '" << all[j].path << "' overlap on atlas "
          << all[i].atlas_id;
    }
  }
}

// ---------------------------------------------------------------------------
// 6. GIF Decoder: Loading, Frame Delays, Looping, and Stepping
// ---------------------------------------------------------------------------

TEST(GifDecoderTest, LoadFromEmbeddedAsset) {
  const auto spinner = ImageRegistry::find("animated/spinner");
  ASSERT_NE(spinner, nullptr);
  ASSERT_NE(spinner->file, nullptr);
  EXPECT_TRUE(spinner->file->valid());

  GifAnimation<64> gif;
  EXPECT_TRUE(gif.empty());
  EXPECT_EQ(gif.frameCount(), 0u);

  EXPECT_TRUE(gif.loadFromEmbedded(*spinner->file));
  EXPECT_FALSE(gif.empty());
  EXPECT_EQ(gif.frameCount(), 4u);
  EXPECT_EQ(gif.width(), 24u);
  EXPECT_EQ(gif.height(), 24u);
  EXPECT_EQ(gif.loopCount(), 0); // infinite
  EXPECT_TRUE(gif.isLooping());
  EXPECT_TRUE(gif.isPlaying());
  EXPECT_EQ(gif.totalDurationMs(), 320); // 4 * 80ms

  // Verify frame details
  for (std::size_t i = 0; i < gif.frameCount(); ++i) {
    const auto& f = gif.frame(i);
    EXPECT_EQ(f.delay_ms, 80);
    EXPECT_EQ(f.duration, 80);
    EXPECT_EQ(f.width, 24u);
    EXPECT_EQ(f.height, 24u);
    EXPECT_FALSE(f.rgba.empty());
    EXPECT_EQ(f.rgba.size(), 24u * 24u * 4u);
  }

  // Current frame initial
  EXPECT_EQ(gif.currentFrameIndex(), 0u);
  EXPECT_FLOAT_EQ(gif.progress(), 0.0f);
  EXPECT_FLOAT_EQ(gif.frameProgress(), 0.0f);

  // Partial step within frame 0
  gif.update(40);
  EXPECT_EQ(gif.currentFrameIndex(), 0u);
  EXPECT_FLOAT_EQ(gif.frameProgress(), 0.5f);
  EXPECT_FLOAT_EQ(gif.progress(), 40.0f / 320.0f);

  // Step into frame 1
  gif.update(40);
  EXPECT_EQ(gif.currentFrameIndex(), 1u);
  EXPECT_FLOAT_EQ(gif.frameProgress(), 0.0f);

  // Advance through frames 2 and 3
  gif.update(80);
  EXPECT_EQ(gif.currentFrameIndex(), 2u);
  gif.update(80);
  EXPECT_EQ(gif.currentFrameIndex(), 3u);

  // Wrap around back to frame 0
  gif.update(80);
  EXPECT_EQ(gif.currentFrameIndex(), 0u);

  // Playback control: pause and play
  gif.pause();
  EXPECT_FALSE(gif.isPlaying());
  gif.update(80);
  EXPECT_EQ(gif.currentFrameIndex(), 0u); // Does not advance while paused

  gif.play();
  EXPECT_TRUE(gif.isPlaying());

  // Non-looping behavior: stops at final frame
  gif.loop(false);
  EXPECT_FALSE(gif.isLooping());
  gif.update(320);
  EXPECT_EQ(gif.currentFrameIndex(), 3u);
  EXPECT_FALSE(gif.isPlaying());

  // Stop resets to frame 0
  gif.stop();
  EXPECT_EQ(gif.currentFrameIndex(), 0u);
  EXPECT_FALSE(gif.isPlaying());
  EXPECT_FLOAT_EQ(gif.progress(), 0.0f);
}

TEST(GifDecoderTest, LoadFromMemorySpan) {
  const auto spinner = ImageRegistry::find("animated/spinner");
  ASSERT_NE(spinner, nullptr);
  ASSERT_NE(spinner->file, nullptr);

  GifAnimation<16> gif;
  EXPECT_TRUE(gif.loadFromMemory(spinner->file->bytes()));
  EXPECT_EQ(gif.frameCount(), 4u);
  EXPECT_EQ(gif.width(), 24u);
  EXPECT_EQ(gif.height(), 24u);

  // Copy and move constructors
  GifAnimation<16> copy(gif);
  EXPECT_EQ(copy.frameCount(), 4u);
  EXPECT_EQ(copy.width(), 24u);
  EXPECT_EQ(copy.height(), 24u);
  EXPECT_EQ(copy.frame(0).rgba.size(), 24u * 24u * 4u);

  GifAnimation<16> moved(std::move(copy));
  EXPECT_EQ(moved.frameCount(), 4u);
  EXPECT_EQ(moved.width(), 24u);

  // Invalid data rejection
  GifAnimation<16> bad;
  const uint8_t junk[] = { 0x01, 0x02, 0x03, 0x04 };
  EXPECT_FALSE(bad.loadFromMemory(junk));
  EXPECT_TRUE(bad.empty());
}

TEST(GifDecoderTest, FileAndEmbeddedPlaybackProduceTheSamePixels) {
  const auto spinner = ImageRegistry::find("animated/spinner");
  ASSERT_NE(spinner, nullptr);
  ASSERT_NE(spinner->file, nullptr);

  GifAnimation<16> file;
  GifAnimation<16> embedded;
  ASSERT_TRUE(file.loadFromFile(sourceImagePath("animated/spinner.gif")));
  ASSERT_TRUE(embedded.loadFromEmbedded(*spinner->file));

  constexpr std::array<std::array<uint8_t, 4>, 4> kFrameColors{{
      {255, 0, 0, 255},
      {0, 255, 0, 255},
      {0, 0, 255, 255},
      {255, 255, 0, 255},
  }};
  ASSERT_EQ(file.frameCount(), kFrameColors.size());
  ASSERT_EQ(embedded.frameCount(), kFrameColors.size());
  constexpr std::array<uint8_t, 4> kTransparent{};
  constexpr std::size_t kCenterOffset = (12 * 24 + 12) * 4;
  for (const auto& color : kFrameColors) {
    const auto& file_frame = file.currentFrame();
    const auto& embedded_frame = embedded.currentFrame();
    ASSERT_EQ(file_frame.rgba.size(), 24u * 24u * 4u);
    EXPECT_TRUE(std::ranges::equal(file_frame.rgba, embedded_frame.rgba));
    EXPECT_TRUE(std::ranges::equal(file_frame.rgba.first(4), kTransparent));
    EXPECT_TRUE(std::ranges::equal(file_frame.rgba.subspan(kCenterOffset, 4), color));
    file.update(file_frame.delay_ms);
    embedded.update(embedded_frame.delay_ms);
  }
}

// ---------------------------------------------------------------------------
// 7. Rounded GIF and Image Rendering via Canvas
// ---------------------------------------------------------------------------

TEST(GifDecoderTest, RoundedGifAndImageRendering) {
  const auto spinner = ImageRegistry::find("animated/spinner");
  ASSERT_NE(spinner, nullptr);
  ASSERT_NE(spinner->file, nullptr);

  GifAnimation<32> gif;
  ASSERT_TRUE(gif.loadFromEmbedded(*spinner->file));

  Canvas canvas;
  // Test fluent Canvas drawing of GifAnimation and AnimatedImage
  canvas.animatedImage(gif, Bounds(10.0f, 10.0f, 48.0f, 48.0f));
  canvas.roundedImage(gif, Bounds(70.0f, 10.0f, 48.0f, 48.0f), 8.0f);
  canvas.roundedImage(gif, Bounds(130.0f, 10.0f, 48.0f, 48.0f),
                      CornerRadii(12.0f, 12.0f, 0.0f, 0.0f));
  canvas.circleImage(gif, Point(210.0f, 34.0f), 24.0f);
  canvas.image(gif, Bounds(250.0f, 10.0f, 48.0f, 48.0f));

  EXPECT_GT(canvas.instanceCount(), 0u);
}

// ---------------------------------------------------------------------------
// 8. Zero Heap Allocations on GIF Playback and Draw Path
// ---------------------------------------------------------------------------

TEST(GifDecoderTest, ScopedZeroAllocGuardOnPlaybackAndDraw) {
  const auto spinner = ImageRegistry::find("animated/spinner");
  ASSERT_NE(spinner, nullptr);
  ASSERT_NE(spinner->file, nullptr);

  GifAnimation<64> gif;
  ASSERT_TRUE(gif.loadFromEmbedded(*spinner->file));

  Canvas canvas;
  // Warm up lazy CanvasSpriteStorage outside the zero-alloc steady-state guard.
  canvas.animatedImage(gif, Bounds(0.0f, 0.0f, 1.0f, 1.0f));

  {
    SCOPED_ZERO_ALLOC_GUARD();

    // Hot-path update and query operations must perform ZERO heap allocations
    gif.update(16);
    const auto& frame = gif.currentFrame();
    (void)frame;
    const auto region = gif.currentFrameRegion();
    (void)region;
    const float progress = gif.progress();
    (void)progress;

    // Hot-path Canvas drawing operations must perform ZERO heap allocations
    canvas.animatedImage(gif, Bounds(10.0f, 10.0f, 32.0f, 32.0f));
    canvas.roundedImage(gif, Bounds(50.0f, 10.0f, 32.0f, 32.0f), 8.0f);
    canvas.roundedImage(gif, Bounds(90.0f, 10.0f, 32.0f, 32.0f),
                        CornerRadii(6.0f, 6.0f, 0.0f, 0.0f));
    canvas.circleImage(gif, Point(150.0f, 26.0f), 16.0f);
  }

  EXPECT_GT(canvas.instanceCount(), 0u);
}

TEST(GifDecoderTest, SeekPauseStandaloneAtlasIdAndTextureVersionU04) {
  const auto spinner = ImageRegistry::find("animated/spinner");
  ASSERT_NE(spinner, nullptr);
  ASSERT_NE(spinner->file, nullptr);

  GifAnimation<16> gif;
  ASSERT_TRUE(gif.loadFromRegistry(spinner));
  ASSERT_GE(gif.frameCount(), 4u);

  // Registry load must retain the unambiguous standalone texture sentinel & full UVs.
  for (std::size_t i = 0; i < gif.frameCount(); ++i) {
    const ImageRegion& reg = gif.frame(i).region;
    EXPECT_EQ(reg.atlas_id, GifAnimation<16>::kStandaloneTextureAtlasId);
    EXPECT_FLOAT_EQ(reg.u0, 0.0f);
    EXPECT_FLOAT_EQ(reg.v0, 0.0f);
    EXPECT_FLOAT_EQ(reg.u1, 1.0f);
    EXPECT_FLOAT_EQ(reg.v1, 1.0f);
  }

  // seek() must clamp bounds, preserve paused state, and allocate zero heap memory.
  gif.pause();
  const uint64_t ver_initial = gif.textureVersion();
  {
    SCOPED_ZERO_ALLOC_GUARD();
    gif.seek(2u);
    EXPECT_EQ(gif.currentFrameIndex(), 2u);
    EXPECT_FALSE(gif.isPlaying());

    gif.seek(999u);
    EXPECT_EQ(gif.currentFrameIndex(), gif.frameCount() - 1u);
    EXPECT_FALSE(gif.isPlaying());

    gif.seek(0u);
    EXPECT_EQ(gif.currentFrameIndex(), 0u);
    EXPECT_FALSE(gif.isPlaying());
  }

  // Playing state must also be preserved across seek().
  gif.play();
  gif.seek(1u);
  EXPECT_EQ(gif.currentFrameIndex(), 1u);
  EXPECT_TRUE(gif.isPlaying());
  EXPECT_EQ(gif.textureVersion(), ver_initial);
}
