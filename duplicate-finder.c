/* Find files with identical contents. Nothing is ever changed or deleted. */

#define _XOPEN_SOURCE 700

#include <errno.h>
#include <ftw.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum { BUFFER_SIZE = 65536, MAX_OPEN_FOLDERS = 32 };

typedef struct {
    char *path;
    off_t size;
    dev_t device;
    ino_t inode;
    uint64_t hash;
    bool skip; /* Unreadable, or already printed in a group. */
} File;

static File *files;
static size_t file_count;
static size_t file_capacity;

/* Called by nftw() for everything it finds. Remembers non-empty regular files. */
static int add_file(const char *path, const struct stat *info, int type, struct FTW *position)
{
    (void)position;

    if (type == FTW_DNR || type == FTW_NS) {
        fprintf(stderr, "Cannot read %s\n", path);
        return 0;
    }
    if (type != FTW_F || !S_ISREG(info->st_mode) || info->st_size == 0)
        return 0;

    if (file_count == file_capacity) {
        size_t capacity = file_capacity ? file_capacity * 2 : 1024;
        File *grown = realloc(files, capacity * sizeof *files);
        if (!grown)
            return -1;
        files = grown;
        file_capacity = capacity;
    }

    char *copy = strdup(path);
    if (!copy)
        return -1;

    files[file_count++] = (File){
        .path = copy,
        .size = info->st_size,
        .device = info->st_dev,
        .inode = info->st_ino,
    };
    return 0;
}

/* Order by size, then hash, then path, so possible duplicates sit together. */
static int compare_files(const void *left, const void *right)
{
    const File *a = left;
    const File *b = right;

    if (a->size != b->size)
        return a->size < b->size ? -1 : 1;
    if (a->hash != b->hash)
        return a->hash < b->hash ? -1 : 1;
    return strcmp(a->path, b->path);
}

/* FNV-1a. It only narrows the search: same_contents() makes the decision. */
static void hash_file(File *file)
{
    unsigned char buffer[BUFFER_SIZE];
    uint64_t hash = 14695981039346656037u;
    size_t length;

    FILE *stream = fopen(file->path, "rb");
    if (!stream) {
        fprintf(stderr, "Cannot read %s: %s\n", file->path, strerror(errno));
        file->skip = true;
        return;
    }

    while ((length = fread(buffer, 1, sizeof buffer, stream)) > 0) {
        for (size_t i = 0; i < length; i++)
            hash = (hash ^ buffer[i]) * 1099511628211u;
    }

    if (ferror(stream)) {
        fprintf(stderr, "Cannot read %s\n", file->path);
        file->skip = true;
    }
    fclose(stream);
    file->hash = hash;
}

static bool same_contents(const char *first_path, const char *second_path)
{
    unsigned char first_buffer[BUFFER_SIZE];
    unsigned char second_buffer[BUFFER_SIZE];
    bool same = false;

    FILE *first = fopen(first_path, "rb");
    FILE *second = fopen(second_path, "rb");

    if (first && second) {
        size_t first_length;
        size_t second_length;
        do {
            first_length = fread(first_buffer, 1, BUFFER_SIZE, first);
            second_length = fread(second_buffer, 1, BUFFER_SIZE, second);
            same = first_length == second_length
                && memcmp(first_buffer, second_buffer, first_length) == 0;
        } while (same && first_length > 0);

        if (ferror(first) || ferror(second))
            same = false;
    }

    if (first)
        fclose(first);
    if (second)
        fclose(second);
    return same;
}

/* Hard links are one file with several names, so they waste no space. */
static bool is_hard_link(const File *a, const File *b)
{
    return a->device == b->device && a->inode == b->inode;
}

/* Hash only the files that share their size with another file. */
static void hash_candidates(void)
{
    for (size_t i = 0; i < file_count; i++) {
        bool matches_previous = i > 0 && files[i].size == files[i - 1].size;
        bool matches_next = i + 1 < file_count && files[i].size == files[i + 1].size;
        if (matches_previous || matches_next)
            hash_file(&files[i]);
    }
}

/* Print each group of duplicates and return the bytes the extra copies use. */
static uint64_t print_groups(void)
{
    uint64_t wasted = 0;

    for (size_t i = 0; i < file_count; i++) {
        if (files[i].skip)
            continue;

        bool group_started = false;
        for (size_t j = i + 1; j < file_count; j++) {
            if (files[j].size != files[i].size || files[j].hash != files[i].hash)
                break;
            if (files[j].skip)
                continue;
            if (is_hard_link(&files[i], &files[j])) {
                files[j].skip = true;
                continue;
            }
            if (!same_contents(files[i].path, files[j].path))
                continue;

            if (!group_started) {
                printf("%jd bytes each:\n  %s\n", (intmax_t)files[i].size, files[i].path);
                group_started = true;
            }
            printf("  %s\n", files[j].path);
            files[j].skip = true;
            wasted += (uint64_t)files[j].size;
        }
        if (group_started)
            putchar('\n');
    }
    return wasted;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s FOLDER\n", argv[0]);
        return 2;
    }

    /* FTW_PHYS: do not follow symbolic links. */
    if (nftw(argv[1], add_file, MAX_OPEN_FOLDERS, FTW_PHYS) != 0) {
        fprintf(stderr, "Cannot scan %s: %s\n", argv[1], strerror(errno));
        return 1;
    }

    if (file_count > 0) {
        qsort(files, file_count, sizeof *files, compare_files);
        hash_candidates();
        qsort(files, file_count, sizeof *files, compare_files);
    }

    uint64_t wasted = print_groups();
    printf("%zu files scanned, %.1f MB used by extra copies\n", file_count, (double)wasted / 1e6);

    for (size_t i = 0; i < file_count; i++)
        free(files[i].path);
    free(files);
    return 0;
}
