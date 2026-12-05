# Achtung, die Kurve!  -  build with CMake:
#   desktop (macOS, Linux, Windows):  cmake -B build && cmake --build build
#   Nintendo Switch (devkitPro):      cmake -B build-switch -DPLATFORM=SWITCH && cmake --build build-switch
#   PS Vita (VitaSDK, VITASDK set):   cmake -B build-vita -DPLATFORM=VITA && cmake --build build-vita
#                                     -> build-vita/AchtungDieKurve.vpk
#   Android: Gradle project in android/
cmake_minimum_required(VERSION 3.13)

set(PLATFORM "DESKTOP" CACHE STRING "DESKTOP (macOS, Linux, Windows), SWITCH or VITA (Android is detected from the NDK toolchain)")
set_property(CACHE PLATFORM PROPERTY STRINGS DESKTOP SWITCH VITA)
string(TOUPPER "${PLATFORM}" PLATFORM_UC)

# The console toolchains must be chosen before project()
if(PLATFORM_UC STREQUAL "SWITCH" AND NOT CMAKE_TOOLCHAIN_FILE AND DEFINED ENV{DEVKITPRO})
  set(CMAKE_TOOLCHAIN_FILE "$ENV{DEVKITPRO}/cmake/Switch.cmake" CACHE FILEPATH "devkitPro Switch toolchain")
endif()
if(PLATFORM_UC STREQUAL "VITA" AND NOT CMAKE_TOOLCHAIN_FILE)
  if(NOT DEFINED ENV{VITASDK})
    message(FATAL_ERROR "PLATFORM=VITA needs the VITASDK environment variable (e.g. export VITASDK=/usr/local/vitasdk)")
  endif()
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE FILEPATH "VitaSDK toolchain")
endif()

project(AchtungDieKurve VERSION 1.4.0 LANGUAGES C CXX)
add_compile_definitions(GAME_VERSION="${PROJECT_VERSION}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Android only: the SDL2 and SDL2_ttf source trees (set by Gradle, see android/)
set(SDL2_SOURCE_DIR "" CACHE PATH "SDL2 source tree (Android)")
set(SDL2_TTF_SOURCE_DIR "" CACHE PATH "SDL2_ttf source tree (Android)")

# the game's source files
set(SOURCES
  src/main.cpp src/layout.cpp src/game.cpp src/background.cpp src/cpu.cpp src/input.cpp
  src/text.cpp src/render.cpp src/coin.cpp src/audio.cpp src/explosion.cpp)
include_directories(${CMAKE_SOURCE_DIR}/src)
# the font: text is drawn with SDL2_ttf from romfs/font.ttf (DejaVu Sans Bold, see romfs/FONT-LICENSE.txt)
set(FONT_FILE ${CMAKE_SOURCE_DIR}/romfs/font.ttf)
set(FONT_LICENSE ${CMAKE_SOURCE_DIR}/romfs/FONT-LICENSE.txt)

if(PLATFORM_UC STREQUAL "VITA")
  # PS Vita: VitaSDK's toolchain defines __vita__ and links with -Wl,-q. SDL2 + SDL2_ttf (and freetype etc.)
  # come preinstalled with VitaSDK (image vitasdk/vitasdk) via pkg-config and are linked statically. The game
  # draws natively at 960x544 through vitaGL (OpenGL ES), which needs libshacccg.suprx on the console.
  if(NOT VITA)
    message(FATAL_ERROR "PLATFORM=VITA but its toolchain is not active (delete the build folder and configure again)")
  endif()
  include("${VITASDK}/share/vita.cmake" REQUIRED)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL REQUIRED SDL2_ttf sdl2)
  add_executable(achtung ${SOURCES})
  target_compile_options(achtung PRIVATE -Wall -O2 ${SDL_STATIC_CFLAGS_OTHER})
  target_include_directories(achtung PRIVATE ${SDL_STATIC_INCLUDE_DIRS})
  target_link_libraries(achtung PRIVATE ${SDL_STATIC_LDFLAGS})
  # VitaSDK's SDL2 is built with vitaGL, whose libvitashark calls into SceShaccCgExt (needs taiHEN); SDL2's
  # pkg-config file does not list them, so link them after the SDL libraries (static link order matters), as
  # SpaceTaxiMayhem does. ScePower: the game raises the CPU / GPU clocks (the CPU opponents think a lot).
  # (All of these come preinstalled with VitaSDK.)
  target_link_libraries(achtung PRIVATE SceShaccCgExt taihen_stub SceShaccCg_stub ScePower_stub)

  # VPK version is ##.## : 1.4.0 -> "01.40"
  math(EXPR _vmin "${PROJECT_VERSION_MINOR} * 10 + ${PROJECT_VERSION_PATCH}")
  set(_vmaj "${PROJECT_VERSION_MAJOR}")
  if(_vmaj LESS 10)
    set(_vmaj "0${_vmaj}")
  endif()
  if(_vmin LESS 10)
    set(_vmin "0${_vmin}")
  endif()
  set(VITA_APP_VERSION "${_vmaj}.${_vmin}")
  set(VITA_TITLEID "ACHT00001")   # 4 letters + 5 digits, unique per homebrew

  # Files packed into the .vpk: the LiveArea graphics (8-bit indexed PNGs) and the font, which the game
  # reads from app0:/font.ttf
  set(VITA_SYS ${CMAKE_SOURCE_DIR}/vita/sce_sys)
  vita_create_self(eboot.bin achtung)
  vita_create_vpk(AchtungDieKurve.vpk ${VITA_TITLEID} eboot.bin
    VERSION ${VITA_APP_VERSION}
    NAME "Achtung, die Kurve!"
    FILE ${VITA_SYS}/icon0.png sce_sys/icon0.png
         ${VITA_SYS}/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
         ${VITA_SYS}/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
         ${VITA_SYS}/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
         ${FONT_FILE} font.ttf
         ${FONT_LICENSE} FONT-LICENSE.txt)
elseif(PLATFORM_UC STREQUAL "SWITCH")
  # Configure with the devkitPro toolchain, e.g.
  #   cmake -B build-switch -DPLATFORM=SWITCH -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET SDL2_ttf sdl2)
  add_executable(achtung ${SOURCES})
  target_compile_definitions(achtung PRIVATE __SWITCH__)
  target_compile_options(achtung PRIVATE -Wall -O2 -ffunction-sections)
  target_link_libraries(achtung PRIVATE PkgConfig::SDL2)
  # the font goes into the .nro's romfs (read as romfs:/font.ttf)
  file(REMOVE_RECURSE ${CMAKE_BINARY_DIR}/romfs)
  file(COPY ${FONT_FILE} ${FONT_LICENSE} DESTINATION ${CMAKE_BINARY_DIR}/romfs)
  nx_generate_nacp(achtung.nacp NAME "Achtung, die Kurve!" AUTHOR "rsn8887" VERSION ${PROJECT_VERSION})
  nx_create_nro(achtung NACP achtung.nacp ICON ${CMAKE_SOURCE_DIR}/icon/icon_switch.jpg ROMFS ${CMAKE_BINARY_DIR}/romfs)
elseif(ANDROID)
  # Android: configured by Gradle (see android/), which passes the SDL2 and SDL2_ttf source trees. SDL's Java
  # activity loads libSDL2.so and the game, libmain.so; SDL2_ttf (with its bundled FreeType) is linked in statically.
  # romfs/ is packed into the APK by Gradle as its assets (font.ttf), and read through SDL (SDL_RWFromFile reads APK assets).
  if(NOT EXISTS "${SDL2_SOURCE_DIR}/CMakeLists.txt" OR NOT EXISTS "${SDL2_TTF_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Android: set SDL2_SOURCE_DIR and SDL2_TTF_SOURCE_DIR to the SDL2 and SDL2_ttf source trees")
  endif()
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)
  add_subdirectory(${SDL2_SOURCE_DIR} ${CMAKE_BINARY_DIR}/SDL2)
  # SDL2_ttf is built static, so it looks for the static SDL2 target: point it at the shared one
  if(NOT TARGET SDL2::SDL2-static)
    add_library(SDL2::SDL2-static ALIAS SDL2)
  endif()
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  set(SDL2TTF_VENDORED ON CACHE BOOL "" FORCE)
  set(SDL2TTF_SAMPLES OFF CACHE BOOL "" FORCE)
  set(SDL2TTF_INSTALL OFF CACHE BOOL "" FORCE)
  add_subdirectory(${SDL2_TTF_SOURCE_DIR} ${CMAKE_BINARY_DIR}/SDL2_ttf EXCLUDE_FROM_ALL)
  add_library(main SHARED ${SOURCES})
  target_compile_options(main PRIVATE -Wall -Wextra -O2)
  target_link_libraries(main PRIVATE SDL2::SDL2 SDL2_ttf)
  find_library(ANDROID_LOG log)
  if(ANDROID_LOG)
    target_link_libraries(main PRIVATE ${ANDROID_LOG})
  endif()
else()
  find_package(Threads REQUIRED)
  set(GAME_LIBS "")
  find_package(SDL2 REQUIRED)
  if(TARGET SDL2::SDL2)
    list(APPEND GAME_LIBS $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main> SDL2::SDL2)
  else()
    list(APPEND GAME_INCLUDES ${SDL2_INCLUDE_DIRS})
    list(APPEND GAME_LIBS ${SDL2_LIBRARIES})
  endif()
  find_package(SDL2_ttf CONFIG QUIET)
  if(TARGET SDL2_ttf::SDL2_ttf)
    list(APPEND GAME_LIBS SDL2_ttf::SDL2_ttf)
  elseif(TARGET SDL2_ttf::SDL2_ttf-static)
    list(APPEND GAME_LIBS SDL2_ttf::SDL2_ttf-static)
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2TTF REQUIRED IMPORTED_TARGET SDL2_ttf)
    list(APPEND GAME_LIBS PkgConfig::SDL2TTF)
  endif()

  if(APPLE)
    # macOS: the game is an app bundle (AchtungDieKurve.app) with its icon and the font in Contents/Resources
    set(ICNS ${CMAKE_SOURCE_DIR}/icon/Achtung.icns)
    set_source_files_properties(${ICNS} ${FONT_FILE} ${FONT_LICENSE} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    add_executable(achtung MACOSX_BUNDLE ${SOURCES} ${ICNS} ${FONT_FILE} ${FONT_LICENSE})
    set_target_properties(achtung PROPERTIES
      OUTPUT_NAME AchtungDieKurve
      MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/cmake/Info.plist.in
      MACOSX_BUNDLE_BUNDLE_NAME "Achtung, die Kurve!"
      MACOSX_BUNDLE_GUI_IDENTIFIER com.rsn8887.achtung
      MACOSX_BUNDLE_ICON_FILE Achtung.icns
      MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
      MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
      MACOSX_BUNDLE_COPYRIGHT "rsn8887")
    # room in the header so make_dmg.sh can point the library references into the app
    target_link_options(achtung PRIVATE -Wl,-headerpad_max_install_names)
  else()
    add_executable(achtung ${SOURCES})
    # the game looks for font.ttf next to its executable: copy it there after every build
    add_custom_command(TARGET achtung POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${FONT_FILE} ${FONT_LICENSE} $<TARGET_FILE_DIR:achtung>
      COMMENT "Copying font.ttf next to the game")
  endif()
  target_link_libraries(achtung PRIVATE Threads::Threads ${GAME_LIBS})
  if(GAME_INCLUDES)
    target_include_directories(achtung PRIVATE ${GAME_INCLUDES})
  endif()
  if(MSVC)
    target_compile_options(achtung PRIVATE /W3 /D_USE_MATH_DEFINES)
  else()
    target_compile_options(achtung PRIVATE -Wall -Wextra -O2)
  endif()
  if(WIN32)
    set_target_properties(achtung PROPERTIES WIN32_EXECUTABLE ON)
  endif()
endif()
