// SPDX-License-Identifier: GPL-2.0
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <stdio.h>
#include <sys/mount.h>
#include <unistd.h>

static void show(const char *path, int first_only)
{
	char line[256];
	FILE *file = fopen(path, "r");
	if (!file) {
		perror(path);
		return;
	}
	while (fgets(line, sizeof(line), file)) {
		fputs(line, stdout);
		if (first_only)
			break;
	}
	fclose(file);
}

static void check_root(void)
{
	char buf[512], *arg;
	struct statvfs info;
	FILE *cmdline = fopen("/proc/cmdline", "r");
	int fd;
	if (!cmdline)
		return;
	if (!fgets(buf, sizeof(buf), cmdline))
		buf[0] = 0;
	fclose(cmdline);
	arg = strtok(buf, " \t\n");
	while (arg && strcmp(arg, "ap80_nand=root"))
		arg = strtok(NULL, " \t\n");
	if (!arg)
		return;
	show("/proc/mtd", 0);
	if (mount("ubi0:rootfs", "/stock", "ubifs",
		  MS_RDONLY | MS_NODEV | MS_NOSUID | MS_NOEXEC, "chk_data_crc")) {
		perror("mount /stock");
		return;
	}
	if (statvfs("/stock", &info) || !(info.f_flag & ST_RDONLY)) {
		puts("AP80 root mount check failed");
		return;
	}
	puts("AP80 UBIFS mounted read-only");
#ifdef AP80_FIXTURE
	fd = open("/stock/probe", O_RDONLY | O_NOFOLLOW);
	if (fd >= 0 && read(fd, buf, 13) == 13 && !memcmp(buf, "AP80-ROOT-OK\n", 13)) {
		int wr = open("/stock/probe", O_WRONLY);
		if (wr < 0 && errno == EROFS)
			puts("AP80-UBI-PASS");
		if (wr >= 0)
			close(wr);
	}
#else
	fd = open("/stock", O_RDONLY | O_DIRECTORY);
	if (fd >= 0) {
		struct stat st;
		if (!fstatat(fd, "linuxrc", &st, AT_SYMLINK_NOFOLLOW))
			puts("AP80 stock linuxrc entry present");
	}
#endif
	if (fd >= 0)
		close(fd);
}

int main(void)
{
	/* Linux 3.10 MIPS o32 evdev wire format, independent of libc time_t. */
	struct {
		int sec, usec;
		unsigned short type, code;
		int value;
	} event;
	int fd;
	setbuf(stdout, NULL);
	puts("AP80 RAM diagnostics");
	if (mount("proc", "/proc", "proc", MS_RDONLY, NULL))
		perror("proc");
	show("/proc/version", 1);
	show("/proc/meminfo", 1);
	check_root();
	show("/proc/ap80_slcd", 0);
	show("/proc/bus/input/devices", 0);
	if (mount("devtmpfs", "/dev", "devtmpfs", 0, NULL))
		perror("devtmpfs");
	fd = open("/dev/input/event0", O_RDONLY);
	if (fd < 0)
		perror("event0");
	else {
		puts("Listening for keys");
		while (read(fd, &event, sizeof(event)) == sizeof(event))
			if (event.type == 1)
				printf("key %u value %d\n", event.code, event.value);
		perror("evdev read");
	}
	for (;;)
		pause();
}
