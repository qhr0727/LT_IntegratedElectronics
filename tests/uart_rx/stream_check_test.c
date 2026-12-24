/** Host-only runner: exercise the actual stream_check.c using Python vectors. */
#include "stream_check.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static void FeedSplit(StreamCheck *check, const uint8_t *data, size_t len, int mode)
{
    static const size_t chunks[] = {1U, 7U, 127U, 128U, 129U, 255U, 256U,
                                    257U, 511U, 2047U, 2048U, 2049U, 3U};
    size_t offset = 0U;
    size_t chunk_index = 0U;

    StreamCheck_Feed(check, NULL, 0U);
    while (offset < len)
    {
        size_t chunk = (mode == 0) ? len : ((mode == 1) ? 1U :
            chunks[chunk_index % (sizeof(chunks) / sizeof(chunks[0]))]);

        if (chunk > len - offset)
        {
            chunk = len - offset;
        }
        StreamCheck_Feed(check, &data[offset], chunk);
        StreamCheck_Feed(check, NULL, 0U);
        offset += chunk;
        chunk_index++;
    }
}

int main(int argc, char **argv)
{
    FILE *file;
    long file_length;
    uint8_t *data;
    size_t length;
    int mode;
    StreamCheck check;

    if (argc != 3)
    {
        (void)fprintf(stderr, "usage: stream_check_test vector.bin mode\n");
        return 2;
    }
    mode = atoi(argv[2]);
    file = fopen(argv[1], "rb");
    if ((file == NULL) || (fseek(file, 0L, SEEK_END) != 0))
    {
        return 3;
    }
    file_length = ftell(file);
    if ((file_length < 0L) || (fseek(file, 0L, SEEK_SET) != 0))
    {
        (void)fclose(file);
        return 4;
    }
    length = (size_t)file_length;
    data = (uint8_t *)malloc(length == 0U ? 1U : length);
    if ((data == NULL) || (fread(data, 1U, length, file) != length))
    {
        (void)fclose(file);
        free(data);
        return 5;
    }
    (void)fclose(file);
    StreamCheck_Init(&check);
    if (mode == 3)
    {
        FeedSplit(&check, data, length < 37U ? length : 37U, 2);
        StreamCheck_Reset(&check);
    }
    else if (mode == 4)
    {
        const uint8_t bad = (uint8_t)((length > 0U ? data[0] : 0xC5U) ^ 0x80U);

        StreamCheck_Feed(&check, &bad, 1U);
        StreamCheck_Reset(&check);
    }
    FeedSplit(&check, data, length, mode >= 3 ? 2 : mode);
    (void)printf("{\"expected_state\":%" PRIu32 ",\"reset_count\":%" PRIu32
                 ",\"total_bytes\":%" PRIu64 ",\"session_bytes\":%" PRIu64
                 ",\"mismatch_count\":%" PRIu64 ",\"first_error_valid\":%u"
                 ",\"first_error_offset\":%" PRIu64
                 ",\"first_error_session_offset\":%" PRIu64
                 ",\"last_error_offset\":%" PRIu64
                 ",\"first_error_session\":%" PRIu32
                 ",\"first_expected\":%u,\"first_actual\":%u}\n",
                 check.expected_state, check.reset_count, check.total_bytes,
                 check.session_bytes, check.mismatch_count,
                 check.first_error_valid ? 1U : 0U, check.first_error_offset,
                 check.first_error_session_offset, check.last_error_offset,
                 check.first_error_session, (unsigned int)check.first_expected,
                 (unsigned int)check.first_actual);
    free(data);
    return 0;
}
