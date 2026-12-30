import test from "node:test";
import assert from "node:assert/strict";
import { migrateBatch, finishMigration } from "../src/migration.mjs";

test("paginated migration moves all v1 rows to v2 with tier derivation and zero loss", () => {
  const state = {
    schemaVersion: 1,
    migrationActive: true,
    migratedCount: 0,
    v1: new Map([
      [1n, { id: 1n, owner: "alice", points: 50n }],
      [2n, { id: 2n, owner: "bob", points: 500n }],
      [3n, { id: 3n, owner: "carol", points: 2500n }],
      [4n, { id: 4n, owner: "dave", points: 15000n }],
      [5n, { id: 5n, owner: "eve", points: 100n }],
    ]),
    v2: new Map(),
  };

  assert.throws(() => finishMigration(state), /unmigrated rows remain/);

  assert.equal(migrateBatch(state, 2, 1700000000), 2);
  assert.equal(state.v1.size, 3);
  assert.equal(state.v2.size, 2);

  assert.equal(migrateBatch(state, 2, 1700000001), 2);
  assert.equal(migrateBatch(state, 2, 1700000002), 1);
  assert.equal(state.v1.size, 0);
  assert.equal(state.v2.size, 5);
  assert.equal(state.migratedCount, 5);

  assert.equal(state.v2.get(1n).tier, 0);
  assert.equal(state.v2.get(2n).tier, 1);
  assert.equal(state.v2.get(3n).tier, 2);
  assert.equal(state.v2.get(4n).tier, 3);

  finishMigration(state);
  assert.equal(state.schemaVersion, 2);
  assert.equal(state.migrationActive, false);
});
