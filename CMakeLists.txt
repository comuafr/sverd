cmake_minimum_required(VERSION 3.20)
project(sverd LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# The LLVM version is pinned per release of sverdc (plan D14).
set(SVERD_LLVM_VERSION 23 CACHE STRING "LLVM major version to build against")
# LLVM's package file only accepts an exact minor version, so the major
# version is checked here instead of by find_package.
find_package(LLVM REQUIRED CONFIG
             HINTS /usr/lib/llvm-${SVERD_LLVM_VERSION})
if(NOT LLVM_VERSION_MAJOR EQUAL SVERD_LLVM_VERSION)
  message(FATAL_ERROR "sverdc needs LLVM ${SVERD_LLVM_VERSION}, found "
                      "${LLVM_PACKAGE_VERSION} in ${LLVM_DIR}")
endif()
message(STATUS "LLVM ${LLVM_PACKAGE_VERSION} in ${LLVM_DIR}")

add_library(sverd_options INTERFACE)
target_include_directories(sverd_options INTERFACE ${PROJECT_SOURCE_DIR}/include)
target_include_directories(sverd_options SYSTEM INTERFACE ${LLVM_INCLUDE_DIRS})
separate_arguments(SVERD_LLVM_DEFS NATIVE_COMMAND "${LLVM_DEFINITIONS}")
target_compile_definitions(sverd_options INTERFACE ${SVERD_LLVM_DEFS}
                           SVERD_LLVM_MAJOR=${LLVM_VERSION_MAJOR})
target_compile_options(sverd_options INTERFACE -Wall -Wextra -Wno-unused-parameter)
if(NOT LLVM_ENABLE_RTTI)
  target_compile_options(sverd_options INTERFACE -fno-rtti)
endif()
if(NOT LLVM_ENABLE_EH)
  target_compile_options(sverd_options INTERFACE -fno-exceptions)
endif()

add_library(sverd STATIC
  lib/Basic/SourceManager.cpp
  lib/Basic/Diagnostics.cpp
  lib/Lex/Lexer.cpp
  lib/AST/Type.cpp
  lib/AST/ASTContext.cpp
  lib/AST/ASTPrinter.cpp
  lib/Parse/Parser.cpp
  lib/Sema/Complete.cpp
  lib/Sema/Sema.cpp
  lib/HIR/HIRPrinter.cpp
  lib/HIR/HIRVerifier.cpp
  lib/HIR/Elaborate.cpp
  lib/HIR/Effects.cpp
  lib/HIR/Tile.cpp
  lib/HIR/ConstEval.cpp
  lib/Lower/ASTToHIR.cpp
  lib/Lower/Monomorphize.cpp
  lib/CodeGen/CodeGen.cpp
  lib/Driver/Driver.cpp
  lib/Driver/CImport.cpp
  lib/Driver/Extract.cpp
  lib/Driver/Refactor.cpp
)
target_link_libraries(sverd PUBLIC sverd_options)
# `import c` reads C headers with the Clang libraries of the same LLVM
# (plan D25).
# Its headers are next to those of LLVM; the one library is looked up by
# hand, Clang's package file wanting every Clang tool installed.
find_library(SVERD_CLANG_CPP clang-cpp HINTS ${LLVM_LIBRARY_DIR}
             NO_DEFAULT_PATH REQUIRED)
if(NOT EXISTS ${LLVM_INCLUDE_DIRS}/clang/Tooling/Tooling.h)
  message(FATAL_ERROR "sverdc needs the Clang ${SVERD_LLVM_VERSION} headers "
                      "(libclang-${SVERD_LLVM_VERSION}-dev)")
endif()
target_compile_definitions(sverd PRIVATE
  SVERD_CLANG_RESOURCE_DIR="${LLVM_LIBRARY_DIR}/clang/${LLVM_VERSION_MAJOR}")
target_link_libraries(sverd PUBLIC ${SVERD_CLANG_CPP})
# -fthreads links the programs with the OpenMP runtime of LLVM.
find_library(SVERD_OMP_LIB omp HINTS ${LLVM_LIBRARY_DIR})
if(SVERD_OMP_LIB)
  get_filename_component(SVERD_OMP_DIR ${SVERD_OMP_LIB} DIRECTORY)
  target_compile_definitions(sverd PRIVATE SVERD_OMP_DIR="${SVERD_OMP_DIR}")
endif()
if(LLVM_LINK_LLVM_DYLIB)
  target_link_libraries(sverd PUBLIC LLVM)
else()
  llvm_map_components_to_libnames(SVERD_LLVM_LIBS
    core support passes target targetparser analysis native linker
    frontendopenmp)
  target_link_libraries(sverd PUBLIC ${SVERD_LLVM_LIBS})
endif()

add_executable(sverdc tools/sverdc/main.cpp)
target_link_libraries(sverdc PRIVATE sverd)

# The language server of the editors (plan §9, M9).
add_executable(sverd-lsp tools/sverd-lsp/main.cpp
                         tools/sverd-lsp/Symbols.cpp)
target_link_libraries(sverd-lsp PRIVATE sverd)
if(NOT LLVM_LINK_LLVM_DYLIB)
  target_link_libraries(sverd-lsp PRIVATE LLVMSupportLSP)
endif()

# The runtime linked into compiled programs. sverdc looks for it next to
# itself.
add_library(sverd_rt STATIC runtime/sverd_rt.c runtime/sverd_io.c)
set_target_properties(sverd_rt PROPERTIES
  C_STANDARD 11
  POSITION_INDEPENDENT_CODE ON
  ARCHIVE_OUTPUT_DIRECTORY $<TARGET_FILE_DIR:sverdc>)
add_dependencies(sverdc sverd_rt)

# The modules of the library, written in Sverd (`import io;`). sverdc looks
# for them in `std` next to itself.
file(GLOB_RECURSE SVERD_STD_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_SOURCE_DIR}/std/*.sverd)
add_custom_target(sverd_std ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_CURRENT_SOURCE_DIR}/std $<TARGET_FILE_DIR:sverdc>/std
  DEPENDS ${SVERD_STD_SOURCES}
  COMMENT "Copying the modules of the library")
add_dependencies(sverdc sverd_std)
add_dependencies(sverd-lsp sverd_std)
# The prelude as a file, which an editor opens on one of its declarations.
add_custom_command(TARGET sverdc POST_BUILD
  COMMAND sverdc --print-prelude > $<TARGET_FILE_DIR:sverdc>/prelude.sverd
  COMMENT "Writing the prelude as a file" VERBATIM)
add_dependencies(sverd-lsp sverdc)

# Tests: lit + FileCheck from the same LLVM.
find_program(SVERD_LIT NAMES lit-${SVERD_LLVM_VERSION} llvm-lit lit
             HINTS ${LLVM_TOOLS_BINARY_DIR})
add_custom_target(check-sverd
  COMMAND ${SVERD_LIT} -sv ${PROJECT_SOURCE_DIR}/test
          --param sverdc=$<TARGET_FILE:sverdc>
          --param llvm_tools_dir=${LLVM_TOOLS_BINARY_DIR}
  DEPENDS sverdc
  USES_TERMINAL
  COMMENT "Running the Sverd test suite")
