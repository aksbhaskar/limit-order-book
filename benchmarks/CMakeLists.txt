set(lob_nanobench_headers "")
if(NOT TARGET nanobench AND NOT TARGET nanobench::nanobench)
    include(FetchContent)
    FetchContent_Declare(
        nanobench
        GIT_REPOSITORY https://github.com/martinus/nanobench.git
        GIT_TAG        v4.3.11
        GIT_SHALLOW    TRUE
    )
    # Newer CMake releases reject nanobench's old minimum policy version.
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)
    FetchContent_MakeAvailable(nanobench)

    if(LOB_IS_TOP_LEVEL AND nanobench_SOURCE_DIR)
        # The benchmark builds its own optimized implementation in nanobench_impl.cpp.
        set_property(DIRECTORY "${nanobench_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL TRUE)
        get_target_property(lob_nanobench_headers nanobench INTERFACE_INCLUDE_DIRECTORIES)
    endif()
endif()

add_executable(lob_benchmarks
    nanobench_impl.cpp
    bench_main.cpp
)
target_link_libraries(lob_benchmarks PRIVATE lob)
if(lob_nanobench_headers)
    target_include_directories(lob_benchmarks PRIVATE ${lob_nanobench_headers})
elseif(TARGET nanobench)
    target_link_libraries(lob_benchmarks PRIVATE nanobench)
else()
    target_link_libraries(lob_benchmarks PRIVATE nanobench::nanobench)
endif()

# Benchmarks are only meaningful optimized; force -O2/-O3 for this target even in
# a Debug configuration, without disturbing the rest of the build.
if(NOT MSVC)
    target_compile_options(lob_benchmarks PRIVATE -O3)
endif()
