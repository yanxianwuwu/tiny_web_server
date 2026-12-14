#include "csapp.h"
typedef struct nodeme{
    int fd;
    int is;
}nodeme ;
void push_nm(int fd,int* tail,int*head,nodeme*nm){
    nm[*tail].fd=fd;
    nm[*tail].is=1;
    (*tail)++;
    if((*tail)>2) (*tail)-=3;
}
int get_nm(int fd,int *head,nodeme *nm){
    if(nm[*head].is){
        printf("get   %d\n",nm[*head].fd);
        nm[*head].is=0;
        (*head)++;
        if(*head >2) *head-=3;
        return 1;
    }
    return 0;
}
int main(){
    int tail=0,head=0,fd;
    struct nodeme nm[3];

    while(1){
    scanf("%d",&fd);
    while(head==tail&&nm[head].is); //如果工作队列已满就等待get,
    push_nm(fd,&tail,&head,nm);
    printf("push:  %d\n",fd);
    while(get_nm(fd,&head,nm));
    printf("#####\nhead=%d tail=%d\n",head,tail);
}
}

//工作队列，工作线程，
//工作队列维护 队列满了，工作线程堵塞