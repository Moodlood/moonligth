cmake_minimum_required(VERSION 3.20)
project(Moonlight VERSION 1.1.0 LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ─── Paths to pre-built dependencies ─────────────────────────────────────────
# opencv_lite build directory (contains OpenCVConfig.cmake)
set(OpenCV_DIR "${CMAKE_SOURCE_DIR}/opencv_lite/build" CACHE PATH "Path to opencv_lite build directory")

# mediapipe_cmake source root (for headers)
set(MPP_SRC_DIR "${CMAKE_SOURCE_DIR}/mediapipe_cmake" CACHE PATH "Path to mediapipe_cmake source")

# mediapipe_cmake build directory (for compiled libraries)
set(MPP_BUILD_DIR "${CMAKE_SOURCE_DIR}/mediapipe_cmake/build" CACHE PATH "Path to mediapipe_cmake build directory")

# ─── Find OpenCV ─────────────────────────────────────────────────────────────
find_package(OpenCV REQUIRED)
message(STATUS "Found OpenCV: ${OpenCV_DIR}")
message(STATUS "OpenCV include dirs: ${OpenCV_INCLUDE_DIRS}")



# Add our project include directories
include_directories(${CMAKE_SOURCE_DIR}/include)
include_directories(C:/msys64/ucrt64/include/lua5.4)
include_directories(${CMAKE_SOURCE_DIR}/src)

# ─── Include directories ─────────────────────────────────────────────────────
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/whisper.cpp
    ${CMAKE_SOURCE_DIR}/llama.cpp/include
    ${CMAKE_SOURCE_DIR}/llama.cpp/ggml/include
    ${OpenCV_INCLUDE_DIRS}
    ${MPP_SRC_DIR}/hand_landmarker/include
    ${MPP_SRC_DIR}/hand_detector/include
    ${MPP_SRC_DIR}/utils
)

# ─── Find the mediapipe hand landmarker shared library ────────────────────────
find_library(VISION_HAND_LANDMARKER
    NAMES vision_hand_landmarker libvision_hand_landmarker
    PATHS ${MPP_BUILD_DIR}
    NO_DEFAULT_PATH
)
if(NOT VISION_HAND_LANDMARKER)
    message(FATAL_ERROR "Could not find vision_hand_landmarker library in ${MPP_BUILD_DIR}")
endif()

message(STATUS "Found vision_hand_landmarker: ${VISION_HAND_LANDMARKER}")

# ─── Llama.cpp (native LLM — replaces Ollama) ───────────────────────────────
# LLAMA_STANDALONE is automatically OFF when added as subdirectory,
# which disables tests/tools/examples/server. We only need the core library.
# Must be added before whisper.cpp so whisper.cpp reuses llama.cpp's newer ggml target.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(llama.cpp)

# ─── Whisper.cpp ─────────────────────────────────────────────────────────────
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(whisper.cpp)

# ─── ImGui ───────────────────────────────────────────────────────────────────
include_directories(${CMAKE_SOURCE_DIR}/imgui)
include_directories(${CMAKE_SOURCE_DIR}/imgui/backends)

# ─── Build the executable ────────────────────────────────────────────────────
add_executable(moonlight
    src/main.cpp 
    src/voice/voice_assistant.cpp
    src/intent/IntentRouter.cpp
    src/llm/LlmEngine.cpp
    src/input/WindowsInputController.cpp
    src/vision/VisionEngine.cpp
    src/gesture/GestureEngine.cpp
    src/ui/OverlayRenderer.cpp
    src/plugin/LuaEngine.cpp
    src/db/ContextManager.cpp
    src/ocr/OcrEngine.cpp
    src/utils/HardwareDetector.cpp
    src/utils/ModelDownloader.cpp
    src/network/MoodlinkBridge.cpp
    moonlight.rc
    
    imgui/imgui.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_tables.cpp
    imgui/imgui_widgets.cpp
    imgui/backends/imgui_impl_win32.cpp
    imgui/backends/imgui_impl_dx11.cpp
)

target_compile_definitions(moonlight PRIVATE MOONLIGHT_VERSION="${PROJECT_VERSION}")

target_link_libraries(moonlight
    ${VISION_HAND_LANDMARKER}
    ${OpenCV_LIBS}
    whisper
    llama
)

# Link Windows libraries for mouse control, networking, and audio
if(WIN32)
    target_link_libraries(moonlight user32 ws2_32 crypt32 winmm shell32 ole32 d3d11 dxgi dwmapi d3dcompiler lua5.4 sqlite3 psapi gdi32 tesseract leptonica urlmon)
endif()
