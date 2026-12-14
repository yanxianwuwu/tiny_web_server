	# ========== 变量行 ==========
CC      = gcc
CFLAGS  = -Wall  
TARGET1 = http
OBJS1	= tiny_server.c csapp.c
DEPS    = csapp.h 

# ========== 默认目标 ==========
all: $(TARGET1)

# ========== 链接规则 ==========
$(TARGET1): $(OBJS1)
	$(CC) -o $@ $^


# ========== 编译规则 ==========
server.o: tiny_serverserver.c $(DEPS)
	$(CC) $(CFLAGS) -c $< -o $@
csapp.o	: csapp.c $(DEPS)
	$(CC) $(CFLAGS) -c $< -o $@


# ========== 清理目标 ==========
.PHONY: clean
clean:
	rm -f $^ $(TARGET1) $(TARGET2)
