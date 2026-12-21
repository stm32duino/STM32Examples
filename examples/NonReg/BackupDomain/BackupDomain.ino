/*
  BackupDomain

  This sketch tests the backup domain API of the STM32 core (backup.h),
  for both HAL v1 and HAL v2 based series:
   - enableBackupDomain() / disableBackupDomain()
   - setBackupRegister() / getBackupRegister()
   - writeBackupSRAM() / readBackupSRAM() (when backup SRAM is available)
   - resetBackupDomain()

  The tests run automatically at startup and the results are printed on the
  Serial console. At the end, a pattern is written in the backup registers:
  press the RESET button (or send 'r' for a software reset) to check that
  the backup registers are retained over a reset.

  Warning: the backup domain is reset by this test, so the RTC configuration
  and the backup registers content are lost.

  Creation 21 Dec 2026
  by Frederic Pillon for STMicroelectronics

  This example code is in the public domain.

  https://github.com/stm32duino/STM32Examples
*/

#include "stm32yyxx_ll_rcc.h"

#if defined(USE_HALV2_DRIVER)
  #define HAL_NAME "HAL v2"
#else
  #define HAL_NAME "HAL v1"
#endif

/* Backup registers to test, depending on the ones available */
#if defined(LL_TAMP_BKP_DR1)
  #define BKP_DR(n) LL_TAMP_BKP_DR##n
#elif defined(LL_RTC_BKP_DR1)
  #define BKP_DR(n) LL_RTC_BKP_DR##n
#elif defined(LL_PWR_BKP_DR1)
  #define BKP_DR(n) LL_PWR_BKP_DR##n
  /* PWR backup registers are not in the backup domain */
  #define BKP_REG_IN_PWR
#endif

#if defined(BKP_DR)
#define BKP_REG_AVAILABLE
static const uint32_t bkpRegs[] = {
#if defined(LL_TAMP_BKP_DR0) || defined(LL_RTC_BKP_DR0) || defined(LL_PWR_BKP_DR0)
  BKP_DR(0),
#endif
  BKP_DR(1),
#if defined(LL_TAMP_BKP_DR3) || defined(LL_RTC_BKP_DR3) || defined(LL_PWR_BKP_DR3)
  BKP_DR(2),
  BKP_DR(3),
#endif
};
static const uint32_t bkpRegsNb = sizeof(bkpRegs) / sizeof(bkpRegs[0]);
#endif

/* STM32F1 (BKP) and STM32C0 (PWR) backup registers are 16-bit wide */
#if defined(BKP_BASE) || defined(BKP_REG_IN_PWR)
  #define BKP_MASK 0x0000FFFFUL
#else
  #define BKP_MASK 0xFFFFFFFFUL
#endif

/* Write access to the backup domain can be disabled */
#if defined(USE_HALV2_DRIVER) || defined(PWR_ENABLE_BACKUP_ACCESS_EXIST)
  #define BKP_WRITE_PROTECTION
#endif

/* Backup SRAM */
#if defined(BKPSRAM_BASE) && !defined(STM32MP1xx)
  #define BKP_SRAM_AVAILABLE
  #define BKP_SRAM_WORDS 16
#endif

/* enableBackupDomain() also starts the RTC on those series */
#if !defined(LL_APB0_GRP1_PERIPH_RTC) && !defined(STM32WBAxx)
  #define RTC_ENABLE_CHECK
#endif

/* Value retained over a reset */
#define RETENTION_PATTERN 0x5AA5C33CUL

static uint32_t passed = 0;
static uint32_t failed = 0;
static uint32_t skipped = 0;

static void result(const char *name, bool ok)
{
  Serial.print(ok ? "[PASS] " : "[FAIL] ");
  Serial.println(name);
  if (ok) {
    passed++;
  } else {
    failed++;
  }
}

static void skip(const char *name, const char *reason)
{
  Serial.print("[SKIP] ");
  Serial.print(name);
  Serial.print(": ");
  Serial.println(reason);
  skipped++;
}

#if defined(BKP_REG_AVAILABLE)
static uint32_t regValue(uint32_t pattern, uint32_t i)
{
  /* Different value per register to detect aliasing */
  return (pattern ^ (i * 0x01010101UL)) & BKP_MASK;
}

static void writeRegs(uint32_t pattern)
{
  for (uint32_t i = 0; i < bkpRegsNb; i++) {
    setBackupRegister(bkpRegs[i], regValue(pattern, i));
  }
}

static bool checkRegs(uint32_t pattern, bool verbose)
{
  bool ok = true;
  for (uint32_t i = 0; i < bkpRegsNb; i++) {
    uint32_t value = getBackupRegister(bkpRegs[i]);
    if (value != regValue(pattern, i)) {
      ok = false;
      if (verbose) {
        Serial.print("  BKP DR");
        Serial.print(bkpRegs[i]);
        Serial.print(": 0x");
        Serial.print(value, HEX);
        Serial.print(" instead of 0x");
        Serial.println(regValue(pattern, i), HEX);
      }
    }
  }
  return ok;
}

#if !defined(BKP_REG_IN_PWR)
static bool regsCleared(void)
{
  for (uint32_t i = 0; i < bkpRegsNb; i++) {
    if (getBackupRegister(bkpRegs[i]) != 0) {
      return false;
    }
  }
  return true;
}
#endif
static uint32_t countMatches(uint32_t pattern)
{
  uint32_t nb = 0;
  for (uint32_t i = 0; i < bkpRegsNb; i++) {
    if (getBackupRegister(bkpRegs[i]) == regValue(pattern, i)) {
      nb++;
    }
  }
  return nb;
}
#endif /* BKP_REG_AVAILABLE */

static void testRetention(void)
{
#if defined(BKP_REG_AVAILABLE)
  enableBackupDomain();
  uint32_t nb = countMatches(RETENTION_PATTERN);
  if (nb == bkpRegsNb) {
    result("backup registers retained over reset", true);
  } else if (nb == 0) {
    /* Registers cleared or holding data from another sketch */
    skip("backup registers retained over reset",
         "no pattern found (first run or power loss), press RESET at the end");
  } else {
    result("backup registers retained over reset", false);
    checkRegs(RETENTION_PATTERN, true);
  }
#else
  skip("backup registers retained over reset", "no backup register");
#endif
}

static void testResetDomain(void)
{
#if defined(BKP_REG_AVAILABLE) && !defined(BKP_REG_IN_PWR)
  bool lseOn = LL_RCC_LSE_IsReady();
  enableBackupDomain();
  writeRegs(0xA5A5A5A5UL);
  resetBackupDomain();
  enableBackupDomain();
  /* LSE belongs to the backup domain: restore it if used by the system */
  if (lseOn) {
    enableClock(LSE_CLOCK);
  }
  result("resetBackupDomain() clears backup registers", regsCleared());
#elif defined(BKP_REG_IN_PWR)
  skip("resetBackupDomain() clears backup registers",
       "backup registers not in the backup domain");
#else
  skip("resetBackupDomain() clears backup registers", "no backup register");
#endif
}

static void testEnableDomain(void)
{
#if defined(RTC_ENABLE_CHECK)
  bool rtcOn = LL_RCC_IsEnabledRTC();
#if defined(USE_HALV2_DRIVER)
  bool lsiOn = LL_RCC_LSI_IsEnabled();
#endif
  enableBackupDomain();
  result("enableBackupDomain() does not change the RTC state",
         rtcOn == (bool)LL_RCC_IsEnabledRTC());
#if defined(USE_HALV2_DRIVER)
  result("enableBackupDomain() does not change the LSI state",
         lsiOn == (bool)LL_RCC_LSI_IsEnabled());
#endif
#else
  skip("enableBackupDomain() does not change the RTC state",
       "RTC managed by enableBackupDomain() on this series");
#endif
}

static void testRegisters(void)
{
#if defined(BKP_REG_AVAILABLE)
  Serial.print("Testing ");
  Serial.print(bkpRegsNb);
  Serial.println(" backup registers");
  enableBackupDomain();
  writeRegs(0x12345678UL);
  result("backup registers write/read (pattern 1)", checkRegs(0x12345678UL, true));
  writeRegs(0xEDCBA987UL);
  result("backup registers write/read (pattern 2)", checkRegs(0xEDCBA987UL, true));
#else
  skip("backup registers write/read", "no backup register");
#endif
}

static void testWriteProtection(void)
{
#if defined(BKP_REG_AVAILABLE) && defined(BKP_WRITE_PROTECTION)
  enableBackupDomain();
  writeRegs(0x0F0F0F0FUL);
  disableBackupDomain();
  writeRegs(0xF0F0F0F0UL);
  enableBackupDomain();
  result("disableBackupDomain() blocks backup registers write",
         checkRegs(0x0F0F0F0FUL, true));
#else
  skip("disableBackupDomain() blocks backup registers write",
       "no backup register or no write protection");
#endif
}

static void testBackupSRAM(void)
{
#if defined(BKP_SRAM_AVAILABLE)
  uint32_t wr[BKP_SRAM_WORDS];
  uint32_t rd[BKP_SRAM_WORDS];
  bool ok = true;
  for (uint32_t i = 0; i < BKP_SRAM_WORDS; i++) {
    wr[i] = 0xC0DE0000UL | i;
    rd[i] = 0;
  }
  enableBackupDomain();
  writeBackupSRAM(0, wr, BKP_SRAM_WORDS);
  readBackupSRAM(0, rd, BKP_SRAM_WORDS);
  for (uint32_t i = 0; i < BKP_SRAM_WORDS; i++) {
    ok &= (rd[i] == wr[i]);
  }
  result("backup SRAM write/read", ok);
#else
  skip("backup SRAM write/read", "no backup SRAM");
#endif
}

void setup()
{
  Serial.begin(115200);
  while (!Serial);

  Serial.println("\nBackup domain test");
  Serial.print("Board: ");
  Serial.print(BOARD_NAME);
  Serial.print(" (");
  Serial.print(HAL_NAME);
  Serial.println(")");

  /* Must be first, before any test modifies the backup registers */
  testRetention();
  testResetDomain();
  testEnableDomain();
  testRegisters();
  testWriteProtection();
  testBackupSRAM();

#if defined(BKP_REG_AVAILABLE)
  enableBackupDomain();
  writeRegs(RETENTION_PATTERN);
#endif

  Serial.print("\nPassed: ");
  Serial.print(passed);
  Serial.print(", failed: ");
  Serial.print(failed);
  Serial.print(", skipped: ");
  Serial.println(skipped);
  Serial.println(failed ? "TEST FAILED" : "TEST PASSED");
#if defined(BKP_REG_AVAILABLE)
  Serial.println("Press RESET or send 'r' to check backup registers retention.");
#endif
}

void loop()
{
  if (Serial.available() && (Serial.read() == 'r')) {
    Serial.flush();
    NVIC_SystemReset();
  }
}
