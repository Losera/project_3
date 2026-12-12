#include <sys/types.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdbool.h>
#include <unistd.h>
#include <signal.h>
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

static void reap_bg_children(void) {
  pid_t pid;
  while ((pid = waitpid(-1, NULL, WNOHANG)) != 0) {
    if (!(pid > 0) && (errno != EINTR)) {
      if (errno != ECHILD) {
        perror("waitpid");
      }
      break;
    }
  }
}

volatile pid_t fg_pgid = -1;
pid_t shell_pid = -1;

void runcmd(struct cmd *cmd)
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
    
    bool top_level = (shell_pid == getpid());
    
    switch(cmd->type){
        case EXEC: {
            ecmd = (struct execcmd*)cmd;
            if(ecmd->argv[0] == 0)
            {
                goto runcmd_exit;
            }
            
            pid_t pid = fork();
            if (pid < 0) {
              perror("fork");
            } else if (pid == 0) {
              if (top_level) {
                setpgid(0, 0);
                struct sigaction sa = {0};
                sa.sa_handler = SIG_DFL;
                sigemptyset(&sa.sa_mask);
                sa.sa_flags = 0;
                sigaction(SIGINT, &sa, NULL);
              }
              execvp(ecmd->argv[0], ecmd->argv);
              perror("execvp");
              _exit(0);
            } else {
              if (top_level) {
                setpgid(pid, pid);
                fg_pgid = pid;
              }
              int status;
              pid_t result;
              while ((result = waitpid(pid, &status, 0)) == -1) {
                if (errno != EINTR) {
                  perror("waitpid");
                  break;
                }
              }
              if (top_level) {
                fg_pgid = -1;
                reap_bg_children();
              }
              if ((result > 0) && WIFEXITED(status)) {
                if (WEXITSTATUS(status) > 0) {
                  fprintf(stderr, "Non-zero exit code (%d) detected\n", WEXITSTATUS(status));
                }
              }
            }
            
            break;
        }
        case REDIR:
            rcmd = (struct redircmd*)cmd;

            runcmd(rcmd->cmd);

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

            runcmd(lcmd->left);
            runcmd(lcmd->right);
            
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
              
              if (top_level) {
                setpgid(0, 0);
                struct sigaction sa = {0};
                sa.sa_handler = SIG_DFL;
                sigemptyset(&sa.sa_mask);
                sa.sa_flags = 0;
                sigaction(SIGINT, &sa, NULL);
              }
              
              runcmd(pcmd->left);
              _exit(0);
            } else if (left_pid > 0) {
              if (top_level) {
                setpgid(left_pid, left_pid);
                fg_pgid = left_pid;
              }
            }

            pid_t right_pid = fork();

            if(right_pid == -1){
              perror("fork");
              close(pipefd[0]);
              close(pipefd[1]);
              wait_for_child(left_pid);
              if (top_level) {
                fg_pgid = -1;
                reap_bg_children();
              }
              break;
            }

            if (right_pid == 0) {
              if (dup2(pipefd[0], STDIN_FILENO) == -1){
                perror("dup2");
                _exit(1);
               }
            
              close(pipefd[0]);
              close(pipefd[1]);
              
              if (top_level) {
                setpgid(0, left_pid);
                struct sigaction sa = {0};
                sa.sa_handler = SIG_DFL;
                sigemptyset(&sa.sa_mask);
                sa.sa_flags = 0;
                sigaction(SIGINT, &sa, NULL);
              }
           
              runcmd(pcmd->right);
              _exit(0);     
            } else if (right_pid > 0) {
              if (top_level) {
                setpgid(right_pid, left_pid);
              }
            }
          
          close(pipefd[0]);
          close(pipefd[1]);

          wait_for_child(left_pid);
          wait_for_child(right_pid);
          
          if (top_level) {
            fg_pgid = -1;
            reap_bg_children();
          }
          
          break;
        }


          

        case BACK: {
            bcmd = (struct backcmd*)cmd;
            
            pid_t pid = fork();
            if (pid < 0) {
              perror("fork");
            } else if (pid == 0) {
              setpgid(0, 0);
              struct sigaction sa = {0};
              sa.sa_handler = SIG_IGN;
              sigemptyset(&sa.sa_mask);
              sa.sa_flags = 0;
              sigaction(SIGINT, &sa, NULL);
              runcmd(bcmd->cmd);
              _exit(0);
            } else {
              setpgid(pid, pid);
            }
            break;
        }
        default:
            PANIC("");
    
    }
    
    runcmd_exit:

    return;
}

static void sgnlhdlr(int signum) {
  int saved_errno = errno;
  if (fg_pgid > 1) {
    kill(-fg_pgid, SIGINT);
  } else {
    const char msg[] = "Ctrl-C catched. But currently there is no foreground process running.\n";
    write(STDOUT_FILENO, msg, sizeof(msg)-1);
  }
  errno = saved_errno;
}

int main(void)
{
    shell_pid = getpid();
    
    static char buf[1024];
    int fd;

    setbuf(stdout, NULL);
    
    struct sigaction sa = {0};
    sa.sa_handler = sgnlhdlr;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa, NULL);
    
    // Read and run input commands.
    while(getcmd(buf, sizeof(buf)) >= 0)
    {
        struct cmd * command;
        command = parsecmd(buf);
        runcmd(command); // TODO: run the parsed command instead of printing it
    }

    PANIC("getcmd error!\n");
    return 0;
}