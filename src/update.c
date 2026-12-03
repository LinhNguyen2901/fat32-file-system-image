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

    int found = find_entry(fp, nav, nav->current_cluster, filename,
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
        set_entry_cluster(entry, first_cluster);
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

/* Gives the entry at ENTRY_OFFSET the new name NEW_NAME. */
static void rename_entry(FILE *fp, const Navigation *nav, unsigned char entry[32],
                         long entry_offset, const char *new_name) {
    if (!valid_short_name(new_name)) {
        printf("mv: invalid name %s (use 1-8 characters)\n", new_name);
        return;
    }

    memset(entry, ' ', 11);
    for (size_t i = 0; new_name[i] != '\0'; i++) {
        entry[i] = (unsigned char)toupper((unsigned char)new_name[i]);
    }
    /* The old long name would no longer match, so drop it. */
    if (!erase_long_name(fp, nav, entry_offset) ||
        !write_dir_entry(fp, entry_offset, entry)) {
        printf("mv: error writing directory entry\n");
    }
}

/* Points the ".." entry of directory DIR_CLUSTER at NEW_PARENT. */
static int update_parent_link(FILE *fp, const Navigation *nav,
                              uint32_t dir_cluster, uint32_t new_parent) {
    unsigned char dotdot[32];
    long offset = (long)cluster_to_sector(nav, dir_cluster) *
                  nav->bytes_per_sector + 32;

    if (fseek(fp, offset, SEEK_SET) != 0 ||
        fread(dotdot, 1, sizeof(dotdot), fp) != sizeof(dotdot)) {
        return 0;
    }
    if (dotdot[0] != '.' || dotdot[1] != '.') {
        return 1;
    }
    /* FAT32 stores 0 in ".." when the parent is the root directory. */
    set_entry_cluster(dotdot, new_parent == nav->root_cluster ? 0 : new_parent);
    return write_dir_entry(fp, offset, dotdot);
}

/* Moves the entry at SRC_OFFSET into the directory TARGET_CLUSTER. */
static void move_entry(FILE *fp, const Navigation *nav, unsigned char entry[32],
                       long src_offset, const char *src_name,
                       uint32_t target_cluster) {
    unsigned char existing[32];
    long existing_offset;
    long slot_offset;

    int clash = find_entry(fp, nav, target_cluster, src_name,
                                  existing, &existing_offset);
    if (clash < 0) {
        printf("mv: error reading target directory\n");
        return;
    }
    if (clash == 1) {
        printf("mv: %s already exists in the target directory\n", src_name);
        return;
    }
    int available = find_free_entry(fp, nav, target_cluster, &slot_offset, 1);
    if (available == 0) {
        printf("mv: current directory is full\n");
        return;
    }
    if (available < 0) {
        printf("mv: error reading directory\n");
        return;
    }


    if (!write_dir_entry(fp, slot_offset, entry) ||
        !delete_dir_entry(fp, nav, src_offset)) {
        printf("mv: error writing directory entry\n");
        return;
    }
    if ((entry[11] & ATTR_DIRECTORY) != 0 &&
        !update_parent_link(fp, nav, entry_dir_cluster(nav, entry),
                            target_cluster)) {
        printf("mv: error updating ..\n");
    }
}

void mv_cmd(FILE *fp, Navigation *nav, const char *src, const char *dest) {
    unsigned char entry[32];
    unsigned char dest_entry[32];
    long src_offset;
    long dest_offset;
    char src_name[13];

    if (strcmp(src, ".") == 0 || strcmp(src, "..") == 0) {
        printf("mv: cannot move %s\n", src);
        return;
    }

    int found = find_entry(fp, nav, nav->current_cluster, src,
                                  entry, &src_offset);
    if (found < 0) {
        printf("mv: error reading directory\n");
        return;
    }
    if (found == 0) {
        printf("mv: %s doesn't exist\n", src);
        return;
    }

    get_short_name(entry, src_name);
    int is_dir = (entry[11] & ATTR_DIRECTORY) != 0;
    if (!is_dir && find_open_file(nav, nav->current_cluster, src_name) >= 0) {
        printf("mv: %s must be closed first\n", src);
        return;
    }
    if (is_dir) {
        char dir_path[sizeof(nav->current_path) + sizeof(src_name) + 1];
        snprintf(dir_path, sizeof(dir_path), "%s%s%s", nav->current_path,
                 strcmp(nav->current_path, "/") == 0 ? "" : "/", src_name);
        size_t length = strlen(dir_path);
        for (int i = 0; i < nav->open_count; i++) {
            const char *path = nav->open_files[i].path;
            size_t j = 0;
            while (j < length && path[j] &&
                   toupper((unsigned char)path[j]) == toupper((unsigned char)dir_path[j]))
                j++;
            if (j == length && (path[j] == '/' || path[j] == '\0')) {
                printf("mv: close the files opened in %s first\n", src);
                return;
            }
        }
    }

    if (strcmp(dest, ".") == 0) {
        printf("mv: %s is already in this directory\n", src);
        return;
    }
    if (strcmp(dest, "..") == 0 && nav->current_cluster == nav->root_cluster) {
        printf("mv: the root directory has no parent\n");
        return;
    }

    found = find_entry(fp, nav, nav->current_cluster, dest,
                              dest_entry, &dest_offset);
    if (found < 0) {
        printf("mv: error reading directory\n");
        return;
    }
    if (found == 0) {
        rename_entry(fp, nav, entry, src_offset, dest);
        return;
    }
    if (dest_offset == src_offset) {
        printf("mv: %s and %s are the same\n", src, dest);
        return;
    }
    if ((dest_entry[11] & ATTR_DIRECTORY) == 0) {
        printf("mv: %s is a file\n", dest);
        return;
    }
    move_entry(fp, nav, entry, src_offset, src_name,
               entry_dir_cluster(nav, dest_entry));
}
