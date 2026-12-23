/*
 * Copyright (c) 2004-2005, Swedish Institute of Computer Science.
 * All rights reserved. 
 *
 * Redistribution and use in source and binary forms, with or without 
 * modification, are permitted provided that the following conditions 
 * are met: 
 * 1. Redistributions of source code must retain the above copyright 
 *    notice, this list of conditions and the following disclaimer. 
 * 2. Redistributions in binary form must reproduce the above copyright 
 *    notice, this list of conditions and the following disclaimer in the 
 *    documentation and/or other materials provided with the distribution. 
 * 3. Neither the name of the Institute nor the names of its contributors 
 *    may be used to endorse or promote products derived from this software 
 *    without specific prior written permission. 
 *
 * THIS SOFTWARE IS PROVIDED BY THE INSTITUTE AND CONTRIBUTORS ``AS IS'' AND 
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE 
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE 
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE INSTITUTE OR CONTRIBUTORS BE LIABLE 
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL 
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS 
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) 
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT 
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY 
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF 
 * SUCH DAMAGE. 
 *
 * This file is part of the protothreads library.
 *
 * Author: Adam Dunkels <adam@sics.se>
 *
 * $Id: example-buffer.c,v 1.5 2005/10/07 05:21:33 adam Exp $
 */

/* Modified for Pepp by Matthew McRaven on 2026-12-22, from example-buffer.c of Protothreads 1.4
   (http://dunkels.com/adam/download/pt-1.4.tar.gz), under the BSD license above. The first version of this file in
   Pepp's git history is the unmodified original.

   - Removed the #include directives of windows.h, unistd.h and stdio.h, with the #ifdef around the first two. Changed
     the path of pt-sem.h to protothreads/pt-sem.h.
   - Added a checksum, and record, which updates it from an event, an item and a place. Replaced each call of printf
     with a call of record, passing the first letter of the message's verb as the event, and 0 as the place of a
     produced or consumed item.
   - Added producer_then_consumer, which calls producer and then consumer and returns the & of their results. Replaced
     the two calls joined by & in driver_thread with a call of it. C does not specify which call runs first
     (C23 6.5.2.2p8), and both update the checksum, so compilers could compute different results.
   - Removed the calls of usleep and Sleep from the loop of main, with their #ifdef and comment.
   - main counts the iterations of that loop, adds the count to the checksum, and returns the low 15 bits of the
     checksum instead of 0.
   - Added a description of the program. */

// A producer and a consumer share a bounded buffer, and each resumes inside its loop through a switch.

#include "protothreads/pt-sem.h"
 
#define NUM_ITEMS 32
#define BUFSIZE 8

static int buffer[BUFSIZE];
static int bufptr;

static unsigned short checksum;

// Extends the checksum with an item, its place and the first letter of added, retrieved, produced or consumed.
static void
record(char event, int item, int place)
{
  checksum = (unsigned short)(checksum * 31 + event);
  checksum = (unsigned short)(checksum * 31 + item);
  checksum = (unsigned short)(checksum * 31 + place);
}

static void
add_to_buffer(int item)
{
  record('a', item, bufptr);
  buffer[bufptr] = item;
  bufptr = (bufptr + 1) % BUFSIZE;
}
static int
get_from_buffer(void)
{
  int item;
  item = buffer[bufptr];
  record('r', item, bufptr);
  bufptr = (bufptr + 1) % BUFSIZE;
  return item;
}

static int
produce_item(void)
{
  static int item = 0;
  record('p', item, 0);
  return item++;
}

static void
consume_item(int item)
{
  record('c', item, 0);
}

static struct pt_sem full, empty;
 
static 
PT_THREAD(producer(struct pt *pt))
{
  static int produced;
  
  PT_BEGIN(pt);
  
  for(produced = 0; produced < NUM_ITEMS; ++produced) {
  
    PT_SEM_WAIT(pt, &full);
    
    add_to_buffer(produce_item());
    
    PT_SEM_SIGNAL(pt, &empty);
  }

  PT_END(pt);
}
 
static 
PT_THREAD(consumer(struct pt *pt))
{
  static int consumed;
  
  PT_BEGIN(pt);
 
  for(consumed = 0; consumed < NUM_ITEMS; ++consumed) {
    
    PT_SEM_WAIT(pt, &empty);
    
    consume_item(get_from_buffer());    
    
    PT_SEM_SIGNAL(pt, &full);
  }
 
  PT_END(pt);
}
 
static int
producer_then_consumer(struct pt *pt_producer, struct pt *pt_consumer)
{
  int producer_state = producer(pt_producer);
  return producer_state & consumer(pt_consumer);
}

static 
PT_THREAD(driver_thread(struct pt *pt))
{
  static struct pt pt_producer, pt_consumer;
 
  PT_BEGIN(pt);
  
  PT_SEM_INIT(&empty, 0);
  PT_SEM_INIT(&full, BUFSIZE);
 
  PT_INIT(&pt_producer);
  PT_INIT(&pt_consumer);
 
  PT_WAIT_THREAD(pt, producer_then_consumer(&pt_producer,
		     &pt_consumer));
 
  PT_END(pt);
}


int
main(void)
{
  struct pt driver_pt;
  int iterations = 0;

  PT_INIT(&driver_pt);

  while(PT_SCHEDULE(driver_thread(&driver_pt))) {
    ++iterations;
  }
  checksum = (unsigned short)(checksum + iterations);
  return checksum & 0x7FFF;
}
