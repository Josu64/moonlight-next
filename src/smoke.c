#include <gnu/libc-version.h>
#include <stdio.h>
#include <sys/utsname.h>
#include <unistd.h>

int main(void)
{
    struct utsname system;

    if (uname(&system) != 0) {
        perror("uname");
        return 1;
    }

    if (printf("system=%s %s %s\nglibc=%s\nuid=%lu\n",
               system.sysname, system.release, system.machine,
               gnu_get_libc_version(), (unsigned long)getuid()) < 0 ||
        puts("moonlight-smoke: ok") == EOF || fflush(stdout) == EOF) {
        return 1;
    }

    return 0;
}
