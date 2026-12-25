#include <angos.h>
int main(void) {
    char line[128];
    ang_write("Input: ", 7);
    if (ang_readline(line, sizeof(line)) < 0) return 1;
    ang_write("Received: ", 10);
    return ang_puts(line) ? 1 : 0;
}
