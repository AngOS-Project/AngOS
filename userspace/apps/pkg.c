#include <angos.h>
static int same(const char *a,const char *b) {
    while (*a && *b) { char x=*a++,y=*b++; if(x>='a'&&x<='z') x-=32; if(y>='a'&&y<='z') y-=32; if(x!=y) return 0; }
    return !*a&&!*b;
}
static int valid(const char *s,size_t max) {
    size_t n=0;
    while(s[n]) { char c=s[n]; if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.')) return 0; ++n; }
    return n>0&&n<=max;
}
static int name_valid(const char *s) {
    if(!valid(s,8)) return 0;
    while(*s) if(*s++=='.') return 0;
    return 1;
}
static int file_valid(const char *s) {
    const char *name=s;
    if(!valid(s,12)) return 0;
    size_t base=0,ext=0; int dot=0;
    while(*s) { if(*s=='.') { if(dot||!base) return 0; dot=1; } else if(dot) ++ext; else ++base; ++s; }
    if(base>8||ext!=3) return 0;
    size_t n=ang_strlen(name);
    return same(name+n-3,"ELF");
}
static int path(char *out,const char *prefix,const char *name,const char *suffix) {
    size_t n=0;
    while(*prefix) { if(n>=255) return 0; out[n++]=*prefix++; }
    while(*name) { if(n>=255) return 0; out[n++]=*name++; }
    while(*suffix) { if(n>=255) return 0; out[n++]=*suffix++; }
    out[n]=0; return 1;
}
static int read_all(const char *p,char *b,size_t cap) {
    int fd=ang_open(p,ANG_READ); if(fd<0) return -1;
    size_t n=0; long r=0;
    while(n<cap-1&&(r=ang_file_read(fd,b+n,cap-1-n))>0) n+=(size_t)r;
    char extra;
    if(n==cap-1&&ang_file_read(fd,&extra,1)>0) r=-1;
    int c=ang_close(fd); if(r<0||c) return -1;
    b[n]=0; return (int)n;
}
static int write_all(int fd,const char *b,size_t n) {
    size_t p=0;
    while(p<n) { long r=ang_file_write(fd,b+p,n-p); if(r<=0) return -1; p+=(size_t)r; }
    return 0;
}
static int copy(const char *src,const char *dst) {
    ang_file_info info; if(ang_stat(dst,&info)==0) return -1;
    int in=ang_open(src,ANG_READ); if(in<0) return -1;
    int out=ang_open(dst,ANG_WRITE|ANG_CREATE); if(out<0) { ang_close(in); return -1; }
    char b[512]; long n; int failed=0;
    while((n=ang_file_read(in,b,sizeof(b)))>0) if(write_all(out,b,(size_t)n)) { failed=1; break; }
    if(n<0) failed=1;
    if(ang_close(in)) failed=1;
    if(ang_close(out)) failed=1;
    if(failed) ang_remove(dst);
    return failed?-1:0;
}
typedef struct { char *name,*version,*file,*depends; } manifest;
static int parse(char *text,manifest *m) {
    *m=(manifest){0}; char *p=text;
    while(*p) {
        char *line=p; while(*p&&*p!='\n') ++p;
        if(*p) *p++=0;
        size_t n=ang_strlen(line); if(n&&line[n-1]=='\r') line[--n]=0;
        char *eq=line; while(*eq&&*eq!='=') ++eq;
        if(!*eq) return 0; *eq++=0;
        char **slot=0;
        if(same(line,"name")) slot=&m->name;
        else if(same(line,"version")) slot=&m->version;
        else if(same(line,"file")) slot=&m->file;
        else if(same(line,"depends")) slot=&m->depends;
        else return 0;
        if(*slot) return 0; *slot=eq;
    }
    return m->name&&name_valid(m->name)&&m->version&&valid(m->version,16)&&m->file&&file_valid(m->file);
}
static int installed(const char *name) {
    char p[256]; ang_file_info i;
    return path(p,"/vol/A/PKG/",name,".PKG")&&
        ang_stat(p,&i)==0&&i.type==ANG_FILE;
}
static int record_name(const char *name) {
    size_t n=ang_strlen(name);
    return n>4&&same(name+n-4,".PKG");
}
static int deps(const char *s,int check,const char *target) {
    if(!s||!*s) return 1;
    while(*s) {
        char n[9]; size_t i=0;
        while(*s&&*s!=',') { if(i==8) return 0; n[i++]=*s++; }
        n[i]=0; if(!name_valid(n)) return 0;
        if(check&&!installed(n)) return 0;
        if(target&&same(n,target)) return 0;
        if(*s==',') { ++s; if(!*s) return 0; }
    }
    return 1;
}
static int ensure_registry(void) {
    ang_file_info i;
    if(ang_stat("/vol/A/PKG",&i)==0) return i.type==ANG_DIRECTORY?0:-1;
    return ang_mkdir("/vol/A/PKG");
}
static int install(const char *manifest_path) {
    char raw[1024],text[1024],source[256],dest[256],record[256];
    int n=read_all(manifest_path,raw,sizeof(raw)); if(n<=0) return 1;
    for(int i=0;i<=n;++i) text[i]=raw[i];
    manifest m; if(!parse(text,&m)||installed(m.name)||!deps(m.depends,1,0)) return 1;
    if(ensure_registry()||!path(source,"/vol/A/APPS/",m.file,"")||
       !path(dest,"/vol/A/",m.name,".ELF")||!path(record,"/vol/A/PKG/",m.name,".PKG")) return 1;
    if(copy(source,dest)) return 1;
    int fd=ang_open(record,ANG_WRITE|ANG_CREATE); if(fd<0) { ang_remove(dest); return 1; }
    int failed=write_all(fd,raw,(size_t)n); if(ang_close(fd)) failed=1;
    if(failed) { ang_remove(record); ang_remove(dest); return 1; }
    return 0;
}
static int remove_package(const char *name) {
    if(!name_valid(name)||!installed(name)) return 1;
    int dir=ang_opendir("/vol/A/PKG"); if(dir<0) return 1;
    ang_dir_entry e; int r,blocked=0;
    while((r=ang_readdir(dir,&e))>0) {
        if(e.type!=ANG_FILE||!record_name(e.name)) continue;
        char p[256],raw[1024],text[1024];
        if(!path(p,"/vol/A/PKG/",e.name,"")) { blocked=1; break; }
        int n=read_all(p,raw,sizeof(raw)); if(n<=0) { blocked=1; break; }
        for(int i=0;i<=n;++i) text[i]=raw[i];
        manifest m;
        if(!parse(text,&m)) { blocked=1; break; }
        if(!same(m.name,name)&&!deps(m.depends,0,name)) { blocked=1; break; }
    }
    if(ang_close(dir)||r<0||blocked) return 1;
    char exe[256],record[256],raw[1024];
    if(!path(exe,"/vol/A/",name,".ELF")||
       !path(record,"/vol/A/PKG/",name,".PKG")) return 1;
    int length=read_all(record,raw,sizeof(raw));
    if(length<=0||ang_remove(record)) return 1;
    if(ang_remove(exe)==0) return 0;
    int fd=ang_open(record,ANG_WRITE|ANG_CREATE);
    if(fd<0) return 1;
    write_all(fd,raw,(size_t)length);
    ang_close(fd);
    return 1;
}
static int usage(void) { ang_puts("Usage: package install <manifest> | remove|uninstall <name> | list|ls | info|show <name>"); return 1; }
int main(int argc,char **argv) {
    if(argc<2) return usage();
    if(same(argv[1],"install")&&argc==3) return install(argv[2]);
    if((same(argv[1],"remove")||same(argv[1],"uninstall")||same(argv[1],"un"))&&argc==3) return remove_package(argv[2]);
    if((same(argv[1],"info")||same(argv[1],"show"))&&argc==3&&name_valid(argv[2])) {
        char p[256],b[1024]; if(!path(p,"/vol/A/PKG/",argv[2],".PKG")) return 1;
        int n=read_all(p,b,sizeof(b)); return n<0||ang_write(b,(size_t)n)!=n;
    }
    if((same(argv[1],"list")||same(argv[1],"ls"))&&argc==2) {
        int d=ang_opendir("/vol/A/PKG"); if(d<0) return 1;
        ang_dir_entry e; int r;
        while((r=ang_readdir(d,&e))>0)
            if(e.type==ANG_FILE&&record_name(e.name)) ang_puts(e.name);
        return ang_close(d)||r<0;
    }
    return usage();
}
