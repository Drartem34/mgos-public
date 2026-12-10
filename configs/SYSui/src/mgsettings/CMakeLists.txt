cmake_minimum_required(VERSION 3.21)
project(mgsettings LANGUAGES CXX)

# Порт «Налаштувань mgOS» (settings.py + mgset/*.py) на C++/Qt6 Widgets. Python-версія лишається fallback.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

# Сторінки додаються окремими файлами src/pages_*.cpp (етапи 1-3) — CMake підхоплює їх сам (CONFIGURE_DEPENDS).
file(GLOB MG_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)
add_executable(mgsettings ${MG_SOURCES})
target_include_directories(mgsettings PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(mgsettings PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_options(mgsettings PRIVATE -Wall -Wextra -Wno-unused-parameter)

# Смоук-тест без показу вікна: рендерить кожну сторінку у PNG через QWidget::grab() (offscreen, не Hyprland):
#   cmake --build build --target smoke   →  build/shots/*.png
add_custom_target(smoke
  COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen $<TARGET_FILE:mgsettings> --shots ${CMAKE_BINARY_DIR}/shots
  DEPENDS mgsettings
  COMMENT "mgsettings --shots: рендер усіх сторінок у PNG")
