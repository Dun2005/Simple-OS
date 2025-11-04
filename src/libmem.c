/*
 * Copyright (C) 2025 pdnguyen of HCMC University of Technology VNU-HCM
 */

/* Sierra release
 * Source Code License Grant: The authors hereby grant to Licensee
 * personal permission to use and modify the Licensed Source Code
 * for the sole purpose of studying while attending the course CO2018.
 */

// #ifdef MM_PAGING
/*
 * System Library
 * Memory Module Library libmem.c
 */

#include "string.h"
#include "mm.h"
#include "syscall.h"
#include "libmem.h"
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>

static pthread_mutex_t mmvm_lock = PTHREAD_MUTEX_INITIALIZER;

/*enlist_vm_freerg_list - add new rg to freerg_list
 *@mm: memory region
 *@rg_elmt: new region
 *
 */
int enlist_vm_freerg_list(struct mm_struct *mm, struct vm_rg_struct *rg_elmt)
{
  struct vm_rg_struct *rg_node = mm->mmap->vm_freerg_list;

  if (rg_elmt->rg_start >= rg_elmt->rg_end)
    return -1;

  if (rg_node != NULL)
    rg_elmt->rg_next = rg_node;

  /* Enlist the new region */
  mm->mmap->vm_freerg_list = rg_elmt;

  return 0;
}

/*get_symrg_byid - get mem region by region ID
 *@mm: memory region
 *@rgid: region ID act as symbol index of variable
 *
 */
struct vm_rg_struct *get_symrg_byid(struct mm_struct *mm, int rgid)
{
  if (rgid < 0 || rgid >= PAGING_MAX_SYMTBL_SZ)
    return NULL;

  return &mm->symrgtbl[rgid];
}

/*__alloc - allocate a region memory
 *@caller: caller
 *@vmaid: ID vm area to alloc memory region
 *@rgid: memory region ID (used to identify variable in symbole table)
 *@size: allocated size
 *@alloc_addr: address of allocated memory region
 *
 */
int __alloc(struct pcb_t *caller, int vmaid, int rgid, int size, int *alloc_addr)
{
  /*Allocate at the toproof */
  struct vm_rg_struct rgnode;

  /* TODO: commit the vmaid */
  rgnode.rg_start = rgnode.rg_end = -1;
  rgnode.rg_next = NULL;
  pthread_mutex_lock(&mmvm_lock);

  // debugging info
  if (VERBOSE)
  {
    printf("[PID %d __alloc] ENTRY: vmaid=%d, rgid=%d, size=%d\n",caller->pid, vmaid, rgid, size);
    fflush(stdout);
  }

  int get_free_ret = get_free_vmrg_area(caller, vmaid, size, &rgnode);
  if (VERBOSE)
  {
    printf("[PID %d __alloc] get_free_vmrg_area result: %d\n",caller->pid, get_free_ret);
    if (get_free_ret == 0)
    {
      printf("[PID %d __alloc] Found free region: start=0x%lx, end=0x%lx\n",caller->pid, rgnode.rg_start, rgnode.rg_end);
    }
    fflush(stdout);
  }
  if (get_free_ret == 0)
  {
    caller->mm->symrgtbl[rgid].rg_start = rgnode.rg_start;
    caller->mm->symrgtbl[rgid].rg_end = rgnode.rg_end;

    *alloc_addr = rgnode.rg_start;

    pthread_mutex_unlock(&mmvm_lock);
    return 0;
  }

  /* TODO get_free_vmrg_area FAILED handle the region management (Fig.6)*/

  /* TODO retrive current vma if needed, current comment out due to compiler redundant warning*/
  /*Attempt to increate limit to get space */
  struct vm_area_struct *cur_vma = get_vma_by_num(caller->mm, vmaid);

  int old_sbrk = cur_vma->sbrk;
  int result = -1;
  int inc_sz = PAGING_PAGE_ALIGNSZ(size);
  int inc_limit_ret;

  /* TODO retrive old_sbrk if needed, current comment out due to compiler redundant warning*/
  // int old_sbrk = cur_vma->sbrk;

  /* TODO INCREASE THE LIMIT as inovking systemcall
   * sys_memap with SYSMEM_INC_OP
   */

  struct sc_regs regs;
  regs.a1 = SYSMEM_INC_OP;
  regs.a2 = vmaid;
  regs.a3 = inc_sz;

  // debugging info
  if (VERBOSE)
  {
    printf("[PID %d __alloc] No suitable free region. Trying inc_vma_limit (inc_sz=%d).\n",caller->pid, inc_sz);
    printf("[PID %d __alloc] Calling SYSCALL 17 (SYSMEM_INC_OP): vmaid=%d, inc_sz=%d\n",caller->pid, vmaid, inc_sz);
    fflush(stdout);
  }
  inc_limit_ret = syscall(caller, 17, &regs);
  if (VERBOSE)
  {
    printf("[PID %d __alloc] SYSCALL 17 (SYSMEM_INC_OP) returned: %d\n",caller->pid, inc_limit_ret);
    fflush(stdout);
  }
  /* SYSCALL 17 sys_memmap */
  // inc_limit_ret = syscall(caller, 17, &regs);

  // DAT: Handle syscall return value?
  // Dung: The __sys_mem always return true. So does the if necessary ? I think we need to call get_free_vmrg_area to check if
  // there is a free region to use and dequeue that rg from freerg_list
  if (inc_limit_ret == 0)
  {
    // Expansion successful, allocate at old_sbrk
    caller->mm->symrgtbl[rgid].rg_start = old_sbrk;
    caller->mm->symrgtbl[rgid].rg_end = old_sbrk + size; // Only allocate requested size
    *alloc_addr = old_sbrk;

    // Handle leftover space from alignment
    // Dung: just use the get_free_vmrg_area function, i have implemented the algorithm to handle this. Should remove
    // the old one in freerg_list.
    if (inc_sz > size)
    {
      struct vm_rg_struct *rem_rg = malloc(sizeof(struct vm_rg_struct));
      if (rem_rg)
      { // Check malloc success
        rem_rg->rg_start = old_sbrk + size;
        rem_rg->rg_end = old_sbrk + inc_sz; // == new sbrk
        rem_rg->rg_next = NULL;
        // Assuming enlist_vm_rg_node is thread-safe or covered by the current lock
        enlist_vm_rg_node(&(cur_vma->vm_freerg_list), rem_rg);
      }
      // else: malloc failed for remainder, small memory leak of virtual space, maybe log?
    }
    result = 0; // Mark as success
  }
  // else: syscall_ret != 0, expansion failed, result remains -1

  /* TODO: commit the limit increment */

  /* TODO: commit the allocation address
  // *alloc_addr = ...
  */
  pthread_mutex_unlock(&mmvm_lock);

  return result;
}

/*__free - remove a region memory
 *@caller: caller
 *@vmaid: ID vm area to alloc memory region
 *@rgid: memory region ID (used to identify variable in symbole table)
 *@size: allocated size
 *
 */
int __free(struct pcb_t *caller, int vmaid, int rgid)
{
  // Dummy initialization for avoding compiler dummay warning
  // in incompleted TODO code rgnode will overwrite through implementing
  // the manipulation of rgid later

  if (rgid < 0 || rgid >= PAGING_MAX_SYMTBL_SZ)
    return -1;
  if (caller == NULL)
    return -1;

  /* TODO: Manage the collect freed region to freerg_list */

  pthread_mutex_lock(&mmvm_lock);
  if (VERBOSE)
    if (VERBOSE)
    {
      printf("[PID %d __free] ENTRY: vmaid=%d, rgid=%d\n",caller->pid , vmaid, rgid);
      if (rgid < PAGING_MAX_SYMTBL_SZ && caller->mm->symrgtbl[rgid].rg_start <= caller->mm->symrgtbl[rgid].rg_end)
      { // Check validity before print
        printf("[PID %d __free] Region to free: start=0x%lx, end=0x%lx\n", caller->pid,
               caller->mm->symrgtbl[rgid].rg_start, caller->mm->symrgtbl[rgid].rg_end);
      }
      else
      {
        printf("[PID %d __free] Region %d appears invalid or already freed.\n",caller->pid, rgid);
      }
      fflush(stdout);
    }

  struct vm_area_struct *vma = get_vma_by_num(caller->mm, vmaid);
  if (vma == NULL)
  {
    pthread_mutex_unlock(&mmvm_lock);
    return -1;
  }

  struct vm_rg_struct *new_free_node = malloc(sizeof(struct vm_rg_struct));
  if (new_free_node == NULL)
  {
    pthread_mutex_unlock(&mmvm_lock);
    return -1;
  }

  // Copy old configs
  new_free_node->rg_start = caller->mm->symrgtbl[rgid].rg_start;
  new_free_node->rg_end = caller->mm->symrgtbl[rgid].rg_end;
  new_free_node->rg_next = NULL;

  // struct vm_rg_struct *rgnode = &caller->mm->symrgtbl[rgid];

  /*enlist the obsoleted memory region */
  enlist_vm_freerg_list(caller->mm, new_free_node);

  // Invalidate the entry in the symbol table
  caller->mm->symrgtbl[rgid].rg_start = (unsigned long)-1;
  caller->mm->symrgtbl[rgid].rg_end = 0; // start >= end ---> invalid

  pthread_mutex_unlock(&mmvm_lock);
  return 0;
}

/*liballoc - PAGING-based allocate a region memory
 *@proc:  Process executing the instruction
 *@size: allocated size
 *@reg_index: memory region ID (used to identify variable in symbole table)
 */
int liballoc(struct pcb_t *proc, uint32_t size, uint32_t reg_index)
{
  // debugging info
  if (VERBOSE)
  {
    printf("[PID %d liballoc] ENTRY: size=%u, reg_index=%u\n",proc->pid , size, reg_index);
    fflush(stdout);
  }

  /* TODO Implement allocation on vm area 0 */
  int addr;

  /* By default using vmaid = 0 */
  if (__alloc(proc, 0, reg_index, size, &addr) == 0)
  {
    // debugging info
    if (VERBOSE)
    {
      printf("[PID %d liballoc] SUCCESS: __alloc returned addr=0x%x. Updating proc->regs[%u]\n", proc->pid, addr, reg_index);
      printf("===== PHYSICAL MEMORY AFTER ALLOCATION =====\n");
      printf("PID=%d - Region=%d - Address=0x%08x - Size=%u byte\n", proc->pid, reg_index, addr, size);
      fflush(stdout);
      // #ifdef PAGETBL_DUMP // Optional: print PGTBL for PID 3 if needed
      //     print_pgtbl(proc, 0, -1);
      // #endif
    }

    proc->regs[reg_index] = addr;
    return 0;
  }
  // debugging info
  if (VERBOSE)
  {
    printf("[PID %d liballoc] FAILURE: __alloc failed.\n", proc->pid);
    fflush(stdout);
  }
  return -1;
}

/*libfree - PAGING-based free a region memory
 *@proc: Process executing the instruction
 *@size: allocated size
 *@reg_index: memory region ID (used to identify variable in symbole table)
 */

int libfree(struct pcb_t *proc, uint32_t reg_index)
{
  // debugging info
  if (VERBOSE)
  {
    printf("[PID %d libfree] ENTRY: reg_index=%u\n", proc->pid, reg_index);
    fflush(stdout);
  }

  /* TODO Implement free region */

  /* By default using vmaid = 0 */
  if (__free(proc, 0, reg_index) == 0)
  {
    // debugging info
    if (VERBOSE)
    {
      printf("[PID %d libfree] SUCCESS: __free succeeded for reg %u.\n", proc->pid, reg_index);
      printf("===== PHYSICAL MEMORY AFTER DEALLOCATION =====\n");
      printf("PID=%d - Region=%d\n", proc->pid, reg_index);
      fflush(stdout);
      // #ifdef PAGETBL_DUMP // Optional: print PGTBL for PID 3 if needed
      //     print_pgtbl(proc, 0, -1);
      // #endif
    }
    return 0;
  }
  if (VERBOSE)
  {
    printf("[PID %d libfree] FAILURE: __free failed.\n", proc->pid);
    fflush(stdout);
  }
  return -1;
}

/*pg_getpage - get the page in ram
 *@mm: memory region
 *@pagenum: PGN
 *@framenum: return FPN
 *@caller: caller
 *
 */
int pg_getpage(struct mm_struct *mm, int pgn, int *fpn, struct pcb_t *caller)
{
  // uint32_t pte = mm->pgd[pgn];

  // if (!PAGING_PAGE_PRESENT(pte))
  // { /* Page is not online, make it actively living */
  //   int vicpgn, swpfpn;
  //   int vicfpn;
  //   // uint32_t vicpte = mm->pgd[vicpgn];

  //   int tgtfpn = PAGING_PTE_SWP(pte);//the target frame storing our variable

  //   /* TODO: Play with your paging theory here */
  //   /* Find victim page */
  //   find_victim_page(caller->mm, &vicpgn);
  //   vicfpn = PAGING_FPN(mm->pgd[vicpgn]);

  //   /* Get free frame in MEMSWP */
  //   if (MEMPHY_get_freefp(caller->active_mswp, &swpfpn)) return -1;

  //   /* TODO: Implement swap frame from MEMRAM to MEMSWP and vice versa*/

  //   /* TODO copy victim frame to swap
  //    * SWP(vicfpn <--> swpfpn)
  //    * SYSCALL 17 sys_memmap
  //    * with operation SYSMEM_SWP_OP
  //    */
  //   struct sc_regs regs;
  //   regs.a1 = 3;
  //   regs.a2 = vicfpn;
  //   regs.a3 = swpfpn;

  //   /* SYSCALL 17 sys_memmap */
  //   syscall(caller, 17, &regs);
  //   pte_set_swap(&mm->pgd[vicpgn], caller->active_mswp_id, swpfpn);
  //   /* TODO copy target frame form swap to mem
  //    * SWP(tgtfpn <--> vicfpn)
  //    * SYSCALL 17 sys_memmap
  //    * with operation SYSMEM_SWP_OP
  //    */

  //   /* SYSCALL 17 sys_memmap */
  //   /* TODO copy target frame form swap to mem */
  //   regs.a1 = 3;
  //   regs.a2 = tgtfpn;
  //   regs.a3 = vicfpn;

  //   syscall(caller, 17, &regs);
  //   /* Update page table */
  //   pte_set_fpn(&mm->pgd[pgn], vicfpn);
  //   PAGING_PTE_SET_PRESENT(mm->pgd[pgn]);
  //   //mm->pgd;

  //   /* Update its online status of the target page */
  //   //pte_set_fpn() &
  //   //mm->pgd[pgn];
  //   //pte_set_fpn();

  //   enlist_pgn_node(&caller->mm->fifo_pgn,pgn);
  // }

  // *fpn = PAGING_FPN(mm->pgd[pgn]);

  // return 0;

  // DAT: Teacher said that page replacement algos are out of scope
  // as i know, find_victim_page is of this topic, so i will not implement/use it
  // you can ignore this edit if you want to keep the original code
  // but i will try to improve this function:

  uint32_t pte = mm->pgd[pgn];

  if (PAGING_PAGE_PRESENT(pte))
  { // Page is valid (allocated)
    if (PAGING_PAGE_SWAPPED(pte))
    { // Page is valid BUT in SWAP -> Need Swap-In
      int ram_fpn;
      int target_swpfpn = PAGING_PTE_SWP(pte); // Frame in SWAP device
      int swp_type = pte & 0x1F;               // Which SWAP device

      // First, get a free frame in RAM
      // This is where i should have used find_victim_page instead
      // However, as i said, the teacher said that this is out of scope (check forum #51)
      // So instead, we are relying solely on the RAM device having a list of frames
      // that are currently completely unused. We just take the first one off this free_fp_list.
      // But of course you could use find_victim_page it if you want to, im not objecting to it

      if (MEMPHY_get_freefp(caller->mram, &ram_fpn) != 0)
      {
        // The system is out of physical RAM.
        // If you run into this situation while debugging,
        // maybe we should try implement a simple LRU or FIFO page replacement algo for find_victim_page
        return -1;
      }

      // Perform swap in (SWAP -> RAM) using syscall
      // i hope that a2=src_fpn, a3=dest_fpn
      // now i realized why dont we use libsyscall to do this
      struct sc_regs regs;
      regs.a1 = SYSMEM_SWP_OP;
      regs.a2 = target_swpfpn;
      regs.a3 = ram_fpn;

      int ret = syscall(caller, 17, &regs);

      if (ret != 0)
      {
        // Swap failed, release the allocated RAM frame
        MEMPHY_put_freefp(caller->mram, ram_fpn);
        return -1;
      }

      // Update PTE for the swapped-in page
      pte_set_fpn(&mm->pgd[pgn], ram_fpn);

      // Free the old frame in the SWAP device
      // Need to select the correct SWAP device based on swp_type
      struct memphy_struct *target_mswp = caller->mswp[swp_type];
      if (target_mswp != NULL)
      {
        MEMPHY_put_freefp(target_mswp, target_swpfpn);
      }

      // Set the output fpn
      *fpn = ram_fpn;
    }
    else
    { // Page is valid AND already in RAM
      *fpn = PAGING_FPN(pte);
    }
    return 0; // Success (page in RAM or successfully swapped in)

  } // Page is NOT valid (Present bit is 0)
  return -1; // Indicate invalid access
}

/*pg_getval - read value at given offset
 *@mm: memory region
 *@addr: virtual address to acess
 *@value: value
 *
 */
int pg_getval(struct mm_struct *mm, int addr, BYTE *data, struct pcb_t *caller)
{
  int pgn = PAGING_PGN(addr);
  int off = PAGING_OFFST(addr);
  int fpn;

  /* Get the page to MEMRAM, swap from MEMSWAP if needed */
  if (pg_getpage(mm, pgn, &fpn, caller) != 0)
    return -1; /* invalid page access */

  /* TODO
   *  MEMPHY_read(caller->mram, phyaddr, data);
   *  MEMPHY READ
   *  SYSCALL 17 sys_memmap with SYSMEM_IO_READ
   */
  int phyaddr = (fpn * PAGING_PAGESZ) + off;
  struct sc_regs regs;
  regs.a1 = SYSMEM_IO_READ;
  regs.a2 = phyaddr;

  /* SYSCALL 17 sys_memmap */
  int ret = syscall(caller, 17, &regs);
  if (ret != 0)
  {
    return -1;
  }
  // Update data
  *data = (BYTE)(regs.a3);

  return 0;
}

/*pg_setval - write value to given offset
 *@mm: memory region
 *@addr: virtual address to acess
 *@value: value
 *
 */
int pg_setval(struct mm_struct *mm, int addr, BYTE value, struct pcb_t *caller)
{
  int pgn = PAGING_PGN(addr);
  int off = PAGING_OFFST(addr);
  int fpn;

  /* Get the page to MEMRAM, swap from MEMSWAP if needed */
  if (pg_getpage(mm, pgn, &fpn, caller) != 0)
    return -1; /* invalid page access */

  /* TODO
   *  MEMPHY_write(caller->mram, phyaddr, value);
   *  MEMPHY WRITE
   *  SYSCALL 17 sys_memmap with SYSMEM_IO_WRITE
   */
  int phyaddr = (fpn * PAGING_PAGESZ) + off;
  struct sc_regs regs;
  regs.a1 = SYSMEM_IO_WRITE;
  regs.a2 = phyaddr;
  regs.a3 = value;

  /* SYSCALL 17 sys_memmap */
  int ret = syscall(caller, 17, &regs);
  if (ret != 0)
  {
    return -1;
  }
  // Update data
  // data = (BYTE)

  return 0;
}

/*__read - read value in region memory
 *@caller: caller
 *@vmaid: ID vm area to alloc memory region
 *@offset: offset to acess in memory region
 *@rgid: memory region ID (used to identify variable in symbole table)
 *@size: allocated size
 *
 */
int __read(struct pcb_t *caller, int vmaid, int rgid, int offset, BYTE *data)
{
  struct vm_rg_struct *currg = get_symrg_byid(caller->mm, rgid);
  // struct vm_area_struct *cur_vma = get_vma_by_num(caller->mm, vmaid);

  // Dat: Did not handle well. Adjusting to the below
  // if (currg == NULL || cur_vma == NULL) /* Invalid memory identify */
  //   return -1;

  if (currg == NULL || currg->rg_start >= currg->rg_end)
  { // Check if region is valid/allocated
    printf("[PID %d __read] ERROR: Attempt to read from invalid/unallocated region %d\n", caller->pid, rgid);
    fflush(stdout);
    return -1; // Return error
  }

  if ((currg->rg_start + offset) >= currg->rg_end)
  {
    printf("[PID %d __read] ERROR: Offset %d out of bounds for region %d [0x%lx, 0x%lx)\n",
           caller->pid, offset, rgid, currg->rg_start, currg->rg_end);
    fflush(stdout);
    return -1; // Return error
  }

  pg_getval(caller->mm, currg->rg_start + offset, data, caller);

  return 0;
}

/*libread - PAGING-based read a region memory */
int libread(
    struct pcb_t *proc, // Process executing the instruction
    uint32_t source,    // Index of source register
    uint32_t offset,    // Source address = [source] + [offset]
    uint32_t *destination)
{
  BYTE data;
  int val = __read(proc, 0, source, offset, &data);

  if (val == 0) {
    *destination = data;
  #ifdef IODUMP
    printf("read region=%d offset=%d value=%d\n", source, offset, data);
  #ifdef PAGETBL_DUMP
    print_pgtbl(proc, 0, -1); // print max TBL
  #endif
    // MEMPHY_dump(proc->mram);
  #endif
  }
  /* TODO update result of reading action*/
  // destination

  return val;
}

/*__write - write a region memory
 *@caller: caller
 *@vmaid: ID vm area to alloc memory region
 *@offset: offset to acess in memory region
 *@rgid: memory region ID (used to identify variable in symbole table)
 *@size: allocated size
 *
 */
int __write(struct pcb_t *caller, int vmaid, int rgid, int offset, BYTE value)
{
  struct vm_rg_struct *currg = get_symrg_byid(caller->mm, rgid);
  // struct vm_area_struct *cur_vma = get_vma_by_num(caller->mm, vmaid);

  // if (currg == NULL || cur_vma == NULL) /* Invalid memory identify */
  //   return -1;

  if (currg == NULL || currg->rg_start >= currg->rg_end)
  { // Check if region is valid/allocated
    printf("[PID %d __write] ERROR: Attempt to write to invalid/unallocated region %d\n", caller->pid, rgid);
    fflush(stdout);
    return -1; // Return error
  }

  if ((currg->rg_start + offset) >= currg->rg_end)
  {
    printf("[PID %d __write] ERROR: Offset %d out of bounds for region %d [0x%lx, 0x%lx)\n",
           caller->pid, offset, rgid, currg->rg_start, currg->rg_end);
    fflush(stdout);
    return -1; // Return error
  }

  pg_setval(caller->mm, currg->rg_start + offset, value, caller);

  return 0;
}

/*libwrite - PAGING-based write a region memory */
int libwrite(
    struct pcb_t *proc,   // Process executing the instruction
    BYTE data,            // Data to be wrttien into memory
    uint32_t destination, // Index of destination register
    uint32_t offset)
{
  int val = __write(proc, 0, destination, offset, data);
  if (val == 0) {
    #ifdef IODUMP
      printf("write region=%d offset=%d value=%d\n", destination, offset, data);
    #ifdef PAGETBL_DUMP
      print_pgtbl(proc, 0, -1); // print max TBL
    #endif
      // MEMPHY_dump(proc->mram);
    #endif
  }

  return val;
}

/*free_pcb_memphy - collect all memphy of pcb
 *@caller: caller
 *@vmaid: ID vm area to alloc memory region
 *@incpgnum: number of page
 */
int free_pcb_memph(struct pcb_t *caller)
{
  int pagenum, fpn;
  uint32_t pte;

  for (pagenum = 0; pagenum < PAGING_MAX_PGN; pagenum++)
  {
    pte = caller->mm->pgd[pagenum];

    if (!PAGING_PAGE_PRESENT(pte))
    {
      fpn = PAGING_PTE_FPN(pte);
      MEMPHY_put_freefp(caller->mram, fpn);
    }
    else
    {
      fpn = PAGING_PTE_SWP(pte);
      MEMPHY_put_freefp(caller->active_mswp, fpn);
    }
  }

  return 0;
}

/*find_victim_page - find victim page
 *@caller: caller
 *@pgn: return page number
 *
 */
int find_victim_page(struct mm_struct *mm, int *retpgn)
{
  struct pgn_t *pg = mm->fifo_pgn;
  if (pg == NULL)
    return -1;

  /* TODO: Implement the theorical mechanism to find the victim page */
  *retpgn = pg->pgn;
  if (pg->pg_next == NULL)
  {
    pg = NULL;
  }
  else
  {
    pg = pg->pg_next;
  }

  return 0;
}

/*get_free_vmrg_area - get a free vm region
 *@caller: caller
 *@vmaid: ID vm area to alloc memory region
 *@size: allocated size
 *
 */
int get_free_vmrg_area(struct pcb_t *caller, int vmaid, int size, struct vm_rg_struct *newrg)
{
  struct vm_area_struct *cur_vma = get_vma_by_num(caller->mm, vmaid);

  struct vm_rg_struct *rgit = cur_vma->vm_freerg_list;
  struct vm_rg_struct *prev = NULL;

  if (rgit == NULL)
    return -1;

  /* Probe unintialized newrg */
  newrg->rg_start = newrg->rg_end = -1;

  /* TODO Traverse on list of free vm region to find a fit space */
  while (rgit != NULL)
  {
    int region_size = rgit->rg_end - rgit->rg_start;

    if (region_size >= size)
    {
      newrg->rg_start = rgit->rg_start;
      newrg->rg_end = newrg->rg_start + size;

      if (region_size == size)
      {
        if (prev == NULL)
          cur_vma->vm_freerg_list = rgit->rg_next;
        else
        {
          prev->rg_next = rgit->rg_next;
          free(rgit);
        }
      }
      else
      {
        rgit->rg_start += size;
      }
      return 0;
    }

    prev = rgit;
    rgit = rgit->rg_next;
  }
  return -1;
}

// #endif
