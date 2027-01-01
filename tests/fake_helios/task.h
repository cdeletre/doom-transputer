/* Substitut minimal de <task.h> (Helios) : MyTask->MemPool. */
#ifndef __task_h
#define __task_h
#include <memory.h>
typedef struct Task {
	Pool	MemPool;
} Task;
extern Task *MyTask;
#endif
