# Building

Docker is the only host requirement. Required outputs are Linux/amd64 and Windows/amd64 FFmpeg/MIM packages from one Linux builder container.

- Both: `./code/docker/run_unified_builder.sh all`
- Linux only: `./code/docker/run_unified_builder.sh linux`
- Windows only: `./code/docker/run_unified_builder.sh windows`
- Install/rollback test: run `code/mim/tests/run_init_tests.sh` inside the builder.
- MIM control test: run `code/mim/tests/run_mim_tests.sh` inside the builder.

For a wrapper-only rebuild, use the established target C++ compiler under
`/opt/sagetv/targets/linux64/ct-ng/bin/x86_64-ffbuild-linux-gnu-g++`, not the
container's host `g++`. Keep the canonical flags in `build_target_unified.sh`.
The runtime packager rejects non-x86-64 ELF wrappers or GLIBC requirements
above2.28 before replacing an archive. Verify `readelf --version-info` and
repeat affected installed protocol/output gates after a compiler correction;
an ABI check alone is not GPU/client playback qualification.

Windows Docker Desktop users run the same shell entry points from WSL. Unraid should not compile: transfer the release archive/image from a faster amd64 Docker host, verify `SHA256SUMS.txt`, and load it on Unraid.
