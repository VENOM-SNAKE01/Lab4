/*
 * mul.c - Matrix multiply C = A * B
 *
 * Each multiply function must have a prototype of the form:
 * void mul(int M, int N, int A[N][M], int B[M][N], int C[N][N]);
 *
 * A multiply function is evaluated by counting the number of misses
 * on a 1KB direct mapped cache with a block size of 32 bytes.
 */
#include <stdio.h>
#include "cachelab.h"

int is_mul(int M, int N, int A[N][M], int B[M][N], int C[N][N]);

/*
 * mul_submit - This is the solution multiply function that you will be
 *     graded on for Part C of the assignment. Do not change the
 *     description string "Multiply submission", as the driver searches
 *     for that string to identify the multiply function to be graded.
 *     C starts out holding garbage, so every element of C must be written.
 */
char mul_submit_desc[] = "Multiply submission";
void mul_submit(int M, int N, int A[N][M], int B[M][N], int C[N][N])
{
    int i, j, k, r, a;
    int b0, b1, b2, b3, b4, b5, b6, b7;

    /*
     * 缓存只有 32 组、1KB，A、B、C 各 128 个块，朴素写法里 B 按列取，
     * 每取一个元素都要换一个块。这里固定一次算 4 行 C、8 列 C：
     * B[k][j..j+7] 正好是一个块，读进来供 4 行复用；
     * C 的 4 行占 4 个块，和 B 的块只在行号模 8 相同时撞组。
     */
    for (i = 0; i < N; i += 4) {
        for (j = 0; j < N; j += 8) {
            for (k = 0; k < M; k++) {
                /* 一整个块一次读完，后面 4 行共用 */
                b0 = B[k][j + 0];
                b1 = B[k][j + 1];
                b2 = B[k][j + 2];
                b3 = B[k][j + 3];
                b4 = B[k][j + 4];
                b5 = B[k][j + 5];
                b6 = B[k][j + 6];
                b7 = B[k][j + 7];
                for (r = i; r < i + 4; r++) {
                    a = A[r][k];
                    if (k == 0) {
                        C[r][j + 0] = a * b0;
                        C[r][j + 1] = a * b1;
                        C[r][j + 2] = a * b2;
                        C[r][j + 3] = a * b3;
                        C[r][j + 4] = a * b4;
                        C[r][j + 5] = a * b5;
                        C[r][j + 6] = a * b6;
                        C[r][j + 7] = a * b7;
                    } else {
                        C[r][j + 0] += a * b0;
                        C[r][j + 1] += a * b1;
                        C[r][j + 2] += a * b2;
                        C[r][j + 3] += a * b3;
                        C[r][j + 4] += a * b4;
                        C[r][j + 5] += a * b5;
                        C[r][j + 6] += a * b6;
                        C[r][j + 7] += a * b7;
                    }
                }
            }
        }
    }
}

/*
 * mul - A simple baseline multiply function, not optimized for the cache.
 */
char mul_desc[] = "Simple i-j-k multiply";
void mul(int M, int N, int A[N][M], int B[M][N], int C[N][N])
{
    int i, j, k, tmp;

    for (i = 0; i < N; i++) {
        for (j = 0; j < N; j++) {
            tmp = 0;
            for (k = 0; k < M; k++)
                tmp += A[i][k] * B[k][j];
            C[i][j] = tmp;
        }
    }
}

/*
 * registerFunctions - This function registers your multiply functions
 *     with the driver. At runtime, the driver will evaluate each of the
 *     registered functions and summarize their performance. This is a
 *     handy way to experiment with different multiply strategies.
 */
void registerFunctions()
{
    /* Register your solution function */
    registerMulFunction(mul_submit, mul_submit_desc);

    /* Register any additional multiply functions */
    registerMulFunction(mul, mul_desc);
}

/*
 * is_mul - This helper function checks if C is the product of A and B.
 *     You can check the correctness of your multiply by calling it
 *     before returning from the multiply function.
 */
int is_mul(int M, int N, int A[N][M], int B[M][N], int C[N][N])
{
    int i, j, k, num;

    for (i = 0; i < N; i++) {
        for (j = 0; j < N; j++) {
            num = 0;
            for (k = 0; k < M; k++)
                num += A[i][k] * B[k][j];
            if (num != C[i][j])
                return 0;
        }
    }
    return 1;
}
