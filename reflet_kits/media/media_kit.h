#pragma once

/// @file media_kit.h
/// @brief Umbrella header and kit descriptor for Reflet extra media formats (GIF, QOI, TinyVG).

#include <reflet_base/base/kit.h>
#include <reflet_kits/media/gif.h>
#include <reflet_kits/media/qoi.h>
#include <reflet_kits/media/tvg.h>

namespace reflet::kit {

  /// @brief Kit marker for Reflet's optional image and vector codec decoders.
  struct MediaKit {
    [[nodiscard]] static consteval KitInfo info() noexcept {
      return KitInfo{
          .name = "reflet.kit.media",
          .version = {1, 0, 0},
          .domain = "media",
      };
    }
  };

  static_assert(reflet::RefletKit<MediaKit>);

}  // namespace reflet::kit
