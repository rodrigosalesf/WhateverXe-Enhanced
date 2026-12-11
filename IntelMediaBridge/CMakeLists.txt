cmake_minimum_required(VERSION 3.24)
project(IntelMediaBridge VERSION 0.3.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED YES)
set(CMAKE_CXX_EXTENSIONS NO)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(IMB_SANITIZERS "Instrument portable contracts with ASan and UBSan" OFF)
option(IMB_BUILD_TESTS "Build software contract and native surface tests" ON)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "IntelMediaBridge requires a 64-bit build")
endif()
if(APPLE)
  if(NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES x86_64)
  endif()
  if(NOT CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
    message(FATAL_ERROR "This product currently targets macOS Intel x86_64 only")
  endif()
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  add_compile_options(-Wall -Wextra -Wconversion -Werror)
  if(IMB_SANITIZERS)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
  endif()
endif()

add_library(DarwinMediaKPI STATIC
  Sources/DarwinMediaKPI/Runtime.cpp
  Sources/DarwinMediaKPI/MediaResources.cpp)
target_include_directories(DarwinMediaKPI PUBLIC Sources)

add_library(IntelMediaCore STATIC
  Sources/IntelMediaCore/Bitstream.cpp
  Sources/IntelMediaCore/Vp9Decode.cpp
  Sources/IntelMediaCore/Vp9CompressedHeader.cpp
  Sources/IntelMediaCore/Av1Decode.cpp
  Sources/IntelMediaCore/Vp9Probability.cpp)
target_include_directories(IntelMediaCore PUBLIC Sources)
add_library(IntelMediaHAL STATIC Sources/IntelMediaHAL/Service.cpp)
target_include_directories(IntelMediaHAL PUBLIC Sources/IntelMediaHAL/include)
target_link_libraries(IntelMediaHAL PUBLIC IntelMediaCore DarwinMediaKPI)
add_library(IntelMediaSurface STATIC Sources/IntelMediaSurface/Surface.cpp)
target_include_directories(IntelMediaSurface PUBLIC Sources/IntelMediaSurface/include)
target_link_libraries(IntelMediaSurface PUBLIC DarwinMediaKPI)
if(APPLE)
  target_sources(IntelMediaSurface PRIVATE Sources/IntelMediaSurface/SurfaceDarwin.cpp)
  target_link_libraries(IntelMediaSurface PUBLIC
    "-framework CoreFoundation" "-framework CoreVideo" "-framework IOSurface")
  target_sources(IntelMediaHAL PRIVATE Sources/IntelMediaHAL/DarwinClient.cpp)
  target_sources(IntelMediaHAL PRIVATE Sources/IntelMediaHAL/NativeVp9Decoder.cpp)
  target_link_libraries(IntelMediaHAL PUBLIC IntelMediaSurface
    "-framework IOKit" "-framework CoreFoundation" "-framework VideoToolbox" "-framework CoreMedia")
endif()

add_executable(intelmedia-bench Sources/IntelMediaBench/main.cpp)
target_link_libraries(intelmedia-bench PRIVATE IntelMediaHAL IntelMediaSurface)

if(IMB_BUILD_TESTS)
  enable_testing()
  foreach(component core hal surface vp9_decode av1_decode hal_stream kpi vp9_compressed av1_video hal_av1)
    add_executable(${component}_tests Tests/${component}_tests.cpp)
    target_link_libraries(${component}_tests PRIVATE IntelMediaHAL IntelMediaSurface)
    target_compile_definitions(${component}_tests PRIVATE IMB_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests/Fixtures")
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
      target_compile_options(${component}_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME ${component}_contracts COMMAND ${component}_tests)
    set_tests_properties(${component}_contracts PROPERTIES TIMEOUT 60)
  endforeach()
  find_package(Threads REQUIRED)
  target_link_libraries(kpi_tests PRIVATE Threads::Threads)
  if(APPLE)
    add_executable(native_vp9_tests Tests/native_vp9_tests.cpp)
    target_link_libraries(native_vp9_tests PRIVATE IntelMediaHAL)
    add_test(NAME native_vp9_contracts COMMAND native_vp9_tests)
    set_tests_properties(native_vp9_contracts PROPERTIES TIMEOUT 60)
  endif()
  find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
  add_test(NAME bench_contracts COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/Tests/bench_tests.py $<TARGET_FILE:intelmedia-bench>)
  set_tests_properties(bench_contracts PROPERTIES TIMEOUT 60)
  add_test(NAME signing_contracts COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/Tests/signing_tests.py)
  set_tests_properties(signing_contracts PROPERTIES TIMEOUT 60)
endif()

install(TARGETS DarwinMediaKPI IntelMediaCore IntelMediaHAL IntelMediaSurface intelmedia-bench
  ARCHIVE DESTINATION lib RUNTIME DESTINATION bin)
install(DIRECTORY Sources/IntelMediaHAL/include/ Sources/IntelMediaSurface/include/
  DESTINATION include FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
install(FILES Sources/IntelMediaCore/Bitstream.hpp Sources/IntelMediaCore/Vp9Probability.hpp
  Sources/IntelMediaCore/Vp9Decode.hpp Sources/IntelMediaCore/Vp9CompressedHeader.hpp Sources/IntelMediaCore/Av1Decode.hpp
  DESTINATION include/IntelMediaCore)
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION share/IntelMediaBridge)
install(DIRECTORY Dependencies/licenses DESTINATION share/IntelMediaBridge)

install(FILES Sources/DarwinMediaKPI/Runtime.hpp Sources/DarwinMediaKPI/MediaResources.hpp
  DESTINATION include/DarwinMediaKPI)
