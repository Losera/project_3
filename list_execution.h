#ifndef LIST_EXECUTION_H
#define LIST_EXECUTION_H

#include "parser.h"

// Prposed shared interface, returns after the foregorund job is finished

void run_foreground(struct cmd *cmd);
void run_list(struct listcmd *list);

#endif
