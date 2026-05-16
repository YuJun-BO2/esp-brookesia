/*
 * SPDX-FileCopyrightText: 2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <sys/param.h>
#include <string.h>
#include "esp_log.h"
#include "https_client.h"
#include "esp_tls.h"
#include <sdkconfig.h>
#ifdef CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
#include "esp_crt_bundle.h"
#endif
#include "esp_http_client.h"

static const char *TAG = "HTTPS_CLIENT";

esp_err_t _http_event_handler(esp_http_client_event_t *evt)
{
    static int output_len;
    char *body_data = evt->user_data;
    switch (evt->event_id) {
    default:
        break;
    case HTTP_EVENT_ERROR:
        ESP_LOGD(TAG, "HTTP_EVENT_ERROR");
        break;
    case HTTP_EVENT_ON_CONNECTED:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_CONNECTED");
        break;
    case HTTP_EVENT_HEADER_SENT:
        ESP_LOGD(TAG, "HTTP_EVENT_HEADER_SENT");
        break;
    case HTTP_EVENT_ON_HEADER:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_HEADER, key=%s, value=%s", evt->header_key,
                 evt->header_value);
        break;
    case HTTP_EVENT_ON_DATA:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_DATA, len=%d", evt->data_len);
        if (!esp_http_client_is_chunked_response(evt->client)) {
            int content_len = esp_http_client_get_content_length(evt->client);
            if (content_len > 0) {
                if (output_len < content_len) {
                    memcpy(body_data + output_len, evt->data, evt->data_len);
                    output_len += evt->data_len;
                    printf("body_data: %s\n", body_data);
                }
            }
        }
        break;
    case HTTP_EVENT_ON_FINISH:
        ESP_LOGD(TAG, "HTTP_EVENT_ON_FINISH");
        output_len = 0;
        break;
    case HTTP_EVENT_DISCONNECTED:
        ESP_LOGD(TAG, "HTTP_EVENT_DISCONNECTED");
        int mbedtls_err = 0;
        esp_err_t err = esp_tls_get_and_clear_last_error((esp_tls_error_handle_t)evt->data,
                        &mbedtls_err, NULL);
        if (err != 0) {
            ESP_LOGD(TAG, "Last esp error code: 0x%x", err);
            ESP_LOGD(TAG, "Last mbedtls failure: 0x%x", mbedtls_err);
        }
        break;
    case HTTP_EVENT_REDIRECT:
        esp_http_client_set_redirection(evt->client);
        break;
    }
    return ESP_OK;
}


int https_send_request(const char *url, const char *api_key, const char *method, char *data, char *body)
{

    esp_http_client_config_t config = {
        .url = url,
        .event_handler = _http_event_handler,
#ifdef CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
        .crt_bundle_attach = esp_crt_bundle_attach,
#endif
        .user_data = body,
        .timeout_ms = 10000, // Change default timeout to be 10s
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        ESP_LOGE(TAG, "Fail to init client");
        return -1;
    }
    // POST
    int err = 0;
    esp_http_client_set_url(client, url);
    if (strcmp(method, "POST") == 0) {
        esp_http_client_set_method(client, HTTP_METHOD_POST);
    } else if (strcmp(method, "DELETE") == 0) {
        esp_http_client_set_method(client, HTTP_METHOD_DELETE);
    } else if (strcmp(method, "PATCH") == 0) {
        esp_http_client_set_method(client, HTTP_METHOD_PATCH);
    } else {
        err = -1;
        goto _exit;
    }


    char auth[256];
    snprintf(auth, sizeof(auth), "Bearer %s", api_key);
    esp_http_client_set_header(client, "Content-Type", "application/sdp");
    esp_http_client_set_header(client, "Authorization", auth);

    esp_http_client_set_post_field(client, data, strlen(data));

    err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "HTTP POST Status = %d, content_length = %lld",
                 esp_http_client_get_status_code(client),
                 esp_http_client_get_content_length(client));
    } else {
        ESP_LOGE(TAG, "HTTP POST request failed: %s", esp_err_to_name(err));
    }
_exit:
    esp_http_client_cleanup(client);
    return err;
}

int https_post(const char *url, const char *api_key, char *data, char *body)
{
    return https_send_request(url, api_key, "POST", data, body);
}

int https_post_realtime_call(const char *url, const char *api_key,
                             const char *sdp_offer, const char *model,
                             char *body)
{
    static const char *BOUNDARY = "----esp32brookesiaboundary7f3a";
    char content_type[128];
    snprintf(content_type, sizeof(content_type),
             "multipart/form-data; boundary=%s", BOUNDARY);

    const char *session_fmt = "{\"type\":\"realtime\",\"model\":\"%s\"}";
    char session_json[128];
    snprintf(session_json, sizeof(session_json), session_fmt, model);

    size_t sdp_len = strlen(sdp_offer);
    size_t session_len = strlen(session_json);
    /* boundaries + Content-Disposition/Type headers add ~250 bytes overhead */
    size_t body_cap = sdp_len + session_len + 512;
    char *multipart = (char *)malloc(body_cap);
    if (multipart == NULL) {
        ESP_LOGE(TAG, "Fail to allocate multipart body (%u bytes)", (unsigned)body_cap);
        return -1;
    }
    int n = snprintf(multipart, body_cap,
                     "--%s\r\n"
                     "Content-Disposition: form-data; name=\"sdp\"\r\n"
                     "Content-Type: application/sdp\r\n"
                     "\r\n"
                     "%s\r\n"
                     "--%s\r\n"
                     "Content-Disposition: form-data; name=\"session\"\r\n"
                     "Content-Type: application/json\r\n"
                     "\r\n"
                     "%s\r\n"
                     "--%s--\r\n",
                     BOUNDARY, sdp_offer, BOUNDARY, session_json, BOUNDARY);
    if (n < 0 || (size_t)n >= body_cap) {
        ESP_LOGE(TAG, "Multipart body truncated (need %d, have %u)", n, (unsigned)body_cap);
        free(multipart);
        return -1;
    }

    esp_http_client_config_t config = {
        .url = url,
        .event_handler = _http_event_handler,
#ifdef CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
        .crt_bundle_attach = esp_crt_bundle_attach,
#endif
        .user_data = body,
        .timeout_ms = 10000,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        ESP_LOGE(TAG, "Fail to init client");
        free(multipart);
        return -1;
    }

    esp_http_client_set_method(client, HTTP_METHOD_POST);

    char auth[256];
    snprintf(auth, sizeof(auth), "Bearer %s", api_key);
    esp_http_client_set_header(client, "Content-Type", content_type);
    esp_http_client_set_header(client, "Authorization", auth);
    esp_http_client_set_post_field(client, multipart, n);

    int err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Realtime call POST Status = %d, content_length = %lld",
                 esp_http_client_get_status_code(client),
                 esp_http_client_get_content_length(client));
    } else {
        ESP_LOGE(TAG, "Realtime call POST failed: %s", esp_err_to_name(err));
    }
    esp_http_client_cleanup(client);
    free(multipart);
    return err;
}
