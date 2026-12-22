cmake_minimum_required(VERSION 3.20)
project(sverd LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# The version comes from the tags of git (plan D97), and is asked for again
# at each commit. -DSVERD_VERSION or the variable of the environment gives it
# where there is no git.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/version.py
  OUTPUT_VARIABLE SVERD_GIT_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE
  COMMAND_ERROR_IS_FATAL ANY)
if(NOT SVERD_VERSION)
  set(SVERD_VERSION ${SVERD_GIT_VERSION})
endif()
string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" SVERD_VERSION_NUMBERS ${SVERD_VERSION})
message(STATUS "Sverd ${SVERD_VERSION}")
foreach(File tools/version.py .git/logs/HEAD)
  if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${File})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 ${CMAKE_CURRENT_SOURCE_DIR}/${File})
  endif()
endforeach()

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
  lib/Sema/SemaArray.cpp
  lib/Sema/SemaBuiltins.cpp
  lib/Sema/SemaCall.cpp
  lib/Sema/SemaConcepts.cpp
  lib/Sema/SemaConst.cpp
  lib/Sema/SemaDecl.cpp
  lib/Sema/SemaDeduce.cpp
  lib/Sema/SemaExpr.cpp
  lib/Sema/SemaGenerics.cpp
  lib/Sema/SemaOperators.cpp
  lib/Sema/SemaSatisfy.cpp
  lib/Sema/SemaSlots.cpp
  lib/Sema/SemaStmt.cpp
  lib/Sema/SemaTry.cpp
  lib/Sema/SemaTypes.cpp
  lib/HIR/HIRPrinter.cpp
  lib/HIR/HIRVerifier.cpp
  lib/HIR/Elaborate.cpp
  lib/HIR/Effects.cpp
  lib/HIR/Tile.cpp
  lib/HIR/Interchange.cpp
  lib/HIR/Fuse.cpp
  lib/HIR/Inline.cpp
  lib/HIR/ConstEval.cpp
  lib/Lower/ASTToHIR.cpp
  lib/Lower/Monomorphize.cpp
  lib/CodeGen/CodeGen.cpp
  lib/CodeGen/Interleave.cpp
  lib/Driver/Driver.cpp
  lib/Driver/CImport.cpp
  lib/Driver/Extract.cpp
  lib/Driver/Refactor.cpp
  lib/Driver/Version.cpp
)
set_source_files_properties(lib/Driver/Version.cpp PROPERTIES
  COMPILE_DEFINITIONS SVERD_VERSION="${SVERD_VERSION}")
target_link_libraries(sverd PUBLIC sverd_options)
# `import c` reads C headers with the Clang libraries of the same LLVM
# (plan D25).
# Its headers are next to those of LLVM; the one library is looked up by
# hand, Clang's package file wanting every Clang tool installed.
if(NOT EXISTS ${LLVM_INCLUDE_DIRS}/clang/Tooling/Tooling.h)
  message(FATAL_ERROR "sverdc needs the Clang ${SVERD_LLVM_VERSION} headers "
                      "(libclang-${SVERD_LLVM_VERSION}-dev)")
endif()
target_compile_definitions(sverd PRIVATE
  SVERD_CLANG_RESOURCE_DIR="${LLVM_LIBRARY_DIR}/clang/${LLVM_VERSION_MAJOR}")
# -fthreads links the programs with the OpenMP runtime of LLVM.
find_library(SVERD_OMP_LIB omp HINTS ${LLVM_LIBRARY_DIR})
if(SVERD_OMP_LIB)
  get_filename_component(SVERD_OMP_DIR ${SVERD_OMP_LIB} DIRECTORY)
  target_compile_definitions(sverd PRIVATE SVERD_OMP_DIR="${SVERD_OMP_DIR}")
endif()
# LLVM and Clang: shared libraries, or inside the two programs when they are
# made for machines without LLVM (plan D95).
option(SVERD_STATIC_LLVM "Put LLVM, Clang and the C++ library in the programs" OFF)
if(SVERD_STATIC_LLVM)
  # Every archive: the linker takes from them what is called, so only the
  # code generator of this machine.
  file(GLOB SVERD_CLANG_LIBS ${LLVM_LIBRARY_DIR}/libclang*.a)
  list(FILTER SVERD_CLANG_LIBS EXCLUDE REGEX "/libclang(d|Tidy|\\.|_rt)")
  execute_process(
    COMMAND ${LLVM_TOOLS_BINARY_DIR}/llvm-config --link-static --libfiles all
    OUTPUT_VARIABLE SVERD_LLVM_LIBS OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
  separate_arguments(SVERD_LLVM_LIBS)
  # Archives only: a shared one would be missing on the other machine.
  find_library(SVERD_ZLIB NAMES libz.a REQUIRED)
  find_library(SVERD_ZSTD NAMES libzstd.a REQUIRED)
  target_link_libraries(sverd PUBLIC
    -Wl,--start-group ${SVERD_CLANG_LIBS} ${SVERD_LLVM_LIBS} -Wl,--end-group
    ${SVERD_ZLIB} ${SVERD_ZSTD} m dl pthread
    -static-libstdc++ -static-libgcc -Wl,--gc-sections -Wl,-s)
else()
  find_library(SVERD_CLANG_CPP clang-cpp HINTS ${LLVM_LIBRARY_DIR}
               NO_DEFAULT_PATH REQUIRED)
  target_link_libraries(sverd PUBLIC ${SVERD_CLANG_CPP})
  if(LLVM_LINK_LLVM_DYLIB)
    target_link_libraries(sverd PUBLIC LLVM)
  else()
    llvm_map_components_to_libnames(SVERD_LLVM_LIBS
      core support supportlsp passes target targetparser analysis native linker
      frontendopenmp)
    target_link_libraries(sverd PUBLIC ${SVERD_LLVM_LIBS})
  endif()
endif()

add_executable(sverdc tools/sverdc/main.cpp)
target_link_libraries(sverdc PRIVATE sverd)

# The language server of the editors (plan §9, M9).
add_executable(sverd-lsp tools/sverd-lsp/main.cpp
                         tools/sverd-lsp/Symbols.cpp)
target_link_libraries(sverd-lsp PRIVATE sverd)

# The runtime linked into compiled programs. sverdc looks for it next to
# itself.
add_library(sverd_rt STATIC runtime/sverd_rt.c runtime/sverd_io.c
                            runtime/sverd_thread.c
                            runtime/sverd_process.c
                            runtime/sverd_net.c)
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

# Installation (plan D95): `cmake --install build --prefix <dir>`, and the
# archive that `cpack` makes. The programs find the rest from where they are,
# so that the directory may be moved.
install(TARGETS sverdc sverd-lsp RUNTIME DESTINATION bin)
install(TARGETS sverd_rt ARCHIVE DESTINATION lib)
install(DIRECTORY std DESTINATION lib/sverd)
install(FILES $<TARGET_FILE_DIR:sverdc>/prelude.sverd DESTINATION lib/sverd)
# What `import c` and `-fthreads` take from LLVM.
install(DIRECTORY ${LLVM_LIBRARY_DIR}/clang/${LLVM_VERSION_MAJOR}/include
        DESTINATION lib/sverd/clang)
if(SVERD_OMP_LIB)
  file(REAL_PATH ${SVERD_OMP_LIB} SVERD_OMP_FILE)
  install(PROGRAMS ${SVERD_OMP_FILE} DESTINATION lib/sverd RENAME libomp.so)
  install(CODE [[file(CREATE_LINK libomp.so
    "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/lib/sverd/libomp.so.5" SYMBOLIC)]])
endif()
file(GLOB_RECURSE SVERD_VSCODE CONFIGURE_DEPENDS
     ${CMAKE_CURRENT_SOURCE_DIR}/editors/vscode/*)
add_custom_command(OUTPUT sverd.vsix
  COMMAND ${Python3_EXECUTABLE}
          ${CMAKE_CURRENT_SOURCE_DIR}/tools/package_vscode.py
          ${CMAKE_CURRENT_SOURCE_DIR}/editors/vscode sverd.vsix
          ${SVERD_VERSION_NUMBERS}
  DEPENDS tools/package_vscode.py LICENSE ${SVERD_VSCODE}
  COMMENT "Packing the extension of VS Code" VERBATIM)
add_custom_target(sverd_vsix ALL DEPENDS sverd.vsix)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/sverd.vsix
        DESTINATION share/sverd/editors)
install(DIRECTORY editors/vim editors/emacs editors/tree-sitter-sverd
        DESTINATION share/sverd/editors
        PATTERN sverd-ts-mode.el EXCLUDE)
set(SVERD_EMACS editors/emacs/sverd-ts-mode.el)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SVERD_EMACS})
file(READ ${SVERD_EMACS} SVERD_EMACS_TEXT)
string(REGEX REPLACE "\n;; Version: [0-9.]+" "\n;; Version: ${SVERD_VERSION_NUMBERS}"
       SVERD_EMACS_TEXT "${SVERD_EMACS_TEXT}")
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/sverd-ts-mode.el
     CONTENT "${SVERD_EMACS_TEXT}")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/sverd-ts-mode.el
        DESTINATION share/sverd/editors/emacs)
install(FILES editors/README.md DESTINATION share/sverd/editors)
install(FILES LICENSE README.md CHANGELOG.md DESTINATION share/doc/sverd)
install(DIRECTORY docs/guide DESTINATION share/doc/sverd)
install(DIRECTORY examples DESTINATION share/doc/sverd
        PATTERN Output EXCLUDE PATTERN __pycache__ EXCLUDE)
if(SVERD_STATIC_LLVM)
  # The licences of what the programs contain, as the packages give them.
  foreach(Package libclang-common-${SVERD_LLVM_VERSION}-dev zlib1g-dev libzstd-dev)
    if(EXISTS /usr/share/doc/${Package}/copyright)
      install(FILES /usr/share/doc/${Package}/copyright
              DESTINATION share/doc/sverd/licenses RENAME ${Package}.txt)
    endif()
  endforeach()
endif()
set(CPACK_GENERATOR TXZ)
set(CPACK_PACKAGE_FILE_NAME
    sverd-${SVERD_VERSION}-linux-${CMAKE_SYSTEM_PROCESSOR})
set(CPACK_THREADS 0)
include(CPack)

# Tests: lit + FileCheck from the same LLVM.
find_program(SVERD_LIT NAMES lit-${SVERD_LLVM_VERSION} llvm-lit lit
             HINTS ${LLVM_TOOLS_BINARY_DIR})
add_custom_target(check-sverd
  COMMAND ${SVERD_LIT} -sv ${PROJECT_SOURCE_DIR}/test
          --param sverdc=$<TARGET_FILE:sverdc>
          --param llvm_tools_dir=${LLVM_TOOLS_BINARY_DIR}
  DEPENDS sverdc sverd-lsp sverd_vsix
  USES_TERMINAL
  COMMENT "Running the Sverd test suite")
