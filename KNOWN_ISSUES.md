# Known issues

**Not tested**
- The OpenGL conformance tests (dEQP, piglit) have never been run. For the Vulkan CTS, see below.
- Memory imported from a camera or a video decoder. The CTS only covers imports from a DMA heap.
- Only one board (Orange Pi 4 Pro, 6 GB, kernel 6.6.98-vendor-sun60iw2) was used.
- The module built from this repository has not been loaded. Its code and data are byte-identical to the
  module that was tested, only the translated messages differ.

**Tested on 2026-12-30 to 31, with the current build**
- Vulkan CTS 1.4.7.1, the full list again: 358,078 tests passed (4 with a warning, 305 are expected to fail in Mesa's list
  for the BXS-4-64), 1 failed, 1 failed at first and passed when repeated, 2,857,044 were skipped because the
  feature isn't supported.
  - The failure is `info.device_extension_dependencies` again, caused by the Vulkan loader (see below). It passes
    with `VK_LOADER_DISABLE_INST_EXT_FILTER=1`.
  - The one that passed when repeated is a `robustness2` test with a null descriptor. Alone it passed 5 of 5 times.
- The run had 3 GPU reset messages in 2 places. The cause isn't known. The fault addresses all end in `e60`, so
  it may be one bug.
- An attempt the day before stopped because a test process hung in the kernel (`drm_sched_entity_kill`). It can't
  be killed, only a reboot removes it. The GPU kept working for the other programs. The cause isn't known.
- One hour of Half-Life 2 and one hour of the tests in a loop: no errors, 252 clean results.

**Tested on 2026-12-25**
- Endurance: 35 minutes of Half-Life 2, then 75 minutes of the tests in a loop. No GPU or kernel errors, no
  wrong results. This ran on the build before the last Mesa commit (a leak fix), which passed the same
  tests once.
- Leaks: creating and deleting textures, buffers, programs, queries and contexts 125 to 1500 times leaves no
  GPU memory behind (`tests/sizinti.c`).

- Vulkan CTS 1.4.7.1, the full list (2026-12-25 to 26, on an earlier build): 357,659 tests passed, 60 failed,
  160 failed which are in Mesa's list of expected failures for the similar BXS-4-64, about 2.86 million were
  skipped because the feature isn't supported. The 60 failures:
  - 56 came from one bug of this driver. `VK_EXT_map_memory_placed` mapped more than what was asked for and
    could overwrite another mapping. Fixed.
  - 3 needed memory which was imported from elsewhere (`dma_heap_memory`). It couldn't be mapped to the CPU,
    which is the same with unmodified Mesa, or to a GPU heap with 16 KB pages. Fixed.
  - 1 (`info.device_extension_dependencies`) is caused by the Vulkan loader of the board's Debian (1.4.309). It
    hides `VK_KHR_surface_maintenance1`, which it doesn't know yet.
- The 160 expected failures were three bugs which unmodified Mesa has as well. All 160 pass now:
  - 129 (`api.object_management`) needed `VK_EXT_pipeline_creation_cache_control`, which is supported now.
  - 28 used a view of only the depth or only the stencil part as an attachment.
  - 3 resolved into a slice of a 3D image. This wrote past the image and could reset the GPU.
- The full run also had 17 GPU resets. 16 came from the 3D image bug above. The cause of the last one isn't
  known.
- Compiled shaders are cached on disk. This was checked with 7,439 passing CTS tests, by compiling the cached
  shaders again and comparing them (`PVR_DEBUG=verify_cache`): no differences.
- `min()`, `max()` and `clamp()` with NaN are tested by `tests/nan_sinav.c`. The CTS doesn't notice if the driver
  gets this wrong.
- With all fixes, the failing groups and samples of 1% passed. The last two samples, before the shader cache
  was added, had 7,274 tests, no failures and no GPU resets. The full list was run again
  on 2026-12-30, see above.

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
- Loading a depth buffer is still slower than not loading it, but 24-bit and 32-bit float depth buffers are
  compressed now. In a test at 1080p, a frame which loads one went from about 5.5 ms to 3.5 ms. Half-Life 2 and
  vkmark don't change. D16 and D32S8 aren't compressed. Vulkan programs don't get it for D24S8, only OpenGL
  ones do. `PVR_DEBUG=no_ds_compress` turns it off.

If a program misbehaves, try `PVR_DEBUG=robust` first.
