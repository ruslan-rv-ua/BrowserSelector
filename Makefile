# Compiler settings
CC = gcc
WINDRES = windres
CFLAGS = -std=c11 -Wall -Wextra -O2 -Iinclude -DUNICODE -D_UNICODE
LDFLAGS = -mwindows -static-libgcc -static
LIBS = -lcomctl32 -ladvapi32 -lshell32 -luser32 -lgdi32 -lkernel32 -lcomdlg32 -lole32

# Directories
SRC_DIR = src
OBJ_DIR = obj
BIN_DIR = bin

# Source files (compiled into a flat obj/ directory; vpath resolves the dirs)
vpath %.c $(SRC_DIR) $(SRC_DIR)/config $(SRC_DIR)/ui $(SRC_DIR)/executor \
          $(SRC_DIR)/registry $(SRC_DIR)/i18n include

OBJECTS = $(OBJ_DIR)/main.o \
          $(OBJ_DIR)/config.o \
          $(OBJ_DIR)/mainwindow.o \
          $(OBJ_DIR)/settings.o \
          $(OBJ_DIR)/commandeditor.o \
          $(OBJ_DIR)/executor.o \
          $(OBJ_DIR)/registry.o \
          $(OBJ_DIR)/i18n.o \
          $(OBJ_DIR)/cJSON.o

DEPS = $(OBJECTS:.o=.d)

RESOURCE_OBJ = $(OBJ_DIR)/app.res

# Target executable
TARGET = $(BIN_DIR)/BrowserSelector.exe

# Default target
all: $(TARGET)
	@echo Build complete: $(TARGET)

# Compile source files; -MMD -MP records header dependencies so editing a
# header rebuilds the files that include it
$(OBJ_DIR)/%.o: %.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

-include $(DEPS)

# Compile resource file with UTF-8 code page
$(RESOURCE_OBJ): resources/app.rc resources/strings.rc | $(OBJ_DIR)
	$(WINDRES) --codepage=65001 -I$(SRC_DIR) resources/app.rc -O coff -o $(RESOURCE_OBJ)

# Link executable
$(TARGET): $(OBJECTS) $(RESOURCE_OBJ) | $(BIN_DIR)
	$(CC) $(LDFLAGS) -o $@ $^ $(LIBS)

# Create directories (order-only prerequisites, so timestamp churn on the
# directories does not trigger rebuilds)
$(OBJ_DIR) $(BIN_DIR):
	@mkdir -p $@

# Tests
#
# One console executable that asserts and returns non-zero on failure; no
# framework. The suites reach the escaping helpers by including
# src/executor/executor.c, so executor.o is deliberately left out of the link
# and the objects below are the only ones the tests need.
TEST_DIR = tests
TEST_TARGET = $(BIN_DIR)/run_tests.exe
TEST_SOURCES = $(TEST_DIR)/test_main.c \
               $(TEST_DIR)/test_utf8.c \
               $(TEST_DIR)/test_executor.c \
               $(TEST_DIR)/test_config.c
TEST_OBJECTS = $(OBJ_DIR)/config.o $(OBJ_DIR)/i18n.o $(OBJ_DIR)/cJSON.o
TEST_LDFLAGS = -mconsole -static-libgcc -static

$(TEST_TARGET): $(TEST_SOURCES) $(TEST_DIR)/test.h $(TEST_OBJECTS) | $(BIN_DIR)
	$(CC) $(CFLAGS) $(TEST_LDFLAGS) -o $@ $(TEST_SOURCES) $(TEST_OBJECTS) $(LIBS)

test: $(TEST_TARGET)
	@$(TEST_TARGET)

# Clean build files
clean:
	rm -rf $(OBJ_DIR) $(BIN_DIR)
	@echo Clean complete

# Release build (optimized, stripped)
release: CFLAGS += -DNDEBUG -Os
release: LDFLAGS += -s
release: clean
	@$(MAKE) --no-print-directory all CFLAGS="$(CFLAGS)" LDFLAGS="$(LDFLAGS)"
	@echo Release build complete

# Debug build (console subsystem for stdio, still statically linked)
debug: CFLAGS += -g -DDEBUG
debug: LDFLAGS = -mconsole -static-libgcc -static
debug: clean
	@$(MAKE) --no-print-directory all CFLAGS="$(CFLAGS)" LDFLAGS="$(LDFLAGS)"
	@echo Debug build complete

# Run the application
run: all
	$(TARGET)

# Install (copy to bin with config)
install: all
	cp config.json $(BIN_DIR)/
	@echo Installation complete

.PHONY: all test clean release debug run install
