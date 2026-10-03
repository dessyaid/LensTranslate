cmake_minimum_required(VERSION 3.15)

set(CMAKE_TOOLCHAIN_FILE "C:/vcpkg/scripts/buildsystems/vcpkg.cmake" CACHE STRING "" FORCE)

project(LensTranslate VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(imgui CONFIG REQUIRED)
find_package(OpenCV REQUIRED)
find_package(Tesseract CONFIG REQUIRED)

include_directories(include)

add_executable(LensTranslate WIN32
src/main.cpp

src/Capture/DXGICapturer.cpp
src/Capture/WindowCapturer.cpp

src/UI/OverlayWindow.cpp
src/UI/TextureUtils.cpp

src/CV/BackgroundReconstructor.cpp
src/CV/TesseractDetector.cpp
src/CV/TextMaskGeneration.cpp
src/CV/TextLineBuilder.cpp

src/Translation/DeepLTranslator.cpp
src/Config/ConfigManager.cpp

src/UI/AdaptiveTextRenderer.cpp
)

target_link_libraries(LensTranslate PRIVATE 
    imgui::imgui 
    ${OpenCV_LIBS}
    d3d11
    d3dcompiler
    dwmapi
    winhttp
    Tesseract::libtesseract
)

add_custom_command(TARGET LensTranslate POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/config"
    "$<TARGET_FILE_DIR:LensTranslate>/config"
)

add_custom_command(TARGET LensTranslate POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/assets"
    "$<TARGET_FILE_DIR:LensTranslate>/assets")
