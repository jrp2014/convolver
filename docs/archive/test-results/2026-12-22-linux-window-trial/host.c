// SPDX-License-Identifier: GPL-2.0-or-later
// A stand-in for a plug-in host that knows nothing of XEmbed: a plain Xlib
// window with a child "plug-in area", whose window id goes to a second
// process (the window program) with one end of a socket pair.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>
extern char** environ;
int main(int argc, char** argv) {
    Display* d = XOpenDisplay(NULL);
    if (!d) return 1;
    int s = DefaultScreen(d);
    Window top = XCreateSimpleWindow(d, RootWindow(d, s), 40, 40, 620, 420, 0, 0, 0x303030);
    XStoreName(d, top, "Plain X11 host (no XEmbed)");
    Window area = XCreateSimpleWindow(d, top, 30, 60, 560, 330, 0, 0, 0x808080);
    XSelectInput(d, top, StructureNotifyMask | KeyPressMask);
    XMapWindow(d, area);
    XMapWindow(d, top);
    XSync(d, False);
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) return 2;
    char xid[32], fd[16];
    snprintf(xid, sizeof xid, "%lu", (unsigned long)area);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, pair[1], 3); // the window's end, as descriptor 3
    snprintf(fd, sizeof fd, "3");
    char* child_argv[] = {argv[1], xid, fd, NULL};
    pid_t pid;
    if (posix_spawn(&pid, argv[1], &fa, NULL, child_argv, environ) != 0) return 3;
    close(pair[1]);
    printf("host: window %s, child %d\n", xid, (int)pid);
    fflush(stdout);
    for (;;) { // show what the window program sends, and host key presses
        while (XPending(d)) {
            XEvent e;
            XNextEvent(d, &e);
            if (e.type == KeyPress) { printf("host: a key press reached the HOST window\n"); fflush(stdout); }
        }
        char buf[256];
        ssize_t n = recv(pair[0], buf, sizeof buf - 1, MSG_DONTWAIT);
        if (n == 0) { printf("host: window program closed its end\n"); break; }
        if (n > 0) { buf[n] = 0; printf("host: from window: %s", buf); fflush(stdout); }
        usleep(20000);
    }
    return 0;
}
