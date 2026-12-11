# Lab4 CacheLab 实验报告

姓名 / 学号：（QWQ我就不填了）

## 一、实验环境与方法

- 环境：WSL2 Ubuntu 26.04，x86_64；`gcc 15.2.0`（`-Wall -Werror`）、`make`、`python3 3.14`、`valgrind 3.26`。
- Part A：先 `make clean && make`，再用 `./test-csim` 与自带的 `./csim-ref` 逐例对拍，比较 hits / misses / evictions 三个计数，并用 `-v` 模式逐行比对输出。
- Part B / C：`./test-trans`、`./test-mul` 先用 `tracegen` 检查正确性，再由 valgrind 的 lackey 抓访存 trace，过滤掉栈（地址 ≥ 0xffffffff）后交给 `csim-ref` 在 s = 5、E = 1、b = 5 的缓存上计数。
- Bonus：`./test-solver -i 学号` 会为每个神秘缓存在新进程里跑一次 `./solver`，并比对报告值。
- 四个部分均无编译警告，最终 `python3 driver.py -i 学号` 得 110.000 / 110。

| 部分 | 实测 | 满分 |
| --- | ---: | ---: |
| Part A 模拟器 | 27 / 27（折算 35） | 35 |
| Part B 32×32 | 288 miss | 12 |
| Part B 64×64 | 1172 miss | 12 |
| Part B 61×67 | 1993 miss | 16 |
| Part C 32×32 | 3736 miss | 25 |
| Bonus 逆向 | 8/8、8/8、6/6 | 10 |

## 二、Part A：缓存模拟器

### 关键代码

```c
/* 组索引取 b 之后的 s 位；s == 0 时只有一组，tag 直接从 b 位开始 */
uint64_t set = s == 0 ? 0 : (addr >> b) & (((uint64_t)1 << s) - 1);
/* b + s == 64 时整条地址都在组内，没有 tag 位，移位 64 位是未定义行为 */
uint64_t tag = (b + s >= 64) ? 0 : addr >> (b + s);
```

### 分析

地址被切成三段：低 `b` 位是块内偏移，接着 `s` 位是组索引，其余全部是 tag。框架已经保证每次访存不跨块，所以偏移那一段可以直接丢掉。

- **命中**：在该组的 `E` 行里找 `valid && tag` 相同的一行，命中后把这一行的 `last_used` 刷成 `++tick`。
- **缺失**：先找 `valid == 0` 的空行；没有空行时挑 `last_used` 最小的行换出，这就是 LRU。换出同时计一次 miss 和一次 eviction。
- **两个边界**：`s == 0` 时组数只有 1，不能对 `0` 做 `(1 << 0) - 1` 以外的取模运算，直接令组号为 0；`b + s == 64` 时 tag 位数为 0，若照写 `addr >> 64` 是未定义行为，单独判成 0。`test-csim` 的非计分诊断正好覆盖 `(0,2,0)` 和 `(0,1,64)` 两组。
- **`-v` 输出**：只追加 `" hit"` / `" miss"` / `" miss eviction"`，不带换行，操作符、地址、大小和行末换行都由 `replay()` 负责，这样才对得上参考程序的排布。

### 验证记录

```
                        Your simulator     Reference simulator
Points (s,E,b)    Hits  Misses  Evicts    Hits  Misses  Evicts
     3 (1,1,1)       9       8       6       9       8       6  traces/yi2.trace
     3 (4,2,4)       4       5       2       4       5       2  traces/yi.trace
     3 (2,1,4)       2       3       1       2       3       1  traces/dave.trace
     3 (2,1,3)     167      71      67     167      71      67  traces/trans.trace
     3 (2,2,3)     201      37      29     201      37      29  traces/trans.trace
     3 (2,4,3)     212      26      10     212      26      10  traces/trans.trace
     3 (5,1,5)     231       7       0     231       7       0  traces/trans.trace
     6 (5,1,5)  265189   21775   21743  265189   21775   21743  traces/long.trace
    27

Non-scoring checks (-v output)
  (4,1,4) traces/yi.trace  PASS
  (0,2,0) traces/csim-boundary.trace  PASS
  (0,1,64) traces/csim-boundary.trace  PASS
  (1,1,63) traces/csim-boundary.trace  PASS

TEST_CSIM_RESULTS=27
```

八个计分测例的三个计数全部与 `csim-ref` 一致，拿到原始分 27；四组非计分的 `-v` 诊断（包括两种边界参数）也全部 PASS。

再用一组 `-v` 输出直接对拍，`diff` 无任何差异：

```
L 10,1 miss
M 20,1 miss hit
L 22,1 hit
S 18,1 hit
L 110,1 miss
L 210,1 miss eviction
M 12,1 miss eviction hit
hits:4 misses:5 evictions:2
```

## 三、Part B：矩阵转置

### 缓存结构先算清楚

s = 5、E = 1、b = 5：32 组、直接映射、一行 8 个 int。一个 int 占 4 字节，所以矩阵的块号是

```
块号 = 字节地址 / 32 = 4 × 行号 + 列 / 8
组号 = 块号 mod 32
```

一行 32 个 int 恰好 4 个块；同一列块下，行号相差 8 的两行组号相同（`4×8 = 32` 正好绕回）。A 和 B 的同一行天然同组，是最主要的冲突来源。

![行与组的对应关系](report-assets/set-mapping.svg)

图 1　32×32 矩阵的一行与缓存组的对应关系

### 32×32：8×8 分块 + 8 个寄存器

一个 8×8 块里 A 占 8 行、B 占 8 行，共 16 个组，放得下。内层先把 A 的一整行 8 个元素读进 8 个局部变量，再一次性写到 B 的 8 行：

```c
v0 = A[i + k][j + 0];
...
v7 = A[i + k][j + 7];
B[j + 0][i + k] = v0;
...
B[j + 7][i + k] = v7;
```

这样做的好处是两个：A 的 8 个元素同属一个块，只付一次缺失；写 B 时 8 个目标分属 8 行，不会因为来回读 A 而反复把 B 的行挤掉。对角块（i == j）里 A 的第 k 行和 B 的第 k 行同组，写 B 会把刚读过的 A 行换出，但那一行已经用完，代价只有 8 行各多一次缺失。实测 288 miss。

### 64×64：4 行 A 已经占满 32 组

64 列时一行是 8 个块，**连续 4 行就把 32 组占满**，第 r 行和第 r+4 行完全同组。所以不能像 32×32 那样一次抱住 8 行 A。做法是把 8×8 块拆成四个 4×4 象限，并且用 B 自己的缓存行当暂存区：

1. 处理 A 上半 4 行：读满 8 个元素后，左半直接写到 B 的左上 4×4，右半**暂存**到 B 右上 4×4（`B[j..j+3][i+4..i+7]`）。暂存和正式写入落在同一批缓存行，不额外付缺失。
2. 处理 A 下半 4 行：先把上一轮寄存的 4 个值读出来（它们本来就该落在 B 下半 4 行的左半），再把 A 下半 4 行的左半覆盖进 B 上半 4 行的右半。
3. 最后补右下 4×4：A 下半 4 行的右半，写到 B 下半 4 行的右半。

关键是第 2 步的顺序：**先读暂存再覆盖**，否则那 4 个值就丢了。实测 1172 miss（满分线 1300）。

### 61×67：行宽不是 8 的倍数

61 列的矩阵一行 61 个 int = 244 字节，既不是 32 字节的整数倍，行首也不对齐，相邻两行的同一列会落在不同组上，一个 8 元素的块还可能跨两个缓存块。这里用 16×16 分块，并在内层同时判断行、列上界：

```c
for (i = 0; i < N; i += 16)
    for (j = 0; j < M; j += 16)
        for (k = i; k < i + 16 && k < N; k++)
            for (t = j; t < j + 16 && t < M; t++)
                B[t][k] = A[k][t];
```

实测 1993 miss（满分线 2000）。

### 验证记录

```
Summary for official submission (func 0): correctness=1 misses=288      (32×32)
Summary for official submission (func 0): correctness=1 misses=1172     (64×64)
Summary for official submission (func 0): correctness=1 misses=1993     (61×67)
```

三个尺寸都低于满分线，分别是 12、12、16 分。仓库里同时注册的 `trans` 是模板自带的逐行扫描版本，同样尺寸下 miss 为 1184、4724、4424，可以当对照。

## 四、Part C：矩阵乘法

### 朴素写法与第一次尝试

模板自带的 i-j-k 写法在内层沿列读 B，每取一个元素都要换一行：实测 35908 miss。第一次改成 8×8 三重分块（i、j、k 三个方向各 8），本以为 A 块、B 块、C 块共 24 行能塞进 32 组，结果只有 10868 miss，远不够。

原因在组号上：A 块（8 行 8 列）占 8 个组，组号是 `4r + 列块 k`，即所有组号都 ≡ k (mod 4)；B 块是 `4r + 列块 j`，C 块也是 `4r + 列块 j`。**B 块和 C 块永远落在同一批余类里**，8 行 B 加 8 行 C 一共 16 行去抢 8 个组，必然互相挤；k == j 时连 A 块也挤进来，三块全撞。

![乘法的组号分析](report-assets/set-mapping.svg)

图 2　A、B、C 三种块的组号分布

### 改成 4 行 C × 8 列 C

既然 B 块和 C 块无法避免争抢，就把争抢的规模压到最小：一次只算 **4 行 C、8 列 C**。

```c
for (i = 0; i < N; i += 4)
    for (j = 0; j < N; j += 8)
        for (k = 0; k < M; k++) {
            b0 = B[k][j + 0]; ... b7 = B[k][j + 7];   /* 一行 8 个 = 一个块 */
            for (r = i; r < i + 4; r++) {
                a = A[r][k];
                if (k == 0) C[r][j + 0] = a * b0; ...  /* 首轮直接写，避免读 C 的垃圾值 */
                else        C[r][j + 0] += a * b0; ...
            }
        }
```

- `B[k][j..j+7]` 正好是一个块，读进 8 个寄存器后由 4 行 C 共用，一个块只付一次缺失。
- C 的 4 行占 4 个组（`4r + 列块 j`），B 的块占 1 个组（`4k + 列块 j`），两者只在 `r ≡ k (mod 8)` 时撞，冲突次数从"8 行抢 8 组"降到"4 行偶尔撞一次"。
- 首轮用赋值、后续用累加，省掉一次给 C 置零的写入（C 初始是随机值，不置零会算错）。

实测 3736 miss，低于 3999 的满分线。

### 验证记录

```
func 0 (Multiply submission): hits:61841, misses:3736
func 1 (Simple i-j-k multiply): hits:30657, misses:35908
Summary for official submission (func 0): correctness=1 misses=3736
```

| 实现 | miss | 说明 |
| --- | ---: | --- |
| 模板 i-j-k | 35908 | 内层按列读 B |
| 8×8 三重分块 | 10868 | B 块与 C 块同余，互相挤 |
| 4 行 C × 8 列 C | 3736 | 满分线 3999 |

## 五、Bonus：缓存逆向

### 五个参数怎么求

所有探针都建立在一个前提上：组数 `S = 2^s` 且 `s ≤ 9`，所以 **S 一定整除 1024**，块号 1024 的倍数（`0, 1024, 2048, …`）必定落在同一组。用这一串块就能灌满任意一个组。

| 参数 | 探测方法 | 判据 |
| --- | --- | --- |
| b | 装好块 0 后依次读偏移 1、2、4…… | 第一次跨块时缺失，此时的下标就是 b |
| E | 往同一组塞 m 个块，再全部重读 | 缺失数 = max(0, m − E)，第一个出现缺失的 m 取 m−1 |
| S | 灌满第 0 组，再访问块号 c，然后重读该组 | 出现换出说明 c 与块 0 同组，最小的 c 就是 S |
| policy | 灌满 → 命中块 0 → 调入新块 → 重读该组 | 恒缺块 0 为 FIFO，恒缺块 1 为 LRU，其余为 RANDOM |
| write_allocate | 清空后写一个块，紧接着读同一块 | 命中即写分配，缺失即写不分配 |

![Bonus 探测流程](report-assets/solver-flow.svg)

图 3　Bonus 的五个参数探测流程

两个容易出错的地方：

- **E 不能用"块 0 还在不在"来判断**。RANDOM 换出时块 0 大概率幸存（概率 `(E-1)/E`），E = 16 时几乎必被判成"容量还够"。改成重读全部 m 个块数缺失个数，换出几个就缺几个，三种策略下都是确定的。
- **S 也不能只重读块 0**。同理，改成重读整组并累加缺失数：同组时每次试验恰好 1 个缺失，不同组时 0 个，一次就能分开。

### E = 4 时 LRU 与 FIFO 从哪一步开始不同

取同一组的 5 个块 f0、f1、f2、f3、f4（块号相差 1024 即可保证同组），按下面这串访问走：

```
load f0, load f1, load f2, load f3, load f0, load f4, load f0, load f1
```

| 步 | 访问 | FIFO 结果 | LRU 结果 | 此时组内顺序（FIFO / LRU） |
| --- | --- | --- | --- | --- |
| 1 | load f0 | miss | miss | f0 / f0 |
| 2 | load f1 | miss | miss | f0 f1 / f0 f1 |
| 3 | load f2 | miss | miss | f0 f1 f2 / f0 f1 f2 |
| 4 | load f3 | miss | miss | f0 f1 f2 f3 / f0 f1 f2 f3 |
| 5 | load f0 | hit | hit | f0 f1 f2 f3 / f1 f2 f3 f0 |
| 6 | load f4 | miss，换出 f0 | miss，换出 f1 | f1 f2 f3 f4 / f2 f3 f0 f4 |
| 7 | load f0 | **miss** | **hit** | —— 第 7 步开始不同 |
| 8 | load f1 | **hit** | **miss** | 正好相反 |

前 6 步两者完全一致，**分歧出现在第 7 步重读 f0**：FIFO 在第 6 步按"最早调入"换掉了 f0，LRU 因为第 5 步刚访问过 f0，换掉的是 f1。所以判据就是"第 7、8 步哪个命中"，一次试验即可分开，不需要更多探测。

RANDOM 两种结果都可能出现，重复 16 次取多数即可，误判概率不超过 `(2/E)^16`，E = 2 时也只有 1.5×10⁻⁵。

### 验证记录

```
slot cache                            answer                             probes  result
0    b=4 s=9 E=6  LRU    wa=1         b=4 s=9 E=6  LRU    wa=1              456  ok
1    b=5 s=9 E=4  LRU    wa=0         b=5 s=9 E=4  LRU    wa=0              327  ok
2    b=6 s=1 E=2  FIFO   wa=1         b=6 s=1 E=2  FIFO   wa=1              110  ok
3    b=6 s=2 E=3  FIFO   wa=0         b=6 s=2 E=3  FIFO   wa=0              152  ok
4    b=5 s=6 E=5  RANDOM wa=0         b=5 s=6 E=5  RANDOM wa=0              354  ok
5    b=6 s=5 E=4  RANDOM wa=1         b=6 s=5 E=4  RANDOM wa=1              261  ok
6    b=5 s=8 E=1  -      wa=1         b=5 s=8 E=1  -      wa=1               61  ok
7    b=7 s=9 E=1  -      wa=0         b=7 s=9 E=1  -      wa=0               69  ok

Geometry (b, s, E) right: 8/8
Write-allocate right (with geometry): 8/8
Policy right (with geometry, E > 1): 6/6
```

八个缓存全部答对，几何参数 8/8、写分配 8/8、替换策略 6/6，合计 10 分。八个缓存一共用了 1790 次探测，离 1 000 000 的上限和 30 秒的时限都很远；其中 E = 1 的两个缓存只用了 61 和 69 次。

为了确认公式不是碰巧对上，又用 `-c` 手动构造了几组合成缓存，专门挑取值范围的两端（大 E、小 s、大 b）和三种策略：

```
$ ./test-solver -c 3,9,16,LRU,0
Answer: b=3 s=9 E=16 LRU wa=0 (1225 probes)

$ ./test-solver -c 7,1,2,FIFO,1
Answer: b=7 s=1 E=2 FIFO wa=1 (111 probes)

$ ./test-solver -c 4,5,12,RANDOM,0
Answer: b=4 s=5 E=12 RANDOM wa=0 (755 probes)
```

三种人工指定的缓存也全部答对，说明判据在 b、s、E 的边界取值上同样成立，而不只是对付练习缓存的分布。

## 六、运行结果

```
$ make clean && make
$ python3 driver.py -i 学号

Cache Lab summary:
                        Points   Max pts      Misses
Csim correctness        35.000        35
Trans perf 32x32        12.000        12         288
Trans perf 64x64        12.000        12        1172
Trans perf 61x67        16.000        16        1993
Mul perf 32x32          25.000        25        3736
Reverse-engineering     10.000        10
          Total points 110.000       110
```

## 七、实验感悟

这次最有意思的不是把 miss 压到多少，而是**先算清楚再写代码**。Part B 的 32×32 我是先推了一遍"块号 = 4×行号 + 列块"，才敢确定 8×8 一个块只占 16 组；64×64 那个 `4 行占满 32 组` 的结论也是算出来的，不是试出来的——正因为算出来知道 r 和 r+4 同组，才会想到用 B 自己的行当暂存区。

Part C 反而是先写错再想明白的。8×8 三重分块直觉上"24 个块 < 32 个块"就该够，实测 10868 才发现组号不是均匀铺开的：A 块的组号全 ≡ 列块 (mod 4)，B、C 块的组号全 ≡ 列块 (mod 4)，余类相同就意味着"数量够但位置全撞"。把这条想通之后，改成 4 行 C × 8 列 C 就一步到位了。

Bonus 最大的收获是"判据要对策略不敏感"。一开始我用"块 0 还在不在"来判断 E，本地跑 LRU/FIFO 都对，一直到遇到 E = 16 的 RANDOM 才暴露问题——它换出一行几乎不可能轮到块 0。改成数"整组重读时缺几个"，换出几个就缺几个，这个量在三种策略下都是确定的，才真正稳。这件事让我第一次真切意识到，**随机策略下"大概率"和"一定"之间隔着一条很宽的沟**。

## 八、意见

QWQ 我是猫，Lab 一点不比前面几个轻松，但 cache 是第一次能"隔着屏幕看见性能"的实验，助教老师好牛逼。

## 九、参考与工具

- 题目与规则：仓库 `README.md`，CMU 原版 Cache Lab：<http://csapp.csapp.cs.cmu.edu/3e/labs.html>
- 教材：Randal E. Bryant, David R. O'Hallaron. *Computer Systems: A Programmer's Perspective (3rd Edition)*, Chapter 6。
- 工具：`./test-csim`、`./csim-ref`（对拍）、`./test-trans`、`./test-mul`、`valgrind --tool=lackey`（抓访存 trace）、`./test-solver`。
- 分块思路参考课程可选阅读 *Using Blocking to Increase Temporal Locality*。
- 使用 AI 助手辅助推导组号映射、核对 miss 估算与整理报告结构；所有实现均在本机用 `driver.py` 实际跑到 110 分后才写进报告。
