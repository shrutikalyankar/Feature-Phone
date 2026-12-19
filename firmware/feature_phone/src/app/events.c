#include "events.h"

#define EVQ_LEN 32u

static event_t  q[EVQ_LEN];
static uint8_t  q_head, q_tail;

void ev_post(uint8_t type, uint8_t key, uint16_t arg)
{
  uint8_t next = (uint8_t)((q_tail + 1u) % EVQ_LEN);
  if (next == q_head) return;               /* full: drop (UI redraws from state anyway) */
  q[q_tail].type = type;
  q[q_tail].key  = key;
  q[q_tail].arg  = arg;
  q_tail = next;
}

bool ev_get(event_t *e)
{
  if (q_head == q_tail) return false;
  *e = q[q_head];
  q_head = (uint8_t)((q_head + 1u) % EVQ_LEN);
  return true;
}
