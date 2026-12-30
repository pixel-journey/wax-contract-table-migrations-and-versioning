export function computeTier(points) {
  if (points >= 10000n) return 3;
  if (points >= 1000n) return 2;
  if (points >= 100n) return 1;
  return 0;
}

export function migrateBatch(state, maxRows, nowSec) {
  if (!state.migrationActive || state.schemaVersion !== 1) throw new Error("migration not active");
  if (maxRows < 1 || maxRows > 50) throw new Error("maxRows must be 1..50");

  const ids = [...state.v1.keys()].sort((a, b) => (a < b ? -1 : 1));
  const batch = ids.slice(0, maxRows);
  if (!batch.length) throw new Error("itemsv1 is empty; call finishmig");

  for (const id of batch) {
    const row = state.v1.get(id);
    if (state.v2.has(id)) throw new Error("duplicate id in itemsv2");
    state.v2.set(id, {
      ...row,
      tier: computeTier(row.points),
      updatedAt: nowSec,
    });
    state.v1.delete(id);
  }
  state.migratedCount += batch.length;
  return batch.length;
}

export function finishMigration(state) {
  if (!state.migrationActive || state.schemaVersion !== 1) throw new Error("migration not active");
  if (state.v1.size > 0) throw new Error("unmigrated rows remain");
  state.migrationActive = false;
  state.schemaVersion = 2;
}
