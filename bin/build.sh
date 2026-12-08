#!/bin/bash
set -e

show_help () {
    printf '\navailable targets:\n\n'
    echo "sdl3          g++ linux"
    echo "emsdl3        Emsscripten/Wasm"
    echo "mingw         Windows/mingw"
    echo "msvc          Windows/clang/msvc"
    echo "steam_linux   g++ Linux (steam)"
    echo "steam_msvc    Windows/clang/msvc (steam)"
    echo "steam_shim_linux   g++ Linux (steam via C-ABI shim)"
    echo "steam_shim_mingw   Windows/mingw cross (steam via zig-built shim)"
    exit 1
}

APP_NAME=cs3-runtime
if [[ "$1" == "-h" ]] ; then
    show_help
elif [[ "$1" == "steam_msvc" ]] ; then
    BPATH=build/steam-msvc
   # rm -rf ${BPATH}
    cmake  -B ${BPATH} \
        -DCMAKE_TOOLCHAIN_FILE=packages/cmake/windows-msvc.cmake \
        -DCMAKE_BUILD_TYPE=Release \
        -DSDLMIXER_VENDORED=ON \
        -DSDLMIXER_MOD=ON \
        -DSDLMIXER_MOD_XMP=ON \
        -DBUILDING_FOR_STEAM=ON \
        -S .
    cmake --build ${BPATH} -- VERBOSE=1
elif [[ "$1" == "msvc" ]] ; then
    #rm -rf build/msvc
    #rm -rf build/msvc/SDL3_mixer/external/vorbis-build/
    #rm -f build/msvc/CMakeCache.txt
    #rm -rf build/msvc/CMakeFiles
    BPATH=build/msvc
    cmake  -B ${BPATH} \
        -DCMAKE_TOOLCHAIN_FILE=packages/cmake/windows-msvc.cmake \
        -DCMAKE_BUILD_TYPE=Release \
        -DSDLMIXER_VENDORED=ON \
        -DSDLMIXER_MOD=ON \
        -DSDLMIXER_MOD_XMP=ON \
        -S .
    #--trace-expand
    cmake --build ${BPATH} -- VERBOSE=1
    #cmake --build build/msvc --target vorbis -- VERBOSE=1
    #cmake --build build/msvc --target vorbisfile -- VERBOSE=1
elif [[ "$1" == "sdl3" ]] ; then
    BPATH=build/std
    echo "BUILD PATH: ${BPATH}"
    cmake -B ${BPATH} -DCMAKE_BUILD_TYPE=Release
    cmake --build ${BPATH}
elif [[ "$1" == "steam_linux" ]] ; then
    BPATH=build/steam-linux
    echo "BUILD PATH: ${BPATH}"
    cmake -B ${BPATH} -DCMAKE_BUILD_TYPE=Release #\
      #-DCMAKE_C_COMPILER=gcc-14 \
      #-DCMAKE_CXX_COMPILER=g++-14
    cmake --build ${BPATH}
elif [[ "$1" == "emsdl3" ]] ; then
    BPATH=build/ems
    TARGET=${BPATH}/${APP_NAME}.html
    emcmake cmake -B ${BPATH} -DCMAKE_BUILD_TYPE=Release
    cmake --build ${BPATH}  -- VERBOSE=1   && echo "To run: emrun --hostname 0.0.0.0 ${TARGET}"
elif [[ "$1" == "mingw" ]] ; then
    BPATH=build/mingw
    cmake -DCMAKE_TOOLCHAIN_FILE=packages/cmake/mingw.toolchain.cmake -DIS_MINGW=ON -B ${BPATH} -DCMAKE_BUILD_TYPE=Release
    cmake --build ${BPATH} -- VERBOSE=1
elif [[ "$1" == "steam_mingw" ]] ; then
    # Export the full paths
    export CC=/usr/bin/x86_64-w64-mingw32-gcc
    export CXX=/usr/bin/x86_64-w64-mingw32-g++
    BPATH=build/steam-mingw
    # Run CMake
    cmake -DCMAKE_TOOLCHAIN_FILE=packages/cmake/mingw.toolchain.cmake -DIS_MINGW=ON -B ${BPATH} \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SYSTEM_NAME=Windows
    cmake --build ${BPATH} -- VERBOSE=1
elif [[ "$1" == "steam_shim_linux" ]] ; then
    BPATH=build/steam-shim-linux
    echo "BUILD PATH: ${BPATH}"
    cmake -B ${BPATH} -DCMAKE_BUILD_TYPE=Release -DBUILDING_FOR_STEAM=ON -DUSE_STEAM_SHIM=ON -S .
    cmake --build ${BPATH} -- VERBOSE=1
elif [[ "$1" == "steam_shim_mingw" ]] ; then
    # Steam via the C-ABI shim; zig's clang builds steam_shim.dll because
    # mingw g++ cannot compile Valve's headers.
    export CC=/usr/bin/x86_64-w64-mingw32-gcc
    export CXX=/usr/bin/x86_64-w64-mingw32-g++
    BPATH=build/steam-shim-mingw
    cmake -DCMAKE_TOOLCHAIN_FILE=packages/cmake/mingw.toolchain.cmake -DIS_MINGW=ON -B ${BPATH} \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SYSTEM_NAME=Windows \
    -DBUILDING_FOR_STEAM=ON -DUSE_STEAM_SHIM=ON -S .
    cmake --build ${BPATH} -- VERBOSE=1
elif [[ "$1" == "run_ems" ]] ; then
    emrun --hostname 0.0.0.0 build/ems/cs3-runtime.html
elif [[ "$1" == "clean" ]] ; then
    rm -rf build
elif [[ "$1" == "bosses" ]] ; then
    #DEST=/home/cfrankb/toolkit/gcc/cs3-runtime-sdl/data/pixels
    DEST=${PWD}/data/pixels
    cd docs/bosses
    #python parse.py
    cd ../..
    cd tools/sheet
    make && build/sheet config/bosses.txt
    make && build/sheet config/beholder1.txt
    cp out/bosses.png ${DEST}/sheet0.obl
    cp out/beholder1.png ${DEST}/sheet1.obl
elif [[ "$1" == "tests" ]] ; then
    cmake -S . -B build
    cmake --build build --target cs3-tests
elif [[ "$1" == "tests_run" ]] ; then    
    cd build
    ctest --output-on-failure
elif [ -z "$1" ]; then
    echo "nothing to do"
    show_help
else
    echo "unknown target: $1"
    show_help
fi