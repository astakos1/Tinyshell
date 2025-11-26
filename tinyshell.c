/**
 * @file tinyshell.c
 * @brief A simple Unix shell implementation in C with support for pipes and I/O redirection.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>

#include "explanations.h"

extern char **environ;

/** @def MAX_LINE_LEN
 * @brief Maximum length for the input line. */
#define MAX_LINE_LEN 1024
/** @def MAX_ARGS
 * @brief Maximum number of arguments for a single command. */
#define MAX_ARGS 64
/** @def MAX_COMMANDS
 * @brief Maximum number of commands in a pipeline. */
#define MAX_COMMANDS 16
/** @def CMD_NOT_FOUND
 * @brief Exit code for a command that is not found. */
#define CMD_NOT_FOUND 127
/** @def PIPE_READ
 * @brief Index for the read end of a pipe. */
#define PIPE_READ 0
/** @def PIPE_WRITE
 * @brief Index for the write end of a pipe. */
#define PIPE_WRITE 1

/**
 * @brief Structure to hold a single command with its arguments and redirections.
 */
typedef struct {
    char* args[MAX_ARGS];   /**< Array of arguments for the command. */
    char* input_file;       /**< Filename for input redirection (<). */
    char* output_file;      /**< Filename for output redirection (> or >>). */
    char* error_file;       /**< Filename for error redirection (2>). */
    int append_mode;        /**< Flag to indicate if output should be appended (1 for >>, 0 for >). */
} Command;

/**
 * @brief Structure to hold an entire pipeline, which is an array of commands.
 */
typedef struct {
    Command commands[MAX_COMMANDS]; /**< Array of commands in the pipeline. */
    int num_commands;               /**< The number of commands in the pipeline. */
} Pipeline;

/**
 * @brief Searches the PATH environment variable to find the absolute path of an executable command.
 * @param cmd The command name to search for.
 * @param fullpath A buffer to store the resulting full path of the executable.
 * @param path_max The maximum size of the fullpath buffer.
 * @return 1 if the executable is found and is executable, 0 otherwise.
 */
int findExecutablePath(const char* cmd, char* fullpath, size_t path_max) {
    if (strchr(cmd, '/') != NULL) {
        if (access(cmd, X_OK) == 0) {
            strncpy(fullpath, cmd, path_max);
            fullpath[path_max - 1] = '\0';
            return 1;
        }
        return 0;
    }

    char* path_env = getenv("PATH");
    if (path_env == NULL) {
        return 0;
    }

    char* path_copy = strdup(path_env);
    if (path_copy == NULL) {
        perror("tinyshell_c: strdup");
        return 0;
    }

    char* dir = strtok(path_copy, ":");
    while (dir != NULL) {
        if (snprintf(fullpath, path_max, "%s/%s", dir, cmd) < path_max) {
            if (access(fullpath, X_OK) == 0) {
                free(path_copy);
                return 1;
            }
        }
        dir = strtok(NULL, ":");
    }

    free(path_copy);
    return 0;
}

/**
 * @brief Initializes a Command structure by setting all its pointers to NULL and flags to 0.
 * @param cmd A pointer to the Command structure to initialize.
 * @return Void.
 */
void initCommand(Command* cmd) {
    for (int i = 0; i < MAX_ARGS; i++) {
        cmd->args[i] = NULL;
    }
    cmd->input_file = NULL;
    cmd->output_file = NULL;
    cmd->error_file = NULL;
    cmd->append_mode = 0;
}

/**
 * @brief Parses a segment of tokens to populate a single Command structure.
 * It identifies arguments and redirection operators (<, >, >>, 2>).
 * @param tokens An array of string tokens representing the full command line.
 * @param start The starting index in the tokens array for this command.
 * @param end The ending index (exclusive) in the tokens array for this command.
 * @param cmd A pointer to the Command structure to populate.
 */
void parseCommand(char** tokens, int start, int end, Command* cmd) {
    initCommand(cmd);
    int arg_idx = 0;

    for (int i = start; i < end; i++) {
        if (tokens[i] == NULL) break;

        if (strcmp(tokens[i], "<") == 0) {
            // Input redirection
            if (i + 1 < end && tokens[i + 1] != NULL) {
                cmd->input_file = tokens[i + 1];
                i++; // Skip filename
            }
        } else if (strcmp(tokens[i], ">") == 0) {
            // Output redirection
            if (i + 1 < end && tokens[i + 1] != NULL) {
                cmd->output_file = tokens[i + 1];
                cmd->append_mode = 0;
                i++; // Skip filename
            }
        } else if (strcmp(tokens[i], ">>") == 0) {
            // Append redirection
            if (i + 1 < end && tokens[i + 1] != NULL) {
                cmd->output_file = tokens[i + 1];
                cmd->append_mode = 1;
                i++; // Skip filename
            }
        } else if (strcmp(tokens[i], "2>") == 0) {
            // Error redirection
            if (i + 1 < end && tokens[i + 1] != NULL) {
                cmd->error_file = tokens[i + 1];
                i++; // Skip filename
            }
        } else {
            // Regular argument
            if (arg_idx < MAX_ARGS - 1) {
                cmd->args[arg_idx++] = tokens[i];
            }
        }
    }
    cmd->args[arg_idx] = NULL;
}

/**
 * @brief Parses an entire input line into a Pipeline structure.
 * It first tokenizes the line by spaces, then splits the tokens into individual commands based on the pipe '|' character.
 * @param line The raw input line from the user.
 * @param pipeline A pointer to the Pipeline structure to be filled.
 */
void parsePipeline(char* line, Pipeline* pipeline) {
    pipeline->num_commands = 0;

    // Tokenize the entire line
    char* tokens[MAX_ARGS];
    int token_count = 0;
    char* token = strtok(line, " \t\n\r");

    while (token != NULL && token_count < MAX_ARGS - 1) {
        tokens[token_count++] = token;
        token = strtok(NULL, " \t\n\r");
    }
    tokens[token_count] = NULL;

    // Find pipe positions and split into commands
    int cmd_start = 0;
    for (int i = 0; i <= token_count; i++) {
        if (i == token_count || (tokens[i] != NULL && strcmp(tokens[i], "|") == 0)) {
            if (i > cmd_start && pipeline->num_commands < MAX_COMMANDS) {
                parseCommand(tokens, cmd_start, i, &pipeline->commands[pipeline->num_commands]);
                pipeline->num_commands++;
            }
            cmd_start = i + 1;
        }
    }
}

/**
 * @brief Sets up file descriptor redirections (input, output, error) for a given command.
 * This function is called from within a child process before execve.
 * @param cmd A pointer to the Command whose redirections need to be set up.
 */
void setupRedirections(Command* cmd) {
    if (cmd->input_file != NULL) {
        int fd = open(cmd->input_file, O_RDONLY);
        if (fd < 0) {
            perror("tinyshell_c: open input");
            exit(1);
        }
        dup2(fd, STDIN_FILENO);
        close(fd);
    }

    if (cmd->output_file != NULL) {
        int flags = O_WRONLY | O_CREAT | (cmd->append_mode ? O_APPEND : O_TRUNC);
        int fd = open(cmd->output_file, flags, 0644);
        if (fd < 0) {
            perror("tinyshell_c: open output");
            exit(1);
        }
        dup2(fd, STDOUT_FILENO);
        close(fd);
    }

    if (cmd->error_file != NULL) {
        int fd = open(cmd->error_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) {
            perror("tinyshell_c: open error");
            exit(1);
        }
        dup2(fd, STDERR_FILENO);
        close(fd);
    }
}



/**
 * @brief Manages the execution of a complete pipeline.
 * It handles built-in commands, creates pipes, forks child processes, and waits for them to complete.
 * @param pipeline A pointer to the Pipeline structure to be executed.
 * @return 0 to signal the shell to exit, 1 to continue.
 */
int executePipeline(Pipeline* pipeline) {
    if (pipeline->num_commands == 0) {
        return 1;
    }

    // Handle built-in commands (only if single command, no pipes)
    if (pipeline->num_commands == 1) {
        Command* cmd = &pipeline->commands[0];

        if (cmd->args[0] == NULL) {
            // Check if there are any redirections with no command
            // This handles cases like "> output.txt" or "< input.txt"
            if (cmd->input_file != NULL || cmd->output_file != NULL || cmd->error_file != NULL) {
                // Create/truncate the output file if specified
                if (cmd->output_file != NULL) {
                    int flags = O_WRONLY | O_CREAT | (cmd->append_mode ? O_APPEND : O_TRUNC);
                    int fd = open(cmd->output_file, flags, 0644);
                    if (fd < 0) {
                        perror("tinyshell_c: open");
                    } else {
                        close(fd);
                    }
                }
            }
            return 1;
        }

        if (strcmp(cmd->args[0], "exit") == 0) {
            printf("Exiting tinyshell (C version).\n");
            return 0;
        }

        if (strcmp(cmd->args[0], "cd") == 0) {
            const char* target_dir = cmd->args[1];
            if (target_dir == NULL || strcmp(target_dir, "~") == 0) {
                target_dir = getenv("HOME");
                if (target_dir == NULL) {
                    fprintf(stderr, "tinyshell_c: cd: HOME not set\n");
                    return 1;
                }
            }
            if (chdir(target_dir) != 0) {
                perror("tinyshell_c: cd");
            }
            return 1;
        }
    }

    // Create pipes for pipeline (n-1 pipes for n commands)
    int pipes[MAX_COMMANDS - 1][2];
    for (int i = 0; i < pipeline->num_commands - 1; i++) {
        if (pipe(pipes[i]) < 0) {
            perror("tinyshell_c: pipe");
            return 1;
        }
    }

    // Fork and execute each command
    pid_t pids[MAX_COMMANDS];
    for (int i = 0; i < pipeline->num_commands; i++) {
        pids[i] = fork();

        if (pids[i] < 0) {
            perror("tinyshell_c: fork");
            return 1;
        }

        if (pids[i] == 0) {
            // Child process
            
            // Setup input from previous pipe (if not first command)
            if (i > 0) {
                dup2(pipes[i - 1][PIPE_READ], STDIN_FILENO);
            }

            // Setup output to next pipe (if not last command)
            if (i < pipeline->num_commands - 1) {
                dup2(pipes[i][PIPE_WRITE], STDOUT_FILENO);
            }

            // Close all pipe file descriptors in child
            for (int j = 0; j < pipeline->num_commands - 1; j++) {
                close(pipes[j][PIPE_READ]);
                close(pipes[j][PIPE_WRITE]);
            }

            // Now apply file redirections (these override pipe redirections)
            setupRedirections(&pipeline->commands[i]);

            // Execute the command
            char fullpath[MAX_LINE_LEN];
            if (findExecutablePath(pipeline->commands[i].args[0], fullpath, sizeof(fullpath))) {
                execve(fullpath, pipeline->commands[i].args, environ);
                perror("tinyshell_c: execve");
                exit(CMD_NOT_FOUND);
            } else {
                fprintf(stderr, "tinyshell_c: %s: command not found\n", pipeline->commands[i].args[0]);
                exit(CMD_NOT_FOUND);
            }
        }
    }

    // Parent: close all pipe file descriptors
    for (int i = 0; i < pipeline->num_commands - 1; i++) {
        close(pipes[i][PIPE_READ]);
        close(pipes[i][PIPE_WRITE]);
    }

    // Wait for all children
    for (int i = 0; i < pipeline->num_commands; i++) {
        int status;
        if (waitpid(pids[i], &status, 0) == -1) {
            perror("tinyshell_c: waitpid");
        } else {
            // Only report errors for the last command in pipeline
            if (i == pipeline->num_commands - 1) {
                if (WIFEXITED(status)) {
                    if (WEXITSTATUS(status) != 0) {
                        fprintf(stderr, "-> Process exited with error code: %d\n", WEXITSTATUS(status));
                    }
                } else if (WIFSIGNALED(status)) {
                    fprintf(stderr, "-> Process terminated by signal: %d\n", WTERMSIG(status));
                }
            }
        }
    }

    return 1;
}

/**
 * @brief Prints explanations for all commands and their arguments in a pipeline.
 * It iterates through all commands in the pipeline and looks up each argument in the descriptions array.
 * @param pipeline A pointer to the pipeline containing the commands to be explained.
 */
void printExplanation(Pipeline* pipeline) {
    printf("--- Command/Flag Explanation ---\n");
    int overall_found = 0;

    for (int cmd_idx = 0; cmd_idx < pipeline->num_commands; cmd_idx++) {
        Command* cmd = &pipeline->commands[cmd_idx];
        int i = 0;

        while (cmd->args[i] != NULL) {
            for (int j = 0; j < num_descriptions; j++) {
                if (strcmp(cmd->args[i], descriptions[j].key) == 0) {
                    printf("  %s\n", descriptions[j].value);
                    overall_found = 1;
                    break;
                }
            }
            i++;
        }
    }

    if (!overall_found && pipeline->num_commands > 0 && pipeline->commands[0].args[0] != NULL) {
        printf("  (No available eplanation for '%s')\n", pipeline->commands[0].args[0]);
    }
    printf("----------------------------------------------\n");
}

/**
 * @brief The main function and entry point for the shell.
 * It runs a loop that reads user input, parses it, prints explanations, and executes the commands.
 * @param argc The number of command-line arguments.
 * @param argv The array of command-line arguments.
 * @return EXIT_SUCCESS upon successful termination.
 */
int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    char line[MAX_LINE_LEN];
    char cwd[MAX_LINE_LEN];
    int should_run = 1;

    while (should_run) {
        if (getcwd(cwd, sizeof(cwd)) != NULL) {
            printf("tinyshell_c '%s'> ", cwd);
        } else {
            perror("tinyshell_c: getcwd");
            printf("tinyshell_c> ");
        }
        fflush(stdout);

        if (fgets(line, MAX_LINE_LEN, stdin) == NULL) {
            printf("\n[EOF received, exiting...]\n");
            break;
        }

        if (strlen(line) <= 1) {
            continue;
        }

        // Parse the pipeline
        Pipeline pipeline;
        parsePipeline(line, &pipeline);

        if (pipeline.num_commands > 0) {
            // Print explanation
            printExplanation(&pipeline);

            // Execute pipeline
            should_run = executePipeline(&pipeline);
        }
    }

    return EXIT_SUCCESS;
}