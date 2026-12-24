/** Host-only WIT standard protocol vectors. No FreeRTOS, BSP or physical serial port. */
#include "jy901s_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error Run the protocol tests with assertions enabled.
#endif

static const uint8_t s_angle[] =
    {0x55, 0x53, 0x00, 0x20, 0x00, 0xF0, 0x00, 0x40, 0x00, 0x00, 0xF8};

static uint32_t Feed(Jy901sDecoder *decoder, Jy901sData *data, const uint8_t *bytes, size_t size)
{
    uint32_t count = 0U;
    size_t i;

    for (i = 0U; i < size; ++i)
    {
        if (Jy901s_Decode(decoder, bytes[i], data))
        {
            ++count;
        }
    }
    return count;
}

static void TestMeasurements(void)
{
    static const uint8_t accel[] =
        {0x55, 0x51, 0x00, 0xF8, 0x00, 0x00, 0x00, 0x08, 0x1E, 0xFB, 0xBF};
    static const uint8_t gyro[] =
        {0x55, 0x52, 0x00, 0x40, 0x00, 0xC0, 0x00, 0x20, 0x00, 0x00, 0xC7};
    static const uint8_t angle[] =
        {0x55, 0x53, 0x00, 0x80, 0x00, 0x00, 0x00, 0xC0, 0xAB, 0x90, 0x23};
    static const uint8_t magnetic[] =
        {0x55, 0x54, 0x00, 0x80, 0xFF, 0x7F, 0x53, 0x55, 0xC4, 0x09, 0x1C};
    static const uint8_t quaternion[] =
        {0x55, 0x59, 0x00, 0xE0, 0x00, 0x40, 0x00, 0x80, 0x01, 0x00, 0x4F};
    static const uint8_t registers[] =
        {0x55, 0x5F, 0x34, 0x12, 0xCD, 0xAB, 0x55, 0x55, 0x00, 0x80, 0x9C};
    Jy901sDecoder decoder = {0};
    Jy901sData data = {0};

    assert(Feed(&decoder, &data, accel, sizeof(accel)) == 1U);
    assert(data.lastType == JY901S_TYPE_ACCEL && data.validMask == JY901S_MASK(JY901S_TYPE_ACCEL));
    assert(data.accelG[0] == -1.0F && data.accelG[1] == 0.0F && data.accelG[2] == 1.0F);
    assert(data.temperatureC == -12.5F);
    assert(Feed(&decoder, &data, gyro, sizeof(gyro)) == 1U);
    assert(data.gyroDps[0] == 1000.0F && data.gyroDps[1] == -1000.0F && data.gyroDps[2] == 500.0F);
    assert(Feed(&decoder, &data, angle, sizeof(angle)) == 1U);
    assert(data.angleDeg[0] == -180.0F && data.angleDeg[2] == -90.0F && data.version == 0x90ABU);
    assert(Feed(&decoder, &data, magnetic, sizeof(magnetic)) == 1U);
    assert(data.magnetic[0] == INT16_MIN && data.magnetic[1] == INT16_MAX);
    assert(data.magnetic[2] == 0x5553 && data.temperatureC == 25.0F);
    assert(Feed(&decoder, &data, quaternion, sizeof(quaternion)) == 1U);
    assert(data.quaternion[0] == -0.25F && data.quaternion[1] == 0.5F);
    assert(data.quaternion[2] == -1.0F && data.quaternion[3] == 1.0F / 32768.0F);
    assert(Feed(&decoder, &data, registers, sizeof(registers)) == 1U);
    assert(data.registers[0] == 0x1234U && data.registers[1] == 0xABCDU);
    assert(data.registers[2] == 0x5555U && data.registers[3] == 0x8000U);
    assert(data.frames == 6U && data.registerFrames == 1U && data.lastType == JY901S_TYPE_REGISTERS);
    assert(data.validMask == 0x821EU && data.angleDeg[0] == -180.0F && decoder.rejected == 0U);
}

static void TestStream(void)
{
    static const uint8_t noise[] = {0xFF, 0xAA, 0x51, 0x00, 0x55, 0x52, 0x55};
    static const uint8_t timeFrame[] =
        {0x55, 0x50, 0x53, 0x55, 0x55, 0x53, 0x14, 0x00, 0x00, 0x00, 0x09};
    uint8_t pair[2U * sizeof(s_angle)];
    size_t i;

    (void)memcpy(pair, s_angle, sizeof(s_angle));
    (void)memcpy(&pair[sizeof(s_angle)], s_angle, sizeof(s_angle));
    for (i = 1U; i < sizeof(s_angle); ++i)
    {
        Jy901sDecoder decoder = {0};
        Jy901sData data = {0};

        assert(Feed(&decoder, &data, pair, i) == 0U);
        assert(decoder.used == i && data.validMask == 0U);
        assert(Feed(&decoder, &data, &pair[i], sizeof(pair) - i) == 2U);
        assert(data.angleDeg[0] == 45.0F && data.angleDeg[1] == -22.5F && data.angleDeg[2] == 90.0F);
        assert(Feed(&decoder, &data, timeFrame, sizeof(timeFrame)) == 0U);
        assert(decoder.used == 0U && decoder.rejected == 0U && data.frames == 2U);
        assert(Feed(&decoder, &data, noise, sizeof(noise)) == 0U);
        assert(Feed(&decoder, &data, s_angle, sizeof(s_angle)) == 1U);
        assert(decoder.rejected != 0U && data.frames == 3U);
    }

    /* Drop each byte in turn. The following intact frame must still decode. */
    for (i = 0U; i < sizeof(s_angle); ++i)
    {
        Jy901sDecoder decoder = {0};
        Jy901sData data = {0};

        assert(Feed(&decoder, &data, pair, i) == 0U);
        assert(Feed(&decoder, &data, &pair[i + 1U], sizeof(pair) - i - 1U) == 1U);
        assert(decoder.used == 0U && data.frames == 1U && data.lastType == JY901S_TYPE_ANGLE);
    }
}

static void TestChecksum(void)
{
    Jy901sDecoder decoder = {0};
    Jy901sData data = {0};
    uint8_t corrupt[sizeof(s_angle)];

    (void)memcpy(corrupt, s_angle, sizeof(corrupt));
    corrupt[4] ^= 1U;
    assert(Feed(&decoder, &data, corrupt, sizeof(corrupt)) == 0U);
    assert(data.frames == 0U && data.validMask == 0U && decoder.rejected == 1U);
    assert(Feed(&decoder, &data, s_angle, sizeof(s_angle)) == 1U);
    corrupt[1] = JY901S_TYPE_REGISTERS;
    assert(Feed(&decoder, &data, corrupt, sizeof(corrupt)) == 0U);
    assert(data.lastType == JY901S_TYPE_ANGLE && data.registerFrames == 0U && data.frames == 1U);
}

static void TestCommands(void)
{
    static const uint8_t unlock[] = {0xFF, 0xAA, 0x69, 0x88, 0xB5};
    static const uint8_t read[] = {0xFF, 0xAA, 0x27, 0x34, 0x00};
    static const uint8_t write[] = {0xFF, 0xAA, 0x02, 0x0E, 0x02};
    static const uint8_t save[] = {0xFF, 0xAA, 0x00, 0x00, 0x00};
    uint8_t command[JY901S_COMMAND_SIZE];

    assert(sizeof(command) == 5U);
    Jy901s_Encode(command, JY901S_REG_UNLOCK, JY901S_UNLOCK_KEY);
    assert(memcmp(command, unlock, sizeof(unlock)) == 0);
    Jy901s_Encode(command, JY901S_REG_READ, 0x34U);
    assert(memcmp(command, read, sizeof(read)) == 0);
    Jy901s_Encode(command, 0x02U, 0x020EU);
    assert(memcmp(command, write, sizeof(write)) == 0);
    Jy901s_Encode(command, JY901S_REG_SAVE, 0U);
    assert(memcmp(command, save, sizeof(save)) == 0);
}

int main(void)
{
    TestMeasurements();
    TestStream();
    TestChecksum();
    TestCommands();
    (void)puts("PASS JY901S measurements, register reply, split/merged frames, resync, checksum, commands");
    return 0;
}
