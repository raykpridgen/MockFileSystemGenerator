#ifndef MFSG_WORKER_H
#define MFSG_WORKER_H

#include "mfsg_static_tree.h"
#include "pcg_basic.h"
#include <pthread.h>
#include <stdint.h>

/* =========================================================================== */
/* Batch and queue types                                                       */
/* =========================================================================== */

/* Identifies the kind of work a batch represents */
typedef enum {
    BATCH_FILES,
    BATCH_SYMLINKS
} batch_type_t;

/**
 * A work batch: a contiguous slice of a node-pointer array.
 * nodes[start .. end-1] are the nodes this batch covers.
 */
typedef struct {
    batch_type_t type;
    st_node_t  **nodes;         /* base pointer (into file or symlink array) */
    int          start;         /* first index (inclusive) */
    int          end;           /* past-the-end index (exclusive) */
    int64_t      total_size;    /* cumulative byte size (meaningful for files) */
} work_batch_t;

/**
 * Thread-safe FIFO work queue.
 *
 * Workers block on not_empty until work arrives or shutdown is set.
 * The master blocks on all_done until count == 0 && pending == 0.
 */
typedef struct {
    work_batch_t **items;
    int   head;
    int   tail;
    int   count;
    int   capacity;
    int   pending;              /* batches currently being processed */
    int   shutdown;
    pthread_mutex_t mutex;
    pthread_cond_t  not_empty;  /* signaled when work available or shutdown */
    pthread_cond_t  all_done;   /* signaled when count==0 && pending==0 */
} work_queue_t;

/* =========================================================================== */
/* Per-worker context                                                          */
/* =========================================================================== */

typedef struct {
    int              id;
    pcg32_random_t   rng;       /* independent PCG state (reproducible) */
    work_queue_t    *queue;
    const char      *root_path;
    pthread_t        thread;
} worker_t;

/* =========================================================================== */
/* Queue operations                                                            */
/* =========================================================================== */

int            wq_init(work_queue_t *q, int capacity);
void           wq_destroy(work_queue_t *q);
int            wq_enqueue(work_queue_t *q, work_batch_t *batch);
work_batch_t  *wq_dequeue(work_queue_t *q);     /* blocks until work or shutdown */
void           wq_mark_done(work_queue_t *q);    /* worker calls after processing */
void           wq_wait_all_done(work_queue_t *q);/* master blocks until phase done */
void           wq_shutdown(work_queue_t *q);

/* =========================================================================== */
/* Worker entry point and batch processors                                     */
/* =========================================================================== */

void *worker_thread(void *arg);
void  worker_process_file_batch(worker_t *w, work_batch_t *batch);
void  worker_process_symlink_batch(worker_t *w, work_batch_t *batch);

#endif /* MFSG_WORKER_H */
