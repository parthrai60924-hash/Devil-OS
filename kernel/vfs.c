#include <stdint.h>
#include "vfs.h"
#include "ata.h"
#include "block_device.h"
#include "gui.h"

#define VFS_MAX_NODES VFS_DIRECTORY_LIMIT
#define VFS_NAME_SIZE VFS_ENTRY_NAME_CAPACITY
#define VFS_CONTENT_SIZE 256
#define VFS_INPUT_SIZE 64

typedef struct {
    int used;
    int directory;
    int parent;
    char name[VFS_NAME_SIZE];
    char content[VFS_CONTENT_SIZE];
} vfs_node_t;

static vfs_node_t nodes[VFS_MAX_NODES];
static int current_directory;


#define FS_SLOT_SECTORS 40U
#define FS_TOTAL_SECTORS 80U
#define FS_MAGIC 0x44564653U
#define FS_VERSION 1U

static int fs_active_slot = -1;
static uint32_t fs_generation = 0;

static uint8_t fs_payload[sizeof(nodes)];
static uint8_t fs_best_payload[sizeof(nodes)];

static void fs_copy_bytes(uint8_t *dst, const uint8_t *src, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++)
        dst[i] = src[i];
}

static uint32_t fs_checksum(const uint8_t *data, uint32_t size)
{
    uint32_t hash = 2166136261U;

    for (uint32_t i = 0; i < size; i++) {
        hash ^= data[i];
        hash *= 16777619U;
    }

    return hash;
}

static uint32_t fs_sector_base(int slot)
{
    return block_device_capacity() - FS_TOTAL_SECTORS
         + ((uint32_t)slot * FS_SLOT_SECTORS);
}

static int text_equal(const char *a, const char *b);

static int fs_bounded_name_equal(const char *a,const char *b) {
    for(unsigned i=0;i<VFS_NAME_SIZE;i++) { if(a[i]!=b[i])return 0; if(!a[i])return 1; } return 0;
}

static int fs_read_slot(int slot, uint32_t *generation)
{
    if (!block_device_present() ||
        block_device_capacity() < FS_TOTAL_SECTORS)
        return 0;

    uint16_t sector[256];

    uint32_t base = fs_sector_base(slot);

    if (!block_device_read(base, sector))
        return 0;

    uint32_t *header = (uint32_t *)sector;

    if (header[0] != FS_MAGIC ||
        header[1] != FS_VERSION ||
        header[3] != sizeof(nodes))
        return 0;

    uint32_t stored_generation = header[2];
    uint32_t stored_checksum = header[4];

    uint32_t sectors =
        (sizeof(nodes) + 511U) / 512U;

    uint32_t copied = 0;

    for (uint32_t i = 0; i < sectors; i++) {
        if (!block_device_read(base + 1U + i, sector))
            return 0;

        uint32_t remaining = sizeof(nodes) - copied;
        uint32_t amount = remaining < 512U ? remaining : 512U;

        fs_copy_bytes(
            fs_payload + copied,
            (const uint8_t *)sector,
            amount
        );

        copied += amount;
    }

    if (fs_checksum(fs_payload, sizeof(nodes)) != stored_checksum)
        return 0;

    vfs_node_t *loaded = (vfs_node_t *)fs_payload;

    if (!loaded[0].used || !loaded[0].directory)
        return 0;

    if (loaded[0].parent != -1 ||
        loaded[0].name[0] != '/' ||
        loaded[0].name[1] != '\0')
        return 0;

    for (uint32_t i = 1; i < VFS_MAX_NODES; i++) {
        if (loaded[i].used != 0 && loaded[i].used != 1) return 0;
        if (!loaded[i].used)
            continue;

        if (loaded[i].directory != 0 &&
            loaded[i].directory != 1)
            return 0;

        if (loaded[i].parent < 0 ||
            loaded[i].parent >= VFS_MAX_NODES ||
            !loaded[loaded[i].parent].used ||
            !loaded[loaded[i].parent].directory)
            return 0;

        int name_terminated = 0;
        int content_terminated = 0;

        for (uint32_t j = 0; j < VFS_NAME_SIZE; j++) {
            if (loaded[i].name[j] == '\0') {
                name_terminated = 1;
                break;
            }
        }

        for (uint32_t j = 0; j < VFS_CONTENT_SIZE; j++) {
            if (loaded[i].content[j] == '\0') {
                content_terminated = 1;
                break;
            }
        }

        if (!name_terminated || !content_terminated ||
            loaded[i].name[0] == '\0')
            return 0;

        if (text_equal(loaded[i].name, ".") ||
            text_equal(loaded[i].name, "..") ||
            text_equal(loaded[i].name, "/"))
            return 0;

        int parent=loaded[i].parent;
        for(unsigned depth=0;parent!=0;depth++) {
            if(depth>=VFS_MAX_NODES || parent<0 || parent>=VFS_MAX_NODES || !loaded[parent].used || !loaded[parent].directory) return 0;
            parent=loaded[parent].parent;
        }
        for (uint32_t j = i + 1; j < VFS_MAX_NODES; j++) {
            if (loaded[j].used &&
                loaded[j].parent == loaded[i].parent &&
                fs_bounded_name_equal(loaded[j].name, loaded[i].name))
                return 0;
        }
    }

    *generation = stored_generation;

    return 1;
}

static void fs_load_disk(void)
{
    int found = 0;
    uint32_t best_generation = 0;

    fs_active_slot = -1;
    fs_generation = 0;

    for (int slot = 0; slot < 2; slot++) {
        uint32_t generation = 0;

        if (!fs_read_slot(slot, &generation))
            continue;

        if (!found || generation > best_generation) {
            fs_copy_bytes(
                fs_best_payload,
                fs_payload,
                sizeof(nodes)
            );

            best_generation = generation;
            fs_active_slot = slot;
            found = 1;
        }
    }

    if (found) {
        fs_copy_bytes(
            (uint8_t *)nodes,
            fs_best_payload,
            sizeof(nodes)
        );

        fs_generation = best_generation;
        current_directory = 0;

        gui_console_add_line(block_device_read_only() ? "FILESYSTEM: READ-ONLY SNAPSHOT LOADED" : "FILESYSTEM: DISK DATA LOADED");
    } else {
        gui_console_add_line(block_device_read_only() ? "FILESYSTEM: NO VALID SNAPSHOT - MEMORY ONLY" : "FILESYSTEM: NEW DISK STORAGE");
    }
}

static int vfs_save_disk(void)
{
    if (block_device_read_only()) return 0;
    if (!block_device_present() ||
        block_device_capacity() < FS_TOTAL_SECTORS)
        return 0;

    fs_copy_bytes(
        fs_payload,
        (const uint8_t *)nodes,
        sizeof(nodes)
    );

    int target_slot = fs_active_slot == 0 ? 1 : 0;

    uint32_t base = fs_sector_base(target_slot);

    uint32_t sectors =
        (sizeof(nodes) + 511U) / 512U;

    uint16_t sector[256];
    uint32_t copied = 0;

    for (uint32_t i = 0; i < sectors; i++) {
        uint8_t *bytes = (uint8_t *)sector;

        for (uint32_t j = 0; j < 512U; j++)
            bytes[j] = 0;

        uint32_t remaining = sizeof(nodes) - copied;
        uint32_t amount = remaining < 512U ? remaining : 512U;

        fs_copy_bytes(bytes, fs_payload + copied, amount);

        if (!block_device_write(base + 1U + i, sector))
            return 0;

        copied += amount;
    }

    for (uint32_t i = 0; i < 256U; i++)
        sector[i] = 0;

    uint32_t *header = (uint32_t *)sector;

    header[0] = FS_MAGIC;
    header[1] = FS_VERSION;
    header[2] = fs_generation + 1U;
    header[3] = sizeof(nodes);
    header[4] = fs_checksum(fs_payload, sizeof(nodes));

    if (!block_device_write(base, sector))
        return 0;

    fs_generation++;
    fs_active_slot = target_slot;

    return 1;
}


static void text_copy(char *dst, const char *src, uint32_t max)
{
    uint32_t i = 0;

    if (!src) {
        dst[0] = '\0';
        return;
    }

    while (src[i] && i < max - 1) {
        dst[i] = src[i];
        i++;
    }

    dst[i] = '\0';
}

static int text_equal(const char *a, const char *b)
{
    uint32_t i = 0;

    while (a[i] && b[i]) {
        if (a[i] != b[i])
            return 0;
        i++;
    }

    return a[i] == '\0' && b[i] == '\0';
}

static void text_append(char *dst, const char *src, uint32_t max)
{
    uint32_t i = 0;

    while (dst[i] && i < max - 1)
        i++;

    uint32_t j = 0;

    while (src[j] && i < max - 1)
        dst[i++] = src[j++];

    dst[i] = '\0';
}

static int find_child(int parent, const char *name)
{
    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (nodes[i].used &&
            nodes[i].parent == parent &&
            text_equal(nodes[i].name, name))
            return i;
    }

    return -1;
}

static int create_node(int parent, const char *name, int directory)
{
    if (parent < 0 || parent >= VFS_MAX_NODES ||
        !nodes[parent].used || !nodes[parent].directory)
        return -1;

    if (!name || name[0] == '\0' ||
        text_equal(name, ".") || text_equal(name, "..") ||
        text_equal(name, "/"))
        return -1;

    if (find_child(parent, name) >= 0)
        return -1;

    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (!nodes[i].used) {
            nodes[i].used = 1;
            nodes[i].directory = directory;
            nodes[i].parent = parent;
            text_copy(nodes[i].name, name, VFS_NAME_SIZE);
            nodes[i].content[0] = '\0';
            return i;
        }
    }

    return -1;
}

static int resolve_directory(const char *path)
{
    if (!path || path[0] == '\0' || text_equal(path, "."))
        return current_directory;

    if (text_equal(path, "/"))
        return 0;

    if (text_equal(path, ".."))
        return nodes[current_directory].parent >= 0
            ? nodes[current_directory].parent : 0;

    int absolute = path[0] == '/';
    const char *name = absolute ? path + 1 : path;

    if (name[0] == '\0')
        return 0;

    int parent = absolute ? 0 : current_directory;
    int child = find_child(parent, name);

    if (child < 0 || !nodes[child].directory)
        return -1;

    return child;
}

static void show_directory(void)
{
    int found = 0;

    gui_console_add_line("DIRECTORY CONTENTS:");

    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (!nodes[i].used ||
            nodes[i].parent != current_directory)
            continue;

        char output[VFS_NAME_SIZE + 2];
        text_copy(output, nodes[i].name, sizeof(output));

        if (nodes[i].directory)
            text_append(output, "/", sizeof(output));

        gui_console_add_line(output);
        found = 1;
    }

    if (!found)
        gui_console_add_line("EMPTY DIRECTORY");
}

static void show_path(void)
{
    char parts[VFS_MAX_NODES][VFS_NAME_SIZE];
    char output[128] = "/";
    int count = 0;
    int node = current_directory;

    while (node > 0 && count < VFS_MAX_NODES) {
        text_copy(parts[count++], nodes[node].name, VFS_NAME_SIZE);
        node = nodes[node].parent;
    }

    while (count > 0) {
        text_append(output, parts[--count], sizeof(output));

        if (count > 0)
            text_append(output, "/", sizeof(output));
    }

    gui_console_add_line(output);
}

static int next_argument(char **cursor, char *output, uint32_t max)
{
    char *p = *cursor;

    while (*p == ' ')
        p++;

    if (*p == '\0') {
        *cursor = p;
        output[0] = '\0';
        return 0;
    }

    uint32_t i = 0;

    while (*p && *p != ' ' && i < max - 1)
        output[i++] = *p++;

    output[i] = '\0';

    while (*p && *p != ' ')
        p++;

    *cursor = p;
    return 1;
}


#define ALPHA18_ADVANCED_FILESYSTEM 1

static uint32_t vfs_string_length(const char *text)
{
    uint32_t length = 0;
    while (text[length])
        length++;
    return length;
}

static int vfs_valid_name(const char *name)
{
    if (!name || !name[0] ||
        text_equal(name, ".") ||
        text_equal(name, "..") ||
        text_equal(name, "/"))
        return 0;

    if (vfs_string_length(name) >= VFS_NAME_SIZE)
        return 0;

    for (uint32_t i = 0; name[i]; i++) {
        if (name[i] == '/')
            return 0;
    }

    return 1;
}

static int resolve_node_path(const char *path)
{
    if (!path || !path[0])
        return current_directory;

    int node = path[0] == '/' ? 0 : current_directory;
    const char *p = path;

    while (*p == '/')
        p++;

    while (*p) {
        char part[VFS_NAME_SIZE];
        uint32_t length = 0;

        while (*p && *p != '/') {
            if (length >= VFS_NAME_SIZE - 1)
                return -1;
            part[length++] = *p++;
        }

        part[length] = '\0';

        while (*p == '/')
            p++;

        if (text_equal(part, "."))
            continue;

        if (text_equal(part, "..")) {
            if (node > 0)
                node = nodes[node].parent;
            continue;
        }

        if (!part[0] || node < 0 ||
            node >= VFS_MAX_NODES ||
            !nodes[node].used ||
            !nodes[node].directory)
            return -1;

        node = find_child(node, part);

        if (node < 0)
            return -1;
    }

    return node;
}

static int resolve_parent_path(
    const char *path,
    int *parent_out,
    char *name_out)
{
    if (!path || !path[0])
        return 0;

    uint32_t length = vfs_string_length(path);

    if (length >= 64 || path[length - 1] == '/')
        return 0;

    char temporary[64];
    text_copy(temporary, path, sizeof(temporary));

    int slash = -1;

    for (uint32_t i = 0; temporary[i]; i++) {
        if (temporary[i] == '/')
            slash = (int)i;
    }

    char *name = temporary;

    if (slash >= 0) {
        name = temporary + slash + 1;

        if (slash == 0) {
            *parent_out = 0;
        } else {
            temporary[slash] = '\0';
            int parent = resolve_node_path(temporary);

            if (parent < 0 || !nodes[parent].directory)
                return 0;

            *parent_out = parent;
        }
    } else {
        *parent_out = current_directory;
    }

    if (!vfs_valid_name(name))
        return 0;

    text_copy(name_out, name, VFS_NAME_SIZE);
    return 1;
}

static void command_edit_file(char *cursor, int append)
{
    char path[64];

    if (!next_argument(&cursor, path, sizeof(path))) {
        gui_console_add_line(append
            ? "USAGE: APPEND path content"
            : "USAGE: EDIT path content");
        return;
    }

    while (*cursor == ' ')
        cursor++;

    int node = resolve_node_path(path);

    if (node < 0 || nodes[node].directory) {
        gui_console_add_line("FILE NOT FOUND");
        return;
    }

    uint32_t old_length = append
        ? vfs_string_length(nodes[node].content) : 0;
    uint32_t new_length = vfs_string_length(cursor);

    if (old_length + new_length >= VFS_CONTENT_SIZE) {
        gui_console_add_line("ERROR: FILE CONTENT TOO LONG");
        return;
    }

    if (append)
        text_append(nodes[node].content, cursor, VFS_CONTENT_SIZE);
    else
        text_copy(nodes[node].content, cursor, VFS_CONTENT_SIZE);

    gui_console_add_line(append
        ? "TEXT APPENDED"
        : "FILE EDITED");

    if (!vfs_save_disk())
        gui_console_add_line("WARNING: DISK SAVE FAILED");
}

static void command_stat(const char *path)
{
    int node = resolve_node_path(path);

    if (node < 0) {
        gui_console_add_line("STAT: ITEM NOT FOUND");
        return;
    }

    gui_console_add_line("ITEM INFORMATION:");
    gui_console_add_line(nodes[node].directory
        ? "TYPE: DIRECTORY" : "TYPE: FILE");

    if (!nodes[node].directory) {
        char output[32] = "SIZE: ";
        char digits[12];
        uint32_t size = vfs_string_length(nodes[node].content);
        uint32_t count = 0;

        do {
            digits[count++] = (char)('0' + size % 10);
            size /= 10;
        } while (size && count < sizeof(digits));

        uint32_t position = 6;

        while (count > 0 && position < sizeof(output) - 1)
            output[position++] = digits[--count];

        output[position] = '\0';
        gui_console_add_line(output);
    }
}

static void command_copy(char *cursor)
{
    char source_path[64];
    char destination_path[64];

    if (!next_argument(&cursor, source_path, sizeof(source_path)) ||
        !next_argument(&cursor, destination_path, sizeof(destination_path))) {
        gui_console_add_line("USAGE: CP source destination");
        return;
    }

    int source_node = resolve_node_path(source_path);

    if (source_node < 0 || nodes[source_node].directory) {
        gui_console_add_line("CP: SOURCE FILE NOT FOUND");
        return;
    }

    int destination_parent;
    char destination_name[VFS_NAME_SIZE];

    if (!resolve_parent_path(destination_path,
                             &destination_parent,
                             destination_name)) {
        gui_console_add_line("CP: INVALID DESTINATION");
        return;
    }

    if (find_child(destination_parent, destination_name) >= 0) {
        gui_console_add_line("CP: DESTINATION EXISTS");
        return;
    }

    int destination_node = create_node(
        destination_parent, destination_name, 0);

    if (destination_node < 0) {
        gui_console_add_line("CP: FILESYSTEM FULL");
        return;
    }

    text_copy(nodes[destination_node].content,
              nodes[source_node].content,
              VFS_CONTENT_SIZE);

    gui_console_add_line("FILE COPIED");

    if (!vfs_save_disk())
        gui_console_add_line("WARNING: DISK SAVE FAILED");
}

static void command_move(char *cursor)
{
    char source_path[64];
    char destination_path[64];

    if (!next_argument(&cursor, source_path, sizeof(source_path)) ||
        !next_argument(&cursor, destination_path, sizeof(destination_path))) {
        gui_console_add_line("USAGE: MV source destination");
        return;
    }

    int source_node = resolve_node_path(source_path);

    if (source_node <= 0) {
        gui_console_add_line("MV: SOURCE NOT FOUND");
        return;
    }

    int destination_parent;
    char destination_name[VFS_NAME_SIZE];

    if (!resolve_parent_path(destination_path,
                             &destination_parent,
                             destination_name)) {
        gui_console_add_line("MV: INVALID DESTINATION");
        return;
    }

    int existing = find_child(destination_parent, destination_name);

    if (existing >= 0 && existing != source_node) {
        gui_console_add_line("MV: DESTINATION EXISTS");
        return;
    }

    if (nodes[source_node].directory) {
        int check = destination_parent;

        while (check >= 0) {
            if (check == source_node) {
                gui_console_add_line("MV: CANNOT MOVE INTO ITSELF");
                return;
            }

            check = nodes[check].parent;
        }
    }

    nodes[source_node].parent = destination_parent;
    text_copy(nodes[source_node].name,
              destination_name,
              VFS_NAME_SIZE);

    gui_console_add_line("ITEM MOVED");

    if (!vfs_save_disk())
        gui_console_add_line("WARNING: DISK SAVE FAILED");
}

static void command_rmdir(const char *path)
{
    int node = resolve_node_path(path);

    if (node <= 0 || !nodes[node].directory) {
        gui_console_add_line("RMDIR: DIRECTORY NOT FOUND");
        return;
    }

    for (int i = 1; i < VFS_MAX_NODES; i++) {
        if (nodes[i].used && nodes[i].parent == node) {
            gui_console_add_line("RMDIR: DIRECTORY NOT EMPTY");
            return;
        }
    }

    nodes[node].used = 0;
    nodes[node].name[0] = '\0';
    nodes[node].content[0] = '\0';
    nodes[node].parent = -1;

    gui_console_add_line("DIRECTORY REMOVED");

    if (!vfs_save_disk())
        gui_console_add_line("WARNING: DISK SAVE FAILED");
}


static void command_mkdir(const char *argument)
{
    if (create_node(current_directory, argument, 1) < 0)
        gui_console_add_line("MKDIR FAILED: INVALID NAME OR FULL");
    else {
        gui_console_add_line("DIRECTORY CREATED");

        if (!vfs_save_disk())
            gui_console_add_line("WARNING: DISK SAVE FAILED");
    }
}

static void command_touch(const char *argument)
{
    if (create_node(current_directory, argument, 0) < 0)
        gui_console_add_line("TOUCH FAILED: EXISTS OR INVALID");
    else {
        gui_console_add_line("FILE CREATED");

        if (!vfs_save_disk())
            gui_console_add_line("WARNING: DISK SAVE FAILED");
    }
}

static void command_cat(const char *argument)
{
    int node = find_child(current_directory, argument);

    if (node < 0) {
        gui_console_add_line("FILE NOT FOUND");
        return;
    }

    if (nodes[node].directory) {
        gui_console_add_line("CAT: NOT A FILE");
        return;
    }

    if (nodes[node].content[0] == '\0') {
        gui_console_add_line("FILE IS EMPTY");
        return;
    }

    gui_console_add_line(nodes[node].content);
}

static void command_write(char *cursor)
{
    char name[VFS_NAME_SIZE];

    if (!next_argument(&cursor, name, sizeof(name))) {
        gui_console_add_line("USAGE: WRITE filename content");
        return;
    }

    while (*cursor == ' ')
        cursor++;

    int node = find_child(current_directory, name);

    if (node < 0)
        node = create_node(current_directory, name, 0);

    if (node < 0 || nodes[node].directory) {
        gui_console_add_line("WRITE FAILED");
        return;
    }

    text_copy(nodes[node].content, cursor, VFS_CONTENT_SIZE);
    gui_console_add_line("FILE CONTENT SAVED");

    if (!vfs_save_disk())
        gui_console_add_line("WARNING: DISK SAVE FAILED");
}

static void command_remove(const char *name)
{
    int node = find_child(current_directory, name);

    if (node < 0) {
        gui_console_add_line("RM: ITEM NOT FOUND");
        return;
    }

    if (nodes[node].directory) {
        for (int i = 1; i < VFS_MAX_NODES; i++) {
            if (nodes[i].used && nodes[i].parent == node) {
                gui_console_add_line("RM: DIRECTORY NOT EMPTY");
                return;
            }
        }
    }

    nodes[node].used = 0;
    nodes[node].name[0] = '\0';
    nodes[node].content[0] = '\0';

    gui_console_add_line("ITEM REMOVED");

    if (!vfs_save_disk())
        gui_console_add_line("WARNING: DISK SAVE FAILED");
}


static void show_tree(void)
{
    int parent_stack[VFS_MAX_NODES];
    int next_stack[VFS_MAX_NODES];
    int depth_stack[VFS_MAX_NODES];
    int top = 0;
    int found = 0;

    gui_console_add_line("DIRECTORY TREE:");

    parent_stack[0] = current_directory;
    next_stack[0] = 1;
    depth_stack[0] = 0;

    while (top >= 0) {
        int child = -1;

        for (int i = next_stack[top]; i < VFS_MAX_NODES; i++) {
            next_stack[top] = i + 1;

            if (nodes[i].used &&
                nodes[i].parent == parent_stack[top]) {
                child = i;
                break;
            }
        }

        if (child < 0) {
            top--;
            continue;
        }

        found = 1;

        char output[96];
        uint32_t position = 0;

        for (int i = 0; i < depth_stack[top] * 2 && position < 90; i++)
            output[position++] = ' ';

        uint32_t j = 0;

        while (nodes[child].name[j] &&
               position < sizeof(output) - 2) {
            output[position++] = nodes[child].name[j++];
        }

        if (nodes[child].directory)
            output[position++] = '/';

        output[position] = '\0';
        gui_console_add_line(output);

        if (nodes[child].directory &&
            top < VFS_MAX_NODES - 1) {
            top++;
            parent_stack[top] = child;
            next_stack[top] = 1;
            depth_stack[top] = depth_stack[top - 1] + 1;
        }
    }

    if (!found)
        gui_console_add_line("EMPTY DIRECTORY");
}

void vfs_init(void)
{
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        nodes[i].used = 0;
        nodes[i].directory = 0;
        nodes[i].parent = -1;
        nodes[i].name[0] = '\0';
        nodes[i].content[0] = '\0';
    }

    nodes[0].used = 1;
    nodes[0].directory = 1;
    nodes[0].parent = -1;
    text_copy(nodes[0].name, "/", VFS_NAME_SIZE);

    current_directory = 0;

    fs_load_disk();
}

int vfs_execute(const char *input)
{
    char buffer[VFS_INPUT_SIZE];
    char *cursor;
    char argument[VFS_NAME_SIZE];

    text_copy(buffer, input, sizeof(buffer));
    cursor = buffer;

    if (!next_argument(&cursor, argument, sizeof(argument)))
        return 0;

    if (text_equal(argument, "TREE")) {
        show_tree();
        return 1;
    }

    if (text_equal(argument, "LS")) {
        show_directory();
        return 1;
    }

    if (text_equal(argument, "PWD")) {
        show_path();
        return 1;
    }

    if (text_equal(argument, "CD")) {
        if (!next_argument(&cursor, argument, sizeof(argument))) {
            gui_console_add_line("USAGE: CD directory");
            return 1;
        }

        int target = resolve_directory(argument);

        if (target < 0)
            gui_console_add_line("CD: DIRECTORY NOT FOUND");
        else {
            current_directory = target;
            gui_console_add_line("DIRECTORY CHANGED");
        }

        return 1;
    }

    if (text_equal(argument, "MKDIR")) {
        if (!next_argument(&cursor, argument, sizeof(argument)))
            gui_console_add_line("USAGE: MKDIR directory");
        else
            command_mkdir(argument);

        return 1;
    }

    if (text_equal(argument, "TOUCH")) {
        if (!next_argument(&cursor, argument, sizeof(argument)))
            gui_console_add_line("USAGE: TOUCH filename");
        else
            command_touch(argument);

        return 1;
    }

    if (text_equal(argument, "CAT")) {
        if (!next_argument(&cursor, argument, sizeof(argument)))
            gui_console_add_line("USAGE: CAT filename");
        else
            command_cat(argument);

        return 1;
    }

    if (text_equal(argument, "WRITE")) {
        command_write(cursor);
        return 1;
    }

    if (text_equal(argument, "RM")) {
        if (!next_argument(&cursor, argument, sizeof(argument)))
            gui_console_add_line("USAGE: RM filename");
        else
            command_remove(argument);

        return 1;
    }

    if (text_equal(argument, "APPEND")) {
        command_edit_file(cursor, 1);
        return 1;
    }

    if (text_equal(argument, "EDIT")) {
        command_edit_file(cursor, 0);
        return 1;
    }

    if (text_equal(argument, "STAT")) {
        char path[64];

        if (!next_argument(&cursor, path, sizeof(path)))
            gui_console_add_line("USAGE: STAT path");
        else
            command_stat(path);

        return 1;
    }

    if (text_equal(argument, "CP")) {
        command_copy(cursor);
        return 1;
    }

    if (text_equal(argument, "MV")) {
        command_move(cursor);
        return 1;
    }

    if (text_equal(argument, "RMDIR")) {
        char path[64];

        if (!next_argument(&cursor, path, sizeof(path)))
            gui_console_add_line("USAGE: RMDIR path");
        else
            command_rmdir(path);

        return 1;
    }

    return 0;
}


/*
 * GUI VFS API.
 * The existing dual-slot disk format is deliberately unchanged.
 */

int vfs_read_file(const char *path,
                  char *out,
                  uint32_t capacity,
                  uint32_t *length)
{
    if (!path || !out || capacity == 0)
        return 0;

    int node = resolve_node_path(path);

    if (node < 0 || nodes[node].directory)
        return 0;

    uint32_t n = 0;

    while (n < VFS_CONTENT_SIZE &&
           nodes[node].content[n] != '\0')
        n++;

    if (n + 1 > capacity)
        return 0;

    for (uint32_t i = 0; i < n; i++)
        out[i] = nodes[node].content[i];

    out[n] = '\0';

    if (length)
        *length = n;

    return 1;
}

int vfs_write_file(const char *path, const char *content)
{
    if (!path || !content || path[0] == '\0')
        return 0;

    uint32_t length = 0;

    while (content[length] != '\0') {
        if (length >= VFS_CONTENT_SIZE - 1)
            return 0;
        length++;
    }

    int node = resolve_node_path(path);
    int created = 0;

    if (node >= 0) {
        if (nodes[node].directory)
            return 0;
    } else {
        int parent = -1;
        char name[VFS_NAME_SIZE];

        if (!resolve_parent_path(path, &parent, name))
            return 0;

        node = create_node(parent, name, 0);

        if (node < 0)
            return 0;

        created = 1;
    }

    /*
     * Freestanding-safe node snapshot.
     * Volatile byte copies prevent compiler-generated memcpy calls.
     */
    uint8_t previous[sizeof(vfs_node_t)];
    volatile uint8_t *snapshot_out = previous;
    const volatile uint8_t *snapshot_in =
        (const volatile uint8_t *)&nodes[node];

    for (uint32_t i = 0; i < sizeof(vfs_node_t); i++)
        snapshot_out[i] = snapshot_in[i];

    for (uint32_t i = 0; i <= length; i++)
        nodes[node].content[i] = content[i];

    if (!vfs_save_disk()) {
        volatile uint8_t *restore_out =
            (volatile uint8_t *)&nodes[node];
        const volatile uint8_t *restore_in = previous;

        for (uint32_t i = 0; i < sizeof(vfs_node_t); i++)
            restore_out[i] = restore_in[i];

        if (created) {
            nodes[node].used = 0;
            nodes[node].directory = 0;
            nodes[node].parent = -1;
            nodes[node].name[0] = '\0';
            nodes[node].content[0] = '\0';
        }

        return 0;
    }

    return 1;
}

int vfs_is_directory(const char *path)
{
    int node = resolve_node_path(path);
    return node >= 0 && nodes[node].directory;
}

int vfs_directory_entry(const char *path, unsigned index, char *name,
                        unsigned capacity, int *directory)
{
    int parent = resolve_node_path(path);
    if (parent < 0 || !nodes[parent].directory || capacity < VFS_NAME_SIZE)
        return 0;

    for (int node = 1; node < VFS_MAX_NODES; node++) {
        if (!nodes[node].used || nodes[node].parent != parent)
            continue;
        if (index-- == 0) {
            text_copy(name, nodes[node].name, capacity);
            *directory = nodes[node].directory;
            return 1;
        }
    }

    return 0;
}

unsigned vfs_list_directory(const char *path, vfs_directory_item_t *items,
                            unsigned capacity)
{
    int parent = resolve_node_path(path);
    if (!items || parent < 0 || !nodes[parent].directory)
        return 0;

    unsigned count = 0;
    for (int node = 1; node < VFS_MAX_NODES && count < capacity; node++) {
        if (!nodes[node].used || nodes[node].parent != parent)
            continue;

        vfs_directory_item_t *item = &items[count++];
        text_copy(item->name, nodes[node].name, sizeof(item->name));
        item->directory = nodes[node].directory;
        item->size = 0;
        if (!item->directory)
            while (item->size < VFS_CONTENT_SIZE && nodes[node].content[item->size])
                item->size++;
    }

    return count;
}
