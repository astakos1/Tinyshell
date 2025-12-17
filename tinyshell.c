/**
 * @file tinyshell.c
 * @brief A simple UNIX shell with support for pipelines, I/O redirection, and
 * job control.
 * @version 3.0
 * @date 2023-10-27
 *
 * This shell provides a basic command-line interface.
 */

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include "explanations.h"

#ifndef PATH_MAX
/**
 * @def PATH_MAX
 * @brief Default maximum path length if not defined by the system.
 */
#define PATH_MAX 4096
#endif

/**
 * @var environ
 * @brief Reference to the system's environment variables.
 */
extern char **environ;

/** @brief Maximum length of a command line. */
#define MAX_LINE_LEN 1024
/** @brief Maximum number of commands in a single pipeline. */
#define MAX_CMDS 10

/**
 * @struct Command
 * @brief Represents a parsed command and its associated attributes.
 */
typedef struct {
  char **argv;      /**< Argument vector, NULL terminated. */
  int argc;         /**< Count of arguments. */
  int capacity;     /**< Allocated capacity for argv. */
  char *inputFile;  /**< Path for stdin redirection. */
  char *outputFile; /**< Path for stdout redirection. */
  char *errorFile;  /**< Path for stderr redirection. */
  int is_append;    /**< Flag indicating append mode (>>) or (2>>). */
} Command;

/* Function Prototypes */
void initCommand(Command *cmd);
void addArgument(Command *cmd, const char *arg_start, int len);
void freeCommand(Command *cmd);
void parseCommand(char *str, Command *cmd);
void printExplanations(Command *cmd);
int handleRedirection(Command *cmd);
int executePipeline(Command commands[], int num_commands, bool background,
                    const char *cmdline);
char *findExecutable(const char *cmd);
void setup_signal_handlers();

/* Raw mode helper prototypes */
void enableRawMode();
void disableRawMode();
int read_line_raw(char *buffer, int size);

/**
 * @enum JobState
 * @brief Defines the possible states of a background job.
 */
typedef enum {
  JOB_RUNNING, /**< The job is currently running. */
  JOB_STOPPED  /**< The job has been stopped (e.g., via Ctrl-Z). */
} JobState;

/**
 * @struct Job
 * @brief Represents a background or stopped job controlled by the shell.
 */
typedef struct {
  int jid;                    /**< Job ID (small integer). */
  pid_t pgid;                 /**< Process Group ID of the job leader. */
  char cmdline[MAX_LINE_LEN]; /**< The command line string of the job. */
  JobState state;             /**< Current state of the job. */
} Job;

/** @brief Maximum number of concurrent jobs supported. */
#define MAX_JOBS 128

/** @brief Array of active jobs. */
static Job jobs[MAX_JOBS];

/** @brief Counter for assigning next Job ID. */
static int next_jid = 1;

/** @brief Process Group ID of the shell itself. */
static pid_t shell_pgid = 0;

/**
 * @brief Adds a new job to the job list.
 *
 * Scans the job array for an empty slot and initializes it with the given
 * process group ID, command line, and state.
 *
 * @param pgid The process group ID of the job.
 * @param cmdline The command line string.
 * @param state The initial state of the job.
 * @return The assigned Job ID on success, or -1 if the job list is full.
 */
static int add_job(pid_t pgid, const char *cmdline, JobState state) {
  for (int i = 0; i < MAX_JOBS; i++) {
    if (jobs[i].jid == 0) {
      jobs[i].jid = next_jid++;
      jobs[i].pgid = pgid;
      strncpy(jobs[i].cmdline, cmdline, MAX_LINE_LEN - 1);
      jobs[i].cmdline[MAX_LINE_LEN - 1] = '\0';
      jobs[i].state = state;
      return jobs[i].jid;
    }
  }
  return -1;
}

/**
 * @brief Finds a job index by its Job ID.
 * @param jid The Job ID to search for.
 * @return The index in the jobs array, or -1 if not found.
 */
static int find_job_index_by_jid(int jid) {
  for (int i = 0; i < MAX_JOBS; i++)
    if (jobs[i].jid == jid)
      return i;
  return -1;
}

/**
 * @brief Finds a job index by its Process Group ID.
 * @param pgid The Process Group ID to search for.
 * @return The index in the jobs array, or -1 if not found.
 */
static int find_job_index_by_pgid(pid_t pgid) {
  for (int i = 0; i < MAX_JOBS; i++)
    if (jobs[i].pgid == pgid)
      return i;
  return -1;
}

/**
 * @brief Removes a job from the job list.
 *
 * Resets the job entry at the specified index to default values.
 *
 * @param idx The index of the job to remove.
 */
static void remove_job_index(int idx) {
  if (idx < 0 || idx >= MAX_JOBS)
    return;
  jobs[idx].jid = 0;
  jobs[idx].pgid = 0;
  jobs[idx].cmdline[0] = '\0';
  jobs[idx].state = JOB_RUNNING;
}

/**
 * @brief Signal handler for SIGCHLD.
 *
 * This function asynchronously reaps zombie processes and updates the status
 * of background jobs. It handles both terminated and stopped children.
 *
 * @param sig The signal number (SIGCHLD).
 */
static void sigchld_handler(int sig) {
  (void)sig; /* Unused */
  int status;
  pid_t pid;
  while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED)) > 0) {
    pid_t pgid = getpgid(pid);
    int idx = find_job_index_by_pgid(pgid);
    if (idx >= 0) {
      if (WIFEXITED(status) || WIFSIGNALED(status)) {
        printf("[%d] Done    %s\n", jobs[idx].jid, jobs[idx].cmdline);
        remove_job_index(idx);
      } else if (WIFSTOPPED(status)) {
        jobs[idx].state = JOB_STOPPED;
        printf("[%d]+ Stopped    %s\n", jobs[idx].jid, jobs[idx].cmdline);
      }
    }
  }
}

/* Builtins prototypes */
int builtin_fg(int jid);
int builtin_bg(int jid);

/**
 * @brief Brings a background or stopped job to the foreground.
 *
 * This command transfers terminal control to the specified job's process group,
 * keeps track of the job status, and waits for it to complete or stop again.
 *
 * @param jid The Job ID of the job to foreground.
 * @return 0 on success, -1 if the job is not found.
 */
int builtin_fg(int jid) {
  int idx = find_job_index_by_jid(jid);
  if (idx < 0) {
    fprintf(stderr, "fg: no such job %d\n", jid);
    return -1;
  }
  pid_t pgid = jobs[idx].pgid;
  jobs[idx].state = JOB_RUNNING;

  /* Send SIGCONT to the process group in case it was stopped */
  if (kill(-pgid, SIGCONT) < 0)
    perror("fg: kill(SIGCONT)");

  /* Give terminal control to the job */
  tcsetpgrp(STDIN_FILENO, pgid);

  int status;
  while (waitpid(-pgid, &status, WUNTRACED) > 0) {
    if (WIFSTOPPED(status)) {
      jobs[idx].state = JOB_STOPPED;
      printf("[%d]+ Stopped    %s\n", jobs[idx].jid, jobs[idx].cmdline);
      break;
    }
    if (WIFEXITED(status) || WIFSIGNALED(status)) {
      remove_job_index(idx);
      break;
    }
  }

  /* Restore terminal control to the shell */
  tcsetpgrp(STDIN_FILENO, shell_pgid ? shell_pgid : getpid());
  return 0;
}

/**
 * @brief Resumes a stopped job in the background.
 *
 * This command sends SIGCONT to the specified job's process group and updates
 * its state to RUNNING, without waiting for it.
 *
 * @param jid The Job ID of the job to resume.
 * @return 0 on success, -1 if the job is not found.
 */
int builtin_bg(int jid) {
  int idx = find_job_index_by_jid(jid);
  if (idx < 0) {
    fprintf(stderr, "bg: no such job %d\n", jid);
    return -1;
  }
  pid_t pgid = jobs[idx].pgid;

  if (kill(-pgid, SIGCONT) < 0)
    perror("bg: kill(SIGCONT)");

  jobs[idx].state = JOB_RUNNING;
  printf("[%d]+ %s &\n", jobs[idx].jid, jobs[idx].cmdline);
  return 0;
}

/**
 * @brief The main function and entry point of the shell.
 *
 * Runs the main Read-Eval-Print Loop (REPL):
 * 1. Initializes the shell's process group and signal handlers.
 * 2. Displays prompt and reads input (supporting raw mode).
 * 3. Parses input into pipeline commands.
 * 4. Handles built-in commands (exit, cd, fg, bg).
 * 5. Executes external commands via pipelines.
 * 6. Manages job control notifications.
 *
 * @return EXIT_SUCCESS on clean exit.
 */
int main(void) {
  char line[MAX_LINE_LEN];
  int is_interactive = isatty(STDIN_FILENO);

  /* Initialize shell process group for job control */
  shell_pgid = getpid();
  if (setpgid(shell_pgid, shell_pgid) < 0) {
    /* Proceed even if setpgid fails, though job control may be degraded */
  }
  setup_signal_handlers();

  while (1) {
    if (is_interactive) {
      printf("tinyshell> ");
      fflush(stdout);

      if (read_line_raw(line, sizeof(line)) < 0) {
        if (is_interactive)
          printf("\n");
        break;
      }
    } else {
      if (fgets(line, sizeof(line), stdin) == NULL) {
        break;
      }
      line[strcspn(line, "\n")] = 0;
    }

    Command commands[MAX_CMDS];
    int num_commands = 0;
    char *next_cmd = line;
    char *command_str;
    bool background = false;
    char cmdline[MAX_LINE_LEN];

    while ((command_str = strsep(&next_cmd, "|")) != NULL &&
           num_commands < MAX_CMDS) {
      initCommand(&commands[num_commands]);
      parseCommand(command_str, &commands[num_commands]);

      if (commands[num_commands].argc > 0 || commands[num_commands].inputFile ||
          commands[num_commands].outputFile ||
          commands[num_commands].errorFile) {
        if (is_interactive && commands[num_commands].argc > 0) {
          printExplanations(&commands[num_commands]);
        }
        num_commands++;
      } else {
        freeCommand(&commands[num_commands]);
      }
    }

    if (num_commands == 0)
      continue;

    strncpy(cmdline, line, sizeof(cmdline) - 1);
    cmdline[sizeof(cmdline) - 1] = '\0';
    char *nl = strchr(cmdline, '\n');
    if (nl)
      *nl = '\0';

    if (commands[num_commands - 1].argc > 0) {
      char *lastarg =
          commands[num_commands - 1].argv[commands[num_commands - 1].argc - 1];
      if (strcmp(lastarg, "&") == 0) {
        free(lastarg);
        commands[num_commands - 1].argv[--commands[num_commands - 1].argc] =
            NULL;
        background = true;
      }
    }

    if (num_commands == 1 && commands[0].argc > 0) {
      if (strcmp(commands[0].argv[0], "exit") == 0) {
        for (int i = 0; i < num_commands; i++)
          freeCommand(&commands[i]);
        break;
      }
      if (strcmp(commands[0].argv[0], "cd") == 0) {
        const char *target_dir =
            commands[0].argc > 1 ? commands[0].argv[1] : getenv("HOME");
        if (chdir(target_dir) != 0) {
          perror("tinyshell: cd");
        }
        for (int i = 0; i < num_commands; i++)
          freeCommand(&commands[i]);
        continue;
      }
    }

    if (num_commands == 1 && commands[0].argc > 0) {
      if (strcmp(commands[0].argv[0], "fg") == 0 ||
          strcmp(commands[0].argv[0], "bg") == 0) {
        if (strcmp(commands[0].argv[0], "fg") == 0) {
          if (commands[0].argc < 2) {
            fprintf(stderr, "fg: usage: fg %%job\n");
          } else {
            char *arg = commands[0].argv[1];
            if (arg[0] == '%') {
              int jid = atoi(arg + 1);
              extern int builtin_fg(int jid);
              builtin_fg(jid);
            } else {
              fprintf(stderr, "fg: expected %%N\n");
            }
          }
        } else {
          if (commands[0].argc < 2) {
            fprintf(stderr, "bg: usage: bg %%job\n");
          } else {
            char *arg = commands[0].argv[1];
            if (arg[0] == '%') {
              int jid = atoi(arg + 1);
              extern int builtin_bg(int jid);
              builtin_bg(jid);
            } else {
              fprintf(stderr, "bg: expected %%N\n");
            }
          }
        }
        for (int i = 0; i < num_commands; i++)
          freeCommand(&commands[i]);
        continue;
      }
    }

    executePipeline(commands, num_commands, background, cmdline);

    for (int i = 0; i < num_commands; i++) {
      freeCommand(&commands[i]);
    }
  }
  return EXIT_SUCCESS;
}

/**
 * @brief Initializes a Command struct with default values.
 * @param cmd Pointer to the Command struct to initialize.
 */
void initCommand(Command *cmd) {
  cmd->argv = malloc(8 * sizeof(char *));
  cmd->argv[0] = NULL;
  cmd->argc = 0;
  cmd->capacity = 8;
  cmd->inputFile = NULL;
  cmd->outputFile = NULL;
  cmd->errorFile = NULL;
  cmd->is_append = 0;
}

/**
 * @brief Adds an argument to a command's argument vector.
 *
 * Resizes the argument vector if necessary and duplicates the argument string.
 *
 * @param cmd The command to append the argument to.
 * @param arg_start Pointer to the start of the argument string.
 * @param len Length of the argument string.
 */
void addArgument(Command *cmd, const char *arg_start, int len) {
  if (cmd->argc + 1 >= cmd->capacity) {
    cmd->capacity *= 2;
    cmd->argv = realloc(cmd->argv, cmd->capacity * sizeof(char *));
  }
  cmd->argv[cmd->argc++] = strndup(arg_start, len);
  cmd->argv[cmd->argc] = NULL;
}

/**
 * @brief Frees all dynamic memory associated with a command.
 * @param cmd Pointer to the Command struct to free.
 */
void freeCommand(Command *cmd) {
  if (!cmd)
    return;
  for (int i = 0; i < cmd->argc; i++) {
    free(cmd->argv[i]);
  }
  free(cmd->argv);
  free(cmd->inputFile);
  free(cmd->outputFile);
  free(cmd->errorFile);
}

/**
 * @brief Parses a raw command string into a Command struct.
 *
 * identifying arguments, quotes, and redirection operators.
 * Handles:
 * - Quotes (single and double) preserving spaces.
 * - Redirection operators (>, <, >>, 2>, 2>>).
 *
 * @param str The raw command string.
 * @param cmd Pointer to the Command struct to populate.
 */
void parseCommand(char *str, Command *cmd) {
  char *p = str;
  while (*p) {
    while (*p && isspace(*p))
      p++;
    if (*p == '\0')
      break;

    char *start = p;
    if (strncmp(p, "2>>", 3) == 0) {
      p += 3;
      while (*p && isspace(*p))
        p++;
      start = p;
      while (*p && !isspace(*p))
        p++;
      cmd->errorFile = strndup(start, p - start);
      cmd->is_append = 1;
    } else if (strncmp(p, "2>", 2) == 0) {
      p += 2;
      while (*p && isspace(*p))
        p++;
      start = p;
      while (*p && !isspace(*p))
        p++;
      cmd->errorFile = strndup(start, p - start);
    } else if (strncmp(p, ">>", 2) == 0) {
      p += 2;
      while (*p && isspace(*p))
        p++;
      start = p;
      while (*p && !isspace(*p))
        p++;
      cmd->outputFile = strndup(start, p - start);
      cmd->is_append = 1;
    } else if (*p == '>') {
      p++;
      while (*p && isspace(*p))
        p++;
      start = p;
      while (*p && !isspace(*p))
        p++;
      cmd->outputFile = strndup(start, p - start);
    } else if (*p == '<') {
      p++;
      while (*p && isspace(*p))
        p++;
      start = p;
      while (*p && !isspace(*p))
        p++;
      cmd->inputFile = strndup(start, p - start);
    } else {
      char quote = 0;
      if (*p == '\'' || *p == '"') {
        quote = *p++;
        start = p;
        while (*p && *p != quote)
          p++;
        addArgument(cmd, start, p - start);
        if (*p)
          p++;
      } else {
        start = p;
        while (*p && !isspace(*p) && !strchr("|<>", *p))
          p++;
        addArgument(cmd, start, p - start);
      }
    }
  }
}

/**
 * @brief Prints explanations for command flags (Interactive mode).
 * @param cmd The command to analyze.
 */
void printExplanations(Command *cmd) {
  printf("--- Command/Flag Explanation ---\n");
  for (int i = 0; i < cmd->argc; i++) {
    int found = 0;
    for (int j = 0; j < num_descriptions; j++) {
      if (strcmp(cmd->argv[i], descriptions[j].key) == 0) {
        printf("  %s: %s\n", descriptions[j].key, descriptions[j].value);
        found = 1;
        break;
      }
    }
    if (!found && i == 0) {
      printf("  (No explanation available for '%s')\n", cmd->argv[0]);
    }
  }
  printf("--------------------------------\n");
}

/**
 * @brief Configures file descriptors for I/O redirection.
 *
 * Checks the Command struct for input/output/error redirection paths and
 * uses dup2 to replace stdin/stdout/stderr.
 *
 * @param cmd The command containing redirection info.
 * @return 0 on success, -1 on failure.
 */
int handleRedirection(Command *cmd) {
  int fd;
  if (cmd->inputFile) {
    fd = open(cmd->inputFile, O_RDONLY);
    if (fd < 0 || dup2(fd, STDIN_FILENO) < 0) {
      perror("tinyshell: input redirection");
      if (fd >= 0)
        close(fd);
      return -1;
    }
    close(fd);
  }
  if (cmd->outputFile) {
    int flags = O_WRONLY | O_CREAT | (cmd->is_append ? O_APPEND : O_TRUNC);
    fd = open(cmd->outputFile, flags, 0644);
    if (fd < 0 || dup2(fd, STDOUT_FILENO) < 0) {
      perror("tinyshell: output redirection");
      if (fd >= 0)
        close(fd);
      return -1;
    }
    close(fd);
  }
  if (cmd->errorFile) {
    int flags = O_WRONLY | O_CREAT | (cmd->is_append ? O_APPEND : O_TRUNC);
    fd = open(cmd->errorFile, flags, 0644);
    if (fd < 0 || dup2(fd, STDERR_FILENO) < 0) {
      perror("tinyshell: error redirection");
      if (fd >= 0)
        close(fd);
      return -1;
    }
    close(fd);
  }
  return 0;
}

/**
 * @brief Executes a pipeline of commands.
 *
 * Sets up pipes, forks children, configures process groups for job control,
 * and manages foreground/background execution.
 *
 * @param commands Array of Command structs.
 * @param num_commands Number of commands in the pipeline.
 * @param background True if the pipeline should run in the background.
 * @param cmdline The raw command line string (for job listing).
 * @return Always returns 1 to keep the shell running.
 */
int executePipeline(Command commands[], int num_commands, bool background,
                    const char *cmdline) {
  if (num_commands == 0)
    return 1;

  int num_pipes = num_commands - 1;
  int pipe_fds[2 * num_pipes];
  pid_t pgid = 0;

  for (int i = 0; i < num_pipes; i++) {
    if (pipe(pipe_fds + i * 2) < 0) {
      perror("tinyshell: pipe");
      return 1;
    }
  }

  for (int i = 0; i < num_commands; i++) {
    pid_t pid = fork();
    if (pid < 0) {
      perror("tinyshell: fork");
      return 1;
    }

    if (pid == 0) {
      /* Child Process */
      if (pgid == 0)
        setpgid(0, 0);
      else
        setpgid(0, pgid);

      /* Restore default signal handlers */
      struct sigaction sa_dfl;
      sigemptyset(&sa_dfl.sa_mask);
      sa_dfl.sa_flags = 0;
      sa_dfl.sa_handler = SIG_DFL;
      sigaction(SIGINT, &sa_dfl, NULL);
      sigaction(SIGTSTP, &sa_dfl, NULL);

      if (i > 0)
        dup2(pipe_fds[(i - 1) * 2], STDIN_FILENO);
      if (i < num_commands - 1)
        dup2(pipe_fds[i * 2 + 1], STDOUT_FILENO);

      for (int j = 0; j < 2 * num_pipes; j++)
        close(pipe_fds[j]);

      if (handleRedirection(&commands[i]) != 0)
        exit(EXIT_FAILURE);

      if (commands[i].argc == 0)
        exit(EXIT_SUCCESS);

      char *exec_path = findExecutable(commands[i].argv[0]);
      if (!exec_path) {
        fprintf(stderr, "tinyshell: %s: command not found\n",
                commands[i].argv[0]);
        exit(127);
      }
      execve(exec_path, commands[i].argv, environ);
      perror("tinyshell: execve");
      free(exec_path);
      exit(EXIT_FAILURE);
    } else {
      /* Parent Process */
      if (pgid == 0)
        pgid = pid;
      setpgid(pid, pgid);
    }
  }

  for (int i = 0; i < 2 * num_pipes; i++)
    close(pipe_fds[i]);

  if (background) {
    /* Block SIGCHLD to avoid race conditions */
    sigset_t mask, prev;
    sigemptyset(&mask);
    sigaddset(&mask, SIGCHLD);
    sigprocmask(SIG_BLOCK, &mask, &prev);

    int jid = add_job(pgid, cmdline, JOB_RUNNING);

    sigprocmask(SIG_SETMASK, &prev, NULL);

    printf("[%d] %d\n", jid, (int)pgid);
    return 1;
  }

  /* Foreground execution */
  tcsetpgrp(STDIN_FILENO, pgid);

  int status;
  pid_t w;
  while ((w = waitpid(-pgid, &status, WUNTRACED)) > 0) {
    if (WIFSTOPPED(status)) {
      int jid = add_job(pgid, cmdline, JOB_STOPPED);
      printf("[%d]+ Stopped    %s\n", jid, cmdline);
      break;
    }
    if (WIFEXITED(status) || WIFSIGNALED(status)) {
      continue;
    }
  }

  tcsetpgrp(STDIN_FILENO, shell_pgid ? shell_pgid : getpid());

  return 1;
}

/**
 * @brief Searches for an executable in the PATH.
 * @param cmd The command name.
 * @return Full path to executable or NULL. Caller must free.
 */
char *findExecutable(const char *cmd) {
  if (!cmd || cmd[0] == '\0')
    return NULL;
  if (strchr(cmd, '/')) {
    return access(cmd, X_OK) == 0 ? strdup(cmd) : NULL;
  }
  char *path_env = getenv("PATH");
  if (!path_env)
    return NULL;
  char *path_copy = strdup(path_env);
  if (!path_copy)
    return NULL;

  char *saveptr;
  char *dir = strtok_r(path_copy, ":", &saveptr);
  while (dir) {
    char full_path[PATH_MAX];
    snprintf(full_path, sizeof(full_path), "%s/%s", dir, cmd);
    if (access(full_path, X_OK) == 0) {
      free(path_copy);
      return strdup(full_path);
    }
    dir = strtok_r(NULL, ":", &saveptr);
  }
  free(path_copy);
  return NULL;
}

/**
 * @brief Configures global signal handlers for the shell.
 */
void setup_signal_handlers() {
  /* Ignore TTY signals */
  signal(SIGTTOU, SIG_IGN);
  signal(SIGTTIN, SIG_IGN);

  tcsetpgrp(STDIN_FILENO, shell_pgid);

  /* Ignore INTERRUPT and QUIT in shell */
  struct sigaction sa_ign;
  sigemptyset(&sa_ign.sa_mask);
  sa_ign.sa_flags = SA_RESTART;
  sa_ign.sa_handler = SIG_IGN;
  sigaction(SIGINT, &sa_ign, NULL);
  sigaction(SIGTSTP, &sa_ign, NULL);

  /* Handle SIGCHLD for job control */
  struct sigaction sa_chld;
  sigemptyset(&sa_chld.sa_mask);
  sa_chld.sa_flags = SA_RESTART;
  sa_chld.sa_handler = sigchld_handler;
  sigaction(SIGCHLD, &sa_chld, NULL);
}

/* --- Raw Mode & Autocomplete --- */

static struct termios orig_termios;
static int raw_mode_enabled = 0;

/**
 * @brief Restores the terminal to its original canonical mode.
 *
 * This function is registered with atexit() to ensure the terminal is reset
 * even if the shell exits unexpectedly.
 */
void disableRawMode() {
  if (raw_mode_enabled) {
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
    raw_mode_enabled = 0;
  }
}

/**
 * @brief Enables raw mode for the terminal.
 *
 * Disables canonical mode (line buffering), echo, and extended input processing
 * to allow character-by-character input reading. Keeps ISIG enabled so signals
 * like Ctrl-C still work.
 */
void enableRawMode() {
  if (!isatty(STDIN_FILENO))
    return;
  tcgetattr(STDIN_FILENO, &orig_termios);
  atexit(disableRawMode);
  struct termios raw = orig_termios;
  /* Disable ECHO, ICANON (canonical mode). Keep ISIG for signals. */
  raw.c_lflag &= ~(ECHO | ICANON);
  tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
  raw_mode_enabled = 1;
}

/**
 * @brief Performs tab completion for the current input buffer.
 *
 * Scans the current directory for files matching the partial word before the
 * cursor. Functionality:
 * - One match: auto-completes the word.
 * - Multiple matches: beeps (bell character).
 * - No match: does nothing.
 *
 * @param buffer The current input buffer.
 * @param pos Pointer to the current cursor position index.
 * @param max_len Maximum length of the buffer.
 */
static void perform_tab_completion(char *buffer, int *pos, int max_len) {
  /* Identify partial word from cursor backwards */
  int start = *pos;
  while (start > 0 && !isspace(buffer[start - 1])) {
    start--;
  }
  int word_len = *pos - start;
  char partial[256];
  if (word_len >= 255)
    return;
  strncpy(partial, buffer + start, word_len);
  partial[word_len] = '\0';

  DIR *d = opendir(".");
  if (!d)
    return;

  struct dirent *dir;
  char match[256];
  int match_count = 0;

  while ((dir = readdir(d)) != NULL) {
    if (strncmp(dir->d_name, partial, word_len) == 0) {
      if (strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0)
        continue;

      strcpy(match, dir->d_name);
      match_count++;
    }
  }
  closedir(d);

  if (match_count == 1) {
    /* Complete the word */
    int remaining_len = strlen(match) - word_len;
    if (*pos + remaining_len < max_len - 1) {
      for (int i = 0; i < remaining_len; i++) {
        char c = match[word_len + i];
        buffer[(*pos)++] = c;
        if (raw_mode_enabled)
          putchar(c);
      }
      buffer[*pos] = '\0';
    }
    putchar('\a'); /* Beep */
  }
}

/**
 * @brief Reads a line of input in raw mode.
 *
 * Handles special keys:
 * - Backspace (127 or 8): edits the buffer.
 * - Tab (9): triggers autocomplete.
 * - Enter (10 or 13): submits the line.
 * - Ctrl-D: returns -1 (EOF).
 *
 * @param buffer Buffer to store the read line.
 * @param size Maximum size of the buffer.
 * @return 0 on success (line read), -1 on EOF or error.
 */
int read_line_raw(char *buffer, int size) {
  if (!isatty(STDIN_FILENO)) {
    /* Fallback for non-interactive (scripts/pipes) */
    if (fgets(buffer, size, stdin) == NULL)
      return -1;
    /* Remove trailing newline */
    size_t len = strlen(buffer);
    if (len > 0 && buffer[len - 1] == '\n')
      buffer[len - 1] = '\0';
    return 0;
  }

  enableRawMode();
  int pos = 0;
  memset(buffer, 0, size);

  while (1) {
    char c;
    if (read(STDIN_FILENO, &c, 1) != 1)
      break;

    if (c == 13 || c == 10) { /* Enter */
      putchar('\n');
      break;
    } else if (c == 127 || c == 8) { /* Backspace */
      if (pos > 0) {
        pos--;
        buffer[pos] = '\0';
        printf("\b \b"); /* Erase character on screen */
        fflush(stdout);
      }
    } else if (c == 9) { /* TAB */
      perform_tab_completion(buffer, &pos, size);
    } else if (c >= 32 && c < 127) { /* Printable char */
      if (pos < size - 1) {
        buffer[pos++] = c;
        putchar(c);
        fflush(stdout);
      }
    } else if (c == 4) { /* Ctrl-D */
      if (pos == 0)
        return -1; /* EOF on empty line */
    }
    /* Ignore other control keys */
  }

  /* Terminate string */
  buffer[pos] = '\0';
  disableRawMode();
  return 0;
}