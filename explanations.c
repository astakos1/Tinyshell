#include "explanations.h"
#include <stddef.h> // For size_t usage with sizeof

// List with available arguments and their descriptions
Description descriptions[] = {
    // Commands
    {"ls", "ls: Lists directory contents."},
    {"cd", "cd: Changes the current directory (Change Directory)."},
    {"echo", "echo: Displays the text that follows."},
    {"exit", "exit: Terminates the shell."},
    {"pwd", "pwd: Displays the current directory (Print Working Directory)."},
    {"cat", "cat: Concatenates files and prints them to the screen (conCATenate)."},
    {"mkdir", "mkdir: Creates a new directory (MaKe DIRectory)."},
    {"rm", "rm: Deletes files (ReMove)."},
    {"mv", "mv: Moves or renames files (MoVe)."},
    {"cp", "cp: Copies files (CoPy)."},
    {"grep", "grep: Searches for text/patterns within files."},
    {"man", "man: Displays the manual for a command."},
    
    // Shell Operators
    {"|", "| (pipe): Redirects the output of one command to the input of another."},
    {"<", "< (input redirection): Reads input for a command from a file."},
    {">", "> (output redirection): Writes the output of a command to a file, overwriting it."},
    {">>", ">> (append redirection): Appends the output of a command to a file."},
    {"2>", "2> (error redirection): Redirects the standard error of a command to a file."},

    // Flags
    {"-a", "-a (flag): 'All', e.g., ls -a (shows hidden files)."},
    {"-l", "-l (flag): 'Long format', e.g., ls -l."},
    {"-r", "-r (flag): 'Recursive', e.g., rm -r."},
    {"-f", "-f (flag): 'Force', e.g., rm -f (deletes without asking)."},
    {"-c", "-c (flag): Depends on the command. E.g., 'count', 'command', 'comment', 'copy'."},
    {"-i", "-i (flag): 'Interactive', e.g., rm -i (asks before deleting)."},
    {"-v", "-v (flag): 'Verbose' (detailed output) or 'version'."},
    {"-h", "-h (flag): 'Human-readable' (e.g., ls -h) or 'help'."},
    {"--help", "--help (flag): Displays a help message for the command."},
    {"..", "..: Takes the user back one directory."},
    {".", ".: Refers to the current directory."},
    {"~", "~: Takes the user back to the Home directory"}
};

// calculating size of the array
int num_descriptions = sizeof(descriptions) / sizeof(Description);