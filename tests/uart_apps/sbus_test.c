/**
 * @file sbus_test.c
 * @brief 在主机上验证真实 SBUS 解析器的通道拆包、标志位和失步恢复。
 */
#include "sbus_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* 下标 12 处的字节与帧头相同，解包时不可提前重新同步。 */
static const uint8_t s_packet[SBUS_FRAME_SIZE] = {
    0x0F,
    0x00, 0x08, 0x00, 0x2B, 0xC0, 0x07, 0xC0, 0x89, 0xFF, 0xFF, 0x61,
    0x0F, 0x00, 0x81, 0x34, 0xFD, 0x4F, 0x38, 0x01, 0x54, 0x21, 0xC0,
    0x00, 0x00
};
static const uint16_t s_channels[SBUS_CHANNEL_COUNT] = {
    0, 1, 172, 992, 1024, 1811, 2047, 783, 15, 32, 1234, 2046, 900, 2, 85, 1537
};

static unsigned Feed(SbusDecoder *decoder, const uint8_t *data, size_t size, SbusFrame *frame)
{
    unsigned count = 0U;
    size_t i;

    for (i = 0U; i < size; ++i)
    {
        if (Sbus_Decode(decoder, data[i], frame))
        {
            ++count;
        }
    }
    return count;
}

static void CheckPackets(void)
{
    static const uint8_t tails[] = {0x00, 0x04, 0x14, 0x24, 0x34};
    SbusDecoder decoder = {0};
    SbusFrame frame = {0};
    uint8_t packet[SBUS_FRAME_SIZE];
    uint8_t flags;
    size_t i;

    (void)memcpy(packet, s_packet, sizeof(packet));
    for (i = 0U; i < sizeof(tails); ++i)
    {
        packet[24] = tails[i];
        for (flags = 0U; flags < 16U; ++flags)
        {
            packet[23] = flags;
            assert(Feed(&decoder, packet, sizeof(packet), &frame) == 1U);
            assert(memcmp(frame.channels, s_channels, sizeof(s_channels)) == 0);
            assert(frame.ch17 == ((flags & 1U) != 0U));
            assert(frame.ch18 == ((flags & 2U) != 0U));
            assert(frame.frameLost == ((flags & 4U) != 0U));
            assert(frame.failsafe == ((flags & 8U) != 0U));
        }
    }
    assert(decoder.rejected == 0U && decoder.used == 0U);
}

static void CheckMalformed(void)
{
    const uint8_t noise[] = {0x80, 0xFF, 0xF0, 0x55};
    SbusDecoder decoder = {0};
    SbusFrame frame = {0};
    uint8_t packet[SBUS_FRAME_SIZE] = {0x0F};

    frame.channels[0] = 123U;
    assert(Feed(&decoder, noise, sizeof(noise), &frame) == 0U);
    packet[23] = 0x10U;
    assert(Feed(&decoder, packet, sizeof(packet), &frame) == 0U);
    packet[23] = 0U;
    packet[24] = 0x44U;
    assert(Feed(&decoder, packet, sizeof(packet), &frame) == 0U);
    assert(frame.channels[0] == 123U && decoder.rejected == 2U);
    assert(Feed(&decoder, s_packet, sizeof(s_packet), &frame) == 1U);
    assert(memcmp(frame.channels, s_channels, sizeof(s_channels)) == 0);
}

static void CheckBoundaries(void)
{
    size_t i;

    for (i = 0U; i < SBUS_FRAME_SIZE; ++i)
    {
        SbusDecoder decoder = {0};
        SbusFrame frame = {0};
        assert(Feed(&decoder, s_packet, i, &frame) == 0U);
        assert(Feed(&decoder, s_packet + i, SBUS_FRAME_SIZE - i, &frame) == 1U);

        /* 在每个位置分别丢掉 1 个字节，紧随其后的完整帧仍应被识别。 */
        assert(Feed(&decoder, s_packet, i, &frame) == 0U);
        assert(Feed(&decoder, s_packet + i + 1U, SBUS_FRAME_SIZE - i - 1U, &frame) == 0U);
        assert(Feed(&decoder, s_packet, sizeof(s_packet), &frame) == 1U);
        assert(memcmp(frame.channels, s_channels, sizeof(s_channels)) == 0);
        assert(decoder.used == 0U && decoder.rejected != 0U);
    }
}

int main(void)
{
    CheckPackets();
    CheckMalformed();
    CheckBoundaries();
    puts("PASS: SBUS channels, flags, footers, malformed frames, splits and byte loss");
    return 0;
}
