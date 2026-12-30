#include <eosio/eosio.hpp>
#include <eosio/singleton.hpp>
#include <eosio/system.hpp>
#include <string>

using namespace eosio;

/**
 * Educational Multi-Index Table Versioning & Paginated Cursor Migration contract for WAX / Antelope.
 *
 * Teaches:
 * - Why you CANNOT reorder, remove, or change field types in a live Antelope multi-index table
 *   (existing serialized rows in state RAM will fail binary deserialization!)
 * - Safe upgrade pattern: introduce a new table (itemsv2), track schema_version in a singleton,
 *   pause writes during migration, and run bounded-CPU migratebatch(max_rows) calls that copy
 *   itemsv1 -> itemsv2 and erase itemsv1 to reclaim RAM
 * - Enforcing completion (itemsv1.begin() == itemsv1.end()) before bumping schema_version = 2
 *
 * Educational example — not deployed on mainnet and not audited.
 */
CONTRACT wax_table_migrations : public contract {
public:
    using contract::contract;

    static constexpr uint32_t MAX_BATCH_ROWS = 50;

    struct [[eosio::table]] schema_state {
        uint32_t schema_version = 1;
        bool migration_active = false;
        uint64_t migrated_count = 0;
    };

    // Legacy v1 table layout (immutable once rows exist on-chain!).
    struct [[eosio::table]] item_v1 {
        uint64_t id = 0;
        name owner;
        uint64_t points = 0;

        uint64_t primary_key() const { return id; }
    };

    // Upgraded v2 table layout with derived tier + migrated_at timestamp.
    struct [[eosio::table]] item_v2 {
        uint64_t id = 0;
        name owner;
        uint64_t points = 0;
        uint8_t tier = 0;
        uint32_t updated_at = 0;

        uint64_t primary_key() const { return id; }
        uint64_t by_owner() const { return owner.value; }
    };

    using schema_singleton = singleton<"schemastate"_n, schema_state>;
    using items_v1_table = multi_index<"itemsv1"_n, item_v1>;
    using items_v2_table = multi_index<
        "itemsv2"_n,
        item_v2,
        indexed_by<"byowner"_n, const_mem_fun<item_v2, uint64_t, &item_v2::by_owner>>
    >;

    // Seed a legacy v1 row (only allowed while schema_version == 1 and not migrating).
    [[eosio::action]]
    void addv1(uint64_t id, const name& owner, uint64_t points) {
        require_auth(get_self());
        schema_singleton ss(get_self(), get_self().value);
        auto st = ss.get_or_default();
        check(st.schema_version == 1 && !st.migration_active, "v1 writes are closed");

        items_v1_table v1(get_self(), get_self().value);
        check(v1.find(id) == v1.end(), "id already exists in itemsv1");
        v1.emplace(get_self(), [&](auto& r) {
            r.id = id;
            r.owner = owner;
            r.points = points;
        });
    }

    // Step 1 of upgrade: freeze v1 writes and open migration window.
    [[eosio::action]]
    void startmig() {
        require_auth(get_self());
        schema_singleton ss(get_self(), get_self().value);
        auto st = ss.get_or_default();
        check(st.schema_version == 1, "already migrated");
        check(!st.migration_active, "migration already active");
        st.migration_active = true;
        ss.set(st, get_self());
    }

    // Step 2 of upgrade: migrate up to max_rows per transaction to stay safely under the 30ms CPU cap.
    [[eosio::action]]
    uint32_t migratebatch(uint32_t max_rows) {
        require_auth(get_self());
        check(max_rows > 0 && max_rows <= MAX_BATCH_ROWS, "max_rows must be 1..50");

        schema_singleton ss(get_self(), get_self().value);
        check(ss.exists(), "schema state not initialized");
        auto st = ss.get();
        check(st.migration_active && st.schema_version == 1, "migration is not active");

        items_v1_table v1(get_self(), get_self().value);
        items_v2_table v2(get_self(), get_self().value);
        const uint32_t now = current_time_point().sec_since_epoch();

        uint32_t processed = 0;
        auto it = v1.begin();
        while (it != v1.end() && processed < max_rows) {
            check(v2.find(it->id) == v2.end(), "duplicate id in itemsv2");
            v2.emplace(get_self(), [&](auto& row) {
                row.id = it->id;
                row.owner = it->owner;
                row.points = it->points;
                row.tier = compute_tier(it->points);
                row.updated_at = now;
            });
            it = v1.erase(it); // Reclaims v1 RAM immediately as each row moves to v2
            ++processed;
        }

        check(processed > 0, "itemsv1 is already empty; call finishmig");
        st.migrated_count += processed;
        ss.set(st, get_self());
        return processed;
    }

    // Step 3 of upgrade: verify zero legacy rows remain and flip schema_version to 2.
    [[eosio::action]]
    void finishmig() {
        require_auth(get_self());
        schema_singleton ss(get_self(), get_self().value);
        check(ss.exists(), "schema state not initialized");
        auto st = ss.get();
        check(st.migration_active && st.schema_version == 1, "migration is not active");

        items_v1_table v1(get_self(), get_self().value);
        check(v1.begin() == v1.end(), "itemsv1 still has unmigrated rows");

        st.migration_active = false;
        st.schema_version = 2;
        ss.set(st, get_self());
    }

    // Post-upgrade v2 write path.
    [[eosio::action]]
    void addv2(uint64_t id, const name& owner, uint64_t points) {
        require_auth(owner);
        schema_singleton ss(get_self(), get_self().value);
        check(ss.exists(), "schema not initialized");
        const auto st = ss.get();
        check(st.schema_version == 2 && !st.migration_active, "contract not on schema v2");

        items_v2_table v2(get_self(), get_self().value);
        check(v2.find(id) == v2.end(), "id already exists in itemsv2");
        v2.emplace(owner, [&](auto& row) {
            row.id = id;
            row.owner = owner;
            row.points = points;
            row.tier = compute_tier(points);
            row.updated_at = current_time_point().sec_since_epoch();
        });
    }

private:
    static uint8_t compute_tier(uint64_t points) {
        if (points >= 10000ULL) return 3;
        if (points >= 1000ULL) return 2;
        if (points >= 100ULL) return 1;
        return 0;
    }
};
