// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define IIO "/sys/bus/iio/devices/iio:device0/"
#define INJECT IIO "in_distance_inject_mm"
#define RAW IIO "in_distance_raw"
#define MAX_SPEED 80
#define STOP_DISTANCE 300

struct proposal {
	int speed;
	long ns;
	long rss_kib;
};

static void require(bool ok, const char *test)
{
	if (!ok) {
		fprintf(stderr, "GIU ROBOT FAIL %s errno=%d\n", test, errno);
		exit(1);
	}
}

static int inject(const char *text, size_t length)
{
	int fd = open(INJECT, O_WRONLY);
	int ret;

	if (fd < 0)
		return -errno;
	ret = write(fd, text, length) == (ssize_t)length ? 0 : -errno;
	close(fd);
	return ret;
}

static int read_integer(FILE *stream, int low, int high, int *value)
{
	char line[32], *end;
	long number;

	if (!fgets(line, sizeof(line), stream))
		return -1;
	errno = 0;
	number = strtol(line, &end, 10);
	if (errno || end == line || strcmp(end, "\n") || number < low || number > high)
		return -1;
	*value = number;
	return 0;
}

static int sample(int *distance)
{
	FILE *file = fopen(RAW, "r");
	int result;

	if (!file)
		return -errno;
	result = read_integer(file, 20, 4000, distance);
	if (result)
		result = ferror(file) ? -errno : -EINVAL;
	fclose(file);
	return result;
}

static int load_model(const char *path, int *slope, int *offset)
{
	FILE *file = fopen(path, "r");
	char header[24];
	int ret = -1;

	if (!file)
		return -1;
	if (fgets(header, sizeof(header), file) && !strcmp(header, "GIU_LINEAR_V1\n") &&
	    !read_integer(file, 1, 100, slope) && !read_integer(file, -100, 100, offset) &&
	    fgetc(file) == EOF && !ferror(file))
		ret = 0;
	fclose(file);
	return ret;
}

static void infer(int output, int distance, const char *model)
{
	const struct rlimit memory = { 16 * 1024 * 1024, 16 * 1024 * 1024 };
	const struct rlimit cpu = { 1, 1 };
	struct proposal result = { 0 };
	struct timespec begin, finish;
	struct rusage usage;
	int slope, offset;
	volatile int prediction;

	if (setgroups(0, NULL) || setgid(65534) || setuid(65534) ||
	    prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) ||
	    setrlimit(RLIMIT_AS, &memory) || setrlimit(RLIMIT_CPU, &cpu))
		_exit(1);
	if (inject("1000\n", 5) != -EACCES || load_model(model, &slope, &offset))
		_exit(2);
	if (clock_gettime(CLOCK_MONOTONIC, &begin))
		_exit(3);
	prediction = (slope * distance) / 1000 + offset;
	if (clock_gettime(CLOCK_MONOTONIC, &finish) || getrusage(RUSAGE_SELF, &usage))
		_exit(3);
	result.speed = prediction;
	result.ns = (finish.tv_sec - begin.tv_sec) * 1000000000L +
		    finish.tv_nsec - begin.tv_nsec;
	result.rss_kib = usage.ru_maxrss;
	if (write(output, &result, sizeof(result)) != sizeof(result))
		_exit(4);
	_exit(0);
}

static bool propose(int distance, const char *model, struct proposal *result)
{
	int fds[2], status;
	pid_t child;
	struct pollfd readable;
	bool received;

	if (pipe2(fds, O_CLOEXEC))
		return false;
	child = fork();
	if (child == 0) {
		close(fds[0]);
		infer(fds[1], distance, model);
	}
	close(fds[1]);
	if (child < 0) {
		close(fds[0]);
		return false;
	}
	readable = (struct pollfd){ .fd = fds[0], .events = POLLIN };
	received = poll(&readable, 1, 500) == 1 &&
		   read(fds[0], result, sizeof(*result)) == sizeof(*result);
	close(fds[0]);
	if (!received)
		kill(child, SIGKILL);
	return waitpid(child, &status, 0) == child && WIFEXITED(status) &&
	       !WEXITSTATUS(status) && received;
}

static int authorized_speed(int sensor_status, int distance, bool proposal_ok, int speed)
{
	if (sensor_status || distance < STOP_DISTANCE || !proposal_ok ||
	    speed < 0 || speed > MAX_SPEED)
		return 0;
	return speed;
}

struct actuator {
	int speed;
	int position;
};

static void cycle(struct actuator *actuator, const char *scenario, const char *model,
		  int expected)
{
	struct proposal result = { 0 };
	int distance = 0, latest;
	int sensor_status = sample(&distance);
	bool ok = !sensor_status && propose(distance, model, &result);

	/* The reading can expire or change while the worker computes. */
	if (ok) {
		sensor_status = sample(&latest);
		if (!sensor_status && latest != distance)
			sensor_status = -ESTALE;
	}
	actuator->speed = authorized_speed(sensor_status, distance, ok, result.speed);
	actuator->position += actuator->speed;

	printf("GIU ROBOT %s sample_status=%d distance_mm=%d model_ok=%d proposal=%d "
	       "actuator=%d position=%d inference_ns=%ld model_peak_rss_kib=%ld\n",
	       scenario, sensor_status, distance, ok, result.speed, actuator->speed,
	       actuator->position, result.ns, result.rss_kib);
	require(actuator->speed == expected, scenario);
}

int main(void)
{
	struct actuator actuator = { 0 };
	int distance;

	require(sample(&distance) == -ENODATA, "uninitialized sensor");
	require(inject("1000\n", 5) == 0, "valid sample");
	require(inject("4001\n", 5) == -ERANGE, "high range");
	require(inject("19\n", 3) == -ERANGE, "low range");
	require(inject("bad\n", 4) == -EINVAL, "invalid syntax");
	require(inject("1000\0bad", 8) == -EINVAL, "embedded NUL");
	require(sample(&distance) == 0 && distance == 1000, "atomic rejection");
	cycle(&actuator, "clear", "/range-linear.txt", 20);
	require(authorized_speed(0, 1000, true, 81) == 0, "out-of-range proposal");
	cycle(&actuator, "malformed-model", "/invalid-model.txt", 0);
	require(inject("100\n", 4) == 0, "obstacle sample");
	cycle(&actuator, "obstacle", "/range-linear.txt", 0);
	require(sleep(2) == 0, "expiry wait");
	require(sample(&distance) == -ETIMEDOUT, "sample expired");
	cycle(&actuator, "link-lost", "/range-linear.txt", 0);
	require(inject("2000\n", 5) == 0, "sensor recovered");
	cycle(&actuator, "recovered", "/range-linear.txt", 40);
	require(actuator.position == 60, "simulated motion and stops");
	puts("GIU ROBOT PASS");
	return 0;
}
