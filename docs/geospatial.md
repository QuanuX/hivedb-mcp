# Geospatial event data in HiveDB

## Where, when, and when we knew

Consider a commodities desk estimating congestion near a Pacific shipping route. A vessel reports a position at 09:00, but the feed delivers it at 09:07. An analyst looking back at 09:05 can ask two different questions. Where did the vessel report being by then? Which position was actually available to the strategy?

HiveDB stores the evidence for both questions. A wide record carries an ingress timestamp, an optional source timestamp in the exchange-time slot, and an arrival sequence. Choose stable field positions for coordinates, an instrument or asset identifier, quality flags and the original report ID. Preserve source units and coordinate conventions with the schema. The numerical tick path has its own as-of lookup. For wide events, apply the recorded decision's arrival frontier to the sequence range you examine.

A **geospatial** query selects observations by location. A **spatiotemporal** query also constrains time. The MCP server adds a point-in-box test to HiveDB’s record reader. It returns the matched sequence numbers, coordinates and timestamps. That gives an agent a small, verifiable set of candidate events to examine further.

## Work through a Pacific crossing

The [synthetic points](../tests/fixtures/points) use field 8 for latitude and field 9 for longitude. This example uses signed decimal degrees, positive north and east. Use the same geographic reference system for the data and the bounds. HiveDB stores the field values as supplied. The tool performs no datum or projection conversion.

After extracting the bundle, set the server's capture to the absolute path of `source/adapter/tests/fixtures/points`. From a source checkout use `tests/fixtures/points`. For a pinned check use file ID `73` and root `6fbf30b9e1107530a028f84a3b955589947d546ed7a96ad5718b6bf7c9bddf4e`. Ask the host to call `hive_inspect`, then call `hive_geo_box` with these arguments.

```json
{
  "latitude_field": "8",
  "longitude_field": "9",
  "first": "1",
  "limit": 10,
  "west": 170,
  "south": -20,
  "east": -170,
  "north": 20
}
```

The longitude interval runs east from 170° E across the antimeridian to 170° W. Here `west > east` selects the two ends of the longitude scale. It excludes the Greenwich meridian. Boundaries are inclusive, and +180° and −180° name the same meridian.

| Sequences | Result |
|---|---|
| 1 and 2 | On opposite corners of the box, both included |
| 3 | Valid coordinates outside the selected longitudes |
| 4 and 5 | Both representations of the antimeridian, both included |
| 6, 7 and 9 | Invalid coordinates, counted separately |
| 8 | Missing longitude |
| 10 | A valid point inside the region |

The result contains five matches out of ten inspected events. A smaller first page with `limit: 3` returns two matches and `next_first: "4"`. Keep the snapshot ID and root constant across pages. If the strategy had only seen the first three records, stop there. Including sequence 10 would introduce hindsight.

## Scope and interpretation

Fields must contain ordinary decimal ASCII with at most 32 bytes, no spaces or exponents, latitude within ±90 and longitude within ±180. Bounds are compared as double-precision numbers. Missing fields, invalid coordinates and other record types are counted separately. A sparse page may have zero matches and still have another page. A failed integrity check stops the read.

The agent server checks a sequential window of up to 100 records per call and verifies the batches it touches. The engine does not maintain a spatial index. Radius searches, routes, polygon containment, spatial joins and projections need additional geometry logic. A point inside a box establishes that an observation was recorded there. It does not prove the asset stayed in the region between reports.

To reproduce the data, run [the fixture generator](../scripts/create-fixtures.sh) with the standalone writer, the trading-session executable and a new output directory. Only the test-data generator writes captures. The MCP server is read-only.

Copyright © 2026 QuanuX. AGPL-3.0-only.
