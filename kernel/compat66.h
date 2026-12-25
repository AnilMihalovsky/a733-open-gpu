/* Compatibility with Linux 6.6 */
#ifndef PVR_COMPAT66_H
#define PVR_COMPAT66_H
#include "rename66.h"
#include <linux/string.h>
#include <linux/sizes.h>
#include <linux/list.h>
#ifndef SZ_128G
#define SZ_128G _AC(0x2000000000, ULL)
#endif
static inline bool mem_is_zero(const void *s, size_t n)
{
	return !memchr_inv(s, 0, n);
}
#ifndef drm_gem_for_each_gpuvm_bo
#define drm_gem_for_each_gpuvm_bo(entry__, obj__) \
	list_for_each_entry(entry__, &(obj__)->gpuva.list, list.entry.gem)
#define drm_gem_for_each_gpuvm_bo_safe(entry__, next__, obj__) \
	list_for_each_entry_safe(entry__, next__, &(obj__)->gpuva.list, list.entry.gem)
#endif
#endif
