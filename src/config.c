#include "config.h"
#include "smenu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void config_defaults(struct smenu_config *config)
{
    memset(config, 0, sizeof(*config));

    config->position = SMENU_POS_CENTER;

    snprintf(config->font_name, sizeof(config->font_name), "JetBrains Mono");
    config->font_size = 13;
    config->width = 600;
    config->max_visible = 15;
    config->padding = 12;
    config->border_width = 2;
    config->border_radius = 12;

    /* Catppuccin Mocha defaults */
    /* background #1e1e2e */
    config->bg_color[0] = 0.118f;
    config->bg_color[1] = 0.118f;
    config->bg_color[2] = 0.180f;
    config->bg_color[3] = 1.0f;

    /* text #cdd6f4 */
    config->fg_color[0] = 0.804f;
    config->fg_color[1] = 0.839f;
    config->fg_color[2] = 0.957f;
    config->fg_color[3] = 1.0f;

    /* prompt #6c7086 */
    config->prompt_color[0] = 0.424f;
    config->prompt_color[1] = 0.439f;
    config->prompt_color[2] = 0.525f;
    config->prompt_color[3] = 1.0f;

    /* input #cdd6f4 */
    config->input_color[0] = 0.804f;
    config->input_color[1] = 0.839f;
    config->input_color[2] = 0.957f;
    config->input_color[3] = 1.0f;

    /* selection bg #313244 */
    config->sel_bg_color[0] = 0.192f;
    config->sel_bg_color[1] = 0.196f;
    config->sel_bg_color[2] = 0.267f;
    config->sel_bg_color[3] = 1.0f;

    /* selection fg #b4befe */
    config->sel_fg_color[0] = 0.706f;
    config->sel_fg_color[1] = 0.745f;
    config->sel_fg_color[2] = 0.996f;
    config->sel_fg_color[3] = 1.0f;

    /* border #313244 */
    config->border_color[0] = 0.192f;
    config->border_color[1] = 0.196f;
    config->border_color[2] = 0.267f;
    config->border_color[3] = 1.0f;

    /* match highlight #89b4fa */
    config->match_color[0] = 0.537f;
    config->match_color[1] = 0.706f;
    config->match_color[2] = 0.980f;
    config->match_color[3] = 1.0f;

    config->prompt[0] = '\0';
    config->insensitive = true;
}

static bool parse_color(const char *str, float out[4])
{
    if (str[0] != '#') {
        return false;
    }

    unsigned int hex = 0;
    int len = (int)strlen(str + 1);

    if (len == 6) {
        if (sscanf(str + 1, "%06x", &hex) != 1) {
            return false;
        }
        out[0] = (float)((hex >> 16) & 0xFF) / 255.0f;
        out[1] = (float)((hex >> 8) & 0xFF) / 255.0f;
        out[2] = (float)(hex & 0xFF) / 255.0f;
        out[3] = 1.0f;
        return true;
    }

    if (len == 8) {
        if (sscanf(str + 1, "%08x", &hex) != 1) {
            return false;
        }
        out[0] = (float)((hex >> 24) & 0xFF) / 255.0f;
        out[1] = (float)((hex >> 16) & 0xFF) / 255.0f;
        out[2] = (float)((hex >> 8) & 0xFF) / 255.0f;
        out[3] = (float)(hex & 0xFF) / 255.0f;
        return true;
    }

    return false;
}

static char *trim(char *str)
{
    while (*str == ' ' || *str == '\t') {
        str++;
    }
    char *end = str + strlen(str) - 1;
    while (end > str && (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r')) {
        *end-- = '\0';
    }
    return str;
}

static void config_apply_line(struct smenu_config *config,
                              const char *key, const char *value)
{
    if (strcmp(key, "font") == 0) {
        snprintf(config->font_name, sizeof(config->font_name), "%s", value);
    } else if (strcmp(key, "font_size") == 0) {
        config->font_size = atoi(value);
    } else if (strcmp(key, "width") == 0) {
        config->width = atoi(value);
    } else if (strcmp(key, "max_visible") == 0) {
        config->max_visible = atoi(value);
    } else if (strcmp(key, "padding") == 0) {
        config->padding = atoi(value);
    } else if (strcmp(key, "border_width") == 0) {
        config->border_width = atoi(value);
    } else if (strcmp(key, "border_radius") == 0) {
        config->border_radius = atoi(value);
    } else if (strcmp(key, "height") == 0) {
        config->height = atoi(value);
    } else if (strcmp(key, "prompt") == 0) {
        snprintf(config->prompt, sizeof(config->prompt), "%s", value);
    } else if (strcmp(key, "case_insensitive") == 0) {
        config->insensitive = (strcmp(value, "true") == 0 ||
                               strcmp(value, "1") == 0);
    } else if (strcmp(key, "background_color") == 0) {
        parse_color(value, config->bg_color);
    } else if (strcmp(key, "text_color") == 0) {
        parse_color(value, config->fg_color);
    } else if (strcmp(key, "prompt_color") == 0) {
        parse_color(value, config->prompt_color);
    } else if (strcmp(key, "input_color") == 0) {
        parse_color(value, config->input_color);
    } else if (strcmp(key, "selection_bg_color") == 0) {
        parse_color(value, config->sel_bg_color);
    } else if (strcmp(key, "selection_fg_color") == 0) {
        parse_color(value, config->sel_fg_color);
    } else if (strcmp(key, "border_color") == 0) {
        parse_color(value, config->border_color);
    } else if (strcmp(key, "match_color") == 0) {
        parse_color(value, config->match_color);
    }
}

bool config_load(struct smenu_config *config, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        return false;
    }

    char line[1024];
    while (fgets(line, (int)sizeof(line), f)) {
        char *p = trim(line);
        if (*p == '#' || *p == '\0') {
            continue;
        }

        char *eq = strchr(p, '=');
        if (!eq) {
            continue;
        }

        *eq = '\0';
        const char *key = trim(p);
        const char *value = trim(eq + 1);

        config_apply_line(config, key, value);
    }

    fclose(f);
    return true;
}

char *config_find_path(void)
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    char path[512];

    if (xdg) {
        snprintf(path, sizeof(path), "%s/smenu/config", xdg);
    } else {
        const char *home = getenv("HOME");
        if (!home) {
            return NULL;
        }
        snprintf(path, sizeof(path), "%s/.config/smenu/config", home);
    }

    FILE *f = fopen(path, "r");
    if (f) {
        fclose(f);
        return strdup(path);
    }

    return NULL;
}
