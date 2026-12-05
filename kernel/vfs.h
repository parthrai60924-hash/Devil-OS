#ifndef DEVIL_VFS_H
#define DEVIL_VFS_H

#include <stdint.h>

void vfs_init(void);
int vfs_execute(const char *input);


/* GUI file access. Returns 1 on success, 0 on failure. */
int vfs_read_file(const char *path, char *out,
                  uint32_t capacity, uint32_t *length);
int vfs_write_file(const char *path, const char *content);

/* Resolve a directory and enumerate its live children without changing the shell path. */
int vfs_is_directory(const char *path);
int vfs_directory_entry(const char *path, unsigned index, char *name,
                        unsigned capacity, int *directory);

enum { VFS_DIRECTORY_LIMIT = 64, VFS_ENTRY_NAME_CAPACITY = 24 };

typedef struct {
    char name[VFS_ENTRY_NAME_CAPACITY];
    unsigned size;
    int directory;
} vfs_directory_item_t;

unsigned vfs_list_directory(const char *path, vfs_directory_item_t *items,
                            unsigned capacity);

#endif
