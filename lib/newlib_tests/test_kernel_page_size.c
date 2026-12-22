// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (c) 2026 Google LLC
 */

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

#include "tst_test.h"

static size_t read_smaps_kernel_page_size(void)
{
	size_t upage_size = getpagesize();
	unsigned long start, end, size_kb;
	char line[1024];
	uintptr_t addr;
	int found = 0;
	FILE *fp;
	void *map;

	map = SAFE_MMAP(NULL, upage_size, PROT_NONE,
			MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	addr = (uintptr_t)map;

	fp = fopen("/proc/self/smaps", "r");
	if (!fp) {
		SAFE_MUNMAP(map, upage_size);
		return 0;
	}

	while (fgets(line, sizeof(line), fp)) {
		if (sscanf(line, "%lx-%lx ", &start, &end) == 2) {
			found = start <= addr && addr < end;
			continue;
		}

		if (found && sscanf(line, "KernelPageSize: %lu kB", &size_kb) == 1) {
			fclose(fp);
			SAFE_MUNMAP(map, upage_size);
			return (size_t)size_kb * 1024;
		}
	}

	fclose(fp);
	SAFE_MUNMAP(map, upage_size);
	return 0;
}

static void do_test(void)
{
	size_t first, second, smaps_kpgsz;

	errno = EAGAIN;
	first = tst_kernel_page_size();
	TST_EXP_EQ_LI(errno, EAGAIN);

	if (first >= 4096 && (first & (first - 1)) == 0 && first <= INT_MAX)
		tst_res(TPASS, "tst_kernel_page_size() = %zu", first);
	else
		tst_res(TFAIL, "invalid tst_kernel_page_size() = %zu", first);

	errno = EINVAL;
	second = tst_kernel_page_size();
	TST_EXP_EQ_LI(errno, EINVAL);
	TST_EXP_EQ_LU(second, first);

	smaps_kpgsz = read_smaps_kernel_page_size();
	if (smaps_kpgsz)
		TST_EXP_EQ_LU(first, smaps_kpgsz);
}

static struct tst_test test = {
	.test_all = do_test,
};
