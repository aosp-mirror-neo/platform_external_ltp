// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (c) Linux Test Project, 2002-2022
 * Copyright (c) International Business Machines Corp., 2001
 */

/*\
 * Verify that write(2) fails with errno EAGAIN when attempt to write to fifo
 * opened in O_NONBLOCK mode.
 */

#include <sys/stat.h>
#include <fcntl.h>
#include <signal.h>
#include <setjmp.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "tst_test.h"
#include "lapi/fcntl.h"

static char fifo[100];
static int rfd, wfd;
static int pipe_size;
static char *wbuf;

static void verify_write(void)
{
	TST_EXP_FAIL2(write(wfd, wbuf, pipe_size), EAGAIN);
}

static void setup(void)
{
	sprintf(fifo, "%s.%d", fifo, getpid());

	SAFE_MKNOD(fifo, S_IFIFO | 0777, 0);

	rfd = SAFE_OPEN(fifo, O_RDONLY | O_NONBLOCK);
	wfd = SAFE_OPEN(fifo, O_WRONLY | O_NONBLOCK);

	pipe_size = SAFE_FCNTL(wfd, F_GETPIPE_SZ);
	wbuf = SAFE_MALLOC(pipe_size);
	memset(wbuf, 'x', pipe_size);
	SAFE_WRITE(SAFE_WRITE_ALL, wfd, wbuf, pipe_size);
}

static void cleanup(void)
{
	free(wbuf);

	if (rfd > 0)
		SAFE_CLOSE(rfd);

	if (wfd > 0)
		SAFE_CLOSE(wfd);
}

static struct tst_test test = {
	.needs_tmpdir = 1,
	.setup = setup,
	.cleanup = cleanup,
	.test_all = verify_write,
};
