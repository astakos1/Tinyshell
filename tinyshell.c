/**
 * @file tinyshell.c
 * @brief A simple UNIX shell with support for pipelines and I/O redirection.
 * @version 3.0
 * @date 2023-10-27
 *
 * This shell provides a basic command-line interface. It supports executing
 * external commands, chaining commands with pipes (`|`), and redirecting
 * standard input, output, and error streams (`<`, `>`, `>>`, `2>`, `2>>`).
 * The parser is manually implemented to robustly handle quoted arguments
 * and redirection operators, even without spaces.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <ctype.h>
#include <limits.h>

#include "explanations.h"

/**
 * @var extern char** environ
 * @brief The system's environment variables, accessible to the shell.
 */
extern char **environ;

// --- Constants ---
#define MAX_LINE_LEN 1024 ///< Maximum length of a command line.
#define MAX_CMDS 10       ///< Maximum number of commands in a single pipeline.

/**
 * @struct Command
 * @brief Represents a single parsed command, its arguments, and I/O settings.
 *
 * This structure holds all information required to execute one stage of a
 * command pipeline. It uses a dynamically sized argument vector.
 */
typedef struct {
    char** argv;      /**< Dynamically allocated, NULL-terminated argument vector. */
    int argc;         /**< Number of arguments in argv. */
    int capacity;     /**< Current allocated capacity of the argv array. */
    char* inputFile;  /**< Path for input redirection (`<`). NULL if not used. */
    char* outputFile; /**< Path for output redirection (`>` or `>>`). NULL if not used. */
    char* errorFile;  /**< Path for stderr redirection (`2>` or `2>>`). NULL if not used. */
    int is_append;    /**< Flag for append mode. 1 for `>>` or `2>>`, 0 otherwise. */
} Command;

// --- Function Prototypes ---
void initCommand(Command* cmd);
void addArgument(Command* cmd, const char* arg_start, int len);
void freeCommand(Command* cmd);
void parseCommand(char* str, Command* cmd);
void printExplanations(Command* cmd);
int handleRedirection(Command* cmd);
int executePipeline(Command commands[], int num_commands);
char* findExecutable(const char* cmd);

/**
 * @brief The main function and entry point of the shell.
 *
 * This function runs the main loop of the shell, which includes:
 * 1. Displaying a prompt (in interactive mode).
 * 2. Reading a line of input.
 * 3. Parsing the line into a pipeline of commands.
 * 4. Executing built-in commands (`exit`, `cd`) or external pipelines.
 * 5. Freeing allocated memory before the next loop.
 * @return EXIT_SUCCESS on successful exit.
 */
int main(void) {
    char line[MAX_LINE_LEN];
    int is_interactive = isatty(STDIN_FILENO);

    while (1) {
        if (is_interactive) {
            printf("tinyshell> ");
            fflush(stdout);
        }

        if (fgets(line, sizeof(line), stdin) == NULL) {
            if (is_interactive) printf("\n");
            break;
        }

        Command commands[MAX_CMDS];
        int num_commands = 0;
        char* next_cmd = line;
        char* command_str;

        while ((command_str = strsep(&next_cmd, "|")) != NULL && num_commands < MAX_CMDS) {
            initCommand(&commands[num_commands]);
            parseCommand(command_str, &commands[num_commands]);
            
            if (commands[num_commands].argc > 0 || commands[num_commands].inputFile || commands[num_commands].outputFile || commands[num_commands].errorFile) {
                if (is_interactive && commands[num_commands].argc > 0) {
                    printExplanations(&commands[num_commands]);
                }
                num_commands++;
            } else {
                freeCommand(&commands[num_commands]);
            }
        }

        if (num_commands == 0) continue;

        if (num_commands == 1 && commands[0].argc > 0) {
            if (strcmp(commands[0].argv[0], "exit") == 0) {
                for (int i = 0; i < num_commands; i++) freeCommand(&commands[i]);
                break;
            }
            if (strcmp(commands[0].argv[0], "cd") == 0) {
                const char* target_dir = commands[0].argc > 1 ? commands[0].argv[1] : getenv("HOME");
                if (chdir(target_dir) != 0) {
                    perror("tinyshell: cd");
                }
                for (int i = 0; i < num_commands; i++) freeCommand(&commands[i]);
                continue;
            }
        }

        executePipeline(commands, num_commands);

        for (int i = 0; i < num_commands; i++) {
            freeCommand(&commands[i]);
        }
    }
    return EXIT_SUCCESS;
}

/**
 * @brief Initializes a Command struct with default values and allocates memory.
 * @param cmd A pointer to the Command struct to initialize.
 */
void initCommand(Command* cmd) {
    cmd->argv = malloc(8 * sizeof(char*));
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
 * This function dynamically resizes the argument vector if its capacity is
 * exceeded. It duplicates the provided argument string into new memory.
 * @param cmd The command to which the argument will be added.
 * @param arg_start A pointer to the beginning of the argument string.
 * @param len The length of the argument string.
 */
void addArgument(Command* cmd, const char* arg_start, int len) {
    if (cmd->argc + 1 >= cmd->capacity) {
        cmd->capacity *= 2;
        cmd->argv = realloc(cmd->argv, cmd->capacity * sizeof(char*));
    }
    cmd->argv[cmd->argc++] = strndup(arg_start, len);
    cmd->argv[cmd->argc] = NULL;
}

/**
 * @brief Frees all dynamically allocated memory within a Command struct.
 * @param cmd A pointer to the Command struct to be freed.
 */
void freeCommand(Command* cmd) {
    if (!cmd) return;
    for (int i = 0; i < cmd->argc; i++) {
        free(cmd->argv[i]);
    }
    free(cmd->argv);
    free(cmd->inputFile);
    free(cmd->outputFile);
    free(cmd->errorFile);
}

/**
 * @brief A robust, manual parser for a single command string.
 *
 * This function iterates character-by-character through the input string to
 * identify arguments and redirection operators. It correctly handles quoted
 * strings and operators that are not space-separated (e.g., `ls>out.txt`).
 * @param str The raw command string to be parsed.
 * @param cmd A pointer to the Command struct to populate with parsed data.
 */
void parseCommand(char* str, Command* cmd) {
    char* p = str;
    while (*p) {
        while (*p && isspace(*p)) p++;
        if (*p == '\0') break;

        char* start = p;
        if (strncmp(p, "2>>", 3) == 0) {
            p += 3; while (*p && isspace(*p)) p++; start = p;
            while (*p && !isspace(*p)) p++;
            cmd->errorFile = strndup(start, p - start); cmd->is_append = 1;
        } else if (strncmp(p, "2>", 2) == 0) {
            p += 2; while (*p && isspace(*p)) p++; start = p;
            while (*p && !isspace(*p)) p++;
            cmd->errorFile = strndup(start, p - start);
        } else if (strncmp(p, ">>", 2) == 0) {
            p += 2; while (*p && isspace(*p)) p++; start = p;
            while (*p && !isspace(*p)) p++;
            cmd->outputFile = strndup(start, p - start); cmd->is_append = 1;
        } else if (*p == '>') {
            p++; while (*p && isspace(*p)) p++; start = p;
            while (*p && !isspace(*p)) p++;
            cmd->outputFile = strndup(start, p - start);
        } else if (*p == '<') {
            p++; while (*p && isspace(*p)) p++; start = p;
            while (*p && !isspace(*p)) p++;
            cmd->inputFile = strndup(start, p - start);
        } else {
            char quote = 0;
            if (*p == '\'' || *p == '"') {
                quote = *p++;
                start = p;
                while (*p && *p != quote) p++;
                addArgument(cmd, start, p - start);
                if (*p) p++;
            } else {
                start = p;
                while (*p && !isspace(*p) && !strchr("|<>", *p)) p++;
                addArgument(cmd, start, p - start);
            }
        }
    }
}

/**
 * @brief Prints explanations for the command and its arguments.
 *
 * This function is called only in interactive mode. It iterates through the
 * parsed arguments and prints any matching explanations from the global
 * `descriptions` array.
 * @param cmd The parsed command containing the arguments to explain.
 */
void printExplanations(Command* cmd) {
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
 * @brief Sets up I/O redirections for a command within a child process.
 *
 * This function is called after forking. It checks the command's redirection
 * fields and uses `dup2` to replace the standard file descriptors.
 * @param cmd The command for which to set up redirection.
 * @return 0 on success, -1 on failure.
 */
int handleRedirection(Command* cmd) {
    int fd;
    if (cmd->inputFile) {
        fd = open(cmd->inputFile, O_RDONLY);
        if (fd < 0 || dup2(fd, STDIN_FILENO) < 0) {
            perror("tinyshell: input redirection");
            if (fd >= 0) close(fd);
            return -1;
        }
        close(fd);
    }
    if (cmd->outputFile) {
        int flags = O_WRONLY | O_CREAT | (cmd->is_append ? O_APPEND : O_TRUNC);
        fd = open(cmd->outputFile, flags, 0644);
        if (fd < 0 || dup2(fd, STDOUT_FILENO) < 0) {
            perror("tinyshell: output redirection");
            if (fd >= 0) close(fd);
            return -1;
        }
        close(fd);
    }
    if (cmd->errorFile) {
        int flags = O_WRONLY | O_CREAT | (cmd->is_append ? O_APPEND : O_TRUNC);
        fd = open(cmd->errorFile, flags, 0644);
        if (fd < 0 || dup2(fd, STDERR_FILENO) < 0) {
            perror("tinyshell: error redirection");
            if (fd >= 0) close(fd);
            return -1;
        }
        close(fd);
    }
    return 0;
}

/**
 * @brief Executes a pipeline of one or more commands.
 *
 * This function creates pipes, forks a child process for each command,
 * connects the pipes between them, and waits for all children to complete.
 * @param commands An array of Command structs representing the pipeline.
 * @param num_commands The number of commands in the pipeline.
 * @return Always returns 1 to continue the main shell loop.
 */
int executePipeline(Command commands[], int num_commands) {
    if (num_commands == 0) return 1;

    int num_pipes = num_commands - 1;
    int pipe_fds[2 * num_pipes];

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

        if (pid == 0) { // --- Child Process ---
            if (i > 0) dup2(pipe_fds[(i - 1) * 2], STDIN_FILENO);
            if (i < num_commands - 1) dup2(pipe_fds[i * 2 + 1], STDOUT_FILENO);
            
            for (int j = 0; j < 2 * num_pipes; j++) close(pipe_fds[j]);

            if (handleRedirection(&commands[i]) != 0) exit(EXIT_FAILURE);

            if (commands[i].argc == 0) {
                exit(EXIT_SUCCESS);
            }

            char* exec_path = findExecutable(commands[i].argv[0]);
            if (!exec_path) {
                fprintf(stderr, "tinyshell: %s: command not found\n", commands[i].argv[0]);
                exit(127);
            }
            execve(exec_path, commands[i].argv, environ);
            perror("tinyshell: execve");
            free(exec_path);
            exit(EXIT_FAILURE);
        }
    }

    for (int i = 0; i < 2 * num_pipes; i++) close(pipe_fds[i]);
    for (int i = 0; i < num_commands; i++) wait(NULL);

    return 1;
}

/**
 * @brief Searches the PATH environment variable for an executable command.
 * @param cmd The name of the command to find (e.g., "ls").
 * @return A dynamically allocated string with the full path, or NULL if not found.
 *         The caller is responsible for freeing the returned string.
 */
char* findExecutable(const char* cmd) {
    if (!cmd || cmd[0] == '\0') return NULL;
    if (strchr(cmd, '/')) {
        return access(cmd, X_OK) == 0 ? strdup(cmd) : NULL;
    }
    char* path_env = getenv("PATH");
    if (!path_env) return NULL;
    char* path_copy = strdup(path_env);
    if (!path_copy) return NULL;

    char* saveptr;
    char* dir = strtok_r(path_copy, ":", &saveptr);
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
