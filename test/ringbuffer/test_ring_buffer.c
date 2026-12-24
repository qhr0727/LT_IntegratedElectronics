/**
 * @file test_ring_buffer.c
 * @brief 对照线性 FIFO 验证复制、跨段借用、部分提交和回绕后的数据次序。
 */
#include "ring_buffer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef RING_TEST_THREADS
#include <threads.h>
#endif

/* Release 也必须执行检查，不能随 NDEBUG 一同消失。 */
#define CHECK(condition)                                                         \
    do                                                                           \
    {                                                                            \
        if (!(condition))                                                        \
        {                                                                        \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);      \
            exit(EXIT_FAILURE);                                                  \
        }                                                                        \
    } while (0)

static void CheckLimits(void)
{
    struct ring_buf rb;
    uint8_t byte;
    const uint8_t input[] = { 0xA5U, 0x5AU };
    uint8_t out;
    CHECK(!ring_buf_init(NULL, 1U, &byte));
    CHECK(!ring_buf_init(&rb, 1U, NULL));
    CHECK(!ring_buf_init(&rb, 0U, &byte));
    CHECK(!ring_buf_init(&rb, RING_BUFFER_MAX_SIZE + 1U, &byte));
    CHECK(ring_buf_init(&rb, 1U, &byte));
    CHECK(ring_buf_is_empty(&rb) && !ring_buf_is_full(&rb));
    CHECK(ring_buf_commit(&rb, 0U) && ring_buf_consume(&rb, 0U));
    CHECK(ring_buf_put(&rb, NULL, 1U) == 0U);
    CHECK(ring_buf_put(&rb, input, 2U) == 1U);
    CHECK(!ring_buf_init(&rb, 0U, &byte));
    CHECK(ring_buf_is_full(&rb) && !ring_buf_is_empty(&rb));
    CHECK(ring_buf_get(&rb, NULL, 1U) == 0U);
    CHECK(ring_buf_peek(&rb, NULL, 1U) == 0U);
    CHECK(!ring_buf_commit(&rb, 1U) && !ring_buf_consume(&rb, 2U));
    CHECK(ring_buf_put(&rb, &input[1], 1U) == 0U);
    CHECK(ring_buf_get(&rb, &out, 1U) == 1U && out == input[0]);
    CHECK(ring_buf_get(&rb, &out, 1U) == 0U);
    CHECK(ring_buf_put(&rb, &input[1], 1U) == 1U);
    CHECK(ring_buf_get(&rb, &out, 1U) == 1U && out == input[1]);
}

/** @brief 消费者持有首段时继续写入，验证写端只能使用已经释放的空间。 */
static void CheckBorrowedData(void)
{
    struct ring_buf rb;
    uint8_t storage[5];
    uint8_t *dst;
    const uint8_t *src;
    const uint8_t input[] = { 1U, 2U, 3U, 4U, 5U, 6U };
    CHECK(ring_buf_init(&rb, sizeof(storage), storage));
    CHECK(ring_buf_put(&rb, input, 4U) == 4U && ring_buf_consume(&rb, 4U));

    CHECK(ring_buf_put_ptr(&rb, &dst, 0U) == 1U);
    dst[0] = input[0];
    CHECK(ring_buf_put_ptr(&rb, &dst, 1U) == 4U);
    memcpy(dst, &input[1], 2U);
    CHECK(ring_buf_is_empty(&rb));
    CHECK(ring_buf_put_ptr(&rb, &dst, SIZE_MAX) == 0U && dst == NULL);
    CHECK(!ring_buf_commit(&rb, 6U) && ring_buf_is_empty(&rb));
    CHECK(ring_buf_commit(&rb, 3U));
    CHECK(ring_buf_get_ptr(&rb, &src, 1U) == 2U && !memcmp(src, &input[1], 2U));
    CHECK(ring_buf_get_ptr(&rb, &src, SIZE_MAX) == 0U && src == NULL);
    CHECK(ring_buf_get_ptr(&rb, &src, 0U) == 1U && src == &storage[4]);
    CHECK(ring_buf_put(&rb, &input[3], 3U) == 2U && ring_buf_is_full(&rb));
    CHECK(*src == input[0]);
    CHECK(ring_buf_consume(&rb, 1U));
    CHECK(ring_buf_put(&rb, &input[5], 1U) == 1U);
    CHECK(ring_buf_get_ptr(&rb, &src, 0U) == 5U && !memcmp(src, &input[1], 5U));
    ring_buf_reset(&rb);
    CHECK(ring_buf_capacity_get(&rb) == sizeof(storage) && ring_buf_is_empty(&rb));
    CHECK(ring_buf_put_ptr(&rb, &dst, 0U) == sizeof(storage) && dst == storage);
    CHECK(ring_buf_get_ptr(&rb, &src, 0U) == 0U && src == NULL);
}

static uint32_t Next(uint32_t *seed)
{
    *seed = *seed * 1664525U + 1013904223U;
    return *seed;
}

/** @brief 每次操作后比较全部可读内容及边界哨兵，独立验证不同容量下的读写指针。 */
static void CheckModel(size_t capacity)
{
    enum { MAX_BYTES = 300 };
    uint8_t storage[MAX_BYTES + 2U] = { 0 };
    uint8_t input[MAX_BYTES + 1U], output[MAX_BYTES + 1U], reference[MAX_BYTES];
    size_t used = 0U;
    uint32_t seed = (uint32_t)capacity;
    struct ring_buf rb;
    CHECK(capacity <= MAX_BYTES);
    storage[0] = 0x5AU;
    storage[capacity + 1U] = 0xA5U;
    CHECK(ring_buf_init(&rb, capacity, &storage[1]));

    for (size_t step = 0U; step < 20000U; ++step)
    {
        const uint32_t op = (Next(&seed) >> 16U) % 5U;
        const size_t request = Next(&seed) % (capacity + 2U);
        if (op < 2U)
        {
            const size_t freeBytes = capacity - used;
            const size_t n = (request < freeBytes) ? request : freeBytes;
            for (size_t i = 0U; i < request; ++i)
            {
                input[i] = (uint8_t)(Next(&seed) >> 24U);
            }
            if (op == 0U)
            {
                CHECK(ring_buf_put(&rb, input, request) == n);
            }
            else
            {
                for (size_t offset = 0U; offset < n; )
                {
                    uint8_t *ptr;
                    const size_t span = ring_buf_put_ptr(&rb, &ptr, offset);
                    CHECK(span > 0U && span <= freeBytes - offset);
                    const size_t chunk = (span < n - offset) ? span : n - offset;
                    memcpy(ptr, &input[offset], chunk);
                    offset += chunk;
                }
                CHECK(ring_buf_size_get(&rb) == used && ring_buf_commit(&rb, n));
            }
            memcpy(reference + used, input, n);
            used += n;
        }
        else
        {
            const size_t n = (request < used) ? request : used;
            if (op == 2U)
            {
                CHECK(ring_buf_get(&rb, output, request) == n && !memcmp(output, reference, n));
            }
            else
            {
                for (size_t offset = 0U; offset < used; )
                {
                    const uint8_t *ptr;
                    const size_t span = ring_buf_get_ptr(&rb, &ptr, offset);
                    CHECK(span > 0U && span <= used - offset);
                    CHECK(!memcmp(ptr, &reference[offset], span));
                    offset += span;
                }
                CHECK(ring_buf_consume(&rb, n));
            }
            used -= n;
            memmove(reference, reference + n, used);
        }
        CHECK(ring_buf_peek(&rb, output, sizeof(output)) == used);
        CHECK(!memcmp(output, reference, used));
        CHECK(ring_buf_size_get(&rb) == used && ring_buf_space_get(&rb) == capacity - used);
        CHECK(ring_buf_is_empty(&rb) == (used == 0U));
        CHECK(ring_buf_is_full(&rb) == (used == capacity));
        CHECK(storage[0] == 0x5AU && storage[capacity + 1U] == 0xA5U);
    }
}

#ifdef RING_TEST_THREADS
enum { TRANSFER_BYTES = 4U * 1024U * 1024U };

/** @brief 每个字节取决于流内位置，跨环回绕时仍可检出漏读和重复读取。 */
static uint8_t Pattern(size_t pos)
{
    return (uint8_t)((pos * 37U) ^ (pos >> 8U) ^ (pos >> 16U));
}

static int Produce(void *context)
{
    struct ring_buf *rb = context;
    uint8_t block[73];
    size_t sent = 0U;
    while (sent < TRANSFER_BYTES)
    {
        const size_t left = TRANSFER_BYTES - sent;
        const size_t n = (left < sizeof(block)) ? left : sizeof(block);
        for (size_t i = 0U; i < n; ++i)
        {
            block[i] = Pattern(sent + i);
        }
        const size_t accepted = ring_buf_put(rb, block, n);
        sent += accepted;
        if (accepted == 0U)
        {
            thrd_yield();
        }
    }
    return 0;
}

/** @brief 一个线程复制写入，另一个线程借用连续段。持有指针时主动让出 CPU。 */
static void CheckConcurrent(void)
{
    struct ring_buf rb;
    uint8_t storage[257];
    thrd_t writer;
    int result;
    CHECK(ring_buf_init(&rb, sizeof(storage), storage));
    CHECK(thrd_create(&writer, Produce, &rb) == thrd_success);
    size_t received = 0U;
    while (received < TRANSFER_BYTES)
    {
        const uint8_t *data;
        const size_t span = ring_buf_get_ptr(&rb, &data, 0U);
        if (span == 0U)
        {
            thrd_yield();
            continue;
        }
        CHECK(span <= TRANSFER_BYTES - received);
        thrd_yield();
        for (size_t i = 0U; i < span; ++i)
        {
            CHECK(data[i] == Pattern(received + i));
        }
        CHECK(ring_buf_consume(&rb, span));
        received += span;
    }
    CHECK(thrd_join(writer, &result) == thrd_success && result == 0);
    CHECK(ring_buf_is_empty(&rb));
    puts("PASS ring_buffer: 4 MiB SPSC transfer across two threads");
}
#endif

int main(void)
{
    const size_t capacities[] = { 1U, 2U, 3U, 7U, 12U, 31U, 256U, 300U };
    CheckLimits();
    CheckBorrowedData();
    for (size_t i = 0U; i < sizeof(capacities) / sizeof(capacities[0]); ++i)
    {
        CheckModel(capacities[i]);
    }
    puts("PASS ring_buffer: boundaries, borrowed data and 160000 FIFO model operations");
#ifdef RING_TEST_THREADS
    CheckConcurrent();
#endif
    return 0;
}
