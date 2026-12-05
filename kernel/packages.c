#include <stdint.h>

#include "packages.h"
#include "ata.h"
#include "gui.h"

#define PACKAGE_NAME_SIZE 64

typedef struct {
    const char *extension;
    const char *platform;
    const char *description;
    const char *execution_status;
} package_type_t;

static const package_type_t package_types[] = {
    { "devil",    "DEVIL OS",  "Native DEVIL package",       "NATIVE PACKAGE STORAGE; EXECUTION LOADER PLANNED" },
    { "exe",      "Windows",   "Windows executable",         "WINDOWS COMPATIBILITY NOT IMPLEMENTED" },
    { "msi",      "Windows",   "Windows installer",          "WINDOWS INSTALLER NOT IMPLEMENTED" },
    { "dll",      "Windows",   "Windows library",            "WINDOWS COMPATIBILITY NOT IMPLEMENTED" },
    { "deb",      "Linux",     "Debian package",             "LINUX RUNTIME NOT IMPLEMENTED" },
    { "rpm",      "Linux",     "RPM package",                "LINUX RUNTIME NOT IMPLEMENTED" },
    { "appimage", "Linux",     "Portable Linux application", "LINUX RUNTIME NOT IMPLEMENTED" },
    { "flatpak",  "Linux",     "Flatpak application",        "FLATPAK RUNTIME NOT IMPLEMENTED" },
    { "apk",      "Android",   "Android application package", "ANDROID RUNTIME NOT IMPLEMENTED" },
    { "app",      "macOS",     "macOS application bundle",   "DOWNLOAD/STORAGE ONLY; NOT EXECUTABLE" },
    { "dmg",      "macOS",     "macOS disk image",           "DOWNLOAD/STORAGE ONLY; NOT EXECUTABLE" },
    { "pkg",      "macOS",     "macOS installer package",    "DOWNLOAD/STORAGE ONLY; NOT EXECUTABLE" },
    { "zip",      "Archive",   "ZIP archive",                "ARCHIVE EXTRACTION NOT IMPLEMENTED" },
    { "tar",      "Archive",   "TAR archive",                "ARCHIVE EXTRACTION NOT IMPLEMENTED" },
    { "gz",       "Archive",   "GZIP archive",               "ARCHIVE EXTRACTION NOT IMPLEMENTED" },
    { "iso",      "Disk image","ISO disk image",             "MOUNTING NOT IMPLEMENTED" },
    { "html",     "Web",       "HTML webpage or web app",    "BROWSER ENGINE NOT IMPLEMENTED" },
    { "crx",      "Browser",   "Chromium browser extension", "BROWSER EXTENSION SUPPORT NOT IMPLEMENTED" }
};

static int text_equal_ignore_case(const char *a, const char *b)
{
    uint32_t i = 0;

    while (a[i] && b[i]) {
        char ca = a[i];
        char cb = b[i];

        if (ca >= 'A' && ca <= 'Z')
            ca = (char)(ca - 'A' + 'a');

        if (cb >= 'A' && cb <= 'Z')
            cb = (char)(cb - 'A' + 'a');

        if (ca != cb)
            return 0;

        i++;
    }

    return a[i] == '\0' && b[i] == '\0';
}

static int starts_with(const char *text, const char *prefix)
{
    uint32_t i = 0;

    while (prefix[i]) {
        if (text[i] != prefix[i])
            return 0;

        i++;
    }

    return 1;
}

static const char *get_extension(const char *filename)
{
    const char *dot = 0;
    const char *p = filename;

    if (!filename || !filename[0])
        return 0;

    while (*p) {
        if (*p == '/' || *p == '\\')
            dot = 0;
        else if (*p == '.')
            dot = p;

        p++;
    }

    if (!dot || dot[1] == '\0')
        return 0;

    return dot + 1;
}

static const package_type_t *find_package_type(const char *extension)
{
    uint32_t count =
        sizeof(package_types) / sizeof(package_types[0]);

    for (uint32_t i = 0; i < count; i++) {
        if (text_equal_ignore_case(
                extension, package_types[i].extension))
            return &package_types[i];
    }

    return 0;
}

static void show_package_help(void)
{
    gui_console_add_line("DEVIL OS ALPHA 2.5 PACKAGE MANAGER");
    gui_console_add_line("PKGHELP - PACKAGE COMMAND HELP");
    gui_console_add_line("PKGDISK - DISK REGISTRY STATUS");
    gui_console_add_line("PKGLIST - RECOGNIZED FILE FORMATS");
    gui_console_add_line("PKGINFO filename - FILE INFORMATION");
    gui_console_add_line("PKGSCAN - SCAN PACKAGE STORE");
    gui_console_add_line("PKGVERIFY [name] - VERIFY PACKAGE");
    gui_console_add_line("PKGVERIFYALL - VERIFY ALL PACKAGES");
    gui_console_add_line("PKGSEARCH term - SEARCH PACKAGES");
    gui_console_add_line("PKGDETAIL [name] - PACKAGE DETAILS");
    gui_console_add_line("PKGINSTALL [name] - INSTALL PACKAGE");
    gui_console_add_line("PKGREMOVE [name] - REMOVE REGISTRATION");
    gui_console_add_line("BROWSERS - BROWSER SUPPORT STATUS");
    gui_console_add_line("FORMAT DETECTION ONLY");
    gui_console_add_line("DOWNLOADS NOT IMPLEMENTED YET");
}

static void show_package_list(void)
{
    gui_console_add_line("RECOGNIZED PACKAGE FORMATS:");

    gui_console_add_line("DEVIL: .devil");
    gui_console_add_line("WINDOWS: .exe .msi .dll");
    gui_console_add_line("LINUX: .deb .rpm .appimage");
    gui_console_add_line("LINUX: .flatpak");
    gui_console_add_line("ANDROID: .apk");
    gui_console_add_line("MACOS: .app .dmg .pkg");
    gui_console_add_line("ARCHIVES: .zip .tar .gz");
    gui_console_add_line("DISK IMAGE: .iso");
    gui_console_add_line("WEB: .html");
    gui_console_add_line("BROWSER EXTENSION: .crx");
    gui_console_add_line("RECOGNITION DOES NOT MEAN EXECUTION");
}

static const struct {
    const char *catalogue_key;
    packages_browser_info_t info;
} browsers[] = {
    { "chromium",  { "Chromium", "Unavailable", "Needs a native engine port and networking" } },
    { "firefox",   { "Firefox", "Unavailable", "Needs a native engine port and networking" } },
    { "brave",     { "Brave", "Unavailable", "Requires a supported Chromium runtime" } },
    { "chrome",    { "Google Chrome", "Unavailable", "Requires a compatible platform runtime" } },
    { "edge",      { "Microsoft Edge", "Unavailable", "Requires a compatible platform runtime" } },
    { "opera",     { "Opera", "Unavailable", "Requires a compatible platform runtime" } },
    { "vivaldi",   { "Vivaldi", "Unavailable", "Requires a compatible platform runtime" } },
    { "librewolf", { "LibreWolf", "Unavailable", "Requires a supported Firefox runtime" } },
    { "falkon",    { "Falkon", "Unavailable", "Requires Qt and Qt WebEngine" } },
    { "safari",    { "Safari", "Unsupported", "Requires Apple platform frameworks" } }
};

unsigned packages_browser_count(void)
{
    return sizeof(browsers) / sizeof(browsers[0]);
}

const packages_browser_info_t *packages_browser_get(unsigned index)
{
    return index < packages_browser_count() ? &browsers[index].info : 0;
}

int packages_app_is_browser(const char *name)
{
    if (text_equal_ignore_case(name, "browser"))
        return 1;

    for (unsigned i = 0; i < packages_browser_count(); i++)
        if (text_equal_ignore_case(name, browsers[i].catalogue_key))
            return 1;

    return 0;
}

static void show_browser_list(void)
{
    gui_console_add_line("DEVIL OS BROWSER COMPATIBILITY");
    for (unsigned i = 0; i < packages_browser_count(); i++) {
        gui_console_add_line(browsers[i].info.name);
        gui_console_add_line(browsers[i].info.status);
    }
}

static void show_package_info(const char *filename)
{
    const char *extension = get_extension(filename);

    if (!extension) {
        gui_console_add_line("FILE HAS NO RECOGNIZED EXTENSION");
        gui_console_add_line("USAGE: PKGINFO filename.ext");
        return;
    }

    const package_type_t *type =
        find_package_type(extension);

    if (!type) {
        gui_console_add_line("FILE TYPE: UNKNOWN");
        gui_console_add_line("PLATFORM: UNIDENTIFIED");
        gui_console_add_line("EXECUTION: NOT SUPPORTED");
        return;
    }

    gui_console_add_line("PACKAGE FILE INFORMATION");
    gui_console_add_line(filename);
    gui_console_add_line(type->description);
    gui_console_add_line(type->platform);
    gui_console_add_line(type->execution_status);
}


typedef struct {
    const char *name;
    const char *version;
    const char *description;
    int installed;
} devil_app_t;

static devil_app_t app_catalog[] = {
    { "terminal",  "1.0", "DEVIL OS command terminal", 1 },
    { "files",     "1.0", "File manager catalogue entry", 0 },
    { "settings",  "1.0", "System settings catalogue entry", 0 },
    { "calculator","1.0", "Calculator catalogue entry", 0 },
    { "editor",    "1.0", "Text editor catalogue entry", 0 },

    { "browser",   "0.1", "Generic browser; engine unavailable", 0 },

    { "chromium",  "planned", "Chromium; browser engine unavailable", 0 },
    { "firefox",   "planned", "Firefox; browser engine unavailable", 0 },
    { "brave",     "planned", "Brave; browser engine unavailable", 0 },
    { "chrome",    "planned", "Google Chrome; engine unavailable", 0 },
    { "edge",      "planned", "Microsoft Edge; engine unavailable", 0 },
    { "opera",     "planned", "Opera; browser engine unavailable", 0 },
    { "vivaldi",   "planned", "Vivaldi; browser engine unavailable", 0 },
    { "librewolf", "planned", "LibreWolf; browser engine unavailable", 0 },
    { "falkon",    "planned", "Falkon; browser engine unavailable", 0 },
    { "safari",    "N/A", "Unsupported; Apple Safari is not portable", 0 }
};

#define APP_COUNT (sizeof(app_catalog) / sizeof(app_catalog[0]))

/*
 * DEVIL OS Alpha 2.2
 * Persistent application installation registry.
 *
 * VFS owns the final 80 sectors.
 * Registry uses the two sectors immediately before that area.
 * Slot 0: disk sectors -82
 * Slot 1: disk sectors -81
 */

#define APP_REGISTRY_MAGIC 0x4456504BU
#define APP_REGISTRY_VERSION 1U
#define APP_REGISTRY_RECORD_SIZE 20U

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t generation;
    uint32_t checksum;
    uint32_t installed_mask;
} app_registry_record_t;

static int app_registry_loaded = 0;
static int app_registry_available = 0;
static int app_registry_active_slot = -1;
static uint32_t app_registry_generation = 0;

static uint32_t app_registry_checksum(
    const app_registry_record_t *record)
{
    const uint8_t *bytes = (const uint8_t *)record;
    uint32_t hash = 2166136261U;

    for (uint32_t i = 0; i < APP_REGISTRY_RECORD_SIZE; i++) {
        if (i >= 12 && i < 16)
            continue;

        hash ^= bytes[i];
        hash *= 16777619U;
    }

    return hash;
}

static int app_registry_validate(
    const app_registry_record_t *record)
{
    if (record->magic != APP_REGISTRY_MAGIC)
        return 0;

    if (record->version != APP_REGISTRY_VERSION)
        return 0;

    if (record->checksum != app_registry_checksum(record))
        return 0;

    if (record->installed_mask & ~((1U << APP_COUNT) - 1U))
        return 0;

    return 1;
}

static int app_registry_read_slot(
    uint32_t slot,
    app_registry_record_t *record)
{
    uint32_t sectors = ata_get_sector_count();

    if (!ata_is_present() || sectors < 82U || slot > 1U)
        return 0;

    uint16_t sector[256];

    uint32_t lba = sectors - 82U + slot;

    if (!ata_read_sector(lba, sector))
        return 0;

    const uint8_t *source = (const uint8_t *)sector;
    uint8_t *destination = (uint8_t *)record;

    for (uint32_t i = 0; i < sizeof(*record); i++)
        destination[i] = source[i];

    return app_registry_validate(record);
}

static int app_registry_write_slot(
    uint32_t slot,
    const app_registry_record_t *record)
{
    uint32_t sectors = ata_get_sector_count();

    if (!ata_is_present() || sectors < 82U || slot > 1U)
        return 0;

    uint16_t sector[256];
    uint8_t *destination = (uint8_t *)sector;
    const uint8_t *source = (const uint8_t *)record;

    for (uint32_t i = 0; i < sizeof(sector); i++)
        destination[i] = 0;

    for (uint32_t i = 0; i < sizeof(*record); i++)
        destination[i] = source[i];

    uint32_t lba = sectors - 82U + slot;

    if (!ata_write_sector(lba, sector))
        return 0;

    app_registry_record_t verify;

    if (!app_registry_read_slot(slot, &verify))
        return 0;

    if (verify.generation != record->generation)
        return 0;

    if (verify.installed_mask != record->installed_mask)
        return 0;

    return 1;
}

static void app_registry_load(void)
{
    if (app_registry_loaded)
        return;

    app_registry_loaded = 1;
    app_registry_available = 0;
    app_registry_active_slot = -1;
    app_registry_generation = 0;

    if (!ata_is_present() || ata_get_sector_count() < 82U)
        return;

    app_registry_available = 1;

    app_registry_record_t first;
    app_registry_record_t second;

    int valid_first = app_registry_read_slot(0, &first);
    int valid_second = app_registry_read_slot(1, &second);

    app_registry_record_t *selected = 0;

    if (valid_first && valid_second) {
        if ((int32_t)(first.generation - second.generation) > 0) {
            selected = &first;
            app_registry_active_slot = 0;
        } else {
            selected = &second;
            app_registry_active_slot = 1;
        }
    } else if (valid_first) {
        selected = &first;
        app_registry_active_slot = 0;
    } else if (valid_second) {
        selected = &second;
        app_registry_active_slot = 1;
    }

    if (!selected)
        return;

    app_registry_generation = selected->generation;

    for (uint32_t i = 0; i < APP_COUNT; i++)
        app_catalog[i].installed =
            (selected->installed_mask & (1U << i)) != 0;

    /* The system terminal is always protected. */
    app_catalog[0].installed = 1;
}

static int app_registry_save(void)
{
    app_registry_load();

    if (!app_registry_available)
        return 0;

    app_registry_record_t record;

    record.magic = APP_REGISTRY_MAGIC;
    record.version = APP_REGISTRY_VERSION;
    record.generation = app_registry_generation + 1U;
    record.checksum = 0;
    record.installed_mask = 0;

    for (uint32_t i = 0; i < APP_COUNT; i++) {
        if (app_catalog[i].installed)
            record.installed_mask |= (1U << i);
    }

    record.checksum = app_registry_checksum(&record);

    uint32_t target_slot =
        app_registry_active_slot == 0 ? 1U : 0U;

    if (!app_registry_write_slot(target_slot, &record))
        return 0;

    app_registry_generation = record.generation;
    app_registry_active_slot = (int)target_slot;

    return 1;
}

static void app_registry_show_status(void)
{
    app_registry_load();

    gui_console_add_line("DEVIL OS DISK APP REGISTRY");

    if (!app_registry_available) {
        gui_console_add_line("STATUS: ATA STORAGE UNAVAILABLE");
        return;
    }

    gui_console_add_line("STATUS: DISK STORAGE AVAILABLE");

    if (app_registry_active_slot < 0) {
        gui_console_add_line("STATUS: NEW REGISTRY");
    } else {
        gui_console_add_line("STATUS: VALID RECORD LOADED");
    }

    gui_console_add_line(
        app_registry_active_slot == 0
            ? "ACTIVE SLOT: 0"
            : app_registry_active_slot == 1
                ? "ACTIVE SLOT: 1"
                : "ACTIVE SLOT: NONE");

    gui_console_add_line("REGISTRY GENERATION:");

    char number[12];
    uint32_t value = app_registry_generation;
    int position = 10;

    number[11] = '\0';

    do {
        number[position--] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value && position > 0);

    gui_console_add_line(&number[position + 1]);
}



static int find_app(const char *name)
{
    for (uint32_t i = 0; i < APP_COUNT; i++) {
        if (text_equal_ignore_case(name, app_catalog[i].name))
            return (int)i;
    }

    return -1;
}

static void app_show_store(void)
{
    gui_console_add_line("================================");
    gui_console_add_line("       DEVIL OS APP STORE");
    gui_console_add_line("================================");
    gui_console_add_line("AVAILABLE APPLICATIONS:");

    for (uint32_t i = 0; i < APP_COUNT; i++) {
        gui_console_add_line(app_catalog[i].name);
    }

    gui_console_add_line("USE APPLIST OR APPINFO name");
    gui_console_add_line("USE APPINSTALL name TO REGISTER");
    gui_console_add_line("================================");
}

static void app_show_list(void)
{
    app_registry_load();

    gui_console_add_line("DEVIL OS APPLICATION CATALOGUE:");

    for (uint32_t i = 0; i < APP_COUNT; i++) {
        gui_console_add_line(app_catalog[i].name);
        gui_console_add_line(
            app_catalog[i].installed
                ? "STATUS: INSTALLED ON DISK"
                : "STATUS: AVAILABLE");
    }

    gui_console_add_line("INSTALL RECORDS PERSIST ON DISK");
}

static void app_show_info(const char *name)
{
    app_registry_load();

    int index = find_app(name);

    if (index < 0) {
        gui_console_add_line("APPLICATION NOT FOUND");
        gui_console_add_line("USE APPLIST");
        return;
    }

    gui_console_add_line("APPLICATION INFORMATION");
    gui_console_add_line(app_catalog[index].name);
    gui_console_add_line(app_catalog[index].version);
    gui_console_add_line(app_catalog[index].description);
    gui_console_add_line(
        app_catalog[index].installed
            ? "STATUS: INSTALLED ON DISK"
            : "STATUS: AVAILABLE");
}

static void app_install(const char *name)
{
    app_registry_load();

    int index = find_app(name);

    if (index < 0) {
        gui_console_add_line("APPLICATION NOT FOUND");
        gui_console_add_line("USE APPLIST");
        return;
    }

    if (app_catalog[index].installed) {
        gui_console_add_line("APPLICATION ALREADY REGISTERED");
        return;
    }

    app_catalog[index].installed = 1;

    if (!app_registry_save()) {
        app_catalog[index].installed = 0;
        gui_console_add_line("ERROR: DISK REGISTRY SAVE FAILED");
        gui_console_add_line("APPLICATION NOT INSTALLED");
        return;
    }

    gui_console_add_line("APPLICATION RECORD INSTALLED:");
    gui_console_add_line(app_catalog[index].name);
    gui_console_add_line("INSTALL RECORD SAVED TO DISK");
    gui_console_add_line("APP EXECUTABLE NOT INCLUDED");
}

static void app_remove(const char *name)
{
    app_registry_load();

    int index = find_app(name);

    if (index < 0) {
        gui_console_add_line("APPLICATION NOT FOUND");
        return;
    }

    if (!app_catalog[index].installed) {
        gui_console_add_line("APPLICATION IS NOT INSTALLED");
        return;
    }

    if (text_equal_ignore_case(name, "terminal")) {
        gui_console_add_line("CANNOT REMOVE SYSTEM TERMINAL");
        return;
    }

    app_catalog[index].installed = 0;

    if (!app_registry_save()) {
        app_catalog[index].installed = 1;
        gui_console_add_line("ERROR: DISK REGISTRY SAVE FAILED");
        gui_console_add_line("APPLICATION STILL REGISTERED");
        return;
    }

    gui_console_add_line("APPLICATION RECORD REMOVED:");
    gui_console_add_line(app_catalog[index].name);
    gui_console_add_line("REMOVAL SAVED TO DISK");
    gui_console_add_line("NO APP BINARY WAS DELETED");
}

static void app_show_help(void)
{
    gui_console_add_line("DEVIL OS APP STORE COMMANDS");
    gui_console_add_line("APPSTORE - OPEN APP STORE");
    gui_console_add_line("APPLIST - LIST APPLICATIONS");
    gui_console_add_line("APPINFO name - APPLICATION INFO");
    gui_console_add_line("APPINSTALL name - REGISTER APP");
    gui_console_add_line("APPREMOVE name - REMOVE REGISTRATION");
    gui_console_add_line("APPHELP - SHOW THIS HELP");
    gui_console_add_line("PKGDISK - SHOW DISK REGISTRY");
}




/* DEVIL OS ALPHA 2.5 PACKAGE STORE
 * Four slots x 128 sectors. Existing v1 headers remain unchanged.
 * Metadata occupies unused bytes in the existing 512-byte header sector.
 */

#define DEVIL_PACKAGE_MAGIC 0x474B5044U
#define DEVIL_PACKAGE_VERSION 1U
#define DEVIL_PACKAGE_REGION_SECTORS 595U
#define DEVIL_PACKAGE_SLOT_COUNT 4U
#define DEVIL_PACKAGE_SLOT_SECTORS 128U
#define DEVIL_PACKAGE_MAX_BYTES (127U * 512U)
#define DEVIL_PACKAGE_FLAG_INSTALLED 1U

#define DEVIL_META_MAGIC 0x324D5044U
#define DEVIL_META_VERSION 1U
#define DEVIL_META_DEPENDENCIES 4U

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t header_size;
    uint32_t payload_size;
    uint32_t payload_checksum;
    uint32_t flags;
    uint32_t header_checksum;
    char name[64];
    char app_version[16];
} devil_package_header_t;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t checksum;
    uint32_t category;
    uint32_t dependency_count;
    char author[48];
    char description[160];
    char dependencies[4][32];
} devil_package_metadata_t;

static void devil_package_copy(char *dst, const char *src, uint32_t size)
{
    uint32_t i = 0;

    if (!size)
        return;

    while (i + 1U < size && src && src[i]) {
        dst[i] = src[i];
        i++;
    }

    dst[i] = '\0';

    while (++i < size)
        dst[i] = '\0';
}

static uint32_t devil_package_region_base(void)
{
    uint32_t sectors = ata_get_sector_count();

    if (!ata_is_present() || sectors <= DEVIL_PACKAGE_REGION_SECTORS)
        return 0;

    return sectors - DEVIL_PACKAGE_REGION_SECTORS;
}

static uint32_t devil_package_slot_base(uint32_t slot)
{
    uint32_t base = devil_package_region_base();

    if (!base || slot >= DEVIL_PACKAGE_SLOT_COUNT)
        return 0;

    return base + slot * DEVIL_PACKAGE_SLOT_SECTORS;
}

static uint32_t devil_package_hash(const uint8_t *bytes, uint32_t length)
{
    uint32_t hash = 2166136261U;

    for (uint32_t i = 0; i < length; i++) {
        hash ^= bytes[i];
        hash *= 16777619U;
    }

    return hash;
}

static uint32_t devil_package_header_hash(
    const devil_package_header_t *header)
{
    const uint8_t *bytes = (const uint8_t *)header;
    uint32_t hash = 2166136261U;

    for (uint32_t i = 0; i < sizeof(*header); i++) {
        if (i >= 24U && i < 28U)
            continue;

        hash ^= bytes[i];
        hash *= 16777619U;
    }

    return hash;
}

static uint32_t devil_package_metadata_hash(
    const devil_package_metadata_t *metadata)
{
    const uint8_t *bytes = (const uint8_t *)metadata;
    uint32_t hash = 2166136261U;

    for (uint32_t i = 0; i < sizeof(*metadata); i++) {
        if (i >= 8U && i < 12U)
            continue;

        hash ^= bytes[i];
        hash *= 16777619U;
    }

    return hash;
}

static const char *devil_package_category(uint32_t category)
{
    if (category == 0U) return "System";
    if (category == 1U) return "Applications";
    if (category == 2U) return "Games";
    if (category == 3U) return "Utilities";
    return "Unknown";
}

static void devil_package_legacy_metadata(
    devil_package_metadata_t *metadata)
{
    uint8_t *bytes = (uint8_t *)metadata;

    for (uint32_t i = 0; i < sizeof(*metadata); i++)
        bytes[i] = 0;

    metadata->category = 1U;
    devil_package_copy(metadata->author, "Unknown", sizeof(metadata->author));
    devil_package_copy(
        metadata->description,
        "Legacy package without extended metadata",
        sizeof(metadata->description));
}

static int devil_package_read_header(
    uint32_t slot, devil_package_header_t *header)
{
    uint32_t base = devil_package_slot_base(slot);
    uint16_t sector[256];

    if (!base || !header || !ata_read_sector(base, sector))
        return 0;

    const uint8_t *source = (const uint8_t *)sector;
    uint8_t *destination = (uint8_t *)header;

    for (uint32_t i = 0; i < sizeof(*header); i++)
        destination[i] = source[i];

    if (header->magic != DEVIL_PACKAGE_MAGIC ||
        header->version != DEVIL_PACKAGE_VERSION ||
        header->header_size != sizeof(*header) ||
        header->payload_size == 0 ||
        header->payload_size > DEVIL_PACKAGE_MAX_BYTES ||
        header->name[0] == '\0' ||
        header->name[63] != '\0' ||
        header->app_version[15] != '\0')
        return 0;

    return header->header_checksum ==
           devil_package_header_hash(header);
}

static int devil_package_read_metadata(
    uint32_t slot, devil_package_metadata_t *metadata)
{
    uint32_t base = devil_package_slot_base(slot);
    uint16_t sector[256];

    if (!base || !metadata || !ata_read_sector(base, sector))
        return 0;

    const uint8_t *source = (const uint8_t *)sector;
    uint32_t offset = sizeof(devil_package_header_t);

    const devil_package_metadata_t *stored =
        (const devil_package_metadata_t *)(source + offset);

    if (stored->magic != DEVIL_META_MAGIC) {
        devil_package_legacy_metadata(metadata);
        return 1;
    }

    uint8_t *dst = (uint8_t *)metadata;
    const uint8_t *src = (const uint8_t *)stored;

    for (uint32_t i = 0; i < sizeof(*metadata); i++)
        dst[i] = src[i];

    if (metadata->version != DEVIL_META_VERSION ||
        metadata->category > 3U ||
        metadata->dependency_count > DEVIL_META_DEPENDENCIES ||
        metadata->author[47] != '\0' ||
        metadata->description[159] != '\0' ||
        metadata->checksum != devil_package_metadata_hash(metadata))
        return 0;

    for (uint32_t i = 0; i < metadata->dependency_count; i++) {
        if (!metadata->dependencies[i][0] ||
            metadata->dependencies[i][31] != '\0')
            return 0;
    }

    return 1;
}

static int devil_package_write_header(
    uint32_t slot, const devil_package_header_t *header)
{
    uint32_t base = devil_package_slot_base(slot);
    uint16_t sector[256];
    uint8_t *destination = (uint8_t *)sector;
    const uint8_t *source = (const uint8_t *)header;

    if (!base || !header || !ata_read_sector(base, sector))
        return 0;

    /* Preserve all metadata bytes in the remainder of the sector. */
    for (uint32_t i = 0; i < sizeof(*header); i++)
        destination[i] = source[i];

    if (!ata_write_sector(base, sector))
        return 0;

    devil_package_header_t verify;

    if (!devil_package_read_header(slot, &verify))
        return 0;

    return verify.header_checksum == header->header_checksum &&
           verify.flags == header->flags;
}

static int devil_package_verify_payload(
    uint32_t slot, const devil_package_header_t *header)
{
    uint32_t base = devil_package_slot_base(slot);
    uint32_t remaining;
    uint32_t hash = 2166136261U;
    uint16_t sector[256];

    if (!base || !header ||
        header->payload_size == 0 ||
        header->payload_size > DEVIL_PACKAGE_MAX_BYTES)
        return 0;

    remaining = header->payload_size;

    for (uint32_t i = 0; remaining; i++) {
        if (i >= DEVIL_PACKAGE_SLOT_SECTORS - 1U)
            return 0;

        if (!ata_read_sector(base + 1U + i, sector))
            return 0;

        const uint8_t *bytes = (const uint8_t *)sector;
        uint32_t count = remaining > 512U ? 512U : remaining;

        for (uint32_t j = 0; j < count; j++) {
            hash ^= bytes[j];
            hash *= 16777619U;
        }

        remaining -= count;
    }

    return hash == header->payload_checksum;
}

static int devil_package_find(
    const char *name,
    devil_package_header_t *header,
    uint32_t *found_slot)
{
    devil_package_header_t candidate;

    for (uint32_t slot = 0; slot < DEVIL_PACKAGE_SLOT_COUNT; slot++) {
        if (!devil_package_read_header(slot, &candidate))
            continue;

        if (!name || !name[0] ||
            text_equal_ignore_case(name, candidate.name)) {
            if (header) *header = candidate;
            if (found_slot) *found_slot = slot;
            return 1;
        }
    }

    return 0;
}

static int devil_package_contains(
    const char *text, const char *term)
{
    if (!text || !term || !term[0])
        return 0;

    for (uint32_t i = 0; text[i]; i++) {
        uint32_t j = 0;

        while (term[j] && text[i + j]) {
            char a = text[i + j];
            char b = term[j];

            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');

            if (a != b)
                break;

            j++;
        }

        if (!term[j])
            return 1;
    }

    return 0;
}

static void devil_package_print_number(uint32_t value)
{
    char buffer[16];
    uint32_t count = 0;

    if (!value) {
        gui_console_add_line("0");
        return;
    }

    while (value && count < sizeof(buffer) - 1U) {
        buffer[count++] = (char)('0' + (value % 10U));
        value /= 10U;
    }

    buffer[count] = '\0';

    for (uint32_t i = 0; i < count / 2U; i++) {
        char t = buffer[i];
        buffer[i] = buffer[count - 1U - i];
        buffer[count - 1U - i] = t;
    }

    gui_console_add_line(buffer);
}

static void devil_package_scan(void)
{
    devil_package_header_t header;

    gui_console_add_line("DEVIL OS ALPHA 2.5 PACKAGE STORE");
    gui_console_add_line("SCANNING FOUR PACKAGE SLOTS");

    if (!devil_package_region_base()) {
        gui_console_add_line("ERROR: ATA DISK UNAVAILABLE");
        return;
    }

    for (uint32_t slot = 0; slot < DEVIL_PACKAGE_SLOT_COUNT; slot++) {
        if (!devil_package_read_header(slot, &header)) {
            gui_console_add_line("SLOT EMPTY OR INVALID");
            continue;
        }

        gui_console_add_line("PACKAGE:");
        gui_console_add_line(header.name);
        gui_console_add_line(
            (header.flags & DEVIL_PACKAGE_FLAG_INSTALLED)
                ? "STATUS: INSTALLED"
                : "STATUS: AVAILABLE");
    }

    gui_console_add_line("PACKAGE SCAN COMPLETE");
}

static void devil_package_verify(const char *name)
{
    devil_package_header_t header;
    uint32_t slot;

    if (!devil_package_find(name, &header, &slot)) {
        gui_console_add_line("PACKAGE NOT FOUND");
        return;
    }

    gui_console_add_line("PACKAGE HEADER: VALID");
    gui_console_add_line(header.name);

    if (!devil_package_verify_payload(slot, &header)) {
        gui_console_add_line("PAYLOAD CHECKSUM: FAILED");
        return;
    }

    gui_console_add_line("PAYLOAD CHECKSUM: VALID");
    gui_console_add_line("PACKAGE VERIFICATION PASSED");
}

static void devil_package_verify_all(void)
{
    devil_package_header_t header;
    uint32_t valid = 0;
    uint32_t failed = 0;
    uint32_t empty = 0;
    uint16_t sector[256];

    gui_console_add_line("DEVIL OS PACKAGE INTEGRITY SCAN");

    for (uint32_t slot = 0; slot < DEVIL_PACKAGE_SLOT_COUNT; slot++) {
        uint32_t base = devil_package_slot_base(slot);

        if (!base || !ata_read_sector(base, sector)) {
            gui_console_add_line("SLOT READ ERROR");
            failed++;
            continue;
        }

        const uint8_t *bytes = (const uint8_t *)sector;
        uint32_t all_zero = 1;

        for (uint32_t i = 0; i < 512U; i++) {
            if (bytes[i]) {
                all_zero = 0;
                break;
            }
        }

        if (all_zero) {
            gui_console_add_line("SLOT EMPTY");
            empty++;
            continue;
        }

        if (!devil_package_read_header(slot, &header) ||
            !devil_package_verify_payload(slot, &header)) {
            gui_console_add_line("PACKAGE INTEGRITY FAILED");
            failed++;
            continue;
        }

        devil_package_metadata_t metadata;

        if (!devil_package_read_metadata(slot, &metadata)) {
            gui_console_add_line("PACKAGE METADATA FAILED");
            failed++;
            continue;
        }

        gui_console_add_line("PACKAGE VERIFIED:");
        gui_console_add_line(header.name);
        valid++;
    }

    gui_console_add_line("VERIFIED PACKAGES:");
    devil_package_print_number(valid);
    gui_console_add_line("FAILED PACKAGES:");
    devil_package_print_number(failed);
    gui_console_add_line("EMPTY SLOTS:");
    devil_package_print_number(empty);
    gui_console_add_line("INTEGRITY SCAN COMPLETE");
}

static void devil_package_search(const char *term)
{
    devil_package_header_t header;
    devil_package_metadata_t metadata;
    uint32_t found = 0;

    if (!term || !term[0]) {
        gui_console_add_line("USAGE: PKGSEARCH search-term");
        return;
    }

    gui_console_add_line("PACKAGE SEARCH RESULTS:");

    for (uint32_t slot = 0; slot < DEVIL_PACKAGE_SLOT_COUNT; slot++) {
        if (!devil_package_read_header(slot, &header))
            continue;

        if (!devil_package_read_metadata(slot, &metadata)) {
            gui_console_add_line("PACKAGE METADATA INVALID");
            continue;
        }

        if (devil_package_contains(header.name, term) ||
            devil_package_contains(
                devil_package_category(metadata.category), term) ||
            devil_package_contains(metadata.author, term) ||
            devil_package_contains(metadata.description, term)) {
            gui_console_add_line(header.name);
            gui_console_add_line(devil_package_category(metadata.category));
            gui_console_add_line(
                (header.flags & DEVIL_PACKAGE_FLAG_INSTALLED)
                    ? "INSTALLED"
                    : "AVAILABLE");
            found++;
        }
    }

    if (!found)
        gui_console_add_line("NO MATCHING PACKAGES");

    gui_console_add_line("SEARCH COMPLETE");
}

static void devil_package_detail(const char *name)
{
    devil_package_header_t header;
    devil_package_metadata_t metadata;
    uint32_t slot;

    if (!devil_package_find(name, &header, &slot)) {
        gui_console_add_line("PACKAGE NOT FOUND");
        gui_console_add_line("USE PKGSCAN");
        return;
    }

    if (!devil_package_read_metadata(slot, &metadata)) {
        gui_console_add_line("PACKAGE METADATA INVALID");
        return;
    }

    gui_console_add_line("DEVIL PACKAGE INFORMATION");
    gui_console_add_line("NAME:");
    gui_console_add_line(header.name);
    gui_console_add_line("VERSION:");
    gui_console_add_line(header.app_version);
    gui_console_add_line("CATEGORY:");
    gui_console_add_line(devil_package_category(metadata.category));
    gui_console_add_line("AUTHOR:");
    gui_console_add_line(metadata.author);
    gui_console_add_line("DESCRIPTION:");
    gui_console_add_line(metadata.description);
    gui_console_add_line("PAYLOAD SIZE (BYTES):");
    devil_package_print_number(header.payload_size);
    gui_console_add_line(
        (header.flags & DEVIL_PACKAGE_FLAG_INSTALLED)
            ? "STATUS: INSTALLED"
            : "STATUS: AVAILABLE");

    if (slot == 0) gui_console_add_line("PACKAGE SLOT: 0");
    else if (slot == 1) gui_console_add_line("PACKAGE SLOT: 1");
    else if (slot == 2) gui_console_add_line("PACKAGE SLOT: 2");
    else gui_console_add_line("PACKAGE SLOT: 3");

    gui_console_add_line("DEPENDENCIES:");

    if (!metadata.dependency_count) {
        gui_console_add_line("NONE");
    } else {
        for (uint32_t i = 0; i < metadata.dependency_count; i++)
            gui_console_add_line(metadata.dependencies[i]);
    }

    gui_console_add_line("USE PKGVERIFY name TO CHECK PAYLOAD");
}

static int devil_package_dependencies_ready(
    const devil_package_metadata_t *metadata)
{
    for (uint32_t i = 0; i < metadata->dependency_count; i++) {
        devil_package_header_t dependency;
        uint32_t dependency_slot;

        if (!devil_package_find(
                metadata->dependencies[i], &dependency, &dependency_slot)) {
            gui_console_add_line("INSTALL BLOCKED: DEPENDENCY NOT FOUND");
            gui_console_add_line(metadata->dependencies[i]);
            return 0;
        }

        if (!(dependency.flags & DEVIL_PACKAGE_FLAG_INSTALLED)) {
            gui_console_add_line("INSTALL BLOCKED: DEPENDENCY NOT INSTALLED");
            gui_console_add_line(metadata->dependencies[i]);
            return 0;
        }

        if (!devil_package_verify_payload(dependency_slot, &dependency)) {
            gui_console_add_line("INSTALL BLOCKED: DEPENDENCY CHECKSUM FAILED");
            gui_console_add_line(metadata->dependencies[i]);
            return 0;
        }
    }

    return 1;
}

static void devil_package_install(const char *name)
{
    devil_package_header_t header;
    devil_package_metadata_t metadata;
    uint32_t slot;

    if (!devil_package_find(name, &header, &slot)) {
        gui_console_add_line("PACKAGE NOT FOUND");
        return;
    }

    if (!devil_package_read_metadata(slot, &metadata)) {
        gui_console_add_line("INSTALL BLOCKED: METADATA INVALID");
        return;
    }

    if (!devil_package_verify_payload(slot, &header)) {
        gui_console_add_line("INSTALL BLOCKED: CHECKSUM FAILED");
        return;
    }

    if (header.flags & DEVIL_PACKAGE_FLAG_INSTALLED) {
        gui_console_add_line("PACKAGE ALREADY INSTALLED");
        return;
    }

    if (!devil_package_dependencies_ready(&metadata))
        return;

    header.flags |= DEVIL_PACKAGE_FLAG_INSTALLED;
    header.header_checksum = 0;
    header.header_checksum = devil_package_header_hash(&header);

    if (!devil_package_write_header(slot, &header)) {
        gui_console_add_line("ERROR: PACKAGE REGISTRATION WRITE FAILED");
        return;
    }

    gui_console_add_line("PACKAGE INSTALLED:");
    gui_console_add_line(header.name);
    gui_console_add_line("INSTALL STATUS SAVED ON DISK");
    gui_console_add_line("EXECUTABLE LOADER NOT IMPLEMENTED");
}

static void devil_package_remove(const char *name)
{
    devil_package_header_t header;
    uint32_t slot;

    if (!devil_package_find(name, &header, &slot)) {
        gui_console_add_line("PACKAGE NOT FOUND");
        return;
    }

    if (!(header.flags & DEVIL_PACKAGE_FLAG_INSTALLED)) {
        gui_console_add_line("PACKAGE IS NOT INSTALLED");
        return;
    }

    header.flags &= ~DEVIL_PACKAGE_FLAG_INSTALLED;
    header.header_checksum = 0;
    header.header_checksum = devil_package_header_hash(&header);

    if (!devil_package_write_header(slot, &header)) {
        gui_console_add_line("ERROR: PACKAGE REGISTRATION WRITE FAILED");
        return;
    }

    gui_console_add_line("PACKAGE REGISTRATION REMOVED:");
    gui_console_add_line(header.name);
    gui_console_add_line("PACKAGE DATA REMAINS ON DISK");
}

int packages_execute(const char *command)
{
    app_registry_load();

    /* ALPHA 2.1: RESTORED LEGACY PACKAGE COMMANDS */


    if (text_equal_ignore_case(command, "PKGSCAN")) {
        devil_package_scan();
        return 1;
    }

    if (text_equal_ignore_case(command, "PKGVERIFYALL")) {
        devil_package_verify_all();
        return 1;
    }

    if (starts_with(command, "PKGSEARCH ")) {
        const char *term = command + 10;
        while (*term == ' ')
            term++;
        devil_package_search(term);
        return 1;
    }

    if (text_equal_ignore_case(command, "PKGVERIFY")) {
        devil_package_verify(0);
        return 1;
    }

    if (text_equal_ignore_case(command, "PKGDETAIL")) {
        devil_package_detail(0);
        return 1;
    }

    if (text_equal_ignore_case(command, "PKGINSTALL")) {
        devil_package_install(0);
        return 1;
    }

    if (text_equal_ignore_case(command, "PKGREMOVE")) {
        devil_package_remove(0);
        return 1;
    }

    if (starts_with(command, "PKGVERIFY ")) {
        const char *name = command + 10;
        while (*name == ' ')
            name++;
        if (!name[0])
            gui_console_add_line("USAGE: PKGVERIFY name");
        else
            devil_package_verify(name);
        return 1;
    }

    if (starts_with(command, "PKGDETAIL ")) {
        const char *name = command + 10;
        while (*name == ' ')
            name++;
        if (!name[0])
            gui_console_add_line("USAGE: PKGDETAIL name");
        else
            devil_package_detail(name);
        return 1;
    }

    if (starts_with(command, "PKGINSTALL ")) {
        const char *name = command + 11;
        while (*name == ' ')
            name++;
        if (!name[0])
            gui_console_add_line("USAGE: PKGINSTALL name");
        else
            devil_package_install(name);
        return 1;
    }

    if (starts_with(command, "PKGREMOVE ")) {
        const char *name = command + 10;
        while (*name == ' ')
            name++;
        if (!name[0])
            gui_console_add_line("USAGE: PKGREMOVE name");
        else
            devil_package_remove(name);
        return 1;
    }

    if (text_equal_ignore_case(command, "PKGDISK")) {
        app_registry_show_status();
        return 1;
    }

    if (text_equal_ignore_case(command, "PKGTEST")) {
        gui_console_add_line("========== PACKAGE MANAGER TEST ==========");
        show_package_help();
        show_package_list();
        show_package_info("setup.exe");
        show_package_info("firefox.dmg");
        show_package_info("app.deb");
        show_browser_list();
        gui_console_add_line("PACKAGE MANAGER TEST COMPLETE");
        return 1;
    }

    if (text_equal_ignore_case(command, "PKGHELP")) {
        show_package_help();
        return 1;
    }

    if (text_equal_ignore_case(command, "PKGLIST")) {
        show_package_list();
        return 1;
    }

    if (text_equal_ignore_case(command, "BROWSERS")) {
        show_browser_list();
        return 1;
    }

    if (starts_with(command, "PKGINFO ")) {
        const char *filename = command + 8;

        if (*filename == '\0') {
            gui_console_add_line("USAGE: PKGINFO filename");
        } else {
            show_package_info(filename);
        }

        return 1;
    }

if (text_equal_ignore_case(command, "APPHELP")) {
        app_show_help();
        return 1;
    }

    if (text_equal_ignore_case(command, "APPSTORE")) {
        app_show_store();
        return 1;
    }

    if (text_equal_ignore_case(command, "APPLIST")) {
        app_show_list();
        return 1;
    }

    if (starts_with(command, "APPINFO ")) {
        const char *name = command + 8;
        while (*name == ' ')
            name++;

        if (!name[0])
            gui_console_add_line("USAGE: APPINFO name");
        else
            app_show_info(name);

        return 1;
    }

    if (starts_with(command, "APPINSTALL ")) {
        const char *name = command + 11;
        while (*name == ' ')
            name++;

        if (!name[0])
            gui_console_add_line("USAGE: APPINSTALL name");
        else
            app_install(name);

        return 1;
    }

    if (starts_with(command, "APPREMOVE ")) {
        const char *name = command + 10;
        while (*name == ' ')
            name++;

        if (!name[0])
            gui_console_add_line("USAGE: APPREMOVE name");
        else
            app_remove(name);

        return 1;
    }

    return 0;
}


/* ==================================================
 * DEVIL OS ALPHA 3.4
 * Public Application Manager registry interface.
 * All changes use the existing persistent registry.
 * ================================================== */

uint32_t packages_app_count(void)
{
    return (uint32_t)APP_COUNT;
}

int packages_app_get(uint32_t index, packages_app_info_t *out)
{
    app_registry_load();

    if (!out || index >= APP_COUNT)
        return 0;

    out->name = app_catalog[index].name;
    out->version = app_catalog[index].version;
    out->description = app_catalog[index].description;
    out->installed = app_catalog[index].installed;

    return 1;
}

/* Return 1 on success, 0 if already installed,
   -1 on storage failure, -2 for invalid index. */
int packages_app_install_index(uint32_t index)
{
    app_registry_load();

    if (index >= APP_COUNT)
        return -2;

    if (app_catalog[index].installed)
        return 0;

    app_catalog[index].installed = 1;

    if (!app_registry_save()) {
        app_catalog[index].installed = 0;
        return -1;
    }

    return 1;
}

/* Return 1 on success, 0 if not installed,
   -1 on storage failure, -2 if protected,
   -3 for invalid index. */
int packages_app_remove_index(uint32_t index)
{
    app_registry_load();

    if (index >= APP_COUNT)
        return -3;

    if (index == 0)
        return -2;

    if (!app_catalog[index].installed)
        return 0;

    app_catalog[index].installed = 0;

    if (!app_registry_save()) {
        app_catalog[index].installed = 1;
        return -1;
    }

    return 1;
}
