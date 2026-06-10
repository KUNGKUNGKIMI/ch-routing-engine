# API Reference

The CH Routing Engine exposes a RESTful HTTP API via the `ch-server` binary. All requests and responses use JSON.

## Base URL

```
http://localhost:8080
```

## Endpoints

| Method | Path | Description |
|--------|------|-------------|
| `GET` | `/health` | Health check |
| `POST` | `/route` | Shortest path query |
| `POST` | `/weights/update` | Update edge weights |
| `POST` | `/isochrone` | Isochrone computation |
| `POST` | `/match` | GPS map matching |

---

## GET /health

Returns server status.

### Response

```json
{
    "status": "ok"
}
```

**Status codes:**
- `200` — Server is healthy and initialized

---

## POST /route

Compute the shortest path between two points.

### Request

```json
{
    "source": {
        "lat": 0.01,
        "lon": 0.01
    },
    "target": {
        "lat": 0.03,
        "lon": 0.03
    },
    "objective": "distance"
}
```

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `source.lat` | number | yes | Source latitude |
| `source.lon` | number | yes | Source longitude |
| `target.lat` | number | yes | Target latitude |
| `target.lon` | number | yes | Target longitude |
| `objective` | string | no | Optimization objective (default: `"distance"`) |

### Response

```json
{
    "status": "success",
    "path": [
        {"lat": 0.01, "lon": 0.01},
        {"lat": 0.02, "lon": 0.01},
        {"lat": 0.02, "lon": 0.02},
        {"lat": 0.03, "lon": 0.02},
        {"lat": 0.03, "lon": 0.03}
    ],
    "total_weight": 4.0,
    "instructions": [
        {"lat": 0.01, "lon": 0.01, "instruction": "起点"},
        {"lat": 0.02, "lon": 0.01, "instruction": "直行"},
        {"lat": 0.02, "lon": 0.02, "instruction": "转弯"},
        {"lat": 0.03, "lon": 0.02, "instruction": "直行"},
        {"lat": 0.03, "lon": 0.03, "instruction": "到达"}
    ],
    "metrics": {
        "settled_forward": 8,
        "settled_backward": 6
    }
}
```

| Field | Type | Description |
|-------|------|-------------|
| `status` | string | `"success"` or `"error"` |
| `path` | array | Route path as coordinate pairs |
| `total_weight` | number | Total path cost |
| `instructions` | array | Turn-by-turn instructions |
| `metrics.settled_forward` | number | Nodes settled in forward search |
| `metrics.settled_backward` | number | Nodes settled in backward search |

### Error Response

```json
{
    "status": "error",
    "message": "source coordinates out of bounds"
}
```

**Status codes:**
- `200` — Route found
- `400` — Invalid request (missing fields, out of bounds)
- `404` — No route found (unreachable)
- `503` — Server not initialized

### Example

```bash
curl -X POST http://localhost:8080/route \
  -H "Content-Type: application/json" \
  -d '{"source":{"lat":0.01,"lon":0.01},"target":{"lat":0.05,"lon":0.05},"objective":"distance"}'
```

---

## POST /weights/update

Update edge weights dynamically. Triggers partial CCH customization.

### Request

```json
{
    "updates": [
        {"edge_id": 0, "weight": 10.0},
        {"edge_id": 5, "weight": 3.5},
        {"edge_id": 12, "weight": 7.2}
    ]
}
```

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `updates` | array | yes | List of edge weight updates |
| `updates[].edge_id` | integer | yes | Edge ID to update |
| `updates[].weight` | number | yes | New weight value |

### Response

```json
{
    "status": "success",
    "updated": 3,
    "customization_ms": 0.45
}
```

| Field | Type | Description |
|-------|------|-------------|
| `status` | string | `"success"` or `"error"` |
| `updated` | integer | Number of edges updated |
| `customization_ms` | number | Time spent in CCH customization (ms) |

### Error Response

```json
{
    "status": "error",
    "message": "Invalid edge_id: 999"
}
```

**Status codes:**
- `200` — Weights updated
- `400` — Invalid request (missing fields, invalid edge IDs)
- `503` — Server not initialized

### Example

```bash
curl -X POST http://localhost:8080/weights/update \
  -H "Content-Type: application/json" \
  -d '{"updates":[{"edge_id":0,"weight":99.9}]}'
```

---

## POST /isochrone

Compute reachable areas from a source point within given cost thresholds.

### Request

```json
{
    "source": {
        "lat": 0.02,
        "lon": 0.02
    },
    "intervals": [2.0, 4.0, 6.0]
}
```

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `source.lat` | number | yes | Center latitude |
| `source.lon` | number | yes | Center longitude |
| `intervals` | array | yes | Cost thresholds (sorted ascending) |

### Response

```json
{
    "status": "success",
    "intervals": [
        {
            "max_weight": 2.0,
            "polygon": [
                {"lon": 0.01, "lat": 0.02},
                {"lon": 0.02, "lat": 0.01},
                {"lon": 0.03, "lat": 0.02},
                {"lon": 0.02, "lat": 0.03},
                {"lon": 0.01, "lat": 0.02}
            ]
        },
        {
            "max_weight": 4.0,
            "polygon": [
                {"lon": 0.00, "lat": 0.02},
                {"lon": 0.02, "lat": 0.00},
                {"lon": 0.04, "lat": 0.02},
                {"lon": 0.02, "lat": 0.04},
                {"lon": 0.00, "lat": 0.02}
            ]
        }
    ]
}
```

| Field | Type | Description |
|-------|------|-------------|
| `status` | string | `"success"` or `"error"` |
| `intervals` | array | One polygon per interval |
| `intervals[].max_weight` | number | Cost threshold for this interval |
| `intervals[].polygon` | array | Closed polygon vertices (lon, lat) |

Polygons are computed using Andrew's Monotone Chain convex hull algorithm. The first and last vertices are identical (closed polygon).

**Status codes:**
- `200` — Isochrone computed
- `400` — Invalid request
- `503` — Server not initialized

### Example

```bash
curl -X POST http://localhost:8080/isochrone \
  -H "Content-Type: application/json" \
  -d '{"source":{"lat":0.02,"lon":0.02},"intervals":[3.0,6.0]}'
```

---

## POST /match

Map-match a GPS trace to the road network using HMM Viterbi.

### Request

```json
{
    "trace": [
        {"lat": 0.01, "lon": 0.01},
        {"lat": 0.015, "lon": 0.012},
        {"lat": 0.02, "lon": 0.02},
        {"lat": 0.025, "lon": 0.022}
    ],
    "max_gps_error_meters": 50.0
}
```

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `trace` | array | yes | GPS trace points |
| `trace[].lat` | number | yes | Point latitude |
| `trace[].lon` | number | yes | Point longitude |
| `max_gps_error_meters` | number | no | GPS error radius (default: 50.0) |

### Response

```json
{
    "status": "success",
    "matched_path": [
        {"lat": 0.01, "lon": 0.01},
        {"lat": 0.02, "lon": 0.02},
        {"lat": 0.03, "lon": 0.03}
    ],
    "confidence": 0.87,
    "unmatched_indices": []
}
```

| Field | Type | Description |
|-------|------|-------------|
| `status` | string | `"success"` or `"error"` |
| `matched_path` | array | Matched road network path |
| `confidence` | number | Match confidence [0, 1] |
| `unmatched_indices` | array | Indices of unmatched GPS points |

The matcher uses a Hidden Markov Model:
- **Emission probability**: `exp(-d^2 / 2*sigma^2)` where `sigma = max_gps_error / 2`
- **Transition probability**: Compares graph-route distance against GPS inter-point distance
- **Viterbi algorithm**: Finds the most likely path through candidate edges

**Status codes:**
- `200` — Map matching completed
- `400` — Invalid request
- `503` — Server not initialized

### Example

```bash
curl -X POST http://localhost:8080/match \
  -H "Content-Type: application/json" \
  -d '{"trace":[{"lat":0.01,"lon":0.01},{"lat":0.02,"lon":0.02}],"max_gps_error_meters":50.0}'
```

---

## Common Error Codes

| Code | Meaning |
|------|---------|
| `400` | Bad request — missing or invalid fields |
| `404` | Not found — route unreachable |
| `503` | Service unavailable — server not yet initialized |

All error responses follow the same format:

```json
{
    "status": "error",
    "message": "description of the problem"
}
```

## CORS

The server enables CORS for all origins, methods, and common headers. Preflight `OPTIONS` requests are handled automatically.
