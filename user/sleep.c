#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(int argc, char* argv[]){

    if(argc < 2){
        fprintf(2,"error\n");
        exit(1);
    }
    for(int i = 1; i < argc; i++){
        pause(atoi(argv[i]));
    }
    exit(0);
}