if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  cmake_minimum_required(VERSION 3.22)
  project(RefletKitMedia LANGUAGES CXX)
  include(GNUInstallDirs)
  find_package(Reflet CONFIG REQUIRED)
endif()

reflet_add_kit(RefletKitMedia
  ALIAS Reflet::Kit::Media
  INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
  SOURCES
    reflet_kits/media/gif.cpp
  HEADERS
    reflet_kits/media/media_kit.h
    reflet_kits/media/gif.h
    reflet_kits/media/qoi.h
    reflet_kits/media/tvg.h
  DEPENDS
    Reflet::Graphics
)

if(COMMAND reflet_kit_register_summary_option AND DEFINED REFLET_ENABLE_GIF)
  reflet_kit_register_summary_option(RefletKitMedia REFLET_ENABLE_GIF "${REFLET_ENABLE_GIF}")
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  install(DIRECTORY reflet_kits
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    FILES_MATCHING PATTERN "*.h"
  )
endif()

if(COMMAND reflet_kit_register_tests)
  reflet_kit_register_tests(RefletKitMedia
    TARGET_NAME reflet_kit_media_tests
    CTEST_NAME RefletKitMediaTests
    SOURCES tests/test_asset_formats.cpp
  )
  if(REFLET_EMBED_DEFAULT_IMAGES)
    reflet_kit_register_tests(RefletKitMedia
      APPEND_TO reflet_kit_media_tests
      REQUIRES_TARGETS RefletImageData RefletMultiAtlasTestData
      SOURCES tests/test_images_and_animated_icons.cpp
      DEPENDS RefletImageData RefletMultiAtlasTestData
      COMPILE_DEFINITIONS REFLET_TEST_IMAGES_DIR="${PROJECT_SOURCE_DIR}/reflet_tests/resources/images"
    )
  endif()
endif()

if(COMMAND reflet_kit_register_benchmarks)
  reflet_kit_register_benchmarks(RefletKitMedia
    NAME gif
    RUNNER pipeline
    SOURCES benchmarks/bench_media_pipeline.cpp
    DEPENDS RefletImageData
  )
endif()
