// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define ROOT "/cgroup/"
#define GROUP ROOT "giu-load/"
#define PRESSURE_LIMIT_US 10000

struct stats {
	unsigned long long pressure;
	unsigned long long usage;
};

static int write_value(const char *path, const char *value)
{
	int fd = open(path, O_WRONLY);
	ssize_t count;

	if (fd < 0)
		return -1;
	count = write(fd, value, strlen(value));
	close(fd);
	return count == (ssize_t)strlen(value) ? 0 : -1;
}

static int read_stat(const char *path, const char *key, int psi, unsigned long long *value)
{
	FILE *file = fopen(path, "r");
	char line[256];
	int status = -1;

	if (!file)
		return -1;
	while (fgets(line, sizeof(line), file)) {
		char *field;

		if (strncmp(line, key, strlen(key)))
			continue;
		field = psi ? strstr(line, "total=") : line + strlen(key);
		if (field && sscanf(field + (psi ? 6 : 0), "%llu", value) == 1)
			status = 0;
		break;
	}
	fclose(file);
	return status;
}

static int stats(struct stats *out)
{
	return read_stat(GROUP "cpu.pressure", "some ", 1, &out->pressure) ||
	       read_stat(GROUP "cpu.stat", "usage_usec ", 0, &out->usage);
}

static int observe(struct stats *delta)
{
	struct timespec duration = { .tv_nsec = 400000000 };
	struct stats before, after;

	if (stats(&before))
		return -1;
	while (nanosleep(&duration, &duration) < 0)
		if (errno != EINTR)
			return -1;
	if (stats(&after) || after.usage < before.usage || after.pressure < before.pressure)
		return -1;
	delta->pressure = after.pressure - before.pressure;
	delta->usage = after.usage - before.usage;
	return 0;
}

static void worker(int ready)
{
	char pid[24];
	cpu_set_t cpu;
	volatile unsigned long spin = 0;

	CPU_ZERO(&cpu);
	CPU_SET(0, &cpu);
	snprintf(pid, sizeof(pid), "%ld", (long)getpid());
	if (sched_setaffinity(0, sizeof(cpu), &cpu) ||
	    write_value(GROUP "cgroup.procs", pid) ||
	    write(ready, "1", 1) != 1)
		_exit(1);
	close(ready);
	for (;;)
		spin++;
}

int main(void)
{
	struct stats fixed, adaptive;
	pid_t load[2] = { 0 };
	int result = 1, ready[2];
	const char *quota;

	if (mount("none", ROOT, "cgroup2", 0, NULL) ||
	    write_value(ROOT "cgroup.subtree_control", "+cpu") ||
	    mkdir(GROUP, 0755) ||
	    write_value(GROUP "cpu.max", "max 100000") ||
	    pipe(ready))
		goto failed;
	for (size_t i = 0; i < 2; i++) {
		load[i] = fork();
		if (load[i] == 0) {
			close(ready[0]);
			worker(ready[1]);
		}
		if (load[i] < 0)
			break;
	}
	close(ready[1]);
	for (size_t i = 0; i < 2; i++) {
		char marker;

		if (read(ready[0], &marker, 1) != 1) {
			close(ready[0]);
			goto cleanup;
		}
	}
	close(ready[0]);
	if (observe(&fixed))
		goto cleanup;
	quota = fixed.pressure >= PRESSURE_LIMIT_US ? "20000 100000" : "max 100000";
	if (write_value(GROUP "cpu.max", quota) || observe(&adaptive))
		goto cleanup;
	printf("GIU ADAPTIVE fixed pressure_us=%llu usage_us=%llu\n",
	       fixed.pressure, fixed.usage);
	printf("GIU ADAPTIVE adaptive pressure_us=%llu usage_us=%llu quota=%s\n",
	       adaptive.pressure, adaptive.usage, quota);
	if (fixed.pressure >= PRESSURE_LIMIT_US && adaptive.usage < fixed.usage) {
		puts("GIU ADAPTIVE PASS");
		result = 0;
	}
cleanup:
	for (size_t i = 0; i < 2; i++) {
		if (load[i] > 0) {
			kill(load[i], SIGKILL);
			waitpid(load[i], NULL, 0);
		}
	}
	if (!result && (rmdir(GROUP) || umount(ROOT)))
		result = 1;
	if (!result)
		return 0;
failed:
	fprintf(stderr, "GIU ADAPTIVE FAIL errno=%d\n", errno);
	return 1;
}
