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

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  install(DIRECTORY reflet_kits
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    FILES_MATCHING PATTERN "*.h"
  )
endif()
