# ---------------------------------------------------------------------------------------
# kernel_bench, heap_probe_base, heap_probe_thp (tests/bench/README.md): timing harnesses, never part of
# OpenBA or `unit`, none in the default target. Included by the root CMakeLists.txt after `unit`.
#   cmake --build build/cmake-perf -t bench
# Two of them compile a file of another branch. It is read from git at configure time, by commit; without that
# commit (a shallow clone) the arm is left out and configure says so.
# ---------------------------------------------------------------------------------------
if(UNIX AND NOT APPLE AND NOT ANDROID)
  set(BENCH_GEN ${CMAKE_BINARY_DIR}/bench_gen)
  file(MAKE_DIRECTORY ${BENCH_GEN})
  function(bench_file_of_commit commit path out result)
    execute_process(COMMAND git show ${commit}:${path} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
      OUTPUT_FILE ${BENCH_GEN}/${out} ERROR_QUIET RESULT_VARIABLE code)
    if(code EQUAL 0)
      set(${result} ON PARENT_SCOPE)
    else()
      message(STATUS "bench: ${commit} is not here, so ${out} is left out")
      set(${result} OFF PARENT_SCOPE)
    endif()
  endfunction()
  bench_file_of_commit(4ce500e39 src/game/Component/charactergrid_nearest.h charactergrid_nearest_gridpos.h BENCH_GRIDPOS)
  bench_file_of_commit(093043163 src/platform/posix/allocator_posix.cpp allocator_posix_thp.cpp BENCH_THP)

  # The perf flavour's options for all of it, the engine sources included.
  set(BENCH_OPTIONS -fexceptions -fno-strict-aliasing ${BANISHED_LIFETIME_DSE_FLAG} -ffp-contract=off
    -Wall -Wextra -Wno-invalid-offsetof -O2 -g -DNDEBUG -DBANISHED_UNIT_TEST ${BANISHED_PORTABLE_FLAGS})

  file(GLOB BENCH_STUBS ${CMAKE_SOURCE_DIR}/tests/unit/*_stubs.cpp)
  add_library(bench_tree STATIC EXCLUDE_FROM_ALL ${UNIT_TREE_SRCS} ${BENCH_STUBS})
  target_include_directories(bench_tree PUBLIC ${BANISHED_INCLUDES} ${CMAKE_SOURCE_DIR}/tests/unit)
  target_compile_options(bench_tree PRIVATE ${BENCH_OPTIONS})
  target_link_libraries(bench_tree PUBLIC Threads::Threads ${UNIT_POSIX_LIBS} wmadec freetype_min)
  add_dependencies(bench_tree ext-rsc-text)

  file(GLOB BENCH_SRCS ${CMAKE_SOURCE_DIR}/tests/bench/bench_*.cpp)
  if(NOT BENCH_GRIDPOS)
    list(REMOVE_ITEM BENCH_SRCS ${CMAKE_SOURCE_DIR}/tests/bench/bench_nearest_gridpos.cpp)
  endif()
  add_executable(kernel_bench EXCLUDE_FROM_ALL ${BENCH_SRCS} ${CMAKE_SOURCE_DIR}/tests/bench/error_box_stub.cpp
    ${CMAKE_SOURCE_DIR}/tests/bench/link_stubs_bench.cpp ${CMAKE_SOURCE_DIR}/tests/fuzz/filesystem_stub.cpp)
  target_include_directories(kernel_bench PRIVATE ${BENCH_GEN})
  target_compile_options(kernel_bench PRIVATE ${BENCH_OPTIONS})
  target_compile_definitions(kernel_bench PRIVATE BENCH_HAVE_GRIDPOS=$<BOOL:${BENCH_GRIDPOS}>)
  target_link_libraries(kernel_bench PRIVATE bench_tree)

  add_executable(latency_probe EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tests/bench/latency_probe.cpp)
  target_compile_options(latency_probe PRIVATE ${BENCH_OPTIONS})
  add_custom_target(bench DEPENDS kernel_bench latency_probe)
  # Each names its own platform file, so the library's allocator_posix.cpp is not taken from the archive.
  foreach(arm base thp)
    if(arm STREQUAL "thp" AND NOT BENCH_THP)
      continue()
    endif()
    set(BENCH_PLATFORM_FILE ${CMAKE_SOURCE_DIR}/src/platform/posix/allocator_posix.cpp)
    if(arm STREQUAL "thp")
      set(BENCH_PLATFORM_FILE ${BENCH_GEN}/allocator_posix_thp.cpp)
    endif()
    add_executable(heap_probe_${arm} EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tests/bench/heap_probe.cpp
      ${CMAKE_SOURCE_DIR}/tests/bench/error_box_stub.cpp ${BENCH_PLATFORM_FILE})
    target_compile_options(heap_probe_${arm} PRIVATE ${BENCH_OPTIONS})
    target_link_libraries(heap_probe_${arm} PRIVATE bench_tree)
    add_dependencies(bench heap_probe_${arm})
  endforeach()
endif()
