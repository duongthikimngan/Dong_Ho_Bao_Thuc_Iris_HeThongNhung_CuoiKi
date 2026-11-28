#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <sys/time.h>
#include "wifi_time.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"

volatile bool g_time_valid;
static bool s_sntp_started;

static void on_sync(struct timeval *tv)
{
    g_time_valid = true;
    log_post("SNTP synced");
    if (h_event)
        xTaskNotify(h_event, N_CFG, eSetBits); /* chạy lại sched_check với giờ đúng */
}

static void net_evt(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START)
    {
        esp_wifi_connect();
    }
    else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED)
    {
        log_post("WiFi lost, retry");
        esp_wifi_connect();
    }
    else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP)
    {
        log_post("WiFi got IP");
        if (!s_sntp_started)
        {
            s_sntp_started = true;
            esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(NTP_SERVER);
            cfg.sync_cb = on_sync;
            esp_netif_sntp_init(&cfg);
        }
    }
}

void wifi_time_start(void)
{
    setenv("TZ", TZ_STRING, 1);
    tzset();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&ic));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, net_evt, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, net_evt, NULL));

    wifi_config_t wc = {0};
    strlcpy((char *)wc.sta.ssid, WIFI_SSID, sizeof wc.sta.ssid);
    strlcpy((char *)wc.sta.password, WIFI_PASS, sizeof wc.sta.password);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
}

bool time_now(rtc_time_t *t)
{
    time_t now;
    struct tm tm;
    time(&now);
    localtime_r(&now, &tm);
    t->s = tm.tm_sec;
    t->m = tm.tm_min;
    t->h = tm.tm_hour;
    t->dow = tm.tm_wday + 1;
    t->day = tm.tm_mday;
    t->mon = tm.tm_mon + 1;
    t->year = tm.tm_year + 1900;
    return g_time_valid;
}