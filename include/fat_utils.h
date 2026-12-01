#ifndef FAT_UTILS_H
#define FAT_UTILS_H

#include <stdio.h>
#include <stdint.h>
#include "navigation.h"

#define FAT_EOC 0x0FFFFFFF      /* value written to mark end of a cluster chain */
#define FAT_EOC_MIN 0x0FFFFFF8  /* any FAT value >= this is end of chain */
#define ATTR_DIRECTORY 0x10
#define ATTR_LONG_NAME 0x0F
#define ENTRY_DELETED 0xE5

/* 1-8 characters, no spaces or FAT-reserved symbols. */
int valid_short_name(const char *name);

/* Looks up NAME in the directory starting at DIR_CLUSTER.
 * Copies the 32-byte entry into RESULT and its byte position in the image
 * into ENTRY_OFFSET. Returns 1 if found, 0 if missing, -1 on read error. */
int find_entry_in_dir(FILE *fp, const Navigation *nav, uint32_t dir_cluster,
                      const char *name, unsigned char result[32],
                      long *entry_offset);

/* Writes VALUE into the FAT entry of CLUSTER in every FAT copy. */
int set_fat_entry(FILE *fp, const Navigation *nav, uint32_t cluster,
                  uint32_t value);

/* Finds a free cluster, marks it end-of-chain and zeroes its data. */
int allocate_cluster(FILE *fp, const Navigation *nav, uint32_t *cluster);

/* Counts free clusters, stopping early once LIMIT is reached. */
uint32_t count_free_clusters(FILE *fp, const Navigation *nav, uint32_t limit);

/* Returns the cluster after CLUSTER, allocating and linking a new one when
 * CLUSTER is the last in its chain. Returns 0 on failure. */
uint32_t next_or_extend(FILE *fp, const Navigation *nav, uint32_t cluster);

/* Marks every cluster in the chain starting at FIRST as free. */
int free_cluster_chain(FILE *fp, const Navigation *nav, uint32_t first);

/* Finds an unused 32-byte entry in a directory, growing it if it is full. */
int find_free_entry(FILE *fp, const Navigation *nav, uint32_t dir_cluster,
                   long *slot_offset);

/* Marks long-name entries directly before ENTRY_OFFSET as deleted. */
int erase_long_name(FILE *fp, const Navigation *nav, long entry_offset);

/* Marks the entry at ENTRY_OFFSET (and its long-name entries) as deleted. */
int delete_dir_entry(FILE *fp, const Navigation *nav, long entry_offset);

/* Writes a 32-byte directory entry at ENTRY_OFFSET. */
int write_dir_entry(FILE *fp, long entry_offset, const unsigned char entry[32]);

/* Turns the cluster stored in a directory entry into a usable cluster
 * (a stored 0 means the root directory). */
uint32_t entry_dir_cluster(const Navigation *nav, unsigned char entry[32]);

/* Stores CLUSTER in the high/low cluster fields of ENTRY. */
void set_entry_cluster(unsigned char entry[32], uint32_t cluster);

/* Returns the index of the open file SHORT_NAME in DIR_CLUSTER, or -1. */
int find_open_file(const Navigation *nav, uint32_t dir_cluster,
                   const char *short_name);

/* Returns 1 if any open file lives directly inside DIR_CLUSTER. */
int has_open_file_in_dir(const Navigation *nav, uint32_t dir_cluster);

#endif
