#include "config.h"
#include "../util/utf8.h"
#include "../../include/cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

void GetConfigPath(const char* exePath, char* configPath) {
    const char* lastSlash = strrchr(exePath, '\\');
    if (lastSlash) {
        int dirLen = (int)(lastSlash - exePath + 1);
        snprintf(configPath, UTF8_PATH_SIZE, "%.*sconfig.json", dirLen, exePath);
    } else {
        snprintf(configPath, UTF8_PATH_SIZE, "config.json");
    }
}

// fopen takes an ANSI path on Windows; go through UTF-16 so paths with
// non-ASCII characters work regardless of the system code page
static FILE* OpenUtf8Path(const char* path, const wchar_t* mode) {
    wchar_t widePath[MAX_PATH];
    if (!Utf8ToWide(path, widePath, MAX_PATH)) {
        return NULL;
    }
    return _wfopen(widePath, mode);
}

// Serialize and write atomically: write to a temp file next to the target,
// then rename over it, so a failure mid-write cannot destroy the existing config.
static int WriteJsonToFile(cJSON* json, const char* configPath) {
    char* jsonString = cJSON_Print(json);
    if (!jsonString) {
        return 0;
    }

    char tempPath[UTF8_PATH_SIZE + 8];
    snprintf(tempPath, sizeof(tempPath), "%s.tmp", configPath);

    wchar_t wideTempPath[MAX_PATH + 8];
    wchar_t wideConfigPath[MAX_PATH];
    if (!Utf8ToWide(tempPath, wideTempPath, MAX_PATH + 8) ||
        !Utf8ToWide(configPath, wideConfigPath, MAX_PATH)) {
        cJSON_free(jsonString);
        return 0;
    }

    int success = 0;
    FILE* file = _wfopen(wideTempPath, L"w");
    if (file) {
        success = fputs(jsonString, file) >= 0;
        if (fclose(file) != 0) {
            success = 0;
        }
        if (success) {
            success = MoveFileExW(wideTempPath, wideConfigPath, MOVEFILE_REPLACE_EXISTING) != 0;
        }
        if (!success) {
            _wremove(wideTempPath);
        }
    }

    cJSON_free(jsonString);
    return success;
}

int CreateDefaultConfig(const char* configPath) {
    // Create JSON object
    cJSON* json = cJSON_CreateObject();
    
    // Add settings
    cJSON* settings = cJSON_CreateObject();
    cJSON_AddNumberToObject(settings, "defaultCommandIndex", 3);  // Helium as default
    cJSON_AddNumberToObject(settings, "waitTime", DEFAULT_WAIT_TIME);
    cJSON_AddItemToObject(json, "settings", settings);
    
    // Add default commands
    cJSON* commands = cJSON_CreateArray();
    
    // Copy to Clipboard (default)
    cJSON* clipboard = cJSON_CreateObject();
    cJSON_AddStringToObject(clipboard, "name", "Copy to Clipboard");
    // No space before the pipe: echo would include it in the copied text
    cJSON_AddStringToObject(clipboard, "command", "echo {url}| clip");
    cJSON_AddItemToArray(commands, clipboard);

    // Chrome Incognito
    cJSON* chrome = cJSON_CreateObject();
    cJSON_AddStringToObject(chrome, "name", "Chrome Incognito");
    cJSON_AddStringToObject(chrome, "command", "chrome.exe --incognito {url}");
    cJSON_AddItemToArray(commands, chrome);

    // Firefox with profile
    cJSON* firefox = cJSON_CreateObject();
    cJSON_AddStringToObject(firefox, "name", "Firefox Profile");
    cJSON_AddStringToObject(firefox, "command", "firefox.exe -P default {url}");
    cJSON_AddItemToArray(commands, firefox);
    
    // Helium
    cJSON* helium = cJSON_CreateObject();
    cJSON_AddStringToObject(helium, "name", "Helium");
    cJSON_AddStringToObject(helium, "command", "helium.exe {url}");
    cJSON_AddItemToArray(commands, helium);
    
    cJSON_AddItemToObject(json, "commands", commands);

    // Write to file
    int success = WriteJsonToFile(json, configPath);
    cJSON_Delete(json);

    return success;
}

int LoadConfig(const char* exePath, Configuration* config) {
    // Get config.json path
    char configPath[UTF8_PATH_SIZE];
    GetConfigPath(exePath, configPath);

    // Try to open file
    FILE* file = OpenUtf8Path(configPath, L"r");
    if (!file) {
        // File doesn't exist - silently create default configuration
        if (CreateDefaultConfig(configPath)) {
            file = OpenUtf8Path(configPath, L"r");
            if (!file) return CONFIG_READ_ERROR;
        } else {
            return CONFIG_READ_ERROR;
        }
    }
    
    // Read file
    fseek(file, 0, SEEK_END);
    long fileSize = ftell(file);
    if (fileSize < 0) {
        fclose(file);
        return CONFIG_READ_ERROR;
    }
    fseek(file, 0, SEEK_SET);

    char* jsonString = (char*)malloc((size_t)fileSize + 1);
    if (!jsonString) {
        fclose(file);
        return CONFIG_MEMORY_ERROR;
    }
    
    size_t bytesRead = fread(jsonString, 1, fileSize, file);
    jsonString[bytesRead] = '\0';
    fclose(file);
    
    // Parse JSON
    cJSON* json = cJSON_Parse(jsonString);
    free(jsonString);
    
    if (!json) {
        return CONFIG_PARSE_ERROR;
    }
    
    // Initialize defaults
    config->settings.defaultCommandIndex = 0;
    config->settings.waitTime = DEFAULT_WAIT_TIME;
    config->commandCount = 0;
    
    // Read settings
    cJSON* settings = cJSON_GetObjectItem(json, "settings");
    if (settings) {
        cJSON* defaultIndex = cJSON_GetObjectItem(settings, "defaultCommandIndex");
        cJSON* waitTime = cJSON_GetObjectItem(settings, "waitTime");
        
        if (defaultIndex && cJSON_IsNumber(defaultIndex)) {
            config->settings.defaultCommandIndex = defaultIndex->valueint;
        }
        
        if (waitTime && cJSON_IsNumber(waitTime)) {
            config->settings.waitTime = waitTime->valueint;
        }
    }
    
    // Read commands
    cJSON* commands = cJSON_GetObjectItem(json, "commands");
    if (commands && cJSON_IsArray(commands)) {
        cJSON* command = NULL;
        cJSON_ArrayForEach(command, commands) {
            if (config->commandCount >= MAX_COMMANDS) break;
            
            cJSON* name = cJSON_GetObjectItem(command, "name");
            cJSON* cmd = cJSON_GetObjectItem(command, "command");
            
            if (name && cJSON_IsString(name) && 
                cmd && cJSON_IsString(cmd)) {
                strncpy(config->commands[config->commandCount].name, 
                       name->valuestring, MAX_NAME_LENGTH - 1);
                config->commands[config->commandCount].name[MAX_NAME_LENGTH - 1] = '\0';
                
                strncpy(config->commands[config->commandCount].command, 
                       cmd->valuestring, MAX_COMMAND_LENGTH - 1);
                config->commands[config->commandCount].command[MAX_COMMAND_LENGTH - 1] = '\0';
                
                config->commandCount++;
            }
        }
    }
    
    cJSON_Delete(json);
    
    // Validate defaultCommandIndex (a config edited by hand may hold anything)
    if (config->settings.defaultCommandIndex < 0 ||
        config->settings.defaultCommandIndex >= config->commandCount) {
        config->settings.defaultCommandIndex = 0;
    }

    // Same for waitTime: the settings window is the only place that keeps it
    // within 1-10 seconds, so an edited file could otherwise hand the auto-open
    // timer a countdown of an hour, or one that never starts.
    if (config->settings.waitTime < MIN_WAIT_TIME) {
        config->settings.waitTime = MIN_WAIT_TIME;
    } else if (config->settings.waitTime > MAX_WAIT_TIME) {
        config->settings.waitTime = MAX_WAIT_TIME;
    }
    
    return CONFIG_OK;
}

int SaveConfig(const char* exePath, const Configuration* config) {
    // Get config.json path
    char configPath[UTF8_PATH_SIZE];
    GetConfigPath(exePath, configPath);
    
    // Create JSON object
    cJSON* json = cJSON_CreateObject();
    
    // Add settings
    cJSON* settings = cJSON_CreateObject();
    cJSON_AddNumberToObject(settings, "defaultCommandIndex",
                           config->settings.defaultCommandIndex);
    cJSON_AddNumberToObject(settings, "waitTime",
                           config->settings.waitTime);
    cJSON_AddItemToObject(json, "settings", settings);
    
    // Add commands
    cJSON* commands = cJSON_CreateArray();
    for (int i = 0; i < config->commandCount; i++) {
        cJSON* command = cJSON_CreateObject();
        cJSON_AddStringToObject(command, "name", config->commands[i].name);
        cJSON_AddStringToObject(command, "command", config->commands[i].command);
        cJSON_AddItemToArray(commands, command);
    }
    cJSON_AddItemToObject(json, "commands", commands);

    // Write to file
    int success = WriteJsonToFile(json, configPath);
    cJSON_Delete(json);

    return success;
}
