#!/bin/bash
set -e

DEST=setup

show_help () {
    printf '\navailable targets:\n\n'
    echo "mingw         Windows/mingw"
    echo "msvc          Windows/clang/msvc)"
    echo "steam_shim_mingw   Windows/mingw (steam via C-ABI shim)"
    echo "steam_shim_linux   Linux (steam via C-ABI shim)"
    echo "setup         make setup application"
}

run_common() {
    rm -rf setup/*
    mkdir -p setup/data
    mkdir -p setup/legal
    cp -R data/* setup/data
    cp ${BPATH}/${BIN_GLOB:-*.exe} setup
    cp -R docs/legal/* setup/legal
    rm -f setup/legal/*.odt
    cp docs/*.md setup/legal
    #cp LICENSE setup
    cp docs/legal/eula.txt setup/LICENSE
    itools/mapzutil/build/mapzutil setup/data/levels.mapz -s
}

make_setup() {
    ls -l ${DEST}
    makensis packages/data/win32/cs3-setup.nsi
    ls -l build
}

do_target() {
    BIN_GLOB="*.exe"
    case "$1" in
    mingw)
        BPATH=build/mingw
        run_common
        PTHREAD_DLL=$(find /usr/x86_64-w64-mingw32/ | grep libwinpthread-1.dll | head -n 1)
        echo PTHREAD_DLL=$PTHREAD_DLL
        cp $PTHREAD_DLL ${DEST}
        ls -l ${DEST}
        #cp local/mingw/bin/*.dll setup
        ##cp ${BPATH}/SDL3/*.dll ${DEST}
        ##cp ${BPATH}/SDL3_mixer/*.dll ${DEST}
        ##cp ${BPATH}/SDL3/*.dll ${DEST}
        ##cp ${BPATH}/zlib/*.dll ${DEST}
        #cp ${BPATH}/build_libxmp/*.dll ${DEST}
        ;;
    msvc)
        BPATH=build/steam-msvc
        run_common
        cp ${BPATH}/SDL3_mixer/external/ogg-build/*.dll ${DEST}
        cp ${BPATH}/SDL3_mixer/external/vorbis-build/lib/*.dll ${DEST}
        cp external/steamworks/sdk/redistributable_bin/win64/steam_api64.dll ${DEST}
        cp packages/steam/steam_appid.txt ${DEST}
        ls -l ${DEST}
        ;;
    steam_shim_mingw)
        BPATH=build/steam-shim-mingw
        run_common
        PTHREAD_DLL=$(find /usr/x86_64-w64-mingw32/ | grep libwinpthread-1.dll | head -n 1)
        echo PTHREAD_DLL=$PTHREAD_DLL
        cp $PTHREAD_DLL ${DEST}
        cp ${BPATH}/steam_shim.dll ${DEST}
        cp external/steamworks/sdk/redistributable_bin/win64/steam_api64.dll ${DEST}
        cp packages/steam/steam_appid.txt ${DEST}
        ls -l ${DEST}
        ;;
    steam_shim_linux)
        BPATH=build/steam-shim-linux
        BIN_GLOB="cs3-runtime"
        run_common
        cp ${BPATH}/libsteam_shim.so ${BPATH}/libsteam_api.so ${DEST}
        cp packages/steam/steam_appid.txt ${DEST}
        ls -l ${DEST}
        ;;
    setup)
        make_setup
        ;;
    *)
        echo "unknown target: $1"
        show_help
        exit 1
        ;;
    esac
}

if [ $# -eq 0 ] || [ "$1" == "-h" ]; then
    echo "usage: $0 TARGET [TARGET ...]"
    show_help
    exit 0
fi

for target in "$@"; do
    do_target "$target"
done
