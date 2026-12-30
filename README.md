# WAX / Antelope Multi-Index Table Migrations & Schema Versioning

An educational WAX / Antelope C++17 smart contract demonstrating safe contract upgrades, versioned singletons, and bounded-CPU paginated `v1 -> v2` table migrations.

- **Status**: Educational example — **not deployed on WAX mainnet and not audited**.

## Why Live Table Upgrades Break on Antelope

Antelope stores multi-index rows as raw binary blobs serialized in exact struct field order. If you deploy a new WASM that **reorders, removes, or changes the type of a field** in an already-populated table, reading any existing row fails binary deserialization (or silently corrupts fields).

## The Safe Migration Pattern Taught Here

1. **Versioned Singleton (`schemastate`)**: Tracks `schema_version`, `migration_active`, and `migrated_count`.
2. **Freeze Legacy Writes (`startmig`)**: Blocks new `itemsv1` writes while keeping the migration deterministic.
3. **Paginated Cursor Batches (`migratebatch(max_rows)`)**: Moves `1..50` rows per transaction from `itemsv1` to `itemsv2`, computes new fields (`tier`, `updated_at`), and immediately `erase()`s each migrated `v1` row so RAM stays bounded and transactions never exceed the 30ms CPU deadline.
4. **Completion Gate (`finishmig`)**: Refuses to flip `schema_version = 2` until `itemsv1.begin() == itemsv1.end()`.

`9999` points is tier `2`. `10000` is tier `3`. The cut is `>=`, so one point under the line does not round up. [TIER-IS-THE-FLOOR.md](TIER-IS-THE-FLOOR.md).

## Running Tests & Compilation

```bash
npm test
```

CI compiles `contracts/src/wax_table_migrations.cpp` deterministically with `waxteam/cdt:v5.0.3wax02-v4.1.0` via `pixel-journey/pixel-journey-standards`.

## Common Misconceptions

- **"You can just add a new field to an existing `[[eosio::table]]` struct in-place."** Only `eosio::binary_extension<T>` appended strictly at the *end* of a struct is backward-compatible for existing rows; inserting fields in the middle, reordering, or adding a new secondary index requires a new table and migration.
- **"Migrating 10,000 rows in one action is fine on WAX."** False. A single Antelope transaction has a hard CPU execution deadline (~30ms); always paginate migrations in bounded batches.

## Read More

- [Antelope Multi-Index Tables & Binary Extensions](https://docs.antelope.io/)
- [WAX Developer Docs — Smart Contracts](https://docs.wax.io/build/dapp-development/smart-contract-quickstart/)

MIT — Pixel Journey
