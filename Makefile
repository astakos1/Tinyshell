## @file Makefile
#  @brief A Makefile for building the tinyshell project.
#
#  This Makefile compiles the tinyshell executable from its source files
#  and provides a 'clean' target to remove build artifacts.

# --- Variables ---

## @var CC
#  @brief The C compiler to use.
CC = gcc

## @var CFLAGS
#  @brief Compiler flags for warnings, debugging, and extensions.
#  - -Wall -Wextra: Enable a comprehensive set of warnings.
#  - -g: Include debugging information.
#  - -D_GNU_SOURCE: Enable GNU extensions like strndup.
CFLAGS = -Wall -Wextra -g -D_GNU_SOURCE

## @var SRCS
#  @brief A list of all C source files to be compiled.
SRCS = tinyshell.c explanations.c

## @var TARGET
#  @brief The name of the final executable file.
TARGET = tinyshell


# --- Rules ---

## @brief The default target. Builds the entire project.
#  @details This is the rule that is executed when you run `make` with no arguments.
#           It depends on the final executable, so 'make' will try to build it.
all: $(TARGET)

## @brief The rule to link the final executable.
#  @details This rule takes all the source files, compiles them, and links them
#           together to create the final program specified by $(TARGET).
$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRCS)

## @brief The rule to clean up build artifacts.
#  @details This rule removes the final executable file, allowing for a fresh build.
#           It is executed by running `make clean`.
clean:
	rm -f $(TARGET)

## @brief Declares targets that are not actual files.
#  @details This tells 'make' that 'all' and 'clean' are names of commands to be
#           executed, not files to be built.
.PHONY: all clean
