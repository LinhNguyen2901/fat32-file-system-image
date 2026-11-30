#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "fat_utils.h"

static int can_write_mode(const char *mode) {
    return strcmp(mode, "-w") == 0 ||
           strcmp(mode, "-rw") == 0 ||
           strcmp(mode, "-wr") == 0;
}

/* Number of clusters needed to hold SIZE bytes. */
static uint32_t clusters_for(const Navigation *nav, uint64_t size) {
    return (uint32_t)((size + nav->cluster_size - 1) / nav->cluster_size);
}

/* Writes LENGTH bytes of DATA starting at byte OFFSET of the cluster chain
 * that begins at FIRST_CLUSTER, growing the chain when needed. */
static int write_to_chain(FILE *fp, const Navigation *nav,
                          uint32_t first_cluster, uint32_t offset,
                          const char *data, uint32_t length) {
    uint32_t cluster = first_cluster;
    uint32_t pos = offset;

    /* Walk to the cluster that holds OFFSET. */
    while (pos >= nav->cluster_size) {
        cluster = next_or_extend(fp, nav, cluster);
        if (cluster == 0) {
            return 0;
        }
        pos -= (uint32_t)nav->cluster_size;
    }

    uint32_t written = 0;
    while (written < length) {
        uint32_t room = (uint32_t)nav->cluster_size - pos;
        uint32_t chunk = length - written < room ? length - written : room;
        long disk_offset = (long)cluster_to_sector(nav, cluster) *
                           nav->bytes_per_sector + pos;

        if (fseek(fp, disk_offset, SEEK_SET) != 0 ||
            fwrite(data + written, 1, chunk, fp) != chunk) {
            return 0;
        }
        written += chunk;
        pos = 0;

        if (written < length) {
            cluster = next_or_extend(fp, nav, cluster);
            if (cluster == 0) {
                return 0;
            }
        }
    }
    return fflush(fp) == 0;
}

void write_cmd(FILE *fp, Navigation *nav, const char *filename, const char *data) {
    unsigned char entry[32];
    long entry_offset;
    char short_name[13];

    int found = find_entry_in_dir(fp, nav, nav->current_cluster, filename,
                                  entry, &entry_offset);
    if (found < 0) {
        printf("write: error reading directory\n");
        return;
    }
    if (found == 0) {
        printf("write: %s doesn't exist\n", filename);
        return;
    }
    if ((entry[11] & ATTR_DIRECTORY) != 0) {
        printf("write: %s is a directory\n", filename);
        return;
    }

    get_short_name(entry, short_name);
    int index = find_open_file(nav, nav->current_cluster, short_name);
    if (index < 0) {
        printf("write: %s isn't open\n", filename);
        return;
    }
    OpenFile *file = &nav->open_files[index];
    if (!can_write_mode(file->mode)) {
        printf("write: %s is not opened for writing\n", filename);
        return;
    }

    uint32_t length = (uint32_t)strlen(data);
    if (length == 0) {
        return;
    }
    uint64_t end = (uint64_t)file->offset + length;
    if (end > 0xFFFFFFFFu) {
        printf("write: file would exceed the FAT32 size limit\n");
        return;
    }

    /* Make sure the whole write fits before touching the image, so a
     * failed write never leaves a half-written file behind. */
    uint32_t first_cluster = entry_to_cluster(entry);
    uint32_t have = first_cluster == 0 ? 0 : clusters_for(nav, file->size);
    if (have == 0 && first_cluster != 0) {
        have = 1;
    }
    uint32_t need = clusters_for(nav, end);
    if (need > have && count_free_clusters(fp, nav, need - have) < need - have) {
        printf("write: not enough free space\n");
        return;
    }

    /* A file made by creat has no clusters yet. */
    if (first_cluster == 0) {
        if (!allocate_cluster(fp, nav, &first_cluster)) {
            printf("write: no free clusters\n");
            return;
        }
        store_entry_cluster(entry, first_cluster);
        file->first_cluster = first_cluster;
    }

    if (!write_to_chain(fp, nav, first_cluster, file->offset, data, length)) {
        printf("write: error writing file data\n");
        return;
    }

    file->offset = (uint32_t)end;
    if (file->offset > file->size) {
        file->size = file->offset;
    }
    entry[28] = (unsigned char)file->size;
    entry[29] = (unsigned char)(file->size >> 8);
    entry[30] = (unsigned char)(file->size >> 16);
    entry[31] = (unsigned char)(file->size >> 24);
    if (!write_dir_entry(fp, entry_offset, entry)) {
        printf("write: error updating directory entry\n");
    }
}
