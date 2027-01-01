// SPDX-License-Identifier: GPL-2.0
#include <fcntl.h>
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
