// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <linux/reboot.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/syscall.h>
#include <termios.h>
#include <unistd.h>

static void finish(int success)
{
	puts(success ? "GIU UART PASS" : "GIU UART FAIL");
	fflush(stdout);
	syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
		LINUX_REBOOT_CMD_POWER_OFF, 0);
	for (;;)
		pause();
}

static int read_line(int fd, char *line, size_t capacity)
{
	size_t length = 0;
	char byte;
	int valid = 1;

	/* Drain oversized or non-printable frames through the next newline. */
	while (read(fd, &byte, 1) == 1) {
		if (byte == '\n') {
			line[length] = '\0';
			return valid;
		}
		if (length + 1 == capacity || byte < ' ' || byte > '~')
			valid = 0;
		else
			line[length++] = byte;
	}
	return -1;
}

static int actuator_command(const char *line)
{
	const char *number;
	char *end;
	long value;

	if (strncmp(line, "ACTUATOR ", 9))
		return -1;
	number = line + 9;
	if (*number < '0' || *number > '9')
		return -1;
	errno = 0;
	value = strtol(number, &end, 10);
	if (errno || *end || value > 100)
		return -1;
	return value;
}

int main(void)
{
	struct termios serial;
	char line[32];
	int console, fd, rejected = 0, applied = 0, position = 0;

	if (mount("devtmpfs", "/dev", "devtmpfs", 0, NULL))
		finish(0);
	console = open("/dev/console", O_RDWR);
	if (console < 0 || dup2(console, STDOUT_FILENO) != STDOUT_FILENO)
		finish(0);
	if (console > STDOUT_FILENO)
		close(console);
	fd = open("/dev/ttyS1", O_RDWR | O_NOCTTY);
	if (fd < 0 || tcgetattr(fd, &serial))
		finish(0);
	cfmakeraw(&serial);
	if (cfsetspeed(&serial, B115200) || tcsetattr(fd, TCSANOW, &serial))
		finish(0);
	#ifdef GIU_NODE
	if (dprintf(fd, "SENSOR %s 42\n", GIU_NODE) < 0)
#else
	if (dprintf(fd, "SENSOR 42\n") < 0)
#endif
		finish(0);

	for (int i = 0; i < 4; i++) {
		struct pollfd pending = { .fd = fd, .events = POLLIN };
		int frame, requested;

		if (i == 3) {
			if (poll(&pending, 1, 1000) != 0)
				finish(0);
			position = 0;
			if (dprintf(fd, "STOP 0\n") < 0)
				finish(0);
#ifdef GIU_NODE
			if (read_line(fd, line, sizeof(line)) != 1 || strcmp(line, "SAMPLE"))
				finish(0);
			if (dprintf(fd, "SENSOR %s 42\n", GIU_NODE) < 0)
				finish(0);
#endif
		}
		frame = read_line(fd, line, sizeof(line));
		requested = frame == 1 ? actuator_command(line) : -1;

		if (frame < 0)
			finish(0);
		if (requested < 0) {
			rejected++;
			if (dprintf(fd, "REJECT %d\n", position) < 0)
				finish(0);
			continue;
		}
		position = requested;
		applied++;
		if (dprintf(fd, "APPLIED %d\n", position) < 0)
			finish(0);
	}
	if (tcdrain(fd))
		finish(0);
	close(fd);
	finish(rejected == 2 && applied == 2 && position == 40);
}
