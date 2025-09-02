# malloc lab 实验报告
**** 
2020080094 张凯文
> ### 算法设计
#### 分配 
实现思路是先分配一个`size`大小的块:

    if (size <= DSIZE) 
        asize = DSIZE + OVERHEAD;
    else
        asize = DSIZE * ((size + (OVERHEAD) + (DSIZE-1))/ DSIZE);

然后在 `free list` 中寻找配对的块:

    if ((bp = explicit_find_fit(asize)) != NULL) {
        place(bp, asize, false);
        return bp;
    }

如果找到匹配的块就将地址放入，如果没有，则申请更多内存放入地址:
    
    extendsize = MAX(asize, CHUNKSIZE);
    if ((bp = extend_heap(extendsize/WSIZE)) == NULL) 
        return NULL;
    place(bp, asize, true);            
    return bp;

其中通过两种优化提升了实现的效率，一个是在调整块的大小时对于一些接近 `2^N` 的块进行向上大小调整:

    size = round_size(size);  

另一个优化则是在需要很小的块时同时创建多个，以保证后续需要时可以直接使用:

    if (size <= 512) {
        create_extras(asize, 7);                     
    }

#### 回收 
实现思路是先将块释放：

    size_t size = GET_SIZE(HDRP(bp));
    PUT(HDRP(bp), PACK(size,0));
    PUT(FTRP(bp), PACK(size,0));

然后将释放的块于上下块互相合并：

    explicit_coalesce(bp); 

> ### 性能评估细节
所有优化性能：

![](/assets/all_opt.png)

mm_realloc 不优化:

![](/assets/op_realloc.png)

mm_malloc 不优化:

![](/assets/opt_malloc.png)

> ### 性能分析
第一个优化主要解决的问题是多数时候当一个块被重分配时，他们大概率会再次被重分配。所以相比于等待下次申请，可以提前将大小扩大，这样也可以保证下次调用时会直接返回原来的指针。

第二个优化是想到了很多小的块都会是重复的利用，所以类似于第一个优化的思路，我们可以提前将这些小的块创建好。这也就保证了下次调用的速度，也会提高程序的效率。

第三个优化主要是针对于分配没有完全分配够间接导致需要再次申请内存的情况。
