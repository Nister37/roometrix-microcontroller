# Data Collector API connection (firmware client)

This document describes the server endpoints expected by the firmware client and how to configure the device to contact the server.

## Firmware configuration: Data Collector server address (compile-time)

The firmware can be configured at compile-time to contact a Data Collector server. Two macros in
`src/secrets.h` control the server address used by the on-device HTTP client:

- `SERVER_HOST` — server hostname or IP (string literal), e.g. `"192.168.1.100"`
- `SERVER_PORT` — server port (integer), e.g. `8080`

When present, the firmware will build the base URL as `http://<SERVER_HOST>:<SERVER_PORT>` and use
that for the endpoints below. Example entries in `src/secrets.h`:

```cpp
#define SERVER_HOST "192.168.1.100"
#define SERVER_PORT 8080
```

If the macros are not defined the firmware will fall back to an internal default of
`http://192.168.1.100:8080` (this value can be changed inside the library if needed).

---

# Endpoints used by firmware

The firmware client (running on the ESP32) interacts with three server endpoints. The device follows this flow: ping the server until healthy, then if there are buffered offline readings send them in bulk first, otherwise POST a single reading; on POST failure it goes back to pinging.

1) POST /api/v1/sensor
- Description: Send a single sensor reading to the server. The server will persist it in the database and return status 200 OK on success.
- URL: POST http://<HOST>:<PORT>/api/v1/sensor
- Expected request Content-Type: application/json
- Example success response: 200 OK with text body "Data recieved and stored successfully"
- Notes: The server auto-generates the database primary key `reading_id`. Do not include `reading_id` in the payload.

Payload JSON schema (fields must match property names):
- timestamp: string (ISO 8601 instant, e.g. "2025-10-22T12:34:56Z")
- sensor_id: integer
- temperature_last: number (float)
- humidity_last: number (float)
- co2_last: number (float)
- noise_last: number (float)
- tvoc_last: number (float)
- occupancy_last: integer (indicates the change during the last 30 seconds, for instance: -5, 3, 0)

Example JSON payload:

```json
{
  "timestamp": "2025-10-22T12:34:56Z",
  "sensor_id": 42,
  "temperature_last": 23.5,
  "humidity_last": 45.2,
  "co2_last": 410.1,
  "noise_last": 35.0,
  "tvoc_last": 120.5,
  "occupancy_last": 1
}
```

Notes on property names: the server expects snake_case names (e.g. `temperature_last`). The field
`reading_id` is not required in the request because the server creates it.

---

2) POST /api/v1/sensor/batch
- Description: Send multiple sensor readings in bulk (used when device comes back online after being offline). Each reading in the array includes its own timestamp from when it was captured.
- URL: POST http://<HOST>:<PORT>/api/v1/sensor/batch
- Expected request Content-Type: application/json
- Expected request body: JSON array of reading objects, ordered from newest to oldest
- Example success response: 200 OK with text body indicating successful bulk storage
- Notes: 
  - This endpoint is used by the firmware's **OfflineBuffer** feature (experimental as of 24 Nov 2025) to upload readings that were captured while the device was offline.
  - Each reading object has the same structure as the single-reading endpoint (POST /api/v1/sensor).
  - The array is ordered with the **newest** reading first (index 0) and the **oldest** reading last.
  - Each reading includes its actual capture timestamp (not the upload time).
  - See `docs/OfflineBuffer.md` for details on the offline buffering mechanism.

Payload JSON schema:

```json
[
  {
    "timestamp": "2025-11-24T14:23:45Z",
    "sensor_id": 42,
    "temperature_last": 23.5,
    "humidity_last": 45.2,
    "co2_last": 410.1,
    "noise_last": 35.0,
    "tvoc_last": 120.5,
    "occupancy_last": 1
  },
  {
    "timestamp": "2025-11-24T14:23:15Z",
    "sensor_id": 42,
    "temperature_last": 23.4,
    "humidity_last": 45.3,
    "co2_last": 408.2,
    "noise_last": 34.5,
    "tvoc_last": 118.0,
    "occupancy_last": 0
  }
]
```

Example curl command for batch upload:

```bash
curl -i -X POST http://192.168.1.100:8080/api/v1/sensor/batch \
  -H "Content-Type: application/json" \
  -d '[
    {
      "timestamp": "2025-11-24T14:23:45Z",
      "sensor_id": 42,
      "temperature_last": 23.5,
      "humidity_last": 45.2,
      "co2_last": 410.1,
      "noise_last": 35.0,
      "tvoc_last": 120.5,
      "occupancy_last": 1
    },
    {
      "timestamp": "2025-11-24T14:23:15Z",
      "sensor_id": 42,
      "temperature_last": 23.4,
      "humidity_last": 45.3,
      "co2_last": 408.2,
      "noise_last": 34.5,
      "tvoc_last": 118.0,
      "occupancy_last": 0
    }
  ]'
```

---

3) GET /api/v1/sensor/ping
- Description: Simple health-check endpoint.
- URL: GET http://<HOST>:<PORT>/api/v1/sensor/ping
- Response: 200 OK with textual body `Server is running.`

Example curl commands

Ping the server:

```bash
curl -i http://192.168.1.100:8080/api/v1/sensor/ping
```

Post a sensor reading:

```bash
curl -i -X POST http://192.168.1.100:8080/api/v1/sensor \
  -H "Content-Type: application/json" \
  -d '{
    "timestamp": "2025-10-22T12:34:56Z",
    "sensor_id": 42,
    "temperature_last": 23.5,
    "humidity_last": 45.2,
    "co2_last": 410.1,
    "noise_last": 35.0,
    "tvoc_last": 120.5,
    "occupancy_last": 1
  }'
```

---

## Notes and recommendations
- Timestamps: send ISO 8601 in UTC (Z suffix) so the server parses it as an Instant.
- Retries/backoff: firmware pings every 10s until 200 OK, then POSTs; on POST failure it returns to pinging.
- Offline buffering (experimental as of 24 Nov 2025): The firmware includes an `OfflineBuffer` that stores up to 36 hours of sensor readings when offline. When connectivity is restored, buffered readings are uploaded via the batch endpoint first, then normal operation resumes. See `docs/OfflineBuffer.md` for implementation details.
- Bulk upload ordering: The batch endpoint receives readings ordered from newest (index 0) to oldest (last index), matching the internal buffer structure.
- Security: the server endpoints are unauthenticated by default. For production use add authentication and/or run the server behind a VPN or gateway that enforces TLS and auth.
