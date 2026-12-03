#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gnss.h>
#include <zephyr/logging/log.h>
#include <errno.h>

LOG_MODULE_REGISTER(gps_sample, LOG_LEVEL_INF);

#define GNSS_NODE DT_ALIAS(gnss)
#define REPORT_INTERVAL_MS 5000
#define SATELLITE_REPORT_INTERVAL_MS 15000
#define NANODEGREES_PER_MICRODEGREE 1000LL
#define MICRODEGREES_PER_DEGREE 1000000LL

static const struct device *const gnss_dev = DEVICE_DT_GET(GNSS_NODE);

static const char *fix_status_name(enum gnss_fix_status status)
{
    switch (status) {
    case GNSS_FIX_STATUS_NO_FIX:
        return "no fix";
    case GNSS_FIX_STATUS_GNSS_FIX:
        return "GNSS";
    case GNSS_FIX_STATUS_DGNSS_FIX:
        return "differential GNSS";
    case GNSS_FIX_STATUS_ESTIMATED_FIX:
        return "estimated";
    default:
        return "unknown";
    }
}

static const char *fix_quality_name(enum gnss_fix_quality quality)
{
    switch (quality) {
    case GNSS_FIX_QUALITY_INVALID:
        return "invalid";
    case GNSS_FIX_QUALITY_GNSS_SPS:
        return "SPS";
    case GNSS_FIX_QUALITY_DGNSS:
        return "DGNSS";
    case GNSS_FIX_QUALITY_GNSS_PPS:
        return "PPS";
    case GNSS_FIX_QUALITY_RTK:
        return "RTK";
    case GNSS_FIX_QUALITY_FLOAT_RTK:
        return "float RTK";
    case GNSS_FIX_QUALITY_ESTIMATED:
        return "estimated";
    default:
        return "unknown";
    }
}

static bool is_leap_year(uint16_t year)
{
    return (year % 4U == 0U) && ((year % 100U != 0U) || (year % 400U == 0U));
}

static uint8_t days_in_month(uint16_t year, uint8_t month)
{
    static const uint8_t month_days[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };

    if (month == 2U && is_leap_year(year)) {
        return 29U;
    }

    return month_days[month - 1U];
}

static void log_utc_and_ist(const struct gnss_time *utc)
{
    uint16_t utc_year;
    uint16_t ist_year;
    uint8_t ist_month;
    uint8_t ist_day;
    uint32_t utc_seconds;
    uint32_t ist_seconds;

    if (utc->month_day == 0U || utc->month == 0U || utc->month > 12U) {
        LOG_INF("GNSS date/time unavailable");
        return;
    }

    utc_year = utc->century_year >= 80U
        ? 1900U + utc->century_year : 2000U + utc->century_year;
    ist_year = utc_year;
    ist_month = utc->month;
    ist_day = utc->month_day;

    utc_seconds = (uint32_t)utc->hour * 3600U +
        (uint32_t)utc->minute * 60U + utc->millisecond / 1000U;
    ist_seconds = utc_seconds + 19800U;
    if (ist_seconds >= 86400U) {
        ist_seconds -= 86400U;
        if (++ist_day > days_in_month(ist_year, ist_month)) {
            ist_day = 1U;
            if (++ist_month > 12U) {
                ist_month = 1U;
                ist_year++;
            }
        }
    }

    LOG_INF("UTC %04u-%02u-%02u %02u:%02u:%02u | IST %04u-%02u-%02u %02u:%02u:%02u",
        (unsigned int)utc_year, (unsigned int)utc->month,
        (unsigned int)utc->month_day, (unsigned int)utc->hour,
        (unsigned int)utc->minute, (unsigned int)(utc_seconds % 60U),
        (unsigned int)ist_year, (unsigned int)ist_month, (unsigned int)ist_day,
        (unsigned int)(ist_seconds / 3600U),
        (unsigned int)((ist_seconds / 60U) % 60U),
        (unsigned int)(ist_seconds % 60U));
}

static void gnss_satellites_cb(const struct device *dev,
                   const struct gnss_satellite *satellites, uint16_t size)
{
    static int64_t last_report_ms = -SATELLITE_REPORT_INTERVAL_MS;
    uint16_t tracked = 0;
    int64_t now = k_uptime_get();

    ARG_UNUSED(dev);

    if (now - last_report_ms < SATELLITE_REPORT_INTERVAL_MS) {
        return;
    }
    last_report_ms = now;

    for (uint16_t i = 0; i < size; i++) {
        if (satellites[i].is_tracked) {
            tracked++;
        }
    }

    LOG_INF("Satellites: %u tracked, %u in view",
        (unsigned int)tracked, (unsigned int)size);
}

static void gnss_data_cb(const struct device *dev, const struct gnss_data *data)
{
    static int64_t last_report_ms = -REPORT_INTERVAL_MS;
    int64_t latitude;
    int64_t longitude;
    int64_t latitude_abs;
    int64_t longitude_abs;
    int64_t latitude_microdegrees;
    int64_t longitude_microdegrees;
    int64_t altitude_mm;
    int64_t altitude_abs;
    int64_t altitude_tenths;
    int64_t now = k_uptime_get();
    const char *fix_type;

    ARG_UNUSED(dev);

    if (now - last_report_ms < REPORT_INTERVAL_MS) {
        return;
    }
    last_report_ms = now;

    log_utc_and_ist(&data->utc);

    switch (data->info.fix_status) {
    case GNSS_FIX_STATUS_NO_FIX:
        LOG_INF("No fix: status=%s, quality=%s",
            fix_status_name(data->info.fix_status),
            fix_quality_name(data->info.fix_quality));
        return;
    case GNSS_FIX_STATUS_GNSS_FIX:
        fix_type = "GNSS";
        break;
    case GNSS_FIX_STATUS_DGNSS_FIX:
        fix_type = "Differential GNSS";
        break;
    case GNSS_FIX_STATUS_ESTIMATED_FIX:
        fix_type = "Estimated";
        break;
    default:
        LOG_WRN("Unknown GNSS fix status: %d", (int)data->info.fix_status);
        return;
    }

    latitude = data->nav_data.latitude;
    longitude = data->nav_data.longitude;
    altitude_mm = data->nav_data.altitude;
    latitude_abs = latitude < 0 ? -latitude : latitude;
    longitude_abs = longitude < 0 ? -longitude : longitude;
    altitude_abs = altitude_mm < 0 ? -altitude_mm : altitude_mm;
    latitude_microdegrees =
        (latitude_abs + NANODEGREES_PER_MICRODEGREE / 2) /
        NANODEGREES_PER_MICRODEGREE;
    longitude_microdegrees =
        (longitude_abs + NANODEGREES_PER_MICRODEGREE / 2) /
        NANODEGREES_PER_MICRODEGREE;
    altitude_tenths = (altitude_abs + 50) / 100;

    LOG_INF("%s fix (%s): lat=%s%lld.%06lld lon=%s%lld.%06lld "
        "alt=%s%lld.%01lld m used=%u HDOP=%u.%02u",
        fix_type,
        fix_quality_name(data->info.fix_quality),
        latitude < 0 ? "-" : "",
        (long long)(latitude_microdegrees / MICRODEGREES_PER_DEGREE),
        (long long)(latitude_microdegrees % MICRODEGREES_PER_DEGREE),
        longitude < 0 ? "-" : "",
        (long long)(longitude_microdegrees / MICRODEGREES_PER_DEGREE),
        (long long)(longitude_microdegrees % MICRODEGREES_PER_DEGREE),
        altitude_mm < 0 ? "-" : "",
        (long long)(altitude_tenths / 10),
        (long long)(altitude_tenths % 10),
        (unsigned int)data->info.satellites_cnt,
        (unsigned int)(data->info.hdop / 1000U),
        (unsigned int)((data->info.hdop % 1000U) / 10U));
}

GNSS_DATA_CALLBACK_DEFINE(gnss_dev, gnss_data_cb);
GNSS_SATELLITES_CALLBACK_DEFINE(gnss_dev, gnss_satellites_cb);

int main(void)
{
    if (!device_is_ready(gnss_dev)) {
        LOG_ERR("GNSS device not ready! Check flexcomm2 overlay.");
        return -ENODEV;
    }

    LOG_INF("GY-NEO6MV2 GNSS sample started on FRDM-MCXN236.");

    while (1) {
        k_sleep(K_SECONDS(5));
    }
}
