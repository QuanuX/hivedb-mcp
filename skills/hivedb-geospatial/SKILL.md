---
name: hivedb-geospatial
description: Filter geotagged HiveDB wide records by latitude and longitude. Use for geographic bounding boxes, antimeridian crossings, and bounded checks of recorded point locations.
license: AGPL-3.0-only
---

# Check a geographic window

Call `hive_inspect` to identify the selected record snapshot. The default tick demo does not have coordinate fields. Confirm which wide-record positions hold latitude and longitude, their geographic reference system, and the intended record range. Do not infer coordinates from asset symbols, venue names, prices or network addresses.

Use `hive_geo_box` when two distinct fields store decimal degrees and the query uses the same coordinate reference system. Use positive east and north. Latitude ranges from −90 to 90 and longitude from −180 to 180. Keep south at or below north. Bounds include both edges. West greater than east deliberately crosses the antimeridian.

For example, if positions 8 and 9 store latitude and longitude respectively, this query checks up to 25 records starting at sequence 1 across the antimeridian.

```json
{"latitude_field":"8","longitude_field":"9","first":"1","limit":25,"west":170,"south":-20,"east":-170,"north":20}
```

- Send one-based field positions and the first sequence as decimal strings. The integer limit of 1 to 100 bounds input records. A sparse page can return fewer points than records inspected.
- Report the scanned sequence range, box, file ID, generation and root. Summarize `examined`, the number of matches and the separate `missing`, `invalid` and `non_wide` counts. Do not count skipped records as points outside the box.
- For another page use `next_first` as the next `first` string, even after an empty result. Stop at a null cursor or the requested range end. Limit the final page to the remaining records. Stop if capture identity changes or coverage is uncertain.
- A box selects points by coordinate bounds. A radius, polygon or trajectory requires separate geometry logic. Return only the location detail the user needs.

Copyright © 2026 QuanuX.
