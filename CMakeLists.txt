cmake_minimum_required(VERSION 3.20)
project(ld2prq LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_program(BREW brew)
if(BREW)
    execute_process(
        COMMAND ${BREW} --prefix
        OUTPUT_VARIABLE HOMEBREW_PREFIX
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    list(APPEND CMAKE_PREFIX_PATH "${HOMEBREW_PREFIX}")
endif()

find_package(Arrow REQUIRED)
find_package(Parquet REQUIRED)

add_executable(ld2prq)
target_sources(ld2prq PRIVATE src/main.cpp src/LDParser.cpp)
target_include_directories(ld2prq PRIVATE include)
target_link_libraries(ld2prq PRIVATE Arrow::arrow_shared Parquet::parquet_shared)

add_executable(ldxdebug)
target_sources(ldxdebug PRIVATE src/xml/tokenizer.cpp src/xml/parser.cpp)
target_include_directories(ldxdebug PRIVATE include)