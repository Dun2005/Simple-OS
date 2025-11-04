/*
 * Copyright (C) 2025 pdnguyen of HCMC University of Technology VNU-HCM
 */

/* Sierra release
 * Source Code License Grant: The authors hereby grant to Licensee
 * personal permission to use and modify the Licensed Source Code
 * for the sole purpose of studying while attending the course CO2018.
 */

 #include "queue.h"
 #include <stdlib.h>
 #include <string.h>
 
 #include "common.h"
 #include "syscall.h"
 #include "stdio.h"
 #include "libmem.h"
 
 #include "sched.h"  // For queue_lock
 #include <pthread.h>
 
 extern pthread_mutex_t queue_lock;
 static int remove_pcb_from_mlq_simple(struct pcb_t *target_pcb);
 
 
 int __sys_killall(struct pcb_t *caller, struct sc_regs *regs) {
     char target_proc_name[100];
     uint32_t data;
     int i = 0;
     int read_error = 0;
 
     uint32_t memrg = regs->a1;
 
     // Get the target process name from the caller
     do {
         if (i >= sizeof(target_proc_name) - 1) {
             target_proc_name[sizeof(target_proc_name) - 1] = '\0';
             fprintf(stderr, "Error: Target process name too long in killall.\n");
             read_error = 1;
             break;
         }
         if (libread(caller, memrg, i, &data) != 0) {
              fprintf(stderr, "Error: Failed to read target process name for killall at offset %d.\n", i);
              read_error = 1;
              target_proc_name[i] = '\0';
              break;
         }
         target_proc_name[i] = (char)data;
         if (target_proc_name[i] == '\0' || target_proc_name[i] == -1) {
             target_proc_name[i] = '\0';
             break;
         }
         i++;
     } while (1);
 
     printf("Syscall killall: Targeting processes named \"%s\"\n", target_proc_name);
     fflush(stdout);
 
     pthread_mutex_lock(&queue_lock);
 
     // Iterate running_list and mark/remove matches
     int found_count = 0;
     // Iterate backward for safe removal
     for (int j = caller->running_list->size - 1; j >= 0; j--) {
         struct pcb_t *target_pcb = caller->running_list->proc[j];
 
         if (target_pcb == NULL) continue;
         if (target_pcb == caller) continue; // Don't kill self
 
         // Compare target name with PCB's path
         if (strcmp(target_proc_name, target_pcb->path) == 0) {
             printf("Found matching process PID: %d. Removing from scheduler...\n", target_pcb->pid);
             fflush(stdout);
             found_count++;
 
             // Remove from its MLQ ready queue if present
             remove_pcb_from_mlq_simple(target_pcb);
 
             // Remove from running_list
             caller->running_list->proc[j] = caller->running_list->proc[caller->running_list->size - 1];
             caller->running_list->proc[caller->running_list->size - 1] = NULL;
             caller->running_list->size--;
 
             // Basic cleanup: only freeing PCB
             if (target_pcb->code) {
                  if (target_pcb->code->text) free(target_pcb->code->text);
                  free(target_pcb->code);
             }
             if (target_pcb->mm) {
                  // Don't free pgd, vma list etc. here in the simple version
                  free(target_pcb->mm); // Free the top-level mm struct only
             }
             free(target_pcb);
         }
     }
 
     pthread_mutex_unlock(&queue_lock);
 
     printf("Syscall killall: Removed %d processes from scheduler.\n", found_count);
     fflush(stdout);
 
     return 0;
 }
 
 
 static int remove_pcb_from_mlq_simple(struct pcb_t *target_pcb) {
     if (!target_pcb || !target_pcb->mlq_ready_queue) return -1;
 
    int prio = target_pcb->prio;
    if (prio >= MAX_PRIO) return -1;
 
    struct queue_t *q = &target_pcb->mlq_ready_queue[prio];
 
    // Find and remove (shift)
    for (int i = 0; i < q->size; i++) {
        if (q->proc[i] == target_pcb) {
            for (int k = i; k < q->size - 1; k++) {
                q->proc[k] = q->proc[k + 1];
            }
            q->proc[q->size - 1] = NULL;
            q->size--;
            return 0;
        }
    }
    return -1;
 }
 
 