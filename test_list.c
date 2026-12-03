// test file for run_foreground and run_list, run_forground remains donovans

#include "list_execution.h"
#include <assert.h>

static struct cmd *calls[2];
static int call_count = 0;


void run_foreground(struct cmd *cmd){
  if (call_count < 2) calls[call_count] = cmd;
  call_count++;
}


int main(void){
  struct cmd left = { .type = EXEC};
  struct cmd right = { .type=EXEC};
  struct listcmd list = {
    .type = LIST,
    .left = &left,
    .right = &right
  };

  run_list(&list);

  assert(call_count == 2);
  assert(calls[0] == &left);
  assert(calls[1] == &right);
  return 0;
}
