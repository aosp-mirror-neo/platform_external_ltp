// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2024 SUSE LLC Andrea Cervesato <andrea.cervesato@suse.com>
 */

/*\
 * Verify that lsm_set_self_attr syscall is raising errors when invalid data is
 * provided.
 */

#include "lsm_common.h"

static struct lsm_ctx *ctx;
static struct lsm_ctx *ctx_orig;
static struct lsm_ctx *ctx_null;
static uint32_t ctx_size;
static uint32_t ctx_size_small;
static uint32_t ctx_size_big;

static struct tcase {
	uint32_t attr;
	struct lsm_ctx **ctx;
	uint32_t *size;
	uint32_t flags;
	int exp_errno;
	char *msg;
} tcases[] = {
	{
		.attr = LSM_ATTR_CURRENT,
		.ctx = &ctx_null,
		.size = &ctx_size,
		.msg = "ctx is NULL",
	},
	{
		.attr = LSM_ATTR_CURRENT,
		.ctx = &ctx,
		.size = &ctx_size_small,
		.msg = "size is too small",
	},
	{
		.attr = LSM_ATTR_CURRENT,
		.ctx = &ctx,
		.size = &ctx_size_big,
		.exp_errno = E2BIG,
		.msg = "size is too big",
	},
	{
		.attr = LSM_ATTR_CURRENT,
		.ctx = &ctx,
		.size = &ctx_size,
		.flags = 1,
		.msg = "flags must be zero",
	},
	{
		.attr = -1000,
		.ctx = &ctx,
		.size = &ctx_size,
		.msg = "attr is invalid",
	}
};

static void run(unsigned int n)
{
	struct tcase *tc = &tcases[n];

	/* just in case lsm_set_self_attr() pass , we won't change
	 * LSM configuration for the following process
	 */
	memcpy(ctx, ctx_orig, LSM_CTX_SIZE_DEFAULT);

	if (tc->exp_errno) {
		TST_EXP_FAIL(lsm_set_self_attr(
			tc->attr, *tc->ctx, *tc->size, tc->flags),
			tc->exp_errno, "%s", tc->msg);
	} else {
		TST_EXP_EXPR(lsm_set_self_attr(
			tc->attr, *tc->ctx, *tc->size, tc->flags) == -1,
			"%s", tc->msg);
	}
}

static void setup(void)
{
	uint32_t size = LSM_CTX_SIZE_DEFAULT;
	int ret;

	verify_supported_attr_current();

	ctx_size_small = 1;
	ctx_size_big = tst_kernel_page_size() + 1;

	ret = lsm_get_self_attr(LSM_ATTR_CURRENT, ctx_orig, &size, 0);
	if (ret <= 0 || ctx_orig->len < sizeof(*ctx_orig))
		tst_brk(TBROK, "Can't read LSM current attribute");

	ctx_size = ctx_orig->len;
}

static struct tst_test test = {
	.test = run,
	.setup = setup,
	.tcnt = ARRAY_SIZE(tcases),
	.min_kver = "6.8",
	.bufs = (struct tst_buffers[]) {
		{&ctx, .size = LSM_CTX_SIZE_DEFAULT},
		{&ctx_orig, .size = LSM_CTX_SIZE_DEFAULT},
		{}
	},
};
