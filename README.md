# Open GPU driver for the Allwinner A733 (PowerVR BXM-4-64)

Makes the open source Mesa driver (`pvr` Vulkan, OpenGL through `zink`) work and run fast on the
Orange Pi 4 Pro, with the board's own 6.6 kernel. No closed driver files are used or included.

**Status: draft, experimental.** Tested on one board. Not a conformant Vulkan driver. The full
Vulkan CTS list has been run once, with 60 new failures and 160 that Mesa already expected, out of 358,000
tests. All of them are explained and all but one are fixed since. See [KNOWN_ISSUES.md](KNOWN_ISSUES.md).

## How fast is it?

vkmark, 1280x720 headless, both drivers at 1008 MHz on the same board, 3 seconds per scene,
pooled from three alternating sessions (26 December 2026). Higher is better.

| Scene | Vendor driver | This driver | Difference |
|---|---:|---:|---:|
| vertex, device-local=true | 841 | 1116 | +32.7% |
| vertex, device-local=false | 852 | 1116 | +31.1% |
| texture, anisotropy=0 | 878 | 1146 | +30.4% |
| texture, anisotropy=16 | 864 | 1112 | +28.8% |
| shading, gouraud | 694 | 879 | +26.7% |
| shading, blinn-phong | 656 | 853 | +30.0% |
| shading, phong | 566 | 770 | +36.0% |
| shading, cel | 551 | 709 | +28.7% |
| effect2d, edge | 556 | 592 | +6.5% |
| effect2d, blur | 230 | 226 | **-1.7%** |
| desktop | 649 | 816 | +25.7% |
| cube | 1137 | 1494 | +31.4% |
| clear | 1392 | 1834 | +31.7% |
| **Geometric mean** | | | **+25.5%** |

The three sessions alone gave +26.4%, +24.8% and +26.0%.

Not everything is faster. Transparent full screen layers cost 3 to 4 times as much as with the
vendor driver (textured and tinted, 1080p: 2.5 ms against 0.7 ms).

Half-Life 2 (x86, through box64 and gl4es) at 1080p: about 27 FPS in `d1_canals_06`, about 60 FPS in
`d1_trainstation_02`. There is no vendor driver number for it.

## What is here

| Folder | Contents |
|---|---|
| `mesa/` | The changes to Mesa: one patch, and a git bundle with all commits and authors |
| `kernel/` | `drm/imagination` as an out-of-tree module for the 6.6 vendor kernel, with A733 support |
| `tests/` | Small programs that check pictures pixel by pixel, or time one thing (comments in Turkish) |

## Building

Mesa, on top of commit `00db82fb0ac59c4560868878feb1a81c6742af57`. Run this from the folder of this repository:

```sh
git clone https://gitlab.freedesktop.org/mesa/mesa.git mesa-src && cd mesa-src
git checkout 00db82fb0ac59c4560868878feb1a81c6742af57
git apply ../mesa/a733-pvr.patch          # or: git fetch ../mesa/a733-pvr.bundle paylasim
meson setup build -Dprefix=/opt/mesa-a733 -Dbuildtype=release -Dvulkan-drivers=imagination \
  -Dgallium-drivers=zink -Dplatforms=x11,wayland -Dgallium-va=disabled
ninja -C build install
```

Kernel module, on the board (needs the kernel headers):

```sh
make -C /lib/modules/$(uname -r)/build M=$PWD/kernel PVR_PAGE_KB=16 PVR_PAGE_LARGE=1 modules
```

The firmware is not included. Take `powervr/rogue_36.56.104.183_v1.fw` from
[linux-firmware](https://gitlab.com/kernel-firmware/linux-firmware) and put it in
`/lib/firmware/powervr/`.

## Using it

The vendor module and this one can't be loaded together. **Stop everything that uses the GPU first,
and make sure that you can reach the board over SSH.** Nothing here changes the boot process, so a
reboot brings the vendor driver back.

```sh
rmmod pvrsrvkm
insmod kernel/powervr_acik.ko gpu_mhz=1008
export VK_DRIVER_FILES=$(ls /opt/mesa-a733/share/vulkan/icd.d/powervr_mesa_icd*.json)
export PVR_I_WANT_A_BROKEN_VULKAN_DRIVER=1
export MESA_LOADER_DRIVER_OVERRIDE=zink     # OpenGL
```

## How it was made

Project and direction: Anıl. The code was written with AI tools (Claude and Gemini); every change was
accepted only after measuring it on the real board. Commits written that way say `Generated-by: LLM`.
Nothing was taken from the vendor's closed driver or firmware: it was only timed from the outside.

This is not affiliated with Imagination Technologies, Allwinner, Orange Pi or the Mesa project. Please
don't send Mesa bug reports for it. People whose work this builds on: [CREDITS.md](CREDITS.md).

## Licence

The changes to Mesa and the tests: MPL-2.0. Mesa itself: MIT. Kernel module: GPL-2.0. Use it for anything,
write and make videos about it; if you distribute it, keep the notices and publish your changes to these
files. Details, and what applies to older versions: [LICENSE.md](LICENSE.md).
