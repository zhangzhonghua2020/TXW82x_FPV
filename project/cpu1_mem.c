#include "sys_config.h"
#include "basic_include.h"
#include "osal/string.h"
struct cpu1_mem_info
{
    void *skb_heap;
    void *cpu1_heap;
    void *rxbuf_heap;
    uint32_t skb_heap_size;
    uint32_t cpu1_heap_size;
    uint32_t rxbuf_heap_size;
};
struct cpu1_mem_info *cpu1_mem_info_msg = NULL;

void *cpu1_skb_buf()
{
    if(!cpu1_mem_info_msg)
    {
        cpu1_mem_info_msg = os_malloc(sizeof(struct cpu1_mem_info));
    }

    cpu1_mem_info_msg->skb_heap = os_malloc_psram(CONFIG_CORE_SKB_POOL_SIZE);
    cpu1_mem_info_msg->skb_heap_size = CONFIG_CORE_SKB_POOL_SIZE;
    return cpu1_mem_info_msg->skb_heap;
}

void *cpu1_mem_heap()
{
    if(!cpu1_mem_info_msg)
    {
        cpu1_mem_info_msg = os_malloc(sizeof(struct cpu1_mem_info));
    }
    cpu1_mem_info_msg->cpu1_heap = os_malloc(CONFIG_CORE_HEAP_SIZE);
    cpu1_mem_info_msg->cpu1_heap_size = CONFIG_CORE_HEAP_SIZE;
    
    return cpu1_mem_info_msg->cpu1_heap;
}

void *cpu1_RXBUF_heap()
{
    if(!cpu1_mem_info_msg)
    {
        cpu1_mem_info_msg = os_malloc(sizeof(struct cpu1_mem_info));
    }
#if defined(TXW82X)
    /* git-feedback#43 厂家提供: TXW82X 且 RXBUF <=14KB 时使用 0x20068000 起的
     * SRAM2 预留区(utilities/gcc_csky.ld REGION DATA2/TEXT2, 本工程未放置任何段;
     * 末尾 0x2006B900~0x2006BA00 256B 为 CoreSetting, CoreSetting 实际基址
     * 0x2006BF00), 不占系统堆; 超过 14KB 或非 TXW82X 退回 os_malloc 动态分配。 */
    if (CONFIG_CORE_RXBUF_SIZE <= 14 * 1024)
    {
        cpu1_mem_info_msg->rxbuf_heap = (void *)0x20068000;
        cpu1_mem_info_msg->rxbuf_heap_size = 14 * 1024;
        return cpu1_mem_info_msg->rxbuf_heap;
    }
#endif
    cpu1_mem_info_msg->rxbuf_heap = os_malloc(CONFIG_CORE_RXBUF_SIZE);
    cpu1_mem_info_msg->rxbuf_heap_size = CONFIG_CORE_RXBUF_SIZE;
    return cpu1_mem_info_msg->rxbuf_heap;
}

void *cpu1_skb_heap_get(uint32_t *size)
{
    if(!cpu1_mem_info_msg)
    {
        if(size)
        {
            *size = 0;
        }
        return NULL;
    }
    if(size)
    {
        *size = cpu1_mem_info_msg->skb_heap_size;
    }
    return cpu1_mem_info_msg->skb_heap;
}

void *cpu1_heap_get(uint32_t *size)
{
    if(!cpu1_mem_info_msg)
    {
        if(size)
        {
            *size = 0;
        }
        return NULL;
    }
    if(size)
    {
        *size = cpu1_mem_info_msg->cpu1_heap_size;
    }
    return cpu1_mem_info_msg->cpu1_heap;
}

void *cpu1_RXBUF_heap_get(uint32_t *size)
{
    if(!cpu1_mem_info_msg)
    {
        if(size)
        {
            *size = 0;
        }
        return NULL;
    }
    if(size)
    {
        *size = cpu1_mem_info_msg->rxbuf_heap_size;
    }
    return cpu1_mem_info_msg->rxbuf_heap;
}

void cpu1_info_free()
{
    if(cpu1_mem_info_msg)
    {
        os_free(cpu1_mem_info_msg);
        cpu1_mem_info_msg = NULL;
    }
}