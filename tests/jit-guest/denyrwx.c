/* Preload library for the RWX fallback test: refuse memory that is both
 * writable and executable, as SELinux deny_execmem or PaX MPROTECT do.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linux only. Build: cc -shared -fPIC -o denyrwx.so denyrwx.c
 */
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

static int denied;

static int writable_and_executable(int prot)
{
	if ((prot & (PROT_WRITE | PROT_EXEC)) != (PROT_WRITE | PROT_EXEC))
		return 0;
	if (!denied++)
		fputs("DENYRWX: refused a writable and executable mapping\n", stderr);
	errno = EACCES;
	return 1;
}

void *mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset)
{
	if (writable_and_executable(prot))
		return MAP_FAILED;
	return (void *)syscall(SYS_mmap, addr, length, prot, flags, fd, offset);
}

void *mmap64(void *addr, size_t length, int prot, int flags, int fd, off_t offset)
	__attribute__((alias("mmap")));

int mprotect(void *addr, size_t length, int prot)
{
	if (writable_and_executable(prot))
		return -1;
	return syscall(SYS_mprotect, addr, length, prot);
}
