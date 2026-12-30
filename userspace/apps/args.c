#include <angos.h>
int main(int argc, char **argv) {
    for (int i = 0; i < argc; ++i)
        if (ang_puts(argv[i])) return 1;
    return 0;
}
