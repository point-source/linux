/*
 * mmio32: 32-bit MMIO peek/poke through /dev/mem (needs root and the
 * iomem=relaxed boot arg, because the ATC PHY regions are claimed by
 * the kernel and CONFIG_IO_STRICT_DEVMEM=y).
 *
 *   mmio32 <phys>                read one 32-bit word
 *   mmio32 <phys> <value> [n]    write <value>, n times (default 1),
 *                                then read back
 *
 * All accesses are single aligned 32-bit loads/stores; Apple MMIO
 * does not tolerate narrower accesses.
 * Written with LLM assistance for the T6041 USB4 DP tunnel tests.
 */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	uint64_t phys, page;
	volatile uint32_t *reg;
	void *map;
	long psz = sysconf(_SC_PAGESIZE);
	int fd, n = 1;

	if (argc < 2) {
		fprintf(stderr, "usage: %s <phys> [value [count]]\n", argv[0]);
		return 2;
	}
	phys = strtoull(argv[1], NULL, 16);
	if (phys & 3) {
		fprintf(stderr, "unaligned address\n");
		return 2;
	}
	page = phys & ~(uint64_t)(psz - 1);

	fd = open("/dev/mem", O_RDWR | O_SYNC);
	if (fd < 0) {
		perror("/dev/mem");
		return 1;
	}
	map = mmap(NULL, psz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, page);
	if (map == MAP_FAILED) {
		perror("mmap (boot with iomem=relaxed?)");
		return 1;
	}
	reg = (volatile uint32_t *)((char *)map + (phys - page));

	if (argc >= 3) {
		uint32_t val = strtoul(argv[2], NULL, 16);

		if (argc >= 4)
			n = atoi(argv[3]);
		for (int i = 0; i < n; i++)
			*reg = val;
		printf("0x%llx <- 0x%08x x%d\n", (unsigned long long)phys, val, n);
	}
	printf("0x%llx = 0x%08x\n", (unsigned long long)phys, *reg);
	munmap(map, psz);
	close(fd);
	return 0;
}
