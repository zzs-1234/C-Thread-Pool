#ifndef THREADPOOL_H
#define THREADPOOL_H

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Thread pool opaque type
typedef struct threadpool threadpool_t;

// Task function signature
typedef void (*threadpool_task_fn)(void *user_data);

// Error codes returned by thread pool API
typedef enum threadpool_result {
    THREADPOOL_OK = 0,
    THREADPOOL_ERR_INVALID = -1,
    THREADPOOL_ERR_NOMEM = -2,
    THREADPOOL_ERR_SHUTDOWN = -3,
    THREADPOOL_ERR_QUEUE_FULL = -4
} threadpool_result_t;

// Create a thread pool with given number of worker threads and task queue capacity.
// Returns NULL on failure.
threadpool_t *threadpool_create(size_t num_threads, size_t queue_capacity);

// Submit a task to the thread pool. Returns 0 on success.
// If the queue is full and block_if_full is true, this call will block until space is available.
// If block_if_full is false and the queue is full, returns THREADPOOL_ERR_QUEUE_FULL.
// If the pool is shutting down, returns THREADPOOL_ERR_SHUTDOWN.
threadpool_result_t threadpool_submit(threadpool_t *pool,
                                      threadpool_task_fn function,
                                      void *user_data,
                                      bool block_if_full);

// Wait until all queued tasks are processed and workers are idle.
threadpool_result_t threadpool_wait(threadpool_t *pool);

// Shutdown the pool.
// If finish_pending is true, workers will finish all queued tasks before exiting.
// If false, pending tasks are discarded and workers exit promptly.
threadpool_result_t threadpool_shutdown(threadpool_t *pool, bool finish_pending);

// Destroy the pool object and free resources. If the pool has not been shut down,
// this performs a graceful shutdown (finish_pending=true) before freeing.
void threadpool_destroy(threadpool_t *pool);

#ifdef __cplusplus
}
#endif

#endif // THREADPOOL_H