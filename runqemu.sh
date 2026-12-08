#!/bin/bash

source poky/oe-init-build-env
export QB_SLIRP_OPT="-netdev user,id=net0,hostfwd=tcp::10022-:22,hostfwd=tcp::9000-:9000"

if [[ $# -eq 1 && $1 == "arm" ]] then
    runqemu qemuarm slirp nographic
elif [[ $# -eq 1 && $1 == "mini" ]] then
    runqemu qemuarm64 nographic slirp qemuparams="-m 512M -smp 1"
else
    runqemu slirp nographic
fi
