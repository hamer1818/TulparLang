// Olcum sarmalayicisi: hedefi kosar, stderr'in son satirina "<us> <tepe KB>" yazar.
// Ayri program: Python'dan olculen ru_maxrss catallanan Python'u da sayar.
#include <stdio.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
int main(int c, char **v) {
    struct timespec a, b; struct rusage u; int st = 0;
    if (c < 2) return 2;
    clock_gettime(CLOCK_MONOTONIC, &a);
    pid_t p = fork();
    if (p == 0) { execv(v[1], v + 1); _exit(127); }
    if (wait4(p, &st, 0, &u) < 0) return 3;
    clock_gettime(CLOCK_MONOTONIC, &b);
    fprintf(stderr, "\n%ld %ld\n", (b.tv_sec - a.tv_sec) * 1000000L + (b.tv_nsec - a.tv_nsec) / 1000, u.ru_maxrss);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 99;
}
