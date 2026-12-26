#!/bin/bash

../../common/build/lnx_build.sh "../.." c1rv32 c1rv32 x64 gcc rel "-DCMAKE_BUILD_TYPE=RELEASE" $1
