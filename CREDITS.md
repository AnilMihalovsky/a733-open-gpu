# Credits

**Mesa** (MIT), by the Mesa developers. The `pvr` driver and the PCO compiler are by Imagination
Technologies.

Included changes by others, with their authorship kept in the bundle:
- Icenowy Zheng: 4 compiler changes, from open Mesa merge requests
- ayiejosh: 3 compiler fixes. The instruction scheduler and the way fragment jobs are submitted are also
  adapted from [a733-powervr-fex](https://github.com/ayiejosh/a733-powervr-fex) (MIT)

**Kernel module** (GPL-2.0 or MIT): `drm/imagination` by Imagination Technologies, from the TI 6.12
tree, with later fixes from mainline Linux backported to 6.6. Authors of those fixes:
Alessio Belle, Brajesh Gupta, Brendan King, Chen Yufan, Gyeyoung Baek, Icenowy Zheng, Luigi Santivetti, Pengpeng Hou, Ryan Brue, Shuvam Pandey, Suyuan Wang.

It also contains copies of the kernel's DRM scheduler, GPUVM, exec and shmem helpers, by their
respective authors. The A733 power up sequence follows Allwinner's published GPL/MIT kernel code.
