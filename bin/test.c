#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>
#include <vector.h>
#include <sys/signals.h>
#include <sys/limits/proc.h>
#include <sys/limits/fs.h>

static int32_t serial_fd;

static char** get_argv(char* line) {
    vector_t argv_vec = strtok(line, ' ');
    size_t argv_size = argv_vec.size + 1 > PROC_MAX_ARGV ? PROC_MAX_ARGV : argv_vec.size + 1;
    char** argv = malloc(sizeof(char*) * argv_size);
    if (!argv)
        goto cleanup;

    for (size_t i = 0; i < argv_size - 1; ++i) {
        char** entry = (char**)vector_get(&argv_vec, i);
        if (!entry)
            goto cleanup;

        char* argv_i = *entry;

        argv[i] = argv_i;
    }

    argv[argv_size - 1] = NULL;

    return argv;

cleanup:
    vector_free(&argv_vec);
    free(argv);
    return NULL;
}

static intptr_t readline(int32_t fd, char* buffer, size_t size) {
    if (size == 0)
        return 0;

    char c; 
    intptr_t bytes_read = 0;
    
    while (bytes_read < size - 1) {
        char c;
        intptr_t ret = read(fd, &c, 1);

        if (ret < 0) {
            buffer[bytes_read] = '\0';
            return -1;
        }

        if (ret == 0)
            break;

        if (c == '\n' || c == '\r' || c == '\0')
            break;

        buffer[bytes_read++] = c;

        // echo
        write(serial_fd, &c, 1);
    }
    
    c = '\n';
    write(serial_fd, &c, 1);

    buffer[bytes_read] = '\0';
    
    return bytes_read;
}

static int8_t check_builtins(char* line) {
    if (strncmp(line, "exit", 4) == 0) {
        exit(0);
    } else if (strncmp(line, "cd", 2) == 0) {
        char** argv = get_argv(line);
        if (!argv)
            return -1;

        char* new_path;
        if (argv[1] != NULL)
            new_path = argv[1];
        else {
            new_path = malloc(2);
            strncpy(new_path, "/", 2);
        }

        if (!new_path) {
            free(argv);
            return -1;
        }
        
        int32_t ret = chdir(new_path);
        if (ret < 0) {
            free(argv);
            return -1;
        }

        return 1;
    }

    return 0;
}

static int32_t dispatch_command(char* line) {
    int32_t ret = -1; 
    char** argv = get_argv(line);
    if (!argv || !argv[0])
        goto cleanup;

    char path[FS_MAX_PATH_LENGTH] = { 0 };
    strcpy(path, "/bin/");
    strcat(path, argv[0]);

    int32_t child_pid = fork();
    if (child_pid < 0) {
        fprintf(serial_fd, "fork failed\n");
        goto cleanup;
    } else if (child_pid == 0) {
        if (execve(path, (const char**)argv) < 0) {
            fprintf(serial_fd, "execve failed\n");
            exit(1);
        }
    } else {
        int32_t child_ret;
        if (waitpid(child_pid, &child_ret, 0) < 0) {
            fprintf(serial_fd, "waitpid failed\n");
            goto cleanup;
        }
        
        ret = child_ret;
        goto cleanup;
    }
    
cleanup:
    free(argv);
    return ret;
}

static void print_prompt() {
    char buffer[FS_MAX_PATH_LENGTH];
    if (getcwd(buffer, FS_MAX_PATH_LENGTH))
        printf(buffer);
    printf(" >> ");
}

int main() {
    int32_t input_fd = open("/dev/input", O_RDONLY, 0);
    if (input_fd < 0)
        return 1;
    
    serial_fd = open("/dev/serial", O_WRONLY, 0);
    if (serial_fd < 0)
        return 1;
    
    input_fd = dup(input_fd);
    if (input_fd < 0)
        return 1;

    if (dup2(serial_fd, STDOUT_FILENO) < 0)
        return 1;

    if (dup2(input_fd, STDIN_FILENO) < 0)
        return 1;
    
    while (1) {
        print_prompt();
        
        char buffer[512];
        intptr_t bytes_read = readline(input_fd, buffer, sizeof(buffer));
        if (bytes_read < 0) {
            strcpy(buffer, "error");
        }

        uint8_t builtin = check_builtins(buffer);
        if (builtin == 1)
            continue;
        else if (builtin == -1) {
            printf("error\n");
            continue;
        }

        int32_t child_ret = dispatch_command(buffer);

        if (WTERMSIG(child_ret))
            printf("child was terminated with signo %d\n", WTERMSIG(child_ret));
        else
            printf("child returned with status %d\n", WEXITSTATUS(child_ret));
    }

    close(serial_fd);
    close(input_fd);
}
