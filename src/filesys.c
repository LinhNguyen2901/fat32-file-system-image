#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include "lexer.h"
#include "filesys.h"

FILE * fp;
int exiting = 0;
Navigation navigation;

static const char *image_basename(const char *path) {
    const char *name = path;

    for (const char *p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            name = p + 1;
        }
    }
    return name;
}

static int parse_int(const char *text, int *value) {
    char *end;
    errno = 0;
    long number = strtol(text, &end, 10);
    if (end == text || *end != '\0' || errno == ERANGE ||
        number < INT_MIN || number > INT_MAX) {
        return 0;
    }
    *value = (int)number;
    return 1;
}

int main(int argc, char * argv[]) {
    if(argc != 2) {
        printf("invalid number of arguments.\n");
        return -1;
    } 

    if((fp = fopen(argv[1], "rb+")) == NULL) {
        perror(argv[1]);
        return -1;
    }
    if (!init_navigation(fp, &navigation)) {
        printf("filesys: invalid or unreadable FAT32 boot sector\n");
        fclose(fp);
        return -1;
    }
    const char *image_name = image_basename(argv[1]);
    while (!exiting) {
        if (strcmp(navigation.current_path, "/") == 0) {
            printf(CLR_EXEC"%s" CLR_DIR"/" CLR_RESET"> ", image_name);
        } else {
            printf(CLR_EXEC"%s" CLR_DIR"%s/" CLR_RESET"> ", 
                image_name, navigation.current_path);
        }

        char *input = get_input();
        tokenlist *tokens = get_tokens(input);
        parse_tokens(tokens);

        free(input);
        free_tokens(tokens);
        if (feof(stdin)) {
            break;
        }
    }
    free(navigation.open_files);
    fclose(fp);
    return 0;
}

int get_expected_args(const char *cmd) {
    if (cmd == NULL) {
        return -1;
    }
    if (strcmp(cmd, "info") == 0 ||
        strcmp(cmd, "exit") == 0 ||
        strcmp(cmd, "ls") == 0 ||
        strcmp(cmd, "lsof") == 0) {
        return 0;
    }
    if (strcmp(cmd, "cd") == 0 ||
        strcmp(cmd, "mkdir") == 0 ||
        strcmp(cmd, "creat") == 0 ||
        strcmp(cmd, "close") == 0 ||
        strcmp(cmd, "rm") == 0 || 
        strcmp(cmd, "rmdir") == 0) {
        return 1;
    }
    if (strcmp(cmd, "open") == 0 ||
        strcmp(cmd, "lseek") == 0 ||
        strcmp(cmd, "read") == 0 ||
        strcmp(cmd, "write") == 0 ||
        strcmp(cmd, "mv") == 0) {
        return 2;
    }
    return -1;
}

void parse_tokens(tokenlist* tokens) {
    if (tokens->size < 1) 
        return;

    char *cmd = tokens->items[0];

    int expected_args = get_expected_args(cmd);
    if (expected_args == -1) {
        printf("%s: command not found\n", cmd);
        return;
    }
    if (tokens->size-1 < expected_args) {
        printf("%s: missing arguments\n", cmd);
        return;
    }
    else if (tokens->size-1 > expected_args) {
        printf("%s: too many arguments\n", cmd);
        return;
    }

    if (strcmp(cmd, "info") == 0) {
        info_cmd(&navigation); 
    }
    else if (strcmp(cmd, "exit") == 0) {
        exiting = 1;
    }
    else if (strcmp(cmd, "ls") == 0) {
        ls_cmd(fp, &navigation);
    }
    else if (strcmp(cmd, "cd") == 0) {
        cd_cmd(fp, &navigation, tokens->items[1]);
    }
    else if (strcmp(cmd, "mkdir") == 0) {
        mkdir_cmd(fp, &navigation, tokens->items[1]);
    }
    else if (strcmp(cmd, "creat") == 0) {
        creat_cmd(fp, &navigation, tokens->items[1]);
    }
    else if (strcmp(cmd, "open") == 0) {
        open_cmd(fp, &navigation, tokens->items[1], tokens->items[2]);
    }
    else if (strcmp(cmd, "close") == 0) {
        close_cmd(fp, &navigation, tokens->items[1]);
    }
    else if (strcmp(cmd, "lsof") == 0) {
        lsof_cmd(&navigation);
    }
    else if (strcmp(cmd, "lseek") == 0) {
        int offset;
        if (!parse_int(tokens->items[2], &offset))
            printf("lseek: invalid or out-of-range integer: %s\n", tokens->items[2]);
        else
            lseek_cmd(fp, &navigation, tokens->items[1], offset);
    }
    else if (strcmp(cmd, "read") == 0) {
        int size;
        if (!parse_int(tokens->items[2], &size))
            printf("read: invalid or out-of-range integer: %s\n", tokens->items[2]);
        else
            read_cmd(fp, &navigation, tokens->items[1], size);
    }
    else if (strcmp(cmd, "write") == 0) {
        write_cmd(fp, &navigation, tokens->items[1], tokens->items[2]);
    }
    else if (strcmp(cmd, "mv") == 0) {
        mv_cmd(fp, &navigation, tokens->items[1], tokens->items[2]);
    }
    else if (strcmp(cmd, "rm") == 0) {
        rm_cmd(fp, &navigation, tokens->items[1]);
    }
    else if (strcmp(cmd, "rmdir") == 0) {
        rmdir_cmd(fp, &navigation, tokens->items[1]);
    }
}
