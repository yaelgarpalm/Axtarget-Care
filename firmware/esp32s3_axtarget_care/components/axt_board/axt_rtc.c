/*
 * RTC PCF85063 (0x51). Mantiene la hora con pila de respaldo. El registro de
 * segundos está en 0x04 y el año en 0x0A, todos en BCD.
 */
#include "axt_board.h"

#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "esp_log.h"

#define REG_CTRL1   0x00
#define REG_SECONDS 0x04
#define REG_MONTHS  0x09
#define REG_YEARS   0x0A

static const char *TAG = "axt_rtc";

static uint8_t to_bcd(int value) { return (uint8_t)(((value / 10) << 4) | (value % 10)); }
static int from_bcd(uint8_t value) { return ((value >> 4) & 0x0F) * 10 + (value & 0x0F); }

/* newlib de ESP-IDF no expone timegm; se calcula el epoch en UTC directamente. */
static int64_t epoch_from_utc(const struct tm *t)
{
    int y = t->tm_year + 1900;
    const int m = t->tm_mon + 1;
    const int d = t->tm_mday;
    y -= (m <= 2) ? 1 : 0;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    const int64_t days = (int64_t)era * 146097 + (int64_t)doe - 719468;
    return days * 86400 + t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec;
}

esp_err_t axt_rtc_init(void)
{
    if (!axt_i2c_lock(100)) return ESP_ERR_TIMEOUT;
    /* Control_1 = 0: modo normal, reloj de 24 h, sin interrupciones. */
    esp_err_t err = axt_i2c_write_reg8(AXT_PCF85063_ADDR, REG_CTRL1, 0x00);
    axt_i2c_unlock();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "PCF85063 no responde en 0x%02X: %s", AXT_PCF85063_ADDR, esp_err_to_name(err));
        return err;
    }

    int64_t epoch = 0;
    if (axt_rtc_read(&epoch) == ESP_OK && epoch > 1700000000LL) {
        axt_time_set(epoch);
        ESP_LOGI(TAG, "Hora restaurada del RTC: %lld", (long long)epoch);
    } else {
        ESP_LOGW(TAG, "RTC sin hora válida; se usará la hora del teléfono por BLE");
    }
    return ESP_OK;
}

esp_err_t axt_rtc_read(int64_t *epoch_seconds)
{
    if (epoch_seconds == NULL) return ESP_ERR_INVALID_ARG;
    uint8_t r[7] = {0};
    if (!axt_i2c_lock(100)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_read_reg8(AXT_PCF85063_ADDR, REG_SECONDS, r, sizeof(r));
    axt_i2c_unlock();
    if (err != ESP_OK) return err;

    struct tm t = {0};
    t.tm_sec = from_bcd(r[0] & 0x7F);
    t.tm_min = from_bcd(r[1] & 0x7F);
    t.tm_hour = from_bcd(r[2] & 0x3F);
    t.tm_mday = from_bcd(r[3] & 0x3F);
    t.tm_mon = from_bcd(r[5] & 0x1F) - 1;
    t.tm_year = from_bcd(r[6]) + 100;   /* 2000 + año */
    if (t.tm_mon < 0 || t.tm_mon > 11) return ESP_ERR_INVALID_STATE;

    const int64_t value = epoch_from_utc(&t);
    if (value <= 0) return ESP_ERR_INVALID_STATE;
    *epoch_seconds = value;
    return ESP_OK;
}

esp_err_t axt_rtc_write(int64_t epoch_seconds)
{
    time_t value = (time_t)epoch_seconds;
    struct tm t;
    gmtime_r(&value, &t);

    uint8_t r[7];
    r[0] = to_bcd(t.tm_sec);
    r[1] = to_bcd(t.tm_min);
    r[2] = to_bcd(t.tm_hour);
    r[3] = to_bcd(t.tm_mday);
    r[4] = (uint8_t)t.tm_wday;
    r[5] = to_bcd(t.tm_mon + 1);
    r[6] = to_bcd((t.tm_year + 1900) % 100);

    if (!axt_i2c_lock(100)) return ESP_ERR_TIMEOUT;
    esp_err_t err = axt_i2c_write_reg8(AXT_PCF85063_ADDR, REG_CTRL1, 0x20);  /* STOP */
    if (err == ESP_OK) {
        uint8_t buf[8] = {REG_SECONDS};
        memcpy(&buf[1], r, sizeof(r));
        err = axt_i2c_write(AXT_PCF85063_ADDR, buf, sizeof(buf));
    }
    if (err == ESP_OK) err = axt_i2c_write_reg8(AXT_PCF85063_ADDR, REG_CTRL1, 0x00);
    axt_i2c_unlock();
    return err;
}

esp_err_t axt_time_set(int64_t epoch_seconds)
{
    struct timeval tv = {.tv_sec = (time_t)epoch_seconds, .tv_usec = 0};
    if (settimeofday(&tv, NULL) != 0) return ESP_FAIL;
    return axt_rtc_write(epoch_seconds);
}

int64_t axt_time_now(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (int64_t)tv.tv_sec;
}
