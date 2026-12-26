#ifndef COMPILE_COMMAND_H
#define COMPILE_COMMAND_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CC_MAX_FILES 5007

typedef enum {
    CC_MODE_NONE = 0,   /* Compile/link normally; no per-file stage. */
    CC_MODE_ALL,        /* Apply one stage to every file. */
    CC_MODE_ALONE       /* Each file may have its own stage. */
} CCMode;

typedef enum {
    CC_STAGE_UNSET = 0,
    CC_STAGE_E,         /* Preprocess: -E */
    CC_STAGE_S,         /* Compile to assembly: -S */
    CC_STAGE_C          /* Assemble to object: -c */
} CCStage;

typedef struct {
    char *path;
    CCStage stage;
} CCFile;

/*
 * Public build configuration.
 * Initialize with cc_config_init() and release with cc_config_destroy().
 * Do not manually free or replace the owned pointers.
 */
typedef struct {
    char *compiler;       /* "gcc" or "g++" */
    char **options;       /* e.g. "-O2", "-std=c11", "-Wall" */
    size_t option_count;
    size_t option_capacity;

    CCMode mode;
    CCStage all_stage;    /* Used only when mode == CC_MODE_ALL. */

    CCFile *files;
    size_t file_count;
    size_t file_capacity;
} CCConfig;

/* Initialize an in-memory configuration. No config file is read. */
int cc_config_init(CCConfig *config, const char *compiler);

/* Set mode. For CC_MODE_ALL, all_stage must be -E, -S or -c.
   For CC_MODE_NONE and CC_MODE_ALONE, pass CC_STAGE_UNSET. */
int cc_config_set_mode(CCConfig *config, CCMode mode, CCStage all_stage);

/* Add one compiler argument, e.g. "-O2" or "-std=c11".
   Each option is passed to the shell as one safely quoted argument. */
int cc_config_add_option(CCConfig *config, const char *option);

/* Add a source file. In ALONE mode, stage applies to this file;
   CC_STAGE_UNSET defaults to -c. In other modes, pass CC_STAGE_UNSET. */
int cc_config_add_file(CCConfig *config, const char *path, CCStage stage);

/* Release all memory owned by the configuration. */
void cc_config_destroy(CCConfig *config);

/*
 * Build a shell command from an in-memory CCConfig.
 * This function does not read any file and does not execute the command.
 * Returns 1 on success, 0 on error.
 */
int cc_build_command_from_config(
    const CCConfig *config,
    char *command,
    size_t command_size,
    char *error,
    size_t error_size
);

/* Convenience API: parse config text and build its shell command. */
int cc_build_command(
    const char *input,
    char *command,
    size_t command_size,
    char *error,
    size_t error_size
);

/* Convenience API: read a config file and build its shell command. */
int cc_build_command_from_file(
    const char *config_path,
    char *command,
    size_t command_size,
    char *error,
    size_t error_size
);

#ifdef __cplusplus
}
#endif

#endif /* COMPILE_COMMAND_H */
