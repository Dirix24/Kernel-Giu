// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <linux/reboot.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/sysinfo.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

static void poweroff(void)
{
	syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
		LINUX_REBOOT_CMD_POWER_OFF, 0);
	for (;;)
		pause();
}

static void check(int ok, const char *test)
{
	if (ok)
		return;
	fprintf(stderr, "GIU FAIL %s (errno=%d)\n", test, errno);
	poweroff();
}

#ifdef GIU_STAGE2
static void run_lab(const char *path)
{
	int status;
	pid_t child = fork();

	check(child >= 0, "fork");
	if (child == 0) {
		execl(path, path, NULL);
		_exit(127);
	}
	check(waitpid(child, &status, 0) == child && WIFEXITED(status) &&
	      WEXITSTATUS(status) == 0, path);
}
#endif

int main(void)
{
	struct utsname uts;
	struct sysinfo info;
	const struct timeval timeout = { .tv_sec = 2 };
	char sector[512], reply[8];
	int fd;
	struct ifreq loopback = { .ifr_name = "lo" };
	struct sockaddr_in peer = {
		.sin_family = AF_INET,
		.sin_port = htons(4071),
		.sin_addr.s_addr = htonl(INADDR_LOOPBACK),
	};

	check(mount("devtmpfs", "/dev", "devtmpfs", 0, NULL) == 0, "devtmpfs");
	fd = open("/dev/console", O_RDWR);
	check(fd >= 0, "console");
	for (int stream = STDIN_FILENO; stream <= STDERR_FILENO; stream++)
		check(dup2(fd, stream) == stream, "console redirect");
	if (fd > STDERR_FILENO)
		close(fd);
	setvbuf(stdout, NULL, _IOLBF, 0);
	check(mount("proc", "/proc", "proc", 0, NULL) == 0, "proc");
	check(uname(&uts) == 0 && sysinfo(&info) == 0 &&
	      info.totalram > 0 && sysconf(_SC_NPROCESSORS_ONLN) > 0, "system");
	printf("GIU SYSTEM %s %s cpus=%ld memory=%llu\n", uts.release,
	       uts.machine, sysconf(_SC_NPROCESSORS_ONLN),
	       (unsigned long long)info.totalram * info.mem_unit);
	fd = open("/dev/vda", O_RDONLY);
	check(fd >= 0 && read(fd, sector, sizeof(sector)) == sizeof(sector) &&
	      !memcmp(sector, "GIU-DISK", 8), "virtio disk");
	close(fd);
	puts("GIU STORAGE virtio sentinel verified");
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	check(fd >= 0 && ioctl(fd, SIOCGIFFLAGS, &loopback) == 0, "loopback flags");
	loopback.ifr_flags |= IFF_UP;
	check(setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 &&
	      ioctl(fd, SIOCSIFFLAGS, &loopback) == 0 &&
	      bind(fd, (struct sockaddr *)&peer, sizeof(peer)) == 0 &&
	      sendto(fd, "GIU-NET", 7, 0, (struct sockaddr *)&peer, sizeof(peer)) == 7 &&
	      recv(fd, reply, sizeof(reply), 0) == 7 &&
	      !memcmp(reply, "GIU-NET", 7), "UDP loopback");
	close(fd);
	puts("GIU NETWORK UDP loopback verified");
	fd = open("/probe.ko", O_RDONLY);
	check(fd >= 0 && syscall(SYS_finit_module, fd, "", 0) == 0, "module load");
	close(fd);
	check(syscall(SYS_delete_module, "probe", O_NONBLOCK) == 0, "module unload");
#ifdef GIU_STAGE2
	check(mount("sysfs", "/sys", "sysfs", 0, NULL) == 0, "sysfs");
	run_lab("/robot");
	run_lab("/latency");
	run_lab("/adaptive");
#endif
	printf("GIU PASS\n");
	fflush(stdout);
	poweroff();
	return 1;
}
