#!/bin/bash
set -e

python bin/refresh.py
bin/build.sh mingw
packages/bin/makesetup.sh mingw setup
