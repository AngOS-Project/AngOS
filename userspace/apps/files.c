#include <angos.h>
static int same(const char *a,const char *b) { while (*a && *a==*b) { ++a; ++b; } return *a==*b; }
static int usage(void) { ang_puts("Usage: files list [path] | view <path> | copy <source> <destination> | remove <path> | mkdir <path> | rmdir <path>"); return 1; }
int main(int argc,char **argv) {
    if (argc < 2) return usage();
    if (same(argv[1],"list")) {
        if (argc > 3) return usage();
        int fd=ang_opendir(argc==3?argv[2]:"/vol/A");
        if(fd<0) return 1;
        ang_dir_entry e; int r;
        while((r=ang_readdir(fd,&e))>0) {
            ang_write(e.name,ang_strlen(e.name));
            if(e.type==ANG_DIRECTORY) ang_write("/",1);
            ang_write("\n",1);
        }
        return ang_close(fd)||r<0;
    }
    if (same(argv[1],"view")) {
        if(argc!=3) return usage();
        int fd=ang_open(argv[2],ANG_READ); if(fd<0) return 1;
        char b[512]; long n;
        while((n=ang_file_read(fd,b,sizeof(b)))>0)
            if(ang_write(b,(size_t)n)!=n) { ang_close(fd); return 1; }
        return ang_close(fd)||n<0;
    }
    if (same(argv[1],"copy")) {
        if(argc!=4) return usage();
        ang_file_info info;
        if(ang_stat(argv[3],&info)==0) return 1;
        int in=ang_open(argv[2],ANG_READ); if(in<0) return 1;
        int out=ang_open(argv[3],ANG_WRITE|ANG_CREATE);
        if(out<0) { ang_close(in); return 1; }
        char b[512]; long n; int failed=0;
        while((n=ang_file_read(in,b,sizeof(b)))>0) {
            size_t pos=0;
            while(pos<(size_t)n) {
                long w=ang_file_write(out,b+pos,(size_t)n-pos);
                if(w<=0) { failed=1; break; }
                pos+=(size_t)w;
            }
            if(failed) break;
        }
        if(n<0) failed=1;
        if(ang_close(in)) failed=1;
        if(ang_close(out)) failed=1;
        if(failed) ang_remove(argv[3]);
        return failed;
    }
    if(argc!=3) return usage();
    if(same(argv[1],"remove")) return ang_remove(argv[2])!=0;
    if(same(argv[1],"mkdir")) return ang_mkdir(argv[2])!=0;
    if(same(argv[1],"rmdir")) return ang_rmdir(argv[2])!=0;
    return usage();
}
