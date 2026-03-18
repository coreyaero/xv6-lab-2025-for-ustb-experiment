#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"



char seps[] = " -\r\t\n./,";
char nums[] = "0123456789";



void
sixfive(int fd){
    char buf;
    long num = 0;
    int state = 1; //-1 broken, 0 is num, 1 is new
    while(read(fd, &buf, 1) > 0){
        if(strchr(seps,buf)){
            if(!state && !(num % 5 && num % 6)) 
                fprintf(1,"%ld\n",num);
            state = 1;
            num = 0;
        }
        else if(state == -1);
        else{
            state = 0;
            if(strchr(nums,buf)) {
                num = num * 10 + buf - '0';
                continue;
            }
            state = -1;
        }
    }
    if(!state && !(num % 5 && num % 6)) fprintf(1,"%ld\n",num);
}

int
main(int argc, char* argv[]){
    if(argc < 2){
        sixfive(0);
        exit(0);
    }
    int fd;
    for(int i = 1; i < argc; i++){
        if((fd = open(argv[i],O_RDONLY)) >= 0){
            sixfive(fd);
            close(fd);
        }
        else fprintf(2,"sixfive: read error\n");
    }
    
    exit(0);
}