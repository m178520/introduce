# lwip使用遇到的问题

## 内存问题
>内存一般使用lwip的自动分配内存
lwipopts中配置
```c
#define MEMP_MEM_MALLOC                 1
#define MEM_ALIGNMENT                   4
#define MEM_SIZE                        (30*1024)
```

在mem.c中添加
```c
LWIP_DECLARE_MEMORY_ALIGNED(ram_heap, MEM_SIZE_ALIGNED + (2U * SIZEOF_STRUCT_MEM));
__attribute__((section(".Rx_PoolSection"),used)) u8_t ram_heap[];//此句将内存定义在.sct中规定位置
#define LWIP_RAM_HEAP_POINTER ram_heap
```

## 收到数据无法解析
>将数据偏移，就会丢位
```c
#define ETH_PAD_SIZE                    0 //大坑
```