cmake_minimum_required(VERSION 3.27)

project(liquid-glass
    DESCRIPTION "Liquid glass behind Hyprland windows"
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# The shaders live in their own files so they can be edited and validated as
# GLSL. They are pasted into a header at configure time, and editing one
# reruns the configure step.
set(SHADER_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/glass.vert
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/glass.frag
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/kawase.vert
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/kawase_down.frag
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/kawase_up.frag
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/mask.frag
)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SHADER_FILES})
file(READ shaders/glass.vert GLASS_VERT)
file(READ shaders/glass.frag GLASS_FRAG)
file(READ shaders/kawase.vert KAWASE_VERT)
file(READ shaders/kawase_down.frag KAWASE_DOWN_FRAG)
file(READ shaders/kawase_up.frag KAWASE_UP_FRAG)
file(READ shaders/mask.frag MASK_FRAG)
configure_file(src/Shaders.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/Shaders.hpp @ONLY)

# Server-side bindings for the glass protocol.
find_program(HYPRWAYLAND_SCANNER hyprwayland-scanner REQUIRED)
set(PROTOCOL_XML ${CMAKE_CURRENT_SOURCE_DIR}/protocols/tiny-liquid-glass-v1.xml)
set(PROTOCOL_OUT ${CMAKE_CURRENT_BINARY_DIR}/generated/tiny-liquid-glass-v1.cpp ${CMAKE_CURRENT_BINARY_DIR}/generated/tiny-liquid-glass-v1.hpp)
add_custom_command(
    OUTPUT ${PROTOCOL_OUT}
    COMMAND ${HYPRWAYLAND_SCANNER} ${PROTOCOL_XML} ${CMAKE_CURRENT_BINARY_DIR}/generated
    DEPENDS ${PROTOCOL_XML}
    COMMENT "Generating the glass protocol bindings"
)

add_library(liquid-glass SHARED
    src/main.cpp
    src/GlassDamage.cpp
    src/GlassDecoration.cpp
    src/GlassLayers.cpp
    src/GlassPassElement.cpp
    src/GlassProtocol.cpp
    src/GlassRenderer.cpp
    ${PROTOCOL_OUT}
)
target_include_directories(liquid-glass PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

# Hyprland loads plugins with dlopen and unloads them with dlclose. GCC marks
# some template statics STB_GNU_UNIQUE, which keeps the library mapped after
# dlclose and breaks reloading.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(liquid-glass PRIVATE --no-gnu-unique)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(deps REQUIRED IMPORTED_TARGET
    hyprland
    libdrm
    libinput
    libudev
    pangocairo
    pixman-1
    wayland-server
    xkbcommon
)
target_link_libraries(liquid-glass PRIVATE PkgConfig::deps)

# hyprpm and `hyprctl plugin load` take the path of the .so, so give it a
# stable name without the "lib" prefix.
set_target_properties(liquid-glass PROPERTIES PREFIX "" OUTPUT_NAME "liquid-glass")

# Distribution packages put Hyprland plugins in <libdir>/hyprland.
include(GNUInstallDirs)
install(TARGETS liquid-glass LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/hyprland)
