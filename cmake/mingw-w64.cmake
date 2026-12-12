# Cross toolchain: Linux host -> Windows x86-64 with MinGW-w64 GCC 13, posix thread model (ADR-0001).
# scripts/windows-env.sh puts the compilers on PATH (system install or scripts/bootstrap-toolchain.sh).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc-posix)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++-posix)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
# Self-contained executables: no libstdc++/libgcc/libwinpthread DLLs next to the .exe (spec MKD-47 W2).
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
# windres preprocesses with the unsuffixed "x86_64-w64-mingw32-gcc", which only the alternatives system
# provides; name the posix compiler explicitly.
# windres looks for an unsuffixed x86_64-w64-mingw32-gcc, which the toolchain does not ship. Forced into the cache
# (not *_INIT): a build-win/ configured before the RC language was added keeps an empty value otherwise.
set(CMAKE_RC_FLAGS "--preprocessor=x86_64-w64-mingw32-gcc-posix --preprocessor-arg=-E --preprocessor-arg=-xc --preprocessor-arg=-DRC_INVOKED"
    CACHE STRING "windres flags" FORCE)
