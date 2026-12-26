/**
 * Mupen64 - interupt.h
 * Copyright (C) 2002 Hacktarux
 *
 * Mupen64 homepage: http://mupen64.emulation64.com
 * email address: hacktarux@yahoo.fr
 * 
 * If you want to contribute to the project please contact
 * me first (maybe someone is already making what you are
 * planning to do).
 *
 *
 * This program is free software; you can redistribute it and/
 * or modify it under the terms of the GNU General Public Li-
 * cence as published by the Free Software Foundation; either
 * version 2 of the Licence, or any later version.
 *
 * This program is distributed in the hope that it will be use-
 * ful, but WITHOUT ANY WARRANTY; without even the implied war-
 * ranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public Licence for more details.
 *
 * You should have received a copy of the GNU General Public
 * Licence along with this program; if not, write to the Free
 * Software Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139,
 * USA.
 *
**/

extern unsigned long next_interupt;

// Count wraps every 2^32 ticks, and the queue's wrap event (SPECIAL_INT)
// sits at count 0. Tested unsigned, a next_interupt of 0 is always "due",
// so every block end ran the interrupt handler from the last event before
// the wrap until the wrap itself (up to a frame of N64 time, once every
// 91 seconds: Ocarina's 70-80 ms stalls). As a signed distance a deadline
// just past the wrap is a little in the future, as it is. To run the
// handler at once, set next_interupt to Count, not 0: 0 is only due while
// Count is in its lower half.
static inline int interrupt_due(unsigned long count)
{
  return (long)(next_interupt - count) <= 0;
}

void compare_interupt();
void schedule_dp_interrupt(unsigned long delay);
void init_interupt();

extern int vi_field;
extern unsigned long next_vi;

void gen_interupt();
void check_interupt();

void translate_event_queue(unsigned long base);
void remove_event(int type);
void add_interupt_event_count(int type, unsigned long count);
void add_interupt_event(int type, unsigned long delay);
unsigned long get_event(int type);
#ifdef RIFT64
void yield_idle_pi_event(void);
#endif

int save_eventqueue_infos(char *buf, int capacity);
void load_eventqueue_infos(char *buf);

#define VI_INT      0x001
#define COMPARE_INT 0x002
#define CHECK_INT   0x004
#define SI_INT      0x008
#define PI_INT      0x010
#define SPECIAL_INT 0x020
#define AI_INT      0x040
#define SP_INT      0x080
#define DP_INT      0x100

typedef struct _interupt_queue
{
   int type;
   unsigned long count;
   struct _interupt_queue *next;
} interupt_queue;
