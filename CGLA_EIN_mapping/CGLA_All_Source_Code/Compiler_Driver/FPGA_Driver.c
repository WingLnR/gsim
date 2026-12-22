/*
 * CGLA FPGA host driver
 *
 * This file intentionally follows the Demo_CGRA host-side style: the application
 * is compiled with -DARMZYNQ and the same CGLA mapping code writes the generated
 * instruction/data images into the FPGA IP through a Linux UIO mapping.
 *
 * Environment variables:
 *   CGLA_UIO_DEV   Linux UIO device, default: /dev/uio0
 *   CGLA_MAP_SIZE  mapped byte size, default: 0x20000
 */

#if defined(ARMZYNQ)

#include <sys/types.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include <string.h>

static int g_cgla_fd = -1;
static volatile U32 *g_cgla_regs = NULL;
static size_t g_cgla_map_size = CGLA_IP_MAP_SIZE;

static U32 parse_env_u32(const char *name, U32 default_value)
{
    const char *s = getenv(name);
    char *endp = NULL;
    unsigned long v;

    if (s == NULL || *s == '\0')
        return default_value;

    errno = 0;
    v = strtoul(s, &endp, 0);
    if (errno != 0 || endp == s || *endp != '\0' || v > 0xFFFFFFFFul)
        return default_value;

    return (U32)v;
}

int cgra_open(void)
{
    const char *dev = getenv("CGLA_UIO_DEV");
    void *map;

    if (g_cgla_regs != NULL)
        return 1;

    if (dev == NULL || *dev == '\0')
        dev = "/dev/uio0";

    g_cgla_map_size = (size_t)parse_env_u32("CGLA_MAP_SIZE", CGLA_IP_MAP_SIZE);
    if (g_cgla_map_size < CGLA_IP_MAP_SIZE) {
        fprintf(stderr,
                "[ARMZYNQ] CGLA_MAP_SIZE=0x%zx is too small; need at least 0x%X bytes\n",
                g_cgla_map_size, CGLA_IP_MAP_SIZE);
        return 0;
    }

    g_cgla_fd = open(dev, O_RDWR | O_SYNC);
    if (g_cgla_fd < 0) {
        fprintf(stderr, "[ARMZYNQ] open(%s) failed: %s\n", dev, strerror(errno));
        return 0;
    }

    map = mmap(NULL, g_cgla_map_size, PROT_READ | PROT_WRITE,
               MAP_SHARED, g_cgla_fd, 0);
    if (map == MAP_FAILED) {
        fprintf(stderr, "[ARMZYNQ] mmap(%s) failed: %s\n", dev, strerror(errno));
        close(g_cgla_fd);
        g_cgla_fd = -1;
        return 0;
    }

    g_cgla_regs = (volatile U32 *)map;
    printf("[ARMZYNQ] mapped %s, size=0x%zx bytes\n", dev, g_cgla_map_size);
    return 1;
}

void cgra_close(void)
{
    if (g_cgla_regs != NULL) {
        munmap((void *)g_cgla_regs, g_cgla_map_size);
        g_cgla_regs = NULL;
    }
    if (g_cgla_fd >= 0) {
        close(g_cgla_fd);
        g_cgla_fd = -1;
    }
}

void cgra_write32(U32 byte_offset, U32 value)
{
    if (g_cgla_regs == NULL) {
        fprintf(stderr, "[ARMZYNQ] write attempted before cgra_open()\n");
        exit(2);
    }
    if ((byte_offset & 3u) != 0u || byte_offset >= g_cgla_map_size) {
        fprintf(stderr, "[ARMZYNQ] invalid write offset 0x%08X\n", byte_offset);
        exit(2);
    }

    g_cgla_regs[byte_offset >> 2] = value;
    __sync_synchronize();
}

U32 cgra_read32(U32 byte_offset)
{
    U32 value;

    if (g_cgla_regs == NULL) {
        fprintf(stderr, "[ARMZYNQ] read attempted before cgra_open()\n");
        exit(2);
    }
    if ((byte_offset & 3u) != 0u || byte_offset >= g_cgla_map_size) {
        fprintf(stderr, "[ARMZYNQ] invalid read offset 0x%08X\n", byte_offset);
        exit(2);
    }

    __sync_synchronize();
    value = g_cgla_regs[byte_offset >> 2];
    __sync_synchronize();
    return value;
}

#endif /* ARMZYNQ */
