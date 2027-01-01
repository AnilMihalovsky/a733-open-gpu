# Known issues

**Not tested**
- Piglit has never been run.
- The full Vulkan CTS hasn't been run with the current version yet, only parts of it. See below.
- Memory imported from a camera or a video decoder. The CTS only covers imports from a DMA heap.
- Only one board (Orange Pi 4 Pro, 6 GB, kernel 6.6.98-vendor-sun60iw2) was used.
- The module built from this repository has not been loaded. Its code and data are byte-identical to the
  module that was tested, only the translated messages differ.

**Tested in the evening of 2027-01-01, with the current version**
- Vulkan CTS 1.4.7.1, the parts that have to do with the changes: all of blending, multisampling, fragment operations and
  discard, and a sample of 1/8 of render passes, drawing, synchronisation, images, memory and the compiler. 29,103 passed, 2 more
  with a warning, none failed. A run of the full list has been started.
- Our own tests of pictures, queries, synchronisation and random shaders are the same as before. New: `tests/zincir_sinav.c`
  builds long chains of jobs that wait for each other.
- Half-Life runs at the same speed as with the version of this morning (270 FPS at 720p).

**Tested on 2027-01-01, with the version of this morning**
- Vulkan CTS 1.4.7.1, parts of it: 49,753 tests of memory, copies and synchronisation, 600 of 2D views of 3D images and texture
  queries, and a sample of 1/150 of everything (2,623) passed. None failed, no GPU resets.
- OpenGL ES tests, a sample of 1/12: 7,089 passed, 19 with a warning, 791 not supported, none failed. Another 1,189 tests that
  read pictures and buffers back passed as well.
- 14 of 17 parts of the full Vulkan CTS: 317,414 tests passed, none failed, one GPU reset (in part 10, the cause isn't known).
  Parts 1 to 8 ran with the version just before the fix below. It was stopped there for the version of the evening.
- Fixed since the version of this morning: the cached memory type didn't have the `DEVICE_LOCAL` flag, which the specification
  asks for (`dEQP-VK.info.device_memory_properties`). Imported dma-bufs now use the type which is flushed and invalidated.
- Bugs found and fixed on the way. The first three are in unmodified Mesa as well:
  - Filtered sampling of a 2D view of a 3D image (`VK_EXT_image_2d_view_of_3d`) returned the last slice for every slice but
    the first (`tests/dilim_sinav.c`).
  - zink didn't invalidate the memory before it read an image back, and calculated wrong ranges. This only matters if
    the memory isn't coherent, which is new here.
  - The compiler could drop a value that should have been written to a shared register.
  - `textureSize()` was very slow: a full screen pass with it and `texelFetch()` took 6.7 ms, now 1.2 ms at 720p.
- New: dual source blending, `VK_EXT_rasterization_order_attachment_access`, and memory that the CPU reads through its cache
  (`tests/onbellek_sinav.c`).
- Presenting to a window was tested with the CTS for the first time (X11, with software presentation). In a sample of 1/3, 153
  passed, 9 failed and 5 failed only sometimes. Unmodified Mesa has the same kinds of failures on this board (153 passed,
  12 failed, 2 sometimes):
  - `present_id_wait` times out, 4 tests.
  - `maintenance1.release_images` with a window that is resized fails now and then, different ones in each run.
  - `surface.query_presentation_support`.

**Tested on 2026-12-31, with the version before**
- OpenGL ES tests (dEQP), for the first time: two samples of 1/12 of the lists for ES 2, 3 and 3.1.
  In the first one 84 tests failed. The bugs were fixed and the failing groups pass now. The second one, with the fixes:
  7,077 passed, 20 with a warning, 807 not supported, none failed, no GPU resets.
- They found these bugs, all fixed now:
  - Loading the contents of a slice of a 3D image read beyond the image. This returned zeros or reset the GPU.
    Unmodified Mesa has this bug as well.
  - If two programs used transform feedback at the same time, one could get the counters of the other. Unmodified Mesa has the
    same code.
  - `fract()` returned -0.0 for whole numbers.
  - Some scaled and mirrored copies into compressed images picked the wrong one of two neighbouring texels.
- `texelFetch()` used the filter of the texture, so it could mix neighbouring texels. Unmodified Mesa does this too. Fixed.
- New: ASTC textures. DXT textures are stored as ASTC, which takes a quarter of the memory. The hardware has no DXT. The colours can
  differ a little, and more if the alpha varies a lot within a few texels; `MESA_NO_S3TC_TRANSCODE=1` turns it off.

**Tested on 2026-12-30 to 31, with the version of 26 December**
- Vulkan CTS 1.4.7.1, the full list again: 358,078 tests passed (4 with a warning, 305 are expected to fail in Mesa's list
  for the BXS-4-64), 1 failed, 1 failed at first and passed when repeated, 2,857,044 were skipped because the
  feature isn't supported.
  - The failure is `info.device_extension_dependencies` again, caused by the Vulkan loader (see below). It passes
    with `VK_LOADER_DISABLE_INST_EXT_FILTER=1`.
  - The one that passed when repeated is a `robustness2` test with a null descriptor. Alone it passed 5 of 5 times.
- The run had 3 GPU reset messages in 2 places. The cause isn't known. The fault addresses all end in `e60`, so
  it may be one bug.
- An attempt the day before stopped because a test process hung in the kernel (`drm_sched_entity_kill`). It can't
  be killed, only a reboot removes it. The GPU kept working for the other programs. The cause is known now: a job
  can wait for a job of its own queue. If a timeout is reported at that moment, it waits forever. A fix for the module exists
  but hasn't been tested yet, so it isn't included.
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
