cmake_minimum_required(VERSION 3.16)
project(text2img C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_executable(text2img src/main.c src/core.c src/hash.c src/noise.c src/png.c)

if(NOT WIN32)
    target_link_libraries(text2img m)
endif()

enable_testing()
add_test(NAME smoke COMMAND text2img --text "a quiet mountain lake at dawn" --method noise --width 256 --height 256 --output ${CMAKE_BINARY_DIR}/smoke.png)
add_test(NAME compare COMMAND text2img --input ${CMAKE_CURRENT_SOURCE_DIR}/tests/inputs/paragraph.txt --compare --width 256 --height 256 --output-dir ${CMAKE_BINARY_DIR}/compare-out)
