#include "queue.h"
#include "sched.h"
#include <pthread.h>

extern pthread_mutex_t queue_lock;


#include <stdlib.h>
#include <stdio.h>
static struct queue_t ready_queue;
static struct queue_t run_queue;
pthread_mutex_t queue_lock;
static int currPrio;
static int slotUsed;

static struct queue_t running_list;
#ifdef MLQ_SCHED
static struct queue_t mlq_ready_queue[MAX_PRIO];
static int slot[MAX_PRIO];
#endif

int queue_empty(void) {
#ifdef MLQ_SCHED
	unsigned long prio;
	for (prio = 0; prio < MAX_PRIO; prio++)
		if(!empty(&mlq_ready_queue[prio])) 
			return -1;
#endif
	return (empty(&ready_queue) && empty(&run_queue));
}

void init_scheduler(void) {
#ifdef MLQ_SCHED
    int i ;

	for (i = 0; i < MAX_PRIO; i ++) {
		mlq_ready_queue[i].size = 0;
		slot[i] = MAX_PRIO - i; 
	}
#endif
	ready_queue.size = 0;
	run_queue.size = 0;
	currPrio = 0;
	slotUsed = 0;
	pthread_mutex_init(&queue_lock, NULL);
}

#ifdef MLQ_SCHED
/* 
 *  Stateful design for routine calling
 *  based on the priority and our MLQ policy
 *  We implement stateful here using transition technique
 *  State representation   prio = 0 .. MAX_PRIO, curr_slot = 0..(MAX_PRIO - prio)
 */
struct pcb_t * get_mlq_proc(void) {
	struct pcb_t * proc = NULL;
	/*TODO: get a process from PRIORITY [ready_queue].
	 * Remember to use lock to protect the queue.
	 * */
	// DAT: I used the lock in the caller.
	int initialPrio = currPrio;
	while (initialPrio < MAX_PRIO) {
		if (!empty(&mlq_ready_queue[currPrio])) {
			proc = dequeue(&mlq_ready_queue[currPrio]);
			slotUsed++;
			if (slotUsed >= slot[currPrio]) {
				currPrio = (currPrio + 1) % MAX_PRIO;
				slotUsed = 0;
			}
			return proc;
		}
		initialPrio++;
		currPrio = (currPrio + 1) % MAX_PRIO;
		slotUsed = 0;
	}
	return NULL;
}

void put_mlq_proc(struct pcb_t * proc) {
	enqueue(&mlq_ready_queue[proc->prio], proc);
}

void add_mlq_proc(struct pcb_t * proc) {
	enqueue(&mlq_ready_queue[proc->prio], proc);
}

struct pcb_t * get_proc(void) {
	pthread_mutex_lock(&queue_lock);
	struct pbc_t * proc = get_mlq_proc();
	pthread_mutex_unlock(&queue_lock);
	return proc;
}

void put_proc(struct pcb_t * proc) {
	proc->ready_queue = &ready_queue;
	proc->mlq_ready_queue = mlq_ready_queue;
	proc->running_list = & running_list;

	/* TODO: put running proc to running_list */
	pthread_mutex_lock(&queue_lock);
    enqueue(&running_list, proc);
	put_mlq_proc(proc);
	pthread_mutex_unlock(&queue_lock);
}

void add_proc(struct pcb_t * proc) {
	proc->ready_queue = &ready_queue;
	proc->mlq_ready_queue = mlq_ready_queue;
	proc->running_list = & running_list;

	/* TODO: put running proc to running_list */
	pthread_mutex_lock(&queue_lock);
	enqueue(&running_list, proc);
	add_mlq_proc(proc);
	pthread_mutex_unlock(&queue_lock);
}
#else
struct pcb_t * get_proc(void) {
	/*TODO: get a process from [ready_queue].
	 * Remember to use lock to protect the queue.
	 * */
    struct pcb_t* proc = NULL;
    pthread_mutex_lock(&queue_lock);
    proc = dequeue(&ready_queue);
    pthread_mutex_unlock(&queue_lock);
	return proc;
}

void put_proc(struct pcb_t * proc) {
	proc->ready_queue = &ready_queue;
	proc->running_list = & running_list;

	/* TODO: put running proc to running_list */

	pthread_mutex_lock(&queue_lock);
	enqueue(&run_queue, proc);
	pthread_mutex_unlock(&queue_lock);
}

void add_proc(struct pcb_t * proc) {
	proc->ready_queue = &ready_queue;
	proc->running_list = & running_list;

	/* TODO: put running proc to running_list */
    
	pthread_mutex_lock(&queue_lock);
	enqueue(&ready_queue, proc);
	pthread_mutex_unlock(&queue_lock);	
}
#endif


