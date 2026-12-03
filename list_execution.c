#include "list_execution.h"


void run_list(struct listcmd *list){
  run_foreground(list->left);
  run_foreground(list ->right);
}
