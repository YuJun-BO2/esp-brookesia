/*
 * SPDX-FileCopyrightText: 2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  Do post https request
 *
 * @note  This API will internally call `https_send_request`
 *
 * @param[in]  url        HTTPS URL to post
 * @param[in]  headers    HTTP headers, headers are array of "Type: Info", last one need set to NULL
 * @param[in]  data       Content data to be sent
 * @param[in]  header_cb  Header callback
 * @param[in]  body       Body callback
 * @param[in]  ctx        User context
 *
 * @return
 *       - 0       On success
 *       - Others  Fail to do https request
 */
int https_post(const char *url, const char *api_key, char *data, char *body);

/**
 * @brief  POST a WebRTC SDP offer to OpenAI Realtime GA endpoint
 *         (multipart/form-data with `sdp` and `session` parts).
 *
 * @param[in]   url        Full URL, e.g. "https://api.openai.com/v1/realtime/calls"
 * @param[in]   api_key    OpenAI API key (or ephemeral token)
 * @param[in]   sdp_offer  SDP offer string (null-terminated)
 * @param[in]   model      Realtime model name (e.g. "gpt-realtime-2"); embedded in
 *                         the JSON `session` part as `{"type":"realtime","model":"..."}`
 * @param[out]  body       Caller-allocated buffer for the SDP answer
 *
 * @return  0 on success, non-zero on failure
 */
int https_post_realtime_call(const char *url, const char *api_key,
                             const char *sdp_offer, const char *model,
                             char *body);

#ifdef __cplusplus
}
#endif
