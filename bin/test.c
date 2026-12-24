#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stddef.h>
#include <vector.h>
#include <sys/limits/proc.h>
#include <sys/limits/fs.h>

#define DEBUG(x, msg) write(x, msg, strlen(msg))

static int32_t serial_fd;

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

static uint8_t check_builtins(char* line) {
    if (strncmp(line, "exit", 4) == 0) {
        exit(0);
    } else if (strncmp(line, "cd ", 3) == 0) {
        // dispatch cd command

        return 1;
    }

    return 0;
}

static int32_t dispatch_command(char* line) {
    vector_t argv_vec = strtok(line, ' ');
    
    size_t argv_size = argv_vec.size + 1 > PROC_MAX_ARGV ? PROC_MAX_ARGV : argv_vec.size + 1;
    char* argv[argv_size];

    for (size_t i = 0; i < argv_size - 1; ++i) {
        char** entry = (char**)vector_get(&argv_vec, i);
        if (!entry)
            return -1;

        char* argv_i = *entry;

        argv[i] = argv_i;
    }

    argv[argv_size] = NULL;

    char path[FS_MAX_PATH_LENGTH] = { 0 };
    strcpy(path, "/bin/");
    strcat(path, argv[0]);

    int32_t child_pid = fork();
    if (child_pid < 0) {
        fprintf(serial_fd, "fork failed\n");
        return -1;
    } else if (child_pid == 0) {
        if (execve(path, (const char**)argv) < 0) {
            fprintf(serial_fd, "execve failed\n");
            exit(1);
        }
    } else {
        int32_t ret;
        if (waitpid(child_pid, &ret, 0) < 0) {
            fprintf(serial_fd, "waitpid failed\n");
            return -1;
        }

        return ret;
    }
    
    return -1;
}

int main() {
    serial_fd = open("/dev/serial", O_WRONLY, 0);
    
    int32_t input_fd = open("/dev/input", O_RDONLY, 0);
    if (input_fd < 0)
        return 0;
    
    while (1) {
        fprintf(serial_fd, ">> "); 
        char buffer[512];
        intptr_t bytes_read = readline(input_fd, buffer, sizeof(buffer));
        if (bytes_read < 0) {
            strcpy(buffer, "error");
        }

        uint8_t builtin = check_builtins(buffer);
        if (builtin)
            continue;

        int32_t child_ret = dispatch_command(buffer);
        fprintf(serial_fd, "child returned with status %d\n", child_ret);
    }

    close(serial_fd);
    close(input_fd);
}
