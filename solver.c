/*
 * solver.c - Cache Lab Bonus：只靠读写探测，反推神秘缓存的全部参数。
 *
 * 思路：所有探针都建立在“块号是 2^10 的倍数时必然同组”这一点上。
 * 因为组数 S = 2^s 且 s <= 9，所以 S 一定整除 1024，
 * 块号 0、1024、2048…… 全部落在第 0 组，可以拿来灌满一个组。
 */
#include "solver.h"

#define TRIALS 16               /* 概率策略（RANDOM）的重复次数 */
#define FILL_STRIDE 1024u       /* 同组块之间的块号间隔 */
#define NEW_BLOCK 102400u       /* 满组后用来触发替换的另一个同组块 */

static int b_bits;

/* addr_of - 把块号换算成字节地址 */
static uint32_t addr_of(uint32_t block)
{
    return block << b_bits;
}

/* fill - 依次访问 count 个同一组的块（第一个是块 0） */
static void fill(int count)
{
    int i;
    for (i = 0; i < count; i++)
        cache_load(addr_of((uint32_t)i * FILL_STRIDE));
}

/* reread_hits - 重新读这 count 个块，返回命中个数 */
static int reread_hits(int count)
{
    int i, hits = 0;
    for (i = 0; i < count; i++)
        if (cache_load(addr_of((uint32_t)i * FILL_STRIDE)))
            hits++;
    return hits;
}

/*
 * find_block_bits - 块内偏移位数 b。
 * 装好块 0 之后，偏移 1、2、4…… 只要还落在同一个块里就命中，
 * 第一次跨出块时读缺失，此时的下标就是块大小 2^b。
 */
static int find_block_bits(void)
{
    int b = 0;

    cache_flush();
    cache_load(0);
    while (b < 31 && cache_load(1u << b))
        b++;
    return b;
}

/*
 * find_assoc - 相联度 E。
 * 往第 0 组塞 m 个不同的块再全部重读：只要 m <= E，m 个块都在，
 * 全部命中；m = E + 1 时必然有 1 个被换出，重读就会出现缺失。
 * 无论 LRU、FIFO 还是 RANDOM，换出的个数都是 m - E，所以判据对三种策略都成立。
 */
static int find_assoc(void)
{
    int m;

    for (m = 2; m <= 17; m++) {
        cache_flush();
        fill(m);
        if (reread_hits(m) < m)
            return m - 1;
    }
    return 16;
}

/*
 * find_set_bits - 组数 S = 2^s。
 * 先用 E 个块把第 0 组灌满，再访问块号 c。若 c 与块 0 同组，
 * 这一组必然超出容量，一定换出一行（重读 E 个块会出现一次缺失）；
 * 不同组则原样不动。取最小的同组 c 就是 S，再换成位数。
 */
static int find_set_bits(int E)
{
    int c, trial;

    for (c = 2; c <= 512; c <<= 1) {
        int evicted = 0;

        for (trial = 0; trial < 2; trial++) {
            cache_flush();
            fill(E);
            cache_load(addr_of((uint32_t)c));
            evicted += E - reread_hits(E);
        }
        if (evicted > 0)
            return c;
    }
    return 512;
}

/*
 * find_policy - 替换策略。
 * 灌满一组后先命中块 0（LRU 下它变成最近使用），再调入一个新块：
 * FIFO 换出最早调入的块 0，LRU 换出块 1，RANDOM 在 E 行里随机挑一行。
 * 重读这一组，看第一个缺失的是哪一块，重复 TRIALS 次：
 * 恒为 0 是 FIFO，恒为 1 是 LRU，出现别的行号或两种都出现就是 RANDOM。
 */
static int find_policy(int E)
{
    int trial, i, victim0 = 0, victim1 = 0, victim_other = 0;

    for (trial = 0; trial < TRIALS; trial++) {
        int victim = -1;

        cache_flush();
        fill(E);
        cache_load(addr_of(0));
        cache_load(addr_of(NEW_BLOCK));
        for (i = 0; i < E; i++) {
            if (!cache_load(addr_of((uint32_t)i * FILL_STRIDE))) {
                victim = i;
                break;
            }
        }
        if (victim == 0)
            victim0++;
        else if (victim == 1)
            victim1++;
        else
            victim_other++;
    }
    if (victim_other > 0 || (victim0 > 0 && victim1 > 0))
        return POLICY_RANDOM;
    if (victim1 > 0)
        return POLICY_LRU;
    return POLICY_FIFO;
}

/*
 * find_write_allocate - 写缺失是否调入数据块。
 * 清空后写一个块必然写缺失，紧接着读同一块：命中说明写分配。
 */
static int find_write_allocate(void)
{
    cache_flush();
    cache_store(addr_of(0));
    return cache_load(addr_of(0)) ? 1 : 0;
}

void solve(void)
{
    int b, s, E, policy, sets, write_allocate;

    b = find_block_bits();
    b_bits = b;

    E = find_assoc();

    sets = find_set_bits(E);
    for (s = 1; (1 << s) < sets; s++)
        ;

    /* E = 1 时策略不参与评分，随便报一个 */
    policy = E > 1 ? find_policy(E) : POLICY_LRU;

    write_allocate = find_write_allocate();

    report(b, s, E, policy, write_allocate);
}
