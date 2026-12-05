#include <stdint.h>
#include "vfs.h"
#include "gui.h"

#define VFS_MAX_NODES 64
#define VFS_NAME_SIZE 24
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

static void command_mkdir(const char *argument)
{
    if (create_node(current_directory, argument, 1) < 0)
        gui_console_add_line("MKDIR FAILED: INVALID NAME OR FULL");
    else
        gui_console_add_line("DIRECTORY CREATED");
}

static void command_touch(const char *argument)
{
    if (create_node(current_directory, argument, 0) < 0)
        gui_console_add_line("TOUCH FAILED: EXISTS OR INVALID");
    else
        gui_console_add_line("FILE CREATED");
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

    return 0;
}
