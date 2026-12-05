#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fat_utils.h"

static int find_free_cluster(FILE *fp, const Navigation *nav,
                             uint32_t *free_cluster) {
    for (uint32_t cluster = 2; cluster < nav->data_clusters + 2; cluster++) {
        uint32_t entry = get_fat_entry(fp, nav, cluster);
        if (entry == FAT_READ_ERROR) {
            return -1;
        }
        if (entry == 0) {
            *free_cluster = cluster;
            return 1;
        }
    }
    return 0;
}

void mkdir_cmd(FILE *fp, Navigation *nav, const char *dirname) {
    unsigned char existing[32];
    unsigned char entry[32] = {0};
    uint32_t new_cluster;
    long entry_offset;

    if (!valid_short_name(dirname)) {
        printf("mkdir: invalid directory name (use 1-8 characters)\n");
        return;
    }

    int found = find_entry(fp, nav, nav->current_cluster, dirname, existing, NULL);
    if (found == 1) {
        printf("mkdir: %s already exists\n", dirname);
        return;
    }
    if (found < 0) {
        printf("mkdir: error reading directory\n");
        return;
    }

    int available = find_free_entry(fp, nav, nav->current_cluster,
                                    &entry_offset, 0);
    if (available == 0) {
        if (count_free_clusters(fp, nav, 2) < 2) {
            printf("mkdir: no free clusters\n");
            return;
        }
        available = find_free_entry(fp, nav, nav->current_cluster,
                                    &entry_offset, 1);
    }
    if (available == 0) {
        printf("mkdir: current directory is full\n");
        return;
    }
    if (available < 0) {
        printf("mkdir: error reading directory\n");
        return;
    }
    int free_cluster = find_free_cluster(fp, nav, &new_cluster);
    if (free_cluster < 0) {
        printf("mkdir: error reading FAT\n");
        return;
    }
    if (free_cluster == 0) {
        printf("mkdir: no free clusters\n");
        return;
    }

    size_t cluster_size =
        (size_t)nav->bytes_per_sector * nav->sectors_per_cluster;
    unsigned char *cluster_data = calloc(cluster_size, 1);
    if (cluster_data == NULL) {
        printf("mkdir: not enough memory\n");
        return;
    }

    memset(cluster_data, ' ', 11);
    cluster_data[0] = '.';
    cluster_data[11] = 0x10;
    set_entry_cluster(cluster_data, new_cluster);

    memset(cluster_data + 32, ' ', 11);
    cluster_data[32] = '.';
    cluster_data[33] = '.';
    cluster_data[43] = 0x10;
    set_entry_cluster(cluster_data + 32,
                      nav->current_cluster == nav->root_cluster ? 0 : nav->current_cluster);

    long cluster_offset = (long)cluster_to_sector(nav, new_cluster) *
                          nav->bytes_per_sector;
    int cluster_written =
        fseek(fp, cluster_offset, SEEK_SET) == 0 &&
        fwrite(cluster_data, 1, cluster_size, fp) == cluster_size &&
        fflush(fp) == 0;
    free(cluster_data);
    if (!cluster_written || !set_fat_entry(fp, nav, new_cluster, FAT_EOC)) {
        printf("mkdir: error writing directory data\n");
        return;
    }

    memset(entry, ' ', 11);
    for (size_t i = 0; dirname[i] != '\0'; i++) {
        entry[i] = (unsigned char)toupper((unsigned char)dirname[i]);
    }
    entry[11] = 0x10;
    set_entry_cluster(entry, new_cluster);

    if (fseek(fp, entry_offset, SEEK_SET) != 0 ||
        fwrite(entry, 1, sizeof(entry), fp) != sizeof(entry) ||
        fflush(fp) != 0) {
        printf("mkdir: error writing directory entry\n");
    }
}

void creat_cmd(FILE *fp, Navigation *nav, const char *filename) {
    unsigned char existing[32];
    unsigned char entry[32] = {0};
    long entry_offset;

    if (!valid_short_name(filename)) {
        printf("creat: invalid filename (use 1-8 characters, no extension)\n");
        return;
    }

    int found = find_entry(fp, nav, nav->current_cluster, filename, existing, NULL);
    if (found == 1) {
        printf("creat: %s already exists\n", filename);
        return;
    }
    if (found < 0) {
        printf("creat: error reading directory\n");
        return;
    }

    int available = find_free_entry(fp, nav, nav->current_cluster,
                                    &entry_offset, 1);
    if (available == 0) {
        printf("creat: current directory is full\n");
        return;
    }
    if (available < 0) {
        printf("creat: error reading directory\n");
        return;
    }

    memset(entry, ' ', 11);
    for (size_t i = 0; filename[i] != '\0'; i++) {
        entry[i] = (unsigned char)toupper((unsigned char)filename[i]);
    }
    entry[11] = 0x20;

    if (fseek(fp, entry_offset, SEEK_SET) != 0 ||
        fwrite(entry, 1, sizeof(entry), fp) != sizeof(entry) ||
        fflush(fp) != 0) {
        printf("creat: error writing directory entry\n");
    }
}
