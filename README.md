# C Thread Pool (pthread)

A small, portable C11 thread pool built on POSIX pthreads. Supports blocking/non-blocking submit, waiting for idle, graceful and immediate shutdown.

## Build

```bash
make
```

## Run example

```bash
./examples/basic
```

## Usage

Include the public API and link with the static library:

```c
#include "threadpool.h"

void my_task(void *arg) { /* ... */ }

int main() {
    threadpool_t *pool = threadpool_create(4, 64);
    threadpool_submit(pool, my_task, NULL, true);
    threadpool_wait(pool);
    threadpool_shutdown(pool, true);
    threadpool_destroy(pool);
}
```

## API

See `include/threadpool.h`.

## Notes

- Requires pthreads (`-lpthread`).
- Designed for Linux/macOS. On Windows, use pthreads-w32 or adapt to Win32 threads.
