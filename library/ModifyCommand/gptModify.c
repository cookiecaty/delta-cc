#define _POSIX_C_SOURCE 200809L

#include "gptModify.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>

#define CC_MAX_INPUT 65536
#define CC_MAX_TOKEN 4096

static void cc_set_error(char *error, size_t error_size,
                         const char *fmt, ...)
{
    if (error == NULL || error_size == 0) return;

    va_list args;
    va_start(args, fmt);
    vsnprintf(error, error_size, fmt, args);
    va_end(args);
}

static char *cc_strdup(const char *s)
{
    if (s == NULL) return NULL;
    size_t n = strlen(s) + 1;
    char *copy = (char *)malloc(n);
    if (copy != NULL) memcpy(copy, s, n);
    return copy;
}

static int cc_valid_stage(CCStage stage)
{
    return stage == CC_STAGE_E ||
           stage == CC_STAGE_S ||
           stage == CC_STAGE_C;
}

static int cc_valid_compiler(const char *compiler)
{
    return compiler != NULL &&
           (strcmp(compiler, "gcc") == 0 || strcmp(compiler, "g++") == 0);
}

int cc_config_init(CCConfig *config, const char *compiler)
{
    if (config == NULL || !cc_valid_compiler(compiler)) return 0;

    memset(config, 0, sizeof(*config));
    config->compiler = cc_strdup(compiler);
    if (config->compiler == NULL) return 0;

    config->mode = CC_MODE_NONE;
    config->all_stage = CC_STAGE_UNSET;
    return 1;
}

int cc_config_set_mode(CCConfig *config, CCMode mode, CCStage all_stage)
{
    if (config == NULL || config->compiler == NULL) return 0;

    if (mode != CC_MODE_NONE &&
        mode != CC_MODE_ALL &&
        mode != CC_MODE_ALONE) return 0;

    if (mode == CC_MODE_ALL) {
        if (!cc_valid_stage(all_stage)) return 0;
    } else if (all_stage != CC_STAGE_UNSET) {
        return 0;
    }

    config->mode = mode;
    config->all_stage = all_stage;
    return 1;
}

int cc_config_add_option(CCConfig *config, const char *option)
{
    if (config == NULL || config->compiler == NULL ||
        option == NULL || option[0] != '-') return 0;

    if (option[1] == '\0' ||
        strcmp(option, "-E") == 0 ||
        strcmp(option, "-S") == 0 ||
        strcmp(option, "-c") == 0) return 0;

    if (strpbrk(option, " \t\r\n") != NULL) return 0;

    if (config->option_count == config->option_capacity) {
        size_t new_capacity = config->option_capacity == 0
                           ? 4 : config->option_capacity * 2;
        if (new_capacity < config->option_capacity ||
            new_capacity > SIZE_MAX / sizeof(*config->options)) return 0;

        char **new_options = (char **)realloc(
            config->options, new_capacity * sizeof(*config->options));
        if (new_options == NULL) return 0;

        config->options = new_options;
        config->option_capacity = new_capacity;
    }

    char *copy = cc_strdup(option);
    if (copy == NULL) return 0;

    config->options[config->option_count++] = copy;
    return 1;
}

int cc_config_add_file(CCConfig *config, const char *path, CCStage stage)
{
    if (config == NULL || config->compiler == NULL ||
        path == NULL || path[0] == '\0' || strlen(path) >= CC_MAX_TOKEN) {
        return 0;
    }

    if (config->file_count >= CC_MAX_FILES) return 0;

    if (config->mode == CC_MODE_ALL && stage != CC_STAGE_UNSET) return 0;
    if (config->mode == CC_MODE_NONE && stage != CC_STAGE_UNSET) return 0;
    if (config->mode == CC_MODE_ALONE &&
        stage != CC_STAGE_UNSET && !cc_valid_stage(stage)) return 0;

    if (config->file_count == config->file_capacity) {
        size_t new_capacity = config->file_capacity == 0
                           ? 8 : config->file_capacity * 2;
        if (new_capacity < config->file_capacity ||
            new_capacity > SIZE_MAX / sizeof(*config->files)) return 0;

        CCFile *new_files = (CCFile *)realloc(
            config->files, new_capacity * sizeof(*config->files));
        if (new_files == NULL) return 0;

        config->files = new_files;
        config->file_capacity = new_capacity;
    }

    char *copy = cc_strdup(path);
    if (copy == NULL) return 0;

    config->files[config->file_count].path = copy;
    config->files[config->file_count].stage = stage;
    ++config->file_count;
    return 1;
}

void cc_config_destroy(CCConfig *config)
{
    if (config == NULL) return;

    free(config->compiler);

    for (size_t i = 0; i < config->option_count; ++i)
        free(config->options[i]);
    free(config->options);

    for (size_t i = 0; i < config->file_count; ++i)
        free(config->files[i].path);
    free(config->files);

    memset(config, 0, sizeof(*config));
}

static int cc_append(char *dst, size_t dst_size, size_t *used,
                     const char *text)
{
    size_t len = strlen(text);
    if (*used >= dst_size || len >= dst_size - *used) return 0;
    memcpy(dst + *used, text, len + 1);
    *used += len;
    return 1;
}

/* Single-quote a shell argument; embedded single quotes become '\'' . */
static int cc_append_shell_arg(char *dst, size_t dst_size, size_t *used,
                               const char *arg)
{
    if (!cc_append(dst, dst_size, used, "'")) return 0;

    for (const char *p = arg; *p != '\0'; ++p) {
        if (*p == '\'') {
            if (!cc_append(dst, dst_size, used, "'\\''")) return 0;
        } else {
            char one[2] = {*p, '\0'};
            if (!cc_append(dst, dst_size, used, one)) return 0;
        }
    }

    return cc_append(dst, dst_size, used, "'");
}

static int cc_append_arg(char *dst, size_t dst_size, size_t *used,
                         const char *arg)
{
    if (*used != 0 && !cc_append(dst, dst_size, used, " ")) return 0;
    return cc_append_shell_arg(dst, dst_size, used, arg);
}

static int cc_is_cpp_source(const char *compiler, const char *path)
{
    const char *slash = strrchr(path, '/');
    const char *base = slash != NULL ? slash + 1 : path;
    const char *dot = strrchr(base, '.');

    if (strcmp(compiler, "g++") == 0) return 1;
    if (dot == NULL) return 0;

    return strcmp(dot, ".cpp") == 0 ||
           strcmp(dot, ".cc") == 0 ||
           strcmp(dot, ".cxx") == 0 ||
           strcmp(dot, ".C") == 0 ||
           strcmp(dot, ".c++") == 0;
}

static int cc_make_output_path(const char *compiler, const char *source,
                               CCStage stage, char *output,
                               size_t output_size)
{
    const char *extension;
    if (stage == CC_STAGE_E) {
        extension = cc_is_cpp_source(compiler, source) ? ".ii" : ".i";
    } else if (stage == CC_STAGE_S) {
        extension = ".s";
    } else if (stage == CC_STAGE_C) {
        extension = ".o";
    } else {
        return 0;
    }

    const char *slash = strrchr(source, '/');
    const char *base = slash != NULL ? slash + 1 : source;
    const char *dot = strrchr(base, '.');
    size_t stem_len = dot != NULL ? (size_t)(dot - source) : strlen(source);
    size_t ext_len = strlen(extension);

    if (stem_len > output_size || ext_len + 1 > output_size - stem_len)
        return 0;

    memcpy(output, source, stem_len);
    memcpy(output + stem_len, extension, ext_len + 1);
    return 1;
}

static int cc_append_prefix(const CCConfig *config,
                            char *command, size_t command_size,
                            size_t *used)
{
    if (!cc_append_arg(command, command_size, used, config->compiler))
        return 0;

    for (size_t i = 0; i < config->option_count; ++i) {
        if (!cc_append_arg(command, command_size, used,
                           config->options[i])) return 0;
    }
    return 1;
}

static const char *cc_stage_flag(CCStage stage)
{
    switch (stage) {
        case CC_STAGE_E: return "-E";
        case CC_STAGE_S: return "-S";
        case CC_STAGE_C: return "-c";
        default: return NULL;
    }
}

static int cc_append_one_stage(const CCConfig *config, const CCFile *file,
                               CCStage stage, char *command,
                               size_t command_size, size_t *used)
{
    char output[CC_MAX_TOKEN + 16];
    const char *flag = cc_stage_flag(stage);

    if (flag == NULL ||
        !cc_make_output_path(config->compiler, file->path,
                             stage, output, sizeof(output))) return 0;

    if (!cc_append_prefix(config, command, command_size, used) ||
        !cc_append_arg(command, command_size, used, flag) ||
        !cc_append_arg(command, command_size, used, file->path) ||
        !cc_append_arg(command, command_size, used, "-o") ||
        !cc_append_arg(command, command_size, used, output)) return 0;

    return 1;
}

int cc_build_command_from_config(const CCConfig *config,
                                 char *command, size_t command_size,
                                 char *error, size_t error_size)
{
    if (command == NULL || command_size == 0) {
        cc_set_error(error, error_size, "Command buffer is invalid");
        return 0;
    }
    command[0] = '\0';

    if (config == NULL || !cc_valid_compiler(config->compiler)) {
        cc_set_error(error, error_size, "Configuration or compiler is invalid");
        return 0;
    }
    if (config->file_count == 0 || config->files == NULL) {
        cc_set_error(error, error_size, "No source files were added");
        return 0;
    }
    if (config->mode == CC_MODE_ALL && !cc_valid_stage(config->all_stage)) {
        cc_set_error(error, error_size, "Mode all requires a valid common stage");
        return 0;
    }
    if (config->mode != CC_MODE_NONE &&
        config->mode != CC_MODE_ALL &&
        config->mode != CC_MODE_ALONE) {
        cc_set_error(error, error_size, "Invalid build mode");
        return 0;
    }

    size_t used = 0;
    int ok = 1;

    if (config->mode == CC_MODE_NONE) {
        ok = cc_append_prefix(config, command, command_size, &used);
        for (size_t i = 0; ok && i < config->file_count; ++i) {
            ok = cc_append_arg(command, command_size, &used,
                               config->files[i].path);
        }
    } else {
        for (size_t i = 0; ok && i < config->file_count; ++i) {
            if (i != 0) ok = cc_append(command, command_size, &used, " &&");
            if (!ok) break;

            CCStage stage = config->mode == CC_MODE_ALL
                          ? config->all_stage
                          : (config->files[i].stage == CC_STAGE_UNSET
                             ? CC_STAGE_C : config->files[i].stage);

            ok = cc_append_one_stage(config, &config->files[i], stage,
                                     command, command_size, &used);
        }
    }

    if (!ok) {
        command[0] = '\0';
        cc_set_error(error, error_size,
                     "Command buffer is too small or configuration is invalid");
        return 0;
    }

    if (error != NULL && error_size > 0) error[0] = '\0';
    return 1;
}

/* ---------- Legacy parser API: compile from text or a config file ---------- */

static int cc_is_mode_token(const char *token)
{
    return strcmp(token, "all") == 0 ||
           strcmp(token, "alone") == 0 ||
           strcmp(token, "none") == 0;
}

static CCStage cc_parse_stage(const char *token)
{
    if (strcmp(token, "-E") == 0) return CC_STAGE_E;
    if (strcmp(token, "-S") == 0) return CC_STAGE_S;
    if (strcmp(token, "-c") == 0) return CC_STAGE_C;
    return CC_STAGE_UNSET;
}

int cc_build_command(const char *input, char *command, size_t command_size,
                     char *error, size_t error_size)
{
    if (input == NULL) {
        cc_set_error(error, error_size, "Input is NULL");
        return 0;
    }

    size_t input_len = strlen(input);
    if (input_len == 0 || input_len >= CC_MAX_INPUT) {
        cc_set_error(error, error_size, "Input is empty or too long");
        return 0;
    }

    char *copy = cc_strdup(input);
    if (copy == NULL) {
        cc_set_error(error, error_size, "Out of memory");
        return 0;
    }

    char *saveptr = NULL;
    char *token = strtok_r(copy, " \t\r\n", &saveptr);
    if (token == NULL) {
        free(copy);
        cc_set_error(error, error_size, "Configuration is empty");
        return 0;
    }

    CCConfig config;
    if (!cc_config_init(&config, token)) {
        free(copy);
        cc_set_error(error, error_size, "Compiler must be gcc or g++");
        return 0;
    }

    token = strtok_r(NULL, " \t\r\n", &saveptr);
    while (token != NULL && token[0] == '-' &&
           strcmp(token, "-E") != 0 && strcmp(token, "-S") != 0 &&
           strcmp(token, "-c") != 0 && !cc_is_mode_token(token)) {
        if (!cc_config_add_option(&config, token)) {
            cc_set_error(error, error_size, "Invalid or unsupported option: %s", token);
            cc_config_destroy(&config);
            free(copy);
            return 0;
        }
        token = strtok_r(NULL, " \t\r\n", &saveptr);
    }

    CCMode mode = CC_MODE_NONE;
    if (token != NULL && cc_is_mode_token(token)) {
        if (strcmp(token, "all") == 0) mode = CC_MODE_ALL;
        else if (strcmp(token, "alone") == 0) mode = CC_MODE_ALONE;
        token = strtok_r(NULL, " \t\r\n", &saveptr);
    }

    CCStage all_stage = CC_STAGE_UNSET;
    if (mode == CC_MODE_ALL) {
        /* The common stage can appear before or after the file list. */
        for (char *scan = token; scan != NULL;
             scan = strtok_r(NULL, " \t\r\n", &saveptr)) {
            CCStage stage = cc_parse_stage(scan);
            if (stage != CC_STAGE_UNSET) {
                if (all_stage != CC_STAGE_UNSET) {
                    cc_set_error(error, error_size, "Mode all accepts one stage only");
                    cc_config_destroy(&config);
                    free(copy);
                    return 0;
                }
                all_stage = stage;
            } else if (scan[0] == '-') {
                cc_set_error(error, error_size, "Unsupported option: %s", scan);
                cc_config_destroy(&config);
                free(copy);
                return 0;
            } else if (!cc_config_add_file(&config, scan, CC_STAGE_UNSET)) {
                cc_set_error(error, error_size, "Cannot add file: %s", scan);
                cc_config_destroy(&config);
                free(copy);
                return 0;
            }
        }
        token = NULL;
    }

    if (mode != CC_MODE_ALL) {
        while (token != NULL) {
            CCStage stage = cc_parse_stage(token);
            if (mode == CC_MODE_ALONE && stage != CC_STAGE_UNSET) {
                if (config.file_count == 0) {
                    cc_set_error(error, error_size, "Stage must follow a filename");
                    cc_config_destroy(&config);
                    free(copy);
                    return 0;
                }
                CCFile *last = &config.files[config.file_count - 1];
                if (last->stage != CC_STAGE_UNSET) {
                    cc_set_error(error, error_size, "Duplicate stage for file: %s", last->path);
                    cc_config_destroy(&config);
                    free(copy);
                    return 0;
                }
                last->stage = stage;
            } else {
                if (token[0] == '-') {
                    cc_set_error(error, error_size, "Unexpected option: %s", token);
                    cc_config_destroy(&config);
                    free(copy);
                    return 0;
                }
                if (!cc_config_add_file(&config, token, CC_STAGE_UNSET)) {
                    cc_set_error(error, error_size, "Cannot add file: %s", token);
                    cc_config_destroy(&config);
                    free(copy);
                    return 0;
                }
            }
            token = strtok_r(NULL, " \t\r\n", &saveptr);
        }
    }

    if (!cc_config_set_mode(&config, mode, all_stage)) {
        cc_set_error(error, error_size, "Invalid mode or missing stage for all mode");
        cc_config_destroy(&config);
        free(copy);
        return 0;
    }

    int result = cc_build_command_from_config(&config, command, command_size,
                                              error, error_size);
    cc_config_destroy(&config);
    free(copy);
    return result;
}

int cc_build_command_from_file(const char *config_path,
                               char *command, size_t command_size,
                               char *error, size_t error_size)
{
    if (config_path == NULL) {
        cc_set_error(error, error_size, "Config path is NULL");
        return 0;
    }

    FILE *fp = fopen(config_path, "rb");
    if (fp == NULL) {
        cc_set_error(error, error_size, "Cannot open config file: %s", config_path);
        return 0;
    }

    char *input = (char *)malloc(CC_MAX_INPUT);
    if (input == NULL) {
        fclose(fp);
        cc_set_error(error, error_size, "Out of memory");
        return 0;
    }

    size_t n = fread(input, 1, CC_MAX_INPUT - 1, fp);
    if (ferror(fp)) {
        fclose(fp);
        free(input);
        cc_set_error(error, error_size, "Cannot read config file: %s", config_path);
        return 0;
    }
    fclose(fp);

    input[n] = '\0';
    if (n == CC_MAX_INPUT - 1) {
        free(input);
        cc_set_error(error, error_size, "Config file is too large");
        return 0;
    }

    int result = cc_build_command(input, command, command_size,
                                  error, error_size);
    free(input);
    return result;
}
