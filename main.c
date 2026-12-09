#include <sys/types.h>
#include <sys/wait.h>
#include <stdio.h>
#include "parser.h"
#include <errno.h>

static void wait_for_child(pid_t pid){
  while (waitpid(pid, NULL, 0) == -1) {
    if (errno != EINTR){
      perror("waitpid");
      break;
    }
  }
}

void printcmd(struct cmd *cmd)
{
    struct backcmd *bcmd = NULL;
    struct execcmd *ecmd = NULL;
    struct listcmd *lcmd = NULL;
    struct pipecmd *pcmd = NULL;
    struct redircmd *rcmd = NULL;

    int i = 0;
    
    if(cmd == NULL)
    {
        PANIC("NULL addr!");
        return;
    }
    

    switch(cmd->type){
        case EXEC:
            ecmd = (struct execcmd*)cmd;
            if(ecmd->argv[0] == 0)
            {
                goto printcmd_exit;
            }

            /*MSG("COMMAND: %s", ecmd->argv[0]);
            for (i = 1; i < MAXARGS; i++)
            {            
                if (ecmd->argv[i] != NULL)
                {
                    MSG(", arg-%d: %s", i, ecmd->argv[i]);
                }
            }
            MSG("\n");*/
            
            pid_t pid = fork();
            if (pid < 0) {
              fprintf(stderr, "Error: fork failed\n");
            } else if (pid == 0) {
              execvp(ecmd->argv[0], ecmd->argv);
              fprintf(stderr, "Error: command execution failed\n");
              exit(1);
            } else {
              int status;
              pid_t result = waitpid(pid, &status, 0);
              if ((result > 0) && WIFEXITED(status)) {
                if (WEXITSTATUS(status) > 0) {
                  printf("Non-zero exit code (%d) detected\n", WEXITSTATUS(status));
                }
              }
            }
            
            break;

        case REDIR:
            rcmd = (struct redircmd*)cmd;

            printcmd(rcmd->cmd);

            if (0 == rcmd->fd_to_close)
            {
                MSG("... input of the above command will be redirected from file \"%s\". \n", rcmd->file);
            }
            else if (1 == rcmd->fd_to_close)
            {
                MSG("... output of the above command will be redirected to file \"%s\". \n", rcmd->file);
            }
            else
            {
                PANIC("");
            }

            break;

        case LIST:
            lcmd = (struct listcmd*)cmd;

            printcmd(lcmd->left);
            MSG("\n\n");
            printcmd(lcmd->right);
            
            break;

        case PIPE: {
            pcmd = (struct pipecmd *) cmd;
            int pipefd[2];
            
            if (pipe(pipefd) == -1) {
              perror("pipe");
              break;
            }

            pid_t left_pid = fork();

            if (left_pid == -1) {
              perror("fork");
              close(pipefd[0]);
              close(pipefd[1]);
              break;
            }

            if (left_pid == 0) {
              if (dup2(pipefd[1], STDOUT_FILENO) == -1){
                  perror("dup2");
                  _exit(1);
              }
              
              close(pipefd[0]);
              close(pipefd[1]);

              printcmd(pcmd->left);
              _exit(0);
            }

            pid_t right_pid = fork();

            if(right_pid == -1){
              perror("fork");
              close(pipefd[0]);
              close(pipefd[1]);
              wait_for_child(left_pid);
              break;
            }

            if (right_pid == 0) {
              if (dup2(pipefd[0], STDIN_FILENO) == -1){
                perror("dup2");
                _exit(1);
               }
            
              close(pipefd[0]);
              close(pipefd[1]);
           
              printcmd(pcmd->right);
              _exit(0);     
            }
          
          close(pipefd[0]);
          close(pipefd[1]);

          wait_for_child(left_pid);
          wait_for_child(right_pid);
          break;
        }


          

        case BACK:
            bcmd = (struct backcmd*)cmd;

            printcmd(bcmd->cmd);
            MSG("... the above command will be executed in background. \n");    

            break;


        default:
            PANIC("");
    
    }
    
    printcmd_exit:

    return;
}


int main(void)
{
    static char buf[1024];
    int fd;

    setbuf(stdout, NULL);

    // Read and run input commands.
    while(getcmd(buf, sizeof(buf)) >= 0)
    {
        struct cmd * command;
        command = parsecmd(buf);
        printcmd(command); // TODO: run the parsed command instead of printing it
    }

    PANIC("getcmd error!\n");
    return 0;
}
