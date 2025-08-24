#define _GNU_SOURCE
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <assert.h>

#include "../include/threadpool.h"

#ifndef UNUSED
#define UNUSED(x) (void)(x)
#endif

typedef struct threadpool_task {
	threadpool_task_fn function;
	void *user_data;
} threadpool_task_t;

struct threadpool {
	pthread_t *workers;
	size_t num_workers;

	threadpool_task_t *tasks;
	size_t queue_capacity;
	size_t queue_size;
	size_t queue_head;
	size_t queue_tail;

	pthread_mutex_t mutex;
	pthread_cond_t cond_not_empty;
	pthread_cond_t cond_not_full;
	pthread_cond_t cond_idle;

	bool shutdown;
	bool finish_pending;
	size_t active_workers; // workers currently executing a task
};

static void *threadpool_worker_main(void *arg);

static int cond_wait_interruptible(pthread_cond_t *cond, pthread_mutex_t *mutex) {
	int rc;
	while ((rc = pthread_cond_wait(cond, mutex)) == EINTR) {
		continue;
	}
	return rc;
}

threadpool_t *threadpool_create(size_t num_threads, size_t queue_capacity) {
	if (num_threads == 0 || queue_capacity == 0) {
		return NULL;
	}

	threadpool_t *pool = (threadpool_t *)calloc(1, sizeof(threadpool_t));
	if (!pool) {
		return NULL;
	}

	pool->num_workers = num_threads;
	pool->queue_capacity = queue_capacity;

	pool->workers = (pthread_t *)calloc(num_threads, sizeof(pthread_t));
	pool->tasks = (threadpool_task_t *)calloc(queue_capacity, sizeof(threadpool_task_t));
	if (!pool->workers || !pool->tasks) {
		free(pool->workers);
		free(pool->tasks);
		free(pool);
		return NULL;
	}

	if (pthread_mutex_init(&pool->mutex, NULL) != 0 ||
		pthread_cond_init(&pool->cond_not_empty, NULL) != 0 ||
		pthread_cond_init(&pool->cond_not_full, NULL) != 0 ||
		pthread_cond_init(&pool->cond_idle, NULL) != 0) {
		pthread_mutex_destroy(&pool->mutex);
		pthread_cond_destroy(&pool->cond_not_empty);
		pthread_cond_destroy(&pool->cond_not_full);
		pthread_cond_destroy(&pool->cond_idle);
		free(pool->workers);
		free(pool->tasks);
		free(pool);
		return NULL;
	}

	for (size_t i = 0; i < num_threads; ++i) {
		int rc = pthread_create(&pool->workers[i], NULL, threadpool_worker_main, pool);
		if (rc != 0) {
			// best effort: signal shutdown and join already created workers
			pthread_mutex_lock(&pool->mutex);
			pool->shutdown = true;
			pool->finish_pending = false;
			pthread_cond_broadcast(&pool->cond_not_empty);
			pthread_mutex_unlock(&pool->mutex);
			for (size_t j = 0; j < i; ++j) {
				pthread_join(pool->workers[j], NULL);
			}
			pthread_mutex_destroy(&pool->mutex);
			pthread_cond_destroy(&pool->cond_not_empty);
			pthread_cond_destroy(&pool->cond_not_full);
			pthread_cond_destroy(&pool->cond_idle);
			free(pool->workers);
			free(pool->tasks);
			free(pool);
			return NULL;
		}
	}

	return pool;
}

threadpool_result_t threadpool_submit(threadpool_t *pool,
                                      threadpool_task_fn function,
                                      void *user_data,
                                      bool block_if_full) {
	if (!pool || !function) {
		return THREADPOOL_ERR_INVALID;
	}

	pthread_mutex_lock(&pool->mutex);
	while (!pool->shutdown && pool->queue_size == pool->queue_capacity) {
		if (!block_if_full) {
			pthread_mutex_unlock(&pool->mutex);
			return THREADPOOL_ERR_QUEUE_FULL;
		}
		cond_wait_interruptible(&pool->cond_not_full, &pool->mutex);
	}

	if (pool->shutdown) {
		pthread_mutex_unlock(&pool->mutex);
		return THREADPOOL_ERR_SHUTDOWN;
	}

	pool->tasks[pool->queue_tail].function = function;
	pool->tasks[pool->queue_tail].user_data = user_data;
	pool->queue_tail = (pool->queue_tail + 1) % pool->queue_capacity;
	pool->queue_size++;

	pthread_cond_signal(&pool->cond_not_empty);
	pthread_mutex_unlock(&pool->mutex);
	return THREADPOOL_OK;
}

threadpool_result_t threadpool_wait(threadpool_t *pool) {
	if (!pool) return THREADPOOL_ERR_INVALID;
	pthread_mutex_lock(&pool->mutex);
	while (pool->queue_size > 0 || pool->active_workers > 0) {
		cond_wait_interruptible(&pool->cond_idle, &pool->mutex);
	}
	pthread_mutex_unlock(&pool->mutex);
	return THREADPOOL_OK;
}

threadpool_result_t threadpool_shutdown(threadpool_t *pool, bool finish_pending) {
	if (!pool) return THREADPOOL_ERR_INVALID;
	pthread_mutex_lock(&pool->mutex);
	pool->shutdown = true;
	pool->finish_pending = finish_pending;
	if (!finish_pending) {
		// discard pending tasks
		pool->queue_head = 0;
		pool->queue_tail = 0;
		pool->queue_size = 0;
	}
	pthread_cond_broadcast(&pool->cond_not_empty);
	pthread_cond_broadcast(&pool->cond_not_full);
	pthread_mutex_unlock(&pool->mutex);

	for (size_t i = 0; i < pool->num_workers; ++i) {
		pthread_join(pool->workers[i], NULL);
	}
	return THREADPOOL_OK;
}

void threadpool_destroy(threadpool_t *pool) {
	if (!pool) return;
	// If not shutdown yet, do graceful shutdown
	pthread_mutex_lock(&pool->mutex);
	bool already_shutdown = pool->shutdown;
	pthread_mutex_unlock(&pool->mutex);
	if (!already_shutdown) {
		threadpool_shutdown(pool, true);
	}

	pthread_mutex_destroy(&pool->mutex);
	pthread_cond_destroy(&pool->cond_not_empty);
	pthread_cond_destroy(&pool->cond_not_full);
	pthread_cond_destroy(&pool->cond_idle);
	free(pool->workers);
	free(pool->tasks);
	free(pool);
}

static void *threadpool_worker_main(void *arg) {
	threadpool_t *pool = (threadpool_t *)arg;
	for (;;) {
		pthread_mutex_lock(&pool->mutex);
		while (pool->queue_size == 0 && !pool->shutdown) {
			cond_wait_interruptible(&pool->cond_not_empty, &pool->mutex);
		}

		if (pool->shutdown && (pool->queue_size == 0 || !pool->finish_pending)) {
			pthread_mutex_unlock(&pool->mutex);
			break; // exit thread
		}

		// fetch task
		threadpool_task_t task = {0};
		if (pool->queue_size > 0) {
			task = pool->tasks[pool->queue_head];
			pool->queue_head = (pool->queue_head + 1) % pool->queue_capacity;
			pool->queue_size--;
			pool->active_workers++;
			pthread_cond_signal(&pool->cond_not_full);
		}
		pthread_mutex_unlock(&pool->mutex);

		if (task.function) {
			task.function(task.user_data);
			pthread_mutex_lock(&pool->mutex);
			pool->active_workers--;
			if (pool->queue_size == 0 && pool->active_workers == 0) {
				pthread_cond_broadcast(&pool->cond_idle);
			}
			pthread_mutex_unlock(&pool->mutex);
		}
	}
	return NULL;
}