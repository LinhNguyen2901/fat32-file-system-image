#include <stdio.h>
#include <string.h>
#include "fat_utils.h"

/* Returns 1 if the directory at DIR_CLUSTER holds nothing but "." and "..",
 * 0 if it has other entries, and -1 if it could not be read. */
static int dir_is_empty(FILE *fp, const Navigation *nav, uint32_t dir_cluster) {
    uint32_t cluster = dir_cluster;

    for (uint32_t count = 0; count < nav->data_clusters; count++) {
        long offset = (long)cluster_to_sector(nav, cluster) *
                      nav->bytes_per_sector;
        if (fseek(fp, offset, SEEK_SET) != 0) {
            return -1;
        }

        for (size_t i = 0; i < nav->cluster_size / 32; i++) {
            unsigned char entry[32];
            if (fread(entry, 1, sizeof(entry), fp) != sizeof(entry)) {
                return -1;
            }
            if (entry[0] == 0) {
                return 1;
            }
            if (entry[0] == ENTRY_DELETED || entry[11] == ATTR_LONG_NAME) {
                continue;
            }
            if (entry[0] == '.' && (entry[1] == ' ' || entry[1] == '.')) {
                continue;
            }
            return 0;
        }

        uint32_t next = get_fat_entry(fp, nav, cluster);
        if (next == FAT_READ_ERROR) {
            return -1;
        }
        if (next >= FAT_EOC_MIN) {
            return 1;
        }
        if (next < 2 || next >= nav->data_clusters + 2) {
            return -1;
        }
        cluster = next;
    }
    return -1;
}

void rm_cmd(FILE *fp, Navigation *nav, const char *filename) {
    unsigned char entry[32];
    long entry_offset;
    char short_name[13];

    int found = find_entry_in_dir(fp, nav, nav->current_cluster, filename,
                                  entry, &entry_offset);
    if (found < 0) {
        printf("rm: error reading directory\n");
        return;
    }
    if (found == 0) {
        printf("rm: %s doesn't exist\n", filename);
        return;
    }
    if ((entry[11] & ATTR_DIRECTORY) != 0) {
        printf("rm: %s is a directory\n", filename);
        return;
    }

    get_short_name(entry, short_name);
    if (find_open_file(nav, nav->current_cluster, short_name) >= 0) {
        printf("rm: %s is open, close it first\n", filename);
        return;
    }

    if (!delete_dir_entry(fp, nav, entry_offset) ||
        !free_cluster_chain(fp, nav, entry_to_cluster(entry))) {
        printf("rm: error removing %s\n", filename);
    }
}

void rmdir_cmd(FILE *fp, Navigation *nav, const char *dirname) {
    unsigned char entry[32];
    long entry_offset;

    if (strcmp(dirname, ".") == 0 || strcmp(dirname, "..") == 0) {
        printf("rmdir: cannot remove %s\n", dirname);
        return;
    }

    int found = find_entry_in_dir(fp, nav, nav->current_cluster, dirname,
                                  entry, &entry_offset);
    if (found < 0) {
        printf("rmdir: error reading directory\n");
        return;
    }
    if (found == 0) {
        printf("rmdir: %s doesn't exist\n", dirname);
        return;
    }
    if ((entry[11] & ATTR_DIRECTORY) == 0) {
        printf("rmdir: %s is not a directory\n", dirname);
        return;
    }

    uint32_t dir_cluster = entry_dir_cluster(nav, entry);
    int empty = dir_is_empty(fp, nav, dir_cluster);
    if (empty < 0) {
        printf("rmdir: error reading %s\n", dirname);
        return;
    }
    if (empty == 0) {
        printf("rmdir: %s is not empty\n", dirname);
        return;
    }
    if (has_open_file_in_dir(nav, dir_cluster)) {
        printf("rmdir: a file in %s is open\n", dirname);
        return;
    }

    if (!delete_dir_entry(fp, nav, entry_offset) ||
        !free_cluster_chain(fp, nav, entry_to_cluster(entry))) {
        printf("rmdir: error removing %s\n", dirname);
    }
}
