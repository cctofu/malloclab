#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mm.h"
#include "memlib.h"

team_t team = {
    /* 队名 */
    "ateam",
    /* 姓名 */
    "张凯文",
    /* 学号 */
    "2020080094",
    "",
    ""};

typedef int bool;                                                                       //自定义类
#define true 1
#define false 0

#define ALIGNMENT 16                                                                    //16位对齐
#define ALIGN(size) (((size) + (ALIGNMENT - 1)) & ~(ALIGNMENT - 1))                     //向上取整对齐
#define WSIZE       sizeof(void *)                                                      //word 大小
#define DSIZE       (2 * WSIZE)                                                         //double 大小
#define CHUNKSIZE   (1<<7)                                                              //heap初始大小                
#define OVERHEAD    DSIZE                                                               //头部和尾部的 overhead
#define MAX(x,y) ((x) > (y)?(x) :(y))                                                   //最大值
#define PACK(size, alloc) ((size) | (alloc))                                            //打包成word
#define GET(p)          (*(intptr_t *)(p))                                             //获取地址的word
#define PUT(p,val)      (*(intptr_t *)(p) = (val))                                     //在地址写入word
#define GET_SIZE(p)     (GET(p) & ~(DSIZE - 1))                                         //获取地址大小
#define GET_ALLOC(p)    (GET(p) & 0x1)                                                  //获取地址分配区域
#define HDRP(bp)        ((char *)(bp) - WSIZE)                                          //计算块指针头部
#define FTRP(bp)        ((char *)(bp) + GET_SIZE(HDRP(bp)) - DSIZE)                     //计算块指针尾部
#define NEXT_BLKP(bp) ((char *)(bp) + GET_SIZE(((char *)(bp) - WSIZE)))                 //计算块指针下一个块地址
#define PREV_BLKP(bp) ((char *)(bp) - GET_SIZE(((char *)(bp) - DSIZE)))                 //计算块指针上一个块地址

void* heap_ptr = NULL;
size_t num_segregated_lists = 10;
void* heap_listp[10];

#define EXP_NEXT_BLKP(bp) GET(bp)                                                       //explicit list下一块
#define EXP_PREV_BLKP(bp) GET((char *)(bp)+WSIZE)                                       //explicit list上一块
#define EXP_SET_NEXT_BLKP(bp, next_block_ptr) PUT(bp, next_block_ptr)                   //将块指针设置为explicit list下一块
#define EXP_SET_PREV_BLKP(bp, prev_block_ptr) PUT((char *)(bp)+WSIZE, prev_block_ptr)   //将块指针设置为explicit list上一块

//初始化
int mm_init(void) {
    if ((heap_ptr = mem_sbrk(4*WSIZE)) == (void *)-1)   //出现问题直接返回
        return -1;
    PUT(heap_ptr, 0);                                   //对齐
    PUT(heap_ptr + (1 * WSIZE), PACK(OVERHEAD, 1));     //prologue头部
    PUT(heap_ptr + (2 * WSIZE), PACK(OVERHEAD, 1));     //prologue尾部
    PUT(heap_ptr + (3 * WSIZE), PACK(0, 1));            //epilogue头部
    heap_ptr += DSIZE;                                  //更新第一个区域的指针
    for (int i = 0; i < num_segregated_lists; i++)      //清空数组
        heap_listp[i] = NULL;
    return 0;
}

//返回 list array index
int list_index(size_t size) {
    if (size > 16384)
        return 9;
    else if (size > 8192)
        return 8;
    else if (size > 4096)
        return 7;
    else if (size > 2048)
        return 6;
    else if (size > 1024)
        return 5;
    else if (size > 512)
        return 4;
    else if (size > 256)
        return 3;
    else if (size > 128)
        return 2;
    else if (size > 64)
        return 1;
    else
        return 0;
}

//优化 1
//在realloc后，返回大于申请的大小，提高后续realloc的效率
size_t extra_realloc_size(size_t size) {
    size_t large = 4 * size; 
    //保证大小不超出6页
    if (large > size + 24576)
        large = size + 24576;
    return large;
}

//合并
void *coalesce(void *bp) {
    size_t prev_alloc = GET_ALLOC(FTRP(PREV_BLKP(bp)));
    size_t next_alloc = GET_ALLOC(HDRP(NEXT_BLKP(bp)));
    size_t size = GET_SIZE(HDRP(bp));
    if (prev_alloc && next_alloc) {                 //两个块都分配过   
        return bp;
    }
    else if (prev_alloc && !next_alloc) {           //下一块可以进行合并
        size += GET_SIZE(HDRP(NEXT_BLKP(bp)));
        PUT(HDRP(bp), PACK(size, 0));
        PUT(FTRP(bp), PACK(size, 0));
        return (bp);
    }
    else if (!prev_alloc && next_alloc) {           //上一块可以进行合并
        size += GET_SIZE(HDRP(PREV_BLKP(bp)));
        PUT(FTRP(bp), PACK(size, 0));
        PUT(HDRP(PREV_BLKP(bp)), PACK(size, 0));
        return (PREV_BLKP(bp));
    }
    else {                                          //前后块都可以合并
        size += GET_SIZE(HDRP(PREV_BLKP(bp)))  +GET_SIZE(FTRP(NEXT_BLKP(bp)))  ;
        PUT(HDRP(PREV_BLKP(bp)), PACK(size,0));
        PUT(FTRP(NEXT_BLKP(bp)), PACK(size,0));
        return (PREV_BLKP(bp));
    }
}

//从list中删除，通过大小判断list
void remove_from_list (void *bp){
    int index = list_index(GET_SIZE(HDRP(bp)));
    if (EXP_PREV_BLKP(bp) != NULL)
        EXP_SET_NEXT_BLKP(EXP_PREV_BLKP(bp),EXP_NEXT_BLKP(bp));
    else heap_listp[index] = EXP_NEXT_BLKP(bp);
    if (EXP_NEXT_BLKP(bp) != NULL)
        EXP_SET_PREV_BLKP(EXP_NEXT_BLKP(bp), EXP_PREV_BLKP(bp));
    return;
}

//添加到list，同样通过大小判断
void add_to_list (void *bp){
    int index = list_index(GET_SIZE(HDRP(bp)));
    EXP_SET_NEXT_BLKP(bp, heap_listp[index]); 
    EXP_SET_PREV_BLKP(bp, NULL); 
    if (heap_listp[index] != NULL)
        EXP_SET_PREV_BLKP(heap_listp[index], bp);	 
    heap_listp[index] = bp; 
    return; 
}

//explicit合并
void *explicit_coalesce(void *bp) {
    size_t prev_alloc = GET_ALLOC(FTRP(PREV_BLKP(bp)));
    size_t next_alloc = GET_ALLOC(HDRP(NEXT_BLKP(bp)));
    
    if (prev_alloc && next_alloc) {             //两个块都分配过
        add_to_list(bp);
    } 

    if (prev_alloc && !next_alloc) {            //下一块可以进行合并
        void *next = NEXT_BLKP(bp);             //保证是连着的块
        remove_from_list(next);
        bp = coalesce(bp);
        add_to_list(bp); 
    }
    if (!prev_alloc && next_alloc) {            //上一块可以进行合并
        void *prev = PREV_BLKP(bp);
        remove_from_list(prev);
        bp = coalesce(bp);
        add_to_list(bp);
    }
    if (!prev_alloc && !next_alloc) {           //前后块都可以合并
        void *prev = PREV_BLKP(bp); 
        void *next = NEXT_BLKP(bp);
        remove_from_list(prev);
        remove_from_list(next);
        bp = coalesce(bp);
        add_to_list(bp);
    }
    return bp;
}

//explicit list 中寻找配对
void *explicit_find_fit(size_t asize) {
    int counter = 0;
    int threshold = 10;                                     //小优化，可以保证LIFO列表不会每次都返回第一个元素
    size_t lowest_diff = 9999999;
    void *best = NULL;

    int index = list_index(asize);
    for (int i = index; i < num_segregated_lists; i++) {    
        void *bp = heap_listp[i];                           //从第一个开始寻找
        while (bp) {                                        //遍历链接表
            size_t curr_block_size = GET_SIZE(HDRP(bp));
            if (!GET_ALLOC(HDRP(bp)) && (asize <= curr_block_size)) {
                counter++; 
                size_t diff = curr_block_size - asize;
                if (diff < lowest_diff) { 
                    lowest_diff = diff;
                    best = bp;
                }
                if (counter > threshold)
                    return best; 
            }
            bp  = EXP_NEXT_BLKP(bp);
        }
    }
    return best;                                            //如果循环没有找到配对，返回空指针
}

//延长heap长度
void *extend_heap(size_t words) {
    char *bp;
    size_t size;
    size = (words % 2) ? (words+1) * WSIZE : words * WSIZE; //分配时word数量保证偶数，维持对齐
    if ( (bp = mem_sbrk(size)) == (void *)-1 )
        return NULL;
    PUT(HDRP(bp), PACK(size, 0));                //释放块头部
    PUT(FTRP(bp), PACK(size, 0));                //释放块尾部
    PUT(HDRP(NEXT_BLKP(bp)), PACK(0, 1));        //下一块的头部

    return bp;
}

//放入
void place(void* bp, size_t asize, bool heapExtended) {
    size_t bsize = GET_SIZE(HDRP(bp));                      //获取当前块大小
    if (heapExtended == true) {
        if (asize <= bsize - 4 * WSIZE) {                   //需要劈开
            PUT(HDRP(bp), PACK(asize, 1));
            PUT(FTRP(bp), PACK(asize, 1));
            size_t excess_size = bsize - asize;
            void *new_spliced = NEXT_BLKP(bp);
            PUT(HDRP(new_spliced), PACK(excess_size, 0));
            PUT(FTRP(new_spliced), PACK(excess_size, 0)); 
            add_to_list(new_spliced);
        }
        else {                                              //不需要劈开
            PUT(HDRP(bp), PACK(bsize, 1)); 
            PUT(FTRP(bp), PACK(bsize, 1));
		}
    } else {                                                //free list 中存在块，需要查看是否需要重做指针
		if (asize <= bsize - 4 * WSIZE) {                   //重做指针:   
            remove_from_list(bp);                           //删除块时维护free list中的指针:        
            PUT(HDRP(bp), PACK(asize, 1));
            PUT(FTRP(bp), PACK(asize, 1));
            size_t excess_size = bsize - asize;             //劈开
            void *new_spliced = NEXT_BLKP(bp);
            PUT(HDRP(new_spliced), PACK(excess_size, 0));
            PUT(FTRP(new_spliced), PACK(excess_size, 0)); 
            add_to_list(new_spliced);                       //将新劈开的块放在free list的最前面
        }
		else {
            PUT(HDRP(bp), PACK(bsize, 1));
            PUT(FTRP(bp), PACK(bsize, 1));
            remove_from_list(bp);
        }
	
    }
}

//优化 3
//如果大小达到了至少85%，直接向上取整
size_t round_size(size_t size) {
    if (size > 435 && size < 512)
        return 512;
    if (size > 870 && size < 1024)
        return 1024;
    if (size > 1741 && size < 2048)
        return 2048;
    if (size > 3482 && size < 4096)
        return 4096;
    if (size > 6963 && size < 8192)
        return 8192;
    return size;
}

//优化 2
//创建未分配过指定大小的块
void create_extras(size_t asize, int numExtras) {
    size_t extendsize = MAX(asize, CHUNKSIZE);
    int i;
    for (i = 0; i < numExtras; i++) {
        void *bp;
        if ((bp = extend_heap(extendsize/WSIZE)) == NULL)
            return;
        add_to_list(bp);
    }
}

//回收
void mm_free(void *bp) {
    if(bp == NULL)                      //空指针直接返回
        return;
    size_t size = GET_SIZE(HDRP(bp));   //将块释放，并与上下块合并
    PUT(HDRP(bp), PACK(size,0));
    PUT(FTRP(bp), PACK(size,0));
    explicit_coalesce(bp);
}

//分配
void *mm_malloc(size_t size) {
    size_t asize;                                                   //调整后块大小
    size_t extendsize;                                              //如果没有配对，延长heap的长度
    char * bp;
    if (size == 0)                                                  //直接返回
        return NULL;
    size = round_size(size);                                        //优化 3 向上取整
    if (size <= DSIZE)                                              //添加overhead大小调整块大小
        asize = DSIZE + OVERHEAD;
    else
        asize = DSIZE * ((size + (OVERHEAD) + (DSIZE-1))/ DSIZE);
    if ((bp = explicit_find_fit(asize)) != NULL) {                  //在free list 中寻找配对
        place(bp, asize, false);
        return bp;
    }
    if (size <= 512) {                                              //大小太小构建新的
        create_extras(asize, 7);                                    //优化 2
    }
    extendsize = MAX(asize, CHUNKSIZE);
    if ((bp = extend_heap(extendsize/WSIZE)) == NULL)               //没有配对
        return NULL;
    place(bp, asize, true);                                         //获取内存后放入块
    return bp;
}

//重分配
void *mm_realloc(void *ptr, size_t size) {
    if (size == 0){                                                             //大小为零直接调用free
        mm_free(ptr);
        return NULL;
    }
    size_t curSize = GET_SIZE(HDRP(ptr));                                       //realloc的块有可能以及有充足的大小空间
    if (size < curSize - 2 * WSIZE) {                                           //查看realloc是否能在这个块中直接完成
        return ptr;
    }
    void *next = NEXT_BLKP(ptr);
    int next_alloc = GET_ALLOC(HDRP(next));
    size_t coalesce_size = (GET_SIZE(HDRP(next)) + GET_SIZE(HDRP(ptr))); 

    if (!next_alloc && size <= coalesce_size - 2 * WSIZE){
        remove_from_list(next);
        PUT(HDRP(ptr), PACK(coalesce_size, 1));
        PUT(FTRP(ptr), PACK(coalesce_size, 1));
        return ptr;
    }

    size_t newSize = extra_realloc_size(size);                                  //优化 1
    if (ptr == NULL)                                                            //空指针直接调用malloc
        return (mm_malloc(newSize));    

    void *oldptr = ptr;
    void *newptr;
    size_t copySize;

    newptr = mm_malloc(newSize);
    if (newptr == NULL)
        return NULL;
    
    copySize = GET_SIZE(HDRP(oldptr));                                          //复制
    if (size < copySize)
        copySize = size;
    memcpy(newptr, oldptr, copySize);
    mm_free(oldptr);
    return newptr;
}