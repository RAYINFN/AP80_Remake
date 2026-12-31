// The startup shell execs this supervisor. Only a failed UI needs a shell again.
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int run_ui(void)
{
    pid_t pid = fork();
    if (pid < 0)
        return 126;
    if (!pid) {
        int fd = open("/tmp/ap80.err", O_CREAT | O_WRONLY | O_TRUNC, 0600);
        if (fd < 0 || dup2(fd, STDERR_FILENO) < 0)
            _exit(126);
        if (fd != STDERR_FILENO)
            close(fd);
        execl("/usr/bin/ap80", "/usr/bin/ap80", (char *)0);
        _exit(127);
    }

    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            exit(1);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

int main(void)
{
    unsigned failures = 0;
    for (;;) {
        struct timespec start, end;
        clock_gettime(CLOCK_MONOTONIC, &start);
        int code = run_ui();
        if (!code)
            return 0;
        clock_gettime(CLOCK_MONOTONIC, &end);
        char command[320];
        snprintf(command, sizeof command,
                 "{ date; echo 'exit %d'; head -n 20 /tmp/ap80.err; cat /proc/meminfo; "
                 "dmesg | tail -n 60; } >/data/last_exit.log 2>&1; sync; "
                 "killall apd wallconv >/dev/null 2>&1", code);
        system(command);
        failures = end.tv_sec - start.tv_sec < 60 ? failures + 1 : 0;
        sleep(failures > 3 ? 10 : 1);
    }
}
