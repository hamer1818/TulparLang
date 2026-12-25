# TulparLang - Programming Language (Modern C++17 + LLVM Backend)
# Supported platforms: Linux, macOS, Windows (native MSVC support)
# Minimum CMake version
cmake_minimum_required(VERSION 3.14)

# Project name and version - Now using modern C++17
# This is the NEXT (unreleased) version; dev builds report "<version>-dev".
# Keep it >= the latest git tag (currently v3.10.0) so `tulpar --version` and
# `tulpar update --check` never report a dev build as older than the last
# release. Bump here when cutting a release; CI overrides via -DTULPAR_VERSION.
project(TulparLang VERSION 3.13.1 LANGUAGES C CXX)

# C++17 Standard (required for std::variant, std::optional, std::unique_ptr)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ============================================
# Embed Standard Libraries (lib/*.tpr)
# ============================================
include(${CMAKE_SOURCE_DIR}/cmake/EmbedLibraries.cmake)

# ============================================
# LLVM is REQUIRED for TulparLang 2.x
# ============================================
# Add cmake directory to module path for FindLLVM.cmake
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

# LLVM (especially MSYS2/mingw builds) imports targets like ZLIB::ZLIB and
# LibXml2::LibXml2. Find them up-front so the imported targets exist before
# LLVMConfig.cmake references them. Quiet/optional so MSVC builds still work.
find_package(ZLIB QUIET)
find_package(LibXml2 QUIET)
find_package(zstd QUIET)

# Try CONFIG mode first (preferred), fallback to MODULE mode
find_package(LLVM CONFIG QUIET)
if(NOT LLVM_FOUND)
    message(STATUS "LLVM CONFIG mode failed, trying MODULE mode with FindLLVM.cmake...")
    find_package(LLVM REQUIRED)
endif()

# CAPRAZ DERLEME (Windows): MSYS2'nin include/ dizini LLVM basliklarini mingw
# CRT basliklariyla ayni yerde tutuyor; oldugu gibi -I'ya konunca capraz
# derleyicinin kendi CRT basliklariyla cakisiyor (redefinition of 'wcstod').
# cmake/toolchain-mingw64.cmake yalniz llvm/ + llvm-c/ iceren ince bir dizin
# hazirlar ve burada devreye girer. Yerel (capraz olmayan) derlemede bu
# degisken bos, davranis ayni.
if(TULPAR_WIN_LLVM_INCLUDE AND EXISTS "${TULPAR_WIN_LLVM_INCLUDE}")
    set(LLVM_INCLUDE_DIRS "${TULPAR_WIN_LLVM_INCLUDE}")
    message(STATUS "LLVM basliklari ince dizinden: ${LLVM_INCLUDE_DIRS}")
    # Ithal hedefler (ZLIB::ZLIB, LibXml2::LibXml2, OpenSSL::*, zstd) kendi
    # INTERFACE include'lariyla ayni TAM dizini geri getiriyor — ustelik
    # `-isystem` olarak, yani CRT basliklarini ikinci kez. Hepsini ince dizine
    # cevir. Fonksiyon, OpenSSL find'indan SONRA da cagrilir (asagida).
    function(tulpar_win_slim_includes)
        foreach(_t ZLIB::ZLIB LibXml2::LibXml2 OpenSSL::SSL OpenSSL::Crypto
                   zstd::libzstd_shared zstd::libzstd_static)
            if(TARGET ${_t})
                set_target_properties(${_t} PROPERTIES
                    INTERFACE_INCLUDE_DIRECTORIES "${TULPAR_WIN_LLVM_INCLUDE}")
            endif()
        endforeach()
    endfunction()
    tulpar_win_slim_includes()
endif()

message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "LLVM_DIR: ${LLVM_DIR}")
message(STATUS "LLVM_INCLUDE_DIRS: ${LLVM_INCLUDE_DIRS}")
message(STATUS "LLVM_LIBRARY_DIRS: ${LLVM_LIBRARY_DIRS}")

# Expose LLVM major version to C++ so codegen can pick between API
# spellings that LLVM has renamed across versions. Concretely:
# `LLVMDIBuilderInsertDeclareAtEnd` (≤ 18) vs
# `LLVMDIBuilderInsertDeclareRecordAtEnd` (≥ 19, record-based debug
# info migration). Plan 07 PR 3e tripped on this — MSYS2 ships
# LLVM 19, CI's apt installs LLVM 18.
add_compile_definitions(TULPAR_LLVM_MAJOR=${LLVM_VERSION_MAJOR})

# OpenSSL is OPTIONAL — when present, `https://` URLs become available
# in `aot_http_request` and `tulpar pkg install` registry/url specs.
# When absent, `http://` keeps working as before and `https://` URLs
# return a clear "TLS not compiled in" error at runtime.
#
# Install:
#   Linux:  apt install libssl-dev          (auto-detected)
#   macOS:  brew install openssl            (auto-detected via brew prefix)
#   MSYS2:  pacman -S mingw-w64-x86_64-openssl
#           — build.bat passes -DOPENSSL_ROOT_DIR=C:/msys64/mingw64
#             so the auto-detect Just Works on the standard MSYS2 path.
#             Override with -DOPENSSL_ROOT_DIR=... for non-default installs.
find_package(OpenSSL QUIET)
if(COMMAND tulpar_win_slim_includes)
    tulpar_win_slim_includes()   # OpenSSL::* hedefleri simdi olustu
endif()
if(OpenSSL_FOUND)
    message(STATUS "OpenSSL: ${OPENSSL_VERSION} (TLS enabled)")
    add_compile_definitions(TULPAR_HAS_TLS=1)
    # AOT link satirina `-lssl -lcrypto` giriyor ama `-L` GIRMIYORDU: OpenSSL
    # sistemin varsayilan arama yolunda degilse (macOS'ta Homebrew keg-only bir
    # dizine koyuyor) her `tulpar build` `ld: library 'ssl' not found` ile
    # dusuyordu. CMake'in bulduğu dizin ikiliye gomuluyor; surucu onu ve birkac
    # standart konumu VAR OLDUKLARI SURECE `-L` olarak ekliyor.
    get_filename_component(TULPAR_OPENSSL_LIBDIR "${OPENSSL_SSL_LIBRARY}" DIRECTORY)
    if(TULPAR_OPENSSL_LIBDIR)
        message(STATUS "OpenSSL lib dir: ${TULPAR_OPENSSL_LIBDIR}")
        add_compile_definitions(TULPAR_OPENSSL_LIBDIR="${TULPAR_OPENSSL_LIBDIR}")
    endif()
else()
    message(STATUS "OpenSSL: not found (TLS disabled — `https://` URLs will fail at runtime)")
endif()

include_directories(${LLVM_INCLUDE_DIRS})
link_directories(${LLVM_LIBRARY_DIRS})
if(LLVM_DEFINITIONS)
    # LLVM_DEFINITIONS is a single SPACE-SEPARATED STRING, not a CMake list.
    # Passing it straight to add_definitions() collapses every flag after the
    # first into the value of the first -D (e.g. LLVM 22's MinGW config yields
    #   -D_GLIBCXX_USE_CXX11_ABI="1 -D_FILE_OFFSET_BITS=64 ...")
    # which makes libstdc++'s `#if _GLIBCXX_USE_CXX11_ABI` see '=' tokens:
    #   <command-line>: error: token '=' is not valid in preprocessor expressions
    # Split into proper arguments first (LLVM's own docs recommend this).
    separate_arguments(LLVM_DEFINITIONS_LIST NATIVE_COMMAND "${LLVM_DEFINITIONS}")
    add_definitions(${LLVM_DEFINITIONS_LIST})
endif()

# C++ Compiler flags (modern, strict)
if(MSVC)
    # MSVC specific flags
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /W3 /EHsc /permissive-")
    # Disable specific MSVC warnings
    add_compile_options(
        /wd4244  # conversion from 'type1' to 'type2', possible loss of data
        /wd4267  # conversion from 'size_t' to 'type', possible loss of data
        /wd4996  # function was declared deprecated
        /wd4005  # macro redefinition
        /wd4146  # unary minus operator applied to unsigned type
        /wd4624  # destructor was implicitly defined as deleted
    )
    # Enable big object files for LLVM
    add_compile_options(/bigobj)
else()
    # GCC/Clang flags
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
endif()

# Known non-critical noise for current architecture strategy:
# - computed goto dispatch in VM (GNU extension)
# - compatibility conversions inherited from legacy code paths
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-pedantic>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-write-strings>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-function>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-variable>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-but-set-variable>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-maybe-uninitialized>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-parameter>
    )
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-gnu-label-as-value>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-c++20-extensions>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-c99-extensions>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-writable-strings>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-pedantic>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-defaulted-function-deleted>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-function>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-variable>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-but-set-variable>
        $<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-parameter>
    )
endif()

# Debug/Release configurations
if(MSVC)
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /Zi /DTULPAR_DEBUG")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2 /DNDEBUG")
else()
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -DTULPAR_DEBUG")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -DNDEBUG")
endif()

# Include directories
include_directories(${PROJECT_SOURCE_DIR}/src)

# ============================================
# Source files
# ============================================

# Common
set(COMMON_SOURCES
    src/common/localization.cpp
    src/common/localization.hpp
    src/common/diagnostics.cpp
    src/common/diagnostics.hpp
    src/common/http_fetch.cpp
    src/common/http_fetch.hpp
)

# Core Language
set(LEXER_SOURCES
    src/lexer/lexer.cpp
    src/lexer/lexer.hpp
)

set(PARSER_SOURCES
    src/parser/parser.cpp
    src/parser/parser.hpp
    src/parser/import_alias.cpp
    src/parser/import_alias.hpp
)

# LLVM Backend (Primary) - Now using C++ API
set(AOT_SOURCES
    src/aot/llvm_backend.cpp
    src/aot/llvm_array_shape.cpp
    src/aot/llvm_num_types.cpp
    src/aot/llvm_num_types.hpp
    src/aot/llvm_backend.hpp
    src/aot/llvm_types.cpp
    src/aot/llvm_types.hpp
    src/aot/llvm_values.cpp
    src/aot/llvm_values.hpp
    src/aot/aot_pipeline.cpp
    src/aot/aot_pipeline.hpp
)

# Type Inference
set(TYPEINFER_SOURCES
    src/typeinfer/typeinfer.cpp
    src/typeinfer/typeinfer.hpp
    src/typeinfer/typeinfer_warn.cpp
    src/typeinfer/typeinfer_warn.hpp
    src/typeinfer/thread_lint.cpp
    src/typeinfer/thread_lint.hpp
)

# Runtime Support (needed for AOT binaries)
set(RUNTIME_SOURCES
    src/vm/runtime_bindings.cpp
    src/vm/runtime_net.cpp
    src/vm/vm.cpp
    src/vm/vm.hpp
    src/vm/bytecode.cpp
    src/vm/bytecode.hpp
    runtime/cJSON.c
    runtime/tulpar_arc.cpp
    runtime/tulpar_arc.h
    runtime/tulpar_native.cpp
    runtime/tulpar_native.h
    runtime/tulpar_async.cpp
    runtime/tulpar_async.h
    runtime/tulpar_gzip.cpp
    runtime/tulpar_gzip.h
)

set(MAIN_SOURCES
    src/main.cpp
)

# Language Server (LSP)
set(LSP_SOURCES
    src/lsp/lsp_server.cpp
    src/lsp/lsp_server.hpp
    src/lsp/builtins.cpp
    src/lsp/builtins.hpp
    src/lsp/document_index.cpp
    src/lsp/document_index.hpp
)

# Source formatter (`tulpar fmt`)
set(FMT_SOURCES
    src/fmt/formatter.cpp
    src/fmt/formatter.hpp
)

# Package manager (`tulpar pkg ...`)
set(PKG_SOURCES
    src/pkg/manifest.cpp
    src/pkg/manifest.hpp
    src/pkg/pkg_cli.cpp
    src/pkg/pkg_cli.hpp
    src/pkg/sha256.cpp
    src/pkg/sha256.hpp
    src/pkg/tpkg.cpp
    src/pkg/tpkg.hpp
)

# CLI subcommands (`tulpar update`, `tulpar typecheck`, version, ...) and
# REPL line editor.
set(CLI_SOURCES
    src/cli/update_cmd.cpp
    src/cli/update_cmd.hpp
    src/cli/line_edit.cpp
    src/cli/line_edit.hpp
    src/cli/typecheck_cmd.cpp
    src/cli/typecheck_cmd.hpp
    src/cli/doc_cmd.cpp
    src/cli/doc_cmd.hpp
    src/cli/debug_cmd.cpp
    src/cli/debug_cmd.hpp
)

set(SQLITE_SOURCES
    lib/sqlite3/sqlite3.c
)

# SQLite is vendored 3rd-party. Its amalgamation triggers spurious
# diagnostics on modern toolchains (gcc/MinGW raises -Wstringop-overread on
# sqlite3ColumnSetColl, cc1 emits "source object likely at address zero"
# even though the access is guarded). Silence them on the SQLite TU only
# so they don't drown real warnings in our own code.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(lib/sqlite3/sqlite3.c PROPERTIES
        COMPILE_OPTIONS "-Wno-stringop-overread;-Wno-stringop-overflow")
endif()

# ============================================
# Main Executable
# ============================================
set(ALL_SOURCES
    ${COMMON_SOURCES}
    ${LEXER_SOURCES}
    ${PARSER_SOURCES}
    ${AOT_SOURCES}
    ${TYPEINFER_SOURCES}
    ${RUNTIME_SOURCES}
    ${LSP_SOURCES}
    ${FMT_SOURCES}
    ${PKG_SOURCES}
    ${CLI_SOURCES}
    ${MAIN_SOURCES}
    ${SQLITE_SOURCES}
)

add_executable(tulpar ${ALL_SOURCES})

# Always enable AOT
target_compile_definitions(tulpar PRIVATE TULPAR_AOT_ENABLED)

# Embedded version string. Defaults to "<project_version>-dev" for local
# builds; release CI overrides with `-DTULPAR_VERSION=v3.1.0` (the tag
# name) so `tulpar --version` matches the GitHub release tag. Only tag
# pushes create releases; main/PR builds use this default.
#
# ⚠️ ÖNBELLEKLİ. `project(VERSION ...)` yükseltilip AYNI build dizininde
# yeniden derlenirse bu değer ESKİ kalır ve `tulpar version` yanlış sürüm
# söyler — sessizce. Ölçüldü (2026-09-02, v3.13.1 keserken): 3.13.1'e
# yükseltildikten sonra ikili hâlâ "3.13.0-dev" diyordu. CI'da görünmüyor
# (her koşum temiz dizin, üstelik etiket -DTULPAR_VERSION ile eziyor).
# Sürüm yükselttikten sonra YA build dizinini sil YA da
# `cmake -S . -B <dir> -DTULPAR_VERSION=<yeni>-dev` ile ez.
set(TULPAR_VERSION "${PROJECT_VERSION}-dev"
    CACHE STRING "Embedded version string surfaced via tulpar --version")
target_compile_definitions(tulpar
    PRIVATE TULPAR_VERSION_STRING="${TULPAR_VERSION}")

# LLVM Linking - Cross-platform support (x86_64 + AArch64)
# WebAssembly components ride along on every arch: `tulpar build
# --target=web` emits wasm32-unknown-emscripten objects from the same
# driver (linked by em++ against the wasm/dist archives — see
# wasm/build_tame_web.sh and the web path in aot_pipeline.cpp).
# BOTH x86 and AArch64 backends are linked on every host since the
# Android target (`tulpar build --target=android`): one driver emits
# arm64-v8a (real devices) AND x86_64 (Android Studio emulator) objects
# regardless of what CPU it runs on.
#
# Dağıtımlar LLVM'i iki farklı şekilde paketliyor ve ikisini de desteklemek
# gerekiyor:
#   - Bileşen bileşen STATİK arşivler (libLLVMCore.a, libLLVMX86CodeGen.a, ...)
#     — Ubuntu/macOS apt+brew paketleri, CI'ın kullandığı yol.
#   - Tek PAYLAŞIMLI kitaplık (libLLVM.so) — Arch/CachyOS gibi dağıtımlar
#     statik bileşenleri hiç göndermiyor; LLVM 22 paketinde yalnız birkaç
#     artık .a kalmış ve onlar da LTO bitcode olduğu için GNU ld okuyamıyor.
#     Böyle bir ağaçta bileşen adlarıyla linklemek "unable to find library
#     -lLLVMCore" ya da "file format not recognized" ile patlar.
# LLVMConfig.cmake bunu LLVM_LINK_LLVM_DYLIB ile kendisi bildiriyor; bayrağa
# uymak LLVM'in önerdiği yol, sürüm/dağıtım tahmini yapmaktan güvenli.
#
# Karar ölçütü, LLVM_LINK_LLVM_DYLIB bayrağı DEĞİL, statik bileşenlerin diskte
# gerçekten bulunup bulunmadığıdır. Bayrağa bakmak yetmiyor: MSYS2/MinGW LLVM 22
# paketinde bayrak AÇIK ama statik bileşenler de var; oraya dylib yolunu
# uygulayınca tulpar.exe libllvm-22.dll'e bağlanıyor ve CI'ın DLL paketleme
# koruması (haklı olarak) düşüyor — Windows dağıtımı kendi kendine yeten tek
# dosya olmalı. Statik bileşen varsa onu kullan; yoksa (Arch/CachyOS) dylib'e
# düş. LLVMCore temsilci: Arch'ta gönderilmeyenler arasında.
find_library(TULPAR_LLVM_STATIC_PROBE
    NAMES LLVMCore
    PATHS ${LLVM_LIBRARY_DIRS}
    NO_DEFAULT_PATH)

if(NOT TULPAR_LLVM_STATIC_PROBE)
    set(llvm_libs LLVM)
    message(STATUS "LLVM: statik bilesenler yok — paylasimli dylib ile linkleniyor")
else()
    llvm_map_components_to_libnames(llvm_libs
        support core irreader
        aarch64asmparser aarch64codegen aarch64desc aarch64info
        x86asmparser x86codegen x86desc x86info
        webassemblyasmparser webassemblycodegen webassemblydesc webassemblyinfo
        passes asmparser asmprinter
        target mc
    )
    message(STATUS "LLVM: statik bilesenlerle linkleniyor")
endif()

# Windows-specific linking requirements (applies to MSVC and MinGW)
if(WIN32)
    # version.lib is required by LLVM (VerQueryValue) on Windows;
    # ws2_32 is needed for socket support.
    target_link_libraries(tulpar ${llvm_libs} version ws2_32)
else()
    target_link_libraries(tulpar ${llvm_libs})
endif()

if(OpenSSL_FOUND)
    target_link_libraries(tulpar OpenSSL::SSL OpenSSL::Crypto)
endif()

# ============================================
# Runtime Library (for AOT-compiled binaries)
# ============================================
add_library(tulpar_runtime STATIC
    src/common/localization.cpp
    src/common/diagnostics.cpp
    src/common/http_fetch.cpp
    src/vm/runtime_bindings.cpp
    src/vm/runtime_net.cpp
    src/vm/vm.cpp
    src/vm/bytecode.cpp
    runtime/cJSON.c
    runtime/tulpar_arc.cpp
    runtime/tulpar_native.cpp
    runtime/tulpar_async.cpp
    runtime/tulpar_gzip.cpp
    src/lexer/lexer.cpp
    src/parser/parser.cpp
    src/parser/import_alias.cpp
    src/pkg/sha256.cpp
    lib/sqlite3/sqlite3.c
)
target_include_directories(tulpar_runtime PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(tulpar_runtime PRIVATE TULPAR_RUNTIME_ONLY)
if(OpenSSL_FOUND)
    target_link_libraries(tulpar_runtime PUBLIC OpenSSL::SSL OpenSSL::Crypto)
endif()

# Windows-specific settings for runtime (apply to both MSVC and MinGW)
if(WIN32)
    target_compile_definitions(tulpar_runtime PRIVATE PLATFORM_WINDOWS)
    # Link Winsock for socket support
    target_link_libraries(tulpar_runtime PUBLIC ws2_32)
    if(MSVC)
        target_compile_options(tulpar_runtime PRIVATE
            /utf-8
            /W3
            /wd4996
            /wd4244
            /wd4267
        )
        target_compile_definitions(tulpar_runtime PRIVATE
            _CRT_SECURE_NO_WARNINGS
            _WINSOCK_DEPRECATED_NO_WARNINGS
        )
    endif()
endif()

# ============================================
# Tame — 2D game runtime (vendored raylib)
# ============================================
# libtulpar_tame.a = vendored raylib (lib/raylib/, zlib license) + the
# aot_tm_* VMValue bindings (runtime/tame_bindings.cpp + tame_impl.c,
# two-TU split so raylib.h never meets the runtime/windows headers).
# It is a SEPARATE archive from libtulpar_runtime.a on purpose: the AOT
# pipeline links it only when the program imports "tame" (see
# tame_link_flags() in src/aot/aot_pipeline.cpp), so ordinary binaries
# never gain a GL/window dependency.
set(RAYLIB_DIR ${PROJECT_SOURCE_DIR}/lib/raylib)
add_library(raylib_objs OBJECT
    ${RAYLIB_DIR}/rcore.c
    ${RAYLIB_DIR}/rshapes.c
    ${RAYLIB_DIR}/rtextures.c
    ${RAYLIB_DIR}/rtext.c
    ${RAYLIB_DIR}/rmodels.c
    ${RAYLIB_DIR}/raudio.c
    ${RAYLIB_DIR}/utils.c
    ${RAYLIB_DIR}/rglfw.c
)
target_include_directories(raylib_objs PRIVATE
    ${RAYLIB_DIR}
    ${RAYLIB_DIR}/external/glfw/include
)
target_compile_definitions(raylib_objs PRIVATE
    PLATFORM_DESKTOP
    GRAPHICS_API_OPENGL_33
)
if(WIN32)
    target_compile_definitions(raylib_objs PRIVATE _GLFW_WIN32)
elseif(APPLE)
    target_compile_definitions(raylib_objs PRIVATE _GLFW_COCOA)
    # rglfw.c pulls the Cocoa platform files in as Objective-C on macOS.
    set_source_files_properties(${RAYLIB_DIR}/rglfw.c PROPERTIES
        COMPILE_FLAGS "-x objective-c")
else()
    target_compile_definitions(raylib_objs PRIVATE _GLFW_X11)
    # x11_compat vendors the X11 extension headers GLFW needs at compile
    # time (Xrandr/Xinerama/Xcursor/XInput2 — MIT-licensed, ABI-stable) so
    # the build works on hosts without the lib*-dev packages. It is listed
    # after the raylib dirs, and system dirs still come last, so these
    # shadow /usr/include copies — harmless, the headers are identical.
    target_include_directories(raylib_objs PRIVATE ${RAYLIB_DIR}/x11_compat)
endif()
# Vendored 3rd-party — silence its warnings so they don't drown ours
# (same treatment as the SQLite amalgamation above).
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(raylib_objs PRIVATE -w)
elseif(MSVC)
    target_compile_options(raylib_objs PRIVATE /w)
endif()

add_library(tulpar_tame STATIC
    runtime/tame_impl.c
    runtime/tame_bindings.cpp
    $<TARGET_OBJECTS:raylib_objs>
)
target_include_directories(tulpar_tame PRIVATE
    ${RAYLIB_DIR}
    ${PROJECT_SOURCE_DIR}/src
)
target_compile_definitions(tulpar_tame PRIVATE TULPAR_RUNTIME_ONLY)
if(WIN32)
    target_compile_definitions(tulpar_tame PRIVATE PLATFORM_WINDOWS)
    if(MSVC)
        target_compile_options(tulpar_tame PRIVATE /utf-8 /wd4996 /wd4244 /wd4267)
        target_compile_definitions(tulpar_tame PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
endif()

# ============================================
# Platform-specific settings
# ============================================
if(APPLE)
    message(STATUS "Configuring for macOS")
    target_compile_definitions(tulpar PRIVATE PLATFORM_MACOS)
    target_link_options(tulpar PRIVATE "-Wl,-no_warn_duplicate_libraries")
    target_link_libraries(tulpar pthread dl)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64")
        message(STATUS "Building for Apple Silicon (ARM64)")
    endif()
elseif(UNIX)
    message(STATUS "Configuring for Linux")
    target_compile_definitions(tulpar PRIVATE PLATFORM_LINUX)
    target_link_libraries(tulpar m pthread dl)
elseif(WIN32)
    message(STATUS "Configuring for Windows (MSVC)")
    target_compile_definitions(tulpar PRIVATE PLATFORM_WINDOWS)

    # Winsock2 for networking
    target_link_libraries(tulpar ws2_32 wsock32)

    # MinGW: fold the GCC C++ runtime + winpthread + the LLVM-pulled
    # zlib/zstd shared libs into tulpar.exe so a fresh Windows install
    # (no MSYS2 / Git PATH on PATH) can launch it without bumping into
    # STATUS_DLL_NOT_FOUND on libgcc_s_seh-1.dll, libstdc++-6.dll,
    # libwinpthread-1.dll, zlib1.dll, or libzstd.dll. zlib/zstd are
    # transitive deps of the static LLVM components linked above, so
    # they show up in the import table even though tulpar source never
    # touches them directly. -Wl,-Bstatic ... -Wl,-Bdynamic is scoped
    # so ws2_32 / kernel32 / advapi32 / etc. (Windows system libs that
    # only have import-lib form) keep being resolved dynamically.
    #
    # SIRA ONEMLI (olculdu 2026-09-18, capraz derlemede): bu kutuphaneler
    # `target_link_options` ile verilince link satirinin BASINA giriyorlar,
    # libstdc++'tan ONCE. GNU ld/lld bir arsivden yalnizca O ANA KADAR istenen
    # sembolleri alir; libstdc++ winpthread'i SONRA istedigi icin sonuc
    # "undefined reference to pthread_create / pthread_cond_wait /
    # clock_gettime64" duvariydi. `target_link_libraries` ile verilince
    # nesnelerden SONRA gelirler ve cozulurler.
    if(NOT MSVC)
        # -Wl,--stack: PE varsayilani 1 MB, Linux 8 MB. Derleyicinin kendisi de
        # ozyinelemeli (ayristirici + codegen); ayrica uretilen kullanici
        # ikilileri de ayni sayiyi aliyor (AOT_LINK_LIB_FLAGS,
        # src/aot/aot_pipeline.cpp) ki dilin davranisi platforma gore
        # degismesin.
        target_link_options(tulpar PRIVATE -static-libgcc -static-libstdc++ -Wl,--stack,8388608)
        target_link_libraries(tulpar
            -Wl,-Bstatic winpthread z zstd -Wl,-Bdynamic)
    endif()

    # UTF-8 console support
    if(MSVC)
        target_compile_options(tulpar PRIVATE
            /utf-8           # UTF-8 source files
            /W3              # Warning level 3
            /wd4996          # Disable deprecated function warnings
            /wd4244          # Disable conversion warnings
            /wd4267          # Disable size_t conversion warnings
            /EHsc            # Exception handling model
        )

        # Disable "unsafe" CRT warnings for standard C functions
        target_compile_definitions(tulpar PRIVATE
            _CRT_SECURE_NO_WARNINGS
            _WINSOCK_DEPRECATED_NO_WARNINGS
        )
    endif()
else()
    message(FATAL_ERROR "Unsupported platform. TulparLang supports Linux, macOS, and Windows.")
endif()

# ============================================
# Installation
# ============================================
install(TARGETS tulpar RUNTIME DESTINATION bin)
install(TARGETS tulpar_runtime ARCHIVE DESTINATION lib)
install(TARGETS tulpar_tame ARCHIVE DESTINATION lib)

# libtulpar_engine.a = Tulpar Engine (engine/) koprusunun VMValue bindingleri
# (runtime/engine_bindings.cpp, uretilmis: engine/tools/gen_engine_bindings.py).
# `import "engine"` eden program bununla + engine/ arsivleriyle linklenir
# (engine_link_flags(), src/aot/aot_pipeline.cpp); sirdan binary'ler dokunmaz.
#
# KOSUL `NOT MSVC` DEGIL `NOT WIN32`: MinGW de NOT MSVC'dir, yani eski kosul
# Windows'un YALNIZ yarisini kapatiyordu ve capraz derleme motordan patliyordu.
# Motor bugun POSIX'e bagli (dlfcn/unistd/pthread/mmap + SysV ABI fiber asm);
# Windows portu ayri bir faz (docs: Windows plani Faz 4). O faz bitince bu
# kosul geri alinacak.
if(MINGW)
    set(TULPAR_WIN_ENGINE_DEFAULT ON)
else()
    set(TULPAR_WIN_ENGINE_DEFAULT OFF)
endif()
option(TULPAR_WIN_ENGINE "Windows'ta engine/ agacini da derle" ${TULPAR_WIN_ENGINE_DEFAULT})

# --- MOTOR ARTIK BIR SUBMODULE -------------------------------------------
# engine/ ayri bir depo (github.com/hamer1818/tulpar-engine) ve buraya AYNI
# yoldan baglaniyor. Yol degismedigi icin asagidaki her sey eskisi gibi
# calisir — TEK bir kosulla: submodule baslatilmis olmali.
#
# Baslatilmamissa engine/ BOS BIR DIZIN olur ve `add_subdirectory` su hatayi
# verir: "The source directory .../engine does not contain a CMakeLists.txt
# file." Teknik olarak dogru ama "submodule" kelimesini hic gecmiyor — yani
# insani yanlis yere baktiriyor. Asagidaki kontrol sebebi ADIYLA soyluyor.
#
# TULPAR_ENGINE: platformdan BAGIMSIZ kapatma anahtari. Eskiden yalniz
# TULPAR_WIN_ENGINE vardi ve o da yalniz Windows'u etkiliyordu; Linux/macOS'ta
# motoru derlemenin disinda birakmanin yolu YOKTU. Dil/stdlib uzerinde calisan
# birinin 1090 dosyalik motoru klonlamasi gerekmesin diye ayrildi.
set(TULPAR_ENGINE_DEFAULT ON)
if(WIN32 AND NOT TULPAR_WIN_ENGINE)
    set(TULPAR_ENGINE_DEFAULT OFF)
endif()
option(TULPAR_ENGINE "engine/ agacini derle (submodule gerekir)" ${TULPAR_ENGINE_DEFAULT})

# Koprunun bagimliliklari motorla AYNI kosula bagli: ikisi ayrisirsa
# `import "engine"` eden program derlenir ama LINK'te oluur ve sebep gorunmez.
if(TULPAR_ENGINE)
    add_library(tulpar_engine STATIC runtime/engine_bindings.cpp)
    target_include_directories(tulpar_engine PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/engine)
    target_compile_definitions(tulpar_engine PRIVATE TULPAR_RUNTIME_ONLY)
    install(TARGETS tulpar_engine ARCHIVE DESTINATION lib)
endif()

install(DIRECTORY examples/
    DESTINATION share/tulpar/examples
    FILES_MATCHING PATTERN "*.tpr"
)

install(FILES
    README.md
    RELEASING.md
    STATUS.md
    LICENSE
    docs/PLATFORM_SUPPORT.md
    DESTINATION share/doc/tulpar
)

# ============================================
# Build Info
# ============================================
message(STATUS "")
message(STATUS "=== TulparLang Build Configuration ===")
message(STATUS "Version: ${PROJECT_VERSION}")
# ---------------------------------------------------------------------------
# Tulpar Engine (Faz 0) — ayri agac, derleyiciye linklenmez. Artik AYRI BIR
# DEPO: github.com/hamer1818/tulpar-engine, `engine/` yoluna submodule olarak
# bagli (`git submodule update --init --recursive`). Katman mimarisi ve faz
# planlari motor deposunun kendi belgelerinde: `engine/docs/PLAN.md`.
#
# WINDOWS'TA VARSAYILAN OLARAK ATLANIR (MSVC de MinGW de). Eski kosul
# `NOT MSVC` idi ve MinGW'yi kapsamiyordu: capraz derlemede motor derlenmeye
# calisip patliyordu. Motor POSIX'e bagli dogdu (dlfcn/unistd/pthread/mmap +
# SysV ABI fiber asm) ve Windows portu surmekte.
#
# `-DTULPAR_WIN_ENGINE=OFF` motoru Windows derlemesinin DISINDA birakir
# (yalniz dil + stdlib istendiginde; derleme suresini kisaltir).
# ---------------------------------------------------------------------------
# MinGW'de VARSAYILAN ACIK: port tamamlandi ve engine_tests Windows'ta
# 469/469 geciyor (79 gorunur atlama: Vulkan/ses cihazi). MSVC'de KAPALI —
# motorun Windows yolu GCC'ye ozgudur (fiber gecisi GNU asm sozdiziminde).

if(TULPAR_ENGINE AND NOT EXISTS "${PROJECT_SOURCE_DIR}/engine/CMakeLists.txt")
    message(FATAL_ERROR
        "engine/ submodule'u baslatilmamis (engine/CMakeLists.txt yok).\n"
        "  Cozum:  git submodule update --init --recursive\n"
        "  Ya da motorsuz derlemek icin:  -DTULPAR_ENGINE=OFF\n"
        "  (motorsuz derlemede `import \"engine\"` eden programlar linklenemez)")
endif()

if(TULPAR_ENGINE)
    add_subdirectory(engine)
else()
    # SESSIZ KALMIYOR: motorsuz bir tulpar.exe disaridan ayirt edilemez;
    # `import "engine"` eden program link zamaninda oluyor ve sebep gorunmez.
    message(STATUS "Tulpar Engine: KAPALI (-DTULPAR_ENGINE=OFF) — `import \"engine\"` calismayacak")
endif()

message(STATUS "Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "LLVM Version: ${LLVM_PACKAGE_VERSION}")
message(STATUS "C++ Compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "C++ Standard: C++${CMAKE_CXX_STANDARD}")
message(STATUS "System: ${CMAKE_SYSTEM_NAME}")
message(STATUS "======================================")
# Touch for rebuild
