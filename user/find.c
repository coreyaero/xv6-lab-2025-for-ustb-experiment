#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "kernel/stat.h"
#include "kernel/fs.h"
#include "kernel/param.h"
#include "user/user.h"

char* filename;
char flag;
char* args[MAXARG];
int argidx;

const int MAXBUFF = 512;

void find(char* path);
char* getname(char* path);

int 
main(int argc, char* argv[]){
    if(argc < 3 || argc == 4){
        fprintf(2,"find: argument error");
        exit(1);
    }
    filename = argv[2];
    if(argc > 4 && !strcmp(argv[3],"-exec")){
        for(argidx = 0; argidx < argc - 4; argidx++) args[argidx] = argv[argidx + 4];
        flag = 1;
    }
    else flag = 0;
    find(argv[1]);
}

void 
find(char* path){
    int fd;
    struct stat st;
    struct dirent de;

    char buf[MAXBUFF];

    if((fd = open(path,O_RDONLY)) < 0){
        fprintf(2,"find: failed to open \"%s\"",path);
        return;
    }
    if(fstat(fd, &st) < 0){
        fprintf(2,"find: failed to stat");
        return;
    }
    switch(st.type){
        case T_DEVICE:
        case T_FILE:
            if(!strcmp(getname(path),filename)) {
                if(flag) {
                    int pid = fork();
                    if(pid > 0){
                        wait(0);
                    }
                    else{
                        args[argidx] = path;
                        args[argidx + 1] = 0;
                        exec(args[0], args);
                        exit(0);
                    }
                } //-exec
                else printf("%s\n",path);
            }
                
            break;
        case T_DIR:
            if(strlen(path) + 1 + DIRSIZ + 1 > MAXBUFF){
                fprintf(2,"find: path too long");
                break;
            }
            strcpy(buf,path);
            char* p = buf + strlen(buf);
            *p++ = '/';
            while(read(fd,&de,sizeof(de))){
                if(!de.inum || !strcmp(de.name,".") || !strcmp(de.name,"..")) continue;
                memmove(p, de.name, DIRSIZ);
                p[DIRSIZ] = '\0';
                find(buf);
            }
    }
    close(fd);
}

char*
getname(char* path){
    if(path == 0) return 0;
    char* p = path + strlen(path);
    while(--p >= path && *p != '/');
    p++;
    return p;
}

