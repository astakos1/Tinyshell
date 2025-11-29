#include "explanations.h"
#include <stddef.h> // For NULL

/**
 * @var descriptions
 * @brief An array of Explanation structs containing command/flag info.
 *
 * This array holds the data for the explanations that the shell can print.
 * To add a new explanation, simply add a new entry to this array.
 */
Explanation descriptions[] = {
    {"ls", "Lists directory contents."},
    {"-l", "'Long format', e.g., ls -l."},
    {"cat", "Concatenates files and prints them to the screen (conCATenate)."},
    {"grep", "Searches for text/patterns within files."},
    {"wc", "Word, line, character, and byte count (Word Count)."},
    {"sort", "Sorts lines of text files."},
    {"uniq", "Reports or omits repeated lines."},
    {"echo", "Displays a line of text."},
    {"printf", "Formats and prints data."},
    {"cd", "Changes the current directory (Change Directory)."},
    {"exit", "Exits the shell."},
    {"make", "Utility for building and maintaining groups of programs."}
};

/**
 * @var num_descriptions
 * @brief The total number of available descriptions.
 *
 * This is calculated at compile time based on the size of the descriptions array.
 */
int num_descriptions = sizeof(descriptions) / sizeof(descriptions[0]);
