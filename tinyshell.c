#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/types.h> // Required for pid_t
#include <errno.h>     // For error handling

#include "explanations.h"

extern char **environ;


#define MAX_LINE_LEN 1024   // Maximum length for the input line
#define MAX_ARGS 64         // Maximum number of arguments
#define CMD_NOT_FOUND 127   // Exit code for command not found (as per guide)

/**
 * @brief Searches the PATH environment variable to find the absolute path of an executable command.
 * @param cmd The command name (e.g., "ls").
 * @param fullpath A buffer to store the resulting full path.
 * @param path_max The size of the fullpath buffer.
 * @return 1 on success (fullpath contains the path), 0 on failure.
 */
int findExecutablePath(const char* cmd, char* fullpath, size_t path_max) {
    // Check if the command is already an absolute or relative path
    if (strchr(cmd, '/') != NULL) {
        if (access(cmd, X_OK) == 0) {
            strncpy(fullpath, cmd, path_max);
            fullpath[path_max - 1] = '\0';
            return 1;
        }
        return 0; // Not found or not executable
    }

    // Search through PATH directories
    char* path_env = getenv("PATH");
    if (path_env == NULL) {
        return 0; // PATH environment variable not set
    }

    // Duplicate PATH string because strtok modifies its input
    char* path_copy = strdup(path_env);
    if (path_copy == NULL) {
        perror("tinyshell_c: strdup");
        return 0;
    }

    char* dir = strtok(path_copy, ":");

    while (dir != NULL) {
        // Construct the full path: dir/cmd
        if (snprintf(fullpath, path_max, "%s/%s", dir, cmd) < path_max) {
            // Check if the file exists and is executable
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
 * @brief Breaks the line into arguments.
 * @param line Raw input from user.
 * @param args Array (NULL-terminated) to store the arguments.
 */
void parseLine(char* line, char** args) {
    int i = 0;
    // Tokenize input with space/tab/newline/carriage return delimiters
    char* token = strtok(line, " \t\n\r");

    while (token != NULL && i < MAX_ARGS - 1) {
        args[i] = token;
        i++;
        token = strtok(NULL, " \t\n\r");
    }
    // execve requires a NULL-terminated array
    args[i] = NULL;
}

/**
 * @brief Prints the explanation for the command and flags.
 * @param args Array with the arguments.
 */
void printExplanation(char** args) {
    printf("--- Command/Flag Explanation ---\n");
    int i = 0;
    int overall_found = 0;

    while (args[i] != NULL) {
        for (int j = 0; j < num_descriptions; j++) {
            if (strcmp(args[i], descriptions[j].key) == 0) {
                printf("  %s\n", descriptions[j].value);
                overall_found = 1;
                break;
            }
        }
        i++;
    }

    if (!overall_found && args[0] != NULL) {
        printf("  (No available eplanation for '%s')\n", args[0]);
    }
    printf("----------------------------------------------\n");
}

/**
 * @brief Executes the command, either built-in (exit, cd) or external.
 * @param args The NULL-terminated array with the commands and arguments.
 * @return 0 to signal exit, 1 to signal continue.
 */
int executeCommand(char** args) {

    if (args[0] == NULL) {
        return 1; // Empty command, continue
    }

    // --- Built-in: exit ---
    if (strcmp(args[0], "exit") == 0) {
        printf("Exiting tinyshell (C version).\n");
        return 0;
    }

    // --- Built-in: cd ---
    if (strcmp(args[0], "cd") == 0) {
        const char* target_dir = args[1];

        // Handle `cd`, `cd ~`, and `cd ..`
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

    // --- External Command Execution (fork/execve) ---

    pid_t pid = fork();

    if (pid < 0) {
        // fork() failure
        perror("tinyshell_c: fork");
        return 1;
    }

    if (pid == 0) {
        // --- Child Process ---
        char fullpath[MAX_LINE_LEN];

        // 1. Locate the executable path using manual PATH search
        if (findExecutablePath(args[0], fullpath, sizeof(fullpath))) {
            // 2. Execute the command using execve
            // We pass the current environment to the new process
            if (execve(fullpath, args, environ) == -1) {
                // This block executes ONLY if execve fails
                perror("tinyshell_c: execve");
                exit(CMD_NOT_FOUND);
            }
        } else {
            // Command not found in PATH or not executable
            fprintf(stderr, "tinyshell_c: %s: command not found\n", args[0]);
            exit(CMD_NOT_FOUND); // Exit with 127 as required by the guide
        }

    } else {
        // --- Parent Process ---
        int status;

        // Wait for child to finish
        if (waitpid(pid, &status, 0) == -1) {
            perror("tinyshell_c: waitpid");
        }

        // Report exit code of externally executed command (as required)
        if (WIFEXITED(status)) {
            if (WEXITSTATUS(status) != 0) {
                 fprintf(stderr, "-> Process exited with error code: %d\n", WEXITSTATUS(status));
            }
        } else if (WIFSIGNALED(status)) {
            fprintf(stderr, "-> Process terminated by signal: %d\n", WTERMSIG(status));
        }
    }

    return 1;
}

/**
 * @brief Main function: runs the shell loop.
 */
int main(int argc, char *argv[]) {
    // Mark unused parameters to avoid compiler warnings
    (void)argc;
    (void)argv;

    char line[MAX_LINE_LEN]; // Buffer for user input
    char* args[MAX_ARGS];    // Array for arguments (NULL-terminated)
    char cwd[MAX_LINE_LEN];  // Buffer for the current working directory
    int should_run = 1;

    while (should_run) {
        // Get and print the current working directory in the prompt
        if (getcwd(cwd, sizeof(cwd)) != NULL) {
            printf("tinyshell_c '%s'> ", cwd);
        } else {
            // If getcwd fails, print a default prompt and an error
            perror("tinyshell_c: getcwd");
            printf("tinyshell_c> ");
        }
        fflush(stdout); // Ensures prompt is printed immediately

        // Read input (check for EOF)
        if (fgets(line, MAX_LINE_LEN, stdin) == NULL) {
            // EOF (End-of-File, Ctrl+D) termination
            printf("\n[EOF received, exiting...]\n");
            break;
        }

        // If "enter" or only whitespace, continue
        if (strlen(line) <= 1) {
            continue;
        }

        // Parsing line
        parseLine(line, args);

        // Printing explanation (using the provided descriptions)
        printExplanation(args);

        // Executing command
        should_run = executeCommand(args);
    }

    return EXIT_SUCCESS;
}