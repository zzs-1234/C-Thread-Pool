#define _XOPEN_SOURCE 700
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include "../include/threadpool.h"

static void work(void *arg) {
	int id = *(int *)arg;
	// simulate some work (~50ms)
	struct timespec ts; ts.tv_sec = 0; ts.tv_nsec = 50L * 1000L * 1000L;
	nanosleep(&ts, NULL);
	printf("task %d done\n", id);
}

int main(void) {
	threadpool_t *pool = threadpool_create(4, 16);
	if (!pool) {
		fprintf(stderr, "failed to create thread pool\n");
		return 1;
	}

	int n = 20;
	int *ids = (int *)malloc(sizeof(int) * n);
	if (!ids) return 1;
	for (int i = 0; i < n; ++i) {
		ids[i] = i;
		threadpool_result_t rc = threadpool_submit(pool, work, &ids[i], true);
		if (rc != THREADPOOL_OK) {
			fprintf(stderr, "submit failed: %d\n", rc);
		}
	}

	threadpool_wait(pool);
	threadpool_shutdown(pool, true);
	threadpool_destroy(pool);
	free(ids);
	return 0;
}