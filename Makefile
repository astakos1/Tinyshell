# Compiler and flags
CC = gcc
CFLAGS = -Wall -Wextra -g

# Executable name
TARGET = tinyshell

# Source files and object files
SRCS = tinyshell.c explanations.c
OBJS = $(SRCS:.c=.o)

# Default target: build the executable
all: $(TARGET)

# Rule to link the object files into the final executable
$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS)
	@echo "Linking complete. Created executable: $(TARGET)"

# Pattern rule to compile .c files into .o files
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@
	@echo "Compiled $< into $@"

# Rule to clean up the project directory
clean:
	@echo "Cleaning up project files..."
	rm -f $(TARGET) $(OBJS)

# Phony targets are not files
.PHONY: all clean
