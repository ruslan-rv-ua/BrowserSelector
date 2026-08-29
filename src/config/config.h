#ifndef CONFIG_H
#define CONFIG_H

#define MAX_PATH_LENGTH 260
// Paths are stored as UTF-8, where one character can take up to 3 bytes
// for a path of MAX_PATH UTF-16 code units
#define UTF8_PATH_SIZE (260 * 3)
#define MAX_NAME_LENGTH 100
#define MAX_COMMAND_LENGTH 512
#define MAX_COMMANDS 50

// Auto-open countdown, in seconds. The settings window offers this range and
// LoadConfig clamps to it, so the timer never sees a value outside it.
#define MIN_WAIT_TIME 1
#define MAX_WAIT_TIME 10
#define DEFAULT_WAIT_TIME 10

// LoadConfig return codes. There is no "not found" code: a missing file is
// created from the defaults and then read back, so it succeeds or fails as a
// read.
#define CONFIG_OK               0
#define CONFIG_PARSE_ERROR      2
#define CONFIG_READ_ERROR       3
#define CONFIG_MEMORY_ERROR     4

typedef struct {
    char name[MAX_NAME_LENGTH];
    char command[MAX_COMMAND_LENGTH];
} Command;

typedef struct {
    int defaultCommandIndex;
    int waitTime;
} Settings;

typedef struct {
    Settings settings;
    Command commands[MAX_COMMANDS];
    int commandCount;
} Configuration;

// Functions for working with configuration
int LoadConfig(const char* exePath, Configuration* config);
int SaveConfig(const char* exePath, const Configuration* config);
int CreateDefaultConfig(const char* configPath);
void GetConfigPath(const char* exePath, char* configPath);

#endif // CONFIG_H
