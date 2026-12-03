#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "fat_utils.h"

int valid_short_name(const char *name) {
    size_t length = strlen(name);

    if (length == 0 || length > 8) {
        return 0;
    }
    for (size_t i = 0; i < length; i++) {
        if (name[i] <= ' ' || strchr("\"*+,./:;<=>?[\\]|", name[i]) != NULL) {
            return 0;
        }
    }
    return 1;
}

uint32_t get_fat_entry(FILE *fp, const Navigation *nav, uint32_t cluster) {
    unsigned char entry[4];
    long offset = (long)nav->first_fat_sector * nav->bytes_per_sector +
                  (long)cluster * 4;

    if (fseek(fp, offset, SEEK_SET) != 0 ||
        fread(entry, 1, sizeof(entry), fp) != sizeof(entry)) {
        return FAT_READ_ERROR;
    }

    return ((uint32_t)entry[0] |
            (uint32_t)entry[1] << 8 |
            (uint32_t)entry[2] << 16 |
            (uint32_t)entry[3] << 24) & 0x0FFFFFFF;
}

void get_short_name(const unsigned char *entry, char name[13]) {
    int length = 0;

    for (int i = 0; i < 8 && entry[i] != ' '; i++) {
        name[length++] = entry[i];
    }
    if (entry[8] != ' ') {
        name[length++] = '.';
        for (int i = 8; i < 11 && entry[i] != ' '; i++) {
            name[length++] = entry[i];
        }
    }

    name[length] = '\0';
}

int names_match(const char *first, const char *second) {
    while (*first != '\0' && *second != '\0') {
        if (toupper((unsigned char)*first) != toupper((unsigned char)*second)) {
            return 0;
        }
        first++;
        second++;
    }

    return *first == *second;
}

int init_navigation(FILE *fp, Navigation *nav) {
    unsigned char boot[512];

    if (fseek(fp, 0, SEEK_SET) != 0) {
        return 0;
    }
    if (fread(boot, 1, sizeof(boot), fp) != sizeof(boot)) {
        return 0;
    }
    if (boot[510] != 0x55 || boot[511] != 0xAA) {
        return 0;
    }

    uint16_t reserved_sectors = *(uint16_t *)(boot + 14);

    nav->bytes_per_sector = *(uint16_t *)(boot + 11);
    nav->sectors_per_cluster = *(uint8_t *)(boot + 13);
    nav->number_of_fats = *(uint8_t *)(boot + 16);
    nav->total_sectors = *(uint32_t *)(boot + 32);
    nav->fat_size_in_sectors = *(uint32_t *)(boot + 36);
    nav->root_cluster = *(uint32_t *)(boot + 44);

    if ((nav->bytes_per_sector != 512 && nav->bytes_per_sector != 1024 &&
         nav->bytes_per_sector != 2048 && nav->bytes_per_sector != 4096) ||
        nav->sectors_per_cluster == 0 || nav->sectors_per_cluster > 128 ||
        (nav->sectors_per_cluster & (nav->sectors_per_cluster - 1)) != 0 ||
        reserved_sectors == 0 || nav->number_of_fats == 0 ||
        nav->fat_size_in_sectors == 0 || nav->total_sectors == 0 ||
        nav->root_cluster < 2) {
        return 0;
    }

    uint64_t first_data_sector = (uint64_t)reserved_sectors +
        (uint64_t)nav->number_of_fats * nav->fat_size_in_sectors;
    if (first_data_sector >= nav->total_sectors) {
        return 0;
    }
    uint64_t data_clusters =
        (nav->total_sectors - first_data_sector) / nav->sectors_per_cluster;
    uint64_t fat_entries =
        (uint64_t)nav->fat_size_in_sectors * nav->bytes_per_sector / 4;
    if (data_clusters == 0 || data_clusters > UINT32_MAX - 2 ||
        nav->root_cluster >= data_clusters + 2 ||
        fat_entries < data_clusters + 2) {
        return 0;
    }

    nav->cluster_size = (uint64_t)nav->bytes_per_sector * nav->sectors_per_cluster;
    nav->current_cluster = nav->root_cluster;
    nav->first_fat_sector = reserved_sectors;
    nav->first_data_sector = (uint32_t)first_data_sector;
    nav->data_clusters = (uint32_t)data_clusters;

    strcpy(nav->current_path, "/");
    return 1;
}

uint32_t entry_to_cluster(unsigned char entry[32]) {
    return ((uint32_t)entry[20] << 16) |
        ((uint32_t)entry[21] << 24) |
        ((uint32_t)entry[27] << 8) | entry[26];
}

uint32_t cluster_to_sector(const Navigation *nav, uint32_t cluster) {
    return nav->first_data_sector +
           (cluster - 2) * nav->sectors_per_cluster;
}

/* Byte position of the first byte of CLUSTER in the image. */
static long cluster_offset(const Navigation *nav, uint32_t cluster) {
    return (long)cluster_to_sector(nav, cluster) * nav->bytes_per_sector;
}

static int valid_cluster(const Navigation *nav, uint32_t cluster) {
    return cluster >= 2 && cluster < nav->data_clusters + 2;
}

int find_entry(FILE *fp, const Navigation *nav, uint32_t dir_cluster,
                      const char *name, unsigned char result[32],
                      long *entry_offset) {
    uint32_t cluster = dir_cluster;

    for (uint32_t count = 0; count < nav->data_clusters; count++) {
        long offset = cluster_offset(nav, cluster);
        if (fseek(fp, offset, SEEK_SET) != 0) {
            return -1;
        }

        for (size_t i = 0; i < nav->cluster_size / 32; i++) {
            unsigned char entry[32];
            char entry_name[13];

            if (fread(entry, 1, sizeof(entry), fp) != sizeof(entry)) {
                return -1;
            }
            if (entry[0] == 0) {
                return 0;
            }
            if (entry[0] == ENTRY_DELETED || entry[11] == ATTR_LONG_NAME ||
                (entry[11] & 0x08) != 0) {
                continue;
            }

            get_short_name(entry, entry_name);
            if (names_match(entry_name, name)) {
                memcpy(result, entry, sizeof(entry));
                if (entry_offset != NULL)
                    *entry_offset = offset + (long)(i * 32);
                return 1;
            }
        }

        uint32_t next_cluster = get_fat_entry(fp, nav, cluster);
        if (next_cluster == FAT_READ_ERROR) {
            return -1;
        }
        if (next_cluster >= FAT_EOC_MIN) {
            return 0;
        }
        if (!valid_cluster(nav, next_cluster)) {
            return -1;
        }
        cluster = next_cluster;
    }
    return -1;
}

int set_fat_entry(FILE *fp, const Navigation *nav, uint32_t cluster,
                  uint32_t value) {
    for (uint8_t fat = 0; fat < nav->number_of_fats; fat++) {
        unsigned char raw[4];
        long offset = (long)(nav->first_fat_sector +
                      fat * nav->fat_size_in_sectors) *
                      nav->bytes_per_sector + (long)cluster * 4;

        /* The top 4 bits are reserved and must be kept as they are. */
        if (fseek(fp, offset, SEEK_SET) != 0 ||
            fread(raw, 1, sizeof(raw), fp) != sizeof(raw)) {
            return 0;
        }
        uint32_t stored = (raw[3] & 0xF0u) << 24 | (value & FAT_EOC);
        raw[0] = (unsigned char)stored;
        raw[1] = (unsigned char)(stored >> 8);
        raw[2] = (unsigned char)(stored >> 16);
        raw[3] = (unsigned char)(stored >> 24);
        if (fseek(fp, offset, SEEK_SET) != 0 ||
            fwrite(raw, 1, sizeof(raw), fp) != sizeof(raw)) {
            return 0;
        }
    }
    return fflush(fp) == 0;
}

int allocate_cluster(FILE *fp, const Navigation *nav, uint32_t *cluster) {
    for (uint32_t c = 2; c < nav->data_clusters + 2; c++) {
        uint32_t entry = get_fat_entry(fp, nav, c);
        if (entry == FAT_READ_ERROR) {
            return 0;
        }
        if (entry != 0) {
            continue;
        }

        unsigned char *zeros = calloc(nav->cluster_size, 1);
        if (zeros == NULL) {
            return 0;
        }
        int ok = fseek(fp, cluster_offset(nav, c), SEEK_SET) == 0 &&
                 fwrite(zeros, 1, nav->cluster_size, fp) == nav->cluster_size;
        free(zeros);
        if (!ok || !set_fat_entry(fp, nav, c, FAT_EOC)) {
            return 0;
        }
        *cluster = c;
        return 1;
    }
    return 0;
}

uint32_t count_free_clusters(FILE *fp, const Navigation *nav, uint32_t limit) {
    uint32_t count = 0;

    for (uint32_t c = 2; c < nav->data_clusters + 2 && count < limit; c++) {
        uint32_t entry = get_fat_entry(fp, nav, c);
        if (entry == FAT_READ_ERROR) {
            return 0;
        }
        if (entry == 0) {
            count++;
        }
    }
    return count;
}

uint32_t next_or_extend(FILE *fp, const Navigation *nav, uint32_t cluster) {
    uint32_t next = get_fat_entry(fp, nav, cluster);
    if (next == FAT_READ_ERROR) {
        return 0;
    }

    if (next >= FAT_EOC_MIN) {
        if (!allocate_cluster(fp, nav, &next) ||
            !set_fat_entry(fp, nav, cluster, next)) {
            return 0;
        }
        return next;
    }
    return valid_cluster(nav, next) ? next : 0;
}

int free_cluster_chain(FILE *fp, const Navigation *nav, uint32_t first) {
    uint32_t cluster = first;

    /* A size-0 file has no clusters at all. */
    for (uint32_t count = 0; count < nav->data_clusters; count++) {
        if (!valid_cluster(nav, cluster)) {
            return 1;
        }
        uint32_t next = get_fat_entry(fp, nav, cluster);
        if (next == FAT_READ_ERROR) {
            return 0;
        }
        if (!set_fat_entry(fp, nav, cluster, 0)) {
            return 0;
        }
        if (next >= FAT_EOC_MIN) {
            return 1;
        }
        cluster = next;
    }
    return 0;
}

int find_free_entry(FILE *fp, const Navigation *nav, uint32_t dir_cluster,
                    long *slot_offset, int grow) {
    uint32_t cluster = dir_cluster;

    for (uint32_t count = 0; count < nav->data_clusters; count++) {
        long offset = cluster_offset(nav, cluster);
        if (fseek(fp, offset, SEEK_SET) != 0) {
            return -1;
        }

        for (size_t i = 0; i < nav->cluster_size / 32; i++) {
            unsigned char entry[32];
            if (fread(entry, 1, sizeof(entry), fp) != sizeof(entry)) {
                return -1;
            }
            if (entry[0] == 0 || entry[0] == ENTRY_DELETED) {
                *slot_offset = offset + (long)(i * 32);
                return 1;
            }
        }

        if (grow) {
            cluster = next_or_extend(fp, nav, cluster);
            if (cluster == 0) {
                return 0;
            }
        } else {
            uint32_t next = get_fat_entry(fp, nav, cluster);
            if (next == FAT_READ_ERROR) {
                return -1;
            }
            if (next >= FAT_EOC_MIN) {
                return 0;
            }
            if (!valid_cluster(nav, next)) {
                return -1;
            }
            cluster = next;
        }
    }
    return -1;
}

int erase_long_name(FILE *fp, const Navigation *nav, long entry_offset) {
    long data_start = (long)nav->first_data_sector * nav->bytes_per_sector;
    long cluster_start = entry_offset -
                         (entry_offset - data_start) % (long)nav->cluster_size;
    unsigned char deleted = ENTRY_DELETED;

    /* Long-name entries sit right before their short entry. We only look
     * inside the same cluster, which covers the normal case. */
    for (long pos = entry_offset - 32; pos >= cluster_start; pos -= 32) {
        unsigned char entry[32];
        if (fseek(fp, pos, SEEK_SET) != 0 ||
            fread(entry, 1, sizeof(entry), fp) != sizeof(entry)) {
            return 0;
        }
        if (entry[0] == ENTRY_DELETED || entry[11] != ATTR_LONG_NAME) {
            break;
        }
        if (fseek(fp, pos, SEEK_SET) != 0 ||
            fwrite(&deleted, 1, 1, fp) != 1) {
            return 0;
        }
    }
    return fflush(fp) == 0;
}

int delete_dir_entry(FILE *fp, const Navigation *nav, long entry_offset) {
    unsigned char deleted = ENTRY_DELETED;

    if (!erase_long_name(fp, nav, entry_offset)) {
        return 0;
    }
    return fseek(fp, entry_offset, SEEK_SET) == 0 &&
           fwrite(&deleted, 1, 1, fp) == 1 &&
           fflush(fp) == 0;
}

int write_dir_entry(FILE *fp, long entry_offset, const unsigned char entry[32]) {
    return fseek(fp, entry_offset, SEEK_SET) == 0 &&
           fwrite(entry, 1, 32, fp) == 32 &&
           fflush(fp) == 0;
}

uint32_t entry_dir_cluster(const Navigation *nav, unsigned char entry[32]) {
    uint32_t cluster = entry_to_cluster(entry);
    return cluster == 0 ? nav->root_cluster : cluster;
}

void set_entry_cluster(unsigned char entry[32], uint32_t cluster) {
    entry[20] = (unsigned char)(cluster >> 16);
    entry[21] = (unsigned char)(cluster >> 24);
    entry[26] = (unsigned char)cluster;
    entry[27] = (unsigned char)(cluster >> 8);
}

int find_open_file(const Navigation *nav, uint32_t dir_cluster,
                   const char *short_name) {
    for (int i = 0; i < nav->open_count; i++) {
        if (nav->open_files[i].dir_cluster == dir_cluster &&
            names_match(nav->open_files[i].filename, short_name)) {
            return i;
        }
    }
    return -1;
}

int has_open_file_in_dir(const Navigation *nav, uint32_t dir_cluster) {
    for (int i = 0; i < nav->open_count; i++) {
        if (nav->open_files[i].dir_cluster == dir_cluster) {
            return 1;
        }
    }
    return 0;
}
