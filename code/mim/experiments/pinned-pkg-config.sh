#!/usr/bin/env bash
# Captured BtbN dependencies are relocated inside the reusable toolchain.
exec pkg-config --define-variable=prefix=/opt/sagetv/targets/linux64/ffbuild "$@"
