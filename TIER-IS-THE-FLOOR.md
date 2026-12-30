# One point under the line stays in the lower tier

`computeTier` uses `>=`. The point below the cut does not round up.

| Points | Tier |
| --- | --- |
| 99 | `0` |
| 100 | `1` |
| 999 | `1` |
| 1000 | `2` |
| 9999 | `2` |
| 10000 | `3` |

`9999` is not tier 3. A migration that derives the tier from points will write `2` for that row. The batch size does not change the tier. `max_rows` only decides how many rows move in one call.

This file does not deploy a contract.
