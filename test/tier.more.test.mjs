import test from "node:test";
import assert from "node:assert/strict";
import { computeTier } from "../src/migration.mjs";

test("the point under a threshold stays in the lower tier", () => {
  assert.equal(computeTier(99n), 0);
  assert.equal(computeTier(100n), 1);
  assert.equal(computeTier(999n), 1);
  assert.equal(computeTier(1000n), 2);
  assert.equal(computeTier(9999n), 2);
  assert.equal(computeTier(10000n), 3);
});
