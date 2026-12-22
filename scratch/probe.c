// SPDX-License-Identifier: GPL-2.0-or-later
// Scratch: does recv() after another thread's shutdown(SHUT_RDWR) return at once?
#include <pthread.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>
static int fds[2];
static int delay_us;
static void* reader(void* arg) {
    (void)arg;
    usleep(delay_us);
    char c;
    long n = recv(fds[1], &c, 1, 0);
    printf("  recv returned %ld\n", n);
    fflush(stdout);
    return 0;
}
int main(void) {
    for (int mode = 0; mode < 2; ++mode) {
        socketpair(AF_UNIX, SOCK_STREAM, 0, fds);
        delay_us = mode == 0 ? 200000 : 0; // 0: shutdown first; 1: recv first
        printf("%s\n", mode == 0 ? "shutdown, then recv" : "recv, then shutdown");
        fflush(stdout);
        pthread_t t;
        pthread_create(&t, 0, reader, 0);
        if (mode == 1)
            usleep(200000);
        int r = shutdown(fds[1], SHUT_RDWR);
        printf("  shutdown returned %d\n", r);
        fflush(stdout);
        alarm(5);
        pthread_join(t, 0);
        alarm(0);
        close(fds[0]);
        close(fds[1]);
    }
    return 0;
}
