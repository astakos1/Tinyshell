#ifndef EXPLANATIONS_H
#define EXPLANATIONS_H

/**
 * @brief Structure to hold a command key and its description (value).
 */
typedef struct {
    const char* key;
    const char* value;
} Description;

// Declaration of the array containing all descriptions
extern Description descriptions[];
// Declaration of the size of the array
extern int num_descriptions;

#endif // EXPLANATIONS_H