# Known issues

**Not tested**
- The Vulkan CTS has only been run in part, see below. The OpenGL ones (dEQP, piglit) have never been run.
- Only one board (Orange Pi 4 Pro, 6 GB, kernel 6.6.98-vendor-sun60iw2) was used.
- The module built from this repository has not been loaded. Its code and data are byte-identical to the
  module that was tested, only the translated messages differ.

**Tested on 2026-12-25**
- Endurance: 35 minutes of Half-Life 2, then 75 minutes of the tests in a loop. No GPU or kernel errors, no
  wrong results. This ran on the build before the last Mesa commit (a leak fix), which passed the same
  tests once.
- Leaks: creating and deleting textures, buffers, programs, queries and contexts 125 to 1500 times leaves no
  GPU memory behind (`tests/sizinti.c`).

- Vulkan CTS 1.4.7.1, three samples of 1% each (2026-12-25): 10,722 tests passed, none failed that aren't in
  Mesa's list of expected failures for the similar BXS-4-64 (2 were), about 85,700 were skipped because the
  feature isn't supported. No GPU resets. The first sample ever, on the first published build, had 27
  failures; 12 of them came from this driver and 15 from Mesa itself.

**Kernel module**
- Unloading the module doesn't stop the firmware properly.
- A GPU reset can deadlock in one path.
- The firmware watchdog has an inverted condition.
- One option that is not included (`fw_obj_cache`) was being tested when the board rebooted by itself.

**Memory**
- With OpenGL, closing a context can leave about 37 KB behind until the program exits. Unmodified Mesa does
  the same.

**Pictures**
- 4 of 2052 comparisons between compressed and uncompressed images differ (linear scaled blits of sRGB).
- Some frames of vkmark's phong scene differ by 1/255 between runs.

**Shader compiler**
- Very large shaders that run out of registers can fail to compile, or get wrong results if that
  happens in the part that runs once per draw.

**Slower than it should be**
- Transparent layers, see the README.
- A render pass that loads its depth buffer costs about 2.3 ms more at 1080p, for a reason not found yet.

If a program misbehaves, try `PVR_DEBUG=robust` first.
