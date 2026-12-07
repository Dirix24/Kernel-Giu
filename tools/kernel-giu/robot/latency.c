// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <errno.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define COUNT 256
#define PERIOD_NS 1000000L

static int compare(const void *a, const void *b)
{
	int64_t left = *(const int64_t *)a;
	int64_t right = *(const int64_t *)b;

	return (left > right) - (left < right);
}

static int measure(int policy, int loaded)
{
	const struct sched_param fifo = { .sched_priority = 10 };
	const struct sched_param normal = { 0 };
	struct timespec deadline, now;
	int64_t late[COUNT];
	int ret = -1;

	if (sched_setscheduler(0, policy, policy == SCHED_FIFO ? &fifo : &normal))
		return -1;
	if (clock_gettime(CLOCK_MONOTONIC, &deadline))
		goto restore;
	for (size_t i = 0; i < COUNT; i++) {
		deadline.tv_nsec += PERIOD_NS;
		if (deadline.tv_nsec >= 1000000000L) {
			deadline.tv_nsec -= 1000000000L;
			deadline.tv_sec++;
		}
		do {
			ret = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
		} while (ret == EINTR);
		if (ret || clock_gettime(CLOCK_MONOTONIC, &now)) {
			ret = -1;
			goto restore;
		}
		late[i] = (now.tv_sec - deadline.tv_sec) * INT64_C(1000000000) +
			  now.tv_nsec - deadline.tv_nsec;
		if (late[i] < 0) {
			ret = -1;
			goto restore;
		}
	}
	ret = 0;
restore:
	if (sched_setscheduler(0, SCHED_OTHER, &normal))
		return -1;
	if (ret)
		return -1;
	qsort(late, COUNT, sizeof(late[0]), compare);
	printf("GIU LATENCY policy=%s load=%d samples=%d period_ns=%ld "
	       "min_ns=%lld p50_ns=%lld p99_ns=%lld max_ns=%lld\n",
	       policy == SCHED_FIFO ? "FIFO" : "OTHER", loaded, COUNT, PERIOD_NS,
	       (long long)late[0], (long long)late[(COUNT - 1) / 2],
	       (long long)late[(COUNT - 1) * 99 / 100], (long long)late[COUNT - 1]);
	return 0;
}

int main(void)
{
	cpu_set_t cpu;
	pid_t load;
	int ret, ready[2], status;
	char started;

	CPU_ZERO(&cpu);
	CPU_SET(0, &cpu);
	if (sched_setaffinity(0, sizeof(cpu), &cpu) ||
	    measure(SCHED_OTHER, 0) || measure(SCHED_FIFO, 0) || pipe(ready))
		return 1;
	load = fork();
	if (load == 0) {
		const size_t length = 16 * 1024 * 1024;
		volatile unsigned char *memory = calloc(length, 1);

		close(ready[0]);
		if (!memory || write(ready[1], "R", 1) != 1)
			_exit(1);
		close(ready[1]);
		for (;;)
			for (size_t i = 0; i < length; i += 64)
				memory[i]++;
	}
	close(ready[1]);
	if (load < 0 || read(ready[0], &started, 1) != 1) {
		close(ready[0]);
		if (load > 0)
			waitpid(load, NULL, 0);
		return 1;
	}
	close(ready[0]);
	ret = measure(SCHED_OTHER, 1) || measure(SCHED_FIFO, 1);
	kill(load, SIGKILL);
	if (waitpid(load, &status, 0) != load || !WIFSIGNALED(status) || ret)
		return 1;
	puts("GIU LATENCY PASS");
	return 0;
}
