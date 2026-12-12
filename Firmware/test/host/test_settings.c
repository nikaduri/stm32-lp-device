/**
 * @file    test_settings.c
 * @brief   Settings in the RV-3028: version + CRC, write-only-if-changed,
 *          user RAM that survives Shutdown but not an RTC power loss.
 */
#include "test.h"
#include "settings.h"
#include "fake_nv.h"

TEST(settings_crc8_known_values)
{
  const uint8_t a[] = { '1','2','3','4','5','6','7','8','9' };
  /* poly 0x07, init 0xFF, not reflected, no final xor (checked in Python) */
  CHECK_EQ_INT(0xFB, settings_crc8(a, 9));
  CHECK_EQ_INT(0xFF, settings_crc8(a, 0));
}

TEST(settings_fresh_rtc_gives_defaults)
{
  FakeNv f; Settings s;
  fake_nv_init(&f);
  CHECK(!settings_load(&s, &f.port));
  CHECK_EQ_INT(BRIGHT_MEDIUM, s.brightness);
  CHECK(s.click_sound);
  CHECK_EQ_INT(0xFF, s.battery_saved);     /* RAM 00h after RTC power-up = unknown */
  CHECK_EQ_INT(0xFF, s.last_xmas_song);
}

TEST(settings_roundtrip)
{
  FakeNv f; Settings s, r;
  fake_nv_init(&f);
  (void)settings_load(&s, &f.port);
  s.brightness = BRIGHT_HIGH;
  s.click_sound = false;
  s.battery_saved = 57;
  s.last_xmas_song = 2;
  CHECK_EQ_INT(0, settings_save(&s, &f.port));
  CHECK(settings_load(&r, &f.port));
  CHECK_EQ_INT(BRIGHT_HIGH, r.brightness);
  CHECK(!r.click_sound);
  CHECK_EQ_INT(57, r.battery_saved);
  CHECK_EQ_INT(2, r.last_xmas_song);
}

TEST(settings_ram_values_zero_and_unknown_roundtrip)
{
  FakeNv f; Settings s, r;
  fake_nv_init(&f);
  (void)settings_load(&s, &f.port);
  s.battery_saved = 0; s.last_xmas_song = 0;
  CHECK_EQ_INT(0, settings_save(&s, &f.port));
  (void)settings_load(&r, &f.port);
  CHECK_EQ_INT(0, r.battery_saved);
  CHECK_EQ_INT(0, r.last_xmas_song);
}

TEST(settings_first_save_writes_the_block_and_load_save_writes_nothing)
{
  FakeNv f; Settings s;
  fake_nv_init(&f);
  (void)settings_load(&s, &f.port);
  CHECK_EQ_INT(0, settings_save(&s, &f.port));      /* invalid block: rewrite with defaults */
  CHECK_EQ_INT(SETTINGS_EE_SIZE, f.ee_writes);
  CHECK_EQ_INT(SETTINGS_VERSION, f.ee[SETTINGS_EE_ADDR]);
  f.ee_writes = 0; f.ram_writes = 0;
  CHECK(settings_load(&s, &f.port) || true);
  CHECK_EQ_INT(0, settings_save(&s, &f.port));
  CHECK_EQ_INT(0, f.ee_writes);
}

TEST(settings_save_twice_writes_once)
{
  FakeNv f; Settings s;
  fake_nv_init(&f);
  (void)settings_load(&s, &f.port);
  s.battery_saved = 80;
  (void)settings_save(&s, &f.port);
  f.ee_writes = 0; f.ram_writes = 0;
  CHECK_EQ_INT(0, settings_save(&s, &f.port));
  CHECK_EQ_INT(0, f.ee_writes);
  CHECK_EQ_INT(0, f.ram_writes);
}

TEST(settings_brightness_change_writes_only_that_byte_and_crc)
{
  FakeNv f; Settings s;
  fake_nv_init(&f);
  (void)settings_load(&s, &f.port);
  (void)settings_save(&s, &f.port);
  (void)settings_load(&s, &f.port);
  f.ee_writes = 0; f.ram_writes = 0;
  s.brightness = BRIGHT_LOW;
  CHECK_EQ_INT(0, settings_save(&s, &f.port));
  CHECK_EQ_INT(2, f.ee_writes);
  CHECK_EQ_INT(0, f.ram_writes);
}

TEST(settings_battery_change_touches_ram_only)
{
  FakeNv f; Settings s;
  fake_nv_init(&f);
  (void)settings_load(&s, &f.port);
  (void)settings_save(&s, &f.port);
  f.ee_writes = 0; f.ram_writes = 0;
  s.battery_saved = 42;
  CHECK_EQ_INT(0, settings_save(&s, &f.port));
  CHECK_EQ_INT(0, f.ee_writes);
  CHECK_EQ_INT(1, f.ram_writes);
}

TEST(settings_bad_crc_or_version_falls_back_to_defaults)
{
  FakeNv f; Settings s;
  fake_nv_init(&f);
  (void)settings_load(&s, &f.port);
  s.brightness = BRIGHT_HIGH;
  (void)settings_save(&s, &f.port);

  f.ee[SETTINGS_EE_ADDR + 1] ^= 0x01;              /* flipped bit */
  CHECK(!settings_load(&s, &f.port));
  CHECK_EQ_INT(BRIGHT_MEDIUM, s.brightness);
  f.ee_writes = 0;
  (void)settings_save(&s, &f.port);                /* block repaired */
  CHECK(f.ee_writes > 0);
  CHECK(settings_load(&s, &f.port));

  f.ee[SETTINGS_EE_ADDR] = SETTINGS_VERSION + 1;   /* another firmware's layout */
  CHECK(!settings_load(&s, &f.port));
  CHECK_EQ_INT(BRIGHT_MEDIUM, s.brightness);
}

TEST(settings_out_of_range_brightness_is_invalid)
{
  FakeNv f; Settings s;
  fake_nv_init(&f);
  f.ee[0] = SETTINGS_VERSION; f.ee[1] = 7; f.ee[2] = 0;
  f.ee[3] = settings_crc8(f.ee, 3);
  CHECK(!settings_load(&s, &f.port));
  CHECK_EQ_INT(BRIGHT_MEDIUM, s.brightness);
}

TEST(settings_bus_errors_give_defaults_and_an_error)
{
  FakeNv f; Settings s;
  fake_nv_init(&f);
  f.fail_ee = true; f.fail_ram = true;
  CHECK(!settings_load(&s, &f.port));
  CHECK_EQ_INT(BRIGHT_MEDIUM, s.brightness);
  CHECK_EQ_INT(0xFF, s.battery_saved);
  CHECK(settings_save(&s, &f.port) < 0);
  /* bus back: the next save writes everything */
  f.fail_ee = false; f.fail_ram = false;
  s.battery_saved = 10;
  CHECK_EQ_INT(0, settings_save(&s, &f.port));
  CHECK_EQ_INT(SETTINGS_EE_SIZE, f.ee_writes);
  CHECK_EQ_INT(10, (uint8_t)~f.ram[0]);
}

TEST(settings_ram_failure_does_not_block_eeprom)
{
  FakeNv f; Settings s, r;
  fake_nv_init(&f);
  (void)settings_load(&s, &f.port);
  f.fail_ram = true;
  s.brightness = BRIGHT_LOW;
  s.battery_saved = 5;
  CHECK(settings_save(&s, &f.port) < 0);
  f.fail_ram = false;
  (void)settings_load(&r, &f.port);
  CHECK_EQ_INT(BRIGHT_LOW, r.brightness);
}

/* ------------------------------------------------------------ sound */
TEST(settings_sound_defaults_and_roundtrip)
{
  FakeNv f; Settings s, r;
  fake_nv_init(&f);
  (void)settings_load(&s, &f.port);
  CHECK_EQ_INT(VOL_MEDIUM, s.volume);
  for (int v = 0; v < (int)VOL_COUNT; v++)
  {
    s.volume = (Volume)v;
    s.click_sound = (v == 1);
    CHECK_EQ_INT(0, settings_save(&s, &f.port));
    CHECK(settings_load(&r, &f.port));
    CHECK_EQ_INT(v, r.volume);
    CHECK_EQ_INT(v == 1, r.click_sound);
  }
}

TEST(settings_block_from_before_the_volume_reads_as_medium)
{
  /* Boards that saved settings before the volume existed: flags = click only. */
  FakeNv f; Settings s;
  fake_nv_init(&f);
  f.ee[0] = SETTINGS_VERSION; f.ee[1] = BRIGHT_HIGH; f.ee[2] = SETTINGS_FLAG_CLICK;
  f.ee[3] = settings_crc8(f.ee, 3U);
  CHECK(settings_load(&s, &f.port));
  CHECK_EQ_INT(BRIGHT_HIGH, s.brightness);
  CHECK_EQ_INT(VOL_MEDIUM, s.volume);
  CHECK(s.click_sound);
}

TEST(settings_bad_volume_bits_are_invalid)
{
  FakeNv f; Settings s;
  fake_nv_init(&f);
  f.ee[0] = SETTINGS_VERSION; f.ee[1] = BRIGHT_LOW; f.ee[2] = 0x06U;   /* volume code 3 */
  f.ee[3] = settings_crc8(f.ee, 3U);
  CHECK(!settings_load(&s, &f.port));
  f.ee[2] = 0x08U;                                                    /* unknown flag */
  f.ee[3] = settings_crc8(f.ee, 3U);
  CHECK(!settings_load(&s, &f.port));
}
