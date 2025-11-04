// #ifdef MM_PAGING
/*
 * PAGING based Memory Management
 * Virtual memory module mm/mm-vm.c
 */

#include "string.h"
#include "mm.h"
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>

/*get_vma_by_num - get vm area by numID
 *@mm: memory region
 *@vmaid: ID vm area to alloc memory region
 *
 */
struct vm_area_struct *get_vma_by_num(struct mm_struct *mm, int vmaid)
{
  struct vm_area_struct *pvma = mm->mmap;

  if (mm->mmap == NULL)
    return NULL;

  int vmait = pvma->vm_id;

  while (vmait < vmaid)
  {
    if (pvma == NULL)
      return NULL;

    pvma = pvma->vm_next;
    vmait = pvma->vm_id;
  }

  return pvma;
}

int __mm_swap_page(struct pcb_t *caller, int vicfpn, int swpfpn)
{
  __swap_cp_page(caller->mram, vicfpn, caller->active_mswp, swpfpn);
  return 0;
}

/*get_vm_area_node - get vm area for a number of pages
 *@caller: caller
 *@vmaid: ID vm area to alloc memory region
 *@incpgnum: number of page
 *@vmastart: vma end
 *@vmaend: vma end
 *
 */
struct vm_rg_struct *get_vm_area_node_at_brk(struct pcb_t *caller, int vmaid, int size, int alignedsz)
{
  /* TODO retrive current vma to obtain newrg, current comment out due to compiler redundant warning*/
  struct vm_area_struct *cur_vma = get_vma_by_num(caller->mm, vmaid);
  if (cur_vma == NULL)
    return NULL;

  // Notice you allocated a new rg_struct here, so you have to free it (`area`) in inc_vma_limit, no?
  // Also this function is kind of useless, unless we implemented a different policy for increasing the vma limit
  struct vm_rg_struct *newrg = malloc(sizeof(struct vm_rg_struct));
  if (newrg == NULL)
    return NULL;

  /* TODO: update the newrg boundary */
  newrg->rg_start = cur_vma->sbrk;
  newrg->rg_end = newrg->rg_start + alignedsz;
  newrg->rg_next = NULL;

  // Dat: You are not supposed to adjust sbrk when its not actually mapped
  // Insteaad, the caller (inc_vma_limit) should be the one who updates sbrk, and only after
  // the physical memory mapping is confirmed successful.

  // cur_vma->sbrk = newrg->rg_end;

  // Dat: Possible, but not determined.
  // Only add to free list if the region is not used (when freeing)
  // In this case the caller should be the one to decide

  // enlist_vm_rg_node(&cur_vma->vm_freerg_list, newrg);

  return newrg;
}

/*validate_overlap_vm_area
 *@caller: caller
 *@vmaid: ID vm area to alloc memory region
 *@vmastart: vma end
 *@vmaend: vma end
 *
 */
int validate_overlap_vm_area(struct pcb_t *caller, int vmaid, int vmastart, int vmaend)
{
  // Dat: Not a correct validation. The below only check if it fits in the vma (?)
  // It should check if the proposed vma start and end is not overlapping with any existing vma
  // which requires iterating through the list of vmas
  // But since we are only working with vma 0, this is not a problem for now

  struct vm_area_struct *vma = get_vma_by_num(caller->mm, vmaid);
  if (vma == NULL)
    return -1;

  /* TODO validate the planned memory area is not overlapped */
  if (vmastart >= vma->vm_start && vmaend <= vma->vm_end)
    return 0;

  return -1;
}

/*inc_vma_limit - increase vm area limits to reserve space for new variable
 *@caller: caller
 *@vmaid: ID vm area to alloc memory region
 *@inc_sz: increment size
 *
 */
int inc_vma_limit(struct pcb_t *caller, int vmaid, int inc_sz)
{
  // debuggin info
  if (VERBOSE)
  {
    printf("[PID %d inc_vma_limit] ENTRY: vmaid=%d, inc_sz=%d\n",caller->pid, vmaid, inc_sz);
    fflush(stdout);
  }

  struct vm_rg_struct newrg;
  int inc_amt = PAGING_PAGE_ALIGNSZ(inc_sz);
  int incnumpage = inc_amt / PAGING_PAGESZ;

  struct vm_rg_struct *area = get_vm_area_node_at_brk(caller, vmaid, inc_sz, inc_amt);
  struct vm_area_struct *cur_vma = get_vma_by_num(caller->mm, vmaid);

  // // debugging info
  if (VERBOSE)
  {
    printf("[PID %d inc_vma_limit] Calculated: inc_amt=%d, incnumpage=%d\n",caller->pid, inc_amt, incnumpage);
    printf("[PID %d inc_vma_limit] Current sbrk=0x%lx\n",caller->pid, cur_vma->sbrk);
    if (area)
      printf("[PID %d inc_vma_limit] Area node created: start=0x%lx, end=0x%lx\n",caller->pid, area->rg_start, area->rg_end);
    fflush(stdout);
  }

  /*Validate overlap of obtained region */

  // Dat: The current validation is not correct. Either fix it or just dont use it (forum #14 for details)
  // if (validate_overlap_vm_area(caller, vmaid, area->rg_start, area->rg_end) == 0)
  //   free(area);
  //   return -1; /*Overlap and failed allocation */

  /* TODO: Obtain the new vm area based on vmaid */

  // inc_limit_ret...

  if (VERBOSE)
  {
    printf("[PID %d inc_vma_limit] Calling vm_map_ram: mapstart=0x%lx, incnumpage=%d\n",caller->pid, area->rg_start, incnumpage);
    fflush(stdout);
  }
  int map_ret = vm_map_ram(caller, area->rg_start, area->rg_end, area->rg_start, incnumpage, &newrg);
  if (VERBOSE)
  {
    printf("[PID %d inc_vma_limit] vm_map_ram returned: %d\n",caller->pid, map_ret);
    fflush(stdout);
  }
  if (map_ret >= 0)
  {
    // Now (mapping succeeded) its finally appropriate to update sbrk
    cur_vma->sbrk = area->rg_end;

    // debugging info
    if (VERBOSE)
    {
      printf("[PID %d inc_vma_limit] SUCCESS: Updated sbrk to 0x%lx\n",caller->pid, cur_vma->sbrk);
      fflush(stdout);
    }
    // Push back the end if sbrk is greater than end
    if (cur_vma->sbrk > cur_vma->vm_end)
    {
      cur_vma->vm_end = cur_vma->sbrk;
    }
    free(area);

    return 0; /* Map the memory to MEMRAM */
  }

  free(area);
  return -1;
}

// #endif
