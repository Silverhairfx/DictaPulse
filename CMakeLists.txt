cmake_minimum_required(VERSION 3.21)

project(DictaPulse
    VERSION 0.2.0
    DESCRIPTION "Local AI voice dictation for KDE Plasma"
    HOMEPAGE_URL "https://dictapulse.com"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---- Options ----
# Test hooks (DICTAPULSE_TEST_AUDIO, DICTAPULSE_CONTROL_SOCKET) exist only in builds
# configured with this option; release builds never contain them.
option(DICTAPULSE_ENABLE_TEST_HOOKS "Compile test-only hooks (never for release builds)" OFF)
option(DICTAPULSE_ENABLE_CUDA   "Build whisper.cpp with CUDA acceleration"   OFF)
option(DICTAPULSE_ENABLE_HIP    "Build whisper.cpp with ROCm/HIP acceleration" OFF)

# On Linux default Vulkan on when the loader is present, so a plain rebuild
# doesn't silently drop to a CPU-only build. WhisperEngine still probes the
# device at load time and falls back to CPU. Explicit -D always wins.
set(_dp_vulkan_default OFF)
if(UNIX AND NOT APPLE AND NOT DICTAPULSE_ENABLE_CUDA AND NOT DICTAPULSE_ENABLE_HIP)
    find_package(Vulkan QUIET)
    if(Vulkan_FOUND)
        set(_dp_vulkan_default ON)
        message(STATUS "DictaPulse: Vulkan loader found, enabling GPU acceleration by default")
    endif()
endif()
option(DICTAPULSE_ENABLE_VULKAN "Build whisper.cpp with Vulkan acceleration" ${_dp_vulkan_default})

# ---- Qt 6 ----
# 6.9+ for RectangularShadow (QtQuick.Effects), used by the clay design system.
find_package(Qt6 6.9 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Qml
    Quick
    QuickControls2
    Multimedia
    Svg
    Network
    DBus
)

qt_standard_project_setup(REQUIRES 6.9)
qt_policy(SET QTP0004 NEW)

# Secure storage for LLM API keys (KWallet/libsecret on Linux, Credential
# Manager on Windows, Keychain on macOS - same API across all three).
# Optional: without it remote-provider API keys are kept in memory only.
find_package(Qt6Keychain QUIET)
if(Qt6Keychain_FOUND)
    message(STATUS "DictaPulse: QtKeychain found, secure key storage enabled")
else()
    message(STATUS "DictaPulse: QtKeychain not found, API keys will not persist")
endif()

# ---- Optional: KDE Frameworks 6 ----
set(DICTAPULSE_HAVE_KF6 FALSE)
if(UNIX AND NOT APPLE)
    find_package(ECM 6.0 QUIET NO_MODULE)
    if(ECM_FOUND)
        list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
        find_package(KF6 6.0 QUIET COMPONENTS
            GlobalAccel
            StatusNotifierItem
            Notifications
            Config
            ColorScheme
            WindowSystem
        )
        if(KF6GlobalAccel_FOUND AND KF6StatusNotifierItem_FOUND
           AND KF6Notifications_FOUND AND KF6Config_FOUND
           AND KF6ColorScheme_FOUND AND KF6WindowSystem_FOUND)
            set(DICTAPULSE_HAVE_KF6 TRUE)
            message(STATUS "DictaPulse: KF6 integration enabled")
        else()
            message(STATUS "DictaPulse: KF6 integration disabled (components missing)")
        endif()
    else()
        message(STATUS "DictaPulse: KF6 integration disabled (ECM not found)")
    endif()
endif()

# ---- whisper.cpp (vendored via FetchContent) ----
include(FetchContent)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

if(DICTAPULSE_ENABLE_VULKAN)
    set(GGML_VULKAN ON CACHE BOOL "" FORCE)
    message(STATUS "DictaPulse: Vulkan acceleration enabled")
endif()
if(DICTAPULSE_ENABLE_CUDA)
    set(GGML_CUDA ON CACHE BOOL "" FORCE)
    message(STATUS "DictaPulse: CUDA acceleration enabled")
endif()
if(DICTAPULSE_ENABLE_HIP)
    set(GGML_HIP ON CACHE BOOL "" FORCE)
    message(STATUS "DictaPulse: ROCm/HIP acceleration enabled")
endif()

FetchContent_Declare(
    whisper_cpp
    GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git
    GIT_TAG        v1.7.6
    GIT_SHALLOW    TRUE
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(whisper_cpp)

add_subdirectory(src)

option(DICTAPULSE_BUILD_TESTS "Build the unit tests" ON)
if(DICTAPULSE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
