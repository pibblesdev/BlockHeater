# Where the source of the app comes from

`eboot.bin` is built by `build.sh` from this repository (https://github.com/pibblesdev/BlockHeater, the tag with the same version) and:

| Part | Version | Changes |
|---|---|---|
| [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan), with the generated `libc.prx` | commit f410e67a0241b3e8edcdbcd2a9b285dfc4a412ed | none |
| [PS5_Mesa](https://github.com/mihawk-99/PS5_Mesa) | commit 1ba9874f478657ccf6da72ce55f0260164cc0bd0 | `deps/patches/mesa` |
| PS5_PayloadSDK, a fork of [ps5-payload-dev](https://github.com/ps5-payload-dev/sdk) | see `deps/patches/sdk/BASE` | `deps/patches/sdk` |
| [ps5-opengl SDK](https://github.com/cobanov/PS5LM/releases/tag/deps-ps5-opengl-1.0.0) | 1.0.0 | none |
| [PS5LM](https://github.com/cobanov/PS5LM) | parts copied to `deps/ps5lm` | |
| ps5-homebrew-ui | commit bf44d80, copied to `deps/ui` | |
| [RandomX](https://github.com/tevador/RandomX) | 1.2.1, commit 102f8acf90a7649ada410de5499a7ec62e49e1da | its code snippets are stored as data (`build-randomx.sh`) |
| [fan_target](https://github.com/drakmor/fan_target) | commit 8eff9cf | `fan-target/` |
