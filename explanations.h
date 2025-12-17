/**
 * @file explanations.h
 * @brief Header file for command and flag explanation definitions.
 * @version 3.0
 * @date 2025-12-17
 * @author Papaprokopiou Panagiotis
 * @author Aristotle University of Thessaloniki
 * @author Department of Electrical and Computer Engineering
 */

#ifndef EXPLANATIONS_H
#define EXPLANATIONS_H

/**
 * @struct Explanation
 * @brief A simple key-value pair for command/flag explanations.
 */
typedef struct {
  const char *key;   // The command or flag (e.g., "ls", "-l").
  const char *value; // The explanation text.
} Explanation;

// Declaration of the array of explanations. The actual data is in
// explanations.c.
extern Explanation descriptions[];
// Declaration of the variable holding the size of the array.
extern int num_descriptions;

#endif // EXPLANATIONS_H
