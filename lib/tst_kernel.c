/*
 * Copyright (c) 2017 Cyril Hrubis <chrubis@suse.cz>
 * Copyright (c) 2020-2021 Petr Vorel <pvorel@suse.cz>
 * Copyright (c) Linux Test Project, 2017-2024
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "config.h"

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/personality.h>
#include <sys/utsname.h>
#include <unistd.h>

#include "test.h"
#include "tst_atomic.h"
#include "tst_kernel.h"
#include "tso_safe_stdio.h"
#include "lapi/abisize.h"
#include "lapi/fcntl.h"
#ifdef HAVE_STRUCT_PROCMAP_QUERY
#include <linux/fs.h>
#endif
#include "lapi/ioctl.h"

static int get_kernel_bits_from_uname(struct utsname *buf)
{
	if (uname(buf)) {
		tst_brkm(TBROK | TERRNO, NULL, "uname()");
		return -1;
	}

	return strstr(buf->machine, "64") ? 64 : 32;
}

int tst_kernel_bits(void)
{
	struct utsname buf;
	static int kernel_bits;

	if (kernel_bits)
		return kernel_bits;

	kernel_bits = get_kernel_bits_from_uname(&buf);

	if (kernel_bits == -1)
		return -1;

	/*
	 * ARM64 (aarch64) defines 32-bit compatibility modes as
	 * armv8l and armv8b (little and big endian).
	 * s390x is 64bit but not contain 64 in the words.
	 */
	if (!strcmp(buf.machine, "armv8l") || !strcmp(buf.machine, "armv8b")
			|| !strcmp(buf.machine, "s390x"))
		kernel_bits = 64;

#ifdef __ANDROID__
	/* Android's bionic libc sets the PER_LINUX32 personality for all 32-bit
	 * programs. This will cause buf.machine to report as i686 even though
	 * the kernel itself is 64-bit.
	 */
	if (!strcmp(buf.machine, "i686") &&
			(personality(0xffffffff) & PER_MASK) == PER_LINUX32) {
		/* Set the personality back to the default. */
		if (personality(PER_LINUX) == -1) {
			tst_brkm(TBROK | TERRNO, NULL, "personality()");
			return -1;
		}

		/* Redo the uname check without the PER_LINUX32 personality to
		 * determine the actual kernel bits value.
		 */
		kernel_bits = get_kernel_bits_from_uname(&buf);
		if (kernel_bits == -1)
			return -1;

		/* Set the personality back to PER_LINUX32. */
		if (personality(PER_LINUX32) == -1) {
			tst_brkm(TBROK | TERRNO, NULL, "personality()");
			return -1;
		}
	}
#endif  /* __ANDROID__ */

	tst_resm(TINFO, "uname.machine=%s kernel is %ibit",
		 buf.machine, kernel_bits);

	return kernel_bits;
}

int tst_is_compat_mode(void)
{
	return TST_ABI != tst_kernel_bits();
}

bool tst_abi_bits(int abi)
{
	if (abi != 32 && abi != 64)
		tst_brkm(TBROK | TERRNO, NULL, "abi parameter can be only 32 or 64");

	return abi == TST_ABI;
}

static int tst_search_driver_(const char *driver, const char *file)
{
	struct stat st;
	char buf[PATH_MAX];
	char *path = NULL, *search = NULL, *sep = NULL;
	FILE *f;
	int ret = -1;

	struct utsname uts;

	if (uname(&uts)) {
		tst_brkm(TBROK | TERRNO, NULL, "uname() failed");
		return -1;
	}
	SAFE_ASPRINTF(NULL, &path, "/lib/modules/%s/%s", uts.release, file);

	if (stat(path, &st) || !(S_ISREG(st.st_mode) || S_ISLNK(st.st_mode))) {
		tst_resm(TWARN, "expected file %s does not exist or not a file", path);
		return -1;
	}

	if (access(path, R_OK)) {
		tst_resm(TWARN, "file %s cannot be read", path);
		return -1;
	}

	/* always search for x86_64 */
	char *fix = strstr(driver, "x86-64");

	if (fix)
		fix[3] = '_';

	SAFE_ASPRINTF(NULL, &search, "/%s.ko", driver);

	f = SAFE_FOPEN(NULL, path, "r");

	while (fgets(buf, sizeof(buf), f)) {
		/* cut dependencies after : */
		if ((sep = strchr(buf, ':')))
			*sep = 0;

		/* driver found */
		if (strstr(buf, search) != NULL) {
			ret = 0;
			break;
		}
	}

	SAFE_FCLOSE(NULL, f);
	free(search);
	free(path);

	return ret;
}

static int tst_search_driver(const char *driver, const char *file)
{
#ifdef __ANDROID__
	/*
	 * Android may not have properly installed modules.* files. We could
	 * search modules in /system/lib/modules, but to determine built-in
	 * drivers we need modules.builtin. Therefore assume all drivers are
	 * available.
	 */
	return 0;
#endif

	if (!tst_search_driver_(driver, file))
		return 0;

	int ret = -1;

	if (strrchr(driver, '-') || strrchr(driver, '_')) {
		char *driver2 = strdup(driver);
		char *ix = driver2;
		char find = '-', replace = '_';

		if (strrchr(driver, '_')) {
			find = '_';
			replace = '-';
		}

		while ((ix = strchr(ix, find)))
			*ix++ = replace;

		ret = tst_search_driver_(driver2, file);
		free(driver2);
	}

	return ret;
}

int tst_check_builtin_driver(const char *driver)
{
	return tst_search_driver(driver, "modules.builtin");
}

int tst_check_module_driver(const char *driver)
{
	return tst_search_driver(driver, "modules.dep");
}

int tst_check_driver(const char *driver)
{
	if (!tst_check_module_driver(driver) ||
	    !tst_check_builtin_driver(driver))
		return 0;

	return -1;
}

int tst_check_preempt_rt(void)
{
	struct utsname uval;

	uname(&uval);
	if (strstr(uval.version, "PREEMPT_RT"))
		return 1;
	return 0;
}

static int valid_page_size(uint64_t size)
{
	return size >= 4096 && (size & (size - 1)) == 0 && size <= INT_MAX;
}

static size_t procmap_query_page_size(uintptr_t addr)
{
	struct procmap_query query = {
		.size = sizeof(query),
		.query_addr = addr,
	};
	int fd, ret;

	fd = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return 0;

	ret = ioctl(fd, PROCMAP_QUERY, &query);
	close(fd);
	if (ret != 0)
		return 0;

	if (!valid_page_size(query.vma_page_size))
		return 0;

	return (size_t)query.vma_page_size;
}

static size_t smaps_kernel_page_size(uintptr_t addr)
{
	unsigned long start, end, size_kb;
	char line[1024];
	int found = 0;
	FILE *fp;

	fp = fopen("/proc/self/smaps", "r");
	if (!fp)
		return 0;

	while (fgets(line, sizeof(line), fp)) {
		if (sscanf(line, "%lx-%lx ", &start, &end) == 2) {
			found = start <= addr && addr < end;
			continue;
		}

		if (found && sscanf(line, "KernelPageSize: %lu kB", &size_kb) == 1) {
			fclose(fp);
			if (size_kb > INT_MAX / 1024)
				return 0;
			if (!valid_page_size((uint64_t)size_kb * 1024))
				return 0;
			return (size_t)size_kb * 1024;
		}
	}

	fclose(fp);
	return 0;
}

size_t tst_kernel_page_size(void)
{
	static tst_atomic_t kpage_size;
	int saved_errno;
	int32_t cached;
	size_t size = 0, upage_size;
	void *map;

	cached = tst_atomic_load(&kpage_size);
	if (cached > 0)
		return (size_t)cached;

	saved_errno = errno;
	upage_size = getpagesize();
	map = mmap(NULL, upage_size, PROT_NONE,
		   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (map != MAP_FAILED) {
		uintptr_t addr = (uintptr_t)map;

		size = procmap_query_page_size(addr);
		if (!size)
			size = smaps_kernel_page_size(addr);
		munmap(map, upage_size);
	}

	if (!size)
		size = upage_size;

	tst_atomic_store((int32_t)size, &kpage_size);
	errno = saved_errno;

	return size;
}
