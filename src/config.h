#ifndef SMENU_CONFIG_H
#define SMENU_CONFIG_H

#include <stdbool.h>

struct smenu_config;

void config_defaults(struct smenu_config *config);
bool config_load(struct smenu_config *config, const char *path);
char *config_find_path(void);

#endif
