//线程池实现的
#include "csapp.h"
#include<signal.h>
#define BLKSIZE 8192 //通过read+writen来响应http静态内容，每次循环read读取的空间大小
#define NTHREADS 4 //工作线程个数
#define CAPACITY 1024
pthread_mutex_t cgi_lock=PTHREAD_MUTEX_INITIALIZER;
volatile sig_atomic_t running=1;
void handle_signle(int sig){
    running=0;
}
void server_dynamic(int fd,char *filename,char *cgiargs); //通过派生一个子进程，在子进程的上下文运行一个gui程序，来提供各种动态内容
void get_filetype(char *filename,char *filetype); //解析文件路径，给出类型
void server_static(int fd,char* filename,int st_size); //发送一个http响应，提供五种常见的静态文件
void read_requesthdrs(rio_t * rio); //因为只解析请求行里的get请求，所以请求头的内容可以忽略，处理至请求报文的空行就行了
void clienterror(int fa,char *cause,char *errnum,char *shortmsg,char *longmsg ); //响应头要服务器提供三位状态码
int parse_uri(char *uri,char *filename,char *cgiargs ); //解析uri
void doit(int fd);//实际处理http请求的集合
typedef struct{
    int fd_node[CAPACITY];
    int head;
    int tail;
    int count;
    pthread_mutex_t lock; //保护上面的字段正常运行
    pthread_cond_t not_empty; //队列非空
    pthread_cond_t not_full; //队列非满
    int shutdown; //退出标志
}queue_me;

int get_work(queue_me *q){
    pthread_mutex_lock(&q->lock); //上锁

    while(q->count==0&&!q->shutdown) //空就等
    pthread_cond_wait(&q->not_empty,&q->lock);


    if(q->count==0&&q->shutdown) //没任务且关了，退出
    {
        pthread_mutex_unlock(&q->lock); //开锁
        return -1;
    }

    int fd=q->fd_node[q->head];
    q->head=(q->head+1)%CAPACITY;
    q->count--;
    pthread_cond_signal(&q->not_full); //叫醒可能堵塞的生产者

    pthread_mutex_unlock(&q->lock); // 解锁
    return fd;
}
void push_work(queue_me *q,int fd){
    pthread_mutex_lock(&q->lock);   
    while(q->count==CAPACITY && !q->shutdown){ //满了就等
        pthread_cond_wait(&q->not_full,&q->lock);
    }
    if(q->shutdown){ //停了就不放了
        pthread_mutex_unlock(&q->lock);
        close(fd);
        return ;
    }
    q->fd_node[q->tail]=fd;
    q->tail=(q->tail+1)%CAPACITY;
    q->count++;
    pthread_cond_signal(&q->not_empty); //叫醒一个等任务的消费者

    pthread_mutex_unlock(&q->lock); //????
}
void *worker_func(void *arg) //工作线程
{
    queue_me*q=(queue_me*)arg;
    while(1){
        int fd=get_work(q);
        if(fd == -1) break;
        doit(fd);
        close(fd);
    }
    return NULL;
}
int main(int argc,char ** argv){
    if(argc!=2){
        fprintf(stderr,"user: %s <port>\n",argv[0]);
        exit(1);
    }
    signal(SIGPIPE,SIG_IGN);
    struct sigaction sa;
    memset(&sa,0,sizeof(sa));
    sa.sa_handler=handle_signle;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags=0;
    sigaction(SIGINT,&sa,NULL); //ctrl+c
    sigaction(SIGTERM,&sa,NULL); //kill

    int listen_fd=-1,connect_fd=-1;
    socklen_t client_len;
    char client_host[MAXLINE],client_port[MAXLINE];
    struct sockaddr_storage client_addr;
    listen_fd=Open_listenfd(argv[1]);
    
    queue_me q;
    q.head=q.tail=q.count=0;
    q.shutdown=0;
    pthread_mutex_init(&q.lock,NULL);
    pthread_cond_init(&q.not_empty,NULL);
    pthread_cond_init(&q.not_full,NULL);
    pthread_t tids[NTHREADS];
    for(int i=0;i<NTHREADS;i++){
        if(pthread_create(&tids[i],NULL,worker_func,&q)!=0){
            perror("pthread_create");
            exit(1);
        };
    }
    
    
    while(running){
        client_len=sizeof(struct sockaddr_storage);
        connect_fd=accept(listen_fd,(SA*)&client_addr,&client_len); 
        if(connect_fd<0){
            if(errno ==EINTR){
                continue; //不是真打断，返回while()判断
            }
            unix_error("accept error");
        }
        Getnameinfo((SA*) &client_addr,client_len,client_host,MAXLINE,client_port,MAXLINE,0);//获取http请求
        fprintf(stdout,"Accepted connect from ( %s  %s  ) \n",client_host,client_port);
        push_work(&q,connect_fd);
    }
    pthread_mutex_lock(&q.lock);
    q.shutdown = 1;
    pthread_cond_broadcast(&q.not_empty);  // 叫醒所有等任务的
    pthread_cond_broadcast(&q.not_full);   // 叫醒可能等空位的
    pthread_mutex_unlock(&q.lock);

    for (int i = 0; i < NTHREADS; i++)
        pthread_join(tids[i], NULL);

    pthread_mutex_destroy(&q.lock);
    pthread_cond_destroy(&q.not_empty);
    pthread_cond_destroy(&q.not_full);
    Close(listen_fd);
    fprintf(stdout,"\n######\n感谢使用!!!!!!\n######\n");
    exit(0);
}

void doit(int fd){
    int is_static; //请求资源类型
    //解析http请求 --》目标查找请求方式，目前只提供get(默认，但未提供服务返回501)，其他合法请求返回
    char buf[MAXLINE],method[MAXLINE],uri[MAXLINE],version[MAXLINE];
    //method-请求方法 url-请求urL version-http协议及其版本


    rio_t rio;

    Rio_readinitb(&rio,fd);
    if(Rio_readlineb(&rio,buf,MAXLINE)<0) return;


    if(sscanf(buf,"%8191s %8191s %8191s",method,uri,version)!=3){
        clienterror(fd,"request line","400","bad request","Tiny could not parese the request line");
        return;
    };

    if(strcasecmp(method,"GET")){
        clienterror(fd,"GET","501","Not implemented","sTiny does not implement this method");
        return;
    } //tinyserver仅提供 接收get方法 的http请求报文，strcasecmp在两字符串相等时放回0，其他方法的请求将被退回
    read_requesthdrs(&rio);
    char filename[MAXLINE],cgiargs[MAXLINE];
//读请求体
    is_static=parse_uri(uri,filename,cgiargs);
    //路径合法性检验
    if(strstr(filename,"..")){
        clienterror(fd,filename,"403","Forbidden","Tiny couldn't read the line");
        return;
    }
    
    struct stat sbuf;
    if(stat(filename,&sbuf)<0){
        clienterror(fd,filename,"404","Not Found","Tiny couldn't find this file");
        return;
    }
    


    if(is_static){ //静态内容 
        if(!(S_ISREG(sbuf.st_mode)) || !(S_IRUSR & sbuf.st_mode)) //S_ISREG判断sbuf里的文件类型是不是普通文件 S_IRUSR是和st_mode同一格式的数，且判断的是“文件所有者”的权限，不是当前进程的权限，然后S_IRUSR在st_mode仅在可读的权限的那一位是1，如果不是就为0，其余为非0
        {
            clienterror(fd,filename,"403","Forbidden","Tiny couldn't read the line");
            return;
        }
        
        server_static(fd,filename,sbuf.st_size);
    }
    else//动。。。
    {
        if(!(S_ISREG(sbuf.st_mode)) || !(S_IXUSR & sbuf.st_mode))//同上 但S_IXUSR是执行权限
        {
            clienterror(fd,filename,"403","Forbidden","Tiny couldn't read the line");
            return;
        }
        
        server_dynamic(fd,filename,cgiargs);
    }
}
void clienterror(int fd,char *cause,char *errnum,char *shortmsg,char *longmsg ){    
    char buf[MAXLINE],body[MAXLINE];
    snprintf(body,MAXLINE,"<html><title> Http Error </title></html>\r\n"
    "<body bgcolor=\"ffffff\">\r\n"
    "%s: %s\r\n"
    "<p>%s: %s\r\n"
    "<hr><em>The Tiny Web Server</em>\r\n",
    errnum,shortmsg,longmsg,cause
);

    /*
    sprintf(body,"<html><title> Http Error </title></html>");
    sprintf(body,"%s<body bgcolor=\"ffffff\">\r\n",body);
    sprintf(body,"%s%s: %s\r\n",body,errnum,shortmsg);
    sprintf(body,"%s<p>%s: %s\r\n",body,longmsg,cause);
    sprintf(body,"%s<hr><em>The Tiny Web Server</em>\r\n",body);
    1
    sprintf(body,"<html><title> Http Error </title></html><body bgcolor=\"ffffff\">\r\n%s: %s\r\n<p>%s: %s\r\n<hr><em>The Tiny Web Server</em>\r\n",errnum,shortmsg,longmsg,cause);
    2
    sprintf(body,"<html><title> Http Error </title></html>"
    "<body bgcolor=\"ffffff\">\r\n"
    "%s: %s\r\n"
    "<p>%s: %s\r\n"
    "<hr><em>The Tiny Web Server</em>\r\n",
    errnum,shortmsg,longmsg,cause
);
    */

    //发送响应html文件到客户端
    sprintf(buf,
        "HTTP/1.0 %s %s\r\n"
        "Content-type: text/html\r\n"
        "Content-length:%d\r\n\r\n",
        errnum,shortmsg,(int)strlen(body)
    );
    if (rio_writen(fd,buf,strlen(buf))<0) return;
    if (rio_writen(fd,body,strlen(body))<0) return;
}
void read_requesthdrs(rio_t * rio){
    char buf[MAXLINE];
    while(Rio_readlineb(rio,buf,MAXLINE) >0){
        if(!strcmp(buf,"\r\n") ) break;
        fprintf(stdout,"%s",buf);
    }
}
int parse_uri(char *uri,char *filename,char *cgiargs )
{
    char *ptr;
    strcpy(filename,".");
    if(!strstr(uri,"cgi-bin")) //字符匹配没查到cgi-bin，就判定为传输静态内容
    {
        strcpy(cgiargs,""); //清除cgi参数
        snprintf(filename, MAXLINE, ".%s", uri);
        if(strlen(uri)&&uri[strlen(uri)-1]=='/') //判断uri中path不是目录（即具体文件）时，补上默认首页文件名
            strcat(filename,"home.html");
        return 1;
    }
    //动态cgi内容
    ptr=index(uri,'?'); //字符串第一次字符出现位置
    if(ptr){
        strcpy(cgiargs,ptr+1);
        *ptr='\0';
    }
    else{
        strcpy(cgiargs,"");
    }
    snprintf(filename, MAXLINE, ".%s", uri);
    return 0;
}
void server_static(int fd,char* filename,int filesize){
    int srcfd;
    char filetype[64],buf[MAXLINE],*srcp;
    //空文件保护
    if(!filesize){
        snprintf(buf,sizeof(buf),
        "HTTP/1.0 200 OK \r\n"
        "Connection: close\r\n"
        "Content-length: 0\r\n\r\n"
        );
        Rio_writen(fd,buf,strlen(buf));
        return;
    }
    get_filetype(filename,filetype);
    snprintf(buf,sizeof(buf),
    "HTTP/1.0 200 OK \r\n"
    "Server: Tiny Web Server \r\n"
    "Connection: close \r\n"
    "Content-length: %d\r\n"
    "Content-type: %s \r\n\r\n",
    filesize,filetype);
    Rio_writen(fd,buf,strlen(buf));
    fprintf(stdout,"\n##############\n%s",buf);
    
    char filebuf[BLKSIZE];
    ssize_t n;
    srcfd=Open(filename,O_RDONLY,0);
    while((n=read(srcfd,filebuf,BLKSIZE))>0){
        if(rio_writen(fd,filebuf,n)<0)
        break;
    }
    Close(srcfd);
    
    //mmap适合占用空间小的文件
    // srcfd=Open(filename,O_RDONLY,0);
    // srcp=Mmap(0,filesize,PROT_READ,MAP_PRIVATE,srcfd,0);
    // Close(srcfd);
    // Rio_writen(fd,srcp,filesize);
    // Munmap(srcp,filesize);
}
void get_filetype(char *filename,char *filetype){
    if(strstr(filename,".html")){
        strcpy(filetype,"text/html");
    }
    else if(strstr(filename,".mp4")){
        strcpy(filetype,"video/mp4");
    }
    else if(strstr(filename,".png")){
        strcpy(filetype,"image/png");
    }
    else if(strstr(filename,".jpg")){
        strcpy(filetype,"image/jpeg");
    }
    else if(strstr(filename,".gif")){
        strcpy(filetype,"image/gif");
    }
    else  strcpy(filetype,"text/plain");
}
void server_dynamic(int fd,char *filename, char *cgiargs){
    char buf[MAXLINE],*emptylist[]={NULL};
    pid_t pid;
    sprintf(buf,
        "HTTP/1.0 200 OK \r\n"
        "Server: Tiny Web Server \r\n");
    Rio_writen(fd,buf,strlen(buf));
    pthread_mutex_lock(&cgi_lock);
    setenv("QUERY_STRING",cgiargs,1);
    pid=Fork();
    pthread_mutex_unlock(&cgi_lock);
    if(pid<0){
        perror("fork");
        return;
    }
    
    if(!pid) //子进程
    {
        Dup2(fd,STDOUT_FILENO); //子进程的stdout不在指向终端，指向客户端
        Execve(filename,emptylist,environ);
        _exit(1);
    }
    Waitpid(pid,NULL,0); //一个线程只需要等待自己的子进程死掉就行了
}
