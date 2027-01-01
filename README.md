# Open GPU driver for the Allwinner A733 (PowerVR BXM-4-64)

Makes the open source Mesa driver (`pvr` Vulkan, OpenGL through `zink`) work and run fast on the
Orange Pi 4 Pro, with the board's own 6.6 kernel. No closed driver files are used or included.

**Status: draft, experimental.** Tested on one board. Not a conformant Vulkan driver. The full
Vulkan CTS list was run on the version of 26 December: 358,078 tests passed and 1 failed, because of the board's Vulkan
loader. GPU resets are rare but still happen (3 in that run). See [KNOWN_ISSUES.md](KNOWN_ISSUES.md).

## How fast is it?

vkmark, 1280x720 headless, both drivers at 1008 MHz on the same board, 3 seconds per scene,
median of three alternating sessions (1 January 2027). Higher is better.

| Scene | Vendor driver | This driver | Difference |
|---|---:|---:|---:|
| vertex, device-local=true | 826 | 1118 | +35.4% |
| vertex, device-local=false | 836 | 1118 | +33.7% |
| texture, anisotropy=0 | 858 | 1132 | +31.9% |
| texture, anisotropy=16 | 854 | 1100 | +28.8% |
| shading, gouraud | 689 | 881 | +27.9% |
| shading, blinn-phong | 658 | 860 | +30.7% |
| shading, phong | 565 | 789 | +39.6% |
| shading, cel | 546 | 726 | +33.0% |
| effect2d, edge | 556 | 598 | +7.6% |
| effect2d, blur | 228 | 227 | **-0.4%** |
| desktop | 643 | 837 | +30.2% |
| cube | 1120 | 1561 | +39.4% |
| clear | 1332 | 1828 | +37.2% |
| **Geometric mean** | | | **+28.2%** |

The three sessions alone gave +29.5%, +27.1% and +28.1%. On 26 December it was +25.5%. In the first and the third
session the vendor driver was slower than usual in `clear`, so the real number may be closer to +27%.

What changed since then, measured against our own previous version:

| Change | Effect on the 13 scenes |
|---|---|
| The CPU doesn't wait for the GPU every 16 jobs any more | `cube` +4.1%, mean +0.35% |
| Linear images get another 128 bytes per row if a row is a multiple of 1024 bytes | mean about +0.8% |
| Shaders write their result to the output registers directly | `desktop` +2.9%, `cel` and `phong` +1.8%, `edge` +1.4% |

**The second one depends on the size of the picture.** It was found at 1280x720, the size of this table. It also helps at a
width of 1024 (+0.6%), 1536 (+0.8%) and 2560 (+2.2%), does nothing at 1920, and costs 1.1% at 2048.

### Our own tests: work that games do and vkmark doesn't

**We wrote these tests ourselves.** vkmark has no scene for this kind of work, so changes that make a real game
faster don't show up in the table above. The tests time what cost the most in Half-Life 2. The skinned vertices come from
an optimisation which made the game faster, the transparent layers show where this driver is still behind. They are not
part of the average. The source is in `tests/`, so you can run them on your board.

Lower is better.

| Test | In a game | Vendor driver | This driver, before | This driver, now |
|---|---|---:|---:|---:|
| Skinned vertices (`kemik.c`) | Characters, each vertex follows 3 bones | not measured yet | 61.6 ns/vertex | **31.7 ns/vertex** |
| Transparent layer, textured and tinted, 1080p (`duman.c`) | Smoke, glass | **0.73 ms** | 2.5 ms | 2.4 ms |

"Before" is the version published here on 26 December. The vendor driver is still 3 to 4 times as fast with
transparent layers.

### Half-Life 2

The x86 game, through box64 and gl4es, at 720p. There is no vendor driver number for it. FPS, higher is better.

| Map | Before | Now | Now, with `oyun_cekirdek` |
|---|---:|---:|---:|
| `d1_canals_06` | 28 | 33 | 45 |
| `d1_trainstation_02` | 57 | 65 | 83 |

Not all of this is the driver:
- The new driver alone gave +6% in `d1_canals_06` and nothing in `d1_trainstation_02`.
- The rest of the step to "Now" is a background task of our board that took CPU time from the game. It got a lower
  priority.
- The last column is `tests/oyun_cekirdek.c`. It gives the two busy threads of the game a fast CPU core each. Without
  it, they often end up on the same one.
- Since 31 December it also puts zink's recording thread next to the thread that feeds it. Side by side, that took
  `d1_trainstation_02` from 82 to 87 FPS. `d1_canals_06` stayed the same, there the GPU is the limit.

The FPS are without copying the picture to the screen. At 1080p, `d1_canals_06` has about 30 FPS.

**New on 1 January 2027: the game's own OpenGL, without gl4es, and copying the picture to the screen.** Zink can give the
game desktop OpenGL directly. All at 720p in `d1_trainstation_02`. The rows without
copying were measured in turns several times, those with copying in one to three runs of three readings per version:

| How | Before | Now |
|---|---:|---:|
| OpenGL through zink, picture not copied | 65 | **71** |
| OpenGL through zink, picture copied to an X server without GPU access (Xvfb) | 11 | **67** (64 to 70) |
| gl4es, picture not copied | 88 | 86 (no change) |
| gl4es, picture copied to Xvfb | 12 | **78** (64 to 80) |

- The game used to wait for the GPU in every frame when the CPU presents the picture. Now the thread that presents does.
- The CPU read the picture from uncached memory: 28 ms per frame on a small core. There is cached memory now, and it takes
  1.3 ms. That also makes `glReadPixels()` faster. It needs access to `/dev/dma_heap/system`, see "Using it".
- The X server reads the picture directly from that memory now. Before, each frame went through the socket, and the game
  had to wait while it was sent. This step alone was 62 to 78 FPS.

### A PlayStation 2 emulator

ARMSX2 with NBA 2K11, in a match, at the original resolution. Averages of the first 30 seconds from the same saved state, two
runs each.

| | Before | Now |
|---|---:|---:|
| FPS | 8.2 and 8.3 | **32.1 and 32.5** |

The emulator has to read the pixel that it draws over. The chip can do that inside its tile memory, and the driver offers it now
(`VK_EXT_rasterization_order_attachment_access`). ARMSX2 only uses it on GPUs that it knows, so the emulator needed
a small change as well. Later runs were between 28 and 33 FPS, and with the last change 32 to 33.
We have no number for the vendor driver which was measured in the same way.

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

Programs that don't run as root need a rule for the cached memory. Without it everything works, but reading pictures back is slow.

```sh
echo 'SUBSYSTEM=="dma_heap", KERNEL=="system", GROUP="video", MODE="0660"' > /etc/udev/rules.d/70-a733-dma-heap.rules
udevadm control --reload; udevadm trigger --subsystem-match=dma_heap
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
