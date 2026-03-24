#include "desktop.h"
#include "smenu.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *trim_ws(char *str)
{
    while (*str == ' ' || *str == '\t') {
        str++;
    }
    char *end = str + strlen(str) - 1;
    while (end > str && (*end == ' ' || *end == '\t' ||
                         *end == '\n' || *end == '\r')) {
        *end-- = '\0';
    }
    return str;
}

static void strip_field_codes(char *exec)
{
    char *src = exec;
    char *dst = exec;

    while (*src) {
        if (*src == '%' && src[1] != '\0') {
            char code = src[1];
            if (code == 'f' || code == 'F' || code == 'u' || code == 'U' ||
                code == 'd' || code == 'D' || code == 'n' || code == 'N' ||
                code == 'k' || code == 'v' || code == 'i' || code == 'c') {
                src += 2;
                /* Skip trailing space after field code */
                if (*src == ' ') {
                    src++;
                }
                continue;
            }
        }
        *dst++ = *src++;
    }
    *dst = '\0';

    /* Trim trailing whitespace left over */
    if (dst > exec) {
        dst--;
        while (dst >= exec && *dst == ' ') {
            *dst-- = '\0';
        }
    }
}

static bool desktop_parse_file(const char *path,
                               char **name_out,
                               char **exec_out,
                               char **icon_out)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        return false;
    }

    char line[1024];
    bool in_entry = false;
    char *name = NULL;
    char *exec = NULL;
    char *icon = NULL;
    char *type = NULL;
    bool no_display = false;
    bool hidden = false;

    while (fgets(line, (int)sizeof(line), f)) {
        char *p = trim_ws(line);

        if (*p == '#' || *p == '\0') {
            continue;
        }

        /* Section header */
        if (*p == '[') {
            if (in_entry) {
                break; /* Done with [Desktop Entry] */
            }
            if (strcmp(p, "[Desktop Entry]") == 0) {
                in_entry = true;
            }
            continue;
        }

        if (!in_entry) {
            continue;
        }

        char *eq = strchr(p, '=');
        if (!eq) {
            continue;
        }

        *eq = '\0';
        const char *key = trim_ws(p);
        const char *value = trim_ws(eq + 1);

        /* Skip localized keys like Name[en_US] */
        if (strchr(key, '[')) {
            continue;
        }

        if (strcmp(key, "Name") == 0 && !name) {
            name = strdup(value);
        } else if (strcmp(key, "Exec") == 0 && !exec) {
            exec = strdup(value);
        } else if (strcmp(key, "Icon") == 0 && !icon) {
            icon = strdup(value);
        } else if (strcmp(key, "Type") == 0) {
            type = strdup(value);
        } else if (strcmp(key, "NoDisplay") == 0) {
            no_display = (strcmp(value, "true") == 0);
        } else if (strcmp(key, "Hidden") == 0) {
            hidden = (strcmp(value, "true") == 0);
        }
    }

    fclose(f);

    bool valid = (name && exec && type &&
                  strcmp(type, "Application") == 0 &&
                  !no_display && !hidden);

    if (valid) {
        strip_field_codes(exec);
        *name_out = name;
        *exec_out = exec;
        *icon_out = icon;
    } else {
        free(name);
        free(exec);
        free(icon);
    }
    free(type);

    return valid;
}

static int name_compare(const void *a, const void *b)
{
    const struct smenu_item *ia = a;
    const struct smenu_item *ib = b;
    return strcasecmp(ia->text, ib->text);
}

static void scan_dir(const char *dir_path,
                     struct smenu_item **items, int *count,
                     int *capacity,
                     char ***seen_basenames, int *seen_count,
                     int *seen_capacity)
{
    DIR *dir = opendir(dir_path);
    if (!dir) {
        return;
    }

    const struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        const char *dname = entry->d_name;
        size_t dlen = strlen(dname);

        /* Only .desktop files */
        if (dlen < 9 || strcmp(dname + dlen - 8, ".desktop") != 0) {
            continue;
        }

        /* Check if already seen (user override) */
        bool dup = false;
        for (int i = 0; i < *seen_count; i++) {
            if (strcmp((*seen_basenames)[i], dname) == 0) {
                dup = true;
                break;
            }
        }
        if (dup) {
            continue;
        }

        char path[1024];
        snprintf(path, sizeof(path), "%s/%s", dir_path, dname);

        char *name = NULL;
        char *exec = NULL;
        char *icon = NULL;

        if (!desktop_parse_file(path, &name, &exec, &icon)) {
            continue;
        }

        /* Record basename as seen */
        if (*seen_count >= *seen_capacity) {
            *seen_capacity *= 2;
            char **tmp = realloc(*seen_basenames,
                                 (size_t)*seen_capacity * sizeof(char *));
            if (!tmp) {
                free(name);
                free(exec);
                free(icon);
                break;
            }
            *seen_basenames = tmp;
        }
        (*seen_basenames)[*seen_count] = strdup(dname);
        (*seen_count)++;

        /* Grow items array if needed */
        if (*count >= *capacity) {
            *capacity *= 2;
            struct smenu_item *tmp = realloc(*items,
                                             (size_t)*capacity * sizeof(struct smenu_item));
            if (!tmp) {
                free(name);
                free(exec);
                free(icon);
                break;
            }
            *items = tmp;
        }

        (*items)[*count] = (struct smenu_item){
            .text = name,
            .output = exec,
            .icon_name = icon,
            .icon_path = NULL,
        };
        (*count)++;
    }

    closedir(dir);
}

int desktop_scan(struct smenu_item **items_out)
{
    int capacity = 256;
    struct smenu_item *items = malloc((size_t)capacity * sizeof(struct smenu_item));
    int count = 0;

    int seen_capacity = 256;
    char **seen_basenames = malloc((size_t)seen_capacity * sizeof(char *));
    int seen_count = 0;

    if (!items || !seen_basenames) {
        free(items);
        free(seen_basenames);
        *items_out = NULL;
        return 0;
    }

    /* User apps first (take precedence) */
    const char *xdg_data = getenv("XDG_DATA_HOME");
    char user_dir[512];
    if (xdg_data) {
        snprintf(user_dir, sizeof(user_dir), "%s/applications", xdg_data);
    } else {
        const char *home = getenv("HOME");
        if (home) {
            snprintf(user_dir, sizeof(user_dir),
                     "%s/.local/share/applications", home);
        } else {
            user_dir[0] = '\0';
        }
    }

    if (user_dir[0] != '\0') {
        scan_dir(user_dir, &items, &count, &capacity,
                 &seen_basenames, &seen_count, &seen_capacity);
    }

    /* System apps */
    scan_dir("/usr/share/applications", &items, &count, &capacity,
             &seen_basenames, &seen_count, &seen_capacity);

    /* Free seen basenames */
    for (int i = 0; i < seen_count; i++) {
        free(seen_basenames[i]);
    }
    free(seen_basenames);

    /* Sort by name */
    if (count > 1) {
        qsort(items, (size_t)count, sizeof(struct smenu_item), name_compare);
    }

    *items_out = items;
    return count;
}
