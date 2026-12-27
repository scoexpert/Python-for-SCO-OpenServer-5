/* Named POSIX semaphores for a system that has none (sco_python.c). */
#ifndef SCO_SEMAPHORE_H
#define SCO_SEMAPHORE_H
#include <sys/types.h>
#include <time.h>
typedef struct { volatile int value; } sem_t;
#define SEM_FAILED ((sem_t *)0)
#define SEM_VALUE_MAX 32767
extern sem_t *sem_open(const char *name, int flags, ...);
extern int sem_close(sem_t *), sem_unlink(const char *), sem_wait(sem_t *), sem_trywait(sem_t *), sem_post(sem_t *);
extern int sem_getvalue(sem_t *, int *), sem_timedwait(sem_t *, const struct timespec *);
#endif
