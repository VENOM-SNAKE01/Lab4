/*
 * trans.c - Matrix transpose B = A^T
 *
 * Each transpose function must have a prototype of the form:
 * void trans(int M, int N, int A[N][M], int B[M][N]);
 *
 * A transpose function is evaluated by counting the number of misses
 * on a 1KB direct mapped cache with a block size of 32 bytes.
 */
#include <stdio.h>
#include "cachelab.h"

int is_transpose(int M, int N, int A[N][M], int B[M][N]);

/*
 * transpose_submit - This is the solution transpose function that you
 *     will be graded on for Part B of the assignment. Do not change
 *     the description string "Transpose submission", as the driver
 *     searches for that string to identify the transpose function to
 *     be graded.
 */
char transpose_submit_desc[] = "Transpose submission";
void transpose_submit(int M, int N, int A[N][M], int B[M][N])
{
    int i, j, k, t;
    int v0, v1, v2, v3, v4, v5, v6, v7;

    /*
     * 缓存参数固定为 s = 5、E = 1、b = 5：32 组、直接映射、一行 8 个 int。
     * A 的一行按 8 个 int 一个块切开，块号就是行号 * (M / 8) 再偏列块，
     * 下标对 32 取模后 A、B 的同一行会落在同一组，冲突 miss 主要来自这里。
     */
    if (M == 32 && N == 32) {
        /* 8x8 分块：一个 8x8 块里 A 占 8 行、B 占 8 行，正好 16 组，放得下 */
        for (i = 0; i < 32; i += 8) {
            for (j = 0; j < 32; j += 8) {
                for (k = 0; k < 8; k++) {
                    /* 先把一整行 8 个元素读进寄存器，再一次性写到 B 的 8 行 */
                    v0 = A[i + k][j + 0];
                    v1 = A[i + k][j + 1];
                    v2 = A[i + k][j + 2];
                    v3 = A[i + k][j + 3];
                    v4 = A[i + k][j + 4];
                    v5 = A[i + k][j + 5];
                    v6 = A[i + k][j + 6];
                    v7 = A[i + k][j + 7];
                    B[j + 0][i + k] = v0;
                    B[j + 1][i + k] = v1;
                    B[j + 2][i + k] = v2;
                    B[j + 3][i + k] = v3;
                    B[j + 4][i + k] = v4;
                    B[j + 5][i + k] = v5;
                    B[j + 6][i + k] = v6;
                    B[j + 7][i + k] = v7;
                }
            }
        }
        return;
    }

    /*
     * 64x64 时一行 64 个 int = 8 个块，连续 4 行正好占满 32 组，
     * 第 r 行和第 r + 4 行映射到同一组，所以不能一次抱着 8 行 A。
     * 做法：先把 A 上半 4 行的右半暂存到 B 的左上 4 行里（同一批缓存行，
     * 不额外付 miss），再在下半 4 行的循环里把暂存值搬回正确位置。
     */
    if (M == 64 && N == 64) {
        for (i = 0; i < 64; i += 8) {
            for (j = 0; j < 64; j += 8) {
                for (k = 0; k < 4; k++) {
                    v0 = A[i + k][j + 0];
                    v1 = A[i + k][j + 1];
                    v2 = A[i + k][j + 2];
                    v3 = A[i + k][j + 3];
                    v4 = A[i + k][j + 4];
                    v5 = A[i + k][j + 5];
                    v6 = A[i + k][j + 6];
                    v7 = A[i + k][j + 7];
                    B[j + 0][i + k] = v0;
                    B[j + 1][i + k] = v1;
                    B[j + 2][i + k] = v2;
                    B[j + 3][i + k] = v3;
                    /* 右半先寄存在 B[j..j+3][i+4..i+7]，等下半行处理时再搬走 */
                    B[j + 0][i + k + 4] = v4;
                    B[j + 1][i + k + 4] = v5;
                    B[j + 2][i + k + 4] = v6;
                    B[j + 3][i + k + 4] = v7;
                }
                for (t = 0; t < 4; t++) {
                    /* A 下半 4 行的第 j + t 列：目标在 B 的第 j + t 行 */
                    v0 = A[i + 4][j + t];
                    v1 = A[i + 5][j + t];
                    v2 = A[i + 6][j + t];
                    v3 = A[i + 7][j + t];
                    /* 先把上一轮寄存的值取出来，再覆盖它们 */
                    v4 = B[j + t][i + 4];
                    v5 = B[j + t][i + 5];
                    v6 = B[j + t][i + 6];
                    v7 = B[j + t][i + 7];
                    B[j + t][i + 4] = v0;
                    B[j + t][i + 5] = v1;
                    B[j + t][i + 6] = v2;
                    B[j + t][i + 7] = v3;
                    /* 寄存值本来属于 A 上半 4 行的右半，落到 B 下半 4 行的左半 */
                    B[j + 4 + t][i + 0] = v4;
                    B[j + 4 + t][i + 1] = v5;
                    B[j + 4 + t][i + 2] = v6;
                    B[j + 4 + t][i + 3] = v7;
                }
                for (k = 0; k < 4; k++) {
                    /* 剩下的右下 4x4：A 下半 4 行的右半，落到 B 下半 4 行的右半 */
                    v0 = A[i + 4][j + 4 + k];
                    v1 = A[i + 5][j + 4 + k];
                    v2 = A[i + 6][j + 4 + k];
                    v3 = A[i + 7][j + 4 + k];
                    B[j + 4 + k][i + 4] = v0;
                    B[j + 4 + k][i + 5] = v1;
                    B[j + 4 + k][i + 6] = v2;
                    B[j + 4 + k][i + 7] = v3;
                }
            }
        }
        return;
    }

    /*
     * 61x67 这种非 8 倍数尺寸：行宽不是 32 字节的整数倍，
     * 相邻两行会错开若干个块，用 16x16 分块把冲突压下去，越界部分单独判断。
     */
    for (i = 0; i < N; i += 16) {
        for (j = 0; j < M; j += 16) {
            for (k = i; k < i + 16 && k < N; k++) {
                for (t = j; t < j + 16 && t < M; t++)
                    B[t][k] = A[k][t];
            }
        }
    }
}

/*
 * You can define additional transpose functions below. We've defined
 * a simple one below to help you get started.
 */

/*
 * trans - A simple baseline transpose function, not optimized for the cache.
 */
char trans_desc[] = "Simple row-wise scan transpose";
void trans(int M, int N, int A[N][M], int B[M][N])
{
    int i, j, tmp;

    for (i = 0; i < N; i++) {
        for (j = 0; j < M; j++) {
            tmp = A[i][j];
            B[j][i] = tmp;
        }
    }

}

/*
 * registerFunctions - This function registers your transpose
 *     functions with the driver.  At runtime, the driver will
 *     evaluate each of the registered functions and summarize their
 *     performance. This is a handy way to experiment with different
 *     transpose strategies.
 */
void registerFunctions()
{
    /* Register your solution function */
    registerTransFunction(transpose_submit, transpose_submit_desc);

    /* Register any additional transpose functions */
    registerTransFunction(trans, trans_desc);

}

/*
 * is_transpose - This helper function checks if B is the transpose of
 *     A. You can check the correctness of your transpose by calling
 *     it before returning from the transpose function.
 */
int is_transpose(int M, int N, int A[N][M], int B[M][N])
{
    int i, j;

    for (i = 0; i < N; i++) {
        for (j = 0; j < M; ++j) {
            if (A[i][j] != B[j][i]) {
                return 0;
            }
        }
    }
    return 1;
}

