/**
 * @file explanations.c
 * @brief Command and flag explanation database for TinyShell.
 * @version 3.0
 * @date 2025-12-17
 * @author Papaprokopiou Panagiotis
 * @author Aristotle University of Thessaloniki
 * @author Department of Electrical and Computer Engineering
 *
 * This file contains a comprehensive database of UNIX/Linux command
 * explanations that TinyShell displays to users in interactive mode. When a
 * user enters a command, the shell looks up each token (command name and flags)
 * in this database and prints helpful descriptions.
 *
 * @section usage Usage
 * The shell's `printExplanations()` function iterates through the
 * `descriptions` array and matches each command/flag against the user's input.
 * Matches are displayed before command execution.
 *
 * @section adding Adding New Explanations
 * To add a new command or flag explanation:
 * 1. Add a new `{key, value}` pair to the `descriptions` array below.
 * 2. The `num_descriptions` variable is automatically updated at compile time.
 *
 * @section categories Categories
 * The explanations are organized into the following categories:
 * - **File/Directory**: ls, cd, mkdir, rm, cp, mv, touch
 * - **Text Viewing**: cat, less, more, head, tail, echo
 * - **Text Processing**: grep, wc, sort, uniq, cut, sed, awk, tr
 * - **File Information**: file, stat, du, df
 * - **Permissions**: chmod, chown
 * - **Process Management**: ps, top, kill, bg, fg, jobs
 * - **Networking**: ping, curl, wget, ssh, scp
 * - **Compression**: tar, gzip, zip, unzip
 * - **Search/Find**: find, locate, which, whereis
 * - **System Info**: uname, hostname, whoami, uptime, date
 * - **Shell Builtins**: exit, history, alias, export, source
 * - **Development**: make, gcc, git, diff
 * - **Miscellaneous**: man, xargs, tee, sleep, watch
 *
 * @note Some flags like `-a`, `-v`, `-n` appear multiple times with different
 *       meanings depending on context. The shell displays the first match
 * found.
 *
 * @see explanations.h for the Explanation struct definition.
 * @see tinyshell.c::printExplanations() for the display logic.
 */

#include "explanations.h"
#include <stddef.h>

/**
 * @var descriptions
 * @brief Master array of command/flag explanations.
 *
 * Each entry is an Explanation struct containing:
 * - `key`: The command name or flag (e.g., "ls", "-a", "grep")
 * - `value`: A human-readable description of what it does
 *
 * The array is organized by category for maintainability. New entries
 * should be added to the appropriate section.
 *
 * @warning Do not remove the trailing comma from the last entry if adding
 *          new entries, as this can cause compilation errors.
 */
Explanation descriptions[] = {

    /* Basic file/directory commands */
    {"ls", "Lists directory contents."},
    {"-l", "Long format: shows permissions, owner, size, date."},
    {"-a", "All: includes hidden files (starting with '.')."},
    {"-h", "Human-readable: shows sizes in KB, MB, GB."},
    {"-R", "Recursive: lists subdirectories recursively."},
    {"-t", "Sort by modification time, newest first."},
    {"-r", "Reverse order while sorting."},
    {"cd", "Changes the current directory (Change Directory)."},
    {"pwd", "Prints the current working directory (Print Working Directory)."},
    {"mkdir", "Creates a new directory (Make Directory)."},
    {"-p", "Parents: creates parent directories as needed."},
    {"rmdir", "Removes an empty directory (Remove Directory)."},
    {"rm", "Removes files or directories (Remove)."},
    {"-f", "Force: ignores nonexistent files, never prompts."},
    {"-i", "Interactive: prompts before every removal."},
    {"cp", "Copies files or directories (Copy)."},
    {"mv", "Moves or renames files or directories (Move)."},
    {"touch", "Creates an empty file or updates timestamps."},

    /* Text viewing/manipulation */
    {"cat", "Concatenates files and prints to stdout (conCATenate)."},
    {"-n", "Number: shows line numbers."},
    {"less", "Views file contents one page at a time."},
    {"more", "Views file contents (older pager, less features)."},
    {"head", "Outputs the first 10 lines of a file."},
    {"tail", "Outputs the last 10 lines of a file."},
    {"echo", "Displays a line of text."},
    {"-e", "Enable interpretation of backslash escapes."},
    {"printf", "Formats and prints data."},

    /* Text processing */
    {"grep", "Searches for text/patterns within files."},
    {"-i", "Case-insensitive search."},
    {"-v", "Inverts match: shows lines that do NOT match."},
    {"-c", "Count: prints count of matching lines."},
    {"-n", "Shows line numbers with matches."},
    {"wc", "Word, line, character, and byte count (Word Count)."},
    {"-l", "Lines: counts only lines."},
    {"-w", "Words: counts only words."},
    {"sort", "Sorts lines of text files."},
    {"-n", "Numeric sort."},
    {"-r", "Reverse sort order."},
    {"uniq", "Reports or omits repeated lines."},
    {"-c", "Prefixes lines by the number of occurrences."},
    {"cut", "Removes sections from lines of files."},
    {"-d", "Delimiter: specifies field delimiter."},
    {"-f", "Field: selects specific fields."},
    {"sed", "Stream editor for filtering and transforming text."},
    {"awk", "Pattern scanning and text processing language."},
    {"tr", "Translates or deletes characters."},

    /* File information */
    {"file", "Determines file type."},
    {"stat", "Displays file or filesystem status."},
    {"du", "Estimates file/directory space usage (Disk Usage)."},
    {"df", "Reports filesystem disk space usage (Disk Free)."},

    /* Permissions */
    {"chmod", "Changes file permissions (Change Mode)."},
    {"chown", "Changes file owner and group (Change Owner)."},

    /* Process management */
    {"ps", "Reports process status (Process Status)."},
    {"-aux", "Shows all processes with detailed info."},
    {"top", "Displays real-time process information."},
    {"kill", "Sends a signal to a process."},
    {"-9", "SIGKILL: forcefully terminates a process."},
    {"killall", "Kills processes by name."},
    {"bg", "Resumes a suspended job in the background."},
    {"fg", "Brings a job to the foreground."},
    {"jobs", "Lists active jobs."},

    /* Networking */
    {"ping", "Sends ICMP echo requests to network hosts."},
    {"curl", "Transfers data from or to a server."},
    {"wget", "Non-interactive network downloader."},
    {"ssh", "Secure Shell: remote login program."},
    {"scp", "Secure copy over SSH."},

    /* Compression */
    {"tar", "Archives files (Tape Archive)."},
    {"-c", "Create a new archive."},
    {"-x", "Extract from archive."},
    {"-z", "Compress with gzip."},
    {"-v", "Verbose: shows progress."},
    {"gzip", "Compresses files using Lempel-Ziv coding."},
    {"gunzip", "Decompresses gzip files."},
    {"zip", "Packages and compresses files."},
    {"unzip", "Extracts files from ZIP archives."},

    /* Search/Find */
    {"find", "Searches for files in a directory hierarchy."},
    {"-name", "Matches files by name pattern."},
    {"-type", "Matches by type (f=file, d=directory)."},
    {"locate", "Finds files by name using a database."},
    {"which", "Shows the full path of commands."},
    {"whereis", "Locates binary, source, and manual pages."},

    /* System info */
    {"uname", "Prints system information."},
    {"-a", "All: prints all system information."},
    {"hostname", "Shows or sets the system hostname."},
    {"whoami", "Prints the current username."},
    {"id", "Prints user and group IDs."},
    {"uptime", "Shows how long the system has been running."},
    {"date", "Displays or sets the system date and time."},
    {"cal", "Displays a calendar."},

    /* Shell builtins */
    {"exit", "Exits the shell."},
    {"history", "Shows command history."},
    {"alias", "Creates command shortcuts."},
    {"export", "Sets environment variables."},
    {"source", "Executes commands from a file in current shell."},
    {"clear", "Clears the terminal screen."},

    /* Development */
    {"make", "Utility for building and maintaining programs."},
    {"gcc", "GNU C Compiler."},
    {"g++", "GNU C++ Compiler."},
    {"git", "Distributed version control system."},
    {"diff", "Compares files line by line."},
    {"patch", "Applies a diff file to an original."},

    /* Miscellaneous */
    {"man", "Displays manual pages for commands."},
    {"info", "Reads documentation in Info format."},
    {"xargs", "Builds and executes commands from stdin."},
    {"tee", "Reads stdin and writes to stdout and files."},
    {"yes", "Outputs a string repeatedly."},
    {"sleep", "Delays for a specified amount of time."},
    {"watch", "Executes a program periodically."},
    {"env", "Displays or sets environment variables."}};

/**
 * @var num_descriptions
 * @brief The total number of entries in the descriptions array.
 *
 * This value is computed automatically at compile time using the sizeof
 * operator. It allows iteration through all descriptions without hardcoding
 * the array size.
 *
 * @par Example Usage:
 * @code
 * for (int i = 0; i < num_descriptions; i++) {
 *     printf("%s: %s\n", descriptions[i].key, descriptions[i].value);
 * }
 * @endcode
 */
int num_descriptions = sizeof(descriptions) / sizeof(descriptions[0]);
