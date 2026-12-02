#include <stdio.h>
#include <stdint.h>
#include <ctype.h>
#include <string.h>
#include "fat_utils.h"

void cd_cmd(FILE *fp, Navigation *nav, const char *dirname) {
    unsigned char entry[32];
    uint32_t cluster;

    if (strcmp(dirname, ".") == 0) {
        return;
    }
    if (strcmp(dirname, "..") == 0 &&
        nav->current_cluster == nav->root_cluster) {
        return;
    }

    int found = find_entry(fp, nav, nav->current_cluster, dirname, entry, NULL);
    if (found == 0) {
        printf("cd: %s: directory not found\n", dirname);
        return;
    }
    if (found < 0) {
        printf("cd: error reading directory\n");
        return;
    }
    if ((entry[11] & 0x10) == 0) {
        printf("cd: %s is not a directory\n", dirname);
        return;
    }

    cluster = entry_to_cluster(entry);

    if (strcmp(dirname, "..") == 0 && cluster == 0) {
        cluster = nav->root_cluster;
    }
    if (cluster < 2 || cluster >= nav->data_clusters + 2) {
        printf("cd: invalid directory entry\n");
        return;
    }

    if (strcmp(dirname, "..") == 0) {
        char *last_slash = strrchr(nav->current_path, '/');
        if (last_slash == nav->current_path) {
            nav->current_path[1] = '\0';
        } else {
            *last_slash = '\0';
        }
    } else {
        size_t path_length = strlen(nav->current_path);
        size_t name_length = strlen(dirname);
        size_t separator = path_length > 1 ? 1 : 0;

        if (path_length + separator + name_length >=
            sizeof(nav->current_path)) {
            printf("cd: path is too long\n");
            return;
        }
        if (separator != 0) {
            strcat(nav->current_path, "/");
        }
        strcat(nav->current_path, dirname);
    }

    nav->current_cluster = cluster;
}

void ls_cmd(FILE *fp, const Navigation *nav) {
    uint32_t cluster = nav->current_cluster;
    int col = 2;
    printf(CLR_DIR "%-14s%-14s" CLR_RESET, ".", "..");

    for (uint32_t count = 0; count < nav->data_clusters; count++) {
        long offset = (long)cluster_to_sector(nav, cluster) *
                      nav->bytes_per_sector;
        if (fseek(fp, offset, SEEK_SET) != 0) {
            printf("ls: error reading directory\n");
            return;
        }

        for (size_t i = 0; i < nav->cluster_size / 32; i++) {
            unsigned char entry[32];
            if (fread(entry, 1, sizeof(entry), fp) != sizeof(entry)) {
                printf("ls: error reading directory\n");
                return;
            }
            if (entry[0] == 0) {
                if (col % COLS_PER_ROW != 0) printf("\n");
                return;
            }
            if (entry[0] == 0xE5 || entry[11] == 0x0F ||
                (entry[11] & 0x08) != 0 ||
                (entry[0] == '.' && (entry[1] == ' ' || entry[1] == '.'))) {
                continue;
            }

            char name[13];
            get_short_name(entry, name);
            if ((entry[11] & 0x10) != 0) 
                printf(CLR_DIR "%-14s" CLR_RESET, name);
            else 
                printf("%-14s", name);
            
            if (++col % COLS_PER_ROW == 0) 
                printf("\n");
        }

        uint32_t next_cluster = get_fat_entry(fp, nav, cluster);
        if (next_cluster == FAT_READ_ERROR) {
            printf("ls: error reading FAT\n");
            return;
        }
        if (next_cluster >= 0x0FFFFFF8) {
            if (col % COLS_PER_ROW != 0) printf("\n");
            return;
        }
        if (next_cluster < 2 || next_cluster >= nav->data_clusters + 2) {
            printf("ls: invalid directory cluster chain\n");
            return;
        }
        cluster = next_cluster;
    }

    printf("ls: invalid directory cluster chain\n");
}
